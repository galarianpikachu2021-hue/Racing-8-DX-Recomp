// SPDX-License-Identifier: GPL-3.0-or-later
#include "achievements_page.h"

#include <QDateTime>
#include <QFile>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

AchievementsPage::AchievementsPage(QWidget* parent) : QWidget(parent) {
    auto* lay = new QVBoxLayout(this);
    summary_ = new QLabel;
    summary_->setWordWrap(true);
    lay->addWidget(summary_);
    tree_ = new QTreeWidget;
    tree_->setHeaderLabels({tr("Achievement"), tr("What to do"), tr("Earned")});
    tree_->setRootIsDecorated(true);
    tree_->setAlternatingRowColors(true);
    lay->addWidget(tree_, 1);
    auto* note = new QLabel(tr("Achievements are kept by this launcher, not in your game save. The save is only read. "
                               "50cc and 100cc share one record in the game's save, so they unlock together."));
    note->setWordWrap(true);
    lay->addWidget(note);
}

QStringList AchievementsPage::refresh(const QString& save_path, const QString& store_path) {
    tree_->clear();
    QFile f(save_path);
    Achievements::Save save;
    if (!f.open(QIODevice::ReadOnly)) {
        save.error = tr("No game save found yet. Play a Grand Prix first.");
    } else {
        save = Achievements::ReadSave(f.readAll());
    }
    Achievements::Store store(store_path);
    QStringList fresh_titles;
    if (save.valid) {
        const QStringList fresh = store.update(Achievements::Evaluate(save), QDateTime::currentSecsSinceEpoch());
        for (const auto& d : Achievements::Definitions())
            if (fresh.contains(d.id)) fresh_titles << d.title;
    }
    const auto defs = Achievements::Definitions();
    QMap<QString, QTreeWidgetItem*> groups;
    int done = 0;
    for (const auto& d : defs) {
        auto*& g = groups[d.group];
        if (!g) {
            g = new QTreeWidgetItem(tree_, {d.group});
            g->setExpanded(true);
        }
        const bool has = store.has(d.id);
        done += has;
        auto* it = new QTreeWidgetItem(g, {(has ? QStringLiteral("★ ") : QStringLiteral("☆ ")) + d.title, d.text,
                                           has ? QDateTime::fromSecsSinceEpoch(store.when(d.id)).toString(Qt::ISODate).replace('T', ' ') : QString()});
        if (!has)
            for (int c = 0; c < 3; ++c) it->setForeground(c, palette().color(QPalette::Disabled, QPalette::Text));
    }
    for (int c = 0; c < 3; ++c) tree_->resizeColumnToContents(c);
    summary_->setText(save.valid ? tr("%1 of %2 achievements earned.").arg(done).arg(defs.size()) : save.error + QLatin1Char(' ') + tr("(%1 of %2 earned so far.)").arg(done).arg(defs.size()));
    return fresh_titles;
}
