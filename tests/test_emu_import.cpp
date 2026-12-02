// SPDX-License-Identifier: GPL-3.0-or-later
// Bringing files in from another emulator (app/src/emu_import.h): what is found, what is copied, and that the source stays untouched.
#include <QtTest>

#include "emu_import.h"
#include "mod_addon.h"

namespace {
void Write(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(bytes);
}
QByteArray Read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
}
// Every file below `dir` with its bytes, to compare before and after.
QMap<QString, QByteArray> Snapshot(const QString& dir) {
    QMap<QString, QByteArray> m;
    QDirIterator it(dir, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        m[it.filePath()] = Read(it.filePath());
    }
    return m;
}
} // namespace

class EmuImportTest : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    QString eden() const { return tmp.filePath("eden"); }
    void makeEden() {
        Write(eden() + "/keys/prod.keys", "prod = 1\n");
        Write(eden() + "/keys/title.keys", "title = 2\n");
        Write(eden() + "/nand/system/Contents/registered/a.nca", "AAAA");
        Write(eden() + "/nand/system/Contents/registered/b.nca", "BBBBBB");
        Write(eden() + "/load/0100152000022000/Cool Kart/romfs/Common/x.bin", "kart");
        Write(eden() + "/load/0100152000022000/Code Only/exefs/main.pchtxt", "patch");
        Write(eden() + "/load/0100152000022000/Old.disabled/romfs/y.bin", "off");
        // two profiles: the newer userdata.dat is the player's
        Write(eden() + "/nand/user/save/0000000000000000/00000000000000000000000000000000/0100152000022000/rp0000.dat", "ghost");
        Write(eden() + "/nand/user/save/0000000000000000/773A403E4C57BEE8BD513FE7C42B93A3/0100152000022000/userdata.dat", "SAVE-EDEN");
    }
private slots:
    void scanFindsEverything() {
        makeEden();
        const auto f = EmuImport::Scan({"Eden", eden()}, tmp.filePath("noconfig"));
        QCOMPARE(f.keys, eden() + "/keys/prod.keys");
        QCOMPARE(f.titleKeys, eden() + "/keys/title.keys");
        QCOMPARE(f.firmwareFiles, 2);
        QCOMPARE(f.firmwareBytes, qint64(10));
        QCOMPARE(f.modNames, QStringList({"Code Only", "Cool Kart"})); // disabled ones are not offered
        QVERIFY(f.saveDir.endsWith("773A403E4C57BEE8BD513FE7C42B93A3/0100152000022000"));
        QCOMPARE(f.saveBytes, qint64(9));
    }
    void gameDirsComeFromTheEmulatorSettings() {
        makeEden();
        Write(tmp.filePath("games/Mario Kart 8 Deluxe [0100152000022000][v0].nsp"), QByteArray(2'000'000, 'x'));
        Write(tmp.filePath("games/Other Game.nsp"), QByteArray(2'000'000, 'y'));
        Write(tmp.filePath("games/sub/mk8d-update.nsp"), QByteArray(2'000'000, 'z'));
        Write(tmp.filePath("cfg/qt-config.ini"),
              ("[UI]\nPaths\\gamedirs\\1\\path=SDMC\nPaths\\gamedirs\\2\\path=UserNAND\nPaths\\gamedirs\\3\\path=SysNAND\nPaths\\gamedirs\\4\\path=" +
               tmp.filePath("games") + "\nPaths\\gamedirs\\5\\path=/does/not/exist\n").toUtf8());
        const auto f = EmuImport::Scan({"Eden", eden()}, tmp.filePath("cfg"));
        QCOMPARE(f.gameDirs, QStringList({tmp.filePath("games")}));
        QCOMPARE(f.gameCandidates.size(), 2); // by name; the other game is not offered
    }
    void classifyByKind() {
        const auto g = EmuImport::Classify({"/a", "/b", "/c", "/d", "/e"}, [](const QString& p) {
            if (p == "/a") return EmuImport::Kind::Update;
            if (p == "/b") return EmuImport::Kind::Base;
            if (p == "/c" || p == "/d") return EmuImport::Kind::Dlc;
            return EmuImport::Kind::None;
        });
        QCOMPARE(g.base, QString("/b"));
        QCOMPARE(g.update, QString("/a"));
        QCOMPARE(g.dlc, QStringList({"/c", "/d"}));
    }
    void importCopiesAndTheSourceStaysUntouched() {
        makeEden();
        const auto before = Snapshot(eden());
        const auto to = DataLayout::FromRoots(tmp.filePath("kart/data"), tmp.filePath("kart/cache"));
        const auto f = EmuImport::Scan({"Eden", eden()}, tmp.filePath("noconfig"));
        std::atomic<bool> cancel{false};
        QCOMPARE(EmuImport::ImportKeys(f, to), QString());
        QCOMPARE(Read(to.keysFile()), QByteArray("prod = 1\n"));
        QCOMPARE(Read(QFileInfo(to.keysFile()).absolutePath() + "/title.keys"), QByteArray("title = 2\n"));
        QCOMPARE(EmuImport::ImportFirmware(f, to, {}, &cancel), QString());
        QCOMPARE(Read(to.firmwareDir() + "/b.nca"), QByteArray("BBBBBB"));
        int imported = 0;
        QCOMPARE(EmuImport::ImportMods(f, to, &imported, {}, &cancel), QString());
        QCOMPARE(imported, 1); // the code-only mod is skipped by the mod importer
        QVERIFY(QFileInfo::exists(to.dataRoot + "/mods/0100152000022000/Cool Kart/romfs/Common/x.bin"));
        QVERIFY(!QFileInfo::exists(to.dataRoot + "/mods/0100152000022000/Code Only"));
        QCOMPARE(EmuImport::ImportSave(f, to), QString());
        QCOMPARE(Read(to.dataRoot + "/saves/userdata.dat"), QByteArray("SAVE-EDEN"));
        // The other emulator's folder is exactly as it was.
        QCOMPARE(Snapshot(eden()), before);
        // A second import changes nothing it should not: same mods are not duplicated.
        imported = 0;
        QCOMPARE(EmuImport::ImportMods(f, to, &imported, {}, &cancel), QString());
        QCOMPARE(imported, 0);
        QCOMPARE(ModAddon::ListMods(to.dataRoot).size(), 1);
    }
    void anExistingSaveIsKept() {
        makeEden();
        const auto to = DataLayout::FromRoots(tmp.filePath("kart2/data"), tmp.filePath("kart2/cache"));
        Write(to.dataRoot + "/saves/userdata.dat", "MY-OWN-SAVE");
        const auto f = EmuImport::Scan({"Eden", eden()}, tmp.filePath("noconfig"));
        QCOMPARE(EmuImport::ImportSave(f, to), QString());
        QCOMPARE(Read(to.dataRoot + "/saves/userdata.dat"), QByteArray("SAVE-EDEN"));
        const auto backups = QDir(to.dataRoot + "/saves").entryList({"userdata.dat.before-import-*"}, QDir::Files);
        QCOMPARE(backups.size(), 1);
        QCOMPARE(Read(to.dataRoot + "/saves/" + backups[0]), QByteArray("MY-OWN-SAVE"));
    }
    void realEmulatorFolderIfAsked() {
        // Opt-in (KARTRECOMP_TEST_EMU_DIR=<an emulator's data folder>): scan only, prints what would be offered; nothing is copied.
        const QString dir = qEnvironmentVariable("KARTRECOMP_TEST_EMU_DIR");
        if (dir.isEmpty()) QSKIP("set KARTRECOMP_TEST_EMU_DIR to scan a real emulator folder");
        const auto f = EmuImport::Scan({QFileInfo(dir).fileName(), dir});
        qInfo().noquote() << "keys" << !f.keys.isEmpty() << "title.keys" << !f.titleKeys.isEmpty() << "| firmware files" << f.firmwareFiles << "(" << f.firmwareBytes / 1000000
                          << "MB ) | mods" << f.modNames.size() << "(" << f.modsBytes / 1000000 << "MB ) | save" << !f.saveDir.isEmpty() << f.saveTime.toString(Qt::ISODate) << f.saveBytes
                          << "bytes | game dirs" << f.gameDirs.size() << "| game candidates" << f.gameCandidates.size();
        for (const QString& c : f.gameCandidates) qInfo().noquote() << "  candidate:" << QFileInfo(c).fileName() << QFileInfo(c).size() / 1000000 << "MB";
        qInfo().noquote() << "detected sources:" << EmuImport::Detect().size();
    }
    void bigCopyIsFaithfulAndCancels() {
        const QString from = tmp.filePath("big/base.nsp"), to = tmp.filePath("kart3/content/base.nsp");
        QByteArray data(20 * 1024 * 1024 + 123, '\0');
        for (int i = 0; i < data.size(); i += 4099) data[i] = char(i / 4099);
        Write(from, data);
        qint64 last = 0;
        QCOMPARE(EmuImport::CopyBig(from, to, [&](qint64 done, qint64, const QString&) { last = done; }, nullptr), QString());
        QCOMPARE(Read(to), data);
        QVERIFY(last == data.size());
        QVERIFY(!QFileInfo::exists(to + ".part"));
        // Cancelled: no file and no half file.
        const QString to2 = tmp.filePath("kart3/content/other.nsp");
        std::atomic<bool> cancel{true};
        QVERIFY(!EmuImport::CopyBig(from, to2, {}, &cancel).isEmpty());
        QVERIFY(!QFileInfo::exists(to2));
        QVERIFY(!QFileInfo::exists(to2 + ".part"));
        QVERIFY(QFileInfo::exists(from)); // never touched
    }
};
QTEST_MAIN(EmuImportTest)
#include "test_emu_import.moc"
