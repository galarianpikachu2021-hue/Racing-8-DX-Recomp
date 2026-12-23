// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

#include "track_mod.h"

/// "More than CTGP" plugin -> engine (docs/MORE_THAN_CTGP.md). Only the user's own track mods are placed; the game's and CTGP's tracks and
/// cups are never changed. Extra tracks fill the custom Grand Prix 1..8 (cups after CTGP's): a track mod's "cup" ("Custom GP <n>", empty =
/// auto) and "slot" (1..4, 0 = auto) pick its place; auto fills the first free place. A Grand Prix with four tracks becomes a cup.
namespace MoreCups {
constexpr int kCustomCups = 8;
constexpr int kNameLabel = 700100; ///< text label of custom GP n's name = kNameLabel + n - 1 (CTGPText.msbt; CTGP's own end at 700015)
/// Extra arenas (battle arena mods set to "extra"): arena k (0-based, in import order) is named by label kArenaLabel + k, and the arena
/// screen shows its title form, label + 100 (the game's rule for course buttons). They are on the arena screen's pages after the game's
/// eight (L / R turn the page), never in a Grand Prix.
constexpr int kArenaLabel = 700300;
constexpr int kMaxArenas = 100;

constexpr int kTrackLabel = 700500;
constexpr int kTrackNameLimit = 24;
QMap<int, QString> TrackNames(const QJsonObject& settings, const QList<TrackMod::Imported>& imported);
/// Resolve supplied art before cached grid frames. Returns slots needing a first capture.
QStringList PrepareTrackPreviews(const QJsonObject& settings, QList<TrackMod::Imported>& imported,
                                 const QString& tracks, const QString& mods, const QString& tables);

struct Placed {
    QString slug;
    int gp = 0, slot = 0; ///< 1-based
};
/// Where each enabled extra-track mod goes (mods set to "replace" or off are not placed).
QList<Placed> Place(const QJsonObject& settings, const QList<TrackMod::Imported>& imported);
/// The cups that have four tracks (1-based numbers).
QList<int> PlayableCups(const QList<Placed>& placed);
/// Icon name of custom GP n ("MC01"): four characters, see CupIcon.
QString IconName(int gp);

/// The extra-tables text: "course+ <original folder> <picture> ... files=MT_<nn>" per placed track, "cup+ label= icon= courses=" per
/// playable custom GP, and "course+ ... arena=1" per extra arena (own name label, no platform tag). `ctgp_tables` = CTGP DX's ctgp_tables.txt (course ids and the originals' fields).
QString BuildExtraTables(const QJsonObject& settings, const QList<TrackMod::Imported>& imported, const QString& ctgp_tables);
/// Every custom GP's name: text label -> name (typed on the tab, else "Custom Cup n").
QMap<int, QString> CupNames(const QJsonObject& settings);
/// The enabled extra arenas, in order (arena mods that are on and not set to replace).
QList<TrackMod::Imported> ExtraArenas(const QJsonObject& settings, const QList<TrackMod::Imported>& imported);
/// Every extra arena's name, both labels (kArenaLabel + k and its title form + 100): the mod's readable name.
QMap<int, QString> ArenaNames(const QJsonObject& settings, const QList<TrackMod::Imported>& imported);
/// Writes <out_dir>/romfs/UI/<lang>/message.sarc for every language CTGP DX has: CTGP's file with the names added as new labels (the
/// launcher's text merge then combines it with CTGP's). No names = the folder is removed.
bool WriteNamesMod(const QString& ctgp_mod_dir, const QString& out_dir, const QMap<int, QString>& names, QString* error);
/// Course folder -> its English name, for the More tab ("Cnsw_31" -> "Vanilla Lake"): the name label of each `course` line of
/// `ctgp_tables` looked up in the message archives given (the game's own UI/USen/message.sarc, CTGP's). Unknown labels are left out.
QMap<QString, QString> CourseNames(const QString& ctgp_tables, const QList<QByteArray>& message_sarcs);

/// A track mod's zip name made readable: "3ds_rock_rock_mountain_-_bcp_reforged" -> "3DS Rock Rock Mountain - BCP Reforged".
QString PrettyName(const QString& raw);

} // namespace MoreCups
