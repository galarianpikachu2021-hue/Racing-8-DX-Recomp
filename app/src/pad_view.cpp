// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_view.h"

#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "launcher_style.h"

namespace {
// SDL_GamepadButton
enum Button { South, East, West, North, Back, Guide, Start, LeftStick, RightStick, LeftShoulder, RightShoulder, Up, Down, Left, Right };
} // namespace

bool PadView::State::used() const {
    if (buttons) return true;
    for (int i = 0; i < 6; ++i)
        if (std::abs(axes[i]) > 40) return true; // past a worn stick's drift
    return false;
}

PadView::PadView(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents); // a click is for the player's card
    fade = new QTimer(this);
    fade->setSingleShot(true);
    fade->setInterval(400);
    connect(fade, &QTimer::timeout, this, [this] {
        glowing = false;
        update();
    });
}

void PadView::display(Shows w) {
    if (w == what) return;
    what = w;
    state = {};
    glowing = false;
    fade->stop();
    update();
}

void PadView::setState(const State& s) {
    state = s;
    if (s.used()) {
        glowing = true;
        fade->stop();
    } else if (glowing && !fade->isActive()) {
        fade->start();
    }
    update();
}

bool PadView::Parse(const QString& line, QString* key, State* out) {
    const QStringList w = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (w.size() != 11 || w[0] != QLatin1String("@pad")) return false;
    bool ok = false;
    State s;
    s.type = w[3];
    s.buttons = w[4].toUInt(&ok, 16);
    if (!ok) return false;
    for (int i = 0; i < 6; ++i) {
        s.axes[i] = std::clamp(w[5 + i].toInt(&ok), -127, 127);
        if (!ok) return false;
    }
    *key = w[1] + QLatin1Char(':') + w[2];
    *out = s;
    return true;
}

void PadView::paintEvent(QPaintEvent*) {
    using namespace LauncherStyle;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double scale = std::min(width() / 200.0, height() / 122.0);
    p.translate((width() - 200 * scale) / 2, (height() - 122 * scale) / 2);
    p.scale(scale, scale);

    const bool light = Light();
    const QColor on = light ? Accent().darker(115) : Accent(), line = Ink(what == Shows::Pad ? 150 : 60);
    if (what == Shows::Nothing) return;
    if (what == Shows::Keyboard) {
        p.setPen(QPen(Ink(130), 2));
        p.setBrush(Ink(14));
        p.drawRoundedRect(QRectF(30, 34, 140, 58), 7, 7);
        p.setPen(Qt::NoPen);
        p.setBrush(Ink(110));
        for (int row = 0; row < 3; ++row)
            for (int i = 0; i < 10; ++i) p.drawRoundedRect(QRectF(38 + i * 12.6, 41 + row * 12, 9, 8), 2, 2);
        p.drawRoundedRect(QRectF(66, 78, 68, 8), 2, 2);
        return;
    }

    const auto held = [&](int b) { return (state.buttons >> b & 1) != 0; };
    const QColor off = Ink(22);
    const auto pen = QPen(line, 1.6);
    p.setPen(pen);
    // triggers (filled as far as they are pulled) and shoulder buttons
    for (const int side : {0, 1}) {
        const QRectF trigger(side ? 128 : 38, 1, 34, 9), shoulder(side ? 126 : 36, 12, 38, 6);
        p.setBrush(off);
        p.drawRoundedRect(trigger, 3, 3);
        if (const double pull = std::max(0, state.axes[4 + side]) / 127.0; pull > 0.02) {
            p.save();
            p.setClipRect(QRectF(trigger.left(), trigger.top(), trigger.width() * pull, trigger.height()));
            p.setBrush(on);
            p.drawRoundedRect(trigger, 3, 3);
            p.restore();
        }
        p.setBrush(held(side ? RightShoulder : LeftShoulder) ? on : off);
        p.drawRoundedRect(shoulder, 2.5, 2.5);
    }
    QPainterPath body;
    body.moveTo(52, 21);
    body.lineTo(148, 21);
    body.cubicTo(172, 21, 180, 38, 186, 68);
    body.cubicTo(192, 100, 188, 118, 174, 118);
    body.cubicTo(158, 118, 152, 95, 138, 91);
    body.lineTo(62, 91);
    body.cubicTo(48, 95, 42, 118, 26, 118);
    body.cubicTo(12, 118, 8, 100, 14, 68);
    body.cubicTo(20, 38, 28, 21, 52, 21);
    p.setPen(QPen(glowing ? on : line, glowing ? 3 : 2));
    p.setBrush(Ink(glowing ? 26 : 12));
    p.drawPath(body);
    p.setPen(pen);

    const bool ps = state.type == QLatin1String("ps"), nintendo = state.type == QLatin1String("switch");
    const QPointF high(50, 48), low(77, 73);
    const QPointF left_stick = ps ? low : high, dpad = ps ? high : low, right_stick(123, 73), face(150, 48);
    const auto stick = [&](QPointF at, int x, int y, bool pressed) {
        p.setPen(pen);
        p.setBrush(off);
        p.drawEllipse(at, 13, 13);
        const QPointF knob = at + QPointF(state.axes[x], state.axes[y]) / 127.0 * 7.5;
        const bool moved = std::abs(state.axes[x]) > 40 || std::abs(state.axes[y]) > 40;
        p.setPen(Qt::NoPen);
        p.setBrush(pressed || moved ? on : Ink(120));
        p.drawEllipse(knob, pressed ? 6.5 : 8.0, pressed ? 6.5 : 8.0);
    };
    stick(left_stick, 0, 1, held(LeftStick));
    stick(right_stick, 2, 3, held(RightStick));

    p.setPen(pen);
    const auto arm = [&](int b, double x, double y) {
        p.setBrush(held(b) ? on : off);
        p.drawRoundedRect(QRectF(dpad.x() + x - 4, dpad.y() + y - 4, 8, 8), 1.5, 1.5);
    };
    arm(Up, 0, -8.5);
    arm(Down, 0, 8.5);
    arm(Left, -8.5, 0);
    arm(Right, 8.5, 0);

    const QPointF places[4] = {{0, 11.5}, {11.5, 0}, {-11.5, 0}, {0, -11.5}}; // south, east, west, north
    const char* const letters = nintendo ? "BAYX" : "ABXY";
    QFont font = p.font();
    font.setPixelSize(8);
    font.setBold(true);
    p.setFont(font);
    for (int b = 0; b < 4; ++b) {
        const QPointF at = face + places[b];
        p.setPen(pen);
        p.setBrush(held(b) ? on : off);
        p.drawEllipse(at, 6.4, 6.4);
        const QColor ink = held(b) ? QColor(20, 20, 20) : Ink(210);
        p.setPen(QPen(ink, 1.3));
        p.setBrush(Qt::NoBrush);
        if (ps) { // cross, circle, square, triangle
            if (b == South) {
                p.drawLine(at + QPointF(-2.6, -2.6), at + QPointF(2.6, 2.6));
                p.drawLine(at + QPointF(-2.6, 2.6), at + QPointF(2.6, -2.6));
            } else if (b == East) {
                p.drawEllipse(at, 3, 3);
            } else if (b == West) {
                p.drawRect(QRectF(at.x() - 2.6, at.y() - 2.6, 5.2, 5.2));
            } else {
                p.drawPolygon(QPolygonF{at + QPointF(0, -3.4), at + QPointF(3.1, 2.1), at + QPointF(-3.1, 2.1)});
            }
        } else if (nintendo || state.type == QLatin1String("xbox")) {
            p.drawText(QRectF(at.x() - 6, at.y() - 6, 12, 12), Qt::AlignCenter, QString(QLatin1Char(letters[b])));
        }
    }
    p.setPen(pen);
    const auto small = [&](int b, double x, double y, double r) {
        p.setBrush(held(b) ? on : off);
        p.drawEllipse(QPointF(x, y), r, r);
    };
    small(Back, 86, 46, 3.6);
    small(Start, 114, 46, 3.6);
    small(Guide, 100, 36, 5.2);
}
