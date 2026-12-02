// SPDX-License-Identifier: GPL-3.0-or-later
// Bringing a player's files in from another Switch emulator's data folder (Eden, yuzu, suyu, citron, sudachi): their keys, firmware, mods,
// Mario Kart 8 Deluxe save and game files. Everything is COPIED: the other emulator's folder is only ever read, nothing there is moved,
// changed or deleted, and whatever this launcher already has and would replace is kept as a backup first.
#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

#include "setup_paths.h"

namespace EmuImport {

constexpr quint64 kTitleId = 0x0100152000022000ull;

struct Source {
    QString name; ///< "Eden", "yuzu", ...
    QString dir;  ///< the data folder (holds nand/, keys/, load/)
};

/// The emulators' data folders that exist here (XDG data folder and Flatpak data on Linux, %APPDATA% on Windows).
QList<Source> Detect();

/// What a data folder holds that can be brought in.
struct Found {
    Source source;
    QString keys, titleKeys;        ///< prod.keys / title.keys paths ("" when absent)
    QString firmwareDir;            ///< nand/system/Contents/registered with .nca files ("" when none)
    int firmwareFiles = 0;
    qint64 firmwareBytes = 0;
    QString modsDir;                ///< load/0100152000022000 ("" when none)
    QStringList modNames;
    qint64 modsBytes = 0;
    QString saveDir;                ///< the newest Mario Kart 8 Deluxe save folder (holds userdata.dat) ("" when none)
    QDateTime saveTime;
    qint64 saveBytes = 0;
    QStringList gameDirs;           ///< the folders the emulator's settings list for game files
    QStringList gameCandidates;     ///< .nsp files in them whose names suggest Mario Kart 8 Deluxe (identified later, with the keys)
};
/// Reads the folder (cheap: no file is opened beyond the settings file). `config_dir` = where the emulator keeps qt-config.ini ("" = beside it).
Found Scan(const Source& source, const QString& config_dir = {});

/// The game files among `candidates`, told apart by `info(path)` (title id, version) ("" = not one of them or unreadable).
struct GameFiles {
    QString base, update;
    QStringList dlc;
};
enum class Kind { None, Base, Update, Dlc };
GameFiles Classify(const QStringList& candidates, const std::function<Kind(const QString&)>& kind_of);

using Progress = std::function<void(qint64 done, qint64 total, const QString& what)>;

/// Each returns "" or the reason. They check `cancel` between chunks and leave no half-written file.
QString ImportKeys(const Found& f, const DataLayout& to);
QString ImportFirmware(const Found& f, const DataLayout& to, const Progress& progress, const std::atomic<bool>* cancel);
/// Copies the mod folders into <to.modsDir()>/0100152000022000/ (existing mods of the same name are kept, not replaced). `imported` counts them.
QString ImportMods(const Found& f, const DataLayout& to, int* imported, const Progress& progress, const std::atomic<bool>* cancel);
/// userdata.dat into <data>/saves/; an existing save is kept as userdata.dat.before-import-<time>.
QString ImportSave(const Found& f, const DataLayout& to);
/// One game file into place (the launcher's content folder): `to` is its final path. Free space is checked first.
QString CopyBig(const QString& from, const QString& to, const Progress& progress, const std::atomic<bool>* cancel);

} // namespace EmuImport
