// SPDX-License-Identifier: GPL-3.0-or-later
// Discord Rich Presence over Discord's local IPC (a Unix socket on Linux, a named pipe on Windows): no Discord library, nothing is
// sent anywhere but to the Discord app running on the same computer. The presence shows the course being raced and for how long.
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QStringList>

#include "game_status.h"

class DiscordPresence : public QObject {
    Q_OBJECT
public:
    explicit DiscordPresence(QObject* parent = nullptr);

    /// One IPC frame: opcode and length (both little-endian 32-bit), then the JSON.
    static QByteArray Frame(int opcode, const QJsonObject& payload);
    /// The activity for a game state ("Racing on Mario Kart Stadium", elapsed time since the course loaded).
    static QJsonObject Activity(const GameStatus::State& state, qint64 started_fallback);
    /// Where Discord's IPC socket may be, in the order to try.
    static QStringList SocketCandidates();

    void setApplicationId(const QString& id) { app_id = id.trimmed(); }
    bool enabled() const { return !app_id.isEmpty(); }
    /// Connects (when not yet) and shows `state`; with no connection (Discord not running) it keeps trying at the next update.
    void update(const GameStatus::State& state, qint64 started_fallback);
    void clear();
    bool connected() const { return ready; }

private:
    void connectNow();
    void send(int opcode, const QJsonObject& payload);
    void flush();

    QLocalSocket socket;
    QString app_id;
    bool ready = false;
    bool handshaken = false;
    QByteArray inbox;
    QJsonObject pending; ///< the last activity, sent once the handshake answered
    bool have_pending = false;
    qint64 last_connect_try = 0;
    int nonce = 0;
};
