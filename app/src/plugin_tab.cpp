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
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <QIcon>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QProgressDialog>
#include <QApplication>

#include "char_mod.h"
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
    notice = new QLabel;
    notice->setWordWrap(true);
    notice->setStyleSheet(QStringLiteral("QLabel { background: #fff3cd; color: #5a4300; border: 1px solid #e0c060; border-radius: 4px; padding: 8px; }"));
    notice->hide();
    layout->addWidget(notice);
    // a tab is either one list of widgets or sub-pages ("pages": [{"title", "widgets"}]) shown as tabs inside it
    const auto fill = [this](QWidget* page, const QJsonArray& widgets) {
        auto* form = new QFormLayout(page);
        for (const QJsonValue& v : widgets) {
            const QJsonObject w = v.toObject();
            const QString type = w.value(QLatin1String("type")).toString();
            QWidget* ed = build(w);
            if (!ed) continue;
            if (type == QLatin1String("text") || type == QLatin1String("check") || type == QLatin1String("table") || type == QLatin1String("track_mods") ||
                type == QLatin1String("char_mods"))
                form->addRow(ed);
            else form->addRow(w.value(QLatin1String("label")).toString(), ed);
        }
    };
    const QJsonArray pages = tab.value(QLatin1String("pages")).toArray();
    if (pages.isEmpty()) {
        body = new QWidget;
        fill(body, tab.value(QLatin1String("widgets")).toArray());
    } else {
        auto* sub = new QTabWidget;
        for (const QJsonValue& v : pages) {
            auto* page = new QWidget;
            fill(page, v.toObject().value(QLatin1String("widgets")).toArray());
            sub->addTab(page, v.toObject().value(QLatin1String("title")).toString());
        }
        body = sub;
    }
    layout->addWidget(body);
    layout->addStretch();
}

void PluginTab::setLocked(bool locked) { body->setEnabled(!locked); }

void PluginTab::setNotice(const QString& text) {
    notice->setText(text);
    notice->setVisible(!text.isEmpty());
}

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
        connect(pick, &QPushButton::clicked, this, [=, this] {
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
        connect(clear, &QPushButton::clicked, this, [=, this] {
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
    if (type == QLatin1String("char_mods")) return buildCharMods();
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

// The track mods: one row each, name on the left, its settings on the right (all visible at once).
namespace {
enum TrackColumn { kTrackName, kTrackCourse, kTrackMode, kTrackGp, kTrackSlot, kTrackColumns };
}

QWidget* PluginTab::buildTrackMods() {
    auto* box = new QGroupBox(tr("Custom tracks"));
    auto* l = new QVBoxLayout(box);
    auto* note = new QLabel(tr("Track mods you add here are only listed here. Each one is added as an extra track by default (the original course stays); "
                               "every four extra tracks make one of your Grand Prix cups below. Battle arenas are added to the battle arena screen "
                               "instead (press L or R there for the next page). The game's and CTGP's own tracks are never changed."));
    note->setWordWrap(true);
    l->addWidget(note);
    track_table = new QTableWidget(0, kTrackColumns);
    track_table->setHorizontalHeaderLabels({tr("Track"), tr("Made for"), tr("Use as"), tr("Grand Prix"), tr("Place")});
    track_table->verticalHeader()->hide();
    track_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    track_table->setSelectionMode(QAbstractItemView::SingleSelection);
    track_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    track_table->setMinimumHeight(220);
    auto* header = track_table->horizontalHeader();
    header->setSectionResizeMode(kTrackName, QHeaderView::Stretch);
    header->setSectionResizeMode(kTrackCourse, QHeaderView::ResizeToContents);
    for (int c : {kTrackMode, kTrackGp, kTrackSlot}) header->setSectionResizeMode(c, QHeaderView::Fixed);
    header->resizeSection(kTrackMode, 210);
    header->resizeSection(kTrackGp, 150);
    header->resizeSection(kTrackSlot, 130);
    track_table->verticalHeader()->setDefaultSectionSize(34);
    track_empty = new QLabel;
    track_empty->setWordWrap(true);
    l->addWidget(track_table);
    l->addWidget(track_empty);
    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add track…"));
    add->setToolTip(tr("Choose one or more track mod zips (mods that change one course)."));
    auto* remove = new QPushButton(tr("Remove"));
    row->addWidget(add);
    row->addStretch();
    row->addWidget(remove);
    l->addLayout(row);
    connect(track_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item->column() != kTrackName) return;
        storeTrack(item->data(Qt::UserRole).toString(), QStringLiteral("on"), item->checkState() == Qt::Checked);
    });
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
        const int r = track_table->currentRow();
        QTableWidgetItem* item = r < 0 ? nullptr : track_table->item(r, kTrackName);
        if (!item) return;
        const QString slug = item->data(Qt::UserRole).toString();
        if (QMessageBox::question(this, tr("Remove track"), tr("Remove %1 from your custom tracks?").arg(item->text())) != QMessageBox::Yes) return;
        TrackMod::Remove(tracks_dir, slug);
        QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
        mods.remove(slug);
        set(QStringLiteral("track_mods"), mods);
        fillTrackMods();
    });
    return box;
}

void PluginTab::storeTrack(const QString& slug, const QString& key, const QJsonValue& v) {
    QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
    QJsonObject o = mods.value(slug).toObject();
    if (o.contains(key) && o.value(key) == v) return;
    o.insert(key, v);
    mods.insert(slug, o);
    set(QStringLiteral("track_mods"), mods);
    updateAutoTexts();
}

// "Auto" says where the track went ("Auto (GP 1)", "Auto (track 2)"); GP and place mean nothing for a replacement or a track that is off.
void PluginTab::updateAutoTexts() {
    if (!track_table) return;
    const auto placed = MoreCups::Place(settings, TrackMod::List(tracks_dir));
    const QList<int> playable = MoreCups::PlayableCups(placed);
    for (int r = 0; r < track_table->rowCount(); ++r) {
        const QString slug = track_table->item(r, kTrackName)->data(Qt::UserRole).toString();
        const QJsonObject o = settings.value(QStringLiteral("track_mods")).toObject().value(slug).toObject();
        const bool extra = o.value(QStringLiteral("mode")).toString() != QLatin1String("replace") && o.value(QStringLiteral("on")).toBool(true);
        int gp = 0, slot = 0;
        for (const auto& p : placed)
            if (p.slug == slug) gp = p.gp, slot = p.slot;
        auto* gp_box = qobject_cast<QComboBox*>(track_table->cellWidget(r, kTrackGp));
        auto* slot_box = qobject_cast<QComboBox*>(track_table->cellWidget(r, kTrackSlot));
        if (!gp_box || !slot_box) continue;
        gp_box->setEnabled(extra);
        slot_box->setEnabled(extra);
        gp_box->setItemText(0, extra && gp > 0 ? tr("Auto (GP %1)").arg(gp) : tr("Auto"));
        slot_box->setItemText(0, extra && slot > 0 ? tr("Auto (track %1)").arg(slot) : tr("Auto"));
        const QString tip = !extra ? QString()
                            : gp <= 0 ? tr("No free place: all 8 Grand Prix cups are full.")
                            : playable.contains(gp) ? tr("Raced in Custom GP %1, track %2.").arg(gp).arg(slot)
                                                    : tr("Custom GP %1 needs 4 tracks before it can be raced.").arg(gp);
        gp_box->setToolTip(tip);
        slot_box->setToolTip(tip);
    }
}

void PluginTab::fillTrackMods() {
    if (!track_table) return;
    const QSignalBlocker block(track_table);
    track_table->setRowCount(0);
    const QList<TrackMod::Imported> list = tracks_dir.isEmpty() ? QList<TrackMod::Imported>() : TrackMod::List(tracks_dir);
    track_empty->setVisible(list.isEmpty());
    track_empty->setText(tracks_dir.isEmpty() ? tr("Add CTGP DX first (Mods tab): the custom tracks are built on its course table.")
                                              : tr("No custom tracks yet: press <b>Add track…</b> and choose track mod zips."));
    track_table->setRowCount(static_cast<int>(list.size()));
    int r = 0;
    for (const TrackMod::Imported& t : list) {
        const QString slug = t.slug;
        const QJsonObject o = settings.value(QStringLiteral("track_mods")).toObject().value(slug).toObject();
        auto* name = new QTableWidgetItem(MoreCups::PrettyName(t.name));
        name->setData(Qt::UserRole, slug);
        name->setFlags((name->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
        name->setCheckState(o.value(QStringLiteral("on")).toBool(true) ? Qt::Checked : Qt::Unchecked);
        track_table->setItem(r, kTrackName, name);
        auto* course = new QTableWidgetItem(course_names.value(t.folder, t.folder));
        course->setToolTip(t.folder);
        track_table->setItem(r, kTrackCourse, course);
        auto* mode = new QComboBox;
        mode->addItems({t.arena() ? tr("Extra arena") : tr("Extra track"), tr("Replace the original")});
        mode->setCurrentIndex(o.value(QStringLiteral("mode")).toString() == QLatin1String("replace") ? 1 : 0);
        connect(mode, &QComboBox::currentIndexChanged, this,
                [this, slug](int i) { storeTrack(slug, QStringLiteral("mode"), i == 1 ? QStringLiteral("replace") : QStringLiteral("extra")); });
        track_table->setCellWidget(r, kTrackMode, mode);
        if (t.arena()) { // battle arenas: the arena screen's next pages, not a Grand Prix
            auto* where = new QTableWidgetItem(tr("Arenas (L / R)"));
            where->setFlags(where->flags() & ~Qt::ItemIsEditable);
            where->setToolTip(tr("Extra arenas are on more pages of the battle arena screen: press L or R there to turn the page."));
            track_table->setItem(r, kTrackGp, where);
            ++r;
            continue;
        }
        auto* gp = new QComboBox;
        gp->addItem(tr("Auto"));
        for (int i = 1; i <= MoreCups::kCustomCups; ++i) gp->addItem(QStringLiteral("Custom GP %1").arg(i));
        gp->setCurrentIndex(std::max(0, static_cast<int>(gp->findText(o.value(QStringLiteral("cup")).toString()))));
        connect(gp, &QComboBox::currentIndexChanged, this, [this, slug, gp](int i) { storeTrack(slug, QStringLiteral("cup"), i == 0 ? QString() : gp->itemText(i)); });
        track_table->setCellWidget(r, kTrackGp, gp);
        auto* slot = new QComboBox;
        slot->addItems({tr("Auto"), tr("Track 1"), tr("Track 2"), tr("Track 3"), tr("Track 4")});
        slot->setCurrentIndex(std::clamp(o.value(QStringLiteral("slot")).toInt(0), 0, 4));
        connect(slot, &QComboBox::currentIndexChanged, this, [this, slug](int i) { storeTrack(slug, QStringLiteral("slot"), i); });
        track_table->setCellWidget(r, kTrackSlot, slot);
        ++r;
    }
    updateAutoTexts();
}

// ---- Characters (More than CTGP) ----

void PluginTab::setCharModSource(const QString& dir_) {
    chars_dir = dir_;
    fillCharMods();
}

namespace {
enum CharColumn { kCharName, kCharFor, kCharMode, kCharCpu, kCharColumns };
}

QWidget* PluginTab::buildCharMods() {
    auto* box = new QGroupBox(tr("Custom characters"));
    auto* l = new QVBoxLayout(box);
    auto* note = new QLabel(tr("Character mods you add here are only listed here. Each one either replaces the character it was made for, or gets a "
                               "new slot of its own on the character screen (scroll sideways past the last column) with that character's stats, "
                               "voice and animations. The game's own characters stay as they are unless you choose Replace."));
    note->setWordWrap(true);
    l->addWidget(note);
    char_table = new QTableWidget(0, kCharColumns);
    char_table->setHorizontalHeaderLabels({tr("Character"), tr("Names"), tr("Use as"), tr("Computer players")});
    char_table->horizontalHeaderItem(kCharFor)->setToolTip(tr("New slots: the name shown for each driver of the mod, starting with the mod's own name (clear a box to get it back); "
                                                                "the faded text is the racer whose place it takes."));
    char_table->verticalHeader()->hide();
    char_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    char_table->setSelectionMode(QAbstractItemView::SingleSelection);
    char_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    char_table->setMinimumHeight(220);
    auto* header = char_table->horizontalHeader();
    header->setSectionResizeMode(kCharName, QHeaderView::Stretch);
    header->setSectionResizeMode(kCharFor, QHeaderView::Stretch);
    header->setSectionResizeMode(kCharMode, QHeaderView::Fixed);
    header->setSectionResizeMode(kCharCpu, QHeaderView::Fixed);
    header->resizeSection(kCharMode, 190);
    header->resizeSection(kCharCpu, 170);
    char_table->verticalHeader()->setDefaultSectionSize(34);
    char_empty = new QLabel;
    char_empty->setWordWrap(true);
    l->addWidget(char_table);
    l->addWidget(char_empty);
    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add character…"));
    add->setToolTip(tr("Choose one or more character mods (zip, rar or 7z that change a driver: Driver/<name>.szs). A download with several "
                       "characters or variants adds each of them."));
    auto* remove = new QPushButton(tr("Remove"));
    row->addWidget(add);
    row->addStretch();
    row->addWidget(remove);
    l->addLayout(row);
    connect(char_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item->column() != kCharName) return;
        storeChar(item->data(Qt::UserRole).toString(), QStringLiteral("on"), item->checkState() == Qt::Checked);
    });
    connect(add, &QPushButton::clicked, this, [this] {
        if (chars_dir.isEmpty()) return;
        const QStringList files = QFileDialog::getOpenFileNames(this, tr("Choose character mods"), {},
                                                                tr("Mod archives (*.zip *.rar *.7z);;All files (*)"));
        for (const QString& file : files) {
            QString error;
            QProgressDialog progress(tr("Adding %1…").arg(QFileInfo(file).fileName()), tr("Cancel"), 0, 100, this);
            progress.setWindowModality(Qt::WindowModal);
            QList<CharMod::Imported> added;
            const bool ok = CharMod::ImportAll(file, chars_dir, &added, &error, [&](int done, int total) {
                progress.setValue(total ? done * 100 / total : 0);
                QApplication::processEvents();
                return !progress.wasCanceled();
            });
            // A download with several characters (variants, a costume pack): one choice for all of them. New slots is the default (the
            // game's own characters stay); replacing makes several of them change the same driver, where the first one on wins. Each
            // is named after its folder unless the mod names its driver itself.
            if (added.size() > 1) {
                QMessageBox ask(QMessageBox::Question, tr("Custom characters"),
                                tr("%1 holds %n characters.", nullptr, static_cast<int>(added.size())).arg(QFileInfo(file).fileName()) +
                                    QStringLiteral("\n\n") +
                                    tr("Add them all as new characters (the game's own characters stay as they are), or let each one replace "
                                       "the character it was made for? You can still change each one in the list."),
                                QMessageBox::NoButton, this);
                QPushButton* as_slots = ask.addButton(tr("New characters (keep the originals)"), QMessageBox::AcceptRole);
                ask.addButton(tr("Replace the originals"), QMessageBox::DestructiveRole);
                ask.setDefaultButton(as_slots);
                ask.setEscapeButton(as_slots);
                ask.exec();
                const QString mode = ask.clickedButton() == as_slots ? QStringLiteral("slot") : QStringLiteral("replace");
                for (const CharMod::Imported& c : added) {
                    storeChar(c.slug, QStringLiteral("mode"), mode);
                    if (CharMod::ModNames(chars_dir, c).isEmpty() && !c.characters.isEmpty())
                        storeChar(c.slug, QStringLiteral("names"), QJsonObject{{c.characters.first(), c.name}});
                }
            }
            if (!ok && error != QLatin1String("Cancelled")) QMessageBox::warning(this, tr("Custom characters"), QFileInfo(file).fileName() + QStringLiteral(": ") + error);
        }
        fillCharMods();
        emit changed();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int r = char_table->currentRow();
        QTableWidgetItem* item = r < 0 ? nullptr : char_table->item(r, kCharName);
        if (!item) return;
        const QString slug = item->data(Qt::UserRole).toString();
        if (QMessageBox::question(this, tr("Remove character"), tr("Remove %1 from your custom characters?").arg(item->text())) != QMessageBox::Yes) return;
        CharMod::Remove(chars_dir, slug);
        QJsonObject mods = settings.value(QStringLiteral("char_mods")).toObject();
        mods.remove(slug);
        set(QStringLiteral("char_mods"), mods);
        fillCharMods();
    });
    return box;
}

void PluginTab::storeChar(const QString& slug, const QString& key, const QJsonValue& v) {
    QJsonObject mods = settings.value(QStringLiteral("char_mods")).toObject();
    QJsonObject o = mods.value(slug).toObject();
    if (o.contains(key) && o.value(key) == v) return;
    o.insert(key, v);
    mods.insert(slug, o);
    set(QStringLiteral("char_mods"), mods);
}

void PluginTab::fillCharMods() {
    if (!char_table) return;
    const QSignalBlocker block(char_table);
    char_table->setRowCount(0);
    const QList<CharMod::Imported> list = CharMod::List(chars_dir);
    char_empty->setVisible(list.isEmpty());
    char_empty->setText(tr("No custom characters yet: press <b>Add character…</b> and choose character mods (zip, rar, 7z)."));
    char_table->setRowCount(static_cast<int>(list.size()));
    int r = 0;
    for (const CharMod::Imported& c : list) {
        const QString slug = c.slug;
        const QJsonObject o = settings.value(QStringLiteral("char_mods")).toObject().value(slug).toObject();
        auto* name = new QTableWidgetItem(MoreCups::PrettyName(c.name));
        name->setData(Qt::UserRole, slug);
        name->setFlags((name->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
        name->setCheckState(o.value(QStringLiteral("on")).toBool(true) ? Qt::Checked : Qt::Unchecked);
        char_table->setItem(r, kCharName, name);
        // one small name box per driver of the mod, side by side in the cell; the faded placeholder is the racer it stands in for
        auto* names = new QWidget;
        auto* names_row = new QHBoxLayout(names);
        names_row->setContentsMargins(2, 1, 2, 1);
        names_row->setSpacing(4);
        const QJsonObject typed = o.value(QStringLiteral("names")).toObject();
        const QHash<QString, QString> own = CharMod::ModNames(chars_dir, c); // the mod's own names: the boxes' defaults
        QList<QLineEdit*> name_edits;
        for (const QString& d : c.characters) {
            const QString fallback = own.value(d);
            auto* edit = new QLineEdit(typed.value(d).toString(fallback));
            edit->setPlaceholderText(CharMod::DisplayName(d));
            edit->setToolTip(tr("Name of the driver in %1's place (new slot). Clear it to go back to the mod's own name.").arg(CharMod::DisplayName(d)));
            edit->setMaxLength(32);
            edit->setClearButtonEnabled(true);
            edit->setMinimumWidth(60);
            connect(edit, &QLineEdit::editingFinished, this, [this, slug, d, edit, fallback] {
                QJsonObject mods = settings.value(QStringLiteral("char_mods")).toObject();
                QJsonObject n = mods.value(slug).toObject().value(QStringLiteral("names")).toObject();
                QString text = edit->text().trimmed();
                if (text.isEmpty() && !fallback.isEmpty()) { // cleared: back to the mod's own name
                    text = fallback;
                    edit->setText(fallback);
                }
                const bool own_name = text.isEmpty() || text == fallback; // only a name different from the mod's is stored
                if (own_name ? !n.contains(d) : n.value(d).toString() == text) return;
                if (own_name) n.remove(d);
                else n.insert(d, text);
                storeChar(slug, QStringLiteral("names"), n);
            });
            names_row->addWidget(edit, 1);
            name_edits << edit;
        }
        char_table->setCellWidget(r, kCharFor, names);
        auto* mode = new QComboBox;
        mode->addItems({tr("Replace the original"), tr("New slot")});
        const bool slot = o.value(QStringLiteral("mode")).toString() == QLatin1String("slot");
        mode->setCurrentIndex(slot ? 1 : 0);
        char_table->setCellWidget(r, kCharMode, mode);
        auto* cpu = new QCheckBox(tr("May pick it"));
        cpu->setChecked(o.value(QStringLiteral("cpu")).toBool(true));
        cpu->setEnabled(slot);
        for (QLineEdit* e : name_edits) e->setEnabled(slot);
        cpu->setToolTip(tr("New slots only: whether computer racers may choose this character."));
        connect(cpu, &QCheckBox::toggled, this, [this, slug](bool on) { storeChar(slug, QStringLiteral("cpu"), on); });
        connect(mode, &QComboBox::currentIndexChanged, this, [this, slug, cpu, name_edits](int i) {
            storeChar(slug, QStringLiteral("mode"), i == 1 ? QStringLiteral("slot") : QStringLiteral("replace"));
            cpu->setEnabled(i == 1);
            for (QLineEdit* e : name_edits) e->setEnabled(i == 1);
        });
        char_table->setCellWidget(r, kCharCpu, cpu);
        ++r;
    }
}
