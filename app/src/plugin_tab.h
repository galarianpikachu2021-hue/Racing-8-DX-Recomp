// SPDX-License-Identifier: GPL-3.0-or-later
// A launcher tab described by a plugin's tabs/<name>.json. See docs/PLUGINS.md for the widgets.
#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QWidget>

class PluginTab : public QWidget {
    Q_OBJECT
public:
    /// `plugin_dir` = where the plugin was installed (for rows_from files and pictures), `config_dir` = where its settings go.
    PluginTab(const QString& plugin_id, const QString& plugin_dir, const QString& config_dir, const QJsonObject& tab, QWidget* parent = nullptr);
    /// For the "track_mods" widget (More than CTGP): where imported track mods are kept and which game course folders a zip may change.
    void setTrackModSource(const QString& tracks_dir, const QStringList& course_folders);
    QString title() const { return tab_title; }
    void setLocked(bool locked);
    /// The current settings (also saved at every change).
    QJsonObject values() const { return settings; }

signals:
    void changed();

private:
    void set(const QString& key, const QJsonValue& value);
    QWidget* build(const QJsonObject& w);
    QWidget* buildTable(const QJsonObject& w);
    QWidget* buildTrackMods();
    void fillTrackMods();
    QWidget* cellEditor(const QString& table_key, const QString& row_id, const QJsonObject& column);

    QString id, dir, config;
    QString tab_title;
    QJsonObject settings;
    QWidget* body = nullptr;
    class QTableWidget* track_table = nullptr;
    QString tracks_dir;
    QStringList course_folders;
};
