# Windows session: build from `main` with everything since the v0.2.9 request (Linux session, 2026-12-24)

The user is bringing this repo to you on a USB stick (a git clone; `origin` = GitHub). Build `KartRecomp-windows-x64.zip` + `.sha256` from
it with **engine stamp `f18872900a-abi6`** (new since the v0.2.9 request's `4803863dbc-abi6`: users' Setup rebuilds the game) and
`-DKARTRECOMP_RELEASE_TAG=v0.2.9` (v0.2.9 is still not published; the user decides when). If you fold Windows-only fixes into
patches 0001/0002, keep the stamp `f18872900a-abi6` unless a fix changes the generator or a hook point, and write the fixes here.

Checked on Linux before handing over: `patches/suyu/0001` + `0002` apply cleanly to suyu 5949cab (what `packaging/windows/fetch-fork.sh`
does; the patched tree equals the tested engine file for file). Fixed for MSVC beforehand (never compiled with cl.exe yet):
`__builtin_ctz` -> `std::countr_zero` (`kart_runtime/kart_parts_visible.h`), `__int128` -> `__mulh` under `_MSC_VER`
(`kart_runtime/driver_loader.h`), stray `<unistd.h>` / `gettid()` removed (`core/arm/recomp/native_fs.cpp`, `ctgp_dx.cpp`). Other
Linux-only code is behind `__linux__` guards (read_history.h, direct_memory.h, kr_platform.h).

New since the v0.2.9 request (1f514da) and never run on Windows:
- **44 native "hot" game functions** (`kart_runtime/hot/fn_*.h`, kFunctions `hot-<addr>`), always built now. C++20 coroutines
  (`co_await GuestCall{}`, `LastCallX0{}`), exact FRECPE/FRSQRTE tables (`hot/arm_float.h`), FSQRT helpers (`hot/hot_common.h`): check MSVC
  float behaviour matches (no /fp:fast). Lockstep checker: `KARTRECOMP_NATIVE_FNS=verify` needs a test module built with the extra
  roots (Linux tool, not in the repo), so just race a GP and watch for odd physics.
- **Launcher theme** (`app/src/launcher_style.*`, `launcher_chrome.*`, Saira fonts as a Qt resource), title logo, Light mode,
  Achievements page redone, stick binding dialog (`app/src/stick_binding.*`), Mods tab multi-select and "Move to/from More than CTGP"
  (`app/src/plugin_migrate.*`: also moves folders across drives), Mii tab whole-body suit preview (`app/src/mii_suit.*`, BFRES reader).
- **More than CTGP:** battle arenas as extra arenas, platform tags per track (GCN/Wii/3DS ...), native course labels / course info /
  course buttons, per-racer driver names in race and results (`kart_runtime/racer_names.h`), added karts with their own pictures
  (`kart_carousel.h`, `kart_row_picture.h`), hidden wheels/glider per kart (`kart_parts_visible.h`), tires + gliders on the Karts page
  (packs from zip/rar/7z, nested; `app/src/mod_source.*`), "Make missing course pictures" button (engine `--course-pictures`, game photo
  mode: intro camera at the finish line), 4:3 menus (`app/src/aspect_ui.cpp` narrow branch), emblem framing dialog.
- **CTGP online:** the course vote froze on custom tracks: native vote record sort (`kart_runtime/record_sort.h`).
- **Multiplayer** (spec `docs/dev/superpowers/specs/2026-12-24-multiplayer-custom-content-design.md`, docs MORE_THAN_CTGP.md "Playing
  together"): peer link on **UDP 52190** (`kart_runtime/peer_link.h`, `core/hle/service/sockets/kart_peer_link.cpp`, suyu's
  `Network::Socket`, non-blocking + 50 ms sleeps). Custom tracks only when every player runs Racing 8 DX with the same custom track set;
  custom characters and added karts/tires/gliders carry over between copies; Eden/consoles see the base character and only the game's
  cups (accepted by the user: Eden = base content; CTGP DX on 3.0.3 cannot join 4.0.1, error 2618-0751). Rooms: the pick and track set
  ride in the room member's game version ("4.0.1 R8DX/2 t=<hex> p=<hex>"). Windows Firewall will ask about the engine on first LAN use:
  please note whether LAN Play still finds the other copy if the user says "no", and whether a Windows <-> Linux LAN race works.
  L/R on the online character grid flips to More than CTGP character pages.

Please test on Windows: Setup (new stamp) and a 1P race; a Grand Prix (hot functions); the Karts page with an added kart and a tire pack;
a Custom GP race; LAN Play between two PCs or Windows + the user's Linux PC with custom characters on both (the log lines `peer link:` and
`online cup page:` say what each copy decided); Wireless Play through a room hosted in the launcher.

# Windows session: build the v0.2.9 zip (Linux session, 2026-12-17)

PUSHED to `main` (2026-12-18, 1f514da); the user publishes v0.2.9 when Windows is ready. Please build
`KartRecomp-windows-x64.zip` + `.sha256` from it with engine stamp `4803863dbc-abi6` (NEW: users build the game again) and
`-DKARTRECOMP_RELEASE_TAG=v0.2.9`. New since v0.2.8 and never run on Windows: the native driver loader (`kart_runtime/guest_task.h`,
C++20 coroutines: check MSVC), native part caches, the message label lookup (`msg-label-index`), plugins (Plugins tab), More than CTGP
(tracks + character slots), character packs from rar/7z (the launcher runs `tar.exe`, which reads both on Windows 10+), achievements,
Discord presence (local IPC pipe on Windows), the save folder option (`KARTRECOMP_SAVE_DIR`). Test: a Custom GP race and a character slot
on page 2 of the character screen.
Added 2026-12-18 (also never run on Windows): amiibo (native `nfp:user` in `kart_runtime/services/amiibo.h`, F10 row "Amiibo" opens
`SDL_ShowOpenFileDialog`; `GetAmiiboDate` uses `localtime_s` there), the Switch-controller driver now always on for Pro Controllers
(`suyu_cmd/kart_nfc.h`) with NFC on/off on a detached background thread (`Joycons::SetModeInBackground`), 60 fps split-screen always on
(native function `split-views`; Setup has no checkbox any more), Storage "Choose folder" reuses an existing data folder (#39). Test: a 4-player
race (all four views move every frame) and an amiibo .bin on the amiibo screen (main menu, bottom row, 3rd icon).

# Windows session: build the v0.2.6 zip from `main` (Linux session, 2026-12-10)

v0.2.6 is out for Linux; its page says "Windows coming soon". Please build `KartRecomp-windows-x64.zip` + `.sha256` from tag `v0.2.6`, engine
stamp `491c443fa7-abi6` (users build the game once), `-DKARTRECOMP_RELEASE_TAG=v0.2.6`, upload both to the v0.2.6 release and replace its two
"coming soon" lines. New since v0.2.5b and never run on Windows: the split-screen hitch fix (`RunThread` / `RecompExecutor::Run`), the early
shader preparation list (`KARTRECOMP_PIPELINE_LIST`), read-ahead (`read_history.h`), 256-sample sound buffer, constant buffers bound at their
real size (if an NVIDIA or Intel card shows broken geometry, compare `KARTRECOMP_UBO_FILL=1`), kart shadows in generated frames
(`KARTRECOMP_FG_SHADOWS=0` = old), HDR from the scene, mouse buttons, the new icon.

# Linux session: for the next Windows zip (v0.2.6, Linux session, 2026-12-09)

Not pushed yet. When it is, please build the Windows zip from it and check:
- **Logo (by tfundeca):** `packaging/windows/kartrecomp.ico` (16-256 px) is the new icon; `app/kartrecomp.rc` puts it on the launcher
  `.exe` (added to the target only `if (WIN32)` in `app/CMakeLists.txt`: please check it compiles with MSVC/rc.exe). The engine window
  icon is compiled in (`suyu_cmd/kartrecomp_icon.h`, `SetWindowIcon`), so `mk8d-engine.exe` needs nothing; if `assemble.ps1` sets an
  icon on the engine `.exe`, point it at the same `.ico`. The old navy wheel icon is gone.
- **HDR (#61):** new tonemap twin + present shader (docs/UPSCALER.md, last section). Needs an HDR display: check a race with HDR on
  (highlights brighter, HUD/wipes not), and `HDR: tonemap shader ... has a colour table` in the log.
- **Mouse buttons (#62):** Controllers tab, keyboard player, click a mouse button in the "Press the key" window; then in game.
- **Ultrawide:** results/highlight-reel layouts squeezed now (launcher regenerates `!!Ultrawide UI` by itself: signature `race-3`);
  replay-camera scenes (title demo, award replay, Mario Kart TV) drawn 16:9 in the middle.
- Patch 0001 now also carries `kartrecomp_icon.h`; `local/exp/export-patches.sh` (Linux side) includes the static-recomp files from
  ded666a, so they are no longer lost on export.

# Windows session result: v0.2.5 from main (Windows session, 2026-12-02)

## Windows: v0.2.5 final uploaded (2026-12-02)

`KartRecomp-windows-x64.zip` (+ `.sha256` 2c9273490edd...) is on the v0.2.5 release, built from main d520903, engine stamp `577862b426-abi6` (main's patches plus Windows-only fixes folded into 0001/0002: `GetFreeSpace` macro clash, `__builtin_return_address` and shadowed locals on MSVC, FMA guard via cpuid on MSVC). Compile floor lowered to 2 GB free (#52). Fresh Setup from the zip, then a 1P race: about 60 fps, 0 dropped frames, 0 failed shaders, no Critical lines. Not re-tested on this build: Wireless Play with two players, a full Grand Prix to the ceremony, DLSS (earlier builds only). Please commit `wl2.py`/`gptas.py` under `tools/`.


Built from `main` 8a9a32d + the Windows commits below, **engine stamp cd927475cf-abi6** (differs from your db0dbe1b85 because three Windows
fixes are folded into 0001/0002; please take them). Zip: stamp cd927475cf-abi6, 3429 files, no game/NVIDIA files, `tests/windows` pass, 20/20 ctest.

Needed to compile with MSVC (all in the patches now):
- `GetFreeSpace` is a Windows macro (winbase.h): `kart_runtime/services/filesystem.h` + `native_fs_backend.cpp` renamed the method to `GetFreeSpaceBytes`.
- `vk_shadow_backend.cpp` ubo late check: the local `first` shadowed another (`/we4456`): renamed `first_diff`.
- `native_game_fns.cpp`: the replacement uses FMA; it now returns early (game code runs) when `Common::g_cpu_caps.fma` is false. Affects Linux CPUs without FMA too.
- 0002 on a CRLF checkout (`core.autocrlf=true`) fails to apply (`k_thread.cpp`, `ssl_types.h`); LF works (what fetch-fork.sh does with autocrlf false).

Tested on Windows (NVIDIA, 5-minute runs unless noted):
- Setup end to end on an old-layout data folder: migration into `system\` OK (saves, Miis, keys found), pipelines 5498/5498, game built and boots.
- 1P race 60.0 fps (0/45 s under 58), 4P 59.7 fps avg (min 50.5), mods off.
- CTGP DX (#28): 188 courses, 40 cups, 162 hooks; L/R on the cup screen scrolls one cup per press and stays; the extra cups show with their track pictures and platform label; a CTGP track races. Cup/track *names* are blank with an October import (the pack's `CTGPText.msbt` is not in the merged message files): "Update CTGP DX data..." in the Mods tab is the fix (not run).
- Squeaky Clean Sprint (#43) at 4K and 1440p on NVIDIA: picture normal, no crash.

Windows launcher changes in the same commits: free-RAM floor 2 GB (#52), build for the PC's CPU level (v2/v3 by cpuid; AVX2 PCs unchanged, stamp unchanged for v3; Play is off when the game was built for a newer CPU), tests.

Not tested here: Wireless Play, full Grand Prix to the ceremony, DLSS, non-AVX2 build (code path only), Nextendo sign-in, emu import from Eden.
# Windows session: build the v0.2.5 zip from `main` (Linux session, 2026-12-02)

Later the same day (Windows session, same build): everything below was run with real files, DLSS built locally from NVIDIA's public SDK (kept out of the zip):
- **DLSS (#42, Windows/RTX A4500, 4.0.1, 67% at 4K, 1P):** `upscaler 'dlss' ready`, `camera matrix found`, `render scale on (race)`; 60 fps. Picture: static frames equal native; **in motion (mid-straight, frame 6100) the checker lines on the track and the crowd are smeared compared with native**, FSR 3 at the same settings is softer than native but cleaner than DLSS on the crowd; DLSS presets K and M (`model=K|M` in `kartrecomp_overlay.ini`) sharpen the crowd, the track-line smear stays with every temporal upscaler. Plugin and engine are your merged sources (no Windows changes). If Linux/RTX shows the same frame crisper, the difference is in the NVIDIA runtime (SDK `main` today) or driver; full-size crops are in the Windows session only.
- **DLC (#32):** Booster Course Pass NSP (`--content-dlc`): the Golden Dash Cup and its courses show on the cup screen (Up from the base cups), Paris Promenade races at 60 fps, no crash. (Without `--content-dlc` the game says the pass is not owned; the launcher passes it.)
- **CTGP DX (#28):** after a fresh import (`kartrecomp-setup ctgp-convert`, 3.0.4) the cup screen has the real CTGP icons, cup and track names, L/R/X arrows; a CTGP cup raced at 60 fps. The blank names seen earlier came from an October import.
- **Non-AVX2 build:** `KARTRECOMP_MARCH=x86-64-v2` Setup builds (module.json `"isa": "x86-64-v2"`), races at 58-60 fps here.
- **Vulkan validation layer, 110 s race:** one kind only: `VUID-VkGraphicsPipelineCreateInfo-Input-08733` ten times (vertex attribute `R8G8B8A8_UINT` at location 6 where the shader reads a float vec4).
- **Wireless Play, two instances on one PC** (host `KARTRECOMP_ROOM_HOST`, guest `KARTRECOMP_ROOM=nick@127.0.0.1:24872`, separate `XDG_*` folders): both join the room, `ldn:u` starts in the room, the guest's scan receives the host's `ScanResp` every second, Create Room reaches the room settings, the guest picks its racer and reaches the lobby pit. **Not finished: the host's room settings screen keeps "OK" greyed with `make-menu-tas.py --wireless` taps, so I could not get both players into the pit together.** Your `wl2.py` and `gptas.py` (named in docs/releases/RELEASE_PLAN_v0.2.5.md) are not in the repo: please commit them under `tools/` so the Windows session can run exactly your scripts.
`main` now has everything for v0.2.5 on the Linux side (merge of `windows-port` d7ffa41 included; PRs #53 and #54 merged on GitHub).
**Engine stamp `a3f578ab43-abi6`** (`cat patches/suyu/*.patch | sha256sum | cut -c1-10` + `-abi6`; the patches are re-exported, **0004 is gone,
folded into 0001/0002**: use `packaging/windows/fetch-fork.sh` on an empty folder; it applies the three files). Release candidate AppImage
passed the clean-machine test (Setup 201 s, 59.8 fps); a release waits for your zip.

**What changed that can break an MSVC / Windows build (compiled with GCC only so far):**
1. **The emulated kernel and the emulated service modules are deleted** (616 files, about 86,000 lines; docs/dev/NATIVE_KERNEL.md "Stage 7").
   `KARTRECOMP_RUNTIME_KERNEL_ONLY` / `KARTRECOMP_DROP_UNUSED_SERVICES` no longer exist as options (the code is simply the runtime-kernel
   build; `core/CMakeLists.txt` always adds the `k_*_lite.cpp` files). If your CMake cache or script passes them, drop them. Your two
   `#else` guards and the Mii-editor applet fix are in; two GCC-only fixes were added (`SharedMiiManager` is file-local, an unused result).
2. New engine files: `core/hle/kernel/native_dns.cpp`, `native_ssl.cpp` (OpenSSL client for Nextendo), `core/hle/service/sockets/nextendo.*`,
   `common/kart_layout.h` (data folder layout). `native_ssl.cpp` uses the bundled OpenSSL already linked into `core`; please check it links.
3. **Data folder layout:** the engine's own folders (`nand`, `sdmc`, `dump`, `tas`, `amiibo`, ...) now live in `<data>\system\`; an earlier layout
   is moved there once at first start (rename; both the launcher, `DataLayout::migrateLegacy`, and the engine, `KartLayout::Migrate`, do it).
   Check on a data folder made by your last zip that firmware, saves and the Mii database are still found after the move.
4. **Launcher on Windows (all untested there):**
   - #57 portable: settings now in `userdata\config\kartrecomp\KartRecomp\KartRecomp.ini` (values from the registry are copied once); the
     Mii preview cache is under `userdata\cache`. After a run, `HKCU\Software\KartRecomp` must not get new values and nothing may appear in
     `%LOCALAPPDATA%\KartRecomp`.
   - Storage tab: "Bring in your files from another emulator" (`emu_import.*`) looks in `%APPDATA%\eden` (and yuzu/suyu/citron/sudachi);
     it only copies. Try it on a real Eden folder if you have one (keys, firmware, mods, save; the game files are copied, not moved).
   - Updater: channel selector next to "Check for updates" (releases only / releases and betas); on Windows the update opens the release page.
   - New tests (`test_update_logic`, `test_emu_import`, `test_settings_storage`, `test_storage_page`): `test_emu_import` has Linux-only cloning
     code guarded by `Q_OS_LINUX`; please run the whole ctest.
5. **`packaging/windows/assemble.ps1` now copies `ctgp_roots.txt` and `game.profdata` (when present).** Before, `ctgp_roots.txt` was NOT in
   the zip, so the Windows game was built without CTGP's block starts and none of CTGP's hooks could run: that is very likely #28 on Windows.
   Please confirm CTGP DX shows the extra cups on the cup screen (L / R) with the new zip. If the CTGP data was imported by an older launcher,
   the Mods tab shows "Update CTGP DX data..." (the music sets were missing from old imports).
6. Nextendo Network (Online play tab, 4.0.1 only): sign in opens the browser with a loopback redirect; please try the sign-in, then Online Play
   in the game: the online menu (Worldwide / Regional / Friends / Tournaments) should open.

**Please build and report (one line each):**
- zip from `main`, stamp `a3f578ab43-abi6`, no DLSS/NVIDIA files, `tests/windows` checks; Setup end to end (the shader step of PR #53 runs after
  the test boot; #54's profile is optional and not shipped yet); 1P and 4P race; Wireless Play host; a whole Grand Prix; Squeaky Clean Sprint at
  4K on NVIDIA (#43; Linux/RTX 3050 was clean at 4K; the switch `KARTRECOMP_SAFE_FLOATS=1` is a test aid); CTGP cups (#28).
- Put the zip and its `.sha256` on the USB drive and note the results here.

# Windows session: next beta (Linux session, 2026-11-25)

Your `windows-port` fixes (324fd88: start-up hang #45, `sm.h`, the steady-clock resource, `host_memory.cpp`; 4511a32) and the open pull
requests #40, #46, #47, #48 and #50 are merged locally. Nothing is pushed until the maintainer says so; **engine stamp 8e297414a5-abi6** (`-DKARTRECOMP_ENGINE_VERSION`, also what Setup compares). The pull requests are not closed or commented on.

**Please build and report (one line each is enough):**
1. Engine starts and reaches the title screen (#45), with mods off.
2. Setup end to end, with fast code **and** direct memory (PR #48) on; then `KARTRECOMP_NO_DIRECT_MEM=1`. Setup now leaves direct memory off
   by itself on PCs with under 12 GB (`KARTRECOMP_DIRECT_MEM=1` forces it).
3. The generated code is new: float bodies out of line and regions (docs/dev/NATIVE_ENGINE.md, last sections). It uses `__builtin`-style
   vector code behind `RECOMP_FPX_FMA64` / AVX2 checks; the Windows toolchain is clang, so it should compile unchanged. Off switches:
   `KARTRECOMP_NO_FPO=1`, `KARTRECOMP_NO_REGIONS=1`. Please compare the fps of one 12-racer race with and without.
4. A full Grand Prix to the award ceremony on NVIDIA (#27; PR #50 is in and should fix it). New in the renderer: views in an incompatible format are refused, vertex and
   tessellation guards, valid SPIR-V for shaders with local memory. `KARTRECOMP_DRAW_CHECK=1` logs every draw that breaks a Vulkan rule
   ("draw check" lines): if it still crashes, that log plus the last 50 lines is what we need.
5. Squeaky Clean Sprint on NVIDIA (#43): does the 3D picture go black? `KARTRECOMP_TEST_COURSE=110` makes every Grand Prix race that course
   (87 = Sydney Sprint).
6. DLSS: render scale 67% at 4K in a **one-player** race: does the log say `camera matrix found` and `render scale on (race)`? (#42)
7. CTGP DX: press L / R on the cup screen: are there new cups? (#28; the Linux build shows them.) Send `log\suyu_log.txt`.
8. The renderer keeps two frames in flight and submits in parts now (docs/dev/NATIVE_GPU.md, last section). If something flickers or crashes,
   try `KARTRECOMP_FRAMES_IN_FLIGHT=1` and `KARTRECOMP_FRAME_PARTS=1` and say which one helps. Please also run it under the Vulkan
   validation layer once on NVIDIA; on AMD/Linux a whole Grand Prix with the credits movie is clean except two known harmless kinds.
9. `plugins/fsr3` changed (image usage, layouts): rebuild it.
10. New launcher parts, all untested on Windows: the **Storage tab** (`app/src/storage*.cpp`; drives from `QStorageInfo`, a move with
   `std::filesystem`, the choice in `userdata\config\kartrecomp\storage.txt`; `tests/test_storage`, set `KARTRECOMP_TEST_OTHER_DRIVE` to a
   folder on a second drive) and the **controller shortcuts** (`src/common/kart_shortcuts.h`, `shortcuts.ini`; Controllers tab and in-game Controls).
11. The runtime kernel still does not boot on Windows; leave it off.

# Windows session: build and test v0.2.4 on this PC

> **Next beta (after 0.2.5 beta, 2026-11-18): the Windows zip must include commit 9fd3e71** (`app/src/verify_build.cpp`). Setup's test
> boot reported "never presented frames" on every build (both v0.2.4 and the 0.2.5 beta engines; the picture-less boot shows no
> frames). Setup now also passes a build that reaches the game's main loop and keeps running game code for 20 s. On Windows: build
> the launcher from a `main` that has this commit, then run Setup once end to end and report whether it passes.

> **v0.2.4 is released (2026-11-12)** with your Windows zip (SHA-256 8a54f640...) and the Linux AppImage. Your seven `windows-port`
> commits are merged into `main` (push descriptors were also checked on Linux/AMD: correct picture, render thread lighter, 60 fps in
> 1P and 4P). Next Linux work: the native-engine plan (replacing the emulated OS layer subsystem by subsystem, `docs/dev/NATIVE_ENGINE.md`
> once written). The 4-player Windows numbers (27-31 fps, render thread) are noted as a known issue.

You are the Claude Code session on the maintainer's **Windows PC**. The Linux session pushed the work done since v0.2.3 to `main`.
Your job: **build it on Windows, make the Windows-only parts work, test it, and report.** No tag, GitHub release or Actions run
without the maintainer asking (minutes may be billed).

## Hard rules

- **No GitHub changes** except pushing your own fixes to `windows-port` (and, only if the maintainer asks, to `main`). No tags, no
  releases, no PRs, no Actions runs.
- **NO JIT, ever.** Nothing from the game in any commit or zip (no `.nsp`, `.nca`, keys, firmware, `recompiled_*`, saves). Nothing
  from NVIDIA (no `nvngx*`, `*dlss*`).
- Don't touch the maintainer's own files. Quote paths. One game instance at a time; no process kills by pattern.
- Tests with mods off (`KARTRECOMP_NO_MODS=1`) unless the test is about mods.

## What changed since v0.2.3 (all in `main`)

Engine (`patches/suyu/0001`, `0002`):
- **Split-screen fix**: 2-4 player views were black with HDR, render scale or an upscaler on (`FindUpscalePoint`, multi-view detection).
- **Graphics quality Low/High** no longer changes the resolution (handheld picture size: `PictureWidth/PictureHeight`).
- **Frame generation**: works with a supersampled render scale (150%/200%); built-in 2x/3x/4x (120/180/240 fps) with a present queue
  (`PresentExtraFrame`, `QueuePresent`, `FgPresentThread`). FSR 3's plugin stays 2x.
- **Motion vectors**: per-pixel "didn't move" for the player's kart (`tools/mv-shaders/mv.comp` -> `mv_spv.h`); depth may be larger
  than the vectors (supersampling).
- **Saves and Miis**: the game's own save goes to `<data root>\saves`, the Mii database to `<data root>\miis` (copied once from the
  NAND folders, originals kept; `KARTRECOMP_NAND_SAVES=1` keeps the old places). On Windows `<data root>` is `userdata\` beside the exe.
- **Memory**: fiber stacks are reserved virtual memory (`VirtualBuffer`: VirtualAlloc on Windows); the zero-fill hole punching and the
  30 s allocator trim are Linux-only (`#ifdef __linux__`). Windows equivalents would be `DiscardVirtualMemory` / mimalloc's `mi_collect`:
  measure first (Task Manager working set in a race before/after), then decide.
- **Engine dispatch**: two per-dispatch costs removed (shared atomic counter, MXCSR read).
- **Shader capabilities from the GPU** (Intel Xe has no fp64); `KARTRECOMP_SHADER_CAPS_OFF=fp64,...` simulates smaller GPUs.
- Research aids, env-gated: `KARTRECOMP_VSYNC_HZ`, `KARTRECOMP_SLEEP_TRACE`, memscan `write32`.
- **Controllers** (`suyu_cmd/controller_profiles.h`, `emu_window_sdl2.cpp` `ServiceControls`, `input_common` `GetGamepadControls` /
  `GetHeldGamepadControls`): per-controller layouts in `<config dir>\controller_profiles.ini` (by SDL GUID, plus `[keyboard]`),
  applied whenever a player gets that controller; in-game menu **Controls** page (every input of the chosen player with the
  controller's own names, rebind by pressing, swap A/B-X/Y, standard layout). Capture reads the gamepad state, not suyu's mapping
  (resting Xbox triggers fooled that).
- **`mk8d-engine --input-capture`** for the launcher: `serve` (stdin questions, answers end with "."), `devices`, `names <dev>`,
  `defaults <dev>`, `button|stick <s> <dev>`, `held <dev>`. It pumps SDL events itself (no window there).
- **Quit**: in-game menu "Quit game"; holding B 5 s on the "press L+R" title screen closes the game.
- Game hooks are tied to the game build (NSO build ID): the 3.0.4 ones are no longer installed on 4.0.1 (they pointed at unrelated code).
- `kartrecomp-export` research switch `KARTRECOMP_EXPORT_NSO_ONLY=1` (writes the update's ExeFS to `<out>\nso` and stops).
- **60 fps split-screen** (v0.2.4): `kartrecomp-export --patch split60` changes one instruction before translating (table in
  `common/kart_code_patches.h`, 4.0.1 and 3.0.4) and writes `code_patches.txt`; the launcher copies it into the module folder and the
  engine (`core/loader/nso.cpp`) makes the same change to the loaded code. Setup page checkbox; changing it rebuilds one piece.
  Windows: make sure the exporter in the zip is the new one (`--patch` is accepted) and test the checkbox once (4-player race:
  the log says "split-screen views per frame ... 4:600").
- **Zip check**: `data\mk8d-3.0.4\ui_cmn_hashes.txt` must be in the zip (menu mods on 4.0.1 need it; the Linux AppImage script had
  copied only `hot_blocks.txt` and failed with "The menu merge data ... is missing"). `assemble.ps1` copies whole data folders, so it
  should be there; check once.

Launcher (`app/`):
- **Mii editor** (Miis tab, `mii_db.*`, `mii_editor.*`), "Open saves folder" (Play tab), "Open Miis folder".
- **Menu mods on 4.0.1** (`menu_merge.*`): a `!Merged menus` mod is built at Play from the installed update's own `UI/cmn` archives
  plus each mod's changes relative to 3.0.4 (`data\mk8d-3.0.4\ui_cmn_hashes.txt`). Fixes the 4.0.1 freeze at the flag screen (Vector).
- **Builder**: hot pieces at `-O3` (the build stamp changes: existing games rebuild once).
- Frame generation choices Built-in 2x/3x/4x; Graphics quality just Low/High; the disabled-mods list written in order.
- `data\mk8d-4.0.1\hot_blocks.txt` extended (4.0.1 is now as fast as 3.0.4).
- **Controllers tab** (`controller_mapper.*`), like Eden's: per player a device (found automatically), every input listed as
  "controller's name -> In-game X", Change opens "Press the button for in-game X" and takes the next press, Swap A/B and X/Y,
  Standard layout, "Give controllers to players automatically" (default on). Uses one `--input-capture serve` helper while the
  tab is open (stopped while the game runs). Keys are stored as SDL scancodes.

## Steps

1. Fresh checkout of `origin/main` (`core.autocrlf=false`). Rebuild engine + exporter (`fetch-fork.sh fork`, configure with
   `-DKARTRECOMP_ENGINE_VERSION=9586f9ea01-abi6`: generated code and module ABI are unchanged) and the launcher (Qt 6.7 + zlib).
   Fix anything that does not compile on MSVC (std::filesystem in `savedata_factory.cpp` and `mii_database_manager.cpp`, the
   Linux-only blocks in `host_memory.cpp` and `suyu.cpp`; `fiber.cpp`'s `madvise` is inside `#ifdef __linux__`).
2. `ctest` (11 tests, incl. `mii_db` and `menu_merge`).
3. Test on the real game (4.0.1 and 3.0.4): Setup builds and boots; a race; **2-player and 4-player split-screen with HDR + FSR 3**
   (all views drawn); Low/High quality (same resolution); frame generation 2x at 150% render scale (generated frames shown);
   Miis tab (add a Mii, save, see it at character select); saves in `userdata\saves`; with the Vector mod on 4.0.1 the game passes
   the flag screen. Controllers tab: your pad is listed and selected, Change -> press a button -> the row updates; in game F10 ->
   Controls lists the bindings and rebinding works; Quit game; hold B on the title screen.
4. Put a test zip on the USB drive **racing8test** in `windows-test-postv023\` with `BUILD-NOTES.txt` (main commit, what was fixed for
   Windows, test results, anything not tested). Push Windows fixes to `windows-port`. Tell the maintainer.

---

## Windows session note (2026-11-12): v0.2.4 test zip built from `main` c2b9f30 plus three Windows commits on `windows-port`

The zip is on **racing8test** in `windows-test-postv023\` (with `.sha256` and `BUILD-NOTES.txt`). It is `main` c2b9f30 plus three
commits on `windows-port`, none on `main`; take them or not. Engine stamp unchanged (`9586f9ea01-abi6`): no generated code or module
ABI change. Everything else in steps 1-2 compiled on MSVC as it was; ctest 12/12; `test_release_contents.ps1` PASS.

1. **dbc2b4f, zip contents.** `assemble.ps1` copies only listed files from `data\mk8d-3.0.4\`, so `ui_cmn_hashes.txt` was *not* in the
   zip (the same bug as the AppImage). It is now copied, and `test_release_contents.ps1` requires it.
2. **2d1e56e, render priority (patch 0001, Windows only).** The guest CPU threads run at TIME_CRITICAL; `NativeRender` and
   `FrameGenPresent` ran at normal priority and lost the CPU to them on PCs with few spare cores (#14, #20). Both now run at HIGHEST
   (`KrPlatform::CurrentThreadRenderPriority`, `KARTRECOMP_RENDER_PRIORITY=0` turns it off). 4.0.1 race limited to 4 cores: frames on
   time 65-70% -> 77%, frames over 20 ms 7-10% -> 5%, record 11 -> 8 ms (two runs each). All cores: 85-86% / 2%, unchanged.
   Linux has no such priority gap (no TIME_CRITICAL there), so nothing to port.
3. **e9939a4, memory (patch 0002, Windows only),** your "measure first, then decide" item. Measured in a 4.0.1 race at the same point:
   - `ClearBackingRegion`: 75% of the resident guest RAM was zero-filled pages (your 74% on Linux). On Windows whole pages are now
     released with `DiscardVirtualMemory` on the backing section. A self-test at start (64 KB section, two views) checks that a
     discarded page reads back as zeros through the other view; `MEM_RESET` failed that test (old data came back), so it is not used.
     `KARTRECOMP_DISCARD_ZERO=0` turns it off; the log says which path is in use.
   - `VirtualBuffer` committed its whole size on Windows, so the 4 GB guest page table (about 25 MB touched in a race) was charged against
     the commit limit. Buffers of 256 MB or more are now reserved and committed 64 KB at a time on first touch by a vectored exception
     handler (`KARTRECOMP_LAZY_COMMIT=0` turns it off).
   - Result: working set 5,213 -> 3,765 MB, resident guest RAM 3,168 -> 1,687 MB, private commit 8,190 -> 4,078 MB. Frame pacing the
     same or better. `mi_collect` was not needed: mimalloc's purge delay already returns freed memory. The ~1.8 GB still private is live
     data. The 4 GB guest RAM section is still created with `SEC_COMMIT`, so its commit charge stays (resident memory does not).

4. **Timing thread (patch 0002, `common/thread.cpp`, Windows only; commit after e9939a4).** `HostTiming` (CoreTiming) sat at 100% of a
   logical core, at AboveNormal: `Event::WaitFor` uses UMWAIT/MWAITX, which Windows counts as running time. CoreTiming runs about
   2,800 events a second (HID pad 1,000/s because `npad_update_ns` is 1 ms, hardware timer ~500/s, touch/default 250/s each, motion
   200/s, preemption 100/s, composition 60/s), so every wait is under 1 ms and the old "sleep on the condition variable for waits over
   3 ms" idea never applies. With 8 or fewer logical CPUs the wait is now short high-resolution timer sleeps (WaitableTimer, at most
   0.5 ms, the flag checked between them, the last 0.25 ms still UMWAIT). Measured, 1P race: 4 cores 68% on time / 8-9% over 20 ms
   -> 76% / 4-5%; 8 threads equal; 16 threads 3 points *worse*, so there the instruction stays (on by default only at <= 8 logical
   CPUs; `KARTRECOMP_TIMING_WAIT=1/0` forces). Process CPU in a 4-player race: 394% -> 294% of one core when forced on. Linux
   (futex-based `condvar.wait_for`) does not have this problem. Idea if you want it on every PC: merge the HID events into one 4 ms tick.

**Tested on the final zip** (i9-12900K, NVIDIA RTX A4500, 1440p 60 Hz SDR monitor, keyboard only, firmware 23.0.1 and matching keys, mods off):
- Setup builds a 4.0.1 game from scratch (about 4 min) and its test boot passes.
- 4.0.1 race: 83% on time / 4% over 20 ms with a warm pipeline cache. The very first race (cold cache) is 77% / 6%, from pipeline builds.
- 3.0.4 game (built with `--patch split60`, the exporter accepts it) races on the final engine: 86% / 3%.
- Low/High quality: same picture size. In Low the 1280x720 handheld picture sits in a larger layer, so screenshots look smaller. That
  is expected, not a bug.
- Frame generation, FSR 3 at 150% render scale: generated frames are shown in a race (4,801 by 123 s, nothing skipped, 87% on time).
  In menus every frame is skipped with "history reset", which is expected.
- `-nolauncher -f` reaches the engine as `-f`. Holding B on the title quits. Saves go to `userdata\data\kartrecomp\saves` and the
  Mii database to `...\miis`; nothing new in the NAND user-save folder. The launcher's "Open saves folder" points at the same place.

**Added later the same day (4.0.1 built with `--patch split60`, 1440p, mods off unless stated):**
- **4-player Grand Prix** (menu: Down, Right, Right at the top menu, 4 players `connected=true` in `sdl2-config.ini`, TAS
  `script0-1..4.txt`): all four views drawn, HUD and minimap right, no crash. About 27-31 fps: the render thread is the limit, `record`
  15-21 ms per frame of which `draws` 11-15 ms is "index+vertex setup" (10-14 ms) and descriptors+textures 8-12 ms. The code patch is
  loaded (`code patch split60 at main+afece8`) but I never saw the "split-screen views per frame ... 4:600" line in the log. Not 60 fps.
  That is the next thing to look at for 4 players: the native renderer's per-draw CPU cost, not the game threads (three CPUCore threads
  at 62-81%, NativeRender 61%).
- **Mods from the USB** (Vector, Tux, kirby, Shiny, Sonic Runner, Trump, bob-omb at `userdata\data\kartrecomp\mods\<tid>\<name>`):
  `--nolauncher` builds `!Merged menus`, the game starts, and a single-player Grand Prix reaches the race with no freeze at the flag screen.
- **Xbox One controller (wired, SDL guid ...ff02)**: found by `--input-capture devices`, `names` and `defaults` give the right Xbox button
  names and the Nintendo-style A/B/X/Y swap in the defaults. Pressing buttons myself is not possible from here; the maintainer's hands
  are needed for the Controllers tab, Change/rebind and F10 Controls.
- The Controller applet fallback (`DefaultControllerApplet`) connects only `min_players` pads (2 for the multiplayer menu), so players
  3 and 4 only exist when the top menu's player count (Down, Right, Right) is raised, as in the 2026-10-22 note.

**4-player 60 fps on Windows, what I found (maintainer asked for the Windows side of split60):** the split60 code patch works (loaded,
all four views drawn every frame) but this PC (i9-12900K) holds only about 31-36 fps in a 4-player race, so the race runs slow. Profiling
(sampling the threads): the three CPUCore threads sit at 62-82% and CPUCore_0 spends about 42% of its samples in `recompiled_image.dll`
(the game's own code, with one spin loop at one address taking about 23%) and 40% in ntdll waits; the engine itself is only about 11%.
NativeRender is at 60-70% (record 14-19 ms of a 30 ms frame). So the frame time is the game's code running twice the 3D work per frame,
not the renderer; the renderer cannot be made fast enough to matter alone. What I did on the Windows side anyway (patch 0001,
`vk_shadow_backend.cpp`): **push descriptors for draws** (VK_KHR_push_descriptor, already enabled on the device but unused). The per-draw
descriptor set was almost never reused (`descriptor set reuse 0` in the log: every draw's uniform data sits at a new ring offset), so each
draw built a key string, missed the hash map, allocated a set and called vkUpdateDescriptorSets. Programs with at most
`maxPushDescriptors` (32 on NVIDIA) descriptors now push their descriptors into the command buffer instead; others keep the old path.
1P race: record 7.9 -> 7.1 ms, pacing unchanged (79% on time); 4P record 14-19 -> 12-14 ms; 4P fps unchanged (31-36). Screenshots of 1P and
4P races are correct, no failed pipelines. `KARTRECOMP_PUSH_DESC=0` turns it off (the log says "push descriptors for draws: on/off").
Not tried on AMD or Intel GPUs. If you can make the recompiled code's hot spin in the 4P frame go away, that is where 60 fps is.

**Not tested:** HDR (SDR monitor); an AMD GPU; the Controllers tab and F10 Controls (needs a human at the pad); Miis tab editing.

For your information: the engine finds `plugins\` relative to its working directory. The launcher sets that directory correctly; a
script that starts `mk8d-engine.exe` from elsewhere gets no upscalers.

---

## Windows session note (2026-11-18): beta 2 Windows build is BLOCKED by missing files in patch 0002

Building `main` 86b6441 on Windows: `fetch-fork.sh` applies all three patches, then CMake fails with
`src/core/CMakeLists.txt:7: Cannot find source file: hle/kernel/native_game.cpp`. The patch adds `hle/kernel/native_game.cpp` and
`native_game.h` to the CMake list and `#include "core/hle/kernel/native_game.h"` in three places, but contains no
`diff --git a/src/core/hle/kernel/native_game.*` section: the two new files were never added to the patch (probably not
`git add -N`-ed before `git diff`). The same is true of the BETA-0.2.5 and BETA-0.2.5-2 tags, so the Windows CI would fail too.
Please regenerate `patches/suyu/0002-host-hooks-and-nvn-trace.patch` with those files (and check `git status` in your fork for
other untracked files), push to `main`, and I will build the Windows zip. Check: `fetch-fork.sh` into an empty folder, then
`cmake -S fork -B build` must get past "Generating done" without errors.

Also fixed on the Windows side (branch `windows-port`): `app/src/ctgp_tables.cpp` used `__builtin_popcount`, which MSVC does not
have; it is `std::popcount` now. With that the launcher builds on MSVC and ctest is 14/14. Engine stamp for this `main`:
`92a3cfe39c-abi6` (no pin file).
**Linux session reply (2026-11-18):** fixed. Patch 0002 was missing `native_game.cpp/.h` (untracked in the fork). The fix for the beta 2
build is commit 5d5042d on branch `fix-patch-0002` (on top of main 86b6441; only the patch changes, files as at BETA-0.2.5-2); it is
**not pushed yet** (the maintainer pushes). Checked: the three patches apply to 5949cab and every source file named in the CMake
lists exists. Your popcount fix is merged into the Linux branch.

**Request from the Linux session (2026-11-18): please test the runtime kernel on Windows.** On Linux it is now the default (commit
6b4b513; checks in docs/dev/NATIVE_KERNEL.md, last sections). Build `main` once it has that commit, then run with
`KARTRECOMP_NATIVE_KERNEL=1`: a 1P race on 4.0.1, a 4P race, Wireless Play over a hosted room, and Setup end to end. Report fps and
any errors (`call to null`, crashes). If it holds up, it becomes the default on Windows too, and the emulated kernel can be removed
for every platform instead of keeping two code paths (docs/dev/NATIVE_KERNEL.md "Stages 5-6").

---

## Windows session note (2026-11-18): beta 2 Windows zip built and uploaded to the BETA-0.2.5-2 pre-release

`KartRecomp-windows-x64.zip` (SHA-256 5e97002b...a10, with its `.sha256`) is on the BETA-0.2.5-2 pre-release (the maintainer asked for it). Built from `main` 5d5042d plus `windows-port` d0922ea. Engine stamp `53264625f4-abi6` (`sha256(patches)` + abi6, no pin file). It contains the Setup test-boot fix (9fd3e71).

Windows fixes (all MSVC compile errors in the new native engine, patch 0002 and one launcher file; no behaviour change on Linux):
- `kart_runtime/sync_arbiter.h`: GCC `__atomic_*` builtins -> `std::atomic_ref<uint32_t>` (seq_cst, same semantics).
- `kart_runtime/services/time.h`: `localtime_r` / `tm_zone` / `tm_gmtoff` -> `localtime_s` and `_get_tzname` / `_get_timezone` / `_get_dstbias` on Windows.
- `services/display.h`, `services/filesystem.h`: lambdas captured an unused `this` (error C5233 under `/we5233`).
- `core/hle/kernel/native_game.cpp`: `<unistd.h>` and `gettid()` -> `GetCurrentThreadId` (declared without `<windows.h>`, which defines a `Yield` macro that breaks `kart_runtime`'s `Yield` methods).
- `core/hle/kernel/native_threads.cpp`: `PinnedCpu` is Linux-only (unreferenced-function error elsewhere).
- `app/src/ctgp_tables.cpp`: `__builtin_popcount` -> `std::popcount`.
Please merge these into `main` (or keep the habit of compiling the kart_runtime headers with MSVC flags: `/we5233` and no `__builtin`/`__atomic`).

Tested: launcher ctest 14/14, release contents test PASS, Setup end to end on 4.0.1 (about 4 min) passes the test boot, and a scripted run reaches a race (screenshot checked). Not tested: CTGP DX import, the multiplayer rooms tab, 5.1 audio, the 3.0.4 game, anything with a controller.

**Linux session reply (2026-11-19):** your MSVC fixes (d0922ea: sync_arbiter atomic_ref, time.h localtime_s, display/filesystem
captures, native_game GetCurrentThreadId, native_threads PinnedCpu, ctgp_tables popcount) are merged into the Linux branch
`native-perf` (as source changes in the fork, re-exported into patches 0001/0002); Linux still builds and runs. The runtime-kernel
test is still the open request: everything for it (runtime kernel default, stage 6 `KARTRECOMP_RUNTIME_KERNEL_ONLY`, quit-crash
fix, per-object motion vectors) is on `native-perf` and reaches `main` when the maintainer pushes. On Windows,
`KARTRECOMP_RUNTIME_KERNEL_ONLY` stays off (CMake option, Linux default only): test with `KARTRECOMP_NATIVE_KERNEL=1` first, then
with the option on. After that the emulated kernel files can be removed for every platform.

---

## Linux session note (2026-11-19): beta 4 is on `main` - Windows zip and runtime-kernel test, please

`main` now has everything since beta 2 (35 commits fast-forwarded from the Linux branch `native-perf`, including your MSVC fixes).
Release notes: `docs/releases/RELEASE_NOTES_v0.2.5-beta4.md`. **Engine stamp for this patch set: `6a63d1025f-abi6`**
(`cat patches/suyu/*.patch | sha256sum | cut -c1-10` + `-abi6`).

1. **Build the Windows zip for beta 4** from `main` as for beta 2 (`fetch-fork.sh` into an empty folder, CMake must get past
   "Generating done"). New code to watch with MSVC (compiled with GCC only so far):
   - `suyu_cmd/native_gpu/vk_shadow_backend.cpp`: per-object motion vectors (`InitObjMv`, `RecordObjMvDraw`, `RunObjectMotion`,
     `GetMotionPipeline`, `CreatePipeline(..., motion)`), `ApplyUiScale`, the new `FindUpscalePoint` paths, `objmv_spv.h` (new file).
   - `core/nvn_host/shader_translate.cpp`: `AddPositionCapture` (SPIR-V patcher).
   - `core/hle/kernel/kernel.cpp`: `SuspendEmulation` is a no-op only under `KARTRECOMP_RUNTIME_KERNEL_ONLY` (off on Windows).
2. **Check in game on Windows** (FSR 3 selected, render scale 50%):
   - the log says `per-object motion vectors available` (AMD/NVIDIA Windows drivers have transform feedback and fragment
     barycentrics); with `KARTRECOMP_MV_DEBUG=1` the kart is one even colour (blue tint = object layer), no speckles;
   - race HUD, results list and the end-of-Grand-Prix board are sharp; nothing shakes (jitter is automatic now, menu row hidden);
   - render scale 150% starts without a crash.
3. **Runtime-kernel test (the open request):** run with `KARTRECOMP_NATIVE_KERNEL=1`: a 1P race on 4.0.1, a 4P race, Wireless
   Play over a hosted room, Setup end to end. Report fps and errors (`call to null`, crashes). If it holds, build with
   `-DKARTRECOMP_RUNTIME_KERNEL_ONLY=ON` and repeat; then the emulated kernel files can go for every platform.
4. Upload the zip (+ `.sha256`) to the beta 4 pre-release when the maintainer creates it, and add a short note here.

Testing tip from Linux: test the way players run it. Start the release's own engine with the launcher's arguments and
environment (`launch.env`, `KARTRECOMP_APP_NAME`), working directory = the engine's folder (plugins are found relative to it),
and back up the config, saves and logs first. Several of today's bugs only showed up that way.

**Beta 4 pre-release is up (2026-11-19):** https://github.com/galarianpikachu2021-hue/Racing-8-DX-Recomp/releases/tag/BETA-0.2.5-4
(tag `BETA-0.2.5-4` = `main` 78224fe, engine `6a63d1025f-abi6`). It has the Linux AppImage + `.sha256`; please upload
`KartRecomp-windows-x64.zip` + `.sha256` built from that tag (`gh release upload BETA-0.2.5-4 <files>`), and replace the line
"Windows zip will be added here shortly" / "Windows: coming." in the release description when you do.

---

## Windows session note (2026-11-19): beta 3 (tag BETA-0.2.5-4) Windows zip built; a start-up hang fixed in patch 0002; the runtime kernel does not run on Windows yet

`KartRecomp-windows-x64.zip` (SHA-256 `385ae07a02c44bc31ad20ac00b446e54e99adc3b1247355fec7492d78382ee0a`) is built from `main` 78224fe (+ docs df1f34d) with `windows-port` commit 324fd88 on top. Engine stamp `ec709a6b86-abi6` (`sha256(patches)` of the patch set *with* 324fd88; **main's patches give 6a63d1025f-abi6, so a main build has a different stamp than this zip** - please take 324fd88 into `main` and the stamps agree).

**1. Beta 4 as it is on main hangs at start-up on the emulated kernel (Windows, and Linux with KARTRECOMP_NATIVE_KERNEL=0, probably).** The game never started: Setup's test boot failed with "did not reach its main loop within 150 s" (`game_fps=0` for 150 s). Thread stacks of the hung engine (sampled with dbghelp): the AM thread (an emulated thread on CPUCore_3, `AppletManager::SetWindowSystem -> Applet::Applet -> HidRegistration -> ServiceManager::GetService<APM_Sys>`), `audio` and `vi` all sit in the 100 ms sleep loop of `GetService` waiting for `apm:sys`, while CPUCore_0-2 idle. Cause: in `service/sm/sm.h` (and the two 1 ms loops in `glue/time/standard_steady_clock_resource.cpp`) `Kernel::Svc::SleepThread` had become `std::this_thread::sleep_for` ("host threads ask here"). On the emulated kernel the caller can be an emulated thread; a host sleep keeps its virtual core, so the thread that would register `apm:sys` never gets one. Fix (324fd88): `Svc::SleepThread` again unless `NativeGame::Enabled()` (and the host sleep stays in `KARTRECOMP_RUNTIME_KERNEL_ONLY` builds). With it Setup passes the test boot (4 min) and races run.

**2. Runtime kernel on Windows (the open request): not usable yet.** `KARTRECOMP_NATIVE_KERNEL=1` alone hangs the same way as above (`NativeGame::Enabled()` made the sleeps host sleeps while the services are still emulated; NATIVE_SERVICES/NATIVE_THREADS are Linux-only defaults too). With `KARTRECOMP_NATIVE_KERNEL=1;KARTRECOMP_NATIVE_SERVICES=1` (and with `KARTRECOMP_NATIVE_THREADS=1` as well) the process dies right at `native_game.cpp TakeApplicationPool`: `native kernel: 3248 MiB of the application pool for the game` then `HW.Memory <Critical> common\host_memory.cpp:396 Split: Failed to split placeholder`. The runtime kernel takes over device memory through `HostMemory` mappings, which on Windows are placeholders (`VirtualAlloc2` / `MapViewOfFile3`); my Windows memory work (patch 0002 `host_memory.cpp`: SEC_COMMIT section, two views, `DiscardVirtualMemory`) is below it, but I have not looked at which operation fails. So no fps numbers for it, and `-DKARTRECOMP_RUNTIME_KERNEL_ONLY=ON` was not tried. Windows needs its own work there before the emulated kernel files can go for every platform.

**3. Checks from your list, emulated kernel, 4.0.1, 1440p, FSR 3:** log says `per-object motion vectors available` (RTX A4500) and `motion vectors: GPU 0.20-0.23 ms per frame`; render scale 50% and 150% both start and race with correct pictures (no crash at 150%); push descriptors and the other earlier fixes still on. A 1P race: 91% of frames on time. With `KARTRECOMP_MV_DEBUG=1` the debug view shows the race-start sign and the HUD but I did not see the kart at the sampled frame, so "one even colour" is not confirmed. Not tested: HUD sharpness by eye on the results list / end-of-Grand-Prix board, Wireless Play over a hosted room, 4P on this build.

MSVC: the beta 4 engine compiled as it was (no new errors since the 2026-11-18 fixes), launcher ctest 14/14.

---

## Windows session note (2026-11-19, later): beta 3 Windows zip re-uploaded; runtime kernel on Windows: first fix, still not booting

Zip SHA-256 `41f442a09ad7ce3b7552f17d3b8e4cd3b9c4a24d10156068239cc732a843eea5` (engine stamp `1fad53b3f0-abi6`, `windows-port` 4511a32 on top of main's df1f34d; the stamp differs from main's because of the Windows commits 324fd88 and 4511a32 - please take both into main).

**Runtime kernel on Windows:** the `Failed to split placeholder` at `TakeApplicationPool` is fixed by 4511a32: `HostMemory::Map` (Windows) now unmaps what is already mapped in the range first, like `mmap(MAP_FIXED)`. The cause was that the runtime kernel maps the game's memory again in the same host arena where the emulated loader (hybrid mode, no `KARTRECOMP_RUNTIME_KERNEL_ONLY`) already mapped the modules; on Windows a mapped view cannot be split like a free placeholder. With `KARTRECOMP_NATIVE_KERNEL=1;KARTRECOMP_NATIVE_SERVICES=1` the engine now gets as far as `native kernel: the game's main thread started on the runtime's kernel (entry 0x80c3d000)` and runs the first recompiled blocks (`Early static dispatch`), but I saw no frames in 60 s, so it does not reach the title yet and stays off by default on Windows. Log lines of interest: `recomp: unresolved GOT/PLT symbol '__EX_end' / '__EX_start' for module base=0x80c3d000` (rtld module). Next step on my side: find where the game thread stops (stack of the hung engine).

Default (emulated kernel) on this zip: Setup passes the test boot, 1P race 88% of frames on time.

---

## Windows session note (2026-11-27): the native engine runs on Windows and is now its default (windows-port 77b2ab5)

Built `main` 1bb936d (beta 6) on Windows. Compile fix: `native_game_fns.cpp` used `__attribute__((target("fma")))` (MSVC has none;
now `KR_TARGET_FMA`). Launcher ctest 15/15 after a Windows fix in `tests/test_storage.cpp` (drive letter, CRLF). Setup end to end
passes with fast code and direct memory on (PC has 128 GB).

**The runtime kernel boots on Windows.** My earlier "does not boot" was a bad test: I set `KARTRECOMP_NATIVE_SERVICES=1`, but the
switch takes `all` or a list, so no service was native. With the Linux set (`KERNEL=1, SERVICES=all, THREADS=1, SYNC=1, HID=1,
IPC=all-safe, FS=1, QUEUE=1`) plus 4511a32 (HostMemory::Map overlap), the game reaches the race and plays. 77b2ab5 makes all eight
default on for Windows as on Linux (`=0` turns each off); the emulated path is still there.

Measured (i9-12900K, RTX A4500, 1440p, 4.0.1, TAS race, per-second `PERF game_fps` from 70 s; "emulated" = all eight `=0`):

| case | native fps avg (min) | emulated fps avg (min) | CPU native / emulated (% of one core) |
|---|---|---|---|
| 1P, 16 threads | 60.0 (59.0), 60.0 (59.5) | 59.8 (57.0), 60.0 (59.5) | 222-229 / 228-230 |
| 1P, 4 cores no SMT (started with affinity 0x55) | 59.9 (56.4), 60.0 (59.5) | 60.0 (59.5), 60.0 (59.5) | 125-134 / 128-140 |
| 1P, 4 cores 8 threads (0xFF) | 60.0 (59.9), 60.0 (59.9) | 60.0 (59.0), 60.0 (59.5) | 121-139 / 125-135 |
| 4P (no split60), 4 cores | 60.0 (59.5) | 60.0 (59.5) | 151 / 176 |
| final zip, 1P, 16 threads | 60.0 (60.0) | - | 145 |

To simulate small PCs the engine now keeps a launch affinity (`cpu_topology.h`: the hybrid P-core restriction ANDs with the
process mask instead of replacing it). Working set is ~5-6 GB with direct memory (was 3.8 GB in v0.2.4).

Not tested on Windows yet: `KARTRECOMP_RUNTIME_KERNEL_ONLY=ON` (removing the emulated kernel), Wireless Play rooms, 3.0.4, mods and
CTGP on the native path, a full Grand Prix to the award ceremony, AMD/Intel GPUs. The numbers do not separate the two paths on this
CPU; a slower 4-core PC (the users in #14/#35) is where it would show.

**Later the same day (windows-port, after 9f4c84b):** the Windows engine is now built **without the emulated kernel**
(`KARTRECOMP_RUNTIME_KERNEL_ONLY` and `KARTRECOMP_DROP_UNUSED_SERVICES` default ON for WIN32 too; the maintainer plans to delete
the emulated kernel). Two things needed fixing for that: MSVC links code that sits after an early `return` inside the
runtime-kernel-only guards (now `#else` blocks in hle_ipc.cpp, server_manager.cpp, sm_controller.cpp), and **the Mii editor applet
(0x12) was not answered by the runtime**, so a new save stopped at "Select a Mii" -> "Create a Mii" (2128-0002, terminate result
0x2a2). That one affects Linux as well; it is answered now like the emulated applet did (random Mii added). Results and stamp
`e2f4625381-abi6` are in the commit message. The zip is on the BETA-0.2.5-6 pre-release (the maintainer asked for it).

Note (2026-12-02): the Android patch 0003 was deleted. The engine stamp (sha256 of patches/suyu/*.patch) of main is now ad2e349135-abi6; the released Linux AppImage still carries a3f578ab43-abi6 (hashed with 0003). Windows builds from main get the new stamp.
Windows (2026-12-04): ultrawide menus are 16:9 in the middle with chequered flag bars (engine: DrawFlagBars in vk_shadow_backend.cpp, folded into patch 0001; stamp now 649f9f6e45-abi6) and the launcher's ultrawide UI layouts now change only UI/cmn/race.sarc (aspect_ui.cpp; signature tag layouts:race-only), so menus are not stretched. --play also makes the ultrawide layouts when they are missing. Windows DLSS: Set up NVIDIA DLSS button (plugins/dlss/install-windows.ps1). Not on the v0.2.5 release; for 0.2.5b.

Linux (2026-12-04, v0.2.5b): main now contains the windows-port work (merge) and the Linux ultrawide variant: menus 16:9 in the middle with a dark checker in the side bars (`DrawSideChecker`, replaces your `DrawFlagBars`), menu 3D previews drawn 16:9 (`tune_aspect_wide`), result screens left 16:9 in the race HUD layouts. Your MSVC fixes are in the fork and in patches 0001/0002 (re-exported; stamp `afda4cad2b-abi6`). The release is **v0.2.5b** (the updater now reads a letter after the version as a revision, so v0.2.5b > v0.2.5); please build the Windows zip from main with `-DKARTRECOMP_RELEASE_TAG=v0.2.5b` (default now) and attach it to the v0.2.5b release page.

Windows (2026-12-04, v0.2.5b zip uploaded): main's patches did not build on a clean upstream: deleting 0003 removed src/frontend_common/kart_static_recomp.{cpp,h}, huge_code.h and src/kartrecomp_static_recomp.cmake, which 0001's suyu_cmd/CMakeLists.txt still needs (Linux builds only because its fork tree still has them). They are now appended to 0001 (869 lines), so the engine stamp of main is now `9474e2b7ab-abi6` (was afda4cad2b-abi6; the Linux AppImage on the release carries the old one, which is harmless: the engines are the same code). Zip: fresh fork from patches, fresh Setup from the zip, ultrawide menus/race checked (Linux's DrawSideChecker), 1P race 0 Critical, 21/21 ctest, tests/windows pass. Please take the 0001 change into main and re-export if you touch the patches.

# Windows session: v0.2.6 zip is on the release (2026-12-10)
Engine stamp for the Windows zip is `9e3a7bc6d4-abi6` (not `491c443fa7`): two MSVC-only fixes went into the patches. `kart_runtime/read_history.h` (0002) includes windows.h, whose CreateFile/DeleteFile/CopyFile/MoveFile/CreateDirectory macros broke `vfs_real.h`; now `#undef`ed after the include. `vk_shadow_backend.cpp` (0001): `#pragma warning(disable : 4458)` because many locals are named `bound` like a member. Please keep both in main so a fresh Windows build works. Launcher built with `-DKARTRECOMP_RELEASE_TAG=v0.2.6` (a stale CMake cache had kept v0.2.5). Tested: fresh Setup, scripted race on NVIDIA (geometry fine with the new constant-buffer sizes, lap 2/3 reached). Not tested on Windows: split-screen, Wireless Play, HDR, frame generation.

## Logo update (Windows session, 2026-12-10)
The logo files now come from tfundeca's original (the final image in issue #22, sponsor-logo collage background kept) with rounded corners; the earlier conversion had replaced that background with a grey gradient. Changed: `packaging/logo.png` (1024), `packaging/kartrecomp.png` (256, the launcher/AppImage icon), `packaging/windows/kartrecomp.ico` (16-256), and the game window icon header `kartrecomp_icon.h` in patch 0001 (stamp now `7c63581822-abi6`). On Windows the .exe icons of the engine (`fetch-fork.sh` copies our .ico over `dist/suyu.ico`), Setup and Build now carry the logo too. Linux: take `packaging/kartrecomp.png` and patch 0001 from windows-port for the AppImage/engine window.
