// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher_style.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QFontDatabase>
#include <QHash>
#include <QHoverEvent>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSet>
#include <QProxyStyle>
#include <QSettings>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>

namespace LauncherStyle {
namespace {

const QColor kYellow(0xff, 0xcc, 0x00);
const QColor kSelection(0xff, 0xcc, 0x00, 204); ///< yellow at 80%: what is in the row still shows through a little
const QColor kOnYellow(0x12, 0x14, 0x18);       ///< text and marks drawn on the yellow
constexpr int kFadeInMs = 80;
constexpr int kFadeOutMs = 120;

/// One mode's colours.
struct Scheme {
    QColor base, square, text, button, strong, dim, tab_off, popup, field, alt_field, placeholder, ink;
};
const Scheme kDark{{0x12, 0x14, 0x18}, {0x1f, 0x23, 0x2a}, {0xe6, 0xe8, 0xec}, {0x22, 0x26, 0x2d}, {0xff, 0xff, 0xff}, {0x6b, 0x70, 0x79},
                   {0xc9, 0xcc, 0xd3}, {0x1b, 0x1e, 0x24}, {0x1a, 0x1d, 0x23}, {0x1f, 0x22, 0x29}, {0x80, 0x85, 0x8f}, {0xff, 0xff, 0xff}};
const Scheme kLight{{0xff, 0xff, 0xff}, {0xec, 0xee, 0xf2}, {0x16, 0x18, 0x1d}, {0xee, 0xf0, 0xf3}, {0x12, 0x14, 0x18}, {0xa3, 0xa8, 0xb0},
                    {0x50, 0x55, 0x5e}, {0xff, 0xff, 0xff}, {0xf7, 0xf8, 0xfa}, {0xf0, 0xf1, 0xf4}, {0x8a, 0x8f, 0x98}, {0x00, 0x00, 0x00}};

bool g_active = false;
bool g_light = false;
QString g_family = QStringLiteral("Saira");

const Scheme& S() { return g_light ? kLight : kDark; }

QColor Mix(const QColor& a, const QColor& b, qreal t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

void LoadFonts() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    for (const char* file : {":/fonts/Saira.ttf", ":/fonts/Saira-Italic.ttf"}) {
        const int id = QFontDatabase::addApplicationFont(QString::fromLatin1(file));
        if (id >= 0 && !QFontDatabase::applicationFontFamilies(id).isEmpty()) g_family = QFontDatabase::applicationFontFamilies(id).first();
    }
}

/// The style: Fusion's layout, our drawing. Hover is a value 0..1 per widget (per tab for tab bars) that fades in and out.
class Style : public QProxyStyle {
public:
    Style() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}

    void polish(QPalette& pal) override { pal = Palette(g_light); }

    void polish(QWidget* w) override {
        QProxyStyle::polish(w);
        if (qobject_cast<QAbstractButton*>(w) || qobject_cast<QComboBox*>(w) || qobject_cast<QLineEdit*>(w) ||
            qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QTabBar*>(w)) {
            w->setAttribute(Qt::WA_Hover);
            w->installEventFilter(this);
        }
        // a button in a table cell (emblem, colour) takes no focus from a click: the view would select its whole row
        if (auto* button = qobject_cast<QAbstractButton*>(w); button && button->parentWidget()) {
            const auto* view = qobject_cast<QAbstractItemView*>(button->parentWidget()->parentWidget());
            if (view && view->viewport() == button->parentWidget() && button->focusPolicy() & Qt::ClickFocus) button->setFocusPolicy(Qt::TabFocus);
        }
        if (auto* view = qobject_cast<QAbstractItemView*>(w)) {
            view->setMouseTracking(true);
            view->viewport()->setAttribute(Qt::WA_Hover);
            view->viewport()->installEventFilter(this);
            // the widgets in the cells (dropdowns, buttons) are drawn dark on a selected row: repaint them when the selection changes
            const auto hook = [this, view = QPointer<QAbstractItemView>(view)] {
                QItemSelectionModel* model = view ? view->selectionModel() : nullptr;
                if (!model || model->property("kr_repaints_cells").toBool()) return;
                model->setProperty("kr_repaints_cells", true); // on the model: a new style after a light/dark switch must not hook it again
                connect(model, &QItemSelectionModel::selectionChanged, view, [view] {
                    for (QWidget* cell : view->viewport()->findChildren<QWidget*>()) cell->update();
                });
            };
            hook();
            QTimer::singleShot(0, view, hook); // a model set after the first polish
        }
    }
    void unpolish(QWidget* w) override {
        w->removeEventFilter(this);
        if (auto* view = qobject_cast<QAbstractItemView*>(w)) view->viewport()->removeEventFilter(this);
        QProxyStyle::unpolish(w);
    }

    int pixelMetric(PixelMetric m, const QStyleOption* o, const QWidget* w) const override {
        switch (m) {
        case PM_TabBarTabHSpace: return 30;
        case PM_TabBarTabShiftVertical:
        case PM_TabBarTabShiftHorizontal: return 0;
        case PM_TabBarTabVSpace: return 20;
        case PM_ButtonMargin: return 14;
        case PM_DefaultFrameWidth: return 2;
        case PM_IndicatorWidth:
        case PM_IndicatorHeight:
        case PM_ExclusiveIndicatorWidth:
        case PM_ExclusiveIndicatorHeight: return 18;
        case PM_ScrollBarExtent: return 10;
        default: return QProxyStyle::pixelMetric(m, o, w);
        }
    }

    int styleHint(StyleHint h, const QStyleOption* o, const QWidget* w, QStyleHintReturn* r) const override {
        if (h == SH_ScrollBar_Transient) return 0;
        return QProxyStyle::styleHint(h, o, w, r);
    }

    void drawPrimitive(PrimitiveElement pe, const QStyleOption* o, QPainter* p, const QWidget* w) const override {
        switch (pe) {
        case PE_FrameTabWidget:
        case PE_FrameTabBarBase: return;
        case PE_FrameFocusRect: // our own rings cover buttons, boxes, fields and tabs; tool buttons and list items get this one
            if (KeyFocus(o) && w && (qobject_cast<const QToolButton*>(w) || qobject_cast<const QAbstractItemView*>(w)))
                Painted(p, [&] {
                    p->setPen(QPen(kYellow, 1.5));
                    p->setBrush(Qt::NoBrush);
                    p->drawRoundedRect(QRectF(o->rect).adjusted(0.75, 0.75, -0.75, -0.75), 4, 4);
                });
            return;
        case PE_PanelButtonCommand: return Painted(p, [&] { buttonPanel(o, p, w); });
        case PE_PanelLineEdit:
            if (w && (qobject_cast<const QComboBox*>(w->parentWidget()) || qobject_cast<const QAbstractSpinBox*>(w->parentWidget())))
                return; // the combo or spin box draws the field
            return Painted(p, [&] { field(p, o->rect, w, o->state); });
        case PE_FrameLineEdit: return;
        case PE_IndicatorCheckBox:
        case PE_IndicatorRadioButton: return Painted(p, [&] { indicator(pe, o, p, w); });
        case PE_PanelItemViewItem: return Painted(p, [&] { itemPanel(o, p, w); });
        case PE_PanelItemViewRow: // Fusion fills a selected row square in solid yellow under our rounded selection: alternate rows only
            if (o->state & State_Selected) return;
            return QProxyStyle::drawPrimitive(pe, o, p, w);
        case PE_Frame:
            if (w && w->objectName() == QLatin1String("notice")) // a plugin's notice: a soft yellow box
                return Painted(p, [&] {
                    p->setPen(QPen(kYellow, 1.5));
                    p->setBrush(QColor(0xff, 0xcc, 0x00, 40));
                    p->drawRoundedRect(QRectF(o->rect).adjusted(1, 1, -1, -1), 8, 8);
                });
            [[fallthrough]];
        case PE_FrameGroupBox:
            return Painted(p, [&] {
                p->setPen(QPen(Ink(26), 2));
                p->setBrush(pe == PE_Frame ? Ink(8) : QColor(Qt::transparent));
                p->drawRoundedRect(QRectF(o->rect).adjusted(1, 1, -1, -1), 10, 10);
            });
        case PE_PanelTipLabel:
            return Painted(p, [&] {
                p->setBrush(S().popup);
                p->setPen(QPen(kYellow, 1));
                p->drawRoundedRect(QRectF(o->rect).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
            });
        default: return QProxyStyle::drawPrimitive(pe, o, p, w);
        }
    }

    void drawControl(ControlElement ce, const QStyleOption* o, QPainter* p, const QWidget* w) const override {
        switch (ce) {
        case CE_TabBarTabShape: return tabShape(o, p, w);
        case CE_TabBarTabLabel:
            if (const auto* tab = qstyleoption_cast<const QStyleOptionTab*>(o)) {
                QStyleOptionTab copy = *tab;
                if (tab->state & State_Enabled) copy.palette.setColor(QPalette::WindowText, tab->state & State_Selected ? S().strong : S().tab_off);
                return QProxyStyle::drawControl(ce, &copy, p, w);
            }
            break;
        case CE_PushButtonLabel:
            if (const auto* b = qstyleoption_cast<const QStyleOptionButton*>(o)) {
                if (IsPlay(w)) return drawLabel(ce, *b, p, w, b->state & State_Enabled ? kOnYellow : g_light ? QColor(0x5a, 0x5f, 0x69) : QColor(0xb4, 0xb8, 0xc0));
                if (InSelectedRow(w) && !OwnColour(o)) return drawLabel(ce, *b, p, w, b->state & State_Enabled ? kOnYellow : S().dim);
            }
            break;
        case CE_CheckBoxLabel:
        case CE_RadioButtonLabel: // a ticked box's text on a selected row: dark on the yellow
            if (const auto* b = qstyleoption_cast<const QStyleOptionButton*>(o); b && InSelectedRow(w))
                return drawLabel(ce, *b, p, w, b->state & State_Enabled ? kOnYellow : S().dim);
            break;
        case CE_ComboBoxLabel:
            if (const auto* c = qstyleoption_cast<const QStyleOptionComboBox*>(o); c && InSelectedRow(w)) return drawLabel(ce, *c, p, w, kOnYellow);
            break;
        case CE_MenuItem: // dropdown lists: the hovered entry is the yellow selection
            if (const auto* item = qstyleoption_cast<const QStyleOptionMenuItem*>(o);
                item && (item->state & State_Selected) && item->menuItemType == QStyleOptionMenuItem::Normal) {
                p->fillRect(o->rect, S().popup);
                Painted(p, [&] { selection(p, QRectF(o->rect).adjusted(2, 1, -2, -1)); });
                QStyleOptionMenuItem copy = *item;
                copy.state &= ~State_Selected;
                return drawLabel(ce, copy, p, w, kOnYellow);
            }
            break;
        case CE_HeaderSection: return p->fillRect(o->rect, Ink(10));
        case CE_ProgressBarGroove:
            return Painted(p, [&] {
                p->setPen(QPen(Ink(30), 2));
                p->setBrush(Ink(8));
                p->drawRoundedRect(QRectF(o->rect).adjusted(1, 1, -1, -1), 7, 7);
            });
        case CE_ProgressBarContents:
            if (const auto* bar = qstyleoption_cast<const QStyleOptionProgressBar*>(o); bar && bar->maximum > bar->minimum)
                Painted(p, [&] {
                    QRectF r = QRectF(o->rect).adjusted(3, 3, -3, -3);
                    r.setWidth(r.width() * (bar->progress - bar->minimum) / double(bar->maximum - bar->minimum));
                    p->setPen(Qt::NoPen);
                    p->setBrush(kYellow);
                    p->drawRoundedRect(r, 5, 5);
                });
            return;
        default: break;
        }
        QProxyStyle::drawControl(ce, o, p, w);
    }

    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex* o, QPainter* p, const QWidget* w) const override {
        switch (cc) {
        case CC_ComboBox:
            return Painted(p, [&] {
                field(p, o->rect, w, o->state);
                const QPointF c = QRectF(subControlRect(cc, o, SC_ComboBoxArrow, w)).center();
                p->setPen(QPen(InSelectedRow(w) ? kOnYellow : o->state & State_Enabled ? S().text : S().dim, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p->drawPolyline(QPolygonF({c + QPointF(-4, -2), c + QPointF(0, 2), c + QPointF(4, -2)}));
            });
        case CC_SpinBox:
            return Painted(p, [&] {
                field(p, o->rect, w, o->state);
                p->setPen(QPen(o->state & State_Enabled ? S().text : S().dim, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                for (const auto sc : {SC_SpinBoxUp, SC_SpinBoxDown}) {
                    const QPointF c = QRectF(subControlRect(cc, o, sc, w)).center();
                    const qreal d = sc == SC_SpinBoxUp ? -1.5 : 1.5;
                    p->drawPolyline(QPolygonF({c + QPointF(-3.5, -d), c + QPointF(0, d), c + QPointF(3.5, -d)}));
                }
            });
        case CC_ScrollBar:
            return Painted(p, [&] {
                const QRectF r = QRectF(subControlRect(cc, o, SC_ScrollBarSlider, w)).adjusted(2, 2, -2, -2);
                const qreal radius = std::min(r.width(), r.height()) / 2;
                p->setPen(Qt::NoPen);
                p->setBrush(Ink(o->state & State_MouseOver ? 90 : 46));
                p->drawRoundedRect(r, radius, radius);
            });
        default: return QProxyStyle::drawComplexControl(cc, o, p, w);
        }
    }

protected:
    bool eventFilter(QObject* obj, QEvent* e) override {
        const QEvent::Type t = e->type();
        if (t != QEvent::HoverEnter && t != QEvent::HoverMove && t != QEvent::HoverLeave) return false;
        auto* w = static_cast<QWidget*>(obj);
        const QPoint at = static_cast<QHoverEvent*>(e)->position().toPoint();
        if (auto* bar = qobject_cast<QTabBar*>(w)) {
            hoverTab(bar, t == QEvent::HoverLeave ? -1 : bar->tabAt(at));
        } else if (auto* view = qobject_cast<QAbstractItemView*>(w->parentWidget()); view && view->viewport() == w) {
            const QModelIndex index = t == QEvent::HoverLeave ? QModelIndex() : view->indexAt(at);
            const QPersistentModelIndex row(index.isValid() ? index.siblingAtColumn(0) : QModelIndex()); // the row, with its parent (trees)
            if (std::exchange(hovered_row[view], row) != row) w->update();
        } else if (t != QEvent::HoverMove) {
            fade(w, Key{w, 0}, t == QEvent::HoverEnter ? 1.0 : 0.0);
        }
        return false;
    }

private:
    using Key = QPair<const QWidget*, int>; ///< a widget, and for tab bars the tab index

    template <class F> static void Painted(QPainter* p, F&& draw) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        draw();
        p->restore();
    }
    /// Reached with the keyboard (Tab, arrows): shows a focus outline. Mouse clicks do not.
    static bool KeyFocus(const QStyleOption* o) { return (o->state & State_HasFocus) && (o->state & State_KeyboardFocusChange); }
    static bool IsPlay(const QWidget* w) { return w && w->objectName() == QLatin1String(kPlayButtonName); }
    /// A button with its own Button colour (colour pickers): shows that colour.
    static bool OwnColour(const QStyleOption* o) { return o->palette.color(QPalette::Button) != S().button; }

    template <class Option> void drawLabel(ControlElement ce, Option copy, QPainter* p, const QWidget* w, const QColor& colour) const {
        for (auto role : {QPalette::ButtonText, QPalette::Text, QPalette::WindowText}) copy.palette.setColor(role, colour);
        QProxyStyle::drawControl(ce, &copy, p, w);
    }

    static void selection(QPainter* p, const QRectF& r) {
        p->setBrush(kSelection);
        p->setPen(QPen(kYellow, 1.5));
        p->drawRoundedRect(r, 5, 5);
    }

    /// The hover value of a widget; a combo's or spin box's line edit uses its owner's.
    qreal hover(const QWidget* w) const {
        if (w && w->parentWidget() && (qobject_cast<const QComboBox*>(w->parentWidget()) || qobject_cast<const QAbstractSpinBox*>(w->parentWidget())))
            w = w->parentWidget();
        return value.value(Key{w, 0}, 0.0);
    }

    void buttonPanel(const QStyleOption* o, QPainter* p, const QWidget* w) const {
        const QRectF r = QRectF(o->rect).adjusted(1.5, 1.5, -1.5, -1.5);
        const bool enabled = o->state & State_Enabled;
        const qreal hov = enabled ? hover(w) : 0;
        if (IsPlay(w)) {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            const QColor off_top = g_light ? QColor(0xd3, 0xd6, 0xdc) : QColor(0x4a, 0x4d, 0x55); // greyed out: a quiet grey in either mode
            const QColor off_bottom = g_light ? QColor(0xc8, 0xcc, 0xd3) : QColor(0x44, 0x47, 0x4e);
            g.setColorAt(0, enabled ? QColor(0xff, 0xe1, 0x4d) : off_top);
            g.setColorAt(1, !enabled ? off_bottom : o->state & State_Sunken ? QColor(0xe6, 0xb4, 0x00) : QColor(0xff, 0xc4, 0x00));
            p->setBrush(g);
            p->setPen(KeyFocus(o) ? QPen(kOnYellow, 3) : QPen(Ink(int(255 * hov)), 3));
            p->drawRoundedRect(r, r.height() / 2, r.height() / 2);
        } else if (OwnColour(o)) {
            p->setBrush(o->palette.color(QPalette::Button));
            p->setPen(KeyFocus(o) ? QPen(kYellow, 2) : QPen(Mix(Ink(120), S().strong, hov), 2));
            p->drawRoundedRect(r, 9, 9);
        } else {
            p->setBrush(Ink(o->state & State_Sunken ? 40 : 14 + int(10 * hov)));
            p->setPen(KeyFocus(o) ? QPen(kYellow, 2) : QPen(Mix(Ink(enabled ? 34 : 14), S().strong, hov), 2));
            p->drawRoundedRect(r, 9, 9);
        }
    }

    void field(QPainter* p, const QRect& rect, const QWidget* w, State state) const {
        const QRectF r = QRectF(rect).adjusted(1.5, 1.5, -1.5, -1.5);
        const qreal hov = state & State_Enabled ? hover(w) : 0;
        if (InSelectedRow(w) && qobject_cast<const QLineEdit*>(w)) { // a text box keeps its own (light) text: an opaque field under it
            p->setBrush(S().field);
            p->setPen(QPen(kOnYellow, 2));
        } else if (InSelectedRow(w)) {
            p->setBrush(QColor(255, 255, 255, 70));
            p->setPen(QPen(Mix(QColor(18, 20, 24, 120), kOnYellow, hov), 2));
        } else {
            p->setBrush(Ink(12));
            p->setPen(QPen(state & State_HasFocus ? kYellow : Mix(Ink(state & State_Enabled ? 34 : 14), S().strong, hov), 2));
        }
        p->drawRoundedRect(r, 8, 8);
    }

    void indicator(PrimitiveElement pe, const QStyleOption* o, QPainter* p, const QWidget* w) const {
        const QRectF r = QRectF(o->rect).adjusted(1, 1, -1, -1);
        const bool on = o->state & State_On;
        const bool enabled = o->state & State_Enabled;
        const qreal hov = enabled ? hover(w) : 0;
        // ticked boxes keep a light outline, so they never melt into a selected (yellow) row; locked ones are grey
        p->setPen(KeyFocus(o) ? QPen(kYellow, 2) : QPen(enabled ? Mix(Ink(on ? 170 : 100), S().strong, hov) : Ink(60), 2));
        p->setBrush(!on ? QColor(Qt::transparent) : enabled ? kYellow : S().dim);
        if (pe == PE_IndicatorCheckBox) p->drawRoundedRect(r, 5, 5);
        else p->drawEllipse(r);
        if (!on) return;
        if (pe == PE_IndicatorCheckBox) {
            QPainterPath tick;
            tick.moveTo(r.left() + r.width() * 0.24, r.top() + r.height() * 0.52);
            tick.lineTo(r.left() + r.width() * 0.43, r.top() + r.height() * 0.72);
            tick.lineTo(r.left() + r.width() * 0.78, r.top() + r.height() * 0.30);
            p->setPen(QPen(kOnYellow, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->setBrush(Qt::NoBrush);
            p->drawPath(tick);
        } else {
            p->setPen(Qt::NoPen);
            p->setBrush(kOnYellow);
            p->drawEllipse(r.center(), r.width() * 0.2, r.height() * 0.2);
        }
    }

    void itemPanel(const QStyleOption* o, QPainter* p, const QWidget* w) const {
        if (o->state & State_Selected) return selection(p, QRectF(o->rect).adjusted(1.5, 1.5, -1.5, -1.5));
        // the whole row under the cursor gets a faint tint, no outline: calm when the cursor sweeps
        if (const auto* item = qstyleoption_cast<const QStyleOptionViewItem*>(o);
            item && item->index.isValid() && hovered_row.value(w) == QPersistentModelIndex(item->index.siblingAtColumn(0)))
            p->fillRect(o->rect, Ink(14));
    }

    void tabShape(const QStyleOption* o, QPainter* p, const QWidget* w) const {
        const auto* bar = qobject_cast<const QTabBar*>(w);
        if (!bar) return;
        int index = -1;
        for (int i = 0; i < bar->count() && index < 0; ++i)
            if (bar->tabRect(i) == o->rect) index = i;
        const qreal hov = value.value(Key{bar, index}, 0.0);
        const bool focus = KeyFocus(o) && (o->state & State_Selected);
        if (hov <= 0 && !focus) return;
        Painted(p, [&] {
            p->setBrush(Ink(int(16 * hov)));
            p->setPen(focus ? QPen(kYellow, 2) : QPen(Ink(int(255 * hov)), 2));
            p->drawRoundedRect(QRectF(o->rect).adjusted(3, 4, -3, -4), 8, 8);
        });
    }

    void hoverTab(QTabBar* bar, int index) {
        const int old = hovered_tab.value(bar, -1);
        if (old == index) return;
        hovered_tab[bar] = index;
        if (old >= 0) fade(bar, Key{bar, old}, 0.0);
        if (index >= 0) fade(bar, Key{bar, index}, 1.0);
    }

    /// Fades a hover value to `to` (in quickly, out a little slower). One animation per key, reused; all of a widget's go when it does.
    void fade(QWidget* w, Key key, qreal to) {
        QVariantAnimation*& anim = anims[key];
        if (!anim) {
            anim = new QVariantAnimation(this);
            anim->setEasingCurve(QEasingCurve::OutCubic);
            QPointer<QWidget> target(w);
            connect(anim, &QVariantAnimation::valueChanged, this, [this, key, target](const QVariant& v) {
                value[key] = v.toReal();
                if (target) target->update();
            });
            if (!watched.contains(w)) {
                watched.insert(w);
                connect(w, &QObject::destroyed, this, [this, w] { forget(w); });
            }
        }
        anim->stop();
        anim->setStartValue(value.value(key, 0.0));
        anim->setEndValue(to);
        anim->setDuration(to > 0 ? kFadeInMs : kFadeOutMs);
        anim->start();
    }
    void forget(const QWidget* w) {
        watched.remove(w);
        hovered_tab.remove(w);
        hovered_row.remove(w);
        for (auto it = anims.begin(); it != anims.end();)
            if (it.key().first == w) {
                delete it.value();
                value.remove(it.key());
                it = anims.erase(it);
            } else {
                ++it;
            }
    }

    QHash<Key, QVariantAnimation*> anims; ///< owned (children of the style)
    QHash<Key, qreal> value;
    QSet<const QWidget*> watched;
    QHash<const QWidget*, int> hovered_tab; ///< per tab bar: the tab under the cursor
    QHash<const QWidget*, QPersistentModelIndex> hovered_row; ///< per item view: the row under the cursor (column 0)
};

} // namespace

Notifier* Changes() {
    static Notifier notifier;
    return &notifier;
}

void Install(QApplication& app) {
    if (qEnvironmentVariable("KARTRECOMP_PLAIN_THEME") == QLatin1String("1")) return;
    LoadFonts();
    g_active = true;
    g_light = QSettings().value(QStringLiteral("theme_light"), false).toBool();
    app.setStyle(new Style);
}

bool Active() { return g_active; }
bool Light() { return g_light; }

void SetLight(bool on) {
    QSettings().setValue(QStringLiteral("theme_light"), on);
    if (on == g_light) return;
    g_light = on;
    if (g_active) qApp->setStyle(new Style); // re-polishes every widget with the new palette
    emit Changes()->changed(on);
}

QPalette Palette(bool light) {
    const Scheme& s = light ? kLight : kDark;
    QPalette pal(s.text, s.base);
    pal.setColor(QPalette::Window, s.base);
    pal.setColor(QPalette::WindowText, s.text);
    pal.setColor(QPalette::Base, s.field);
    pal.setColor(QPalette::AlternateBase, s.alt_field);
    pal.setColor(QPalette::Text, s.text);
    pal.setColor(QPalette::Button, s.button);
    pal.setColor(QPalette::ButtonText, s.text);
    pal.setColor(QPalette::Highlight, kYellow);
    pal.setColor(QPalette::HighlightedText, kOnYellow);
    pal.setColor(QPalette::ToolTipBase, s.popup);
    pal.setColor(QPalette::ToolTipText, s.text);
    pal.setColor(QPalette::PlaceholderText, s.placeholder);
    pal.setColor(QPalette::Link, kYellow);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) pal.setColor(QPalette::Disabled, role, s.dim);
    return pal;
}

QColor Base() { return S().base; }
QColor Square() { return S().square; }
QColor Ink(int alpha) {
    QColor c = S().ink;
    c.setAlpha(alpha);
    return c;
}
QColor Strong() { return S().strong; }
QColor Accent() { return kYellow; }

QFont Heading(int pixel_size, int weight, bool italic) {
    LoadFonts();
    QFont f(g_family);
    f.setPixelSize(pixel_size);
    f.setWeight(QFont::Weight(weight));
    f.setItalic(italic);
    f.setVariableAxis(QFont::Tag("wght"), float(weight));
    return f;
}

bool InSelectedRow(const QWidget* w) {
    const QWidget* viewport = w ? w->parentWidget() : nullptr;
    const auto* view = viewport ? qobject_cast<const QAbstractItemView*>(viewport->parentWidget()) : nullptr;
    if (!view || view->viewport() != viewport || !view->selectionModel()) return false;
    const QModelIndex index = view->indexAt(w->geometry().center());
    return index.isValid() && view->selectionModel()->isSelected(index);
}

} // namespace LauncherStyle
