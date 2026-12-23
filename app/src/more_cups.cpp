#include "more_cups.h"

#include <QTextBoundaryFinder>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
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
        if (t.arena()) continue; // arenas go to the arena screen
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

static int TrackLabel(const Placed& p) {
    return kTrackLabel + (p.gp - 1) * 4 + p.slot - 1;
}

struct TrackTitle {
    QString name;
    int platform = -1;
};

// Estimated pixel advances in a 540px GP card. Keep a margin for the bevel.
static int GlyphWidth(QChar c) {
    if (c.unicode() >= 0x2e80 || c == 'W' || c == 'M') return 50;
    if (QStringLiteral(" ilI.,'!:").contains(c)) return 15;
    return c.isUpper() ? 36 : 29;
}

static constexpr int kCardWidth = 465;
static constexpr int kMinScale = 72;

static QString ScaledTitle(const QString& text) {
    QTextBoundaryFinder boundaries(QTextBoundaryFinder::Grapheme, text);
    int width = 0;
    for (auto i = boundaries.position(); i < text.size() && i >= 0; i = boundaries.toNextBoundary())
        width += GlyphWidth(text.at(i));
    if (width <= kCardWidth) return text;
    // Native MSBT control group 0, type 2, two-byte percentage. Restore 100%
    // at the end, just like the game's own long course titles.
    const auto scale = [](int percent) {
        const char16_t tag[] = {14, 0, 2, 2, static_cast<char16_t>(percent)};
        return QString::fromUtf16(tag, 5);
    };
    return scale(qMax(kMinScale, kCardWidth * 100 / width)) + text + scale(100);
}

/// A track's menu name and console subtag. The tag is the player's choice on the More tab ("tag": a key of TrackMod::Tags(), "none",
/// or absent = the one found at import); a tag written in the name is taken out of the name either way.
static TrackTitle MenuTitle(const TrackMod::Imported& track, const QJsonObject& settings) {
    QString name = PrettyName(track.name);
    static const auto insensitive = QRegularExpression::CaseInsensitiveOption;
    static const QRegularExpression style(R"(^.+?[- ]styled?\s+(?=\S))", insensitive);
    static const QRegularExpression version(R"(\s+v\d[\d.]*([a-z]+\d*)?$)", insensitive);
    static const QRegularExpression extras(R"(\s+(-\s+.*|retexture|remastered|reforged|crashfix|hotfix|bugfix)$)", insensitive);
    name.remove(style).remove(version);
    const QString found = TrackMod::TagOf(name, &name); // first: "GCN - Baby Park" is a tag and a name, not an extra
    name.remove(extras);
    const QString chosen = settings.value(QStringLiteral("track_mods")).toObject().value(track.slug).toObject().value(QStringLiteral("tag")).toString();
    const QString tag = chosen == QLatin1String("none") ? QString() : !chosen.isEmpty() ? chosen : !track.tag.isEmpty() ? track.tag : found;
    const int platform = TrackMod::TagLabel(tag);
    if (name.isEmpty()) name = track.slug;
    // Shrink the card title first. Truncate only at a grapheme boundary
    // if the name still exceeds the available space at minimum scale.
    QTextBoundaryFinder boundaries(QTextBoundaryFinder::Grapheme, name);
    int width = 0;
    qsizetype start = 0;
    for (int i = 0; ; ++i) {
        const auto end = boundaries.toNextBoundary();
        if (end < 0) break;
        width += GlyphWidth(name.at(start));
        if (width * kMinScale > kCardWidth * 100 || i >= kTrackNameLimit) {
            name = name.left(start).trimmed();
            break;
        }
        start = end;
    }
    return {name, platform};
}

QMap<int, QString> TrackNames(const QJsonObject& settings, const QList<TrackMod::Imported>& imported) {
    QMap<int, QString> names;
    for (const Placed& p : Place(settings, imported)) {
        for (const auto& track : imported) {
            if (track.slug != p.slug) continue;
            const auto title = MenuTitle(track, settings);
            names.insert(TrackLabel(p), title.name);
            names.insert(TrackLabel(p) + 100, title.name);
            if (title.platform == 500006) names.insert(title.platform, "MKW");
            break;
        }
    }
    return names;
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
        QStringList fields;
        for (const auto& field : it->fields)
            if (!field.startsWith("name=") && !field.startsWith("platform=")) fields << field;
        lines << QStringLiteral("course+ %1 %2 %3 name=%4 platform=%5 files=%6")
                     .arg(t->folder, t->own_picture ? t->slug + QStringLiteral("_00") : it->picture, fields.join(' '))
                     .arg(TrackLabel(p)).arg(MenuTitle(*t, settings).platform).arg(t->slug);
        ids[p.gp - 1][p.slot - 1] = next++;
    }
    int k = -1; // arena k is named by kArenaLabel + k, as in ArenaNames
    for (const TrackMod::Imported& t : ExtraArenas(settings, imported)) { // the later fields win: the arena's own name, no platform tag
        ++k;
        const auto it = base.constFind(t.folder);
        if (it == base.constEnd()) continue;
        lines << QStringLiteral("course+ %1 %2 %3 name=%4 platform=-1 files=%5 arena=1")
                     .arg(t.folder, it->picture, it->fields.join(QLatin1Char(' '))) // the arena screen has only its arenas' pictures loaded
                     .arg(kArenaLabel + k)
                     .arg(t.slug);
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

QList<TrackMod::Imported> ExtraArenas(const QJsonObject& settings, const QList<TrackMod::Imported>& imported) {
    const QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
    QList<TrackMod::Imported> out;
    for (const TrackMod::Imported& t : imported) {
        const QJsonObject c = mods.value(t.slug).toObject();
        if (t.arena() && c.value(QStringLiteral("on")).toBool(true) && c.value(QStringLiteral("mode")).toString() != QLatin1String("replace") &&
            out.size() < kMaxArenas)
            out << t;
    }
    return out;
}

QMap<int, QString> ArenaNames(const QJsonObject& settings, const QList<TrackMod::Imported>& imported) {
    QMap<int, QString> names;
    int k = 0;
    for (const TrackMod::Imported& t : ExtraArenas(settings, imported)) {
        names.insert(kArenaLabel + k, PrettyName(t.name));
        names.insert(kArenaLabel + 100 + k, PrettyName(t.name));
        ++k;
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
            const int title = it.key() - (kTrackLabel + 100);
            const bool card = title >= 0 && title < 4 * kCustomCups;
            msbt.add_label(label, card ? ScaledTitle(it.value()) : it.value());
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

QMap<QString, QString> CourseNames(const QString& ctgp_tables, const QList<QByteArray>& message_sarcs) {
    // label -> text from every MSBT of the archives (control tags dropped)
    QHash<QString, QString> text;
    for (const QByteArray& raw : message_sarcs) {
        CtgpConvert::Sarc sarc;
        if (!sarc.read(raw)) continue;
        for (auto it = sarc.files.cbegin(); it != sarc.files.cend(); ++it) {
            if (!it.key().endsWith(QLatin1String(".msbt"))) continue;
            CtgpConvert::Msbt m;
            if (!m.read(it.value())) continue;
            for (auto l = m.labels.cbegin(); l != m.labels.cend(); ++l) {
                if (text.contains(l.key()) || l.value() >= quint32(m.strings.size())) continue;
                const QByteArray& b = m.strings[int(l.value())];
                QString out;
                for (qsizetype o = 0; o + 1 < b.size();) {
                    const quint16 c = quint16(uchar(b[o]) | (uchar(b[o + 1]) << 8));
                    o += 2;
                    if (c == 0) break;
                    if (c == 0x0e) { // tag: group, type, size in bytes, data
                        if (o + 6 > b.size()) break;
                        o += 6 + (uchar(b[o + 4]) | (uchar(b[o + 5]) << 8));
                    } else if (c == 0x0f) {
                        o += 4;
                    } else {
                        out += QChar(c);
                    }
                }
                text.insert(l.key(), out.simplified());
            }
        }
    }
    QMap<QString, QString> names;
    for (const QString& line : ctgp_tables.split(QLatin1Char('\n'))) {
        if (!line.startsWith(QLatin1String("course "))) continue;
        const QStringList f = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString& t : f)
            if (t.startsWith(QLatin1String("name="))) {
                const QString n = text.value(t.mid(5));
                if (!n.isEmpty() && !names.contains(f.value(2))) names.insert(f.value(2), n);
            }
    }
    return names;
}

QString PrettyName(const QString& raw) {
    static const QStringList kUpper{QStringLiteral("3ds"), QStringLiteral("ds"), QStringLiteral("gcn"), QStringLiteral("n64"), QStringLiteral("snes"),
                                    QStringLiteral("gba"), QStringLiteral("bcp"), QStringLiteral("mkw"), QStringLiteral("wii"), QStringLiteral("dlc"),
                                    QStringLiteral("gp"), QStringLiteral("dx"), QStringLiteral("ctgp"), QStringLiteral("mk8"), QStringLiteral("mk8dx"),
                                    QStringLiteral("sfc"), QStringLiteral("rmx"), QStringLiteral("tour")};
    QString s = raw;
    s.replace(QLatin1Char('_'), QLatin1Char(' '));
    QStringList words = s.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    // a download site's id at the end ("gba_battle_course_1_fa084", "bob-omb_battlefield_98566"): five hex characters with a digit
    static const QRegularExpression kSiteId(QStringLiteral("^(?=.*[0-9])[0-9a-f]{5}$"));
    if (words.size() > 1 && kSiteId.match(words.last()).hasMatch()) words.removeLast();
    for (QString& w : words) {
        const QString low = w.toLower();
        if (kUpper.contains(low)) w = low == QLatin1String("tour") ? QStringLiteral("Tour") : low.toUpper();
        else if (!w.isEmpty() && w[0].isLower()) w[0] = w[0].toUpper();
    }
    return words.join(QLatin1Char(' '));
}

} // namespace MoreCups
