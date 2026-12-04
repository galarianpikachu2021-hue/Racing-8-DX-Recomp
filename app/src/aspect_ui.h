// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

// Ultrawide UI layouts, made from the user's own game files (no game data ships with the launcher).
//
// The game's UI is laid out for 16:9. For a wider picture every layout is squeezed horizontally by s = (16/9) / aspect (its root
// pane's x scale) and the renderer stretches the whole UI layer across the wide picture (KARTRECOMP_UI_WIDE=1), so it keeps its
// shape; full-screen backgrounds and fades are widened back by 1/s so they fill the screen, and the race HUD's corner pieces
// (position, item box, coins, lap, timer) move outwards by 1/s to the edges. Which panes get which treatment follows the community
// MK8D-AAR tool (reimplemented here; the pane names are the game's, the layouts are the hashed member names its archives use).
// Only the race HUD (UI/cmn/race.sarc) is changed: menus keep the game's 16:9 layouts and are shown in the middle of the window.
// The 3D camera is widened by the engine (tuning points), not here. tools/aspect/aspect_ui.py is the reference version.
namespace AspectUi {

constexpr const char* kModName = "!!Ultrawide UI"; ///< sorts before "!Merged menus" and every other mod, so its archives win

/// Writes <out_dir>/romfs/UI/cmn/... for `aspect` (width / height: ultrawide, or 16:10 where s > 1 widens the layouts back). Each archive starts from the first of `source_dirs` (mod
/// folders in load order) that has it under romfs/UI/cmn, else from `vanilla_cmn_dir` (the game's own UI/cmn). Returns the number of
/// layouts changed, or -1 with `error`.
int Generate(double aspect, const QStringList& source_dirs, const QString& vanilla_cmn_dir, const QString& out_dir, QString* error);

/// Changes one BFLYT (`key` = its member name, the 8-digit hash) for squeeze `s`; false when nothing in it is touched. Exposed for tests.
bool PatchLayout(const QString& key, QByteArray& blyt, double s);

} // namespace AspectUi
