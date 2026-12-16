// SPDX-License-Identifier: GPL-3.0-or-later
// Launcher achievements. They are kept in the launcher's own file (<config>/achievements.json), never in the game save: the save is
// only READ (userdata.dat of Mario Kart 8 Deluxe) to see what the player has earned.
//
// Save layout (found 2026-12-16 from recorded Grand Prix wins, see CLAUDE.md): 80736 bytes, "SUTC", CRC32 at 0x38 over [0x48, end).
// Trophy bytes: 0x6f0 + 0x20 * block + cup, one byte per cup, 0 none / 1 bronze / 2 silver / 3 gold. Cups are in the game's cup-table
// order (12 base cups, then the 12 Booster Course Pass cups). Blocks: 0 = 50cc AND 100cc together (the save cannot tell them apart),
// 1 = 150cc, 2 = 200cc, 3 = Mirror (assumed, not yet seen). The star ratings are the same layout 0x100 bytes earlier.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Achievements {

constexpr int kSaveSize = 80736;
constexpr int kTrophyBase = 0x6f0;
constexpr int kBlockSize = 0x20;
constexpr int kCups = 24; ///< 12 base + 12 Booster Course Pass
constexpr int kBaseCups = 12;

struct Save {
    bool valid = false;
    QString error;
    QByteArray trophies[4]; ///< per block, kCups bytes each
};

/// Reads the trophy blocks from a userdata.dat image; checks size, magic and CRC.
Save ReadSave(const QByteArray& file);

struct Definition {
    QString id;
    QString title;
    QString text;
    QString group; ///< "Cups", "Classes", "Booster Course Pass"
};

QStringList CupNames(); ///< kCups names, in save order
QVector<Definition> Definitions();
/// Ids of every achievement the save has earned.
QSet<QString> Evaluate(const Save& save);

/// Remembers when each achievement was first seen: {id: unix seconds}.
class Store {
public:
    explicit Store(const QString& path) : path_(path) { load(); }
    bool has(const QString& id) const { return when_.contains(id); }
    qint64 when(const QString& id) const { return when_.value(id); }
    /// Records the ones not seen before and saves; returns those (in definition order).
    QStringList update(const QSet<QString>& earned, qint64 now);
    int count() const { return when_.size(); }

private:
    void load();
    void save() const;
    QString path_;
    QHash<QString, qint64> when_;
};

} // namespace Achievements
