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
        const auto box_titled = [&](const QString& text) -> QGroupBox* {
            for (QGroupBox* b : page.findChildren<QGroupBox*>())
                if (b->title().contains(text)) return b;
            return nullptr;
        };
        QVERIFY(QTest::qWaitFor([&] { return box_titled("another emulator") != nullptr; }, 2000));
        auto* box = box_titled("another emulator");
        // the save folder box (GitHub #75): the default folder is shown, nothing to reset
        QGroupBox* saves = box_titled("Save folder");
        QVERIFY(saves);
        for (QPushButton* b : saves->findChildren<QPushButton*>())
            if (b->text().startsWith("Reset")) QVERIFY(!b->isEnabled());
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
