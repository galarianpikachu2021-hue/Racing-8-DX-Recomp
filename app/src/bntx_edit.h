// SPDX-License-Identifier: GPL-3.0-or-later
// Small editors for the game's UI files, used to give the More than CTGP plugin's cups their own icons on the cup screen:
//  - BNTX (texture archive): add textures as copies of an existing one (same size and layout) under new names. The file is written
//    again from its parts: string table, name dictionary (the Patricia tree the game searches), texture records, data, relocation table.
//  - BFLAN (layout animation): texture-pattern animations that pick a texture per frame (the cup screen shows cup n at frame n) get
//    the new texture names and one more frame per new texture.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace Bntx {

/// Names of the textures in the file, in order (empty when it is not a BNTX).
QStringList Names(const QByteArray& bntx);

/// Adds one copy of the texture `like` per name in `names` (data zero), optionally with another format of the same block size
/// (0 = the same format). Returns the new file, or an empty array with `error`.
QByteArray AddCopies(const QByteArray& bntx, const QString& like, const QStringList& names, quint32 format, QString* error);

/// Adds the textures `names` of the BNTX `from` (records and images) to `bntx`; names it already has are skipped. Returns the new file,
/// or an empty array with `error`.
QByteArray AddFrom(const QByteArray& bntx, const QByteArray& from, const QStringList& names, QString* error);

/// The name dictionary of a BNTX finds `name` (the game's own search). For tests.
bool DictFinds(const QByteArray& bntx, const QString& name);

} // namespace Bntx

namespace Flan {

/// For every texture-pattern animation in the BFLAN `flan` that lists `anchor` among its textures: the names in `names` are added to
/// its texture list, and each pattern whose keys are the frames 0..n-1 in order gets frames n.. showing the new textures in order.
/// Returns the number of patterns extended (0 = file unchanged), or -1 with `error`.
int AddPatternFrames(QByteArray& flan, const QString& anchor, const QStringList& names, QString* error);

} // namespace Flan
