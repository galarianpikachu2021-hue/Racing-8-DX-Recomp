// SPDX-License-Identifier: GPL-3.0-or-later
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QtTest>

#include "more_cups.h"
#include "track_mod.h"

class TestMoreCups : public QObject {
    Q_OBJECT
private slots:
    void defaultsAddNothing() { QVERIFY(MoreCups::BuildExtraTables({}).isEmpty()); }
    void importedTracksMakeNewGps() {
        const QString tables = "course 0 Gu_A Gu_A_00 base=0 name=1\ncourse 38 Ggc_SherbetLand Ggc_SherbetLand_00 index=37 base=37 name=1449 platform=1467 slot=1 author=600001 bgm=37\n";
        QList<TrackMod::Imported> list;
        for (int i = 0; i < 4; ++i) list.append({QString("MT_0%1").arg(i), "x", "Ggc_SherbetLand"});
        const QString t = MoreCups::BuildExtraTables({}, list, tables);
        QVERIFY(t.contains("course+ Ggc_SherbetLand Ggc_SherbetLand_00 base=37 name=1449 platform=1467 author=600001 bgm=37 files=MT_00"));
        QVERIFY(t.contains("cup+ label=700000 icon=Boo courses=188,189,190,191"));
        QJsonObject mods;
        mods.insert("MT_01", QJsonObject{{"mode", "replace"}});
        QVERIFY(!MoreCups::BuildExtraTables(QJsonObject{{"track_mods", mods}}, list, tables).contains("cup+")); // 3 tracks only
    }
    void disabledTrackMakesGpUnplayable() {
        QJsonObject tracks;
        tracks.insert("track01", QJsonObject{{"on", false}});
        const QString t = MoreCups::BuildExtraTables(QJsonObject{{"tracks", tracks}});
        QVERIFY(!t.contains("cupset 24 ")); // 3 tracks: stays as it is
    }
    void cupNames() {
        QJsonObject cups;
        cups.insert("gp02", QJsonObject{{"name", "Retro Cup"}});
        cups.insert("gp17", QJsonObject{{"name", "  "}});
        const QJsonObject settings{{"cups", cups}};
        const auto names = MoreCups::CupNames(settings);
        QCOMPARE(names.size(), 1);
        QCOMPARE(names.value(MoreCups::kNameLabel + 1), QString("Retro Cup"));
        QVERIFY(MoreCups::BuildExtraTables(settings).contains("cupset 25 label=700101\n"));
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
    void movedTrackJoinsOtherGp() {
        QJsonObject tracks;
        tracks.insert("track00", QJsonObject{{"cup", "Placeholder GP 2"}});
        const QString t = MoreCups::BuildExtraTables(QJsonObject{{"tracks", tracks}});
        QVERIFY(!t.contains("cupset 24 ") && !t.contains("cupset 25 ")); // GP 1 has three, GP 2 five
    }
};
QTEST_MAIN(TestMoreCups)
#include "test_more_cups.moc"
