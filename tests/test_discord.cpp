// SPDX-License-Identifier: GPL-3.0-or-later
// Discord presence: the status file the engine writes, course names, the IPC framing, and a fake Discord (a local socket server)
// that answers the handshake and receives the activity.
#include <QtTest>
#include <QLocalServer>
#include <QLocalSocket>

#include "discord_presence.h"
#include "game_status.h"

class TestDiscord : public QObject {
    Q_OBJECT
private slots:
    void statusFile() {
        const auto s = GameStatus::Parse(R"({"seq":3,"course":"Gu_FirstCircuit","since":1734300000})");
        QVERIFY(s.valid);
        QCOMPARE(s.seq, 3);
        QCOMPARE(s.course, QStringLiteral("Gu_FirstCircuit"));
        QCOMPARE(s.since, qint64(1734300000));
        QVERIFY(!GameStatus::Parse("garbage").valid);
        QVERIFY(GameStatus::Parse(R"({"seq":1,"course":"","since":5})").valid);
    }
    void courseNames() {
        QCOMPARE(GameStatus::CourseName("Gu_FirstCircuit"), QStringLiteral("Mario Kart Stadium"));
        QCOMPARE(GameStatus::CourseName("Cnsw_11"), QStringLiteral("Paris Promenade"));
        QCOMPARE(GameStatus::CourseName("Cnsw_68"), QStringLiteral("Wii Rainbow Road"));
        QCOMPARE(GameStatus::CourseName("Cnsw_19"), QString());
        QCOMPARE(GameStatus::CourseName("CT_0f"), QStringLiteral("a custom track"));
        QVERIFY(GameStatus::IsBattleCourse("Bu_Moon"));
        QVERIFY(!GameStatus::IsBattleCourse("Gu_Cake"));
    }
    void frameLayout() {
        QJsonObject o;
        o.insert("a", 1);
        const QByteArray f = DiscordPresence::Frame(1, o);
        QCOMPARE(int(uchar(f[0])), 1);
        QCOMPARE(int(uchar(f[4])), int(f.size() - 8));
        QCOMPARE(f.mid(8), QByteArray(R"({"a":1})"));
    }
    void activityTexts() {
        GameStatus::State s;
        s.valid = true;
        s.course = "Gu_Cake";
        s.since = 100;
        auto a = DiscordPresence::Activity(s, 7);
        QCOMPARE(a.value("details").toString(), QStringLiteral("Racing on Sweet Sweet Canyon"));
        QCOMPARE(a.value("timestamps").toObject().value("start").toDouble(), 100.0);
        s.course = "";
        s.since = 0;
        a = DiscordPresence::Activity(s, 7);
        QCOMPARE(a.value("details").toString(), QStringLiteral("In the menus"));
        QCOMPARE(a.value("timestamps").toObject().value("start").toDouble(), 7.0);
    }
    void talksToFakeDiscord() {
        QTemporaryDir dir;
        qputenv("XDG_RUNTIME_DIR", dir.path().toUtf8());
        // `got` and `peer` are used by the connection's callbacks: they must outlive the server (and so its connections), which is
        // destroyed first when this function returns (a use after free on Windows, where closing a pipe still delivers readyRead).
        QByteArray got;
        QLocalSocket* peer = nullptr;
        QLocalServer server;
#ifdef Q_OS_WIN
        // Windows: Discord's pipes are the names discord-ipc-0 .. 9 (no folder); the last one, so a real Discord on 0 does not get in the way.
        QVERIFY(server.listen(QStringLiteral("discord-ipc-9")));
#else
        QLocalServer::removeServer(dir.filePath("discord-ipc-0"));
        QVERIFY(server.listen(dir.filePath("discord-ipc-0")));
#endif
        connect(&server, &QLocalServer::newConnection, [&] {
            peer = server.nextPendingConnection();
            connect(peer, &QLocalSocket::readyRead, [&] {
                got += peer->readAll();
                if (got.contains("client_id") && !got.contains("READY_SENT")) {
                    got += "READY_SENT";
                    QJsonObject ready;
                    ready.insert("cmd", "DISPATCH");
                    ready.insert("evt", "READY");
                    peer->write(DiscordPresence::Frame(1, ready));
                }
            });
        });
        DiscordPresence d;
        d.setApplicationId("123456");
        GameStatus::State s;
        s.valid = true;
        s.course = "Gu_Airport";
        d.update(s, 1);
        QTRY_VERIFY_WITH_TIMEOUT(d.connected(), 3000);
        d.update(s, 1);
        QTRY_VERIFY_WITH_TIMEOUT(got.contains("SET_ACTIVITY"), 3000);
        QVERIFY(got.contains("Racing on Sunshine Airport"));
        QVERIFY(got.contains("\"client_id\":\"123456\""));
        // Close the connection from both ends here. On Windows (Qt 6.7) deleting a server-side QLocalSocket that is still connected
        // crashes in QWindowsPipeReader::stopAndClear (a heap error, about one run in twenty); an unconnected one is safe to delete.
        d.clear();
        if (peer) {
            QTRY_VERIFY_WITH_TIMEOUT(peer->state() == QLocalSocket::UnconnectedState, 2000);
            peer->disconnect(); // no more callbacks
        }
        server.close();
    }
};

QTEST_MAIN(TestDiscord)
#include "test_discord.moc"

