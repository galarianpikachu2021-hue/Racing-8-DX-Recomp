// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include <QDir>
#include <QTemporaryDir>

#include "bfres_fake.h"
#include "kart_picture.h"

class TestKartPicture : public QObject {
    Q_OBJECT
private slots:
    void fitIntoBaseBounds() {
        QImage kart(300, 200, QImage::Format_RGBA8888);
        kart.fill(Qt::transparent);
        for (int y = 50; y < 110; ++y)
            for (int x = 40; x < 140; ++x) kart.setPixelColor(x, y, Qt::red);
        const QRect box(QPoint(20, 30), QPoint(80, 70));
        const QImage out = KartPicture::Fit(kart, box, QSize(128, 128));
        QCOMPARE(out.size(), QSize(128, 128));
        const QRect got = KartPicture::AlphaBounds(out);
        QVERIFY2(box.contains(got), qPrintable(QStringLiteral("%1,%2 %3x%4").arg(got.x()).arg(got.y()).arg(got.width()).arg(got.height())));
        QVERIFY(got.left() == box.left() || got.right() == box.right() || got.top() == box.top() || got.bottom() == box.bottom());
        QCOMPARE(got.bottom(), box.bottom()); // rests on the box's bottom
    }
    void alphaBoundsEmpty() {
        QImage empty(40, 30, QImage::Format_RGBA8888);
        empty.fill(Qt::transparent);
        QVERIFY(KartPicture::AlphaBounds(empty).isNull());
        const QImage out = KartPicture::Fit(empty, QRect(0, 0, 20, 20), QSize(64, 48));
        QCOMPARE(out.size(), QSize(64, 48));
        QVERIFY(KartPicture::AlphaBounds(out).isNull());
    }
    void outlineAddsTheRim() {
        QImage kart(40, 40, QImage::Format_RGBA8888);
        kart.fill(Qt::transparent);
        for (int y = 10; y < 30; ++y)
            for (int x = 10; x < 30; ++x) kart.setPixelColor(x, y, QColor(255, 200, 0));
        const QImage out = KartPicture::Outline(kart);
        QVERIFY(out.pixelColor(8, 20).alpha() > 200);       // the rim reaches two pixels out
        QVERIFY(out.pixelColor(8, 20).red() < 160);          // and it is grey, not the kart's yellow
        QCOMPARE(out.pixelColor(20, 20), QColor(255, 200, 0)); // the kart's inside is untouched
        QCOMPARE(out.pixelColor(2, 2).alpha(), 0);
    }
    void renderTinyKart() {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("romfs/Kart/Body")));
        // a box-ish wedge: two triangles facing the camera from several sides
        const std::vector<float> pos = {-1, 0, -1, 1, 0, -1, 0, 1, 1, -1, 0, 1, 1, 0, 1, 0, 1, -1, -1, 0, -1, -1, 0, 1, 0, 1, 0};
        QFile f(dir.filePath("romfs/Kart/Body/BodyK_Std.szs"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(FakeBfres::Make(pos, {"BodyK_Std_Alb"})); // the texture is not in the file: plain grey, no failure
        f.close();
        QString error;
        const QImage img = KartPicture::Render(dir.path(), dir.filePath("nogame"), "BodyK_Std", QSize(120, 80), &error);
        QVERIFY2(!img.isNull(), qPrintable(error));
        int opaque = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) opaque += img.pixelColor(x, y).alpha() > 128;
        QVERIFY2(opaque > 50, qPrintable(QString::number(opaque)));
    }
    void missingModelFails() {
        QTemporaryDir dir;
        QString error;
        QVERIFY(KartPicture::Render(dir.path(), dir.path(), "BodyK_Std", QSize(60, 40), &error).isNull());
        QVERIFY(!error.isEmpty());
        QVERIFY(KartPicture::Make(dir.path(), dir.path(), "BodyK_Std", QImage(), &error).isNull());
    }
};

QTEST_MAIN(TestKartPicture)
#include "test_kart_picture.moc"
