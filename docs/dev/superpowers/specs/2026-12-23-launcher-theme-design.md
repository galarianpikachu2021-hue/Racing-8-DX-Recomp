# Launcher theme: checkered flag (design)

Date: 2026-12-23. Status: approved by the user ("this will be the new launcher"; also: no spaghetti code, clean, fast on startup).

## Intent

The launcher is plain Qt and looks it. The user wants it to look like part of a racing game: a clean checkered-flag look inspired by
the game's own checker banners (squares that shrink as they fade), without using any game files. Two throwaway tests were built
and compared on the user's desktop; the user picked test 2 (a C++ style) and its light mode ("wow that looks clean, add that").

## Goals

- One look for the whole launcher, every tab and dialog, plugin tabs included, on Linux and Windows.
- Dark by default; a light mode where only the dark parts turn white and every accent stays.
- Feel: hover outlines that fade in and out quickly and follow a fast cursor cleanly; the yellow bar under the selected tab
  slides to a clicked tab with a small overshoot; the Play button big, yellow and in the middle of the Play tab, with a glow
  that grows on hover.

## Non-goals

- A Qt Quick/QML rewrite.
- New launcher features or a new tab layout (beyond the Play tab's centred button).
- Shorter texts: a separate project that comes right after this one.

## Anti-goals (a failure even if it technically works)

- Any game asset (pictures, fonts, textures) in the repo or a release.
- Hard-to-read text anywhere: light text on yellow, low contrast in light mode, cut-off labels in long languages (German).
- Glitchy hover: lagging outlines, flicker, outlines left behind when the cursor sweeps over many widgets.
- A slower or less stable launcher.

## Constraints

- Builds: the Linux AppImage (Qt 6.7.3) and the Windows zip (built by the Windows session from main).
- Screens: the Steam Deck (1280x800, also Game Mode) and ordinary desktops; the tab bar already scrolls when the tabs do not fit.
- Languages: the launcher has 11 translations (`tools/i18n`); the theme changes no text except "PLAY" written in capitals and the
  new "Light mode" label (one new string).
- Font: Saira (SIL Open Font License 1.1), shipped inside the launcher as a resource; `app/fonts/Saira-OFL.txt` ships with it and
  the README credits it. Body text stays the system font.
- Code that sets its own style sheet on a widget (colour buttons in plugin tabs, the plugin notice label, the Achievements page)
  must still look right.

## Approaches

1. **Style sheet plus three drawn pieces** (test 1). Quick, but hover outlines can only switch instantly, and per-widget style
   sheets in the plugin tabs clashed with it (the More tab broke). Rejected after the side-by-side test.
2. **A C++ style that draws every control** (test 2). Fading hovers, full control over selection, cell widgets and colour buttons.
   **Picked by the user.**
3. **Qt Quick (QML) rewrite.** Easy animation, but every tab rewritten and a large runtime added to both builds. Ruled out.

## What the user decided (as decided)

- Background: near-black base with a faint checker sweeping in from the top-left and bottom-right corners, the squares shrinking as
  they fade (style "B").
- Font: Saira for the title, the tabs and the Play button.
- Accent: one yellow (the game's banner yellow, #ffcc00).
- Tabs: clean, no frame; outline on hover (fading); sliding yellow selection bar.
- Play tab: the Play button big, centred, with the game's state written under it.
- Selection in lists and tables: yellow at 80% opacity with a yellow edge and dark text; dropdowns and buttons inside a selected
  row are drawn dark on it. Ticked checkboxes keep an outline so they never melt into a selected row.
- Colour picker buttons always show their own colour.
- Hovered rows in lists/tables: a faint tint over the whole row, no per-cell outline.
- Light mode: white base, light grey checker, dark text and outlines, accents unchanged.

## My calls (the user can correct these)

- The light-mode switch stays where the user saw it, at the top right of the window, and is remembered between runs
  (`QSettings` key `theme_light`).
- No "plain Qt" fallback in the UI. A developer switch `KARTRECOMP_PLAIN_THEME=1` keeps the old look for debugging only.
- Dialogs (message boxes, file pickers drawn by Qt, the emblem framing dialog, the controller mapper) follow the style through
  the application palette; the checker background is only behind the main window.
- No system "reduce motion" support for now (Qt has no portable query); the animations are short.

## Shape of the code (left to the builder within these lines)

- `app/src/launcher_style.{h,cpp}`: the style (from `theme_spike.cpp`'s `RaceStyle`), the checker background widget, the tab
  slider, the Play-button glow, the heading font. `theme_spike.*` and the style-sheet test are deleted.
- `main.cpp` applies the style at start; `MainWindow` wraps its tabs (title row with the light switch, checker background) and
  lays the Play tab out with the centred button (the spike's `if (ThemeSpike::Mode())` branches become the only path, minus the
  "Play does not start the game" guard).
- Fonts and the combo chevron image under `app/fonts/`, one resource.

## Left to the builder

- Polish of the tabs the spike did not look at closely: Setup (progress, build log), Storage, Graphics, Controllers (mapper
  widgets), Miis (preview frame), Online play, Achievements (its own styles), plugin pages, the updater dialog, tooltips.
- Light-mode contrast checks on each of those.
- Removing the now-unused per-widget colours that fight the theme (for example the plugin notice's fixed cream box, made to match).

## How it is checked

- Screenshots of every tab in both modes (`KARTRECOMP_LAUNCHER_SHOT=<tab>=<png>`, offscreen) at the default size and at 1280x800,
  in English and German, on a sandboxed config (never the user's own files).
- `ctest` (28 launcher tests) passes.
- The user tries it on their desktop (and later the Deck); the Windows session checks the Windows build.
