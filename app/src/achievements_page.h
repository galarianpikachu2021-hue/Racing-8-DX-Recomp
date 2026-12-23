// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's Achievements tab.
#pragma once

#include <QWidget>

#include "achievements.h"

class QLabel;
class QProgressBar;
class QTreeWidget;

class AchievementsPage : public QWidget {
    Q_OBJECT
public:
    explicit AchievementsPage(QWidget* parent = nullptr);
    /// Reads the save (read-only) and the launcher's own record; returns the titles of achievements earned since the last look.
    /// `record` false only redraws (a light/dark switch): nothing new is stored, so the next real refresh still announces it.
    QStringList refresh(const QString& save_path, const QString& store_path, bool record = true);

private:
    QLabel* summary_ = nullptr;
    QProgressBar* progress_ = nullptr;
    QTreeWidget* tree_ = nullptr;
    QString last_save_, last_store_; ///< what the last refresh read (redrawn on a light/dark switch)
};
