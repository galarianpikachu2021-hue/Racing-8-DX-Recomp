// SPDX-License-Identifier: GPL-3.0-or-later
// The Storage tab as a widget: it builds with its import panel and, with KARTRECOMP_TEST_SHOT=<file.png>, saves a picture of it.
#include <QtTest>
#include <QCheckBox>
#include <QGroupBox>
#include <QPushButton>

#include "storage_page.h"

class StoragePageTest : public QObject {
    Q_OBJECT
private slots:
    void buildsWithImportPanel() {
        QTemporaryDir tmp;
        qputenv("XDG_DATA_HOME", tmp.filePath("share").toUtf8());
        qputenv("XDG_CACHE_HOME", tmp.filePath("cache").toUtf8());
        qputenv("XDG_CONFIG_HOME", tmp.filePath("config").toUtf8());
        StoragePage page;
        page.resize(900, 700);
        page.show();
        QVERIFY(QTest::qWaitFor([&] { return page.findChild<QGroupBox*>() != nullptr; }, 2000));
        auto* box = page.findChild<QGroupBox*>();
        QVERIFY(box->title().contains("another emulator"));
        const auto buttons = box->findChildren<QPushButton*>();
        QVERIFY(buttons.size() >= 2);
        // Nothing found in a temp home: the copy button must not be offered.
        for (QPushButton* b : buttons)
            if (b->text().startsWith("Copy")) QVERIFY(!b->isEnabled());
        const QString shot = qEnvironmentVariable("KARTRECOMP_TEST_SHOT");
        if (!shot.isEmpty()) QVERIFY(page.grab().save(shot));
    }
};
QTEST_MAIN(StoragePageTest)
#include "test_storage_page.moc"
