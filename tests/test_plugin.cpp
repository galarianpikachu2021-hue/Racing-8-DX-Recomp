// SPDX-License-Identifier: GPL-3.0-or-later
// Plugin zips: only real plugin zips are accepted, with the reason when not; installing replaces an older version.
#include <QtTest>
#include <QDirIterator>
#include <zlib.h>

#include "emblem_preview.h"
#include "plugin.h"
#include "char_mod.h"
#include "kart_mod.h"
#include "bntx_edit.h"
#include "ctgp_ceremony.h"
#include "menu_merge.h"

#include "plugin_tab.h"
#include <QPushButton>
#include <QTabWidget>
#include <QComboBox>
#include <QHeaderView>
#include <QSignalSpy>
#include <QTableWidget>
#include <memory>

namespace {

QByteArray U16(quint16 v) { QByteArray b(2, 0); memcpy(b.data(), &v, 2); return b; }
QByteArray U32(quint32 v) { QByteArray b(4, 0); memcpy(b.data(), &v, 4); return b; }

// A stored (uncompressed) zip.
QString MakeZip(const QString& path, const QList<QPair<QString, QByteArray>>& files) {
    QByteArray out, central;
    for (const auto& f : files) {
        const QByteArray name = f.first.toUtf8();
        const quint32 crc = crc32(0, reinterpret_cast<const Bytef*>(f.second.constData()), static_cast<uInt>(f.second.size()));
        const quint32 offset = static_cast<quint32>(out.size());
        out += QByteArray("PK\x03\x04") + U16(20) + U16(0) + U16(0) + U16(0) + U16(0) + U32(crc) + U32(f.second.size()) + U32(f.second.size()) +
               U16(name.size()) + U16(0) + name + f.second;
        central += QByteArray("PK\x01\x02") + U16(20) + U16(20) + U16(0) + U16(0) + U16(0) + U16(0) + U32(crc) + U32(f.second.size()) +
                   U32(f.second.size()) + U16(name.size()) + U16(0) + U16(0) + U16(0) + U16(0) + U32(0) + U32(offset) + name;
    }
    const quint32 cd_offset = static_cast<quint32>(out.size());
    out += central + QByteArray("PK\x05\x06") + U16(0) + U16(0) + U16(files.size()) + U16(files.size()) + U32(central.size()) + U32(cd_offset) + U16(0);
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(out);
    return path;
}

const char* kManifest = R"({"format":"kartrecomp-plugin","format_version":1,"id":"demo-plugin","name":"Demo","version":"1.0",
  "author":"x","features":["cups"]})";

} // namespace

class TestPlugin : public QObject {
    Q_OBJECT
private slots:
    void localKartArchives() {
        const QString path = qEnvironmentVariable("KART_TEST_ARCHIVES");
        if (path.isEmpty()) QSKIP("Set KART_TEST_ARCHIVES for local archives");
        QTemporaryDir temp;
        const QDir dir(path);
        QString error;
        const auto library = temp.filePath("library");
        QVERIFY2(KartMod::Import({dir.filePath("mkw_reel_racer.zip"), dir.filePath("mkw_reel_racer_-_partsbin_.zip"),
                                 dir.filePath("mkw_reel_racer_-_elink2bin_.zip")}, library, &error), qPrintable(error));
        QVERIFY2(KartMod::Import({dir.filePath("biddybuggy_mkw_.zip")}, library, &error), qPrintable(error));
        const auto mods = temp.filePath("mods");
        QVERIFY(QDir().mkpath(mods));
        QJsonObject options{{"kart_mods", QJsonObject{{"MK_00", 1}, {"MK_01", 1}}}};
        QVERIFY2(KartMod::SyncMods(library, mods, options, &error), qPrintable(error));
        QDir mounted(mods + "/More karts/romfs");
        for (const auto* file : {"Common/Mush/Parts.bin", "Common/Effect/elink2.bin", "Kart/Body/BodyK_Cat.szs",
                                 "Kart/Body/BodyK_Ten.szs", "Kart/Tire/TireK_Std.szs", "Kart/Tire/TireK_Mtl.szs"})
            QVERIFY2(mounted.exists(file), file);
        QVERIFY(QDir(mounted.filePath("Kart/BodyTex")).entryList({"*.szs"}).size() >= 20);
        QVERIFY(KartMod::SyncMods({}, mods, {}, &error));
        QVERIFY(!mounted.exists());
        QList<CharMod::Imported> coin;
        QVERIFY2(CharMod::ImportAll(dir.filePath("playable_coin_mk8dx.zip"), temp.filePath("coin"), &coin, &error), qPrintable(error));
        QVERIFY(!coin.empty());
    }

    void importKartSet() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString base = temp.filePath("karts");
        const auto main = MakeZip(temp.filePath("main.zip"), {
            {"Demo/romfs/Kart/Body/BodyK_Cat.szs", "body"},
            {"Demo/romfs/Kart/Tire/TireK_Mtl.szs", "tire"},
            {"Demo/UI/tc_KP_K_Cat^l.png", "icon"}});
        const auto parts = MakeZip(temp.filePath("wheel.zip"), {{"Parts.bin", "STRP0123456789ab"}});
        const auto effects = MakeZip(temp.filePath("effects.zip"), {{"elink2.bin", "XLNK0123456789ab"}});
        QString error;
        QVERIFY(!KartMod::Import({parts, effects}, base, &error));
        QVERIFY(KartMod::List(base).isEmpty());
        QVERIFY2(KartMod::Import({parts, main, effects}, base, &error), qPrintable(error));
        const auto list = KartMod::List(base);
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.first().name, "Demo");
        QCOMPARE(list.first().body, "BodyK_Cat");
        QVERIFY(list.first().parts && list.first().effects);
        QCOMPARE(list.first().tires, QStringList{"TireK_Mtl.szs"});
        QVERIFY(QFileInfo::exists(base + "/MK_00/icons/tc_KP_K_Cat^l.png"));
        QVERIFY(!KartMod::Import({main, parts, parts}, base, &error));
        QCOMPARE(KartMod::List(base).size(), 1);
        const auto single = MakeZip(temp.filePath("single.zip"), {
            {"romfs/Kart/Body/BodyK_Ten.szs", "body"},
            {"romfs/Kart/BodyTex/BodyK_Ten_A_Alb.szs", "texture"},
            {"romfs/Kart/Tire/TireK_Std.szs", "tire"}});
        QVERIFY2(KartMod::Import({single}, base, &error), qPrintable(error));
        QCOMPARE(KartMod::List(base).size(), 2);
        QVERIFY(QFileInfo::exists(base + "/MK_01/romfs/Kart/BodyTex/BodyK_Ten_A_Alb.szs"));
        const auto mods = temp.filePath("mods/0100152000022000");
        QVERIFY(QDir().mkpath(mods));
        QVERIFY(QDir().mkpath(temp.filePath("user/config")));
        QVERIFY(QFile(temp.filePath("user/config/sdl2-config.ini")).open(QIODevice::WriteOnly));
        QJsonObject options{{"kart_mods", QJsonObject{{"MK_00", 2}, {"MK_01", 2}}}};
        QVERIFY2(KartMod::SyncMods(base, mods, options, &error), qPrintable(error));
        QDir fs(mods + "/More karts/romfs");
        QVERIFY(!fs.exists("Kart/Body/BodyK_Cat.szs"));
        QVERIFY(fs.exists("KartSlot/MK_00/Kart/Body/BodyK_Cat.szs"));
        QVERIFY(fs.exists("KartSlot/MK_01/Kart/BodyTex/BodyK_Ten_A_Alb.szs"));
        // unchanged choice: nothing copied again (a file added by hand stays)
        QVERIFY(QFile(mods + "/More karts/probe").open(QIODevice::WriteOnly));
        QVERIFY(KartMod::SyncMods(base, mods, options, &error));
        QVERIFY(QFileInfo::exists(mods + "/More karts/probe"));
        QCOMPARE(KartMod::BodyId("BodyK_Cat"), 4);
        QCOMPARE(KartMod::BodyId("BodyK_Ten"), 9);
        QCOMPARE(KartMod::BodyId("BodyK_Unknown"), -1);
        QVERIFY(KartMod::SyncMods({}, mods, {}, &error));
        QVERIFY(!fs.exists());
        QVERIFY(QDir().mkpath(mods + "/More karts"));
        QVERIFY(QFile(mods + "/More karts/unrelated").open(QIODevice::WriteOnly));
        QVERIFY(KartMod::SyncMods({}, mods, {}, &error));
        QVERIFY(QFileInfo::exists(mods + "/More karts/unrelated"));
    }

    void emblemFraming() {
        QImage image(400, 200, QImage::Format_ARGB32);
        image.fill(Qt::red);
        EmblemPreview preview(image);
        QCOMPARE(preview.result().pixelColor(128, 128), QColor(Qt::red));
        QCOMPARE(preview.result().pixelColor(128, 32), QColor(Qt::red));
        preview.setFraming({}, 0.5);
        QCOMPARE(preview.result().pixelColor(128, 32).alpha(), 0);
        preview.setFraming({}, 1);
        QCOMPARE(preview.result().pixelColor(128, 32), QColor(Qt::red));
        QCOMPARE(preview.result().pixelColor(8, 8).alpha(), 0); // outside the circle
        // dragging down by 72 of the 256 px circle moves the picture down: its top edge leaves the circle's top
        QTest::mousePress(&preview, Qt::LeftButton, {}, QPoint(160, 160));
        QTest::mouseMove(&preview, QPoint(160, 232));
        QTest::mouseRelease(&preview, Qt::LeftButton, {}, QPoint(160, 232));
        QVERIFY(std::abs(preview.offset().y() - 72.0 / 256.0) < 1e-6);
        QCOMPARE(preview.result().pixelColor(128, 32).alpha(), 0);
        QCOMPARE(preview.result().pixelColor(128, 128), QColor(Qt::red));
    }

    void colourButtonUsesPalette() { // the launcher's style draws the colour; a style sheet would fight it
        QPushButton b;
        PluginTabDetail::StyleColorButton(&b, QStringLiteral("#aa0000"));
        QVERIFY(b.styleSheet().isEmpty());
        QCOMPARE(b.palette().color(QPalette::Button), QColor("#aa0000"));
        QCOMPARE(b.palette().color(QPalette::ButtonText), QColor(Qt::white)); // dark colour: light text
        PluginTabDetail::StyleColorButton(&b, QStringLiteral("#ffcc00"));
        QCOMPARE(b.palette().color(QPalette::ButtonText), QColor(Qt::black));
        QCOMPARE(b.text(), QStringLiteral("#ffcc00"));
    }

    void builtInUpdate() {
        QTemporaryDir d;
        const QString root = d.path();
        QVERIFY(Plugin::UpdateBuiltIn(root).isEmpty()); // not installed: left alone
        const QString folder = Plugin::FolderOf(root, "more-than-ctgp");
        QDir().mkpath(folder + "/tabs");
        QFile old(folder + "/plugin.json");
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write(R"({"format":"kartrecomp-plugin","format_version":1,"id":"more-than-ctgp","name":"More than CTGP","version":"0.2.0","features":["cups"]})");
        old.close();
        QFile tab(folder + "/tabs/more.json");
        QVERIFY(tab.open(QIODevice::WriteOnly));
        tab.write(R"({"title":"More","widgets":[]})");
        tab.close();
        QCOMPARE(Plugin::UpdateBuiltIn(root), QStringList{"more-than-ctgp"});
        QCOMPARE(Plugin::Installed(root).value(0).version, QStringLiteral("0.4.2"));
        QVERIFY(!QImage(folder + "/icon.png").isNull()); // its logo comes along
        QFile now(folder + "/tabs/more.json");
        QVERIFY(now.open(QIODevice::ReadOnly));
        const auto definition = QJsonDocument::fromJson(now.readAll()).object();
        QVERIFY(Plugin::ValidateTab(definition).isEmpty());
        PluginTab page("more-than-ctgp", folder, root, definition);
        auto* tabs = page.findChild<QTabWidget*>();
        QVERIFY(tabs);
        int characters = -1;
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->tabText(i) == "Characters") characters = i;
        QVERIFY(characters >= 0);
        bool hasKarts = false;
        for (int i = 0; i < tabs->count(); ++i) hasKarts |= tabs->tabText(i) == "Karts";
        QVERIFY(hasKarts);
        tabs->setCurrentIndex(characters);
        page.show();
        bool canAdd = false;
        for (auto* button : tabs->currentWidget()->findChildren<QPushButton*>())
            if (button->text() == "Add character…" && button->isVisible() && button->isEnabled())
                canAdd = true;
        QVERIFY(canAdd);
        QVERIFY(Plugin::UpdateBuiltIn(root).isEmpty()); // current: nothing to do
    }
    // The Karts page of More than CTGP with one kart entry (MK_00 on BodyK_Std); returns the page's kart table.
    static QTableWidget* KartPage(const QString& root, std::unique_ptr<PluginTab>& page) {
        const QString folder = Plugin::FolderOf(root, "more-than-ctgp");
        QDir().mkpath(folder + "/tabs");
        QFile tab(folder + "/tabs/more.json");
        if (!tab.exists()) {
            QFile source(QFINDTESTDATA("../plugins/more-than-ctgp/tabs/more.json"));
            if (!source.open(QIODevice::ReadOnly) || !tab.open(QIODevice::WriteOnly)) return nullptr;
            tab.write(source.readAll());
            tab.close();
        }
        const QString entry = root + "/plugins/more-than-ctgp/karts/MK_00";
        QDir().mkpath(entry + "/romfs/Kart/Body");
        QFile info(entry + "/info.json");
        if (info.open(QIODevice::WriteOnly)) info.write(R"({"name":"Test kart","body":"BodyK_Std"})"), info.close();
        QFile body(entry + "/romfs/Kart/Body/BodyK_Std.szs");
        if (body.open(QIODevice::WriteOnly)) body.write("FRES    "), body.close();
        QFile def(folder + "/tabs/more.json");
        if (!def.open(QIODevice::ReadOnly)) return nullptr;
        page = std::make_unique<PluginTab>("more-than-ctgp", folder, root, QJsonDocument::fromJson(def.readAll()).object());
        for (auto* t : page->findChildren<QTableWidget*>())
            if (t->columnCount() == 7 && t->horizontalHeaderItem(3) && t->horizontalHeaderItem(3)->text() == "Wheels") return t;
        return nullptr;
    }
    void wheelsSettingRoundTrip() {
        QTemporaryDir d;
        std::unique_ptr<PluginTab> page;
        QTableWidget* karts = KartPage(d.path(), page);
        QVERIFY(karts);
        QCOMPARE(karts->rowCount(), 1);
        auto* wheels = qobject_cast<QComboBox*>(karts->cellWidget(0, 3));
        QVERIFY(wheels);
        QCOMPARE(wheels->currentIndex(), 0); // included tires by default
        wheels->setCurrentIndex(1);
        QCOMPARE(Plugin::LoadSettings(d.path(), "more-than-ctgp").value("kart_wheels").toObject().value("MK_00").toString(), QStringLiteral("hidden"));
        QTableWidget* again = KartPage(d.path(), page);
        QCOMPARE(qobject_cast<QComboBox*>(again->cellWidget(0, 3))->currentIndex(), 1);
        qobject_cast<QComboBox*>(again->cellWidget(0, 3))->setCurrentIndex(0);
        QVERIFY(!Plugin::LoadSettings(d.path(), "more-than-ctgp").value("kart_wheels").toObject().contains("MK_00"));
    }
    void gliderSettingRoundTrip() {
        QTemporaryDir d;
        std::unique_ptr<PluginTab> page;
        QTableWidget* karts = KartPage(d.path(), page);
        QVERIFY(karts);
        auto* glider = qobject_cast<QComboBox*>(karts->cellWidget(0, 4));
        QVERIFY(glider);
        glider->setCurrentIndex(1);
        QCOMPARE(Plugin::LoadSettings(d.path(), "more-than-ctgp").value("kart_glider").toObject().value("MK_00").toString(), QStringLiteral("hidden"));
        QTableWidget* again = KartPage(d.path(), page);
        QCOMPARE(qobject_cast<QComboBox*>(again->cellWidget(0, 4))->currentIndex(), 1);
    }
    void pictureNeedsConfirmation() {
        QTemporaryDir d;
        std::unique_ptr<PluginTab> page;
        QTableWidget* karts = KartPage(d.path(), page);
        QVERIFY(karts);
        auto* make = qobject_cast<QPushButton*>(karts->cellWidget(0, 5));
        QVERIFY(make && make->isEnabled());
        QSignalSpy spy(page.get(), &PluginTab::makePicturesRequested);
        const auto keep = PluginTab::confirm_pictures;
        int asked = 0, last_count = 0;
        PluginTab::confirm_pictures = [&](QWidget*, int count) { ++asked, last_count = count; return false; };
        make->click();
        QCOMPARE(asked, 1);
        QCOMPARE(last_count, 1);
        QCOMPARE(spy.count(), 0); // Cancel: nothing is made
        PluginTab::confirm_pictures = [&](QWidget*, int) { ++asked; return true; };
        make->click();
        PluginTab::confirm_pictures = keep;
        QCOMPARE(asked, 2);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toStringList(), QStringList{"MK_00"});
    }
    void addCompanionsToAKart() {
        QTemporaryDir temp;
        const QString library = temp.filePath("library");
        QString error;
        QVERIFY2(KartMod::Import({MakeZip(temp.filePath("main.zip"), {{"Kart/romfs/Kart/Body/BodyK_Cat.szs", "body"}})}, library, &error), qPrintable(error));
        const QString entry = library + "/MK_00";
        QVERIFY(!QFileInfo::exists(entry + "/romfs/Common/Mush/Parts.bin"));
        const auto parts = MakeZip(temp.filePath("partsbin_.zip"), {{"Parts.bin", "STRP0123456789ab"}});
        const auto exhaust = MakeZip(temp.filePath("exhaust_edit.zip"), {{"elink2.bin", "XLNK0123456789ab"}});
        QVERIFY2(KartMod::AddCompanions(entry, {parts, exhaust}, &error), qPrintable(error));
        const auto k = KartMod::List(library).value(0);
        QVERIFY(k.parts);
        QVERIFY(k.effects);
        // a newer Parts.bin replaces the old one
        QVERIFY2(KartMod::AddCompanions(entry, {MakeZip(temp.filePath("p2.zip"), {{"Parts.bin", "STRPnewer-file-x"}})}, &error), qPrintable(error));
        QFile now(entry + "/romfs/Common/Mush/Parts.bin");
        QVERIFY(now.open(QIODevice::ReadOnly));
        QCOMPARE(now.readAll(), QByteArray("STRPnewer-file-x"));
        // refused: another body, broken files, nothing usable; the entry stays as it was
        QVERIFY(!KartMod::AddCompanions(entry, {MakeZip(temp.filePath("b.zip"), {{"romfs/Kart/Body/BodyK_Std.szs", "x"}})}, &error));
        QVERIFY(!KartMod::AddCompanions(entry, {MakeZip(temp.filePath("bad.zip"), {{"Parts.bin", "NOPE0123456789ab"}})}, &error));
        QVERIFY(!KartMod::AddCompanions(entry, {MakeZip(temp.filePath("none.zip"), {{"readme.txt", "hi"}})}, &error));
        QVERIFY(!QFileInfo::exists(entry + "/romfs/Kart/Body/BodyK_Std.szs"));
        QVERIFY(now.seek(0));
        QCOMPARE(now.readAll(), QByteArray("STRPnewer-file-x"));
    }
    void hiddenPartsSpec() {
        QTemporaryDir temp;
        const QString lib = temp.path();
        for (const auto& [slug, body] : {std::pair{"MK_00", "BodyK_Ten"}, std::pair{"MK_01", "BodyK_Spo"}, std::pair{"MK_02", "BodyB_Jet"}}) {
            QDir().mkpath(lib + "/" + slug + "/romfs/Kart/Body");
            QFile f(lib + "/" + slug + "/info.json");
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(QJsonObject{{"name", slug}, {"body", body}}).toJson());
            f.close();
            QFile b(lib + "/" + slug + "/romfs/Kart/Body/" + body + ".szs");
            QVERIFY(b.open(QIODevice::WriteOnly));
            b.write("x");
        }
        const QJsonObject settings{{"kart_mods", QJsonObject{{"MK_00", 1}, {"MK_01", 2}, {"MK_02", 0}}},
                                   {"kart_wheels", QJsonObject{{"MK_00", "hidden"}, {"MK_01", "hidden"}, {"MK_02", "hidden"}}},
                                   {"kart_glider", QJsonObject{{"MK_01", "hidden"}}}};
        // Replace is named by the body it replaces, New kart by its slug; a kart that is off is left out
        QCOMPARE(KartMod::HiddenParts(lib, settings), QStringLiteral("BodyK_Ten=w,MK_01=wg"));
        QVERIFY(KartMod::HiddenParts(lib, QJsonObject{{"kart_mods", QJsonObject{{"MK_00", 1}}}}).isEmpty());
    }
    // The kart pictures go into the game's own menu files (KARTRECOMP_TEST_VANILLA_CMN = a UI/cmn folder with menu.sarc and menu/).
    static QByteArray KartPartsBntx(const QString& menu_sarc) {
        QFile f(menu_sarc);
        if (!f.open(QIODevice::ReadOnly)) return {};
        MenuMerge::Archive menu, layout;
        if (!menu.read(f.readAll())) return {};
        const int i = menu.find("mn_L_KartParts_00.szs");
        if (i < 0 || !layout.read(MenuMerge::Yaz0Decode(menu.members[i].data))) return {};
        for (const auto& m : layout.members)
            if (m.data.startsWith("BNTX")) return m.data;
        return {};
    }
    static CtgpCeremony::Rgba Solid(int w, int h, char r, char g, char b) {
        CtgpCeremony::Rgba p{w, h, QByteArray(w * h * 4, '\0')};
        for (int i = 0; i < w * h; ++i) p.px[i * 4] = r, p.px[i * 4 + 1] = g, p.px[i * 4 + 2] = b, p.px[i * 4 + 3] = char(255);
        return p;
    }
    void kartIconsIntoTheGame() {
        const QString cmn = qEnvironmentVariable("KARTRECOMP_TEST_VANILLA_CMN");
        if (cmn.isEmpty()) QSKIP("set KARTRECOMP_TEST_VANILLA_CMN (the game's UI/cmn with menu.sarc and menu/)");
        QTemporaryDir temp;
        const QString mod = temp.filePath("!More Body icons");
        QString error;
        const QList<KartMod::KartIcon> icons{{"MK_01", "BodyK_Spo", 1, Solid(200, 128, char(250), 0, 0)},
                                             {"MK_02", "BodyK_Pwc", 2, Solid(200, 128, 0, char(250), 0)},
                                             {"MK_00", "BodyK_Ten", 1, Solid(200, 128, 0, 0, char(250))}};
        QVERIFY2(KartMod::WriteIcons(icons, mod, cmn + "/menu.sarc", cmn + "/menu", &error), qPrintable(error));
        const QByteArray before = KartPartsBntx(cmn + "/menu.sarc"), after = KartPartsBntx(mod + "/romfs/UI/cmn/menu.sarc");
        QVERIFY(!after.isEmpty());
        // replaceIconSwapsTexture: the body's own texture shows the picture, in its own format and size
        const auto spo = CtgpCeremony::DecodeTexture(after, &error, "tc_KP_K_Spo^l");
        QCOMPARE(spo.w, 200);
        QCOMPARE(uchar(spo.px[0]), uchar(250));
        QCOMPARE(uchar(spo.px[1]), uchar(0));
        QCOMPARE(CtgpCeremony::DecodeTexture(after, &error, "tc_KP_K_Cat^l").px, CtgpCeremony::DecodeTexture(before, &error, "tc_KP_K_Cat^l").px);
        // newKartAddsTexture: one more texture, named after the slot; the body it is based on keeps its picture
        QCOMPARE(Bntx::Names(after).size(), Bntx::Names(before).size() + 1);
        QVERIFY(Bntx::DictFinds(after, KartMod::SlotTexture("MK_02")));
        QCOMPARE(uchar(CtgpCeremony::DecodeTexture(after, &error, "tc_KP_MK_02^l").px[1]), uchar(250));
        QCOMPARE(CtgpCeremony::DecodeTexture(after, &error, "tc_KP_K_Pwc^l").px, CtgpCeremony::DecodeTexture(before, &error, "tc_KP_K_Pwc^l").px);
        // a body painted per character: every one of its loose pictures is swapped
        const QStringList loose = QDir(cmn + "/menu").entryList({"tc_KP_K_Ten_*^l.bntx"});
        QVERIFY(!loose.isEmpty());
        QCOMPARE(QDir(mod + "/romfs/UI/cmn/menu").entryList({"*.bntx"}), loose);
        QFile one(mod + "/romfs/UI/cmn/menu/" + loose.first());
        QVERIFY(one.open(QIODevice::ReadOnly));
        QCOMPARE(uchar(CtgpCeremony::DecodeTexture(one.readAll(), &error).px[2]), uchar(250));
        // unchanged: not written again; nothing chosen: the mod goes
        const QDateTime made = QFileInfo(mod + "/.signature").lastModified();
        QVERIFY2(KartMod::WriteIcons(icons, mod, cmn + "/menu.sarc", cmn + "/menu", &error), qPrintable(error));
        QCOMPARE(QFileInfo(mod + "/.signature").lastModified(), made);
        QVERIFY(KartMod::WriteIcons({}, mod, cmn + "/menu.sarc", cmn + "/menu", &error));
        QVERIFY(!QFileInfo::exists(mod));
    }
    void versions() {
        QVERIFY(Plugin::NewerVersion("0.3.0", "0.2.0"));
        QVERIFY(Plugin::NewerVersion("0.10", "0.9.9"));
        QVERIFY(!Plugin::NewerVersion("0.2.0", "0.2"));
        QVERIFY(!Plugin::NewerVersion("0.2.0", "0.3.0"));
    }
    void manifest() {
        QVERIFY(Plugin::ParseManifest(kManifest).valid);
        QVERIFY(!Plugin::ParseManifest("not json").valid);
        QVERIFY(!Plugin::ParseManifest(R"({"id":"x"})").valid);
        QVERIFY(!Plugin::ParseManifest(R"({"format":"kartrecomp-plugin","format_version":1,"id":"Bad Id","name":"a","version":"1"})").valid);
        QVERIFY(!Plugin::ParseManifest(R"({"format":"kartrecomp-plugin","format_version":2,"id":"ok-id","name":"a","version":"1"})").valid);
        QVERIFY(!Plugin::ParseManifest(R"({"format":"kartrecomp-plugin","format_version":1,"id":"ok-id","name":"a","version":"1","features":["root"]})").valid);
    }
    void refusesWhatIsNotAPlugin() {
        QTemporaryDir d;
        // a mod zip
        auto r = Plugin::InspectZip(MakeZip(d.filePath("mod.zip"), {{"romfs/a.bin", "x"}}));
        QVERIFY(!r.valid);
        QVERIFY(r.error.contains("plugin.json"));
        // code inside
        r = Plugin::InspectZip(MakeZip(d.filePath("code.zip"), {{"plugin.json", kManifest}, {"data/evil.so", "x"}}));
        QVERIFY(!r.valid);
        QVERIFY(r.error.contains("code"));
        // path tricks
        r = Plugin::InspectZip(MakeZip(d.filePath("trick.zip"), {{"plugin.json", kManifest}, {"romfs/../../x", "x"}}));
        QVERIFY(!r.valid);
        // exefs is code
        r = Plugin::InspectZip(MakeZip(d.filePath("exefs.zip"), {{"plugin.json", kManifest}, {"exefs/main", "x"}}));
        QVERIFY(!r.valid);
        // empty
        r = Plugin::InspectZip(MakeZip(d.filePath("empty.zip"), {{"plugin.json", R"({"format":"kartrecomp-plugin","format_version":1,"id":"nothing","name":"n","version":"1"})"}}));
        QVERIFY(!r.valid);
        // not a zip
        QFile f(d.filePath("x.zip"));
        f.open(QIODevice::WriteOnly);
        f.write("hello");
        f.close();
        QVERIFY(!Plugin::InspectZip(d.filePath("x.zip")).valid);
    }
    void installReplaceRemove() {
        QTemporaryDir d;
        const QString zip1 = MakeZip(d.filePath("p.zip"), {{"plugin.json", kManifest}, {"romfs/a.bin", "one"}, {"tabs/t.json", "{}"}, {"readme.md", "hi"}});
        const auto rep = Plugin::InspectZip(zip1);
        QVERIFY2(rep.valid, qPrintable(rep.error));
        QVERIFY(rep.has_romfs);
        QCOMPARE(rep.tabs, QStringList{"t.json"});
        const QString root = d.filePath("game");
        QString err;
        QVERIFY2(Plugin::Install(zip1, root, &err), qPrintable(err));
        QCOMPARE(Plugin::Installed(root).size(), 1);
        QVERIFY(QFile::exists(Plugin::FolderOf(root, "demo-plugin") + "/romfs/a.bin"));
        // a new version replaces the old
        const QString zip2 = MakeZip(d.filePath("p2.zip"), {{"plugin.json", kManifest}, {"romfs/b.bin", "two"}});
        QVERIFY2(Plugin::Install(zip2, root, &err), qPrintable(err));
        QVERIFY(!QFile::exists(Plugin::FolderOf(root, "demo-plugin") + "/romfs/a.bin"));
        QVERIFY(QFile::exists(Plugin::FolderOf(root, "demo-plugin") + "/romfs/b.bin"));
        QVERIFY(Plugin::Remove(root, "demo-plugin", &err));
        QCOMPARE(Plugin::Installed(root).size(), 0);
        QVERIFY(!Plugin::Remove(root, "demo-plugin", &err));
    }
    void shippedMoreThanCtgp() {
        // the plugin in plugins/more-than-ctgp must pass the launcher's own checks
        QTemporaryDir d;
        const QString src = QStringLiteral(KARTRECOMP_SOURCE_DIR "/plugins/more-than-ctgp");
        QList<QPair<QString, QByteArray>> files;
        QDirIterator it(src, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            const QString rel = QDir(src).relativeFilePath(f);
            if (rel.endsWith(".zip") || rel.endsWith(".sh")) continue;
            QFile in(f);
            QVERIFY(in.open(QIODevice::ReadOnly));
            files.append({rel, in.readAll()});
        }
        QVERIFY(!files.isEmpty());
        const auto rep = Plugin::InspectZip(MakeZip(d.filePath("m.zip"), files));
        QVERIFY2(rep.valid, qPrintable(rep.error));
        QVERIFY(!rep.tabs.isEmpty());
        for (const auto& f : files)
            if (f.first.startsWith("tabs/")) QVERIFY2(Plugin::ValidateTab(QJsonDocument::fromJson(f.second).object()).isEmpty(), qPrintable(f.first));
    }
    void tabs() {
        const auto doc = [](const char* j) { return QJsonDocument::fromJson(j).object(); };
        QVERIFY(Plugin::ValidateTab(doc(R"({"title":"More","widgets":[{"type":"check","key":"a","text":"A"}]})")).isEmpty());
        QVERIFY(!Plugin::ValidateTab(doc(R"({"title":"More","widgets":[{"type":"bogus","key":"a"}]})")).isEmpty());
        QVERIFY(!Plugin::ValidateTab(doc(R"({"title":"More","widgets":[{"type":"check","key":"a"},{"type":"check","key":"a"}]})")).isEmpty());
        QVERIFY(!Plugin::ValidateTab(doc(R"({"widgets":[]})")).isEmpty());
    }
};

QTEST_MAIN(TestPlugin)
#include "test_plugin.moc"
