// SPDX-License-Identifier: GPL-3.0-or-later
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QtTest>

#include "more_cups.h"
#include "cup_icon.h"
#include "char_mod.h"
#include "mod_addon.h"
#include "bntx_edit.h"
#include "layout_edit.h"
#include "menu_merge.h"
#include "track_mod.h"

namespace {
const QString kTables = "course 0 Gu_A Gu_A_00 base=0 name=1\ncourse 1 Ggc_SherbetLand Ggc_SherbetLand_00 index=37 base=37 name=1449 platform=1467 slot=1 author=600001 bgm=37\n"
                        "course 2 Bsfc_Battle1 Bsfc_Battle1_00 index=69 base=69 name=11403 platform=1466 slot=2 author=600001 bgm=69 cup=-2\n";
QList<TrackMod::Imported> Four() {
    QList<TrackMod::Imported> list;
    for (int i = 0; i < 4; ++i) list.append({QString("MT_0%1").arg(i), "x", "Ggc_SherbetLand"});
    return list;
}
} // namespace

class TestMoreCups : public QObject {
    Q_OBJECT
private slots:
    void nothingImportedAddsNothing() { QVERIFY(MoreCups::BuildExtraTables({}, {}, kTables).isEmpty()); }
    void fourTracksMakeACup() {
        const QString t = MoreCups::BuildExtraTables({}, Four(), kTables);
        QVERIFY(t.contains("course+ Ggc_SherbetLand Ggc_SherbetLand_00 base=37 name=1449 platform=1467 author=600001 bgm=37 files=MT_00"));
        QVERIFY(t.contains("cup+ label=700100 icon=MC01 courses=3,4,5,6")); // ids follow the three courses of kTables
    }
    void replacedTrackLeavesThree() {
        QJsonObject mods;
        mods.insert("MT_01", QJsonObject{{"mode", "replace"}});
        const QString t = MoreCups::BuildExtraTables(QJsonObject{{"track_mods", mods}}, Four(), kTables);
        QVERIFY(!t.contains("cup+"));
        QCOMPARE(t.count("course+"), 3);
    }
    void arenaGoesToTheArenaScreen() {
        QList<TrackMod::Imported> list = Four();
        TrackMod::Imported arena{"MT_04", "gba_battle_course_1_fa084", "Bsfc_Battle1"};
        arena.own_picture = true;
        list.append(arena);
        QVERIFY(list.last().arena() && !list.first().arena());
        const QString t = MoreCups::BuildExtraTables({}, list, kTables);
        // never in a cup; its own name label (the later field wins), no platform tag, the base's picture
        QVERIFY(t.contains("course+ Bsfc_Battle1 Bsfc_Battle1_00 base=69 name=11403 platform=1466 author=600001 bgm=69 name=700300 platform=-1 files=MT_04 arena=1"));
        QVERIFY(t.contains("cup+ label=700100 icon=MC01 courses=3,4,5,6"));
        for (const auto& p : MoreCups::Place({}, list)) QVERIFY(p.slug != "MT_04");
        const auto names = MoreCups::ArenaNames({}, list);
        QCOMPARE(names.value(700300), QString("GBA Battle Course 1"));
        QCOMPARE(names.value(700400), QString("GBA Battle Course 1")); // the title form the arena screen shows
        QJsonObject mods;
        mods.insert("MT_04", QJsonObject{{"mode", "replace"}});
        QVERIFY(!MoreCups::BuildExtraTables(QJsonObject{{"track_mods", mods}}, list, kTables).contains("arena=1"));
        QVERIFY(MoreCups::ArenaNames(QJsonObject{{"track_mods", mods}}, list).isEmpty());
        QCOMPARE(MoreCups::PrettyName("bob-omb_battlefield_crashfix_98566"), QString("Bob-omb Battlefield Crashfix")); // site ids dropped
        QCOMPARE(MoreCups::PrettyName("gba_battle_course_1"), QString("GBA Battle Course 1"));
    }
    void chosenPlaces() {
        QJsonObject mods;
        mods.insert("MT_03", QJsonObject{{"cup", "Custom GP 2"}, {"slot", 3}});
        const auto placed = MoreCups::Place(QJsonObject{{"track_mods", mods}}, Four());
        QCOMPARE(placed.size(), 4);
        for (const auto& p : placed) {
            if (p.slug == "MT_03") QVERIFY(p.gp == 2 && p.slot == 3);
            else QCOMPARE(p.gp, 1);
        }
        QVERIFY(MoreCups::PlayableCups(placed).isEmpty()); // GP 1 has three, GP 2 one
        mods.insert("MT_02", QJsonObject{{"cup", "Custom GP 2"}, {"slot", 3}}); // same place: the earlier mod keeps it, the later one
        for (const auto& p : MoreCups::Place(QJsonObject{{"track_mods", mods}}, Four())) {   // gets the GP's first free place
            if (p.slug == "MT_02") QVERIFY(p.gp == 2 && p.slot == 3);
            if (p.slug == "MT_03") QVERIFY(p.gp == 2 && p.slot == 1);
        }
    }
    void names() {
        QJsonObject cups;
        cups.insert("gp02", QJsonObject{{"name", "Retro Cup"}});
        const auto n = MoreCups::CupNames(QJsonObject{{"cups", cups}});
        QCOMPARE(n.size(), 8);
        QCOMPARE(n.value(MoreCups::kNameLabel), QString("Custom Cup 1"));
        QCOMPARE(n.value(MoreCups::kNameLabel + 1), QString("Retro Cup"));
        QCOMPARE(MoreCups::IconName(3), QString("MC03"));
    }
    void cupScreenIcons() { // opt-in: KARTRECOMP_TEST_CTGP_MENU=<CTGP DX Cups/romfs/UI/cmn/menu.sarc>
        const QString path = qEnvironmentVariable("KARTRECOMP_TEST_CTGP_MENU");
        if (path.isEmpty()) QSKIP("KARTRECOMP_TEST_CTGP_MENU not set");
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        MenuMerge::Archive menu, layout;
        QVERIFY(menu.read(f.readAll()));
        const int li = menu.find("mn_L_CupSlctBtn_00.szs");
        QVERIFY(li >= 0 && layout.read(MenuMerge::Yaz0Decode(menu.members[li].data)));
        for (auto& m : layout.members) {
            if (m.data.startsWith("BNTX")) {
                const QStringList before = Bntx::Names(m.data);
                QString error;
                const QByteArray out = Bntx::AddCopies(m.data, "ym_CupIconCoin^h", {"ym_CupIconMC01^h", "ym_CupIconMC02^h"}, 0x1c06, &error);
                QVERIFY2(!out.isEmpty(), qPrintable(error));
                QCOMPARE(Bntx::Names(out), (before + QStringList{"ym_CupIconMC01^h", "ym_CupIconMC02^h"}));
                for (const QString& n : Bntx::Names(out)) QVERIFY2(Bntx::DictFinds(out, n), qPrintable(n));
                QVERIFY(!Bntx::DictFinds(out, "ym_CupIconNone^h"));
            } else if (m.data.startsWith("FLAN") && m.data.contains("ym_CupIconCoin^h")) {
                QByteArray flan = m.data;
                QString error;
                QCOMPARE(Flan::AddPatternFrames(flan, "ym_CupIconCoin^h", {"ym_CupIconMC01^h"}, &error), 1);
                QCOMPARE(flan.size(), m.data.size() + 8 + 20); // one key + the name (17 bytes + 4 for its offset, padded)
            }
        }
    }
    void arenaScreenGetsTheLRHint() { // opt-in: KARTRECOMP_TEST_CTGP_MENU
        const QString path = qEnvironmentVariable("KARTRECOMP_TEST_CTGP_MENU");
        if (path.isEmpty()) QSKIP("KARTRECOMP_TEST_CTGP_MENU not set");
        QTemporaryDir dir;
        const QString out = dir.filePath("menu.sarc");
        QString error;
        QVERIFY2(CupIcon::MakeMenu(path, out, {}, true, &error), qPrintable(error));
        QFile f(out);
        QVERIFY(f.open(QIODevice::ReadOnly));
        MenuMerge::Archive menu, arena;
        QVERIFY(menu.read(f.readAll()));
        const int ai = menu.find("mn_BattleCourseSlct_00.szs");
        QVERIFY(ai >= 0 && arena.read(MenuMerge::Yaz0Decode(menu.members[ai].data)));
        bool layout = false, textures = false;
        const QStringList want{"ChargerUnderBtn_00^t"}; // the tabs' picture (the L / R glyphs are the common archive's)
        for (const auto& m : arena.members) {
            if (m.data.startsWith("FLYT")) {
                float x = 0, y = 0;
                QVERIFY(Flyt::PanePosition(m.data, "N_ArenaPage_00", &x, &y));
                QCOMPARE(y, 292.0f);
                QVERIFY(Flyt::HasPane(m.data, "L_LBtn_00") && Flyt::HasPane(m.data, "R_RBtn_00")); // CTGP DX's L / R hint
                for (const QString& t : want) QVERIFY2(Flyt::Textures(m.data).contains(t), qPrintable(t));
                layout = true;
            } else if (m.data.startsWith("BNTX")) {
                for (const QString& t : want) QVERIFY2(Bntx::DictFinds(m.data, t), qPrintable(t));
                for (const QString& t : Bntx::Names(m.data)) QVERIFY2(Bntx::DictFinds(m.data, t), qPrintable(t));
                textures = true;
            }
        }
        QVERIFY(layout && textures);
        // a second run on its own output changes nothing in the layout (the panes are there already)
        QVERIFY2(CupIcon::MakeMenu(out, dir.filePath("again.sarc"), {}, true, &error), qPrintable(error));
    }
    void cupAndCharacterIconsAcrossLaunches() {
        const QString menu = qEnvironmentVariable("KARTRECOMP_TEST_CTGP_MENU");
        const QString chars = qEnvironmentVariable("KARTRECOMP_TEST_CHARACTERS");
        if (menu.isEmpty() || chars.isEmpty()) QSKIP("set KARTRECOMP_TEST_CTGP_MENU and KARTRECOMP_TEST_CHARACTERS");
        QTemporaryDir root;
        const QString mods = root.filePath("mods/0100152000022000/");
        const QString suffix = "/romfs/UI/cmn/menu.sarc";
        const QString original = mods + "CTGP DX Cups" + suffix;
        const QString gp = mods + "!More GP icons" + suffix;
        const QString combined = mods + "!More Char icons" + suffix;
        QVERIFY(QDir().mkpath(QFileInfo(original).absolutePath()));
        QVERIFY(QFile::copy(menu, original));
        QString error;
        const auto imported = CharMod::List(chars);
        for (const auto colour : {Qt::red, Qt::blue}) {
            const QString source = ModAddon::IconSource(root.path(), "menu.sarc");
            QCOMPARE(source, original);
            QVERIFY2(CupIcon::MakeMenu(source, gp, {{"MC01", QColor(colour), {}}}, false, &error), qPrintable(error));
            QVERIFY2(CharMod::MakeSlotIcons(gp, combined, "mn_L_CharaIcon_00.szs", chars, imported, &error) > 0, qPrintable(error));
            QFile f(combined);
            QVERIFY(f.open(QIODevice::ReadOnly));
            MenuMerge::Archive archive, layout;
            QVERIFY(archive.read(f.readAll()));
            const int index = archive.find("mn_L_CupSlctBtn_00.szs");
            QVERIFY(index >= 0 && layout.read(MenuMerge::Yaz0Decode(archive.members[index].data)));
            int count = 0;
            for (const auto& m : layout.members) {
                if (!m.data.startsWith("BNTX")) continue;
                count += Bntx::Names(m.data).count("ym_CupIconMC01^h");
                for (const auto& name : Bntx::Names(m.data)) QVERIFY2(Bntx::DictFinds(m.data, name), qPrintable(name));
            }
            QCOMPARE(count, 1);
        }
    }
    void trackModPaths() {
        QCOMPARE(TrackMod::RomfsPath("Mod/romfs/Course/Cnsw_31/course_model.szs"), QString("Course/Cnsw_31/course_model.szs"));
        QCOMPARE(TrackMod::RomfsPath("Sherbet/Course/Ggc_SherbetLand/course_model.szs"), QString("Course/Ggc_SherbetLand/course_model.szs"));
        QVERIFY(TrackMod::RomfsPath("Mod/exefs/x.ips").isEmpty());
        QVERIFY(TrackMod::RomfsPath("Mod/readme.txt").isEmpty());
        QCOMPARE(TrackMod::ExtraPath("Course/Cnsw_31/Course_Cnsw_31.bars", "Cnsw_31", "MT_00"), QString("Course/MT_00/Course_Cnsw_31.bars"));
        QCOMPARE(TrackMod::ExtraPath("MapObj/RockRm/RockRm.bfres", "Cnsw_34", "MT_01"), QString("Course/MT_01/MapObj/RockRm/RockRm.bfres"));
        QCOMPARE(TrackMod::ExtraPath("Audio/Resource/Stream/pBGM_Cnsw_31_N.bfstm", "Cnsw_31", "MT_00"), QString("Audio/Resource/Stream/pBGM_MT_00_N.bfstm"));
        QVERIFY(TrackMod::ExtraPath("Audio/Resource/Stream/BGM_FINAL_LAP.bfstm", "Cnsw_31", "MT_00").isEmpty());
        QVERIFY(TrackMod::ExtraPath("UI/cmn/menu/ym_CoursePict_DLC17_00^u.bntx", "Cnsw_31", "MT_00").isEmpty());
        QCOMPARE(TrackMod::ExtraPath("UI/cmn/menu/ym_CoursePict_Bsfc_Battle1_00^u.bntx", "Bsfc_Battle1", "MT_04"),
                 QString("UI/cmn/menu/ym_CoursePict_MT_04_00^u.bntx")); // its own picture, under its own name
    }
    void realZips() { // opt-in: KARTRECOMP_TEST_TRACK_ZIPS=<a.zip:b.zip>, KARTRECOMP_TEST_TRACK_OUT=<dir>, KARTRECOMP_TEST_TRACK_TABLES=<ctgp_tables.txt>
        const QByteArray zips = qgetenv("KARTRECOMP_TEST_TRACK_ZIPS");
        if (zips.isEmpty()) QSKIP("set KARTRECOMP_TEST_TRACK_ZIPS to try real track mod zips");
        const QString out = QString::fromLocal8Bit(qgetenv("KARTRECOMP_TEST_TRACK_OUT"));
        QFile tf(QString::fromLocal8Bit(qgetenv("KARTRECOMP_TEST_TRACK_TABLES")));
        QVERIFY(tf.open(QIODevice::ReadOnly));
        const QString tables = QString::fromUtf8(tf.readAll());
        QStringList folders;
        for (const QString& l : tables.split('\n'))
            if (l.startsWith("course ")) folders << l.split(' ').value(2);
        QDir(out + "/tracks").removeRecursively();
        for (const QString& z : QString::fromLocal8Bit(zips).split(':')) {
            QString error;
            TrackMod::Imported info;
            QVERIFY2(TrackMod::Import(z, out + "/tracks", folders, &info, &error), qPrintable(z + ": " + error));
            qInfo() << info.slug << info.name << info.folder;
        }
        QString error;
        QVERIFY2(TrackMod::SyncMods(out + "/tracks", out + "/mods", {}, &error), qPrintable(error));
        const QString text = MoreCups::BuildExtraTables({}, TrackMod::List(out + "/tracks"), tables);
        QFile o(out + "/extra.txt");
        QVERIFY(o.open(QIODevice::WriteOnly));
        o.write(text.toUtf8());
        qInfo().noquote() << text;
    }
};
QTEST_MAIN(TestMoreCups)
#include "test_more_cups.moc"
