# More than CTGP (plugin)

The first plugin built on the plugin system (`docs/PLUGINS.md`). It lives in `plugins/more-than-ctgp/`; `bash plugins/more-than-ctgp/build-zip.sh`
makes `more-than-ctgp.zip`, which goes in with **Plugins → Add plugin…**.

## What it is for

CTGP DX adds 16 cups of custom tracks, but track mods you add yourself have nowhere to go in its menus. This plugin:

* adds your track mods as **extra tracks** (default; the original course stays) or, if you choose, as the replacement of the course they were made
  for. It never lets you move or edit the game's or CTGP's own tracks,
* puts the extra tracks into up to 8 **Custom Grand Prix** cups of 4 tracks each, shown as additional cups on CTGP's cup lines with their own name
  (default "Custom Cup n"), colour (default blue, so they differ from CTGP's purple and the game's gold) and emblem (default a "+"),
* later: a **sliding** cup menu, the trophy colour and emblem at the end of a Grand Prix, the stars and trophies on the cc picker.

## The launcher tab "More"

Declared in `tabs/more.json`. The **Custom tracks** box is a launcher-made widget: one row per track mod added here (only here; they are
not in the Mods list) with its on/off box and readable name, the course it was made for (name from the game's and CTGP's texts,
`MoreCups::CourseNames`), and on the right its *Use as*, *Grand Prix* and *Place* dropdowns. "Auto" shows where the track went
("Auto (GP 1)", "Auto (track 2)"). **Add track…** takes one or more zips. Below it, the Grand Prix table:

| setting | key | meaning |
|---|---|---|
| track mods | `track_mods` → `MT_<nn>` → `on`, `mode`, `cup`, `slot` | your track mod zips: extra track or replacement, and which GP / which of its 4 places |
| cup table | `cups` → `gp01`..`gp08` → `name`, `colour`, `emblem` | each Custom GP's name (empty = "Custom Cup n"), colour (default `#2a6cff`) and emblem picture |

All of it is stored in `<config folder>/plugins/more-than-ctgp.json`.

The tab has two pages: **Tracks** (the above) and **Characters**:

| setting | key | meaning |
|---|---|---|
| character mods | `char_mods` → `MC_<nn>` → `on`, `mode`, `cpu` | your character mod zips: replace the character or a new slot; whether computer racers may pick the slot |

## Character mods (replace or new slot)

**Add character…** imports zips into `<config folder>/plugins/more-than-ctgp/characters/MC_<nn>/romfs` (Driver, DriverTex, Kart, Audio, UI, Effect,
Common files; `info.json` = name + the drivers it changes, `CharMod::DriverOf`: `Driver/<name>.szs`, `<name>Suit` counts as `<name>`, Mii outfits
do not count). The first driver is the mod's **base**: a new slot uses its stats, voice and animations (user's decision 2026-12-16: nothing to set
up in the launcher). At each launch `CharMod::SyncMods` makes `mods/<title id>/More character - MC_<nn>/`:

- **Replace:** the files as they are (the character becomes the mod).
- **New slot:** every file under `romfs/CharSlot/MC_<nn>/<path>` (the base character is untouched) plus `romfs/CharSlot/MC_<nn>/slot.txt`
  (`base <driver>`, `cpu 0|1`), read by the engine through the game's file layer.

In game: the character screen scrolls sideways past its last column to pages of extra slots (empty cells show the locked "?"), its look
unchanged. A slot races with its own files (model, textures, sounds) in place of its base's.

Names and icons work for any standard character mod, read from its own files (nothing per character):

- **Names** (`CharMod::NameLabels` / `WriteNamesMod`, mod `More char names`): every label of the game's Common.msbt whose text the mod
  changes (e.g. 1004 "Yoshi" and the colour names 1037-1044) is added as a new label `MC_<nn>_<label>` in every language (the mod's
  own language file, else its English one). While the slot is under the cursor or chosen, the engine points the base's labels at these
  texts in the loaded message archive (`CtgpDx::NoteMessageArchive`); otherwise the base keeps its own.
- **Icons** (`CharMod::MakeSlotIcons`, mod `!More Char icons`): every icon the mod changes for any of its drivers, in menu.sarc
  (`mn_L_CharaIcon_00`: grid and colour styles) and common.sarc (`cm_L_CharaIcon_00`: race map, results), is copied as
  `tc_<kind>Chara_MC_<nn>[style]^l` with the mod's picture; the names made are listed in `romfs/CharSlot/MC_<nn>/icons_<menu|common>.txt`.
  A secondary driver retains its name after the slot ID, for example `tc_Chara_MC_00_LinkBotw^l`. The primary driver keeps
  the original slot name for the grid. The engine restores each driver's own texture key including any numbered style.
  The engine adds them to the game's texture lists when the character screen opens and lets the base's icons show the slot's pictures
  while it is on screen (styles) or chosen (race). A mod without its own icon shows the base character's icon.

**Packs and variants (2026-12-17, `CharMod::ImportAll`).** *Add character…* also takes rar and 7z (unpacked with the system's `7z`,
`bsdtar`, `unrar` or `tar`; Windows 10+ has `tar.exe`) and folders. Every data root in the download (`.../romfs/`, or a folder holding
`Driver/` etc. directly) that changes a driver becomes its own character: a zip of three Victini variants gives three, the Driver Expansion
Pass rar gives 115. A download with several comes in as **new slots**, each named after its folder (typed name `names.<driver>`) unless the
mod's own message files name it. Loose icon pictures (`tc_Chara_<x>^l.png`, `tc_MapChara_`, `tc_edChara_`; beside the data folder or inside
it) are kept in `MC_<nn>/icons/` and stand in for the base's grid / map / results icon (scaled to the game's size; the PNG decoder is set by
the launcher, `CharMod::SetPngLoader`). Slugs go past 99 (`MC_100`..), sorted by number; the engine reads `MC_00`..`MC_999`.

**Preview of a slot on its base's id.** The game loads a preview model only when the character id changes (main+0x3df12c asks the racer's
model holder vt+0x18 "has it" / vt+0x10 "is loading"); moving from Mario to a Mario costume slot (or between two Mario costumes) kept the old
model. `KickPreview` marks the player's buffers empty when the slot under the cursor differs from the files loaded, so the game asks again.

Limits: the race icons follow one chosen slot (single player); the "!" new-character badges still show on slot pages; the CPU switch
is saved but not yet enforced in races.

## Kart mods (replace or new kart)

The **Karts** page has three boxes: **Karts** (bodies), **Tires** and **Gliders**. **Import kart, tire or glider mods…** takes zip /
rar / 7z files, packs of them too (a rar of rars): a set with one kart body is one kart (its wheel, glider, Parts.bin and exhaust files
with it); without a body every tire and every glider of every mod folder in it is an entry of its own (a tire pack with 10 tires = 10
rows, named "<pack> – <tire>"). Library `<config folder>/plugins/more-than-ctgp/karts/`: `MK_<nn>` karts, `MW_<nn>` tires, `MG_<nn>`
gliders (`info.json` has `body`, `tire` or `glider` = the part code, e.g. `Zst`, `Flw`: the game's ETireID / glider lists, 4.0.1 rodata
0x387080 / 0x38681c, id = place - 1). A tire's / glider's picture is the PNG it came with (any name containing `tc_KP_T_<code>` /
`tc_KP_G_<code>`, e.g. `greentc_KP_G_Flw^l.png`), or the part's texture out of a `UI/cmn/menu.sarc` the pack ships; without one the
kart screen shows the base part's. Tire / glider rows: Mode = Off / Replace / New tires (New glider). Only one entry can replace a part:
choosing Replace turns off the others that replace the same part (and the mod build keeps the first, it never fails on a clash; a
tire / glider entry beats the same file a kart brings along).

Per kart:

| column | setting | meaning |
|---|---|---|
| Mode | `kart_mods` → `MK_<nn>` = 0 off, 1 Replace, 2 New kart | Replace swaps the body it was made for; New kart adds a row to the kart screen's body wheel (same stats as that body) |
| Wheels | `kart_wheels` → `MK_<nn>` = `hidden` | "Invisible wheels": whatever tires are picked, this kart is drawn without wheels (it drives the same). For mods whose body has its own wheels and ships an empty tire |
| Glider | `kart_glider` → `MK_<nn>` = `hidden` | "Invisible glider": no glider is drawn when it opens (gliding works the same) |
| Picture | Make picture… | draws the kart the way the game's own kart pictures look (the game's icons show the body and arms without wheels: same camera per body type, glossy paint, outline and rim; the result is fitted into the space the original kart takes in its icon, so moved or resized bodies still line up), after a confirmation; Replace swaps the body's picture, New kart gets `tc_KP_<slug>^l` |
| Extra files | Add Parts.bin / exhaust ZIPs… | adds a mod's Parts.bin / elink2.bin (where driver, wheels and exhaust sit) from zips to the kart; these two files are game-wide (`Common/Mush/Parts.bin`), so when two enabled karts carry one, only one of them is used |

**Make pictures for the selected karts…** does several at once. Pictures go into the mod folder `!More Body icons` (menu.sarc
`mn_L_KartParts_00`, after `!More Char icons`).

Engine side (only with the plugin on):
- `KARTRECOMP_KART_SLOTS=MK_02=34,MW_08=11,MG_09=7` = the New rows (karts, tires, gliders) and their base part's id (`KartMod::Slots`);
  the kart screen's three columns are native (`kart_runtime/kart_carousel.h`), each row's picture too (`kart_runtime/kart_row_picture.h`,
  main+0x473f50). Plugin side `KartSlotWheels` / `KartRowIcons` in ctgp_dx.cpp: rows added after the game's fill of each column (before
  its locked "?" row), picks per player per column; a racer's three picks are packed into one number (body 6 bits, tire 5, glider 5:
  at most 63 / 31 / 31 added) that its load tag carries; `Kart/Tire*` files come from the racer's added tires, `Kart/Wing*` from its
  added glider, other `Kart/` files from its added kart (`CharSlotPath`). Verified 2026-12-24 (runs ti-kpt2: Blue Standard tires +
  Balloon Yoshi glider picked, kart screen preview and race glide show them, every computer racer loads the game's own; ti-kpt3:
  added kart still served).
- `KARTRECOMP_KART_PARTS=MK_02=wg,9=w` (w wheels, g glider; a New kart by slug, a replaced body by its body id). The kart model
  build main+0x16def4 is native (`kart_runtime/kart_parts_visible.h`): it notes each racer's kart model and asks the plugin
  (`KartPartFlags` in ctgp_dx.cpp: a racer on an added kart follows that kart, everyone else their body). A racer's tires are ONE
  model instance `[[kart+0x68]+0x50]`, the glider `[[kart+0x50]+0x30]`; the model files are shared between racers, so hiding is per
  instance: the native draw gate main+0x6a1240 returns 0 ("nothing to draw", all passes incl. shadows) for draw objects whose +8 is
  a hidden instance. Physics untouched. Verified 2026-12-23: flagged bike drives and glides with no wheel/glider drawn (runs
  ti-kph7/kph8), New-kart flags only on the player who picked it (kph2 log), vanilla unchanged (kph10), lockstep check 0
  differences (kph9).

## Track mods (extra track or replace)

Ordinary track mods change one of the game's courses (for example `romfs/Course/Cnsw_34/course_model.szs`, Rock Rock Mountain). **Add track
mod (zip)…** on the More tab imports one (`app/src/track_mod.*`): the files are unpacked once to `<config folder>/plugins/more-than-ctgp/tracks/MT_<nn>/`
(zips with or without a `romfs` folder; code patches and readmes are left out). The changed course must be one of the game's (or CTGP's).

For new imports the launcher uses the mod folder surrounding the course inside the zip. It ignores standard installation
directories and falls back to the archive name when there is no descriptive folder. Custom GP buttons drop version
suffixes and use native MSBT text scaling for long titles. The launcher cuts off a title at 24 visible characters
or when it would exceed the card width at 72% scale. Platform markers such as 3DS, GCN and MKW go in the console subtag.
The launcher assigns labels 700500–700531 by cup and slot, plus 100 for the course title. Untagged mods omit the subtag.
The picture loader extends its index range through the last custom GP course and sizes the pointer table in pairs.

For each extra GP track the launcher first uses the mod's own course picture in `romfs/UI/cmn/menu`. It checks the course
folder ID, the picture ID in CTGP's tables (including DLC aliases), then a single unambiguous course picture. It copies that
texture unchanged. A loose `preview.png`, `preview.jpg`, `preview.jpeg` or `preview.webp` in a newly imported zip also takes
precedence over the grid capture. The launcher checks supplied pictures on every launch.

If the mod supplies no picture, the button shows a checkered flag until the first solo race reaches the starting grid.
The native renderer saves one frame as `grid.ppm` beside that track's `info.json`. On the next game launch the launcher
converts the frame into a 304×256 BNTX course picture. Delete the cached `grid.ppm` to capture another frame.

At each launch the launcher makes one mod folder per enabled track mod, `mods/<title id>/More track - MT_<nn>/` (symlinks; copies on Windows):

* **Extra track** (default): the original course stays. The files go to `Course/MT_<nn>/` (names kept; the mod's own `MapObj/` objects too, and
  its `pBGM_*_N/_F/_LAP2` music as `pBGM_MT_<nn>_*`). The extra-tables file gets `course+ <original folder> <picture> base=... files=MT_<nn>`:
  the track gets its own course id (after CTGP's 188) and behaves as the original course. While that id is raced, the engine's file layer serves
  `Course/MT_<nn>/x` for `Course/<original>/x`, `Course/MT_<nn>/MapObj/...` for `MapObj/...` and its music (`CtgpDx::PluginTrackPath`, used by
  `native_fs.cpp`); files the mod does not have come from the original course. The game needs the original folder name: the same files under a
  renamed folder load but race with no road, no minimap and a lap count of 0 (tested 2026-12-16).
* **Replace the original**: the files go in as they are and overwrite the game's course, like any data mod.

Extra tracks fill the Custom GPs (`app/src/more_cups.*`, `MoreCups::Place`): first the tracks with a GP and place chosen on the tab, then those
with only a GP (its first free place), then the rest in order. A Custom GP with exactly four tracks becomes a cup (`cup+ label=700100+n-1
icon=MCnn courses=...`); a GP with fewer tracks is left out. The launcher writes the file to `<config folder>/plugins/more-than-ctgp.extra-tables.txt`
and passes it as `KARTRECOMP_CTGP_EXTRA_TABLES` (engine `LoadExtraTables` in `ctgp_dx.cpp`; new cups get the ids 40, 41, … in that order).
Needs CTGP DX imported (its course table).

### Battle arenas (extra arena or replace)

A track mod whose course is one of the eight battle arenas (`Bu_BattleStadium`, `Bu_Sweets`, `Bu_Dojo`, `Bu_Moon`, `B3ds_WuhuTown`,
`Bgc_LuigiMansion`, `Bsfc_Battle1`, `Bu_DekaLine`; `TrackMod::IsArena`) is never put into a Custom GP. On the tab it reads **Extra arena** /
**Replace the original**:

* **Extra arena** (default): files as for an extra track, and the line `course+ <arena folder> <base picture> base=... name=<700300+k>
  platform=-1 files=MT_<nn> arena=1` (k = 0.. in import order; the later `name=`/`platform=` win). The arena gets its own name (labels
  700300+k and the title form 700400+k in the names mod `More GP names`, from the zip's name without a download site's id) and shows
  the picture of the arena it was made for (the arena screen loads only its eight arenas' pictures).
  In the game the arena screen gets more pages: **L / R** turn the page; page 2 on shows the extra arenas (8 per page; the places after the
  last arena are empty: hidden and skipped by the cursor). An L / R hint sits above the arena board's top corners: the launcher copies
  CTGP DX's cup screen hint (`N_ChangeIcon_01`; the game's own `N_ChangeIcon_00` without CTGP) into the arena layout
  `mn_BattleCourseSlct_00` as `N_ArenaPage_00` (0.8 size, hidden; `Flyt::CopyPanes` in `app/src/layout_edit.cpp` copies panes with their
  materials, `Bntx::AddFrom` the tab picture `ChargerUnderBtn_00^t`; the glyphs come from the common archive), part of `!More GP icons`'
  menu.sarc. The engine shows it while there are extra arena pages.
* **Replace the original**: the arena's files overwrite the game's arena.

Engine (4.0.1): the arena screen's button fill main+0x49890c and its per-frame tick main+0x498e88 (empty in the game) are native
(`kart_runtime/arena_fill.h`, hook points `arena-fill` and `arena-tick`); the plugin side is `ArenaButtons` in ctgp_dx.cpp (block comment
there). The battle only knows the game's arenas, so an extra arena goes through the game as its base arena, marked by the platform field
(-2 - k): a page turn (R / L read in the tick; the focused place is the page's cursor controller's index, page +0x1b0 -> +0x30, not the
selection, which the game sets only at open and A) writes the page's arenas into the battle record (record 24) of the game's cup table, which the screen's focus/decide
handler (main+0x498e90) copies into the selection ([mgr+0x30]+0x2088) and from there into the battle's course list (+0x143c). The
buttons get copies with the arena's own course index (title and name come from the index). While the base arena is raced with the
mark, the file layer serves the extra arena's files. Page 1 and every new arena screen put the game's entries back.
Empty places: the fill hides the button's part pane ([[button+0x40]+0x18], main+0x8ade74) and clears bit 31 of the holder's flags
(button+0x30+0x58; the cursor controller main+0x8af87c skips holders without it). A focus left on a now empty place moves through the
controller's own focus function main+0x8af3f4(controller, 0, place, 0, 1, 0) after the fill (as the page does at 0x49779c).
The arena names: `!Merged text` used to drop labels of message tables only mods have (CTGP's CTGPText.msbt, which `More GP names` extends):
the text merge now merges such tables label by label (signature `merge:2`, so old merges are made again). 3.0.4 has no extra
arenas (only replace).

Checked 2026-12-18 with the GBA Battle Course 1 zip (TAS `local/exp/chars/btltas.py`, ARENA_AT=1300): page 2 shows "GBA Battle Course 1",
picking it races the mod's arena (own layout and minimap; page 1's Battle Course 1 stays the original), R twice returns to the game's page,
replace mode races the mod in place of Battle Course 1. Later the same day (runs ti-em7, ti-lr2, ti-lr3, engine stamp b679e31b74): page 2 has one arena and 7
empty places; with the cursor on place 6 of page 1, R moves the focus to the GBA arena, R/D do not leave it, A races it; the L / R hint
shows; NO_MODS battle unchanged. A TAS that taps A while the arena screen opens picks Battle Stadium (slot 0): earlier
"replace works" notes from runs ti-bt4/bt5 were that and are void.

## Names and icons of the Custom GPs

Made by the launcher at each Play (`MainWindow::syncMorePlugin`), only when something changed:

* **Names**: mod `More GP names` = CTGP's `UI/<lang>/message.sarc` with the labels 700100-700107 added to `CTGPText.msbt`
  (`MoreCups::WriteNamesMod`; the text merge carries added labels).
* **Icons**: mod `!More GP icons` (sorts before "CTGP DX Cups", so its files win; the menu merge and the ultrawide UI take it like any mod):
  * race and results screens: `romfs/UI/cmn/race/ym_CupIconMCnn_{130x130^h, Line128x128^s, Line^s, Nml^l}.bntx`, made from CTGP's Coin icon
    (`app/src/cup_icon.*`): the emblem area (the pixels that differ between CTGP's Coin and Boo icons) is cleared, the purple frame recoloured,
    and the emblem drawn in (outline for the line icons, raised shape for the normal map).
  * cup screen: the layout `mn_L_CupSlctBtn_00` in `menu.sarc` draws cup n with frame n of a texture-pattern animation over the 40 icons in its
    own texture archive. `CupIcon::MakeMenu` copies the menu archive the game would load otherwise (normally CTGP's), adds one 200x200 icon per
    playable Custom GP (`Bntx::AddCopies`: string table, name dictionary, records, data and relocation table written again; BC3 instead of the
    original BC7, same size) and one frame each (`Flan::AddPatternFrames`, frames 40…).

## The plugin's extras on top of CTGP DX

CTGP DX on its own behaves like CTGP DX in an emulator: its cups, tracks, music switch (L / R), speedometer, timer and per-track speed, nothing
more. Everything this project added beyond that belongs to More than CTGP and is on only while the plugin is enabled (the launcher sets
`KARTRECOMP_MORE_CTGP=1` for the engine; the old test switch `KARTRECOMP_CTGP_TROPHIES=1` does the same):

* **Ceremony trophy with the cup's emblem**, for CTGP's cups and every Custom GP: the Booster Course Pass trophy (`Trophy/C1_1`, needs the DLC)
  with the emblem painted into its gold, silver and bronze textures (`DL_C1_1_Metal_Alb.1-3` colour and `DL_C1_1_Metal_Spm.1-3`, which also
  carry the emblem: painting only the first set left the DLC's golden mushroom on the trophy). Files `romfs/Trophy/CTGP/<icon>.szs` in the mod
  `!More GP icons` (`CtgpCeremony::Build`, at each Play; a cup's trophy is made again when its icon changes). The engine (`H_AwardTrophy`) takes
  the cup of the Grand Prix just played (set at its first race), so a Custom GP whose first track is a replaced game course works too.
* **Ceremony background** for CTGP's cups: the picture of the cup's first track (`ym_AwardBG_CT_xx_00^o.bntx`), same mod.
* **Music switch on a single stick press** (L3 or R3) besides CTGP's own L / R.
* Custom tracks take the music records (switch, now-playing banner) of the course they were made for.
* **The ceremony replays a race of the custom cup.** The game saves each race's replay as `rp<list><slot><course, 2 hex digits>...dat` and,
  when it lists its replays, deletes every file whose name holds a course of 0x7b or more. So custom races' replays were deleted right after
  being saved, the ceremony found no replay and showed a default scene (`Gu_Menu`, or a game course). The function that builds the name
  (4.0.1 main 0x89fef0) is native in the engine (`native_game_fns.cpp`, `InstallReplayName`, always on, the game's name byte for byte); with
  the plugin on, a custom course is written in the name as its base course. The replay data keeps the real course, so the ceremony loads
  the custom track. The list check itself sits in the middle of two very large functions (0x8a91e4, 0x8db7e8), where the static build
  cannot be hooked without a new game build. Debug: `KARTRECOMP_REPLAY_LOG=1` (each name), `KARTRECOMP_SAVEFS_LOG=1` (save file
  create/delete/open on stderr), `KARTRECOMP_PROBE` (register log, also the replay ring and replay loads).

An older launcher wrote the ceremony files into `CTGP DX Cups` itself; `CtgpCeremony::RemoveFromCtgpMod` deletes them at the next Play.

## Status

* Done: the plugin zip, its manifest, the tab (checked by the launcher's own validator in `tests/test_plugin.cpp`).
* Done (2026-12-16): track mods as extra tracks or replacements; Custom GP 1-8 with own names and blue icons on the cup screen (verified in the
  game: "Custom Cup 1" with its 4 tracks on CTGP's cup line).
* Known: with an odd number of new cups the cup screen repeats the last one to fill its column. An extra track shows the original course's name.
* Done (2026-12-16): ceremony trophy with the Custom GP's emblem (verified: log `ceremony trophy with the emblem of MC01`, run ti-gp41).
* Not done yet: the sliding menu (new cups are reached by paging the CTGP cup lines with L/R), the cc picker stars and trophies, results of Custom GPs in a separate save file (never the game's save).

### Which files a character slot serves (2026-12-17)

- The slot on screen and each player's chosen slot serve every file of their mod, exactly like the mod in replace mode.
- A slot that a computer racer races as serves only its own character's files: `Driver/<base>.szs` (+ `Suit`),
  `DriverTex/<base>_*`, `Audio/.../*_<base>.bars`, and kart parts carrying the character's code (`BodyB_Std_Ysi00_Alb.szs` = Yoshi;
  table `KartCode` in ctgp_dx.cpp, from the game's own file names). Shared files a mod also changes (colour-variant kart textures such as
  `BodyB_Mgp_C_Alb.szs`, other characters' emblems) would otherwise show on every racer, including the player's own pick.
- Nothing of a slot is served before the character grid (an earlier preload made the "?" cells pick up a slot's model).
- The empty "?" cells of a slot page cannot be chosen: `button+0x3cb` (the game's own "can be chosen" byte, 0 for locked cells) is set
  from the page; page 1 gets the game's values back.
- Names: the Characters page has one small name box per driver of the mod (column "Names"). Each box starts with the name the mod
  gives that driver (its Common.msbt text, English when it has one, `CharMod::ModNames`); clearing a box brings that name back, and
  only a different name is stored (`char_mods.<slot>.names`). The faded text in an empty box is the racer whose place it takes.
  Drivers sharing one name entry (both Link outfits use Common.msbt 1034) get their own label `<slot>_1034_<driver>` for a typed name;
  the engine follows the outfit on screen (the grid reads the player's Link style, the style window main+0x4b31fc its cursor).
- Models on the character screen: the game reuses loaded parts at three levels, all keyed by the character, so a slot and its base
  (or two slots on one base) used to hand back each other's model or emblem. (1) The loader's two buffers per player reuse a
  buffer whose descriptor (+0xd40) equals the request; (2) each buffer's part holders (+0x8, +0x2c0, +0x360, +0x3f0, +0x4d0, +0x7a0,
  +0x880, +0xb50) skip a request whose key (+8) they already hold; (3) the game's part caches (object = [[ [main+0x12fb388] ]+0x28]
  +0x190 -> +0x808; 8 caches of 12 entries at +0x5060 model, +0x59f8, +0x62c0, +0x6b88, +0x71f0, +0x77f8 body+driver,
  +0x8458 wing+driver, +0x90b8; key at entry+8, use count at +0x30) are searched by key.
- Per-racer files (2026-12-17): the loader step main+0x882a1c is native (kart_runtime/driver_loader.h, always on; the game's code
  only with KARTRECOMP_NATIVE_FNS_SKIP=driver_loader). Its per-racer loop reports each racer's driver load (DriverLoaderEvents), so
  the plugin knows whose load opens a file: a racer's identity is the slot under its player's cursor, else its player's choice,
  else (computers) the first computer racing a cpu-allowed slot's base, else "" (the game's own files). While racer i loads, only
  its slot's files are served (computers: only the character's own files), so a slot and its base can race together. When a
  racer's identity changes, its three buffers forget their descriptor and holder keys and the part caches forget their keys
  (`ResetRacerBuffers`, `ForgetPartCaches`). Racer list index = player index for players (checked: player 1 = racer 0).
  Verified: chars/swaptas.py (each hovered slot/game character shows its own model), chars/racetas.py (Jesse slot + a computer
  as the Rosalina slot, racer 9 only), vanilla race unchanged (KARTRECOMP_NO_MODS=1).
  Driver-model cache native too (kart_runtime/part_cache.h: main+0x88e59c + find 0x88e6f4 + fill 0x3dd1d4): each entry has an owner
  tag (slot number + 1, 0 = the game's files; the racer's tag comes from the loader, `t_load_tag`), found only by its owner. When the
  racers' identities change, entries of slots no racer uses any more are given back (`PartCacheOwners::Shrink`): the cache holds one
  entry per (character, slot) in use and shrinks after each change. The 12 entries stay (12 racers at most use 12 models).
  Kart body + driver (+0x77f8, load 0x88f44c / find 0x88f5b4) and glider + driver (+0x8458, 0x890208 / 0x890374) are native the same
  way (`CacheLayout`; their fills 0x3dd478 / 0x3dd734 are still the game's, called from the native code). Still found by key only:
  +0x59f8, +0x62c0, +0x6b88, +0x71f0, +0x90b8 (no driver in their keys), forgotten wholesale on a change (`ForgetPartCaches`).

### Releases by key and the character-screen freeze (2026-12-17)

Four part caches (main+0x8ace44's object + 0x59f8, 0x62c0, 0x6b88, 0x71f0) are released by key: the holder's unload (vt+0x30: main+0x88f330,
0x89013c, 0x88ef9c, 0x88fd44) searches for the valid entry with the holder's key and lowers its use count. On a character change the plugin
forgets cache keys (so the next load reads the new character's files) and the racer's holder keys (so its next request loads again). The game's
release then matched nothing, the entries were never freed, and after enough cursor moves the game froze on the character screen. These
releases are native now (`kart_runtime/part_cache.h` `KeyedRelease`, always on): a holder whose key was forgotten finds its entry by the data
pointer it got from it (entry heap+8), and an entry whose key was forgotten while in use is found by its old key (`PartCacheForgotten`) and that
pointer. With nothing forgotten it is the game's own release. Checked with `local/exp/chars/stresstas.py` (random cursor moves, 3 seeds, ~290
changes, no freeze; the old build froze twice). The freeze watchdog now also logs every game thread's pc/lr/frame chain (`STALL:` lines).

Icons: the game names two drivers' icons differently from their files (Driver/Jugem.szs -> tc_Chara_Jugemu^l, MetalPeach -> PGoldPeach):
`CharMod::IconDriverName` (launcher) and `CharSlot::BaseIcon` (engine) map them. The launcher's icon stamp version is now 5, so the archives are
made again once.

## Several players on one character screen (2026-12-17)

The grid is one screen for every player, so the page is shared: a player still choosing who flips the page takes the others still
choosing along (their cursor is now on the new page's cell). A player who locked in keeps what they chose whatever page is shown
afterwards; moving the cursor again (after B) makes them choose again. Names (one text label per base character) go to one claim per
base: the player who moved last, then the other cursors, then the choices, then the computers' slots; a player on the base's own
character keeps the game's name for it. Menu icons follow the slots only while a slot page is shown, so page 1 always shows the
game's own icons. Checked with 2 and 4 players (local/exp/chars/mptas.py, MP_PLAYERS / MP_MOVES): P1 Link on page 1, P2 the Link slot
on page 2, P3 Mario after flipping back, P4 a Morton slot: each panel and each race view right.

## Per-player names: native label lookup (2026-12-17)

Every message text is found by label through main+0xa92c20 (LMS: label -> index; hash h = h * 0x492 + c over the label, modulo the
label block's slot count). It sits in a hot region, where the compiled game keeps no hook point, so it is now a whole-function
native rewrite (`msg-label-index` in common/kart_native_fns.h, `MsgLabelIndex` in native_game_fns.cpp): the exporter keeps its hook
point, and the engine answers it. A game must be built again (Setup) with this exporter for it to run. Checked against an
independent parse of the message files: 108 of 108 labels gave the same index.
The character screen asks for a player's driver name through main+0x4b43b4(page, player, &id, x3), which looks the label up from
main+0x4b4cb4. The engine notes the player at 0x4b43b4 and, for lookups coming from there, offers that player's slot label first
("MC_00_1034_LinkBotw", then "MC_00_1034"); the file's own label is used when it has neither. So two players on one base each see
their own name. A game built before this never calls the lookup; then the old shared swap (one name per base) stays.
Research switch: KARTRECOMP_MSG_LOG=1 prints every lookup with the player and the caller chain (stderr, MSGLOOKUP).

## Playing together: LAN Play and Wireless Play (2026-12-24)

Spec: docs/dev/superpowers/specs/2026-12-24-multiplayer-custom-content-design.md.

**Who runs Racing 8 DX.** The engine's peer link (`kart_runtime/peer_link.h`, sockets in `core/hle/service/sockets/kart_peer_link.cpp`)
greets every address the game receives a packet from with a small UDP hello on port 52190. Another Racing 8 DX copy answers, Eden or
a console does not. Copies then send each other a keep-alive or their player's pick every second. Room members (Wireless Play over a
room server) are recognised by "R8DX/2" in the game version they report: "<version> R8DX/2 t=<track set> p=<pick packet in hex>",
sent again by the peer link whenever the pick changes (`KartPeerLink::SetRoomGame`, `PeerLink::RoomVersion`/`ParseRoomVersion`).
Inside a room only the member list counts (the game's packets come from the room's virtual addresses, which get no hello). The hello carries the protocol number (2) and
a fingerprint of this copy's custom course table (every course id >= 124 and every cup; logged at start as `CTGP: custom track set
<hex>`), because the vote sends course numbers: two copies with different track mods would race different tracks under one number.

**Custom tracks only between Racing 8 DX copies.** In the normal online pool (CTGP's `online=0`) the extra cups and tracks are offered
only when every player in the session runs Racing 8 DX with the same track set (otherwise the log adds `K with other custom
tracks`, and the session gets the game's cups only): the choice is made when the cup page opens (page 0x21, and 0x49 = the course
vote of Wireless / LAN Play) and logged as `online cup page: N LAN peer(s), M Racing 8 DX; custom tracks on|off`. With a plain game
in the session the cup page has only the game's cups. Then wide course ids are on as in CTGP's Communication Mode: the vote record
sort main+0x824078 is native (`kart_runtime/record_sort.h`) so the wide id moves with its record (the cause of the old "Waiting for
everyone to suggest a course" freeze).

**Characters.** Each player sees their own More than CTGP character. Players without Racing 8 DX (Eden, consoles) see the character
the slot is based on, because that is what the game sends. Between Racing 8 DX copies the slot carries over: each copy announces its
player's pick by the game's station number and a fingerprint of the slot's files (slot.txt + the main driver model; slot numbers
differ between installs). The session's stations are read from the game (4.0.1: `[[main+0x12f9fb8]]+0x28`, +0x20 = this copy's
station, `[+0xf0]+0x120` = station per racer, 0xff = computer); a human racer gets its station's pick when that slot's base is its
character, otherwise the first human pick that is. A copy without that slot shows the base. Computers get slots only when they are
not humans. The pick also carries the added kart / tire / glider (fingerprint of each part's main model, computed by the launcher
and passed as `KARTRECOMP_KART_SLOTS=MK_00=9:<fnv64 hex>,...`), so added karts carry over the same way; Eden sees the base part.

**L / R on the character screen.** The Wireless / LAN Play grid does not wrap at its edges, so the slot pages are also turned by L / R
(per-frame tick main+0x4b97a0, same vtable slot as the arena page's tick). After the turn the focus goes to a neighbour and back
through the page's cursor controller ([page+0x1b0], 0x8af3f4; the move back a few frames later with the last argument 1), so the
game's own focused character (preview, name, pick) is the new page's.

Verified (LAN rigs `local/exp/lanrun2.sh`, `lanrun_eden.sh`):
- two Racing 8 DX copies race a custom track (`KARTRECOMP_CTGP_TEST_CUP=41`), log "custom tracks on";
- Racing 8 DX host with Eden 4.0.1: custom tracks off, Mario Kart Stadium raced together;
- host on slot MC_26 (Vampire Waluigi): the host sees it, Eden sees Waluigi;
- both copies on slots (MC_26 / MC_27): each sees the other's slot (run lanc18);
- both on slots and the added kart MK_00: each serves the other's added kart (lanc21; TAS `KART_DOWN=11`);
- the same over Wireless Play in a room (rig `local/exp/roomrun2.sh`, `WIRELESS=1`): custom tracks on, custom cup raced, slots and
  added karts carry over (room2);
- offline GP with a slot unchanged (off1).

Not done: sending a slot or track to a copy that does not have it (it shows the base character; different track sets get the game's
cups). Eden and consoles always see the base characters and tracks; CTGP DX on Eden (3.0.3) cannot join 4.0.1 at all (the game refuses
3.0.3 <-> 4.0.1: error 2618-0751), which is accepted (user, 2026-12-24).
