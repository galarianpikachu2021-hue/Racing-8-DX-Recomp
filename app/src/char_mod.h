// SPDX-License-Identifier: GPL-3.0-or-later
// Character mods for the "More than CTGP" plugin: a zip that changes one (or a pair of) game drivers (Driver/<Name>.szs, maybe
// DriverTex, Kart BodyTex/Emblem/WingTex, Audio Driver_<Name>.bars, UI). Imported once into <plugin data>/characters/MC_<nn>/romfs;
// at launch each enabled one becomes a mod folder "More character - MC_<nn>" that either REPLACES the character it was made for (files
// as they are) or, as a NEW SLOT, keeps its files apart (romfs/CharSlot/MC_<nn>/...) for the engine's extra character slots: a new
// slot uses the stats, voice and animations of the character the mod was made for (its base). See docs/MORE_THAN_CTGP.md.
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace CharMod {

struct Imported {
    QString slug;           ///< "MC_00"
    QString name;           ///< display name (the zip's name)
    QStringList characters; ///< the game drivers it changes, internal names ("Yoshi"); the first is the base of a new slot
};

/// The game's driver names (4.0.1 roster, as in Driver/<name>.szs).
const QStringList& Roster();
/// The name players know ("TanukiMario" -> "Tanooki Mario"); the internal name when unknown.
QString DisplayName(const QString& driver);
/// The driver a romfs-relative file belongs to ("Driver/YoshiSuit.szs" -> "Yoshi", "Audio/Driver/Driver_DK.bars" -> "DK"), or empty.
QString DriverOf(const QString& rel);
/// The romfs-relative form of a zip entry ("Driver/Yoshi.szs"), or empty for anything that is not game data.
QString RomfsPath(const QString& entry_name);

/// Unpacks the zip into <chars_dir>/<slug>/romfs and writes info.json. The zip must change at least one driver (Driver/<name>.szs).
bool Import(const QString& zip_path, const QString& chars_dir, Imported* out, QString* error, const std::function<bool(int, int)>& progress = {});
QList<Imported> List(const QString& chars_dir);
bool Remove(const QString& chars_dir, const QString& slug);

/// Makes the mod folders in `mods_dir` ("More character - MC_<nn>", symlinks to the imported files). `settings` = the plugin's saved
/// settings: {"char_mods": {slug: {"on": bool (default true), "mode": "replace"|"slot" (default replace), "cpu": bool (default true:
/// computer players may pick the new slot)}}}. A new slot's folder also gets romfs/CharSlot/<slug>/slot.txt ("base <driver>", "cpu 0|1"),
/// which the engine reads through the game's file layer. Folders of characters that are off or removed are deleted. Returns false and fills `error` when a folder cannot be written.
bool SyncMods(const QString& chars_dir, const QString& mods_dir, const QJsonObject& settings, QString* error);

} // namespace CharMod
