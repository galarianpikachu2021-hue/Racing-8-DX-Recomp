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
| track table | `tracks` → `<trackNN>` → `on`, `cup` | whether the replacement is used and which placeholder Grand Prix it joins |
| cup table | `cups` → `<gpNN>` → `colour` | trophy colour of each Grand Prix |
| emblem | `emblem` | PNG saved at `<config folder>/plugins/more-than-ctgp/emblem.png` |

All of it is stored in `<config folder>/plugins/more-than-ctgp.json`.

## Status

* Done: the plugin zip, its manifest, the tab (checked by the launcher's own validator in `tests/test_plugin.cpp`).
* Not done yet (engine side, needs the `cups`, `trophy`, `emblem` and `characters` features): reading the settings file, the sliding menu and placeholder
  cups (UI layout work), the emblem and trophy colour on the results screen, the cc picker stars and trophies. The track rows are generic
  ("Track 1…64") until the launcher can fill them from the user's own CTGP conversion.
