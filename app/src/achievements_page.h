// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's Achievements tab.
#pragma once

#include <QWidget>

#include "achievements.h"

class QLabel;
class QTreeWidget;

class AchievementsPage : public QWidget {
    Q_OBJECT
public:
    explicit AchievementsPage(QWidget* parent = nullptr);
    /// Reads the save (read-only) and the launcher's own record; returns the titles of achievements earned since the last look.
    QStringList refresh(const QString& save_path, const QString& store_path);

private:
    QLabel* summary_ = nullptr;
    QTreeWidget* tree_ = nullptr;
};
