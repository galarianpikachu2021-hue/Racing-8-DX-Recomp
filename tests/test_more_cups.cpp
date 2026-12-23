// SPDX-License-Identifier: GPL-3.0-or-later
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QtTest>

#include "more_cups.h"
#include "cup_icon.h"
#include "ctgp_ceremony.h"
#include "char_mod.h"
#include "mod_addon.h"
#include "bntx_edit.h"
#include "layout_edit.h"
#include "menu_merge.h"
#include "track_mod.h"
#include "ctgp_convert.h"
#include <QTemporaryDir>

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
        QVERIFY(t.contains("course+ Ggc_SherbetLand Ggc_SherbetLand_00 base=37 author=600001 bgm=37 name=700500 platform=-1 files=MT_00"));
        QVERIFY(t.contains("cup+ label=700100 icon=MC01 courses=3,4,5,6")); // ids follow the three courses of kTables
    }
    void customTrackNames() {
        auto tracks = Four();
        tracks[0].name = "vanilla_lake_v11";
        tracks[1].name = QString(23, 'i') + QString::fromUtf8("🏁extra");
        const QJsonObject settings{{"track_mods", QJsonObject{{"MT_00", QJsonObject{{"cup", "Custom GP 2"}, {"slot", 4}}},
                                                            {"MT_02", QJsonObject{{"mode", "replace"}}},
                                                            {"MT_03", QJsonObject{{"on", false}}}}}};
        const auto names = MoreCups::TrackNames(settings, tracks);
        QCOMPARE(names.size(), 4);
        QCOMPARE(names.value(700507), "Vanilla Lake");
        QCOMPARE(names.value(700607), names.value(700507));
        QCOMPARE(names.value(700500), "I" + QString(22, 'i') + QString::fromUtf8("🏁"));
        QVERIFY(MoreCups::BuildExtraTables(settings, tracks, kTables).contains("name=700507 platform=-1 files=MT_00"));
    }
    void platformSubtags() {
        auto tracks = Four();
        tracks[0].name = "3ds_rock_rock_mountain_-_bcp_reforged";
        tracks[1].name = "mario_kart_world-styled_gcn_sherbet_land_retexture_";
        tracks[2].name = "ds_rainbow_road_v3fix";
        tracks[3].name = "[mkw]_desert_hills";
        const auto names = MoreCups::TrackNames({}, tracks);
        QCOMPARE(names.value(700500), "Rock Rock Mountain");
        QCOMPARE(names.value(700501), "Sherbet Land");
        QCOMPARE(names.value(700502), "Rainbow Road");
        QCOMPARE(names.value(700503), "Desert Hills");
        QCOMPARE(names.value(500006), "MKW");
        const auto tables = MoreCups::BuildExtraTables({}, tracks, kTables);
        QVERIFY(tables.contains("platform=1464 files=MT_00"));
        QVERIFY(tables.contains("platform=1467 files=MT_01"));
        QVERIFY(tables.contains("platform=1463 files=MT_02"));
        QVERIFY(tables.contains("platform=500006 files=MT_03"));
    }
    void tagAliasesAndChoice() {
        QString rest;
        QCOMPARE(TrackMod::TagOf("MK64 Royal Raceway", &rest), "N64");
        QCOMPARE(rest, "Royal Raceway");
        QCOMPARE(TrackMod::TagOf("Baby Park (MKDD)", &rest), "GCN");
        QCOMPARE(rest, "Baby Park");
        QCOMPARE(TrackMod::TagOf("GC - Dino Dino Jungle"), "GCN");
        QCOMPARE(TrackMod::TagOf("MK7 Piranha Plant Slide"), "3DS");
        QCOMPARE(TrackMod::TagOf("[Wii] Coconut Mall"), "Wii");
        QCOMPARE(TrackMod::TagOf("Tour Paris Promenade"), "Tour");
        QCOMPARE(TrackMod::TagOf("Grand Tour Speedway"), QString()); // a word inside the name
        QCOMPARE(TrackMod::TagOf("Wii"), QString());                // the whole title: no tag
        QCOMPARE(TrackMod::TagOf("Magic Cliffs"), QString());
        QCOMPARE(TrackMod::TagLabel("SNES"), 1466);
        QCOMPARE(TrackMod::TagLabel("none"), -1);
        auto tracks = Four();
        tracks[0].name = "Rock Rock Mountain";
        tracks[0].tag = "3DS"; // found at import (the mod's own texts)
        tracks[1].name = "GCN Sherbet Land";
        QJsonObject chosen{{"track_mods", QJsonObject{{"MT_01", QJsonObject{{"tag", "Wii"}}}, {"MT_02", QJsonObject{{"tag", "none"}}}}}};
        tracks[2].name = "DS Rainbow Road";
        const auto tables = MoreCups::BuildExtraTables(chosen, tracks, kTables);
        QVERIFY(tables.contains("platform=1464 files=MT_00"));
        QVERIFY(tables.contains("platform=1461 files=MT_01")); // the player's choice wins over the name
        QVERIFY(tables.contains("platform=-1 files=MT_02"));   // "none"
        QCOMPARE(MoreCups::TrackNames(chosen, tracks).value(700502), "Rainbow Road"); // the tag never stays in the name
    }
    void tagFromTheModsTexts() {
        QTemporaryDir dir;
        const QString romfs = dir.filePath("romfs");
        QDir().mkpath(romfs + "/UI/USen");
        CtgpConvert::Msbt msbt; // the smallest message table: an LBL1 with hash groups and a TXT2
        msbt.bom_and_header = QByteArray("\xff\xfe\x00\x00\x01\x03", 6);
        msbt.sections = {{"LBL1", {}}, {"TXT2", {}}};
        msbt.groups = QList<QList<QPair<QString, quint32>>>(101);
        msbt.add_label("1449", "GCN Sherbet Land");
        CtgpConvert::Sarc sarc;
        sarc.files.insert("Common.msbt", msbt.write());
        QFile f(romfs + "/UI/USen/message.sarc");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(sarc.write());
        f.close();
        QCOMPARE(TrackMod::DetectTag(romfs, "Sherbet Land"), "GCN");
        QCOMPARE(TrackMod::DetectTag(romfs, "Other Track"), QString());
        QCOMPARE(TrackMod::DetectTag(romfs, "N64 Frappe Snowland"), "N64"); // the name first
    }
    // "GCN - Baby Park" is a tag and a name, not a name with an extra after the dash
    void tagBeforeADash() {
        auto tracks = Four();
        tracks[0].name = "GCN - Baby Park";
        tracks[1].name = "Wii - Coconut Mall - Retexture";
        tracks[2].name = "Sunset Wilds - by someone";
        const auto names = MoreCups::TrackNames({}, tracks);
        QCOMPARE(names.value(700500), "Baby Park");
        QCOMPARE(names.value(700501), "Coconut Mall");
        QCOMPARE(names.value(700502), "Sunset Wilds");
        QVERIFY(MoreCups::BuildExtraTables({}, tracks, kTables).contains("platform=1467 files=MT_00"));
    }
    void modFolderNames() {
        QCOMPARE(TrackMod::ImportName("Bob-omb Battlefield/romfs/Course/Gu_City/course_model.szs", "download_98566.zip"),
                 "Bob-omb Battlefield");
        QCOMPARE(TrackMod::ImportName("pack/GCN Sunset/romfs/Course/Gu_City/file", "download.zip"), "GCN Sunset");
        QCOMPARE(TrackMod::ImportName("atmosphere/contents/0100152000022000/romfs/Course/Gu_City/file", "fallback.zip"), "fallback");
        QCOMPARE(TrackMod::ImportName("romfs/Course/Gu_City/file", "my_track.zip"), "my_track");
        auto tracks = Four();
        tracks[0].name = "bob-omb_battlefield_crashfix_98566";
        QCOMPARE(MoreCups::TrackNames({}, tracks).value(700500), "Bob-omb Battlefield");
    }
    void fullCustomGrid() {
        QList<TrackMod::Imported> tracks;
        for (int i = 0; i < 32; ++i) {
            const QString slug = QString("MT_%1").arg(i + 90, 2, 10, QLatin1Char('0'));
            tracks.append({slug, QString("GBA Track %1").arg(i), "Ggc_SherbetLand", true});
        }
        const auto names = MoreCups::TrackNames({}, tracks);
        const auto tables = MoreCups::BuildExtraTables({}, tracks, kTables);
        QCOMPARE(names.size(), 64);
        QCOMPARE(tables.count("cup+"), 8);
        for (int i = 0; i < 32; ++i) {
            QCOMPARE(names.value(700500 + i), QString("Track %1").arg(i));
            QVERIFY(tables.contains("name=" + QString::number(700500 + i) + " platform=1462 files=" + tracks[i].slug + "\n"));
            QVERIFY(tables.contains(" " + tracks[i].slug + "_00 "));
        }
    }
    void suppliedPictureWins() {
        QTemporaryDir dir;
        const QString menu = dir.filePath("MT_00/romfs/UI/cmn/menu");
        QVERIFY(QDir().mkpath(menu));
        QImage frame(640, 360, QImage::Format_RGB32);
        frame.fill(Qt::cyan);
        QVERIFY(frame.save(dir.filePath("MT_00/intro.ppm")));
        QVERIFY(frame.save(dir.filePath("MT_00/preview.png")));
        auto tracks = Four().mid(0, 1);
        tracks[0].folder = "Cnsw_31";
        const QString tables = "course 0 Cnsw_31 DLC17_00 base=91 name=11717 platform=1468";
        const QString output = dir.filePath("More track - MT_00/romfs/" + TrackMod::PicturePath("MT_00"));
        for (const auto& key : {"Other", "DLC17", "Cnsw_31"}) {
            QFile picture(dir.filePath("MT_00/romfs/" + TrackMod::PicturePath(key)));
            QVERIFY(picture.open(QIODevice::WriteOnly));
            picture.write(key);
            picture.close();
            QVERIFY(MoreCups::PrepareTrackPreviews({}, tracks, dir.path(), dir.path(), tables).isEmpty());
            QFile result(output);
            QVERIFY(result.open(QIODevice::ReadOnly));
            QCOMPARE(result.readAll(), QByteArray(key));
            QVERIFY(MoreCups::BuildExtraTables({}, tracks, tables).contains("course+ Cnsw_31 MT_00_00"));
        }
    }
    void gridPicture() {
        const QString menu = qEnvironmentVariable("KARTRECOMP_TEST_CTGP_MENU");
        if (menu.isEmpty()) QSKIP("KARTRECOMP_TEST_CTGP_MENU not set");
        QTemporaryDir dir;
        const QString relative = TrackMod::PicturePath("CT_00");
        const QString pattern = dir.filePath("CTGP DX Cups/romfs/" + relative);
        QVERIFY(QDir().mkpath(QFileInfo(pattern).absolutePath()));
        QVERIFY(QFile::copy(QFileInfo(menu).dir().filePath("menu/" + QFileInfo(relative).fileName()), pattern));
        auto tracks = Four().mid(0, 1);
        QCOMPARE(MoreCups::PrepareTrackPreviews({}, tracks, dir.path(), dir.path(), kTables), QStringList{"MT_00"});
        QVERIFY(tracks.first().own_picture);
        QVERIFY(QDir(dir.path()).mkdir("MT_00"));
        QImage frame(640, 360, QImage::Format_RGB32);
        frame.fill(Qt::black);
        QVERIFY(frame.save(dir.filePath("MT_00/intro.ppm")));
        QCOMPARE(MoreCups::PrepareTrackPreviews({}, tracks, dir.path(), dir.path(), kTables), QStringList{"MT_00"});
        for (int y = 0; y < 180; ++y)
            for (int x = 0; x < 640; ++x) frame.setPixelColor(x, y, Qt::green);
        QVERIFY(frame.save(dir.filePath("MT_00/intro.ppm")));
        QVERIFY(MoreCups::PrepareTrackPreviews({}, tracks, dir.path(), dir.path(), kTables).isEmpty());
        QFile output(dir.filePath("More track - MT_00/romfs/" + TrackMod::PicturePath("MT_00")));
        QVERIFY(output.open(QIODevice::ReadOnly));
        QString error;
        const auto decoded = CtgpCeremony::DecodeTexture(output.readAll(), &error);
        QVERIFY2(!decoded.isNull(), qPrintable(error));
        QVERIFY(uchar(decoded.px[(60 * 304 + 140) * 4 + 1]) > 200);
        QVERIFY(uchar(decoded.px[(150 * 304 + 140) * 4 + 1]) < 20);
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
    void customEmblemFillsRim() {
        const QString path = qEnvironmentVariable("KARTRECOMP_TEST_CTGP_MENU");
        if (path.isEmpty()) QSKIP("KARTRECOMP_TEST_CTGP_MENU not set");
        QTemporaryDir dir;
        QImage emblem(256, 256, QImage::Format_RGBA8888);
        emblem.fill(Qt::green);
        QString error;
        const QString output = dir.filePath("menu.sarc");
        QVERIFY2(CupIcon::MakeMenu(path, output, {{"MC01", Qt::red, emblem}}, false, &error), qPrintable(error));
        QFile file(output);
        QVERIFY(file.open(QIODevice::ReadOnly));
        MenuMerge::Archive menu, layout;
        QVERIFY(menu.read(file.readAll()));
        const int index = menu.find("mn_L_CupSlctBtn_00.szs");
        QVERIFY(index >= 0 && layout.read(MenuMerge::Yaz0Decode(menu.members[index].data)));
        const auto check = [](const CtgpCeremony::Rgba& pixels) {
            QVERIFY(!pixels.isNull());
            QImage image(reinterpret_cast<const uchar*>(pixels.px.constData()), pixels.w, pixels.h, QImage::Format_RGBA8888);
            const int c = pixels.w / 2;
            const int r = c - qRound(pixels.w / 7.0);
            const auto green = [&](int x, int y) { return qGreen(image.pixel(x, y)) > 200; };
            for (int sign : {-1, 1}) {
                QVERIFY(green(c + sign * (r - 3), c));
                QVERIFY(green(c, c + sign * (r - 3)));
                QVERIFY(!green(c + sign * (r + 3), c));
                QVERIFY(!green(c, c + sign * (r + 3)));
            }
            QVERIFY(!green(c + r - 6, c + r - 6));
        };
        bool found = false;
        for (const auto& m : layout.members) {
            if (!m.data.startsWith("BNTX")) continue;
            check(CtgpCeremony::DecodeTexture(m.data, &error, "ym_CupIconMC01^h"));
            found = true;
        }
        QVERIFY(found);
        const QString race = QFileInfo(path).dir().filePath("race");
        if (!QDir(race).exists()) return;
        QVERIFY2(CupIcon::Make(race, dir.path(), "MC01", Qt::red, emblem, &error), qPrintable(error));
        QFile icon(dir.filePath("ym_CupIconMC01_130x130^h.bntx"));
        QVERIFY(icon.open(QIODevice::ReadOnly));
        check(CtgpCeremony::DecodeTexture(icon.readAll(), &error));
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
