// SPDX-License-Identifier: GPL-3.0-or-later
#include "char_mod.h"

#include <QDir>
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
    for (const Imported& c : slot_list) {
        MenuMerge::Archive mod_arc;
        IconSpot mod;
        const QString mod_path = QDir(chars_dir).filePath(c.slug + QStringLiteral("/romfs/UI/cmn/") + file);
        if (c.characters.isEmpty() || !QFileInfo::exists(mod_path) || !mod_arc.read(ReadMaybeYaz0(mod_path)) || !FindIcons(mod_arc, member, mod))
            continue; // the base's icons
        const QByteArray& mod_bntx = mod.layout.members[mod.bntx].data;
        for (const QString& like : Bntx::Names(mod_bntx)) {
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
            QString e;
            const CtgpCeremony::Rgba pic = CtgpCeremony::DecodeTexture(mod_bntx, &e, like);
            const CtgpCeremony::Rgba own = CtgpCeremony::DecodeTexture(bntx, &e, like);
            if (pic.isNull() || (pic.w == own.w && pic.h == own.h && pic.px == own.px)) continue; // the mod keeps the base's icon here
            // same format as the base's icon when it can be written here, else BC3 (same block size as BC7)
            QByteArray next = Bntx::AddCopies(bntx, like, {name}, 0, &e);
            if (next.isEmpty() || !CtgpCeremony::EncodeTexture(next, pic, &e, name)) {
                next = Bntx::AddCopies(bntx, like, {name}, 0x1c06, &e);
                if (next.isEmpty() || !CtgpCeremony::EncodeTexture(next, pic, &e, name)) continue;
            }
            bntx = next;
            have << name;
            ++added;
            if (made) (*made)[c.slug] << name;
        }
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

} // namespace CharMod
