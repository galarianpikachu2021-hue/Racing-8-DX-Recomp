// SPDX-License-Identifier: GPL-3.0-or-later
// ReadCtgpTables against the user's own CTGP DX pack. The pack is not in the repository: the test runs when
// KARTRECOMP_TEST_CTGP_NRO names an extracted CTGPDX.nro (romfs/skyline/plugins/), and is skipped otherwise.
// Expected values: the plugin's tables as dumped by the emulator (tools/ctgp/emu_plugin.py export), see docs/dev/CTGP_PORT.md.
#include <QFile>
#include <QtTest>

#include "ctgp_convert.h"
#include "ctgp_tables.h"

class TestCtgpTables : public QObject {
    Q_OBJECT
private slots:
    void staleTablesAreRefreshedFromTheZip() {
        // Opt-in: KARTRECOMP_TEST_CTGP_ZIP=<the user's CTGP DX zip>. An old-format file (no music lines) is detected and replaced.
        const QString zip = qEnvironmentVariable("KARTRECOMP_TEST_CTGP_ZIP");
        if (zip.isEmpty()) QSKIP("set KARTRECOMP_TEST_CTGP_ZIP to the CTGP DX zip");
        QTemporaryDir dir;
        QFile old(dir.filePath("ctgp_tables.txt"));
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write("# old\ncourse 0 a b index=0\n");
        old.close();
        QVERIFY(!CtgpConvert::TablesCurrent(dir.path()));
        QString error;
        QVERIFY2(CtgpConvert::RefreshTables(zip, dir.path(), &error), qPrintable(error));
        QVERIFY(CtgpConvert::TablesCurrent(dir.path()));
        QVERIFY(QFileInfo::exists(dir.filePath("ctgp_tables.txt.bak")));
        QFile now(dir.filePath("ctgp_tables.txt"));
        QVERIFY(now.open(QIODevice::ReadOnly));
        const QByteArray text = now.readAll();
        QVERIFY(text.count("\ncourse ") >= 188);
        QVERIFY(text.count("\nmusic ") > 10);
        // Optional: keep the result for a test install (KARTRECOMP_TEST_CTGP_OUT=<file>).
        const QString keep = qEnvironmentVariable("KARTRECOMP_TEST_CTGP_OUT");
        if (!keep.isEmpty()) {
            QFile::remove(keep);
            QVERIFY(QFile::copy(dir.filePath("ctgp_tables.txt"), keep));
        }
    }
    void noMusicLinesMeansStale() {
        QTemporaryDir dir;
        QVERIFY(CtgpConvert::TablesCurrent(dir.path())); // nothing imported: nothing stale
        QFile f(dir.filePath("ctgp_tables.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("# x\ncourse 0 a b\n");
        f.close();
        QVERIFY(!CtgpConvert::TablesCurrent(dir.path()));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Append));
        f.write("music 40 0 0 1 2 3 4 5\n");
        f.close();
        QVERIFY(CtgpConvert::TablesCurrent(dir.path()));
    }
    // downloaded mods are read too: a cut or damaged archive is refused, never read past its end
    void truncatedArchivesAreRefused() {
        CtgpConvert::Msbt msbt;
        msbt.bom_and_header = QByteArray("\xff\xfe\x00\x00\x01\x03", 6);
        msbt.sections = {{"LBL1", {}}, {"TXT2", {}}};
        msbt.groups = QList<QList<QPair<QString, quint32>>>(3);
        msbt.add_label("1449", "GCN Sherbet Land");
        const QByteArray m = msbt.write();
        CtgpConvert::Sarc sarc;
        sarc.files.insert("Common.msbt", m);
        const QByteArray s = sarc.write();
        QVERIFY(CtgpConvert::Msbt().read(m));
        QVERIFY(CtgpConvert::Sarc().read(s));
        for (int n = 0; n < s.size(); ++n) QVERIFY2(!CtgpConvert::Sarc().read(s.left(n)), qPrintable(QString::number(n)));
        const int data_end = static_cast<int>(m.lastIndexOf(QByteArray("d\0\0\0", 4))) + 4; // the last character and terminator
        for (int n = 0; n < data_end; ++n) QVERIFY2(!CtgpConvert::Msbt().read(m.left(n)), qPrintable(QString::number(n)));
        const auto patched = [](QByteArray d, qsizetype at, const char* bytes, int len) { return d.replace(at, len, bytes, len); };
        QVERIFY(!CtgpConvert::Sarc().read(patched(s, 0x1A, "\xff\xff", 2))); // file count
        const qsizetype lbl = m.indexOf("LBL1") + 16, txt = m.indexOf("TXT2") + 16;
        QVERIFY(!CtgpConvert::Msbt().read(patched(m, lbl - 12, "\xf0\xff\xff\xff", 4))); // section size
        QVERIFY(!CtgpConvert::Msbt().read(patched(m, lbl, "\xff\xff\xff\x7f", 4)));      // group count
        QVERIFY(!CtgpConvert::Msbt().read(patched(m, lbl + 8, "\xff\xff\xff\x7f", 4)));  // group offset
        QVERIFY(!CtgpConvert::Msbt().read(patched(m, txt, "\xff\xff\xff\x7f", 4)));      // string count
        QVERIFY(!CtgpConvert::Msbt().read(patched(m, txt + 4, "\xff\xff\xff\x7f", 4)));  // string offset
    }
    void rejectsGarbage() {
        const auto r = ReadCtgpTables(QByteArray(4096, '\0'));
        QVERIFY(!r.ok);
        QVERIFY(!r.error.isEmpty());
    }
    void readsThePack() {
        const QString path = qEnvironmentVariable("KARTRECOMP_TEST_CTGP_NRO");
        if (path.isEmpty()) QSKIP("KARTRECOMP_TEST_CTGP_NRO not set (the user's CTGP DX pack is needed)");
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const auto r = ReadCtgpTables(f.readAll());
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.courses, 188);
        QCOMPARE(r.cups, 40);
        const QString t = QString::fromUtf8(r.text);
        QVERIFY(t.contains(QStringLiteral("course 124 CT_00 CT_00_00 index=123 base=82 name=500100 platform=500002 slot=0 author=600002 bgm=82 cup=24")));
        QVERIFY(t.contains(QStringLiteral("course 126 CT_02 CT_02_00 index=125 base=20 name=500141 platform=1462 slot=2 author=600004 bgm=92 cup=24")));
        QVERIFY(t.contains(QStringLiteral("cup 0 label=1301 icon=Mushroom courses=28,29,20,18")));
        QVERIFY(t.contains(QStringLiteral("cup 39 label=700015 icon=Coin courses=184,185,186,187")));
        QVERIFY(t.contains(QStringLiteral("rows_a_top 0,1,2,3,8,10,24,26,28,30,32,34,36,38")));
        QVERIFY(t.contains(QStringLiteral("rows_b_bottom 18,19,20,21,22,23")));
        // music sets: Vanilla Lake 1 (CTGPDX OST: "Vanilla Lake" (Remix), SNES, CTGP Deluxe Team); CT_09 has an Author's Pick set
        QVERIFY(t.contains(QStringLiteral("music 125 0 0 630021 1466 620000 -1 610100 1")));
        QVERIFY(t.contains(QStringLiteral("music 133 1 0 -1 -1 600001 -1 -1 1")));
    }
};

QTEST_GUILESS_MAIN(TestCtgpTables)
#include "test_ctgp_tables.moc"
