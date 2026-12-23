// SPDX-License-Identifier: GPL-3.0-or-later
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QDateTime>
#include <QtTest>

#include "plugin.h"
#include "plugin_migrate.h"

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

namespace {
void Put(const QString& path, const QByteArray& data = "x") {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}
QByteArray Read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
/// A moved-in kart mod named `name`; returns its slug.
QString MoveKart(const QString& config, const QString& mods, const QString& name, const QByteArray& body) {
    Put(mods + "/" + name + "/romfs/Kart/Body/BodyK_Spo.szs", body);
    QStringList slugs;
    QString error;
    PluginMigrate::MoveIn(mods + "/" + name, true, config, {}, &slugs, &error);
    return slugs.value(0);
}
PluginMigrate::Entry Find(const QString& config, const QString& name) {
    for (const auto& e : PluginMigrate::Library(config))
        if (e.name == name) return e;
    return {};
}
} // namespace

class TestPluginMigrate : public QObject {
    Q_OBJECT
private slots:
    void classify() {
        QTemporaryDir tmp;
        const QString m = tmp.path();
        const QStringList courses{"Gu_FirstCircuit", "Gu_WaterPark"};
        Put(m + "/kart/romfs/Kart/Body/BodyK_Spo.szs");
        Put(m + "/kart/romfs/Kart/Arm/ArmK_Std.szs");
        Put(m + "/char/romfs/Driver/Yoshi.szs");
        Put(m + "/char/romfs/Kart/Body/BodyK_Std.szs");
        Put(m + "/track/romfs/Course/Gu_WaterPark/course_model.szs");
        Put(m + "/pack/romfs/Course/Gu_WaterPark/course_model.szs");
        Put(m + "/pack/romfs/Course/Gu_FirstCircuit/course_model.szs");
        Put(m + "/item/romfs/RaceCommon/Item/ItemKiller/ItemKiller.bfres");
        QCOMPARE(PluginMigrate::Classify(m + "/kart", courses), PluginMigrate::Kind::Kart);
        QCOMPARE(PluginMigrate::Classify(m + "/char", courses), PluginMigrate::Kind::Character);
        QCOMPARE(PluginMigrate::Classify(m + "/track", courses), PluginMigrate::Kind::Track);
        QCOMPARE(PluginMigrate::Classify(m + "/pack", courses), PluginMigrate::Kind::None);
        QCOMPARE(PluginMigrate::Classify(m + "/item", courses), PluginMigrate::Kind::None);
    }
    // a kart mod goes in (arm parts kept, on = Replace, original kept), then back out exactly as it was
    void kartRoundTrip() {
        QTemporaryDir tmp;
        const QString config = tmp.path() + "/config", mods = tmp.path() + "/mods";
        const QString mod = mods + "/Boat kart";
        Put(mod + "/romfs/Kart/Body/BodyK_Spo.szs", "body");
        Put(mod + "/romfs/Kart/Arm/ArmK_Std.szs", "arm");
        Put(mod + "/readme.txt", "hi");
        QStringList slugs;
        QString error;
        QVERIFY2(PluginMigrate::MoveIn(mod, true, config, {}, &slugs, &error), qPrintable(error));
        QCOMPARE(slugs, QStringList{"MK_00"});
        QVERIFY(!QFileInfo::exists(mod));
        const QString entry = PluginMigrate::DataDir(config) + "/karts/MK_00";
        QCOMPARE(Read(entry + "/romfs/Kart/Body/BodyK_Spo.szs"), QByteArray("body"));
        QCOMPARE(Read(entry + "/romfs/Kart/Arm/ArmK_Std.szs"), QByteArray("arm"));
        QCOMPARE(Plugin::LoadSettings(config, "more-than-ctgp").value("kart_mods").toObject().value("MK_00").toInt(), 1);
        const auto lib = PluginMigrate::Library(config);
        QCOMPARE(lib.size(), 1);
        QCOMPARE(lib[0].name, QString("Boat kart"));
        QCOMPARE(lib[0].original, QString("Boat kart"));
        QString name;
        bool on = false;
        QStringList removed;
        QVERIFY2(PluginMigrate::MoveOut(lib[0], config, mods, &name, &on, &removed, &error), qPrintable(error));
        QCOMPARE(name, QString("Boat kart"));
        QVERIFY(on);
        QCOMPARE(Read(mod + "/readme.txt"), QByteArray("hi"));
        QVERIFY(!QFileInfo::exists(entry));
        QVERIFY(PluginMigrate::Library(config).isEmpty());
        QVERIFY(!Plugin::LoadSettings(config, "more-than-ctgp").value("kart_mods").toObject().contains("MK_00"));
    }
    // a track that was off stays off; an entry added on the More tab comes out as a plain mod from its files
    void trackOffAndPlainExport() {
        QTemporaryDir tmp;
        const QString config = tmp.path() + "/config", mods = tmp.path() + "/mods";
        Put(mods + "/Water/romfs/Course/Gu_WaterPark/course_model.szs", "c");
        QStringList slugs;
        QString error;
        QVERIFY2(PluginMigrate::MoveIn(mods + "/Water", false, config, {"Gu_WaterPark"}, &slugs, &error), qPrintable(error));
        QCOMPARE(slugs, QStringList{"MT_00"});
        QVERIFY(!Plugin::LoadSettings(config, "more-than-ctgp").value("track_mods").toObject().value("MT_00").toObject().value("on").toBool(true));
        // a kart added on the More tab (no original)
        const QString kart = PluginMigrate::DataDir(config) + "/karts/MK_00";
        Put(kart + "/info.json", R"({"name": "Biddy", "body": "BodyK_Ten"})");
        Put(kart + "/romfs/Kart/Body/BodyK_Ten.szs", "b");
        Put(kart + "/icons/tc_Chara.png", "icon");
        Put(kart + "/preview.png", "pic");
        PluginMigrate::Entry plain;
        for (const auto& e : PluginMigrate::Library(config))
            if (e.slug == "MK_00") plain = e;
        QVERIFY(plain.original.isEmpty());
        QString name;
        bool on = true;
        QStringList removed;
        QVERIFY2(PluginMigrate::MoveOut(plain, config, mods, &name, &on, &removed, &error), qPrintable(error));
        QCOMPARE(name, QString("Biddy"));
        QVERIFY(!on);
        QCOMPARE(Read(mods + "/Biddy/romfs/Kart/Body/BodyK_Ten.szs"), QByteArray("b"));
        QCOMPARE(Read(mods + "/Biddy/icons/tc_Chara.png"), QByteArray("icon"));
        QCOMPARE(Read(mods + "/Biddy/preview.png"), QByteArray("pic"));
        QVERIFY(!QFileInfo::exists(mods + "/Biddy/info.json"));
        QVERIFY(!QFileInfo::exists(kart));
    }
    // an entry removed on the More tab frees its slug: the next mod that gets it is not the removed one's
    void reusedSlugKeepsItsOwnMod() {
        QTemporaryDir tmp;
        const QString config = tmp.path() + "/config", mods = tmp.path() + "/mods";
        QCOMPARE(MoveKart(config, mods, "Zed", "zed"), QString("MK_00"));
        QVERIFY(QDir(PluginMigrate::DataDir(config) + "/karts/MK_00").removeRecursively());
        QCOMPARE(MoveKart(config, mods, "Alpha", "alpha"), QString("MK_00"));
        QCOMPARE(Find(config, "Alpha").original, QString("Alpha"));
        const PluginMigrate::Entry zed = Find(config, "Zed");
        QVERIFY(zed.slug.isEmpty());
        QString name, error;
        bool on = true;
        QStringList removed;
        QVERIFY2(PluginMigrate::MoveOut(zed, config, mods, &name, &on, &removed, &error), qPrintable(error));
        QCOMPARE(Read(mods + "/Zed/romfs/Kart/Body/BodyK_Spo.szs"), QByteArray("zed"));
        QVERIFY(removed.isEmpty());
        QCOMPARE(Read(PluginMigrate::DataDir(config) + "/karts/MK_00/romfs/Kart/Body/BodyK_Spo.szs"), QByteArray("alpha"));
        QCOMPARE(Plugin::LoadSettings(config, "more-than-ctgp").value("kart_mods").toObject().value("MK_00").toInt(), 1);
    }
    // entries moved in by an earlier build have no .origin: they still belong to their mod, unless made after the move (a reused slug)
    void legacyEntriesWithoutMarker() {
        QTemporaryDir tmp;
        const QString config = tmp.path() + "/config", mods = tmp.path() + "/mods";
        QCOMPARE(MoveKart(config, mods, "Boat", "b"), QString("MK_00"));
        const QString entry = PluginMigrate::DataDir(config) + "/karts/MK_00";
        QVERIFY(QFile::remove(entry + "/.origin")); // as the earlier build left it
        const auto origin_of = [&] {
            for (const auto& e : PluginMigrate::Library(config))
                if (e.slug == "MK_00") return e.original;
            return QString("?");
        };
        QCOMPARE(origin_of(), QString("Boat"));
        QVERIFY(QFileInfo::exists(entry + "/.origin")); // adopted once
        // a slug given to a later import (entry newer than the record): not the moved mod's
        QVERIFY(QFile::remove(entry + "/.origin"));
        QFile record(PluginMigrate::DataDir(config) + "/.originals/Boat.json");
        QVERIFY(record.open(QIODevice::ReadWrite));
        QVERIFY(record.setFileTime(QDateTime::currentDateTime().addSecs(-3600), QFileDevice::FileModificationTime));
        record.close();
        QCOMPARE(origin_of(), QString());
    }
    // every entry of a moved mod removed on the More tab: its original can still be brought back
    void orphanedOriginalIsListed() {
        QTemporaryDir tmp;
        const QString config = tmp.path() + "/config", mods = tmp.path() + "/mods";
        QCOMPARE(MoveKart(config, mods, "Boat", "b"), QString("MK_00"));
        QVERIFY(QDir(PluginMigrate::DataDir(config) + "/karts/MK_00").removeRecursively());
        const auto lib = PluginMigrate::Library(config);
        QCOMPARE(lib.size(), 1);
        QCOMPARE(lib[0].original, QString("Boat"));
        QCOMPARE(lib[0].kind, PluginMigrate::Kind::Kart);
        QString name, error;
        bool on = true;
        QStringList removed;
        QVERIFY2(PluginMigrate::MoveOut(lib[0], config, mods, &name, &on, &removed, &error), qPrintable(error));
        QCOMPARE(Read(mods + "/Boat/romfs/Kart/Body/BodyK_Spo.szs"), QByteArray("b"));
        QVERIFY(PluginMigrate::Library(config).isEmpty());
        QCOMPARE(MoveKart(config, mods, "Boat", "b"), QString("MK_00"));
    }
    // a failed move leaves the plugin's settings as they were
    void failedMoveRestoresSettings() {
        QTemporaryDir tmp;
        const QString config = tmp.path() + "/config", mods = tmp.path() + "/mods";
        const QJsonObject before{{"kart_mods", QJsonObject{{"MK_07", 2}}}};
        QVERIFY(Plugin::SaveSettings(config, "more-than-ctgp", before));
        QVERIFY(QDir().mkpath(PluginMigrate::DataDir(config) + "/.originals/Boat.json/x")); // the record cannot be written
        QCOMPARE(MoveKart(config, mods, "Boat", "b"), QString());
        QCOMPARE(Plugin::LoadSettings(config, "more-than-ctgp"), before);
        QVERIFY(!QFileInfo::exists(PluginMigrate::DataDir(config) + "/karts/MK_00"));
        QVERIFY(QFileInfo::exists(mods + "/Boat"));
    }
    // one character of a pack fails to import: none of them stays (MC_01 is a dead link: the second one cannot be written)
    void failedPackImportLeavesNothing() {
        QTemporaryDir tmp;
        const QString config = tmp.path() + "/config", mod = tmp.path() + "/mods/Pack";
        Put(mod + "/romfs/Driver/Yoshi.szs");
        Put(mod + "/Gold/romfs/Driver/Yoshi.szs"); // a variant beside it: the pack makes two characters
        const QString chars = PluginMigrate::DataDir(config) + "/characters";
        QVERIFY(QDir().mkpath(chars));
        QVERIFY(QFile::link(tmp.path() + "/nowhere", chars + "/MC_01"));
        QString error;
        QVERIFY(!PluginMigrate::MoveIn(mod, true, config, {}, nullptr, &error));
        QCOMPARE(QDir(PluginMigrate::DataDir(config) + "/characters").entryList({"MC_*"}, QDir::Dirs), QStringList());
        QVERIFY(QFileInfo::exists(mod));
    }
    // the mods folder on another drive than the settings: moving copies, and only removes the source once everything is there
    void acrossDrives() {
#ifdef Q_OS_UNIX
        QTemporaryDir tmp, other("/dev/shm/kartrecomp-test-XXXXXX");
        if (!other.isValid() || QStorageInfo(tmp.path()).device() == QStorageInfo(other.path()).device()) QSKIP("needs a second file system");
        const QString config = tmp.path() + "/config", mods = other.path() + "/mods", mod = mods + "/Boat";
        Put(mod + "/romfs/Kart/Body/BodyK_Spo.szs", "body");
        Put(mod + "/.hidden", "h");
        QCOMPARE(mkfifo(QFile::encodeName(mod + "/pipe").constData(), 0600), 0); // cannot be copied
        QString error;
        QVERIFY(!PluginMigrate::MoveIn(mod, true, config, {}, nullptr, &error));
        QCOMPARE(Read(mod + "/romfs/Kart/Body/BodyK_Spo.szs"), QByteArray("body"));
        QCOMPARE(Read(mod + "/.hidden"), QByteArray("h"));
        QVERIFY(!QFileInfo::exists(PluginMigrate::DataDir(config) + "/.originals/Boat"));
        QVERIFY(PluginMigrate::Library(config).isEmpty());
        QVERIFY(QFile::remove(mod + "/pipe"));

        QVERIFY2(PluginMigrate::MoveIn(mod, true, config, {}, nullptr, &error), qPrintable(error));
        QVERIFY(!QFileInfo::exists(mod));
        QString name;
        bool on = false;
        QStringList removed;
        QVERIFY2(PluginMigrate::MoveOut(Find(config, "Boat"), config, mods, &name, &on, &removed, &error), qPrintable(error));
        QCOMPARE(Read(mod + "/romfs/Kart/Body/BodyK_Spo.szs"), QByteArray("body"));
        QCOMPARE(Read(mod + "/.hidden"), QByteArray("h"));
        QVERIFY(!QFileInfo::exists(PluginMigrate::DataDir(config) + "/.originals/Boat"));
#else
        QSKIP("Unix only");
#endif
    }
};

QTEST_GUILESS_MAIN(TestPluginMigrate)
#include "test_plugin_migrate.moc"
