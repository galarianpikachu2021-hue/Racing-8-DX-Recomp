// SPDX-License-Identifier: GPL-3.0-or-later
#include "setup_paths.h"
#include "build_runner.h"

#include <QCoreApplication>
#include <filesystem>
#include <utility>
#include <QDir>
#include <QSet>
#include <QDirIterator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include "storage.h"
#include "zip_archive.h"

DataLayout DataLayout::FromRoots(const QString& data, const QString& cache) { return {data, cache}; }

void DataLayout::ApplyRecompLauncherData() {
    const QString root = QDir::cleanPath(QDir::fromNativeSeparators(qEnvironmentVariable("RECOMPLAUNCHER_DATA")));
    if (root.isEmpty() || root == QLatin1String(".")) return;
    for (const auto& [var, sub] : {std::pair{"XDG_DATA_HOME", "/data"}, std::pair{"XDG_CONFIG_HOME", "/config"}, std::pair{"XDG_CACHE_HOME", "/cache"}}) {
        QDir().mkpath(root + QLatin1String(sub));
        qputenv(var, (root + QLatin1String(sub)).toUtf8());
    }
}

QString DataLayout::PortableRoot() { return QDir::cleanPath(QCoreApplication::applicationDirPath() + "/userdata"); }

QString DataLayout::ConfigRoot() {
#ifdef Q_OS_WIN
    if (const QString v = qEnvironmentVariable("XDG_CONFIG_HOME"); !v.isEmpty()) return v + "/kartrecomp";
    return PortableRoot() + "/config/kartrecomp";
#else
    const QString v = qEnvironmentVariable("XDG_CONFIG_HOME");
    return (v.isEmpty() ? QDir::homePath() + "/.config" : v) + "/kartrecomp";
#endif
}

DataLayout DataLayout::Default() {
    const DataLayout layout = Storage::LayoutFor(Storage::Chosen());
    // The first time a data folder is looked at, the earlier layout's engine folders are moved into system/ (cheap checks after that).
    static QSet<QString> migrated;
    if (!migrated.contains(layout.dataRoot)) {
        migrated.insert(layout.dataRoot);
        layout.migrateLegacy();
    }
    return layout;
}

DataLayout DataLayout::Standard() {
#ifdef Q_OS_WIN
    // Windows is portable: everything the launcher and the game write (the built game, saves, mods, logs) sits in a "userdata" folder
    // next to kartrecomp.exe, so the folder can be moved, copied or zipped as it is. XDG_* variables still override (tests).
    const auto root = [](const char* env, const QString& fallback) {
        const QString v = qEnvironmentVariable(env);
        return (v.isEmpty() ? fallback : v) + "/kartrecomp";
    };
    return {root("XDG_DATA_HOME", PortableRoot() + "/data"), root("XDG_CACHE_HOME", PortableRoot() + "/cache")};
#else
    const auto root = [](const char* env, const QString& fallback) {
        const QString v = qEnvironmentVariable(env);
        return (v.isEmpty() ? fallback : v) + "/kartrecomp";
    };
    const QString home = QDir::homePath();
    return {root("XDG_DATA_HOME", home + "/.local/share"), root("XDG_CACHE_HOME", home + "/.cache")};
#endif
}

BuilderPaths BuilderPaths::Detect() {
    BuilderPaths p;
    const QString app = QCoreApplication::applicationDirPath();
    // Installed: <root>/{bin/kartrecomp, engine/, tools/, toolchain/, data/}; AppImage: the same under usr/. A source checkout has them
    // under local/ and data/ beside build/app/kartrecomp.
    const QStringList roots = {app, QDir::cleanPath(app + "/.."), QDir::cleanPath(app + "/../lib/kartrecomp"), QDir::cleanPath(app + "/../..")};
    const auto pick = [&](const char* env, QStringList rel) {
        if (const QString v = qEnvironmentVariable(env); !v.isEmpty()) return v;
#ifdef Q_OS_WIN
        for (QString& x : rel)
            if (!x.endsWith(".txt") && !x.contains("toolchain")) x += ".exe";
#endif
        for (const QString& r : roots)
            for (const QString& x : rel)
                if (QFileInfo::exists(r + "/" + x)) return QDir::cleanPath(r + "/" + x);
        return QString();
    };
    p.exporter = pick("KARTRECOMP_EXPORTER", {"tools/kartrecomp-export", "bin/kartrecomp-export", "engine/kartrecomp-export", "kartrecomp-export"});
    p.engine = pick("KARTRECOMP_ENGINE", {"bin/mk8d-engine", "engine/mk8d-engine", "local/game/mk8d-engine"});
    p.toolchain = pick("KARTRECOMP_TOOLCHAIN", {"toolchain", "local/toolchain"});
    p.hotList = pick("KARTRECOMP_HOT_LIST", {"data/mk8d-3.0.4/hot_blocks.txt"});
    if (!p.engine.isEmpty()) {
        QFile v(QFileInfo(p.engine).absolutePath() + "/ENGINE_VERSION");
        if (v.open(QIODevice::ReadOnly)) p.engineVersion = QString::fromUtf8(v.readAll()).trimmed();
    }
    return p;
}

bool BuilderPaths::complete(QString* missing) const {
    const std::pair<const char*, QString> parts[] = {{"exporter", exporter}, {"engine", engine}, {"toolchain", toolchain}, {"hot block list", hotList}};
    for (const auto& [name, path] : parts) {
        if (path.isEmpty() || !QFileInfo::exists(path)) {
            if (missing) *missing = QCoreApplication::translate("Messages", "The %1 is missing (%2). Reinstall the launcher: unzip the whole download and run kartrecomp.exe from inside that folder, with its tools, engine and toolchain folders beside it.")
                                        .arg(name, path.isEmpty() ? QCoreApplication::translate("Messages", "not found next to %1").arg(QCoreApplication::applicationDirPath()) : path);
            return false;
        }
    }
    return true;
}

namespace {
// move=true: the NSPs are big (13 GB), so they are moved into the data folder, not copied or linked; a link would break the moment the
// user moves or deletes their original. The launcher warns before it does this. Small files (keys) are copied.
bool PlaceFile(const QString& from, const QString& to, bool move, QString* error, bool keep = false) {
    const QFileInfo src(from);
    if (move && !src.isFile() && QFileInfo(to).isFile()) return true; // moved by an earlier build; the installed copy is the game file
    if (!src.isFile()) {
        *error = QCoreApplication::translate("Messages", "%1 was not found.").arg(from);
        return false;
    }
    if (QFileInfo(to).exists() && QFileInfo(to).canonicalFilePath() == src.canonicalFilePath()) return true; // already in place
    QDir().mkpath(QFileInfo(to).absolutePath());
    QFile::remove(to);
    if (move && keep) { // the player's file stays where it is: a hard link when both are on one disk (no second 12 GB), else a copy
        std::error_code ec;
        std::filesystem::create_hard_link(from.toStdString(), to.toStdString(), ec);
        if (!ec) return true;
        if (QFile::copy(from, to)) return true;
        QFile::remove(to);
        *error = QCoreApplication::translate("Messages", "Could not copy %1 to %2 (is there enough free space?).").arg(from, to);
        return false;
    }
    if (move && QFile::rename(from, to)) return true;
    if (QFile::copy(from, to)) {
        if (move) QFile::remove(from);
        return true;
    }
    QFile::remove(to); // never leave half a file behind
    *error = (move ? QCoreApplication::translate("Messages", "Could not move %1 to %2 (is there enough free space?).")
                    : QCoreApplication::translate("Messages", "Could not copy %1 to %2 (is there enough free space?).")).arg(from, to);
    return false;
}
} // namespace

namespace {
QString DecryptedValue(const DataLayout& l, const char* key) {
    QFile f(l.decryptedFile());
    if (!f.open(QIODevice::ReadOnly)) return {};
    for (const QByteArray& line : f.readAll().split('\n'))
        if (line.startsWith(QByteArray(key) + "=")) return QString::fromUtf8(line.mid(qstrlen(key) + 1)).trimmed();
    return {};
}
} // namespace

QString DataLayout::decryptedExefs() const { return DecryptedValue(*this, "exefs"); }
QString DataLayout::decryptedRomfs() const { return DecryptedValue(*this, "romfs"); }

QStringList DataLayout::contentArgs() const {
    if (decrypted()) return {QDir(decryptedExefs()).filePath("main")};
    return {"--content-base", base(), "--content-update", update()};
}

void DataLayout::addContentEnv(QProcessEnvironment& env) const {
    if (!decrypted()) return;
    env.insert("KARTRECOMP_DECRYPTED", "1");
    env.insert("KARTRECOMP_ROMFS_DIR", decryptedRomfs());
}

// Firmware: every .nca of a folder, or of a zip, flat into the registered folder. "" or the reason it failed.
QString InstallFirmware(const QString& firmware, const DataLayout& l) {
    SetupInputs in;
    in.firmware = firmware;
    QString error;
    // Already installed (the page shows the installed folder when its own settings are gone): clearing it first would delete the input.
    if (QFileInfo(in.firmware).isDir() && QDir(in.firmware).canonicalPath() == QDir(l.firmwareDir()).canonicalPath()) return {};
    QDir(l.firmwareDir()).removeRecursively();
    QDir().mkpath(l.firmwareDir());
    if (QFileInfo(in.firmware).isDir()) {
        QDirIterator it(in.firmware, {"*.nca"}, QDir::Files, QDirIterator::Subdirectories);
        int n = 0;
        while (it.hasNext()) {
            it.next();
            if (!QFile::copy(it.filePath(), l.firmwareDir() + "/" + it.fileName())) return QCoreApplication::translate("Messages", "Could not copy the firmware file %1.").arg(it.fileName());
            ++n;
        }
        if (n == 0) return QCoreApplication::translate("Messages", "The firmware folder holds no .nca files.");
    } else {
        ZipArchive zip;
        if (!zip.open(in.firmware, &error)) return QCoreApplication::translate("Messages", "Cannot open the firmware zip: %1").arg(error);
        int n = 0;
        for (const ZipEntry& e : zip.entries()) {
            if (e.is_directory() || !e.name.endsWith(".nca", Qt::CaseInsensitive)) continue;
            if (!zip.extract(e, l.firmwareDir() + "/" + QFileInfo(e.name).fileName(), &error)) return QCoreApplication::translate("Messages", "Cannot unpack the firmware: %1").arg(error);
            ++n;
        }
        if (n == 0) return QCoreApplication::translate("Messages", "The firmware zip holds no .nca files.");
    }
    return {};
}

QString InstallInputs(const SetupInputs& in, const DataLayout& l) {
    QString error;
    if (in.decrypted()) {
        // Used in place: the data is about 12 GB of files the user keeps where they are.
        QDir().mkpath(l.content());
        QFile f(l.decryptedFile());
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return QCoreApplication::translate("Messages", "Cannot write %1.").arg(l.decryptedFile());
        f.write("exefs=" + QFileInfo(in.exefs).absoluteFilePath().toUtf8() + "\nromfs=" + QFileInfo(in.romfs).absoluteFilePath().toUtf8() + "\n");
        f.close();
        // Optional in this mode: with keys and firmware the game has its Mii data.
        if (!in.keys.isEmpty() && !PlaceFile(in.keys, l.keysFile(), false, &error)) return error;
        if (!in.firmware.isEmpty()) return InstallFirmware(in.firmware, l);
        return {};
    }
    QFile::remove(l.decryptedFile());
    if (!PlaceFile(in.base, l.base(), true, &error, in.keepOriginals) || !PlaceFile(in.update, l.update(), true, &error, in.keepOriginals) ||
        !PlaceFile(in.keys, l.keysFile(), false, &error))
        return error;
    // title.keys beside prod.keys, when the user has one
    const QString title = QFileInfo(in.keys).absolutePath() + "/title.keys";
    if (QFileInfo(title).isFile() && !PlaceFile(title, QFileInfo(l.keysFile()).absolutePath() + "/title.keys", false, &error)) return error;
    // DLC files already in the folder (moved there by an earlier build) stay; anything the user dropped from the list goes
    QSet<QString> wanted;
    for (const QString& dlc : in.dlc) wanted.insert(QFileInfo(dlc).fileName());
    for (const QFileInfo& old : QDir(l.dlcDir()).entryInfoList(QDir::Files))
        if (!wanted.contains(old.fileName())) QFile::remove(old.absoluteFilePath());
    for (const QString& dlc : in.dlc)
        if (!PlaceFile(dlc, l.dlcDir() + "/" + QFileInfo(dlc).fileName(), true, &error, in.keepOriginals)) return error;
    return InstallFirmware(in.firmware, l);
}

bool IsBuilt(const DataLayout& l, const QString& engineVersion) {
    return !engineVersion.isEmpty() && BuiltForVersion(l) == engineVersion;
}

QString BuiltForVersion(const DataLayout& l) {
    if (!QFileInfo::exists(l.moduleDir() + "/" + BuildRunner::ModuleFileName("image"))) return {};
    QFile f(l.moduleDir() + "/module.json");
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("engineVersion")).toString();
}

void DataLayout::migrateLegacy() const {
    const QDir root(dataRoot);
    for (const char* name : {"nand", "sdmc", "dump", "tas", "amiibo", "crash_dumps", "play_time", "icons", "themes", "recomp", "mods-none"}) {
        const QString old = root.filePath(QLatin1String(name)), fresh = systemDir() + "/" + QLatin1String(name);
        if (!QFileInfo::exists(old) || QFileInfo::exists(fresh)) continue;
        QDir().mkpath(systemDir());
        QDir().rename(old, fresh); // a failure leaves the old folder; the engine makes a new one beside it
    }
    for (const char* name : {"load", "config"}) { // empty leftovers
        const QString dir = root.filePath(QLatin1String(name));
        if (QFileInfo(dir).isDir() && QDir(dir).isEmpty()) QDir().rmdir(dir);
    }
}

QString DataLayout::installedKeys() const { return QFileInfo(keysFile()).isFile() ? keysFile() : QString(); }

QString DataLayout::installedFirmware() const {
    return QDir(firmwareDir()).entryList({"*.nca"}, QDir::Files).isEmpty() ? QString() : firmwareDir();
}

QStringList DataLayout::installedDlc() const {
    QStringList out;
    for (const QString& f : QDir(dlcDir()).entryList({"*.nsp"}, QDir::Files, QDir::Name)) out << dlcDir() + "/" + f;
    return out;
}
