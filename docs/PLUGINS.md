# Plugins

A plugin is a zip that changes how the game plays or adds to this launcher. Because the game is a recompilation, a plugin is
**data, not code**: it can carry game files (like a Mario Kart 8 Deluxe mod), launcher tabs written in JSON, and settings for
features the engine already has. Nothing in a plugin is ever run as a program, and the launcher refuses zips that carry code.

Add one in the launcher: **Plugins → Add plugin…**. Only real plugin zips are accepted (see "What is refused"). The Plugins tab lists
them with an on/off box; the side panel shows the chosen one's picture (`icon.png` from the zip, square, 256 px is plenty; a puzzle-piece
filler when there is none), name, version, author, description and the tabs it adds. A plugin's tabs appear next to the built-in ones
while it is on. Plugins and the mod folders they make (marked with a `.made-by-plugin` file) are not shown in the Mods list.

## The zip

```
plugin.json          required, at the top of the zip
romfs/…              game files, layered over the game's own, exactly like a mod's romfs
tabs/*.json          launcher tabs (optional)
data/…               files the plugin's tabs read (optional)
readme.md, license, icon.png   optional
```

Nothing else is allowed at the top level, and no other folders. `exefs/` is refused: the recompiled game cannot take code patches.

### plugin.json

```json
{
  "format": "kartrecomp-plugin",
  "format_version": 1,
  "id": "my-plugin",
  "name": "My plugin",
  "version": "1.0.0",
  "author": "you",
  "description": "What it does.",
  "features": ["cups"],
  "game_updates": ["4.0.1"]
}
```

* `id`: 2–48 characters, `a-z 0-9 - _`. It is the folder name and the settings file name.
* `features`: engine features the plugin relies on (below). Naming one the launcher does not know refuses the plugin.
* `game_updates`: the game updates (4.0.1, 3.0.4) it supports; leave out for all.
* A plugin must do something: romfs files, tabs or features.

Installing a zip with the id of an installed plugin replaces it (the user's settings stay).

## Tabs

`tabs/<name>.json` adds one tab:

```json
{
  "title": "More",
  "widgets": [
    { "type": "text",  "text": "Choose what to add." },
    { "type": "check", "key": "enabled", "text": "Use my tracks", "default": true },
    { "type": "combo", "key": "style", "label": "Style", "items": ["Plain", "Fancy"], "default": "Plain" },
    { "type": "color", "key": "tint", "label": "Colour", "default": "#ffcc00" },
    { "type": "image", "key": "emblem", "label": "Emblem", "size": [256, 256] },
    { "type": "table", "key": "tracks", "row_title": "Track", "rows_from": "data/tracks.json",
      "columns": [ { "key": "on", "title": "On", "type": "check", "default": true },
                   { "key": "cup", "title": "Cup", "type": "combo", "items": ["Mushroom", "Flower"] },
                   { "key": "colour", "title": "Trophy colour", "type": "color" },
                   { "key": "logo", "title": "Logo", "type": "image" } ] }
  ]
}
```

Instead of `widgets`, a tab may have `pages`: `[{ "title": "Tracks", "widgets": [...] }, { "title": "Characters", "widgets": [...] }]`, shown as
tabs inside the tab (not both; keys must be unique across all pages).

`rows` (inline) or `rows_from` (a JSON file inside the plugin) is an array of `{ "id": "...", "label": "..." }`. Everything the user
chooses is saved at once to `<config folder>/plugins/<id>.json` as `{ key: value }` (a table is `{ rowId: { columnKey: value } }`,
a picture is saved as a PNG at `<config folder>/plugins/<id>/<key>.png` and the setting is its path; a picture in a table cell is saved at
`<config folder>/plugins/<id>/<table>_<row>_<column>.png`, 256 px).

`{ "type": "track_mods", "key": "..." }` is a launcher-made widget for track mods (zips that change one of the game's courses): a list with
**Add track mod (zip)…** / **Remove selected** and, per mod, *On*, *Use as* (Extra track / Replace the original), *Grand Prix* (Auto, Custom GP 1-8)
and *Place* (Auto, Track 1-4). Choices are saved under `track_mods` → `MT_<nn>` → `on`, `mode` (`extra` or `replace`), `cup` (the GP's text, empty
= Auto), `slot` (1-4, 0 = Auto). Only the More than CTGP plugin uses it so far
(`docs/MORE_THAN_CTGP.md`).

`{ "type": "char_mods", "key": "..." }` is the same for character mods (zips that change a driver, `Driver/<name>.szs`): per mod *On*, *Made for*
(read from the zip), *Use as* (Replace the original / New slot) and *Computer players* (may pick a new slot). Saved under `char_mods` → `MC_<nn>` →
`on`, `mode` (`replace` or `slot`), `cpu` (default true).

## Features

Features are the part of the engine a plugin can drive. A feature reads the plugin's settings file and its romfs/data files.

| feature | what the engine does for the plugin |
|---|---|
| `cups` | extra Grand Prix cups and courses added to the cup screen (never replacing the game's own) |
| `trophy` | custom trophy emblem and colour per cup |
| `emblem` | replaces the emblem pictures shown on the game's screens |
| `characters` | extra characters and karts (from romfs) on the selection screens |
| `launcher-tabs` | declares that the plugin adds tabs |

## What is refused

* a zip without a valid `plugin.json` (a mod zip goes in with *Add mod zip*),
* code of any kind (`.exe .dll .so .dylib .nro .nso .sh .bat .ps1 .jar .pchtxt …`, or an `exefs/` folder),
* files outside `romfs/ tabs/ data/` and the few allowed top-level files,
* absolute paths, `..`, duplicate names, more than 60 000 files or 8 GB unpacked,
* a plugin that does nothing, or asks for an unknown feature or a newer plugin format.

The first plugin built on this, *More than CTGP*, is described in `docs/MORE_THAN_CTGP.md`.
