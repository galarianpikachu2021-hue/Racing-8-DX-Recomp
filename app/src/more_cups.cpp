#include "more_cups.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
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

QString BuildExtraTables(const QJsonObject& settings, const QList<TrackMod::Imported>& imported, const QString& ctgp_tables, int track_count,
                         int first_course) {
    const QJsonObject tracks = settings.value(QStringLiteral("tracks")).toObject();
    const QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
    int course_count = first_course + track_count;
    const QHash<QString, BaseCourse> base = ReadCourses(ctgp_tables, &course_count);
    if (course_count < first_course + track_count) course_count = first_course + track_count;
    QStringList lines;
    std::map<int, std::vector<int>> gps; // GP number -> course ids
    std::map<int, int> default_gp;       // course id -> its default GP (for the "changed" test)
    for (int i = 0; i < track_count; ++i) {
        const QJsonObject row = tracks.value(QStringLiteral("track%1").arg(i, 2, 10, QLatin1Char('0'))).toObject();
        const int id = first_course + i;
        int gp = i / 4 + 1;
        default_gp[id] = gp;
        if (row.contains(QStringLiteral("on")) && !row.value(QStringLiteral("on")).toBool()) continue;
        const QString text = row.value(QStringLiteral("cup")).toString();
        if (text.startsWith(QStringLiteral("Placeholder GP "))) gp = text.mid(15).toInt();
        if (gp >= 1 && gp <= 24) gps[gp].push_back(id);
    }
    int next = course_count, k = 0;
    for (const TrackMod::Imported& t : imported) {
        const QJsonObject c = mods.value(t.slug).toObject();
        if (!c.value(QStringLiteral("on")).toBool(true) || c.value(QStringLiteral("mode")).toString() == QLatin1String("replace")) continue;
        const auto it = base.constFind(t.folder);
        if (it == base.constEnd()) continue;
        const int id = next++;
        lines << QStringLiteral("course+ %1 %2 %3 files=%4").arg(t.folder, it->picture, it->fields.join(QLatin1Char(' ')), t.slug);
        int gp = 17 + k++ / 4;
        const QString text = c.value(QStringLiteral("cup")).toString();
        if (text.startsWith(QStringLiteral("Placeholder GP "))) gp = text.mid(15).toInt();
        if (gp >= 1 && gp <= 24) gps[gp].push_back(id);
    }
    static const char* const icons[] = {"Boo", "Blooper", "Penguin", "Packun", "CloudFlower", "SuperCrown", "GrandStar", "MultiMoon",
                                         "SuperLeaf", "Squid", "Heart", "ShineSprite", "ExtraMushroom", "IceFlower", "PranksterComet", "Coin"};
    const QJsonObject cups = settings.value(QStringLiteral("cups")).toObject();
    const auto named = [&](int gp) { return !cups.value(QStringLiteral("gp%1").arg(gp, 2, 10, QLatin1Char('0'))).toObject().value(QStringLiteral("name")).toString().trimmed().isEmpty(); };
    for (int gp = 1; gp <= 24; ++gp) {
        const auto it = gps.find(gp);
        const bool four = it != gps.end() && it->second.size() == 4;
        QStringList c;
        if (four)
            for (int id : it->second) c << QString::number(id);
        const QString label = named(gp) ? QStringLiteral(" label=%1").arg(kNameLabel + gp - 1) : QString();
        if (gp <= 16) {
            bool same = true;
            for (int j = 0; four && j < 4; ++j) same = same && it->second[static_cast<size_t>(j)] == first_course + (gp - 1) * 4 + j;
            const QString courses = four && !same ? QStringLiteral(" courses=") + c.join(QLatin1Char(',')) : QString();
            if (!label.isEmpty() || !courses.isEmpty()) lines << QStringLiteral("cupset %1%2%3").arg(24 + gp - 1).arg(label, courses);
        } else if (four) {
            lines << QStringLiteral("cup+ label=%1 icon=%2 courses=%3")
                         .arg(named(gp) ? kNameLabel + gp - 1 : 700000 + (gp - 1) % 16)
                         .arg(QLatin1String(icons[(gp - 1) % 16]), c.join(QLatin1Char(',')));
        }
    }
    return lines.join(QLatin1Char('\n')) + (lines.isEmpty() ? QString() : QStringLiteral("\n"));
}

} // namespace MoreCups

namespace MoreCups {

QMap<int, QString> CupNames(const QJsonObject& settings) {
    QMap<int, QString> names;
    const QJsonObject cups = settings.value(QStringLiteral("cups")).toObject();
    for (int gp = 1; gp <= 24; ++gp) {
        const QString n = cups.value(QStringLiteral("gp%1").arg(gp, 2, 10, QLatin1Char('0'))).toObject().value(QStringLiteral("name")).toString().trimmed();
        if (!n.isEmpty()) names.insert(kNameLabel + gp - 1, n);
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
