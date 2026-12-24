// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher_chrome.h"
#include "main_window.h"
#include "kart_mod.h"
#include "kart_picture.h"
#ifndef KARTRECOMP_DISCORD_APP_ID
#define KARTRECOMP_DISCORD_APP_ID ""
#endif
#include "achievements_page.h"
#include "plugins_page.h"
#include "game_status.h"
#include "plugin.h"
#include "plugin_migrate.h"
#include "course_photo.h"
#include "more_cups.h"
#include "cup_icon.h"
#include "char_mod.h"
#include "track_mod.h"
#include <QSaveFile>
#include <cstdio>
#include "setup_validate.h"

#include <algorithm>
#include <cmath>
#include <QJsonObject>
#include <QJsonDocument>
#include <QGuiApplication>
#include <QScreen>
#include "multiplayer_page.h"
#include "controller_mapper.h"
#include "mii_editor.h"

#include <QDesktopServices>
#include <QUrl>

#include "ctgp_ceremony.h"
#include "ctgp_convert.h"
#include "setup_page.h"
#include "storage_page.h"
#include "updater.h"

#include <QThread>
#include <QTimer>

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QCoreApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QInputDialog>
#include <QHBoxLayout>
#include <QDateTime>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QElapsedTimer>
#include <QThread>
#include <QPushButton>
#include <QFrame>
#include <QGroupBox>
#include <QToolButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
bool DumpVanillaTrophy(const QString& exe, const QString& workDir, const QStringList& args, QProcessEnvironment env, const QString& dir, QString* error);

// Values are suyu's enum indices (src/common/settings_enums.h), in enum order.
// The picture sizes the emulated GPU's multipliers stand for (1x = 1080p docked), listed as pixels instead of multiples.
const QStringList kResolutions{"480 x 270",   "960 x 540",   "1440 x 810",  "1920 x 1080 (1080p)", "2400 x 1350",   "2880 x 1620", "3840 x 2160 (4K)",
                               "5760 x 3240", "7680 x 4320", "9600 x 5400", "11520 x 6480",        "13440 x 7560", "15360 x 8640"};
const QStringList kAspects{"16:9", "4:3", "21:9", "16:10", "32:9", "Stretch to window"};
const QStringList kFilters{"Nearest", "Bilinear", "Bicubic", "Gaussian", "Lanczos", "ScaleForce",
                           "AMD FSR", "Area", "Zero-tangent", "B-spline", "Mitchell", "Spline-1",
                           "MMPX", "SGSR", "SGSR edge"};
const QStringList kAntiAliasing{"None", "FXAA", "SMAA"};
const QStringList kVSync{"Off (immediate)", "Mailbox", "FIFO (vsync)", "FIFO relaxed"};
const QStringList kFullscreenModes{"Borderless window", "Exclusive"};
const QStringList kConsoleModes{"Low", "High"};

// Emulated console language. Index order is the suyu SDL `Language` enum, one-to-one with
// suyu's `available_language_codes` (the LanguageCode the console reports to the game at boot).
// The default (index 1, English US) matches suyu's own default when no config exists yet.
const QStringList kConsoleLanguages{
    "Japanese",
    "English (US)",
    "French",
    "German",
    "Italian",
    "Spanish (Spain)",
    "Chinese",
    "Korean",
    "Dutch",
    "Portuguese",
    "Russian",
    "Chinese (Taiwan, traditional)",
    "English (UK)",
    "French (Canada)",
    "Spanish (Latin America)",
    "Chinese (simplified)",
    "Chinese (traditional)",
    "Portuguese (Brazil)",
    "Polish",
    "Thai",
};

constexpr int kFsrFilterIndex = 6; // ScalingFilter::Fsr

const QString kRenderer = QStringLiteral("Renderer");
const QString kCore = QStringLiteral("Core");
const QString kSystem = QStringLiteral("System");
const QString kControls = QStringLiteral("Controls");

// Every tab scrolls instead of clipping: a tiled or small window must never cut a page off.
QWidget* scrolled(QWidget* page) {
    auto* area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setWidget(page);
    return area;
}

QComboBox* makeCombo(const QStringList& items) {
    auto* combo = new QComboBox;
    // The lists are plain English in the source; their translations sit in the MainWindow context (app/i18n).
    for (const QString& item : items) combo->addItem(QCoreApplication::translate("MainWindow", item.toUtf8().constData()));
    return combo;
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("KartRecomp"));
    resize(820, 600);

    // Each setting in one place: Setup (game files, build), Play, Storage (where the game is kept; file clean-up settings later),
    // Graphics (everything the in-game menu also has), Controllers, Mods (with DLC), Miis, Online play.
    tabs = new QTabWidget;
    tabs->setUsesScrollButtons(true);
    setup_page = new SetupPage;
    tabs->addTab(scrolled(setup_page), tr("Setup"));
    connect(setup_page, &SetupPage::playRequested, this, &MainWindow::launch); // one place starts the game
    tabs->addTab(scrolled(buildPlayTab()), tr("Play"));
    tabs->addTab(scrolled(storage_page = new StoragePage), tr("Storage")); // beside Setup and Play: a full device needs it first
    tabs->addTab(scrolled(buildGraphicsTab()), tr("Graphics"));
    tabs->addTab(scrolled(buildControllersTab()), tr("Controllers"));
    tabs->addTab(scrolled(buildModsTab()), tr("Mods"));
    tabs->addTab(buildPluginsTab(), tr("Plugins"));
    tabs->addTab(buildMiiTab(), tr("Miis"));
    tabs->addTab(scrolled(multiplayer_page = new MultiplayerPage), tr("Online play"));
    tabs->addTab(achievements_page = new AchievementsPage, tr("Achievements"));
    connect(tabs, &QTabWidget::currentChanged, this, [this](int i) {
        if (tabs->widget(i) == achievements_page) refreshAchievements(false);
    });
    connect(setup_page, &SetupPage::buildingChanged, storage_page, [this](bool building) { storage_page->setLocked(building || game.state() != QProcess::NotRunning); });
    storage_page->setBusyCheck([this] { return importing || setup_page->isBuilding() || game.state() != QProcess::NotRunning; });
    connect(storage_page, &StoragePage::importedFiles, this, [this](bool game_files, bool mods) {
        if (game_files) setup_page->refreshInstalled(); // the files are in the content folder now: the Setup page shows them
        if (mods) {
            refreshMods();
            syncTextMerge();
        }
    });
    connect(storage_page, &StoragePage::movingChanged, this, [this](bool moving) { // every other page reads or writes the files that move
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->widget(i) != tabs->currentWidget()) tabs->setTabEnabled(i, !moving);
    });
    setCentralWidget(LauncherChrome::Wrap(tabs)); // checker background, title row, sliding tab bar

    QSettings prefs;
    QString root = prefs.value(QStringLiteral("game_root")).toString();
    if (root.isEmpty()) {
        root = GamePackage::findDefaultRoot();
    }
    // No game folder anywhere (an installed launcher, the AppImage, a fresh Windows folder): the data lives in the XDG folders and the
    // game is the prebuilt engine plus the modules the Setup page builds. A developer checkout keeps its game folder.
#ifdef Q_OS_WIN
    // Windows has no game-folder build: the download is always the engine plus the modules the Setup page builds. A folder
    // remembered from an older launcher (or picked on the Play tab) made Play look for <folder>\mk8d.exe, which never exists,
    // and say "Cannot start" after a successful build. Only a folder that really holds that executable keeps the old mode.
    if (!root.isEmpty() && !QFileInfo(GamePackage(root).executable()).isFile()) root.clear();
#endif
    // The AppImage is always the installed game: a game folder remembered by a developer launcher (same settings file) made it
    // start that folder's old binary instead of the user's built game.
    if (!qEnvironmentVariableIsEmpty("APPIMAGE")) root.clear();
    if (root.isEmpty() || !qEnvironmentVariableIsEmpty("KARTRECOMP_INSTALLED")) {
        const BuilderPaths builder = BuilderPaths::Detect();
        package = GamePackage::Installed(DataLayout::Default(), DataLayout::ConfigRoot(), builder.engine, builder.engineVersion);
        root = package.root();
    }
    QString home = prefs.value(QStringLiteral("suyu_home")).toString();
    if (home.isEmpty()) {
        home = GamePackage::findDefaultSuyuHome(root);
    }
    root_edit->setText(root);
    home_edit->setText(home);
    if (package.isInstalled()) {
        // Nothing to browse for: the folders are fixed, the Setup page picks the user's files.
        root_edit->setReadOnly(true);
        home_edit->setReadOnly(true);
        home_edit->setText(tr("(set on the Setup page)"));
        tabs->setCurrentIndex(IsBuilt(DataLayout::Default(), BuilderPaths::Detect().engineVersion) ? 1 : 0);
        connect(setup_page, &SetupPage::builtChanged, this, [this] { reloadPackage(); });
    }
    reloadPackage();
    connectAutoSave();

    // Updates from the project's GitHub releases: checked at start-up at most once a day, or with the button on the Play tab.
    updater = new Updater(this);
    connect(updater, &Updater::log, this, [this](const QString& line) { log_view->appendPlainText(line); });
    // Under RecompLauncher (it sets RECOMPLAUNCHER=1) the launcher installs and updates the game: no self-update here.
    const bool under_recomplauncher = qEnvironmentVariable("RECOMPLAUNCHER") == QLatin1String("1");
    if (!under_recomplauncher) QTimer::singleShot(1500, this, [this] { updater->check(true); });

    connect(&game, &QProcess::readyReadStandardOutput, this, [this] {
        appendLog(QString::fromUtf8(game.readAllStandardOutput()));
    });
    connect(&game, &QProcess::stateChanged, this, [this](QProcess::ProcessState state) {
        const bool running = state != QProcess::NotRunning;
        setup_page->setGameRunning(running);
        play_button->setEnabled(!running);
        stop_button->setEnabled(running);
        // The game rewrites its whole config on exit, so edits made while it runs would
        // be lost. Lock them, then re-read whatever the game saved.
        graphics_page->setEnabled(!running);
        mii_editor->setLocked(running);
        controller_mapper->setLocked(running);
        storage_page->setLocked(running || setup_page->isBuilding());
        refreshMods();
        if (!running) {
            status_timer->stop();
            discord->clear();
            QFile::remove(status_file);
            refreshControllers();
            loadSettings();
            loadOverlay();
            refreshAchievements(true);
        }
    });
    connect(&game, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        QString summary = tr("Game exited (code %1).").arg(code);
        if (code == 4 || code == 5) summary += QLatin1Char(' ') + tr("The built game does not match this engine, or is missing: build it again on the Setup page.");
        QFile report(package.coverageReport());
        if (report.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const auto& line : QString::fromUtf8(report.readAll()).split(QLatin1Char('\n'))) {
                if (line.contains(QLatin1String("static -> JIT")) ||
                    line.contains(QLatin1String("blocks per transition"))) {
                    summary += QLatin1Char('\n') + line.trimmed();
                }
            }
        }
        appendLog(summary + QLatin1Char('\n'));
        status_label->setText(summary);
    });
}

// The engine's status file (the course being raced) -> Discord presence.
void MainWindow::pollGameStatus() {
    if (game.state() == QProcess::NotRunning) return;
    GameStatus::State state;
    if (QFile f(status_file); f.open(QIODevice::ReadOnly)) state = GameStatus::Parse(f.readAll());
    if (!discord_check->isChecked()) return;
    discord->setApplicationId(discord_id_edit->text());
    if (state.valid && state.seq == status_seq && discord->connected()) return; // nothing new
    if (state.valid) status_seq = state.seq;
    else state.valid = true; // no file yet: the title screen / menus
    discord->update(state, game_started);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (setup_page->isBuilding()) {
        const auto answer = QMessageBox::question(this, tr("Build running"),
            tr("The game is still being built. Stop the build and close? (Building again resumes where it stopped.)"));
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        setup_page->stopAndWait();
    }
    if (storage_page->isMoving()) {
        QMessageBox::information(this, tr("Storage"), tr("The game is being moved. Wait until it is done, or cancel it on the Storage tab."));
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

MainWindow::~MainWindow() {
    if (game.state() != QProcess::NotRunning) {
        game.terminate();
        game.waitForFinished(5000);
    }
}

QWidget* MainWindow::buildPlayTab() {
    auto* page = new QWidget;
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    // Shape of the picture. 0-4: the game drawn in that shape (KARTRECOMP_ASPECT; the game's own cameras get the shape through tuning
    // points, see docs/dev/NATIVE_ENGINE.md, and the launcher makes UI layouts for it, aspect_ui.h), so nothing is stretched; 16:10 keeps
    // the 16:9 width and shows more above and below, and so does 4:3 (index 5; both are kept as the config's aspect_ratio). 6: the
    // 16:9 picture stretched to the window.
    wide_combo = makeCombo({tr("16:9 (standard)"), tr("Match the screen"), tr("21:9 (ultrawide)"), tr("32:9 (super ultrawide)"),
                            tr("16:10 (Steam Deck)"), tr("4:3"), tr("Stretch to window")});
    wide_combo->setToolTip(tr("4:3, 16:10, 21:9, 32:9 and matching the screen: the game is drawn in that shape, not stretched, and "
                              "the menus and HUD are laid out for it (made from your game's files when you choose it). Needs a game "
                              "built with this version (Setup, Build): an older build stays 16:9. Stretch stretches the 16:9 "
                              "picture."));
    wide_combo->setCurrentIndex(QSettings().value(QStringLiteral("ultrawide"), 0).toInt());
    connect(wide_combo, &QComboBox::currentIndexChanged, this, [this](int i) {
        QSettings().setValue(QStringLiteral("ultrawide"), i <= 3 ? i : 0);
        // The config's fit-to-window value (Settings::AspectRatio: 16:9, 4:3, 21:9, 16:10, 32:9, Stretch); saved with the config.
        if (aspect_combo) aspect_combo->setCurrentIndex(i == 4 ? 3 : i == 5 ? 1 : i == 6 ? 5 : 0);
        syncTextMerge(); // makes (or removes) the UI layouts for the new shape
    });
    form->addRow(tr("Aspect ratio:"), wide_combo);

    native_res_combo = makeCombo({tr("720p"), tr("1080p"), tr("1440p"), tr("4K (2160p)")});
    native_res_combo->setToolTip(
        tr("The size of the final picture, the HUD included. The 3D scene can be drawn smaller and upscaled (Graphics tab)."));
    native_res_combo->setCurrentIndex(QSettings().value(QStringLiteral("native_output_resolution"), 2).toInt());
    connect(native_res_combo, &QComboBox::currentIndexChanged, this,
            [](int index) { QSettings().setValue(QStringLiteral("native_output_resolution"), index); });
    form->addRow(tr("Resolution:"), native_res_combo);

    // One row for the window: the old Fullscreen check box (not remembered) and the Display tab's fullscreen mode.
    window_combo = makeCombo({tr("Window"), tr("Fullscreen (borderless)"), tr("Fullscreen (exclusive)")});
    window_combo->setCurrentIndex(qBound(0, QSettings().value(QStringLiteral("window_mode"), 0).toInt(), 2));
    connect(window_combo, &QComboBox::currentIndexChanged, this, [this](int i) {
        QSettings().setValue(QStringLiteral("window_mode"), i);
        if (i > 0 && fullscreen_mode_combo) fullscreen_mode_combo->setCurrentIndex(i == 2 ? 1 : 0); // saved with the config
    });
    form->addRow(tr("Window:"), window_combo);

    language_combo = makeCombo(kConsoleLanguages);
    language_combo->setCurrentIndex(1); // English (US) until the config says otherwise: a save before loadSettings must not write Japanese
    language_combo->setToolTip(
        tr("The language the game runs in. It can also be changed in game, which overrides this. Not every text is translated, "
           "so another language can still fall back to English in places."));
    form->addRow(tr("Game language:"), language_combo);

    audio_combo = makeCombo({tr("Stereo"), tr("5.1 surround")});
    audio_combo->setToolTip(tr("5.1: the game mixes for six speakers, as a console set to 5.1 does. With fewer speakers the system mixes "
                               "it down, so it is safe to leave on."));
    audio_combo->setCurrentIndex(QSettings().value(QStringLiteral("audio_surround"), false).toBool() ? 1 : 0);
    connect(audio_combo, &QComboBox::currentIndexChanged, this, [](int index) { QSettings().setValue(QStringLiteral("audio_surround"), index == 1); });
    form->addRow(tr("Audio:"), audio_combo);

    // Discord Rich Presence: shows the course being raced. It talks only to the Discord app on this computer.
    discord = new DiscordPresence(this);
    discord_check = new QCheckBox(tr("Show what I'm playing on Discord"));
    discord_check->setToolTip(tr("Discord Rich Presence: your Discord status shows the course you race on and for how long. The launcher talks "
                                 "only to the Discord app running on this computer."));
    discord_check->setChecked(QSettings().value(QStringLiteral("discord_presence"), false).toBool());
    // The app's own Discord application is built in; the ID box shows only for a build without one (a stored ID still wins).
    const QString built_in_id = QStringLiteral(KARTRECOMP_DISCORD_APP_ID);
    const QString stored_id = QSettings().value(QStringLiteral("discord_app_id")).toString().trimmed();
    discord_id_edit = new QLineEdit(stored_id.isEmpty() ? built_in_id : stored_id, this);
    discord_id_edit->setPlaceholderText(tr("Discord application ID (from discord.com/developers)"));
    discord_id_edit->setToolTip(tr("The application whose name Discord shows (\"Playing ...\"). Create one at discord.com/developers/applications, "
                                   "upload a picture named kartrecomp under Rich Presence > Art Assets, and paste its Application ID here."));
    const bool ask_id = built_in_id.isEmpty() || (!stored_id.isEmpty() && stored_id != built_in_id); // an own ID stays changeable
    discord_id_edit->setVisible(ask_id && discord_check->isChecked());
    connect(discord_check, &QCheckBox::toggled, this, [this, ask_id](bool on) {
        QSettings().setValue(QStringLiteral("discord_presence"), on);
        discord_id_edit->setVisible(ask_id && on);
        if (!on) discord->clear();
    });
    connect(discord_id_edit, &QLineEdit::editingFinished, this, [this] { QSettings().setValue(QStringLiteral("discord_app_id"), discord_id_edit->text().trimmed()); });
    form->addRow(discord_check);
    if (ask_id) form->addRow(tr("Discord ID:"), discord_id_edit);
    status_timer = new QTimer(this);
    status_timer->setInterval(2000);
    connect(status_timer, &QTimer::timeout, this, &MainWindow::pollGameStatus);

    auto* ingame_note = new QLabel(tr("In game, F10 (or L3 + R3 on a controller) opens the settings menu; it shares its settings with "
                                      "this launcher."));
    ingame_note->setWordWrap(true);

    status_label = new QLabel;
    status_label->setWordWrap(true);
    play_button = new QPushButton(tr("Play"));
    play_button->setMinimumHeight(40);
    play_button->setMinimumWidth(140);
    stop_button = new QPushButton(tr("Stop"));
    stop_button->setEnabled(false);
    connect(play_button, &QPushButton::clicked, this, &MainWindow::launch);
    connect(stop_button, &QPushButton::clicked, this, [this] { game.terminate(); });
    auto* buttons = new QHBoxLayout;
    // The game's save and the Mii database live in plain folders of their own (<data root>/saves, <data root>/miis).
    auto* saves_button = new QPushButton(tr("Open saves folder"));
    saves_button->setToolTip(tr("Your game save (userdata.dat). Copy it to back it up."));
    connect(saves_button, &QPushButton::clicked, this, [this] {
        QDir().mkpath(package.savesDir());
        QDesktopServices::openUrl(QUrl::fromLocalFile(package.savesDir()));
    });
    buttons->addWidget(saves_button);
    auto* update_button = new QPushButton(tr("Check for updates"));
    connect(update_button, &QPushButton::clicked, this, [this] { updater->check(false); });
    buttons->addWidget(update_button);
    if (qEnvironmentVariable("RECOMPLAUNCHER") == QLatin1String("1")) { // RecompLauncher installs and updates the game
        update_button->setText(tr("RecompLauncher keeps this up to date"));
        update_button->setEnabled(false);
    }
    // Which releases the launcher offers: full releases only, or betas as well (they are tried by testers first and can be rough).
    auto* channel_combo = new QComboBox;
    channel_combo->addItem(tr("Updates: releases only"), QStringLiteral("release"));
    channel_combo->addItem(tr("Updates: releases and betas"), QStringLiteral("beta"));
    channel_combo->setToolTip(tr("Betas are test versions: they arrive earlier and may have bugs. Switching back to releases only keeps what you "
                                 "have; the launcher offers the next full release."));
    if (qEnvironmentVariable("RECOMPLAUNCHER") == QLatin1String("1")) channel_combo->setEnabled(false);
    channel_combo->setCurrentIndex(Updater::channel() == QLatin1String("beta") ? 1 : 0);
    connect(channel_combo, &QComboBox::currentIndexChanged, this, [this, channel_combo] {
        Updater::setChannel(channel_combo->currentData().toString());
        updater->check(false); // answers at once, so the choice is visible
    });
    buttons->addWidget(channel_combo);
    buttons->addStretch();
    buttons->addWidget(stop_button);

    // Advanced: folders, CPU and allocator options, developer tools. Folded away; the choices still apply when hidden.
    auto* advanced_toggle = new QToolButton;
    advanced_toggle->setText(tr("Advanced"));
    advanced_toggle->setCheckable(true);
    advanced_toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advanced_toggle->setArrowType(Qt::RightArrow);
    advanced_toggle->setAutoRaise(true);
    auto* advanced = new QWidget;
    advanced->hide();
    connect(advanced_toggle, &QToolButton::toggled, this, [advanced, advanced_toggle](bool on) {
        advanced->setVisible(on);
        advanced_toggle->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
    });
    auto* adv_form = new QFormLayout(advanced);
    adv_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const auto pathRow = [this](QLineEdit*& edit, const QString& title) {
        auto* row = new QHBoxLayout;
        edit = new QLineEdit;
        edit->setMinimumWidth(120);
        auto* browse = new QPushButton(tr("Browse…"));
        row->addWidget(edit, 1);
        row->addWidget(browse);
        connect(browse, &QPushButton::clicked, this, [this, edit, title] {
            const QString dir = QFileDialog::getExistingDirectory(this, title, edit->text());
            if (!dir.isEmpty()) {
                edit->setText(dir);
                reloadPackage();
            }
        });
        connect(edit, &QLineEdit::editingFinished, this, [this] { reloadPackage(); });
        return row;
    };
    adv_form->addRow(tr("Game folder:"), pathRow(root_edit, tr("Select your built game folder")));
    adv_form->addRow(tr("Keys + firmware:"), pathRow(home_edit, tr("Select the suyu data folder with your keys")));
#ifdef Q_OS_LINUX
    pin_combo = makeCombo({tr("Off (default)"), tr("On")});
    pin_combo->setToolTip(
        tr("Pins each of the game's main threads (and the renderer's) to its own CPU, so the caches stay warm. It helps a little in "
           "heavy moments. Leave it off if the CPU is busy with other programs. Needs 6 or more CPU threads."));
    pin_combo->setCurrentIndex(QSettings().value(QStringLiteral("pin_cpu_threads"), 0).toInt());
    pin_combo->setEnabled(QThread::idealThreadCount() >= 6);
    connect(pin_combo, &QComboBox::currentIndexChanged, this,
            [](int index) { QSettings().setValue(QStringLiteral("pin_cpu_threads"), index); });
    adv_form->addRow(tr("Pin CPU threads:"), pin_combo);
    malloc_check = new QCheckBox(tr("Faster memory allocator (tcmalloc, if installed)"));
    malloc_check->setToolTip(tr("Preloads gperftools' tcmalloc: worth several fps in split-screen races. Install the gperftools package "
                                "(libtcmalloc_minimal.so.4) to use it."));
    malloc_check->setChecked(QSettings().value(QStringLiteral("use_tcmalloc"), true).toBool());
    connect(malloc_check, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("use_tcmalloc"), on); });
    adv_form->addRow(malloc_check);
#endif
    nvn_capture_check = new QCheckBox(tr("Record graphics trace (developer, slower)"));
    nvn_capture_check->setToolTip(tr("Logs the game's NVN graphics calls to user/log (nvn_trace.txt, nvn_frames.csv and two-frame captures "
                                     "every 30 s)."));
    adv_form->addRow(nvn_capture_check);
#ifdef Q_OS_LINUX
    appimage_button = new QPushButton(tr("Package as AppImage…"));
    appimage_button->setToolTip(tr("Packs the game built on this PC into one AppImage for this PC (never share it: it contains the "
                                   "translated game code)."));
    connect(appimage_button, &QPushButton::clicked, this, &MainWindow::packageAppImage);
    adv_form->addRow(appimage_button);
#endif

    log_view = new QPlainTextEdit;
    log_view->setReadOnly(true);
    log_view->setMaximumBlockCount(2000);
    log_view->setMinimumHeight(120);

    auto* layout = new QVBoxLayout(page);
    // the Play button big and in the middle, the game's state under it
    LauncherChrome::MakePlayButton(play_button);
    layout->addSpacing(18);
    layout->addWidget(play_button, 0, Qt::AlignHCenter);
    status_label->setAlignment(Qt::AlignHCenter);
    layout->addWidget(status_label);
    layout->addSpacing(14);
    layout->addLayout(form);
    layout->addWidget(ingame_note);
    layout->addLayout(buttons);
    appimage_progress = new QProgressBar;
    appimage_progress->setRange(0, 3);
    appimage_progress->setFormat(tr("Packaging: step %v of %m"));
    appimage_progress->hide();
    layout->addWidget(appimage_progress);
    layout->addWidget(advanced_toggle);
    layout->addWidget(advanced);
    layout->addWidget(new QLabel(tr("Output:")));
    layout->addWidget(log_view, 1);
    createConfigWidgets(page);
    return page;
}

// Values of the game's config file (sdl2-config.ini) the launcher keeps as they are, plus the ones other rows drive. None is shown:
// the emulated GPU's settings (internal resolution, filter, its FSR sharpening, anti-aliasing) are unused; the fit-to-window aspect
// follows the Aspect ratio row, the fullscreen mode the Window row; VSync is the renderer's present mode (Graphics tab), the config's
// use_vsync is not read by the native renderer.
void MainWindow::createConfigWidgets(QWidget* parent) {
    resolution_combo = makeCombo(kResolutions);
    aspect_combo = makeCombo(kAspects);
    filter_combo = makeCombo(kFilters);
    aa_combo = makeCombo(kAntiAliasing);
    vsync_combo = makeCombo(kVSync);
    fullscreen_mode_combo = makeCombo(kFullscreenModes);
    fsr_sharpness_spin = new QSpinBox;
    fsr_sharpness_spin->setRange(0, 200);
    for (QWidget* w : {static_cast<QWidget*>(resolution_combo), static_cast<QWidget*>(aspect_combo), static_cast<QWidget*>(filter_combo),
                       static_cast<QWidget*>(aa_combo), static_cast<QWidget*>(vsync_combo), static_cast<QWidget*>(fullscreen_mode_combo),
                       static_cast<QWidget*>(fsr_sharpness_spin)}) {
        w->setParent(parent);
        w->hide();
    }
}

QWidget* MainWindow::buildControllersTab() {
    controller_mapper = new ControllerMapper;
    return controller_mapper;
}

QWidget* MainWindow::buildMiiTab() {
    mii_editor = new MiiEditor;
    return mii_editor;
}

// DLC (add-on content) from the player's own dump, on the Mods tab: data only, passed to the game with --content-dlc.
QWidget* MainWindow::buildDlcBox() {
    auto* page = new QGroupBox(tr("DLC"));
    auto* layout = new QVBoxLayout(page);
    auto* note = new QLabel(tr("Add-on content (NSP files) from your own dump, such as the Booster Course Pass. No rebuild is needed."));
    note->setWordWrap(true);
    dlc_list = new QListWidget;
    auto* add = new QPushButton(tr("Add DLC…"));
    auto* remove = new QPushButton(tr("Remove selected"));
    connect(add, &QPushButton::clicked, this, [this] {
        const auto files = QFileDialog::getOpenFileNames(this, tr("Add DLC"), {},
                                                         tr("NSP files (*.nsp)"));
        QDir().mkpath(package.dlcDir());
        for (const auto& f : files) {
            const QString target = QDir(package.dlcDir()).filePath(QFileInfo(f).fileName());
            // A hard link costs no space when the file is on the same drive; copy otherwise.
            if (!QFile::exists(target) && !QFile::link(f, target) && !QFile::copy(f, target)) {
                QMessageBox::warning(this, tr("DLC"), tr("Could not add %1").arg(f));
            }
        }
        refreshDlc();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        for (auto* item : dlc_list->selectedItems()) {
            QFile::remove(QDir(package.dlcDir()).filePath(item->text()));
        }
        refreshDlc();
    });
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch();
    layout->addWidget(note);
    dlc_list->setMaximumHeight(90);
    layout->addWidget(dlc_list);
    layout->addLayout(buttons);
    return page;
}

void MainWindow::reloadPackage() {
    if (!package.isInstalled()) {
        package.setRoot(root_edit->text().trimmed());
        package.setSuyuHome(home_edit->text().trimmed());
        QSettings prefs;
        prefs.setValue(QStringLiteral("game_root"), package.root());
        prefs.setValue(QStringLiteral("suyu_home"), package.suyuHome());
    }

    const QString problems = package.problems();
    status_label->setText(problems.isEmpty() ? tr("Ready.") : problems);
    play_button->setEnabled(problems.isEmpty() && game.state() == QProcess::NotRunning);
    ModAddon::SetConfigFile(package.configFile()); // the disabled-mods list lives in the game's config, wherever this layout keeps it
    loadSettings();
    refreshDlc();
    refreshControllers();
    loadOverlay();
    refreshMods();
    mii_editor->setPaths(package.miisDir(), package.nandMiiDatabase());
    mii_editor->setEngine(package.executable(), package.launchArguments(false), package.launchEnvironment(), package.workingDirectory(),
                          package.hasFirmware());
}

void MainWindow::loadSettings() {
    const QSignalBlocker guard(this);
    loading_settings = true;
    config.load(package.configFile());
    // Defaults match suyu's own when the game has not written a config yet.
    resolution_combo->setCurrentIndex(config.intValue(kRenderer, QStringLiteral("resolution_setup"), 3));
    aspect_combo->setCurrentIndex(config.intValue(kRenderer, QStringLiteral("aspect_ratio"), 0));
    filter_combo->setCurrentIndex(config.intValue(kRenderer, QStringLiteral("scaling_filter"), 1));
    aa_combo->setCurrentIndex(config.intValue(kRenderer, QStringLiteral("anti_aliasing"), 0));
    vsync_combo->setCurrentIndex(config.intValue(kRenderer, QStringLiteral("use_vsync"), 2));
    fullscreen_mode_combo->setCurrentIndex(
        config.intValue(kRenderer, QStringLiteral("fullscreen_mode"), 0));
    docked_combo->setCurrentIndex(config.intValue(kSystem, QStringLiteral("use_docked_mode"), 1));
    // Index order is suyu's `Language` enum / `available_language_codes`; default 1 = English (US), suyu's own default.
    language_combo->setCurrentIndex(config.intValue(kSystem, QStringLiteral("language_index"), 1));
    limit_check->setChecked(config.boolValue(kCore, QStringLiteral("use_speed_limit"), true));
    limit_spin->setValue(config.intValue(kCore, QStringLiteral("speed_limit"), 100));
    limit_spin->setEnabled(limit_check->isChecked());
    // Stored as the slider position: suyu's default is 25 (0 = off, 200 = maximum).
    fsr_sharpness_spin->setValue(config.intValue(kRenderer, QStringLiteral("fsr_sharpening_slider"), 25));
    fsr_sharpness_spin->setEnabled(filter_combo->currentIndex() == kFsrFilterIndex);
    // The Play tab's Aspect ratio row shows the one value: a stretched shape from the config, else the ultrawide choice. An old
    // config's 21:9 / 32:9 "fit in the window" (a stretched 16:9 picture) becomes the real ultrawide of that shape.
    if (wide_combo) {
        const QSignalBlocker block(wide_combo);
        const int fit = aspect_combo->currentIndex();
        int ultrawide = QSettings().value(QStringLiteral("ultrawide"), 0).toInt();
        if (fit == 2 || fit == 4) {
            ultrawide = fit == 2 ? 2 : 3;
            QSettings().setValue(QStringLiteral("ultrawide"), ultrawide);
            aspect_combo->setCurrentIndex(0);
        }
        wide_combo->setCurrentIndex(fit == 3 ? 4 : fit == 1 ? 5 : fit == 5 ? 6 : qBound(0, ultrawide, 3));
    }
    loading_settings = false;
}

bool MainWindow::saveSettings() {
    if (!config.isLoaded()) {
        return true; // first launch: nothing to edit yet, the game writes its defaults
    }
    config.setInt(kRenderer, QStringLiteral("resolution_setup"), resolution_combo->currentIndex());
    config.setInt(kRenderer, QStringLiteral("aspect_ratio"), aspect_combo->currentIndex());
    config.setInt(kRenderer, QStringLiteral("scaling_filter"), filter_combo->currentIndex());
    config.setInt(kRenderer, QStringLiteral("anti_aliasing"), aa_combo->currentIndex());
    config.setInt(kRenderer, QStringLiteral("use_vsync"), vsync_combo->currentIndex());
    config.setInt(kRenderer, QStringLiteral("fullscreen_mode"), fullscreen_mode_combo->currentIndex());
    config.setInt(kSystem, QStringLiteral("use_docked_mode"), docked_combo->currentIndex());
    // Read by the engine at every boot (ISettingsServer::GetLanguageCode): the console language until changed here or in game.
    config.setInt(kSystem, QStringLiteral("language_index"), language_combo->currentIndex());
    config.setBool(kCore, QStringLiteral("use_speed_limit"), limit_check->isChecked());
    config.setInt(kCore, QStringLiteral("speed_limit"), limit_spin->value());
    config.setInt(kRenderer, QStringLiteral("fsr_sharpening_slider"), fsr_sharpness_spin->value());
    return config.save();
}

void MainWindow::applySettingsNow() {
    if (loading_settings || game.state() != QProcess::NotRunning) {
        return;
    }
    fsr_sharpness_spin->setEnabled(filter_combo->currentIndex() == kFsrFilterIndex);
    // Re-read first so anything the game wrote since we loaded is kept.
    IniFile fresh;
    if (!fresh.load(package.configFile())) {
        status_label->setText(tr("Launch the game once so it creates its config; settings can be "
                                 "changed after that."));
        return;
    }
    config = fresh;
    if (!saveSettings()) {
        status_label->setText(tr("Could not write %1").arg(package.configFile()));
    }
}

void MainWindow::connectAutoSave() {
    for (auto* combo : {resolution_combo, aspect_combo, filter_combo, aa_combo, vsync_combo,
                        fullscreen_mode_combo, docked_combo, language_combo}) {
        connect(combo, &QComboBox::currentIndexChanged, this, &MainWindow::applySettingsNow);
    }
    connect(limit_check, &QCheckBox::toggled, this, &MainWindow::applySettingsNow);
    connect(limit_spin, &QSpinBox::valueChanged, this, &MainWindow::applySettingsNow);
    // The rows the in-game menu shares: written to its settings file too, so the game starts with what is shown here.
    connect(native_res_combo, &QComboBox::currentIndexChanged, this,
            [this](int index) { saveSharedRow(QStringLiteral("resolution"), index + 1); });
    connect(docked_combo, &QComboBox::currentIndexChanged, this,
            [this](int index) { saveSharedRow(QStringLiteral("graphics"), index == 1 ? 2 : 1); });
    const auto speed = [this] { saveSharedRow(QStringLiteral("speed_percent"), limit_check->isChecked() ? limit_spin->value() : 0); };
    connect(limit_check, &QCheckBox::toggled, this, speed);
    connect(limit_spin, &QSpinBox::valueChanged, this, speed);
    connect(fsr_sharpness_spin, &QSpinBox::valueChanged, this, &MainWindow::applySettingsNow);
}

void MainWindow::refreshDlc() {
    dlc_list->clear();
    for (const auto& f : package.dlcFiles()) {
        dlc_list->addItem(QFileInfo(f).fileName());
    }
}

void MainWindow::refreshControllers() {
    // The engine answers `--input-capture` before it loads any game, so the plain launch environment is enough.
    controller_mapper->setPaths(package.configFile(), package.executable(), package.workingDirectory(), package.launchEnvironment());
}

QProcessEnvironment MainWindow::launchEnvironment() const {
    auto env = package.launchEnvironment();
    // The shader list Setup prepared from: the engine prepares it again by itself when the graphics driver has changed since.
    if (QFile stamp(QDir(package.root()).filePath(QStringLiteral("module/module.json"))); stamp.open(QIODevice::ReadOnly)) {
        const QString update = QJsonDocument::fromJson(stamp.readAll()).object().value(QLatin1String("update")).toString();
        const QString list = QFileInfo(HotListFor(BuilderPaths::Detect().hotList, update)).dir().filePath(QStringLiteral("pipelines.txt"));
        if (!update.isEmpty() && QFileInfo::exists(list)) env.insert(QStringLiteral("KARTRECOMP_PIPELINE_LIST"), list);
    }
    {
        env.insert(QStringLiteral("KARTRECOMP_NATIVE_GPU"), QStringLiteral("native")); // the only renderer
        static const int kHeights[] = {720, 1080, 1440, 2160};
        env.insert(QStringLiteral("KARTRECOMP_NATIVE_HEIGHT"),
                   QString::number(kHeights[qBound(0, native_res_combo->currentIndex(), 3)]));
        // "Match screen" passes the screen's own number: the engine's "auto" reads the window as it opens, which is not yet the
        // final size (a 621x646 start window gave a 0.6 picture on a 16:9 screen).
        static const char* const kShapes[] = {"", "", "64:27", "32:9"};
        const int shape = wide_combo && wide_combo->currentIndex() <= 3 ? qMax(0, wide_combo->currentIndex()) : 0;
        if (shape >= 2) env.insert(QStringLiteral("KARTRECOMP_ASPECT"), QLatin1String(kShapes[shape]));
        if (shape == 1 && wantedUiAspect() > 0.0)
            env.insert(QStringLiteral("KARTRECOMP_ASPECT"), QString::number(wantedUiAspect(), 'f', 6));
        // The ultrawide UI layouts are squeezed for one aspect: the game uses exactly that one and stretches its UI to the picture.
        if (const double ui = wantedUiAspect(); ui > 0.0 && ModAddon::HasAspectUi(package.root())) {
            env.insert(QStringLiteral("KARTRECOMP_ASPECT"), QString::number(ui, 'f', 6));
            env.insert(QStringLiteral("KARTRECOMP_UI_WIDE"), QStringLiteral("1"));
        }
    }
#ifdef Q_OS_LINUX
    if (pin_combo && pin_combo->currentIndex() == 1 && QThread::idealThreadCount() >= 6) {
        // Guest cores 0-3 on four CPUs and the render thread on the next, leaving CPUs 0-1 (or 0) free
        // for the desktop, audio and the rest of the system.
        const int first = QThread::idealThreadCount() >= 8 ? 2 : 1;
        env.insert(QStringLiteral("KARTRECOMP_PIN"),
                   QStringLiteral("%1,%2,%3,%4").arg(first).arg(first + 1).arg(first + 2).arg(first + 3));
        env.insert(QStringLiteral("KARTRECOMP_PIN_RENDER"), QString::number(first + 4));
    }
#endif
#ifdef Q_OS_LINUX
    if (malloc_check && malloc_check->isChecked()) {
        for (const QString& lib : {QStringLiteral("/usr/lib/libtcmalloc_minimal.so.4"), QStringLiteral("/usr/lib64/libtcmalloc_minimal.so.4"),
                                   QStringLiteral("/usr/lib/x86_64-linux-gnu/libtcmalloc_minimal.so.4")}) {
            if (QFileInfo::exists(lib)) {
                env.insert(QStringLiteral("LD_PRELOAD"), lib);
                break;
            }
        }
    }
#endif
    if (audio_combo && audio_combo->currentIndex() == 1) env.insert(QStringLiteral("KARTRECOMP_AUDIO_CHANNELS"), QStringLiteral("6"));
    if (multiplayer_page) multiplayer_page->apply(env);
    {   // "More than CTGP" plugin: its Grand Prix choices -> the engine's extra tables (docs/MORE_THAN_CTGP.md)
        env.remove("KARTRECOMP_KART_SLOTS");
        env.remove("KARTRECOMP_KART_PARTS");
        const QString root = package.root();
        const QString config_dir = QFileInfo(package.configFile()).absolutePath();
        const QString id = QStringLiteral("more-than-ctgp");
        const bool on = moreCtgpEnabled();
        if (on) {
            env.insert(QStringLiteral("KARTRECOMP_MORE_CTGP"), QStringLiteral("1")); // the engine's More than CTGP extras (ceremony trophy, stick music)
            const QJsonObject plugin_settings = Plugin::LoadSettings(config_dir, id);
            // karts, tires and gliders added as new choices on the kart screen (their files are in the "More karts" mod)
            const QString kartSlots = KartMod::Slots(QDir(config_dir).filePath("plugins/more-than-ctgp/karts"), Plugin::PluginsDir(root), plugin_settings);
            if (!kartSlots.isEmpty()) env.insert("KARTRECOMP_KART_SLOTS", kartSlots);
            // karts drawn without wheels / glider (the mod ships empty ones, or the player chose it on the Karts page)
            const QString hidden = KartMod::HiddenParts(QDir(config_dir).filePath("plugins/more-than-ctgp/karts"), plugin_settings);
            if (!hidden.isEmpty()) env.insert("KARTRECOMP_KART_PARTS", hidden);
            const QString tracks_dir = QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp/tracks"));
            QFile tf(QDir(Plugin::PluginsDir(root)).filePath(QStringLiteral("CTGP DX Cups/ctgp_tables.txt")));
            const QString tables = tf.open(QIODevice::ReadOnly) ? QString::fromUtf8(tf.readAll()) : QString();
            auto imported = TrackMod::List(tracks_dir);
            const QStringList pending = MoreCups::PrepareTrackPreviews(plugin_settings, imported, tracks_dir, Plugin::PluginsDir(root), tables);
            if (!pending.isEmpty()) {
                env.insert(QStringLiteral("KARTRECOMP_GRID_ROOT"), tracks_dir);
                env.insert(QStringLiteral("KARTRECOMP_GRID_SLOTS"), "," + pending.join(',') + ",");
            }
            const QString text = MoreCups::BuildExtraTables(plugin_settings, imported, tables);
            const QString path = QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp.extra-tables.txt"));
            QDir().mkpath(QFileInfo(path).absolutePath());
            QSaveFile f(path);
            if (f.open(QIODevice::WriteOnly)) {
                f.write(text.toUtf8());
                if (f.commit() && !text.isEmpty()) env.insert(QStringLiteral("KARTRECOMP_CTGP_EXTRA_TABLES"), path);
            }
        }
    }
    env.insert(QStringLiteral("KARTRECOMP_STATUS_FILE"), QDir(QFileInfo(package.configFile()).absolutePath()).filePath(QStringLiteral("status.json")));
    if (nvn_capture_check->isChecked()) {
        env.insert(QStringLiteral("KARTRECOMP_NVN_TRACE"), QStringLiteral("1"));
        env.insert(QStringLiteral("KARTRECOMP_NVN_CAPTURE"), QStringLiteral("every=1800,frames=2"));
    }
    return env;
}

bool MainWindow::launchWithoutWindow() {
    const QString problems = package.problems();
    if (!problems.isEmpty()) {
        QMessageBox::warning(nullptr, tr("Cannot start"), problems + QStringLiteral("\n\n") + tr("Open the launcher without --nolauncher to fix this."));
        return false;
    }
    headless = true;
    connect(&game, &QProcess::finished, qApp, [](int code, QProcess::ExitStatus) { QCoreApplication::exit(code); });
    connect(&game, &QProcess::errorOccurred, qApp, [](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) QCoreApplication::exit(1);
    });
    // Mod texts or menus that need merging for this game version are merged first (in the background); then the game starts.
    connect(this, &MainWindow::importFinished, qApp, [this](bool ok, const QString& error) {
        if (!start_after_merge) return;
        start_after_merge = false;
        if (!ok) {
            QMessageBox::warning(nullptr, tr("Cannot start"), tr("Preparing your mods failed: %1").arg(error));
            QCoreApplication::exit(1);
            return;
        }
        QTimer::singleShot(0, qApp, [this] {
            launch();
            if (game.state() == QProcess::NotRunning && !start_after_merge) QCoreApplication::exit(1);
        });
    });
    launch();
    // start() is asynchronous: Starting counts; so does a merge that starts the game when it is done.
    return game.state() != QProcess::NotRunning || start_after_merge;
}

bool MainWindow::moreCtgpInstalled() const {
    const QString root = package.root();
    if (root.isEmpty()) return false;
    for (const Plugin::Manifest& m : Plugin::Installed(root))
        if (m.id == QLatin1String("more-than-ctgp")) return true;
    return false;
}

// "Move from More than CTGP…": pick entries of the plugin's libraries and make them plain mods again.
QList<int> MainWindow::selectedModRows() const {
    QList<int> rows;
    for (const QListWidgetItem* item : mods_list->selectedItems()) rows << mods_list->row(item);
    std::sort(rows.begin(), rows.end());
    return rows;
}

void MainWindow::moveModsFromPlugin() {
    if (importing || game.state() != QProcess::NotRunning) return;
    const QString config_dir = QFileInfo(package.configFile()).absolutePath();
    const QList<PluginMigrate::Entry> library = PluginMigrate::Library(config_dir);
    if (library.isEmpty()) {
        QMessageBox::information(this, tr("Move from More than CTGP"), tr("The plugin has no karts, characters or tracks."));
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Move from More than CTGP"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* note = new QLabel(tr("Tick what should go back to the Mods tab. A mod that was moved in comes back exactly as it was (all the "
                               "characters it holds go together); one added on the More tab becomes a mod that replaces the original."));
    note->setWordWrap(true);
    auto* list = new QListWidget;
    for (const auto& e : library) {
        auto* item = new QListWidgetItem(QStringLiteral("%1: %2").arg(PluginMigrate::KindName(e.kind), e.name.isEmpty() ? e.slug : e.name) +
                                         (e.original.isEmpty() ? tr("  (added on the More tab)") : QString()));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
        list->addItem(item);
    }
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    box->button(QDialogButtonBox::Ok)->setText(tr("Move back"));
    for (const bool on : {true, false}) {
        auto* b = box->addButton(on ? tr("Tick all") : tr("Tick none"), QDialogButtonBox::ResetRole);
        connect(b, &QPushButton::clicked, list, [list, on] {
            for (int i = 0; i < list->count(); ++i) list->item(i)->setCheckState(on ? Qt::Checked : Qt::Unchecked);
        });
    }
    // ticking several rows at once: select them (Ctrl/Shift click) and press Space
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    connect(list, &QListWidget::itemChanged, list, [list](QListWidgetItem* changed) {
        if (!changed->isSelected()) return;
        const QSignalBlocker block(list);
        for (QListWidgetItem* item : list->selectedItems()) item->setCheckState(changed->checkState());
    });
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(note);
    layout->addWidget(list, 1);
    layout->addWidget(box);
    dialog.resize(520, 420);
    if (dialog.exec() != QDialog::Accepted) return;
    QList<PluginMigrate::Entry> chosen;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->checkState() == Qt::Checked) chosen << library[i];
    moveEntriesFromPlugin(chosen);
}

void MainWindow::moveEntriesFromPlugin(const QList<PluginMigrate::Entry>& entries) {
    if (entries.isEmpty() || importing || game.state() != QProcess::NotRunning) return;
    const QString config_dir = QFileInfo(package.configFile()).absolutePath();
    QStringList errors, moved, done_slugs;
    for (const auto& e : entries) {
        if (done_slugs.contains(PluginMigrate::KindName(e.kind) + e.slug)) continue; // went back with its mod already
        QString name, error;
        bool on = true;
        QStringList removed;
        if (!PluginMigrate::MoveOut(e, config_dir, Plugin::PluginsDir(package.root()), &name, &on, &removed, &error)) {
            errors << error;
            continue;
        }
        for (const QString& s : removed) done_slugs << PluginMigrate::KindName(e.kind) + s;
        ModAddon::SetModEnabled(package.root(), name, on, nullptr);
        moved << name;
    }
    refreshMods();
    syncTextMerge();
    if (!errors.isEmpty()) QMessageBox::warning(this, tr("Move from More than CTGP"), errors.join(QLatin1Char('\n')));
    else if (!moved.isEmpty()) QMessageBox::information(this, tr("Move from More than CTGP"), tr("Back on the Mods tab: %1").arg(moved.join(QStringLiteral(", "))));
}

bool MainWindow::moreCtgpEnabled() const {
    const QString root = package.root();
    if (root.isEmpty()) return false;
    const QString id = QStringLiteral("more-than-ctgp");
    const QStringList enabled = ModAddon::EnabledModDirs(root);
    for (const Plugin::Manifest& m : Plugin::Installed(root))
        if (m.id == id && enabled.contains(Plugin::FolderOf(root, id))) return true;
    return false;
}

bool MainWindow::syncMorePlugin() {
    // "More than CTGP": the track mods' folders (extra track or replacement) and the Grand Prix names, before the text merge check
    const QString root = package.root();
    const QString config_dir = QFileInfo(package.configFile()).absolutePath();
    const QString mods = Plugin::PluginsDir(root);
    const bool on = moreCtgpEnabled();
    const QJsonObject settings = on ? Plugin::LoadSettings(config_dir, QStringLiteral("more-than-ctgp")) : QJsonObject();
    QString error;
    // plugin off: no tracks dir, so every "More track" folder is removed
    const QString tracks = on ? QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp/tracks")) : QString();
    if (!TrackMod::SyncMods(tracks, mods, settings, &error))
        QMessageBox::warning(this, tr("Track mods"), error);
    // character mods (replace or new slot); plugin off: every "More character" folder is removed
    const QString chars = on ? QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp/characters")) : QString();
    const QString karts = on ? QDir(config_dir).filePath("plugins/more-than-ctgp/karts") : QString();
    if (!KartMod::SyncMods(karts, mods, settings, &error)) QMessageBox::warning(this, tr("Kart mods"), error);
    if (!CharMod::SyncMods(chars, mods, settings, &error)) QMessageBox::warning(this, tr("Character mods"), error);
    // the custom Grand Prix cups' icons (blue by default, the emblem from the tab or the default one); made again only when changed
    // (the folder sorts before "CTGP DX Cups", so its menu.sarc wins; the menu merge and the ultrawide UI take it as a mod like any other)
    QDir(QDir(mods).filePath(QStringLiteral("More GP icons"))).removeRecursively(); // its name until 2026-12-16
    const QString icons_mod = QDir(mods).filePath(QLatin1String(ModAddon::kGpIcons));
    const QList<int> playable = on ? MoreCups::PlayableCups(MoreCups::Place(settings, TrackMod::List(tracks))) : QList<int>();
    if (!on) QDir(icons_mod).removeRecursively();
    const QString race_out = QDir(icons_mod).filePath(QStringLiteral("romfs/UI/cmn/race"));
    const QString ctgp_race = QDir(mods).filePath(QStringLiteral("CTGP DX Cups/romfs/UI/cmn/race"));
    const QJsonObject cups = settings.value(QStringLiteral("cups")).toObject();
    for (int gp = 1; gp <= MoreCups::kCustomCups; ++gp) {
        const QString name = MoreCups::IconName(gp);
        const QString stamp_path = QDir(icons_mod).filePath(name + QStringLiteral(".stamp")); // outside romfs: the game sees no stamps
        if (!playable.contains(gp)) {
            for (const QString& f : QDir(race_out).entryList({QStringLiteral("ym_CupIcon%1_*").arg(name)}, QDir::Files))
                QFile::remove(QDir(race_out).filePath(f));
            QFile::remove(stamp_path);
            QFile::remove(QDir(icons_mod).filePath(QStringLiteral("romfs/Trophy/CTGP/%1.szs").arg(name)));
            continue;
        }
        const QJsonObject row = cups.value(QStringLiteral("gp%1").arg(gp, 2, 10, QLatin1Char('0'))).toObject();
        const QString colour = row.value(QStringLiteral("colour")).toString(QStringLiteral("#2a6cff"));
        const QString emblem = row.value(QStringLiteral("emblem")).toString();
        const QFileInfo ei(emblem);
        const QByteArray stamp = QStringLiteral("4|%1|%2|%3|%4").arg(colour, emblem).arg(ei.exists() ? ei.size() : -1).arg(ei.exists() ? ei.lastModified().toMSecsSinceEpoch() : 0).toUtf8();
        QFile sf(stamp_path);
        if (sf.open(QIODevice::ReadOnly) && sf.readAll() == stamp) continue;
        sf.close();
        QFile::remove(QDir(icons_mod).filePath(QStringLiteral("romfs/Trophy/CTGP/%1.szs").arg(name))); // made again from the new icon below
        if (!CupIcon::Make(ctgp_race, race_out, name, QColor(colour), ei.exists() ? QImage(emblem) : QImage(), &error)) {
            QMessageBox::warning(this, tr("Grand Prix icons"), error);
            continue;
        }
        if (sf.open(QIODevice::WriteOnly)) sf.write(stamp);
    }
    // the cup screen's icons: the menu archive the game would load without this mod, with one more icon per playable cup
    const QString menu_out = QDir(icons_mod).filePath(QStringLiteral("romfs/UI/cmn/menu.sarc"));
    // Always start with the original menu. The character output already contains the previous cup icons.
    const QString menu_src = ModAddon::IconSource(root, QStringLiteral("menu.sarc"));
    // extra battle arenas: the arena screen gets the cup screen's L / R hint (shown by the engine while there are extra arena pages)
    const bool arena_paging = on && !MoreCups::ExtraArenas(settings, TrackMod::List(tracks)).isEmpty();
    if ((playable.isEmpty() && !arena_paging) || menu_src.isEmpty()) {
        QFile::remove(menu_out);
        QFile::remove(QDir(icons_mod).filePath(QStringLiteral("menu.stamp")));
    } else {
        QList<CupIcon::MenuCup> menu_cups;
        const QFileInfo si(menu_src);
        QString stamp = QStringLiteral("4|%1|%2|%3|arenas:%4").arg(menu_src).arg(si.size()).arg(si.lastModified().toMSecsSinceEpoch()).arg(arena_paging ? 1 : 0);
        for (int gp : playable) {
            const QJsonObject row = cups.value(QStringLiteral("gp%1").arg(gp, 2, 10, QLatin1Char('0'))).toObject();
            const QString colour = row.value(QStringLiteral("colour")).toString(QStringLiteral("#2a6cff"));
            const QString emblem = row.value(QStringLiteral("emblem")).toString();
            const QFileInfo ei(emblem);
            menu_cups << CupIcon::MenuCup{MoreCups::IconName(gp), QColor(colour), ei.exists() ? QImage(emblem) : QImage()};
            stamp += QStringLiteral("|%1:%2:%3:%4").arg(gp).arg(colour, emblem).arg(ei.exists() ? ei.lastModified().toMSecsSinceEpoch() : 0);
        }
        QFile sf(QDir(icons_mod).filePath(QStringLiteral("menu.stamp")));
        const bool fresh = QFileInfo::exists(menu_out) && sf.open(QIODevice::ReadOnly) && sf.readAll() == stamp.toUtf8();
        sf.close();
        if (!fresh) {
            if (CupIcon::MakeMenu(menu_src, menu_out, menu_cups, arena_paging, &error)) {
                if (sf.open(QIODevice::WriteOnly)) sf.write(stamp.toUtf8());
            } else {
                QFile::remove(menu_out);
                QMessageBox::warning(this, tr("Grand Prix icons"), error);
            }
        }
    }
    // the new character slots' own icons: character screen (menu.sarc) and race/results (common.sarc). Each starts from the archive
    // that would win otherwise (for menu.sarc the cup icons' one, else a mod's, else the game's own) with one more icon per icon of
    // the base that the slot's mod changes (none: the engine shows the base character's icon). Made in the background when something
    // changed (seconds for a big pack); Play waits for it.
    bool queued = false;
    {
        const QString menu_icons_src = QFileInfo::exists(menu_out) ? menu_out : menu_src; // the cup icons' menu, when there is one
        QString common_icons_src = ModAddon::IconSource(root, QStringLiteral("common.sarc"));
        const QString vanilla_cmn = QDir(ModAddon::VanillaUiDir(root)).filePath(QStringLiteral("UI/cmn/"));
        if (common_icons_src.isEmpty()) common_icons_src = vanilla_cmn + QStringLiteral("common.sarc");
        const CharMod::SlotIconPlan plan = CharMod::PlanSlotIcons(
            chars, QDir(mods).filePath(QLatin1String(ModAddon::kCharIcons)), on ? CharMod::Slots(chars, settings) : QList<CharMod::Imported>(),
            menu_icons_src.isEmpty() ? vanilla_cmn + QStringLiteral("menu.sarc") : menu_icons_src, common_icons_src);
        // the karts' pictures (Karts page, "Make picture"): into the menu that wins after the character icons (theirs, when made)
        QList<KartMod::KartIcon> kart_icons;
        if (on) {
            const auto modes = settings.value(QStringLiteral("kart_mods")).toObject();
            for (const auto& k : KartMod::List(karts)) {
                const int mode = modes.value(k.slug).toInt();
                if ((mode != 1 && mode != 2) || k.id() < 0) continue;
                const QImage pic = QImage(KartMod::PicturePath(karts, k)).convertToFormat(QImage::Format_RGBA8888);
                if (pic.isNull()) continue;
                CtgpCeremony::Rgba rgba{pic.width(), pic.height(), QByteArray(reinterpret_cast<const char*>(pic.constBits()), pic.sizeInBytes())};
                kart_icons << KartMod::KartIcon{k.slug, k.key(), mode, rgba};
            }
        }
        const QString char_menu = QDir(mods).filePath(QLatin1String(ModAddon::kCharIcons)) + QStringLiteral("/romfs/UI/cmn/menu.sarc");
        const QString kart_menu_fallback = menu_icons_src.isEmpty() ? vanilla_cmn + QStringLiteral("menu.sarc") : menu_icons_src;
        const auto write_kart_icons = [kart_icons, char_menu, kart_menu_fallback, vanilla_cmn, mods](QString* e) {
            return KartMod::WriteIcons(kart_icons, QDir(mods).filePath(QLatin1String(ModAddon::kKartIcons)),
                                       QFileInfo::exists(char_menu) ? char_menu : kart_menu_fallback, vanilla_cmn + QStringLiteral("menu"), e);
        };
        if (plan.UpToDate() || importing) {
            QString e;
            if (!CharMod::WriteSlotIcons(plan, &e)) QMessageBox::warning(this, tr("Character icons"), e);
            if (!write_kart_icons(&e)) QMessageBox::warning(this, tr("Kart pictures"), e);
        } else {
            queued = true;
            runImport([plan, write_kart_icons](QString* job_error, const std::function<bool(int, int, const QString&)>& progress) {
                progress(0, 1, QStringLiteral("making the character icons"));
                const bool ok = CharMod::WriteSlotIcons(plan, job_error) && write_kart_icons(job_error);
                progress(1, 1, QStringLiteral("done"));
                return ok;
            });
        }
    }
    // the new character slots' own names (the texts their mods change, as new labels "<slot>_<label>")
    if (!CharMod::WriteNamesMod(chars, on ? CharMod::Slots(chars, settings) : QList<CharMod::Imported>(), ModAddon::VanillaUiDir(root),
                                QDir(mods).filePath(QStringLiteral("More char names")), &error))
        QMessageBox::warning(this, tr("Character names"), error);
    // the custom GPs' and extra arenas' names
    QMap<int, QString> names;
    if (on) {
        names = MoreCups::CupNames(settings);
        const auto imported = TrackMod::List(tracks);
        names.insert(MoreCups::ArenaNames(settings, imported));
        names.insert(MoreCups::TrackNames(settings, imported));
    }
    if (!MoreCups::WriteNamesMod(QDir(mods).filePath(QStringLiteral("CTGP DX Cups")), QDir(mods).filePath(QStringLiteral("More GP names")), names,
                                 &error))
        QMessageBox::warning(this, tr("Grand Prix names"), error);
    // the Grand Prix ceremony (More than CTGP's extra; CTGP DX alone keeps the game's sky and Mushroom trophy, as on a console):
    // the first track's picture as background for CTGP's cups, and the DLC trophy with each cup's emblem (CTGP's and the custom GPs)
    const QString ctgp_mod = QDir(mods).filePath(QStringLiteral("CTGP DX Cups"));
    CtgpCeremony::RemoveFromCtgpMod(ctgp_mod); // an older launcher wrote them into CTGP DX itself
    if (on && QFileInfo::exists(QDir(ctgp_mod).filePath(QStringLiteral("ctgp_tables.txt")))) {
        const QString vanilla = ModAddon::VanillaUiDir(root);
        if (!CtgpCeremony::HasVanillaInputs(vanilla))
            DumpVanillaTrophy(package.executable(), package.workingDirectory(), package.launchArguments(false), package.launchEnvironment(), vanilla, &error);
        QList<CtgpCeremony::ExtraCup> extra;
        const auto placed = MoreCups::Place(settings, TrackMod::List(tracks));
        const QList<TrackMod::Imported> imported = TrackMod::List(tracks);
        for (int gp : playable) {
            QString first;
            for (const auto& p : placed)
                if (p.gp == gp && p.slot == 1)
                    for (const auto& t : imported)
                        if (t.slug == p.slug) first = t.folder;
            extra << CtgpCeremony::ExtraCup{MoreCups::IconName(gp),
                                            QDir(race_out).filePath(QStringLiteral("ym_CupIcon%1_130x130^h.bntx").arg(MoreCups::IconName(gp))), first};
        }
        if (!CtgpCeremony::Build(ctgp_mod, icons_mod, vanilla, extra, &error)) qWarning() << "ceremony:" << error;
    }
    // the folders made above belong to the plugin: the Mods list leaves them out, and they are always on while it is (an older launcher's
    // "CTGP needs every other mod off" question switched them off with the user's own mods)
    const QStringList enabled_dirs = ModAddon::EnabledModDirs(root);
    for (const QString& name : QDir(mods).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (name.startsWith(QLatin1String("More track - ")) || name.startsWith(QLatin1String("More character - ")) || name == QLatin1String("More GP names") || name == QLatin1String("More char names") || name == QFileInfo(icons_mod).fileName() || name == QLatin1String("!More Char icons") || name == QLatin1String(ModAddon::kKartIcons)) {
            Plugin::MarkMade(QDir(mods).filePath(name), QStringLiteral("more-than-ctgp"));
            if (on && !enabled_dirs.contains(QDir(mods).filePath(name))) ModAddon::SetModEnabled(root, name, true, nullptr);
        }
    return queued;
}

void MainWindow::launch() {
    const QString problems = package.problems();
    if (!problems.isEmpty()) {
        QMessageBox::warning(this, tr("Cannot start"), problems);
        return;
    }
    if (multiplayer_page && !multiplayer_page->problem().isEmpty()) {
        QMessageBox::warning(this, tr("Multiplayer"), multiplayer_page->problem());
        return;
    }
    // Settings are re-read first so edits made by the game since the last load survive.
    IniFile fresh;
    if (fresh.load(package.configFile())) {
        config = fresh;
    }
    if (window_combo && window_combo->currentIndex() > 0) fullscreen_mode_combo->setCurrentIndex(window_combo->currentIndex() == 2 ? 1 : 0);
    if (!package.fixDataPaths() || !saveSettings()) {
        QMessageBox::warning(this, tr("Settings"), tr("Could not write %1").arg(package.configFile()));
        return;
    }
    // More than CTGP's cups (custom tracks) are built on CTGP DX's cup screen: with the plugin on, CTGP DX is on too.
    if (moreCtgpEnabled() && ModAddon::CtgpState(package.root()) == ModAddon::State::Disabled) {
        QString error;
        if (ModAddon::SetCtgpEnabled(package.root(), true, &error)) appendLog(tr("CTGP DX turned on: More than CTGP's cups need it\n"));
        refreshMods();
    }
    // Menu archives from mods are made for one update (nearly always 3.0.x); on 4.0.1 the game stalled on them at its first loading
    // screen. They are merged onto the installed update's own archives (the "!Merged menus" mod), like the texts below. Merged mod texts
    // are made from the game's own texts, which differ between updates (3.0.4 / 4.0.1): texts merged for another update stall the game at
    // its first loading screen, so they are re-merged first. Either way the game starts by itself when the merge is done (at most two
    // merges per press of Play, so a merge that does not fix things cannot loop).
    if (importing && !headless) { // something is still being prepared: the game starts when it is done
        start_after_merge = true;
        status_label->setText(tr("Preparing your mods… the game starts when it is done."));
        return;
    }
    if (!package.root().isEmpty() && !importing && syncMorePlugin()) { // the character icons are being made: the game starts after
        start_after_merge = true;
        status_label->setText(tr("Preparing your characters… the game starts when it is done."));
        return;
    }
    // The ultrawide UI layouts are made when the Aspect ratio row changes; a start without the window (--play) or an old config may
    // not have them yet: they are made first as well.
    const double ui_aspect = wantedUiAspect();
    const bool aspect_missing = ui_aspect > 0.0 && !package.root().isEmpty() && ModAddon::NeedsAspectUi(package.root(), ui_aspect);
    if (!package.root().isEmpty() && !importing && merges_this_start < 2 &&
        (ModAddon::NeedsMenuMerge(package.root()) || ModAddon::NeedsTextMerge(package.root()) || aspect_missing)) {
        const bool menus = ModAddon::NeedsMenuMerge(package.root());
        start_after_merge = true;
        ++merges_this_start;
        syncTextMerge();
        status_label->setText(menus ? tr("Adapting your menu mods to this game version… the game starts when it is done.")
                                    : tr("Updating the merged mod texts for this game version… the game starts when it is done."));
        return;
    }
    merges_this_start = 0;
    log_view->clear();
    game.setWorkingDirectory(package.workingDirectory());
    auto env = launchEnvironment();
    game.setProcessEnvironment(env);
    game.setProcessChannelMode(QProcess::MergedChannels);
    status_file = env.value(QStringLiteral("KARTRECOMP_STATUS_FILE"));
    QFile::remove(status_file);
    status_seq = -1;
    game_started = QDateTime::currentSecsSinceEpoch();
    game.start(package.executable(), package.launchArguments(force_fullscreen || (window_combo && window_combo->currentIndex() > 0)));
    status_label->setText(tr("Running…"));
    status_timer->start();
    QTimer::singleShot(0, this, &MainWindow::pollGameStatus);
}


#ifdef Q_OS_LINUX
// The AppImage keeps nothing of the user's in its own (read-only) folder: data in $XDG_DATA_HOME/kartrecomp, settings in
// $XDG_CONFIG_HOME/kartrecomp (see packaging/AppRun). This fills those from the game folder the first time (links for the big
// files, copies for saves and settings), writes the launcher's choices to launch.env, then runs packaging/make-appimage.sh.
void MainWindow::packageAppImage() {
    const QString app_dir = QCoreApplication::applicationDirPath();
    QString script;
    for (const QString& c : {QStringLiteral("../../packaging/make-appimage.sh"), QStringLiteral("../packaging/make-appimage.sh"),
                             QStringLiteral("packaging/make-appimage.sh")}) {
        if (QFileInfo::exists(QDir(app_dir).filePath(c))) {
            script = QDir(app_dir).absoluteFilePath(c);
            break;
        }
    }
    if (script.isEmpty() || !QFileInfo::exists(package.executable())) {
        QMessageBox::warning(this, tr("AppImage"), tr("Needs the built game (%1) and packaging/make-appimage.sh.").arg(package.executable()));
        return;
    }
    const QString home = QDir::homePath();
    const QString out = QFileDialog::getExistingDirectory(this, tr("Where should the AppImage go?"), QDir(home).filePath(QStringLiteral("Applications")));
    if (out.isEmpty()) return;
    const auto xdg = [&](const char* var, const char* fallback) {
        const QString v = qEnvironmentVariable(var);
        return QDir(v.isEmpty() ? QDir(home).filePath(QLatin1String(fallback)) : v).filePath(QStringLiteral("kartrecomp"));
    };
    const QDir data(xdg("XDG_DATA_HOME", ".local/share")), conf(xdg("XDG_CONFIG_HOME", ".config"));
    const QDir game_dir(package.root());
    QDir().mkpath(data.filePath(QStringLiteral("content/dlc")));
    QDir().mkpath(conf.path());
    const auto link = [](const QString& target, const QString& at) {
        if (QFileInfo::exists(target) && !QFileInfo(at).exists() && !QFileInfo(at).isSymLink()) QFile::link(target, at);
    };
    link(package.baseNsp(), data.filePath(QStringLiteral("content/base.nsp")));
    link(package.updateNsp(), data.filePath(QStringLiteral("content/update-3.0.4.nsp")));
    for (const auto& dlc : QDir(package.dlcDir()).entryInfoList({QStringLiteral("*.nsp")}, QDir::Files)) {
        link(dlc.absoluteFilePath(), data.filePath(QStringLiteral("content/dlc/") + dlc.fileName()));
    }
    link(game_dir.filePath(QStringLiteral("mods")), data.filePath(QStringLiteral("mods")));
    // Saves (and the rest of the emulated NAND) are copied once; the firmware next to them is linked from the installed suyu.
    const QDir suyu(QDir(package.suyuHome()).filePath(QStringLiteral("suyu")));
    if (!data.exists(QStringLiteral("system/nand"))) {
        QDir().mkpath(data.filePath(QStringLiteral("system")));
        const QString dev_nand = QFileInfo::exists(game_dir.filePath(QStringLiteral("user/system/nand"))) ? QStringLiteral("user/system/nand") : QStringLiteral("user/nand");
        QProcess::execute(QStringLiteral("cp"), {QStringLiteral("-a"), game_dir.filePath(dev_nand), data.filePath(QStringLiteral("system/nand"))});
        const QString fw = data.filePath(QStringLiteral("system/nand/system/Contents"));
        if (QFileInfo::exists(suyu.filePath(QStringLiteral("nand/system/Contents")))) {
            QDir(fw).removeRecursively(); // the game folder's copy has no firmware in it
            QFile::link(suyu.filePath(QStringLiteral("nand/system/Contents")), fw);
        }
    }
    if (!data.exists(QStringLiteral("keys/prod.keys")) && suyu.exists(QStringLiteral("keys"))) {
        QProcess::execute(QStringLiteral("cp"), {QStringLiteral("-a"), suyu.filePath(QStringLiteral("keys")), data.filePath(QStringLiteral("keys"))});
    }
    for (const QString& f : {QStringLiteral("sdl2-config.ini"), QStringLiteral("kartrecomp_overlay.ini")}) {
        if (!conf.exists(f)) QFile::copy(game_dir.filePath(QStringLiteral("user/config/") + f), conf.filePath(f));
    }
    // The launcher's renderer / resolution / pinning choices, read by AppRun.
    QFile env_file(conf.filePath(QStringLiteral("launch.env")));
    if (env_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const auto env = launchEnvironment();
        for (const QString& key : env.keys()) {
            if (key.startsWith(QLatin1String("KARTRECOMP_"))) env_file.write((key + QLatin1Char('=') + env.value(key) + QLatin1Char('\n')).toUtf8());
        }
    }
    log_view->clear();
    appimage_button->setEnabled(false);
    status_label->setText(tr("Packaging…"));
    appimage_progress->setValue(0);
    appimage_progress->show();
    auto* proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    // make-appimage.sh prints "[n/3] what it is doing" before each step.
    connect(proc, &QProcess::readyRead, this, [this, proc] {
        const QString text = QString::fromUtf8(proc->readAll()).trimmed();
        log_view->appendPlainText(text);
        static const QRegularExpression step(QStringLiteral("\\[(\\d)/3\\] ([^\\n]*)"));
        for (auto it = step.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            appimage_progress->setValue(m.captured(1).toInt() - 1);
            status_label->setText(tr("Packaging: %1…").arg(m.captured(2)));
        }
    });
    connect(proc, &QProcess::finished, this, [this, proc, out](int code) {
        appimage_button->setEnabled(true);
        appimage_progress->setValue(code == 0 ? 3 : appimage_progress->value());
        if (code != 0) appimage_progress->hide();
        status_label->setText(code == 0 ? tr("AppImage written to %1").arg(QDir(out).filePath(QStringLiteral("KartRecomp-x86_64.AppImage")))
                                        : tr("Packaging failed (see the output)."));
        proc->deleteLater();
    });
    proc->start(QStringLiteral("bash"), {script, package.root(), out});
}
#endif

using ModAddon::IsHiResMod;

QWidget* MainWindow::buildGraphicsTab() {
    // Everything the in-game menu (F10) also has. Shared both ways: a change in game is saved and shown here; a change here is what
    // the game starts with. Locked while the game runs.
    auto* page = graphics_page = new QWidget;
    auto* form = new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    docked_combo = makeCombo({tr("Low (handheld effects)"), tr("High (docked effects)")});
    docked_combo->setToolTip(tr("High uses the game's full effects, Low its lighter ones (the console's docked and handheld modes). The "
                                "resolution does not change with it."));
    form->addRow(tr("Quality:"), docked_combo);

    upscaler_combo = new QComboBox;
    upscaler_combo->setToolTip(tr("Upscales (or, at 100%, anti-aliases) the 3D picture; the HUD is never upscaled. FSR 3 and DLSS are plugins "
                                  "found in the game's plugins folder; DLSS needs an NVIDIA GPU."));
    form->addRow(tr("Upscaler:"), upscaler_combo);
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
    dlss_button = new QPushButton(tr("Set up NVIDIA DLSS..."));
#ifdef Q_OS_WIN
    dlss_button->setToolTip(tr("For NVIDIA GPUs. Downloads NVIDIA's DLSS SDK to this PC and builds a small plugin here, because NVIDIA's "
                               "files cannot be shipped with the game. Needs the Microsoft C++ Build Tools (free) and an internet connection."));
#else
    dlss_button->setToolTip(tr("For NVIDIA GPUs. Downloads NVIDIA's DLSS SDK to this PC and builds a small plugin here, because NVIDIA's "
                               "files cannot be shipped with the game. Needs a C++ compiler and the Vulkan headers."));
#endif
    connect(dlss_button, &QPushButton::clicked, this, &MainWindow::setupDlss);
    form->addRow(QString(), dlss_button);
#endif
    scale_combo = makeCombo({QString(), QString(), QString(), QString(), QString(), QString(), QString(), QString()});
    scale_combo->setToolTip(tr("The size the 3D scene is drawn at (the HUD stays at the output resolution). Smaller than the output "
                               "resolution needs a temporal upscaler."));
    {
        // The real picture size of every choice instead of a percentage; follows the Play tab's resolution.
        const auto refresh = [this] {
            static const int kHeights[] = {720, 1080, 1440, 2160};
            const int h = kHeights[native_res_combo ? qBound(0, native_res_combo->currentIndex(), 3) : 2];
            const auto size = [h](double f) { return QStringLiteral("%1 x %2").arg(qRound(h * 16.0 / 9.0 * f)).arg(qRound(h * f)); };
            const QString labels[] = {tr("Off: %1 (the output resolution)").arg(size(1.0)),
                                      tr("%1 (DLAA / native anti-aliasing)").arg(size(1.0)),
                                      tr("%1 (quality)").arg(size(2.0 / 3.0)),
                                      tr("%1 (balanced)").arg(size(0.58)),
                                      tr("%1 (performance)").arg(size(0.5)),
                                      tr("%1 (ultra performance)").arg(size(1.0 / 3.0)),
                                      tr("%1 (supersampling)").arg(size(1.5)),
                                      tr("%1 (supersampling)").arg(size(2.0))};
            for (int i = 0; i < scale_combo->count() && i < 8; ++i) scale_combo->setItemText(i, labels[i]);
        };
        refresh();
        if (native_res_combo) connect(native_res_combo, &QComboBox::currentIndexChanged, this, refresh);
    }
    form->addRow(tr("3D render scale:"), scale_combo);
    sharpness_combo = makeCombo({tr("Off"), tr("Low"), tr("Medium"), tr("High")});
    form->addRow(tr("Sharpening:"), sharpness_combo);
    // Temporal upscalers switch jitter on themselves; the value is kept (in-game menu row) but not shown here.
    jitter_check = new QCheckBox;
    jitter_check->setParent(page);
    jitter_check->hide();

    // Frame rate = frame generation: the game itself always runs 60 steps a second; higher rates are frames drawn between them.
    framegen_combo = new QComboBox;
    framegen_combo->setToolTip(tr("Above 60, the renderer draws extra frames between the game's own (frame generation); the game's speed "
                                  "does not change and the HUD is drawn over every frame. Needs a temporal upscaler (FSR 3 is chosen when "
                                  "none is) and a display at least that fast for 180/240."));
    connect(framegen_combo, &QComboBox::activated, this, [this](int index) {
        if (framegen_ids.value(index) == QLatin1String("off")) return;
        const QString up = upscaler_ids.value(upscaler_combo->currentIndex());
        if (up != QLatin1String("off") && up != QLatin1String("fsr1")) return;
        const int want = upscaler_ids.indexOf(QStringLiteral("fsr3"));
        if (want < 0) {
            QMessageBox::information(this, tr("Frame rate"), tr("Rates above 60 need the FSR 3 or DLSS upscaler plugin."));
            framegen_combo->setCurrentIndex(qMax(0, framegen_ids.indexOf(QStringLiteral("off"))));
            return;
        }
        upscaler_combo->setCurrentIndex(want);
    });
    form->addRow(tr("Frame rate:"), framegen_combo);

    present_combo = makeCombo({tr("On, low latency (mailbox)"), tr("On (FIFO)"), tr("Off (tearing)")});
    form->addRow(tr("VSync:"), present_combo);

    hdr_check = new QCheckBox(tr("HDR10 output (needs the display in HDR mode)"));
    form->addRow(hdr_check);
    hdr_paper_combo = makeCombo({tr("100 nits"), tr("150 nits"), tr("203 nits (standard)"), tr("250 nits"), tr("300 nits")});
    hdr_peak_combo = makeCombo({tr("400 nits"), tr("600 nits"), tr("800 nits"), tr("1000 nits"), tr("1500 nits"), tr("2000 nits"),
                                tr("3000 nits"), tr("4000 nits")});
    hdr_peak_combo->setToolTip(tr("Set this to your display's real peak brightness (its HDR spec or the Windows HDR calibration value)."));
    // Highlights: how fast the parts of the scene brighter than the game's SDR range rise towards the peak (the sun, lights,
    // sparks, glints). The rest of the picture keeps the game's own colours at paper white.
    hdr_highlights_combo = makeCombo({tr("Off (SDR picture)"), tr("Subtle"), tr("Natural"), tr("Strong")});
    hdr_colour_combo = makeCombo({tr("Game (as graded)"), tr("Vivid (deeper, more saturated)")});
    form->addRow(tr("HDR paper white:"), hdr_paper_combo);
    form->addRow(tr("HDR peak brightness:"), hdr_peak_combo);
    form->addRow(tr("HDR highlights:"), hdr_highlights_combo);
    form->addRow(tr("HDR colours:"), hdr_colour_combo);

    ultra_check = new QCheckBox(tr("Ultra quality"));
    ultra_check->setToolTip(tr("16x texture filtering on surfaces and shadow maps twice as large per side. Costs some speed, most on weak "
                               "GPUs; shadow detail applies from the next course."));
    form->addRow(ultra_check);
    // The high-resolution models pack (the user's own download): imported here as an ordinary mod, switched on and off here.
    hires_check = new QCheckBox(tr("High-resolution character and kart models"));
    hires_import_button = new QPushButton(tr("Import the pack..."));
    hires_label = new QLabel;
    hires_label->setWordWrap(true);
    {
        auto* row = new QHBoxLayout;
        row->addWidget(hires_check);
        row->addWidget(hires_import_button);
        row->addStretch();
        form->addRow(row);
        form->addRow(hires_label);
    }
    connect(hires_import_button, &QPushButton::clicked, this, &MainWindow::importHiRes);
    connect(hires_check, &QCheckBox::clicked, this, [this](bool on) {
        for (const auto& m : ModAddon::ListMods(package.root()))
            if (IsHiResMod(m.name)) {
                QString error;
                if (!ModAddon::SetModEnabled(package.root(), m.name, on, &error)) QMessageBox::warning(this, tr("Graphics"), error);
            }
        refreshHiRes();
        refreshMods();
    });

    fps_check = new QCheckBox(tr("Show an FPS counter"));
    form->addRow(fps_check);

    // Game speed: 100 % is normal; the check box off = no limit (as fast as the PC can).
    limit_check = new QCheckBox(tr("Limit to"));
    limit_spin = new QSpinBox;
    limit_spin->setRange(10, 400);
    limit_spin->setSuffix(QStringLiteral(" %"));
    connect(limit_check, &QCheckBox::toggled, limit_spin, &QSpinBox::setEnabled);
    auto* speed_row = new QHBoxLayout;
    speed_row->addWidget(limit_check);
    speed_row->addWidget(limit_spin);
    speed_row->addStretch();
    form->addRow(tr("Game speed:"), speed_row);

    auto* note = new QLabel(tr("The same settings as the in-game menu (F10): a change in game is saved here too. Split-screen races run at "
                               "60 fps for every player, also with 3-4 players (the console's own draws each view at 30 fps there)."));
    note->setWordWrap(true);
    form->addRow(note);

    const auto save = [this] { saveOverlay(); };
    for (auto* combo : {upscaler_combo, scale_combo, sharpness_combo, framegen_combo, hdr_paper_combo, hdr_peak_combo, hdr_highlights_combo,
                        hdr_colour_combo, present_combo}) {
        connect(combo, &QComboBox::currentIndexChanged, this, save);
    }
    for (auto* check : {jitter_check, hdr_check, fps_check, ultra_check}) {
        connect(check, &QCheckBox::toggled, this, save);
    }
    connect(hdr_check, &QCheckBox::toggled, this, [this](bool on) {
        hdr_paper_combo->setEnabled(on);
        hdr_peak_combo->setEnabled(on);
        hdr_highlights_combo->setEnabled(on);
        hdr_colour_combo->setEnabled(on);
    });
    return page;
}

void MainWindow::refreshHiRes() {
    if (!hires_check) return;
    bool found = false, on = false;
    for (const auto& m : ModAddon::ListMods(package.root()))
        if (IsHiResMod(m.name)) found = true, on = m.enabled;
    const QSignalBlocker block(hires_check);
    hires_check->setEnabled(found);
    hires_check->setChecked(found && on);
    hires_import_button->setText(found ? tr("Import again...") : tr("Import the pack..."));
    hires_label->setText(found ? tr("The pack is imported. It replaces the characters' and karts' models with sharper ones, like the game's own "
                                    "models: any other mod that changes a character or kart still wins over it.")
                               : tr("Your own copy of the \"High Resolution Models\" pack (a zip or its folder). It is imported like any "
                                    "other mod and only replaces character and kart models."));
}

void MainWindow::importHiRes() {
    const QString zip = QFileDialog::getOpenFileName(this, tr("Select the High Resolution Models zip"), {}, tr("Zip files (*.zip)"));
    if (zip.isEmpty()) return;
    const QString root = package.root();
    runImport([zip, root](QString* error, const std::function<bool(int, int, const QString&)>& progress) {
        return ModAddon::ImportModZip(zip, root, error, progress);
    });
}

void MainWindow::setupDlss() {
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
#ifdef Q_OS_WIN
    const QString script = QStringLiteral("install-windows.ps1");
#else
    const QString script = QStringLiteral("install-linux.sh");
#endif
    const QString app = QCoreApplication::applicationDirPath();
    QString src;
    for (const QString& c : {app + "/../lib/kartrecomp/plugin-src/dlss", app + "/../../plugins/dlss", app + "/plugin-src/dlss", app + "/plugins/dlss"}) {
        if (QFileInfo::exists(c + "/" + script) && QFileInfo::exists(c + "/kr_upscaler_dlss.cpp")) {
            src = QDir::cleanPath(c);
            break;
        }
    }
    if (src.isEmpty()) {
        QMessageBox::warning(this, tr("NVIDIA DLSS"), tr("The DLSS plugin source is not part of this install."));
        return;
    }
    const QString dest = DataLayout::Default().pluginsDir();
    if (QMessageBox::question(this, tr("Set up NVIDIA DLSS"),
                              tr("This downloads NVIDIA's DLSS SDK (github.com/NVIDIA/DLSS) to this PC, builds a small plugin with your C++ "
                                 "compiler and installs it in:\n%1\n\nNVIDIA's files stay on this PC; they are never part of the game's download. "
                                 "It works on NVIDIA GPUs with a current driver. Continue?").arg(dest)) != QMessageBox::Yes) {
        return;
    }
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Set up NVIDIA DLSS"));
    dialog->resize(720, 420);
    auto* lay = new QVBoxLayout(dialog);
    auto* log = new QPlainTextEdit;
    log->setReadOnly(true);
    lay->addWidget(log, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    buttons->button(QDialogButtonBox::Close)->setEnabled(false);
    lay->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    auto* proc = new QProcess(dialog);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::readyRead, log, [proc, log] { log->appendPlainText(QString::fromLocal8Bit(proc->readAll()).trimmed()); });
    connect(proc, &QProcess::finished, dialog, [this, proc, log, buttons](int code, QProcess::ExitStatus) {
        log->appendPlainText(code == 0 ? tr("\nFinished.") : tr("\nFailed (exit code %1). Fix what is listed above and try again.").arg(code));
        buttons->button(QDialogButtonBox::Close)->setEnabled(true);
        if (code == 0) loadOverlay();
    });
    connect(proc, &QProcess::errorOccurred, dialog, [log, buttons](QProcess::ProcessError) {
#ifdef Q_OS_WIN
        log->appendPlainText(QStringLiteral("Could not start PowerShell to run the setup script."));
#else
        log->appendPlainText(tr("Could not start the setup script (is bash installed?)."));
#endif
        buttons->button(QDialogButtonBox::Close)->setEnabled(true);
    });
    dialog->show();
#ifdef Q_OS_WIN
    proc->start(QStringLiteral("powershell.exe"), {QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"), QStringLiteral("-File"),
                                                   QDir::toNativeSeparators(src + "/" + script), QStringLiteral("-Src"), QDir::toNativeSeparators(src),
                                                   QStringLiteral("-Dest"), QDir::toNativeSeparators(dest)});
#else
    proc->start(QStringLiteral("bash"), {src + "/" + script, src, dest});
#endif
#endif
}

void MainWindow::loadOverlay() {
    loading_settings = true;
    const QSignalBlocker b1(upscaler_combo), b2(scale_combo), b3(sharpness_combo), b4(framegen_combo), b5(hdr_paper_combo), b6(hdr_peak_combo),
        b7(present_combo), b8(jitter_check), b9(hdr_check), b10(fps_check), b11(ultra_check), b12(hdr_highlights_combo), b13(hdr_colour_combo);
    overlay.load(package.overlayFile());

    upscaler_ids = QStringList{QStringLiteral("off"), QStringLiteral("fsr1")} + FindPluginIds(package.pluginsParent(), QStringLiteral("upscaler"), {DataLayout::Default().pluginsDir()});
    upscaler_combo->clear();
    for (const auto& id : upscaler_ids) {
        upscaler_combo->addItem(id == QLatin1String("off")    ? tr("Off")
                                : id == QLatin1String("fsr1") ? tr("FSR 1 (spatial)")
                                : id == QLatin1String("fsr3") ? tr("FSR 3.1 (temporal)")
                                : id == QLatin1String("dlss") ? tr("NVIDIA DLSS")
                                                              : id);
    }
    upscaler_combo->setCurrentIndex(qMax(0, upscaler_ids.indexOf(overlay.value(QStringLiteral("upscaler"), QStringLiteral("off")))));

    framegen_ids = QStringList{QStringLiteral("off"), QStringLiteral("builtin"), QStringLiteral("builtin3"), QStringLiteral("builtin4")} + FindPluginIds(package.pluginsParent(), QStringLiteral("framegen"), {DataLayout::Default().pluginsDir()});
    if (!framegen_ids.contains(QStringLiteral("fsr3")) && FindPluginIds(package.pluginsParent(), QStringLiteral("upscaler"), {DataLayout::Default().pluginsDir()}).contains(QStringLiteral("fsr3"))) {
        framegen_ids << QStringLiteral("fsr3"); // the FSR 3 library carries its frame generation
    }
    framegen_combo->clear();
    for (const auto& id : framegen_ids) {
        framegen_combo->addItem(id == QLatin1String("off")        ? tr("60 fps (the game's own)")
                                : id == QLatin1String("builtin")  ? tr("120 fps (built-in frame generation)")
                                : id == QLatin1String("builtin3") ? tr("180 fps (built-in frame generation)")
                                : id == QLatin1String("builtin4") ? tr("240 fps (built-in frame generation)")
                                : id == QLatin1String("fsr3")     ? tr("120 fps (FSR 3 frame generation)")
                                : id == QLatin1String("dlss")     ? tr("120 fps (NVIDIA DLSS frame generation)")
                                                                  : tr("120 fps (%1)").arg(id));
    }
    framegen_combo->setCurrentIndex(qMax(0, framegen_ids.indexOf(overlay.value(QStringLiteral("framegen"), QStringLiteral("off")))));

    scale_combo->setCurrentIndex(qBound(0, overlay.intValue(QStringLiteral("quality"), 0), scale_combo->count() - 1));
    sharpness_combo->setCurrentIndex(qBound(0, overlay.intValue(QStringLiteral("sharpness"), 3), 3));
    jitter_check->setChecked(overlay.intValue(QStringLiteral("jitter"), 0) != 0);
    hdr_check->setChecked(overlay.intValue(QStringLiteral("hdr"), 0) != 0);
    hdr_paper_combo->setCurrentIndex(qBound(0, overlay.intValue(QStringLiteral("hdr_paper"), 1), 4));
    hdr_peak_combo->setCurrentIndex(qBound(0, overlay.intValue(QStringLiteral("hdr_peak"), 0), 7));
    hdr_highlights_combo->setCurrentIndex(qBound(0, overlay.intValue(QStringLiteral("hdr_highlights"), 2), 3));
    hdr_colour_combo->setCurrentIndex(qBound(0, overlay.intValue(QStringLiteral("hdr_colour"), 0), 1));
    hdr_paper_combo->setEnabled(hdr_check->isChecked());
    hdr_peak_combo->setEnabled(hdr_check->isChecked());
    hdr_highlights_combo->setEnabled(hdr_check->isChecked());
    hdr_colour_combo->setEnabled(hdr_check->isChecked());
    present_combo->setCurrentIndex(qBound(0, overlay.intValue(QStringLiteral("present"), 0), 2));
    fps_check->setChecked(overlay.intValue(QStringLiteral("fps"), 0) != 0);
    ultra_check->setChecked(overlay.intValue(QStringLiteral("ultra"), 0) != 0);
    loading_settings = false;
    loadSharedRows();
}

// The in-game menu (F10) has its own Output resolution, Graphics quality and Speed limit rows. A choice there is saved in the overlay
// settings file and wins, so the Play and Graphics tabs show it (and a change here is written there too): before, the launcher kept
// showing its own value after the game had changed it.
namespace {
constexpr int kSpeedSteps[] = {50, 75, 100, 125, 150, 200};
}

void MainWindow::loadSharedRows() {
    if (!native_res_combo || !docked_combo || !limit_check || !limit_spin) return;
    const QSignalBlocker b1(native_res_combo), b2(docked_combo), b3(limit_check), b4(limit_spin);
    const bool was_loading = loading_settings;
    loading_settings = true;
    // resolution: 0 = launcher setting, 1..4 = 720p, 1080p, 1440p, 4K (the launcher's own order).
    if (const int r = overlay.intValue(QStringLiteral("resolution"), 0); r >= 1 && r <= 4) {
        native_res_combo->setCurrentIndex(r - 1);
        QSettings().setValue(QStringLiteral("native_output_resolution"), r - 1);
    }
    // graphics: 0 = launcher setting, 1 = low (handheld), 2 = high (docked); the launcher's combo is handheld 0, docked 1.
    if (const int g = overlay.intValue(QStringLiteral("graphics"), 0); g == 1 || g == 2) docked_combo->setCurrentIndex(g == 2 ? 1 : 0);
    // speed_percent: 0 = no limit, otherwise one of the menu's steps; anything else leaves the launcher's value in charge.
    const int sp = overlay.intValue(QStringLiteral("speed_percent"), -1);
    if (sp == 0) {
        limit_check->setChecked(false);
    } else if (std::find(std::begin(kSpeedSteps), std::end(kSpeedSteps), sp) != std::end(kSpeedSteps)) {
        limit_check->setChecked(true);
        limit_spin->setValue(sp);
    }
    limit_spin->setEnabled(limit_check->isChecked());
    loading_settings = was_loading;
}

void MainWindow::saveSharedRow(const QString& key, int value) {
    if (loading_settings || game.state() != QProcess::NotRunning || package.root().isEmpty()) return;
    overlay.load(package.overlayFile());
    overlay.setInt(key, value);
    if (!overlay.save()) status_label->setText(tr("Could not write %1").arg(overlay.path()));
}

void MainWindow::saveOverlay() {
    if (loading_settings || game.state() != QProcess::NotRunning || package.root().isEmpty()) return;
    // Re-read first, so anything the game saved since (the speed limit, the resolution rows) is kept.
    overlay.load(package.overlayFile());
    overlay.setValue(QStringLiteral("upscaler"), upscaler_ids.value(upscaler_combo->currentIndex(), QStringLiteral("off")));
    overlay.setValue(QStringLiteral("framegen"), framegen_ids.value(framegen_combo->currentIndex(), QStringLiteral("off")));
    overlay.setInt(QStringLiteral("quality"), scale_combo->currentIndex());
    overlay.setInt(QStringLiteral("sharpness"), sharpness_combo->currentIndex());
    overlay.setInt(QStringLiteral("jitter"), jitter_check->isChecked() ? 1 : 0);
    overlay.setInt(QStringLiteral("hdr"), hdr_check->isChecked() ? 1 : 0);
    overlay.setInt(QStringLiteral("hdr_paper"), hdr_paper_combo->currentIndex());
    overlay.setInt(QStringLiteral("hdr_peak"), hdr_peak_combo->currentIndex());
    overlay.setInt(QStringLiteral("hdr_highlights"), hdr_highlights_combo->currentIndex());
    overlay.setInt(QStringLiteral("hdr_colour"), hdr_colour_combo->currentIndex());
    overlay.setInt(QStringLiteral("present"), present_combo->currentIndex());
    overlay.setInt(QStringLiteral("fps"), fps_check->isChecked() ? 1 : 0);
    overlay.setInt(QStringLiteral("ultra"), ultra_check->isChecked() ? 1 : 0);
    if (!overlay.save()) {
        status_label->setText(tr("Could not write %1").arg(overlay.path()));
    }
}

QWidget* MainWindow::buildPluginsTab() {
    plugins_page = new PluginsPage;
    connect(plugins_page, &PluginsPage::addRequested, this, [this] {
        const QString zip = QFileDialog::getOpenFileName(this, tr("Select a plugin zip"), {}, tr("Zip files (*.zip)"));
        if (zip.isEmpty()) return;
        const auto report = Plugin::InspectZip(zip);
        if (!report.valid) {
            QMessageBox::warning(this, tr("Add plugin"), tr("This zip is not a usable plugin:\n%1").arg(report.error));
            return;
        }
        const QString root = package.root();
        runImport([zip, root](QString* error, const std::function<bool(int, int, const QString&)>& progress) {
            return Plugin::Install(zip, root, error, progress);
        });
    });
    connect(plugins_page, &PluginsPage::enableRequested, this, [this](const QString& id, bool on) {
        QString error;
        if (!ModAddon::SetModEnabled(package.root(), id, on, &error)) QMessageBox::warning(this, tr("Plugins"), error);
        refreshMods();
        if (id == QLatin1String("more-than-ctgp")) syncMorePlugin(); // its made folders follow the switch
        syncTextMerge();
    });
    connect(plugins_page, &PluginsPage::removeRequested, this, [this](const QString& id) {
        if (QMessageBox::question(this, tr("Remove plugin"), tr("Remove the plugin %1? Your settings for it are kept.").arg(id)) != QMessageBox::Yes) return;
        QString error;
        if (!Plugin::Remove(package.root(), id, &error)) QMessageBox::warning(this, tr("Plugins"), error);
        refreshMods();
        if (id == QLatin1String("more-than-ctgp")) syncMorePlugin();
        syncTextMerge();
    });
    return plugins_page;
}

QWidget* MainWindow::buildModsTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* note = new QLabel(tr("Mods for the game. Standard Mario Kart 8 Deluxe data mods work: a folder or zip with a romfs (and exefs) folder, "
                               "in the usual layouts (plain, Atmosphere's atmosphere/contents/..., or yuzu's load/...). Their files are layered over "
                               "the game's own. Code patches (exefs, IPS) cannot be applied to this recompiled build and are marked. Imported mods "
                               "are kept with the game (see the Storage tab)."));
    note->setWordWrap(true);
    mods_list = new QListWidget;
    mod_details = new QLabel;
    mod_details->setWordWrap(true);
    mod_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mod_progress = new QProgressBar;
    mod_progress->hide();

    mod_import_button = new QPushButton(tr("Convert CTGP DX zip…"));
    mod_add_folder_button = new QPushButton(tr("Add mod folder…"));
    mod_add_zip_button = new QPushButton(tr("Add mod zip…"));
    mod_toggle_button = new QPushButton(tr("Enable"));
    mod_disable_button = new QPushButton(tr("Disable"));
    mod_remove_button = new QPushButton(tr("Remove"));
    mod_recomp_button = new QPushButton(tr("About this conversion"));
    mod_data_button = new QPushButton(tr("Update CTGP DX data…"));
    mod_data_button->setToolTip(tr("Your CTGP DX was added by an older launcher: its data lacks the music sets, so the in-race music switch and the "
                                   "now-playing banner cannot work. Choose the CTGP DX zip again to read them (the tracks are not copied again)."));
    connect(mod_data_button, &QPushButton::clicked, this, [this] { updateCtgpData(); });
    mod_move_in_button = new QPushButton(tr("Move to More than CTGP"));
    mod_move_in_button->setToolTip(tr("Moves this kart, character or track mod into the More than CTGP plugin (More tab), where it can be a new "
                                      "kart, a new character slot or an extra track instead of replacing the original. Nothing is lost: "
                                      "\"Move from More than CTGP…\" brings the mod folder back as it was."));
    mod_move_out_button = new QPushButton(tr("Move from More than CTGP…"));
    mod_move_out_button->setToolTip(tr("Moves karts, characters and tracks from the More than CTGP plugin back here as plain mods."));
    connect(mod_move_in_button, &QPushButton::clicked, this, [this] {
        if (importing || game.state() != QProcess::NotRunning) return;
        const QString config_dir = QFileInfo(package.configFile()).absolutePath();
        const QStringList courses = PluginMigrate::CourseFolders(Plugin::PluginsDir(package.root()));
        QStringList moved, skipped, errors;
        for (const int row : selectedModRows()) {
            if (row <= 0 || row - 1 >= mod_entries.size()) continue;
            const ModAddon::ModEntry m = mod_entries[row - 1];
            if (PluginMigrate::Classify(m.path, courses) == PluginMigrate::Kind::None) {
                skipped << m.name;
                continue;
            }
            // the mod leaves the Mods tab: drop it from the off list first, so a mod of the same name added later is not off
            if (!m.enabled) ModAddon::SetModEnabled(package.root(), m.name, true, nullptr);
            QStringList slugs;
            QString error;
            if (PluginMigrate::MoveIn(m.path, m.enabled, config_dir, courses, &slugs, &error)) {
                moved << QStringLiteral("%1 (%2)").arg(m.name, slugs.join(QStringLiteral(", ")));
            } else {
                if (!m.enabled) ModAddon::SetModEnabled(package.root(), m.name, false, nullptr);
                errors << m.name + QStringLiteral(": ") + error;
            }
        }
        mods_list->clearSelection();
        refreshMods();
        syncTextMerge();
        QString text;
        if (!moved.isEmpty()) text += tr("Now on the More tab (choose there how each is used):\n%1").arg(moved.join(QLatin1Char('\n')));
        if (!skipped.isEmpty())
            text += (text.isEmpty() ? QString() : QStringLiteral("\n\n")) +
                    tr("Left here (not a single kart, character or track):\n%1").arg(skipped.join(QLatin1Char('\n')));
        if (!errors.isEmpty()) QMessageBox::warning(this, tr("Move to More than CTGP"), (text.isEmpty() ? QString() : text + QStringLiteral("\n\n")) + errors.join(QLatin1Char('\n')));
        else if (!text.isEmpty()) QMessageBox::information(this, tr("Move to More than CTGP"), text);
    });
    connect(mod_move_out_button, &QPushButton::clicked, this, [this] { moveModsFromPlugin(); });
    // Several mods can be selected (Ctrl/Shift click, Ctrl+A): Enable, Disable, Remove and Move act on all of them.
    mods_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    connect(mods_list, &QListWidget::itemSelectionChanged, this, [this] { refreshMods(); });
    // Each mod has its own check box: ticking turns it on, clearing turns it off (the folder is renamed, nothing is deleted).
    connect(mods_list, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        if (importing || game.state() != QProcess::NotRunning) return;
        const int row = mods_list->row(item);
        const bool want = item->checkState() == Qt::Checked;
        QString error;
        bool ok = true;
        // 2026-12-17: CTGP DX and other mods are no longer exclusive (menus are merged per member, drivers load natively; races
        // checked with CTGP DX, character slots and other mods on together).
        if (row == 0) {
            if (ModAddon::CtgpState(package.root()) != ModAddon::State::NotImported) ok = ModAddon::SetCtgpEnabled(package.root(), want, &error);
        } else if (row - 1 < mod_entries.size() && mod_entries[row - 1].enabled != want) {
            ok = ModAddon::SetModEnabled(package.root(), mod_entries[row - 1].name, want, &error);
        }
        if (!ok) QMessageBox::warning(this, tr("Mods"), error);
        refreshMods();
        syncTextMerge();
    });
    connect(mod_import_button, &QPushButton::clicked, this, &MainWindow::importCtgp);
    connect(mod_add_folder_button, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Select a mod folder (or a folder of mods)"));
        if (dir.isEmpty()) return;
        // A folder that is itself a mod, or a folder holding several mods (one per sub-folder).
        QStringList sources;
        const QDir d(dir);
        const bool is_mod = QFileInfo(d.filePath(QStringLiteral("romfs"))).isDir() || QFileInfo(d.filePath(QStringLiteral("exefs"))).isDir() ||
                            QFileInfo(d.filePath(QStringLiteral("atmosphere"))).isDir();
        if (is_mod) sources << dir;
        else for (const auto& sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) sources << d.filePath(sub);
        const QString root = package.root();
        runImport([sources, root](QString* error, const std::function<bool(int, int, const QString&)>& progress) {
            bool any = false;
            for (const auto& s : sources) {
                QString e;
                if (ModAddon::ImportModFolder(s, root, &e, progress)) any = true;
                else if (!e.contains(QLatin1String("No romfs or exefs")) && error) *error += e + QLatin1Char('\n'); // sub-folders that are not mods stay quiet
            }
            if (!any && error && error->isEmpty()) *error = QStringLiteral("No mods found in that folder.");
            return any || (error && !error->isEmpty());
        });
    });
    connect(mod_add_zip_button, &QPushButton::clicked, this, [this] {
        const QStringList zips = QFileDialog::getOpenFileNames(this, tr("Select mod zips"), {}, tr("Zip files (*.zip)"));
        if (zips.isEmpty()) return;
        const QString root = package.root();
        runImport([zips, root](QString* error, const std::function<bool(int, int, const QString&)>& progress) {
            bool any = false;
            for (const auto& z : zips) {
                QString e;
                if (ModAddon::ImportModZip(z, root, &e, progress)) any = true;
                else if (error) *error += QFileInfo(z).fileName() + QStringLiteral(": ") + e + QLatin1Char('\n');
            }
            return any;
        });
    });
    const auto set_selected = [this](bool on) {
        QStringList errors;
        for (const int row : selectedModRows()) {
            QString error;
            bool ok = true;
            if (row == 0) {
                const auto state = ModAddon::CtgpState(package.root());
                if (state != ModAddon::State::NotImported && (state == ModAddon::State::Enabled) != on) ok = ModAddon::SetCtgpEnabled(package.root(), on, &error);
            } else if (row - 1 < mod_entries.size() && mod_entries[row - 1].enabled != on) {
                ok = ModAddon::SetModEnabled(package.root(), mod_entries[row - 1].name, on, &error);
            }
            if (!ok) errors << error;
        }
        if (!errors.isEmpty()) QMessageBox::warning(this, tr("Mods"), errors.join(QLatin1Char('\n')));
        refreshMods();
        syncTextMerge();
    };
    connect(mod_toggle_button, &QPushButton::clicked, this, [set_selected] { set_selected(true); });
    connect(mod_disable_button, &QPushButton::clicked, this, [set_selected] { set_selected(false); });
    connect(mod_remove_button, &QPushButton::clicked, this, [this] {
        QList<int> rows;
        QStringList names;
        for (const int row : selectedModRows()) {
            if (row == 0 && ModAddon::CtgpState(package.root()) == ModAddon::State::NotImported) continue;
            if (row > 0 && row - 1 >= mod_entries.size()) continue;
            rows << row;
            names << (row == 0 ? tr("CTGP DX") : mod_entries[row - 1].name);
        }
        if (rows.isEmpty()) return;
        const QString question = rows.size() == 1 ? tr("Delete %1 from the game folder?").arg(names.first())
                                                  : tr("Delete these %1 mods from the game folder?\n\n%2").arg(rows.size()).arg(names.join(QLatin1Char('\n')));
        if (QMessageBox::question(this, tr("Remove mod"), question) != QMessageBox::Yes) return;
        QStringList errors;
        for (int i = 0; i < rows.size(); ++i) {
            QString error;
            const bool ok = rows[i] == 0 ? ModAddon::RemoveCtgp(package.root(), &error) : ModAddon::RemoveMod(package.root(), names[i], &error);
            if (!ok) errors << error;
        }
        if (!errors.isEmpty()) QMessageBox::warning(this, tr("Mods"), errors.join(QLatin1Char('\n')));
        mods_list->clearSelection();
        refreshMods();
        syncTextMerge();
    });
    connect(mod_recomp_button, &QPushButton::clicked, this, [this] {
        QMessageBox::information(this, tr("CTGP DX"), ModAddon::CodeRecompBlocker(mod_info));
    });
    connect(this, &MainWindow::importProgress, this, [this](int done, int total, const QString& name) {
        mod_progress->setMaximum(total);
        mod_progress->setValue(done);
        mod_progress->setFormat(QStringLiteral("%1 / %2  %3").arg(done).arg(total).arg(name));
    });
    connect(this, &MainWindow::importFinished, this, [this](bool ok, const QString& error) {
        importing = false;
        mod_progress->hide();
        if (!ok || !error.isEmpty()) QMessageBox::warning(this, tr("Import"), error.isEmpty() ? tr("Nothing was imported.") : error);
        refreshMods();
        // Only after a job that worked: a merge that failed (no built game yet) would fail again at once, and its message box
        // came back each time it was closed (GitHub #73).
        if (ok) syncTextMerge();
        if (start_after_merge && !headless && !importing) { // Play was pressed while the mods were being prepared
            start_after_merge = false;
            if (ok) QTimer::singleShot(0, this, [this] { launch(); });
        }
    });

    auto* buttons = new QHBoxLayout;
    buttons->addWidget(mod_add_folder_button);
    buttons->addWidget(mod_add_zip_button);
    buttons->addWidget(mod_import_button);
    buttons->addStretch();
    auto* buttons2 = new QHBoxLayout;
    buttons2->addWidget(mod_toggle_button);
    buttons2->addWidget(mod_disable_button);
    buttons2->addWidget(mod_remove_button);
    buttons2->addWidget(mod_move_in_button);
    buttons2->addWidget(mod_move_out_button);
    buttons2->addStretch();
    buttons2->addWidget(mod_recomp_button);
    buttons2->addWidget(mod_data_button);
    layout->addWidget(note);
    layout->addWidget(mods_list, 1);
    layout->addWidget(mod_details);
    layout->addWidget(mod_progress);
    layout->addLayout(buttons);
    layout->addLayout(buttons2);
    layout->addWidget(buildDlcBox());
    return page;
}

// Tabs the enabled plugins add (their tabs/*.json), after the built-in ones.
void MainWindow::refreshAchievements(bool announce) {
    // the save is only read; the launcher's own record lives beside its config
    const QString save = QDir(package.savesDir()).filePath(QStringLiteral("userdata.dat"));
    const QString store = QDir(QFileInfo(package.configFile()).absolutePath()).filePath(QStringLiteral("achievements.json"));
    const QStringList fresh = achievements_page->refresh(save, store);
    if (announce && !fresh.isEmpty()) {
        QString text = fresh.size() == 1 ? tr("New achievement: %1").arg(fresh.first()) : tr("New achievements:\n%1").arg(fresh.join(QLatin1Char('\n')));
        auto* box = new QMessageBox(QMessageBox::Information, tr("Achievement unlocked"), text, QMessageBox::Ok, this);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setModal(false);
        box->show();
    }
}

void MainWindow::refreshPluginTabs() {
    for (QWidget* w : std::as_const(plugin_tabs)) {
        const int i = tabs->indexOf(w);
        if (i >= 0) tabs->removeTab(i);
        w->deleteLater();
    }
    plugin_tabs.clear();
    const QString root = package.root();
    if (root.isEmpty()) return;
    const QString config_dir = QFileInfo(package.configFile()).absolutePath();
    Plugin::UpdateBuiltIn(root); // an older More than CTGP gets this launcher's pages (Characters ...)
    const QStringList enabled = ModAddon::EnabledModDirs(root);
    for (const Plugin::Manifest& m : Plugin::Installed(root)) {
        const QString folder = Plugin::FolderOf(root, m.id);
        if (!enabled.contains(folder)) continue;
        const QDir tabs_dir(folder + QStringLiteral("/tabs"));
        for (const QString& file : tabs_dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
            QFile f(tabs_dir.filePath(file));
            if (!f.open(QIODevice::ReadOnly)) continue;
            const QJsonObject tab = QJsonDocument::fromJson(f.readAll()).object();
            if (!Plugin::ValidateTab(tab).isEmpty()) continue;
            auto* page = new PluginTab(m.id, folder, config_dir, tab);
            if (m.id == QLatin1String("more-than-ctgp")) {
                // "Move to Mods tab" on the More tab's lists (the tab is rebuilt afterwards)
                connect(page, &PluginTab::moveToModsRequested, this, [this, config_dir](const QString& kind, const QStringList& slugs) {
                    QList<PluginMigrate::Entry> chosen;
                    for (const PluginMigrate::Entry& e : PluginMigrate::Library(config_dir))
                        if (PluginMigrate::KindName(e.kind).compare(kind, Qt::CaseInsensitive) == 0 && slugs.contains(e.slug)) chosen << e;
                    moveEntriesFromPlugin(chosen);
                });
                QStringList folders;
                QFile tf(QDir(Plugin::PluginsDir(root)).filePath(QStringLiteral("CTGP DX Cups/ctgp_tables.txt")));
                if (tf.open(QIODevice::ReadOnly))
                    for (const QByteArray& line : tf.readAll().split('\n'))
                        if (line.startsWith("course ")) folders << QString::fromUtf8(line.split(' ').value(2));
                // course names for "Made for: ...": the game's own texts (cached by the text merge) and CTGP's
                QList<QByteArray> messages;
                for (const QString& p : {QDir(ModAddon::VanillaUiDir(root)).filePath(QStringLiteral("UI/USen/message.sarc")),
                                         QDir(Plugin::PluginsDir(root)).filePath(QStringLiteral("CTGP DX Cups/romfs/UI/USen/message.sarc"))}) {
                    QFile mf(p);
                    if (mf.open(QIODevice::ReadOnly)) messages << mf.readAll();
                }
                tf.seek(0);
                const QMap<QString, QString> names = MoreCups::CourseNames(QString::fromUtf8(tf.readAll()), messages);
                page->setTrackModSource(QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp/tracks")), folders, names);
                page->setCharModSource(QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp/characters")));
                connect(page, &PluginTab::makePicturesRequested, this, [this, config_dir](const QStringList& slugs) { makeKartPictures(config_dir, slugs); });
                connect(page, &PluginTab::coursePicturesRequested, this, [this] { makeCoursePictures(); });
                const auto ctgp = ModAddon::CtgpState(root);
                page->setNotice(ctgp == ModAddon::State::Enabled ? QString()
                                : ctgp == ModAddon::State::NotImported
                                    ? tr("CTGP DX is not added (Mods tab → Convert CTGP DX zip…). Your Grand Prix cups and extra tracks are added onto "
                                         "CTGP DX's cup lines, so they need it.")
                                    : tr("CTGP DX is turned off (Mods tab). Your Grand Prix cups and extra tracks are added onto CTGP DX's cup lines, "
                                         "so they only appear with CTGP DX on. Tracks set to \"Replace the original\" work either way."));
            }
            page->setLocked(game.state() != QProcess::NotRunning);
            plugin_tabs << scrolled(page);
            LauncherChrome::AdoptPage(plugin_tabs.last()); // the checker shows through
            tabs->addTab(plugin_tabs.last(), page->title());
        }
    }
}

void MainWindow::refreshMods() {
    refreshPluginTabs();
    refreshHiRes();
    const QString root = package.root();
    const bool have_root = !root.isEmpty();
    const bool idle = !importing && game.state() == QProcess::NotRunning;
    const int keep_row = mods_list->currentRow();
    // the selection is kept by name (rows move when mods come and go)
    QStringList keep_selected;
    for (const int r : selectedModRows()) keep_selected << (r == 0 ? QStringLiteral("\x01ctgp") : r - 1 < mod_entries.size() ? mod_entries[r - 1].name : QString());
    const QSignalBlocker block(mods_list);
    mods_list->clear();
    const auto ctgp = have_root ? ModAddon::CtgpState(root) : ModAddon::State::NotImported;
    // While the game runs the boxes are shown but cannot be clicked: mods are read when the game starts and the game rewrites
    // its config (which holds the on/off list) when it quits, so a change now would be lost.
    const auto add_item = [this, idle](const QString& text, bool checkable, bool checked) {
        auto* item = new QListWidgetItem(text);
        item->setFlags(checkable && idle ? item->flags() | Qt::ItemIsUserCheckable : item->flags() & ~Qt::ItemIsUserCheckable);
        if (checkable) item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        mods_list->addItem(item);
    };
    add_item(ctgp == ModAddon::State::NotImported ? tr("CTGP DX  (not imported)")
             : ctgp == ModAddon::State::Enabled   ? tr("CTGP DX")
                                                  : tr("CTGP DX  (off)"),
             ctgp != ModAddon::State::NotImported, ctgp == ModAddon::State::Enabled);
    mod_entries = have_root ? ModAddon::ListMods(root) : QList<ModAddon::ModEntry>{};
    // plugins and the folders they make are on the Plugins tab, not here
    mod_entries.erase(std::remove_if(mod_entries.begin(), mod_entries.end(), [](const ModAddon::ModEntry& m) { return Plugin::IsPluginMade(m.path); }),
                      mod_entries.end());
    if (plugins_page) plugins_page->refresh(root, have_root ? ModAddon::EnabledModDirs(root) : QStringList(), !idle);
    for (const auto& m : mod_entries) {
        add_item(m.name + (m.has_exefs ? tr("  [has code patches]") : QString{}), true, m.enabled);
    }
    mods_list->setCurrentRow(qBound(0, keep_row < 0 ? 0 : keep_row, mods_list->count() - 1), QItemSelectionModel::NoUpdate);
    for (int r = 0; r < mods_list->count(); ++r)
        if (keep_selected.contains(r == 0 ? QStringLiteral("\x01ctgp") : mod_entries[r - 1].name)) mods_list->item(r)->setSelected(true);
    if (mods_list->selectedItems().isEmpty() && mods_list->currentItem()) mods_list->currentItem()->setSelected(true);
    const QList<int> selected = selectedModRows();
    const int row = selected.size() == 1 ? selected.first() : mods_list->currentRow();

    QString text;
    bool selected_enabled = true, selected_exists = true;
    if (row <= 0) {
        switch (ctgp) {
        case ModAddon::State::NotImported:
            text = tr("CTGP DX is not added yet. Choose your own CTGP Deluxe zip (the release for Mario Kart 8 Deluxe, the one with an "
                      "atmosphere/contents folder) and its 16 cups and 64 tracks are added next to the game's own, with CTGP's cup screen, names, "
                      "pictures and music. None of the game's courses are changed. On the cup screen, L / R scroll to the CTGP cups.");
            selected_exists = false;
            break;
        case ModAddon::State::Enabled:
        case ModAddon::State::Disabled: {
            selected_enabled = ctgp == ModAddon::State::Enabled;
            text = selected_enabled ? tr("CTGP DX: added, enabled. 16 more cups on the cup screen (L / R scroll to them); the game's own courses are untouched.")
                                    : tr("CTGP DX: added, turned off (the game plays normally).");
            text += QLatin1Char('\n') + ModAddon::CodeRecompBlocker(mod_info);
            break;
        }
        }
    } else if (row - 1 < mod_entries.size()) {
        const auto& m = mod_entries[row - 1];
        selected_enabled = m.enabled;
        text = tr("%1: %2, %3 files (%4 MB).").arg(m.name, m.enabled ? tr("enabled") : tr("disabled")).arg(m.files).arg(m.bytes / (1024 * 1024));
        text += QLatin1Char('\n') + (m.has_romfs ? tr("Data (romfs): applied over the game's files.") : tr("No romfs data."));
        if (m.has_exefs) text += QLatin1Char('\n') + tr("Code patches (exefs): this recompiled build cannot apply them, so they are ignored.");
    } else {
        selected_exists = false;
    }
    if (game.state() != QProcess::NotRunning)
        text = tr("<b>The game is running.</b> Quit it to change mods: they are read when the game starts.") + QStringLiteral("<br>") +
               text.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    else if (importing) text = tr("Importing… the list unlocks when it is done.") + QLatin1Char('\n') + text;
    mod_details->setTextFormat(game.state() != QProcess::NotRunning ? Qt::RichText : Qt::PlainText);
    mod_details->setText(text);
    mod_import_button->setEnabled(have_root && idle);
    mod_add_folder_button->setEnabled(have_root && idle);
    mod_add_zip_button->setEnabled(have_root && idle);
    // what the selection can do: turn on the ones that are off, turn off the ones that are on, remove, move
    int can_enable = 0, can_disable = 0, can_remove = 0;
    for (const int r : selected) {
        if (r == 0) {
            if (ctgp == ModAddon::State::NotImported) continue;
            ++can_remove;
            ++(ctgp == ModAddon::State::Enabled ? can_disable : can_enable);
        } else if (r - 1 < mod_entries.size()) {
            ++can_remove;
            ++(mod_entries[r - 1].enabled ? can_disable : can_enable);
        }
    }
    const auto counted = [](const QString& text, int n) { return n > 1 ? QStringLiteral("%1 (%2)").arg(text).arg(n) : text; };
    if (selected.size() > 1)
        text = tr("%1 mods selected: %2 on, %3 off. Enable, Disable, Remove and Move act on all of them.").arg(selected.size()).arg(can_disable).arg(can_enable);
    Q_UNUSED(selected_enabled);
    Q_UNUSED(selected_exists);
    mod_toggle_button->setEnabled(idle && can_enable > 0);
    mod_toggle_button->setText(counted(tr("Enable"), can_enable));
    mod_disable_button->setEnabled(idle && can_disable > 0);
    mod_disable_button->setText(counted(tr("Disable"), can_disable));
    mod_remove_button->setEnabled(idle && can_remove > 0);
    mod_remove_button->setText(counted(tr("Remove"), can_remove));
    // More than CTGP installed: kart / character / single-track mods can move into it, and back
    const bool more = have_root && moreCtgpInstalled();
    mod_move_in_button->setVisible(more);
    mod_move_out_button->setVisible(more);
    mod_move_out_button->setEnabled(idle);
    PluginMigrate::Kind kind = PluginMigrate::Kind::None;
    int movable = 0;
    if (more) {
        const QStringList courses = PluginMigrate::CourseFolders(Plugin::PluginsDir(root));
        for (const int r : selected) {
            if (r <= 0 || r - 1 >= mod_entries.size()) continue;
            const PluginMigrate::Kind k = PluginMigrate::Classify(mod_entries[r - 1].path, courses);
            if (k == PluginMigrate::Kind::None) continue;
            kind = movable++ == 0 ? k : PluginMigrate::Kind::None;
        }
    }
    mod_move_in_button->setEnabled(idle && movable > 0);
    mod_move_in_button->setText(movable > 1                              ? tr("Move %1 mods to More than CTGP").arg(movable)
                                : kind == PluginMigrate::Kind::Kart      ? tr("Move kart to More than CTGP")
                                : kind == PluginMigrate::Kind::Character ? tr("Move character to More than CTGP")
                                : kind == PluginMigrate::Kind::Track     ? tr("Move track to More than CTGP")
                                                                         : tr("Move to More than CTGP"));
    // An older import has no music sets, cup icons or ceremony files in its data: offered only then.
    const QString ctgp_dir = QDir(root).filePath(QStringLiteral("mods/%1/CTGP DX Cups").arg(QLatin1String(ModAddon::kMk8dTitleId)));
    mod_data_button->setVisible(row <= 0 && ctgp != ModAddon::State::NotImported && have_root &&
                                !CtgpConvert::TablesCurrent(ctgp_dir));
    mod_data_button->setEnabled(idle);
    mod_recomp_button->setEnabled(row <= 0 && ctgp != ModAddon::State::NotImported);
    mod_recomp_button->setToolTip(tr("Shows why the pack's code cannot be recompiled into this build yet."));
}

void MainWindow::runImport(const std::function<bool(QString*, const std::function<bool(int, int, const QString&)>&)>& job) {
    importing = true;
    import_cancel = false;
    mod_progress->setValue(0);
    mod_progress->show();
    refreshMods();
    QThread* worker = QThread::create([this, job] {
        QString error;
        const bool ok = job(&error, [this](int done, int total, const QString& name) {
            emit importProgress(done, total, name);
            return !import_cancel.load();
        });
        emit importFinished(ok, error);
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

namespace {

// Reads the game's own UI/<lang>/message.sarc files (no mods, update applied) into `dir`; the game exits after writing them.
bool DumpVanillaUi(const QString& exe, const QString& workDir, const QStringList& args, QProcessEnvironment env, const QString& dir, QString* error) {
    QDir(dir).removeRecursively();
    QProcess dump;
    env.insert(QStringLiteral("KARTRECOMP_ROMFS_DUMP"), QStringLiteral("tree=UI=%1/UI=message.sarc").arg(dir));
    env.insert(QStringLiteral("KARTRECOMP_NO_MODS"), QStringLiteral("1"));
    dump.setProcessEnvironment(env);
    dump.setWorkingDirectory(workDir);
    dump.start(exe, args);
    if (!dump.waitForFinished(240000) || dump.exitCode() != 0) {
        if (error) *error = QStringLiteral("Could not read the game's message files (is the game package set up?)");
        return false;
    }
    return true;
}

// Reads the game's own menu archives (UI/cmn/*.sarc, no mods) into `dir`/UI/cmn for the menu merge.
bool DumpVanillaMenus(const QString& exe, const QString& workDir, const QStringList& args, QProcessEnvironment env, const QString& dir, QString* error) {
    QProcess dump;
    env.insert(QStringLiteral("KARTRECOMP_ROMFS_DUMP"), QStringLiteral("tree=UI/cmn=%1/UI/cmn").arg(dir));
    env.insert(QStringLiteral("KARTRECOMP_NO_MODS"), QStringLiteral("1"));
    dump.setProcessEnvironment(env);
    dump.setWorkingDirectory(workDir);
    dump.start(exe, args);
    if (!dump.waitForFinished(240000) || dump.exitCode() != 0 || !QFileInfo::exists(QDir(dir).filePath(QStringLiteral("UI/cmn/menu.sarc")))) {
        if (error) *error = QStringLiteral("Could not read the game's menu files (is the game package set up?)");
        return false;
    }
    return true;
}

// The game's kart files (Kart/: bodies, their paint, arms; ~150 MB) into `dir`/Kart, for drawing kart pictures.
bool DumpVanillaKarts(const QString& exe, const QString& workDir, const QStringList& args, QProcessEnvironment env, const QString& dir, QString* error) {
    QProcess dump;
    env.insert(QStringLiteral("KARTRECOMP_ROMFS_DUMP"), QStringLiteral("tree=Kart=%1/Kart").arg(dir));
    env.insert(QStringLiteral("KARTRECOMP_NO_MODS"), QStringLiteral("1"));
    dump.setProcessEnvironment(env);
    dump.setWorkingDirectory(workDir);
    dump.start(exe, args);
    if (!dump.waitForFinished(240000) || dump.exitCode() != 0 || !QFileInfo::exists(QDir(dir).filePath(QStringLiteral("Kart/Body")))) {
        if (error) *error = QStringLiteral("Could not read the game's kart files (is the game package set up?)");
        return false;
    }
    return true;
}

// The game's Booster Course Pass trophy (Trophy/C1_1, from the DLC) into `dir`/Trophy/C1_1, for CTGP's ceremony trophies.
bool DumpVanillaTrophy(const QString& exe, const QString& workDir, const QStringList& args, QProcessEnvironment env, const QString& dir, QString* error) {
    QProcess dump;
    env.insert(QStringLiteral("KARTRECOMP_ROMFS_DUMP"), QStringLiteral("tree=Trophy/C1_1=%1/Trophy/C1_1").arg(dir));
    env.insert(QStringLiteral("KARTRECOMP_NO_MODS"), QStringLiteral("1"));
    dump.setProcessEnvironment(env);
    dump.setWorkingDirectory(workDir);
    dump.start(exe, args);
    // Without the DLC there is no such trophy: not an error, the cups then keep the game's own trophies.
    if (!dump.waitForFinished(240000)) {
        if (error) *error = QStringLiteral("Could not read the game's trophy files");
        return false;
    }
    return true;
}

QString MenuBaseline() {
    return QDir(QFileInfo(BuilderPaths::Detect().hotList).absolutePath()).filePath(QStringLiteral("ui_cmn_hashes.txt"));
}

} // namespace

void MainWindow::syncTextMerge() {
    const QString root = package.root();
    if (importing || root.isEmpty()) return;
    // The merges read the game's own files through the built game: before Setup has built it there is nothing to merge with; the
    // next change (or Play) after the build does it.
    if (!IsBuilt(DataLayout::Default(), BuilderPaths::Detect().engineVersion)) return;
    const bool text = ModAddon::NeedsTextMerge(root), menus = ModAddon::NeedsMenuMerge(root);
    const double aspect = wantedUiAspect();
    if (!text && !menus) {
        QString error;
        if (!ModAddon::HasTextConflict(root)) ModAddon::UpdateTextMerge(root, {}, &error); // removes a stale merged copy when the conflict is gone
        ModAddon::UpdateMenuMerge(root, {}, {}, &error, nullptr); // same for menus (only removes when nothing needs merging)
        if (aspect <= 0.0 && ModAddon::NeedsAspectUi(root, 0.0)) ModAddon::UpdateAspectUi(root, 0.0, {}, &error); // back to 16:9
        if (aspect <= 0.0 || !ModAddon::NeedsAspectUi(root, aspect)) return;
    }
    const QStringList args = package.launchArguments(false);
    const auto env = package.launchEnvironment();
    const QString exe = package.executable(), workDir = package.workingDirectory();
    runImport([root, args, env, exe, workDir, text, menus, aspect](QString* error, const std::function<bool(int, int, const QString&)>& progress) {
        const QString vanilla = ModAddon::VanillaUiDir(root);
        if (text) {
            progress(0, 2, QStringLiteral("merging mod texts"));
            if (!QFileInfo::exists(QDir(vanilla).filePath(QStringLiteral("UI/USen/message.sarc"))) && !DumpVanillaUi(exe, workDir, args, env, vanilla, error)) return false;
            if (!ModAddon::UpdateTextMerge(root, vanilla, error)) return false;
        }
        if (menus) {
            progress(1, 2, QStringLiteral("adapting menu mods to this game version"));
            if (!QFileInfo::exists(QDir(vanilla).filePath(QStringLiteral("UI/cmn/menu.sarc"))) && !DumpVanillaMenus(exe, workDir, args, env, vanilla, error)) return false;
            if (!ModAddon::UpdateMenuMerge(root, vanilla, MenuBaseline(), error, nullptr)) return false;
        }
        // The ultrawide UI starts from the archives above (merged menus, mods), so it is made last.
        if (aspect > 0.0 && ModAddon::NeedsAspectUi(root, aspect)) {
            progress(1, 2, QStringLiteral("making the UI layouts for the aspect ratio"));
            if (!QFileInfo::exists(QDir(vanilla).filePath(QStringLiteral("UI/cmn/menu.sarc"))) && !DumpVanillaMenus(exe, workDir, args, env, vanilla, error)) return false;
            if (!ModAddon::UpdateAspectUi(root, aspect, vanilla, error)) return false;
        }
        progress(2, 2, QStringLiteral("done"));
        return true;
    });
}

double MainWindow::wantedUiAspect() const {
    if (!wide_combo) return 0.0;
    switch (wide_combo->currentIndex()) {
    case 1: { // match the screen
        const QScreen* screen = QGuiApplication::primaryScreen();
        if (!screen) return 0.0;
        const QSize sz = screen->size();
        const double a = sz.height() > 0 ? static_cast<double>(sz.width()) / sz.height() : 0.0;
        if (std::abs(a - 16.0 / 9.0) < 0.01) return 0.0;                      // a 16:9 screen needs nothing
        return a >= 1.32 ? a : 0.0;                                             // 4:3 and wider (narrower stays letterboxed)
    }
    case 2: return 64.0 / 27.0;
    case 3: return 32.0 / 9.0;
    case 4: return 16.0 / 10.0;
    case 5: return 4.0 / 3.0;
    default: return 0.0;
    }
}

void MainWindow::updateCtgpData() {
    const QString zip = QFileDialog::getOpenFileName(this, tr("Select the CTGP DX zip"), {}, tr("Zip files (*.zip)"));
    if (zip.isEmpty()) return;
    const QString root = package.root();
    const QString out = QDir(root).filePath(QStringLiteral("mods/%1/CTGP DX Cups").arg(QLatin1String(ModAddon::kMk8dTitleId)));
    QString error;
    if (!CtgpConvert::RefreshTables(zip, out, &error)) {
        QMessageBox::warning(this, tr("CTGP DX"), error);
        return;
    }
    appendLog(tr("CTGP DX data updated from %1\n").arg(QFileInfo(zip).fileName()));
    refreshMods();
}

void MainWindow::importCtgp() {
    const QString zip = QFileDialog::getOpenFileName(this, tr("Select the CTGP DX zip"), {}, tr("Zip files (*.zip)"));
    if (zip.isEmpty()) return;
    const auto info = ModAddon::AnalyzeCtgpPack(zip);
    if (!info.valid) {
        QMessageBox::warning(this, tr("CTGP DX"), info.error);
        return;
    }
    mod_info = info;
    if (QMessageBox::question(this, tr("Add CTGP DX"),
                              tr("This adds CTGP DX's 64 tracks as extra cups. None of the game's own courses are changed or replaced.\n\n%1\n\n"
                                 "It takes a few minutes and about 6 GB (the tracks are 4.6 GB, a cached copy of the game's menu files 1.3 GB). Continue?").arg(ModAddon::CodeRecompBlocker(info))) != QMessageBox::Yes) return;
    const QString root = package.root();
    const QString out = QDir(root).filePath(QStringLiteral("mods/%1/CTGP DX Cups").arg(QLatin1String(ModAddon::kMk8dTitleId)));
    // Where the converted mod goes; an older conversion (or a disabled one) is replaced.
    const QStringList args = package.launchArguments(false);
    const auto env = package.launchEnvironment();
    const QString exe = package.executable(), workDir = package.workingDirectory();
    runImport([zip, root, out, args, env, exe, workDir](QString* error, const std::function<bool(int, int, const QString&)>& progress) {
        // The game's own message files come from the game itself (it can list and extract its RomFS), so the names are edited in the user's copy.
        const QString tmp = ModAddon::VanillaUiDir(root);
        if (!DumpVanillaUi(exe, workDir, args, env, tmp, error)) return false;
        CtgpConvert::Options options;
        QFile::remove(QDir(root).filePath(QStringLiteral("extra_cups.txt"))); // the old in-game "Extra cup" list is not used any more
        // The game's own menu archives, for CTGP's cup screen and race HUD layouts (merged member by member).
        if (!QFileInfo::exists(QDir(tmp).filePath(QStringLiteral("UI/cmn/menu.sarc"))) && !DumpVanillaMenus(exe, workDir, args, env, tmp, error)) return false;
        options.vanilla_cmn_dir = QDir(tmp).filePath(QStringLiteral("UI/cmn"));
        options.baseline_path = MenuBaseline();
        QString old_error;
        ModAddon::SetModEnabled(root, QStringLiteral("CTGP DX (tracks)"), false, &old_error); // the old slot-replacing conversion must not stay on
        // CTGP DX only, as on a console: the ceremony extras (background, trophy with the cup's emblem) are the More than CTGP plugin's
        return CtgpConvert::Convert(zip, tmp, out, options, error, progress);
    });
}

void MainWindow::appendLog(const QString& text) {
    // suyu colours its console output; strip the ANSI escapes for the log view.
    static const QRegularExpression ansi(QStringLiteral("\x1b\\[[0-9;]*m"));
    QString clean = text;
    clean.remove(ansi);
    log_view->moveCursor(QTextCursor::End);
    log_view->insertPlainText(clean);
    log_view->moveCursor(QTextCursor::End);
}

void MainWindow::showTab(const QString& title_part) {
    if (title_part.startsWith(QLatin1Char('#'))) return tabs->setCurrentIndex(title_part.mid(1).toInt()); // "#n": the n-th tab (any language)
    for (int i = 0; i < tabs->count(); ++i)
        if (tabs->tabText(i).compare(title_part, Qt::CaseInsensitive) == 0) return tabs->setCurrentIndex(i); // exact title first
    for (int i = 0; i < tabs->count(); ++i)
        if (tabs->tabText(i).contains(title_part, Qt::CaseInsensitive)) tabs->setCurrentIndex(i);
}

namespace {
bool CopyTree(const QString& from, const QString& to) {
    if (!QDir().mkpath(to)) return false;
    const QDir src(from);
    for (const QFileInfo& f : src.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
        const QString target = QDir(to).filePath(f.fileName());
        if (f.isDir() ? !CopyTree(f.filePath(), target) : !QFile::copy(f.filePath(), target)) return false;
    }
    return true;
}
} // namespace

// "Make missing course pictures" (More than CTGP's Tracks page): every extra track without a course picture gets one taken by the game.
// The game runs once per track, hidden and silent, in its photo mode (course_photo.h, KARTRECOMP_PHOTO_SLOT): the track's intro camera
// is moved to the same kind of spot on every course (just past the finish line, looking down the road) and the intro frame is kept.
// The run uses a throwaway copy of the settings and of the save folder, so neither of the user's own changes.
int MainWindow::makeCoursePictures(bool ask) {
    const auto tell = [this, ask](bool warning, const QString& title, const QString& text) {
        if (!ask) std::fprintf(stderr, "%s\n", qPrintable(text));
        else if (warning) QMessageBox::warning(this, title, text);
        else QMessageBox::information(this, title, text);
    };
    const QString root = package.root();
    if (importing || root.isEmpty() || game.state() != QProcess::NotRunning) return -1;
    if (!moreCtgpEnabled()) {
        tell(false, tr("Course pictures"), tr("More than CTGP is not turned on."));
        return -1;
    }
    if (!package.problems().isEmpty() || !IsBuilt(DataLayout::Default(), BuilderPaths::Detect().engineVersion)) {
        tell(false, tr("Course pictures"), tr("The pictures are taken by the game itself: build the game on the Setup tab first."));
        return -1;
    }
    if (ModAddon::CtgpState(root) != ModAddon::State::Enabled) {
        tell(false, tr("Course pictures"), tr("Extra tracks are raced from CTGP DX's cup lines: turn CTGP DX on (Mods tab) first."));
        return -1;
    }
    const QString config_dir = QFileInfo(package.configFile()).absolutePath();
    const QString tracks = QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp/tracks"));
    const QString mods = Plugin::PluginsDir(root);
    QString error;
    if (!TrackMod::SyncMods(tracks, mods, Plugin::LoadSettings(config_dir, QStringLiteral("more-than-ctgp")), &error)) {
        tell(true, tr("Track mods"), error);
        return -1;
    }
    // the same preparation as Play: the extra tables, and which tracks still have no picture
    QProcessEnvironment env = launchEnvironment();
    const QStringList pending = env.value(QStringLiteral("KARTRECOMP_GRID_SLOTS")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (pending.isEmpty()) {
        tell(false, tr("Course pictures"), tr("Every extra track already has a course picture."));
        return 0;
    }
    if (ask && QMessageBox::question(this, tr("Course pictures"),
                              tr("%n extra track(s) have no course picture. The game starts once per track, hidden and without sound, and takes "
                                 "one from just past the finish line (about 40 seconds each). Your settings and save are not changed.", "", int(pending.size())))
        != QMessageBox::Yes)
        return 0;
    QList<TrackMod::Imported> chosen;
    for (const auto& t : TrackMod::List(tracks))
        if (pending.contains(t.slug)) chosen << t;
    const DataLayout layout = DataLayout::Default();
    const QString work = QDir(layout.cacheRoot).filePath(QStringLiteral("course-photo"));
    const QString saves = env.value(QStringLiteral("KARTRECOMP_SAVE_DIR"), QDir(layout.dataRoot).filePath(QStringLiteral("saves")));
    const QString config_file = package.configFile();
    const QString app = env.value(QStringLiteral("KARTRECOMP_APP_NAME"), QStringLiteral("kartrecomp"));
    // a picture run: hidden, silent, 16:9, no Discord status, no online room, no traces
    for (const QString& key : env.keys())
        if (key.startsWith(QLatin1String("KARTRECOMP_ROOM")) || key.startsWith(QLatin1String("KARTRECOMP_NVN_")) || key.startsWith(QLatin1String("KARTRECOMP_PIN")))
            env.remove(key);
    for (const char* key : {"KARTRECOMP_STATUS_FILE", "KARTRECOMP_ASPECT", "KARTRECOMP_UI_WIDE"}) env.remove(QLatin1String(key));
    env.insert(QStringLiteral("SUYU_CMD_CAPTURE_HEADLESS"), QStringLiteral("1"));
    env.insert(QStringLiteral("SDL_AUDIODRIVER"), QStringLiteral("dummy"));
    env.insert(QStringLiteral("KARTRECOMP_NATIVE_HEIGHT"), QStringLiteral("1080"));
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), QDir(work).filePath(QStringLiteral("config")));
    env.insert(QStringLiteral("KARTRECOMP_SAVE_DIR"), QDir(work).filePath(QStringLiteral("saves")));
    env.insert(QStringLiteral("KARTRECOMP_TAS_DIR"), QDir(work).filePath(QStringLiteral("tas")));
    const QStringList args = package.launchArguments(false) << QStringLiteral("-t");
    const QString exe = package.executable(), workDir = package.workingDirectory();
    connect(this, &MainWindow::importFinished, this, [this] { refreshPluginTabs(); }, Qt::SingleShotConnection);
    runImport([=](QString* error, const std::function<bool(int, int, const QString&)>& progress) {
        QDir(work).removeRecursively();
        const QString settings_copy = QDir(work).filePath(QStringLiteral("config/%1/%2").arg(app, QFileInfo(config_file).fileName()));
        QSaveFile script(QDir(work).filePath(QStringLiteral("tas/script0-1.txt")));
        if (!QDir().mkpath(QFileInfo(settings_copy).path()) || !QFile::copy(config_file, settings_copy) ||
            (QFileInfo::exists(saves) && !CopyTree(saves, QDir(work).filePath(QStringLiteral("saves")))) || !QDir().mkpath(QDir(work).filePath(QStringLiteral("tas"))) ||
            !script.open(QIODevice::WriteOnly) || script.write(CoursePhoto::Script()) < 0 || !script.commit()) {
            if (error) *error = QStringLiteral("Could not prepare %1").arg(work);
            return false;
        }
        QStringList failed;
        bool cancelled = false;
        for (int i = 0; i < chosen.size() && !cancelled; ++i) {
            const TrackMod::Imported& t = chosen[i];
            if (!progress(i, int(chosen.size()), t.name)) break;
            const QString picture = QDir(tracks).filePath(t.slug + QStringLiteral("/intro.ppm"));
            QFile::remove(picture); // a blank frame from an earlier try
            QFile in(QDir(tracks).filePath(QStringLiteral("%1/romfs/Course/%2/course_muunt.byaml").arg(t.slug, t.folder)));
            QString why;
            const QByteArray map = in.open(QIODevice::ReadOnly) ? CoursePhoto::FinishLineCamera(in.readAll(), &why) : QByteArray();
            const QString photo = QDir(mods).filePath(QStringLiteral("More track - %1/romfs/%2").arg(t.slug, CoursePhoto::PhotoMapPath(t.slug)));
            QSaveFile out(photo);
            if (map.isEmpty() || !QDir().mkpath(QFileInfo(photo).path()) || !out.open(QIODevice::WriteOnly) || out.write(map) != map.size() || !out.commit()) {
                failed << t.name + QStringLiteral(": ") + (why.isEmpty() ? QStringLiteral("its map could not be read") : why);
                continue;
            }
            QProcessEnvironment run = env;
            run.insert(QStringLiteral("KARTRECOMP_PHOTO_SLOT"), t.slug);
            run.insert(QStringLiteral("KARTRECOMP_GRID_SLOTS"), QLatin1Char(',') + t.slug + QLatin1Char(','));
            QProcess p;
            p.setProcessEnvironment(run);
            p.setWorkingDirectory(workDir);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.setStandardOutputFile(QProcess::nullDevice());
            p.start(exe, args);
            QElapsedTimer clock;
            clock.start();
            // the engine quits by itself once the picture is taken; 3 minutes covers a slow first start (shaders)
            while (!p.waitForFinished(500)) {
                if (p.state() == QProcess::NotRunning) break;
                if (!progress(i, int(chosen.size()), t.name)) cancelled = true;
                if (cancelled || clock.elapsed() > 180000) {
                    p.kill();
                    p.waitForFinished(10000);
                    break;
                }
            }
            QDir(QFileInfo(photo).path()).removeRecursively();
            if (!cancelled && !QFileInfo::exists(picture)) failed << t.name + QStringLiteral(": the game did not reach the track");
        }
        QDir(work).removeRecursively();
        if (!failed.isEmpty() && error) *error = failed.join(QLatin1Char('\n'));
        return failed.isEmpty();
    });
    return 1;
}

void MainWindow::makeKartPictures(const QString& config_dir, const QStringList& slugs) {
    const QString root = package.root();
    if (importing || root.isEmpty()) return;
    if (!IsBuilt(DataLayout::Default(), BuilderPaths::Detect().engineVersion)) {
        QMessageBox::information(this, tr("Kart pictures"), tr("The pictures are drawn from the game's own kart files: build the game on the Setup tab first."));
        return;
    }
    const QString karts = QDir(config_dir).filePath(QStringLiteral("plugins/more-than-ctgp/karts"));
    QList<KartMod::Imported> chosen;
    for (const auto& k : KartMod::List(karts))
        if (slugs.contains(k.slug) && k.kind == KartMod::Body) chosen << k; // tires and gliders bring their own pictures
    const QStringList args = package.launchArguments(false);
    const auto env = package.launchEnvironment();
    const QString exe = package.executable(), workDir = package.workingDirectory();
    // the Karts page shows the new pictures once the job is over (the tab is rebuilt from the files)
    connect(this, &MainWindow::importFinished, this, [this] { refreshPluginTabs(); }, Qt::SingleShotConnection);
    runImport([root, args, env, exe, workDir, karts, chosen](QString* error, const std::function<bool(int, int, const QString&)>& progress) {
        // the game's own files, read once (no mods) into the cache shared with the menu merge
        const QString game = ModAddon::VanillaUiDir(root);
        progress(0, int(chosen.size()) + 1, QStringLiteral("reading the game's kart files"));
        if (!QFileInfo::exists(QDir(game).filePath(QStringLiteral("Kart/Body"))) && !DumpVanillaKarts(exe, workDir, args, env, game, error)) return false;
        if (!QFileInfo::exists(QDir(game).filePath(QStringLiteral("UI/cmn/menu.sarc"))) && !DumpVanillaMenus(exe, workDir, args, env, game, error)) return false;
        QStringList failed;
        for (int i = 0; i < chosen.size(); ++i) {
            const KartMod::Imported& k = chosen[i];
            if (!progress(i + 1, int(chosen.size()) + 1, k.name)) return false;
            QString e;
            const QImage picture = KartPicture::Make(QDir(karts).filePath(k.slug), game, k.body, KartPicture::BaseIcon(game, k.body), &e);
            const QString path = KartMod::PicturePath(karts, k);
            if (picture.isNull() || !QDir().mkpath(QFileInfo(path).path()) || !picture.save(path)) failed << k.name + QStringLiteral(": ") + (e.isEmpty() ? path : e);
        }
        if (!failed.isEmpty() && error) *error = failed.join('\n');
        return failed.isEmpty();
    });
}
