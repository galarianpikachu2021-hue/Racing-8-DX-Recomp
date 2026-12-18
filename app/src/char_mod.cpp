// SPDX-License-Identifier: GPL-3.0-or-later
#include "char_mod.h"

#include <QDir>
#include <cmath>
#include <memory>
#include <tuple>
#include <algorithm>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QProcess>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include <QRegularExpression>

#include "bntx_edit.h"
#include "ctgp_convert.h"
#include "ctgp_ceremony.h"
#include "menu_merge.h"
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

namespace {
/// One file of a download (zip entry or file of a folder) and how to write it out.
struct SourceFile {
    QString name; ///< path inside the download, '/'-separated
    std::function<bool(const QString& dest, QString* error)> write;
};

/// A zip, a folder, or (through the system's own archive tool: 7z, bsdtar, unrar or tar) a rar / 7z file, as a list of files. `keep`
/// holds a temporary folder for an unpacked archive as long as the files are used.
bool ListSource(const QString& path, QList<SourceFile>* files, std::shared_ptr<ZipArchive>* zip_keep, std::shared_ptr<QTemporaryDir>* dir_keep,
                const QString& work_dir, QString* error) {
    const QFileInfo info(path);
    QString folder;
    if (info.isDir()) {
        folder = path;
    } else if (info.suffix().compare(QLatin1String("zip"), Qt::CaseInsensitive) == 0) {
        auto zip = std::make_shared<ZipArchive>();
        if (!zip->open(path, error)) return false;
        *zip_keep = zip;
        for (const ZipEntry& e : zip->entries()) {
            if (e.is_directory()) continue;
            const ZipEntry* entry = &e;
            files->append({e.name, [zip, entry](const QString& dest, QString* err) { return zip->extract(*entry, dest, err); }});
        }
        return true;
    } else {
        QDir().mkpath(work_dir);
        auto tmp = std::make_shared<QTemporaryDir>(QDir(work_dir).filePath(QStringLiteral("unpack-XXXXXX")));
        if (!tmp->isValid()) {
            if (error) *error = QStringLiteral("cannot make a folder to unpack into");
            return false;
        }
        // The archive tools a system may have (Windows 10+ ships tar.exe = bsdtar, which reads rar and 7z).
        const QList<QPair<QString, QStringList>> tools = {
            {QStringLiteral("7z"), {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o") + tmp->path(), path}},
            {QStringLiteral("bsdtar"), {QStringLiteral("-xf"), path, QStringLiteral("-C"), tmp->path()}},
            {QStringLiteral("unrar"), {QStringLiteral("x"), QStringLiteral("-o+"), QStringLiteral("-inul"), path, tmp->path() + QLatin1Char('/')}},
            {QStringLiteral("tar"), {QStringLiteral("-xf"), path, QStringLiteral("-C"), tmp->path()}},
        };
        bool done = false;
        for (const auto& [tool, args] : tools) {
            if (QStandardPaths::findExecutable(tool).isEmpty()) continue;
            QProcess p;
            p.start(tool, args);
            if (p.waitForFinished(30 * 60 * 1000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) {
                done = true;
                break;
            }
            QDir(tmp->path()).removeRecursively();
            QDir().mkpath(tmp->path());
        }
        if (!done) {
            if (error) *error = QStringLiteral("cannot unpack %1: unpack it yourself and add the folder (no tool for this kind of archive)").arg(info.fileName());
            return false;
        }
        *dir_keep = tmp;
        folder = tmp->path();
    }
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString rel = QDir(folder).relativeFilePath(file);
        files->append({rel, [file](const QString& dest, QString* err) {
                           QDir().mkpath(QFileInfo(dest).absolutePath());
                           QFile::remove(dest);
                           if (QFile::copy(file, dest)) return true;
                           if (err) *err = QStringLiteral("cannot copy %1").arg(file);
                           return false;
                       }});
    }
    return true;
}
} // namespace

bool ImportAll(const QString& path, const QString& chars_dir, QList<Imported>* out, QString* error, const std::function<bool(int, int)>& progress) {
    QList<SourceFile> files;
    std::shared_ptr<ZipArchive> zip_keep;
    std::shared_ptr<QTemporaryDir> dir_keep;
    if (!ListSource(path, &files, &zip_keep, &dir_keep, QDir(chars_dir).filePath(QStringLiteral("../.work")), error)) return false;
    // Each data root (".../romfs/" or a folder holding Driver/, Kart/... directly) is one character: a download may hold several
    // (variants of one character, or a whole pack of them).
    struct Group {
        QString root; ///< path of the data root inside the download ("Gold/romfs/")
        QList<QPair<const SourceFile*, QString>> jobs;
        QStringList characters, icons; ///< icons: loose tc_*Chara_* pictures next to it
    };
    QList<Group> groups;
    const auto group_of = [&](const QString& root) -> Group& {
        for (Group& g : groups)
            if (g.root == root) return g;
        groups.append({root, {}, {}, {}});
        return groups.last();
    };
    for (const SourceFile& f : files) {
        const QString name = QDir::fromNativeSeparators(f.name);
        const QString rel = RomfsPath(name);
        if (rel.isEmpty()) continue;
        Group& g = group_of(name.left(name.size() - rel.size()));
        g.jobs.append({&f, rel});
        if (rel.startsWith(QLatin1String("Driver/"))) {
            const QString d = DriverOf(rel);
            if (!d.isEmpty() && !g.characters.contains(d)) g.characters << d;
        }
    }
    groups.erase(std::remove_if(groups.begin(), groups.end(), [](const Group& g) { return g.characters.isEmpty(); }), groups.end());
    if (groups.isEmpty()) {
        if (error) *error = QStringLiteral("It does not change one of the game's characters (no Driver/<character>.szs).");
        return false;
    }
    // the folder a data root sits in ("Gold/" for "Gold/romfs/", "" at the top)
    const auto home = [](const QString& root) {
        QString h = root;
        if (h.endsWith(QLatin1String("romfs/"), Qt::CaseInsensitive)) h.chop(6);
        return h;
    };
    for (const SourceFile& f : files) {
        const QString name = QDir::fromNativeSeparators(f.name);
        const QString file = name.section(QLatin1Char('/'), -1);
        if (!file.startsWith(QLatin1String("tc_")) || !file.endsWith(QLatin1String(".png"), Qt::CaseInsensitive) || !file.contains(QLatin1String("Chara_"))) continue;
        const QString dir = name.left(name.size() - file.size());
        for (Group& g : groups) // beside the data folder (Driver Expansion Pass), or inside it (Victini: romfs/UI/cmn/*.png)
            if (home(g.root) == dir || name.startsWith(g.root)) g.icons << name;
    }
    const QString source_name = QFileInfo(path).completeBaseName();
    int total = 0, done = 0;
    for (const Group& g : groups) total += static_cast<int>(g.jobs.size() + g.icons.size());
    QDir().mkpath(chars_dir);
    int n = 0;
    for (const Group& g : groups) {
        QString slug;
        do slug = QStringLiteral("MC_%1").arg(n++, 2, 10, QLatin1Char('0'));
        while (QFileInfo::exists(QDir(chars_dir).filePath(slug)));
        const QString root = QDir(chars_dir).filePath(slug);
        QDir().mkpath(root);
        const auto fail = [&] {
            QDir(root).removeRecursively();
            return false;
        };
        for (const auto& [f, rel] : g.jobs) {
            if (progress && !progress(done, total)) {
                if (error) *error = QStringLiteral("Cancelled");
                return fail();
            }
            if (!f->write(QDir(root).filePath(QStringLiteral("romfs/") + rel), error)) return fail();
            ++done;
        }
        for (const QString& icon : g.icons) {
            const auto it = std::find_if(files.begin(), files.end(), [&](const SourceFile& f) { return QDir::fromNativeSeparators(f.name) == icon; });
            if (it != files.end()) it->write(QDir(root).filePath(QStringLiteral("icons/") + icon.section(QLatin1Char('/'), -1)), nullptr);
            ++done;
        }
        // Name: the download's name for one character; for several, the folder each comes from ("Victini - Original Shiny", or in a
        // big pack just the folder: "Cat Mario").
        QString where = home(g.root);
        if (where.endsWith(QLatin1Char('/'))) where.chop(1);
        QString display = source_name;
        if (groups.size() > 1 && !where.isEmpty()) {
            const QStringList parts = where.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            display = groups.size() > 8 ? parts.last() : source_name + QStringLiteral(" - ") + parts.mid(std::max<qsizetype>(0, parts.size() - 2)).join(QLatin1Char(' '));
        }
        Imported info{slug, display, g.characters, {}};
        QSaveFile f(InfoPath(chars_dir, slug));
        if (!f.open(QIODevice::WriteOnly)) return fail();
        f.write(QJsonDocument(QJsonObject{{"name", info.name}, {"characters", QJsonArray::fromStringList(g.characters)}}).toJson());
        if (!f.commit()) return fail();
        if (out) out->append(info);
    }
    return true;
}

bool Import(const QString& zip_path, const QString& chars_dir, Imported* out, QString* error, const std::function<bool(int, int)>& progress) {
    QList<Imported> all;
    if (!ImportAll(zip_path, chars_dir, &all, error, progress)) return false;
    if (out && !all.isEmpty()) *out = all.first();
    return true;
}

QList<Imported> List(const QString& chars_dir) {
    QList<Imported> list;
    if (chars_dir.isEmpty()) return list;
    QStringList slugs = QDir(chars_dir).entryList({QStringLiteral("MC_*")}, QDir::Dirs);
    std::sort(slugs.begin(), slugs.end(), [](const QString& a, const QString& b) { return a.mid(3).toInt() < b.mid(3).toInt(); }); // MC_99 < MC_100
    for (const QString& slug : slugs) {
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

QList<Imported> Slots(const QString& chars_dir, const QJsonObject& settings) {
    QList<Imported> out;
    const QJsonObject chosen = settings.value(QStringLiteral("char_mods")).toObject();
    for (const Imported& c : List(chars_dir)) {
        const QJsonObject o = chosen.value(c.slug).toObject();
        if (!o.value(QStringLiteral("on")).toBool(true) || o.value(QStringLiteral("mode")).toString() != QLatin1String("slot")) continue;
        Imported s = c;
        const QJsonObject names = o.value(QStringLiteral("names")).toObject();
        for (auto it = names.constBegin(); it != names.constEnd(); ++it) {
            const QString text = it.value().toString().trimmed();
            if (!text.isEmpty() && s.characters.contains(it.key())) s.names.insert(it.key(), text);
        }
        out << s;
    }
    return out;
}

int NameLabel(const QString& driver) {
    static const QHash<QString, int> labels{
        {QStringLiteral("Mario"), 1001}, {QStringLiteral("Luigi"), 1002}, {QStringLiteral("Peach"), 1003}, {QStringLiteral("Yoshi"), 1004},
        {QStringLiteral("Koopa"), 1005}, {QStringLiteral("DK"), 1006}, {QStringLiteral("Kinopio"), 1007}, {QStringLiteral("Nokonoko"), 1008},
        {QStringLiteral("BbMario"), 1009}, {QStringLiteral("BbLuigi"), 1010}, {QStringLiteral("BbPeach"), 1011}, {QStringLiteral("BbDaisy"), 1012},
        {QStringLiteral("Daisy"), 1013}, {QStringLiteral("Wario"), 1014}, {QStringLiteral("Waluigi"), 1015}, {QStringLiteral("Rosetta"), 1016},
        {QStringLiteral("Heyho"), 1017}, {QStringLiteral("Jugemu"), 1018}, {QStringLiteral("Jugem"), 1018}, {QStringLiteral("MetalMario"), 1019},
        {QStringLiteral("Kinopico"), 1021}, {QStringLiteral("PGoldPeach"), 1022}, {QStringLiteral("Larry"), 1023}, {QStringLiteral("Morton"), 1024},
        {QStringLiteral("Wendy"), 1025}, {QStringLiteral("Iggy"), 1026}, {QStringLiteral("Roy"), 1027}, {QStringLiteral("Lemmy"), 1028},
        {QStringLiteral("Ludwig"), 1029}, {QStringLiteral("BbRosetta"), 1030}, {QStringLiteral("TanukiMario"), 1031}, {QStringLiteral("CatPeach"), 1032},
        {QStringLiteral("HoneKoopa"), 1033}, {QStringLiteral("Link"), 1034}, {QStringLiteral("LinkBotw"), 1034}, {QStringLiteral("AnimalBoyA"), 1035},
        {QStringLiteral("Shizue"), 1036}, {QStringLiteral("AnimalGirlA"), 1053}, {QStringLiteral("GoldMario"), 1054}, {QStringLiteral("Karon"), 1055},
        {QStringLiteral("KoopaJr"), 1056}, {QStringLiteral("KingTeresa"), 1057}, {QStringLiteral("SplatoonGirl"), 1058},
        {QStringLiteral("SplatoonBoy"), 1059}, {QStringLiteral("Catherine"), 1060}, {QStringLiteral("Kameck"), 1069}, {QStringLiteral("Hanachan"), 1070},
        {QStringLiteral("BossPakkun"), 1071}, {QStringLiteral("DiddyKong"), 1072}, {QStringLiteral("FK"), 1073}, {QStringLiteral("Pauline"), 1074},
        {QStringLiteral("Kinopeach"), 1075}};
    return labels.value(driver, 0);
}

QString SlotIconName(const QString& slug, int style) {
    return QStringLiteral("tc_Chara_%1%2^l").arg(slug).arg(style, 2, 10, QLatin1Char('0'));
}

namespace {
QByteArray ReadMaybeYaz0(const QString& path) {
    if (path.isEmpty()) return {}; // a mod without that file (QFile would warn once per slot and language)
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray d = f.readAll();
    return d.startsWith("Yaz0") ? MenuMerge::Yaz0Decode(d) : d;
}
/// The character icon texture archive inside a menu archive: (index of mn_L_CharaIcon_00.szs, its archive, index of its BNTX).
struct IconSpot {
    int member = -1, bntx = -1;
    MenuMerge::Archive layout;
};
bool FindIcons(const MenuMerge::Archive& menu, const QString& member, IconSpot& spot) {
    spot.member = menu.find(member);
    if (spot.member < 0) return false;
    const QByteArray& raw = menu.members[spot.member].data;
    if (!spot.layout.read(raw.startsWith("Yaz0") ? MenuMerge::Yaz0Decode(raw) : raw)) return false;
    for (int i = 0; i < spot.layout.members.size(); ++i)
        if (spot.layout.members[i].data.startsWith("BNTX")) spot.bntx = i;
    return spot.bntx >= 0;
}
} // namespace

namespace {
QByteArray ReadMaybeYaz0(const QString& path);
/// Common.msbt of a message archive file (empty Msbt when missing).
bool CommonMsbt(const QString& sarc_path, CtgpConvert::Sarc* sarc_out, CtgpConvert::Msbt& msbt) {
    CtgpConvert::Sarc sarc;
    const QByteArray raw = ReadMaybeYaz0(sarc_path);
    if (raw.isEmpty() || !sarc.read(raw) || !sarc.files.contains(QStringLiteral("Common.msbt"))) return false;
    if (!msbt.read(sarc.files.value(QStringLiteral("Common.msbt")))) return false;
    if (sarc_out) *sarc_out = sarc;
    return true;
}
QByteArray RawText(const CtgpConvert::Msbt& m, const QString& label) {
    const auto it = m.labels.constFind(label);
    return it == m.labels.constEnd() || *it >= static_cast<quint32>(m.strings.size()) ? QByteArray() : m.strings.at(static_cast<int>(*it));
}
/// The slot mod's message archive for `lang`: its own, else English, else any it has.
QString ModMessages(const QString& chars_dir, const Imported& c, const QString& lang) {
    const QDir ui(QDir(chars_dir).filePath(c.slug + QStringLiteral("/romfs/UI")));
    for (const QString& l : {lang, QStringLiteral("USen"), QStringLiteral("EUen")})
        if (QFileInfo::exists(ui.filePath(l + QStringLiteral("/message.sarc")))) return ui.filePath(l + QStringLiteral("/message.sarc"));
    for (const QString& l : ui.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        if (QFileInfo::exists(ui.filePath(l + QStringLiteral("/message.sarc")))) return ui.filePath(l + QStringLiteral("/message.sarc"));
    return {};
}
QString AnyVanillaLang(const QString& vanilla_ui_dir) {
    const QDir ui(QDir(vanilla_ui_dir).filePath(QStringLiteral("UI")));
    for (const QString& l : {QStringLiteral("USen"), QStringLiteral("EUen")})
        if (QFileInfo::exists(ui.filePath(l + QStringLiteral("/message.sarc")))) return l;
    const QStringList all = ui.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    return all.isEmpty() ? QString() : all.first();
}
} // namespace

QStringList NameLabels(const QString& chars_dir, const Imported& c, const QString& vanilla_ui_dir) {
    QStringList out;
    const QString lang = AnyVanillaLang(vanilla_ui_dir);
    const QString mod_path = ModMessages(chars_dir, c, lang);
    CtgpConvert::Msbt game, mod;
    if (lang.isEmpty() || mod_path.isEmpty() || !CommonMsbt(QDir(vanilla_ui_dir).filePath(QStringLiteral("UI/%1/message.sarc").arg(lang)), nullptr, game) ||
        !CommonMsbt(mod_path, nullptr, mod))
        return out;
    // the game's language may differ from the mod's file: compare against the game's file of the mod's own language when there is one
    const QString mod_lang = QFileInfo(QFileInfo(mod_path).absolutePath()).fileName();
    CtgpConvert::Msbt game_same;
    const CtgpConvert::Msbt& ref =
        CommonMsbt(QDir(vanilla_ui_dir).filePath(QStringLiteral("UI/%1/message.sarc").arg(mod_lang)), nullptr, game_same) ? game_same : game;
    QList<int> numbers;
    for (auto it = mod.labels.constBegin(); it != mod.labels.constEnd(); ++it) {
        bool ok = false;
        const int n = it.key().toInt(&ok);
        if (!ok || !ref.labels.contains(it.key())) continue;
        if (RawText(mod, it.key()) != RawText(ref, it.key())) numbers << n;
    }
    std::sort(numbers.begin(), numbers.end());
    for (int n : numbers) out << QString::number(n);
    return out;
}

QHash<QString, QString> ModNames(const QString& chars_dir, const Imported& c) {
    QHash<QString, QString> out;
    CtgpConvert::Msbt mod;
    if (!CommonMsbt(ModMessages(chars_dir, c, QStringLiteral("USen")), nullptr, mod)) return out;
    for (const QString& d : c.characters) {
        const int n = NameLabel(d);
        if (!n) continue;
        const QByteArray raw = RawText(mod, QString::number(n));
        // UTF-16LE text; a control tag (0x0E, group, type, size, size bytes of parameters) is skipped
        QString text;
        for (qsizetype i = 0; i + 1 < raw.size();) {
            const char16_t ch = static_cast<char16_t>(static_cast<quint8>(raw[i]) | (static_cast<quint8>(raw[i + 1]) << 8));
            if (ch == 0) break;
            if (ch == 0x0e && i + 8 <= raw.size()) {
                const int size = static_cast<quint8>(raw[i + 6]) | (static_cast<quint8>(raw[i + 7]) << 8);
                i += 8 + size;
                continue;
            }
            if (ch == 0x0f) { i += 6; continue; } // closing tag
            text += QChar(ch);
            i += 2;
        }
        text = text.trimmed();
        if (!text.isEmpty()) out.insert(d, text);
    }
    return out;
}

bool WriteNamesMod(const QString& chars_dir, const QList<Imported>& slot_list, const QString& vanilla_ui_dir, const QString& out_dir,
                   QString* error) {
    QHash<QString, QStringList> labels;
    // typed names: label name ("MC_00_1034" or, for a later driver sharing the label, "MC_00_1034_LinkBotw") -> text
    QHash<QString, QHash<QString, QString>> typed;
    for (const Imported& c : slot_list) {
        QStringList l = NameLabels(chars_dir, c, vanilla_ui_dir);
        QHash<int, QString> owner; // label -> first driver of the slot using it
        for (const QString& d : c.characters) {
            const int n = NameLabel(d);
            if (n && !owner.contains(n)) owner.insert(n, d);
        }
        for (const QString& d : c.characters) {
            const QString text = c.names.value(d);
            const int n = NameLabel(d);
            if (text.isEmpty() || !n) continue;
            const QString label = QString::number(n);
            if (!l.contains(label)) l << label;
            typed[c.slug].insert(owner.value(n) == d ? c.slug + QLatin1Char('_') + label : c.slug + QLatin1Char('_') + label + QLatin1Char('_') + d, text);
        }
        if (!l.isEmpty()) labels.insert(c.slug, l);
    }
    if (labels.isEmpty()) {
        QDir(out_dir).removeRecursively();
        return true;
    }
    const QDir ui(QDir(vanilla_ui_dir).filePath(QStringLiteral("UI")));
    int written = 0;
    for (const QString& lang : ui.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        CtgpConvert::Sarc sarc;
        CtgpConvert::Msbt msbt;
        if (!CommonMsbt(ui.filePath(lang + QStringLiteral("/message.sarc")), &sarc, msbt)) continue;
        for (const Imported& c : slot_list) {
            if (!labels.contains(c.slug)) continue;
            const QHash<QString, QString> own = typed.value(c.slug);
            for (auto it = own.constBegin(); it != own.constEnd(); ++it)
                if (!msbt.labels.contains(it.key())) msbt.add_label(it.key(), it.value());
            CtgpConvert::Msbt mod;
            const bool have_mod = CommonMsbt(ModMessages(chars_dir, c, lang), nullptr, mod);
            for (const QString& l : labels.value(c.slug)) {
                const QString name = c.slug + QLatin1Char('_') + l;
                if (msbt.labels.contains(name)) continue;
                QByteArray raw = have_mod ? RawText(mod, l) : QByteArray();
                if (raw.isEmpty()) raw = RawText(msbt, l); // only an outfit's own name was typed: the first outfit keeps the game's
                if (!raw.isEmpty()) msbt.add_label_raw(name, raw);
            }
        }
        sarc.files[QStringLiteral("Common.msbt")] = msbt.write();
        const QString target = QDir(out_dir).filePath(QStringLiteral("romfs/UI/%1/message.sarc").arg(lang));
        QDir().mkpath(QFileInfo(target).absolutePath());
        const QByteArray data = sarc.write();
        QFile old(target);
        if (old.open(QIODevice::ReadOnly) && old.readAll() == data) { ++written; continue; } // unchanged: keep its date (no re-merge)
        old.close();
        QSaveFile out(target);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) < 0 || !out.commit()) {
            if (error) *error = QStringLiteral("Cannot write ") + target;
            return false;
        }
        ++written;
    }
    if (written == 0 && error) *error = QStringLiteral("the game's own message files were not found in %1").arg(vanilla_ui_dir);
    return written > 0;
}

QString SlotTextureName(const QString& name, const QString& base, const QString& slug) {
    // tc_<kind>Chara_<base><rest>, rest = a style number and/or the "^x" suffix
    const QRegularExpression re(QStringLiteral("^(tc_[A-Za-z]*Chara_)%1([0-9]*\\^[a-z])$").arg(QRegularExpression::escape(base)));
    const auto m = re.match(name);
    return m.hasMatch() ? m.captured(1) + slug + m.captured(2) : QString();
}

/// The name the game's icon textures use for a driver: two drivers' model files are named differently from their icons
/// (Driver/Jugem.szs -> tc_Chara_Jugemu^l, Driver/MetalPeach.szs -> tc_Chara_PGoldPeach^l).
QString IconDriverName(const QString& driver) {
    if (driver == QLatin1String("Jugem")) return QStringLiteral("Jugemu");
    if (driver == QLatin1String("MetalPeach")) return QStringLiteral("PGoldPeach");
    return driver;
}

namespace {
PngLoader g_png_loader;

/// Bilinear resize of an RGBA8 picture (rows top to bottom).
CtgpCeremony::Rgba Resize(const CtgpCeremony::Rgba& in, int w, int h) {
    CtgpCeremony::Rgba out;
    out.w = w;
    out.h = h;
    out.px.resize(qsizetype(w) * h * 4);
    const auto at = [&](int x, int y, int c) { return static_cast<quint8>(in.px[(qsizetype(y) * in.w + x) * 4 + c]); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double fx = std::clamp((x + 0.5) * in.w / w - 0.5, 0.0, in.w - 1.0), fy = std::clamp((y + 0.5) * in.h / h - 0.5, 0.0, in.h - 1.0);
            const int x0 = int(fx), y0 = int(fy), x1 = std::min(x0 + 1, in.w - 1), y1 = std::min(y0 + 1, in.h - 1);
            const double ax = fx - x0, ay = fy - y0;
            for (int c = 0; c < 4; ++c) {
                const double v = (at(x0, y0, c) * (1 - ax) + at(x1, y0, c) * ax) * (1 - ay) + (at(x0, y1, c) * (1 - ax) + at(x1, y1, c) * ax) * ay;
                out.px[(qsizetype(y) * w + x) * 4 + c] = static_cast<char>(std::lround(v));
            }
        }
    return out;
}

/// Loose icon pictures of a slot (icons/<prefix><name>[^l].png, prefix tc_Chara_ / tc_MapChara_ / tc_edChara_): each stands in for the
/// base's texture of that kind (<prefix><base>^l, or the first style <prefix><base>00^l) when the archive has it.
QList<QPair<QString, CtgpCeremony::Rgba>> LooseIcons(const QString& dir, const QString& base, const QStringList& have) {
    QList<QPair<QString, CtgpCeremony::Rgba>> out;
    for (const QString& prefix : {QStringLiteral("tc_Chara_"), QStringLiteral("tc_MapChara_"), QStringLiteral("tc_edChara_")}) {
        const QStringList files = QDir(dir).entryList({prefix + QStringLiteral("*.png")}, QDir::Files, QDir::Name);
        if (files.isEmpty()) continue;
        QString like;
        for (const QString& c : {prefix + base + QStringLiteral("^l"), prefix + base + QStringLiteral("00^l")})
            if (have.contains(c)) {
                like = c;
                break;
            }
        if (like.isEmpty()) continue;
        CtgpCeremony::Rgba r;
        if (!g_png_loader || !g_png_loader(QDir(dir).filePath(files.first()), &r) || r.isNull()) continue;
        out.append({like, r});
    }
    return out;
}
} // namespace

void SetPngLoader(PngLoader loader) { g_png_loader = std::move(loader); }

int MakeSlotIcons(const QString& archive_in, const QString& archive_out, const QString& member, const QString& chars_dir,
                  const QList<Imported>& slot_list, QString* error, QHash<QString, QStringList>* made) {
    if (made) made->clear();
    MenuMerge::Archive arc;
    if (!arc.read(ReadMaybeYaz0(archive_in))) {
        if (error) *error = QStringLiteral("cannot read %1").arg(archive_in);
        return -1;
    }
    IconSpot target;
    if (!FindIcons(arc, member, target)) {
        if (error) *error = QStringLiteral("no character icons in %1").arg(archive_in);
        return -1;
    }
    QByteArray bntx = target.layout.members[target.bntx].data;
    QStringList have = Bntx::Names(bntx);
    const QString file = QFileInfo(archive_in).fileName();
    int added = 0;
    struct IconJob {
        QString slug, like, name;
        CtgpCeremony::Rgba pic;
    };
    QList<IconJob> jobs;
    QHash<QString, CtgpCeremony::Rgba> own_of; ///< the base's own pictures, decoded once
    for (const Imported& c : slot_list) {
        if (c.characters.isEmpty()) continue;
        // The slot's pictures, by the base texture they stand in for: from the mod's own icon archive, or from loose PNG icons that
        // came with the mod (icons/tc_Chara_<name>^l.png and so on, e.g. the Driver Expansion Pass).
        QList<QPair<QString, CtgpCeremony::Rgba>> pictures;
        MenuMerge::Archive mod_arc;
        IconSpot mod;
        const QString mod_path = QDir(chars_dir).filePath(c.slug + QStringLiteral("/romfs/UI/cmn/") + file);
        if (QFileInfo::exists(mod_path) && mod_arc.read(ReadMaybeYaz0(mod_path)) && FindIcons(mod_arc, member, mod)) {
            const QByteArray& mod_bntx = mod.layout.members[mod.bntx].data;
            for (const QString& like : Bntx::Names(mod_bntx)) {
                // only the icons of the mod's own drivers are used: decoding all ~90 of every such archive took seconds per mod
                bool mine = false;
                for (const QString& driver : c.characters)
                    if (!SlotTextureName(like, IconDriverName(driver), c.slug).isEmpty()) mine = true;
                if (!mine || !have.contains(like)) continue;
                QString e;
                pictures.append({like, CtgpCeremony::DecodeTexture(mod_bntx, &e, like)});
            }
        }
        for (const auto& [like, png] : LooseIcons(QDir(chars_dir).filePath(c.slug + QStringLiteral("/icons")), IconDriverName(c.characters.first()), have)) {
            if (std::any_of(pictures.begin(), pictures.end(), [&](const auto& p) { return p.first == like; })) continue; // the archive's wins
            pictures.append({like, png});
        }
        for (const auto& [like, picture] : pictures) {
            QString name;
            for (const QString& driver : c.characters) {
                // Keep the original grid name for the primary driver. Secondary drivers
                // need their own names so the engine can restore the correct texture key.
                const QString icon = IconDriverName(driver);
                const QString id = driver == c.characters.first() ? c.slug : c.slug + QLatin1Char('_') + icon;
                name = SlotTextureName(like, icon, id);
                if (!name.isEmpty()) break;
            }
            if (name.isEmpty() || !have.contains(like) || have.contains(name)) continue;
            if (!own_of.contains(like)) {
                QString e;
                own_of.insert(like, CtgpCeremony::DecodeTexture(bntx, &e, like));
            }
            const CtgpCeremony::Rgba& own = own_of[like];
            CtgpCeremony::Rgba pic = picture;
            if (!pic.isNull() && !own.isNull() && (pic.w != own.w || pic.h != own.h)) pic = Resize(pic, own.w, own.h); // a loose picture of another size
            if (pic.isNull() || (pic.w == own.w && pic.h == own.h && pic.px == own.px)) continue; // the mod keeps the base's icon here
            have << name;
            jobs.append({c.slug, like, name, pic});
        }
    }
    // All copies of one base texture are added in one go (the archive is written again once per base texture, not once per icon: 132
    // slots took 15 s and froze the launcher at Play), then each gets its picture: in the base's format when it can be written, else BC3
    // (same block size as BC7) for the whole group.
    QStringList order;
    for (const IconJob& j : jobs)
        if (!order.contains(j.like)) order << j.like;
    for (const QString& like : order) {
        QList<const IconJob*> group;
        QStringList names;
        for (const IconJob& j : jobs)
            if (j.like == like) {
                group << &j;
                names << j.name;
            }
        QByteArray next;
        bool ok = false;
        for (const quint32 format : {0u, 0x1c06u}) {
            QString e;
            next = Bntx::AddCopies(bntx, like, names, format, &e);
            ok = !next.isEmpty();
            for (const IconJob* j : group)
                if (ok && !CtgpCeremony::EncodeTexture(next, j->pic, &e, j->name)) ok = false;
            if (ok) break;
        }
        if (!ok) continue;
        bntx = next;
        added += static_cast<int>(group.size());
        if (made)
            for (const IconJob* j : group) (*made)[j->slug] << j->name;
    }
    if (added == 0) return 0;
    target.layout.members[target.bntx].data = bntx;
    arc.members[target.member].data = MenuMerge::Yaz0Encode(target.layout.write());
    QDir().mkpath(QFileInfo(archive_out).absolutePath());
    QSaveFile f(archive_out);
    if (!f.open(QIODevice::WriteOnly) || f.write(arc.write()) < 0 || !f.commit()) {
        if (error) *error = QStringLiteral("cannot write %1").arg(archive_out);
        return -1;
    }
    return added;
}

namespace {
const QString kIconLists = QStringLiteral("romfs/CharSlot");
QString IconListName(const QString& file) { // icons_menu.txt / icons_common.txt
    return QStringLiteral("icons_%1.txt").arg(QFileInfo(file).completeBaseName());
}
} // namespace

bool SlotIconPlan::UpToDate() const {
    return std::all_of(files.begin(), files.end(), [](const SlotIconFile& f) { return f.fresh || f.drop; });
}

SlotIconPlan PlanSlotIcons(const QString& chars_dir, const QString& mod_dir, const QList<Imported>& slot_list, const QString& menu_source,
                           const QString& common_source) {
    SlotIconPlan plan{chars_dir, mod_dir, slot_list, {}};
    for (const auto& [file, member, source] : {std::tuple{QStringLiteral("menu.sarc"), QStringLiteral("mn_L_CharaIcon_00.szs"), menu_source},
                                               std::tuple{QStringLiteral("common.sarc"), QStringLiteral("cm_L_CharaIcon_00.szs"), common_source}}) {
        SlotIconFile f{file, member, source};
        const QFileInfo si(source);
        f.stamp = QStringLiteral("6|%1|%2|%3").arg(source).arg(si.size()).arg(si.lastModified().toMSecsSinceEpoch());
        for (const Imported& c : slot_list) {
            const QFileInfo mi(QDir(chars_dir).filePath(c.slug + QStringLiteral("/romfs/UI/cmn/") + file));
            const QFileInfo li(QDir(chars_dir).filePath(c.slug + QStringLiteral("/icons")));
            f.stamp += QStringLiteral("|%1:%2:%3:%4:%5").arg(c.slug, c.characters.join(QLatin1Char(','))).arg(mi.size())
                           .arg(mi.exists() ? mi.lastModified().toMSecsSinceEpoch() : 0).arg(li.exists() ? li.lastModified().toMSecsSinceEpoch() : 0);
        }
        QFile sf(QDir(mod_dir).filePath(file + QStringLiteral(".stamp")));
        f.drop = slot_list.isEmpty() || !si.exists();
        f.fresh = !f.drop && QFileInfo::exists(QDir(mod_dir).filePath(QStringLiteral("romfs/UI/cmn/") + file)) &&
                  sf.open(QIODevice::ReadOnly) && sf.readAll() == f.stamp.toUtf8();
        plan.files << f;
    }
    return plan;
}

bool WriteSlotIcons(const SlotIconPlan& plan, QString* error) {
    int archives = 0;
    bool ok = true;
    const QDir lists(QDir(plan.mod_dir).filePath(kIconLists));
    for (const SlotIconFile& f : plan.files) {
        const QString out = QDir(plan.mod_dir).filePath(QStringLiteral("romfs/UI/cmn/") + f.file);
        const QString stamp_file = QDir(plan.mod_dir).filePath(f.file + QStringLiteral(".stamp"));
        if (f.drop) {
            QFile::remove(out);
            QFile::remove(stamp_file);
            continue;
        }
        if (f.fresh) {
            ++archives;
            continue;
        }
        QFile::remove(out);
        for (const QString& d : lists.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) QFile::remove(lists.filePath(d + QLatin1Char('/') + IconListName(f.file)));
        QHash<QString, QStringList> made;
        QString e;
        const int n = MakeSlotIcons(f.source, out, f.member, plan.chars_dir, plan.slot_list, &e, &made);
        if (n < 0) {
            ok = false;
            if (error) *error += e + QLatin1Char('\n');
            continue;
        }
        if (n > 0) ++archives;
        for (auto it = made.constBegin(); it != made.constEnd(); ++it) { // the names made, per slot, one per line
            QDir().mkpath(lists.filePath(it.key()));
            QSaveFile lf(lists.filePath(it.key() + QLatin1Char('/') + IconListName(f.file)));
            if (lf.open(QIODevice::WriteOnly)) {
                lf.write((it.value().join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
                lf.commit();
            }
        }
        QSaveFile sf(stamp_file);
        if (sf.open(QIODevice::WriteOnly)) {
            sf.write(f.stamp.toUtf8());
            sf.commit();
        }
    }
    if (archives == 0) QDir(plan.mod_dir).removeRecursively();
    return ok;
}

} // namespace CharMod
