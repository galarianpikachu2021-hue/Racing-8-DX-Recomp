// SPDX-License-Identifier: GPL-3.0-or-later
// Cup icons for the More than CTGP plugin's own Grand Prix cups, made from the user's CTGP DX icons (never shipped): the Coin icon with
// its emblem taken out (what differs between the Coin and Boo icons is emblem), the frame recoloured, and an emblem drawn in (the user's
// picture or a plain "+"). Four files per cup like CTGP's: ym_CupIcon<name>_{130x130^h, Line128x128^s, Line^s, Nml^l}.bntx.
#pragma once

#include <QColor>
#include <QImage>
#include <QString>

namespace CupIcon {

/// `name` must have 4 characters (the texture name inside the file is renamed in place: "Coin" -> name). `ctgp_race_dir` = CTGP DX's
/// romfs/UI/cmn/race. Writes the four files into `out_dir`. `emblem` null = the default emblem.
bool Make(const QString& ctgp_race_dir, const QString& out_dir, const QString& name, const QColor& colour, const QImage& emblem, QString* error);

/// One of the plugin's cups on the cup screen.
struct MenuCup {
    QString name; ///< 4 characters, as for Make
    QColor colour;
    QImage emblem; ///< null = the default emblem
};

/// The cup screen draws its cup icons from the texture archive of the layout mn_L_CupSlctBtn_00 (CTGP DX's version holds 40: cup n is
/// animation frame n). Writes `out_menu` = `source_menu` (the menu.sarc the game would load otherwise, normally CTGP DX's) with one
/// more icon and frame per cup: cups[i] is shown for the cup id 40 + i, the order of the cup+ lines of the extra tables.
/// With `arena_paging` the battle arena screen (mn_BattleCourseSlct_00) also gets the cup screen's L / R hint (as N_ArenaPage_00, with its
/// materials and textures), smaller and above the arena board, hidden: the engine shows it while there are extra arena pages.
bool MakeMenu(const QString& source_menu, const QString& out_menu, const QList<MenuCup>& cups, bool arena_paging, QString* error);

/// The default emblem (also what the More tab shows when no picture was chosen).
QImage DefaultEmblem(int size);

} // namespace CupIcon
