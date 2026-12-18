// SPDX-License-Identifier: GPL-3.0-or-later
// Character mods for the "More than CTGP" plugin: a zip that changes one (or a pair of) game drivers (Driver/<Name>.szs, maybe
// DriverTex, Kart BodyTex/Emblem/WingTex, Audio Driver_<Name>.bars, UI). Imported once into <plugin data>/characters/MC_<nn>/romfs;
// at launch each enabled one becomes a mod folder "More character - MC_<nn>" that either REPLACES the character it was made for (files
// as they are) or, as a NEW SLOT, keeps its files apart (romfs/CharSlot/MC_<nn>/...) for the engine's extra character slots: a new
// slot uses the stats, voice and animations of the character the mod was made for (its base). See docs/MORE_THAN_CTGP.md.
#pragma once

#include <QJsonObject>
#include <QList>
#include <QHash>
#include <QString>
#include <QStringList>
#include <functional>

namespace CtgpCeremony { struct Rgba; }

namespace CharMod {

struct Imported {
    QString slug;           ///< "MC_00"
    QString name;           ///< display name (the zip's name)
    QStringList characters; ///< the game drivers it changes, internal names ("Yoshi"); the first is the base of a new slot
    QHash<QString, QString> names; ///< names the player typed per driver (settings char_mods.<slug>.names), filled by Slots()
};

/// The game's driver names (4.0.1 roster, as in Driver/<name>.szs).
const QStringList& Roster();
/// The name players know ("TanukiMario" -> "Tanooki Mario"); the internal name when unknown.
QString DisplayName(const QString& driver);
/// The driver a romfs-relative file belongs to ("Driver/YoshiSuit.szs" -> "Yoshi", "Audio/Driver/Driver_DK.bars" -> "DK"), or empty.
QString DriverOf(const QString& rel);
/// The romfs-relative form of a zip entry ("Driver/Yoshi.szs"), or empty for anything that is not game data.
QString RomfsPath(const QString& entry_name);

/// Unpacks the zip into <chars_dir>/<slug>/romfs and writes info.json. The zip must change at least one driver (Driver/<name>.szs).
bool Import(const QString& zip_path, const QString& chars_dir, Imported* out, QString* error, const std::function<bool(int, int)>& progress = {});
/// Like Import, for a zip, a folder, or a rar / 7z (unpacked with the system's archive tool): every data root in it that changes a
/// driver becomes its own character (variants in one download, or a pack of many), with the loose icon pictures beside it (icons/).
bool ImportAll(const QString& path, const QString& chars_dir, QList<Imported>* out, QString* error, const std::function<bool(int, int)>& progress = {});
QList<Imported> List(const QString& chars_dir);
bool Remove(const QString& chars_dir, const QString& slug);

/// Makes the mod folders in `mods_dir` ("More character - MC_<nn>", symlinks to the imported files). `settings` = the plugin's saved
/// settings: {"char_mods": {slug: {"on": bool (default true), "mode": "replace"|"slot" (default replace), "cpu": bool (default true:
/// computer players may pick the new slot)}}}. A new slot's folder also gets romfs/CharSlot/<slug>/slot.txt ("base <driver>", "cpu 0|1"),
/// which the engine reads through the game's file layer. Folders of characters that are off or removed are deleted. Returns false and fills `error` when a folder cannot be written.
bool SyncMods(const QString& chars_dir, const QString& mods_dir, const QJsonObject& settings, QString* error);

/// The Common.msbt label of a driver's name (1004 "Yoshi"; both Link outfits share 1034), or 0 when unknown.
int NameLabel(const QString& driver);

/// The new slots of `settings` (enabled, mode "slot"), in slug order, with the names typed for their drivers.
QList<Imported> Slots(const QString& chars_dir, const QJsonObject& settings);

/// Labels of the game's Common.msbt (driver and style names, e.g. 1004 "Yoshi") whose text the slot's mod changes (its English file,
/// else any language it has), in order.
QStringList NameLabels(const QString& chars_dir, const Imported& slot, const QString& vanilla_ui_dir);

/// The name the mod itself gives each of its drivers (its Common.msbt text for NameLabel(driver), English when it has it, tags
/// removed); drivers the mod gives no text are left out.
QHash<QString, QString> ModNames(const QString& chars_dir, const Imported& slot);

/// The slots' own names: for every language of the game (`vanilla_ui_dir`/UI/<lang>/message.sarc) a copy of the game's file whose
/// Common.msbt has one more label "<slug>_<label>" per label of NameLabels(), with the mod's text in that language (its English, else
/// any language it has, when it lacks one). Written to <out_dir>/romfs/UI/<lang>/message.sarc; out_dir is removed when no slot has
/// names. The engine shows these texts in place of the base's while the slot is on screen or chosen. A name typed for a driver
/// (Imported::names) replaces the mod's text of its label; when two drivers of a slot share a label (Link's outfits), the later
/// one's name goes to "<slug>_<label>_<driver>", which the engine shows while that outfit is on screen.
bool WriteNamesMod(const QString& chars_dir, const QList<Imported>& slot_list, const QString& vanilla_ui_dir, const QString& out_dir,
                   QString* error);


/// Name of a slot's character-screen icon for style `style` ("tc_Chara_MC_00" + "03" + "^l"); the engine shows it on the slot's button.
QString SlotIconName(const QString& slug, int style);

/// A slot's name for the base's texture `name` ("tc_MapChara_Yoshi03^l" -> "tc_MapChara_MC_0003^l"), or "" when it is not one of the base's
/// character icons (tc_<kind>Chara_<base>[style]^x).
QString SlotTextureName(const QString& name, const QString& base, const QString& slug);
/// The name a driver's icon textures use: two differ from the model files ("Jugem" -> "Jugemu", "MetalPeach" -> "PGoldPeach").
QString IconDriverName(const QString& driver);

/// Reads a PNG into RGBA8 for loose slot icons (set by the launcher, which has Qt Gui; without one loose icons are skipped).
using PngLoader = std::function<bool(const QString& path, CtgpCeremony::Rgba* out)>;
void SetPngLoader(PngLoader loader);

/// Adds the slots' own icons to the icon archive `member` (mn_L_CharaIcon_00.szs in menu.sarc: character screen; cm_L_CharaIcon_00.szs in
/// common.sarc: race, results) of `archive_in`, written to `archive_out`: for every icon of the base that the slot's mod changes (in its
/// own copy of that archive, or a loose picture from its icons/ folder), a copy named SlotTextureName() with the mod's picture. Icons the
/// mod does not change get no copy: the engine then keeps the base's. Returns the number of icons added (0 = nothing written), or -1
/// with `error`. `made` gets the names added per slot (the launcher lists them for the engine in CharSlot/<slot>/icons_<menu|common>.txt).
int MakeSlotIcons(const QString& archive_in, const QString& archive_out, const QString& member, const QString& chars_dir,
                  const QList<Imported>& slot_list, QString* error, QHash<QString, QStringList>* made = nullptr);

/// The slots' icon mod (`mod_dir`, "!More Char icons"): romfs/UI/cmn/{menu,common}.sarc from MakeSlotIcons plus the name lists for the
/// engine. Planned first (cheap: each archive is made again only when its source or a slot changed, recorded in <file>.stamp beside
/// romfs), written after (seconds for a big pack: run it off the UI thread).
struct SlotIconFile {
    QString file;      ///< "menu.sarc" / "common.sarc"
    QString member;    ///< the icon archive inside it
    QString source;    ///< the archive the icons are added to
    QString stamp;     ///< what the result was made from
    bool fresh = false; ///< made from the same, nothing to do
    bool drop = false;  ///< no slots or no source: removed
};
struct SlotIconPlan {
    QString chars_dir, mod_dir;
    QList<Imported> slot_list;
    QList<SlotIconFile> files;
    bool UpToDate() const;
};
/// `menu_source` / `common_source`: the archives the game would load without this mod.
SlotIconPlan PlanSlotIcons(const QString& chars_dir, const QString& mod_dir, const QList<Imported>& slot_list, const QString& menu_source,
                           const QString& common_source);
/// Carries the plan out; removes the mod when no archive got an icon. False with `error` when an archive could not be made.
bool WriteSlotIcons(const SlotIconPlan& plan, QString* error);

} // namespace CharMod
