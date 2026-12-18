// SPDX-License-Identifier: GPL-3.0-or-later
// Track mods for the "More than CTGP" plugin: a zip with one changed game course (Course/<folder>/..., maybe Audio, MapObj, UI).
// Imported once into <plugin data>/tracks/MT_<nn>/romfs; at launch each enabled one becomes a mod folder in mods/<title id>/ that
// either REPLACES the original course (files as they are) or, the default, ADDS an extra track: its files go to Course/MT_<nn>/
// (names kept) and the engine's course+ line gives the track its own id; while that id is raced the engine serves those files
// for the original folder (the game needs the original folder name), so the original course stays as it is. See docs/MORE_THAN_CTGP.md.
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <functional>

namespace TrackMod {

struct Imported {
    QString slug;   ///< "MT_00"
    QString name;   ///< display name (the zip's name)
    QString folder; ///< the game course folder it changes ("Cnsw_31")
    bool own_picture = false; ///< it brings its course picture (UI/cmn/menu/ym_CoursePict_<folder>_00^u.bntx)
    bool arena() const;       ///< a battle arena (its folder is one of the game's eight)
};

/// True for the game's battle arena folders ("Bsfc_Battle1", ...). An arena mod is added to the arena screen, never to a cup.
bool IsArena(const QString& folder);
/// The picture a track brings, relative to romfs ("UI/cmn/menu/ym_CoursePict_<folder>_00^u.bntx").
QString PicturePath(const QString& folder);

/// The romfs-relative form of a zip entry ("Course/Cnsw_31/course_model.szs"), or empty for anything that is not game data
/// (code patches, readmes, previews, unsafe paths). Zips with and without a romfs folder are both accepted.
QString RomfsPath(const QString& entry_name);

/// Where a romfs-relative file goes when the track is ADDED as an extra track, or empty when it is left out (the original's
/// audio, pictures and texts would overwrite the game's own). `folder` = the changed course, `slug` = its new folder name. Its
/// course picture gets the slug's name (ym_CoursePict_<slug>_00^u.bntx), the picture the engine's course+ line names.
QString ExtraPath(const QString& rel, const QString& folder, const QString& slug);

/// Unpacks the zip into <tracks_dir>/<slug>/romfs and writes info.json. The changed course folder must be one of `known_folders`.
bool Import(const QString& zip_path, const QString& tracks_dir, const QStringList& known_folders, Imported* out, QString* error,
            const std::function<bool(int, int)>& progress = {});
QList<Imported> List(const QString& tracks_dir);
bool Remove(const QString& tracks_dir, const QString& slug);

/// Makes the mod folders in `mods_dir` (names "More track - MT_<nn>", symlinks to the imported files). `settings` = the plugin's
/// saved settings: {"track_mods": {slug: {"on": bool (default true), "mode": "extra"|"replace" (default extra), "cup": "..."}}}.
/// Folders of tracks that are off or removed are deleted. Returns false and fills `error` when a folder cannot be written.
bool SyncMods(const QString& tracks_dir, const QString& mods_dir, const QJsonObject& settings, QString* error);

} // namespace TrackMod
