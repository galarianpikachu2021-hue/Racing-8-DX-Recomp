// SPDX-License-Identifier: GPL-3.0-or-later
#include "discord_presence.h"

#include <QCoreApplication>
#include <cstring>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

DiscordPresence::DiscordPresence(QObject* parent) : QObject(parent) {
    connect(&socket, &QLocalSocket::readyRead, this, [this] {
        inbox += socket.readAll();
        while (inbox.size() >= 8) {
            int op = 0, len = 0;
            std::memcpy(&op, inbox.constData(), 4);
            std::memcpy(&len, inbox.constData() + 4, 4);
            if (len < 0 || len > (1 << 20)) {
                socket.abort();
                return;
            }
            if (inbox.size() < 8 + len) return;
            const QJsonObject o = QJsonDocument::fromJson(inbox.mid(8, len)).object();
            inbox.remove(0, 8 + len);
            if (op == 1 && o.value(QLatin1String("evt")).toString() == QLatin1String("READY")) {
                ready = true;
                flush();
            } else if (op == 2) { // closed by Discord
                socket.abort();
            }
        }
    });
    connect(&socket, &QLocalSocket::disconnected, this, [this] { ready = handshaken = false; inbox.clear(); });
}

QByteArray DiscordPresence::Frame(int opcode, const QJsonObject& payload) {
    const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    QByteArray out;
    out.resize(8);
    const int len = static_cast<int>(json.size());
    std::memcpy(out.data(), &opcode, 4); // x86-64 and ARM64 are little-endian, as Discord's wire format is
    std::memcpy(out.data() + 4, &len, 4);
    return out + json;
}

QJsonObject DiscordPresence::Activity(const GameStatus::State& state, qint64 started_fallback) {
    QJsonObject a;
    const QString course = GameStatus::CourseName(state.course);
    if (state.course.isEmpty()) {
        a.insert(QStringLiteral("details"), QStringLiteral("In the menus"));
    } else if (GameStatus::IsBattleCourse(state.course)) {
        a.insert(QStringLiteral("details"), QStringLiteral("Battling in %1").arg(course));
    } else {
        a.insert(QStringLiteral("details"), course.isEmpty() ? QStringLiteral("Racing") : QStringLiteral("Racing on %1").arg(course));
    }
    a.insert(QStringLiteral("state"), QStringLiteral("Mario Kart 8 Deluxe"));
    QJsonObject ts;
    ts.insert(QStringLiteral("start"), static_cast<double>(state.since > 0 ? state.since : started_fallback));
    a.insert(QStringLiteral("timestamps"), ts);
    QJsonObject assets;
    assets.insert(QStringLiteral("large_image"), QStringLiteral("kartrecomp"));
    assets.insert(QStringLiteral("large_text"), QStringLiteral("Racing 8 DX Recomp"));
    a.insert(QStringLiteral("assets"), assets);
    QJsonObject button;
    button.insert(QStringLiteral("label"), QStringLiteral("Racing 8 DX Recomp"));
    button.insert(QStringLiteral("url"), QStringLiteral("https://github.com/galarianpikachu2021-hue/Racing-8-DX-Recomp"));
    a.insert(QStringLiteral("buttons"), QJsonArray{button});
    return a;
}

QStringList DiscordPresence::SocketCandidates() {
    QStringList out;
#ifdef Q_OS_WIN
    for (int i = 0; i < 10; ++i) out << QStringLiteral("discord-ipc-%1").arg(i);
#else
    QStringList dirs;
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    for (const QString& base : {runtime, qEnvironmentVariable("TMPDIR"), qEnvironmentVariable("TMP"), qEnvironmentVariable("TEMP"), QStringLiteral("/tmp")}) {
        if (base.isEmpty()) continue;
        dirs << base;
        if (base == runtime) { // the Flatpak and Snap builds of Discord keep it below the runtime directory
            dirs << base + QStringLiteral("/app/com.discordapp.Discord") << base + QStringLiteral("/app/com.discordapp.DiscordCanary")
                 << base + QStringLiteral("/snap.discord") << base + QStringLiteral("/snap.discord-canary");
        }
    }
    for (const QString& d : dirs)
        for (int i = 0; i < 10; ++i) out << QStringLiteral("%1/discord-ipc-%2").arg(d).arg(i);
#endif
    return out;
}

void DiscordPresence::connectNow() {
    if (socket.state() != QLocalSocket::UnconnectedState || !enabled()) return;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (now - last_connect_try < 15) return; // Discord not running: look again every 15 s, not at every update
    last_connect_try = now;
    for (const QString& path : SocketCandidates()) {
#ifndef Q_OS_WIN
        if (!QFileInfo::exists(path)) continue;
#endif
        socket.connectToServer(path);
        if (socket.waitForConnected(300)) {
            QJsonObject hello;
            hello.insert(QStringLiteral("v"), 1);
            hello.insert(QStringLiteral("client_id"), app_id);
            socket.write(Frame(0, hello));
            handshaken = true;
            return;
        }
        socket.abort();
    }
}

void DiscordPresence::send(int opcode, const QJsonObject& payload) {
    if (socket.state() == QLocalSocket::ConnectedState) socket.write(Frame(opcode, payload));
}

void DiscordPresence::flush() {
    if (!ready || !have_pending) return;
    QJsonObject args;
    args.insert(QStringLiteral("pid"), static_cast<double>(QCoreApplication::applicationPid()));
    if (pending.isEmpty()) args.insert(QStringLiteral("activity"), QJsonValue::Null);
    else args.insert(QStringLiteral("activity"), pending);
    QJsonObject cmd;
    cmd.insert(QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY"));
    cmd.insert(QStringLiteral("args"), args);
    cmd.insert(QStringLiteral("nonce"), QString::number(++nonce));
    send(1, cmd);
    have_pending = false;
}

void DiscordPresence::update(const GameStatus::State& state, qint64 started_fallback) {
    if (!enabled()) return;
    pending = Activity(state, started_fallback);
    have_pending = true;
    connectNow();
    flush();
}

void DiscordPresence::clear() {
    pending = {};
    have_pending = true;
    flush();
    if (socket.state() == QLocalSocket::ConnectedState) socket.flush();
    socket.disconnectFromServer();
    have_pending = false;
}
