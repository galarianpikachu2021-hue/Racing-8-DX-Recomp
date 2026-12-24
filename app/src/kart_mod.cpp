// SPDX-License-Identifier: GPL-3.0-or-later
#include "kart_mod.h"
#include "bntx_edit.h"
#include "menu_merge.h"
#include "mod_addon.h"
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

#include <cstring>
#include <iterator>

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
    if (file.startsWith("tc_KP_") && file.endsWith(".png")) return "icons/" + file;
    return {};
}
const QRegularExpression slugPattern("^MK_[0-9]{2,6}$");
}

QList<Imported> List(const QString& root) {
    QList<Imported> list;
    if (root.isEmpty()) return list;
    const QDir dir(root);
    for (const QString& slug : dir.entryList({"MK_*"}, QDir::Dirs | QDir::NoSymLinks, QDir::Name)) {
        if (!slugPattern.match(slug).hasMatch()) continue;
        QDir d(dir.filePath(slug));
        QFile file(d.filePath("info.json"));
        if (!file.open(QIODevice::ReadOnly)) continue;
        const auto meta = QJsonDocument::fromJson(file.readAll()).object();
        Imported k;
        k.slug = slug;
        k.name = meta.value("name").toString();
        k.body = meta.value("body").toString();
        if (k.name.isEmpty() || !QRegularExpression("^Body[KBV]_[A-Za-z0-9_]+$").match(k.body).hasMatch()) continue;
        k.tires = QDir(d.filePath("romfs/Kart/Tire")).entryList({"*.szs"}, QDir::Files);
        k.parts = d.exists("romfs/Common/Mush/Parts.bin");
        k.effects = d.exists("romfs/Common/Effect/elink2.bin");
        list << k;
    }
    return list;
}

// One body package and any number of matching loose companion archives.
// Stage the entire set first so a bad CRC cannot leave a partial import.
bool Import(const QStringList& archives, const QString& root, QString* error) {
    if (root.isEmpty() || !QDir().mkpath(root)) return Fail(error, "Cannot create the kart library.");
    QTemporaryDir stage(QDir(root).filePath(".import-XXXXXX"));
    if (!stage.isValid()) return Fail(error, "Cannot stage the kart import.");
    QString body, name;
    QSet<QString> paths;
    quint64 bytes = 0;
    for (const auto& archive : archives) {
        ZipArchive zip;
        if (!zip.open(archive, error)) return false;
        bool any = false;
        for (const auto& entry : zip.entries()) {
            if (entry.is_directory()) continue;
            const auto path = ZipArchive::safeRelativePath(entry.name);
            const auto relative = Payload(path);
            if (relative.isEmpty()) continue;
            if (paths.contains(relative.toLower())) return Fail(error, "Duplicate kart file: " + relative);
            if (entry.size > (512ULL << 20) - bytes) return Fail(error, "Kart import exceeds 512 MiB.");
            bytes += entry.size;
            paths.insert(relative.toLower());
            if (relative.startsWith("romfs/Kart/Body/")) {
                if (!body.isEmpty()) return Fail(error, "Choose one kart body with its companion ZIPs.");
                body = QFileInfo(relative).completeBaseName();
                if (!QRegularExpression("^Body[KBV]_[A-Za-z0-9_]+$").match(body).hasMatch())
                    return Fail(error, "Unrecognized kart body: " + body);
                name = QFileInfo(archive).completeBaseName();
                const int prefix = path.indexOf("/romfs/", 0, Qt::CaseInsensitive);
                if (prefix > 0) {
                    const auto folder = path.left(prefix).section('/', -1);
                    if (!QRegularExpression("^[a-fA-F0-9]{16}$").match(folder).hasMatch()) name = folder;
                }
            }
            const QString dest = stage.filePath(relative);
            if (!zip.extract(entry, dest, error)) return false;
            if (relative.endsWith(".bin")) {
                QFile file(dest);
                if (!file.open(QIODevice::ReadOnly) || file.size() < 16 ||
                    file.read(4) != (relative.endsWith("Parts.bin") ? "STRP" : "XLNK"))
                    return Fail(error, "Invalid companion file: " + relative);
            }
            any = true;
        }
        if (!any) return Fail(error, QFileInfo(archive).fileName() + " has no supported kart files.");
    }
    if (body.isEmpty()) return Fail(error, "Select the main kart ZIP together with its wheel and exhaust ZIPs.");
    QSaveFile file(stage.filePath("info.json"));
    const auto json = QJsonDocument(QJsonObject{{"name", name}, {"body", body}}).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
        return Fail(error, "Cannot save kart metadata.");
    int i = 0;
    QString dest;
    do dest = QDir(root).filePath(QString("MK_%1").arg(i++, 2, 10, QLatin1Char('0')));
    while (QFileInfo::exists(dest));
    if (!QDir().rename(stage.path(), dest)) return Fail(error, "Cannot install the kart.");
    stage.setAutoRemove(false);
    return true;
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

bool ImportFolder(const QString& dir, const QString& root, const QString& name, QString* slug, QString* error) {
    if (root.isEmpty() || !QDir().mkpath(root)) return Fail(error, "Cannot create the kart library.");
    QTemporaryDir stage(QDir(root).filePath(".import-XXXXXX"));
    if (!stage.isValid()) return Fail(error, "Cannot stage the kart import.");
    QString body;
    QDirIterator files(dir, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const QString path = files.next(), relative = Payload(QDir(dir).relativeFilePath(path));
        if (relative.isEmpty()) continue;
        if (relative.startsWith("romfs/Kart/Body/")) {
            if (!body.isEmpty()) return Fail(error, "The mod has more than one kart body.");
            body = QFileInfo(relative).completeBaseName();
            if (!QRegularExpression("^Body[KBV]_[A-Za-z0-9_]+$").match(body).hasMatch()) return Fail(error, "Unrecognized kart body: " + body);
        }
        const QString dest = stage.filePath(relative);
        if (!QDir().mkpath(QFileInfo(dest).path()) || !QFile::copy(path, dest)) return Fail(error, "Cannot copy " + relative);
    }
    if (body.isEmpty()) return Fail(error, "The mod has no kart body (romfs/Kart/Body/...).");
    QSaveFile file(stage.filePath("info.json"));
    const auto json = QJsonDocument(QJsonObject{{"name", name}, {"body", body}}).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit()) return Fail(error, "Cannot save kart metadata.");
    int i = 0;
    QString dest;
    do dest = QDir(root).filePath(QString("MK_%1").arg(i++, 2, 10, QLatin1Char('0')));
    while (QFileInfo::exists(dest));
    if (!QDir().rename(stage.path(), dest)) return Fail(error, "Cannot install the kart.");
    stage.setAutoRemove(false);
    if (slug) *slug = QFileInfo(dest).fileName();
    return true;
}

} // namespace KartMod

namespace KartMod {
namespace {
/// Files of the chosen karts as they go into the "More karts" mod: source file -> path in the mod. A kart in "New kart" mode keeps its
/// Kart/ files under KartSlot/<slug>/ (the engine serves them only to the racer who picked it); Parts.bin / elink2.bin are game-wide.
QList<QPair<QString, QString>> Layout(const QString& root, const QList<KartMod::Imported>& selected, const QJsonObject& modes) {
    QList<QPair<QString, QString>> out;
    for (const auto& k : selected) {
        const QDir source(QDir(root).filePath(k.slug));
        QDirIterator files(source.filePath("romfs"), QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            const QString path = files.next(), relative = source.relativeFilePath(path);
            if (Payload(relative) != relative) continue;
            const bool slot = modes.value(k.slug).toInt() == 2 && relative.startsWith("romfs/Kart/");
            out.append({path, slot ? "romfs/KartSlot/" + k.slug + "/" + relative.mid(6) : relative});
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
        return mode != 1 && (mode != 2 || BodyId(k.body) < 0);
    });
    return InstallGroup(QDir(mods), Layout(root, selected, modes), error);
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
    return QDir(root).filePath(kart.slug + "/icons/tc_KP_" + kart.body.mid(4) + "^l.png");
}

QString KartMod::SlotTexture(const QString& slug) { return "tc_KP_" + slug + "^l"; }

QString KartMod::HiddenParts(const QString& root, const QJsonObject& settings) {
    const auto modes = settings.value("kart_mods").toObject(), wheels = settings.value("kart_wheels").toObject(),
               glider = settings.value("kart_glider").toObject();
    QStringList out;
    for (const auto& k : List(root)) {
        const int mode = modes.value(k.slug).toInt();
        if (mode != 1 && (mode != 2 || BodyId(k.body) < 0)) continue;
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
        hash.addData(QString("%1|%2|%3|%4x%5\n").arg(k.slug, k.body).arg(k.mode).arg(k.picture.w).arg(k.picture.h).toUtf8());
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
        const QString like = "tc_KP_" + k.body.mid(4) + "^l";
        QString e;
        if (k.mode == 1 && names.contains(like)) {
            if (!CtgpCeremony::EncodeTexture(bntx, fit(k.picture, CtgpCeremony::DecodeTexture(bntx, &e, like)), &e, like)) return Fail(error, e);
            archive_changed = true;
        } else if (k.mode == 1) {
            const QString prefix = "tc_KP_" + k.body.mid(4) + "_";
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
