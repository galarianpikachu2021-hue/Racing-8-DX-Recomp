// SPDX-License-Identifier: GPL-3.0-or-later
#include "achievements_page.h"

#include <cmath>

#include <QDateTime>
#include <QFile>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "launcher_style.h"

namespace {

/// A five-pointed star: filled yellow when earned, an outline when not.
QIcon Star(bool earned, qreal dpr) {
    QPixmap pm(QSize(18, 18) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath star;
    for (int i = 0; i < 10; ++i) {
        const qreal a = -M_PI / 2 + i * M_PI / 5, r = i % 2 ? 3.6 : 8.2;
        const QPointF pt(9 + r * std::cos(a), 9.6 + r * std::sin(a));
        i ? star.lineTo(pt) : star.moveTo(pt);
    }
    star.closeSubpath();
    if (earned) {
        p.setPen(QPen(QColor(0xc8, 0x9b, 0x00), 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(LauncherStyle::Accent());
    } else {
        p.setPen(QPen(LauncherStyle::Ink(110), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
    }
    p.drawPath(star);
    return QIcon(pm);
}

} // namespace

AchievementsPage::AchievementsPage(QWidget* parent) : QWidget(parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setSpacing(8);
    summary_ = new QLabel;
    summary_->setWordWrap(true);
    summary_->setFont(LauncherStyle::Heading(18, 700));
    lay->addWidget(summary_);
    progress_ = new QProgressBar;
    progress_->setTextVisible(false);
    progress_->setFixedHeight(12);
    lay->addWidget(progress_);

    tree_ = new QTreeWidget;
    tree_->setHeaderLabels({tr("Achievement"), tr("What to do"), tr("Earned")});
    tree_->setRootIsDecorated(false);
    tree_->setIndentation(10);
    tree_->setUniformRowHeights(true);
    tree_->setSelectionMode(QAbstractItemView::NoSelection); // a list to read: hover shows the row, nothing gets picked
    tree_->setFocusPolicy(Qt::NoFocus);
    tree_->setIconSize(QSize(18, 18));
    QHeaderView* header = tree_->header();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    lay->addWidget(tree_, 1);

    auto* note = new QLabel(tr("Achievements are kept by this launcher, not in your game save. The save is only read. "
                               "50cc and 100cc share one record in the game's save, so they unlock together."));
    note->setWordWrap(true);
    note->setForegroundRole(QPalette::PlaceholderText);
    lay->addWidget(note);

    // light/dark: the stars and dimmed rows take the new colours
    connect(LauncherStyle::Changes(), &LauncherStyle::Notifier::changed, this, [this] {
        if (!last_save_.isEmpty()) refresh(last_save_, last_store_, false);
    });
}

QStringList AchievementsPage::refresh(const QString& save_path, const QString& store_path, bool record) {
    last_save_ = save_path;
    last_store_ = store_path;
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
    if (save.valid && record) {
        const QStringList fresh = store.update(Achievements::Evaluate(save), QDateTime::currentSecsSinceEpoch());
        for (const auto& d : Achievements::Definitions())
            if (fresh.contains(d.id)) fresh_titles << d.title;
    }

    const auto defs = Achievements::Definitions();
    const qreal dpr = devicePixelRatioF();
    const QIcon earned_star = Star(true, dpr), open_star = Star(false, dpr);
    const QColor dim = palette().color(QPalette::Disabled, QPalette::Text);
    QFont group_font = LauncherStyle::Heading(15, 650, false);
    struct Group {
        QTreeWidgetItem* item;
        int done = 0, total = 0;
    };
    QMap<QString, Group> groups;
    QList<QString> order;
    int done = 0;
    for (const auto& d : defs) {
        if (!groups.contains(d.group)) {
            auto* g = new QTreeWidgetItem(tree_, {d.group});
            g->setFlags(Qt::ItemIsEnabled);
            g->setFirstColumnSpanned(true);
            g->setFont(0, group_font);
            g->setExpanded(true);
            groups.insert(d.group, {g});
            order << d.group;
        }
        Group& g = groups[d.group];
        const bool has = store.has(d.id);
        done += has;
        g.done += has;
        ++g.total;
        auto* it = new QTreeWidgetItem(g.item, {d.title, d.text, has ? QLocale().toString(QDateTime::fromSecsSinceEpoch(store.when(d.id)).date(), QLocale::ShortFormat) : QString()});
        it->setIcon(0, has ? earned_star : open_star);
        it->setFlags(Qt::ItemIsEnabled);
        if (!has)
            for (int c = 0; c < 3; ++c) it->setForeground(c, dim);
    }
    for (const QString& name : std::as_const(order)) { // "Cups   12 / 12"
        const Group& g = groups[name];
        g.item->setText(0, QStringLiteral("%1   %2 / %3").arg(name).arg(g.done).arg(g.total));
    }
    progress_->setRange(0, int(defs.size()));
    progress_->setValue(done);
    summary_->setText(save.valid ? tr("%1 of %2 achievements earned.").arg(done).arg(defs.size())
                                 : save.error + QLatin1Char(' ') + tr("(%1 of %2 earned so far.)").arg(done).arg(defs.size()));
    return fresh_titles;
}
