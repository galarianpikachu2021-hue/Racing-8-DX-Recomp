// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's ultrawide / 16:10 UI layouts (app/src/aspect_ui.h): pane transforms on small synthetic BFLYT files.
#include <QtTest>
#include <cstring>

#include "aspect_ui.h"

namespace {
struct Pane {
    const char* kind; // "pan1", "pic1", ...
    const char* name;
    float tx = 0, ty = 0, sx = 1, sy = 1, w = 100, h = 100;
};

// A little-endian BFLYT with the given panes. Pane name at section + 0x0C; translation, scale and size relative to the name as the
// game's files have them (+0x20 tx, +0x24 ty, +0x38 sx, +0x3C sy, +0x40 width, +0x44 height).
QByteArray Layout(const QList<Pane>& panes) {
    constexpr int kSection = 0x0C + 0x48;
    QByteArray b(0x14, '\0');
    std::memcpy(b.data(), "FLYT", 4);
    b[4] = '\xFF';
    b[5] = '\xFE';
    b[6] = 0x14; // header size
    const quint16 count = static_cast<quint16>(panes.size());
    std::memcpy(b.data() + 0x10, &count, 2);
    for (const Pane& p : panes) {
        QByteArray s(kSection, '\0');
        std::memcpy(s.data(), p.kind, 4);
        const quint32 size = kSection;
        std::memcpy(s.data() + 4, &size, 4);
        std::strncpy(s.data() + 0x0C, p.name, 0x17);
        const auto put = [&](int at, float v) { std::memcpy(s.data() + 0x0C + at, &v, 4); };
        put(0x20, p.tx);
        put(0x24, p.ty);
        put(0x38, p.sx);
        put(0x3C, p.sy);
        put(0x40, p.w);
        put(0x44, p.h);
        b += s;
    }
    return b;
}

float Field(const QByteArray& b, int pane_index, int at) {
    constexpr int kSection = 0x0C + 0x48;
    float v;
    std::memcpy(&v, b.constData() + 0x14 + pane_index * kSection + 0x0C + at, 4);
    return v;
}
constexpr int TX = 0x20, TY = 0x24, SX = 0x38, SY = 0x3C;
} // namespace

class TestAspectUi : public QObject {
    Q_OBJECT
private slots:
    void ultrawideSqueezesRoot() {
        QByteArray b = Layout({{"pan1", "RootPane"}, {"pic1", "P_Icon_00", 50}});
        QVERIFY(AspectUi::PatchLayout(QStringLiteral("12345678"), b, 0.75));
        QCOMPARE(Field(b, 0, SX), 0.75f);
        QCOMPARE(Field(b, 0, SY), 1.0f);
        QCOMPARE(Field(b, 1, TX), 50.0f); // children keep their own values
    }
    void ultrawideRaceHudSpreadsToCorners() {
        // The 1P race HUD keeps its root and moves its corner pieces outwards by 1/s.
        QByteArray b = Layout({{"pan1", "RootPane"}, {"pan1", "L_Rank_00", 300, -268}, {"pan1", "N_Other_00", 300}});
        QVERIFY(AspectUi::PatchLayout(QStringLiteral("b061c76e"), b, 0.75));
        QCOMPARE(Field(b, 0, SX), 1.0f);
        QCOMPARE(Field(b, 1, TX), 400.0f);
        QCOMPARE(Field(b, 1, TY), -268.0f);
        QCOMPARE(Field(b, 2, TX), 300.0f);
    }
    void narrowSqueezesHeightKeepsFullScreenPictures() {
        const double s = (16.0 / 9.0) / 1.6; // 16:10
        QByteArray b = Layout({{"pan1", "RootPane"}, {"pic1", "P_FadeBG_00", 0, 0, 1, 1, 1280, 720}, {"pic1", "P_Small_00", 0, 0, 1, 1, 200, 80}});
        QVERIFY(AspectUi::PatchLayout(QStringLiteral("12345678"), b, s));
        QCOMPARE(Field(b, 0, SX), 1.0f);
        QVERIFY(qAbs(Field(b, 0, SY) - 0.9f) < 1e-5f);
        QVERIFY(qAbs(Field(b, 1, SY) - 1.0f / 0.9f) < 1e-5f); // the fade fills the full height again
        QCOMPARE(Field(b, 2, SY), 1.0f);
    }
    void narrowRaceHudSqueezesItsContainer() {
        const double s = (16.0 / 9.0) / 1.6;
        QByteArray b = Layout({{"pan1", "RootPane"}, {"pan1", "N_All_00"}, {"prt1", "L_Fade_00"}});
        QVERIFY(AspectUi::PatchLayout(QStringLiteral("b061c76e"), b, s));
        QCOMPARE(Field(b, 0, SY), 1.0f);
        QVERIFY(qAbs(Field(b, 1, SY) - 0.9f) < 1e-5f);
        QVERIFY(qAbs(Field(b, 2, SY) - 1.0f / 0.9f) < 1e-5f);
    }
    void notALayout() {
        QByteArray b("not a layout");
        QVERIFY(!AspectUi::PatchLayout(QStringLiteral("12345678"), b, 0.75));
        QString error;
        QCOMPARE(AspectUi::Generate(16.0 / 9.0, {}, QStringLiteral("/nonexistent"), QStringLiteral("/tmp/x"), &error), -1);
        QCOMPARE(AspectUi::Generate(4.0 / 3.0, {}, QStringLiteral("/nonexistent"), QStringLiteral("/tmp/x"), &error), -1);
        QVERIFY(error != QLatin1String("unsupported aspect ratio")); // 4:3 is a supported shape: it fails on the missing files
        QCOMPARE(AspectUi::Generate(5.0 / 4.0, {}, QStringLiteral("/nonexistent"), QStringLiteral("/tmp/x"), &error), -1);
        QCOMPARE(error, QStringLiteral("unsupported aspect ratio"));
    }
};

QTEST_GUILESS_MAIN(TestAspectUi)
#include "test_aspect_ui.moc"
