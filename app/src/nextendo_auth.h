// SPDX-License-Identifier: GPL-3.0-or-later
// Sign-in with Nextendo Network (docs/NEXTENDO.md): OAuth 2.0 authorization code with PKCE in the system browser, redirected to a
// one-shot local server on 127.0.0.1 (a public desktop client: no secret). The password is typed on nextendo.network only; this
// keeps the tokens the server returns in a file only the user can read, for the engine (KARTRECOMP_NEXTENDO_ACCOUNT).
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <functional>

class QNetworkRequest;

class QNetworkAccessManager;
class QTcpServer;

class NextendoAuth : public QObject {
    Q_OBJECT
public:
    static constexpr const char* kDefaultApi = "https://nextendo.network";
    /// This launcher's registered Nextendo Developers application (public client: the id is not a secret).
    static constexpr const char* kClientId = "nxc_N7KksFu4wS_1";

    explicit NextendoAuth(QString account_file, QObject* parent = nullptr);

    /// Starts the browser sign-in; `signedIn` or `failed` follows (a 5 minute limit).
    void signIn(const QString& client_id, const QString& api = QString::fromLatin1(kDefaultApi));
    void cancel();
    /// Forgets the stored tokens (revokes the refresh token, deletes the account file).
    void signOut();
    /// Before a launch: renews the access token (refresh token) and the 24-hour game token when they are old, and the network
    /// config (server / NAT host, Nextendo's root certificates). Waits at most `timeout_ms`; false with `error` when the account
    /// can no longer be used (sign in again).
    bool refreshForLaunch(QString* error, int timeout_ms = 15000);

    /// While the game runs (Nextendo mode): every 60 s posts presence ("playing Mario Kart 8 Deluxe"), the session heartbeat
    /// (/api/nex-session with the game token) and saves the friend list to `friends_file` for the engine's friend service;
    /// renews tokens when they get old. stopSession() posts "offline" and stops.
    void startSession(const QString& friends_file);
    void stopSession();
    bool inSession() const { return session_timer != nullptr; }

    /// The stored account: {"username", "display_name", "access_token", "nex_token", "obtained_at", ...}; empty when signed out.
    QJsonObject account() const;
    QString accountFile() const { return file; }
    bool busy() const { return server != nullptr; }

    /// PKCE helpers (RFC 7636), public for tests.
    static QString MakeVerifier();
    static QString ChallengeFor(const QString& verifier);

signals:
    void signedIn(const QString& name);
    void failed(const QString& why);

private:
    void finish(const QString& code, const QString& state);
    /// After a token answer: game token + network config, then store. `done(ok, error)`.
    void completeAccount(QJsonObject acc, const std::function<void(bool, QString)>& done);
    QNetworkRequest apiRequest(const QString& path, const QString& bearer = {}) const;
    void stopServer();
    bool store(const QJsonObject& account) const;

    void sessionTick();
    void postPresence(int status);
    QString file, friends_path;
    class QTimer* session_timer = nullptr;
    QNetworkAccessManager* net = nullptr;
    QTcpServer* server = nullptr;
    QString verifier, state_value, redirect, client, api_base;
};
