// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's Storage tab: where the big files are, how big they are, and moving them to another drive (an SD card).
#pragma once

#include <QWidget>
#include <atomic>
#include <functional>
#include <thread>

#include "emu_import.h"
#include "setup_paths.h"

class QComboBox;
class QVBoxLayout;
class QLabel;
class QProgressBar;
class QPushButton;

class StoragePage : public QWidget {
    Q_OBJECT
public:
    explicit StoragePage(QWidget* parent = nullptr);
    ~StoragePage() override;

    void setLocked(bool locked); ///< while the game runs or is being built
    bool isMoving() const { return moving; }
    /// Asked right before anything is changed: something else uses the files (the game, a build, a mod import).
    void setBusyCheck(std::function<bool()> check) { busy = std::move(check); }

signals:
    void movingChanged(bool moving); ///< nothing else may use the files meanwhile
    /// Files were brought in from another emulator: the Setup page and the mod list should look again.
    void importedFiles(bool game, bool mods);

protected:
    void showEvent(QShowEvent* e) override;

private:
    void refreshDrives();
    void measure();
    void chooseFolder();
    QString target() const; ///< the folder picked ("" = the standard folders)
    void targetChanged();
    void move();
    void useWithoutMoving();
    QString commit(const DataLayout& to, const QString& folder) const;
    void finish(const QString& error, const QString& leftover);
    void refreshButtons();

    // Bringing in files from another emulator (Eden, yuzu, ...): copies only.
    void buildImportBox(QVBoxLayout* top);
    void buildSaveBox(QVBoxLayout* top);
    void changeSaveFolder(const QString& to); ///< "" = back to the default <data root>/saves
    void refreshSaveBox();
    void scanSource();
    void chooseSourceFolder();
    void runImport();
    void importFinished(const QString& error, const QStringList& done, bool game, bool mods);
    void refreshImportButtons();

    std::function<bool()> busy;
    DataLayout layout;
    QString current; ///< the chosen folder now ("" = standard)
    QString custom;  ///< a folder from "Choose folder..."
    QLabel *where = nullptr, *sizes = nullptr, *note = nullptr, *status = nullptr;
    QComboBox* drives = nullptr;
    QPushButton *folder_button = nullptr, *move_button = nullptr, *use_button = nullptr, *cancel_button = nullptr;
    QProgressBar* bar = nullptr;
    class QGroupBox* import_box = nullptr;
    QComboBox* import_source = nullptr;
    class QCheckBox *import_keys = nullptr, *import_firmware = nullptr, *import_mods = nullptr, *import_save = nullptr, *import_game = nullptr;
    QPushButton *import_browse = nullptr, *import_button = nullptr, *import_cancel = nullptr;
    QLabel* import_status = nullptr;
    QLabel* save_where = nullptr;
    QPushButton *save_choose = nullptr, *save_reset = nullptr;
    QProgressBar* import_bar = nullptr;
    EmuImport::Found found;
    EmuImport::GameFiles games;
    std::thread measurer, mover, importer, scanner;
    bool importing = false, scanning = false;
    std::atomic<bool> stop{false}, cancel{false};
    bool measured = false, locked = false, moving = false, target_ok = false, target_used = false;
};
