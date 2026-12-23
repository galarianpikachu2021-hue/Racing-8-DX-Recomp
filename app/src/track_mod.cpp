// SPDX-License-Identifier: GPL-3.0-or-later
#include "track_mod.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QRegularExpression>

#include "ctgp_convert.h"
#include "zip_archive.h"

namespace TrackMod {

namespace {

bool IsDataRoot(const QString& lower) {
    static const QStringList roots = {QStringLiteral("course"), QStringLiteral("audio"), QStringLiteral("mapobj"), QStringLiteral("ui"),
                                      QStringLiteral("racecommon"), QStringLiteral("effect"), QStringLiteral("common")};
    return roots.contains(lower);
}

QString Canonical(const QString& part) {
    static const QStringList names = {QStringLiteral("Course"), QStringLiteral("Audio"), QStringLiteral("MapObj"), QStringLiteral("UI"),
                                      QStringLiteral("RaceCommon"), QStringLiteral("Effect"), QStringLiteral("Common")};
    for (const QString& n : names)
        if (n.compare(part, Qt::CaseInsensitive) == 0) return n;
    return part;
}

QString InfoPath(const QString& tracks_dir, const QString& slug) { return QDir(tracks_dir).filePath(slug + QStringLiteral("/info.json")); }

} // namespace

bool IsArena(const QString& folder) {
    static const QStringList arenas = {QStringLiteral("Bu_BattleStadium"), QStringLiteral("Bu_Sweets"),  QStringLiteral("Bu_Dojo"),
                                       QStringLiteral("Bu_Moon"),          QStringLiteral("B3ds_WuhuTown"), QStringLiteral("Bgc_LuigiMansion"),
                                       QStringLiteral("Bsfc_Battle1"),     QStringLiteral("Bu_DekaLine")};
    return arenas.contains(folder);
}

bool Imported::arena() const { return IsArena(folder); }

QString PicturePath(const QString& folder) { return QStringLiteral("UI/cmn/menu/ym_CoursePict_") + folder + QStringLiteral("_00^u.bntx"); }

QString RomfsPath(const QString& entry_name) {
    const QString p = ZipArchive::safeRelativePath(entry_name);
    if (p.isEmpty()) return {};
    const QStringList parts = p.split(QLatin1Char('/'));
    for (int i = 0; i < parts.size() - 1; ++i) {
        const QString lower = parts[i].toLower();
        if (lower == QLatin1String("exefs")) return {};
        if (lower == QLatin1String("romfs") || IsDataRoot(lower)) {
            QStringList rest = parts.mid(lower == QLatin1String("romfs") ? i + 1 : i);
            if (rest.size() < 2 || !IsDataRoot(rest.first().toLower())) return {};
            rest[0] = Canonical(rest[0]);
            return rest.join(QLatin1Char('/'));
        }
    }
    return {};
}

QString ExtraPath(const QString& rel, const QString& folder, const QString& slug) {
    const QStringList parts = rel.split(QLatin1Char('/'));
    if (parts.size() < 2) return {};
    if (parts[0] == QLatin1String("Course")) {
        if (parts.size() < 3 || parts[1] != folder) return {};
        const QString file = parts.mid(2).join(QLatin1Char('/')); // names kept: the engine serves them for the original's
        return QStringLiteral("Course/") + slug + QLatin1Char('/') + file;
    }
    if (rel.compare(PicturePath(folder), Qt::CaseInsensitive) == 0) return PicturePath(slug);
    if (parts[0] == QLatin1String("MapObj")) return QStringLiteral("Course/") + slug + QLatin1Char('/') + rel; // objects the track ships itself
    if (parts[0] == QLatin1String("Audio") && parts.size() == 4 && parts[1] == QLatin1String("Resource") && parts[2] == QLatin1String("Stream")) {
        const QString file = parts[3]; // pBGM_<anything>_N / _F / _LAP2 .bfstm = this track's music
        if (file.startsWith(QLatin1String("pBGM_"))) {
            for (const QString& suffix : {QStringLiteral("_N.bfstm"), QStringLiteral("_F.bfstm"), QStringLiteral("_LAP2.bfstm")})
                if (file.endsWith(suffix)) return QStringLiteral("Audio/Resource/Stream/pBGM_") + slug + suffix;
        }
    }
    return {};
}

// Use the wrapper enclosing this particular course, even when a zip also
// contains unrelated files. Skip console installation paths and generic wrappers.
QString ImportName(const QString& entry, const QString& zip) {
    const auto parts = ZipArchive::safeRelativePath(entry).split('/');
    static const QRegularExpression wrapper(
        R"(^(?:[0-9a-f]{16}|contents|titles|atmosphere|mods?|load|switch|romfs|sdcard|files|data|release|mk8dx?|yuzu|ryujinx|version [0-9.]+|v[0-9.]+)$)",
        QRegularExpression::CaseInsensitiveOption);
    for (int i = 0; i < parts.size(); ++i) {
        if (parts[i].compare("Course", Qt::CaseInsensitive) != 0) continue;
        for (int j = i - 1; j >= 0; --j) {
            const auto candidate = parts[j].simplified();
            if (!candidate.isEmpty() && candidate != "." && !wrapper.match(candidate).hasMatch() &&
                candidate.compare(parts.value(i + 1), Qt::CaseInsensitive) != 0) return candidate;
        }
        break;
    }
    return QFileInfo(zip).completeBaseName();
}

const QList<QPair<QString, int>>& Tags() {
    static const QList<QPair<QString, int>> tags{{"Wii", 1461}, {"GBA", 1462}, {"DS", 1463},  {"3DS", 1464}, {"N64", 1465},
                                                 {"SNES", 1466}, {"GCN", 1467}, {"Tour", 1468}, {"MKW", 500006}};
    return tags;
}

int TagLabel(const QString& key) {
    for (const auto& t : Tags())
        if (t.first.compare(key, Qt::CaseInsensitive) == 0) return t.second;
    return -1;
}

QString TagOf(const QString& title, QString* rest) {
    // the game's own markers and the series' usual short names for the same consoles
    static const QHash<QString, QString> keys{
        {"WII", "Wii"},   {"GBA", "GBA"},  {"MKSC", "GBA"}, {"DS", "DS"},     {"NDS", "DS"},   {"MKDS", "DS"},  {"3DS", "3DS"},
        {"MK7", "3DS"},   {"N64", "N64"},  {"MK64", "N64"}, {"SNES", "SNES"}, {"SFC", "SNES"}, {"SMK", "SNES"}, {"GCN", "GCN"},
        {"GC", "GCN"},    {"NGC", "GCN"},  {"MKDD", "GCN"}, {"TOUR", "Tour"}, {"MKT", "Tour"}, {"MKW", "MKW"}};
    static const QRegularExpression token(R"((?<![\w'])(3DS|NDS|MKDS|DS|MKW|GCN|NGC|GC|MKDD|SNES|SFC|SMK|GBA|MKSC|N64|MK64|MK7|MKT|Wii|Tour)(?![\w']))",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression separators(R"(^[\s\[\]()\-:|]+|[\s\[\]()\-:|]+$)");
    auto matches = token.globalMatch(title);
    while (matches.hasNext()) {
        const auto match = matches.next();
        const QString key = keys.value(match.captured().toUpper());
        if (key == QLatin1String("Tour") && match.capturedStart() > 1) continue; // "Tour" inside a name is a word
        QString left = title;
        left.remove(match.capturedStart(), match.capturedLength());
        left.remove(QStringLiteral("[]")).remove(QStringLiteral("()")).remove(separators);
        left = left.simplified();
        if (left.isEmpty()) continue;
        if (rest) *rest = left;
        return key;
    }
    if (rest) *rest = title.simplified();
    return {};
}

QString DetectTag(const QString& romfs_dir, const QString& name) {
    QString plain;
    if (QString tag = TagOf(name, &plain); !tag.isEmpty()) return tag;
    // a mod that renames its course in the game's texts: "<tag> <its name>" in one of its message files
    const QString wanted = plain.toCaseFolded();
    QDirIterator langs(QDir(romfs_dir).filePath(QStringLiteral("UI")), {QStringLiteral("message.sarc")}, QDir::Files,
                       QDirIterator::Subdirectories);
    while (langs.hasNext()) {
        QFile f(langs.next());
        CtgpConvert::Sarc sarc;
        if (!f.open(QIODevice::ReadOnly) || !sarc.read(f.readAll())) continue;
        for (auto it = sarc.files.constBegin(); it != sarc.files.constEnd(); ++it) {
            CtgpConvert::Msbt msbt;
            if (!it.key().endsWith(QLatin1String(".msbt")) || !msbt.read(it.value())) continue;
            for (const QByteArray& raw : msbt.strings) {
                if (raw.size() > 160) continue;
                QString text = QString::fromUtf16(reinterpret_cast<const char16_t*>(raw.constData()), raw.size() / 2);
                text.truncate(text.indexOf(QChar(0)) < 0 ? text.size() : text.indexOf(QChar(0)));
                QString left;
                const QString tag = TagOf(text, &left);
                if (!tag.isEmpty() && !wanted.isEmpty() && left.toCaseFolded() == wanted) return tag;
            }
        }
    }
    return {};
}

namespace {
/// One file of a track download (zip entry or file of a folder).
struct Source {
    QString name;  ///< path inside the download, '/'-separated
    qint64 size = 0;
    std::function<bool(const QString& dest, QString* error)> write;
};

bool ImportFrom(const QList<Source>& files, const QString& source_path, const QString& name_override, const QString& tracks_dir,
                const QStringList& known_folders, Imported* out, QString* error, const std::function<bool(int, int)>& progress) {
    struct Job { const Source* src; QString rel; };
    QList<Job> jobs;
    const Source* preview = nullptr;
    QString previewName;
    QString folder, displayName;
    for (const Source& e : files) {
        const QString file = QFileInfo(e.name).fileName().toLower();
        if (!preview && e.size <= 16 * 1024 * 1024 &&
            (file == "preview.png" || file == "preview.jpg" || file == "preview.jpeg" || file == "preview.webp")) {
            preview = &e;
            previewName = file;
            continue;
        }
        const QString rel = RomfsPath(e.name);
        if (rel.isEmpty()) continue;
        jobs.append({&e, rel});
        const QStringList parts = rel.split(QLatin1Char('/'));
        if (parts[0] == QLatin1String("Course") && parts.size() >= 3 && folder.isEmpty() && known_folders.contains(parts[1])) {
            folder = parts[1];
            displayName = name_override.isEmpty() ? ImportName(e.name, source_path) : name_override;
        }
    }
    if (folder.isEmpty()) {
        if (error) *error = QStringLiteral("The mod does not change one of the game's courses (no Course/<course>/ folder).");
        return false;
    }
    QDir().mkpath(tracks_dir);
    int n = 0;
    QString slug;
    do slug = QStringLiteral("MT_%1").arg(n++, 2, 10, QLatin1Char('0'));
    while (QFileInfo::exists(QDir(tracks_dir).filePath(slug)));
    const QString root = QDir(tracks_dir).filePath(slug);
    int done = 0;
    for (const Job& j : jobs) {
        if (progress && !progress(done, static_cast<int>(jobs.size()))) {
            QDir(root).removeRecursively();
            if (error) *error = QStringLiteral("Cancelled");
            return false;
        }
        if (!j.src->write(QDir(root).filePath(QStringLiteral("romfs/") + j.rel), error)) {
            QDir(root).removeRecursively();
            return false;
        }
        ++done;
    }
    if (preview && !preview->write(QDir(root).filePath(previewName), error)) {
        QDir(root).removeRecursively();
        return false;
    }
    Imported info{slug, displayName, folder};
    info.tag = DetectTag(QDir(root).filePath(QStringLiteral("romfs")), displayName);
    if (info.tag.isEmpty()) info.tag = TagOf(QFileInfo(source_path).completeBaseName());
    QSaveFile f(InfoPath(tracks_dir, slug));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonObject{{"name", info.name}, {"folder", info.folder}, {"tag", info.tag}}).toJson());
    if (!f.commit()) return false;
    if (out) *out = info;
    return true;
}
} // namespace

bool Import(const QString& zip_path, const QString& tracks_dir, const QStringList& known_folders, Imported* out, QString* error,
            const std::function<bool(int, int)>& progress) {
    ZipArchive zip;
    if (!zip.open(zip_path, error)) return false;
    QList<Source> files;
    for (const ZipEntry& e : zip.entries()) {
        if (e.is_directory()) continue;
        const ZipEntry* entry = &e;
        files.append({e.name, static_cast<qint64>(e.size), [&zip, entry](const QString& dest, QString* err) { return zip.extract(*entry, dest, err); }});
    }
    return ImportFrom(files, zip_path, {}, tracks_dir, known_folders, out, error, progress);
}

bool ImportFolder(const QString& dir, const QString& name, const QString& tracks_dir, const QStringList& known_folders, Imported* out, QString* error) {
    QList<Source> files;
    QDirIterator it(dir, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        files.append({QDir(dir).relativeFilePath(file), QFileInfo(file).size(), [file](const QString& dest, QString* err) {
                          QDir().mkpath(QFileInfo(dest).absolutePath());
                          QFile::remove(dest);
                          if (QFile::copy(file, dest)) return true;
                          if (err) *err = QStringLiteral("cannot copy %1").arg(file);
                          return false;
                      }});
    }
    return ImportFrom(files, dir, name, tracks_dir, known_folders, out, error, {});
}

QList<Imported> List(const QString& tracks_dir) {
    QList<Imported> list;
    if (tracks_dir.isEmpty()) return list; // QDir("") would be the current folder
    for (const QString& slug : QDir(tracks_dir).entryList({QStringLiteral("MT_*")}, QDir::Dirs, QDir::Name)) {
        QFile f(InfoPath(tracks_dir, slug));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        if (o.value(QStringLiteral("folder")).toString().isEmpty()) continue;
        Imported t{slug, o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("folder")).toString()};
        // older imports have no "tag": found from the name (the message files are read at import only)
        t.tag = o.contains(QStringLiteral("tag")) ? o.value(QStringLiteral("tag")).toString() : TagOf(t.name);
        QDirIterator pics(QDir(tracks_dir).filePath(slug + QStringLiteral("/romfs/UI/cmn/menu")), {QStringLiteral("*.bntx")}, QDir::Files);
        while (pics.hasNext() && !t.own_picture)
            t.own_picture = QFileInfo(pics.next()).fileName().compare(QFileInfo(PicturePath(t.folder)).fileName(), Qt::CaseInsensitive) == 0;
        list.append(t);
    }
    return list;
}

bool Remove(const QString& tracks_dir, const QString& slug) {
    if (!slug.startsWith(QLatin1String("MT_")) || slug.contains(QLatin1Char('/'))) return false;
    return QDir(QDir(tracks_dir).filePath(slug)).removeRecursively();
}

bool SyncMods(const QString& tracks_dir, const QString& mods_dir, const QJsonObject& settings, QString* error) {
    const QJsonObject chosen = settings.value(QStringLiteral("track_mods")).toObject();
    const QList<Imported> list = List(tracks_dir);
    // stale folders first (removed or switched off)
    for (const QString& dir : QDir(mods_dir).entryList({QStringLiteral("More track - MT_*")}, QDir::Dirs)) {
        const QString slug = dir.mid(13);
        bool keep = false;
        for (const Imported& t : list)
            if (t.slug == slug && chosen.value(slug).toObject().value(QStringLiteral("on")).toBool(true)) keep = true;
        if (!keep) QDir(QDir(mods_dir).filePath(dir)).removeRecursively();
    }
    for (const Imported& t : list) {
        const QJsonObject c = chosen.value(t.slug).toObject();
        if (!c.value(QStringLiteral("on")).toBool(true)) continue;
        const bool replace = c.value(QStringLiteral("mode")).toString() == QLatin1String("replace");
        const QString target = QDir(mods_dir).filePath(QStringLiteral("More track - ") + t.slug);
        QDir(target).removeRecursively();
        const QString src_root = QDir(tracks_dir).filePath(t.slug + QStringLiteral("/romfs"));
        QDirIterator it(src_root, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString src = it.next();
            const QString rel = QDir(src_root).relativeFilePath(src);
            const QString dest_rel = replace ? rel : ExtraPath(rel, t.folder, t.slug);
            if (dest_rel.isEmpty()) continue;
            const QString dest = QDir(target).filePath(QStringLiteral("romfs/") + dest_rel);
            QDir().mkpath(QFileInfo(dest).absolutePath());
#ifdef Q_OS_WIN
            const bool linked = QFile::copy(src, dest); // QFile::link makes .lnk shortcuts there
#else
            const bool linked = QFile::link(src, dest) || QFile::copy(src, dest);
#endif
            if (!linked) {
                if (error) *error = QStringLiteral("Cannot write ") + dest;
                return false;
            }
        }
    }
    return true;
}

} // namespace TrackMod
