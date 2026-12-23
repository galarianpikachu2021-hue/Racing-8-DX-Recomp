// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's Online play tab: Rooms.
// - Rooms: the game's Wireless Play over a multiplayer room (a relay server, compatible with the suyu/yuzu-family room servers);
//   the engine joins a room, or hosts one on this machine and joins it (docs/dev/NATIVE_ENGINE.md, "Multiplayer rooms").
// Everything is off until it is chosen.
#pragma once

#include <QProcessEnvironment>
#include <QWidget>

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
    /// The name the game shows for the player: the Profile name field.
    QString playerName() const;

    enum Online { Off = 0, Rooms = 1 };
    Online online() const;

private:
    enum Mode { Host = 0, Join = 1 };
    void save() const;
    void refresh();
    int mode() const;
    /// What the others type in to join (address:port of this computer).
    QString joinDetails() const;

    /// The room nickname: the field, or the profile name when it is empty.
    QString roomNickname() const;

    QLineEdit* profile_name = nullptr;
    QComboBox* online_combo = nullptr;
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
