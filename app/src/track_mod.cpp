// SPDX-License-Identifier: GPL-3.0-or-later
#include "track_mod.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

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

bool Import(const QString& zip_path, const QString& tracks_dir, const QStringList& known_folders, Imported* out, QString* error,
            const std::function<bool(int, int)>& progress) {
    ZipArchive zip;
    if (!zip.open(zip_path, error)) return false;
    struct Job { const ZipEntry* entry; QString rel; };
    QList<Job> jobs;
    QString folder;
    for (const ZipEntry& e : zip.entries()) {
        if (e.is_directory()) continue;
        const QString rel = RomfsPath(e.name);
        if (rel.isEmpty()) continue;
        jobs.append({&e, rel});
        const QStringList parts = rel.split(QLatin1Char('/'));
        if (parts[0] == QLatin1String("Course") && parts.size() >= 3 && folder.isEmpty() && known_folders.contains(parts[1])) folder = parts[1];
    }
    if (folder.isEmpty()) {
        if (error) *error = QStringLiteral("The zip does not change one of the game's courses (no Course/<course>/ folder).");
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
        if (!zip.extract(*j.entry, QDir(root).filePath(QStringLiteral("romfs/") + j.rel), error)) {
            QDir(root).removeRecursively();
            return false;
        }
        ++done;
    }
    Imported info{slug, QFileInfo(zip_path).completeBaseName(), folder};
    QSaveFile f(InfoPath(tracks_dir, slug));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonObject{{"name", info.name}, {"folder", info.folder}}).toJson());
    if (!f.commit()) return false;
    if (out) *out = info;
    return true;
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
