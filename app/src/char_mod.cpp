// SPDX-License-Identifier: GPL-3.0-or-later
#include "char_mod.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include "zip_archive.h"

namespace CharMod {

namespace {

struct Name { const char* driver; const char* shown; };
// The game's drivers (main 4.0.1 name table) and the names players know them by.
constexpr Name kNames[] = {
    {"Mario", "Mario"}, {"Luigi", "Luigi"}, {"Yoshi", "Yoshi"}, {"Karon", "Dry Bones"}, {"Nokonoko", "Koopa Troopa"}, {"MetalPeach", "Pink Gold Peach"}, {"Peach", "Peach"}, {"Daisy", "Daisy"}, {"Kinopio", "Toad"}, {"Kinopico", "Toadette"},
    {"Koopa", "Bowser"}, {"DK", "Donkey Kong"}, {"Wario", "Wario"}, {"Waluigi", "Waluigi"}, {"Rosetta", "Rosalina"},
    {"MetalMario", "Metal Mario"}, {"PGoldPeach", "Pink Gold Peach"}, {"Jugem", "Lakitu"}, {"Jugemu", "Lakitu"}, {"Heyho", "Shy Guy"},
    {"BbMario", "Baby Mario"}, {"BbLuigi", "Baby Luigi"}, {"BbPeach", "Baby Peach"}, {"BbDaisy", "Baby Daisy"}, {"BbRosetta", "Baby Rosalina"},
    {"Larry", "Larry"}, {"Lemmy", "Lemmy"}, {"Wendy", "Wendy"}, {"Ludwig", "Ludwig"}, {"Iggy", "Iggy"}, {"Morton", "Morton"},
    {"TanukiMario", "Tanooki Mario"}, {"Link", "Link"}, {"AnimalBoyA", "Villager (boy)"}, {"AnimalGirlA", "Villager (girl)"},
    {"Shizue", "Isabelle"}, {"CatPeach", "Cat Peach"}, {"HoneKoopa", "Dry Bowser"}, {"GoldMario", "Gold Mario"}, {"KoopaJr", "Bowser Jr."},
    {"KingTeresa", "King Boo"}, {"SplatoonGirl", "Inkling Girl"}, {"SplatoonBoy", "Inkling Boy"}, {"LinkBotw", "Link (Breath of the Wild)"},
    {"Catherine", "Birdo"}, {"Kameck", "Kamek"}, {"BossPakkun", "Petey Piranha"}, {"Hanachan", "Wiggler"}, {"DiddyKong", "Diddy Kong"},
    {"FK", "Funky Kong"}, {"Kinopeach", "Peachette"}, {"Pauline", "Pauline"},
};

bool IsDataRoot(const QString& lower) {
    static const QStringList roots = {QStringLiteral("driver"), QStringLiteral("drivertex"), QStringLiteral("kart"), QStringLiteral("audio"),
                                      QStringLiteral("ui"), QStringLiteral("effect"), QStringLiteral("common")};
    return roots.contains(lower);
}

QString Canonical(const QString& part) {
    static const QStringList names = {QStringLiteral("Driver"), QStringLiteral("DriverTex"), QStringLiteral("Kart"), QStringLiteral("Audio"),
                                      QStringLiteral("UI"), QStringLiteral("Effect"), QStringLiteral("Common")};
    for (const QString& n : names)
        if (n.compare(part, Qt::CaseInsensitive) == 0) return n;
    return part;
}

QString InfoPath(const QString& dir, const QString& slug) { return QDir(dir).filePath(slug + QStringLiteral("/info.json")); }

QString RosterName(const QString& n) {
    if (Roster().contains(n)) return n;
    if (n.endsWith(QLatin1String("Suit")) && Roster().contains(n.chopped(4))) return n.chopped(4); // the outfit worn in cut-scenes
    return {};
}

} // namespace

const QStringList& Roster() {
    static const QStringList list = [] {
        QStringList l;
        for (const Name& n : kNames) l << QString::fromLatin1(n.driver);
        return l;
    }();
    return list;
}

QString DisplayName(const QString& driver) {
    for (const Name& n : kNames)
        if (driver == QLatin1String(n.driver)) return QString::fromLatin1(n.shown);
    return driver;
}

QString DriverOf(const QString& rel) {
    const QStringList p = rel.split(QLatin1Char('/'));
    const QString file = p.last();
    const QString base = QFileInfo(file).completeBaseName();
    if (p.size() == 2 && p[0] == QLatin1String("Driver") && file.endsWith(QLatin1String(".szs"))) return RosterName(base);
    if (p.size() == 2 && p[0] == QLatin1String("DriverTex") && base.contains(QLatin1Char('_'))) return RosterName(base.section(QLatin1Char('_'), 0, 0));
    if (p.size() == 3 && p[0] == QLatin1String("Audio") && (p[1] == QLatin1String("Driver") || p[1] == QLatin1String("DriverMenu")))
        return RosterName(base.section(QLatin1Char('_'), 1)); // Driver_<name>.bars, MenuDriver_<name>.bars
    return {};
}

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

bool Import(const QString& zip_path, const QString& chars_dir, Imported* out, QString* error, const std::function<bool(int, int)>& progress) {
    ZipArchive zip;
    if (!zip.open(zip_path, error)) return false;
    struct Job { const ZipEntry* entry; QString rel; };
    QList<Job> jobs;
    QStringList characters;
    for (const ZipEntry& e : zip.entries()) {
        if (e.is_directory()) continue;
        const QString rel = RomfsPath(e.name);
        if (rel.isEmpty()) continue;
        jobs.append({&e, rel});
        if (rel.startsWith(QLatin1String("Driver/"))) {
            const QString d = DriverOf(rel);
            if (!d.isEmpty() && !characters.contains(d)) characters << d;
        }
    }
    if (characters.isEmpty()) {
        if (error) *error = QStringLiteral("The zip does not change one of the game's characters (no Driver/<character>.szs).");
        return false;
    }
    QDir().mkpath(chars_dir);
    int n = 0;
    QString slug;
    do slug = QStringLiteral("MC_%1").arg(n++, 2, 10, QLatin1Char('0'));
    while (QFileInfo::exists(QDir(chars_dir).filePath(slug)));
    const QString root = QDir(chars_dir).filePath(slug);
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
    Imported info{slug, QFileInfo(zip_path).completeBaseName(), characters};
    QSaveFile f(InfoPath(chars_dir, slug));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonObject{{"name", info.name}, {"characters", QJsonArray::fromStringList(characters)}}).toJson());
    if (!f.commit()) return false;
    if (out) *out = info;
    return true;
}

QList<Imported> List(const QString& chars_dir) {
    QList<Imported> list;
    if (chars_dir.isEmpty()) return list;
    for (const QString& slug : QDir(chars_dir).entryList({QStringLiteral("MC_*")}, QDir::Dirs, QDir::Name)) {
        QFile f(InfoPath(chars_dir, slug));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        QStringList chars;
        for (const QJsonValue& v : o.value(QStringLiteral("characters")).toArray()) chars << v.toString();
        if (chars.isEmpty()) continue;
        list.append({slug, o.value(QStringLiteral("name")).toString(), chars});
    }
    return list;
}

bool Remove(const QString& chars_dir, const QString& slug) {
    if (!slug.startsWith(QLatin1String("MC_")) || slug.contains(QLatin1Char('/'))) return false;
    return QDir(QDir(chars_dir).filePath(slug)).removeRecursively();
}

bool SyncMods(const QString& chars_dir, const QString& mods_dir, const QJsonObject& settings, QString* error) {
    const QJsonObject chosen = settings.value(QStringLiteral("char_mods")).toObject();
    const QList<Imported> list = List(chars_dir);
    const QString prefix = QStringLiteral("More character - ");
    for (const QString& dir : QDir(mods_dir).entryList({prefix + QStringLiteral("MC_*")}, QDir::Dirs)) {
        const QString slug = dir.mid(prefix.size());
        bool keep = false;
        for (const Imported& c : list)
            if (c.slug == slug && chosen.value(slug).toObject().value(QStringLiteral("on")).toBool(true)) keep = true;
        if (!keep) QDir(QDir(mods_dir).filePath(dir)).removeRecursively();
    }
    for (const Imported& c : list) {
        const QJsonObject o = chosen.value(c.slug).toObject();
        if (!o.value(QStringLiteral("on")).toBool(true)) continue;
        const bool slot = o.value(QStringLiteral("mode")).toString() == QLatin1String("slot");
        const QString target = QDir(mods_dir).filePath(prefix + c.slug);
        QDir(target).removeRecursively();
        const QString src_root = QDir(chars_dir).filePath(c.slug + QStringLiteral("/romfs"));
        QDirIterator it(src_root, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString src = it.next();
            const QString rel = QDir(src_root).relativeFilePath(src);
            // a new slot keeps every file apart, so the base character stays as it is
            const QString dest = QDir(target).filePath(slot ? QStringLiteral("romfs/CharSlot/%1/%2").arg(c.slug, rel) : QStringLiteral("romfs/") + rel);
            QDir().mkpath(QFileInfo(dest).absolutePath());
#ifdef Q_OS_WIN
            const bool linked = QFile::copy(src, dest);
#else
            const bool linked = QFile::link(src, dest) || QFile::copy(src, dest);
#endif
            if (!linked) {
                if (error) *error = QStringLiteral("Cannot write ") + dest;
                return false;
            }
        }
        if (slot) {
            QSaveFile f(QDir(target).filePath(QStringLiteral("romfs/CharSlot/%1/slot.txt").arg(c.slug)));
            if (!f.open(QIODevice::WriteOnly)) {
                if (error) *error = QStringLiteral("Cannot write ") + f.fileName();
                return false;
            }
            f.write(QStringLiteral("base %1\ncpu %2\n").arg(c.characters.first()).arg(o.value(QStringLiteral("cpu")).toBool(true) ? 1 : 0).toUtf8());
            if (!f.commit()) return false;
        }
    }
    return true;
}

} // namespace CharMod
