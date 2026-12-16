// SPDX-License-Identifier: GPL-3.0-or-later
// The ceremony files of CTGP's cups: Yaz0 round trip, and (opt-in, with the user's own dumped files) the trophy and background.
// KARTRECOMP_TEST_CEREMONY=<folder with Trophy/C1_1/C1_1.szs, icon.bntx, picture.bntx> runs the second part; the results are written to
// KARTRECOMP_TEST_CEREMONY_OUT (default: a temporary folder that is removed).
#include <QFile>
#include <QtTest>

#include "ctgp_ceremony.h"

class TestCtgpCeremony : public QObject {
    Q_OBJECT
private slots:
    void yaz0RoundTrip() {
        QByteArray data;
        quint32 x = 12345;
        for (int i = 0; i < 200000; ++i) {
            x = x * 1103515245u + 12345u;
            data.append(static_cast<char>((i % 97 < 50) ? (i % 13) : ((x >> 16) & 0xFF))); // runs and noise
        }
        const QByteArray packed = CtgpCeremony::Yaz0Encode(data, QByteArray("ABCDEFGH"));
        QCOMPARE(packed.left(4), QByteArray("Yaz0"));
        QCOMPARE(packed.mid(8, 8), QByteArray("ABCDEFGH"));
        QVERIFY(packed.size() < data.size());
        QCOMPARE(CtgpCeremony::Yaz0Decode(packed), data);
        QCOMPARE(CtgpCeremony::Yaz0Decode(CtgpCeremony::Yaz0Encode(QByteArray("a"))), QByteArray("a"));
    }
    void buildForARealMod() {
        // KARTRECOMP_TEST_CEREMONY_MOD=<an imported "CTGP DX Cups" folder> and _VANILLA=<the dumped game files>: Build runs on a COPY of
        // the tables and the files it reads (the folder itself is never written).
        const QString mod = qEnvironmentVariable("KARTRECOMP_TEST_CEREMONY_MOD"), vanilla = qEnvironmentVariable("KARTRECOMP_TEST_CEREMONY_VANILLA");
        if (mod.isEmpty() || vanilla.isEmpty()) QSKIP("set KARTRECOMP_TEST_CEREMONY_MOD and KARTRECOMP_TEST_CEREMONY_VANILLA");
        QTemporaryDir work;
        work.setAutoRemove(qEnvironmentVariable("KARTRECOMP_TEST_CEREMONY_OUT").isEmpty());
        QVERIFY(QFile::copy(QDir(mod).filePath("ctgp_tables.txt"), work.filePath("ctgp_tables.txt")));
        for (const char* sub : {"UI/cmn/menu", "UI/cmn/race"}) {
            QDir().mkpath(work.filePath(QString("romfs/") + sub));
            for (const QString& f : QDir(QDir(mod).filePath(QString("romfs/") + sub)).entryList(QDir::Files))
                QVERIFY(QFile::copy(QDir(mod).filePath(QString("romfs/") + sub + "/" + f), work.filePath(QString("romfs/") + sub + "/" + f)));
        }
        QString error;
        const QString out = work.filePath("out");
        QVERIFY2(CtgpCeremony::Build(work.path(), out, vanilla, {}, &error), qPrintable(error));
        QVERIFY(!QDir(work.filePath("romfs/Trophy")).exists()); // nothing written into the CTGP folder
        qInfo() << QDir(QDir(out).filePath("romfs/Trophy/CTGP")).entryList(QDir::Files).size() << "trophies in" << out;
    }
    void ceremonyFilesFromRealInputs() {
        const QString in = qEnvironmentVariable("KARTRECOMP_TEST_CEREMONY");
        if (in.isEmpty()) QSKIP("set KARTRECOMP_TEST_CEREMONY to a folder with Trophy/C1_1/C1_1.szs, icon.bntx and picture.bntx");
        const QString out = qEnvironmentVariable("KARTRECOMP_TEST_CEREMONY_OUT");
        QTemporaryDir tmp;
        const QString out_dir = out.isEmpty() ? tmp.path() : out;
        QDir().mkpath(out_dir);
        const auto read = [&](const QString& name) {
            QFile f(QDir(in).filePath(name));
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        QString error;
        const QByteArray szs = read("Trophy/C1_1/C1_1.szs"), icon = read("icon.bntx"), picture = read("picture.bntx");
        QVERIFY(!szs.isEmpty() && !icon.isEmpty() && !picture.isEmpty());
        const QByteArray trophy = CtgpCeremony::MakeTrophy(szs, icon, &error);
        QVERIFY2(!trophy.isEmpty(), qPrintable(error));
        QFile t(QDir(out_dir).filePath("trophy.szs"));
        QVERIFY(t.open(QIODevice::WriteOnly));
        t.write(trophy);
        // The decoded archive keeps its size: only texture bytes changed.
        QCOMPARE(CtgpCeremony::Yaz0Decode(trophy).size(), CtgpCeremony::Yaz0Decode(szs).size());
        const QByteArray bg = CtgpCeremony::MakeAwardBg(picture, &error);
        QVERIFY2(!bg.isEmpty(), qPrintable(error));
        QCOMPARE(bg.size(), picture.size());
        QFile b(QDir(out_dir).filePath("awardbg.bntx"));
        QVERIFY(b.open(QIODevice::WriteOnly));
        b.write(bg);
        int w = 0, h = 0;
        const QByteArray px = CtgpCeremony::DecodeFirstTexture(icon, &w, &h, &error);
        QVERIFY2(!px.isEmpty(), qPrintable(error));
        QCOMPARE(w, 210);
        QCOMPARE(px.size(), w * h * 4);
    }
};

QTEST_GUILESS_MAIN(TestCtgpCeremony)
#include "test_ctgp_ceremony.moc"
