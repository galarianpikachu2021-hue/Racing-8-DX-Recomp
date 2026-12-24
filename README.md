<p align="center"><img src="packaging/logo.png" alt="Racing 8 DX Recomp logo" width="220"></p>

# Racing 8 DX Recomp

<a href="https://recomplauncher.com/game/racing-8-dx-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
<a href="https://ko-fi.com/galarpika"><img src="https://storage.ko-fi.com/cdn/kofi2.png?v=3" alt="Support GalarPika on Ko-fi" height="48"></a>

**Mario Kart 8 Deluxe, recompiled to run natively on your PC. Your own game, no emulator JIT, with modern upscaling and frame generation built in.**

Not affiliated with or endorsed by Nintendo. You supply your own legally obtained game dump, keys and firmware; this project ships none of them,
and no recompiled game code either (see [LEGAL.md](LEGAL.md)). (*KartRecomp* is the launcher's name inside the project.)

## Community

Chat, bug reports, screenshots and release announcements happen on Discord:
**[Racing-8-DX-Recomp community](https://discord.gg/mrGFUjGXN)** — game issues, screenshots, builds and news.

## Why it looks and runs better

| | |
|---|---|
| **Pick your resolution, natively** | Output at **720p, 1080p, 1440p or 4K**, switched live from the in-game menu (F10, or both stick buttons). The game's own 3D scene is drawn at the size you choose, the HUD stays razor sharp, and textures follow the resolution (per-resolution LOD, bloom scaling). |
| **Render scale 33% to 200%** | Draw the 3D scene below native and upscale it for speed, at native with anti-aliasing (**DLAA**), or **supersample up to 200%**. The HUD is always drawn at full output resolution, after the upscale. |
| **AMD FSR 3.1 upscaling** | Temporal FSR 3.1 (AMD FidelityFX SDK, Vulkan) fed by motion vectors from the game's depth buffer and camera, plus exact per-object vectors for karts, characters and items from the game's own vertex shaders; camera jitter switches on automatically. Built-in **FSR 1** and adjustable sharpening too. |
| **FSR 3 frame generation, 2x** | AMD's optical-flow frame interpolation on the HUD-free 3D image, with the HUD laid over each generated frame so it never smears. Measured in a scripted race: the game keeps its 58 to 60 fps, the display shows double. (Half a frame of added latency, like any interpolation.) A built-in interpolator is the fallback. |
| **DLSS, experimental** | **DLSS upscaling and DLSS frame generation** for NVIDIA RTX GPUs, through NVIDIA's public NGX SDK, as plugins you build yourself (`plugins/dlss/`). It is written and compiles, but our development machine has an AMD GPU: **untested on real NVIDIA hardware so far**, so expect rough edges and please report what you see. |
| **HDR10 output** | Real highlights from the game's own scene: the game's colours are kept as graded, and what its SDR picture clips (the sun, lights, sparks, glints) rises up to your display's peak (up to 4000 nits). Paper white, peak, highlight strength and a vivid look are adjustable; HUD, menus and transitions stay at paper white. |
| **Native renderer** | The game's own graphics calls are translated straight to Vulkan (no emulated GPU): 60 fps races, 4-player split-screen, a sub-pixel jitter and depth-based motion vector pipeline that temporal upscalers need. |
| **No JIT, ever** | Every instruction of the game runs as ahead-of-time compiled code. A missing block is a bug to fix, never a fallback to a JIT. |

Everything above is a row in the F10 menu. The launcher's Enhancements tab sets the starting values.

### Honest status of each piece

| Piece | State |
|---|---|
| Output resolution, render scale, DLAA, supersampling, FSR 1, sharpening | working, used daily |
| FSR 3.1 upscaling plugin, FSR 3 frame generation plugin | working on AMD (RDNA 4) / Vulkan; the SDK is fetched, never committed |
| Built-in frame interpolator | working |
| HDR10 output | working (needs the display in HDR mode) |
| **DLSS upscaling / DLSS frame generation** | Windows: tested by the maintainer on an NVIDIA PC; the launcher's **Set up NVIDIA DLSS** button builds the plugin on your PC (needs the free Visual Studio Build Tools). Linux: the launcher's **Set up NVIDIA DLSS** button builds it on your PC; **not yet run on an NVIDIA GPU on Linux** |
| **FSR 4.1.2** (Windows) | AMD's official Vulkan release (SDK 2.4.0, 2026-10-28): plugin in the Windows zip (AMD's signed DLLs, unmodified, with their licence), **not yet run on an RX 9000**; model select (FP8 / INT8 / lightweight INT8) in the in-game menu. See `docs/WINDOWS_PLUGINS.md` |
| Linux (AppImage, launcher with updater, mods) | working; built on Ubuntu 22.04, so it needs glibc 2.35+ (Ubuntu 22.04+, Fedora, SteamOS, Debian 12+) |
| Windows | supports Windows 10/11 64-bit (portable zip, built locally with MSVC) |


## How it works

1. Open the launcher (the AppImage on Linux). Its **Setup** page asks for your own files: the base game, the 3.0.4, 3.0.5 or 4.0.1 update, optional DLC,
   your `prod.keys` and your firmware. Each file is checked on the spot and a wrong one says why (an old 32-bit update, another game, a key
   missing).
2. **Build game** turns them into the game on your PC. The AppImage carries everything it needs: the prebuilt engine, the exporter that
   translates the game's AArch64 code into C, and a compiler. The tiered build (hot code optimised, cold code compiled fast) takes about
   5 minutes on an 8-thread PC; a test boot then checks that every instruction runs as recompiled code (no JIT, ever) before **Play**
   is enabled.
3. Nothing from the game is ever shipped: the translated code and your files stay in your own folders
   (`~/.local/share/kartrecomp`, `~/.config/kartrecomp`, `~/.cache/kartrecomp`).

4. **Play without the launcher** (TV, controller, Steam): start it with `--nolauncher` (add `-f` or `--fullscreen` for fullscreen), e.g. `Racing_8_DX_Recomp-x86_64.AppImage --nolauncher -f`
   or `kartrecomp.exe --nolauncher` (add that as a non-Steam game). The game starts with your saved settings; the in-game menu (F10, or
   L3+R3 on a controller) has the graphics settings. The console language (the game's language) is on the launcher's Play tab.

The full recipe, including memory and time costs, is in [docs/PIPELINE.md](docs/PIPELINE.md).

## More features

| Feature | State |
|---|---|
| Launcher with a checkered-flag theme, dark or light | working |
| **Achievements** tab: cups and classes won, read from your save (the save is never written) | working |
| Plugins (launcher **Plugins** tab), see below | working |
| Mods (layered romfs data mods, character swaps, text merge between mods), per-mod switches | working |
| DLC via `content/dlc/*.nsp` | working |
| **Controllers** tab: auto-mapping (SDL3), 1 to 4 players, each stick direction bound on its own or **Use a joystick** | working (Steam Controller goes through SDL3 too, not yet tried on real hardware) |
| Screen shapes: 16:9, 16:10, **4:3**, **21:9 and 32:9 ultrawide** (drawn in that shape, not stretched) | working; 4:3 is new and not fully checked in game |
| **60 fps split-screen** for 2 to 4 players | working (temporal upscalers and frame generation are single-player only) |
| **Online rooms** hosted on your PC (the game's Wireless Play) | working; Nintendo's online service is not supported |
| **LAN play** (the game's own LAN mode: hold L + R and click the left stick on the main menu) | working between two copies on one PC; not tested between two computers or with a console |
| **Discord Rich Presence**: shows the course you are racing (option on the Play tab) | working |
| Saves, config and logs in a portable `user/` folder (or the XDG folders in the AppImage) | working |
| Updater: checks this repository's releases (a source checkout pulls and rebuilds, an AppImage replaces itself) | working |
| Console language (launcher, Play tab) | working |
| Start without the launcher (`--nolauncher`, for TV / Steam) | working |
| Game versions | the **3.0.4**, **3.0.5** (without CTGP DX and plugins) or **4.0.1** update; any firmware, with `prod.keys` from that firmware version or newer |
| Custom frame rates above 60 | planned (needs game-side patches, see the [roadmap](docs/ROADMAP.md)) |

## Plugins

Plugins are zips that change how the game plays or add tabs to the launcher: game files (like a Mario Kart 8 Deluxe mod), launcher
tabs described in JSON, and settings for features the engine has (extra cups, trophy emblems and colours, and more). Because the game is
a recompilation a plugin is data, never code, and only real plugin zips are accepted. Add one with **Plugins → Add plugin…** in the
launcher. How to make one: [docs/PLUGINS.md](docs/PLUGINS.md).

The first plugin is **More than CTGP** (4.0.1, needs CTGP DX). It adds:

- up to 8 extra Custom Grand Prix cups with your own track mods, with platform tags such as GCN, Wii or 3DS;
- extra character slots for your character mods;
- your kart mods, as replacements or as new karts.

Details: [docs/MORE_THAN_CTGP.md](docs/MORE_THAN_CTGP.md).

## Building the launcher

```bash
cmake -S . -B build -G Ninja && cmake --build build
./build/app/kartrecomp
```

You need Qt 6 (Widgets, Network) and CMake 3.22 or newer.

Release builds: Linux `packaging/linux/build-release-ubuntu2204.sh` (podman, Ubuntu 22.04: engine, exporter, launcher and the AppImage);
Windows: built locally with Visual Studio 2022 and Qt 6.7 (steps in `COOPERATE.md` and `docs/dev/HANDOFF-WINDOWS.md`). GitHub Actions only run by hand.

## Credits

Built on the suyu/Eden emulator code (GPL-3.0), AMD FidelityFX (MIT) for FSR 3.1 and frame generation, NVIDIA's public NGX SDK for the DLSS
plugin (its libraries are never redistributed). Not endorsed by any of them.

The launcher's font is Saira (SIL Open Font License 1.1), Copyright 2020 The Saira Project Authors
(https://github.com/Omnibus-Type/Saira); the licence text is `app/fonts/Saira-OFL.txt` and ships with the releases.

## Repository layout

| Folder | What is in it |
|---|---|
| `app/` | the Qt 6 launcher |
| `data/` | per game version: block address lists, hashes and shader pipeline lists for the build |
| `docs/` | documentation; start at [docs/README.md](docs/README.md) |
| `packaging/` | AppImage and Windows packaging |
| `patches/` | our changes to the suyu fork |
| `plugins/` | upscaler plugins (FSR, DLSS) and the More than CTGP plugin |
| `tests/` | tests |
| `tools/` | helper scripts (recompiler, TAS, benchmarks, shaders); old experiments are in `tools/archive/` |

`local/` is not in the repository. It holds your game build, keys and saves, and is never committed.

## Logo

The Racing 8 DX Recomp logo (the R driving a kart) was drawn by **tfundeca**. Thank you!
