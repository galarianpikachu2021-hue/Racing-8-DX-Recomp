// SPDX-License-Identifier: GPL-3.0-or-later
#include "nextendo_auth.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QSaveFile>
#include <QJsonArray>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

namespace {
QString Base64Url(const QByteArray& bytes) {
    return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}
} // namespace

NextendoAuth::NextendoAuth(QString account_file, QObject* parent) : QObject(parent), file(std::move(account_file)) {}

QString NextendoAuth::MakeVerifier() {
    QByteArray bytes(48, Qt::Uninitialized); // 64 characters after base64url: within RFC 7636's 43..128
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(bytes.data()), bytes.size() / 4);
    return Base64Url(bytes);
}

QString NextendoAuth::ChallengeFor(const QString& v) {
    return Base64Url(QCryptographicHash::hash(v.toLatin1(), QCryptographicHash::Sha256));
}

QJsonObject NextendoAuth::account() const {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool NextendoAuth::store(const QJsonObject& acc) const {
    QDir().mkpath(QFileInfo(file).absolutePath());
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // tokens: the user only
    return f.write(QJsonDocument(acc).toJson(QJsonDocument::Indented)) > 0;
}

void NextendoAuth::signOut() {
    cancel();
    const QJsonObject acc = account();
    const QString refresh = acc.value(QStringLiteral("refresh_token")).toString();
    if (!refresh.isEmpty()) { // best effort: cuts this launcher's access on the account (always answers 200)
        if (!net) net = new QNetworkAccessManager(this);
        client = acc.value(QStringLiteral("client_id")).toString();
        api_base = acc.value(QStringLiteral("api")).toString(QString::fromLatin1(kDefaultApi));
        QNetworkRequest req = apiRequest(QStringLiteral("/api/oauth/revoke"));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
        QUrlQuery body;
        body.addQueryItem(QStringLiteral("token"), refresh);
        body.addQueryItem(QStringLiteral("client_id"), client);
        QNetworkReply* r = net->post(req, body.toString(QUrl::FullyEncoded).toUtf8());
        connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
    }
    QFile::remove(file);
}

QNetworkRequest NextendoAuth::apiRequest(const QString& path, const QString& bearer) const {
    QNetworkRequest req(QUrl(api_base + path));
    req.setRawHeader("X-Nextendo-Client-Id", client.toUtf8());
    req.setRawHeader("Accept", "application/json");
    if (!bearer.isEmpty()) req.setRawHeader("Authorization", "Bearer " + bearer.toUtf8());
    return req;
}

void NextendoAuth::stopServer() {
    if (server) {
        server->close();
        server->deleteLater();
        server = nullptr;
    }
}

void NextendoAuth::cancel() { stopServer(); }

void NextendoAuth::signIn(const QString& client_id, const QString& api) {
    stopServer();
    if (client_id.trimmed().isEmpty()) {
        emit failed(tr("No Nextendo client id is set (Online play tab, Advanced)."));
        return;
    }
    if (!net) net = new QNetworkAccessManager(this);
    client = client_id.trimmed();
    api_base = api.trimmed().isEmpty() ? QString::fromLatin1(kDefaultApi) : api.trimmed();
    if (api_base.endsWith(QLatin1Char('/'))) api_base.chop(1);
    const QUrl api_url(api_base);
    if (api_url.scheme() != QLatin1String("https") && api_url.host() != QLatin1String("127.0.0.1") && api_url.host() != QLatin1String("localhost")) {
        emit failed(tr("The Nextendo address must be https (or a local test server)."));
        return;
    }
    verifier = MakeVerifier();
    state_value = MakeVerifier().left(24);
    server = new QTcpServer(this);
    if (!server->listen(QHostAddress::LocalHost, 0)) {
        stopServer();
        emit failed(tr("Could not open a local port for the sign-in."));
        return;
    }
    redirect = QStringLiteral("http://127.0.0.1:%1/callback").arg(server->serverPort());
    connect(server, &QTcpServer::newConnection, this, [this] {
        while (server && server->hasPendingConnections()) {
            QTcpSocket* sock = server->nextPendingConnection();
            connect(sock, &QTcpSocket::readyRead, this, [this, sock] {
                const QByteArray head = sock->readAll();
                const QByteArray line = head.left(head.indexOf("\r\n"));
                const QList<QByteArray> parts = line.split(' ');
                if (parts.size() < 2 || !parts[1].startsWith("/callback")) {
                    sock->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    sock->disconnectFromHost();
                    return;
                }
                const QUrlQuery q(QUrl(QString::fromLatin1(parts[1])).query());
                const QString code = q.queryItemValue(QStringLiteral("code")), st = q.queryItemValue(QStringLiteral("state"));
                const QString error = q.queryItemValue(QStringLiteral("error"));
                const QByteArray page = error.isEmpty()
                    ? QByteArrayLiteral("<html><body style='font-family:sans-serif'><h2>Signed in</h2>You can close this window and go back to the launcher.</body></html>")
                    : QByteArrayLiteral("<html><body style='font-family:sans-serif'><h2>Sign-in cancelled</h2>You can close this window.</body></html>");
                sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
                            QByteArray::number(page.size()) + "\r\n\r\n" + page);
                sock->disconnectFromHost();
                stopServer();
                if (!error.isEmpty()) emit failed(tr("Nextendo refused the sign-in: %1").arg(error));
                else finish(code, st);
            });
            connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        }
    });
    QTimer::singleShot(5 * 60 * 1000, server, [this] {
        stopServer();
        emit failed(tr("The sign-in took too long; try again."));
    });
    QUrl url(api_base + QStringLiteral("/api/oauth/authorize"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    q.addQueryItem(QStringLiteral("client_id"), client);
    q.addQueryItem(QStringLiteral("redirect_uri"), redirect);
    // game.matchmaking is the only scope that gives a game token; identity/friends/presence for the name, friends and presence.
    q.addQueryItem(QStringLiteral("scope"), QStringLiteral("game.matchmaking identity friends presence"));
    q.addQueryItem(QStringLiteral("state"), state_value);
    q.addQueryItem(QStringLiteral("code_challenge"), ChallengeFor(verifier));
    q.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    url.setQuery(q);
    if (!QDesktopServices::openUrl(url)) {
        stopServer();
        emit failed(tr("Could not open the browser. Open this address yourself: %1").arg(url.toString()));
    }
}

void NextendoAuth::finish(const QString& code, const QString& st) {
    if (code.isEmpty() || st != state_value) {
        emit failed(tr("The sign-in answer did not match this request; try again."));
        return;
    }
    QNetworkRequest req = apiRequest(QStringLiteral("/api/oauth/token"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    QUrlQuery body;
    body.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    body.addQueryItem(QStringLiteral("client_id"), client);
    body.addQueryItem(QStringLiteral("code"), code);
    body.addQueryItem(QStringLiteral("redirect_uri"), redirect);
    body.addQueryItem(QStringLiteral("code_verifier"), verifier);
    QNetworkReply* reply = net->post(req, body.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QJsonObject tok = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || tok.value(QStringLiteral("access_token")).toString().isEmpty()) {
            emit failed(tr("Nextendo did not issue a token (%1).").arg(tok.value(QStringLiteral("error")).toString(reply->errorString())));
            return;
        }
        QJsonObject acc = tok;
        acc.insert(QStringLiteral("client_id"), client);
        acc.insert(QStringLiteral("api"), api_base);
        acc.insert(QStringLiteral("obtained_at"), QDateTime::currentSecsSinceEpoch());
        completeAccount(acc, [this](bool ok, const QString& error) {
            if (!ok) {
                emit failed(error);
                return;
            }
            const QJsonObject a = account();
            emit signedIn(a.value(QStringLiteral("username")).toString(tr("(signed in)")));
        });
    });
}

void NextendoAuth::completeAccount(QJsonObject acc, const std::function<void(bool, QString)>& done) {
    const QString access = acc.value(QStringLiteral("access_token")).toString();
    QNetworkReply* r = net->get(apiRequest(QStringLiteral("/api/nex-token"), access));
    connect(r, &QNetworkReply::finished, this, [this, r, acc, access, done]() mutable {
        r->deleteLater();
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject nex = QJsonDocument::fromJson(r->readAll()).object();
        if (status == 403) {
            done(false, tr("Nextendo did not grant online play (game.matchmaking) to this launcher. Sign in again and allow it."));
            return;
        }
        if (nex.value(QStringLiteral("nex_token")).toString().isEmpty()) {
            done(false, tr("Nextendo did not issue a game token (HTTP %1); try again later.").arg(status));
            return;
        }
        for (const char* k : {"nex_token", "pid", "friend_code", "username"}) acc.insert(QLatin1String(k), nex.value(QLatin1String(k)));
        acc.insert(QStringLiteral("nex_token_at"), QDateTime::currentSecsSinceEpoch());
        acc.insert(QStringLiteral("nex_token_expires_in"), nex.value(QStringLiteral("expires_in")).toInt(86400));
        QNetworkReply* r2 = net->get(apiRequest(QStringLiteral("/api/developers/network-config"), access));
        connect(r2, &QNetworkReply::finished, this, [this, r2, acc, done]() mutable {
            r2->deleteLater();
            const QJsonObject cfg = QJsonDocument::fromJson(r2->readAll()).object();
            if (!cfg.isEmpty()) acc.insert(QStringLiteral("network_config"), cfg); // server_host, nat_host, ca_pem (the engine falls back to DNS names)
            if (!store(acc)) {
                done(false, tr("Could not save the sign-in to %1.").arg(file));
                return;
            }
            done(true, {});
        });
    });
}

bool NextendoAuth::refreshForLaunch(QString* error, int timeout_ms) {
    QJsonObject acc = account();
    if (acc.value(QStringLiteral("refresh_token")).toString().isEmpty()) {
        if (error) *error = tr("Sign in with Nextendo first.");
        return false;
    }
    if (!net) net = new QNetworkAccessManager(this);
    client = acc.value(QStringLiteral("client_id")).toString();
    api_base = acc.value(QStringLiteral("api")).toString(QString::fromLatin1(kDefaultApi));
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const bool access_old = now - acc.value(QStringLiteral("obtained_at")).toInteger() > acc.value(QStringLiteral("expires_in")).toInt(3600) - 300;
    const bool nex_old = now - acc.value(QStringLiteral("nex_token_at")).toInteger() > acc.value(QStringLiteral("nex_token_expires_in")).toInt(86400) - 4 * 3600;
    QEventLoop loop;
    QTimer::singleShot(timeout_ms, &loop, &QEventLoop::quit);
    bool ok = !access_old && !nex_old;
    QString why;
    if (ok) {
        // Still valid: only the network config (servers can move), best effort.
        QNetworkReply* r = net->get(apiRequest(QStringLiteral("/api/developers/network-config"), acc.value(QStringLiteral("access_token")).toString()));
        connect(r, &QNetworkReply::finished, &loop, [&] {
            const QJsonObject cfg = QJsonDocument::fromJson(r->readAll()).object();
            if (!cfg.isEmpty()) {
                acc.insert(QStringLiteral("network_config"), cfg);
                store(acc);
            }
            r->deleteLater();
            loop.quit();
        });
        loop.exec();
        return true;
    }
    const auto with_access = [&](const QJsonObject& a) {
        completeAccount(a, [&](bool good, const QString& e) {
            ok = good;
            why = e;
            loop.quit();
        });
    };
    if (access_old) {
        QNetworkRequest req = apiRequest(QStringLiteral("/api/oauth/token"));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
        QUrlQuery body;
        body.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
        body.addQueryItem(QStringLiteral("client_id"), client);
        body.addQueryItem(QStringLiteral("refresh_token"), acc.value(QStringLiteral("refresh_token")).toString());
        QNetworkReply* r = net->post(req, body.toString(QUrl::FullyEncoded).toUtf8());
        connect(r, &QNetworkReply::finished, &loop, [&] {
            const QJsonObject tok = QJsonDocument::fromJson(r->readAll()).object();
            r->deleteLater();
            if (tok.value(QStringLiteral("access_token")).toString().isEmpty()) {
                why = tr("Your Nextendo sign-in expired or was withdrawn: sign in again.");
                loop.quit();
                return;
            }
            for (auto it = tok.begin(); it != tok.end(); ++it) acc.insert(it.key(), it.value()); // the new refresh token replaces the old
            acc.insert(QStringLiteral("obtained_at"), QDateTime::currentSecsSinceEpoch());
            with_access(acc);
        });
    } else {
        with_access(acc);
    }
    loop.exec();
    if (!ok && error) *error = why.isEmpty() ? tr("Nextendo did not answer in time; try again.") : why;
    return ok;
}

// ---- online session while the game runs ----

void NextendoAuth::startSession(const QString& friends_file) {
    stopSession();
    friends_path = friends_file;
    session_timer = new QTimer(this);
    session_timer->setInterval(60 * 1000); // presence must be renewed within 90 s
    connect(session_timer, &QTimer::timeout, this, &NextendoAuth::sessionTick);
    session_timer->start();
    sessionTick();
}

void NextendoAuth::stopSession() {
    if (!session_timer) return;
    session_timer->stop();
    session_timer->deleteLater();
    session_timer = nullptr;
    postPresence(0);
}

void NextendoAuth::postPresence(int status) {
    const QJsonObject acc = account();
    const QString access = acc.value(QStringLiteral("access_token")).toString();
    if (access.isEmpty()) return;
    if (!net) net = new QNetworkAccessManager(this);
    client = acc.value(QStringLiteral("client_id")).toString(QString::fromLatin1(kClientId));
    api_base = acc.value(QStringLiteral("api")).toString(QString::fromLatin1(kDefaultApi));
    QNetworkRequest req = apiRequest(QStringLiteral("/api/presence"), access);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QJsonObject body{{QStringLiteral("status"), status}, {QStringLiteral("platform"), QStringLiteral("emulator")}};
    if (status == 2) {
        body.insert(QStringLiteral("app_id"), QStringLiteral("0100152000022000"));
        body.insert(QStringLiteral("app_detail"), QStringLiteral("Mario Kart 8 Deluxe"));
    }
    QNetworkReply* r = net->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
}

void NextendoAuth::sessionTick() {
    // Renew old tokens first (the refresh is quick; a failure leaves the old ones and is retried next minute).
    QJsonObject acc = account();
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const bool access_old = now - acc.value(QStringLiteral("obtained_at")).toInteger() > acc.value(QStringLiteral("expires_in")).toInt(3600) - 300;
    const bool nex_old = now - acc.value(QStringLiteral("nex_token_at")).toInteger() > acc.value(QStringLiteral("nex_token_expires_in")).toInt(86400) - 3600;
    if (access_old || nex_old) {
        refreshForLaunch(nullptr, 15000);
        acc = account();
    }
    if (!session_timer) return;
    postPresence(2);
    if (!net) net = new QNetworkAccessManager(this);
    // Heartbeat: marks the emulator as connected on the account page (game token).
    const QString nex = acc.value(QStringLiteral("nex_token")).toString();
    if (!nex.isEmpty()) {
        QNetworkRequest req = apiRequest(QStringLiteral("/api/nex-session"), nex);
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        QNetworkReply* r = net->post(req, QByteArray("{}"));
        connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
    }
    // Friends for the game's friend list: pid, name, presence.
    QNetworkReply* f = net->get(apiRequest(QStringLiteral("/api/friends?images=0"), acc.value(QStringLiteral("access_token")).toString()));
    connect(f, &QNetworkReply::finished, this, [this, f] {
        f->deleteLater();
        if (f->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200 || friends_path.isEmpty()) return;
        const QJsonArray in = QJsonDocument::fromJson(f->readAll()).object().value(QStringLiteral("friends")).toArray();
        QJsonArray out;
        for (const QJsonValue& v : in) {
            const QJsonObject o = v.toObject();
            const QJsonObject p = o.value(QStringLiteral("presence")).toObject();
            QJsonObject e{{QStringLiteral("pid"), o.value(QStringLiteral("pid"))},
                          {QStringLiteral("username"), o.value(QStringLiteral("username"))},
                          {QStringLiteral("favorite"), o.value(QStringLiteral("favorite")).toBool()},
                          {QStringLiteral("status"), p.value(QStringLiteral("status")).toInt()},
                          {QStringLiteral("app_id"), p.value(QStringLiteral("app_id")).toString()}};
            out.append(e);
        }
        QSaveFile save(friends_path);
        if (save.open(QIODevice::WriteOnly)) {
            save.write(QJsonDocument(QJsonObject{{QStringLiteral("friends"), out}}).toJson(QJsonDocument::Compact));
            save.commit();
        }
    });
}
