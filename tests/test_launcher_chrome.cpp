// SPDX-License-Identifier: GPL-3.0-or-later
// The window dressing (launcher_chrome): checker background, sliding tab bar, light switch, Play button.
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QApplication>
#include <QCheckBox>
#include <QGraphicsDropShadowEffect>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

#include <memory>

#include "launcher_chrome.h"
#include "launcher_style.h"

namespace {
/// The bar under the selected tab: the tab bar's child that is not one of its scroll buttons.
QWidget* Slider(QTabBar* bar) {
    for (QWidget* child : bar->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
        if (!qobject_cast<QToolButton*>(child)) return child;
    return nullptr;
}
bool UnderTab(QTabBar* bar, int index) {
    const QWidget* slider = Slider(bar);
    if (!slider || !slider->isVisible()) return false;
    const QRect tab = bar->tabRect(index), at = slider->geometry();
    return at.center().x() >= tab.left() && at.center().x() <= tab.right() && std::abs(at.top() - tab.bottom()) <= 8;
}
} // namespace

class TestLauncherChrome : public QObject {
    Q_OBJECT
    QTemporaryDir settings_dir;

private slots:
    void initTestCase() {
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settings_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("kartrecomp-test"));
        LauncherStyle::Install(*qApp);
        QVERIFY(LauncherStyle::Active());
    }

    void checkerCorners() {
        std::unique_ptr<QWidget> window(LauncherChrome::Wrap(new QTabWidget));
        window->resize(800, 600);
        const QImage shot = window->grab().toImage();
        const qreal dpr = shot.devicePixelRatio();
        QCOMPARE(shot.pixelColor(QPoint(14, 14) * dpr), LauncherStyle::Square());
        QCOMPARE(shot.pixelColor(QPoint(400, 300) * dpr), LauncherStyle::Base());
    }

    void sliderUnderSelectedTab() {
        auto* tabs = new QTabWidget;
        for (const char* name : {"A", "B", "C"}) tabs->addTab(new QWidget, QLatin1String(name));
        std::unique_ptr<QWidget> window(LauncherChrome::Wrap(tabs));
        window->resize(800, 600);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        tabs->setCurrentIndex(2);
        QTest::qWait(400);
        QVERIFY(UnderTab(tabs->tabBar(), 2));
    }

    void sliderFollowsScrolledTab() {
        auto* tabs = new QTabWidget;
        for (int i = 0; i < 12; ++i) tabs->addTab(new QWidget, QStringLiteral("Controllers"));
        std::unique_ptr<QWidget> window(LauncherChrome::Wrap(tabs));
        window->resize(400, 600);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QTabBar* bar = tabs->tabBar();
        tabs->setCurrentIndex(11);
        QTest::qWait(400);
        QVERIFY(bar->tabRect(0).left() < 0); // the bar did scroll
        QVERIFY(UnderTab(bar, 11));

        // scrolling with the arrows moves the tab without changing the selection
        const int before = bar->tabRect(11).left();
        for (QToolButton* arrow : bar->findChildren<QToolButton*>())
            if (arrow->isEnabled()) {
                arrow->click();
                break;
            }
        QTest::qWait(100);
        QVERIFY(bar->tabRect(11).left() != before);
        QVERIFY(UnderTab(bar, 11));
    }

    void titleLogo() { // the kart logo before the title, the rimmed one on dark
        QTabWidget tabs;
        std::unique_ptr<QWidget> window(LauncherChrome::Wrap(&tabs));
        auto* logo = window->findChild<QLabel*>(QStringLiteral("titleLogo"));
        QVERIFY(logo);
        QVERIFY(!logo->pixmap().isNull());
        QCOMPARE(logo->pixmap().deviceIndependentSize().height(), 44.0);
        const qint64 dark = logo->pixmap().cacheKey();
        LauncherStyle::SetLight(true);
        QVERIFY(logo->pixmap().cacheKey() != dark);
        LauncherStyle::SetLight(false);
        tabs.setParent(nullptr);
    }

    void lightSwitchRemembered() {
        std::unique_ptr<QWidget> window(LauncherChrome::Wrap(new QTabWidget));
        auto* box = window->findChild<QCheckBox*>();
        QVERIFY(box);
        QCOMPARE(box->text(), QStringLiteral("Light mode"));
        QVERIFY(!box->isChecked());
        box->setChecked(true);
        QCOMPARE(QSettings().value(QStringLiteral("theme_light")).toBool(), true);
        QVERIFY(LauncherStyle::Light());
        box->setChecked(false);
        QCOMPARE(QSettings().value(QStringLiteral("theme_light")).toBool(), false);
        QVERIFY(!LauncherStyle::Light());
    }

    void newWidgetsFollowLightSwitch() {
        LauncherStyle::SetLight(true);
        const QColor window = QWidget().palette().color(QPalette::Window);
        LauncherStyle::SetLight(false);
        QCOMPARE(window, QColor("#ffffff"));
    }

    void playButtonLook() {
        QPushButton play(QStringLiteral("Play"));
        LauncherChrome::MakePlayButton(&play);
        QCOMPARE(play.text(), QStringLiteral("PLAY"));
        QCOMPARE(play.objectName(), QStringLiteral("playButton"));
        QCOMPARE(play.minimumSize(), QSize(300, 76));
        QVERIFY(qobject_cast<QGraphicsDropShadowEffect*>(play.graphicsEffect()));
    }

    void nestedTabsGetSlider() { // sub-pages inside a page (More: Tracks / Karts / Characters) show which one is open too
        QWidget page;
        auto* layout = new QVBoxLayout(&page);
        auto* inner = new QTabWidget;
        inner->addTab(new QWidget, QStringLiteral("Tracks"));
        inner->addTab(new QWidget, QStringLiteral("Karts"));
        layout->addWidget(inner);
        LauncherChrome::AdoptPage(&page);
        page.resize(400, 300);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        inner->setCurrentIndex(1);
        QTest::qWait(400);
        QWidget* slider = nullptr;
        for (QWidget* c : inner->tabBar()->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
            if (!qobject_cast<QToolButton*>(c)) slider = c;
        QVERIFY(slider && slider->isVisible());
        QVERIFY(inner->tabBar()->tabRect(1).contains(QPoint(slider->geometry().center().x(), inner->tabBar()->tabRect(1).center().y())));
    }

    void playGlowOffWhenDisabled() { // a greyed-out Play does not glow
        QPushButton play(QStringLiteral("Play"));
        play.setEnabled(false);
        LauncherChrome::MakePlayButton(&play);
        QVERIFY(!play.graphicsEffect()->isEnabled());
        play.setEnabled(true);
        QVERIFY(play.graphicsEffect()->isEnabled());
        play.setEnabled(false);
        QVERIFY(!play.graphicsEffect()->isEnabled());
    }
};

QTEST_MAIN(TestLauncherChrome)
#include "test_launcher_chrome.moc"
