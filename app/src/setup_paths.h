// SPDX-License-Identifier: GPL-3.0-or-later
// Where the builder's parts are (engine, exporter, toolchain: inside the AppImage / install folder, or the development tree) and where
// the user's data lives (the XDG folders), plus installing the user's picked files into that layout.
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "setup_validate.h"

struct DataLayout {
    QString dataRoot;  // ~/.local/share/kartrecomp
    QString cacheRoot; // ~/.cache/kartrecomp
    static DataLayout FromRoots(const QString& data, const QString& cache);
    static QString PortableRoot(); // Windows: <folder of kartrecomp.exe>/userdata
    static QString ConfigRoot();   // the launcher's and the engine's settings folder
    static DataLayout Default();  // the folder chosen on the Storage tab (storage.h), else Standard()
    static DataLayout Standard(); // honours XDG_DATA_HOME / XDG_CACHE_HOME

    QString content() const { return dataRoot + "/content"; }
    QString base() const { return content() + "/base.nsp"; }
    QString update() const { return content() + "/update-3.0.4.nsp"; }
    QString dlcDir() const { return content() + "/dlc"; }
    QString keysFile() const { return dataRoot + "/keys/prod.keys"; }
    QString firmwareDir() const { return systemDir() + "/nand/system/Contents/registered"; }
    /// The engine's own folders (NAND, SD card, dumps, TAS scripts ...): kept apart from what the player works with.
    QString systemDir() const { return dataRoot + "/system"; }
    /// Moves the earlier layout's engine folders (nand, sdmc, dump, tas, ...) into systemDir() once; same drive, so a rename. Nothing is
    /// copied or deleted. Call before anything reads the folders.
    void migrateLegacy() const;
    // What an earlier Setup already installed (empty / none when it is not there): the Setup page shows these when its own settings are gone.
    QString installedKeys() const;
    QString installedFirmware() const;
    QStringList installedDlc() const;
    // "Decrypted files" mode: content/decrypted.txt names the user's code folder and data (used where they are, not copied). When
    // it exists the game runs from those and needs no keys or firmware.
    QString decryptedFile() const { return content() + "/decrypted.txt"; }
    QString decryptedExefs() const;
    QString decryptedRomfs() const;
    bool decrypted() const { return !decryptedExefs().isEmpty(); }
    /// The engine arguments that name the game files (after --module-dir): the NSP pair, or the code folder's main.
    QStringList contentArgs() const;
    /// The environment the engine needs for the game files (decrypted mode: where the data is, and that no keys are needed).
    void addContentEnv(QProcessEnvironment& env) const;
    QString moduleDir() const { return dataRoot + "/module"; }
    QString modsDir() const { return dataRoot + "/mods"; }
    QString pluginsDir() const { return dataRoot + "/plugins"; } // plugins built on this PC (DLSS); the engine looks here too
    QString exportDir() const { return cacheRoot + "/export"; }
    QString workDir() const { return cacheRoot + "/build-work"; }
};

struct BuilderPaths {
    QString exporter;      // kartrecomp-export
    QString engine;        // mk8d-engine
    QString engineVersion; // contents of ENGINE_VERSION next to the engine
    QString toolchain;     // folder made by packaging/make-toolchain.sh
    QString hotList;       // data/mk8d-3.0.4/hot_blocks.txt
    /// Environment overrides (KARTRECOMP_EXPORTER, _ENGINE, _TOOLCHAIN, _HOT_LIST), else the install layout next to the launcher.
    static BuilderPaths Detect();
    bool complete(QString* missing) const; // every part exists; `missing` names the first that does not
};

/// Links (large NSPs: no second 13 GB copy) or copies the user's files into the data layout. "" or the reason it failed.
QString InstallInputs(const SetupInputs& in, const DataLayout& layout);

/// The game is built when the module folder holds the modules and a module.json stamped for this engine version.
bool IsBuilt(const DataLayout& layout, const QString& engineVersion);
/// The engine version a game that is there was built for ("" when there is none).
QString BuiltForVersion(const DataLayout& layout);
/// False when the game in the folder was built for a newer CPU level than this PC has (a game folder copied from a PC with AVX2 to
/// one without): it would stop on its first AVX2 instruction, so Play stays off and Setup builds it again for this CPU.
bool BuiltForThisCpu(const DataLayout& layout);
