// SPDX-License-Identifier: GPL-3.0-or-later
// Small editor for the game's layouts (BFLYT, version 8 as in Mario Kart 8 Deluxe): copies a group of panes from one layout into
// another together with the materials they use, so a screen can get a piece of another screen (More than CTGP: the cup page's
// L / R hint on the battle arena page).
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace Flyt {

/// Copies the pane `pane` of `src` with all its children (and their user data) into `dst`, as the last child of the pane `parent`.
/// The materials the copied picture panes use (also inside part property overrides) are appended to `dst`'s materials and their
/// textures to its texture list; `textures` gets the names of those textures (the caller must put them into the archive's BNTX).
/// Returns the new layout, `dst` itself when it already has a pane of that name, or an empty array with `error` (window and text
/// panes are not supported).
/// `as` renames the copied pane (empty = keep its name; the check for an existing pane uses the new name).
QByteArray CopyPanes(const QByteArray& dst, const QByteArray& src, const QString& pane, const QString& parent, QStringList* textures,
                     QString* error, const QString& as = {});

/// Whether `flyt` has a pane of that name.
bool HasPane(const QByteArray& flyt, const QString& pane);

/// Shows or hides a pane (flags bit 0) in the file. False when there is none.
bool SetVisible(QByteArray& flyt, const QString& pane, bool visible);

/// Sets a pane's position and scale (first pane of that name). False when there is none.
bool SetPane(QByteArray& flyt, const QString& pane, float x, float y, float scale_x, float scale_y);

/// Position of a pane (first of that name); false when there is none. For tests.
bool PanePosition(const QByteArray& flyt, const QString& pane, float* x, float* y);

/// Names of the layout's textures (its texture list). For tests.
QStringList Textures(const QByteArray& flyt);

} // namespace Flyt
