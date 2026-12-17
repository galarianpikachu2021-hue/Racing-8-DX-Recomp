// SPDX-License-Identifier: GPL-3.0-or-later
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
        const QString out = qEnvironmentVariable("KARTRECOMP_TEST_OUT", tmp.path() + "/names");
        QString error;
        QVERIFY2(CharMod::WriteNamesMod(tmp.path() + "/chars", list, vanilla, out, &error), qPrintable(error));
        QVERIFY(QFileInfo::exists(out + "/romfs/UI/USen/message.sarc"));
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
