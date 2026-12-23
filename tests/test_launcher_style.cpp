// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's look (launcher_style): palettes, the heading font, colour buttons, selected rows, hover fades.
#include <QApplication>
#include <QComboBox>
#include <QFontInfo>
#include <QHoverEvent>
#include <QPushButton>
#include <QSettings>
#include <QCheckBox>
#include <QLineEdit>
#include <QTableWidget>
#include <QTreeWidget>
#include <QListWidget>
#include <QTabBar>
#include <QToolButton>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QtTest>

#include "launcher_style.h"

namespace {
QColor Pixel(QWidget* w, QPoint at) {
    return w->grab().toImage().pixelColor(at * w->devicePixelRatioF());
}
bool Near(const QColor& a, const QColor& b, int tolerance) {
    return std::abs(a.red() - b.red()) <= tolerance && std::abs(a.green() - b.green()) <= tolerance && std::abs(a.blue() - b.blue()) <= tolerance;
}
int LightPixels(QWidget* w) { // light grey / white text pixels (the dark theme's text colour)
    const QImage img = w->grab().toImage();
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QColor c = img.pixelColor(x, y);
            n += c.red() > 160 && c.green() > 160 && c.blue() > 160;
        }
    return n;
}
int AccentPixels(QWidget* w) {
    const QImage img = w->grab().toImage();
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) n += Near(img.pixelColor(x, y), LauncherStyle::Accent(), 40);
    return n;
}
void SendHover(QWidget* w, QEvent::Type type) {
    QHoverEvent e(type, QPointF(5, 5), QPointF(5, 5), QPointF(-1, -1));
    QCoreApplication::sendEvent(w, &e);
}
} // namespace

class TestLauncherStyle : public QObject {
    Q_OBJECT
    QTemporaryDir settings_dir;

private slots:
    void initTestCase() {
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settings_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("kartrecomp-test"));
        LauncherStyle::Install(*qApp);
        QVERIFY(LauncherStyle::Active());
    }

    void init() { // the style must not make Qt complain (the offscreen platform's own notice aside)
        QTest::failOnWarning(QRegularExpression(QStringLiteral("^(?!This plugin does not support).*")));
    }

    void treeHoverOneRow() { // hovering a row of one group must not tint the same row number in other groups
        QTreeWidget tree;
        tree.setColumnCount(1);
        QList<QTreeWidgetItem*> rows;
        for (int g = 0; g < 2; ++g) {
            auto* group = new QTreeWidgetItem(&tree, {QStringLiteral("group")});
            for (int c = 0; c < 2; ++c) rows << new QTreeWidgetItem(group, {QString()});
        }
        tree.expandAll();
        tree.resize(300, 300);
        tree.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tree));
        const QPoint at = tree.visualItemRect(rows[1]).center();
        QHoverEvent move(QEvent::HoverMove, QPointF(at), QPointF(tree.viewport()->mapToGlobal(at)), QPointF(-1, -1));
        QCoreApplication::sendEvent(tree.viewport(), &move);
        const QImage img = tree.viewport()->grab().toImage();
        const auto px = [&](QTreeWidgetItem* item) { return img.pixelColor(QPoint(280, tree.visualItemRect(item).center().y()) * tree.devicePixelRatioF()); };
        QVERIFY(px(rows[1]) != px(rows[0])); // the hovered row is tinted
        QCOMPARE(px(rows[3]), px(rows[2]));  // the other group's second row is not
    }

    void keyboardFocusRing() { // a button reached with the keyboard shows it
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* a = new QPushButton(QStringLiteral("a"));
        auto* b = new QPushButton(QStringLiteral("b"));
        layout->addWidget(a);
        layout->addWidget(b);
        host.show();
        host.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&host));
        host.setAttribute(Qt::WA_KeyboardFocusChange);
        b->setFocus(Qt::TabFocusReason);
        QVERIFY(b->hasFocus());
        QVERIFY2(Near(Pixel(b, QPoint(1, b->height() / 2)), LauncherStyle::Accent(), 40), qPrintable(Pixel(b, QPoint(1, b->height() / 2)).name()));
        QVERIFY(!Near(Pixel(a, QPoint(1, a->height() / 2)), LauncherStyle::Accent(), 40));
    }

    void disabledIndicatorMuted() { // a locked ticked box is not the bright yellow of a live one
        QCheckBox on, off;
        on.setChecked(true);
        off.setChecked(true);
        off.setEnabled(false);
        for (QCheckBox* box : {&on, &off}) box->resize(30, 30);
        const auto centre = [](QCheckBox* box) {
            QStyleOptionButton opt;
            opt.initFrom(box);
            const QRect r = box->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &opt, box);
            return r.topLeft() + QPoint(6, 5); // inside the box, clear of the outline and the tick
        };
        QVERIFY(Near(Pixel(&on, centre(&on)), LauncherStyle::Accent(), 30));
        QVERIFY(!Near(Pixel(&off, centre(&off)), LauncherStyle::Accent(), 60));
    }

    void lineEditInSelectedCell() { // a text box in a selected cell keeps a dark field, so its light text reads
        QTableWidget table(1, 2);
        auto* edit = new QLineEdit;
        table.setCellWidget(0, 1, edit);
        table.show();
        QVERIFY(QTest::qWaitForWindowExposed(&table));
        table.selectRow(0);
        QVERIFY(LauncherStyle::InSelectedRow(edit));
        QVERIFY2(Pixel(edit, QPoint(edit->width() - 8, edit->height() / 2)).lightness() < 90, "field must stay dark under light text");
    }

    void disabledPlayLabelContrast() { // the greyed-out PLAY text still stands out from its pill, in both modes
        for (const bool light : {false, true}) {
            LauncherStyle::SetLight(light);
            QPushButton play(QStringLiteral("PLAY"));
            play.setObjectName(QLatin1String(LauncherStyle::kPlayButtonName));
            play.setFont(LauncherStyle::Heading(40, 900));
            play.setEnabled(false);
            play.resize(300, 76);
            const QImage img = play.grab().toImage();
            const int pill = img.pixelColor(QPoint(30, 38) * play.devicePixelRatioF()).lightness();
            int extreme = 0;
            for (int x = 90; x < 210; ++x) extreme = std::max(extreme, std::abs(img.pixelColor(QPoint(x, 38) * play.devicePixelRatioF()).lightness() - pill));
            QVERIFY2(extreme > 70, qPrintable(QStringLiteral("light=%1 contrast %2").arg(light).arg(extreme)));
        }
        LauncherStyle::SetLight(false);
    }

    void sweepDownCellButtons() { // moving down a column of buttons in a table (Custom GP emblems): only the one under the cursor lights up
        QTableWidget table(4, 2);
        table.setSelectionBehavior(QAbstractItemView::SelectRows);
        QList<QPushButton*> buttons;
        for (int r = 0; r < 4; ++r) {
            table.setRowHeight(r, 40);
            table.setCellWidget(r, 1, buttons.emplace_back(new QPushButton(QStringLiteral("Default"))));
        }
        table.resize(400, 260);
        table.show();
        QVERIFY(QTest::qWaitForWindowExposed(&table));
        table.clearSelection(); // (focus-in selects the first row on its own)
        const auto colours = [&](int r) { // the button's edge and the bare cell beside it (column 0)
            const QImage img = table.viewport()->grab().toImage();
            const QRect b = buttons[r]->geometry();
            const qreal dpr = table.devicePixelRatioF();
            return std::pair{img.pixelColor(QPoint(b.left() + 1, b.center().y()) * dpr), img.pixelColor(QPoint(20, b.center().y()) * dpr)};
        };
        const auto rest = colours(3);
        for (int r = 0; r < 3; ++r) {
            QTest::mouseMove(table.viewport(), buttons[r]->geometry().center() - QPoint(0, 12));
            QTest::mouseMove(table.viewport(), buttons[r]->geometry().center());
            QTest::qWait(200);
            for (int other = 0; other < 4; ++other) {
                if (other == r) continue;
                const auto c = colours(other);
                QVERIFY2(Near(c.first, rest.first, 12) && Near(c.second, rest.second, 12),
                         qPrintable(QStringLiteral("cursor on %1, row %2 lit: %3 %4").arg(r).arg(other).arg(c.first.name(), c.second.name())));
            }
        }
        // clicking a button in a row (choosing an emblem) does not select that row
        QTest::mouseClick(buttons[1], Qt::LeftButton);
        QVERIFY(table.selectionModel()->selectedIndexes().isEmpty());
        // a selected row is the rounded 80% yellow only, no square solid fill under it
        table.selectRow(3);
        const QRect cell = table.visualRect(table.model()->index(3, 0));
        const QColor corner = table.viewport()->grab().toImage().pixelColor((cell.topLeft() + QPoint(1, 1)) * table.devicePixelRatioF());
        QVERIFY2(!Near(corner, LauncherStyle::Accent(), 40), qPrintable(corner.name()));
    }

    void paletteColours() {
        QCOMPARE(LauncherStyle::Palette(false).color(QPalette::Window), QColor("#121418"));
        QCOMPARE(LauncherStyle::Palette(true).color(QPalette::Window), QColor("#ffffff"));
        QCOMPARE(LauncherStyle::Palette(false).color(QPalette::Highlight), QColor("#ffcc00"));
        QCOMPARE(LauncherStyle::Palette(true).color(QPalette::Highlight), QColor("#ffcc00"));
    }

    void headingIsSaira() { QCOMPARE(QFontInfo(LauncherStyle::Heading(15, 600, false)).family(), QStringLiteral("Saira")); }

    void colourButtonShowsColour() {
        QPushButton b;
        QPalette pal = b.palette();
        pal.setColor(QPalette::Button, QColor("#aa0000"));
        b.setPalette(pal);
        b.resize(120, 40);
        const QColor c = Pixel(&b, QPoint(60, 20));
        QVERIFY2(c.red() > 140 && c.green() < 60, qPrintable(c.name()));
    }

    void selectedRowCellWidget() {
        QTableWidget table(2, 2);
        auto* combo = new QComboBox;
        table.setCellWidget(0, 1, combo);
        table.show();
        QVERIFY(QTest::qWaitForWindowExposed(&table));
        table.selectRow(0);
        QVERIFY(LauncherStyle::InSelectedRow(combo));
        table.selectRow(1);
        QVERIFY(!LauncherStyle::InSelectedRow(combo));
    }

    void checkBoxTextInSelectedRow() { // a ticked box's text in a selected row is dark on the yellow, like the other cell widgets
        QTableWidget table(2, 2);
        table.setSelectionBehavior(QAbstractItemView::SelectRows);
        auto* box = new QCheckBox(QStringLiteral("May pick it"));
        table.setCellWidget(0, 1, box);
        table.setColumnWidth(1, 160);
        table.show();
        QVERIFY(QTest::qWaitForWindowExposed(&table));
        table.clearSelection();
        QVERIFY(LightPixels(box) > 10); // dark theme: light text
        table.selectRow(0);
        QCOMPARE(LightPixels(box), 0);
    }

    void focusOutlineToolButtonAndList() { // keyboard focus shows on tool buttons and in lists too
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* tool = new QToolButton;
        tool->setText(QStringLiteral("Advanced"));
        tool->setAutoRaise(true);
        auto* list = new QListWidget;
        list->addItems({QStringLiteral("one"), QStringLiteral("two")});
        layout->addWidget(tool);
        layout->addWidget(list);
        host.show();
        host.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&host));
        host.setAttribute(Qt::WA_KeyboardFocusChange);
        tool->setFocus(Qt::TabFocusReason);
        QVERIFY2(AccentPixels(tool) > 10, "no outline on the focused tool button");
        list->setFocus(Qt::TabFocusReason);
        list->setCurrentRow(1, QItemSelectionModel::NoUpdate);
        list->clearSelection();
        QVERIFY2(AccentPixels(list) > 10, "no outline on the current list item");
    }

    void disabledTabsLookDisabled() { // tabs locked during a storage move do not look like live ones
        QTabBar live, locked;
        for (QTabBar* bar : {&live, &locked}) {
            bar->addTab(QStringLiteral("Setup"));
            bar->addTab(QStringLiteral("Play"));
            bar->resize(200, 40);
        }
        locked.setEnabled(false);
        QVERIFY(LightPixels(&live) > LightPixels(&locked) + 10);
    }

    void hoverSettles() {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        QList<QPushButton*> buttons;
        for (int i = 0; i < 30; ++i) layout->addWidget(buttons.emplace_back(new QPushButton(QStringLiteral("b%1").arg(i))));
        auto* idle = new QPushButton(QStringLiteral("idle"));
        layout->addWidget(idle);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        for (QPushButton* b : buttons) {
            SendHover(b, QEvent::HoverEnter);
            SendHover(b, QEvent::HoverLeave);
        }
        QTest::qWait(200);
        const QColor rest = Pixel(idle, QPoint(2, idle->height() / 2));
        for (QPushButton* b : buttons) {
            const QColor c = Pixel(b, QPoint(2, b->height() / 2));
            QVERIFY2(Near(c, rest, 8), qPrintable(b->text() + QLatin1Char(' ') + c.name() + QLatin1String(" vs ") + rest.name()));
        }
        // the probed pixel does show a hover: a button left hovered differs
        SendHover(buttons[0], QEvent::HoverEnter);
        QTest::qWait(200);
        QVERIFY(!Near(Pixel(buttons[0], QPoint(2, buttons[0]->height() / 2)), rest, 30));
    }

    void deleteWhileAnimating() {
        auto* b = new QPushButton(QStringLiteral("gone"));
        b->show();
        SendHover(b, QEvent::HoverEnter);
        delete b;
        QTest::qWait(150);
    }

    void disabledPlayReadable() {
        for (const bool light : {false, true}) {
            LauncherStyle::SetLight(light);
            QPushButton play;
            play.setObjectName(QLatin1String(LauncherStyle::kPlayButtonName));
            play.setEnabled(false);
            play.resize(300, 76);
            const QColor c = Pixel(&play, QPoint(150, 38));
            QVERIFY2(std::abs(c.lightness() - LauncherStyle::Base().lightness()) > 40, qPrintable(c.name()));
        }
        LauncherStyle::SetLight(false);
    }
};

QTEST_MAIN(TestLauncherStyle)
#include "test_launcher_style.moc"
