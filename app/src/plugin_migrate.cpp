// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin_migrate.h"

#include "char_mod.h"
#include "kart_mod.h"
#include "plugin.h"
#include "track_mod.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <filesystem>

namespace PluginMigrate {
namespace {
namespace fs = std::filesystem;

const QString kId = QStringLiteral("more-than-ctgp");
/// In the folder of an entry made by MoveIn: the name of its original. Slugs are reused, so the record's list alone is not enough.
const QString kOrigin = QStringLiteral(".origin");

bool Fail(QString* error, const QString& message) {
    if (error) *error = message;
    return false;
}
QString KindDir(const QString& config_dir, Kind kind) {
    const QDir d(DataDir(config_dir));
    switch (kind) {
    case Kind::Kart: return d.filePath(QStringLiteral("karts"));
    case Kind::Character: return d.filePath(QStringLiteral("characters"));
    case Kind::Track: return d.filePath(QStringLiteral("tracks"));
    case Kind::None: break;
    }
    return {};
}
QString KindKey(Kind kind) {
    switch (kind) {
    case Kind::Kart: return QStringLiteral("kart");
    case Kind::Character: return QStringLiteral("character");
    case Kind::Track: return QStringLiteral("track");
    case Kind::None: break;
    }
    return {};
}
QString SettingsKey(Kind kind) {
    switch (kind) {
    case Kind::Kart: return QStringLiteral("kart_mods");
    case Kind::Character: return QStringLiteral("char_mods");
    case Kind::Track: return QStringLiteral("track_mods");
    case Kind::None: break;
    }
    return {};
}
QString OriginalsDir(const QString& config_dir) { return QDir(DataDir(config_dir)).filePath(QStringLiteral(".originals")); }

/// .originals/<name>.json: {"kind": "kart", "slugs": [...]}
QJsonObject ReadRecord(const QString& config_dir, const QString& name) {
    QFile f(QDir(OriginalsDir(config_dir)).filePath(name + QStringLiteral(".json")));
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool OnInPlugin(const QJsonObject& settings, Kind kind, const QString& slug) {
    const QJsonValue v = settings.value(SettingsKey(kind)).toObject().value(slug);
    if (kind == Kind::Kart) return v.toInt() != 0;
    return v.toObject().value(QStringLiteral("on")).toBool(true);
}

bool RemoveEntry(const QString& config_dir, Kind kind, const QString& slug) {
    const QString dir = KindDir(config_dir, kind);
    switch (kind) {
    case Kind::Kart:
        return QRegularExpression(QStringLiteral("^MK_[0-9]{2,6}$")).match(slug).hasMatch() && QDir(QDir(dir).filePath(slug)).removeRecursively();
    case Kind::Character: return CharMod::Remove(dir, slug);
    case Kind::Track: return TrackMod::Remove(dir, slug);
    case Kind::None: break;
    }
    return false;
}

fs::path Path(const QString& s) { return fs::path(s.toStdU16String()); }

/// A file or a whole folder, hidden files and links included.
bool Copy(const QString& from, const QString& to, QString* error) {
    std::error_code ec;
    fs::copy(Path(from), Path(to), fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    return !ec || Fail(error, QStringLiteral("Cannot copy %1: %2").arg(from, QString::fromStdString(ec.message())));
}

/// Everything below `from` is below `to` too, files with the same size.
bool Complete(const QString& from, const QString& to) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(Path(from), ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path dest = Path(to) / it->path().lexically_relative(Path(from));
        if (!fs::exists(fs::symlink_status(dest, ec))) return false;
        if (fs::is_regular_file(it->symlink_status()) && fs::file_size(dest, ec) != it->file_size(ec)) return false;
    }
    return !ec;
}

/// Renames a folder; to another drive it is copied, and `from` is only removed once the copy is complete.
bool MoveDir(const QString& from, const QString& to, QString* error) {
    if (QFileInfo::exists(to)) return Fail(error, QStringLiteral("%1 is there already.").arg(to));
    if (QDir().rename(from, to)) return true;
    if (!Copy(from, to, error) || !Complete(from, to)) {
        QDir(to).removeRecursively();
        return Fail(error, QStringLiteral("Cannot move %1.").arg(from));
    }
    QDir(from).removeRecursively();
    return true;
}

/// Whether the entry `slug` is still the one made from `original` (not removed, its slug then given to another).
/// An entry with no .origin at all was moved in by an earlier build (before the marker): it is the record's when it is not newer
/// than the record (made with it, not a later import that reused the slug), and gets its marker then.
bool MadeFrom(const QString& config_dir, Kind kind, const QString& slug, const QString& original) {
    if (slug.isEmpty()) return false;
    const QString entry = QDir(KindDir(config_dir, kind)).filePath(slug);
    QFile f(QDir(entry).filePath(kOrigin));
    if (f.open(QIODevice::ReadOnly)) return QString::fromUtf8(f.readAll()) == original;
    const QFileInfo dir(entry), record(QDir(OriginalsDir(config_dir)).filePath(original + QStringLiteral(".json")));
    if (!dir.isDir() || !record.exists() || dir.lastModified() > record.lastModified().addSecs(60)) return false;
    if (f.open(QIODevice::WriteOnly)) f.write(original.toUtf8());
    return true;
}

QString FreeName(const QString& mods_dir, QString name) {
    name.replace(QLatin1Char('/'), QLatin1Char('_'));
    name = name.trimmed();
    if (name.isEmpty() || name.startsWith(QLatin1Char('.'))) name = QStringLiteral("Mod ") + name;
    const QString base = name;
    for (int i = 2; QFileInfo::exists(QDir(mods_dir).filePath(name)) || QFileInfo::exists(QDir(mods_dir).filePath(name + QStringLiteral(".disabled"))); ++i)
        name = QStringLiteral("%1 (%2)").arg(base).arg(i);
    return name;
}
} // namespace

QString DataDir(const QString& config_dir) { return QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp")); }

QStringList CourseFolders(const QString& mods_dir) {
    QStringList folders;
    QFile tf(QDir(mods_dir).filePath(QStringLiteral("CTGP DX Cups/ctgp_tables.txt")));
    if (tf.open(QIODevice::ReadOnly))
        for (const QByteArray& line : tf.readAll().split('\n'))
            if (line.startsWith("course ")) folders << QString::fromUtf8(line.split(' ').value(2)).trimmed();
    return folders;
}

Kind Classify(const QString& mod_dir, const QStringList& course_folders) {
    const QString romfs = QDir(mod_dir).filePath(QStringLiteral("romfs"));
    if (!QFileInfo(romfs).isDir()) return Kind::None;
    static const QRegularExpression body(QStringLiteral("^Kart/Body/Body[KBV]_[A-Za-z0-9_]+\\.szs$"));
    static const QRegularExpression part(QStringLiteral("^Kart/(Tire|TireTex|Wing|WingTex)/[A-Za-z0-9_]+\\.szs$"));
    int bodies = 0, parts = 0;
    bool driver = false;
    QSet<QString> courses;
    QDirIterator it(romfs, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString rel = QDir(romfs).relativeFilePath(it.next());
        if (body.match(rel).hasMatch()) ++bodies;
        if (part.match(rel).hasMatch()) ++parts;
        if (rel.startsWith(QLatin1String("Driver/")) && !CharMod::DriverOf(rel).isEmpty()) driver = true;
        const QStringList p = rel.split(QLatin1Char('/'));
        if (p.size() >= 3 && p[0] == QLatin1String("Course") && course_folders.contains(p[1])) courses.insert(p[1]);
    }
    if (driver) return Kind::Character;
    if (bodies == 1 && courses.isEmpty()) return Kind::Kart;
    if (bodies == 0 && parts > 0 && courses.isEmpty()) return Kind::Kart; // tires / gliders: the Karts page too
    if (courses.size() == 1 && bodies == 0) return Kind::Track;
    return Kind::None;
}

QString KindName(Kind kind) {
    switch (kind) {
    case Kind::Kart: return QStringLiteral("Kart");
    case Kind::Character: return QStringLiteral("Character");
    case Kind::Track: return QStringLiteral("Track");
    case Kind::None: break;
    }
    return {};
}

bool MoveIn(const QString& mod_dir, bool enabled, const QString& config_dir, const QStringList& course_folders, QStringList* slugs,
            QString* error) {
    const Kind kind = Classify(mod_dir, course_folders);
    if (kind == Kind::None) return Fail(error, QStringLiteral("This mod is not a kart, character or single-track mod."));
    QString name = QFileInfo(mod_dir).fileName();
    if (name.endsWith(QLatin1String(".disabled"))) name.chop(9);
    const QString originals = OriginalsDir(config_dir);
    if (QFileInfo::exists(QDir(originals).filePath(name))) return Fail(error, QStringLiteral("A mod named \"%1\" was already moved into the plugin.").arg(name));
    const QString dir = KindDir(config_dir, kind);
    QStringList made;
    if (kind == Kind::Kart) {
        QStringList slugs_made;
        if (!KartMod::ImportFolder(mod_dir, dir, name, &slugs_made, error)) return false;
        made << slugs_made;
    } else if (kind == Kind::Track) {
        TrackMod::Imported t;
        if (!TrackMod::ImportFolder(mod_dir, name, dir, course_folders, &t, error)) return false;
        made << t.slug;
    } else {
        QList<CharMod::Imported> added;
        if (!CharMod::ImportAll(mod_dir, dir, &added, error)) {
            for (const auto& c : added) CharMod::Remove(dir, c.slug); // the ones before the failing one
            return false;
        }
        for (const auto& c : added) made << c.slug;
        if (made.isEmpty()) return Fail(error, QStringLiteral("No character found in the mod."));
    }
    const QJsonObject before = Plugin::LoadSettings(config_dir, kId);
    bool settings_saved = false;
    const auto undo = [&] {
        for (const QString& s : made) RemoveEntry(config_dir, kind, s);
        if (settings_saved) Plugin::SaveSettings(config_dir, kId, before);
    };
    for (const QString& s : made) {
        QFile marker(QDir(dir).filePath(s + QLatin1Char('/') + kOrigin));
        if (!marker.open(QIODevice::WriteOnly) || marker.write(name.toUtf8()) < 0 || !marker.flush()) {
            undo();
            return Fail(error, QStringLiteral("Cannot save the moved mod's record."));
        }
    }
    // the plugin's settings: keep what the mod did in the Mods tab
    QJsonObject settings = before;
    QJsonObject group = settings.value(SettingsKey(kind)).toObject();
    for (const QString& s : made) {
        if (kind == Kind::Kart) group.insert(s, enabled ? 1 : 0);
        else if (!enabled) {
            QJsonObject o = group.value(s).toObject();
            o.insert(QStringLiteral("on"), false);
            group.insert(s, o);
        }
    }
    settings.insert(SettingsKey(kind), group);
    if (!Plugin::SaveSettings(config_dir, kId, settings)) {
        undo();
        return Fail(error, QStringLiteral("Cannot save the plugin's settings."));
    }
    settings_saved = true;
    // keep the original folder (moved, not copied) and which entries came from it
    if (!QDir().mkpath(originals)) {
        undo();
        return Fail(error, QStringLiteral("Cannot create %1").arg(originals));
    }
    QSaveFile rec(QDir(originals).filePath(name + QStringLiteral(".json")));
    const QByteArray json = QJsonDocument(QJsonObject{{QStringLiteral("kind"), KindKey(kind)}, {QStringLiteral("slugs"), QJsonArray::fromStringList(made)}}).toJson();
    if (!rec.open(QIODevice::WriteOnly) || rec.write(json) != json.size() || !rec.commit()) {
        undo();
        return Fail(error, QStringLiteral("Cannot save the moved mod's record."));
    }
    if (!MoveDir(mod_dir, QDir(originals).filePath(name), error)) {
        QFile::remove(QDir(originals).filePath(name + QStringLiteral(".json")));
        undo();
        return false;
    }
    if (slugs) *slugs = made;
    return true;
}

QList<Entry> Library(const QString& config_dir) {
    // which entries came from a moved mod
    QHash<QString, QString> from; // "<kind>/<slug>" -> original name
    QList<Entry> originals;
    for (const QFileInfo& fi : QDir(OriginalsDir(config_dir)).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        const QString name = fi.completeBaseName();
        if (!QFileInfo(QDir(OriginalsDir(config_dir)).filePath(name)).isDir()) continue;
        const QJsonObject o = ReadRecord(config_dir, name);
        for (const Kind kind : {Kind::Kart, Kind::Character, Kind::Track}) {
            if (o.value(QStringLiteral("kind")).toString() != KindKey(kind)) continue;
            originals.append({kind, {}, name, name});
            for (const QJsonValue& s : o.value(QStringLiteral("slugs")).toArray())
                if (MadeFrom(config_dir, kind, s.toString(), name)) from.insert(KindKey(kind) + QLatin1Char('/') + s.toString(), name);
        }
    }
    QList<Entry> list;
    for (const auto& k : KartMod::List(KindDir(config_dir, Kind::Kart))) list.append({Kind::Kart, k.slug, k.name, from.value("kart/" + k.slug)});
    for (const auto& c : CharMod::List(KindDir(config_dir, Kind::Character)))
        list.append({Kind::Character, c.slug, c.name, from.value("character/" + c.slug)});
    for (const auto& t : TrackMod::List(KindDir(config_dir, Kind::Track))) list.append({Kind::Track, t.slug, t.name, from.value("track/" + t.slug)});
    // a moved mod whose entries were all removed on the More tab: listed on its own, so it can still be brought back
    for (const Entry& o : originals)
        if (std::none_of(list.cbegin(), list.cend(), [&](const Entry& e) { return e.original == o.original; })) list.append(o);
    return list;
}

bool MoveOut(const Entry& entry, const QString& config_dir, const QString& mods_dir, QString* mod_name, bool* enabled, QStringList* removed,
             QString* error) {
    const QString originals = OriginalsDir(config_dir);
    const bool moved_in = !entry.original.isEmpty() && QFileInfo(QDir(originals).filePath(entry.original)).isDir();
    if (entry.kind == Kind::None || (!moved_in && entry.slug.isEmpty())) return Fail(error, QStringLiteral("Nothing to move."));
    QJsonObject settings = Plugin::LoadSettings(config_dir, kId);
    QStringList slugs;
    const Kind kind = entry.kind;
    QString name;
    if (moved_in) {
        for (const QJsonValue& s : ReadRecord(config_dir, entry.original).value(QStringLiteral("slugs")).toArray())
            if (MadeFrom(config_dir, kind, s.toString(), entry.original)) slugs << s.toString();
        name = FreeName(mods_dir, entry.original);
        if (!QDir().mkpath(mods_dir) || !MoveDir(QDir(originals).filePath(entry.original), QDir(mods_dir).filePath(name), error))
            return Fail(error, QStringLiteral("Cannot move %1 back to the mods folder.").arg(entry.original));
        QFile::remove(QDir(originals).filePath(entry.original + QStringLiteral(".json")));
    } else {
        // added on the More tab: its files as a plain mod, without the launcher's own notes
        slugs << entry.slug;
        name = FreeName(mods_dir, entry.name.isEmpty() ? entry.slug : entry.name);
        const QDir src(QDir(KindDir(config_dir, kind)).filePath(entry.slug));
        const QString dest = QDir(mods_dir).filePath(name);
        if (!QDir().mkpath(dest)) return Fail(error, QStringLiteral("Cannot create %1").arg(dest));
        for (const QString& item : src.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
            if (item == QLatin1String("info.json") || item == kOrigin) continue;
            if (!Copy(src.filePath(item), QDir(dest).filePath(item), error)) {
                QDir(dest).removeRecursively();
                return false;
            }
        }
    }
    bool on = false;
    QJsonObject group = settings.value(SettingsKey(kind)).toObject();
    for (const QString& s : slugs) {
        on = on || OnInPlugin(settings, kind, s);
        RemoveEntry(config_dir, kind, s);
        group.remove(s);
    }
    settings.insert(SettingsKey(kind), group);
    Plugin::SaveSettings(config_dir, kId, settings);
    if (mod_name) *mod_name = name;
    if (enabled) *enabled = on;
    if (removed) *removed = slugs;
    return true;
}

} // namespace PluginMigrate
