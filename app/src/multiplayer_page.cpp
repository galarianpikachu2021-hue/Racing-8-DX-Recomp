// SPDX-License-Identifier: GPL-3.0-or-later
#include "multiplayer_page.h"

#include <QFileInfo>
#include "nextendo_auth.h"

#include <algorithm>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QJsonObject>
#include <QStandardPaths>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkInterface>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {
constexpr int kDefaultPort = 24872; // the room servers' default

/// This computer's IPv4 addresses on its networks (what people on the same network type in; people elsewhere need the public one).
QStringList LocalAddresses() {
    QStringList out;
    for (const QHostAddress& a : QNetworkInterface::allAddresses()) {
        if (a.protocol() != QAbstractSocket::IPv4Protocol || a.isLoopback() || a.isLinkLocal()) continue;
        out << a.toString();
    }
    return out;
}
} // namespace

MultiplayerPage::MultiplayerPage(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("Play with other people over the internet, in one of two ways: <b>Rooms</b> play the game's <i>Wireless "
                                "Play</i> through a small relay server that one player hosts from this launcher; <b>Nextendo Network</b> "
                                "plays the game's <i>Online Play</i> on Nextendo's servers with a Nextendo account."));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    // The console profile's name: what the game shows for you (Wireless Play's lobby, so what friends see).
    auto* profile_row = new QWidget;
    auto* profile_layout = new QFormLayout(profile_row);
    profile_layout->setContentsMargins(0, 0, 0, 0);
    profile_name = new QLineEdit;
    profile_name->setMaxLength(10);
    profile_name->setPlaceholderText(tr("leave empty to keep the current name"));
    profile_name->setToolTip(tr("Your console profile's name (up to 10 characters). The game shows it for you, and friends see it in "
                                "Wireless Play. It is saved in the game's profile when the game starts."));
    profile_layout->addRow(tr("Profile name:"), profile_name);
    layout->addWidget(profile_row);

    auto* online_row = new QWidget;
    auto* online_form = new QFormLayout(online_row);
    online_form->setContentsMargins(0, 0, 0, 0);
    online_combo = new QComboBox;
    online_combo->addItems({tr("Off"), tr("Rooms (Wireless Play over a relay server)"), tr("Nextendo Network (Online Play)")});
    online_form->addRow(tr("<b>Online play:</b>"), online_combo);
    layout->addWidget(online_row);

    settings = new QGroupBox(tr("Room"));
    auto* form = new QFormLayout(settings);
    auto* mode_row = new QWidget;
    auto* mode_layout = new QHBoxLayout(mode_row);
    mode_layout->setContentsMargins(0, 0, 0, 0);
    modes = new QButtonGroup(this);
    auto* host_button = new QRadioButton(tr("Host a room on this computer"));
    auto* join_button = new QRadioButton(tr("Join a room"));
    modes->addButton(host_button, Host);
    modes->addButton(join_button, Join);
    mode_layout->addWidget(host_button);
    mode_layout->addWidget(join_button);
    mode_layout->addStretch();
    form->addRow(tr("I want to:"), mode_row);

    nickname = new QLineEdit;
    nickname->setMaxLength(20);
    nickname->setPlaceholderText(tr("empty: your profile name"));
    nickname->setToolTip(tr("Your name in the room (4 to 20 letters, digits, spaces, . _ -). Empty: the profile name above."));
    form->addRow(tr("Room nickname:"), nickname);

    room_name = new QLineEdit;
    room_name->setMaxLength(40);
    room_name->setPlaceholderText(tr("Racing 8 DX Recomp"));
    form->addRow(tr("Room name:"), room_name);
    members = new QSpinBox;
    members->setRange(2, 16);
    form->addRow(tr("Players in the room:"), members);

    address = new QLineEdit;
    address->setPlaceholderText(tr("the host's address, e.g. 203.0.113.7 or rooms.example.org"));
    form->addRow(tr("Room address:"), address);

    port = new QSpinBox;
    port->setRange(1, 65535);
    form->addRow(tr("Port (UDP):"), port);
    password = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    password->setPlaceholderText(tr("optional; everyone in the room uses the same one"));
    form->addRow(tr("Room password:"), password);

    host_addresses = new QLabel;
    host_addresses->setWordWrap(true);
    host_addresses->setTextInteractionFlags(Qt::TextSelectableByMouse);
    copy_details = new QPushButton(tr("Copy join details"));
    copy_details->setToolTip(tr("Copies this computer's address and the port, to send to the people who join."));
    auto* host_row = new QWidget;
    auto* host_layout = new QHBoxLayout(host_row);
    host_layout->setContentsMargins(0, 0, 0, 0);
    host_layout->addWidget(host_addresses, 1);
    host_layout->addWidget(copy_details);
    form->addRow(tr("This computer:"), host_row);
    layout->addWidget(settings);

    nextendo_box = new QGroupBox(tr("Nextendo Network"));
    auto* nform = new QFormLayout(nextendo_box);
    nextendo_status = new QLabel;
    nextendo_status->setWordWrap(true);
    nform->addRow(tr("Account:"), nextendo_status);
    auto* nbuttons = new QWidget;
    auto* nb = new QHBoxLayout(nbuttons);
    nb->setContentsMargins(0, 0, 0, 0);
    nextendo_sign_in = new QPushButton(tr("Sign in with Nextendo"));
    nextendo_sign_in->setToolTip(tr("Opens nextendo.network in your browser; you sign in there (the launcher never sees your password)."));
    nextendo_sign_out = new QPushButton(tr("Sign out"));
    nb->addWidget(nextendo_sign_in);
    nb->addWidget(nextendo_sign_out);
    nb->addStretch();
    nform->addRow(QString(), nbuttons);
    nextendo_client = new QLineEdit;
    nextendo_client->setPlaceholderText(tr("built in (%1); only to use another registered application").arg(QLatin1String(NextendoAuth::kClientId)));
    nform->addRow(tr("Client id:"), nextendo_client);
    nextendo_server = new QLineEdit;
    nextendo_server->setPlaceholderText(tr("automatic (nex.nextendo.network); only for a private server"));
    nform->addRow(tr("Server address:"), nextendo_server);
    nextendo_nat = new QLineEdit;
    nextendo_nat->setPlaceholderText(tr("automatic (nat.nextendo.network); only for a private server"));
    nform->addRow(tr("NAT check address:"), nextendo_nat);
    auto* nnote = new QLabel(tr("Needs a Nextendo account (confirmed e-mail, linked Discord) and a game built from the <b>4.0.1</b> update: "
                                "Nextendo only accepts that version. In the game, choose <i>Online Play</i>."));
    nnote->setWordWrap(true);
    nform->addRow(nnote);
    layout->addWidget(nextendo_box);
    auth = new NextendoAuth(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + QStringLiteral("/nextendo_account.json"), this);

    hint = new QLabel;
    hint->setWordWrap(true);
    layout->addWidget(hint);
    rooms_how = new QLabel(tr("<b>How to play in a room:</b> everyone chooses Rooms here and presses Play. In the game, open <i>Wireless "
                              "Play</i>: one player chooses <i>Create Room</i>, the others pick that session from the lobby list. "
                              "Games of different versions (3.0.4 / 4.0.1) cannot play together."));
    rooms_how->setWordWrap(true);
    layout->addWidget(rooms_how);
    layout->addStretch();

    // Settings (the old Multiplayer tab's "mode" 1 = join, 2 = host, 0 = off carries over).
    QSettings s;
    const int old_mode = s.value(QStringLiteral("multiplayer/mode"), 0).toInt();
    // online/mode: 0 off, 1 rooms, 2 Nextendo. Older launchers only had "multiplayer/enabled" (= rooms).
    const int online_mode = s.contains(QStringLiteral("online/mode")) ? s.value(QStringLiteral("online/mode")).toInt()
                                                                      : (s.value(QStringLiteral("multiplayer/enabled"), old_mode != 0).toBool() ? 1 : 0);
    online_combo->setCurrentIndex(std::clamp(online_mode, 0, 2));
    nextendo_client->setText(s.value(QStringLiteral("nextendo/client_id")).toString());
    nextendo_server->setText(s.value(QStringLiteral("nextendo/server")).toString());
    nextendo_nat->setText(s.value(QStringLiteral("nextendo/nat")).toString());
    const int m = s.contains(QStringLiteral("multiplayer/role")) ? s.value(QStringLiteral("multiplayer/role")).toInt() : (old_mode == 1 ? Join : Host);
    modes->button(m == Join ? Join : Host)->setChecked(true);
    nickname->setText(s.value(QStringLiteral("multiplayer/nickname")).toString());
    profile_name->setText(s.value(QStringLiteral("profile/name")).toString());
    room_name->setText(s.value(QStringLiteral("multiplayer/room_name")).toString());
    address->setText(s.value(QStringLiteral("multiplayer/address")).toString());
    port->setValue(s.value(QStringLiteral("multiplayer/port"), kDefaultPort).toInt());
    password->setText(s.value(QStringLiteral("multiplayer/password")).toString());
    members->setValue(s.value(QStringLiteral("multiplayer/members"), 8).toInt());

    const auto changed = [this] {
        save();
        refresh();
    };
    connect(online_combo, &QComboBox::currentIndexChanged, this, changed);
    for (auto* e : {nextendo_client, nextendo_server, nextendo_nat}) connect(e, &QLineEdit::textChanged, this, changed);
    connect(nextendo_sign_in, &QPushButton::clicked, this, [this] {
        if (auth->busy()) {
            auth->cancel();
            refreshNextendo();
            return;
        }
        const QString id = nextendo_client->text().trimmed();
        auth->signIn(id.isEmpty() ? QString::fromLatin1(NextendoAuth::kClientId) : id);
        refreshNextendo();
    });
    connect(nextendo_sign_out, &QPushButton::clicked, this, [this, changed] {
        auth->signOut();
        changed();
    });
    connect(auth, &NextendoAuth::signedIn, this, [changed](const QString&) { changed(); });
    connect(auth, &NextendoAuth::failed, this, [this, changed](const QString& why) {
        changed();
        hint->setText(QStringLiteral("<span style='color:#c33'>%1</span>").arg(why.toHtmlEscaped()));
    });
    connect(modes, &QButtonGroup::idToggled, this, [changed](int, bool on) {
        if (on) changed();
    });
    for (auto* e : {profile_name, nickname, room_name, address, password}) connect(e, &QLineEdit::textChanged, this, changed);
    for (auto* b : {port, members}) connect(b, &QSpinBox::valueChanged, this, changed);
    connect(copy_details, &QPushButton::clicked, this, [this] {
        if (auto* clip = QApplication::clipboard()) clip->setText(joinDetails());
        hint->setText(tr("Copied: %1").arg(joinDetails().toHtmlEscaped()));
    });
    refresh();
}

int MultiplayerPage::mode() const {
    return modes->checkedId() == Join ? Join : Host;
}

MultiplayerPage::Online MultiplayerPage::online() const { return static_cast<Online>(std::clamp(online_combo->currentIndex(), 0, 2)); }

void MultiplayerPage::setAccountFile(const QString& path) {
    if (path.isEmpty() || path == auth->accountFile()) return;
    auth->deleteLater();
    auth = new NextendoAuth(path, this);
    const auto changed = [this] {
        save();
        refresh();
    };
    connect(auth, &NextendoAuth::signedIn, this, [changed](const QString&) { changed(); });
    connect(auth, &NextendoAuth::failed, this, [this, changed](const QString& why) {
        changed();
        hint->setText(QStringLiteral("<span style='color:#c33'>%1</span>").arg(why.toHtmlEscaped()));
    });
    refresh();
}

QString MultiplayerPage::friendsFile() const {
    return QFileInfo(auth->accountFile()).absolutePath() + QStringLiteral("/nextendo_friends.json");
}

QString MultiplayerPage::playerName() const {
    if (online() == Nextendo) {
        const QString user = auth->account().value(QStringLiteral("username")).toString().trimmed();
        if (!user.isEmpty()) return user.left(10); // a console profile name holds 10 characters
    }
    return profile_name->text().trimmed();
}

void MultiplayerPage::gameRunning(bool running) {
    if (running && online() == Nextendo && problem().isEmpty()) auth->startSession(friendsFile());
    else if (!running) auth->stopSession();
}

bool MultiplayerPage::prepareLaunch(QString* error) {
    if (online() != Nextendo) return true;
    if (const QString p = problem(); !p.isEmpty()) {
        if (error) *error = p;
        return false;
    }
    const bool ok = auth->refreshForLaunch(error);
    refresh();
    return ok;
}

void MultiplayerPage::setGameVersion(const QString& version) {
    game_version = version;
    refresh();
}

void MultiplayerPage::refreshNextendo() {
    const QJsonObject acc = auth->account();
    const QString name = acc.value(QStringLiteral("display_name")).toString(acc.value(QStringLiteral("username")).toString());
    if (auth->busy()) nextendo_status->setText(tr("Waiting for the browser sign-in…"));
    else if (acc.value(QStringLiteral("access_token")).toString().isEmpty()) nextendo_status->setText(tr("not signed in"));
    else nextendo_status->setText(tr("signed in as <b>%1</b>").arg((name.isEmpty() ? tr("(unknown)") : name).toHtmlEscaped()));
    nextendo_sign_in->setText(auth->busy() ? tr("Cancel sign-in") : tr("Sign in with Nextendo"));
    nextendo_sign_out->setEnabled(!auth->busy() && !acc.isEmpty());
}

void MultiplayerPage::save() const {
    QSettings s;
    const bool rooms = online() == Rooms;
    s.setValue(QStringLiteral("online/mode"), static_cast<int>(online()));
    s.setValue(QStringLiteral("multiplayer/enabled"), rooms); // older launchers
    s.setValue(QStringLiteral("multiplayer/role"), mode());
    s.setValue(QStringLiteral("multiplayer/mode"), rooms ? (mode() == Join ? 1 : 2) : 0); // older launchers
    s.setValue(QStringLiteral("nextendo/client_id"), nextendo_client->text().trimmed());
    s.setValue(QStringLiteral("nextendo/server"), nextendo_server->text().trimmed());
    s.setValue(QStringLiteral("nextendo/nat"), nextendo_nat->text().trimmed());
    s.setValue(QStringLiteral("multiplayer/nickname"), nickname->text());
    s.setValue(QStringLiteral("profile/name"), profile_name->text());
    s.setValue(QStringLiteral("multiplayer/room_name"), room_name->text());
    s.setValue(QStringLiteral("multiplayer/address"), address->text());
    s.setValue(QStringLiteral("multiplayer/port"), port->value());
    s.setValue(QStringLiteral("multiplayer/password"), password->text());
    s.setValue(QStringLiteral("multiplayer/members"), members->value());
}

QString MultiplayerPage::joinDetails() const {
    const QStringList local = LocalAddresses();
    const QString where = local.isEmpty() ? tr("<your address>") : local.first();
    QString text = QStringLiteral("%1:%2").arg(where).arg(port->value());
    if (!password->text().isEmpty()) text += tr(" (password: %1)").arg(password->text());
    return text;
}

void MultiplayerPage::refresh() {
    const bool on = online() == Rooms;
    settings->setVisible(on);
    rooms_how->setVisible(on);
    nextendo_box->setVisible(online() == Nextendo);
    refreshNextendo();
    const QString nextendo_name = online() == Nextendo ? playerName() : QString();
    profile_name->setEnabled(nextendo_name.isEmpty());
    profile_name->setPlaceholderText(nextendo_name.isEmpty() ? tr("leave empty to keep the current name")
                                                             : tr("%1 (your Nextendo name, used while Nextendo is on)").arg(nextendo_name));
    if (!nextendo_name.isEmpty()) profile_name->setToolTip(tr("With Nextendo Network on, the game uses your Nextendo username."));
    const bool host = mode() == Host;
    settings->setEnabled(on);
    room_name->setEnabled(on && host);
    members->setEnabled(on && host);
    address->setEnabled(on && !host);
    copy_details->setEnabled(on && host);
    const QStringList local = LocalAddresses();
    host_addresses->setText(local.isEmpty() ? tr("no network found") : local.join(QStringLiteral(", ")) + tr(" (on your network)"));

    const QString p = problem();
    if (online() == Off) hint->setText(tr("Online play is off: the game plays as before (Wireless Play finds nothing, Online Play returns to the menu)."));
    else if (online() == Nextendo) hint->setText(p.isEmpty() ? tr("Ready: press Play and choose Online Play in the game.")
                                                             : QStringLiteral("<span style='color:#c33'>%1</span>").arg(p.toHtmlEscaped()));
    else if (!p.isEmpty()) hint->setText(QStringLiteral("<span style='color:#c33'>%1</span>").arg(p.toHtmlEscaped()));
    else if (host)
        hint->setText(tr("You host the room while the game runs. Players on your network join with the address above; players "
                         "elsewhere need your public address and UDP port %1 forwarded to this computer on your router.")
                          .arg(port->value()));
    else hint->setText(tr("The game joins the room when it starts; the host's session then appears in Wireless Play's lobby."));
}

QString MultiplayerPage::roomNickname() const {
    return nickname->text().trimmed().isEmpty() ? profile_name->text().trimmed() : nickname->text();
}

QString MultiplayerPage::problem() const {
    if (online() == Off) return {};
    if (online() == Nextendo) {
        if (!game_version.isEmpty() && game_version != QLatin1String("4.0.1"))
            return tr("Nextendo only accepts game version 4.0.1; this game is built from %1 (Setup: pick the 4.0.1 update).").arg(game_version);
        if (auth->account().value(QStringLiteral("access_token")).toString().isEmpty()) return tr("Sign in with Nextendo first.");
        return {};
    }
    static const QRegularExpression nick(QStringLiteral("^[a-zA-Z0-9._\\- ]{4,20}$"));
    if (!nick.match(roomNickname()).hasMatch())
        return tr("The room nickname must be 4 to 20 letters, digits, spaces, dots, dashes or underscores (it is the profile name "
                  "when left empty).");
    if (mode() == Join && address->text().trimmed().isEmpty()) return tr("Enter the room's address.");
    if (password->text().contains(QLatin1Char('@')) || password->text().contains(QLatin1Char(':')))
        return tr("The password cannot contain '@' or ':'.");
    return {};
}

void MultiplayerPage::apply(QProcessEnvironment& env) const {
    if (const QString name = playerName(); !name.isEmpty()) env.insert(QStringLiteral("KARTRECOMP_PROFILE_NAME"), name);
    if (online() == Off || !problem().isEmpty()) return;
    if (online() == Nextendo) {
        env.insert(QStringLiteral("KARTRECOMP_NEXTENDO"), QStringLiteral("1"));
        env.insert(QStringLiteral("KARTRECOMP_NEXTENDO_ACCOUNT"), auth->accountFile());
        env.insert(QStringLiteral("KARTRECOMP_NEXTENDO_FRIENDS"), friendsFile());
        if (!nextendo_server->text().trimmed().isEmpty()) env.insert(QStringLiteral("KARTRECOMP_NEXTENDO_SERVER"), nextendo_server->text().trimmed());
        if (!nextendo_nat->text().trimmed().isEmpty()) env.insert(QStringLiteral("KARTRECOMP_NEXTENDO_NAT"), nextendo_nat->text().trimmed());
        return;
    }
    const QString pass = password->text();
    if (mode() == Host) {
        env.insert(QStringLiteral("KARTRECOMP_ROOM_HOST"), QString::number(port->value()) + (pass.isEmpty() ? QString() : QLatin1Char(':') + pass));
        env.insert(QStringLiteral("KARTRECOMP_ROOM_NICK"), roomNickname());
        env.insert(QStringLiteral("KARTRECOMP_ROOM_MAX"), QString::number(members->value()));
        if (!room_name->text().trimmed().isEmpty()) env.insert(QStringLiteral("KARTRECOMP_ROOM_NAME"), room_name->text().trimmed());
    } else {
        env.insert(QStringLiteral("KARTRECOMP_ROOM"), roomNickname() + (pass.isEmpty() ? QString() : QLatin1Char(':') + pass) + QLatin1Char('@') +
                                                         address->text().trimmed() + QLatin1Char(':') + QString::number(port->value()));
    }
}
