// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugins_page.h"

#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {
constexpr int kPicture = 160;

QPixmap PictureOf(const QString& folder, int size) {
    QImage img(QDir(folder).filePath(QStringLiteral("icon.png")));
    if (img.isNull()) img = PluginsPage::FillerIcon(size);
    return QPixmap::fromImage(img.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
} // namespace

QImage PluginsPage::FillerIcon(int size) {
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const double s = size;
    // rounded tile with a soft blue gradient
    QLinearGradient bg(0, 0, s, s);
    bg.setColorAt(0, QColor(58, 120, 255));
    bg.setColorAt(1, QColor(28, 54, 140));
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(QRectF(s * 0.04, s * 0.04, s * 0.92, s * 0.92), s * 0.18, s * 0.18);
    // a jigsaw piece: square body with a knob on the top and the right, notches on the left and the bottom
    const double b = s * 0.24, e = s * 0.76, k = s * 0.09; // body edges and knob radius
    QPainterPath piece;
    piece.addRect(QRectF(b, b, e - b, e - b));
    QPainterPath knobs;
    knobs.addEllipse(QPointF(s / 2, b), k, k);
    knobs.addEllipse(QPointF(e, s / 2), k, k);
    QPainterPath notches;
    notches.addEllipse(QPointF(b, s / 2), k * 0.9, k * 0.9);
    notches.addEllipse(QPointF(s / 2, e), k * 0.9, k * 0.9);
    piece = piece.united(knobs).subtracted(notches);
    p.setBrush(QColor(255, 255, 255, 235));
    p.setPen(QPen(QColor(20, 30, 70, 160), s * 0.02));
    p.drawPath(piece.simplified());
    return img;
}

PluginsPage::PluginsPage() {
    auto* layout = new QVBoxLayout(this);
    auto* note = new QLabel(tr("Plugins change the game or this launcher: new cups, menus, settings tabs and more. A plugin is a zip with a "
                               "plugin.json (see docs/PLUGINS.md); ordinary mods go in on the Mods tab. A plugin's settings are on the tab "
                               "it adds, which shows while the plugin is on."));
    note->setWordWrap(true);
    list = new QListWidget;
    list->setIconSize(QSize(40, 40));
    list->setSpacing(2);
    picture = new QLabel;
    picture->setFixedSize(kPicture, kPicture);
    picture->setAlignment(Qt::AlignCenter);
    title = new QLabel;
    title->setWordWrap(true);
    title->setTextFormat(Qt::RichText);
    details = new QLabel;
    details->setWordWrap(true);
    details->setTextFormat(Qt::RichText);
    details->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    details->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* side = new QWidget;
    side->setMinimumWidth(300);
    auto* side_layout = new QVBoxLayout(side);
    side_layout->addWidget(picture, 0, Qt::AlignHCenter);
    side_layout->addWidget(title);
    side_layout->addWidget(details, 1);

    auto* middle = new QHBoxLayout;
    middle->addWidget(list, 3);
    middle->addWidget(side, 2);

    add_button = new QPushButton(tr("Add plugin…"));
    toggle_button = new QPushButton(tr("Disable"));
    remove_button = new QPushButton(tr("Remove"));
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(add_button);
    buttons->addStretch();
    buttons->addWidget(toggle_button);
    buttons->addWidget(remove_button);

    layout->addWidget(note);
    layout->addLayout(middle, 1);
    layout->addLayout(buttons);

    connect(list, &QListWidget::currentRowChanged, this, [this] { showSelected(); });
    connect(list, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        const int row = list->row(item);
        if (row < 0 || row >= entries.size()) return;
        const bool on = item->checkState() == Qt::Checked;
        if (on != entries[row].enabled) emit enableRequested(entries[row].manifest.id, on);
    });
    connect(add_button, &QPushButton::clicked, this, [this] { emit addRequested(); });
    connect(toggle_button, &QPushButton::clicked, this, [this] {
        const int row = list->currentRow();
        if (row >= 0 && row < entries.size()) emit enableRequested(entries[row].manifest.id, !entries[row].enabled);
    });
    connect(remove_button, &QPushButton::clicked, this, [this] {
        if (!selectedId().isEmpty()) emit removeRequested(selectedId());
    });
}

QString PluginsPage::selectedId() const {
    const int row = list->currentRow();
    return row >= 0 && row < entries.size() ? entries[row].manifest.id : QString();
}

void PluginsPage::refresh(const QString& root_dir, const QStringList& enabled_dirs, bool is_locked) {
    root = root_dir;
    locked = is_locked;
    const QString keep = selectedId();
    entries.clear();
    if (!root.isEmpty()) {
        for (const Plugin::Manifest& m : Plugin::Installed(root)) {
            Entry e;
            e.manifest = m;
            e.folder = Plugin::FolderOf(root, m.id);
            e.enabled = enabled_dirs.contains(e.folder);
            const QDir tabs(e.folder + QStringLiteral("/tabs"));
            for (const QString& f : tabs.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
                QFile file(tabs.filePath(f));
                if (file.open(QIODevice::ReadOnly)) {
                    const QString t = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("title")).toString();
                    if (!t.isEmpty()) e.tabs << t;
                }
            }
            entries << e;
        }
    }
    {
        const QSignalBlocker block(list);
        list->clear();
        int select = entries.isEmpty() ? -1 : 0;
        for (int i = 0; i < entries.size(); ++i) {
            const Entry& e = entries[i];
            auto* item = new QListWidgetItem(QIcon(PictureOf(e.folder, 40)),
                                             e.manifest.name + (e.manifest.version.isEmpty() ? QString() : QStringLiteral("  ") + e.manifest.version));
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            if (locked) item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
            item->setCheckState(e.enabled ? Qt::Checked : Qt::Unchecked);
            list->addItem(item);
            if (e.manifest.id == keep) select = i;
        }
        list->setCurrentRow(select);
    }
    add_button->setEnabled(!root.isEmpty() && !locked);
    showSelected();
}

void PluginsPage::showSelected() {
    const int row = list->currentRow();
    const bool have = row >= 0 && row < entries.size();
    toggle_button->setEnabled(have && !locked);
    remove_button->setEnabled(have && !locked);
    if (!have) {
        picture->setPixmap(QPixmap::fromImage(FillerIcon(kPicture)));
        title->setText(QStringLiteral("<b>%1</b>").arg(tr("No plugin installed")));
        details->setText(root.isEmpty() ? tr("Set up the game first (Setup tab).")
                                        : tr("Press <b>Add plugin…</b> and choose a plugin zip. Its settings tab appears next to the others."));
        toggle_button->setText(tr("Disable"));
        return;
    }
    const Entry& e = entries[row];
    const Plugin::Manifest& m = e.manifest;
    picture->setPixmap(PictureOf(e.folder, kPicture));
    title->setText(QStringLiteral("<span style='font-size:large'><b>%1</b></span>%2")
                       .arg(m.name.toHtmlEscaped(), m.version.isEmpty() ? QString() : QStringLiteral("&nbsp;&nbsp;") + m.version.toHtmlEscaped()));
    QString t;
    if (!m.author.isEmpty()) t += tr("by %1").arg(m.author.toHtmlEscaped()) + QStringLiteral("<br><br>");
    t += m.description.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>")) + QStringLiteral("<br><br>");
    t += e.enabled ? tr("<b>On.</b>") : tr("<b>Off:</b> the game plays without it and its tabs are hidden.");
    if (!e.tabs.isEmpty()) t += QStringLiteral("<br>") + tr("Settings: the %1 tab.", nullptr, int(e.tabs.size())).arg(e.tabs.join(QStringLiteral(", ")).toHtmlEscaped());
    if (!m.updates.isEmpty()) t += QStringLiteral("<br>") + tr("Game updates: %1").arg(m.updates.join(QStringLiteral(", ")));
    if (locked) t += QStringLiteral("<br><br>") + tr("<b>The game is running or something is being imported.</b> Plugins can be changed afterwards.");
    details->setText(t);
    toggle_button->setText(e.enabled ? tr("Disable") : tr("Enable"));
}
