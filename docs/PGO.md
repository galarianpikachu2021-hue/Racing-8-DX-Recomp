# Profile-guided optimisation of the game code

When an install has a clang profile next to its hot block list, `kartrecomp-setup` compiles the game with it. The profile
lives at `data/mk8d-<version>/game.profdata`.

Measured on Windows (7800X3D, native renderer, game at 60 fps) with the beta 5 code. The profile was recorded on the first race
of cups 1, 4, 7 and 11, and tested on cups 3, 6 and 10, which it never saw. Each test ran a TAS race 3 times with the profile
and 3 times without. The game's CPU threads used 10.7%, 11.6% and 11.3% less CPU time over the same 190 s, and the runs
with and without the profile never overlapped.

- Fast code builds use the profile, with or without direct memory. Other builds ignore it.
- Without a profile, nothing changes.
- The profile is not stored in this repository. It weighs ~35 MB, and it only fits the generated code it was recorded on,
  so it has to be recorded again whenever that code changes (below). It ships in the release package.

## Recording a profile

Use the toolchain and the exporter of the release, so the profile matches what players compile.

1. **Build an instrumented game.** Run `kartrecomp-setup` as usual with these variables:
   ```
   KARTRECOMP_EXTRA_CFLAGS=-fprofile-generate
   KARTRECOMP_EXTRA_LDFLAGS=<toolchain>/lib/clang/<version>/lib/<windows|linux>/libclang_rt.profile-x86_64.a
   ```
   - The flags are part of the build stamp, so the game is compiled again.
   - The runtime library only has to be named when the link step does not pull it in by itself. llvm-mingw needs it.
   - Linux: the shipped toolchain has no profile runtime; take `lib/clang/20/lib/x86_64-unknown-linux-gnu/libclang_rt.profile.a`
     and `bin/llvm-profdata` from the same LLVM 20.1.8 release (`packaging/make-toolchain.sh` downloads it), and add
     `-Wl,-u,__llvm_profile_runtime` before the library: the link does not go through clang's `-fprofile-generate` driver step, and
     without it the part of the runtime that writes the counts at exit is never linked (no `.profraw` appears).
   - Add `write-profile.o` (from `tools/pgo/write-profile.c`, `clang -O2 -fPIC -c`) to `KARTRECOMP_EXTRA_LDFLAGS`: since 2026-12 the
     engine ends with `_Exit`, which skips the runtime's own writing at exit.
   - Paths in these variables are split at spaces: use paths (or links to them) without spaces.
2. **Play the instrumented game.** Set `LLVM_PROFILE_FILE=<empty folder>/%m.profraw` and play, by hand or with a TAS
   (`tools/make-menu-tas.py`), then quit the game normally.
   - Set `KARTRECOMP_PROFILE_WRITE_AT=<seconds>` too: the counts are written that long after the start, one `.profraw` per game
     module ("write-profile: written" on the terminal). Further runs add to the same files.
   - Cover what players do: several courses and several cups. The profile only speeds up the code it has seen. The
     numbers above come from the first race of cups 1, 4, 7 and 11 (`make-menu-tas.py --cup=0`, `3`, `6`, `10`).
   - Keep the display clock at 60 Hz (`KARTRECOMP_VSYNC_HZ` unset). Loading screens take real time, so an uncapped game
     plays more frames during them, and the TAS's cup choice lands too early: every race ends up on Mario Kart Stadium.
3. **Merge** with the toolchain's `llvm-profdata`:
   ```
   llvm-profdata merge --sparse -o data/mk8d-<version>/game.profdata <folder>/*.profraw
   ```
   `--sparse` drops the functions that never ran, with the same counts: 34 MB for 4.0.1 on the beta 5 code.
4. **Build again without the variables.** The profile changes the build stamp, so every piece is compiled with it.

Sources are passed to clang relative to the cache folder, so a profile recorded in one install folder matches any other.

## When to record it again

Record again after any change to:
- the exporter or recompiler output;
- the hot block list;
- the toolchain's clang version.

A function whose code no longer matches its profile is compiled as if there were no profile, silently: the warnings are
off, as there would be one line per function. To count the misses, build once with `KARTRECOMP_EXTRA_CFLAGS=-Wbackend-plugin`.

## Linux check (2026-11-27, PR #54 on the local `prtest` branch)
Linux 4 cores, uncapped, cups the profile never saw: main thread -11.0 / -15.2 / -9.1 % (cups 2/5/9, 2 runs each, no overlap). A
Linux profile has to be recorded with clang 20's `libclang_rt.profile.a` and `llvm-profdata` and linked with
`-Wl,-u,__llvm_profile_runtime` (without it no `.profraw` is written). Recorded profile: `local/exp/pgoprof/game.profdata` (37 MB,
cups 0/3/6/10). Shipping a profile per game version is a release decision (size ~37 MB each).

## Delivering profiles (plan, 2026-12-02)
A profile is used when the game is compiled (Setup), so it cannot be a `launch.env` setting. Plan: pre-made profiles published as release
assets, one per (game version, engine stamp), `game-<version>-<stamp>.profdata` plus a small index; Setup downloads the one that matches,
checks its SHA-256 and compiles with it; no match or no network = the normal build. This keeps installs small and never applies a profile
recorded for different generated code (a profile is only valid for the code it was recorded on, so one is recorded per release build and
platform: `local/exp/pgoab.sh` on Linux). Open: whether a profile (derived from the generated code's structure, no game bytes) may be
published (LEGAL.md), and the Setup download step (not written yet).

## Check of the Linux profile on the v0.2.5 build (2026-12-02)
Same game built twice from scratch with the release candidate AppImage (without / with `game.profdata`, recorded 2026-11-27 on cups 0/3/6/10
of 4.0.1; the generated code had not changed since), same engine, 4 cores, uncapped, game-thread CPU per frame (`mainus.sh`, A/B alternated):
- 150cc Mushroom Cup (in the training set): 3.59 -> 3.06 ms (-15%), 182 -> 204 fps.
- Cups the profile never saw (150cc): Flower 3.69 -> 3.00 ms (-19%), cup 5 3.66 -> 3.33 (-9%), cup 9 3.29 -> 3.13 (-5%).
- Time Trial: 244 -> 275 fps (+13%). 4-player split-screen: 4.28 -> 3.55 ms (-17%) and 4.04 -> 3.74 (-8%).
No scenario got slower. Setup with the profile takes ~30 s longer (233 s vs 201 s here). Setup hides clang's profile-mismatch warnings
(`-Wno-backend-plugin`), so a stale profile shows up only as a smaller gain: re-measure after any change to the generated code.
Not measured: 2-player, Wireless Play, the Grand Prix menus and credits, CTGP DX.

## Recorded again for v0.2.6 (2026-12-09)
The generated code changed after the 2026-11-27 recording (quiet FP forms, new hook points), so the profile was recorded again on the current
code: six runs at 150cc on 4.0.1 (4 players: CTGP track 0, cups 2 and 4; 1 player: cups 1 and 8; 2 players: cup 0). Compared on a desktop PC
held at Steam Deck-like clocks (not a Deck), 4 players, 150cc, `KARTRECOMP_VSYNC_HZ=120`, 2 alternating runs each, ms per frame over game
frames 4300-4900:
- CTGP track 0 (in the training set): no profile 18.15, old profile 17.64, new profile 16.79.
- CTGP cup 22 (not in the training set): 18.12, 17.12, 16.87.
- Cup 3 (not in the training set): 13.91, 13.18, 12.79.
The old profile still gives most of the gain where it was not trained. Two runs of the same build differ by up to about 0.7 ms.
