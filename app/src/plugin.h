// SPDX-License-Identifier: GPL-3.0-or-later
// Plugins: zips that change the game's behaviour or the launcher itself. Since the game is a recompilation, a plugin is data, not
// code: a mod's romfs files, launcher tabs described in JSON, and settings for features the engine already has. docs/PLUGINS.md
// explains the format. Only a zip with a valid plugin.json is accepted; anything else is refused with the reason.
//
//   <root>/mods/<title id>/<plugin id>/plugin.json      the manifest (kept as it was in the zip)
//                                       romfs/...       game data, layered like any mod
//                                       tabs/*.json     launcher tabs
//                                       data/...        the plugin's own files
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace Plugin {

constexpr int kFormatVersion = 1;
constexpr const char* kFormatName = "kartrecomp-plugin";

struct Manifest {
    bool valid = false;
    QString error;
    QString id;          ///< a-z 0-9 - _ , 2..48 characters: also the folder name
    QString name;
    QString version;
    QString author;
    QString description;
    QStringList features; ///< engine features it relies on ("cups", "trophy", ...), see docs/PLUGINS.md
    QStringList updates;  ///< game updates it supports ("4.0.1", "3.0.4"); empty = all
    QString min_launcher;
};

/// Reads and checks a manifest (plugin.json).
Manifest ParseManifest(const QByteArray& json);
/// Features the engine and launcher offer to plugins; a manifest naming another one is refused.
QStringList KnownFeatures();

struct ZipReport {
    bool valid = false;
    QString error;
    Manifest manifest;
    int files = 0;
    quint64 bytes = 0;
    bool has_romfs = false;
    QStringList tabs; ///< tabs/*.json inside
};
/// Checks a zip without extracting it: it must be a real plugin zip (plugin.json at its root, allowed folders and file types only,
/// no code, no path tricks, sane sizes).
ZipReport InspectZip(const QString& zip_path);

QString PluginsDir(const QString& root); ///< <root>/mods/<title id>
/// Installs the zip as <root>/mods/<title id>/<id>/ (an older version of the same plugin is replaced; its settings are kept).
bool Install(const QString& zip_path, const QString& root, QString* error, const std::function<bool(int, int, const QString&)>& progress = {});
QList<Manifest> Installed(const QString& root);
/// True when version `a` ("0.3.0") is newer than `b` (numbers compared part by part).
bool NewerVersion(const QString& a, const QString& b);
/// The plugins this launcher carries (More than CTGP, in the resources under :/plugins/<id>/): an installed copy of an OLDER version is
/// brought up to date in place (its files only; the user's settings live in the config folder and are kept). Not installed = left alone.
/// Returns the ids updated.
QStringList UpdateBuiltIn(const QString& root);
bool Remove(const QString& root, const QString& id, QString* error);
QString FolderOf(const QString& root, const QString& id);
/// A mod folder that is a plugin, or that a plugin made (it holds the marker file written by MarkMade): shown on the Plugins tab, not as a mod.
bool IsPluginMade(const QString& mod_dir);
constexpr const char* kMadeMarker = ".made-by-plugin";
void MarkMade(const QString& mod_dir, const QString& id);

/// <config dir>/plugins/<id>.json: what the user chose on the plugin's tabs. The engine and other parts read it from there.
QString SettingsPath(const QString& config_dir, const QString& id);
QJsonObject LoadSettings(const QString& config_dir, const QString& id);
bool SaveSettings(const QString& config_dir, const QString& id, const QJsonObject& settings);

// ---- launcher tabs a plugin adds (tabs/<name>.json)
/// Checks a tab description: {"title": "...", "widgets": [ {type, key, ...}, ... ]}; types text, check, combo, color, image, table.
/// Returns the reason it is unusable, or empty.
QString ValidateTab(const QJsonObject& tab);

} // namespace Plugin
