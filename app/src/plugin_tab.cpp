// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin_tab.h"
#include "kart_mod.h"

#include <QSaveFile>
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
#include <QItemSelectionModel>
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
#include "emblem_preview.h"
#include "more_cups.h"
#include "plugin.h"
#include "track_mod.h"

#include <algorithm>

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

} // namespace

void PluginTabDetail::StyleColorButton(QPushButton* b, const QString& color) {
    b->setText(color);
    QPalette pal = b->palette();
    pal.setColor(QPalette::Button, QColor(color));
    const QColor c(color); // perceived brightness: black text on yellow and other bright colours, white on the rest
    pal.setColor(QPalette::ButtonText, 0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue() > 150 ? QColor(Qt::black) : QColor(Qt::white));
    b->setPalette(pal);
}
using PluginTabDetail::StyleColorButton;

PluginTab::PluginTab(const QString& plugin_id, const QString& plugin_dir, const QString& config_dir, const QJsonObject& tab, QWidget* parent)
    : QWidget(parent), id(plugin_id), dir(plugin_dir), config(config_dir), tab_title(tab.value(QLatin1String("title")).toString()) {
    settings = Plugin::LoadSettings(config, id);
    auto* layout = new QVBoxLayout(this);
    notice = new QLabel;
    notice->setWordWrap(true);
    notice->setObjectName(QStringLiteral("notice")); // drawn by the launcher's style as a soft yellow box
    notice->setFrameShape(QFrame::StyledPanel);
    notice->setMargin(8);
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
                type == QLatin1String("kart_mods") || type == QLatin1String("char_mods"))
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
    if (type == QLatin1String("kart_mods")) return buildKartMods();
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
        connect(b, &QPushButton::clicked, this, [this, b, stored, store, show, ckey] {
            // An emblem keeps its original picture and framing beside it (<png>.source.png, <png>.framing), so it can be fitted again.
            const bool emblem = ckey == QLatin1String("emblem");
            const QString source_path = stored + QStringLiteral(".source.png"), framing_path = stored + QStringLiteral(".framing");
            QMenu menu;
            QAction* pick = menu.addAction(tr("Choose picture…"));
            QAction* adjust = emblem ? menu.addAction(tr("Adjust picture…")) : nullptr;
            if (adjust) adjust->setEnabled(QFileInfo::exists(source_path));
            QAction* clear = menu.addAction(tr("Use the default"));
            clear->setEnabled(QFileInfo::exists(stored));
            QAction* chosen = menu.exec(b->mapToGlobal(QPoint(0, b->height())));
            if (!chosen) return;
            if (chosen == clear) {
                for (const QString& f : {stored, source_path, framing_path}) QFile::remove(f);
                store(QString());
                show();
                return;
            }
            QImage source;
            QPointF offset;
            double zoom = 1.0;
            if (chosen == adjust) {
                source = QImage(source_path);
                QFile f(framing_path);
                if (f.open(QIODevice::ReadOnly)) {
                    const QList<QByteArray> v = f.readAll().simplified().split(' ');
                    if (v.size() == 3) offset = QPointF(v[0].toDouble(), v[1].toDouble()), zoom = v[2].toDouble();
                }
            } else {
                const QString file = QFileDialog::getOpenFileName(this, tr("Choose a picture"), {}, tr("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
                if (file.isEmpty()) return;
                source = QImage(file);
            }
            if (source.isNull()) return;
            // Pictures larger than needed are kept at 1024 px: plenty for zooming into a 256 px emblem.
            if (std::max(source.width(), source.height()) > 1024) source = source.scaled(1024, 1024, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QImage output = emblem ? EmblemPreview::Ask(this, source, offset, zoom)
                                   : source.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            if (output.isNull()) return;
            QDir().mkpath(QFileInfo(stored).absolutePath());
            const auto save = [](const QString& path, const QImage& img) {
                QSaveFile t(path);
                return t.open(QIODevice::WriteOnly) && img.save(&t, "PNG") && t.commit();
            };
            bool ok = save(stored, output);
            if (ok && emblem) {
                if (chosen != adjust) ok = save(source_path, source);
                QSaveFile f(framing_path);
                ok = ok && f.open(QIODevice::WriteOnly) && f.write(QStringLiteral("%1 %2 %3").arg(offset.x()).arg(offset.y()).arg(zoom).toUtf8()) > 0 && f.commit();
            }
            if (!ok) {
                QMessageBox::warning(this, tr("Picture"), tr("Could not save the picture."));
                return;
            }
            store(stored);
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
enum TrackColumn { kTrackName, kTrackCourse, kTrackTag, kTrackMode, kTrackGp, kTrackSlot, kTrackColumns };

/// Rows selected in a table, in order.
QList<int> SelectedRows(const QTableWidget* table) {
    QList<int> rows;
    for (const QModelIndex& i : table->selectionModel()->selectedRows()) rows << i.row();
    std::sort(rows.begin(), rows.end());
    return rows;
}
} // namespace

/// The buttons under a library list (tracks, characters, karts): several rows can be selected (Ctrl/Shift click, Ctrl+A), and these
/// act on all of them. Column 0 holds each row's slug (Qt::UserRole).
QHBoxLayout* PluginTab::selectionButtons(QTableWidget* table, const QString& kind, const std::function<void(const QStringList&, bool)>& set_on,
                                         const std::function<void(const QStringList&)>& remove) {
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    auto* row = new QHBoxLayout;
    auto* on = new QPushButton(tr("Turn on"));
    auto* off = new QPushButton(tr("Turn off"));
    auto* del = new QPushButton(tr("Remove"));
    auto* out = new QPushButton(tr("Move to Mods tab"));
    out->setToolTip(tr("Makes the selected ones plain mods again (Mods tab). One that was moved in from the Mods tab comes back as it was."));
    row->addStretch();
    for (QPushButton* b : {on, off, del, out}) row->addWidget(b);
    const auto slugs = [table] {
        QStringList list;
        for (const int r : SelectedRows(table))
            if (const QTableWidgetItem* item = table->item(r, 0)) list << item->data(Qt::UserRole).toString();
        return list;
    };
    const auto names = [table] {
        QStringList list;
        for (const int r : SelectedRows(table))
            if (const QTableWidgetItem* item = table->item(r, 0)) list << item->text();
        return list;
    };
    const auto update = [table, on, off, del, out] {
        const qsizetype n = SelectedRows(table).size();
        const auto counted = [n](const QString& text) { return n > 1 ? QStringLiteral("%1 (%2)").arg(text).arg(n) : text; };
        on->setText(counted(tr("Turn on")));
        off->setText(counted(tr("Turn off")));
        del->setText(counted(tr("Remove")));
        out->setText(counted(tr("Move to Mods tab")));
        for (QPushButton* b : {on, off, del, out}) b->setEnabled(n > 0);
    };
    connect(table, &QTableWidget::itemSelectionChanged, this, update);
    update();
    connect(on, &QPushButton::clicked, this, [set_on, slugs] { set_on(slugs(), true); });
    connect(off, &QPushButton::clicked, this, [set_on, slugs] { set_on(slugs(), false); });
    connect(del, &QPushButton::clicked, this, [this, remove, slugs, names] {
        const QStringList list = slugs(), shown = names();
        if (list.isEmpty()) return;
        const QString question = list.size() == 1 ? tr("Remove %1 from your library?").arg(shown.first())
                                                  : tr("Remove these %1 from your library?\n\n%2").arg(list.size()).arg(shown.join(QLatin1Char('\n')));
        if (QMessageBox::question(this, tr("Remove"), question) != QMessageBox::Yes) return;
        remove(list);
    });
    connect(out, &QPushButton::clicked, this, [this, kind, slugs] {
        const QStringList list = slugs();
        if (!list.isEmpty()) emit moveToModsRequested(kind, list);
    });
    return row;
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
    track_table->setHorizontalHeaderLabels({tr("Track"), tr("Made for"), tr("Tag"), tr("Use as"), tr("Grand Prix"), tr("Place")});
    track_table->verticalHeader()->hide();
    track_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    track_table->setMinimumHeight(220);
    auto* header = track_table->horizontalHeader();
    header->setSectionResizeMode(kTrackName, QHeaderView::Stretch);
    header->setSectionResizeMode(kTrackCourse, QHeaderView::ResizeToContents);
    for (int c : {kTrackTag, kTrackMode, kTrackGp, kTrackSlot}) header->setSectionResizeMode(c, QHeaderView::Fixed);
    header->resizeSection(kTrackTag, 130);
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
    row->addWidget(add);
    auto* pictures = new QPushButton(tr("Make missing course pictures"));
    pictures->setToolTip(tr("Extra tracks that bring no course picture get one taken by the game: it starts hidden once per track and "
                            "takes the picture from just past the finish line."));
    connect(pictures, &QPushButton::clicked, this, &PluginTab::coursePicturesRequested);
    row->addWidget(pictures);
    row->addLayout(selectionButtons(
        track_table, QStringLiteral("track"),
        [this](const QStringList& slugs, bool on) {
            for (int r = 0; r < track_table->rowCount(); ++r)
                if (QTableWidgetItem* item = track_table->item(r, kTrackName); item && slugs.contains(item->data(Qt::UserRole).toString()))
                    item->setCheckState(on ? Qt::Checked : Qt::Unchecked); // stored by itemChanged
        },
        [this](const QStringList& slugs) {
            QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
            for (const QString& slug : slugs) {
                TrackMod::Remove(tracks_dir, slug);
                mods.remove(slug);
            }
            set(QStringLiteral("track_mods"), mods);
            fillTrackMods();
        }),
        1);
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
        // console subtag shown before the name ("Wii Coconut Mall"): found at import (name or the mod's own texts), or chosen here
        auto* tag = new QComboBox;
        tag->addItem(t.tag.isEmpty() ? tr("Auto (none)") : tr("Auto (%1)").arg(t.tag), QString());
        tag->addItem(tr("None"), QStringLiteral("none"));
        for (const auto& k : TrackMod::Tags()) tag->addItem(k.first, k.first);
        tag->setCurrentIndex(std::max(0, tag->findData(o.value(QStringLiteral("tag")).toString())));
        tag->setToolTip(tr("The console tag shown before the track's name in the game, like the game's own retro tracks."));
        tag->setEnabled(!t.arena());
        connect(tag, &QComboBox::currentIndexChanged, this, [this, slug, tag](int i) {
            const QString v = tag->itemData(i).toString();
            if (v.isEmpty()) {
                QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
                QJsonObject o = mods.value(slug).toObject();
                o.remove(QStringLiteral("tag"));
                mods.insert(slug, o);
                set(QStringLiteral("track_mods"), mods);
            } else {
                storeTrack(slug, QStringLiteral("tag"), v);
            }
        });
        track_table->setCellWidget(r, kTrackTag, tag);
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
    row->addWidget(add);
    row->addLayout(selectionButtons(
        char_table, QStringLiteral("character"),
        [this](const QStringList& slugs, bool on) {
            for (int r = 0; r < char_table->rowCount(); ++r)
                if (QTableWidgetItem* item = char_table->item(r, kCharName); item && slugs.contains(item->data(Qt::UserRole).toString()))
                    item->setCheckState(on ? Qt::Checked : Qt::Unchecked); // stored by itemChanged
        },
        [this](const QStringList& slugs) {
            QJsonObject mods = settings.value(QStringLiteral("char_mods")).toObject();
            for (const QString& slug : slugs) {
                CharMod::Remove(chars_dir, slug);
                mods.remove(slug);
            }
            set(QStringLiteral("char_mods"), mods);
            fillCharMods();
        }),
        1);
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

QHBoxLayout* PluginTab::kartButtons(QTableWidget* table) {
    return selectionButtons(
        table, QStringLiteral("kart"),
        [table](const QStringList& slugs, bool on) {
            // on = Replace unless it already is used (Replace or New); off = Off
            for (int r = 0; r < table->rowCount(); ++r) {
                const QTableWidgetItem* item = table->item(r, 0);
                auto* mode = qobject_cast<QComboBox*>(table->cellWidget(r, 2));
                if (!item || !mode || !slugs.contains(item->data(Qt::UserRole).toString())) continue;
                if (!on) mode->setCurrentIndex(0);
                else if (mode->currentIndex() == 0) mode->setCurrentIndex(1); // stored by the box
            }
        },
        [this](const QStringList& slugs) {
            auto mods = settings.value("kart_mods").toObject();
            QStringList failed;
            for (const QString& slug : slugs) {
                if (!QDir(QDir(kart_root).filePath(slug)).removeRecursively()) failed << slug;
                else mods.remove(slug);
            }
            set("kart_mods", mods);
            if (!failed.isEmpty()) QMessageBox::warning(this, tr("Kart mods"), tr("Could not remove: %1").arg(failed.join(QStringLiteral(", "))));
            fillKartMods();
        });
}

QWidget* PluginTab::buildKartMods() {
    kart_root = QDir(config).filePath("plugins/more-than-ctgp/karts");
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* add = new QPushButton(tr("Import kart, tire or glider mods…"));
    layout->addWidget(add);
    auto* hint = new QLabel(tr("Choose ZIP, RAR or 7z files (packs of them too). A kart: select its body file together with any matching wheel and exhaust files. "
                               "Tire and glider mods each get a row of their own. New ones appear at the end of their column on the kart screen and use the base part’s stats."));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    const auto make_table = [](const QStringList& headers) {
        auto* table = new QTableWidget(0, int(headers.size()));
        table->setHorizontalHeaderLabels(headers);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table->verticalHeader()->hide();
        return table;
    };
    const auto box = [&](const QString& title, QTableWidget* table) {
        auto* group = new QGroupBox(title);
        auto* inner = new QVBoxLayout(group);
        inner->addWidget(table);
        inner->addLayout(kartButtons(table));
        layout->addWidget(group, 1);
        return inner;
    };
    kart_table = make_table({tr("Kart"), tr("Replaces"), tr("Mode"), tr("Wheels"), tr("Glider"), tr("Picture"), tr("Extra files")});
    QVBoxLayout* karts_box = box(tr("Karts"), kart_table);
    auto* pictures = new QPushButton(tr("Make pictures for the selected karts…"));
    pictures->setToolTip(tr("Draws each selected kart the way the game's own kart pictures look, for the kart selection screen."));
    connect(pictures, &QPushButton::clicked, this, [this] {
        QStringList slugs;
        for (const QModelIndex& index : kart_table->selectionModel()->selectedRows())
            if (const QTableWidgetItem* item = kart_table->item(index.row(), 0); item && KartMod::BodyId(item->data(Qt::UserRole + 1).toString()) >= 0)
                slugs << item->data(Qt::UserRole).toString();
        if (!slugs.isEmpty()) askForPictures(slugs);
    });
    karts_box->addWidget(pictures);
    tire_table = make_table({tr("Tires"), tr("Replaces"), tr("Mode"), tr("Picture")});
    box(tr("Tires"), tire_table);
    glider_table = make_table({tr("Glider"), tr("Replaces"), tr("Mode"), tr("Picture")});
    box(tr("Gliders"), glider_table);
    connect(add, &QPushButton::clicked, this, [this] {
        const auto files = QFileDialog::getOpenFileNames(this, tr("Kart, tire and glider mods"), {},
                                                         tr("Mod archives (*.zip *.ZIP *.rar *.RAR *.7z)"));
        if (files.isEmpty()) return;
        QString error;
        if (!KartMod::Import(files, kart_root, &error)) QMessageBox::warning(this, tr("Kart import"), error);
        fillKartMods();
    });
    fillKartMods();
    return page;
}

void PluginTab::storeKartMode(const QString& slug, int index) {
    auto mods = settings.value("kart_mods").toObject();
    mods.insert(slug, index);
    QStringList turned_off;
    if (index == 1) {
        const auto all = KartMod::List(kart_root);
        const auto me = std::find_if(all.begin(), all.end(), [&](const KartMod::Imported& k) { return k.slug == slug; });
        if (me != all.end())
            for (const auto& k : all)
                if (k.slug != slug && k.kind == me->kind && k.key() == me->key() && mods.value(k.slug).toInt() == 1) {
                    mods.insert(k.slug, 0);
                    turned_off << k.slug;
                }
    }
    set("kart_mods", mods);
    for (QTableWidget* table : {kart_table, tire_table, glider_table})
        for (int r = 0; table && r < table->rowCount(); ++r)
            if (const QTableWidgetItem* item = table->item(r, 0); item && turned_off.contains(item->data(Qt::UserRole).toString()))
                if (auto* mode = qobject_cast<QComboBox*>(table->cellWidget(r, 2))) {
                    const QSignalBlocker block(mode);
                    mode->setCurrentIndex(0);
                }
}

void PluginTab::fillKartMods() {
    for (QTableWidget* table : {kart_table, tire_table, glider_table}) table->setRowCount(0);
    const auto modes = settings.value("kart_mods").toObject();
    for (const auto& k : KartMod::List(kart_root)) {
        QTableWidget* table = k.kind == KartMod::Body ? kart_table : k.kind == KartMod::Tire ? tire_table : glider_table;
        const int row = table->rowCount();
        table->insertRow(row);
        auto* label = new QTableWidgetItem(k.name);
        label->setData(Qt::UserRole, k.slug);
        label->setData(Qt::UserRole + 1, k.body);
        const QDir folder(QDir(kart_root).filePath(k.slug));
        const QString picture = KartMod::PicturePath(kart_root, k);
        const bool own_picture = QFileInfo::exists(picture);
        if (own_picture) label->setIcon(QIcon(QPixmap::fromImage(QImage(picture)))); // read now: QIcon(path) caches by file name
        table->setItem(row, 0, label);
        auto* mode = new QComboBox;
        mode->addItems({tr("Off"), tr("Replace")});
        if (k.id() >= 0) mode->addItem(k.kind == KartMod::Body ? tr("New kart") : k.kind == KartMod::Tire ? tr("New tires") : tr("New glider"));
        mode->setCurrentIndex(std::min(modes.value(k.slug).toInt(), mode->count() - 1));
        connect(mode, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, slug = k.slug](int index) { storeKartMode(slug, index); });
        table->setCellWidget(row, 2, mode);
        if (k.kind != KartMod::Body) {
            table->setItem(row, 1, new QTableWidgetItem(KartMod::PartName(k.kind, k.part)));
            auto* pic = new QTableWidgetItem(own_picture ? tr("From the mod") : tr("The game's"));
            pic->setToolTip(own_picture ? tr("The picture the mod came with is shown on the kart screen.")
                                        : tr("The mod has no picture: the kart screen shows the picture of the part it is based on."));
            table->setItem(row, 3, pic);
            continue;
        }
        QStringList details{k.body};
        for (const auto& tire : k.tires) details << QFileInfo(tire).completeBaseName();
        if (k.parts) details << "Parts.bin";
        if (k.effects) details << "elink2.bin";
        table->setItem(row, 1, new QTableWidgetItem(details.join(", ")));
        const auto part_box = [&](const QString& key, const QString& shown, const QString& hidden) {
            auto* box = new QComboBox;
            box->addItems({shown, hidden});
            box->setCurrentIndex(settings.value(key).toObject().value(k.slug).toString() == QLatin1String("hidden") ? 1 : 0);
            connect(box, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, key, slug = k.slug](int i) { storeKartPart(key, slug, i == 1); });
            return box;
        };
        auto* wheels = part_box(QStringLiteral("kart_wheels"), tr("Use the included tires"), tr("Invisible wheels"));
        wheels->setToolTip(tr("Invisible wheels: whichever tires are picked, this kart is drawn without wheels (it drives the same)."));
        table->setCellWidget(row, 3, wheels);
        auto* glider = part_box(QStringLiteral("kart_glider"), tr("Normal glider"), tr("Invisible glider"));
        glider->setToolTip(tr("Invisible glider: whichever glider is picked, none is drawn when it opens (gliding works the same)."));
        table->setCellWidget(row, 4, glider);
        auto* make = new QPushButton(tr("Make picture…"));
        const bool known = KartMod::BodyId(k.body) >= 0;
        make->setEnabled(known);
        make->setToolTip(known ? tr("Draws this kart the way the game's own kart pictures look.")
                               : tr("This kart replaces a body the game does not list (%1), so there is no picture to match.").arg(k.body));
        connect(make, &QPushButton::clicked, this, [this, slug = k.slug] { askForPictures({slug}); });
        table->setCellWidget(row, 5, make);
        auto* extras = new QPushButton(tr("Add Parts.bin / exhaust ZIPs…"));
        extras->setToolTip(tr("Some karts come with a Parts.bin or an exhaust edit (elink2.bin) that sets where the driver, wheels and "
                              "exhaust sit. Add those ZIPs here; files of the same name are replaced."));
        connect(extras, &QPushButton::clicked, this, [this, folder = folder.path()] {
            const auto files = QFileDialog::getOpenFileNames(this, tr("Parts.bin and exhaust ZIPs"), {}, tr("ZIP archives (*.zip *.ZIP)"));
            if (files.isEmpty()) return;
            QString error;
            if (!KartMod::AddCompanions(folder, files, &error)) QMessageBox::warning(this, tr("Kart files"), error);
            fillKartMods();
        });
        table->setCellWidget(row, 6, extras);
    }
}

void PluginTab::refreshKarts() {
    if (kart_table) fillKartMods();
}

void PluginTab::storeKartPart(const QString& key, const QString& slug, bool hidden) {
    auto parts = settings.value(key).toObject();
    if (hidden) parts.insert(slug, QStringLiteral("hidden"));
    else parts.remove(slug);
    set(key, parts);
}

std::function<bool(QWidget*, int)> PluginTab::confirm_pictures = [](QWidget* parent, int count) {
    QMessageBox box(QMessageBox::Question, PluginTab::tr("Make kart pictures"),
                    count == 1 ? PluginTab::tr("Draw a new picture of this kart for the kart selection screen? It replaces the kart's current picture.")
                               : PluginTab::tr("Draw new pictures of these %1 karts for the kart selection screen? They replace the karts' current pictures.").arg(count),
                    QMessageBox::NoButton, parent);
    QPushButton* yes = box.addButton(count == 1 ? PluginTab::tr("Make picture") : PluginTab::tr("Make pictures"), QMessageBox::AcceptRole);
    QPushButton* no = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(no); // a stray Enter does nothing
    box.exec();
    return box.clickedButton() == yes;
};

void PluginTab::askForPictures(const QStringList& slugs) {
    if (slugs.isEmpty() || !confirm_pictures || !confirm_pictures(this, int(slugs.size()))) return;
    emit makePicturesRequested(slugs);
}
