// SPDX-License-Identifier: GPL-3.0-or-later
// kartrecomp-setup: the Setup page's whole pipeline from a shell (acceptance runs, support).
//   kartrecomp-setup --base <base.nsp> --update <update.nsp> --keys <prod.keys> --firmware <dir|zip> [--dlc <x.nsp>]...
//   kartrecomp-setup menu-merge <baseline hashes> <game UI/cmn dir> <out mod dir> <mod dir>...   (support: the launcher's menu merge)
//   kartrecomp-setup ctgp-convert <CTGP zip> <game UI dump dir> <out mod dir> <baseline hashes>   (support: the launcher's CTGP import)
// Uses the XDG data folders (or XDG_DATA_HOME / XDG_CACHE_HOME). Exit codes: 0 built and verified, 1 failed (reason on stderr).
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <cstdio>

#include "ctgp_convert.h"
#include "menu_merge.h"
#include "setup_pipeline.h"
#include "storage.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    DataLayout::ApplyRecompLauncherData(); // under RecompLauncher: data, settings and caches go in its folder
    const QStringList a = app.arguments().mid(1);
    if (a.value(0) == QLatin1String("ctgp-convert") && a.size() == 5) {
        CtgpConvert::Options options;
        options.vanilla_cmn_dir = a[2] + QStringLiteral("/UI/cmn");
        options.baseline_path = a[4];
        QString error;
        const bool ok = CtgpConvert::Convert(a[1], a[2], a[3], options, &error, [](int done, int total, const QString&) {
            if (done % 100 == 0) std::printf("%d/%d\n", done, total);
            return true;
        });
        if (!ok) { std::fprintf(stderr, "%s\n", qPrintable(error)); return 1; }
        std::printf("converted\n");
        return 0;
    }
    if (a.value(0) == QLatin1String("menu-merge") && a.size() >= 5) {
        MenuMerge::Baseline base;
        if (!base.load(a[1])) { std::fprintf(stderr, "cannot read %s\n", qPrintable(a[1])); return 1; }
        QString error;
        QStringList report;
        const int n = MenuMerge::Merge(a.mid(4), a[2], base, a[3], &error, &report);
        for (const QString& line : report) std::printf("%s\n", qPrintable(line));
        if (n < 0) { std::fprintf(stderr, "%s\n", qPrintable(error)); return 1; }
        std::printf("%d archive(s) written\n", n);
        return 0;
    }
    SetupInputs in;
    bool launcher_mode = false; // --recomplauncher: RecompLauncher's setup step (progress lines "progress 0.4 text", the player's files stay)
    QStringList args;
    for (const QString& x : a) { // "--opt=value" and "--opt value" both
        const int eq = x.startsWith(QLatin1String("--")) ? x.indexOf(QLatin1Char('=')) : -1;
        if (eq > 0) args << x.left(eq) << x.mid(eq + 1);
        else args << x;
    }
    for (int i = 0; i < args.size(); ++i) {
        if (args[i] == "--recomplauncher") { launcher_mode = true; in.keepOriginals = true; continue; }
        if (args[i] == "--keep-originals") { in.keepOriginals = true; continue; }
        if (i + 1 >= args.size()) { std::fprintf(stderr, "unknown argument %s\n", qPrintable(args[i])); return 1; }
        const QString& v = args[i + 1];
        if (args[i] == "--base") in.base = v;
        else if (args[i] == "--update") in.update = v;
        else if (args[i] == "--keys") in.keys = v;
        else if (args[i] == "--firmware") in.firmware = v;
        else if (args[i] == "--dlc") in.dlc << v;
        else if (args[i] == "--patch") in.patches << v;
        else if (args[i] == "--exefs") in.exefs = v;
        else if (args[i] == "--romfs") in.romfs = v;
        else { std::fprintf(stderr, "unknown argument %s\n", qPrintable(args[i])); return 1; }
        ++i;
    }
    const bool nsp = !in.base.isEmpty() && !in.update.isEmpty() && !in.keys.isEmpty() && !in.firmware.isEmpty();
    const bool decrypted = !in.exefs.isEmpty() && !in.romfs.isEmpty();
    if (!nsp && !decrypted) {
        std::fprintf(stderr, "or (decrypted files, no keys or firmware): kartrecomp-setup --exefs <code folder> --romfs <data folder or romfs.bin>\n");
        std::fprintf(stderr, "usage: kartrecomp-setup --base <base.nsp> --update <update.nsp> --keys <prod.keys> --firmware <dir|zip> [--dlc <x.nsp>]... [--patch split60] [--recomplauncher]\n");
        return 1;
    }
    if (Storage::Missing()) {
        std::fprintf(stderr, "The game is kept in %s (the launcher's Storage tab), which is not there.\n", qPrintable(Storage::Chosen()));
        return 1;
    }
    const DataLayout layout = DataLayout::Default();
    const BuilderPaths paths = BuilderPaths::Detect();
    // RecompLauncher runs this step again after every release and whenever the player changes their copy: when the game was built for this
    // engine from the same files, say so and stop. The fingerprint is written after a build has finished.
    const QString fingerprint_path = layout.moduleDir() + QStringLiteral("/recomplauncher.inputs");
    QString fingerprint;
    if (launcher_mode) {
        for (const QString& f : QStringList{in.base, in.update, in.keys, in.exefs, in.romfs} + in.dlc)
            if (!f.isEmpty()) fingerprint += QFileInfo(f).fileName() + QLatin1Char(':') + QString::number(QFileInfo(f).size()) + QLatin1Char('\n');
        fingerprint += in.patches.join(QLatin1Char(',')) + QLatin1Char('\n') + paths.engineVersion;
        QFile old(fingerprint_path);
        if (IsBuilt(layout, paths.engineVersion) && old.open(QIODevice::ReadOnly) && old.readAll() == fingerprint.toUtf8()) {
            std::printf("progress 1 Already built\n");
            return 0;
        }
        QFile::remove(fingerprint_path);
    }
    const auto result = RunSetupPipeline(in, layout, paths, [launcher_mode](int permille, const QString& text) {
        if (launcher_mode) std::printf("progress %.3f %s\n", permille / 1000.0, qPrintable(text));
        else std::printf("PROGRESS %d %s\n", permille, qPrintable(text));
        std::fflush(stdout);
    }, nullptr);
    if (!result.ok) {
        std::fprintf(stderr, "%s\n", qPrintable(result.message));
        if (launcher_mode) std::printf("%s\n", qPrintable(result.message)); // the last lines the player sees
        return 1;
    }
    if (launcher_mode) {
        QFile out(fingerprint_path);
        if (out.open(QIODevice::WriteOnly)) out.write(fingerprint.toUtf8());
    }
    return 0;
}
