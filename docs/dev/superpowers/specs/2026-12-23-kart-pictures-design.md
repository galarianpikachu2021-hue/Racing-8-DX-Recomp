# Kart pictures and wheels for More than CTGP: design

Status: approved by the user (2026-12-23: "go right ahead"), with two changes: wheels are hidden by a flag on the kart, and Make picture asks first.

## Why

Kart mods ship a model but almost never an icon. A kart added in **New kart** mode races with its own model, but in the game's kart
selection it shows the icon of the kart it is based on, so it does not feel like its own kart. Mods that hide their wheels (a boat)
do it with an empty tire file, which only works for the one tire it replaces. The user wants kart mods to work as their own karts:
own picture, own row, and a wheel choice.

## Goals

- A **Make picture** button on the More than CTGP **Karts** page (per kart, and for the selected rows). It renders the mod's kart
  into an icon picture, after a confirmation window (no misclicks), which says it will replace the current picture.
- The picture is framed like the game's own kart icons: the same camera angle, and fitted into the space the original kart takes
  in its icon (alpha bounds of the base kart's icon), so every kart lines up with no adjusting.
- The picture is used in kart selection in both modes:
  - **Replace:** it replaces the base kart's icon.
  - **New kart:** the new row shows it.
- A mod's own `tc_KP_<body>^l.png`, when it ships one, is used as is; **Make picture** replaces it only when asked.
- **Wheels**, per kart (user: "a qualifier on the kart that hides the entire wheels part"):
  - **Use the included tires** (default): what the mod ships, as it ships it.
  - **Invisible wheels:** whichever tire is picked, the kart is drawn and raced with no wheels shown. This is a flag the engine reads, not
    an empty tire file, so it works for any kart mod. Other karts keep normal wheels.
- **Glider**, per kart, the same way (user, 2026-12-23: "some mods make that invisible too"): **Use the normal glider** (default) /
  **Invisible glider** — whichever glider is picked, none is drawn when it opens. Flight works as usual.
- The launcher shows the picture on the Karts page (the icon cell it already has).

## Non-goals

- No GPU and no game run for the picture (approach A, chosen by the user).
- No hand framing dialog: the standard framing is the point.
- No other kart parts (gliders) and no character icons (those already work).

## Approaches (decided)

- **A. The launcher draws the picture (chosen).** It reuses the launcher's software rasterizer (`mii_render.cpp`), the BFRES reader
  (`mii_suit.cpp`) and the engine's ASTC decoder (`mk8d-engine --astc-decode`). It is instant and works offline. The shading is
  simple: textures, a soft light, no game shaders.
- B. The game draws it: exact look, but the game has to start in the background for every kart. Not chosen.

## How it fits together

1. **Render (launcher, new `kart_render.{h,cpp}`).**
   - Input:
     - the entry's `romfs/Kart/Body/<body>.szs` (Yaz0 SARC with the BFRES)
     - its textures `Kart/BodyTex/...`
     - optionally a tire: the mod's own tire, else the base kart's default tire from the game's files, read like the Mii suit (through the engine's romfs dump into the cache)
   - Shared code: the BFRES reading and rasterizing parts that the Mii suit already has move into one place, so neither copy grows.
   - Camera: the angle of the game's kart icons, one fixed pose measured once from the game's own icons.
   - Framing: crop the render to its alpha bounds, then scale and place it into the alpha bounds of the base kart's icon, which the launcher reads from the game's menu archive.
   - Output: `icons/tc_KP_<body>^l.png` in the kart's entry. That is the file the Karts page already shows.
2. **Into the game (launcher).**
   - Replace mode: the picture is converted to the game's texture format and swapped in for the base kart's icon texture, in the plugin's icon mod. That is the same mod and BNTX path the cup icons use (`bntx_edit`).
   - New kart mode: it is added as a new texture named after the slot (`tc_KP_<slot>^l`), listed for the engine like character slot icons (`icons_menu.txt`).
3. **Into the game (engine).**
   - New kart rows: the kart selection buttons go through the native button-icon function (`button_icon.h`). A `KartButtonIcons` event answers the slot's own texture for its row, in the same way `CharButtonIcons` does for characters.
   - First step: confirm in the engine that the kart part buttons reach `0x43acf0`. If they do not, port the function that sets them (native first).
4. **Invisible wheels (engine + launcher).**
   - Launcher: the kart's setting `wheels: included | hidden` goes into the slot's description file. For New kart that is
     `KartSlot/<slug>/kart_slot.txt`; for Replace mode it is a line for the body in the More karts mod.
   - Engine:
     - First, find where the game builds a racer's kart model and attaches the four tire models (the native driver loader and part caches
       already cover the model loads).
     - Port the function that attaches or shows the tires to `kart_runtime/`; it runs always.
     - When that racer's kart has the hidden flag, the tire models are made invisible: the game's own model visibility, or the tires are
       not attached. The flag works for a New kart slot (`t_kart`) and for a Replace kart (the racer's chosen body).
     - Driving physics stay the same; only the drawing of the wheels changes.
     - The picture renderer leaves the tires out too, when the flag is set.

## Constraints

- Native first. Any game function changed for this is ported to `kart_runtime/` first, and runs always.
- No game art in the repo. Pictures are made on the user's PC from their own files and mods.
- Vanilla play with mods off is unchanged.
- The launcher stays fast to start: rendering runs only on the button press, in the background.
- Tests:
  - a unit test of the framing math, using a fake icon alpha and a fake render
  - the render of a tiny built-in model
  - wheels setting round-trips
  - the confirmation window appears before a picture is made (and Cancel makes none)
  - a game check of kart selection with a New kart row and a Replace kart, showing their pictures, and a race with invisible wheels

## Left to the builder

- The exact camera pose and light, measured from the game's icons.
- The texture format of the kart icons (read from the game's menu archive).
- Where the base kart icons live in the game's archives.
