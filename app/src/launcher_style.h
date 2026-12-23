// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The launcher's look: a dark (or light) checkered-flag theme with one yellow accent. A style over Fusion draws every control
// (buttons, fields, lists, tabs) with outlines that fade in on hover; the window dressing that goes with it is launcher_chrome.

#include <QColor>
#include <QObject>
#include <QPalette>

class QApplication;
class QFont;
class QWidget;

namespace LauncherStyle {

/// Object name of the button the style draws as the big yellow Play pill.
inline constexpr const char* kPlayButtonName = "playButton";

/// Sends `changed` after the light/dark switch, once every widget has the new palette.
class Notifier : public QObject {
    Q_OBJECT
signals:
    void changed(bool light);
};
Notifier* Changes();

/// Installs the style on the application (fonts, palette, drawing) with the remembered mode (QSettings `theme_light`).
/// Does nothing with KARTRECOMP_PLAIN_THEME=1 (developer switch: the plain Qt look).
void Install(QApplication& app);
/// The theme is installed (false with KARTRECOMP_PLAIN_THEME=1).
bool Active();

bool Light();
/// Switches light/dark live, remembers it, then sends Changes()->changed.
void SetLight(bool on);

/// The full palette of a mode.
QPalette Palette(bool light);
/// Colours of the current mode, for the window dressing.
QColor Base();
QColor Square();
QColor Ink(int alpha); ///< outlines and tints: white on dark, black on light
QColor Strong();       ///< the strongest text colour (white on dark, near-black on light)
QColor Accent();       ///< the yellow

/// Saira at a pixel size and weight (italic for headings).
QFont Heading(int pixel_size, int weight, bool italic = true);

/// A widget placed in an item view's cell whose row is selected (drawn dark on the yellow selection).
bool InSelectedRow(const QWidget* w);

} // namespace LauncherStyle
