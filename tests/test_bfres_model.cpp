// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "bfres_fake.h"
#include "bfres_model.h"
#include "soft_raster.h"

class TestBfresModel : public QObject {
    Q_OBJECT
private slots:
    void rasterTriangle() {
        SoftRaster::Mesh m;
        m.pos = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
        m.normal = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
        m.uv = {{0, 0}, {1, 0}, {0.5f, 1}};
        m.index = {0, 1, 2};
        QImage tex(4, 4, QImage::Format_RGBA8888);
        tex.fill(QColor(200, 40, 10));
        SoftRaster::Target t(32, 32);
        QMatrix4x4 vp;
        vp.ortho(-1, 1, -1, 1, -1, 1);
        SoftRaster::Draw(t, m, QMatrix4x4(), vp, SoftRaster::Pass{}, [&](const SoftRaster::Fragment& f, float out[4]) {
            SoftRaster::Sample(tex, f.u, f.v, out);
            return true;
        });
        const QImage img = t.Image();
        QCOMPARE(img.pixelColor(16, 20), QColor(200, 40, 10));
        QCOMPARE(img.pixelColor(0, 0).alpha(), 0);
    }
    void readTinyModel() {
        Bfres::File f{FakeBfres::Make({-1, -1, 0, 1, -1, 0, 0, 1, 0}, {"Body_Alb", "Body_Nrm"})};
        QVERIFY(f.Valid());
        QCOMPARE(f.Models(), 1);
        const qint64 model = f.ModelAt(0);
        QVERIFY(model >= 0);
        QCOMPARE(f.ModelName(model), QStringLiteral("Body"));
        QCOMPARE(Bfres::Shapes(f, model), 1);
        Bfres::Shape s;
        QVERIFY(Bfres::ReadShape(f, model, 0, &s));
        QCOMPARE(s.mesh.pos.size(), size_t(3));
        QCOMPARE(s.mesh.index.size(), size_t(3));
        QCOMPARE(s.mesh.pos[1][0], 1.0f);
        QVERIFY(std::fabs(s.mesh.normal[0][2] - 1.0f) < 1e-3f);
        QVERIFY(std::fabs(s.mesh.uv[2][1] - 1.0f) < 1e-3f);
        const auto mats = Bfres::Materials(f, model);
        QCOMPARE(mats.size(), size_t(1));
        QCOMPARE(mats[0].name, QStringLiteral("m_Body"));
        QCOMPARE(mats[0].textures, QStringList({"Body_Alb", "Body_Nrm"}));
        QCOMPARE(Bfres::Bones(f, model).size(), size_t(1));
    }
    void truncatedFileIsRefused() {
        QByteArray d = FakeBfres::Make({-1, -1, 0, 1, -1, 0, 0, 1, 0});
        d.truncate(d.size() - 40);
        Bfres::File f{d};
        Bfres::Shape s;
        QVERIFY(!Bfres::ReadShape(f, f.ModelAt(0), 0, &s));
    }
};

QTEST_MAIN(TestBfresModel)
#include "test_bfres_model.moc"
