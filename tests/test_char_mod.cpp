// SPDX-License-Identifier: GPL-3.0-or-later
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "char_mod.h"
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
