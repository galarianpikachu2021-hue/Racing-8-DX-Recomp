// SPDX-License-Identifier: GPL-3.0-or-later
// A launcher tab described by a plugin's tabs/<name>.json. See docs/PLUGINS.md for the widgets.
#pragma once

#include <QJsonObject>
#include <QMap>
#include <QStringList>
#include <QWidget>

class PluginTab : public QWidget {
    Q_OBJECT
public:
    /// `plugin_dir` = where the plugin was installed (for rows_from files and pictures), `config_dir` = where its settings go.
    PluginTab(const QString& plugin_id, const QString& plugin_dir, const QString& config_dir, const QJsonObject& tab, QWidget* parent = nullptr);
    /// For the "track_mods" widget (More than CTGP): where imported track mods are kept and which game course folders a zip may change.
    /// `course_names`: folder -> name shown to the player ("Cnsw_31" -> "Vanilla Lake"), from MoreCups::CourseNames.
    void setTrackModSource(const QString& tracks_dir, const QStringList& course_folders, const QMap<QString, QString>& course_names = {});
    /// For the "char_mods" widget (More than CTGP): where imported character mods are kept.
    void setCharModSource(const QString& chars_dir);
    QString title() const { return tab_title; }
    /// A warning shown at the top of the tab (empty = none), e.g. that a mod the plugin needs is off.
    void setNotice(const QString& text);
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
    void storeTrack(const QString& slug, const QString& key, const QJsonValue& value);
    void updateAutoTexts();
    QWidget* buildCharMods();
    void fillCharMods();
    void storeChar(const QString& slug, const QString& key, const QJsonValue& value);
    QWidget* cellEditor(const QString& table_key, const QString& row_id, const QJsonObject& column);

    QString id, dir, config;
    QString tab_title;
    QJsonObject settings;
    QWidget* body = nullptr;
    class QLabel* notice = nullptr;
    class QTableWidget* track_table = nullptr;
    class QLabel* track_empty = nullptr;
    QMap<QString, QString> course_names;
    QString tracks_dir;
    QStringList course_folders;
    class QTableWidget* char_table = nullptr;
    class QLabel* char_empty = nullptr;
    QString chars_dir;
};
