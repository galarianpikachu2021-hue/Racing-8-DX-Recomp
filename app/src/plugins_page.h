// SPDX-License-Identifier: GPL-3.0-or-later
// The Plugins tab: the installed plugins (docs/PLUGINS.md) in a list with on/off boxes, and the chosen one's picture (its icon.png, or a
// drawn filler), name, version, author, description and the tabs it adds. Adding, removing and switching are done by the main window
// (it owns the install worker and refreshes the plugin tabs and the mod merges afterwards).
#pragma once

#include <QImage>
#include <QList>
#include <QWidget>

#include "plugin.h"

class QLabel;
class QListWidget;
class QPushButton;

class PluginsPage : public QWidget {
    Q_OBJECT
public:
    PluginsPage();
    /// Reads the installed plugins again. `enabled` = their folders that are switched on; `locked` = the game runs or an import works.
    void refresh(const QString& root, const QStringList& enabled_dirs, bool locked);
    QString selectedId() const;

    /// The filler picture for plugins without an icon.png.
    static QImage FillerIcon(int size);

signals:
    void addRequested();
    void removeRequested(const QString& id);
    void enableRequested(const QString& id, bool enabled);

private:
    void showSelected();

    struct Entry {
        Plugin::Manifest manifest;
        QString folder;
        bool enabled = false;
        QStringList tabs; ///< titles of the tabs it adds
    };
    QList<Entry> entries;
    QString root;
    bool locked = false;
    QListWidget* list = nullptr;
    QLabel* picture = nullptr;
    QLabel* title = nullptr;
    QLabel* details = nullptr;
    QPushButton* add_button = nullptr;
    QPushButton* toggle_button = nullptr;
    QPushButton* remove_button = nullptr;
};
