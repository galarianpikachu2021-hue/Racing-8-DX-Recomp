// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "menu_merge.h"
#include "mod_addon.h"

namespace {
void Write(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}
} // namespace

class TestModAddon : public QObject {
    Q_OBJECT
private slots:
    void generatedIconsNeverFeedBackIntoCupSource() {
        QTemporaryDir root;
        const QString mods = root.filePath("mods/0100152000022000/");
        const QString menu = "/romfs/UI/cmn/menu.sarc";
        const QString original = mods + "CTGP DX Cups" + menu;
        Write(original, "original");
        QCOMPARE(ModAddon::IconSource(root.path(), "menu.sarc"), original);
        Write(mods + "!More GP icons" + menu, "cups");
        Write(mods + "!More Char icons" + menu, "cups and characters");
        Write(mods + "!Merged menus" + menu, "merged");
        QCOMPARE(ModAddon::IconSource(root.path(), "menu.sarc"), original);
        QCOMPARE(ModAddon::EnabledModDirs(root.path()).size(), 3);
        QVERIFY(QFile::remove(original));
        QVERIFY(ModAddon::IconSource(root.path(), "menu.sarc").isEmpty());
    }

    // Opt-in: KARTRECOMP_TEST_HIRES_ZIP=<the user's High Resolution Models zip>: it imports as one mod with a romfs and no code.
    void highResolutionModelsZipImports() {
        const QString zip = qEnvironmentVariable("KARTRECOMP_TEST_HIRES_ZIP");
        if (zip.isEmpty()) QSKIP("set KARTRECOMP_TEST_HIRES_ZIP");
        QTemporaryDir root;
        QString error;
        QVERIFY2(ModAddon::ImportModZip(zip, root.path(), &error, {}), qPrintable(error));
        const auto mods = ModAddon::ListMods(root.path());
        QCOMPARE(mods.size(), 1);
        QVERIFY2(mods[0].name.toLower().replace('_', ' ').contains("high resolution models"), qPrintable(mods[0].name));
        QVERIFY(mods[0].has_romfs);
        QVERIFY(!mods[0].has_exefs);
        QVERIFY(QFileInfo::exists(root.filePath("mods/0100152000022000/" + mods[0].name + "/romfs/Driver/Mario.szs")));
    }
    // The high-resolution models act like the game's own models: they load after every other mod, whatever the names.
    void highResolutionModelsLoadLast() {
        QTemporaryDir root, config;
        const QString mods = root.filePath(QStringLiteral("mods/0100152000022000"));
        for (const char* name : {"Aardvark kart", "High Resolution Models (v2.0.0b)", "Link HD", "zz last"})
            Write(mods + QLatin1Char('/') + QLatin1String(name) + QStringLiteral("/romfs/Driver/Mario.szs"), "x");
        const QString ini = config.filePath(QStringLiteral("sdl2-config.ini"));
        Write(ini, "[DisabledAddOns]\nsize=0\n");
        ModAddon::SetConfigFile(ini);
        QStringList names;
        for (const auto& d : ModAddon::EnabledModDirs(root.path())) names << QFileInfo(d).fileName();
        QCOMPARE(names, (QStringList{"Aardvark kart", "Link HD", "zz last", "High Resolution Models (v2.0.0b)"}));
        QVERIFY(ModAddon::IsHiResMod(QStringLiteral("high_resolution_models_v200b_")));
        QVERIFY(!ModAddon::IsHiResMod(QStringLiteral("Link HD")));
        ModAddon::SetConfigFile({});
    }
    // The installed layout (AppImage, Windows zip) keeps the config outside the game folder: the disabled-mods list must come from it.
    // Then: the clean-up call made after every change must not delete a menu merge that is still wanted (4.0.1 froze at the flag
    // screen because the merged menus were removed right after they were made).
    void configElsewhereAndMergedMenusSurviveCleanup() {
        QTemporaryDir root, config;
        const QString mods = root.filePath(QStringLiteral("mods/0100152000022000"));
        Write(mods + QStringLiteral("/Vector/romfs/UI/cmn/menu.sarc"), "SARC");
        Write(mods + QStringLiteral("/Off/romfs/UI/cmn/menu.sarc"), "SARC");
        Write(root.filePath(QStringLiteral("module/module.json")), R"({ "engineVersion": "x", "update": "4.0.1" })");
        const QString ini = config.filePath(QStringLiteral("sdl2-config.ini"));
        Write(ini, "[DisabledAddOns]\nsize=1\n1\\title_id=72080821221203968\n1\\disabled\\size=1\n1\\disabled\\1\\d=Off\n");
        ModAddon::SetConfigFile(ini);

        const QStringList enabled = ModAddon::EnabledModDirs(root.path());
        QCOMPARE(enabled.size(), 1);
        QVERIFY(enabled.first().endsWith(QStringLiteral("/Vector")));

        const QString merged = mods + QLatin1Char('/') + QLatin1String(MenuMerge::kMergedModName);
        Write(merged + QStringLiteral("/romfs/UI/cmn/menu.sarc"), "SARC");
        QString error;
        QVERIFY(ModAddon::UpdateMenuMerge(root.path(), {}, {}, &error, nullptr)); // clean-up only
        QVERIFY(QFileInfo::exists(merged + QStringLiteral("/romfs/UI/cmn/menu.sarc")));

        // No mod replaces menus any more: the merged copy is stale and goes.
        Write(ini, "[DisabledAddOns]\nsize=1\n1\\title_id=72080821221203968\n1\\disabled\\size=2\n1\\disabled\\1\\d=Off\n1\\disabled\\2\\d=Vector\n");
        QVERIFY(ModAddon::UpdateMenuMerge(root.path(), {}, {}, &error, nullptr));
        QVERIFY(!QFileInfo::exists(merged));
        ModAddon::SetConfigFile({});
    }
};

QTEST_GUILESS_MAIN(TestModAddon)
#include "test_mod_addon.moc"
