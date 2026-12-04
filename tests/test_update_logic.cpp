// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher updater's decisions (app/src/update_logic.h): version order, asset choice, checksum text, safe replacement.
#include <QtTest>

#include "update_logic.h"

class UpdateLogicTest : public QObject {
    Q_OBJECT
private slots:
    void newer() {
        QVERIFY(UpdateLogic::IsNewer("v0.2.5", "0.2.4"));
        QVERIFY(UpdateLogic::IsNewer("0.2.10", "0.2.9"));       // numbers, not text
        QVERIFY(UpdateLogic::IsNewer("v0.3.0", "0.2.9"));
        QVERIFY(UpdateLogic::IsNewer("v0.2.5.1", "0.2.5"));
        QVERIFY(UpdateLogic::IsNewer("v0.2.5b", "v0.2.5"));       // a letter is a revision
        QVERIFY(UpdateLogic::IsNewer("v0.2.5b", "BETA-0.2.5-6"));
        QVERIFY(UpdateLogic::IsNewer("v0.2.5c", "v0.2.5b"));
        QVERIFY(UpdateLogic::IsNewer("v0.2.6", "v0.2.5b"));
        QVERIFY(!UpdateLogic::IsNewer("v0.2.5", "v0.2.5b"));
        QVERIFY(!UpdateLogic::IsNewer("v0.2.5b", "v0.2.5b"));
        QVERIFY(UpdateLogic::Newest({"v0.2.5", "v0.2.5b", "BETA-0.2.5-6"}) == "v0.2.5b");
        QVERIFY(!UpdateLogic::IsNewer("v0.2.4", "0.2.4"));
        QVERIFY(!UpdateLogic::IsNewer("v0.2.3", "0.2.4"));
        QVERIFY(!UpdateLogic::IsNewer("", "0.2.4"));
        QVERIFY(!UpdateLogic::IsNewer("latest", "0.2.4"));
        QVERIFY(!UpdateLogic::IsNewer("v0.2.5", ""));
    }
    void betas() {
        // Betas of one version are ordered by number; "BETA-0.2.5" is the first.
        QVERIFY(UpdateLogic::IsNewer("BETA-0.2.5-6", "BETA-0.2.5-5"));
        QVERIFY(UpdateLogic::IsNewer("BETA-0.2.5-2", "BETA-0.2.5"));
        QVERIFY(!UpdateLogic::IsNewer("BETA-0.2.5-5", "BETA-0.2.5-6"));
        QVERIFY(!UpdateLogic::IsNewer("BETA-0.2.5-6", "BETA-0.2.5-6"));
        // The release of a version comes after its betas, so a beta user is offered it and a release user never sees a beta of it.
        QVERIFY(UpdateLogic::IsNewer("v0.2.5", "BETA-0.2.5-6"));
        QVERIFY(!UpdateLogic::IsNewer("BETA-0.2.5-6", "v0.2.5"));
        // A beta of the next version is newer than the current release (and than its betas).
        QVERIFY(UpdateLogic::IsNewer("BETA-0.2.6-1", "v0.2.5"));
        QVERIFY(UpdateLogic::IsNewer("BETA-0.2.6", "BETA-0.2.5-9"));
        QVERIFY(UpdateLogic::IsNewer("v0.2.5", "v0.2.5-rc1"));
        QVERIFY(UpdateLogic::IsNewer("v0.2.5-rc2", "v0.2.5-rc1") == false); // candidates carry no number: equal, not offered
        QVERIFY(UpdateLogic::IsPrerelease("BETA-0.2.5-6"));
        QVERIFY(UpdateLogic::IsPrerelease("v0.2.5-rc1"));
        QVERIFY(!UpdateLogic::IsPrerelease("v0.2.5"));
        QVERIFY(!UpdateLogic::IsPrerelease("0.2.5"));
    }
    void newest() {
        QCOMPARE(UpdateLogic::Newest({"v0.2.4", "BETA-0.2.5-5", "BETA-0.2.5-6", "BETA-0.2.5", "v0.2.3"}), QString("BETA-0.2.5-6"));
        QCOMPARE(UpdateLogic::Newest({"BETA-0.2.5-6", "v0.2.5", "v0.2.4"}), QString("v0.2.5"));
        QCOMPARE(UpdateLogic::Newest({"junk", "also junk"}), QString());
        QCOMPARE(UpdateLogic::Newest({}), QString());
    }
    void assets() {
        QJsonArray assets;
        for (const char* n : {"Racing_8_DX_Recomp-x86_64.AppImage.sha256", "Racing_8_DX_Recomp-x86_64.AppImage", "KartRecomp-windows-x64.zip"})
            assets.append(QJsonObject{{"name", n}, {"browser_download_url", QString("https://example.invalid/") + n}});
        QCOMPARE(UpdateLogic::AssetUrl(assets, "Racing_8_DX_Recomp-x86_64.AppImage"), QString("https://example.invalid/Racing_8_DX_Recomp-x86_64.AppImage"));
        QCOMPARE(UpdateLogic::AssetUrl(assets, "Racing_8_DX_Recomp-x86_64.AppImage.sha256"), QString("https://example.invalid/Racing_8_DX_Recomp-x86_64.AppImage.sha256"));
        QCOMPARE(UpdateLogic::AssetUrl(assets, "nothing"), QString());
    }
    void checksumText() {
        const QString h = "3A7BD3E2360A3D29EEA436FCFB7E44C735D117C42D1C1835420B6B9942DD4F1B";
        QCOMPARE(UpdateLogic::ParseSha256((h + "  Racing_8_DX_Recomp-x86_64.AppImage\n").toUtf8()), h.toLower());
        QCOMPARE(UpdateLogic::ParseSha256((h.toLower() + "\n").toUtf8()), h.toLower());
        QCOMPARE(UpdateLogic::ParseSha256("not a checksum"), QString());
        QCOMPARE(UpdateLogic::ParseSha256(h.left(63).toUtf8()), QString());
    }
    void fileHash() {
        QTemporaryDir dir;
        QFile f(dir.filePath("x"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("abc");
        f.close();
        QCOMPARE(UpdateLogic::FileSha256(dir.filePath("x")), QString("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
        QCOMPARE(UpdateLogic::FileSha256(dir.filePath("missing")), QString());
    }
    void replace() {
        QTemporaryDir dir;
        const auto write = [&](const char* name, const char* data) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        write("launcher", "old");
        write("launcher.new", "new");
        QCOMPARE(UpdateLogic::ReplaceFile(dir.filePath("launcher.new"), dir.filePath("launcher")), QString());
        QFile f(dir.filePath("launcher"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("new"));
        QVERIFY(!QFileInfo::exists(dir.filePath("launcher.new")));
        // A failing replacement leaves the existing launcher alone.
        QVERIFY(!UpdateLogic::ReplaceFile(dir.filePath("does-not-exist"), dir.filePath("launcher")).isEmpty());
        QFile g(dir.filePath("launcher"));
        QVERIFY(g.open(QIODevice::ReadOnly));
        QCOMPARE(g.readAll(), QByteArray("new"));
    }
};
QTEST_APPLESS_MAIN(UpdateLogicTest)
#include "test_update_logic.moc"
