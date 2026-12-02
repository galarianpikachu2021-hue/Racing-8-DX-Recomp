// SPDX-License-Identifier: GPL-3.0-or-later
#include "build_runner.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QStorageInfo>
#include <algorithm>
#include <mutex>
#include <thread>
#include <vector>

#ifdef Q_OS_LINUX
#include <signal.h>
#include <sys/prctl.h>
#endif
#ifdef Q_OS_WIN
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#if defined(_MSC_VER)
#include <immintrin.h>
#include <intrin.h>
#elif defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

#include "unit_split.h"

namespace {
constexpr qint64 kGiB = 1024LL * 1024 * 1024;

struct CpuidRegs {
    unsigned a = 0, b = 0, c = 0, d = 0;
};

CpuidRegs Cpuid(unsigned leaf, unsigned sub) {
    CpuidRegs r;
#if defined(_MSC_VER)
    int v[4];
    __cpuidex(v, static_cast<int>(leaf), static_cast<int>(sub));
    r = {static_cast<unsigned>(v[0]), static_cast<unsigned>(v[1]), static_cast<unsigned>(v[2]), static_cast<unsigned>(v[3])};
#elif defined(__x86_64__) || defined(__i386__)
    __cpuid_count(leaf, sub, r.a, r.b, r.c, r.d);
#else
    (void)leaf;
    (void)sub;
#endif
    return r;
}

unsigned long long Xcr0() {
#if defined(_MSC_VER)
    return _xgetbv(0);
#elif defined(__x86_64__) || defined(__i386__)
    unsigned lo = 0, hi = 0;
    __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    return (static_cast<unsigned long long>(hi) << 32) | lo;
#else
    return 0;
#endif
}

QStringList CommonArgs(bool hot, const QString& includeDir) {
    QStringList a = {"-std=gnu11", "-O2", "-foptimize-sibling-calls", "-ffunction-sections", "-march=" + BuildRunner::HostIsa(), "-Wno-error",
                     "-ffp-contract=off", "-fno-fast-math", "-fvisibility=hidden", "-DNDEBUG", "-DSUYU_HOSTED_RECOMP=1",
                     "-DRECOMP_SHARED_MODULE=1", "-I" + includeDir};
#ifndef Q_OS_WIN
    a << "-fPIC"; // Windows DLLs are position-dependent by design (and the mingw driver rejects the flag)
#endif
    // Hot pieces at -O3: measured 2% less game-thread CPU than -O2 (4.0.1, 4 races each), same compile time and size. Cold pieces
    // are compiled cheaply.
    // KARTRECOMP_COLD_OPT=<flag> (e.g. -O1): what the cold pieces are compiled with, for measuring; the default is -O0.
    const QString cold = qEnvironmentVariable("KARTRECOMP_COLD_OPT", QStringLiteral("-O0"));
    a << (hot ? QStringLiteral("-O3") : cold);
    // Fast code (docs/NATIVE_ENGINE.md "Fast code"): the blocks leave their own code check to one check of the whole module at
    // start, and (where the engine has the fault handler) game memory is read in place instead of through a helper call.
    if (BuildRunner::FastCode()) a << "-DRECOMP_GUARD_WHOLE=1";
    if (BuildRunner::DirectMemory()) a << "-DRECOMP_DIRECT_MEM=1";
    // KARTRECOMP_EXTRA_CFLAGS (e.g. "-fprofile-generate" to record a profile, docs/PGO.md): appended last so they win.
    a << QProcess::splitCommand(qEnvironmentVariable("KARTRECOMP_EXTRA_CFLAGS"));
    return a;
}
} // namespace

bool BuildRunner::FastCode() { return qEnvironmentVariable("KARTRECOMP_NO_FAST_CODE") != QLatin1String("1"); }

bool BuildRunner::DirectMemory() {
    if (!FastCode() || qEnvironmentVariable("KARTRECOMP_NO_DIRECT_MEM") == QLatin1String("1")) return false;
#ifdef Q_OS_WIN
    // Windows keeps every touched page of the game's memory in the working set with direct memory (6.75 GB in a race against
    // 3.7 GB without): off by default on PCs with under 12 GB. KARTRECOMP_DIRECT_MEM=1 forces it on.
    if (qEnvironmentVariable("KARTRECOMP_DIRECT_MEM") != QLatin1String("1")) {
        MEMORYSTATUSEX m{};
        m.dwLength = sizeof(m);
        if (GlobalMemoryStatusEx(&m) && m.ullTotalPhys < (11ull << 30) + (1ull << 29)) return false; // 12 GB minus what firmware reserves
    }
#endif
    return true;
}

QString BuildRunner::ModuleFileName(const QString& name) {
#ifdef Q_OS_WIN
    return QStringLiteral("recompiled_%1.dll").arg(name);
#else
    return QStringLiteral("recompiled_%1.so").arg(name);
#endif
}

qint64 BuildRunner::AvailableMemoryBytes() {
#ifdef Q_OS_WIN
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof(m);
    if (GlobalMemoryStatusEx(&m)) return static_cast<qint64>(m.ullAvailPhys);
    return 8LL << 30;
#else
    QFile f("/proc/meminfo");
    if (!f.open(QIODevice::ReadOnly)) return 8LL << 30;
    for (const QByteArray& line : f.readAll().split('\n'))
        if (line.startsWith("MemAvailable:")) return line.simplified().split(' ').value(1).toLongLong() * 1024;
    return 8LL << 30;
#endif
}

int BuildRunner::JobsForRam(qint64 availableBytes, int threads) {
    // Under 2 GB free a compile can run the PC out of memory; from 2 GB one job at a time (slow, but it builds: #52 was refused at
    // a little under 3 GB on Windows, where browsers and the launcher itself take a lot).
    if (availableBytes < 2 * kGiB) return 0;
    // Every logical thread counts (hyper-threads included), but 15% stay free so the PC remains usable while it builds.
    const qint64 cpuJobs = std::max<qint64>(1, static_cast<qint64>(threads) * 85 / 100);
    return static_cast<int>(std::max<qint64>(1, std::min<qint64>(cpuJobs, availableBytes / (2 * kGiB))));
}

QString BuildRunner::HostIsa() {
    if (const QString forced = qEnvironmentVariable("KARTRECOMP_MARCH"); !forced.isEmpty()) return forced;
    const CpuidRegs l0 = Cpuid(0, 0);
    if (l0.a < 7) return QStringLiteral("x86-64");
    const CpuidRegs l1 = Cpuid(1, 0), l7 = Cpuid(7, 0), e1 = Cpuid(0x80000001u, 0);
    const bool v2 = (l1.c & (1u << 0)) /*SSE3*/ && (l1.c & (1u << 9)) /*SSSE3*/ && (l1.c & (1u << 13)) /*CX16*/ &&
                    (l1.c & (1u << 19)) /*SSE4.1*/ && (l1.c & (1u << 20)) /*SSE4.2*/ && (l1.c & (1u << 23)) /*POPCNT*/ &&
                    (e1.c & (1u << 0)) /*LAHF*/;
    if (!v2) return QStringLiteral("x86-64");
    // v3 also needs the OS to save the AVX registers (OSXSAVE and XCR0 bits 1 and 2).
    const bool os_avx = (l1.c & (1u << 27)) && (Xcr0() & 6) == 6;
    const bool v3 = os_avx && (l1.c & (1u << 28)) /*AVX*/ && (l1.c & (1u << 12)) /*FMA*/ && (l1.c & (1u << 22)) /*MOVBE*/ &&
                    (l1.c & (1u << 29)) /*F16C*/ && (l7.b & (1u << 3)) /*BMI1*/ && (l7.b & (1u << 5)) /*AVX2*/ &&
                    (l7.b & (1u << 8)) /*BMI2*/ && (e1.c & (1u << 5)) /*LZCNT*/;
    return v3 ? QStringLiteral("x86-64-v3") : QStringLiteral("x86-64-v2");
}

bool BuildRunner::IsaRunsHere(const QString& isa) {
    static const auto rank = [](const QString& s) { return s == QLatin1String("x86-64") ? 1 : s == QLatin1String("x86-64-v2") ? 2 : 3; };
    return rank(isa.isEmpty() ? QStringLiteral("x86-64-v3") : isa) <= rank(HostIsa());
}

bool BuildRunner::LinkModule(const QString& compiler, const QStringList& linkArgs, const QStringList& libs, const QStringList& builtins,
                             const QStringList& objects, const QString& out, const QString& rspPath, QString* error,
                             const std::atomic<bool>* cancel) {
    QDir().mkpath(QFileInfo(rspPath).absolutePath());
    QFile rsp(rspPath);
    if (!rsp.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QCoreApplication::translate("Messages", "cannot write %1").arg(rspPath);
        return false;
    }
    for (const QString& o : objects) rsp.write("\"" + QString(o).replace('\\', '/').toUtf8() + "\"\n");
    rsp.close();
    QProcess link;
    DieWithParent(link);
    link.start(compiler, QStringList{"-shared"} + linkArgs + QStringList{"-o", out, "@" + rspPath} + libs + builtins);
    if (!link.waitForStarted()) {
        if (error) *error = QCoreApplication::translate("Messages", "cannot start %1: %2").arg(compiler, link.errorString());
        return false;
    }
    while (!link.waitForFinished(200)) {
        if (link.state() == QProcess::NotRunning) break; // never wait on a process that is already gone
        if (cancel && cancel->load()) { link.kill(); link.waitForFinished(); if (error) *error = QStringLiteral("Cancelled."); return false; }
    }
    if (link.exitStatus() != QProcess::NormalExit || link.exitCode() != 0) {
        if (error) *error = QString::fromLocal8Bit(link.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}

void BuildRunner::OrderForScheduling(QList<const CompileJob*>& jobs) {
    QHash<const CompileJob*, qint64> size;
    for (const CompileJob* j : jobs) size.insert(j, QFileInfo(j->source).size());
    std::stable_sort(jobs.begin(), jobs.end(), [&](const CompileJob* a, const CompileJob* b) {
        if (a->hot != b->hot) return a->hot;
        return size.value(a) > size.value(b);
    });
}

bool BuildRunner::HasDiskSpace(const QString& dir, qint64 neededBytes) {
    // The folder may not exist yet (first run): measure the closest parent that does.
    QString probe = QDir::cleanPath(QDir(dir).absolutePath());
    while (!QFileInfo::exists(probe)) {
        const QString parent = QFileInfo(probe).absolutePath();
        if (parent == probe) break;
        probe = parent;
    }
    return QStorageInfo(probe).bytesAvailable() >= neededBytes;
}

QList<CompileJob> BuildRunner::PlanCompileJobs(const QString& srcDir, const QString& objDir, const QStringList& files,
                                               const QStringList& hotFiles, const QString& includeDir) {
    const QString include = includeDir.isEmpty() ? QDir::cleanPath(srcDir + "/..") : includeDir;
    QList<CompileJob> jobs;
    for (const QString& f : files) {
        const bool hot = hotFiles.contains(f);
        const QString object = QDir(objDir).filePath(f + ".o");
        jobs.append({QDir(srcDir).filePath(f), object, object + ".done", CommonArgs(hot, include), hot});
    }
    return jobs;
}

bool BuildRunner::IsDone(const CompileJob& job) {
    if (!QFile::exists(job.object)) return false;
    QFile marker(job.marker);
    if (!marker.open(QIODevice::ReadOnly)) return false;
    return job.key.isEmpty() || marker.readAll().trimmed() == job.key;
}

void BuildRunner::DieWithParent(QProcess& process) {
#ifdef Q_OS_LINUX
    // A child must never outlive the launcher (a closed window, a crash): the kernel kills it when its parent thread ends.
    process.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGKILL); });
#elif defined(Q_OS_WIN)
    // One job object for the whole launcher; Windows kills everything in it when the launcher's last handle to it closes (exit or crash).
    static HANDLE job = [] {
        HANDLE h = CreateJobObjectW(nullptr, nullptr);
        if (h) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
            info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(h, JobObjectExtendedLimitInformation, &info, sizeof(info));
        }
        return h;
    }();
    if (!job) return;
    QObject::connect(&process, &QProcess::started, &process, [&process] {
        if (HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, static_cast<DWORD>(process.processId()))) {
            AssignProcessToJobObject(job, h);
            CloseHandle(h);
        }
    });
#else
    Q_UNUSED(process)
#endif
}

bool BuildRunner::RunCompileJob(const QString& compiler, const CompileJob& job, QString* error, const std::atomic<bool>* cancel) {
    QFile::remove(job.marker);
    QFile::remove(job.object);
    QDir().mkpath(QFileInfo(job.object).absolutePath());
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    DieWithParent(p);
    // Relative to the cache folder: clang names a profile's static functions after the source path it is given, so a profile
    // recorded in one install folder (data/mk8d-<version>/game.profdata) only matches the others if that path leaves the folder out.
    if (!job.root.isEmpty()) p.setWorkingDirectory(job.root);
    const QString source = job.root.isEmpty() ? job.source : QDir(job.root).relativeFilePath(job.source);
    p.start(compiler, job.args + QStringList{"-c", source, "-o", job.object});
    if (!p.waitForStarted()) {
        if (error) *error = QCoreApplication::translate("Messages", "cannot start %1").arg(compiler);
        return false;
    }
    while (!p.waitForFinished(200)) {
        if (cancel && cancel->load()) {
            p.kill();
            p.waitForFinished();
            QFile::remove(job.object);
            if (error) *error = QStringLiteral("Cancelled.");
            return false;
        }
    }
    if (p.exitStatus() != QProcess::NormalExit) {
        QFile::remove(job.object);
        if (error) *error = QCoreApplication::translate("Messages", "The compiler was stopped, most likely because the PC ran out of memory. Close other programs and press Build again: it resumes where it stopped.");
        return false;
    }
    if (p.exitCode() != 0 || !QFile::exists(job.object)) {
        const QString text = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        if (error) *error = text.contains(QStringLiteral("No space left")) ? QCoreApplication::translate("Messages", "Out of disk space. Free some space and press Build again: it resumes where it stopped.") : text;
        QFile::remove(job.object);
        return false;
    }
    QFile marker(job.marker);
    if (!marker.open(QIODevice::WriteOnly)) {
        if (error) *error = QCoreApplication::translate("Messages", "cannot write %1").arg(job.marker);
        return false;
    }
    marker.write(job.key);
    return true;
}

void BuildPlan::useToolchain(const QString& t) {
#ifdef Q_OS_WIN
    // llvm-mingw: the target's headers, CRT and import libraries sit under the toolchain folder, and clang finds them itself.
    compiler = QDir(t).filePath("bin/clang.exe");
    compileArgs = {"--target=x86_64-w64-mingw32"};
    builtins = {};
    linkArgs = {"--target=x86_64-w64-mingw32", "-fuse-ld=lld", "-rtlib=compiler-rt", "-unwindlib=none"}; // the generated sources mark their entry points __declspec(dllexport)
    linkLibs = {"-lm"};
#else
    compiler = QDir(t).filePath("bin/clang");
    compileArgs = {"--target=x86_64-linux-gnu", "--sysroot=" + QDir(t).filePath("sysroot")};
    builtins = {QDir(t).filePath("lib/libclang_rt.builtins-x86_64.a")};
    linkArgs = {"--target=x86_64-linux-gnu", "--sysroot=" + QDir(t).filePath("sysroot"), "-fuse-ld=lld", "-nostdlib",
                "-L" + QDir(t).filePath("sysroot/lib/x86_64-linux-gnu"), "-L" + QDir(t).filePath("sysroot/usr/lib/x86_64-linux-gnu")};
#endif
}

BuildResult BuildRunner::Build(const BuildPlan& plan, const std::function<void(int, int, const QString&)>& progress,
                               const std::atomic<bool>* cancel) {
    // What the work folder holds is only valid for the engine, toolchain and hot list it was made with.
    if (!plan.stamp.isEmpty()) {
        const QString stampFile = QDir(plan.workDir).filePath("STAMP");
        QFile old(stampFile);
        const bool same = old.open(QIODevice::ReadOnly) && old.readAll().trimmed() == plan.stamp.toUtf8();
        old.close();
        // The objects stay: each one is checked against what it was made from (CompileJob::key), so a new engine or game
        // version compiles only the pieces whose text, headers or options really changed.
        Q_UNUSED(same)
        QDir().mkpath(plan.workDir);
        QFile fresh(stampFile);
        if (fresh.open(QIODevice::WriteOnly)) fresh.write(plan.stamp.toUtf8() + "\n");
    }
    QSet<QByteArray> hot;
    if (!plan.hotList.isEmpty()) {
        QFile f(plan.hotList);
        if (!f.open(QIODevice::ReadOnly)) return {false, QCoreApplication::translate("Messages", "cannot read the hot block list %1").arg(plan.hotList)};
        hot = UnitSplit::ParseHotList(f.readAll());
    }
    static const QStringList kModuleDirs = {"rtld", "main", "subsdk0", "subsdk1", "subsdk2", "subsdk3", "subsdk4",
                                            "subsdk5", "subsdk6", "subsdk7", "subsdk8", "subsdk9", "sdk"};
    struct Module { QString dir, name; QList<CompileJob> jobs; };
    QList<Module> modules;
    for (const QString& dir : kModuleDirs) {
        const QString mdir = QDir(plan.exportDir).filePath(dir);
        if (!QFile::exists(QDir(mdir).filePath("recomp_export.c"))) continue;
        Module m{dir, dir == "main" ? "image" : dir, {}};
        const QString work = QDir(plan.workDir).filePath(dir);
        QStringList pieces, hotPieces;
        QDirIterator it(QDir(mdir).filePath("src"), {QStringLiteral("recompiled_%1_*.c").arg(dir)}, QDir::Files);
        QStringList units;
        while (it.hasNext()) units << it.next();
        units.sort();
        for (const QString& unit : units) {
            QString error;
            const auto split = UnitSplit::Split(unit, work + "/src", hot, 4, &error);
            if (split.isEmpty()) return {false, error};
            for (const auto& p : split) {
                pieces << p.name;
                if (p.hot) hotPieces << p.name;
            }
        }
        m.jobs = PlanCompileJobs(work + "/src", work + "/obj", pieces, hotPieces, mdir);
        m.jobs += PlanCompileJobs(mdir, work + "/obj", {"recomp_export.c", "recomp_runtime.c"}, {"recomp_export.c", "recomp_runtime.c"}, mdir);
        // The module's index file (src/recompiled_<dir>.c: the block lookup, _recomp_index_view) sits beside the numbered units.
        const QString index = QStringLiteral("recompiled_%1.c").arg(dir);
        if (QFile::exists(QDir(mdir).filePath("src/" + index)))
            m.jobs += PlanCompileJobs(QDir(mdir).filePath("src"), work + "/obj-index", {index}, {index}, mdir);
        modules.append(std::move(m));
    }
    if (modules.isEmpty()) return {false, QCoreApplication::translate("Messages", "%1 holds no exported modules").arg(plan.exportDir)};

    for (Module& m : modules)
        for (CompileJob& j : m.jobs) {
            j.args = plan.compileArgs + j.args;
            j.root = QFileInfo(plan.workDir).absolutePath(); // the cache folder, which holds both build-work and export
        }
    // Each job's key. Paths that differ between installs (the include folder, the toolchain's sysroot) are left out of the options;
    // the headers count by content, the compiler by its size.
    {
        const QByteArray compilerId = QByteArray::number(QFileInfo(plan.compiler).size());
        for (Module& m : modules) {
            const QString mdir = QDir(plan.exportDir).filePath(m.dir);
            QCryptographicHash headers(QCryptographicHash::Sha256);
            for (const QString& h : QDir(mdir).entryList({QStringLiteral("*.h")}, QDir::Files, QDir::Name)) {
                QFile f(QDir(mdir).filePath(h));
                if (f.open(QIODevice::ReadOnly)) headers.addData(f.readAll());
            }
            const QByteArray headerId = headers.result().toHex();
            QSet<QString> wanted;
            for (CompileJob& j : m.jobs) {
                QCryptographicHash key(QCryptographicHash::Sha256);
                QFile src(j.source);
                if (src.open(QIODevice::ReadOnly)) key.addData(src.readAll());
                key.addData(headerId);
                key.addData(compilerId);
                for (const QString& a : j.args) {
                    if (a.startsWith(QLatin1String("-I")) || a.startsWith(QLatin1String("--sysroot="))) continue;
                    key.addData(a.toUtf8());
                    key.addData("\0", 1);
                }
                j.key = key.result().toHex();
                wanted << QFileInfo(j.object).fileName();
            }
            // Objects and pieces of an earlier layout (other piece names) are of no use any more.
            for (const QString& sub : {QStringLiteral("obj"), QStringLiteral("src")}) {
                QDir dir(QDir(plan.workDir).filePath(m.dir + "/" + sub));
                for (const QString& f : dir.entryList(QDir::Files)) {
                    const QString object = sub == QLatin1String("src") ? f + ".o" : f.endsWith(".done") ? f.chopped(5) : f;
                    if (!wanted.contains(object)) dir.remove(f);
                }
            }
        }
    }
    // Optional game changes (code_patches.txt) alter a few blocks of main: when the set differs from the last build's, only the pieces
    // holding a changed address are compiled again (each block names its last instruction's address, "0x<offset>ULL").
    {
        const QString listFile = QDir(plan.workDir).filePath("CODE_PATCHES");
        QFile old(listFile);
        const QByteArray before = old.open(QIODevice::ReadOnly) ? old.readAll() : QByteArray();
        old.close();
        if (before != plan.codePatches) {
            QList<QByteArray> needles;
            for (const QByteArray& line : (before + "\n" + plan.codePatches).split('\n')) {
                const QList<QByteArray> f = line.simplified().split(' ');
                if (f.size() >= 2 && f[0] == "main") needles << "0x" + f[1].toLower() + "ULL";
            }
            for (Module& m : modules) {
                if (m.dir != QLatin1String("main") || needles.isEmpty()) continue;
                for (const CompileJob& j : m.jobs) {
                    QFile src(j.source);
                    if (!src.open(QIODevice::ReadOnly)) continue;
                    const QByteArray text = src.readAll();
                    for (const QByteArray& n : needles) {
                        if (text.contains(n)) {
                            QFile::remove(j.marker);
                            break;
                        }
                    }
                }
            }
            QFile fresh(listFile);
            if (fresh.open(QIODevice::WriteOnly)) fresh.write(plan.codePatches);
        }
    }
    QList<const CompileJob*> pending;
    int total = 0, done = 0;
    for (const Module& m : modules) {
        for (const CompileJob& j : m.jobs) {
            ++total;
            if (IsDone(j)) ++done;
            else pending.append(&j);
        }
    }
    // The big pieces first, so the long compiles do not start last.
    OrderForScheduling(pending);
    std::mutex mutex;
    std::atomic<qsizetype> next{0};
    QString failure;
    const auto worker = [&] {
        for (;;) {
            if (cancel && cancel->load()) return;
            const qsizetype i = next.fetch_add(1);
            if (i >= pending.size()) return;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (!failure.isEmpty()) return;
            }
            QString error;
            const CompileJob& job = *pending[i];
            const bool ok = RunCompileJob(plan.compiler, job, &error, cancel);
            std::lock_guard<std::mutex> lock(mutex);
            if (!ok) {
                if (failure.isEmpty()) failure = QCoreApplication::translate("Messages", "compiling %1 failed: %2").arg(QFileInfo(job.source).fileName(), error);
                return;
            }
            ++done;
            if (progress) progress(done, total, QFileInfo(job.source).fileName());
        }
    };
    std::vector<std::thread> threads;
    for (int t = 0; t < std::max(1, plan.jobs); ++t) threads.emplace_back(worker);
    for (auto& t : threads) t.join();
    if (cancel && cancel->load()) return {false, QStringLiteral("cancelled")};
    if (!failure.isEmpty()) return {false, failure};

    QDir().mkpath(plan.outDir);
    // The modules link side by side (the big main module no longer waits behind the small ones), and the linker gets the same thread
    // budget as the compiles instead of its own default of every thread.
    const QString linkThreads = QStringLiteral("-Wl,--threads=%1").arg(std::max(1, plan.jobs));
    std::vector<std::thread> linkers;
    QString linkFailure;
    int linked = 0;
    for (const Module& m : modules) {
        linkers.emplace_back([&, mp = &m] {
            QStringList objects;
            for (const CompileJob& j : mp->jobs) objects << j.object;
            const QString out = QDir(plan.outDir).filePath(ModuleFileName(mp->name));
            QString error;
            // KARTRECOMP_EXTRA_LDFLAGS: e.g. the profile runtime library for a -fprofile-generate build (docs/PGO.md).
            const QStringList extraLink = QProcess::splitCommand(qEnvironmentVariable("KARTRECOMP_EXTRA_LDFLAGS"));
            const bool ok = LinkModule(plan.compiler, plan.linkArgs + extraLink + QStringList{linkThreads}, plan.linkLibs, plan.builtins, objects, out,
                                       QDir(plan.workDir).filePath(mp->name + ".link.rsp"), &error, cancel);
            std::lock_guard<std::mutex> lock(mutex);
            if (!ok) {
                if (linkFailure.isEmpty()) linkFailure = QCoreApplication::translate("Messages", "linking %1 failed: %2").arg(out, error);
                return;
            }
            ++linked;
            if (progress) progress(total, total, QCoreApplication::translate("Messages", "linked %1").arg(QFileInfo(out).fileName()));
        });
    }
    for (auto& t : linkers) t.join();
    if (cancel && cancel->load()) return {false, QStringLiteral("Cancelled.")};
    if (!linkFailure.isEmpty()) return {false, linkFailure};
    if (linked != modules.size()) return {false, QCoreApplication::translate("Messages", "linking was interrupted")};
    return {true, {}};
}
