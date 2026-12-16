#include "more_cups.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <algorithm>
#include <QSaveFile>

#include "ctgp_convert.h"
#include <QStringList>
#include <map>
#include <vector>

namespace MoreCups {

namespace {
struct BaseCourse {
    int id = -1;
    QString picture;
    QStringList fields; // base=.. name=.. platform=.. author=.. bgm=..
};

QHash<QString, BaseCourse> ReadCourses(const QString& tables, int* count) {
    QHash<QString, BaseCourse> by_folder;
    *count = 0;
    for (const QString& line : tables.split(QLatin1Char('\n'))) {
        if (!line.startsWith(QLatin1String("course "))) continue;
        ++*count;
        const QStringList t = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (t.size() < 4) continue;
        BaseCourse c;
        c.id = t[1].toInt();
        c.picture = t[3];
        for (const QString& f : t.mid(4))
            for (const char* k : {"base=", "name=", "platform=", "author=", "bgm=", "flag="})
                if (f.startsWith(QLatin1String(k))) c.fields << f;
        by_folder.insert(t[2], c);
    }
    return by_folder;
}
} // namespace

QString IconName(int gp) { return QStringLiteral("MC%1").arg(gp, 2, 10, QLatin1Char('0')); }

QList<Placed> Place(const QJsonObject& settings, const QList<TrackMod::Imported>& imported) {
    const QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
    QString taken[kCustomCups][4];
    struct Want { QString slug; int gp, slot; };
    QList<Want> wants;
    for (const TrackMod::Imported& t : imported) {
        const QJsonObject c = mods.value(t.slug).toObject();
        if (!c.value(QStringLiteral("on")).toBool(true) || c.value(QStringLiteral("mode")).toString() == QLatin1String("replace")) continue;
        const QString cup = c.value(QStringLiteral("cup")).toString();
        int gp = cup.startsWith(QLatin1String("Custom GP ")) ? cup.mid(10).toInt() : 0;
        if (gp < 1 || gp > kCustomCups) gp = 0;
        const int slot = std::clamp(c.value(QStringLiteral("slot")).toInt(0), 0, 4);
        wants.append({t.slug, gp, gp ? slot : 0});
    }
    QList<Placed> out;
    const auto put = [&](const Want& w, int gp, int slot) {
        taken[gp - 1][slot - 1] = w.slug;
        out.append({w.slug, gp, slot});
    };
    QList<Want> rest;
    for (const Want& w : wants) { // fixed places first (a place already taken -> the GP's first free place)
        if (w.gp && w.slot && taken[w.gp - 1][w.slot - 1].isEmpty()) put(w, w.gp, w.slot);
        else rest.append(w);
    }
    QList<Want> autos;
    for (const Want& w : rest) {
        bool done = false;
        for (int s = 1; w.gp && s <= 4 && !done; ++s)
            if (taken[w.gp - 1][s - 1].isEmpty()) put(w, w.gp, s), done = true;
        if (!done) autos.append(w);
    }
    for (const Want& w : autos) {
        bool done = false;
        for (int g = 1; g <= kCustomCups && !done; ++g)
            for (int s = 1; s <= 4 && !done; ++s)
                if (taken[g - 1][s - 1].isEmpty()) put(w, g, s), done = true;
    }
    return out;
}

QList<int> PlayableCups(const QList<Placed>& placed) {
    int count[kCustomCups] = {};
    for (const Placed& p : placed) ++count[p.gp - 1];
    QList<int> out;
    for (int g = 1; g <= kCustomCups; ++g)
        if (count[g - 1] == 4) out << g;
    return out;
}

QString BuildExtraTables(const QJsonObject& settings, const QList<TrackMod::Imported>& imported, const QString& ctgp_tables) {
    int course_count = 0;
    const QHash<QString, BaseCourse> base = ReadCourses(ctgp_tables, &course_count);
    QStringList lines;
    int next = course_count;
    int ids[kCustomCups][4] = {};
    for (const Placed& p : Place(settings, imported)) {
        const TrackMod::Imported* t = nullptr;
        for (const TrackMod::Imported& i : imported)
            if (i.slug == p.slug) t = &i;
        const auto it = t ? base.constFind(t->folder) : base.constEnd();
        if (it == base.constEnd()) continue;
        lines << QStringLiteral("course+ %1 %2 %3 files=%4").arg(t->folder, it->picture, it->fields.join(QLatin1Char(' ')), t->slug);
        ids[p.gp - 1][p.slot - 1] = next++;
    }
    for (int g = 1; g <= kCustomCups; ++g) {
        if (!ids[g - 1][0] || !ids[g - 1][1] || !ids[g - 1][2] || !ids[g - 1][3]) continue;
        lines << QStringLiteral("cup+ label=%1 icon=%2 courses=%3,%4,%5,%6")
                     .arg(kNameLabel + g - 1)
                     .arg(IconName(g))
                     .arg(ids[g - 1][0])
                     .arg(ids[g - 1][1])
                     .arg(ids[g - 1][2])
                     .arg(ids[g - 1][3]);
    }
    return lines.join(QLatin1Char('\n')) + (lines.isEmpty() ? QString() : QStringLiteral("\n"));
}

} // namespace MoreCups

namespace MoreCups {

QMap<int, QString> CupNames(const QJsonObject& settings) {
    QMap<int, QString> names;
    const QJsonObject cups = settings.value(QStringLiteral("cups")).toObject();
    for (int gp = 1; gp <= kCustomCups; ++gp) {
        const QString n = cups.value(QStringLiteral("gp%1").arg(gp, 2, 10, QLatin1Char('0'))).toObject().value(QStringLiteral("name")).toString().trimmed();
        names.insert(kNameLabel + gp - 1, n.isEmpty() ? QStringLiteral("Custom Cup %1").arg(gp) : n);
    }
    return names;
}

bool WriteNamesMod(const QString& ctgp_mod_dir, const QString& out_dir, const QMap<int, QString>& names, QString* error) {
    if (names.isEmpty()) {
        QDir(out_dir).removeRecursively();
        return true;
    }
    const QDir ui(QDir(ctgp_mod_dir).filePath(QStringLiteral("romfs/UI")));
    int written = 0;
    for (const QString& lang : ui.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile in(ui.filePath(lang + QStringLiteral("/message.sarc")));
        if (!in.open(QIODevice::ReadOnly)) continue;
        CtgpConvert::Sarc sarc;
        if (!sarc.read(in.readAll()) || !sarc.files.contains(QStringLiteral("CTGPText.msbt"))) continue;
        CtgpConvert::Msbt msbt;
        if (!msbt.read(sarc.files.value(QStringLiteral("CTGPText.msbt")))) continue;
        for (auto it = names.constBegin(); it != names.constEnd(); ++it) {
            const QString label = QString::number(it.key());
            if (msbt.labels.contains(label)) continue;
            msbt.add_label(label, it.value());
        }
        sarc.files[QStringLiteral("CTGPText.msbt")] = msbt.write();
        const QString target = QDir(out_dir).filePath(QStringLiteral("romfs/UI/%1/message.sarc").arg(lang));
        QDir().mkpath(QFileInfo(target).absolutePath());
        const QByteArray data = sarc.write();
        QFile old(target);
        if (old.open(QIODevice::ReadOnly) && old.readAll() == data) { ++written; continue; } // unchanged: keep its date (no re-merge)
        old.close();
        QSaveFile out(target);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) < 0 || !out.commit()) {
            if (error) *error = QStringLiteral("Cannot write ") + target;
            return false;
        }
        ++written;
    }
    if (written == 0 && error) *error = QStringLiteral("CTGP DX's message files were not found");
    return written > 0;
}

} // namespace MoreCups
