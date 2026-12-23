// SPDX-License-Identifier: GPL-3.0-or-later
// A stick made of four separate inputs (up, down, left, right): the engine's analog_from_button binding, both ways.
#include <QtTest>

#include "stick_binding.h"

class TestStickBinding : public QObject {
    Q_OBJECT
private slots:
    void roundTrip() {
        const QStringList four = {"engine:keyboard,code:26,toggle:0", "engine:keyboard,code:22,toggle:0",
                                  "engine:sdl,guid:abc,port:0,button:13", "engine:sdl,guid:abc,port:0,axis:2,threshold:0.5,invert:+"};
        const QString spec = StickBinding::FromDirections(four, {});
        QVERIFY(spec.startsWith("engine:analog_from_button,"));
        QCOMPARE(StickBinding::Directions(spec), four);
        QVERIFY(spec.contains("modifier_scale:0.500000"));
    }
    void keepsTheOldModifier() { // the slow-walk key of the layout it replaces stays
        const QString old = "engine:analog_from_button,up:x,down:x,left:x,right:x,modifier:engine$0keyboard$1code$042,modifier_scale:0.300000";
        const QString spec = StickBinding::FromDirections({"a", "b", "c", "d"}, old);
        QVERIFY(spec.contains("modifier:engine$0keyboard$1code$042"));
        QVERIFY(spec.contains("modifier_scale:0.300000"));
    }
    void realStickHasNoDirections() {
        QVERIFY(StickBinding::Directions("engine:sdl,guid:abc,port:0,axis_x:0,axis_y:1,deadzone:0.15").isEmpty());
        QVERIFY(StickBinding::Directions({}).isEmpty());
    }
    void devicePartsInside() { // a controller's buttons inside the stick lose / get the controller's id like any other binding
        const QString spec = StickBinding::FromDirections({"engine:sdl,guid:abc,port:1,button:11", "engine:sdl,guid:abc,port:1,button:12",
                                                           "engine:sdl,guid:abc,port:1,button:13", "engine:sdl,guid:abc,port:1,button:14"}, {});
        const QString stripped = StickBinding::MapDirections(spec, [](const QString& d) { return QString(d).remove(",guid:abc,port:1"); });
        QCOMPARE(StickBinding::Directions(stripped).value(2), QStringLiteral("engine:sdl,button:13"));
        QVERIFY(stripped.contains("modifier_scale:0.500000"));
        QCOMPARE(StickBinding::MapDirections("engine:sdl,axis_x:0,axis_y:1", [](const QString&) { return QStringLiteral("x"); }),
                 QStringLiteral("engine:sdl,axis_x:0,axis_y:1")); // not a four-way stick: unchanged
    }
    void incompleteIsRefused() { QVERIFY(StickBinding::FromDirections({"a", "", "c", "d"}, {}).isEmpty()); }
};

QTEST_MAIN(TestStickBinding)
#include "test_stick_binding.moc"
