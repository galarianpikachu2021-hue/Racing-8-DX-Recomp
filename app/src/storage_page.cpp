// SPDX-License-Identifier: GPL-3.0-or-later
#include "storage_page.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QSettings>
#include <QPushButton>
#include <QShowEvent>
#include <QVBoxLayout>

#include <chrono>
#include <memory>

#include "launcher_language.h"
#include "nsp_info.h"
#include "setup_paths.h"
#include "setup_validate.h"
#include "storage.h"

namespace {
QString Gb(qint64 bytes) {
    return bytes < 100'000'000 ? QStringLiteral("%1 MB").arg(double(bytes) / 1e6, 0, 'f', 0) : QStringLiteral("%1 GB").arg(double(bytes) / 1e9, 0, 'f', 1);
}
} // namespace

StoragePage::StoragePage(QWidget* parent) : QWidget(parent), layout(DataLayout::Default()), current(Storage::Chosen()) {
    auto* top = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("Where the game is kept: your game files, the built game, mods, saves and the build's work files. Put them on an SD card "
                                "or another drive when this one is full; the game is then built and played from there. The settings stay on this device."));
    intro->setWordWrap(true);
    top->addWidget(intro);
    where = new QLabel;
    where->setWordWrap(true);
    where->setTextInteractionFlags(Qt::TextSelectableByMouse);
    top->addWidget(where);
    sizes = new QLabel(tr("Measuring..."));
    sizes->setTextInteractionFlags(Qt::TextSelectableByMouse);
    top->addWidget(sizes);

    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Keep the game on:")));
    drives = new QComboBox;
    row->addWidget(drives, 1);
    folder_button = new QPushButton(tr("Choose folder..."));
    row->addWidget(folder_button);
    top->addLayout(row);
    note = new QLabel;
    note->setWordWrap(true);
    top->addWidget(note);

    auto* actions = new QHBoxLayout;
    move_button = new QPushButton(tr("Move everything there"));
    use_button = new QPushButton(tr("Use it without moving"));
    use_button->setToolTip(tr("The files stay where they are. The launcher uses what is in the new place, or starts empty there (then use the Setup page)."));
    cancel_button = new QPushButton(tr("Cancel"));
    cancel_button->hide();
    actions->addWidget(move_button);
    actions->addWidget(use_button);
    actions->addWidget(cancel_button);
    actions->addStretch();
    top->addLayout(actions);
    bar = new QProgressBar;
    bar->setRange(0, 1000);
    bar->hide();
    top->addWidget(bar);
    status = new QLabel;
    status->setWordWrap(true);
    top->addWidget(status);
    buildSaveBox(top);
    buildImportBox(top);
    top->addStretch();

    connect(drives, &QComboBox::activated, this, [this] { targetChanged(); });
    connect(folder_button, &QPushButton::clicked, this, [this] { chooseFolder(); });
    connect(move_button, &QPushButton::clicked, this, [this] { move(); });
    connect(use_button, &QPushButton::clicked, this, [this] { useWithoutMoving(); });
    connect(cancel_button, &QPushButton::clicked, this, [this] {
        cancel = true;
        status->setText(tr("Cancelling…"));
    });
    refreshDrives();
}

StoragePage::~StoragePage() {
    stop = true;
    cancel = true;
    if (measurer.joinable()) measurer.join();
    if (mover.joinable()) mover.join();
    if (importer.joinable()) importer.join();
    if (scanner.joinable()) scanner.join();
}

void StoragePage::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (moving) return;
    refreshDrives(); // a card put in since
    if (!measured) measure();
}

void StoragePage::setLocked(bool l) {
    locked = l;
    refreshButtons();
    refreshSaveBox();
}

// The save folder on its own (GitHub #75): saves are small and often kept in a synced folder (OneDrive, Syncthing, ...) while the
// rest stays on a game drive. The engine gets it as KARTRECOMP_SAVE_DIR (GamePackage::launchEnvironment); moving the main storage
// leaves a chosen save folder where it is.
namespace {
QString DefaultSaves(const DataLayout& l) { return QDir(l.dataRoot).filePath(QStringLiteral("saves")); }
QString CurrentSaves(const DataLayout& l) {
    const QString custom = QSettings().value(QStringLiteral("save_dir")).toString();
    return custom.isEmpty() ? DefaultSaves(l) : custom;
}
/// Copies every file of `from` into `to` (folders kept); false and the reason when one cannot be copied. Existing files are replaced.
bool CopyTree(const QString& from, const QString& to, QString* error) {
    const QDir src(from);
    if (!src.exists()) return true;
    if (!QDir().mkpath(to)) {
        *error = QObject::tr("Could not create %1").arg(QDir::toNativeSeparators(to));
        return false;
    }
    for (const QFileInfo& e : src.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
        const QString dst = QDir(to).filePath(e.fileName());
        if (e.isDir()) {
            if (!CopyTree(e.filePath(), dst, error)) return false;
        } else {
            QFile::remove(dst);
            if (!QFile::copy(e.filePath(), dst)) {
                *error = QObject::tr("Could not copy %1 to %2").arg(QDir::toNativeSeparators(e.filePath()), QDir::toNativeSeparators(dst));
                return false;
            }
        }
    }
    return true;
}
} // namespace

void StoragePage::buildSaveBox(QVBoxLayout* top) {
    auto* box = new QGroupBox(tr("Save folder"));
    auto* v = new QVBoxLayout(box);
    auto* intro = new QLabel(tr("Your game save can be kept in a folder of its own, for example a cloud-synced folder for backups, while the rest "
                                "of the game stays where it is."));
    intro->setWordWrap(true);
    v->addWidget(intro);
    save_where = new QLabel;
    save_where->setWordWrap(true);
    save_where->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(save_where);
    auto* row = new QHBoxLayout;
    save_choose = new QPushButton(tr("Choose save folder..."));
    save_reset = new QPushButton(tr("Reset to default"));
    row->addWidget(save_choose);
    row->addWidget(save_reset);
    row->addStretch();
    v->addLayout(row);
    top->addWidget(box);
    connect(save_choose, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Where should your save be kept?"), CurrentSaves(layout));
        if (!dir.isEmpty()) changeSaveFolder(QDir::cleanPath(dir));
    });
    connect(save_reset, &QPushButton::clicked, this, [this] { changeSaveFolder(QString()); });
    refreshSaveBox();
}

void StoragePage::refreshSaveBox() {
    if (!save_where) return;
    const bool custom = !QSettings().value(QStringLiteral("save_dir")).toString().isEmpty();
    save_where->setText(custom ? tr("Saves are in: %1").arg(QDir::toNativeSeparators(CurrentSaves(layout)))
                               : tr("Saves are in: %1 (default)").arg(QDir::toNativeSeparators(CurrentSaves(layout))));
    save_choose->setEnabled(!locked && !moving);
    save_reset->setEnabled(!locked && !moving && custom);
}

void StoragePage::changeSaveFolder(const QString& to) {
    const QString from = CurrentSaves(layout);
    const QString dest = to.isEmpty() ? DefaultSaves(layout) : to;
    if (QDir::cleanPath(from) == QDir::cleanPath(dest)) {
        QSettings().setValue(QStringLiteral("save_dir"), to);
        refreshSaveBox();
        return;
    }
    if (locked) return;
    QMessageBox ask(QMessageBox::Question, tr("Save folder"),
                    tr("Keep your save in %1?").arg(QDir::toNativeSeparators(dest)), QMessageBox::Cancel, this);
    auto* move_btn = ask.addButton(tr("Move my save there"), QMessageBox::AcceptRole);
    auto* use_btn = ask.addButton(tr("Use it without moving"), QMessageBox::ActionRole);
    use_btn->setToolTip(tr("Your save stays where it is. The game uses what is in the new folder (an empty folder starts a new save)."));
    ask.exec();
    if (ask.clickedButton() != move_btn && ask.clickedButton() != use_btn) return;
    if (ask.clickedButton() == move_btn) {
        if (QFileInfo::exists(QDir(dest).filePath(QStringLiteral("userdata.dat"))) &&
            QMessageBox::question(this, tr("Save folder"), tr("%1 already holds a save. Replace it with yours?").arg(QDir::toNativeSeparators(dest))) !=
                QMessageBox::Yes)
            return;
        QString error;
        if (!CopyTree(from, dest, &error)) {
            QMessageBox::warning(this, tr("Save folder"), tr("Nothing was changed: %1").arg(error));
            return;
        }
        // Copied in full: only now is the old copy removed (a save folder inside the data root is the game's own).
        QDir(from).removeRecursively();
    }
    QSettings().setValue(QStringLiteral("save_dir"), to);
    refreshSaveBox();
}

void StoragePage::refreshDrives() {
    const QString keep = drives->count() ? drives->currentData().toString() : current;
    drives->clear();
    const DataLayout standard = Storage::LayoutFor({});
    drives->addItem(tr("This device (standard folders), %1 free").arg(Gb(Storage::FreeBytes(standard.dataRoot))), QString());
    for (const Storage::Volume& v : Storage::OtherVolumes())
        drives->addItem(tr("%1 (%2), %3 free of %4").arg(v.name, QDir::toNativeSeparators(v.root), Gb(v.free), Gb(v.total)), QDir::cleanPath(v.root + "/KartRecomp"));
    for (const QString& f : {current, custom})
        if (!f.isEmpty() && drives->findData(f) < 0) drives->addItem(tr("%1, %2 free").arg(QDir::toNativeSeparators(f), Gb(Storage::FreeBytes(f))), f);
    drives->setCurrentIndex(std::max(0, drives->findData(keep)));
    where->setText(tr("Now in: %1 (%2 free)").arg(QDir::toNativeSeparators(layout.dataRoot), Gb(Storage::FreeBytes(layout.dataRoot))));
    targetChanged();
}

void StoragePage::measure() {
    measured = true;
    if (measurer.joinable()) measurer.join();
    measurer = std::thread([this, l = layout] {
        // A part that is a link to another place (a developer setup, files linked in by the AppImage packaging) is not counted:
        // the total of the folder does not follow links either, and subtracting it made "the rest" negative.
        const auto part = [&](const QString& dir) { return QFileInfo(dir).isSymLink() ? qint64(-1) : Storage::SizeOf(dir, &stop); };
        const qint64 content = part(l.content()), module = part(l.moduleDir());
        const qint64 mods_dir = part(l.modsDir()), addons = part(l.dataRoot + "/addons");
        const qint64 mods = (mods_dir < 0 && addons < 0) ? -1 : qMax<qint64>(0, mods_dir) + qMax<qint64>(0, addons);
        const qint64 all = Storage::SizeOf(l.dataRoot, &stop), build = Storage::SizeOf(l.cacheRoot, &stop);
        if (stop) return;
        QMetaObject::invokeMethod(this, [this, content, module, mods, all, build] {
            const auto show = [this](qint64 v) { return v < 0 ? tr("linked from another folder") : Gb(v); };
            const qint64 rest = qMax<qint64>(0, all - qMax<qint64>(0, content) - qMax<qint64>(0, module) - qMax<qint64>(0, mods));
            sizes->setText(tr("Game files: %1\nBuilt game: %2\nMods: %3\nSaves, firmware and the rest: %4\nBuild files and caches: %5\nTogether: %6")
                               .arg(show(content), show(module), show(mods), Gb(rest), Gb(build), Gb(all + build)));
        }, Qt::QueuedConnection);
    });
}

QString StoragePage::target() const { return drives->currentData().toString(); }

void StoragePage::chooseFolder() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Where should the game be kept?"), target().isEmpty() ? QDir::homePath() : QFileInfo(target()).absolutePath());
    if (dir.isEmpty()) return;
    // A folder that already holds the game's data is used as it is (#39: RecompLauncher's folder, whose data is in data/kartrecomp,
    // or that data folder itself); otherwise a "KartRecomp" folder of its own, unless one was picked.
    custom = Storage::ExistingRoot(dir);
    if (custom.isEmpty()) custom = QDir::cleanPath(QFileInfo(dir).fileName() == QLatin1String("KartRecomp") ? dir : dir + "/KartRecomp");
    if (drives->findData(custom) < 0) drives->addItem(tr("%1, %2 free").arg(QDir::toNativeSeparators(custom), Gb(Storage::FreeBytes(custom))), custom);
    drives->setCurrentIndex(drives->findData(custom));
    targetChanged();
}

void StoragePage::targetChanged() {
    const QString t = target();
    target_ok = t != current;
    target_used = false;
    if (!target_ok) {
        note->setText(QString());
    } else {
        target_used = Storage::HoldsData(Storage::LayoutFor(t));
        const QString place = QDir::toNativeSeparators(Storage::LayoutFor(t).dataRoot);
        note->setText(target_used ? tr("%1 already holds game data: it can be used, but nothing can be moved onto it.").arg(place) : tr("New place: %1").arg(place));
    }
    refreshButtons();
}

void StoragePage::refreshButtons() {
    const bool free = !locked && !moving;
    refreshImportButtons();
    drives->setEnabled(free);
    folder_button->setEnabled(free);
    move_button->setEnabled(free && target_ok && !target_used && Storage::HoldsData(layout));
    use_button->setEnabled(free && target_ok);
    cancel_button->setVisible(moving);
    if (locked) status->setText(tr("Close the game (or let the build finish) before changing this."));
    else if (!moving && status->text() == tr("Close the game (or let the build finish) before changing this.")) status->clear();
}

QString StoragePage::commit(const DataLayout& to, const QString& folder) const {
    const QString config = DataLayout::ConfigRoot() + "/sdl2-config.ini";
    if (!Storage::Repoint(config, layout, to)) return tr("Could not write %1").arg(QDir::toNativeSeparators(config));
    const QString why = Storage::SetChosen(folder);
    if (!why.isEmpty()) Storage::Repoint(config, to, layout);
    return why;
}

void StoragePage::move() {
    const QString folder = target();
    const DataLayout to = Storage::LayoutFor(folder);
    if (const QString why = Storage::CheckFolder(folder.isEmpty() ? QFileInfo(to.dataRoot).absolutePath() : folder); !why.isEmpty()) {
        status->setText(why);
        return;
    }
    if (QMessageBox::question(this, tr("Move the game"), tr("Move everything to %1?\n\nThe files are copied first and removed from %2 only when all of them have arrived. "
                                                             "This can take a while on an SD card. The launcher restarts afterwards.")
                                                              .arg(QDir::toNativeSeparators(to.dataRoot), QDir::toNativeSeparators(layout.dataRoot))) != QMessageBox::Yes)
        return;
    if (locked || (busy && busy())) { // started while the question was open, or a mod import is running
        status->setText(tr("Something is using the files (the game, a build or a mod import). Try again when it is done."));
        return;
    }
    if (mover.joinable()) mover.join();
    cancel = false;
    moving = true;
    bar->setValue(0);
    bar->show();
    emit movingChanged(true);
    refreshButtons();
    mover = std::thread([this, to, folder, from = layout] {
        auto last = std::make_shared<std::chrono::steady_clock::time_point>();
        QString leftover;
        const QString error = Storage::Move(from, to, [this, to, folder] { return commit(to, folder); },
            [this, last](qint64 done, qint64 total, const QString& file) {
                const auto now = std::chrono::steady_clock::now();
                if (now - *last < std::chrono::milliseconds(150)) return;
                *last = now;
                QMetaObject::invokeMethod(this, [this, done, total, file] {
                    if (!moving || cancel) return;
                    bar->setValue(total > 0 ? static_cast<int>(done * 1000 / total) : 0);
                    status->setText(tr("%1 of %2: %3").arg(Gb(done), Gb(total), file));
                }, Qt::QueuedConnection);
            }, &cancel, &leftover);
        QMetaObject::invokeMethod(this, [this, error, leftover] { finish(error, leftover); }, Qt::QueuedConnection);
    });
}

void StoragePage::finish(const QString& error, const QString& leftover) {
    if (mover.joinable()) mover.join();
    moving = false;
    bar->hide();
    emit movingChanged(false);
    if (!error.isEmpty()) {
        status->setText(tr("Nothing was moved: %1").arg(error));
        refreshDrives();
        return;
    }
    refreshButtons();
    QMessageBox::information(this, tr("Move the game"), leftover.isEmpty() ? tr("Done. The launcher now restarts.")
                                 : tr("Done, but some old files could not be removed: %1. You can delete that folder by hand. The launcher now restarts.").arg(QDir::toNativeSeparators(leftover)));
    LauncherLanguage::Restart();
}

void StoragePage::useWithoutMoving() {
    const QString folder = target();
    const DataLayout to = Storage::LayoutFor(folder);
    if (const QString why = Storage::CheckFolder(folder.isEmpty() ? QFileInfo(to.dataRoot).absolutePath() : folder); !why.isEmpty()) {
        status->setText(why);
        return;
    }
    const QString what = target_used ? tr("Use the game data that is already in %1?") : tr("Start with an empty place in %1? The game must then be set up there (Setup page).");
    if (QMessageBox::question(this, tr("Storage"), what.arg(QDir::toNativeSeparators(to.dataRoot)) + "\n\n" +
                                                       tr("The files in %1 stay there. The launcher restarts.").arg(QDir::toNativeSeparators(layout.dataRoot))) != QMessageBox::Yes)
        return;
    if (locked || (busy && busy())) { // started while the question was open, or a mod import is running
        status->setText(tr("Something is using the files (the game, a build or a mod import). Try again when it is done."));
        return;
    }
    if (const QString why = commit(to, folder); !why.isEmpty()) {
        status->setText(why);
        return;
    }
    LauncherLanguage::Restart();
}

// ---- bringing in files from another emulator ------------------------------------------------------------------------------------------

void StoragePage::buildImportBox(QVBoxLayout* top) {
    import_box = new QGroupBox(tr("Bring in your files from another emulator"));
    auto* box = new QVBoxLayout(import_box);
    auto* intro = new QLabel(tr("Eden, yuzu, suyu, citron or sudachi: pick what to copy over. Your emulator's folders are only read, never changed, and "
                                "anything here that would be replaced (your save, your keys) is kept as a backup first. The game files are copied, "
                                "not moved, so they use space twice."));
    intro->setWordWrap(true);
    box->addWidget(intro);
    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("From:")));
    import_source = new QComboBox;
    row->addWidget(import_source, 1);
    import_browse = new QPushButton(tr("Choose emulator folder..."));
    import_browse->setToolTip(tr("The emulator's data folder: the one that holds nand, keys and load."));
    row->addWidget(import_browse);
    box->addLayout(row);
    import_keys = new QCheckBox;
    import_firmware = new QCheckBox;
    import_mods = new QCheckBox;
    import_save = new QCheckBox;
    import_game = new QCheckBox;
    for (auto* c : {import_keys, import_firmware, import_mods, import_save, import_game}) {
        c->hide();
        box->addWidget(c);
        connect(c, &QCheckBox::toggled, this, [this] { refreshImportButtons(); });
    }
    auto* actions = new QHBoxLayout;
    import_button = new QPushButton(tr("Copy the selected files here"));
    import_cancel = new QPushButton(tr("Cancel"));
    import_cancel->hide();
    actions->addWidget(import_button);
    actions->addWidget(import_cancel);
    actions->addStretch();
    box->addLayout(actions);
    import_bar = new QProgressBar;
    import_bar->setRange(0, 1000);
    import_bar->hide();
    box->addWidget(import_bar);
    import_status = new QLabel;
    import_status->setWordWrap(true);
    box->addWidget(import_status);
    top->addWidget(import_box);

    for (const EmuImport::Source& s : EmuImport::Detect()) import_source->addItem(QStringLiteral("%1 (%2)").arg(s.name, QDir::toNativeSeparators(s.dir)), s.dir);
    if (import_source->count() == 0) import_source->addItem(tr("No emulator found: use Choose emulator folder..."), QString());
    connect(import_source, &QComboBox::activated, this, [this] { scanSource(); });
    connect(import_browse, &QPushButton::clicked, this, [this] { chooseSourceFolder(); });
    connect(import_button, &QPushButton::clicked, this, [this] { runImport(); });
    connect(import_cancel, &QPushButton::clicked, this, [this] {
        cancel = true;
        import_status->setText(tr("Cancelling…"));
    });
    scanSource();
}

void StoragePage::chooseSourceFolder() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("The emulator's data folder (holds nand, keys and load)"));
    if (dir.isEmpty()) return;
    const QString shown = QStringLiteral("%1 (%2)").arg(QFileInfo(dir).fileName(), QDir::toNativeSeparators(dir));
    int i = import_source->findData(dir);
    if (i < 0) {
        import_source->addItem(shown, dir);
        i = import_source->count() - 1;
    }
    if (import_source->itemData(0).toString().isEmpty()) import_source->removeItem(0); // the "none found" placeholder
    import_source->setCurrentIndex(import_source->findData(dir));
    scanSource();
}

void StoragePage::scanSource() {
    const QString dir = import_source->currentData().toString();
    for (auto* c : {import_keys, import_firmware, import_mods, import_save, import_game}) {
        c->hide();
        c->setChecked(false);
    }
    found = {};
    games = {};
    if (dir.isEmpty()) {
        import_status->setText(tr("Nothing selected."));
        refreshImportButtons();
        return;
    }
    import_status->setText(tr("Looking in %1…").arg(QDir::toNativeSeparators(dir)));
    scanning = true;
    refreshImportButtons();
    if (scanner.joinable()) scanner.join();
    scanner = std::thread([this, dir] {
        EmuImport::Found f = EmuImport::Scan({QFileInfo(dir).fileName(), dir});
        // The game files among the candidates: the exporter reads title id and version (with the emulator's own keys).
        EmuImport::GameFiles g;
        const QString exporter = BuilderPaths::Detect().exporter;
        if (!f.gameCandidates.isEmpty() && !exporter.isEmpty() && !f.keys.isEmpty() && !stop) {
            g = EmuImport::Classify(f.gameCandidates, [&](const QString& path) {
                if (stop) return EmuImport::Kind::None;
                const NspInfo info = ReadNspInfo(exporter, path, f.keys, 60000);
                if (!info.error.isEmpty()) return EmuImport::Kind::None;
                if (ValidateBase(info).isEmpty()) return EmuImport::Kind::Base;
                if (ValidateUpdate(info).isEmpty()) return EmuImport::Kind::Update;
                if ((info.titleId >> 12) == ((EmuImport::kTitleId >> 12) + 1)) return EmuImport::Kind::Dlc; // 0100152000023xxx
                return EmuImport::Kind::None;
            });
        }
        QMetaObject::invokeMethod(this, [this, f, g, dir] {
            if (stop || import_source->currentData().toString() != dir) return; // the choice changed meanwhile
            found = f;
            games = g;
            scanning = false;
            const auto set = [](QCheckBox* c, bool show, const QString& text) {
                c->setVisible(show);
                c->setChecked(show);
                c->setText(text);
            };
            set(import_keys, !f.keys.isEmpty(), tr("Keys (prod.keys%1)").arg(f.titleKeys.isEmpty() ? QString() : tr(" and title.keys")));
            set(import_firmware, !f.firmwareDir.isEmpty(), tr("Firmware (%1 files, %2)").arg(f.firmwareFiles).arg(Gb(f.firmwareBytes)));
            set(import_mods, !f.modsDir.isEmpty(), tr("Mods for Mario Kart 8 Deluxe (%1 mods, %2)").arg(f.modNames.size()).arg(Gb(f.modsBytes)));
            set(import_save, !f.saveDir.isEmpty(), tr("Your Mario Kart 8 Deluxe save (last played %1)").arg(QLocale().toString(f.saveTime, QLocale::ShortFormat)));
            QString game_text = tr("Game files: ");
            QStringList parts;
            if (!g.base.isEmpty()) parts << tr("the game (%1)").arg(Gb(QFileInfo(g.base).size()));
            if (!g.update.isEmpty()) parts << tr("the update (%1)").arg(Gb(QFileInfo(g.update).size()));
            if (!g.dlc.isEmpty()) parts << tr("%n DLC file(s)", "", static_cast<int>(g.dlc.size()));
            set(import_game, !parts.isEmpty(), game_text + parts.join(tr(", ")) + tr(" (copied: needs the same space again)"));
            const bool any = import_keys->isVisible() || import_firmware->isVisible() || import_mods->isVisible() || import_save->isVisible() || import_game->isVisible();
            import_status->setText(any ? QString() : tr("Nothing for Mario Kart 8 Deluxe was found in that folder."));
            if (f.gameDirs.isEmpty()) import_status->setText((any ? QString() : import_status->text() + QLatin1Char(' ')) + tr("No game folder is listed in that emulator's settings: add the game files on the Setup page."));
            else if (f.gameCandidates.isEmpty())
                import_status->setText((any ? QString() : import_status->text() + QLatin1Char(' ')) +
                                       tr("No Mario Kart 8 Deluxe .nsp file was found in that emulator's game folders (files are recognised by a name with \"Mario Kart\", \"MK8\" or the title id). Add them on the Setup page."));
            refreshImportButtons();
        }, Qt::QueuedConnection);
    });
}

void StoragePage::refreshImportButtons() {
    const bool free = !locked && !moving && !importing;
    const bool any = import_keys->isChecked() || import_firmware->isChecked() || import_mods->isChecked() || import_save->isChecked() || import_game->isChecked();
    import_source->setEnabled(free);
    import_browse->setEnabled(free);
    import_button->setEnabled(free && !scanning && any);
    import_cancel->setVisible(importing);
}

void StoragePage::runImport() {
    if (locked || importing || moving || (busy && busy())) {
        import_status->setText(tr("Something is using the files (the game, a build or a mod import). Try again when it is done."));
        return;
    }
    const bool do_keys = import_keys->isChecked(), do_fw = import_firmware->isChecked(), do_mods = import_mods->isChecked(),
               do_save = import_save->isChecked(), do_game = import_game->isChecked();
    if (do_save && QFileInfo(layout.dataRoot + "/saves/userdata.dat").isFile() &&
        QMessageBox::question(this, tr("Replace your save?"),
                              tr("You already have a Mario Kart 8 Deluxe save here. Importing replaces it with the one from %1 (yours is kept as a backup next to it). Continue?")
                                  .arg(found.source.name)) != QMessageBox::Yes)
        return;
    if (importer.joinable()) importer.join();
    cancel = false;
    importing = true;
    import_bar->setValue(0);
    import_bar->show();
    refreshImportButtons();
    const EmuImport::Found f = found;
    const EmuImport::GameFiles g = games;
    const DataLayout to = layout;
    importer = std::thread([this, f, g, to, do_keys, do_fw, do_mods, do_save, do_game] {
        QStringList done;
        QString error;
        const auto progress = [this](qint64 d, qint64 total, const QString& what) {
            static thread_local std::chrono::steady_clock::time_point last;
            const auto now = std::chrono::steady_clock::now();
            if (now - last < std::chrono::milliseconds(150) && d < total) return;
            last = now;
            QMetaObject::invokeMethod(this, [this, d, total, what] {
                if (!importing || cancel) return;
                import_bar->setValue(total > 0 ? static_cast<int>(d * 1000 / total) : 0);
                import_status->setText(total > 1'000'000 ? tr("%1 of %2: %3").arg(Gb(d), Gb(total), what) : tr("%1 of %2: %3").arg(d).arg(total).arg(what));
            }, Qt::QueuedConnection);
        };
        const auto step = [&](bool wanted, const QString& label, const std::function<QString()>& work) {
            if (!wanted || !error.isEmpty() || cancel) return;
            const QString e = work();
            if (e.isEmpty()) done << label;
            else error = label + QStringLiteral(": ") + e;
        };
        step(do_keys, tr("keys"), [&] { return EmuImport::ImportKeys(f, to); });
        step(do_fw, tr("firmware"), [&] { return EmuImport::ImportFirmware(f, to, progress, &cancel); });
        int mods_imported = 0;
        step(do_mods, tr("mods"), [&] {
            const QString e = EmuImport::ImportMods(f, to, &mods_imported, progress, &cancel);
            return e;
        });
        step(do_save, tr("save"), [&] { return EmuImport::ImportSave(f, to); });
        step(do_game, tr("game files"), [&] {
            struct Job { QString from, to; };
            QList<Job> jobs;
            if (!g.base.isEmpty()) jobs.append({g.base, to.base()});
            if (!g.update.isEmpty()) jobs.append({g.update, to.update()});
            for (const QString& d : g.dlc) jobs.append({d, to.dlcDir() + "/" + QFileInfo(d).fileName()});
            for (const Job& j : jobs) {
                const QString e = EmuImport::CopyBig(j.from, j.to, progress, &cancel);
                if (!e.isEmpty()) return e;
            }
            return QString();
        });
        const bool cancelled = cancel;
        QMetaObject::invokeMethod(this, [this, error, done, do_game, do_mods, cancelled] {
            importFinished(cancelled && error.isEmpty() ? tr("Cancelled.") : error, done, do_game, do_mods);
        }, Qt::QueuedConnection);
    });
}

void StoragePage::importFinished(const QString& error, const QStringList& done, bool game, bool mods) {
    if (importer.joinable()) importer.join();
    importing = false;
    import_bar->hide();
    refreshImportButtons();
    if (!error.isEmpty()) import_status->setText((done.isEmpty() ? QString() : tr("Copied: %1. ").arg(done.join(tr(", ")))) + error);
    else import_status->setText(tr("Copied: %1. Your emulator's files were not changed.").arg(done.join(tr(", "))) +
                                (game ? tr(" Go to the Setup page to build the game.") : QString()));
    emit importedFiles(game && !done.isEmpty(), mods && !done.isEmpty());
}
