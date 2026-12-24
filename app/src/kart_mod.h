// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ctgp_ceremony.h"

#include <QJsonObject>
#include <functional>
#include <QStringList>

namespace KartMod {
/// The three kinds of kart parts, as the game's kart screen columns (kart_runtime/kart_carousel.h: 0 body, 1 tire, 2 glider).
enum Kind { Body = 0, Tire = 1, Glider = 2 };
int BodyId(const QString& body);
/// The game's tire / glider id of a part code ("Zst", "Flw"): its place in the game's ETireID / glider list (4.0.1), -1 unknown.
int TireId(const QString& code);
int GliderId(const QString& code);
/// The game's English name of a tire / glider code ("Blue Standard", "Flower Glider"); the code itself when unknown.
QString PartName(int kind, const QString& code);
struct Imported {
    QString slug, name, body; ///< body: "BodyK_Spo" (bodies only)
    int kind = Body;
    QString part;             ///< tires and gliders: the part code ("Zst", "Flw")
    QStringList tires;
    bool parts = false;
    bool effects = false;
    /// The part's picture key: "K_Spo", "T_Zst", "G_Flw" (the game's picture is tc_KP_<key>^l).
    QString key() const;
    /// The game's id of the part it replaces / is based on (BodyId / TireId / GliderId), -1 unknown.
    int id() const;
};
QList<Imported> List(const QString& root);
/// Imports kart, tire and glider mods from zip / rar / 7z files or folders (packs of them too). A set with one kart body is one kart
/// (its wheel, glider, Parts.bin and exhaust files with it); without a body every tire and every glider in it is an entry of its own
/// (MW_nn tires, MG_nn gliders), with its picture when the download has one. `made` gets the new entries' slugs.
bool Import(const QStringList& archives, const QString& root, QString* error, QStringList* made = nullptr);
/// Saves a picture as PNG (set by the launcher, which has Qt Gui; without one, pictures out of a mod's menu archive are skipped).
using PngWriter = std::function<bool(const CtgpCeremony::Rgba& picture, const QString& path)>;
void SetPngWriter(PngWriter writer);
/// The same from one mod folder (romfs/Kart/...). `slugs` gets the new entries.
bool ImportFolder(const QString& dir, const QString& root, const QString& name, QStringList* slugs, QString* error);
/// For KARTRECOMP_KART_SLOTS: "MK_05=8,MW_00=11,MG_00=7" = the entries in New mode with their base part's id, those whose files
/// are in the "More karts" mod in `mods`.
QString Slots(const QString& root, const QString& mods, const QJsonObject& settings);
/// Adds companion files (Parts.bin, elink2.bin exhaust edits, wheels, arms, gliders, icons) from ZIPs to the kart entry `entry_dir`,
/// replacing files of the same name. A body is refused (that is a new kart). Nothing changes unless every file is good.
bool AddCompanions(const QString& entry_dir, const QStringList& archives, QString* error);
/// Which karts are drawn without wheels or glider (settings kart_wheels / kart_glider = "hidden"), for KARTRECOMP_KART_PARTS:
/// "MK_00=wg,9=w" (w wheels, g glider). A kart in New kart mode is named by its slug, one in Replace mode by the id of the body it
/// replaces (BodyId); karts that are off are left out.
QString HiddenParts(const QString& root, const QJsonObject& settings);
/// Where the entry's picture is kept: <entry>/icons/tc_KP_<key>^l.png (made by the Karts page, or the mod's own).
QString PicturePath(const QString& root, const Imported& kart);
/// The texture a kart in New kart mode shows in the kart selection: tc_KP_<slug>^l.
QString SlotTexture(const QString& slug);
struct KartIcon {
    QString slug, key; ///< key: Imported::key()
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

