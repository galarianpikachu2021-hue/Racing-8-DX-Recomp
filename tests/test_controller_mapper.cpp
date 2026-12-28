// SPDX-License-Identifier: GPL-3.0-or-later
// The Controllers tab against a stand-in for the engine's `--input-capture serve` (this same program), with Windows line ends.
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#include "controller_mapper.h"
#include "ini_file.h"
#include "launcher_style.h"
#include "pad_view.h"

namespace {
const char* const kXbox = "030000005e040000220b000022057801";
const char* const kPs = "030000004c050000e60c000000016800";

/// The engine's part: three controllers, two of them alike; the second PlayStation one is being used.
int Serve() {
    const auto end = [] {
        std::fputs(".\r\n", stdout);
        std::fflush(stdout);
    };
    // KARTRECOMP_TEST_STARTS=<file>: a line per start, and a controller that comes right after each.
    const char* const starts = std::getenv("KARTRECOMP_TEST_STARTS");
    if (std::FILE* f = starts ? std::fopen(starts, "a") : nullptr) {
        std::fputs("start\n", f);
        std::fclose(f);
    }
    bool arrived = false;
    std::fputs("ready\r\n", stdout);
    end();
    for (std::string line; std::getline(std::cin, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "cancel") continue;
        if (line == "devices") {
            std::printf("engine:any,display:Any\r\nengine:sdl,display:Xbox One Controller 0,guid:%s,port:0\r\n", kXbox);
            for (int i = 0; i < 2; ++i) std::printf("engine:sdl,display:PS5 Controller %d,guid:%s,port:%d\r\n", i, kPs, i);
        } else if (line == "live on") {
            std::printf("@pad %s 0 xbox 0 0 0 0 0 0 0\r\n@pad %s 1 ps 1 127 0 0 0 0 0\r\n", kXbox, kPs);
            if (starts && !arrived) std::printf("@changed\r\n");
            arrived = true;
        } else if (line.rfind("defaults", 0) == 0) {
            const bool keys = line.find("keyboard") != std::string::npos;
            std::printf("button_a=%s\r\n", keys ? "engine:keyboard,code:4,toggle:0" : "engine:sdl,guid:x,port:0,button:1");
        }
        end();
    }
    return 0;
}
} // namespace

class TestControllerMapper : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QString ini() const { return dir.filePath(QStringLiteral("config.ini")); }
    QString engine() const { return qEnvironmentVariable("KARTRECOMP_TEST_ENGINE", QCoreApplication::applicationFilePath()); }
    void write(const char* text) {
        QFile f(ini());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text);
    }
    QString buttonA(int player) {
        IniFile i;
        return i.load(ini()) ? i.value(QStringLiteral("Controls"), QStringLiteral("player_%1_button_a").arg(player)) : QString();
    }
    bool connected(int player) {
        IniFile i;
        return i.load(ini()) && i.boolValue(QStringLiteral("Controls"), QStringLiteral("player_%1_connected").arg(player), false);
    }

private slots:
    void parse() {
        QString key;
        PadView::State s;
        QVERIFY(PadView::Parse(QStringLiteral("@pad abc 1 ps 201 -127 5 0 0 0 90"), &key, &s));
        QCOMPARE(key, QStringLiteral("abc:1"));
        QCOMPARE(s.buttons, 0x201u);
        QCOMPARE(s.axes[0], -127);
        QCOMPARE(s.axes[5], 90);
        QVERIFY(s.used());
        QVERIFY(!PadView::Parse(QStringLiteral("@pad abc 1 ps zz 0 0 0 0 0 0"), &key, &s));
        QVERIFY(!PadView::Parse(QStringLiteral("@pad abc 1 ps 0 0"), &key, &s));
        QVERIFY(!PadView::State{}.used());
    }

    // Automatic: Player 1, 2, 3 get the three controllers in order, Player 4 has nobody's; the one in use lights up.
    void automatic() {
        write("[Controls]\nplayer_0_connected=true\nplayer_0_button_a=\"engine:keyboard,code:4,toggle:0\"\nauto_assign_controllers=true\n");
        ControllerMapper m;
        m.resize(800, 700);
        m.setPaths(ini(), engine(), dir.path(), QProcessEnvironment::systemEnvironment());
        QElapsedTimer took;
        took.start();
        m.show();
        QTRY_VERIFY_WITH_TIMEOUT(connected(2), 5000);
        QVERIFY2(took.elapsed() < 5000, "the answer was not understood (10 s timeout)");
        QVERIFY(buttonA(0).contains(QLatin1String(kXbox)));
        QVERIFY(buttonA(1).contains(QLatin1String(kPs)) && buttonA(1).contains(QLatin1String("port:0")));
        QVERIFY(buttonA(2).contains(QLatin1String(kPs)) && buttonA(2).contains(QLatin1String("port:1")));
        QVERIFY(!connected(3));
        const auto pads = m.findChildren<PadView*>();
        QTRY_VERIFY(pads[2]->lit());
        QVERIFY(!pads[0]->lit() && !pads[1]->lit());
        const auto combos = m.findChildren<QComboBox*>();
        QCOMPARE(combos[2]->currentText(), QStringLiteral("PS5 Controller #2"));
        QCOMPARE(combos[0]->currentText(), QStringLiteral("Xbox One Controller"));

        // A choice swaps the two players' controllers, and switches the automatic way off so that the game keeps it.
        QTRY_VERIFY(combos[0]->isEnabled());
        combos[0]->setCurrentIndex(4);
        emit combos[0]->activated(4);
        QTRY_VERIFY(buttonA(0).contains(QLatin1String("port:1")));
        QVERIFY(buttonA(2).contains(QLatin1String(kXbox)));
        QVERIFY(!m.findChild<QCheckBox*>()->isChecked());
        QTRY_VERIFY(m.findChildren<PadView*>()[0]->lit());
    }

    // Looking for controllers switches the page's buttons off for a moment: the page stays where it is, and so does the focus.
    void keepsPlace() {
        write("[Controls]\nplayer_0_connected=true\nauto_assign_controllers=true\n");
        QScrollArea area;
        area.setWidgetResizable(true);
        auto* m = new ControllerMapper;
        area.setWidget(m);
        area.resize(800, 300);
        m->setPaths(ini(), engine(), dir.path(), QProcessEnvironment::systemEnvironment());
        area.show();
        QTRY_VERIFY_WITH_TIMEOUT(connected(2), 5000);
        auto* combo = m->findChildren<QComboBox*>()[0];
        QTRY_VERIFY(combo->isEnabled());
        QPushButton* refresh = nullptr;
        for (auto* b : m->findChildren<QPushButton*>())
            if (b->text() == QLatin1String("Refresh")) refresh = b;
        QVERIFY(refresh);
        QVERIFY(area.verticalScrollBar()->maximum() > 0);
        for (QWidget* w : {static_cast<QWidget*>(combo), static_cast<QWidget*>(refresh)}) {
            w->setFocus();
            area.verticalScrollBar()->setValue(0);
            refresh->click();
            QVERIFY(!combo->isEnabled());
            QTRY_VERIFY(combo->isEnabled());
            QCOMPARE(area.verticalScrollBar()->value(), 0);
            QCOMPARE(area.focusWidget(), w);
        }
    }

    // Identical controllers that come just after the helper's start: numbered again by one fresh helper, not over and over.
    void lateTwins() {
        write("[Controls]\nplayer_0_connected=true\nauto_assign_controllers=true\n");
        const QString starts = dir.filePath(QStringLiteral("starts.txt"));
        const auto count = [&] {
            QFile f(starts);
            return f.open(QIODevice::ReadOnly) ? f.readAll().count('\n') : 0;
        };
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("KARTRECOMP_TEST_STARTS"), starts);
        ControllerMapper m;
        m.setPaths(ini(), engine(), dir.path(), env);
        m.show();
        QTRY_COMPARE_WITH_TIMEOUT(count(), 2, 9000);
        QTest::qWait(6500);
        QCOMPARE(count(), 2);
    }

    // A picture of the tab with a real engine: KARTRECOMP_TEST_ENGINE=<engine> KARTRECOMP_TEST_PICTURE=<png>
    void picture() {
        const QString to = qEnvironmentVariable("KARTRECOMP_TEST_PICTURE");
        if (to.isEmpty()) QSKIP("no picture asked for");
        write("[Controls]\nplayer_0_connected=true\nplayer_0_button_a=\"engine:keyboard,code:4,toggle:0\"\nauto_assign_controllers=true\n");
        ControllerMapper m;
        m.setPalette(LauncherStyle::Palette(false));
        m.setAutoFillBackground(true);
        m.resize(780, 760);
        m.setPaths(ini(), engine(), dir.path(), QProcessEnvironment::systemEnvironment());
        QElapsedTimer took;
        took.start();
        m.show();
        QTRY_VERIFY_WITH_TIMEOUT(m.findChildren<PadView*>()[0]->shows() == PadView::Shows::Pad, 9000);
        qInfo("first controller shown after %lld ms", took.elapsed());
        QTest::qWait(1500);
        m.grab().save(to);
    }
};

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--input-capture") == 0) return Serve();
    QApplication app(argc, argv);
    LauncherStyle::Install(app);
    TestControllerMapper t;
    return QTest::qExec(&t, argc, argv);
}
#include "test_controller_mapper.moc"
