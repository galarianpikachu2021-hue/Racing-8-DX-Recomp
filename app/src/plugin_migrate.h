// SPDX-License-Identifier: GPL-3.0-or-later
// Moving plain mods (Mods tab) into the "More than CTGP" plugin's libraries and back: kart mods -> karts/MK_nn, character mods ->
// characters/MC_nn, one-course track mods -> tracks/MT_nn. The original mod folder is kept in <plugin data>/.originals/<name>
// (with a list of the entries made from it, each marked with the original's name), so moving back restores it exactly; an entry with no original (added on the More
// tab) goes back as a new mod folder made from its files.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace PluginMigrate {

enum class Kind { None, Kart, Character, Track };

struct Entry {
    Kind kind = Kind::None;
    QString slug;     ///< "MK_01", "MC_07", "MT_02"; empty = an original whose entries were all removed (only it can be moved back)
    QString name;     ///< display name
    QString original; ///< name of the mod folder it came from (kept in .originals), empty = added on the More tab
};

/// <config dir>/plugins/more-than-ctgp
QString DataDir(const QString& config_dir);
/// The course folders a track mod may change (CTGP DX's course table in <mods>/CTGP DX Cups/ctgp_tables.txt).
QStringList CourseFolders(const QString& mods_dir);
/// What kind of mod a mod folder is, for the plugin: one kart body (and no driver) = Kart, a driver model = Character, exactly
/// one known course = Track; anything else (several courses, item or menu mods) = None.
Kind Classify(const QString& mod_dir, const QStringList& course_folders);
QString KindName(Kind kind);

/// Moves the mod folder `mod_dir` into the plugin library (enabled = whether it was on in the Mods tab: a kart that was on is set
/// to Replace, a character or track that was off stays off). Settings are saved under `config_dir`.
bool MoveIn(const QString& mod_dir, bool enabled, const QString& config_dir, const QStringList& course_folders, QStringList* slugs,
            QString* error);
/// Every entry of the plugin's libraries.
QList<Entry> Library(const QString& config_dir);
/// Moves an entry back to <mods_dir> as a plain mod. An entry from a moved mod brings back the whole original folder (and removes
/// every entry made from it: `removed` lists them). `mod_name` gets the folder name; `enabled` = whether it was on in the plugin.
bool MoveOut(const Entry& entry, const QString& config_dir, const QString& mods_dir, QString* mod_name, bool* enabled, QStringList* removed,
             QString* error);

} // namespace PluginMigrate
