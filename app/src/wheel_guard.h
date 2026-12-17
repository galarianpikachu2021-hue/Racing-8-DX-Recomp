// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractSpinBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QObject>
#include <QSlider>
#include <QWidget>

// Scrolling a page with the mouse wheel must not change the setting under the pointer (the launcher saves every change at once: a
// scroll over "Game language" once switched the game to Spanish). Choice boxes, number boxes and sliders take the wheel only after
// they were clicked or tabbed into; otherwise the wheel scrolls the page as usual.
class WheelGuard : public QObject {
public:
    using QObject::QObject;
    static bool Guarded(const QObject* o) {
        return qobject_cast<const QComboBox*>(o) || qobject_cast<const QAbstractSpinBox*>(o) || qobject_cast<const QSlider*>(o);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Wheel && Guarded(watched) && !static_cast<QWidget*>(watched)->hasFocus()) {
            // handed to the parent instead (Qt passes an unused wheel on up to the page's scroll area)
            if (QWidget* parent = static_cast<QWidget*>(watched)->parentWidget()) QCoreApplication::sendEvent(parent, event);
            return true;
        }
        // focus on click or Tab only, so hovering never gives the wheel to them
        if (event->type() == QEvent::Polish && Guarded(watched)) {
            auto* w = static_cast<QWidget*>(watched);
            if (w->focusPolicy() == Qt::WheelFocus) w->setFocusPolicy(Qt::StrongFocus);
        }
        return QObject::eventFilter(watched, event);
    }
};
