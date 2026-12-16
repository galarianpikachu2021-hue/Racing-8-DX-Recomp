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
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <QIcon>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QProgressDialog>
#include <QApplication>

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

void PluginTab::setTrackModSource(const QString& dir_, const QStringList& folders) {
    tracks_dir = dir_;
    course_folders = folders;
    fillTrackMods();
}

QWidget* PluginTab::buildTrackMods() {
    auto* box = new QWidget;
    auto* l = new QVBoxLayout(box);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(new QLabel(tr("Track mods: zips that change one of the game's courses. By default a mod is ADDED as an extra track (the original course stays); "
                               "choose \"Replace the original\" to use it in place of the course it was made for. Extra tracks fill your own Grand Prix cups "
                               "(shown after CTGP's) four at a time; pick a Grand Prix and a place to move one. A Grand Prix needs four tracks to be playable; "
                               "the game's and CTGP's own tracks are never changed.")));
    static_cast<QLabel*>(l->itemAt(0)->widget())->setWordWrap(true);
    track_table = new QTableWidget(0, 6);
    track_table->setHorizontalHeaderLabels({tr("Track mod"), tr("Course"), tr("On"), tr("Use as"), tr("Grand Prix"), tr("Place")});
    track_table->verticalHeader()->hide();
    track_table->horizontalHeader()->setStretchLastSection(true);
    track_table->setMinimumHeight(180);
    l->addWidget(track_table);
    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add track mod (zip)…"));
    auto* remove = new QPushButton(tr("Remove selected"));
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch();
    l->addLayout(row);
    connect(add, &QPushButton::clicked, this, [this] {
        if (tracks_dir.isEmpty()) {
            QMessageBox::information(this, tr("Track mods"), tr("Import CTGP DX first: the track mods are built on its course table."));
            return;
        }
        const QStringList files = QFileDialog::getOpenFileNames(this, tr("Choose track mod zips"), {}, tr("Zip files (*.zip)"));
        for (const QString& file : files) {
            QString error;
            QProgressDialog progress(tr("Importing %1…").arg(QFileInfo(file).fileName()), tr("Cancel"), 0, 100, this);
            progress.setWindowModality(Qt::WindowModal);
            const bool ok = TrackMod::Import(file, tracks_dir, course_folders, nullptr, &error, [&](int done, int total) {
                progress.setValue(total ? done * 100 / total : 0);
                QApplication::processEvents();
                return !progress.wasCanceled();
            });
            if (!ok && error != QLatin1String("Cancelled")) QMessageBox::warning(this, tr("Track mods"), QFileInfo(file).fileName() + QStringLiteral(": ") + error);
        }
        fillTrackMods();
        emit changed();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int r = track_table->currentRow();
        if (r < 0) return;
        const QString slug = track_table->item(r, 0)->data(Qt::UserRole).toString();
        TrackMod::Remove(tracks_dir, slug);
        QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
        mods.remove(slug);
        set(QStringLiteral("track_mods"), mods);
        fillTrackMods();
    });
    return box;
}

void PluginTab::fillTrackMods() {
    if (!track_table) return;
    track_table->setRowCount(0);
    if (tracks_dir.isEmpty()) return;
    const QList<TrackMod::Imported> list = TrackMod::List(tracks_dir);
    track_table->setRowCount(static_cast<int>(list.size()));
    QStringList gps{tr("Auto")};
    for (int i = 1; i <= 8; ++i) gps << QStringLiteral("Custom GP %1").arg(i);
    int k = 0;
    for (const TrackMod::Imported& t : list) {
        const int r = k++;
        auto name = new QTableWidgetItem(t.name);
        name->setData(Qt::UserRole, t.slug);
        name->setFlags(name->flags() & ~Qt::ItemIsEditable);
        track_table->setItem(r, 0, name);
        auto folder = new QTableWidgetItem(t.folder);
        folder->setFlags(folder->flags() & ~Qt::ItemIsEditable);
        track_table->setItem(r, 1, folder);
        const auto current = [this, slug = t.slug] { return settings.value(QStringLiteral("track_mods")).toObject().value(slug).toObject(); };
        const auto store = [this, slug = t.slug, current](const QString& key, const QJsonValue& v) {
            QJsonObject mods = settings.value(QStringLiteral("track_mods")).toObject();
            QJsonObject o = current();
            o.insert(key, v);
            mods.insert(slug, o);
            set(QStringLiteral("track_mods"), mods);
        };
        auto* on = new QCheckBox;
        on->setChecked(current().value(QStringLiteral("on")).toBool(true));
        connect(on, &QCheckBox::toggled, this, [store](bool v) { store(QStringLiteral("on"), v); });
        track_table->setCellWidget(r, 2, on);
        auto* mode = new QComboBox;
        mode->addItems({tr("Extra track"), tr("Replace the original")});
        mode->setCurrentIndex(current().value(QStringLiteral("mode")).toString() == QLatin1String("replace") ? 1 : 0);
        connect(mode, &QComboBox::currentIndexChanged, this, [store](int i) { store(QStringLiteral("mode"), i == 1 ? QStringLiteral("replace") : QStringLiteral("extra")); });
        track_table->setCellWidget(r, 3, mode);
        auto* gp = new QComboBox;
        gp->addItems(gps);
        const QString cur = current().value(QStringLiteral("cup")).toString();
        gp->setCurrentIndex(std::max(0, static_cast<int>(gps.indexOf(cur))));
        connect(gp, &QComboBox::currentIndexChanged, this, [store, gp](int i) { store(QStringLiteral("cup"), i == 0 ? QString() : gp->itemText(i)); });
        track_table->setCellWidget(r, 4, gp);
        auto* slot = new QComboBox;
        slot->addItems({tr("Auto"), tr("Track 1"), tr("Track 2"), tr("Track 3"), tr("Track 4")});
        slot->setCurrentIndex(std::clamp(current().value(QStringLiteral("slot")).toInt(0), 0, 4));
        connect(slot, &QComboBox::currentIndexChanged, this, [store](int i) { store(QStringLiteral("slot"), i); });
        track_table->setCellWidget(r, 5, slot);
    }
    track_table->resizeColumnsToContents();
}
