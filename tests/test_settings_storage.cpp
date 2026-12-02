// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's settings file (app/src/settings_storage.h): values land in the chosen folder, not in the native store.
#include <QtTest>

#include "settings_storage.h"

class SettingsStorageTest : public QObject {
    Q_OBJECT
private slots:
    void settingsGoToTheFolder() {
        QCoreApplication::setOrganizationName("KartRecomp");
        QCoreApplication::setApplicationName("KartRecompTest");
        QTemporaryDir dir;
        SettingsStorage::UseFolder(dir.path(), false);
        {
            QSettings s;
            QVERIFY(s.fileName().startsWith(dir.path()));
            s.setValue("window_mode", 2);
            s.setValue("update_channel", "beta");
        }
        QSettings reread;
        QCOMPARE(reread.value("window_mode").toInt(), 2);
        QCOMPARE(reread.value("update_channel").toString(), QString("beta"));
        QVERIFY(QFileInfo::exists(reread.fileName()));
        QVERIFY(QFileInfo(reread.fileName()).absoluteFilePath().startsWith(QFileInfo(dir.path()).absoluteFilePath()));
    }
    void nativeValuesAreCopiedOnce() {
        QCoreApplication::setOrganizationName("KartRecomp");
        QCoreApplication::setApplicationName("KartRecompMigrate");
        // The "native" store of the test: an .ini in another folder, filled as the registry would be.
        QTemporaryDir native, portable;
        QSettings::setDefaultFormat(QSettings::NativeFormat);
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, native.path());
        {
            QSettings old(QSettings::NativeFormat, QSettings::UserScope, "KartRecomp", "KartRecompMigrate");
            old.setValue("ultrawide", 3);
            old.setValue("native_output_resolution", 4);
            old.sync();
        }
        SettingsStorage::UseFolder(portable.path(), true);
        QCOMPARE(QSettings().value("ultrawide").toInt(), 3);
        QCOMPARE(QSettings().value("native_output_resolution").toInt(), 4);
        // Later changes stay in the new file; a second start does not copy again.
        QSettings().setValue("ultrawide", 1);
        SettingsStorage::UseFolder(portable.path(), true);
        QCOMPARE(QSettings().value("ultrawide").toInt(), 1);
    }
};
QTEST_APPLESS_MAIN(SettingsStorageTest)
#include "test_settings_storage.moc"
