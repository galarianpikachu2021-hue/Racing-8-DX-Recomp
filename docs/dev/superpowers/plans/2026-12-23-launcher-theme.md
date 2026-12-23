# Launcher Theme Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make the approved checkered-flag theme (test 2, C++ style, with light mode) the launcher's only look, cleanly and without slowing start-up.

**Architecture:** A `QProxyStyle` over Fusion draws every control and owns the dark/light palettes and hover animations (`launcher_style.*`). The window dressing (checker background, title row with the light switch, sliding tab bar, Play-button glow) lives in `launcher_chrome.*`. `main.cpp` installs the style; `MainWindow` uses the chrome. The throwaway `theme_spike.*` and its style-sheet test are deleted.

**Tech Stack:** C++20, Qt 6.7.3 Widgets (container kr235), QtTest, CMake/ninja.

**Spec:** `docs/dev/superpowers/specs/2026-12-23-launcher-theme-design.md`

## Global Constraints

- No game assets anywhere. Font: Saira (SIL OFL 1.1) as a Qt resource, `app/fonts/Saira-OFL.txt` shipped with it, README credit.
- Colours: accent #ffcc00; dark base #121418, dark checker squares #1f232a, dark text #e6e8ec; light base #ffffff, light squares #eceef2, light text #16181d.
- Selection in item views: #ffcc00 at alpha 204 with a 1.5 px #ffcc00 edge, dark (#121418) text; widgets in a selected row are drawn dark.
- Hover fades: in 80 ms, out 120 ms, `QEasingCurve::OutCubic`. Tab slider: 260 ms `QEasingCurve::OutBack`.
- Light mode is remembered in `QSettings` key `theme_light` (bool, default false). `KARTRECOMP_PLAIN_THEME=1` = old plain look (developer only).
- One new translatable text: "Light mode" (append to `tools/i18n/strings.json`, add to the 11 `translations/<lang>.py`, regenerate `.ts`). "PLAY" is the existing "Play" text upper-cased at run time.
- Start-up must not get slower than the plain launcher by more than 50 ms (measured in Task 3).
- Builds and tests run inside kr235: `podman exec kr235 bash -c 'cd /work/out && nice ninja -C launcher -j5 && cd launcher && ctest'`.
- No commits or pushes unless the user asks; "Stage" steps only `git add`. Work only on a sandboxed config (`local/exp/themespike`), never the user's own files.
- No style sheets for theming: code must not call `setStyleSheet` for colours (palette or style only), so the style draws everything.

## Review Focus

- Sweeping the cursor quickly over many controls: every outline must return to nothing within ~150 ms; none stays lit. (Task 1 test `hoverSettles`.)
- A widget deleted while its hover animation runs (plugin tabs are rebuilt on every refresh): no crash. (Task 1 test `deleteWhileAnimating`.)
- Switching light mode live, then widgets created afterwards (plugin tabs, dialogs) must use the new palette. (Task 2 test `newWidgetsFollowLightSwitch`.)
- Narrow windows / long German labels: the tab bar scrolls and the yellow slider must sit under the selected tab after scrolling. (Task 2 test `sliderFollowsScrolledTab`.)
- Play disabled (game not built): it must still look like a button and read clearly, never vanish into the background. (Task 1 test `disabledPlayReadable`.)

---

### Task 1: The style (`launcher_style`)

**Files:**
- Create: `app/src/launcher_style.h`, `app/src/launcher_style.cpp`
- Create: `tests/test_launcher_style.cpp`
- Modify: `app/CMakeLists.txt` (add the two sources to the `kartrecomp` target and the font resource `theme_fonts`: `app/fonts/Saira.ttf`, `Saira-Italic.ttf`, `chevron.png`, `chevron@2x.png`, prefix `/fonts`)
- Modify: `tests/CMakeLists.txt` (`kart_test(launcher_style)`, sources `../app/src/launcher_style.cpp`, `Qt6::Widgets`, `QT_QPA_PLATFORM=offscreen`, the font resource added to the test too)

**Interfaces:**
- Produces (namespace `LauncherStyle`):
  - `void LoadFonts();` registers the two Saira files once (idempotent, cheap).
  - `QFont Heading(int pixel_size, int weight, bool italic = true);` Saira with `setVariableAxis("wght", weight)`.
  - `bool Light();` / `void SetLight(bool on);` current mode; `SetLight` installs a new style on `qApp` (re-polish) and emits `Notifier()->changed(bool)`.
  - `QObject* Notifier();` an object with signal `changed(bool light)` (a small `QObject` subclass in the header).
  - `QPalette Palette(bool light);` the full palette for a mode.
  - `QColor Base(); QColor Square(); QColor Ink(int alpha); QColor Strong();` mode colours used by the chrome.
  - `void Install(QApplication& app);` `LoadFonts()`, reads `theme_light`, sets the style; does nothing when `KARTRECOMP_PLAIN_THEME=1`.
  - `bool InSelectedRow(const QWidget* w);` true for a cell widget whose row is selected.
  - `const char* kPlayButtonName = "playButton";` objectName the style draws as the yellow pill.
- Port from `app/src/theme_spike.cpp` (`RaceStyle` and the colour helpers): keep the drawing exactly as the user approved; fix as you port: one `QVariantAnimation` per widget kept in a hash and cleaned on `destroyed`, no `new` animation per tab hover (one per (bar, index), reused), no unused constants.

- [ ] **Step 1: Write the failing tests** in `tests/test_launcher_style.cpp` (QtTest, `QApplication` offscreen, `LauncherStyle::Install(app)` in `initTestCase` with `QSettings` pointed at a temp dir):
  - `paletteColours`: `Palette(false).color(QPalette::Window) == QColor("#121418")`, `Palette(true).color(QPalette::Window) == QColor("#ffffff")`, `Palette(false).color(QPalette::Highlight) == QColor("#ffcc00")` and the same highlight in light.
  - `headingIsSaira`: `QFontInfo(Heading(15, 600, false)).family() == "Saira"`.
  - `colourButtonShowsColour`: a 120x40 `QPushButton` with palette `Button` = `#aa0000`, `grab()`; the centre pixel's red > 140 and green < 60.
  - `selectedRowCellWidget`: `QTableWidget` 2x2, `setCellWidget(0,1,combo)`, `selectRow(0)` → `InSelectedRow(combo)`; `selectRow(1)` → `!InSelectedRow(combo)`.
  - `hoverSettles`: 30 `QPushButton`s in a shown widget; send `QEvent::HoverEnter` then `HoverLeave` to each in a loop with no wait; `QTest::qWait(200)`; grab each: the border pixel at (x=2, y=height/2) equals the idle border colour (compare to a never-hovered button's same pixel, tolerance 8 per channel).
  - `deleteWhileAnimating`: send `HoverEnter` to a button, `delete` it at once, `QTest::qWait(150)`; the test reaching the end = pass (no crash).
  - `disabledPlayReadable`: a disabled `QPushButton` named `playButton`, 300x76, `grab()`: centre pixel differs from `Base()` by > 40 in lightness, in both modes.
- [ ] **Step 2: Run** `podman exec kr235 bash -c 'cd /work/out && ninja -C launcher test_launcher_style'` — Expected: fails to build (no `launcher_style.h`).
- [ ] **Step 3: Implement `launcher_style.{h,cpp}`** per the Interfaces block, porting `RaceStyle`.
- [ ] **Step 4: Run** `podman exec kr235 bash -c 'cd /work/out && ninja -C launcher && cd launcher && ctest -R launcher_style --output-on-failure'` — Expected: PASS.
- [ ] **Step 5: Stage** `git add app/src/launcher_style.* tests/test_launcher_style.cpp app/CMakeLists.txt tests/CMakeLists.txt app/fonts`

### Task 2: The window dressing (`launcher_chrome`)

**Files:**
- Create: `app/src/launcher_chrome.h`, `app/src/launcher_chrome.cpp`
- Create: `tests/test_launcher_chrome.cpp`; Modify: `tests/CMakeLists.txt`
- Modify: `tools/i18n/strings.json`, `tools/i18n/translations/*.py`, `app/i18n/*.ts` ("Light mode", context `LauncherChrome`)

**Interfaces:**
- Consumes: Task 1 (`Heading`, `Light`, `SetLight`, `Notifier`, `Base`, `Square`, `kPlayButtonName`).
- Produces (namespace `LauncherChrome`):
  - `QWidget* Wrap(QTabWidget* tabs);` returns the central widget: checker background, title row ("RACING 8 DX RECOMP" in `Heading(22, 800)`, a stretch, the "Light mode" `QCheckBox` bound to `SetLight` and checked from `Light()`), then `tabs` (document mode, `Heading(15, 600, false)` on the bar, no base line, a `TabSlider`); makes every `QScrollArea` page in `tabs` non-filling so the checker shows. Also call it for pages added later: `void AdoptPage(QWidget* page);`.
  - `void MakePlayButton(QPushButton* button);` objectName `kPlayButtonName`, `Heading(40, 900)`, minimum 300x76, pointing-hand cursor, text upper-cased, yellow glow `QGraphicsDropShadowEffect` (blur 28 → 54 on hover over 220 ms, colour alpha 110 → 170).
  - Classes in the .cpp only: `CheckerBackground` (cached pixmap per size and mode, rebuilt on `Notifier()->changed`), `TabSlider` (as in the spike).
- Checker drawing (exact): cell 28 px; square (ix+iy) even only; centre (cx, cy); `t = min(hypot(cx, cy) / (w*0.5), hypot(w-cx, h-cy) / (w*0.6))`; skip when t >= 1; side = 28*(1-t), centred in the cell.

- [ ] **Step 1: Write the failing tests** (`tests/test_launcher_chrome.cpp`, offscreen, Task 1 style installed):
  - `checkerCorners`: `Wrap` of an empty `QTabWidget`, resize 800x600, `grab()`: pixel (14,14) == `Square()`, pixel (400,300) == `Base()` (dark mode).
  - `sliderUnderSelectedTab`: tabs "A","B","C"; `setCurrentIndex(2)`; `QTest::qWait(400)`; the slider child's geometry centre x is inside `tabBar()->tabRect(2)` and its top is within 8 px of the tab's bottom.
  - `sliderFollowsScrolledTab`: 12 tabs named "Controllers", window 400 wide; `setCurrentIndex(11)`; wait 400 ms; same assertion as above with the current `tabRect(11)`.
  - `lightSwitchRemembered`: toggling the "Light mode" box sets `QSettings().value("theme_light")` to true and `Light()` true; toggling back sets false.
  - `newWidgetsFollowLightSwitch`: after `SetLight(true)`, a newly created `QWidget`'s `palette().color(QPalette::Window) == QColor("#ffffff")`.
  - `playButtonLook`: `MakePlayButton` on a "Play" button: `text() == "PLAY"`, `objectName() == "playButton"`, `minimumSize() == QSize(300, 76)`, `graphicsEffect()` is a `QGraphicsDropShadowEffect`.
- [ ] **Step 2: Run** `ninja -C launcher test_launcher_chrome` — Expected: build fails (no header).
- [ ] **Step 3: Implement `launcher_chrome.{h,cpp}`**; add "Light mode" to the i18n files (`make_ts.py` per README in `tools/i18n`).
- [ ] **Step 4: Run** `ctest -R "launcher_chrome|launcher_style" --output-on-failure` — Expected: PASS.
- [ ] **Step 5: Stage** the new files and the i18n changes.

### Task 3: Use it in the launcher; remove the spike

**Files:**
- Modify: `app/src/main.cpp` (replace `ThemeSpike::ApplyApp` with `LauncherStyle::Install(app)`, before `MainWindow` is built)
- Modify: `app/src/main_window.cpp`: central widget `LauncherChrome::Wrap(tabs)`; plugin tabs added later go through `AdoptPage`; `buildPlayTab` always uses the centred layout (Play button at the top centre, `status_label` centred under it, then the form; Play no longer in the bottom button row); delete every `ThemeSpike` branch, the theme-test window titles and the "Play does not start the game" guard; `play_button->setEnabled` back to `problems.isEmpty() && game not running`.
- Modify: `app/src/plugin_tab.cpp`: `StyleColorButton` sets the button palette (`Button` = colour, `ButtonText` = black/white by lightness) instead of a style sheet; the notice `QLabel` gets objectName `notice` and frame shape `StyledPanel`, and the style's `PE_Frame` draws that name as #ffcc00 at alpha 40 with a #ffcc00 edge (text in the normal text colour), instead of the fixed cream style sheet.
- Delete: `app/src/theme_spike.h`, `app/src/theme_spike.cpp` and their CMake entries.
- Test: existing `tests/test_plugin.cpp` still passes; add `colourButtonUsesPalette` there: after `StyleColorButton(b, "#2a6cff")`, `b->styleSheet().isEmpty()` and `b->palette().color(QPalette::Button) == QColor("#2a6cff")` (expose `StyleColorButton` in `plugin_tab.h` under a `PluginTabDetail` namespace for the test).

- [ ] **Step 1: Write the failing test** `colourButtonUsesPalette` in `tests/test_plugin.cpp`.
- [ ] **Step 2: Run** `ctest -R plugin` — Expected: FAIL (style sheet still set).
- [ ] **Step 3: Make the changes listed under Files.**
- [ ] **Step 4: Run** the full `ctest` — Expected: all tests pass (28 + 2 new suites).
- [ ] **Step 5: Measure start-up** with `KARTRECOMP_PLAIN_THEME=1` as the baseline. Run 5 times each: `KARTRECOMP_LAUNCHER_SHOT=Play=/tmp/x.png=0` with `XDG_*` on `local/exp/themespike`, offscreen, timed with `/usr/bin/time -f %e`. Expected: themed median minus plain median <= 0.05 s. If larger, profile (`perf record`) and fix before going on (font registration and the checker pixmap are the first suspects; both must stay lazy and cached).
- [ ] **Step 6: Stage** all changes, including the deletions (`git rm app/src/theme_spike.*`).

### Task 4: Every tab, both modes

**Files:**
- Modify: `app/src/launcher_style.cpp` and the page files that need it (`setup_page.cpp`, `storage_page.cpp`, `controller_mapper.cpp`, `mii_editor.cpp`, `multiplayer_page.cpp`, `achievements_page.cpp`, `plugins_page.cpp`, `emblem_preview.cpp`, `updater.cpp`) only where a screenshot shows a problem.

- [ ] **Step 1: Take screenshots** of every tab (Setup, Play, Storage, Graphics, Controllers, Mods, Plugins, Miis, Online play, Achievements, More: Tracks/Karts/Characters) in dark and light, at 820x600 and 1280x800, English and German (`LANGUAGE`/launcher language setting in the sandbox), offscreen with `KARTRECOMP_LAUNCHER_SHOT`; make one contact sheet per mode.
- [ ] **Step 2: List every problem** seen (unreadable text, leftover fixed colours, cut-off labels, controls drawn by Fusion that clash, missing hover) in a checklist in this file under "Task 4 findings".
- [ ] **Step 3: Fix each finding** in the style first; touch a page only for a colour it hard-codes.
- [ ] **Step 4: Re-take the screenshots** — Expected: every finding resolved; `ctest` passes.
- [ ] **Step 5: Stage.**

### Task 5: Credits, notes, hand-over

**Files:**
- Modify: `README.md` (credits: Saira by the Saira Project Authors, SIL OFL 1.1), `packaging/` (copy `app/fonts/Saira-OFL.txt` into the AppImage under `usr/share/doc/kartrecomp/` and into the Windows zip's licence folder, wherever the scripts already place licence files), `CLAUDE.md` (current-work note: new theme, files, test commands).
- [ ] **Step 1:** Make the edits; run `tests/test_release_contents.sh` on a fresh AppImage only if the user asks for one (they said no AppImage while experimenting).
- [ ] **Step 2:** Open the dev launcher for the user on the sandbox config (`KARTRECOMP_INSTALLED=1`, `XDG_*` = `local/exp/themespike`) in dark mode, and report what was checked and what was not.
- [ ] **Step 3: Stage.**

### Task 4 findings (screenshots: 11 tabs x dark/light x 820x600/1280x800 x English/German)
- [x] Spin boxes draw a second field inside themselves (their line edit got its own field; Miis tab Height/Build, Online play port). Fix: the style skips PE_PanelLineEdit inside a spin box too.
- [x] Light mode: the greyed-out Play pill is dark grey on white (heavy). Fix: light-mode disabled pill light grey (#d3d6dc..#c8ccd3).
- [x] The Play glow stays yellow while Play is greyed out. Fix: the glow follows the button's enabled state.
- Checked, fine: German labels fit at 1280x800 (all tabs visible) and scroll at 820x600; Setup error marks, Mods/Plugins selection, More tables and colour buttons, Achievements, Controllers mapper, Storage, Graphics; light-mode contrast of text and outlines.
