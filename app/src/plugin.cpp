// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.h"

#include <QDirIterator>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include "mod_addon.h"
#include "zip_archive.h"

namespace Plugin {
namespace {

QString T(const char* text) { return QCoreApplication::translate("Messages", text); }

// What a plugin may bring: no code of any kind (the recompiled game and the engine take none), and nothing outside these folders.
const QStringList kTopFolders{QStringLiteral("romfs"), QStringLiteral("tabs"), QStringLiteral("data")};
const QStringList kTopFiles{QStringLiteral("plugin.json"), QStringLiteral("readme.md"), QStringLiteral("readme.txt"), QStringLiteral("license"),
                            QStringLiteral("license.txt"), QStringLiteral("license.md"), QStringLiteral("icon.png")};
const QStringList kForbiddenSuffixes{QStringLiteral("exe"), QStringLiteral("dll"), QStringLiteral("so"), QStringLiteral("dylib"), QStringLiteral("nro"),
                                     QStringLiteral("nso"), QStringLiteral("sh"), QStringLiteral("bat"), QStringLiteral("cmd"), QStringLiteral("ps1"),
                                     QStringLiteral("appimage"), QStringLiteral("jar"), QStringLiteral("msi"), QStringLiteral("com"), QStringLiteral("scr"),
                                     QStringLiteral("pchtxt"), QStringLiteral("elf")};
constexpr quint64 kMaxTotal = 8ull << 30;     // 8 GB of unpacked files
constexpr quint64 kMaxJson = 1ull << 20;      // a manifest or tab description is small
constexpr int kMaxFiles = 60000;

bool IdOk(const QString& id) {
    static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9_-]{1,47}$"));
    return re.match(id).hasMatch();
}

} // namespace

QStringList KnownFeatures() {
    return {QStringLiteral("cups"), QStringLiteral("trophy"), QStringLiteral("emblem"), QStringLiteral("characters"), QStringLiteral("launcher-tabs")};
}

Manifest ParseManifest(const QByteArray& json) {
    Manifest m;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        m.error = T("plugin.json is not valid JSON.");
        return m;
    }
    const QJsonObject o = doc.object();
    if (o.value(QLatin1String("format")).toString() != QLatin1String(kFormatName)) {
        m.error = T("plugin.json does not say \"format\": \"kartrecomp-plugin\": this is not a plugin zip.");
        return m;
    }
    const int version = o.value(QLatin1String("format_version")).toInt(0);
    if (version < 1 || version > kFormatVersion) {
        m.error = T("This plugin needs a newer launcher (plugin format %1).").arg(version);
        return m;
    }
    m.id = o.value(QLatin1String("id")).toString();
    if (!IdOk(m.id)) {
        m.error = T("The plugin id must be 2 to 48 lowercase letters, digits, - or _.");
        return m;
    }
    m.name = o.value(QLatin1String("name")).toString().trimmed();
    if (m.name.isEmpty() || m.name.size() > 80) {
        m.error = T("The plugin needs a name (up to 80 characters).");
        return m;
    }
    m.version = o.value(QLatin1String("version")).toString().trimmed();
    if (m.version.isEmpty() || m.version.size() > 32) {
        m.error = T("The plugin needs a version.");
        return m;
    }
    m.author = o.value(QLatin1String("author")).toString().left(120);
    m.description = o.value(QLatin1String("description")).toString().left(2000);
    m.min_launcher = o.value(QLatin1String("min_launcher")).toString();
    for (const QJsonValue& v : o.value(QLatin1String("features")).toArray()) {
        const QString f = v.toString();
        if (!KnownFeatures().contains(f)) {
            m.error = T("The plugin asks for an unknown feature: %1.").arg(f);
            return m;
        }
        m.features << f;
    }
    for (const QJsonValue& v : o.value(QLatin1String("game_updates")).toArray()) m.updates << v.toString();
    m.valid = true;
    return m;
}

ZipReport InspectZip(const QString& zip_path) {
    ZipReport r;
    ZipArchive zip;
    QString zerr;
    if (!zip.open(zip_path, &zerr)) {
        r.error = T("This is not a zip file I can read: %1").arg(zerr);
        return r;
    }
    const ZipEntry* manifest_entry = nullptr;
    QSet<QString> seen;
    for (const ZipEntry& e : zip.entries()) {
        if (e.is_directory()) continue;
        const QString rel = ZipArchive::safeRelativePath(e.name);
        if (rel.isEmpty()) {
            r.error = T("The zip holds an unsafe path (%1).").arg(e.name);
            return r;
        }
        const QStringList parts = rel.split(QLatin1Char('/'));
        const QString top = parts.first().toLower();
        if (parts.size() == 1) {
            if (!kTopFiles.contains(top)) {
                r.error = T("A plugin zip may only have plugin.json, a readme, a licence and icon.png at its top level, not %1.").arg(rel);
                return r;
            }
            if (top == QLatin1String("plugin.json")) manifest_entry = &e;
        } else if (!kTopFolders.contains(top)) {
            r.error = T("A plugin zip may only use the folders romfs, tabs and data, not %1.").arg(parts.first());
            return r;
        }
        const QString suffix = QFileInfo(rel).suffix().toLower();
        if (kForbiddenSuffixes.contains(suffix)) {
            r.error = T("Plugins cannot carry code (%1).").arg(rel);
            return r;
        }
        if (seen.contains(rel.toLower())) {
            r.error = T("The zip lists %1 twice.").arg(rel);
            return r;
        }
        seen.insert(rel.toLower());
        if (top == QLatin1String("tabs") && parts.size() == 2 && suffix == QLatin1String("json")) r.tabs << parts.at(1);
        if (top == QLatin1String("romfs")) r.has_romfs = true;
        if ((top == QLatin1String("tabs") || top == QLatin1String("plugin.json")) && e.size > kMaxJson) {
            r.error = T("%1 is too large for a description file.").arg(rel);
            return r;
        }
        ++r.files;
        r.bytes += e.size;
        if (r.files > kMaxFiles || r.bytes > kMaxTotal) {
            r.error = T("The zip is larger than a plugin may be.");
            return r;
        }
    }
    if (!manifest_entry) {
        r.error = T("No plugin.json at the top of the zip: this is not a plugin zip (a mod zip goes in the Mods list instead).");
        return r;
    }
    // Read the manifest through a temporary file (the reader extracts to a path).
    const QString tmp = QDir::temp().filePath(QStringLiteral("kartrecomp-plugin-%1.json").arg(QCoreApplication::applicationPid()));
    if (!zip.extract(*manifest_entry, tmp, &zerr)) {
        r.error = zerr;
        return r;
    }
    QFile f(tmp);
    f.open(QIODevice::ReadOnly);
    const QByteArray json = f.readAll();
    f.close();
    QFile::remove(tmp);
    r.manifest = ParseManifest(json);
    if (!r.manifest.valid) {
        r.error = r.manifest.error;
        return r;
    }
    if (!r.has_romfs && r.tabs.isEmpty() && r.manifest.features.isEmpty()) {
        r.error = T("The plugin does nothing: it has no romfs files, no tabs and no features.");
        return r;
    }
    r.valid = true;
    return r;
}

QString PluginsDir(const QString& root) { return QDir(root).filePath(QStringLiteral("mods/%1").arg(QLatin1String(ModAddon::kMk8dTitleId))); }
QString FolderOf(const QString& root, const QString& id) { return QDir(PluginsDir(root)).filePath(id); }

bool Install(const QString& zip_path, const QString& root, QString* error, const std::function<bool(int, int, const QString&)>& progress) {
    const ZipReport report = InspectZip(zip_path);
    if (!report.valid) {
        if (error) *error = report.error;
        return false;
    }
    ZipArchive zip;
    if (!zip.open(zip_path, error)) return false;
    const QString target = FolderOf(root, report.manifest.id);
    // Built next to the final folder and moved over it at the end: a failed or cancelled install leaves the old version alone.
    const QString staging = target + QStringLiteral(".installing");
    QDir(staging).removeRecursively();
    QDir().mkpath(staging);
    int done = 0;
    const int total = report.files;
    for (const ZipEntry& e : zip.entries()) {
        if (e.is_directory()) continue;
        const QString rel = ZipArchive::safeRelativePath(e.name);
        if (progress && !progress(done, total, rel)) {
            QDir(staging).removeRecursively();
            if (error) *error = QStringLiteral("Cancelled");
            return false;
        }
        if (!zip.extract(e, QDir(staging).filePath(rel), error)) {
            QDir(staging).removeRecursively();
            return false;
        }
        ++done;
    }
    QDir(target).removeRecursively();
    if (!QDir().rename(staging, target)) {
        QDir(staging).removeRecursively();
        if (error) *error = T("Could not put the plugin in place (%1).").arg(target);
        return false;
    }
    return true;
}

QList<Manifest> Installed(const QString& root) {
    QList<Manifest> out;
    const QDir dir(PluginsDir(root));
    for (const QString& name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QFile f(dir.filePath(name + QStringLiteral("/plugin.json")));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const Manifest m = ParseManifest(f.readAll());
        if (m.valid && m.id == name) out << m;
    }
    return out;
}

bool NewerVersion(const QString& a, const QString& b) {
    const QStringList x = a.split(QLatin1Char('.')), y = b.split(QLatin1Char('.'));
    for (int i = 0; i < std::max(x.size(), y.size()); ++i) {
        const int p = i < x.size() ? x[i].toInt() : 0, q = i < y.size() ? y[i].toInt() : 0;
        if (p != q) return p > q;
    }
    return false;
}

QStringList UpdateBuiltIn(const QString& root) {
    QStringList updated;
    const QDir res(QStringLiteral(":/plugins"));
    for (const QString& id : res.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile bundled(res.filePath(id + QStringLiteral("/plugin.json")));
        if (!bundled.open(QIODevice::ReadOnly)) continue;
        const Manifest ours = ParseManifest(bundled.readAll());
        const QString folder = FolderOf(root, id);
        QFile have(folder + QStringLiteral("/plugin.json"));
        if (!ours.valid || !have.open(QIODevice::ReadOnly)) continue;
        const Manifest theirs = ParseManifest(have.readAll());
        have.close();
        if (theirs.valid && !NewerVersion(ours.version, theirs.version)) continue;
        // every file of ours, written over the installed copy (old files the new version dropped are removed: the tabs folder is ours)
        QDir(folder + QStringLiteral("/tabs")).removeRecursively();
        QDirIterator it(res.filePath(id), QDir::Files, QDirIterator::Subdirectories);
        bool ok = true;
        while (it.hasNext()) {
            const QString src = it.next();
            const QString rel = QDir(res.filePath(id)).relativeFilePath(src);
            const QString dst = folder + QLatin1Char('/') + rel;
            QDir().mkpath(QFileInfo(dst).absolutePath());
            QFile::remove(dst);
            ok = QFile::copy(src, dst) && ok;
            QFile(dst).setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
        }
        if (ok) updated << id;
    }
    return updated;
}

bool Remove(const QString& root, const QString& id, QString* error) {
    if (!IdOk(id)) return false;
    const QString folder = FolderOf(root, id);
    if (!QFileInfo::exists(folder + QStringLiteral("/plugin.json"))) {
        if (error) *error = T("That plugin is not installed.");
        return false;
    }
    if (!QDir(folder).removeRecursively()) {
        if (error) *error = T("Could not remove %1.").arg(folder);
        return false;
    }
    return true;
}

QString SettingsPath(const QString& config_dir, const QString& id) { return QDir(config_dir).filePath(QStringLiteral("plugins/%1.json").arg(id)); }

QJsonObject LoadSettings(const QString& config_dir, const QString& id) {
    QFile f(SettingsPath(config_dir, id));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool SaveSettings(const QString& config_dir, const QString& id, const QJsonObject& settings) {
    const QString path = SettingsPath(config_dir, id);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path + QStringLiteral(".tmp"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(settings).toJson(QJsonDocument::Indented));
    f.close();
    QFile::remove(path);
    return f.rename(path);
}

QString ValidateTab(const QJsonObject& tab) {
    static const QStringList types{QStringLiteral("text"), QStringLiteral("check"), QStringLiteral("combo"), QStringLiteral("color"), QStringLiteral("track_mods"), QStringLiteral("kart_mods"), QStringLiteral("char_mods"),
                                   QStringLiteral("image"), QStringLiteral("table")};
    if (tab.value(QLatin1String("title")).toString().trimmed().isEmpty()) return T("A tab needs a title.");
    // either "widgets" or "pages" (sub-tabs, each with a title and widgets); keys are unique across the whole tab
    QJsonArray widgets = tab.value(QLatin1String("widgets")).toArray();
    const QJsonArray pages = tab.value(QLatin1String("pages")).toArray();
    if (!pages.isEmpty() && !widgets.isEmpty()) return T("A tab has either widgets or pages, not both.");
    for (const QJsonValue& p : pages) {
        if (p.toObject().value(QLatin1String("title")).toString().trimmed().isEmpty()) return T("A page needs a title.");
        const QJsonArray pw = p.toObject().value(QLatin1String("widgets")).toArray();
        if (pw.isEmpty()) return T("A page needs widgets.");
        for (const QJsonValue& w : pw) widgets.append(w);
    }
    if (widgets.isEmpty()) return T("A tab needs widgets.");
    QSet<QString> keys;
    for (const QJsonValue& v : widgets) {
        const QJsonObject w = v.toObject();
        const QString type = w.value(QLatin1String("type")).toString();
        if (!types.contains(type)) return T("Unknown widget type: %1.").arg(type);
        const QString key = w.value(QLatin1String("key")).toString();
        if (type != QLatin1String("text") && (key.isEmpty() || keys.contains(key))) return T("A widget needs its own key (%1).").arg(key);
        keys.insert(key);
        if (type == QLatin1String("combo") && w.value(QLatin1String("items")).toArray().isEmpty()) return T("A combo box needs items.");
        if (type == QLatin1String("table")) {
            if (w.value(QLatin1String("columns")).toArray().isEmpty()) return T("A table needs columns.");
            if (w.value(QLatin1String("rows")).toArray().isEmpty() && w.value(QLatin1String("rows_from")).toString().isEmpty())
                return T("A table needs rows.");
        }
    }
    return {};
}

bool IsPluginMade(const QString& mod_dir) {
    const QDir d(mod_dir);
    return QFileInfo::exists(d.filePath(QStringLiteral("plugin.json"))) || QFileInfo::exists(d.filePath(QLatin1String(kMadeMarker)));
}

void MarkMade(const QString& mod_dir, const QString& id) {
    if (!QFileInfo(mod_dir).isDir()) return;
    QFile f(QDir(mod_dir).filePath(QLatin1String(kMadeMarker)));
    if (f.exists()) return;
    if (f.open(QIODevice::WriteOnly)) f.write(id.toUtf8() + '\n');
}

} // namespace Plugin
