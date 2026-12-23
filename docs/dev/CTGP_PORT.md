# CTGP Deluxe on 3.0.4 / 4.0.1: what the original does, and how it is recreated

CTGP Deluxe 1.1.1 is a Skyline plugin (`romfs/skyline/plugins/CTGPDX.nro`, 32-bit ARM) for MK8D **3.0.3** (32-bit). It cannot run in
this project's 64-bit builds (3.0.4, 4.0.1), so it is recreated: the engine applies the same changes to the 64-bit game code as host
hooks, at the 3.0.4 / 4.0.1 addresses of every place the plugin patches in 3.0.3. The plugin's data (tracks, texts, UI files, its course
and cup tables) comes from the user's own pack at import time; nothing from the pack is in this repository.

Study tools (all in `tools/ctgp/`, outputs go to a scratch folder):

| tool | what it does |
|---|---|
| `nx2elf.py` | NSO / NRO (32 or 64-bit) to a section-less ELF that Ghidra loads with its dynamic symbols |
| `ghidra/ExportDecomp.java` | headless post-script: decompiled C of every function (or of address ranges) + symbol list |
| `ghidra/HookSites.java` | lists every call to the plugin's hook/patch wrappers with constant-folded arguments (the patch list) |
| `ghidra/FuncFeatures.java` | per-function features (callees, strings, externals, immediates) for cross-build matching |
| `match_funcs.py` | matches functions between builds (3.0.3 32-bit -> 3.0.4 / 4.0.1 64-bit) from those features |
| `sites.py` | per patch site: the 3.0.3 instructions and the plugin's handler stub, disassembled |
| `emu_plugin.py` | runs the plugin's start-up code in the unicorn emulator and dumps the tables it builds (`coursedb`, `boot`) |

Game code: `KARTRECOMP_EXPORT_NSO_ONLY=1 kartrecomp-export --base ... --update <3.0.3|3.0.4|4.0.1> --keys ... --out <dir>` writes the
update's ExeFS NSOs (any version, 32-bit too).

## How the plugin works

`main` (nro 0x200) builds its tables, then installs its patches through five wrappers (nro offsets):

| wrapper | Skyline call | meaning |
|---|---|---|
| 0x2fe0 `(fn, handler)` | `A32HookFunction(main+fn, handler)` | replace a whole game function |
| 0x3008 `(fn, handler, off)` | `A32InlineHook(main+fn+off, handler)` | run `handler` in place of the instruction at fn+off |
| 0x3030 `(fn, handler)` | same with off 0 | |
| 0x3038 `(addr, word)` | write | overwrite one instruction |
| 0x305c `(fn, off, word)` | write | overwrite the instruction at fn+off |

Inline handlers are hand-written assembly stubs: they repeat the replaced instruction, save registers, call a C++ function of the plugin
and put its result into a register, then return to the next game instruction. In total: 7 function replacements, 160 inline hooks,
88 instruction overwrites, at about 110 distinct game functions (full list: `HookSites.java` output, annotated by `sites.py`).

## The plugin's data (from the emulator; `emu_plugin.py ... coursedb|boot`)

### Course database: 188 entries = the game's 124 course ids + 64 new ones

The game's course enum has ids 0..123 (0 Invalid, 1 Gu_Menu, 2 Test, 3..16 Reserved01..14, 17..67 base/DLC, 68..75 battle, 76..123
BCP). CTGP appends **CT_00..CT_3F as ids 124..187** (course index = id - 1 = 0x7b..0xba). Entry layout (0x40 bytes, 32-bit):

| off | field |
|---|---|
| 0x00 | folder name (`CT_00`), used for `content://Course/<name>/` |
| 0x04 | picture name (`CT_00_00` -> `ym_CoursePict_CT_00_00^u.bntx`) |
| 0x08, 0x0c | 16-byte values per course (hashes; the plugin checks `course_kcl.szs` / `course_muunt.byaml` for online) |
| 0x10 | course index (id - 1) |
| 0x14 | **base course index**: the original course this track "behaves like" wherever the game has per-course code or tables |
| 0x18 | name label (game: 1401.. / 11701..; CTGP: 500100+n in `CTGPText.msbt`) |
| 0x1c | platform label ("SNES", "GP", "DKR", ...: game 1461..; CTGP 500000..500005), -1 = none |
| 0x20 | slot in its cup (0..3) |
| 0x24 | track author label (600000+, `CTGPText.msbt`) |
| 0x28 | BGM course index (whose music settings to use) |
| 0x30..0x33 | bytes; +0x33 = cup id (-2 = custom) |
| 0x34 | flag byte (3 on some tracks) |
| 0x38, 0x3c | music variant lists |

### Cup database: 40 cups

Cup ids 0..11 = the 12 base cups, 12..23 = the 12 Booster Course Pass cups, **24..39 = the 16 CTGP cups** (Boo, Blooper, Penguin
Suit, Piranha Plant, Cloud Flower, Super Crown, Grand Star, Multi Moon, Invincibility Leaf, Squid, Heart, Shine Sprite, Life Mushroom,
Ice Flower, Prankster Comet, Coin), four tracks each in CT order (cup 24 = CT_00..03, ..., cup 39 = CT_3C..3F). Cup object:
`{count, name label (1301.. / 11601.. / 700000+n), icon name ("Boo" -> UI/cmn/race/ym_CupIconBoo_*.bntx), entry*[4], ..., cup id}`.
In the game, record 24 of the cup table is the battle "cup"; CTGP's cup ids 24.. overlap it, which is one reason for the many hooks
on cup and course indices.

### Texts (`CTGPText.msbt`, per language)

500000.. platform names; 500100+n / 500200+n track names (plain / title form); 600000+ track authors; 610000.. lap variants
("Normal", "Second", "Final"), 610100.. music tags ("(Remix)", seasons); 620000.. music artists; 630000.. song names; 700000+n cup
names; 800000.. music sets ("CTGPDX OST", "Author's Pick"); 810000.. settings pages and rows; 813000 "Settings".

## Features (by patch group)

Group = the plugin's installer function (nro offset). Site counts include function replacements and instruction overwrites.

| group | sites | feature |
|---|---|---|
| 0x8ccc | 74 | **course ids beyond the game's**: every read of the current course index (`[raceSingleton+0x1a0]`, getter main+0x906fb4) in code with per-course behaviour returns the entry's *base course* (0x14); name / picture / author / BGM-index lookups go to the database; tables indexed by course (0..0x7a) get 0x10 for new ids |
| 0x94c4 | 54 | course-count immediates (`cmp #0x7b` and table sizes) set to 188; input-mask changes on the cup screen (L/R paging); object counts |
| 0x84a0 + 0x80ec | 35 | **online / local play**: course ids in packets are 7 bits (`& 0x7f`); widened to a 32-bit field so ids > 127 survive; matchmaking key `MarioKart8Delux` -> `CTGPDelux010101` (separate player pool) |
| 0x84d4 + 0x8634 | 12 | **speed multiplier** (physics `1/x` scaling sites) and race timer limit |
| 0x5538 | 6 | **cup select screen**: two more rows of icons (`L_CupIcon_18..25`), page scroll animations (`CupIconLineChange_00`, `Scroll_RL/LR`), L/R buttons |
| 0x86ec | 11 | title / mode menus: CTGP **Settings** page (`N_Setting_00`, rows from 810000..) |
| 0x8644 | 4 | music switch on the course screen (`L_MusSwch_00`, song name / author / lap variant texts, sound-test SE) |
| 0x53d8 | 9 | file redirects (course files by database name, music stream names `pBGM_<course>_{N,F,LAP2,START_GRID,GOAL,RESULT,REPLAY}`), course-file presence checks |
| 0x562c | 1 | path redirect (music streams) |
| 0x95fc + 0x9730 | 24 | random track choice over the extended database; misc function replacements |
| 0x6a7c | 3 | honk visibility / speedometer HUD flags |

## Recreation plan (engine side)

1. **Block roots at every site**: the exporter gets a per-build list of extra block starts (`DiscoverBlocks` already takes
   `extra_roots`), so a hook can sit on any instruction, not only on block starts. Block hooks (`SUYU_RECOMP_BLOCK_HOOKS`) then cover
   them; a hook may change registers/memory and continue, or set `pc` and return 1 to skip instructions (= the plugin's stubs).
2. **Address tables**: each 3.0.3 site -> its 3.0.4 and 4.0.1 address (function matching with `match_funcs.py`, then the instruction
   inside the function by its role), kept as data next to `kart_hook_trace.cpp`'s `GameAddrs`.
3. **Tables from the user's pack**: course and cup databases and texts extracted at import (emulator logic reimplemented in C++, or a
   static reader of the builder at nro 0xb010), stored in the mod folder.
4. Features in order of value: course ids + cups + cup screen rows -> music -> settings / speedometer / timer -> online.

## Status (2026-11-18)

Working on 3.0.4 and 4.0.1 (scripted runs):
* Course table, cup table and texts from the user's pack (launcher import, `ctgp_tables.txt` + `CTGPText.msbt`).
* CTGP's 64 tracks as new course ids 124..187: names, platform tags, pictures, base-course behaviour, music streams
  (`pBGM_CT_xx_*`), course-local MapObj files, per-track SpeedMultiplier, no time limit.
* Cup screen: CTGP's layout (two extra icon columns, L/R line scroll with `Scroll_RL/LR`), 8 extra CupIcon parts created through
  game calls from the hooks, the plugin's remap, every cup -> course lookup remapped (Grand Prix list, course preview, labels).
  Verified: R twice -> purple CTGP cups; Boo Cup shows Omatsuri Circuit / Vanilla Lake 1 / Broken Pier / Mystic Tangle and races
  Omatsuri Circuit at 60 fps.
* Engine mechanisms: block starts at every site (`--roots`), hooks on exact instructions, calling game functions from a hook
  (`CallGuestSeq`: registers saved, return trap, resume; a resumed block passes the hooks twice), `KARTRECOMP_CTGP_SKIP=<handlers>`.

Known limits / next:
* Extra icons on every cup page (2026-11-18): UIHeap_Menu / UIHeap_MenuSub are created 1 MB larger with CTGP (heap-create
  hook at its entry, 4.0.1 0x605128 / 3.0.4 0x611ecc; the parent heap cannot spare 16 MB). Verified: Grand Prix and Time Trials
  page to the CTGP cups (Time Trials: Boo Cup -> Omatsuri Circuit); VS uses the same page code (not scripted).
* Menu background / title screen / top menu layouts left out: CTGP's 3.0.3 `mn_Background_00` makes 3.0.4 call
  `nn::os::LockMutex(null)` on a loader thread.
* Speedometer: done (2026-11-18). Kart = [[[[[raceSys+0x1b0]+0x238]+0xc8]+i*8]+8]+0x28, speed float +0x37c, i = the game's
  local player byte; set from the lap counter part's update (4.0.1 0x512e1c / 3.0.4 0x50f708) with full-width digits.
* Music switch and now-playing banner: done (2026-11-18). `L_MusSwch_00` (switch: "CTGPDX OST" / "Author's Pick", L/R during the
  race intro, phases 3..5) and `L_Sus_00` (banner: prefix, song, author, sub name, lap variant per music record; shown when a course
  stream opens) are created as plain game HUD parts at the race-timer site, with vtables copied from the game's timer part and its own
  slots stubbed (as CTGP's classes do); driven from the lap-counter update hook. Music records are per set and per lap variant.
* CTGP Settings page: deferred (the same settings are F10 rows). Needs CTGP's mn_TopMenuNX_00 (button L_SubBtn_07) and
  mn_Background_00 (N_Setting_00 / P_Setting_00 title picture; this layout crashes 3.0.4: LockMutex(null) on a loader thread),
  a new page type in the page factory (4.0.1 0x8bcba4 creators +8, infos +0x448; registration end 0x405f04), list kind 8 rows
  (builder 0x466604, offsets to re-derive), title-menu button and decide handler (0x4d8274, 0x4d93dc). All sites have block starts.
* (rest of the original list:)
  race timer, honk visibility, online (packets, `CTGPDelux010101`): mapped (agent_*.md), not implemented.

## Status (2026-12-01): findings from the user's report (GP finish, music, replay, speed)

- **Music switch / banner "do nothing": stale data.** An import made before 2026-11-18 has no `music` lines in `ctgp_tables.txt`, so every
  track reads "sets 0" (log: `CTGP: race phase 3 (sets 0 ...)`) and neither the switch nor the now-playing banner can appear. With a fresh
  file the switch works (log: `sets 2`, `music set Author's Pick`). Fix: launcher Mods tab "Update CTGP DX data..." (`CtgpConvert::RefreshTables`;
  it shows only when the file lacks music lines). A single stick press (L3 or R3, not both) now changes the music as well as L / R.
  The switch appears only on tracks with two sets (e.g. cup 27, tracks 136 / 138 and 11 others).
- **Music glitch at a new track.** Recorded the game's mixed audio (`KARTRECOMP_AUDIO_DUMP=<file.raw>`, analyse with
  `tools/audio-peaks.py <file> --channels 6`) over a whole 4-race CTGP cup: peak 14,670 of 32,767, no clipping, no burst at any stream start
  or lap-3 stream. Not reproduced; needs the track and the moment from the user.
- **Grand Prix finish / ceremony (2026-12-02).** The game opens `BGM_GOAL2_GP`, `BGM_RESULT2_GP`, then the first track's files for the
  ceremony. Its page (`ed_Page_Award`, code at main 0x52cf20 and 0x502180) takes the background from
  `UI/cmn/ending/ym_AwardBG_<first course folder>_00^o.bntx` (1280x720 BC1; a missing file falls back to `Gu_Cloud`, the default sky)
  and the trophy from `Trophy/<name>/<name>.szs`, `<name>` from a table (0x1283300, 26 entries: Kinoko ... Bell, C1_1..C6_2 = the
  Booster Course Pass cups, CrownTrophy, Normal) indexed by the cup id of the FIRST course (`record + 0xc80`; ids of CTGP's courses read
  record 0: Mushroom). The pack has no trophy or background files and its plugin has no trophy strings.
  What is done: `app/src/ctgp_ceremony.cpp` (at import and "Update CTGP DX data") writes, from the user's own files,
  `Trophy/CTGP/<icon>.szs` (the DLC trophy `C1_1` with its emblem, in the three metal textures `DL_C1_1_Metal_Alb.1-3`, replaced by the
  cup icon `ym_CupIcon<icon>_130x130^h`, blocks re-encoded, Yaz0 repacked) and `ym_AwardBG_CT_xx_00^o.bntx` (the course picture's BC7
  blocks, 288x164 of the 304x256 atlas, same container). Engine: site `award_trophy` (main 0x502278, before `str w8, [x19, #0xac]`)
  sets the trophy index to 12 (`C1_1`) when the first course is CTGP's and the patched file exists, and `CtgpDx::RedirectRomfsPath` makes
  the file layer serve `Trophy/CTGP/<icon>.szs` for `Trophy/C1_1/C1_1.szs` meanwhile. Needs the DLC (the trophy comes from it).
- **Highlight reel only shows the last race:** not tested yet (`local/exp/hltas.py` is the vanilla script; the post-race menu needs timing for
  race 4).
- **Speed vs engine class** (docs/dev/NATIVE_PERF.md, 2026-12-01): game-thread CPU per frame 3.58 ms at 50cc, 3.73 at 150cc (+4%), 3.95 at 200cc
  (+10%), spread over game blocks, graphics-call handling and copies; no single function. All earlier TAS benchmarks were 50cc.


## 2026-12-02: black Kingdom Way, blank flyover emblem, Vulkan validation

- **CT_34 (Kingdom Way) rendered black** (HUD fine, no 3D, karts invisible). Cause: the first race frame uploaded more than one
  frame's part of the 256 MB upload ring (128 MB; the track's model is 59 MB), the draws that did not fit were lost for good. Ring is now
  512 MB (256 MB when the driver will not give that), and a full ring logs a warning (`upload ring full`). Other tracks tested fine
  (cups 27, 28, 30, 33, 36, 39 first tracks).
- **Course introduction ("flyover") showed a blank white circle instead of the cup emblem:** the import never copied CTGP's cup icon files
  (`UI/cmn/race/ym_CupIcon<Boo|...|Coin>_{130x130^h,Line128x128^s,Line^s,Nml^l}.bntx`, 64 files; `kCtgpCupIcons` was unused). Import now
  copies them and "Update CTGP DX data" adds them to an existing import (needs the CTGP zip once). Checked: the Ice Flower emblem shows.
- **Vulkan validation** (layer from the Arch package, `VK_LAYER_PATH` + `VK_LOADER_LAYERS_ENABLE=*validation*`, first races of six CTGP cups):
  the same few messages on every track and nothing track-specific: vertex attribute `R8_UINT`/`R8G8B8A8_UINT` read as float
  (VUID-08733, game vertex formats), the motion-vector shader's debug image `vis_out` declared `rgb10_a2` but bound as `rg16f` (never
  written unless `KARTRECOMP_MV_DEBUG`), a 3D-image barrier `layerCount` warning, unconsumed outputs, objects left at device destroy.

## 2026-12-02 (evening): ceremony trophy off by default, bloom at supersampling
- The DLC trophy with the cup's emblem (H_AwardTrophy, `Trophy/CTGP/<icon>.szs`) is **off by default** (`KARTRECOMP_CTGP_TROPHIES=1` turns the engine hook and the launcher's file making on): the user saw the game's own emblem over ours, and the log had 8 "call to null" recoveries when the ceremony scene was built, so other parts of the scene still follow the course record's cup (Mushroom for CTGP courses). The ceremony background (first track's picture) stays. To finish the trophy: find every read of the cup in the ceremony scene (0xc80 loads at 0x501a00 / 0x502274, the 2D trophy panes `L_Trophy_*`) and make them agree, or patch the Kinoko trophy's emblem instead of switching to the DLC one.
- Music glitch on the second race: a 3-race CTGP Grand Prix audio dump (`KARTRECOMP_AUDIO_DUMP=au.raw`, `tools/audio-peaks.py`) shows no clip, burst or dropout at the start of race 2 (levels match race 1); not reproduced in the signal.
- DLC page: R / L / d-pad paging reaches the CTGP cups in a scripted run (Boo, Blooper, Bell ...); the report could not be reproduced.

## 2026-12-16: CTGP DX alone = as on a console; extras moved to More than CTGP
- The import and "Update CTGP DX data" no longer write ceremony files into `CTGP DX Cups`; the single stick press for the music switch and the
  ceremony trophy hook are on only with `KARTRECOMP_MORE_CTGP=1` (set by the launcher when the More than CTGP plugin is enabled). Details in
  docs/MORE_THAN_CTGP.md, "The plugin's extras on top of CTGP DX".
- Ceremony trophy: the DLC trophy also has the emblem in `DL_C1_1_Metal_Spm.1-3` (seen in game: the silver trophy showed the Golden Dash
  Cup's mushroom although `Metal_Alb` was painted); both sets are painted now.
