// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's HDR rows (Graphics tab), in the real window: every choice ends up in the overlay ini the game reads, the rows follow
// the HDR check box, and what the in-game menu saved is what the launcher shows. The lists must match the engine's
// (suyu_cmd/native_gpu/overlay_menu.cpp), because only the position in the list is saved.
#include <QtTest>
#include <QCheckBox>
#include <QComboBox>

#include "main_window.h"
#include "overlay_settings.h"

class TestHdrSettings : public QObject {
    Q_OBJECT
    static QComboBox* Combo(MainWindow& w, const QStringList& items) {
        for (QComboBox* c : w.findChildren<QComboBox*>()) {
            QStringList have;
            for (int i = 0; i < c->count(); ++i) have << c->itemText(i);
            if (have == items) return c;
        }
        return nullptr;
    }
private slots:
    void launcherAndGameShareTheHdrSettings() {
        QTemporaryDir tmp;
        qputenv("XDG_DATA_HOME", tmp.filePath("share").toUtf8());
        qputenv("XDG_CACHE_HOME", tmp.filePath("cache").toUtf8());
        qputenv("XDG_CONFIG_HOME", tmp.filePath("config").toUtf8());
        qputenv("KARTRECOMP_INSTALLED", "1");
        QCoreApplication::setOrganizationName(QStringLiteral("KartRecompTest"));
        QCoreApplication::setApplicationName(QStringLiteral("KartRecompTest"));
        const QString ini = tmp.filePath("config/kartrecomp/kartrecomp_overlay.ini");
        QDir().mkpath(QFileInfo(ini).absolutePath());
        OverlaySettings game; // as the in-game menu saves it
        game.load(ini);
        const QList<QPair<QString, int>> saved{{"hdr", 1}, {"hdr_paper", 3}, {"hdr_peak", 5}, {"hdr_highlights", 1}, {"hdr_colour", 1}, {"resolution", 3}};
        for (const auto& [k, v] : saved) game.setInt(k, v);
        QVERIFY(game.save());

        MainWindow w;
        QCheckBox* hdr = nullptr;
        for (QCheckBox* c : w.findChildren<QCheckBox*>())
            if (c->text().startsWith(QLatin1String("HDR10 output"))) hdr = c;
        QComboBox* paper = Combo(w, {"100 nits", "150 nits", "203 nits (standard)", "250 nits", "300 nits"});
        QComboBox* peak = Combo(w, {"400 nits", "600 nits", "800 nits", "1000 nits", "1500 nits", "2000 nits", "3000 nits", "4000 nits"});
        QComboBox* highlights = Combo(w, {"Off (SDR picture)", "Subtle", "Natural", "Strong"});
        QComboBox* colour = Combo(w, {"Game (as graded)", "Vivid (deeper, more saturated)"});
        QVERIFY(hdr && paper && peak && highlights && colour);

        // Game -> launcher.
        QVERIFY(hdr->isChecked());
        QCOMPARE(paper->currentIndex(), 3);
        QCOMPARE(peak->currentIndex(), 5);
        QCOMPARE(highlights->currentIndex(), 1);
        QCOMPARE(colour->currentIndex(), 1);

        // Launcher -> game, every choice of every row.
        const auto written = [&](const char* key) {
            OverlaySettings now;
            now.load(ini);
            return now.intValue(QLatin1String(key), -1);
        };
        const QList<QPair<QComboBox*, const char*>> rows{{paper, "hdr_paper"}, {peak, "hdr_peak"}, {highlights, "hdr_highlights"}, {colour, "hdr_colour"}};
        for (const auto& [combo, key] : rows) {
            for (int i = combo->count() - 1; i >= 0; --i) {
                combo->setCurrentIndex(i);
                QCOMPARE(written(key), i);
            }
        }
        hdr->setChecked(false);
        QCOMPARE(written("hdr"), 0);
        for (const auto& [combo, key] : rows) QVERIFY2(!combo->isEnabled(), key);
        hdr->setChecked(true);
        QCOMPARE(written("hdr"), 1);
        for (const auto& [combo, key] : rows) QVERIFY2(combo->isEnabled(), key);
        QCOMPARE(written("resolution"), 3); // other rows are left alone
    }
};

QTEST_MAIN(TestHdrSettings)
#include "test_hdr_settings.moc"
