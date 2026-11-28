# Roadmap

Status as of v0.2.3 (2026-11). Done items are kept short; open items say what is known.

## Done

- **Launcher** (Qt 6): Setup (build the game from your own NSPs, keys, firmware), Play, Display, Frame rate, Enhancements, Controllers,
  Miis, DLC and Mods tabs; console language; updater; `--nolauncher` to start the game directly.
- **One-click build**: version and key checks on every file, a resumable tiered build (about 5 minutes on 8 threads), a test boot that
  proves every instruction runs recompiled (no JIT, ever).
- **Native renderer** (NVN to Vulkan, no emulated GPU), 720p to 4K output, render scale 33-200%, DLAA, FSR 1, FSR 3.1, FSR 3 frame
  generation, built-in frame interpolation, HDR10, motion vectors, 1-4 player split-screen, in-game menu (F10 / L3+R3).
- **Windows** (v0.2.1): portable zip, FSR 3/FSR 4 plugins, DLSS built by the user, mimalloc.
- **DLSS on Linux** (v0.2.1): the launcher builds the plugin on the user's PC; nothing of NVIDIA's ships.
- **Older Linux distros** (v0.2.3): the AppImage is built on Ubuntu 22.04 and needs glibc 2.35 at most, which covers distros on 2.43
  (Fedora 44 and similar) and SteamOS (`packaging/linux/build-release-ubuntu2204.sh`).
- **Shader pipelines** (v0.2.1): pipeline count stays flat during a race (was 9,000-17,000 duplicates); static vertex buffers are not
  re-copied each frame.

## Online Play
- Figure out the network backend with the suyu engine (today the game's online menu fails to connect and returns to the main menu).
- Figure out the server side: local (LAN / self-hosted) or a public service; ask the devs of the existing community servers before
  building anything.
### open for beta testing! check beta in releases

## More updates
- Done in v0.2.3: **4.0.1** (`tools/recomp/map_hot_list.py` carries the hot list over; it exports, builds and boots fully static).
- Files named "4.0.0" are the 32-bit 3.0.3 update: it needs an AArch32 recompiler (large), not planned yet.
- 3.0.4-only so far: the CTGP DX extra-cup hooks (hooked build) use 3.0.4 addresses.

## Firmware
- Done in v0.2.3: the start-up crash was keys older than the firmware (a missing key-area key crashed the AES layer); the engine now stops
  with a clear message instead, and firmware 23.0.0 with matching keys runs.

## Performance
- Windows: frame pacing on some PCs (#14, #20): shader-compile stalls at load, CPU time in the recompiled code.
- Split-screen with 2+ players drops to about 30 fps on some PCs.
- Load-time pipeline stalls (about 3 s at startup, 220-400 ms at race load).
- **Shader preloading and generation** (docket, 2026-11-18; may help load times and the first lap on each course, and keeps a slow load
  from breaking Wireless Play with a faster player). Today the Vulkan pipeline cache is saved (`vk_pipelines.bin`), but every launch
  translates the game's shader programs again (~1,750 at load, plus new ones on a course's first frame: a 136 ms frame at a Mount
  Wario race start). Steps:
  1. **Translated-shader cache on disk**: NVN program (hash of its code and state) -> SPIR-V plus what the translator recorded, read
     back at start instead of translating again (per user, made from their own game: nothing ships).
  2. **Preloading**: remember which programs/pipelines each course used (keys written as you play), and build a course's set in the
     background while its race loads - or all known ones at start-up.
  3. **Generation**: an optional Setup step after the build that drives a short scripted pass through every course (as the GP test
     does) to fill both caches before the first real race. Shown with a progress bar; can be skipped.

## Install size (measured 2026-11-18)
- The game's merged files (4.0.1, update applied) are 12.13 GB = base NSP 7.27 GB + update 4.86 GB: the update replaces almost
  nothing, so there is no duplicate data to drop. 6.4 GB is `.szs` (already Yaz0-compressed), 1.3 GB audio, 1.1 GB video.
- zstd (level 12) on a size-weighted sample of 40 files: 1.75 GB -> 1.60 GB (91%). Model files compress well (`.bfres` ~15%),
  but the big course `.szs` stay at 85-92%. Whole game: about 1.1 GB saved of 12. Not worth a packed format; the useful saving
  is the Setup option that deletes the build files, and deleting update NSPs that are not the one being played.

## Storage tab: clean-up and compression (docket, user 2026-11-27)
The Storage tab stays its own tab for these (it already shows where the game is and what takes the space).
- **Shader cache trimming.** Every engine or generator change (new build stamp) and every driver update leaves old shader and pipeline
  caches behind: `vk_pipelines.bin`, the translated-shader cache once it exists (Performance, step 1), and the install-time precompile
  of PR #53. Plan: tag each cache with the engine stamp, game version and GPU/driver it was made for; when a new build replaces the
  old one, drop caches that can no longer match (automatically, with a line in the log), and show the cache size on the Storage tab
  with a "Clean up shader caches" button (they are rebuilt on demand, so clean-up only costs a slower first race).
- **High-quality compression of the game data.** Plain zstd on the files as they are saves only ~9% (above: the course `.szs` are
  already Yaz0, which hides their redundancy from a second compressor). To measure first: unpack Yaz0 and recompress with zstd at a
  high level (or zstd with a dictionary trained on the game's own layout/model files), stored in a packed form the engine's RomFS
  layer decompresses as it loads. Must be lossless, made from the player's own files at Setup (nothing ships), optional on the
  Storage tab with the measured saving and load-time cost shown before it is applied; audio and video stay as they are.
- Move Setup's "Delete the build files after building" option here, next to the other clean-up choices.

## Later
- Custom frame rates above 60 (the simulation is tied to 60 Hz; needs game-side patches generated from the user's own game).
- Mii editor (CharInfo records with correct CRCs in the system save).
- More CTGP DX features (cup-screen rows, speedometer; the pack's own code is 32-bit and cannot run in this build).
- Android (Snapdragon handhelds, dual-screen): the renderer and shader translation are backend-neutral.
- Bloom at 150%/200% render scale.

## Open technical issues
- Windows: divide-by-zero crash at start on some PCs (#8, `mk8d-engine.exe+0x2e00eb`).
- An intermittent camera-table null call at race load (recovered since v0.2.1, cause unknown).
- NAND-installed update boot hang in suyu-cmd (see PIPELINE.md); the launcher always passes the explicit base + update pair instead.
