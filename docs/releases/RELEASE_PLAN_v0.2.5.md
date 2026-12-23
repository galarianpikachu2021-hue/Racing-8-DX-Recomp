# Release plan: v0.2.5 (full release after beta 6)

Written 2026-11-28. Nothing here is pushed or published until the user says so.

## What goes in (since beta 6, `main` 1bb936d)

Launcher (local branch `prtest`, 26 commits):
- 8 tabs, each setting in one place (Setup, Play, Storage, Graphics, Controllers, Mods, Miis, Online play); the Steam Deck profile is gone.
- Aspect ratio row: ultrawide (21:9 / 32:9 / match screen) and 16:10 (Steam Deck, Vert+), with the game's menu/HUD layouts made
  from the player's own UI files (`!!Ultrawide UI`).
- Online play: Off / Rooms / **Nextendo Network** (sign-in, presence, friend list, player name = Nextendo username).
- Output resolution, graphics quality and speed limit follow the in-game menu.
- PR #53: pipeline precompile at Setup (4.0.1 list only). PR #54: profile-guided game builds (used when a profile is present).

Engine (fork, uncommitted diffs; must be exported to `patches/suyu/` before the release):
- Native engine default on Windows; the emulated kernel and service modules deleted (both platforms).
- Online kart shadows fixed (`GrowImageLayers`).
- 16:10 view tuning points (slots 1/2) and the UI widening below 16:9.
- Nextendo services: nifm online, sfdnsres/nsd, account id token, ssl, friend list.
- Render thread work (TSC timers, streamed vertex uploads, descriptor cache), HDR per-flight descriptor sets, fast exclusives.
- Mii editor applet answered natively (a new save could stop at "Create a Mii"; found by the Windows session).
- Diagnostics: `KARTRECOMP_SAFE_FLOATS`, output-height log line, `KARTRECOMP_UBO_LATE_CHECK`, `KARTRECOMP_NO_UBO_SNAPSHOT`.

## State on 2026-12-01 (everything below is on local `prtest`; the user asked for a push to `main` when done)
- Engine patches re-exported (0004 folded into 0001/0002; 3 files) and checked against a clean checkout; **engine stamp a3f578ab43-abi6**
  (both places set). Release-candidate AppImage `local/b235/release-perf12` passes `tests/test_release_contents.sh` and the clean-machine
  `tests/acceptance-linux.sh` (Setup 201 s, 59.8 fps, nothing outside the fresh folders touched). 19 launcher tests pass.
- **Updater decision:** the 0.2.5 betas report version 0.2.5, so they will never be offered the final `v0.2.5` as newer. They need a tag
  greater than 0.2.5 (for example v0.2.5.1), or a note at the top of the beta release pages telling testers to update by hand. From this
  release on the launcher knows its own tag (`-DKARTRECOMP_RELEASE_TAG`, default `v<project version>`; use `BETA-0.2.5-7` style for betas).
- New in the launcher since the plan was written: update channel (releases only / releases and betas), data folder `system/`, Storage-tab
  import from Eden/yuzu/suyu/citron/sudachi, "Update CTGP DX data".

## Decisions for the user (before the build)

1. **PGO profile:** ship `game.profdata` per game version (~37 MB each, ~10-15% less main-thread CPU measured) or leave PGO as
   "used when present" with no profile shipped. A 3.0.4 profile does not exist yet (needs a recording run).
2. **3.0.4 pipeline list:** record one (a TAS pass over every cup, as for 4.0.1), or ship precompile for 4.0.1 only.
3. **Nextendo:** label it "experimental" in the launcher and notes (a race with other players is untested; friend-room joining may not
   work), and whether to wait for Nextendo's answer on the self-signed MK8 server key before release.
4. **Android:** the port is removed (patch 0003 and the branch were deleted 2026-12-02). (Was: drop it from this release or
   remove it.)
5. **Version and stamp:** "v0.2.5" final. A new engine stamp is unavoidable (engine code changed), so every player's Setup rebuilds
   the game once; say so at the top of the notes.

## Engineering steps (in order)

1. **Patches:** fold PR #53's 0004 into the export (or keep 0004 as its own patch, as the PR ships it), then re-export 0001-0003 from
   `local/suyu-fork` (deleted files appear as deletions in 0002) and check that all patches apply to a clean fork at 5949cab.
2. **Stamp:** `cat patches/suyu/*.patch | sha256sum | cut -c1-10` + `-abi6`; set it in BOTH places (ENGINE_VERSION file and the
   cmake cache), rebuild; `tests/test_release_contents.sh` checks they match.
3. **Branch:** `main` <- `prtest` (fast-forward is not possible because of the PR merges; a normal merge of `prtest` into `main`).
   Close PRs #53/#54 as merged when pushing.
4. **Test matrix** (isolated installs, `tirun.sh`), each with errors and fps reported:
   - Setup end to end on an empty data folder (4.0.1 and 3.0.4): build, test boot, precompile (4.0.1), PGO if shipped.
   - 1P race 4.0.1 / 3.0.4; full Grand Prix to the trophy (`gptas.py`); 2P and 4P split-screen; Time Trial.
   - 21:9, 32:9, 16:10 (UI and race); HDR; FSR 3 + frame generation.
   - CTGP DX on 3.0.4 (extra cups, music switch, speedometer).
   - Wireless Play with two instances (`wl2.py`); Nextendo: sign-in from a clean config, online menu, Friends page, sign-out.
   - New save from nothing (the Mii editor applet path).
   - Launcher ctest (16 tests), release contents test.
5. **Windows:** COOPERATE.md note with the release commit and stamp; the Windows session builds the zip and checks the same matrix
   (Setup, 1P, 4P, Wireless, Nextendo); copy to the USB drive for the user's own test.
6. **Notes:** `docs/releases/RELEASE_NOTES_v0.2.5.md` rewritten for everything since v0.2.4 (the 2026-11-15 draft plus betas 2-6 and the
   above), with Known issues: #43 (Squeaky Clean Sprint start on one NVIDIA PC), Nextendo limits, the rare menu-movie freeze.
7. **Publish (only when the user says):** tag `v0.2.5` on `main`, GitHub release with the AppImage, the Windows zip and both
   `.sha256`; check the hashes on the release page.

## Open bugs to look at before release
- Rare freeze at the start-up menu movies (seen in betas, not found yet).
- #43 Squeaky Clean Sprint (waiting for the reporter: driver, settings, `KARTRECOMP_SAFE_FLOATS=1` result).

## CPUs without AVX2 (issue #56, 2026-12-02)
- Setup compiles the game for the CPU it runs on: `-march=x86-64-v3` with AVX2/BMI2/FMA, else `x86-64-v2` (SSE4.2), else plain
  `x86-64` (`BuildRunner::TargetArch()`, `KARTRECOMP_TARGET_ARCH` forces one). The generated code's vector/FMA fast paths are guarded by
  the compiler's feature macros, so a lower level only drops them (same results, slower). Compiled one real unit at v2 and v3: both build.
- The engine is baseline x86-64 (+SSE4.1); its native-function FMA code now turns itself off at run time on a CPU without FMA.
- Not tested on a real non-AVX2 CPU (none here); the reporter of #56 was asked for their CPU. Stamp changes to a3f578ab43-abi6 (engine patch).

## RecompLauncher (issue #39, 2026-12-02)
`recomplauncher.json` (repo root, copied into the AppImage's root by `packaging/make-release-appimage.sh`) gives RecompLauncher Easy Setup: the player's base game,
update, prod.keys, firmware folder and optional DLC are passed to `AppRun setup --recomplauncher ...` (progress lines `progress 0.4 text`; "Already built" when the
same files were built for this engine; the player's files are hard-linked or copied, never moved) and the game starts with `AppRun play`. With
`RECOMPLAUNCHER_DATA` set, `AppRun` puts everything (data, config, cache) under it. Under `RECOMPLAUNCHER=1` the launcher does not update itself.
Checked against the schema (jsonschema); the whole flow was run by hand here, not through RecompLauncher itself (not installed).
