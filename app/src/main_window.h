// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMainWindow>
#include <QProcess>

#include "discord_presence.h"
#include "plugin_migrate.h"
#include "plugin_tab.h"
#include "game_package.h"
#include <atomic>
#include <functional>

#include "ini_file.h"
#include "mod_addon.h"
#include "overlay_settings.h"

class ControllerMapper;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableWidget;

class QTabWidget;
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    void showTab(const QString& title_part); ///< development: bring a tab to the front by (part of) its title
    explicit MainWindow(QWidget* parent = nullptr);
    /// Starts the game with the saved settings without showing this window; the app quits with the game's exit code. False
    /// (after telling the user why) when the game cannot start.
    bool launchWithoutWindow();
    /// -f / --fullscreen on the command line: this run starts the game fullscreen whatever the saved setting says.
    void forceFullscreen() { force_fullscreen = true; }
    ~MainWindow() override;

    /// More than CTGP's "Make missing course pictures" (also --course-pictures, ask = false: no questions, messages on stderr). Returns
    /// 1 when the job started (importFinished follows), 0 when there was nothing to do, -1 when it could not start.
    int makeCoursePictures(bool ask = true);

signals:
    void importProgress(int done, int total, const QString& name);
    void importFinished(bool ok, const QString& error);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QWidget* buildPlayTab();
    QWidget* buildGraphicsTab();
    void createConfigWidgets(QWidget* parent);
    QWidget* buildModsTab();
    QWidget* buildPluginsTab();
    QWidget* buildControllersTab();
    QWidget* buildMiiTab();
    QWidget* buildDlcBox();

    void reloadPackage();
    void loadSettings();
    bool saveSettings();
    void applySettingsNow();
    void connectAutoSave();
    void refreshDlc();
    void refreshControllers();
    void loadOverlay();
    void setupDlss();
    void saveOverlay();
    /// The rows the in-game menu shares with the Play and Graphics tabs (output resolution, graphics quality, speed limit).
    void loadSharedRows();
    void saveSharedRow(const QString& key, int value);
    void refreshMods();
    void refreshPluginTabs();
    QList<QWidget*> plugin_tabs;
    void syncTextMerge();
    bool moreCtgpEnabled() const;
    bool syncMorePlugin(); ///< true = the character icons are being made in the background (Play waits)
    /// The aspect the UI layouts are made for: the Aspect ratio row's ultrawide choice (width / height), 0 for 16:9 and the stretched ones.
    double wantedUiAspect() const;
    void importCtgp();
    void updateCtgpData();
    /// Draws the pictures of the kart entries `slugs` (More than CTGP Karts page) in the background; the plugin tab is rebuilt after.
    void makeKartPictures(const QString& config_dir, const QStringList& slugs);
    void runImport(const std::function<bool(QString*, const std::function<bool(int, int, const QString&)>&)>& job);
    void launch();
    void packageAppImage();
    QProcessEnvironment launchEnvironment() const;
    void appendLog(const QString& text);

    GamePackage package;
    IniFile config;
    QProcess game;

    // Play
    QLineEdit* root_edit = nullptr;
    QLineEdit* home_edit = nullptr;
    QLabel* status_label = nullptr;
    QComboBox* window_combo = nullptr; ///< Window / borderless / exclusive fullscreen (QSettings window_mode)
    bool force_fullscreen = false;
    bool headless = false;          ///< --nolauncher: no window, no questions; the game starts on its own once mod merging is done
    bool start_after_merge = false; ///< headless: launch() again when the running merge finishes
    int merges_this_start = 0;      ///< merges run since the last start (at most two: texts, then menus; never loop)
    QCheckBox* nvn_capture_check = nullptr;
    QComboBox* native_res_combo = nullptr;
    QComboBox* pin_combo = nullptr;
    QComboBox* audio_combo = nullptr;
    QCheckBox* discord_check = nullptr;
    QLineEdit* discord_id_edit = nullptr;
    DiscordPresence* discord = nullptr;
    QTimer* status_timer = nullptr;
    QString status_file;
    int status_seq = -1;
    qint64 game_started = 0;
    void pollGameStatus();
    QComboBox* language_combo = nullptr;
    QPushButton* play_button = nullptr;
    QPushButton* stop_button = nullptr;
    QPushButton* appimage_button = nullptr;
    QProgressBar* appimage_progress = nullptr;
    class Updater* updater = nullptr;
    class SetupPage* setup_page = nullptr;
    class MultiplayerPage* multiplayer_page = nullptr;
    class AchievementsPage* achievements_page = nullptr;
    class PluginsPage* plugins_page = nullptr;
    void refreshAchievements(bool announce);
    class StoragePage* storage_page = nullptr;
    QPlainTextEdit* log_view = nullptr;
    // Display
    QComboBox* resolution_combo = nullptr;
    QComboBox* aspect_combo = nullptr;
    QComboBox* filter_combo = nullptr;
    QComboBox* aa_combo = nullptr;
    QComboBox* vsync_combo = nullptr;
    QComboBox* fullscreen_mode_combo = nullptr;
    QComboBox* docked_combo = nullptr;
    QSpinBox* fsr_sharpness_spin = nullptr;
    QWidget* graphics_page = nullptr;
    bool loading_settings = false;
    // Frame rate
    QCheckBox* limit_check = nullptr;
    QSpinBox* limit_spin = nullptr;
    // Enhancements (the in-game overlay's settings file)
    OverlaySettings overlay;
    QComboBox* upscaler_combo = nullptr;
    QPushButton* dlss_button = nullptr;
    QComboBox* scale_combo = nullptr;
    QComboBox* sharpness_combo = nullptr;
    QComboBox* framegen_combo = nullptr;
    QCheckBox* jitter_check = nullptr;
    QCheckBox* hdr_check = nullptr;
    QComboBox* hdr_paper_combo = nullptr;
    QComboBox* hdr_peak_combo = nullptr;
    QComboBox* hdr_highlights_combo = nullptr;
    QComboBox* hdr_colour_combo = nullptr;
    QComboBox* present_combo = nullptr;
    QCheckBox* fps_check = nullptr;
    QCheckBox* ultra_check = nullptr;       ///< Graphics tab: Ultra quality (overlay key `ultra`)
    QCheckBox* hires_check = nullptr;       ///< Graphics tab: the high-resolution models mod on/off
    QPushButton* hires_import_button = nullptr;
    QLabel* hires_label = nullptr;
    void refreshHiRes();
    void importHiRes();
    QStringList upscaler_ids;
    QStringList framegen_ids;
    QCheckBox* malloc_check = nullptr;
    // Mods
    QListWidget* mods_list = nullptr;
    QLabel* mod_details = nullptr;
    QPushButton* mod_import_button = nullptr;
    QPushButton* mod_add_folder_button = nullptr;
    QPushButton* mod_add_zip_button = nullptr;
    QList<ModAddon::ModEntry> mod_entries;
    QPushButton* mod_toggle_button = nullptr;   ///< "Enable" (the selected mods that are off)
    QPushButton* mod_disable_button = nullptr;  ///< "Disable" (the selected mods that are on)
    QPushButton* mod_remove_button = nullptr;
    QPushButton* mod_recomp_button = nullptr;
    QPushButton* mod_data_button = nullptr;
    QPushButton* mod_move_in_button = nullptr;  ///< "Move to More than CTGP" (shown when the plugin is installed)
    QPushButton* mod_move_out_button = nullptr; ///< "Move from More than CTGP..."
    bool moreCtgpInstalled() const;
    void moveModsFromPlugin();
    void moveEntriesFromPlugin(const QList<PluginMigrate::Entry>& entries);
    QList<int> selectedModRows() const; ///< Mods list rows selected, in order (0 = CTGP DX)
    QProgressBar* mod_progress = nullptr;
    std::atomic<bool> import_cancel{false};
    bool importing = false;
    ModAddon::PackInfo mod_info;
    // Controllers / DLC
    ControllerMapper* controller_mapper = nullptr;
    QListWidget* dlc_list = nullptr;
    class MiiEditor* mii_editor = nullptr;
    QTabWidget* tabs = nullptr;
    QComboBox* wide_combo = nullptr;
};
