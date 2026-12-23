// SPDX-License-Identifier: GPL-3.0-or-later
#include "emblem_preview.h"

#include <algorithm>
#include <cmath>

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {
constexpr double kMinZoom = 0.25, kMaxZoom = 6.0;
}

EmblemPreview::EmblemPreview(const QImage& image, QWidget* parent) : QWidget(parent), source(image) {
    setFixedSize(320, 320);
    setCursor(Qt::OpenHandCursor);
}

void EmblemPreview::setFraming(QPointF offset, double zoom) {
    off = offset;
    zm = std::clamp(zoom, kMinZoom, kMaxZoom);
    changed();
}

void EmblemPreview::attachSlider(QSlider* s) {
    slider = s;
    slider->setRange(int(kMinZoom * 100), int(kMaxZoom * 100));
    slider->setValue(int(zm * 100));
    connect(slider, &QSlider::valueChanged, this, [this](int v) {
        if (int(zm * 100) == v) return;
        zm = v / 100.0;
        update();
    });
}

void EmblemPreview::changed() {
    if (slider) slider->setValue(int(zm * 100));
    update();
}

QRectF EmblemPreview::circle() const {
    const double d = std::min(width(), height()) * 0.8;
    return QRectF((width() - d) / 2, (height() - d) / 2, d, d);
}

QRectF EmblemPreview::placed(const QRectF& c) const {
    const QSizeF s = QSizeF(source.size()).scaled(c.size(), Qt::KeepAspectRatioByExpanding) * zm;
    const QPointF centre = c.center() + off * c.width();
    return QRectF(centre - QPointF(s.width() / 2, s.height() / 2), s);
}

QImage EmblemPreview::result(int size) const {
    QImage out(size, size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF c(0, 0, size, size);
    QPainterPath round;
    round.addEllipse(c);
    p.setClipPath(round);
    p.drawImage(placed(c), source);
    return out;
}

void EmblemPreview::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.fillRect(rect(), palette().window());
    const QRectF c = circle();
    p.drawImage(placed(c), source);
    QPainterPath outside;
    outside.addRect(rect());
    outside.addEllipse(c);
    p.fillPath(outside, QColor(0, 0, 0, 150)); // the part that will not show
    p.setPen(QPen(Qt::white, 2));
    p.drawEllipse(c);
}

void EmblemPreview::mousePressEvent(QMouseEvent* e) {
    dragging = true;
    drag_from = e->position();
    off_from = off;
    setCursor(Qt::ClosedHandCursor);
}

void EmblemPreview::mouseMoveEvent(QMouseEvent* e) {
    if (!dragging) return;
    off = off_from + (e->position() - drag_from) / circle().width();
    update();
}

void EmblemPreview::mouseReleaseEvent(QMouseEvent*) {
    dragging = false;
    setCursor(Qt::OpenHandCursor);
}

void EmblemPreview::wheelEvent(QWheelEvent* e) {
    const double steps = e->angleDelta().y() / 120.0;
    zm = std::clamp(zm * std::pow(1.1, steps), kMinZoom, kMaxZoom);
    changed();
}

QImage EmblemPreview::Ask(QWidget* parent, const QImage& source, QPointF& offset, double& zoom) {
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Fit the emblem"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(QObject::tr("Drag to move it, scroll or use the slider to zoom. Only the circle shows on the cup.")));
    auto* preview = new EmblemPreview(source);
    preview->setFraming(offset, zoom);
    layout->addWidget(preview, 0, Qt::AlignCenter);
    auto* slider = new QSlider(Qt::Horizontal);
    preview->attachSlider(slider);
    layout->addWidget(slider);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel | QDialogButtonBox::Reset);
    layout->addWidget(buttons);
    QObject::connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, preview, [preview] { preview->setFraming({}, 1.0); });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return {};
    offset = preview->offset();
    zoom = preview->zoom();
    return preview->result();
}
