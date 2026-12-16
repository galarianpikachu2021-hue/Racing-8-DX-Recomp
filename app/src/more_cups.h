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
/// playable custom GP. `ctgp_tables` = CTGP DX's ctgp_tables.txt (course ids and the originals' fields).
QString BuildExtraTables(const QJsonObject& settings, const QList<TrackMod::Imported>& imported, const QString& ctgp_tables);
/// Every custom GP's name: text label -> name (typed on the tab, else "Custom Cup n").
QMap<int, QString> CupNames(const QJsonObject& settings);
/// Writes <out_dir>/romfs/UI/<lang>/message.sarc for every language CTGP DX has: CTGP's file with the names added as new labels (the
/// launcher's text merge then combines it with CTGP's). No names = the folder is removed.
bool WriteNamesMod(const QString& ctgp_mod_dir, const QString& out_dir, const QMap<int, QString>& names, QString* error);
/// Course folder -> its English name, for the More tab ("Cnsw_31" -> "Vanilla Lake"): the name label of each `course` line of
/// `ctgp_tables` looked up in the message archives given (the game's own UI/USen/message.sarc, CTGP's). Unknown labels are left out.
QMap<QString, QString> CourseNames(const QString& ctgp_tables, const QList<QByteArray>& message_sarcs);

/// A track mod's zip name made readable: "3ds_rock_rock_mountain_-_bcp_reforged" -> "3DS Rock Rock Mountain - BCP Reforged".
QString PrettyName(const QString& raw);

} // namespace MoreCups
