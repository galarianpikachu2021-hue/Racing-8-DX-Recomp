// SPDX-License-Identifier: GPL-3.0-or-later
#include "achievements.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <zlib.h>

namespace Achievements {

namespace {
struct ClassInfo {
    const char* id;
    const char* name;
    int block;
    bool verified;
};
// 50cc and 100cc share block 0; Mirror (block 3) is an assumption until a Mirror win has been recorded.
constexpr ClassInfo kClasses[] = {{"50", "50cc", 0, true}, {"100", "100cc", 0, true}, {"150", "150cc", 1, true}, {"200", "200cc", 2, true}, {"mirror", "Mirror", 3, false}};
} // namespace

QStringList CupNames() {
    return {"Mushroom", "Flower", "Star", "Special", "Shell", "Banana", "Leaf", "Lightning", "Egg", "Triforce", "Crossing", "Bell",
            "Golden Dash", "Lucky Cat", "Turnip", "Propeller", "Rock", "Moon", "Fruit", "Boomerang", "Feather", "Cherry", "Acorn", "Spiny"};
}

Save ReadSave(const QByteArray& file) {
    Save s;
    if (file.size() != kSaveSize) {
        s.error = QStringLiteral("Not a Mario Kart 8 Deluxe save (wrong size).");
        return s;
    }
    if (!file.startsWith("SUTC")) {
        s.error = QStringLiteral("Not a Mario Kart 8 Deluxe save (wrong header).");
        return s;
    }
    const auto* d = reinterpret_cast<const unsigned char*>(file.constData());
    const quint32 stored = d[0x38] | (d[0x39] << 8) | (d[0x3a] << 16) | (static_cast<quint32>(d[0x3b]) << 24);
    const quint32 crc = static_cast<quint32>(crc32(0, d + 0x48, static_cast<uInt>(file.size() - 0x48)));
    if (stored != crc) {
        s.error = QStringLiteral("The save's checksum does not match (it may be mid-write).");
        return s;
    }
    for (int b = 0; b < 4; ++b) s.trophies[b] = file.mid(kTrophyBase + kBlockSize * b, kCups);
    s.valid = true;
    return s;
}

QVector<Definition> Definitions() {
    QVector<Definition> out;
    const QStringList names = CupNames();
    for (int i = 0; i < kCups; ++i) {
        const bool dlc = i >= kBaseCups;
        out.push_back({QStringLiteral("cup.%1").arg(i), QStringLiteral("%1 Cup").arg(names[i]),
                       QStringLiteral("Win a gold trophy in the %1 Cup at any class.").arg(names[i]), dlc ? QStringLiteral("Booster Course Pass cups") : QStringLiteral("Cups")});
    }
    for (const ClassInfo& c : kClasses) {
        const QString extra = c.verified ? QString() : QStringLiteral(" (Mirror is not confirmed yet)");
        out.push_back({QStringLiteral("class.%1.base").arg(c.id), QStringLiteral("All cups at %1").arg(c.name),
                       QStringLiteral("Gold trophies in all 12 base cups at %1.%2").arg(c.name, extra), QStringLiteral("Classes")});
        out.push_back({QStringLiteral("class.%1.dlc").arg(c.id), QStringLiteral("All Booster Pass cups at %1").arg(c.name),
                       QStringLiteral("Gold trophies in all 12 Booster Course Pass cups at %1.%2").arg(c.name, extra), QStringLiteral("Booster Course Pass cups")});
    }
    return out;
}

QSet<QString> Evaluate(const Save& save) {
    QSet<QString> got;
    if (!save.valid) return got;
    const auto gold = [&](int block, int cup) { return save.trophies[block].size() > cup && save.trophies[block].at(cup) == 3; };
    for (int cup = 0; cup < kCups; ++cup)
        for (int b = 0; b < 4; ++b)
            if (gold(b, cup)) {
                got.insert(QStringLiteral("cup.%1").arg(cup));
                break;
            }
    for (const ClassInfo& c : kClasses) {
        bool base = true, dlc = true;
        for (int cup = 0; cup < kCups; ++cup) (cup < kBaseCups ? base : dlc) &= gold(c.block, cup);
        if (base) got.insert(QStringLiteral("class.%1.base").arg(c.id));
        if (dlc) got.insert(QStringLiteral("class.%1.dlc").arg(c.id));
    }
    return got;
}

void Store::load() {
    QFile f(path_);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (auto it = o.begin(); it != o.end(); ++it) when_.insert(it.key(), static_cast<qint64>(it.value().toDouble()));
}

void Store::save() const {
    QJsonObject o;
    for (auto it = when_.begin(); it != when_.end(); ++it) o.insert(it.key(), static_cast<double>(it.value()));
    QDir().mkpath(QFileInfo(path_).absolutePath());
    QSaveFile f(path_);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    f.commit();
}

QStringList Store::update(const QSet<QString>& earned, qint64 now) {
    QStringList fresh;
    for (const Definition& d : Definitions())
        if (earned.contains(d.id) && !when_.contains(d.id)) {
            when_.insert(d.id, now);
            fresh << d.id;
        }
    if (!fresh.isEmpty()) save();
    return fresh;
}

} // namespace Achievements
