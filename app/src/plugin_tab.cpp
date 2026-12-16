// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin_tab.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

#include <QIcon>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QProgressDialog>
#include <QApplication>

#include "more_cups.h"
#include "plugin.h"
#include "track_mod.h"

namespace {

QJsonArray RowsOf(const QJsonObject& w, const QString& plugin_dir) {
    QJsonArray rows = w.value(QLatin1String("rows")).toArray();
    const QString from = w.value(QLatin1String("rows_from")).toString();
    if (rows.isEmpty() && !from.isEmpty()) {
        const QString rel = QDir::cleanPath(from);
        if (!rel.startsWith(QLatin1String("..")) && !QDir::isAbsolutePath(rel)) {
            QFile f(QDir(plugin_dir).filePath(rel));
            if (f.open(QIODevice::ReadOnly)) rows = QJsonDocument::fromJson(f.readAll()).array();
        }
    }
    return rows;
}

QString ColorText(const QColor& c) { return c.name(QColor::HexRgb); }

void StyleColorButton(QPushButton* b, const QString& color) {
    b->setText(color);
    b->setStyleSheet(QStringLiteral("QPushButton { background:%1; color:%2; }").arg(color, QColor(color).lightness() > 128 ? QStringLiteral("black") : QStringLiteral("white")));
}

} // namespace

PluginTab::PluginTab(const QString& plugin_id, const QString& plugin_dir, const QString& config_dir, const QJsonObject& tab, QWidget* parent)
    : QWidget(parent), id(plugin_id), dir(plugin_dir), config(config_dir), tab_title(tab.value(QLatin1String("title")).toString()) {
    settings = Plugin::LoadSettings(config, id);
    auto* layout = new QVBoxLayout(this);
    body = new QWidget;
    auto* form = new QFormLayout(body);
    for (const QJsonValue& v : tab.value(QLatin1String("widgets")).toArray()) {
        const QJsonObject w = v.toObject();
        const QString type = w.value(QLatin1String("type")).toString();
        QWidget* ed = build(w);
        if (!ed) continue;
        if (type == QLatin1String("text") || type == QLatin1String("check") || type == QLatin1String("table") || type == QLatin1String("track_mods")) form->addRow(ed);
        else form->addRow(w.value(QLatin1String("label")).toString(), ed);
    }
    layout->addWidget(body);
    layout->addStretch();
}

void PluginTab::setLocked(bool locked) { body->setEnabled(!locked); }

void PluginTab::set(const QString& key, const QJsonValue& value) {
    settings.insert(key, value);
    Plugin::SaveSettings(config, id, settings);
    emit changed();
}

QWidget* PluginTab::build(const QJsonObject& w) {
    const QString type = w.value(QLatin1String("type")).toString();
    const QString key = w.value(QLatin1String("key")).toString();
    if (type == QLatin1String("text")) {
        auto* l = new QLabel(w.value(QLatin1String("text")).toString());
        l->setWordWrap(true);
        return l;
    }
    if (type == QLatin1String("check")) {
        auto* c = new QCheckBox(w.value(QLatin1String("text")).toString());
        c->setChecked(settings.contains(key) ? settings.value(key).toBool() : w.value(QLatin1String("default")).toBool());
        connect(c, &QCheckBox::toggled, this, [this, key](bool on) { set(key, on); });
        return c;
    }
    if (type == QLatin1String("combo")) {
        auto* c = new QComboBox;
        QStringList items;
        for (const QJsonValue& i : w.value(QLatin1String("items")).toArray()) items << i.toString();
        c->addItems(items);
        const QString cur = settings.contains(key) ? settings.value(key).toString() : w.value(QLatin1String("default")).toString();
        if (const int i = items.indexOf(cur); i >= 0) c->setCurrentIndex(i);
        connect(c, &QComboBox::currentTextChanged, this, [this, key](const QString& t) { set(key, t); });
        return c;
    }
    if (type == QLatin1String("color")) {
        auto* b = new QPushButton;
        const QString cur = settings.contains(key) ? settings.value(key).toString() : w.value(QLatin1String("default")).toString(QStringLiteral("#ffcc00"));
        StyleColorButton(b, cur);
        connect(b, &QPushButton::clicked, this, [this, key, b] {
            const QColor c = QColorDialog::getColor(QColor(b->text()), this);
            if (!c.isValid()) return;
            StyleColorButton(b, ColorText(c));
            set(key, ColorText(c));
        });
        return b;
    }
    if (type == QLatin1String("image")) {
        auto* box = new QWidget;
        auto* l = new QHBoxLayout(box);
        l->setContentsMargins(0, 0, 0, 0);
        auto* preview = new QLabel;
        preview->setFixedSize(64, 64);
        preview->setScaledContents(true);
        auto* pick = new QPushButton(tr("Choose image…"));
        auto* clear = new QPushButton(tr("Clear"));
        const QString stored = QDir(QFileInfo(Plugin::SettingsPath(config, id)).absolutePath()).filePath(QStringLiteral("%1/%2.png").arg(id, key));
        const auto show = [=] {
            QImage img(stored);
            preview->setPixmap(img.isNull() ? QPixmap() : QPixmap::fromImage(img));
            clear->setEnabled(!img.isNull());
        };
        show();
        connect(pick, &QPushButton::clicked, this, [=] {
            const QString file = QFileDialog::getOpenFileName(this, tr("Choose an image"), {}, tr("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
            if (file.isEmpty()) return;
            QImage img(file);
            if (img.isNull()) return;
            const QJsonArray size = w.value(QLatin1String("size")).toArray();
            if (size.size() == 2) img = img.scaled(size.at(0).toInt(), size.at(1).toInt(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QDir().mkpath(QFileInfo(stored).absolutePath());
            img.save(stored, "PNG"); // the plugin and the engine read the picture from here, whatever format it came in
            const_cast<PluginTab*>(this)->set(key, stored);
            show();
        });
        connect(clear, &QPushButton::clicked, this, [=] {
            QFile::remove(stored);
            const_cast<PluginTab*>(this)->set(key, QString());
            show();
        });
        l->addWidget(preview);
        l->addWidget(pick);
        l->addWidget(clear);
        l->addStretch();
        return box;
    }
    if (type == QLatin1String("table")) return buildTable(w);
    if (type == QLatin1String("track_mods")) return buildTrackMods();
    return nullptr;
}

QWidget* PluginTab::cellEditor(const QString& table_key, const QString& row_id, const QJsonObject& column) {
    const QString type = column.value(QLatin1String("type")).toString();
    const QString ckey = column.value(QLatin1String("key")).toString();
    const auto current = [this, table_key, row_id, ckey] { return settings.value(table_key).toObject().value(row_id).toObject().value(ckey); };
    const auto store = [this, table_key, row_id, ckey](const QJsonValue& v) {
        QJsonObject table = settings.value(table_key).toObject();
        QJsonObject row = table.value(row_id).toObject();
        row.insert(ckey, v);
        table.insert(row_id, row);
        set(table_key, table);
    };
    if (type == QLatin1String("check")) {
        auto* c = new QCheckBox;
        c->setChecked(current().isUndefined() ? column.value(QLatin1String("default")).toBool() : current().toBool());
        connect(c, &QCheckBox::toggled, this, [store](bool on) { store(on); });
        return c;
    }
    if (type == QLatin1String("combo")) {
        auto* c = new QComboBox;
        QStringList items;
        for (const QJsonValue& i : column.value(QLatin1String("items")).toArray()) items << i.toString();
        c->addItems(items);
        const QString cur = current().isUndefined() ? column.value(QLatin1String("default")).toString() : current().toString();
        if (const int i = items.indexOf(cur); i >= 0) c->setCurrentIndex(i);
        connect(c, &QComboBox::currentTextChanged, this, [store](const QString& t) { store(t); });
        return c;
    }
    if (type == QLatin1String("color")) {
        auto* b = new QPushButton;
        StyleColorButton(b, current().isUndefined() ? column.value(QLatin1String("default")).toString(QStringLiteral("#ffcc00")) : current().toString());
        connect(b, &QPushButton::clicked, this, [this, b, store] {
            const QColor c = QColorDialog::getColor(QColor(b->text()), this);
            if (!c.isValid()) return;
            StyleColorButton(b, ColorText(c));
            store(ColorText(c));
        });
        return b;
    }
    if (type == QLatin1String("image")) { // a picture per row: <config>/plugins/<id>/<table>_<row>_<column>.png
        auto* b = new QPushButton;
        b->setIconSize(QSize(32, 32));
        const QString stored = QDir(QFileInfo(Plugin::SettingsPath(config, id)).absolutePath()).filePath(QStringLiteral("%1/%2_%3_%4.png").arg(id, table_key, row_id, ckey));
        const auto show = [b, stored] {
            const QImage img(stored);
            b->setIcon(img.isNull() ? QIcon() : QIcon(QPixmap::fromImage(img)));
            b->setText(img.isNull() ? tr("Default") : QString());
        };
        show();
        connect(b, &QPushButton::clicked, this, [this, b, stored, store, show] {
            QMenu menu;
            QAction* pick = menu.addAction(tr("Choose picture…"));
            QAction* clear = menu.addAction(tr("Use the default"));
            clear->setEnabled(QFileInfo::exists(stored));
            QAction* chosen = menu.exec(b->mapToGlobal(QPoint(0, b->height())));
            if (chosen == pick) {
                const QString file = QFileDialog::getOpenFileName(this, tr("Choose a picture"), {}, tr("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
                const QImage img(file);
                if (file.isEmpty() || img.isNull()) return;
                QDir().mkpath(QFileInfo(stored).absolutePath());
                img.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(stored, "PNG");
                store(stored);
            } else if (chosen == clear) {
                QFile::remove(stored);
                store(QString());
            }
            show();
        });
        return b;
    }
    auto* e = new QLineEdit(current().toString());
    connect(e, &QLineEdit::editingFinished, this, [e, store] { store(e->text()); });
    return e;
}

QWidget* PluginTab::buildTable(const QJsonObject& w) {
    const QString key = w.value(QLatin1String("key")).toString();
    const QJsonArray columns = w.value(QLatin1String("columns")).toArray();
    const QJsonArray rows = RowsOf(w, dir);
    auto* table = new QTableWidget(static_cast<int>(rows.size()), static_cast<int>(columns.size()) + 1);
    QStringList headers{w.value(QLatin1String("row_title")).toString()};
    for (const QJsonValue& c : columns) headers << c.toObject().value(QLatin1String("title")).toString();
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setStretchLastSection(true);
    for (int r = 0; r < rows.size(); ++r) {
        const QJsonObject row = rows.at(r).toObject();
        const QString row_id = row.value(QLatin1String("id")).toString();
        auto* label = new QTableWidgetItem(row.value(QLatin1String("label")).toString());
        label->setFlags(label->flags() & ~Qt::ItemIsEditable);
        table->setItem(r, 0, label);
        for (int c = 0; c < columns.size(); ++c) table->setCellWidget(r, c + 1, cellEditor(key, row_id, columns.at(c).toObject()));
    }
    table->resizeColumnsToContents();
    table->setMinimumHeight(260);
    return table;
}

void PluginTab::setTrackModSource(const QString& dir_, const QStringList& folders, const QMap<QString, QString>& names) {
    tracks_dir = dir_;
    course_folders = folders;
    course_names = names;
    fillTrackMods();
}

// The track mods, like the Mods tab: a list with on/off boxes, and the chosen track's settings beside it.
QWidget* PluginTab::buildTrackMods() {
    auto* box = new QGroupBox(tr("Custom tracks"));
    auto* l = new QVBoxLayout(box);
    auto* note = new QLabel(tr("Track mods you add here are only listed here. Each one is added as an extra track by default (the original course stays); "
                               "every four extra tracks make one of your Grand Prix cups below. The game's and CTGP's own tracks are never changed."));
    note->setWordWrap(true);
    l->addWidget(note);
    track_list = new QListWidget;
    track_list->setMinimumHeight(220);
    track_list->setSpacing(2);
    track_panel = new QWidget;
    track_panel->setMinimumWidth(300);
    auto* side = new QVBoxLayout(track_panel);
    track_title = new QLabel;
    track_title->setWordWrap(true);
    track_title->setTextFormat(Qt::RichText);
    track_info = new QLabel;
    track_info->setWordWrap(true);
    track_info->setTextFormat(Qt::RichText);
    track_mode = new QComboBox;
    track_mode->addItems({tr("Extra track (keep the original)"), tr("Replace the original course")});
    track_gp = new QComboBox;
    track_gp->addItem(tr("Auto"));
    for (int i = 1; i <= MoreCups::kCustomCups; ++i) track_gp->addItem(QStringLiteral("Custom GP %1").arg(i));
    track_slot = new QComboBox;
    track_slot->addItems({tr("Auto"), tr("Track 1"), tr("Track 2"), tr("Track 3"), tr("Track 4")});
    auto* form = new QFormLayout;
    form->addRow(tr("Use as"), track_mode);
    form->addRow(tr("Grand Prix"), track_gp);
    form->addRow(tr("Place"), track_slot);
    side->addWidget(track_title);
    side->addWidget(track_info);
    side->addLayout(form);
    side->addStretch();
    auto* middle = new QHBoxLayout;
    middle->addWidget(track_list, 3);
    middle->addWidget(track_panel, 2);
    l->addLayout(middle);
    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add track…"));
    add->setToolTip(tr("Choose one or more track mod zips (mods that change one course)."));
    auto* remove = new QPushButton(tr("Remove"));
    row->addWidget(add);
    row->addStretch();
    row->addWidget(remove);
    l->addLayout(row);
    connect(track_list, &QListWidget::currentRowChanged, this, [this] { showTrack(); });
    connect(track_list, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        const QString slug = item->data(Qt::UserRole).toString();
        const bool on = item->checkState() == Qt::Checked;
        if (settings.value(QStringLiteral("track_mods")).toObject().value(slug).toObject().value(QStringLiteral("on")).toBool(true) != on)
            storeTrack(QStringLiteral("on"), on);
    });
    connect(track_mode, &QComboBox::currentIndexChanged, this,
            [this](int i) { storeTrack(QStringLiteral("mode"), i == 1 ? QStringLiteral("replace") : QStringLiteral("extra")); });
    connect(track_gp, &QComboBox::currentIndexChanged, this,
            [this](int i) { storeTrack(QStringLiteral("cup"), i == 0 ? QString() : track_gp->itemText(i)); });
    connect(track_slot, &QComboBox::currentIndexChanged, this, [this](int i) { storeTrack(QStringLiteral("slot"), i); });
    connect(add, &QPushButton::clicked, this, [this] {
        if (tracks_dir.isEmpty()) {
            QMessageBox::information(this, tr("Custom tracks"), tr("Add CTGP DX first (Mods tab): the custom tracks are built on its course table."));
            return;
        }
        const QStringList files = QFileDialog::getOpenFileNames(this, tr("Choose track mod zips"), {}, tr("Zip files (*.zip)"));
        for (const QString& file : files) {
            QString error;
            QProgressDialog progress(tr("Adding %1…").arg(QFileInfo(file).fileName()), tr("Cancel"), 0, 100, this);
            progress.setWindowModality(Qt::WindowModal);
            const bool ok = TrackMod::Import(file, tracks_dir, course_folders, nullptr, &error, [&](int done, int total) {
                progress.setValue(total ? done * 100 / total : 0);
                QApplication::processEvents();
                return !progress.wasCanceled();
            });
            if (!ok && error != QLatin1String("Cancelled")) QMessageBox::warning(this, tr("Custom tracks"), QFileInfo(file).fileName() + QStringLiteral(": ") + error);
        }
        fillTrackMods();
        emit changed();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        QListWidgetItem* item = track_list->currentItem();
        if (!item) return;
        const QString slug = item->data(Qt::UserRole).toString();
        if (QMessageBox::question(this, tr("Remove track"), tr("Remove %1 from your custom tracks?").arg(item->text().section(QLatin1Char('\n'), 0, 0))) != QMessageBox::Yes)
            return;
        TrackMod::Remove(tracks_dir, slug);
        QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
        mods.remove(slug);
        set(QStringLiteral("track_mods"), mods);
        fillTrackMods();
    });
    return box;
}

QString PluginTab::trackStatus(const QString& slug) const {
    const QJsonObject o = settings.value(QStringLiteral("track_mods")).toObject().value(slug).toObject();
    if (!o.value(QStringLiteral("on")).toBool(true)) return tr("off");
    const QList<TrackMod::Imported> list = TrackMod::List(tracks_dir);
    if (o.value(QStringLiteral("mode")).toString() == QLatin1String("replace")) {
        for (const auto& t : list)
            if (t.slug == slug) return tr("replaces %1").arg(course_names.value(t.folder, t.folder));
    }
    const auto placed = MoreCups::Place(settings, list);
    const QList<int> playable = MoreCups::PlayableCups(placed);
    for (const auto& p : placed) {
        if (p.slug != slug) continue;
        if (p.gp <= 0) return tr("extra track, no free place (all 8 Grand Prix are full)");
        const QString where = tr("Custom GP %1, track %2").arg(p.gp).arg(p.slot);
        if (playable.contains(p.gp)) return tr("extra track in %1").arg(where);
        const auto in_gp = std::count_if(placed.begin(), placed.end(), [&](const auto& q) { return q.gp == p.gp; });
        return tr("extra track in %1 (waiting: that Grand Prix has %2 of 4 tracks)").arg(where).arg(in_gp);
    }
    return tr("extra track");
}

void PluginTab::storeTrack(const QString& key, const QJsonValue& v) {
    QListWidgetItem* item = track_list ? track_list->currentItem() : nullptr;
    if (!item) return;
    const QString slug = item->data(Qt::UserRole).toString();
    QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
    QJsonObject o = mods.value(slug).toObject();
    if (o.value(key) == v) return;
    o.insert(key, v);
    mods.insert(slug, o);
    set(QStringLiteral("track_mods"), mods);
    // every track's line can change (Auto places move)
    const QSignalBlocker block(track_list);
    for (int i = 0; i < track_list->count(); ++i) {
        QListWidgetItem* it = track_list->item(i);
        it->setText(it->text().section(QLatin1Char('\n'), 0, 0) + QStringLiteral("\n    ") + trackStatus(it->data(Qt::UserRole).toString()));
    }
    showTrack();
}

void PluginTab::showTrack() {
    if (!track_list) return;
    QListWidgetItem* item = track_list->currentItem();
    track_panel->setEnabled(item != nullptr);
    const QSignalBlocker b1(track_mode), b2(track_gp), b3(track_slot);
    if (!item) {
        track_title->setText(QStringLiteral("<b>%1</b>").arg(tracks_dir.isEmpty() ? tr("Add CTGP DX first") : tr("No custom tracks yet")));
        track_info->setText(tracks_dir.isEmpty() ? tr("The custom tracks are built on CTGP DX's course table: add CTGP DX on the Mods tab.")
                                                 : tr("Press <b>Add track…</b> and choose track mod zips (mods that change one course)."));
        return;
    }
    const QString slug = item->data(Qt::UserRole).toString();
    const QJsonObject o = settings.value(QStringLiteral("track_mods")).toObject().value(slug).toObject();
    QString folder;
    for (const auto& t : TrackMod::List(tracks_dir))
        if (t.slug == slug) folder = t.folder;
    track_title->setText(QStringLiteral("<span style='font-size:large'><b>%1</b></span>").arg(item->text().section(QLatin1Char('\n'), 0, 0).toHtmlEscaped()));
    const QString course = course_names.value(folder);
    track_info->setText(tr("Made for: <b>%1</b>").arg((course.isEmpty() ? folder : tr("%1 (%2)").arg(course, folder)).toHtmlEscaped()) + QStringLiteral("<br>") +
                        tr("Now: %1").arg(trackStatus(slug).toHtmlEscaped()));
    const bool replace = o.value(QStringLiteral("mode")).toString() == QLatin1String("replace");
    track_mode->setCurrentIndex(replace ? 1 : 0);
    track_gp->setCurrentIndex(std::max(0, static_cast<int>(track_gp->findText(o.value(QStringLiteral("cup")).toString()))));
    track_slot->setCurrentIndex(std::clamp(o.value(QStringLiteral("slot")).toInt(0), 0, 4));
    track_gp->setEnabled(!replace);
    track_slot->setEnabled(!replace);
}

void PluginTab::fillTrackMods() {
    if (!track_list) return;
    const QString keep = track_list->currentItem() ? track_list->currentItem()->data(Qt::UserRole).toString() : QString();
    {
        const QSignalBlocker block(track_list);
        track_list->clear();
        if (!tracks_dir.isEmpty()) {
            for (const TrackMod::Imported& t : TrackMod::List(tracks_dir)) {
                auto* item = new QListWidgetItem(MoreCups::PrettyName(t.name) + QStringLiteral("\n    ") + trackStatus(t.slug));
                item->setData(Qt::UserRole, t.slug);
                item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                item->setCheckState(settings.value(QStringLiteral("track_mods")).toObject().value(t.slug).toObject().value(QStringLiteral("on")).toBool(true)
                                        ? Qt::Checked : Qt::Unchecked);
                track_list->addItem(item);
                if (t.slug == keep || track_list->count() == 1) track_list->setCurrentItem(item);
            }
        }
    }
    showTrack();
}
