// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Cup emblem framing, like choosing a profile picture: the whole picture shows, the part outside the emblem's circle is dimmed,
// drag moves it, the mouse wheel or the slider zooms. Result() is the circle as a square PNG (transparent outside the circle),
// which cup_icon.cpp puts inside the cup coin's rim.
#include <QImage>
#include <QPointF>
#include <QWidget>

class QSlider;

class EmblemPreview final : public QWidget {
public:
    explicit EmblemPreview(const QImage& source, QWidget* parent = nullptr);

    /// Framing: the picture's centre offset from the circle's centre in units of the circle's diameter, and the zoom (1 = the
    /// picture's shorter side fills the circle). Kept with the emblem so it can be adjusted again.
    QPointF offset() const { return off; }
    double zoom() const { return zm; }
    void setFraming(QPointF offset, double zoom);
    void attachSlider(QSlider* slider); ///< slider value = zoom x 100, both ways

    QImage result(int size = 256) const;

    /// Runs the framing dialog for `source`; on Save, `framing` gets the chosen framing and the result is returned (else null).
    static QImage Ask(QWidget* parent, const QImage& source, QPointF& offset, double& zoom);

private:
    void paintEvent(class QPaintEvent*) override;
    void mousePressEvent(class QMouseEvent*) override;
    void mouseMoveEvent(class QMouseEvent*) override;
    void mouseReleaseEvent(class QMouseEvent*) override;
    void wheelEvent(class QWheelEvent*) override;
    QRectF circle() const;                    ///< the emblem's circle in the widget
    QRectF placed(const QRectF& circle) const; ///< where the picture is drawn for that circle
    void changed();

    QImage source;
    QPointF off;
    double zm = 1.0;
    QPointF drag_from, off_from;
    bool dragging = false;
    QSlider* slider = nullptr;
};
