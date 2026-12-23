# Kart pictures and hidden wheels Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Kart mods in More than CTGP get their own picture in kart selection: a software render framed like the game's icons, made after a confirmation. Per-kart "Invisible wheels" and "Invisible glider" flags hide those models in the game.

**Architecture:**
- The launcher renders the kart body with its software rasterizer and BFRES reader. Both are moved out of the Mii code into shared files first.
- It fits the render into the base kart's icon bounds and packs the picture into the plugin's icon mod.
- The engine gives new-kart rows their own icon through the native button-icon events.
- The engine hides the tire / glider models of a flagged kart in a native port of the function(s) that attach them.

**Tech Stack:** Qt 6 C++ (launcher, QtTest), suyu fork C++20 (`kart_runtime/` + adapters), podman `kr235` builds.

**Spec:** `docs/dev/superpowers/specs/2026-12-23-kart-pictures-design.md`

## Global Constraints

- Native first: a game function that changes is ported whole into `src/kart_runtime/` (+ `common/kart_native_fns.h` entry) and runs always; plugins only branch inside it via events. Check `tools/ctgp/sites_401.txt` for CTGP sites inside its range first.
- Nothing from the game in the repo: pictures and icons are made on the user's PC. No translated-instruction code outside `kart_runtime/hot` (local only).
- Vanilla play and mods-off play stay byte-for-byte the same; with no flag and no slot icon the native functions do what the game does.
- Builds: one at a time. `podman exec kr235 bash -c 'cd /work/out && nice ninja -C launcher -j5 && cd launcher && ctest'`; engine `nice ninja -C eng -j5 mk8d-engine`.
- Game tests: one at a time, light (`KARTRECOMP_NATIVE_NOSCALE=1`, short), isolated `local/exp/tirun.sh`, 4.0.1 (`UPDATE=$PWD/local/game/content/update-4.0.1.nsp`).
- No setStyleSheet colours; new UI text in `tr()`.
- Launcher start-up stays fast: rendering runs only after the confirmation, in a background job (`MainWindow::runImport` pattern).

## Review Focus

1. A kart mod whose body has no textures, or whose textures fail to decode (ASTC). Expected: a plain-shaded picture, never a crash or an empty icon.
2. A mod with several bodies, or a body name the game does not know (`KartMod::BodyId` < 0). Expected: no picture button, explained in its tooltip.
3. Replace mode on a body that a second kart mod also replaces. Expected: the existing "two karts replace" refusal still holds, and no icon is swapped twice.
4. Hidden wheels on a kart in split-screen with other racers on the same base body. Expected: only the flagged racer's wheels hide.
5. Pressing Make picture while the game runs. Expected: refused like other More-tab edits (the tab locks while the game runs).

---

### Task 1: Shared model reading and rasterizer

**Files:**
- Create: `app/src/bfres_model.{h,cpp}`, `app/src/soft_raster.{h,cpp}`
- Modify: `app/src/mii_suit.cpp`, `app/src/mii_render.cpp`, `app/CMakeLists.txt`, `tests/CMakeLists.txt`
- Test: `tests/test_bfres_model.cpp`

**Interfaces:**
- Produces:
  - `namespace Bfres { struct Model { std::vector<Part> parts; }; struct Part { QString name, material; SoftRaster::Mesh mesh; QString albedo; }; Model Read(const QByteArray& bfres); QByteArray ReadSzs(const QString& path); QImage Texture(const QByteArray& file_with_bntx, const QString& name); }`
  - `namespace SoftRaster { struct Mesh {...}; struct Material {...}; class Target { public: Target(int w, int h); QImage Image() const; }; void Draw(Target&, const Mesh&, const QMatrix4x4& model, const QMatrix4x4& view_proj, const Material&); }`
  - `Mesh` is the current `Mii::Renderer::Mesh`, moved; Mii keeps `using Mesh = SoftRaster::Mesh`.

- [ ] Step 1: Write `tests/test_bfres_model.cpp`.
  - `rasterTriangle`: draw one textured triangle into a 32x32 Target. The centre pixel takes the texture colour and a corner stays transparent.
  - `readTinyModel`: a minimal BFRES with one shape and one material named "body", written by the test helper `MakeTinyBfres()`. `Read` returns one part, the material name, and 3 vertices.
- [ ] Step 2: Run it. Expected: FAIL (no files).
- [ ] Step 3: Move the code out of `mii_suit.cpp` and `mii_render.cpp`, with no behaviour change. Add material and albedo lookup: each shape's material, and that material's first texture whose name ends `_Alb`, or else its first texture.
- [ ] Step 4: Run ctest. Expected: all pass, including the Mii tests, unchanged.

### Task 2: Kart render and icon framing

**Files:**
- Create: `app/src/kart_picture.{h,cpp}`
- Test: `tests/test_kart_picture.cpp`

**Interfaces:**
- Consumes: Task 1.
- Produces:
  - `namespace KartPicture { QRect AlphaBounds(const QImage&); QImage Fit(const QImage& render, const QImage& base_icon); QImage Render(const QString& entry_dir, const QString& body, const QString& tire_szs /* "" = no wheels */, QString* error); }`
- Behaviour:
  - `Fit` crops the render to its alpha bounds. It scales the crop uniformly, without upscaling past 2x, to fit inside `AlphaBounds(base_icon)`, centred on that box and aligned to the box's bottom. The result is the size of `base_icon` and transparent elsewhere.
  - `Render` uses the camera pose `kIconPose`, measured in Step 5. A body part without a texture is drawn in plain grey.

- [ ] Step 1: Tests.
  - `fitIntoBaseBounds`: a 100x60 red rectangle render, and a base icon whose alpha box is (20,30)-(80,70) on 128x128. The result is 128x128 and its alpha box is inside (20,30)-(80,70), touching left/right or top/bottom.
  - `alphaBoundsEmpty`: an empty image gives a null QRect, and `Fit` returns a transparent `base_icon`-sized image.
  - `renderTinyKart`: `MakeTinyBfres` saved as `romfs/Kart/Body/BodyK_Std.szs` in a temp entry. `Render` gives a non-null image with more than 50 opaque pixels.
- [ ] Step 2: Run. Expected: FAIL.
- [ ] Step 3: Implement.
- [ ] Step 4: Run. Expected: PASS.
- [ ] Step 5: Measure `kIconPose`.
  - Use dev driver `local/exp/imptool/kartpose.cpp` (not committed). It reads the game's own `BodyK_Std.szs` and its icon from the user's game files via the engine's romfs dump into `local/exp`.
  - It searches yaw, pitch and field of view, so the silhouette of `Fit(render)` best matches the icon's alpha (intersection over union).
  - Write the numbers into `kart_picture.cpp` with a comment saying how they were found. Check two other bodies (a bike, an ATV) with the same pose: IoU > 0.85.

### Task 3: Launcher UI: Make picture (with confirmation), Wheels and Glider

**Files:**
- Modify: `app/src/plugin_tab.cpp` (Karts table, ~line 855 icon cell), `app/src/plugin_tab.h`, `app/src/main_window.cpp` (background job), `plugins/more-than-ctgp/tabs/more.json` if the columns are declared there
- Test: `tests/test_plugin.cpp`

**Interfaces:**
- Consumes: Task 2.
- Produces:
  - settings `kart_wheels.<slug>` = `"included"` (default) | `"hidden"`, `kart_glider.<slug>` = `"normal"` (default) | `"hidden"`
  - `PluginTabDetail::ConfirmPicture(QWidget* parent, int count) -> bool`, a QMessageBox with Make picture / Cancel; Cancel is the default button
  - the signal `PluginTab::makePictures(QStringList slugs)` that MainWindow runs in the background
  - the picture goes to `<entry>/icons/tc_KP_<K_Std>^l.png`, replacing what is there

- [ ] Step 1: Tests.
  - `wheelsSettingRoundTrip`: set Hidden in the table's Wheels combo; the settings show `"hidden"`; a reload shows Hidden.
  - `gliderSettingRoundTrip`: the same for the Glider combo (`kart_glider.<slug>`).
  - `pictureNeedsConfirmation`: pressing the button with `ConfirmPicture` answering false emits no `makePictures`; answering true emits it with the row's slug. Inject the answer with a `std::function` hook in `PluginTabDetail`.
- [ ] Step 2: Run. Expected: FAIL.
- [ ] Step 3: Implement.
  - Add a "Make picture" button per row, and one for the selected rows next to the existing selection buttons.
  - Add a "Wheels" column: Use the included tires / Invisible wheels, and a "Glider" column: Normal glider / Invisible glider.
  - When the body is unknown, the button is disabled, with a tooltip saying so.
  - MainWindow renders with `KartPicture::Render` + `Fit` in `runImport`. The tire passed is "" when the kart's wheels setting is hidden, else the mod's first tire or the base default.
  - Then refresh the table icon.
- [ ] Step 4: Run ctest. Expected: PASS. Then shoot the More tab with the `KARTRECOMP_LAUNCHER_SHOT` dev switch in dark and light mode, and look at it.

### Task 4: Pictures into the game (launcher side)

**Files:**
- Modify: `app/src/kart_mod.{h,cpp}` (SyncMods), `app/src/bntx_edit.*` only if a needed operation is missing
- Test: `tests/test_kart_mod.cpp` (create if none; add to tests/CMakeLists.txt)

**Interfaces:**
- Consumes: the pictures from Task 3. The archive that holds the game's `tc_KP_*` textures, found in Step 1.
- Produces:
  - In the "More karts" mod, kart icons go in:
    - Replace: the base texture `tc_KP_<body>^l` is replaced by the picture, in the same archive and format.
    - New kart: a texture `tc_KP_MK_<nn>^l` is added, and `romfs/KartSlot/<slug>/icons_menu.txt` lists it.
  - `romfs/KartSlot/<slug>/kart_slot.txt` gets `wheels hidden` / `glider hidden` lines when set. Replace mode writes `romfs/KartSlot/replace_<body>.txt` with the same lines.

- [ ] Step 1: Find which UI archive and BNTX holds `tc_KP_` in the user's game files (romfs dump list, read only). Write it as a comment in kart_mod.cpp.
- [ ] Step 2: Tests on a fake BNTX made with `BntxEdit` helpers.
  - `replaceIconSwapsTexture`
  - `newKartAddsTextureAndList`
  - `hiddenWheelsWritten`, `hiddenGliderWritten`
- [ ] Step 3: Run. Expected: FAIL.
- [ ] Step 4: Implement in `SyncMods`. Keep the signature-based "unchanged, no recopy" check, and include the pictures in it.
- [ ] Step 5: Run ctest. Expected: PASS.

### Task 5: Engine: new kart rows show their own icon

**Files:**
- Modify: `local/suyu-fork/src/core/arm/recomp/ctgp_dx.cpp` (a `KartButtonIcons` next to `CharButtonIcons` ~line 2989), and `kart_runtime/kart_carousel.h` if the kart buttons are set there

**Interfaces:**
- Consumes: Task 4's `icons_menu.txt` and textures.
- Produces: kart selection shows the slot's texture on its row, and the base icon elsewhere.

- [ ] Step 1: Confirm with `KARTRECOMP_CHAR_LOG`-style logging that the kart body buttons are set through `button-icon` 0x43acf0, and with which id/look values.
  - If they are not, find the setter. Check the CTGP sites in its range, port it whole (native first) and register it in `kart_native_fns.h`.
- [ ] Step 2: Implement `KartButtonIcons` (texture by row: `g_karts` slot of the button). Register the textures like the character slot icons (`g_own_holders`).
- [ ] Step 3: Game check, with a test module and mods dir holding one New kart (picture) and one Replace kart (picture).
  - Use the kart TAS `chars/karttas.py` with KART_MOVES to the new row, and shots of kart selection.
  - Expected: both pictures appear and the other karts are unchanged.
  - Vanilla check with `KARTRECOMP_NO_MODS=1`: kart selection is the same as the game's.

### Task 6: Engine: hidden wheels and glider

**Files:**
- Create: `local/suyu-fork/src/kart_runtime/kart_parts_visible.h` (the ported function(s) + `KartPartEvents`)
- Modify: `common/kart_native_fns.h`, `core/arm/recomp/native_game_fns.cpp`, `core/arm/recomp/ctgp_dx.cpp`

**Interfaces:**
- Consumes: Task 4's `wheels hidden` / `glider hidden` lines.
- Produces: `class KartPartEvents { public: virtual bool HideTires(int racer) = 0; virtual bool HideGlider(int racer) = 0; };` More than CTGP answers for racers on a flagged slot or flagged replaced body.

- [ ] Step 1: Find where a racer's kart attaches or draws its 4 tire models and its glider model.
  - Use the existing `KARTRECOMP_CHAR_LOG` file-open trace for `Kart/Tire/*.szs` per racer, and the callers of the model cache fill.
  - Write down the function and its CTGP sites.
- [ ] Step 2: Port that function (and the glider's, if separate) whole into `kart_parts_visible.h`, with no change in behaviour.
  - Verify with `KARTRECOMP_NATIVE_FNS=verify` (lockstep checker) over a Grand Prix: 0 differences.
- [ ] Step 3: Add the event. When `HideTires(racer)` / `HideGlider(racer)` is true, those models are not drawn: use the game's own visibility flag on those models if there is one, else skip attaching them. Physics stay the same.
- [ ] Step 4: Game check:
  - Race 1P as a hidden-wheels New kart: shots show no wheels and, on a glide ramp, no glider; the kart drives and glides normally.
  - 2P split-screen, P2 on the same base body without the flag: P2 has wheels.
  - Vanilla NO_MODS race: unchanged.

### Task 7: Finish

- [ ] Run the full ctest, then `bash local/exp/export-patches.sh` (no `kart_runtime/hot` in the patches).
- [ ] Bump the More than CTGP plugin version if its files changed.
- [ ] Update CLAUDE.md, the docs (docs/MORE_THAN_CTGP.md: Karts page, Make picture, Wheels, Glider) and the translations for the new strings (tools/i18n, 11 languages).
- [ ] Final whole-branch review (Sonnet reviewers), then fix Critical and Important findings with tests.
- [ ] Build an AppImage and launch it for the user.
