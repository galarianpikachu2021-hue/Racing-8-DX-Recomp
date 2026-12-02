// SPDX-License-Identifier: GPL-3.0-or-later
#include "emu_import.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>

#include <algorithm>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#include "mod_addon.h"
#include "storage.h"

namespace EmuImport {

namespace {
const char* const kNames[] = {"eden", "yuzu", "suyu", "citron", "sudachi"};
QString Pretty(QString n) { return n == "eden" ? QStringLiteral("Eden") : n; }

bool HasData(const QString& dir) {
    return QFileInfo(dir + "/nand").isDir() || QFileInfo(dir + "/keys").isDir() || QFileInfo(dir + "/load").isDir();
}

qint64 DirBytes(const QString& dir) {
    qint64 n = 0;
    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        n += it.fileInfo().size();
    }
    return n;
}

QString Msg(const char* text) { return QCoreApplication::translate("Messages", text); }

/// Copies `from` to `to` through a ".part" file: chunked, with progress and cancel; a copy-on-write clone where the drive can do it
/// (instant, no extra space). "" or the reason.
QString CopyFile(const QString& from, const QString& to, const Progress& progress, const std::atomic<bool>* cancel, qint64* base_done, qint64 total) {
    QDir().mkpath(QFileInfo(to).absolutePath());
    const QString part = to + QStringLiteral(".part");
    QFile::remove(part);
#ifdef Q_OS_LINUX
    {
        const int in = ::open(from.toLocal8Bit().constData(), O_RDONLY);
        const int out = ::open(part.toLocal8Bit().constData(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        const bool cloned = in >= 0 && out >= 0 && ::ioctl(out, FICLONE, in) == 0;
        if (in >= 0) ::close(in);
        if (out >= 0) ::close(out);
        if (cloned) {
            if (!QFile::rename(part, to)) {
                QFile::remove(part);
                return Msg("Could not finish copying %1.").arg(to);
            }
            *base_done += QFileInfo(from).size();
            if (progress) progress(*base_done, total, QFileInfo(from).fileName());
            return {};
        }
    }
#endif
    QFile src(from), dst(part);
    if (!src.open(QIODevice::ReadOnly)) return Msg("Cannot read %1.").arg(from);
    if (!dst.open(QIODevice::WriteOnly | QIODevice::Truncate)) return Msg("Cannot write %1.").arg(part);
    QByteArray buf(8 * 1024 * 1024, '\0');
    while (!src.atEnd()) {
        if (cancel && cancel->load()) {
            dst.close();
            QFile::remove(part);
            return Msg("Cancelled.");
        }
        const qint64 n = src.read(buf.data(), buf.size());
        if (n < 0 || dst.write(buf.constData(), n) != n) {
            dst.close();
            QFile::remove(part);
            return Msg("Could not copy %1 to %2 (is there enough free space?).").arg(from, to);
        }
        *base_done += n;
        if (progress) progress(*base_done, total, QFileInfo(from).fileName());
    }
    dst.close();
    QFile::remove(to);
    if (!QFile::rename(part, to)) {
        QFile::remove(part);
        return Msg("Could not finish copying %1.").arg(to);
    }
    return {};
}

QStringList GameDirsFromConfig(const QString& config_file) {
    QStringList dirs;
    QFile f(config_file);
    if (!f.open(QIODevice::ReadOnly)) return dirs;
    static const QRegularExpression re(QStringLiteral("^Paths\\\\gamedirs\\\\\\d+\\\\path=(.+)$"));
    for (const QByteArray& raw : f.readAll().split('\n')) {
        const auto m = re.match(QString::fromUtf8(raw).trimmed());
        if (!m.hasMatch()) continue;
        const QString p = m.captured(1);
        if (p == QLatin1String("SDMC") || p == QLatin1String("UserNAND") || p == QLatin1String("SysNAND")) continue; // the emulator's own
        if (QFileInfo(p).isDir() && !dirs.contains(p)) dirs << p;
    }
    return dirs;
}
} // namespace

QList<Source> Detect() {
    QList<Source> out;
    QStringList roots;
#ifdef Q_OS_WIN
    roots << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/../Roaming");
    roots << qEnvironmentVariable("APPDATA");
#else
    roots << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QDir flatpak(QDir::homePath() + QStringLiteral("/.var/app"));
    for (const QFileInfo& app : flatpak.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) roots << app.absoluteFilePath() + QStringLiteral("/data");
#endif
    for (const QString& root : roots) {
        if (root.isEmpty()) continue;
        for (const char* n : kNames) {
            const QString dir = QDir::cleanPath(root + "/" + n);
            if (HasData(dir) && std::none_of(out.begin(), out.end(), [&](const Source& s) { return s.dir == dir; })) out.append({Pretty(n), dir});
        }
    }
    return out;
}

Found Scan(const Source& source, const QString& config_dir) {
    Found f;
    f.source = source;
    const QDir d(source.dir);
    if (QFileInfo(d.filePath("keys/prod.keys")).isFile()) f.keys = d.filePath("keys/prod.keys");
    if (QFileInfo(d.filePath("keys/title.keys")).isFile()) f.titleKeys = d.filePath("keys/title.keys");
    const QString fw = d.filePath("nand/system/Contents/registered");
    const QFileInfoList ncas = QDir(fw).entryInfoList({"*.nca"}, QDir::Files);
    if (!ncas.isEmpty()) {
        f.firmwareDir = fw;
        f.firmwareFiles = static_cast<int>(ncas.size());
        for (const QFileInfo& n : ncas) f.firmwareBytes += n.size();
    }
    const QString mods_dir = d.filePath(QStringLiteral("load/0100152000022000"));
    if (QFileInfo(mods_dir).isDir()) {
        for (const QFileInfo& m : QDir(mods_dir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (m.fileName().endsWith(QLatin1String(".disabled"))) continue;
            f.modNames << m.fileName();
            f.modsBytes += DirBytes(m.absoluteFilePath());
        }
        if (!f.modNames.isEmpty()) f.modsDir = mods_dir;
    }
    // The save: every profile's folder for the title; the one with the newest userdata.dat is this player's.
    const QDir saves(d.filePath("nand/user/save/0000000000000000"));
    for (const QFileInfo& profile : saves.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString dir = profile.absoluteFilePath() + QStringLiteral("/0100152000022000");
        const QFileInfo ud(dir + "/userdata.dat");
        if (ud.isFile() && (f.saveDir.isEmpty() || ud.lastModified() > f.saveTime)) {
            f.saveDir = dir;
            f.saveTime = ud.lastModified();
            f.saveBytes = ud.size();
        }
    }
    // Game files: the folders the emulator's settings list.
    const QString xdg_config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString name = QFileInfo(source.dir).fileName();
    for (const QString& cfg : {config_dir.isEmpty() ? QString() : config_dir + "/qt-config.ini", xdg_config + "/" + name + "/qt-config.ini",
                               source.dir + "/config/qt-config.ini"}) {
        if (cfg.isEmpty() || !QFileInfo(cfg).isFile()) continue;
        f.gameDirs = GameDirsFromConfig(cfg);
        break;
    }
    static const QRegularExpression looks(QStringLiteral("mario.?kart|mk8|0100152000022"), QRegularExpression::CaseInsensitiveOption);
    for (const QString& dir : f.gameDirs) {
        QDirIterator it(dir, {"*.nsp"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString p = it.next();
            if (looks.match(QFileInfo(p).fileName()).hasMatch() && QFileInfo(p).size() > 1'000'000) f.gameCandidates << p;
        }
    }
    return f;
}

GameFiles Classify(const QStringList& candidates, const std::function<Kind(const QString&)>& kind_of) {
    GameFiles g;
    for (const QString& c : candidates) {
        switch (kind_of(c)) {
        case Kind::Base:
            if (g.base.isEmpty()) g.base = c;
            break;
        case Kind::Update:
            if (g.update.isEmpty()) g.update = c;
            break;
        case Kind::Dlc: g.dlc << c; break;
        case Kind::None: break;
        }
    }
    return g;
}

QString ImportKeys(const Found& f, const DataLayout& to) {
    if (f.keys.isEmpty()) return Msg("That emulator has no prod.keys.");
    const auto put = [](const QString& from, const QString& dest) -> QString {
        QDir().mkpath(QFileInfo(dest).absolutePath());
        if (QFileInfo(dest).isFile()) {
            QFile a(from), b(dest);
            if (a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly) && a.readAll() == b.readAll()) return {}; // the same already
            QFile::remove(dest + QStringLiteral(".before-import"));
            QFile::copy(dest, dest + QStringLiteral(".before-import")); // kept, in case the other keys are the wrong ones
            QFile::remove(dest);
        }
        return QFile::copy(from, dest) ? QString{} : Msg("Could not copy %1 to %2 (is there enough free space?).").arg(from, dest);
    };
    if (const QString e = put(f.keys, to.keysFile()); !e.isEmpty()) return e;
    if (!f.titleKeys.isEmpty()) return put(f.titleKeys, QFileInfo(to.keysFile()).absolutePath() + QStringLiteral("/title.keys"));
    return {};
}

QString ImportFirmware(const Found& f, const DataLayout& to, const Progress& progress, const std::atomic<bool>* cancel) {
    if (f.firmwareDir.isEmpty()) return Msg("That emulator has no firmware installed.");
    QDir().mkpath(to.firmwareDir());
    qint64 done = 0;
    for (const QFileInfo& nca : QDir(f.firmwareDir).entryInfoList({"*.nca"}, QDir::Files)) {
        const QString dest = to.firmwareDir() + "/" + nca.fileName();
        if (QFileInfo(dest).isFile() && QFileInfo(dest).size() == nca.size()) { // already there
            done += nca.size();
            continue;
        }
        if (const QString e = CopyFile(nca.absoluteFilePath(), dest, progress, cancel, &done, f.firmwareBytes); !e.isEmpty()) return e;
    }
    return {};
}

QString ImportMods(const Found& f, const DataLayout& to, int* imported, const Progress& progress, const std::atomic<bool>* cancel) {
    if (imported) *imported = 0;
    if (f.modsDir.isEmpty()) return Msg("That emulator has no mods for this game.");
    const QString root = to.dataRoot;
    const QList<ModAddon::ModEntry> have = ModAddon::ListMods(root);
    int index = 0;
    for (const QString& name : f.modNames) {
        if (cancel && cancel->load()) return Msg("Cancelled.");
        if (std::any_of(have.begin(), have.end(), [&](const ModAddon::ModEntry& m) { return m.name == name; })) { // already imported
            ++index;
            continue;
        }
        QString error;
        const bool ok = ModAddon::ImportModFolder(f.modsDir + "/" + name, root, &error, [&](int, int, const QString&) {
            if (progress) progress(index, static_cast<qint64>(f.modNames.size()), name);
            return !(cancel && cancel->load());
        });
        if (ok && imported) ++*imported;
        // A mod that only holds code patches is skipped by the importer with its own reason; that is not a failure of the import.
        if (!ok && cancel && cancel->load()) return Msg("Cancelled.");
        ++index;
    }
    return {};
}

QString ImportSave(const Found& f, const DataLayout& to) {
    if (f.saveDir.isEmpty()) return Msg("No Mario Kart 8 Deluxe save was found in that emulator.");
    const QString dest = to.dataRoot + "/saves/userdata.dat";
    QDir().mkpath(to.dataRoot + "/saves");
    if (QFileInfo(dest).isFile()) {
        const QString backup = dest + ".before-import-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
        if (!QFile::copy(dest, backup)) return Msg("Could not keep a backup of your current save, so nothing was replaced.");
        QFile::remove(dest);
    }
    return QFile::copy(f.saveDir + "/userdata.dat", dest) ? QString{} : Msg("Could not copy %1 to %2 (is there enough free space?).").arg(f.saveDir + "/userdata.dat", dest);
}

QString CopyBig(const QString& from, const QString& to, const Progress& progress, const std::atomic<bool>* cancel) {
    const qint64 size = QFileInfo(from).size();
    if (QFileInfo(to).isFile() && QFileInfo(to).size() == size) return {}; // the same file is in place already
    QDir().mkpath(QFileInfo(to).absolutePath());
    if (Storage::FreeBytes(QFileInfo(to).absolutePath()) < size + 200'000'000)
        return Msg("There is not enough free space for %1 (%2 GB needed).").arg(QFileInfo(from).fileName()).arg(double(size) / 1e9, 0, 'f', 1);
    qint64 done = 0;
    return CopyFile(from, to, progress, cancel, &done, size);
}

} // namespace EmuImport
