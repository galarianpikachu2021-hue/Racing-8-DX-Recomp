// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <functional>

// Turns a CTGP Deluxe pack (the user's own zip) into an ADDITIVE data mod for the static, no-JIT build.
//
// The pack's code is a 32-bit Skyline plugin made for game version 3.0.3 and cannot run in this build. Its tracks are data, though, and are
// copied unchanged into their own folders (Course/CT_xx, pBGM_CT_xx, ym_CoursePict_CT_xx): not one of the game's own courses is replaced.
// The engine's CTGP code (core/arm/recomp/ctgp_dx.cpp, docs/dev/CTGP_PORT.md) adds them as new course ids with CTGP's cups, from the
// tables read out of the pack's plugin; CTGP's texts (CTGPText.msbt) and its cup screen / race HUD layouts are merged into the game's own
// archives.
namespace CtgpConvert {

// Minimal SARC (little endian) and MSBT (UTF-16 LE) containers.
struct Sarc {
    QList<QString> order;
    QMap<QString, QByteArray> files;
    bool read(const QByteArray& data);
    QByteArray write() const;
};

struct Msbt {
    QByteArray bom_and_header;           ///< bytes 8..0x0F of the header
    QList<QPair<QByteArray, QByteArray>> sections; ///< tag, body
    QHash<QString, quint32> labels;
    QList<QByteArray> strings;
    QList<QList<QPair<QString, quint32>>> groups; ///< LBL1 hash groups, in file order
    bool lbl_dirty = false;
    bool read(const QByteArray& data);
    QByteArray write() const;
    /// Adds a new label (it must not exist) with plain text.
    void add_label(const QString& name, const QString& text);
    /// Same with the string's raw UTF-16 bytes (control tags and the terminator included).
    void add_label_raw(const QString& name, const QByteArray& raw);
};

struct Options {
    QString vanilla_cmn_dir; ///< the game's own UI/cmn archives (menu.sarc, common.sarc, race.sarc; no mods); empty = no UI layouts
    QString baseline_path;   ///< data/mk8d-3.0.4/ui_cmn_hashes.txt: which archive members CTGP changed (vs the 3.0.4 game)
};

using Progress = std::function<bool(int done, int total, const QString& what)>;

// `vanilla_ui_dir` holds UI/<lang>/message.sarc dumped from the user's game (no mods). Writes <out_dir>/romfs/... Returns false with `error`.
/// The mod folder's ctgp_tables.txt has everything the engine uses (the music sets that the in-race music switch and the now-playing
/// banner need were added after the first imports: an old file has no "music" lines).
bool TablesCurrent(const QString& out_dir);
/// Rewrites only ctgp_tables.txt of an imported mod from the user's CTGP DX zip (the old one is kept as ctgp_tables.txt.bak); the 4 GB
/// of tracks are not touched.
bool RefreshTables(const QString& zip_path, const QString& out_dir, QString* error);
bool Convert(const QString& zip_path, const QString& vanilla_ui_dir, const QString& out_dir, const Options& options, QString* error,
             const Progress& progress);

} // namespace CtgpConvert
