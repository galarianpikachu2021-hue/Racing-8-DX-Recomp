// SPDX-License-Identifier: GPL-3.0-or-later
#include "kart_mod.h"
#include "bntx_edit.h"
#include "menu_merge.h"
#include "ctgp_ceremony.h"
#include "mod_addon.h"
#include "mod_source.h"
#include "zip_archive.h"

#include <QDir>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QSet>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

namespace KartMod {
namespace {
bool Fail(QString* error, const QString& message) {
    if (error) *error = message;
    return false;
}
QString Payload(const QString& path) {
    const QString file = path.section('/', -1);
    if (file.compare("Parts.bin", Qt::CaseInsensitive) == 0) return "romfs/Common/Mush/Parts.bin";
    if (file.compare("elink2.bin", Qt::CaseInsensitive) == 0) return "romfs/Common/Effect/elink2.bin";
    static const QRegularExpression kart(R"((?:^|/)Kart/(Arm|Body|BodyTex|Tire|TireTex|Wing|WingTex)/([A-Za-z0-9_]+\.szs)$)");
    const auto match = kart.match(path);
    if (match.hasMatch()) return "romfs/Kart/" + match.captured(1) + "/" + file;
    // pictures: tc_KP_<key>^l.png, also under a prefixed name ("greentc_KP_G_Flw^l.png"); loose game pictures of one part
    if (const int at = file.indexOf("tc_KP_"); at >= 0 && file.endsWith(".png", Qt::CaseInsensitive)) return "icons/" + file.mid(at);
    if (path.contains("UI/cmn/menu/tc_KP_") && file.startsWith("tc_KP_") && file.endsWith("^l.bntx")) return "romfs/UI/cmn/menu/" + file;
    return {};
}
const QRegularExpression slugPattern("^M[KWG]_[0-9]{2,6}$");
}

QList<Imported> List(const QString& root) {
    QList<Imported> list;
    if (root.isEmpty()) return list;
    const QDir dir(root);
    for (const QString& slug : dir.entryList({"M?_*"}, QDir::Dirs | QDir::NoSymLinks, QDir::Name)) {
        if (!slugPattern.match(slug).hasMatch()) continue;
        QDir d(dir.filePath(slug));
        QFile file(d.filePath("info.json"));
        if (!file.open(QIODevice::ReadOnly)) continue;
        const auto meta = QJsonDocument::fromJson(file.readAll()).object();
        Imported k;
        k.slug = slug;
        k.name = meta.value("name").toString();
        k.body = meta.value("body").toString();
        if (meta.contains("tire")) k.kind = Tire, k.part = meta.value("tire").toString();
        else if (meta.contains("glider")) k.kind = Glider, k.part = meta.value("glider").toString();
        const QChar want = k.kind == Body ? 'K' : k.kind == Tire ? 'W' : 'G';
        if (k.name.isEmpty() || slug[1] != want) continue;
        if (k.kind == Body && !QRegularExpression("^Body[KBV]_[A-Za-z0-9_]+$").match(k.body).hasMatch()) continue;
        if (k.kind != Body && !QRegularExpression("^[A-Za-z0-9]+$").match(k.part).hasMatch()) continue;
        k.tires = QDir(d.filePath("romfs/Kart/Tire")).entryList({"*.szs"}, QDir::Files);
        k.parts = d.exists("romfs/Common/Mush/Parts.bin");
        k.effects = d.exists("romfs/Common/Effect/elink2.bin");
        list << k;
    }
    return list;
}

namespace {
/// The part a romfs/Kart/ file belongs to: kind and code ("romfs/Kart/TireTex/TireK_Zst_Alb.szs" = tire "Zst"), or kind -1.
std::pair<int, QString> PartOf(const QString& relative) {
    static const QRegularExpression re(R"(^romfs/Kart/(Tire|TireTex|Wing|WingTex)/(?:Tire[A-Z]?|Wing)_([A-Za-z0-9]+)[_.])");
    const auto m = re.match(relative);
    if (!m.hasMatch()) return {-1, {}};
    return {m.captured(1).startsWith("Tire") ? int(Tire) : int(Glider), m.captured(2)};
}
/// Where a file of the download sits: the folder holding its romfs/ (or its own folder for loose files), "" = the top.
QString RootOf(const QString& path) {
    const int at = path.indexOf("romfs/", 0, Qt::CaseInsensitive);
    if (at == 0 || (at > 0 && path[at - 1] == '/')) return path.left(at);
    const int kart = path.indexOf("Kart/");
    if (kart == 0 || (kart > 0 && path[kart - 1] == '/')) return path.left(kart);
    const int slash = path.lastIndexOf('/');
    return slash < 0 ? QString() : path.left(slash + 1);
}
QString NiceName(const QString& root, const QString& archive) {
    QString folder = root;
    while (folder.endsWith('/')) folder.chop(1);
    folder = folder.section('/', -1);
    if (folder.isEmpty() || QRegularExpression("^[a-fA-F0-9]{16}$").match(folder).hasMatch()) return QFileInfo(archive).completeBaseName();
    return folder;
}
bool CheckBin(const QString& dest, const QString& relative, QString* error) {
    if (!relative.endsWith(".bin")) return true;
    QFile file(dest);
    if (!file.open(QIODevice::ReadOnly) || file.size() < 16 || file.read(4) != (relative.endsWith("Parts.bin") ? "STRP" : "XLNK"))
        return Fail(error, "Invalid companion file: " + relative);
    return true;
}
KartMod::PngWriter g_png_writer;
/// The picture tc_KP_<key>^l out of a menu archive a mod ships (UI/cmn/menu.sarc), or a null image.
CtgpCeremony::Rgba PictureFromMenu(const QByteArray& sarc, const QString& key) {
    MenuMerge::Archive menu, layout;
    const QByteArray raw = sarc.startsWith("Yaz0") ? MenuMerge::Yaz0Decode(sarc) : sarc;
    const int at = menu.read(raw) ? menu.find("mn_L_KartParts_00.szs") : -1;
    if (at < 0 || !layout.read(MenuMerge::Yaz0Decode(menu.members[at].data))) return {};
    for (const auto& member : layout.members) {
        if (!member.data.startsWith("BNTX") || !Bntx::Names(member.data).contains("tc_KP_" + key + "^l")) continue;
        QString e;
        return CtgpCeremony::DecodeTexture(member.data, &e, "tc_KP_" + key + "^l");
    }
    return {};
}
/// One entry to install: its kind, part, name and files (path in the entry -> the download's file).
struct Entry {
    int kind = Body;
    QString body, part, name, root;
    QList<QPair<QString, const ModSource::File*>> files;
    CtgpCeremony::Rgba picture; ///< from a menu archive of the download
};
bool Install(const Entry& e, const QString& root, QString* slug, QString* error) {
    QTemporaryDir stage(QDir(root).filePath(".import-XXXXXX"));
    if (!stage.isValid()) return Fail(error, "Cannot stage the kart import.");
    quint64 bytes = 0;
    for (const auto& [relative, file] : e.files) {
        const QString dest = stage.filePath(relative);
        if (!QDir().mkpath(QFileInfo(dest).path()) || !file->write(dest, error) || !CheckBin(dest, relative, error)) return false;
        if ((bytes += quint64(QFileInfo(dest).size())) > (512ULL << 20)) return Fail(error, "Kart import exceeds 512 MiB.");
    }
    if (!e.picture.isNull()) {
        const QString key = e.kind == Tire ? "T_" + e.part : "G_" + e.part;
        const QString to = stage.filePath("icons/tc_KP_" + key + "^l.png");
        if (!QFileInfo::exists(to) && g_png_writer && (!QDir().mkpath(QFileInfo(to).path()) || !g_png_writer(e.picture, to)))
            return Fail(error, "Cannot save the picture.");
    }
    QJsonObject meta{{"name", e.name}};
    if (e.kind == Body) meta.insert("body", e.body);
    else meta.insert(e.kind == Tire ? "tire" : "glider", e.part);
    QSaveFile file(stage.filePath("info.json"));
    const auto json = QJsonDocument(meta).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit()) return Fail(error, "Cannot save kart metadata.");
    const QString prefix = e.kind == Body ? "MK_" : e.kind == Tire ? "MW_" : "MG_";
    int i = 0;
    QString dest;
    do dest = QDir(root).filePath(prefix + QString("%1").arg(i++, 2, 10, QLatin1Char('0')));
    while (QFileInfo::exists(dest));
    if (!QDir().rename(stage.path(), dest)) return Fail(error, "Cannot install the kart.");
    stage.setAutoRemove(false);
    if (slug) *slug = QFileInfo(dest).fileName();
    return true;
}

/// Import and ImportFolder: `name` (when set) names the entries instead of the download's folders.
bool ImportSources(const QStringList& paths, const QString& root, const QString& name, QString* error, QStringList* made) {
    if (root.isEmpty() || !QDir().mkpath(root)) return Fail(error, "Cannot create the kart library.");
    std::vector<ModSource::Source> sources; // the files below point into these: filled first, then left alone
    QList<QPair<const ModSource::File*, QString>> all; // file, the download it came from
    for (const QString& path : paths) {
        sources.emplace_back();
        if (!ModSource::Open(path, QDir(root).filePath(".work"), &sources.back(), error)) return false;
    }
    for (size_t i = 0; i < sources.size(); ++i)
        for (const auto& f : std::as_const(sources[i].files)) all.append({&f, paths[int(i)]});
    // the files this importer knows (others: readmes, previews)
    struct Known { const ModSource::File* file; QString archive, relative, root; };
    QList<Known> known;
    QString body, body_name;
    for (const auto& [file, archive] : all) {
        const QString path = QDir::fromNativeSeparators(file->name);
        QString relative = Payload(path);
        if (relative.isEmpty() && path.endsWith("UI/cmn/menu.sarc", Qt::CaseInsensitive)) relative = "#menu";
        if (relative.isEmpty()) continue;
        known.append({file, archive, relative, RootOf(path)});
        if (relative.startsWith("romfs/Kart/Body/")) {
            if (!body.isEmpty()) return Fail(error, "Choose one kart body with its companion ZIPs.");
            body = QFileInfo(relative).completeBaseName();
            if (!QRegularExpression("^Body[KBV]_[A-Za-z0-9_]+$").match(body).hasMatch()) return Fail(error, "Unrecognized kart body: " + body);
            body_name = name.isEmpty() ? NiceName(RootOf(path), archive) : name;
        }
    }
    QList<Entry> entries;
    if (!body.isEmpty()) { // one kart: everything goes with it
        Entry e{Body, body, {}, body_name, {}, {}, {}};
        QSet<QString> seen;
        for (const Known& k : known) {
            if (k.relative == "#menu") continue;
            if (seen.contains(k.relative.toLower())) return Fail(error, "Duplicate kart file: " + k.relative);
            seen.insert(k.relative.toLower());
            e.files.append({k.relative, k.file});
        }
        entries << e;
    } else { // each tire / glider of each mod folder in the download
        for (const Known& k : known) {
            const auto [kind, code] = PartOf(k.relative);
            if (kind < 0) continue;
            auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.kind == kind && e.part == code && e.root == k.root; });
            if (it == entries.end()) {
                entries.append({kind, {}, code, name.isEmpty() ? NiceName(k.root, k.archive) : name, k.root, {}, {}});
                it = entries.end() - 1;
            }
            if (std::any_of(it->files.begin(), it->files.end(), [&](const auto& f) { return f.first.compare(k.relative, Qt::CaseInsensitive) == 0; }))
                return Fail(error, "Duplicate kart file: " + k.relative);
            it->files.append({k.relative, k.file});
        }
        if (entries.isEmpty()) return Fail(error, "Select the main kart ZIP together with its wheel and exhaust ZIPs, or tire / glider mods.");
        // names: a folder with several parts names each after its part
        QList<bool> shared;
        for (const Entry& e : entries)
            shared << (std::count_if(entries.begin(), entries.end(), [&](const Entry& o) { return o.root == e.root && o.name == e.name; }) > 1);
        for (int i = 0; i < entries.size(); ++i)
            if (shared[i]) entries[i].name += QString::fromUtf8(" \u2013 ") + PartName(entries[i].kind, entries[i].part);
        // pictures and the part's own loose pictures (UI/cmn/menu/tc_KP_G_Umb_00^l.bntx): the nearest folder that has them
        for (Entry& e : entries) {
            const QString key = (e.kind == Tire ? "T_" : "G_") + e.part;
            const Known* best_png = nullptr;
            const Known* menu = nullptr;
            for (const Known& k : known) {
                const bool near = e.root.startsWith(k.root) || k.root.startsWith(e.root);
                if (!near) continue;
                const QString file = k.relative.section('/', -1);
                if (k.relative.startsWith("icons/") && file.startsWith("tc_KP_" + key + "^l")) {
                    if (!best_png || k.root.size() > best_png->root.size() || (k.root == e.root && best_png->root != e.root)) best_png = &k;
                } else if (k.relative.startsWith("romfs/UI/cmn/menu/") && file.startsWith("tc_KP_" + key + "_") && k.root == e.root) {
                    e.files.append({k.relative, k.file});
                } else if (k.relative == "#menu" && (!menu || k.root == e.root)) {
                    menu = &k;
                }
            }
            if (best_png) e.files.append({"icons/tc_KP_" + key + "^l.png", best_png->file});
            else if (menu) {
                QTemporaryDir tmp(QDir(root).filePath(".menu-XXXXXX"));
                QFile f(tmp.filePath("menu.sarc"));
                if (tmp.isValid() && menu->file->write(f.fileName(), nullptr) && f.open(QIODevice::ReadOnly)) e.picture = PictureFromMenu(f.readAll(), key);
            }
        }
    }
    QStringList slugs;
    for (const Entry& e : entries) {
        QString slug;
        if (!Install(e, root, &slug, error)) return false;
        slugs << slug;
    }
    if (made) *made = slugs;
    return true;
}
} // namespace

void SetPngWriter(PngWriter writer) { g_png_writer = std::move(writer); }

bool Import(const QStringList& archives, const QString& root, QString* error, QStringList* made) {
    return ImportSources(archives, root, {}, error, made);
}

bool AddCompanions(const QString& entry_dir, const QStringList& archives, QString* error) {
    if (!QFileInfo::exists(QDir(entry_dir).filePath("info.json"))) return Fail(error, "The kart is not in the library.");
    QTemporaryDir stage(QDir(entry_dir).filePath(".add-XXXXXX"));
    if (!stage.isValid()) return Fail(error, "Cannot stage the files.");
    QStringList added;
    quint64 bytes = 0;
    for (const auto& archive : archives) {
        ZipArchive zip;
        if (!zip.open(archive, error)) return false;
        bool any = false;
        for (const auto& entry : zip.entries()) {
            if (entry.is_directory()) continue;
            const auto relative = Payload(ZipArchive::safeRelativePath(entry.name));
            if (relative.isEmpty()) continue;
            if (relative.startsWith("romfs/Kart/Body/")) return Fail(error, QFileInfo(archive).fileName() + " holds a kart body: import it as a new kart.");
            if (added.contains(relative, Qt::CaseInsensitive)) return Fail(error, "Duplicate kart file: " + relative);
            if (entry.size > (512ULL << 20) - bytes) return Fail(error, "The files exceed 512 MiB.");
            bytes += entry.size;
            const QString dest = stage.filePath(relative);
            if (!zip.extract(entry, dest, error)) return false;
            if (relative.endsWith(".bin")) {
                QFile file(dest);
                if (!file.open(QIODevice::ReadOnly) || file.size() < 16 || file.read(4) != (relative.endsWith("Parts.bin") ? "STRP" : "XLNK"))
                    return Fail(error, "Invalid companion file: " + relative);
            }
            added << relative;
            any = true;
        }
        if (!any) return Fail(error, QFileInfo(archive).fileName() + " has no supported kart files.");
    }
    if (added.isEmpty()) return Fail(error, "Choose the Parts.bin or exhaust ZIPs to add.");
    for (const QString& relative : added) {
        const QString to = QDir(entry_dir).filePath(relative);
        if (!QDir().mkpath(QFileInfo(to).path())) return Fail(error, "Cannot add " + relative);
        const QString old = to + ".old";
        QFile::remove(old);
        if (QFileInfo::exists(to) && !QFile::rename(to, old)) return Fail(error, "Cannot replace " + relative);
        if (!QFile::rename(stage.filePath(relative), to) && !QFile::copy(stage.filePath(relative), to)) {
            QFile::rename(old, to);
            return Fail(error, "Cannot add " + relative);
        }
        QFile::remove(old);
    }
    return true;
}

bool ImportFolder(const QString& dir, const QString& root, const QString& name, QStringList* slugs, QString* error) {
    if (!QFileInfo(QDir(dir).filePath("romfs/Kart")).isDir()) return Fail(error, "The mod has no kart parts (romfs/Kart/...).");
    return ImportSources({dir}, root, name, error, slugs);
}

} // namespace KartMod

namespace KartMod {
namespace {
/// Files of the chosen karts as they go into the "More karts" mod: source file -> path in the mod. A kart in "New kart" mode keeps its
/// Kart/ files under KartSlot/<slug>/ (the engine serves them only to the racer who picked it); Parts.bin / elink2.bin are game-wide.
/// `selected` is in priority order: when two replace the same file, the first one's is used.
QList<QPair<QString, QString>> Layout(const QString& root, const QList<KartMod::Imported>& selected, const QJsonObject& modes) {
    QList<QPair<QString, QString>> out;
    for (const auto& k : selected) {
        const QDir source(QDir(root).filePath(k.slug));
        QDirIterator files(source.filePath("romfs"), QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            const QString path = files.next(), relative = source.relativeFilePath(path);
            if (Payload(relative) != relative) continue;
            const bool slot = modes.value(k.slug).toInt() == 2;
            if (slot && relative.startsWith("romfs/UI/")) continue; // a new part's picture is its own texture, not the game's
            if (slot && k.kind != Body && !relative.startsWith("romfs/Kart/")) continue; // tires / gliders: their own files only
            out.append({path, slot && relative.startsWith("romfs/Kart/") ? "romfs/KartSlot/" + k.slug + "/" + relative.mid(6) : relative});
        }
    }
    return out;
}

/// Makes <mods>/More karts hold exactly `files` (none: the folder goes). Unchanged sources (size, time) are not copied again.
bool InstallGroup(const QDir& dir, const QList<QPair<QString, QString>>& files, QString* error) {
    const QString target = dir.filePath("More karts"), marker = "/.made-by-plugin", sig_file = "/.signature";
    const bool existing = QFileInfo::exists(target);
    if (existing && (QFileInfo(target).isSymLink() || !QFileInfo::exists(target + marker)))
        return files.isEmpty() || Fail(error, "A mod named \"More karts\" that the plugin did not make is in the way.");
    if (files.isEmpty()) return !existing || QDir(target).removeRecursively() || Fail(error, "Cannot remove the kart mods.");
    QByteArray sig = "1\n";
    for (const auto& [from, to] : files) {
        const QFileInfo fi(from);
        sig += (to + '|' + QString::number(fi.size()) + '|' + QString::number(fi.lastModified().toMSecsSinceEpoch()) + '\n').toUtf8();
    }
    if (QFile f(target + sig_file); existing && f.open(QIODevice::ReadOnly) && f.readAll() == sig) return true;
    QTemporaryDir stage(dir.filePath(".kart-XXXXXX"));
    if (!stage.isValid() || !QFile(stage.path() + marker).open(QIODevice::WriteOnly)) return Fail(error, "Cannot stage kart files.");
    QSet<QString> seen;
    for (const auto& [from, to] : files) {
        if (seen.contains(to.toLower())) return Fail(error, "Two karts replace " + to.mid(6));
        seen.insert(to.toLower());
        const QString out = stage.filePath(to);
        if (!QDir().mkpath(QFileInfo(out).path()) || !QFile::copy(from, out)) return Fail(error, "Cannot copy " + to);
    }
    if (QFile f(stage.path() + sig_file); !f.open(QIODevice::WriteOnly) || f.write(sig) != sig.size()) return Fail(error, "Cannot stage kart files.");
    const QString backup = stage.path() + "-old";
    if (existing && !QDir().rename(target, backup)) return Fail(error, "Cannot move the previous kart files.");
    if (!QDir().rename(stage.path(), target)) {
        if (existing) QDir().rename(backup, target);
        return Fail(error, "Cannot activate the kart files.");
    }
    stage.setAutoRemove(false);
    if (existing) QDir(backup).removeRecursively();
    return true;
}
} // namespace
} // namespace KartMod

bool KartMod::SyncMods(const QString& root, const QString& mods, const QJsonObject& settings, QString* error) {
    if (mods.isEmpty()) return Fail(error, "Missing mods directory.");
    const auto modes = settings.value("kart_mods").toObject();
    auto selected = List(root);
    selected.removeIf([&](const Imported& k) {
        const auto mode = modes.value(k.slug).toInt();
        return mode != 1 && (mode != 2 || k.id() < 0);
    });
    // tires and gliders first: their files win over the same files a kart brings along
    std::stable_sort(selected.begin(), selected.end(), [](const Imported& a, const Imported& b) { return (a.kind != Body) > (b.kind != Body); });
    auto files = Layout(root, selected, modes);
    QSet<QString> seen;
    files.removeIf([&](const QPair<QString, QString>& f) {
        const QString to = f.second.toLower();
        if (seen.contains(to)) return true;
        seen.insert(to);
        return false;
    });
    return InstallGroup(QDir(mods), files, error);
}

/// The game's body id = index in its body list (4.0.1: Body<name> files in id order).
int KartMod::BodyId(const QString& body) {
    static const char* const kBodies[] = {"K_Std", "K_Skl", "K_Ufo", "K_Sbm", "K_Cat", "K_Fml", "K_Tri", "K_Wld", "K_Pch", "K_Ten", "K_Shp",
                                          "K_Snk", "K_Spo", "K_Gld", "B_Std", "B_Fro", "B_Mgp", "B_Big", "B_Amb", "B_Mix", "B_Kid", "B_Jet",
                                          "B_Ysi", "V_Atv", "V_Hnc", "V_Bea", "K_Gla", "K_Slv", "K_Rst", "K_Bfl", "K_Tnk", "K_Bds", "B_Zlb",
                                          "K_Btl", "K_Pwc", "B_Sct", "V_Drb", "K_Kpc", "V_Spl", "V_Tnd", "B_Bow"};
    if (!body.startsWith("Body")) return -1;
    const QString name = body.mid(4);
    for (int i = 0; i < int(std::size(kBodies)); ++i)
        if (name == QLatin1String(kBodies[i])) return i;
    return -1;
}

QString KartMod::PicturePath(const QString& root, const Imported& kart) {
    return QDir(root).filePath(kart.slug + "/icons/tc_KP_" + kart.key() + "^l.png");
}

namespace {
// The game's tire and glider lists (4.0.1 rodata: ETireID at 0x387080, the glider list at 0x38681c; "Invalid" = -1 first), and their
// English names in the game.
const char* const kTires[][2] = {{"Std", "Standard"}, {"Big", "Monster"}, {"Sml", "Roller"}, {"Rng", "Slim"}, {"Slk", "Slick"},
                                 {"Mtl", "Metal"}, {"Btn", "Button"}, {"Ofr", "Off-Road"}, {"Spg", "Sponge"}, {"Wod", "Wood"},
                                 {"Fun", "Cushion"}, {"Zst", "Blue Standard"}, {"Zbi", "Hot Monster"}, {"Zsm", "Azure Roller"},
                                 {"Zrn", "Crimson Slim"}, {"Zsl", "Cyber Slick"}, {"Zof", "Retro Off-Road"}, {"Gld", "Gold Tires"},
                                 {"Gla", "GLA Tires"}, {"Tri", "Triforce Tires"}, {"Anm", "Leaf Tires"}, {"Bow", "Ancient Tires"}};
const char* const kGliders[][2] = {{"Std", "Super Glider"}, {"Jgm", "Cloud Glider"}, {"Wlo", "Wario Wing"}, {"Zng", "Waddle Wing"},
                                   {"Umb", "Peach Parasol"}, {"Prc", "Parachute"}, {"Prf", "Parafoil"}, {"Flw", "Flower Glider"},
                                   {"Kpa", "Bowser Kite"}, {"Spl", "Plane Glider"}, {"Ptv", "MKTV Parafoil"}, {"Gld", "Gold Glider"},
                                   {"Hyr", "Hylian Kite"}, {"Pap", "Paper Glider"}, {"Bow", "Paraglider"}};
template <size_t N>
int IndexOf(const char* const (&list)[N][2], const QString& code) {
    for (size_t i = 0; i < N; ++i)
        if (code == QLatin1String(list[i][0])) return int(i);
    return -1;
}
} // namespace

int KartMod::TireId(const QString& code) { return IndexOf(kTires, code); }
int KartMod::GliderId(const QString& code) { return IndexOf(kGliders, code); }
QString KartMod::PartName(int kind, const QString& code) {
    if (kind == Tire && TireId(code) >= 0) return QString::fromLatin1(kTires[TireId(code)][1]);
    if (kind == Glider && GliderId(code) >= 0) return QString::fromLatin1(kGliders[GliderId(code)][1]);
    return code;
}
QString KartMod::Imported::key() const {
    return kind == Body ? body.mid(4) : (kind == Tire ? "T_" : "G_") + part;
}
int KartMod::Imported::id() const {
    return kind == Body ? BodyId(body) : kind == Tire ? TireId(part) : GliderId(part);
}

QString KartMod::Slots(const QString& root, const QString& mods, const QJsonObject& settings) {
    const auto modes = settings.value("kart_mods").toObject();
    QStringList out;
    int count[3] = {};
    static constexpr int kMax[3] = {63, 31, 31}; // the engine packs a racer's three picks into 16 bits
    for (const auto& k : List(root)) {
        if (modes.value(k.slug).toInt() != 2 || k.id() < 0 || count[k.kind] >= kMax[k.kind]) continue;
        const QDir slot(QDir(mods).filePath("More karts/romfs/KartSlot/" + k.slug + "/Kart"));
        QString main; // the part's main model: its fingerprint lets other Racing 8 DX copies find the same part in their own slots
        if (k.kind == Body) main = "Body/" + k.body + ".szs";
        else if (k.kind == Tire) {
            const QStringList tires = QDir(slot.filePath("Tire")).entryList({"*.szs"}, QDir::Files, QDir::Name);
            if (!tires.isEmpty()) main = "Tire/" + tires.first();
        } else main = "Wing/Wing_" + k.part + ".szs";
        QFile file(slot.filePath(main));
        if (main.isEmpty() || !file.open(QIODevice::ReadOnly)) continue;
        quint64 h = 0xcbf29ce484222325ull; // FNV-1a 64, as the engine's peer link
        while (!file.atEnd()) {
            const QByteArray chunk = file.read(1 << 20);
            for (const char c : chunk) h = (h ^ static_cast<quint8>(c)) * 0x100000001b3ull;
        }
        ++count[k.kind];
        out << k.slug + '=' + QString::number(k.id()) + ':' + QString::number(h, 16);
    }
    return out.join(',');
}

QString KartMod::SlotTexture(const QString& slug) { return "tc_KP_" + slug + "^l"; }

QString KartMod::HiddenParts(const QString& root, const QJsonObject& settings) {
    const auto modes = settings.value("kart_mods").toObject(), wheels = settings.value("kart_wheels").toObject(),
               glider = settings.value("kart_glider").toObject();
    QStringList out;
    for (const auto& k : List(root)) {
        const int mode = modes.value(k.slug).toInt();
        if (k.kind != Body || (mode != 1 && (mode != 2 || BodyId(k.body) < 0))) continue;
        QString what;
        if (wheels.value(k.slug).toString() == "hidden") what += 'w';
        if (glider.value(k.slug).toString() == "hidden") what += 'g';
        if (what.isEmpty()) continue;
        if (mode == 2) out << k.slug + '=' + what;
        else if (BodyId(k.body) >= 0) out << QString::number(BodyId(k.body)) + '=' + what; // the engine knows bodies by id
    }
    return out.join(',');
}

// The game's kart pictures (4.0.1): UI/cmn/menu.sarc -> mn_L_KartParts_00.szs (Yaz0 SARC) -> BNTX with one 200x128 RGBA8 texture
// tc_KP_<K_Spo>^l per body. Bodies that are painted per character (K_Std, K_Ten, B_Std, V_Atv, ...) are not in it: their pictures are
// loose files UI/cmn/menu/tc_KP_<K_Std>_<who>^l.bntx, one texture each.
bool KartMod::WriteIcons(const QList<KartIcon>& icons, const QString& mod_dir, const QString& menu_source, const QString& loose_dir,
                         QString* error) {
    const QString marker = mod_dir + "/.made-by-plugin", sig_file = mod_dir + "/.signature";
    if (QFileInfo::exists(mod_dir) && !QFileInfo::exists(marker)) return Fail(error, "A mod named \"" + QFileInfo(mod_dir).fileName() + "\" that the plugin did not make is in the way.");
    if (icons.isEmpty()) return !QFileInfo::exists(mod_dir) || QDir(mod_dir).removeRecursively() || Fail(error, "Cannot remove the kart pictures.");
    const QFileInfo src(menu_source);
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(QString("1|%1|%2|%3\n").arg(menu_source).arg(src.size()).arg(src.lastModified().toMSecsSinceEpoch()).toUtf8());
    for (const KartIcon& k : icons) {
        hash.addData(QString("%1|%2|%3|%4x%5\n").arg(k.slug, k.key).arg(k.mode).arg(k.picture.w).arg(k.picture.h).toUtf8());
        hash.addData(k.picture.px);
    }
    const QByteArray sig = hash.result().toHex();
    if (QFile f(sig_file); f.open(QIODevice::ReadOnly) && f.readAll() == sig) return true;

    QFile in(menu_source);
    if (!in.open(QIODevice::ReadOnly)) return Fail(error, "Cannot read " + menu_source);
    QByteArray raw = in.readAll();
    if (raw.startsWith("Yaz0")) raw = MenuMerge::Yaz0Decode(raw);
    MenuMerge::Archive menu, layout;
    const QString member = "mn_L_KartParts_00.szs";
    const int at = menu.read(raw) ? menu.find(member) : -1;
    if (at < 0 || !layout.read(MenuMerge::Yaz0Decode(menu.members[at].data))) return Fail(error, "No kart pictures in " + menu_source);
    int tex = -1;
    for (int i = 0; i < layout.members.size(); ++i)
        if (layout.members[i].data.startsWith("BNTX")) tex = i;
    if (tex < 0) return Fail(error, "No kart pictures in " + menu_source);
    QByteArray bntx = layout.members[tex].data;
    const QStringList names = Bntx::Names(bntx);
    QString like_any;
    for (const QString& n : names)
        if (n.startsWith("tc_KP_")) { like_any = n; break; }

    QTemporaryDir stage(QFileInfo(mod_dir).absolutePath() + "/.icons-XXXXXX");
    if (!stage.isValid() || !QFile(stage.path() + "/.made-by-plugin").open(QIODevice::WriteOnly)) return Fail(error, "Cannot stage the kart pictures.");
    const auto fit = [](const CtgpCeremony::Rgba& pic, const CtgpCeremony::Rgba& like) {
        if (pic.w == like.w && pic.h == like.h) return pic;
        CtgpCeremony::Rgba out{like.w, like.h, QByteArray(like.w * like.h * 4, '\0')}; // nearest: the pictures are made at the icons' size
        for (int y = 0; y < like.h; ++y)
            for (int x = 0; x < like.w; ++x) {
                const int sx = x * pic.w / like.w, sy = y * pic.h / like.h;
                std::memcpy(out.px.data() + (y * like.w + x) * 4, pic.px.constData() + (sy * pic.w + sx) * 4, 4);
            }
        return out;
    };
    bool archive_changed = false;
    for (const KartIcon& k : icons) {
        if (k.picture.isNull()) continue;
        const QString like = "tc_KP_" + k.key + "^l";
        QString e;
        if (k.mode == 1 && names.contains(like)) {
            if (!CtgpCeremony::EncodeTexture(bntx, fit(k.picture, CtgpCeremony::DecodeTexture(bntx, &e, like)), &e, like)) return Fail(error, e);
            archive_changed = true;
        } else if (k.mode == 1) {
            const QString prefix = "tc_KP_" + k.key + "_";
            for (const QString& file : QDir(loose_dir).entryList({prefix + "*^l.bntx"}, QDir::Files)) {
                QFile lf(QDir(loose_dir).filePath(file));
                if (!lf.open(QIODevice::ReadOnly)) return Fail(error, "Cannot read " + lf.fileName());
                QByteArray one = lf.readAll();
                if (!CtgpCeremony::EncodeTexture(one, fit(k.picture, CtgpCeremony::DecodeTexture(one, &e)), &e)) return Fail(error, e);
                const QString out = stage.path() + "/romfs/UI/cmn/menu/" + file;
                QDir().mkpath(QFileInfo(out).path());
                QFile of(out);
                if (!of.open(QIODevice::WriteOnly) || of.write(one) != one.size()) return Fail(error, "Cannot write " + out);
            }
        } else if (k.mode == 2) {
            const QString template_name = names.contains(like) ? like : like_any, name = SlotTexture(k.slug);
            if (template_name.isEmpty() || Bntx::Names(bntx).contains(name)) continue;
            QByteArray next = Bntx::AddCopies(bntx, template_name, {name}, 0, &e);
            if (next.isEmpty() || !CtgpCeremony::EncodeTexture(next, fit(k.picture, CtgpCeremony::DecodeTexture(bntx, &e, template_name)), &e, name))
                return Fail(error, e);
            bntx = next;
            archive_changed = true;
        }
    }
    if (archive_changed) {
        layout.members[tex].data = bntx;
        menu.members[at].data = MenuMerge::Yaz0Encode(layout.write());
        const QString out = stage.path() + "/romfs/UI/cmn/menu.sarc";
        QDir().mkpath(QFileInfo(out).path());
        const QByteArray bytes = menu.write();
        QFile of(out);
        if (!of.open(QIODevice::WriteOnly) || of.write(bytes) != bytes.size()) return Fail(error, "Cannot write " + out);
    }
    if (QFile f(stage.path() + "/.signature"); !f.open(QIODevice::WriteOnly) || f.write(sig) != sig.size()) return Fail(error, "Cannot stage the kart pictures.");
    const QString backup = stage.path() + "-old";
    const bool existing = QFileInfo::exists(mod_dir);
    if (existing && !QDir().rename(mod_dir, backup)) return Fail(error, "Cannot move the previous kart pictures.");
    if (!QDir().rename(stage.path(), mod_dir)) {
        if (existing) QDir().rename(backup, mod_dir);
        return Fail(error, "Cannot activate the kart pictures.");
    }
    stage.setAutoRemove(false);
    if (existing) QDir(backup).removeRecursively();
    return true;
}
