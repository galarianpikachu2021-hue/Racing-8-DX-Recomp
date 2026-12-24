// SPDX-License-Identifier: GPL-3.0-or-later
#include <QApplication>
#include <QIcon>

#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <cstdio>

#include <QImage>

#include "char_mod.h"
#include "ctgp_ceremony.h"
#include "launcher_language.h"
#include "main_window.h"
#include "wheel_guard.h"
#include "mii_render.h"
#include "settings_storage.h"
#include "setup_paths.h"
#include "storage.h"
#include "launcher_style.h"
#include "kart_mod.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    CharMod::SetPngLoader([](const QString& path, CtgpCeremony::Rgba* out) {
        const QImage img = QImage(path).convertToFormat(QImage::Format_RGBA8888);
        if (img.isNull()) return false;
        out->w = img.width();
        out->h = img.height();
        out->px.resize(qsizetype(img.width()) * img.height() * 4);
        for (int y = 0; y < img.height(); ++y) memcpy(out->px.data() + qsizetype(y) * img.width() * 4, img.constScanLine(y), size_t(img.width()) * 4);
        return true;
    });
    KartMod::SetPngWriter([](const CtgpCeremony::Rgba& pic, const QString& path) {
        return !pic.isNull() && QImage(reinterpret_cast<const uchar*>(pic.px.constData()), pic.w, pic.h, QImage::Format_RGBA8888).save(path);
    });
    app.installEventFilter(new WheelGuard(&app)); // the mouse wheel scrolls pages, never changes a setting it passes over
    QApplication::setOrganizationName(QStringLiteral("KartRecomp"));
    QApplication::setApplicationName(QStringLiteral("KartRecomp"));
    QApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/kartrecomp.png")));
    DataLayout::ApplyRecompLauncherData(); // under RecompLauncher: data, settings and caches go in its folder
#ifdef Q_OS_WIN
    // Portable: the launcher's settings go in the userdata folder beside it, not into the registry (values from an older install are copied once).
    SettingsStorage::UseFolder(DataLayout::ConfigRoot(), true);
#endif

    // Development: --mii-render <resource folder> <out.png> [key=value ...] draws a default Mii with the given values changed
    // (mii_db.h field keys; "female=1" starts from the default female Mii); --mii-astc-job <resource folder> <out> writes the
    // engine's ASTC decode job.
    if (const QStringList a = QCoreApplication::arguments(); a.size() >= 4 && (a[1] == QLatin1String("--mii-render") || a[1] == QLatin1String("--mii-astc-job"))) {
        Mii::Renderer renderer;
        QString error;
        if (!renderer.Load(a[2], &error)) return qPrintable(error), 2;
        if (a[1] == QLatin1String("--mii-astc-job")) {
            QFile f(a[3]);
            return f.open(QIODevice::WriteOnly) && f.write(renderer.AstcJob()) > 0 ? 0 : 3;
        }
        Mii::StoreData mii = Mii::StoreData::MakeDefault(QStringLiteral("Test"), a.contains(QStringLiteral("female=1")));
        int w = 320, h = 400;
        for (int i = 4; i < a.size(); ++i) {
            const QStringList kv = a[i].split(QLatin1Char('='));
            if (kv.size() != 2) continue;
            if (kv[0] == QLatin1String("db")) { // db=<MiiDatabase.dat>:<index>
                const int colon = kv[1].lastIndexOf(QLatin1Char(':'));
                if (const auto db = Mii::Database::Load(kv[1].left(colon)); db && kv[1].mid(colon + 1).toInt() < db->Count()) mii = db->At(kv[1].mid(colon + 1).toInt());
            } else if (kv[0] == QLatin1String("w")) w = kv[1].toInt();
            else if (kv[0] == QLatin1String("h")) h = kv[1].toInt();
            else if (Mii::FindField(kv[0].toUtf8().constData())) mii.Set(kv[0].toUtf8().constData(), kv[1].toInt());
        }
        return renderer.Render(mii, w, h, a.contains(QStringLiteral("body=1"))).save(a[3]) ? 0 : 4;
    }

    LauncherLanguage::Install();
    LauncherStyle::Install(app); // the checkered-flag look
    // The game was put on another drive (Storage tab) and that drive is not there: never quietly start over in an empty place.
    while (Storage::Missing()) {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("KartRecomp"),
                        QCoreApplication::translate("Messages", "The game is kept in %1, which is not there. Is the SD card or drive connected?").arg(QDir::toNativeSeparators(Storage::Chosen())));
        auto* retry = box.addButton(QCoreApplication::translate("Messages", "Try again"), QMessageBox::AcceptRole);
        auto* standard = box.addButton(QCoreApplication::translate("Messages", "Use this device's folders this time"), QMessageBox::ActionRole);
        box.addButton(QCoreApplication::translate("Messages", "Quit"), QMessageBox::RejectRole);
        box.setDefaultButton(retry);
        box.exec();
        if (box.clickedButton() == standard) Storage::IgnoreChoice();
        else if (box.clickedButton() != retry) return 1;
    }
    MainWindow window;
    // --nolauncher (or --play): start the built game straight away with the saved settings, without showing the launcher, and
    // quit when the game exits. For playing from a TV or Steam (issue #17); the in-game menu (F10, L3+R3) has the settings.
    const QStringList args = QCoreApplication::arguments();
    // -f / --fullscreen: the game starts fullscreen (with or without --nolauncher), like the engine's own -f.
    // One dash is accepted too (-nolauncher, -fullscreen): easy to type that way in Steam's launch options.
    const auto has = [&](const char* name) { return args.contains(QStringLiteral("--") + QLatin1String(name)) || args.contains(QStringLiteral("-") + QLatin1String(name)); };
    if (args.contains(QStringLiteral("-f")) || has("fullscreen")) window.forceFullscreen();
    // --course-pictures: More than CTGP's "Make missing course pictures" without the launcher window or questions, then quit
    // (exit code 0 = done or nothing to do). For scripts (Jarvis) and tests.
    if (has("course-pictures")) {
        QObject::connect(&window, &MainWindow::importFinished, &app, [](bool ok, const QString& error) {
            if (!ok && !error.isEmpty()) std::fprintf(stderr, "%s\n", qPrintable(error));
            QCoreApplication::exit(ok ? 0 : 1);
        });
        const int started = window.makeCoursePictures(false);
        return started > 0 ? app.exec() : started == 0 ? 0 : 1;
    }
    if (has("nolauncher") || has("play")) {
        if (!window.launchWithoutWindow()) return 1;
        return app.exec();
    }
    window.show();
    // Development: KARTRECOMP_LAUNCHER_SHOT=<tab title part or #index>=<png>[=<seconds>[=<w>x<h>]] opens that tab, saves a picture of the
    // window and quits.
    if (const QString shot = qEnvironmentVariable("KARTRECOMP_LAUNCHER_SHOT"); !shot.isEmpty()) {
        const QStringList part = shot.split(QLatin1Char('='));
        if (part.size() >= 2) {
            if (const QStringList size = part.value(3).split(QLatin1Char('x')); size.size() == 2) window.resize(size[0].toInt(), size[1].toInt());
            window.showTab(part[0]);
            QTimer::singleShot(part.size() > 2 ? part[2].toInt() * 1000 : 3000, &window, [&window, part] {
                window.grab().save(part[1]);
                QApplication::quit();
            });
        }
    }
    return app.exec();
}
