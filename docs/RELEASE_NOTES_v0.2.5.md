# Racing 8 DX Recomp v0.2.5

You bring your own game files; nothing from the game is in this release. No JIT anywhere.

Download: **Linux** `Racing_8_DX_Recomp-x86_64.AppImage` and **Windows** `KartRecomp-windows-x64.zip` (each with a `.sha256`). The Windows
zip was built separately on Windows; the Linux AppImage is the one tested here.

**Your game is rebuilt once** the first time you press Play or Build (the engine changed a lot; the launcher tells you). Running the
beta? The betas call themselves 0.2.5 too, so the in-app updater will not offer this one: download it here.

## Disk space (measured on a fresh Setup of update 4.0.1)

| what | size |
|---|---|
| your game files (base game, update, DLC), kept in the data folder | about 12 GB (moved there, not copied, when they are on the same disk) |
| the built game and the installed keys and firmware | about 1.4 GB |
| the build's work files (cache folder), deletable after the build ("Delete the build files" on the Setup page) | about 5 GB; Setup wants 6 GB free there |
| CTGP DX | about 6 GB (the tracks 4.6 GB, a cached copy of the game's menu files 1.3 GB) |

If your game files are on another disk than the data folder, Setup copies them there and now checks that they fit first.

## New

- **Eight tabs, every setting in one place** (Setup, Play, Storage, Graphics, Controllers, Mods, Miis, Online play). The output
  resolution, graphics quality and speed limit are the in-game menu's (F10) and follow it both ways. The Steam Deck profile is gone: pick
  what you want.
- **Aspect ratio** (Play tab): ultrawide 21:9 / 32:9, "match my screen", and 16:10 (Steam Deck). The game's menus and HUD get layouts
  made from your own UI files.
- **Ultra quality** (Graphics tab and the F10 menu): 16x texture filtering and shadow maps twice as large per side. It costs speed.
- **High-resolution models** (Graphics tab): import your own "High Resolution Models" pack (a zip) and switch it on or off there. It
  is an ordinary mod that only replaces character and kart models.
- **Online play** (Online play tab): Off / Rooms / **Nextendo Network** (sign in, who is online, friend list; your player name is your
  Nextendo name). Nextendo is **experimental**: a race with other players has not been tested, and joining a friend's room may not work.
- **Storage tab:** keep the game on an SD card or another drive. **Bring in your files from Eden, yuzu, suyu, citron or sudachi**
  (keys, firmware, mods, your Mario Kart 8 Deluxe save, game files). Everything is copied; the other emulator's folder is only read.
- **Updates:** a channel choice (releases only / releases and betas), verified downloads, atomic replace.
- **The game's pipelines are prepared at Setup** (4.0.1) so the first race has no shader stutter (PR #53 by DoubleLama), and **the game
  is built with a profile** when one ships for your update (PR #54): about 10% less main-thread CPU (4.0.1 on Linux).
- **RecompLauncher** (#39): the release carries a `recomplauncher.json`, so RecompLauncher can set the game up from your own files
  (base game, update, prod.keys, firmware, optional DLC: its Easy Setup builds it, and your files are not moved), start it, show its
  logs and back up its saves. Under RecompLauncher everything the game makes goes in its data folder and the launcher does not update
  itself. Checked here by running that flow by hand, not with RecompLauncher itself.
- **CPUs without AVX2** (#56): Setup builds for the CPU it runs on (x86-64-v3, else v2, else the baseline); the engine's native
  functions turn off by themselves without FMA. The start script no longer refuses such CPUs (it only needs SSE4.1). **Not tested on a real CPU without AVX2** (none here): please report.
- **The native engine:** no emulated kernel and no emulated services; waits, locks, threads, the file
  system, controllers, audio and accounts are answered by the engine's own runtime. About 1 GB less memory and a quicker start.

## CTGP Deluxe

- **"Update CTGP DX data"** (Mods tab, pick your CTGP zip once if your import is old): adds the music tables (the in-race music switch
  and the now-playing banner) and the cup icons. The course introduction showed an empty emblem before.
- **Big tracks render:** Kingdom Way (and any track with a very large model) was black for the whole race; fixed.
- **Grand Prix ceremony:** the background is the picture of the cup's first track. The ceremony trophy stays the game's own
  (CTGP's cups have no trophy; a DLC trophy with the cup's emblem is in the code behind `KARTRECOMP_CTGP_TROPHIES=1` but was not finished).
- Extra cups on every cup page, speedometer, race timer, per-track music: as before.

## Fixed

- **Mii faces were black** (or the face parts piled up) on the character select and in races, for custom Miis. The game builds a
  face from part textures in a temporary memory block that it frees before the renderer draws the frame; the engine now keeps freed
  blocks readable for a moment. The game's texture-to-texture copies and texture clears (the face's detail levels use them) are done
  now. Found with a trace; checked with a custom Mii on 1440p, with Ultra quality on and off.
- **Bloom at 150% and 200% render scale** (supersampling): the glow around bright things was half as wide; it matches 100% again.
- **Pressing Play several times:** Play now starts the game by itself after the mod menus and texts are prepared, and the log is cleared
  only when the game actually starts.
- **Online kart shadows** were missing or misplaced (the shadow map is a two-layer target).
- **The Mii editor** could stop a new save at "Create a Mii".
- **FSR 3:** grey specks on the near road, the player's kart looking blocky, upscaling the HUD or the results board (all fixed in the
  betas; this release carries them).
- Crash at the award ceremony on NVIDIA (#27), the staff credits freezing the game, the amiibo screen, Sky-High Sundae's sky on AMD,
  the speed limit row of the F10 menu, prod.keys with only master keys (#34), Setup saying why Play is greyed out when the game was
  built by another version (#44).
- Windows fixes in the code (start-up hang #45, direct memory, Wireless Play dropping): they ship with the Windows zip.

## Known issues

- A rare freeze at the start-up menu movies has not been found. A watchdog now writes every thread's state to the log after 15 seconds
  without a frame (`suyu_log.txt`, lines "WATCHDOG"): if it happens to you, please attach that log.
- DLSS and Vulkan on NVIDIA were not run here: #42 (Linux DLSS, render scale and frame generation) and #43 (Squeaky Clean Sprint start on
  one NVIDIA PC) need a report from an NVIDIA PC.
- CTGP DX on Windows: L / R on the cup screen shows no new cups (#28).
- At 33% render scale, fine texture detail on moving characters is grainy (FSR 3 rebuilds 9 pixels from 1).
- The ceremony trophy of a CTGP cup is the game's own.
- Update 3.0.4 builds without the pipeline preparation and without a profile (they exist for 4.0.1 only).

## Downloads

- `Racing_8_DX_Recomp-x86_64.AppImage` (Linux, x86-64 CPU, Vulkan 1.3 GPU) and its `.sha256`; `KartRecomp-windows-x64.zip` (Windows) and its `.sha256`. Engine `a3f578ab43-abi6`: run Setup
  again after updating (the game refuses modules built for an older engine and tells you so).
- `KARTRECOMP_NO_XM=1`, `KARTRECOMP_NATIVE_LIBC=0`, `KARTRECOMP_NATIVE_FNS=0` in `launch.env` switch the native shortcuts off if you
  suspect one.
