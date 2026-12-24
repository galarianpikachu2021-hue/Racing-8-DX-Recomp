// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

/// Course pictures for custom tracks that bring none ("Make missing course pictures", docs/MORE_THAN_CTGP.md): the game is run once,
/// hidden, per track, with the track's intro camera moved to the same kind of place on every course, just past the finish line,
/// looking down the first stretch of road. The engine's photo mode (KARTRECOMP_PHOTO_SLOT) does the rest.
namespace CoursePhoto {

/// The course's map (course_muunt.byaml, little-endian BYAML) with its first intro camera turned into a still camera at the
/// finish line. The file keeps its size: only numbers inside it change. Empty (and *error set) when the map has no finish line or
/// no intro camera.
QByteArray FinishLineCamera(const QByteArray& map, QString* error = nullptr);

/// The input script of a picture run (suyu TAS format, script0-1.txt): A once a second from the title screen on. That walks the
/// menus with their default choices into a Grand Prix; the engine stops the presses once the track loads.
QByteArray Script();

/// The map's file name inside a track's mod folder that the engine's photo mode uses: Course/<slot>/photo/course_muunt.byaml.
QString PhotoMapPath(const QString& slot);

} // namespace CoursePhoto
