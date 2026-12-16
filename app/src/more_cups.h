#pragma once
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

#include "track_mod.h"

/// "More than CTGP" plugin -> engine: the extra-tables text (docs/MORE_THAN_CTGP.md) from the plugin's saved settings.
/// Track rows: CTGP's 64 tracks are track<NN> (course id first_course + NN); imported track mods follow with the next ids. A
/// track's "cup" is "Placeholder GP <n>" (1..16 = CTGP's own 16 cups, 17.. = new ones; unset = where it is by default), "on"
/// (unset = true). Imported mods set to "replace" are not tracks (they overwrite the game's course instead).
/// Output lines: "course+ ..." for each imported extra track, "cupset <id> [label=..] [courses=..]" when a CTGP cup has its own name
/// or holds another four tracks than by default, "cup+ ..." for each new GP with four tracks. GPs without exactly four tracks are left out.
namespace MoreCups {
constexpr int kNameLabel = 700100; ///< text label of GP n's own name = kNameLabel + n - 1 (CTGPText.msbt; CTGP's own end at 700015)
QString BuildExtraTables(const QJsonObject& settings, const QList<TrackMod::Imported>& imported = {}, const QString& ctgp_tables = {},
                         int track_count = 64, int first_course = 124);
/// The names typed on the tab: text label -> name.
QMap<int, QString> CupNames(const QJsonObject& settings);
/// Writes <out_dir>/romfs/UI/<lang>/message.sarc for every language CTGP DX has: CTGP's file with the names added as new labels (the
/// launcher's text merge then combines it with CTGP's). No names = the folder is removed.
bool WriteNamesMod(const QString& ctgp_mod_dir, const QString& out_dir, const QMap<int, QString>& names, QString* error);
}
