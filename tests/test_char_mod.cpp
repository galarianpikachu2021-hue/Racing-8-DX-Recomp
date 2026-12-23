// SPDX-License-Identifier: GPL-3.0-or-later
#include <tuple>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "bntx_edit.h"
#include "char_mod.h"
#include "ctgp_ceremony.h"
#include "menu_merge.h"
#include "plugin.h"

namespace {
void Put(const QString& path, const QByteArray& data = "x") {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}
// a character mod as Import leaves it: Kirby over Yoshi
void Kirby(const QString& chars) {
    Put(chars + "/MC_00/info.json", QJsonDocument(QJsonObject{{"name", "kirby"}, {"characters", QJsonArray{"Yoshi"}}}).toJson());
    Put(chars + "/MC_00/romfs/Driver/Yoshi.szs");
    Put(chars + "/MC_00/romfs/Audio/Driver/Driver_Yoshi.bars");
}
} // namespace

class TestCharMod : public QObject {
    Q_OBJECT
private slots:
    void driverOfFiles() {
        QCOMPARE(CharMod::DriverOf("Driver/TanukiMario.szs"), QString("TanukiMario"));
        QCOMPARE(CharMod::DriverOf("Driver/RosettaSuit.szs"), QString("Rosetta"));
        QCOMPARE(CharMod::DriverOf("DriverTex/SplatoonGirl_Tex02.szs"), QString("SplatoonGirl"));
        QCOMPARE(CharMod::DriverOf("Audio/DriverMenu/MenuDriver_Jugem.bars"), QString("Jugem"));
        QVERIFY(CharMod::DriverOf("Driver/MiiFox.szs").isEmpty()); // a Mii outfit, not a character
        QVERIFY(CharMod::DriverOf("Kart/Body/BodyK_Spo.szs").isEmpty());
    }
    void namesPlayersKnow() {
        QCOMPARE(CharMod::DisplayName("Kinopio"), QString("Toad"));
        QCOMPARE(CharMod::DisplayName("Jugem"), QString("Lakitu"));
        QCOMPARE(CharMod::DisplayName("Unknown"), QString("Unknown"));
    }
    void romfsPaths() {
        QCOMPARE(CharMod::RomfsPath("kirby/romfs/Driver/Yoshi.szs"), QString("Driver/Yoshi.szs"));
        QCOMPARE(CharMod::RomfsPath("atmosphere/contents/0100152000022000/romfs/kart/BodyTex/a.szs"), QString("Kart/BodyTex/a.szs"));
        QVERIFY(CharMod::RomfsPath("mod/exefs/main.npdm").isEmpty());
        QVERIFY(CharMod::RomfsPath("../Driver/Yoshi.szs").isEmpty());
    }
    void replaceKeepsPaths() {
        QTemporaryDir tmp;
        Kirby(tmp.path() + "/chars");
        QVERIFY(CharMod::SyncMods(tmp.path() + "/chars", tmp.path() + "/mods", {}, nullptr));
        QVERIFY(QFileInfo::exists(tmp.path() + "/mods/More character - MC_00/romfs/Driver/Yoshi.szs"));
        QVERIFY(!QFileInfo::exists(tmp.path() + "/mods/More character - MC_00/romfs/CharSlot"));
    }
    void newSlotKeepsFilesApart() {
        QTemporaryDir tmp;
        Kirby(tmp.path() + "/chars");
        const QJsonObject s{{"char_mods", QJsonObject{{"MC_00", QJsonObject{{"mode", "slot"}, {"cpu", false}}}}}};
        QVERIFY(CharMod::SyncMods(tmp.path() + "/chars", tmp.path() + "/mods", s, nullptr));
        const QString m = tmp.path() + "/mods/More character - MC_00";
        QVERIFY(!QFileInfo::exists(m + "/romfs/Driver/Yoshi.szs")); // Yoshi stays Yoshi
        QVERIFY(QFileInfo::exists(m + "/romfs/CharSlot/MC_00/Driver/Yoshi.szs"));
        QFile f(m + "/romfs/CharSlot/MC_00/slot.txt");
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("base Yoshi\ncpu 0\n"));
    }
    void offOrRemovedFolderGoes() {
        QTemporaryDir tmp;
        Kirby(tmp.path() + "/chars");
        QVERIFY(CharMod::SyncMods(tmp.path() + "/chars", tmp.path() + "/mods", {}, nullptr));
        const QJsonObject off{{"char_mods", QJsonObject{{"MC_00", QJsonObject{{"on", false}}}}}};
        QVERIFY(CharMod::SyncMods(tmp.path() + "/chars", tmp.path() + "/mods", off, nullptr));
        QVERIFY(!QFileInfo::exists(tmp.path() + "/mods/More character - MC_00"));
    }
    void iconNamesOfDrivers() {
        QCOMPARE(CharMod::IconDriverName("Jugem"), QString("Jugemu"));
        QCOMPARE(CharMod::IconDriverName("MetalPeach"), QString("PGoldPeach"));
        QCOMPARE(CharMod::IconDriverName("Yoshi"), QString("Yoshi"));
        QCOMPARE(CharMod::SlotTextureName("tc_MapChara_Jugemu^l", CharMod::IconDriverName("Jugem"), "MC_06"), QString("tc_MapChara_MC_06^l"));
    }
    // opt-in: KARTRECOMP_TEST_CHARACTERS = imported characters, KARTRECOMP_TEST_ICON_MENU / _COMMON = the archives the slots' icons are
    // added onto, KARTRECOMP_TEST_ICON_MOD = where the icon mod goes (as the launcher writes it: romfs/UI/cmn + romfs/CharSlot lists).
    // Checks that slots built on drivers whose icons are named differently (Lakitu: Jugem / Jugemu) get their icons.
    void aliasedDriverIcons() {
        const QString chars = qEnvironmentVariable("KARTRECOMP_TEST_CHARACTERS"), mod = qEnvironmentVariable("KARTRECOMP_TEST_ICON_MOD");
        const QString menu = qEnvironmentVariable("KARTRECOMP_TEST_ICON_MENU"), common = qEnvironmentVariable("KARTRECOMP_TEST_ICON_COMMON");
        if (chars.isEmpty() || mod.isEmpty() || menu.isEmpty() || common.isEmpty()) QSKIP("set KARTRECOMP_TEST_CHARACTERS, _ICON_MOD, _ICON_MENU, _ICON_COMMON");
        const auto imports = CharMod::List(chars);
        int aliased = 0;
        for (const auto& [src, file, member] : {std::tuple{menu, QString("menu.sarc"), QString("mn_L_CharaIcon_00.szs")},
                                                std::tuple{common, QString("common.sarc"), QString("cm_L_CharaIcon_00.szs")}}) {
            QString error;
            QHash<QString, QStringList> made;
            const QString out = mod + "/romfs/UI/cmn/" + file;
            QVERIFY2(CharMod::MakeSlotIcons(src, out, member, chars, imports, &error, &made) >= 0, qPrintable(error));
            const QString list = QString("icons_%1.txt").arg(QFileInfo(file).completeBaseName());
            for (auto it = made.constBegin(); it != made.constEnd(); ++it) {
                QDir().mkpath(mod + "/romfs/CharSlot/" + it.key());
                QFile lf(mod + "/romfs/CharSlot/" + it.key() + "/" + list);
                QVERIFY(lf.open(QIODevice::WriteOnly));
                lf.write((it.value().join('\n') + '\n').toUtf8());
            }
            for (const auto& c : imports)
                if (!c.characters.isEmpty() && CharMod::IconDriverName(c.characters.first()) != c.characters.first()) {
                    qInfo() << file << c.slug << c.characters.first() << "->" << made.value(c.slug);
                    if (!made.value(c.slug).isEmpty()) ++aliased;
                }
        }
        // test rigs only: the launcher folds the icon archives into "!Merged menus" on Play; KARTRECOMP_TEST_PATCH_MERGED = that mod's
        // folder gets just the two icon layouts copied in
        if (const QString merged = qEnvironmentVariable("KARTRECOMP_TEST_PATCH_MERGED"); !merged.isEmpty()) {
            for (const auto& [file, member] : {std::pair{QString("menu.sarc"), QString("mn_L_CharaIcon_00.szs")},
                                               std::pair{QString("common.sarc"), QString("cm_L_CharaIcon_00.szs")}}) {
                QFile fi(mod + "/romfs/UI/cmn/" + file), fm(merged + "/romfs/UI/cmn/" + file);
                QVERIFY(fi.open(QIODevice::ReadOnly) && fm.open(QIODevice::ReadOnly));
                MenuMerge::Archive icons, target;
                QVERIFY(icons.read(fi.readAll()) && target.read(fm.readAll()));
                fm.close();
                const int from = icons.find(member), to = target.find(member);
                QVERIFY(from >= 0 && to >= 0);
                target.members[to].data = icons.members[from].data;
                QVERIFY(fm.open(QIODevice::WriteOnly));
                fm.write(target.write());
            }
        }
        if (!aliased) QSKIP("no slot on Lakitu or Pink Gold Peach with own icons in this library");
    }
    void multiDriverIcons() {
        const QString chars = qEnvironmentVariable("KARTRECOMP_TEST_CHARACTERS");
        const QString cmn = qEnvironmentVariable("KARTRECOMP_TEST_VANILLA_CMN");
        if (chars.isEmpty() || cmn.isEmpty()) QSKIP("set KARTRECOMP_TEST_CHARACTERS and KARTRECOMP_TEST_VANILLA_CMN");
        const auto imports = CharMod::List(chars);
        QTemporaryDir out;
        QString error;
        const auto textures = [](const QString& path, const QString& member) -> QByteArray {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return {};
            MenuMerge::Archive menu, layout;
            if (!menu.read(f.readAll())) return {};
            const int index = menu.find(member);
            if (index < 0 || !layout.read(MenuMerge::Yaz0Decode(menu.members[index].data))) return {};
            for (const auto& m : layout.members)
                if (m.data.startsWith("BNTX")) return m.data;
            return {};
        };
        int secondary = 0;
        for (bool menu : {true, false}) {
            const QString file = menu ? "menu.sarc" : "common.sarc";
            const QString member = menu ? "mn_L_CharaIcon_00.szs" : "cm_L_CharaIcon_00.szs";
            const QString source = QDir(cmn).filePath(file);
            QHash<QString, QStringList> made;
            QVERIFY2(CharMod::MakeSlotIcons(source, out.filePath(file), member, chars, imports, &error, &made) > 0, qPrintable(error));
            const auto original = textures(source, member);
            const auto result = textures(out.filePath(file), member);
            QVERIFY(!original.isEmpty() && !result.isEmpty());
            for (const auto& c : imports) {
                if (c.characters.size() < 2) continue;
                const auto mod = textures(chars + "/" + c.slug + "/romfs/UI/cmn/" + file, member);
                if (mod.isEmpty()) continue;
                for (const QString& driver : c.characters) {
                    for (const QString& texture : Bntx::Names(mod)) {
                        const QString id = driver == c.characters.first() ? c.slug : c.slug + "_" + driver;
                        const QString name = CharMod::SlotTextureName(texture, driver, id);
                        if (name.isEmpty() || !Bntx::DictFinds(original, texture)) continue;
                        const auto picture = CtgpCeremony::DecodeTexture(mod, &error, texture);
                        if (picture.isNull() || picture.px == CtgpCeremony::DecodeTexture(original, &error, texture).px) continue;
                        QCOMPARE(made.value(c.slug).count(name), 1);
                        QVERIFY2(Bntx::DictFinds(result, name), qPrintable(name));
                        const auto decoded = CtgpCeremony::DecodeTexture(result, &error, name);
                        QVERIFY2(!decoded.isNull(), qPrintable(error));
                        QCOMPARE(decoded.w, picture.w);
                        QCOMPARE(decoded.h, picture.h);
                        if (driver != c.characters.first()) ++secondary;
                    }
                }
            }
        }
        if (!secondary) QSKIP("no changed secondary driver pictures in this library");
        qInfo() << "Secondary driver icons verified:" << secondary;
    }
    // opt-in: KARTRECOMP_TEST_CHAR_ROMFS = a character mod's romfs folder, KARTRECOMP_TEST_MENU = the menu.sarc it is added onto,
    // KARTRECOMP_TEST_CHAR_BASE = the character it replaces, KARTRECOMP_TEST_OUT = where the new menu.sarc goes
    void realModIcons() {
        const QString romfs = qEnvironmentVariable("KARTRECOMP_TEST_CHAR_ROMFS"), menu = qEnvironmentVariable("KARTRECOMP_TEST_MENU");
        if (romfs.isEmpty() || menu.isEmpty()) QSKIP("no real character mod given");
        QTemporaryDir tmp;
        const QString base = qEnvironmentVariable("KARTRECOMP_TEST_CHAR_BASE", "Yoshi");
        Put(tmp.path() + "/chars/MC_00/info.json", QJsonDocument(QJsonObject{{"name", "real"}, {"characters", QJsonArray{base}}}).toJson());
        QDir().mkpath(tmp.path() + "/chars/MC_00");
        QVERIFY(QFile::link(romfs, tmp.path() + "/chars/MC_00/romfs"));
        const QString out = qEnvironmentVariable("KARTRECOMP_TEST_OUT", tmp.path() + "/menu.sarc");
        QString error;
        const int n = CharMod::MakeSlotIcons(menu, out, qEnvironmentVariable("KARTRECOMP_TEST_MEMBER", "mn_L_CharaIcon_00.szs"), tmp.path() + "/chars", CharMod::List(tmp.path() + "/chars"), &error);
        qInfo() << "icons added:" << n << error;
        QVERIFY(n > 0);
        // the game finds them by name in the archive's texture dictionary
        MenuMerge::Archive menu_out;
        QFile f(out);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray raw = f.readAll();
        if (raw.startsWith("Yaz0")) raw = MenuMerge::Yaz0Decode(raw);
        QVERIFY(menu_out.read(raw));
        const QString member = qEnvironmentVariable("KARTRECOMP_TEST_MEMBER", "mn_L_CharaIcon_00.szs");
        const bool menu_icons = member.startsWith(QLatin1String("mn_"));
        // the slot's style-0 icon, and a game character's that must still be found
        const QString slot_name = menu_icons ? CharMod::SlotIconName("MC_00", 0) : QStringLiteral("tc_MapChara_MC_0000^l");
        const QString game_name = menu_icons ? QStringLiteral("tc_Chara_Mario^l") : QStringLiteral("tc_MapChara_Mario^l");
        const int li = menu_out.find(member);
        QVERIFY(li >= 0);
        MenuMerge::Archive icons;
        QByteArray inner = menu_out.members[li].data;
        QVERIFY(icons.read(inner.startsWith("Yaz0") ? MenuMerge::Yaz0Decode(inner) : inner));
        for (const auto& m : icons.members)
            if (m.data.startsWith("BNTX"))
                for (const QString& name : Bntx::Names(m.data))
                    if (!Bntx::DictFinds(m.data, name)) qWarning() << "not found by the dictionary:" << name;
        for (const auto& m : icons.members)
            if (m.data.startsWith("BNTX")) {
                qInfo() << "slot icons:" << Bntx::Names(m.data).filter(QStringLiteral("MC_00"));
                QVERIFY(Bntx::DictFinds(m.data, slot_name));
                QVERIFY(Bntx::DictFinds(m.data, game_name));
                if (const QString dump = qEnvironmentVariable("KARTRECOMP_TEST_ICON_PNG"); !dump.isEmpty()) {
                    QString e;
                    const auto pic = CtgpCeremony::DecodeTexture(m.data, &e, slot_name);
                    QVERIFY2(!pic.isNull(), qPrintable(e));
                    QFile out_raw(dump); // raw RGBA, w x h
                    QVERIFY(out_raw.open(QIODevice::WriteOnly));
                    out_raw.write(pic.px);
                    qInfo() << "icon" << pic.w << pic.h;
                }
            }
    }
    // opt-in: KARTRECOMP_TEST_CHAR_ROMFS (a character mod's romfs), KARTRECOMP_TEST_VANILLA_UI (folder with the game's UI/<lang>/message.sarc)
    void realModNames() {
        const QString romfs = qEnvironmentVariable("KARTRECOMP_TEST_CHAR_ROMFS"), vanilla = qEnvironmentVariable("KARTRECOMP_TEST_VANILLA_UI");
        if (romfs.isEmpty() || vanilla.isEmpty()) QSKIP("no real character mod given");
        QTemporaryDir tmp;
        const QString base = qEnvironmentVariable("KARTRECOMP_TEST_CHAR_BASE", "Yoshi");
        Put(tmp.path() + "/chars/MC_00/info.json", QJsonDocument(QJsonObject{{"name", "real"}, {"characters", QJsonArray{base}}}).toJson());
        QVERIFY(QFile::link(romfs, tmp.path() + "/chars/MC_00/romfs"));
        const auto list = CharMod::List(tmp.path() + "/chars");
        const QStringList labels = CharMod::NameLabels(tmp.path() + "/chars", list.first(), vanilla);
        qInfo() << "name labels:" << labels;
        QVERIFY(!labels.isEmpty());
        const auto own = CharMod::ModNames(tmp.path() + "/chars", list.first()); // the launcher's default names
        qInfo() << "mod's own names:" << own;
        QVERIFY(!own.value(base).isEmpty());
        QVERIFY(!own.value(base).contains(QChar(0x0e)));
        const QString out = qEnvironmentVariable("KARTRECOMP_TEST_OUT", tmp.path() + "/names");
        QString error;
        QVERIFY2(CharMod::WriteNamesMod(tmp.path() + "/chars", list, vanilla, out, &error), qPrintable(error));
        QVERIFY(QFileInfo::exists(out + "/romfs/UI/USen/message.sarc"));
    }
    void nameLabels() {
        QCOMPARE(CharMod::NameLabel("Yoshi"), 1004);
        QCOMPARE(CharMod::NameLabel("Link"), 1034);
        QCOMPARE(CharMod::NameLabel("LinkBotw"), 1034); // both Link outfits share one name
        QCOMPARE(CharMod::NameLabel("AnimalGirlA"), 1053);
        QCOMPARE(CharMod::NameLabel("Nobody"), 0);
    }
    // opt-in, like realModNames with a two-driver mod (KARTRECOMP_TEST_CHAR_BASE="Link,LinkBotw"): a name typed for the second outfit
    // gets its own label "<slot>_1034_LinkBotw"; the first keeps the mod's text
    void realTypedNames() {
        const QString romfs = qEnvironmentVariable("KARTRECOMP_TEST_CHAR_ROMFS"), vanilla = qEnvironmentVariable("KARTRECOMP_TEST_VANILLA_UI");
        const QStringList drivers = qEnvironmentVariable("KARTRECOMP_TEST_CHAR_BASE").split(',', Qt::SkipEmptyParts);
        if (romfs.isEmpty() || vanilla.isEmpty() || drivers.size() < 2) QSKIP("no real two-driver character mod given");
        QTemporaryDir tmp;
        Put(tmp.path() + "/chars/MC_00/info.json",
            QJsonDocument(QJsonObject{{"name", "real"}, {"characters", QJsonArray::fromStringList(drivers)}}).toJson());
        QVERIFY(QFile::link(romfs, tmp.path() + "/chars/MC_00/romfs"));
        const QJsonObject settings{{"char_mods", QJsonObject{{"MC_00", QJsonObject{{"mode", "slot"},
                                                                                   {"names", QJsonObject{{drivers.at(1), "Jesse"}}}}}}}};
        const auto list = CharMod::Slots(tmp.path() + "/chars", settings);
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.first().names.value(drivers.at(1)), QString("Jesse"));
        const QString out = qEnvironmentVariable("KARTRECOMP_TEST_OUT", tmp.path() + "/names");
        QString error;
        QVERIFY2(CharMod::WriteNamesMod(tmp.path() + "/chars", list, vanilla, out, &error), qPrintable(error));
        QFile f(out + "/romfs/UI/USen/message.sarc");
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray data = f.readAll();
        const QString label = QString("MC_00_%1_%2").arg(CharMod::NameLabel(drivers.at(1))).arg(drivers.at(1));
        QVERIFY(data.contains(label.toLatin1()));
        QVERIFY(data.contains(QByteArray("J\0e\0s\0s\0e\0", 10)));

        // An override on the first outfit must not replace the shared default.
        auto firstOnly = list;
        firstOnly.first().names.clear();
        firstOnly.first().names.insert(drivers.first(), "First only");
        const QString separate = tmp.path() + "/first";
        QVERIFY2(CharMod::WriteNamesMod(tmp.path() + "/chars", firstOnly, vanilla, separate, &error), qPrintable(error));
        QFile first(separate + "/romfs/UI/USen/message.sarc");
        QVERIFY(first.open(QIODevice::ReadOnly));
        const QByteArray archive = first.readAll();
        QVERIFY(archive.contains(QString("MC_00_%1_%2").arg(CharMod::NameLabel(drivers.first())).arg(drivers.first()).toLatin1()));
        QVERIFY(!archive.contains(label.toLatin1()));
    }
    // opt-in: the menu merge (mods that replace menu archives, "!Merged menus") keeps the slots' icons.
    // KARTRECOMP_TEST_ICON_MOD = a mod folder with romfs/UI/cmn/{menu,common}.sarc made by MakeSlotIcons, KARTRECOMP_TEST_OTHER_MODS =
    // more mod folders (':'-separated, loading after it), KARTRECOMP_TEST_VANILLA_CMN = the game's UI/cmn
    void realMerge() {
        const QString icons = qEnvironmentVariable("KARTRECOMP_TEST_ICON_MOD"), cmn = qEnvironmentVariable("KARTRECOMP_TEST_VANILLA_CMN");
        if (icons.isEmpty() || cmn.isEmpty()) QSKIP("no icon mod given");
        QStringList dirs{icons};
        dirs += qEnvironmentVariable("KARTRECOMP_TEST_OTHER_MODS").split(QLatin1Char(':'), Qt::SkipEmptyParts);
        MenuMerge::Baseline base;
        QVERIFY(base.load(QString::fromUtf8(KARTRECOMP_SOURCE_DIR "/data/mk8d-3.0.4/ui_cmn_hashes.txt")));
        QTemporaryDir out;
        QString error;
        QStringList report;
        QVERIFY2(MenuMerge::Merge(dirs, cmn, base, out.path(), &error, &report) > 0, qPrintable(error));
        for (const QString& l : report) if (l.contains("CharaIcon")) qInfo() << l;
        const auto bntx_of = [](const QString& path, const QString& member) {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return QByteArray();
            QByteArray raw = f.readAll();
            if (raw.startsWith("Yaz0")) raw = MenuMerge::Yaz0Decode(raw);
            MenuMerge::Archive a, inner;
            if (!a.read(raw) || a.find(member) < 0) return QByteArray();
            QByteArray d = a.members[a.find(member)].data;
            if (!inner.read(d.startsWith("Yaz0") ? MenuMerge::Yaz0Decode(d) : d)) return QByteArray();
            for (const auto& m : inner.members)
                if (m.data.startsWith("BNTX")) return m.data;
            return QByteArray();
        };
        for (const auto& [file, member, name] : {std::tuple{QStringLiteral("menu.sarc"), QStringLiteral("mn_L_CharaIcon_00.szs"), QStringLiteral("tc_Chara_MC_0000^l")},
                                                 std::tuple{QStringLiteral("common.sarc"), QStringLiteral("cm_L_CharaIcon_00.szs"), QStringLiteral("tc_MapChara_MC_0000^l")}}) {
            const QByteArray merged = bntx_of(out.path() + "/romfs/UI/cmn/" + file, member);
            const QByteArray ours = bntx_of(icons + "/romfs/UI/cmn/" + file, member);
            QVERIFY2(!merged.isEmpty(), qPrintable(file));
            QVERIFY2(Bntx::DictFinds(merged, name), qPrintable(name));
            QString e;
            const auto a = CtgpCeremony::DecodeTexture(merged, &e, name), b = CtgpCeremony::DecodeTexture(ours, &e, name);
            QVERIFY2(!a.isNull() && a.px == b.px, qPrintable(file + ": the slot's icon changed in the merge"));
        }
    }
    void tabWithPages() {
        const QJsonObject w{{"type", "char_mods"}, {"key", "c"}};
        const QJsonObject ok{{"title", "More"}, {"pages", QJsonArray{QJsonObject{{"title", "Characters"}, {"widgets", QJsonArray{w}}}}}};
        QVERIFY(Plugin::ValidateTab(ok).isEmpty());
        QJsonObject both = ok;
        both.insert("widgets", QJsonArray{w});
        QVERIFY(!Plugin::ValidateTab(both).isEmpty());
        const QJsonObject dup{{"title", "More"}, {"pages", QJsonArray{QJsonObject{{"title", "A"}, {"widgets", QJsonArray{w}}},
                                                                       QJsonObject{{"title", "B"}, {"widgets", QJsonArray{w}}}}}};
        QVERIFY(!Plugin::ValidateTab(dup).isEmpty()); // keys are unique across pages
    }
};

QTEST_GUILESS_MAIN(TestCharMod)
#include "test_char_mod.moc"
