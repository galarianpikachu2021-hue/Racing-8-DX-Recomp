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

Declared in `tabs/more.json`. The **Custom tracks** box is a launcher-made widget laid out like the Mods tab: the track mods added here
(only here; they are not in the Mods list) with on/off boxes and a status line ("extra track in Custom GP 1, track 2", "replaces Vanilla Lake",
"waiting: that Grand Prix has 3 of 4 tracks"), and beside the list the chosen track's name, the course it was made for (name from the game's
and CTGP's texts, `MoreCups::CourseNames`), *Use as*, *Grand Prix* and *Place*. **Add track…** takes one or more zips. Below it, the Grand Prix
table:

| setting | key | meaning |
|---|---|---|
| track mods | `track_mods` → `MT_<nn>` → `on`, `mode`, `cup`, `slot` | your track mod zips: extra track or replacement, and which GP / which of its 4 places |
| cup table | `cups` → `gp01`..`gp08` → `name`, `colour`, `emblem` | each Custom GP's name (empty = "Custom Cup n"), colour (default `#2a6cff`) and emblem picture |

All of it is stored in `<config folder>/plugins/more-than-ctgp.json`.

## Track mods (extra track or replace)

Ordinary track mods change one of the game's courses (for example `romfs/Course/Cnsw_34/course_model.szs`, Rock Rock Mountain). **Add track
mod (zip)…** on the More tab imports one (`app/src/track_mod.*`): the files are unpacked once to `<config folder>/plugins/more-than-ctgp/tracks/MT_<nn>/`
(zips with or without a `romfs` folder; code patches, readmes and pictures are left out). The changed course must be one of the game's (or CTGP's).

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

## Status

* Done: the plugin zip, its manifest, the tab (checked by the launcher's own validator in `tests/test_plugin.cpp`).
* Done (2026-12-16): track mods as extra tracks or replacements; Custom GP 1-8 with own names and blue icons on the cup screen (verified in the
  game: "Custom Cup 1" with its 4 tracks on CTGP's cup line).
* Known: with an odd number of new cups the cup screen repeats the last one to fill its column. An extra track shows the original course's name.
* Not done yet: the sliding menu (new cups are reached by paging the CTGP cup lines with L/R), trophy colour and emblem at the end of a Grand Prix,
  the cc picker stars and trophies, results of Custom GPs in a separate save file (never the game's save).
