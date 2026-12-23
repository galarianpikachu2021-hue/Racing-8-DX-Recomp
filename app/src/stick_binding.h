// SPDX-License-Identifier: GPL-3.0-or-later
// A stick made of four separate inputs (up, down, left, right): the engine's analog_from_button binding. Each direction may be any
// binding (a key, a controller button, a trigger or one half of a stick axis); the engine nests them escaped ($0 = ':', $1 = ',', $2 = '$').
#pragma once

#include <QString>
#include <QStringList>

#include <functional>

namespace StickBinding {
/// "engine:analog_from_button,up:..,down:..,left:..,right:..,modifier..": `four` = up, down, left, right; the slow-walk modifier of `old`
/// (the binding it replaces) is kept. Empty when a direction is missing.
QString FromDirections(const QStringList& four, const QString& old);
/// The four directions of an analog_from_button binding (up, down, left, right), unescaped; empty for anything else.
QStringList Directions(const QString& binding);
/// `binding` with `fn` applied to each direction (the rest kept); anything that is not a four-way stick comes back unchanged.
QString MapDirections(const QString& binding, const std::function<QString(const QString&)>& fn);
} // namespace StickBinding
