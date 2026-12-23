// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The window dressing that goes with launcher_style: the checker background, the title row with the light/dark switch, the
// yellow bar that slides under the selected tab, and the glowing Play button. All of it does nothing with the plain theme.

class QPushButton;
class QTabWidget;
class QWidget;

namespace LauncherChrome {

/// The main window's central widget around `tabs` (`tabs` itself with the plain theme). Adopts the pages already there.
QWidget* Wrap(QTabWidget* tabs);

/// Lets the checker show through a tab page and its scroll areas. For pages added after Wrap (plugin tabs).
void AdoptPage(QWidget* page);

/// Makes `button` the big yellow Play button: heading font, upper case, and a glow that grows under the cursor.
void MakePlayButton(QPushButton* button);

} // namespace LauncherChrome
