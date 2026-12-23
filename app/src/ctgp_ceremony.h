// SPDX-License-Identifier: GPL-3.0-or-later
// The Grand Prix ceremony of CTGP's cups.
//
// The game picks the ceremony's background from the FIRST course of the Grand Prix (UI/cmn/ending/ym_AwardBG_<folder>_00^o.bntx; a file that
// is not there falls back to a default sky) and its trophy from the cup (Trophy/<name>/<name>.szs). CTGP's tracks and cups have neither, so
// they are made here from files the user already has:
//  - the background of a cup is the picture of its first track (ym_CoursePict_CT_xx_00^u.bntx: the same BC7 data, cropped to the picture),
//  - the trophy of a cup is the Booster Course Pass trophy (Trophy/C1_1) with the emblem of the cup (ym_CupIcon<name>_130x130^h.bntx)
//    painted over its emblem; the engine serves Trophy/CTGP/<icon>.szs for the DLC trophy's path during that cup's ceremony
//    (core/arm/recomp/ctgp_dx.cpp, H_AwardTrophy).
// These are extras of the More than CTGP plugin (CTGP DX on its own shows the game's default sky and the Mushroom trophy, as on a console);
// the files go into the plugin's own mod folder.
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <functional>

namespace CtgpCeremony {

using Progress = std::function<bool(int done, int total, const QString& what)>;

/// One more cup to make a ceremony for (the More than CTGP plugin's own Grand Prix cups).
struct ExtraCup {
    QString icon;         ///< "MC01"
    QString icon_bntx;    ///< its 130x130 cup icon file
    QString first_folder; ///< folder of its first course (the background; the game has its own for its courses)
};

/// The ceremony files of the More than CTGP plugin, written into `out_dir` (a mod folder): romfs/Trophy/CTGP/<icon>.szs and
/// romfs/UI/cmn/ending/ym_AwardBG_<folder>_00^o.bntx for CTGP's cups (read from `ctgp_mod_dir`: ctgp_tables.txt, its course pictures and
/// cup icons) and for `extra`. `vanilla_dir` is the folder the game's own files were dumped into (Trophy/C1_1/C1_1.szs). Files that exist
/// are kept (delete one to have it made again). A cup whose inputs are missing is skipped.
bool Build(const QString& ctgp_mod_dir, const QString& out_dir, const QString& vanilla_dir, const QList<ExtraCup>& extra, QString* error,
           const Progress& progress = {});

/// True when the dumped files Build needs from the game are present in `vanilla_dir`.
bool HasVanillaInputs(const QString& vanilla_dir);
/// Deletes ceremony files an older launcher wrote into the CTGP DX mod itself (CTGP DX on its own has none, like on a console).
void RemoveFromCtgpMod(const QString& ctgp_mod_dir);

// Exposed for tests.
QByteArray Yaz0Decode(const QByteArray& data);
QByteArray Yaz0Encode(const QByteArray& data, const QByteArray& header_tail = QByteArray(8, '\0'));
/// The trophy file with the emblem of `icon` (BC1/BC3 cup icon bntx bytes) painted over the DLC trophy's three emblem textures.
QByteArray MakeTrophy(const QByteArray& trophy_szs, const QByteArray& icon_bntx, QString* error, const QByteArray& normal_bntx = {});
/// The ceremony background made from a course picture bntx (304x256 BC7).
QByteArray MakeAwardBg(const QByteArray& course_picture_bntx, QString* error);
/// Decodes the first texture of a bntx (BC1 / BC3 / uncompressed) to RGBA8 bytes (rows top to bottom); empty on failure.
QByteArray DecodeFirstTexture(const QByteArray& bntx, int* width, int* height, QString* error);
/// A picture as RGBA8 bytes, rows top to bottom.
struct Rgba {
    int w = 0, h = 0;
    QByteArray px;
    bool isNull() const { return w <= 0 || h <= 0; }
};
/// The first texture of a BNTX file as a picture (RGBA8, BC1/BC3/BC4/BC7, R5G6B5; BC4 is shown grey).
Rgba DecodeTexture(const QByteArray& bntx, QString* error, const QString& texture = {}); ///< the first texture, or the one named
/// Writes `image` (the texture's own size) into the first level of the BNTX's first texture, in place. Formats RGBA8, BC3, BC4 (red channel).
bool EncodeTexture(QByteArray& bntx, const Rgba& image, QString* error, const QString& texture = {});

} // namespace CtgpCeremony
