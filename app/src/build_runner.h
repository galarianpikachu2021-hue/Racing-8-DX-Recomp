// SPDX-License-Identifier: GPL-3.0-or-later
// Compiles an export's generated C into the game's module libraries (recompiled_<name>.so) with a bundled clang: splits the units
// (UnitSplit), plans one compile job per piece, runs them in parallel sized by free RAM, resumes after an interruption (a piece counts
// as finished only when its object file AND its .done marker exist) and links the modules. Blocking: run Build() on a worker thread.
#pragma once

#include <QList>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

struct CompileJob {
    QString source;
    QString object;
    QString marker; // <object>.done, written only after the object was produced successfully
    QStringList args;
    bool hot;
    /// What the object depends on (Build sets it): a hash of the source text, the module's headers, the compile options and the
    /// compiler. The marker stores it, so a later build compiles a piece again only when one of those changed. Empty = not
    /// checked (the marker's existence is enough).
    QByteArray key = {};
    QString root = {}; ///< clang runs in this folder, given the source relative to it (Build sets it); empty = the source as given
};

struct BuildPlan {
    QString exportDir; // kartrecomp-export output: <exportDir>/{rtld,main,subsdk0,sdk}/{src,recomp_export.c,recomp_runtime.c}
    QString workDir;   // split pieces and objects, kept between runs for resuming
    QString outDir;    // recompiled_<name>.so
    QString compiler;  // clang
    QString hotList;   // file with one hot block function name per line (may be empty: everything compiled cold)
    QStringList compileArgs; // added to every compile, e.g. --target=x86_64-linux-gnu --sysroot=<toolchain>/sysroot
    QStringList builtins;    // compiler-rt builtins archive(s) linked last, e.g. <toolchain>/lib/libclang_rt.builtins-x86_64.a
    QStringList linkArgs;    // added to the module link, e.g. -fuse-ld=lld -nostdlib -L... (before the objects) and the libraries
    /// Fills compiler, compileArgs and linkArgs from a bundled toolchain folder (packaging/make-toolchain.sh).
    void useToolchain(const QString& toolchainDir);
    QStringList linkLibs = {"-lm", "-lc"}; // after the objects; Windows (mingw) has no libc to name
    QString stamp;   // identifies what the work folder was built with (engine, toolchain, hot list); a different stamp wipes it
    QByteArray codePatches; // the export's code_patches.txt: when it differs from the last build's, the pieces holding a changed address are compiled again
    int jobs = 1;
};

struct BuildResult {
    bool ok = false;
    QString message;
};

class BuildRunner {
public:
    /// Concurrent compiles that fit: 2 GB per job, at least 1, at most `threads`; 0 when under 2 GB is free (refuse).
    /// recompiled_<name>.so on Linux, recompiled_<name>.dll on Windows: what the engine looks for in the module folder.
    static QString ModuleFileName(const QString& name);
    /// True when the game is built as fast code: one code check per module, chained branches and native calls
    /// (KARTRECOMP_NO_FAST_CODE=1 at Setup time builds the older, slower form).
    static bool FastCode();
    /// Fast code plus direct memory, on Linux and Windows (KARTRECOMP_NO_DIRECT_MEM=1 at Setup time opts out).
    static bool DirectMemory();
    /// Free RAM the build can use (MemAvailable on Linux, GlobalMemoryStatusEx on Windows); 8 GiB if the system will not say.
    static qint64 AvailableMemoryBytes();
    static int JobsForRam(qint64 availableBytes, int threads);
    /// The instruction-set level the game is compiled for on this PC: "x86-64-v3" (AVX2, FMA, BMI1/2, LZCNT, F16C, MOVBE: every CPU
    /// since Haswell / Excavator, 2013-15), else "x86-64-v2" (SSE4.2, POPCNT; Nehalem, Sandy/Ivy Bridge, early Xeons: #56) or plain
    /// "x86-64". KARTRECOMP_MARCH=<level> forces one. A PC with AVX2 gets the same build as before.
    static QString HostIsa();
    /// True when a game built for `isa` runs on this CPU ("" counts as "x86-64-v3": builds from before the level was recorded).
    static bool IsaRunsHere(const QString& isa);
    /// Links one module. The objects go in a response file (<rspPath>, one quoted path per line, forward slashes): thousands of paths
    /// overflow Windows' 32,767-character command-line limit. Fails with "cannot start" instead of waiting when the linker will not run.
    static bool LinkModule(const QString& compiler, const QStringList& linkArgs, const QStringList& libs, const QStringList& builtins,
                           const QStringList& objects, const QString& out, const QString& rspPath, QString* error,
                           const std::atomic<bool>* cancel = nullptr);
    /// Hot pieces first, then the biggest source first, so the longest compiles never start last and leave one core busy at the end.
    static void OrderForScheduling(QList<const CompileJob*>& jobs);
    static bool HasDiskSpace(const QString& dir, qint64 neededBytes);
    /// One job per file in `files` (names inside srcDir). `hotFiles` get full optimisation, the rest -O0.
    /// `includeDir` defaults to the folder above srcDir (where recomp_runtime.h lives).
    static QList<CompileJob> PlanCompileJobs(const QString& srcDir, const QString& objDir, const QStringList& files,
                                             const QStringList& hotFiles, const QString& includeDir = {});
    static bool IsDone(const CompileJob& job);
    /// Makes a child die with this process (Linux: PR_SET_PDEATHSIG); call before start().
    static void DieWithParent(QProcess& process);
    static bool RunCompileJob(const QString& compiler, const CompileJob& job, QString* error, const std::atomic<bool>* cancel = nullptr);

    /// Whole build. `progress(done, total, what)` is called from worker threads after every finished job (serialised).
    static BuildResult Build(const BuildPlan& plan, const std::function<void(int, int, const QString&)>& progress,
                             const std::atomic<bool>* cancel = nullptr);
};
