// SPDX-License-Identifier: GPL-3.0-or-later
// Plugin zips: only real plugin zips are accepted, with the reason when not; installing replaces an older version.
#include <QtTest>
#include <QDirIterator>
#include <zlib.h>

#include "plugin.h"
#include "plugin_tab.h"
#include <QPushButton>
#include <QTabWidget>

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
        QCOMPARE(Plugin::Installed(root).value(0).version, QStringLiteral("0.3.0"));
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
        tabs->setCurrentIndex(characters);
        page.show();
        bool canAdd = false;
        for (auto* button : tabs->currentWidget()->findChildren<QPushButton*>())
            if (button->text() == "Add character…" && button->isVisible() && button->isEnabled())
                canAdd = true;
        QVERIFY(canAdd);
        QVERIFY(Plugin::UpdateBuiltIn(root).isEmpty()); // current: nothing to do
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
