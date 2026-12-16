# More than CTGP (plugin)

The first plugin built on the plugin system (`docs/PLUGINS.md`). It lives in `plugins/more-than-ctgp/`; `bash plugins/more-than-ctgp/build-zip.sh`
makes `more-than-ctgp.zip`, which goes in with **Mods → Add plugin…**.

## What it is for

CTGP DX adds 16 cups of custom tracks, but character mods and track replacements you add yourself have nowhere to go in its menus. This plugin:

* shows extra cups in a **sliding** cup menu (it slides in from the side, it does not fill the screen),
* puts your track replacements into **placeholder Grand Prix cups**, the way CTGP adds its own. A placeholder cup needs four tracks before it can
  be raced as a Grand Prix; with fewer it is only used for single races and custom battles,
* lets you pick a **trophy colour** per cup and an **emblem picture** that replaces the game's emblem everywhere it appears, including on the trophy
  at the end of a Grand Prix (custom tracks cannot play the normal GP-end emblem animation, so the emblem is put on the trophy instead),
* shows the stars and trophies on the cc picker again, with the real Grand Prix logo in place of the generic trophy.

## The launcher tab "More"

Declared in `tabs/more.json`, so it needs no launcher code:

| setting | key | meaning |
|---|---|---|
| sliding menu | `slide_menu` | use the sliding cup menu |
| track mods | `track_mods` → `MT_<nn>` → `on`, `mode`, `cup` | your own track mod zips: extra track (default) or replace the original, and their Grand Prix |
| track table | `tracks` → `<trackNN>` → `on`, `cup` | whether the replacement is used and which placeholder Grand Prix it joins |
| cup table | `cups` → `<gpNN>` → `colour` | trophy colour of each Grand Prix |
| emblem | `emblem` | PNG saved at `<config folder>/plugins/more-than-ctgp/emblem.png` |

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

Extra tracks join the Grand Prix chosen on the tab (default: placeholder GP 17, 18, … four at a time). GP 1-16 are CTGP's own 16 cups: moving a
CTGP track to another GP rewrites that cup (`cupset <id> courses=...`) when it still has exactly four tracks; GP 17-24 are new cups (`cup+`).
A GP with any other number of tracks is left out. The launcher writes the file to `<config folder>/plugins/more-than-ctgp.extra-tables.txt` and
passes it as `KARTRECOMP_CTGP_EXTRA_TABLES` (`app/src/more_cups.*`, engine `LoadExtraTables` in `ctgp_dx.cpp`). Needs CTGP DX imported (its course table).

## Status

* Done: the plugin zip, its manifest, the tab (checked by the launcher's own validator in `tests/test_plugin.cpp`).
* Done (2026-12-16): track mods as extra tracks or replacements, placeholder GPs 17-24 as new cups, moving CTGP tracks between its cups.
  New cups reuse CTGP's cup names and icons for now (no own name, icon or trophy yet).
* Not done yet: the sliding menu (new cups are reached by paging the CTGP cup lines with L/R), the emblem and trophy colour on the results screen, the cc picker stars and trophies. The track rows are generic
  ("Track 1…64") until the launcher can fill them from the user's own CTGP conversion.
