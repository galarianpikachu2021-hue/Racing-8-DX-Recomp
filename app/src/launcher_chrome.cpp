// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher_chrome.h"

#include <cmath>

#include <QCheckBox>
#include <QCoreApplication>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "launcher_style.h"

namespace LauncherChrome {
namespace {

/// The checker background: squares that shrink away from the top-left and bottom-right corners (the game's banner fade).
/// Drawn once into a pixmap, again only for a new size or mode.
class CheckerBackground : public QWidget {
public:
    CheckerBackground() {
        QObject::connect(LauncherStyle::Changes(), &LauncherStyle::Notifier::changed, this, [this] {
            cache = {};
            update();
        });
    }

protected:
    void paintEvent(QPaintEvent*) override {
        const qreal dpr = devicePixelRatioF();
        if (cache.size() != size() * dpr) render(dpr);
        QPainter(this).drawPixmap(0, 0, cache);
    }

private:
    void render(qreal dpr) {
        cache = QPixmap(size() * dpr);
        cache.setDevicePixelRatio(dpr);
        cache.fill(LauncherStyle::Base());
        QPainter p(&cache);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor square = LauncherStyle::Square();
        const qreal w = width(), h = height(), cell = 28;
        for (int iy = 0; iy * cell < h + cell; ++iy)
            for (int ix = iy % 2; ix * cell < w + cell; ix += 2) {
                const qreal cx = ix * cell + cell / 2, cy = iy * cell + cell / 2;
                const qreal t = std::min(std::hypot(cx, cy) / (w * 0.5), std::hypot(w - cx, h - cy) / (w * 0.6));
                if (t >= 1) continue;
                const qreal side = cell * (1 - t);
                p.fillRect(QRectF(cx - side / 2, cy - side / 2, side, side), square);
            }
    }
    QPixmap cache;
};

/// The yellow bar under the selected tab: slides (with a small overshoot) to the tab that is chosen. Whatever else moves the
/// tab (resize, scroll arrows, wheel, new labels) repaints the tab bar, so the bar follows from its paint events.
class TabSlider : public QWidget {
public:
    explicit TabSlider(QTabBar* bar) : QWidget(bar), tabs(bar), slide(this, "geometry") {
        setObjectName(QStringLiteral("tabSlider"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        if (auto* arrow = bar->findChild<QToolButton*>()) stackUnder(arrow); // never over the scroll arrows
        slide.setDuration(260);
        QEasingCurve ease(QEasingCurve::OutBack);
        ease.setOvershoot(1.70158 * 0.75); // 75% of the default bounce (the full one flies far past on long jumps)
        slide.setEasingCurve(ease);
        connect(bar, &QTabBar::currentChanged, this, [this] { place(true); });
        bar->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject*, QEvent* e) override {
        // moved after the paint, not during it
        if (e->type() == QEvent::Paint && target() != goal) QTimer::singleShot(0, this, [this] { place(false); });
        return false;
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(LauncherStyle::Accent());
        p.drawRoundedRect(rect(), height() / 2.0, height() / 2.0);
    }

private:
    QRect target() const {
        const QRect tab = tabs->tabRect(tabs->currentIndex()); // empty without a current tab
        return tab.isValid() ? QRect(tab.left() + 12, tab.bottom() - 5, tab.width() - 24, 3) : QRect();
    }
    void place(bool animate) {
        const QRect to = target();
        if (to == goal) return;
        const bool from_tab = goal.isValid() && isVisible();
        goal = to;
        slide.stop();
        setVisible(to.isValid());
        if (animate && from_tab && to.isValid()) {
            slide.setStartValue(geometry());
            slide.setEndValue(to);
            slide.start();
        } else {
            setGeometry(to);
        }
    }

    QTabBar* tabs;
    QPropertyAnimation slide;
    QRect goal; ///< where the bar is, or is sliding to
};

/// The Play button's glow: grows and brightens while the cursor is on the button.
class Glow : public QObject {
public:
    explicit Glow(QWidget* button) : QObject(button), effect(new QGraphicsDropShadowEffect(button)), grow(effect, "blurRadius") {
        effect->setOffset(0, 0);
        effect->setColor(QColor(255, 204, 0, kRestAlpha));
        effect->setBlurRadius(kRestBlur);
        button->setGraphicsEffect(effect);
        effect->setEnabled(button->isEnabled());
        grow.setDuration(220);
        grow.setEasingCurve(QEasingCurve::OutCubic);
        button->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* obj, QEvent* e) override {
        if (e->type() == QEvent::EnabledChange || e->type() == QEvent::Show) effect->setEnabled(static_cast<QWidget*>(obj)->isEnabled()); // no glow when greyed out
        if (e->type() != QEvent::Enter && e->type() != QEvent::Leave) return false;
        const bool over = e->type() == QEvent::Enter;
        effect->setColor(QColor(255, 204, 0, over ? 170 : kRestAlpha));
        grow.stop();
        grow.setStartValue(effect->blurRadius());
        grow.setEndValue(over ? 54.0 : kRestBlur);
        grow.start();
        return false;
    }

private:
    static constexpr int kRestAlpha = 110;
    static constexpr qreal kRestBlur = 28;
    QGraphicsDropShadowEffect* effect; ///< owned by the button
    QPropertyAnimation grow;
};

QLabel* Title() {
    auto* title = new QLabel(QStringLiteral("RACING 8 DX RECOMP"));
    title->setFont(LauncherStyle::Heading(22, 800));
    title->setContentsMargins(4, 0, 0, 0);
    const auto colour = [title] {
        QPalette pal;
        pal.setColor(QPalette::WindowText, LauncherStyle::Strong());
        title->setPalette(pal);
    };
    colour();
    QObject::connect(LauncherStyle::Changes(), &LauncherStyle::Notifier::changed, title, colour);
    return title;
}

/// The kart logo before the title: plain on light, with a light rim on dark (its black outline would vanish there).
QLabel* Logo() {
    auto* logo = new QLabel;
    logo->setObjectName(QStringLiteral("titleLogo"));
    const auto pick = [logo] {
        const QIcon icon(LauncherStyle::Light() ? QStringLiteral(":/images/title-logo.png") : QStringLiteral(":/images/title-logo-dark.png"));
        const QSize full = icon.availableSizes().value(0, QSize(139, 96));
        constexpr int kHeight = 44;
        logo->setPixmap(icon.pixmap(QSize(full.width() * kHeight / full.height(), kHeight), logo->devicePixelRatioF()));
    };
    pick();
    QObject::connect(LauncherStyle::Changes(), &LauncherStyle::Notifier::changed, logo, pick);
    return logo;
}

} // namespace

QWidget* Wrap(QTabWidget* tabs) {
    if (!LauncherStyle::Active()) return tabs;

    auto* light = new QCheckBox(QCoreApplication::translate("LauncherChrome", "Light mode"));
    light->setChecked(LauncherStyle::Light());
    QObject::connect(light, &QCheckBox::toggled, light, &LauncherStyle::SetLight);

    auto* window = new CheckerBackground;
    auto* head = new QHBoxLayout;
    head->addWidget(Logo());
    head->addWidget(Title());
    head->addStretch();
    head->addWidget(light);
    auto* layout = new QVBoxLayout(window);
    layout->setContentsMargins(14, 10, 14, 12);
    layout->setSpacing(2);
    layout->addLayout(head);
    layout->addWidget(tabs, 1);

    tabs->setDocumentMode(true);
    QTabBar* bar = tabs->tabBar();
    bar->setFont(LauncherStyle::Heading(15, 600, false));
    bar->setDrawBase(false);
    bar->setExpanding(false);
    new TabSlider(bar);
    for (int i = 0; i < tabs->count(); ++i) AdoptPage(tabs->widget(i));
    return window;
}

void AdoptPage(QWidget* page) {
    if (!LauncherStyle::Active()) return;
    page->setAutoFillBackground(false);
    // sub-pages inside the page (More: Tracks / Karts / Characters) get the sliding bar too: the open one is otherwise hard to see
    for (QTabWidget* inner : page->findChildren<QTabWidget*>()) {
        QTabBar* bar = inner->tabBar();
        if (bar->findChild<QWidget*>(QStringLiteral("tabSlider"), Qt::FindDirectChildrenOnly)) continue;
        bar->setDrawBase(false);
        new TabSlider(bar);
    }
    QList<QScrollArea*> areas = page->findChildren<QScrollArea*>();
    if (auto* area = qobject_cast<QScrollArea*>(page)) areas.append(area);
    for (QScrollArea* area : std::as_const(areas)) {
        area->setAutoFillBackground(false);
        area->viewport()->setAutoFillBackground(false);
        if (area->widget()) area->widget()->setAutoFillBackground(false);
    }
}

void MakePlayButton(QPushButton* button) {
    button->setObjectName(QLatin1String(LauncherStyle::kPlayButtonName));
    button->setFont(LauncherStyle::Heading(40, 900));
    button->setText(button->text().toUpper());
    button->setMinimumSize(300, 76);
    button->setCursor(Qt::PointingHandCursor);
    if (LauncherStyle::Active()) new Glow(button);
}

} // namespace LauncherChrome
