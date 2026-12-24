// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ctgp_ceremony.h"

#include <QJsonObject>
#include <QStringList>

namespace KartMod {
int BodyId(const QString& body);
struct Imported {
    QString slug, name, body;
    QStringList tires;
    bool parts = false;
    bool effects = false;
};
QList<Imported> List(const QString& root);
bool Import(const QStringList& archives, const QString& root, QString* error);
/// The same from a mod folder (romfs/Kart/...): one body. `slug` gets the new entry ("MK_03").
bool ImportFolder(const QString& dir, const QString& root, const QString& name, QString* slug, QString* error);
/// Adds companion files (Parts.bin, elink2.bin exhaust edits, wheels, arms, gliders, icons) from ZIPs to the kart entry `entry_dir`,
/// replacing files of the same name. A body is refused (that is a new kart). Nothing changes unless every file is good.
bool AddCompanions(const QString& entry_dir, const QStringList& archives, QString* error);
/// Which karts are drawn without wheels or glider (settings kart_wheels / kart_glider = "hidden"), for KARTRECOMP_KART_PARTS:
/// "MK_00=wg,9=w" (w wheels, g glider). A kart in New kart mode is named by its slug, one in Replace mode by the id of the body it
/// replaces (BodyId); karts that are off are left out.
QString HiddenParts(const QString& root, const QJsonObject& settings);
/// Where the kart's picture is kept (made by the Karts page): <entry>/icons/tc_KP_<K_Spo>^l.png.
QString PicturePath(const QString& root, const Imported& kart);
/// The texture a kart in New kart mode shows in the kart selection: tc_KP_<slug>^l.
QString SlotTexture(const QString& slug);
struct KartIcon {
    QString slug, body;
    int mode = 0; ///< 1 Replace, 2 New kart
    CtgpCeremony::Rgba picture;
};
/// Puts kart pictures into the game, as the mod folder `mod_dir` (the folder goes when `icons` is empty). The pictures go into
/// `menu_source`'s mn_L_KartParts_00 textures: Replace swaps the body's own texture (bodies with a picture per character instead have
/// loose files UI/cmn/menu/tc_KP_<K_Std>_<who>^l.bntx in `loose_dir`; each is swapped), New kart adds SlotTexture(slug). Nothing is
/// written again when the sources are unchanged.
bool WriteIcons(const QList<KartIcon>& icons, const QString& mod_dir, const QString& menu_source, const QString& loose_dir, QString* error);
/// Makes the "More karts" mod from the karts switched on (Replace or New kart); none: the mod goes.
bool SyncMods(const QString& root, const QString& mods, const QJsonObject& settings, QString* error);
}

