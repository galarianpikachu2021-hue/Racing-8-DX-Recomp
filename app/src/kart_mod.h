// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QJsonObject>
#include <QStringList>

namespace KartMod {
int BodyId(const QString& body);
struct Imported {
    QString slug, name, body;
    QStringList tires;
    bool parts = false;
    bool effects = false;
};
QList<Imported> List(const QString& root);
bool Import(const QStringList& archives, const QString& root, QString* error);
/// The same from a mod folder (romfs/Kart/...): one body. `slug` gets the new entry ("MK_03").
bool ImportFolder(const QString& dir, const QString& root, const QString& name, QString* slug, QString* error);
/// Adds companion files (Parts.bin, elink2.bin exhaust edits, wheels, arms, gliders, icons) from ZIPs to the kart entry `entry_dir`,
/// replacing files of the same name. A body is refused (that is a new kart). Nothing changes unless every file is good.
bool AddCompanions(const QString& entry_dir, const QStringList& archives, QString* error);
/// Makes the "More karts" mod from the karts switched on (Replace or New kart); none: the mod goes.
bool SyncMods(const QString& root, const QString& mods, const QJsonObject& settings, QString* error);
}

