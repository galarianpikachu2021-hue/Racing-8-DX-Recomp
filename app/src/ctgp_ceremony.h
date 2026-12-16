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
// Nothing from the game is kept except these derived files in the CTGP mod folder.
#pragma once

#include <QByteArray>
#include <QString>
#include <functional>

namespace CtgpCeremony {

using Progress = std::function<bool(int done, int total, const QString& what)>;

/// Writes <mod_dir>/romfs/Trophy/CTGP/<icon>.szs and <mod_dir>/romfs/UI/cmn/ending/ym_AwardBG_CT_xx_00^o.bntx for the cups in
/// <mod_dir>/ctgp_tables.txt. `vanilla_dir` is the folder the game's own files were dumped into (UI/cmn/race/ym_CupIcon*, Trophy/C1_1/C1_1.szs).
/// A cup whose inputs are missing is skipped; an error is returned only when nothing could be done for a reason worth telling.
bool Build(const QString& mod_dir, const QString& vanilla_dir, QString* error, const Progress& progress = {});

/// True when the dumped files Build needs from the game are present in `vanilla_dir`.
bool HasVanillaInputs(const QString& vanilla_dir);
/// True when Build has nothing left to do for the cups of the mod (its outputs exist).
bool UpToDate(const QString& mod_dir);

// Exposed for tests.
QByteArray Yaz0Decode(const QByteArray& data);
QByteArray Yaz0Encode(const QByteArray& data, const QByteArray& header_tail = QByteArray(8, '\0'));
/// The trophy file with the emblem of `icon` (BC1/BC3 cup icon bntx bytes) painted over the DLC trophy's three emblem textures.
QByteArray MakeTrophy(const QByteArray& trophy_szs, const QByteArray& icon_bntx, QString* error);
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
