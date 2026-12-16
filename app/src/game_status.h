// SPDX-License-Identifier: GPL-3.0-or-later
// What the engine says the game is doing (KARTRECOMP_STATUS_FILE, see the engine's common/kart_status.h), and the names of the
// courses it names. Used for Discord presence; the achievements read the game's save instead.
#pragma once

#include <QByteArray>
#include <QString>

namespace GameStatus {

struct State {
    bool valid = false;
    int seq = 0;
    QString course; ///< romfs folder under Course/ ("Gu_FirstCircuit"); empty in the menus
    qint64 since = 0; ///< unix seconds when that course was loaded
};

State Parse(const QByteArray& json);
/// English name of a course folder; empty when unknown. CTGP tracks ("CT_xx") are "a custom track".
QString CourseName(const QString& folder);
bool IsBattleCourse(const QString& folder);

} // namespace GameStatus
