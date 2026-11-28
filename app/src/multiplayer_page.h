// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's Online play tab, two separate ways to play with others:
// - Rooms: the game's Wireless Play over a multiplayer room (a relay server, compatible with the suyu/yuzu-family room servers);
//   the engine joins a room, or hosts one on this machine and joins it (docs/NATIVE_ENGINE.md, "Multiplayer rooms").
// - Nextendo Network: the game's Online Play against Nextendo's servers with a Nextendo account (docs/NEXTENDO.md; game 4.0.1 only).
// Everything is off until one of them is chosen.
#pragma once

#include <QProcessEnvironment>
#include <QWidget>

class NextendoAuth;
class QButtonGroup;
class QComboBox;
class QCheckBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

class MultiplayerPage : public QWidget {
    Q_OBJECT
public:
    explicit MultiplayerPage(QWidget* parent = nullptr);
    /// The engine's switches for the chosen mode (nothing when online play is off).
    void apply(QProcessEnvironment& env) const;
    /// What is wrong with the settings (empty when they are usable or online play is off).
    QString problem() const;
    /// Where the Nextendo sign-in is kept (the launcher's config folder) and the installed game version ("4.0.1", "3.0.4").
    void setAccountFile(const QString& path);
    void setGameVersion(const QString& version);
    /// Right before the game starts: renews the Nextendo tokens when Nextendo is chosen (waits up to 15 s). False with `error` when
    /// the game should not start (sign in again).
    bool prepareLaunch(QString* error);

    /// The game started / stopped: with Nextendo, the online session (presence, heartbeat, friend list) runs meanwhile.
    void gameRunning(bool running);
    /// The name the game shows for the player: the Nextendo username (first 10 characters) in Nextendo mode when signed in,
    /// otherwise the Profile name field.
    QString playerName() const;

    enum Online { Off = 0, Rooms = 1, Nextendo = 2 };
    Online online() const;

private:
    QString friendsFile() const;
    enum Mode { Host = 0, Join = 1 };
    void save() const;
    void refresh();
    int mode() const;
    /// What the others type in to join (address:port of this computer).
    QString joinDetails() const;

    /// The room nickname: the field, or the profile name when it is empty.
    QString roomNickname() const;

    void refreshNextendo();

    QLineEdit* profile_name = nullptr;
    QComboBox* online_combo = nullptr;
    QGroupBox* nextendo_box = nullptr;
    QLabel* nextendo_status = nullptr;
    QPushButton* nextendo_sign_in = nullptr;
    QPushButton* nextendo_sign_out = nullptr;
    QLineEdit* nextendo_client = nullptr;
    QLineEdit* nextendo_server = nullptr;
    QLineEdit* nextendo_nat = nullptr;
    NextendoAuth* auth = nullptr;
    QString game_version;
    QLabel* rooms_how = nullptr;
    QGroupBox* settings = nullptr;
    QButtonGroup* modes = nullptr;
    QLineEdit* nickname = nullptr;
    QLineEdit* room_name = nullptr;
    QSpinBox* members = nullptr;
    QLineEdit* address = nullptr;
    QSpinBox* port = nullptr;
    QLineEdit* password = nullptr;
    QLabel* host_addresses = nullptr;
    QPushButton* copy_details = nullptr;
    QLabel* hint = nullptr;
};
