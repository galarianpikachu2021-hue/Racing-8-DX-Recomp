# Native performance project (branch `native-perf`, local)

Goal (user, 2026-11-11): make the CPU side fully native, strip the emulated console OS layer down to what the game needs
(LASRecomp-style static program), keep the testing loop fast, and run well on Intel integrated GPUs (laptops, Windows and Linux).
Strict rule unchanged: no JIT anywhere.

## Measuring

- Scenario: `tools/make-menu-tas.py --effects` race, `KARTRECOMP_NO_MODS=1`, native renderer without scaling, profile from 60 s for
  60 s (CPU mode). `local/exp/ab.sh <label> <module dir>` runs one race with the release engine (`local/game/mk8d-engine`, v0.2.3,
  stamp `d201f1ec0e-abi6`) and a module folder, restores the configs, and prints fps (PERF lines 45-135) and the core-0 split.
- Run-to-run noise is larger than first thought: nc1 alone gave 30.2, 30.2, 30.7 and 32.5 k core-0 samples (computer karts and items
  differ per race). Whole-run totals only resolve changes above about 3%; the per-category shares are steadier. Use 3+ runs each.
- Caveat: the `--effects` TAS wedges the player's kart on the wall after the first turns in every build (shots at frames 5400-8100),
  so the profile is 11 computer karts plus a stuck player. Valid for A/B, but fix the TAS before quoting absolute numbers.
- `tools/profile-report.py` fixes (2026-11-11): symbols of `recompiled_*.so` are now read; file offsets are translated through the ELF
  LOAD segments (lld places code 0x1000 above its file offset, which had shifted every name to a neighbour: profiles symbolized before
  this showed `recomp_ginv`/`recomp_aes_sbox` where the memory helpers were); map paths may contain spaces.

## Fast experiment loop (no 2.5 h rebuilds any more)

The setup build keeps every object in `<cache>/kartrecomp/build-work/<module>/{src,obj}` and the link line in `image.link.rsp`.
- `local/exp/relink.sh <recomp_export.c> <out dir>`: one changed `recomp_export.c` (the module's dispatcher), compiled and relinked in
  about 2 s.
- `local/exp/build_main.sh <dir> [jobs]`: recompiles all of `main`'s split units from `<dir>/src` (hot -O2, cold -O0, like the builder)
  and links a module folder: about 5-10 minutes on 5 jobs. Rewrites of the generated C (`local/exp/tools/*.py`) are tested this way
  before they go into the generator (`core/recompiler/arm64_to_c.h`).

## Baseline (release engine + 3.0.4 modules, 2026-11-11)

60 fps throughout except a one-second 54. Core 0 (game main thread), about 31.4-31.9 k samples per 60 s:

| share | what |
|---|---|
| 42-43% | game code (generated blocks) |
| 29-30% | guest memory helpers (`recomp_load64` 12%, `recomp_load32` 6%, `load8` 3%, pairs, stores) |
| 11.6-12.2% | dispatch (`recomp_image_run_slice` 10%, `recomp_lookup` 1.4%) |
| ~9% | engine host code (NVN hooks, kernel/HLE, stripped binary) |
| ~5.5% | libc / vdso |

Where the time inside the hot helpers goes (leaf-IP histogram; a sample lands on the instruction after the stalling one):
- `recomp_load64`: 74% on the read of the guest data itself, 10% on the page-table entry read, the rest in the range checks.
  So the memory helpers are mostly cache misses on the game's own data. A 1:1 native mapping (host address = base + guest address,
  suyu's fastmem arena already exists and is mapped in this build) saves only the table read: about 3-4% of core 0. Inlining the fast
  path into the blocks would also save the call and the checks.
- `recomp_image_run_slice`: more than half of its samples on the read of the block index (8 bytes per guest instruction, about 40 MB
  for `main`), i.e. a cache miss per dispatch.

## Experiments

| experiment | result |
|---|---|
| dc1: shared 8,192-entry cache of recent targets in front of the block index (`recomp_export.c`) | **worse**: core 0 +7% (33.8 k vs 31.4-31.9 k), dispatch 15% vs 12%. The table is written by three game threads and its lines bounce between cores. Dropped (likely also why the earlier dispatch cache was reverted). |
| cc1: chain conditional branches (216 k two-way exits in `main` tail-call their targets instead of returning to the dispatcher) | **neutral**: core 0 31.1 k / 32.3 k vs 31.4 k / 31.9 k; dispatch share 12% -> 7.4%, but game code rose by the same amount (the block-index miss is replaced by misses and mispredicts in the chained code). Same outcome as the old block chaining. |
| nc1: on top of cc1, BL as a native C call with a guarded direct continuation (176,702 BLs in `main`, depth counted in the unused `fm_reserved` field, capped at 48), so a RET does not go back to the dispatcher | **about -1%, within the noise** over 6 runs (30.2, 30.2, 30.8, 32.5, 30.8, 31.5 k; mean 31.0 k) vs 5 baseline runs (31.4, 31.9, 31.5, 31.2, 30.4 k; mean 31.3 k). The first two runs suggested -4.5%: luck. Dispatch share 12% -> 6.4% is steady. Fully static, 60 fps, same picture and log errors. |
| nc0: native calls WITHOUT conditional chaining | **worse**: 31.9, 32.1, 35.0 k. Each conditional branch in a callee returns to the dispatcher, which unwinds every native frame, so the continuation is lost and the extra call costs. Native calls only make sense together with conditional chaining. |
| im1: on top of nc1, the plain loads' fast path inline in the hot (-O2) pieces only (an older whole-image inline was 14% slower from code growth) | **no gain**: 30.4 k / 31.6 k vs nc1 30.2 k / 30.2 k; helpers drop to 8% but game code rises to 70%: the stall is the guest data, wherever the load sits. Dropped. |

## Plan (ordered by expected gain per effort; revise with each result)

1. Fewer dispatcher round trips: chain conditional branches (cc1), then a return-address stack so RET goes straight to the block after
   the matching BL (per-thread, small, falls back to the dispatcher on a mismatch). BR/BLR through a per-site inline cache.
2. Inline memory fast path in the generated code, against the 1:1 arena (`base + va`, one bounds check, fallback to the helper).
3. Kernel/HLE layer: measure first (the HLE kernel and services are under 1% of core 0 in this profile; the host share is mostly the
   NVN hooks). Stripping the OS layer is a cleanliness and start-up/compatibility goal more than a frame-time one; do it where it
   removes work per frame (SVC paths per frame, scheduler wakeups).
4. Intel integrated GPUs: needs its own measurement (GPU time per pass at 720p/1080p, render scale defaults, FSR 1 for upscaling,
   shader/pipeline cache warm-up); no Intel hardware here, so build a test path that logs per-pass GPU time and ask the user to run it.

| ci1: on top of nc1, a 4-byte compact copy of the block index (20 MB instead of 40) | **no gain** (30.6 / 30.5 k). Dropped. |
| np1 (engine, fork `arm_recomp.cpp`): the per-dispatch shared atomic `early_dispatches` add (2.4% of core 0, `lock xadd` bouncing between three threads) now stops counting after 64; the per-dispatch FP-mode read (`stmxcsr`, ~1.9%) only after entry, a serviced SVC or a host hook | engine share of core 0 9.4% -> 7.7% in all three runs; totals 30.7 / 30.7 / 30.6 k vs nc1 30.7 / 32.5 k in the same session. Kept (in patches/suyu on this branch). |

Huge pages for guest memory are active in the engine build (log: `MADV_HUGEPAGE on the 4096 MB backing mapping: ok`).

## Conclusions so far (2026-11-11)

- The game's main thread is bound by cache misses on the game's own data (about 20% of core 0 sits on those loads) and on the
  dispatcher's block index. Removing instructions around them (inline helpers, a 1:1 mapping, conditional chaining) moves the stall
  instead of removing it.
- What does help is not touching cold data at all: native calls (nc1) skip the dispatcher and its index read on every RET
  (dispatch 12% -> 6.4% of core 0; 2-4% net, within the noise of single runs), and the engine fixes (np1) drop 1.7 points.
- The emulated OS layer is cheap per frame here: HLE kernel/services under 1% of core 0, the engine's own code 8-10% (NVN hooks,
  the dispatch loop). Stripping it is worth doing for simplicity and start-up, but it will not give a large frame-time gain on its own.
  Next in the same spirit: BLR/BR through a per-site cache of the last target (no shared lines), and a compact block index
  (4-byte entries, or an index of block starts only) so the remaining dispatches touch less memory.
- nc1 goes into the generator (`ChainTo` for BL in `core/recompiler/arm64_to_c.h`) behind an exporter switch, default off until it
  has had a full play test, then on with a new module stamp (users rebuild their game once).

## Intel integrated GPUs: shader capabilities from the device (np2, 2026-11-11)

The native renderer translated every shader with a fixed desktop profile (64-bit floats, fp16, int8/16/64, full float controls,
typeless image loads, subgroup vote), never asking the GPU. Intel Xe integrated GPUs (Tiger Lake and later) have no 64-bit floats,
so any shader using them would fail to build or misrender there. Now `core/nvn_host/shader_translate.{h,cpp}` has
`ShaderDeviceCaps` (defaults = the old assumptions) and the Vulkan backend lowers it from the real device right after creating it
(`shaderFloat64/Int64/Int16`, `shaderFloat16/Int8`, float-control properties, demote, formatless storage reads, subgroup vote), with
one log line: `nvn-host vulkan: shader caps fp64=... fp16=...`.
- On this AMD card (RADV) every capability is present except independent denorm/rounding modes (RADV reports them as not
  independent): the old profile claimed those too, so the new one is also more correct on AMD. Race fully static, 60 fps, same errors.
- Test switch `KARTRECOMP_SHADER_CAPS_OFF=fp64[,fp16,int8,int16,int64,float-controls,demote,typeless,vote]` simulates a smaller GPU
  here. With `fp64` off (Intel Xe's profile) the race renders correctly (screenshots checked) at 60 fps.
- Still to check on real Intel hardware (none here): driver compatibility of the present path and HDR, GPU time per frame at
  720p/1080p, sensible defaults (render scale, FSR 1) for laptops. The Vulkan requirement itself is met by Intel's Mesa (ANV) and
  Windows drivers on Gen9 and newer (Vulkan 1.3, dynamic rendering).

## Generator switch (2026-11-11)

`kartrecomp-export --native-calls` emits the nc0 form from the generator (`NativeCallTo` in `core/recompiler/arm64_to_c.h`;
`export.json` records `"native_calls"`); checked block by block against the post-processed source (120,449 blocks, identical).
Default off and NOT recommended on its own (nc0 is slower); it would need conditional chaining in the generator too, and even then
the measured gain is about 1%. Left in as the record of the experiment.

## Where this leaves the "100% native" plan (honest numbers)

On this PC the game thread spends, per 60 s of the effects race, about 31 k samples: roughly 45% in the game's own code, 30% in
memory accessors (three quarters of that is waiting for the game's data, which any native build also waits for), 12% in dispatch,
8-10% in the engine (NVN hooks, dispatch loop) and under 1% in the emulated kernel and services. Everything that is emulation
overhead in the strict sense (dispatch, the accessor checks, the engine loop, the kernel) adds up to roughly a quarter of the
thread; a LASRecomp-style rebuild could remove part of that, not multiply the frame rate. The four experiments that attacked it
directly (target cache, compact index, conditional chaining, inline loads) gave 0 to -1%, the engine fixes (np1) about 1.5 points.
The bigger lever for laptops is the GPU side (Intel iGPUs) and the frame-rate cap: this CPU is at 50-60% load on the game thread.

## Laptop estimate from this PC's numbers (2026-11-11, no Intel hardware here)

- GPU: a race frame costs 1.5 ms on the RX 9070 at 1440p (scene 1.35 ms; log line `GPU frame time (race frames ...)`, which appears
  when an upscaler is selected). The Switch renders this game on about 0.4 TFLOPS; an Iris Xe iGPU has about 2 TFLOPS and an Arc
  iGPU (Meteor Lake and later) about 4. Scaling by compute and memory bandwidth (9-17x below the 9070) gives roughly 5-8 ms at 720p
  and 12-23 ms at 1440p on Iris Xe: 1080p or lower with FSR 1 should hold 60 fps on the GPU side.
- CPU is the tighter side on laptops: the game thread uses about half of one Zen 5 core at 5.5 GHz here; a 4-core laptop CPU at
  4 GHz with older cores is roughly 1.6-2x slower per thread, i.e. close to a full core. That is where the CPU work in this
  document matters for the laptop goal, and why the per-dispatch engine fixes (np1) are worth keeping even at 1-2%.
- So for laptops, in order: (1) shader capabilities from the device (done, np2), (2) a laptop preset in the launcher (render
  scale 67% + FSR 1 at 1080p output, frame generation off), (3) a real Intel test by the user with `KARTRECOMP_PROFILE` and the
  GPU-time log line, (4) further CPU savings.

## Memory (2026-11-11): 5.2 GB -> 2.7 GB in a race

Measured with `local/exp/memrun.sh` (smaps snapshots grouped per mapping at 30/60/100/130 s; `zeroscan.py` counts all-zero pages in
the guest-memory memfd; gperftools' heap profiler + `heaprep.py` for the host heap). Effects race, no mods, release engine:

| step | game RSS | what |
|---|---|---|
| baseline | 5.2 GB | guest memory 3,178 MB resident, host heap 1,444 MB |
| mem1: hole punching | 3.65 GB | 74% of the resident guest memory was all-zero: the emulated kernel memsets every page it hands out (`HostMemory::ClearBackingRegion`). On Linux a zero fill of whole pages now punches a hole in the memfd (`fallocate(PUNCH_HOLE)`): freed, reads back as zero. Guest memory 3,178 -> 1,687 MB. |
| mem2: lazy fiber stacks | 3.23 GB | every emulated thread had two zero-initialized 2 MiB stack arrays (thread fibers too, which never run on them): ~415 MB, 200 of it for the emulated OS's service threads. Now `VirtualBuffer` (mmap/VirtualAlloc, backed when touched) with MADV_NOHUGEPAGE, only for fibers that run code. |
| mem3: `TCMALLOC_AGGRESSIVE_DECOMMIT=true` | 2.7 GB | tcmalloc kept ~580 MB of freed memory from the loading peak; this returns it. fps unchanged; CPU cost not yet A/B-tested, not yet a default. |

All three: fully static, 60 fps, same log errors (10-11) as before.
Still open: 874 MB of the guest memory is still all-zero (the game zeroing its own buffers: an SDK-level `memset` replacement that
punches holes for whole zero pages would catch it; that is the native-SDK direction), the host-side copy of suyu's emulated GPU
(`Tegra::GPU`, memory manager, macro engine: ~40 MB, unused with the native renderer), and the speculative shader builder (~160 MB
with the driver's compiler). Windows: hole punching is Linux-only (Windows keeps memset; `DiscardVirtualMemory`/`VirtualAlloc(MEM_RESET)`
would be the equivalent), the fiber-stack change applies to both.

## Steam Deck logs (2026-11-25): per-draw CPU cost

A Deck race (4.0.1, handheld quality, 800p to 1440p) was CPU-bound: frame time about 12-13 ms + 10.5-11.5 us per draw, the same at 800p
and 1080p (1,000 draws = 43-44 fps). `GPU frame time` in the log includes the gaps while the CPU records (the frame is submitted in
parts), so it overstates the GPU there. The Deck's game thread is busy, then waits for the worker that records (54% of its sleeps) and the
thread in `nvnQueueSubmitCommands` (18-20%).

Reproduction here: `local/exp/deckbench.sh <label> <engine>` (4 cores, 720p, `KARTRECOMP_NVN_NO_PACING=2700` lifts the cap from frame 2700
on, average over frames 3000-9000; same shape as the Deck, 2.9x faster). `local/exp/decktab.py <log>` tabulates fps against draws;
`local/exp/waitcorr.py <wall profile> <engine>` shows who runs while the game thread sleeps.

| step | ms/frame |
|---|---|
| before | 7.29-7.73 (5 runs) |
| d1: hook table without locks, recording calls without the model lock, submit outside it, fewer static-buffer probes, old lists freed on the render thread | 6.55-6.86 |
| d2: `Command` 400 -> 136 bytes | 6.0-6.7 (9 of 10 runs; one run was 8.8 from frame ~4200 on, unexplained) |

`program_lock` is taken after `State::lock`, never before: the first d1 held it across `Append` and deadlocked within a minute.
`KARTRECOMP_HUGE_CODE=1/2/3` (2 MiB pages for the game's code / + its tables / + all modules, about 0.5 GB more memory): no clear gain on a Ryzen 9700X;
off by default, to be tried on the Deck (Zen 2, small TLBs).

Deck, second log (beta5c engine, same 1080p + FSR 3 settings, a 3840x2160 window): game-thread hook time 4.8 -> 0.5 ms a frame; fps at matching
draw counts 400-600: 53.2 -> 54.6, 600-800: 49.5 -> 53.3, 800-900: 45.5 -> 52.5, 1000-1200: 40.9 -> 45.4 (5-second samples, 3-9 each). Fit:
12.5 ms + 11.1 us/draw -> 14.5 ms + 6.7 us/draw (the fixed part rests on 25 samples). The profile in that upload was the first session's (same
mapping addresses and AppImage mount name): `KARTRECOMP_PROFILE=180,40` writes nothing when the game closes before 220 s, and the old file stays.

Deck, third log (beta5d, 1280x800 window, 3D 1080p + FSR 3, KDE desktop mode): the render thread's record time fell 13-25% at the same
draw counts (1,000+ draws: 16.0 -> 13.5 ms), but fps at matching draw counts did not move (300-600: 57.7, 600-800: 54.8, 800-1000:
51.1, 1000+: 45.2). The render thread was not the limit. CPU profile (60-100 s): game thread 78% busy, render thread 50-68%, the
game's workers 0x65/0x66 20-30% each. A local wall profile (`deckbench.sh`, engine-t2, `KARTRECOMP_PROFILE=65,20,wall`) shows the game
thread asleep 29% of the time, 88% of that in `SyncArbiter::AddressWait` (the game waiting on its own worker 0x66, which runs 52%
of those sleeps); 11% of the sleeps have no engine thread running. 3 cores instead of 4: +12% frame time; 6 cores: no change. On the
Deck, dispatch (`recomp_lookup` 7.2%, `RunThread` 6.7%, `recomp_image_run_slice` 4.3%) is about 20% of the game thread, against
about 13% here. Next: a wall profile from the Deck (`KARTRECOMP_PROFILE=60,40,wall`) and a run in Game Mode.

## Cross-module native calls (XM1, 2026-11-25)

Deck wall profile (log 5): the game thread is the limit, running 81% of the time; of that 66% game code, 19% dispatch, 11% NVN hooks,
4% sync. `KARTRECOMP_DISPATCH_STATS=1` (engine, per thread, logged every 10 s plus an exit breakdown about once a second) showed
why dispatch is so high: the main thread enters the host dispatcher about 4.3 million times a second here (~27,000 a frame), and
**none** of those are main -> main. All are calls from `main` into the SDK (import stubs `br x16`, BLR through tables) and the
returns from it; NVN hooks are only ~16% of them.

XM1 (generator + engine; old modules and old engines keep working, they just never ask):
- Each image gets `recomp_image_extern_v1(fn, lo, hi)`; `recomp_extern_fn(pc)` is the host's entry for an address in another module
  (its block function, from the module's block index), or null for a hooked address (`RecompHooks::MayHook`: hooks, return
  watches, return traps), an unknown one, or one inside the caller's own image (`g_xm_lo/hi`).
- BLR (native calls): a miss in the module's own index asks `recomp_extern_fn`; the existing native-call continuation then runs.
- BR (new): a branch into another module is entered directly at one counted native level (`fm_reserved`), so the import stub's
  call and the callee's RET stay native.
- The block function, never the target module's slice runner: a slice keeps running while the pc stays in its module, so a callee
  returning into a caller of the same module ran the caller's code a level deeper each time (first try: stack overflow at boot in a
  subsdk0 -> rtld -> subsdk0 loop).
- `KARTRECOMP_NO_XM=1` turns it off; it is off while `KARTRECOMP_BLOCK_COVERAGE` / `KARTRECOMP_STRING_WATCH` watch the dispatcher.
- Engine side also: the combined lookup reads each module's block index directly (a miss in a module's own lookup ended in a binary
  search; SDK targets missed three modules first), and the per-core "current pc" slots are one cache line each.

Result here (`deckbench.sh`, 4 cores, a module built like Setup builds it, `gamebuild.sh xm2 --regions ...`): main thread dispatcher
entries 4.3 M/s -> 2.2 M/s; frame time 5.27 / 5.43 ms with XM1 vs 6.02 / 5.79 ms without (same module), installed module 5.90.
Note: `gamebuild.sh` without `--regions` builds a module ~25% slower than Setup's; pass `--regions data/mk8d-4.0.1/hot_blocks.txt`.

XM1 targets (Grand Prix soaks, `gptas.py`, 4.0.1, module `xm2`): all modules as targets crashed twice at frame ~97,000 (near the award
ceremony; an SDK release function at sdk+0x4cd94 got a garbage object pointer, 0x4b52...074b). Without XM1: full pass. Targets sdk only:
pass; sdk+main: pass; main+rtld+subsdk0: crash. So entering rtld or subsdk0 directly is wrong somewhere (not found yet). Default:
`KARTRECOMP_XM_TARGETS=sdk` (all of the measured gain: 5.22 / 5.38 ms vs 5.81 / 6.09 without). Final soak with the default:
109,944 / 109,944 frames, 0 draw-check lines, fully static. beta5e AppImage, engine stamp 347ec6af43-abi6 (Setup rebuilds the game).
The Mario Kart Stadium frame comparison is not deterministic with a module built by `gamebuild.sh` (two runs without XM1 differ in
every frame; races diverge), so pictures were checked by eye only.

## Beta 6 (2026-11-27): engine work off the game's main thread, first native game function

Measured with `local/exp/deckbench.sh` (4 cores, uncapped) and `local/exp/mainus.sh` (main thread CPU us per frame from a 20 s
profile; frame time alone is too noisy for changes of 1-3%).

1. **Inline hooks (XM1 hooked targets, engine only).** A call from generated code into a hooked address (the game's NVN calls, about
   4,300 a frame) used to return to the dispatcher, run the hook there and come back. `enter` now returns a trampoline that runs the
   hooks on the caller's native frame (`recomp_call_hooks` in arm_recomp.cpp) and then the block if no hook took the call. Main
   thread dispatcher entries 2.2 M/s -> 0.5-1.0 M/s; hook-handled dispatcher trips 870 k/s -> ~2 k/s; frame 5.34 -> ~5.0 ms.
   `KARTRECOMP_XM_HOOKS=0` goes back to the dispatcher. Return traps (addresses >= 0xFFFFFFFE00000000) always use the dispatcher.
2. **Parallel submit copies (engine only).** `VulkanShadowBackend::Submit` queues its snapshot copies (uniform, vertex, copy sources)
   and runs them at the end over the submitting thread plus two `NativeSnapCopy` helpers (`SnapshotCopyPool`, jobs split into
   pieces of >= 64 KB; under 256 KB or 4 jobs it copies alone). On the Deck the submitting game thread (which the main thread waits
   for) spent ~1.2 ms a frame copying. Here: submit 0.59-0.61 -> 0.47-0.51 ms/frame. `KARTRECOMP_SNAP_THREADS=0..3` (default 2).
3. **FRSQRTE from a table (generator; Setup rebuilds the game).** `recomp_fp_estimate` searched 9 steps per lane; the same search is
   now precomputed into a 1 KB table in the generated runtime. Checked identical for all 2^32 inputs x 3 FPCR modes x both
   estimates (`local/exp/esttest/t`). Helper share of the main thread 1.1% -> 0.38%.
4. **Native C library on by default.** `KARTRECOMP_NATIVE_LIBC` (memcpy/memmove/memset/memcmp/strlen/strcmp of the sdk answered on
   the host) had no gain while every hooked call cost a dispatcher round trip; with (1) it does: main thread 3436/3437 ->
   3388/3344 us/frame, fps +3.5%. Large zero fills still release their pages (zero punch inside the enabled memset). `=0` off.
5. **Native game functions (`core/arm/recomp/native_game_fns.cpp`, `common/kart_native_fns.h`).** First one: the model bounding
   sphere from bones (4.0.1 main+0xa7536c, 3.0.4 main+0xa70934, found by instruction pattern; the only difference between the
   two is one constant's address, decoded at run time). It is the hottest single game function in a 12-racer race (2% of the
   main thread) and grows with the number of racers. Exactness rules: answers only with round-to-nearest, no traps, FPSR.IXC
   already set, and every input and intermediate zero or within 2^-60..2^60 (so no flag other than inexact can arise and no
   product underflows); FRSQRTE from the same table, FRSQRTS = fma(-a,b,3)*0.5, ARM FMAX/fcsel semantics; it writes the same
   stack frame the game's code leaves (saved registers, merge temporaries, the 12 stack bytes the game copies along) and clears
   v8..v12's upper halves like its epilogue. Otherwise the game's code runs (~7% of calls). The exporter keeps a hook check at
   the function's start inside its hot region (`g_region_hookable`), so this needs the new game build.
   `KARTRECOMP_NATIVE_FNS=verify` computes each answer, lets the game's code run and compares sphere bytes, flags and frame:
   2.7 M calls compared, identical except the saved x30 slot in 3-6 calls per run, which holds the verify mode's own return-trap
   address (two traps 4 bytes apart; real runs have no trap). The first lean version wrote frame bytes 0x48..0x4f, which the game
   never writes; verify caught it. Gain: this function 73 -> ~51 us/frame including fallbacks (~0.6% of the main thread).

CPU racers: the extra work of 11 computer racers (GP vs Time Trial, `local/exp/tttas.py`) is spread over hundreds of functions;
the biggest is the one above at 38 us/frame extra, the top 40 together ~450 us/frame of ~1,800. Most of it is character skeleton
and model work (the 0xa7xxxx animation library), not driving decisions. One function at a time gains well under 1% each.

## After beta 6: render thread (2026-11-27, local only, branch perf-next)

Deck beta 6 log at 1080p: 45-47 -> 53.7 fps at 1000+ draws; the main thread now waits 38% of the time, mostly on the render thread
(record 12-15 ms at ~1,000 draws). Changes, measured with deckbench (record ms/frame, frames 3000-9000, two runs each):
- Render-thread timers read the TSC on Linux too (clock_gettime through the vDSO was 8% of the render thread's samples).
- Vertex uploads are queued (`UploadGpu(..., defer)`) and copied by two `NativeUpload` helper threads while recording goes on
  (`StreamCopyPool`; helpers woken per 128 KB, not per copy); `FlushUploads` before every queue submit waits for the rest.
  Only vertex data: uniform data is read back on the CPU (FindCamera, traces). `KARTRECOMP_DEFER_UPLOADS=0`,
  `KARTRECOMP_UPLOAD_THREADS=0..3`.
- Texture and sampler descriptors are cached per thread for the frame (`CachedDescriptor`, `KARTRECOMP_DESC_CACHE=0`).
- `UpdateUniformBuffer` no longer adds to a shared atomic on every call.
Record 3.21 -> 2.52 ms (-21%), upload 1.1 -> 0.37 ms. Tried and dropped (no gain): a per-frame cache of texture records
(LookupTextureId), a memo of the previous draw's pipeline (pipeline lookups are 0.06 ms a frame). Full GP soak: 109,944 frames,
0 draw-check lines, fully static, unmapped reads 207 (179-210 in earlier soaks), race frames checked by eye on four tracks.

HDR (user: "HDR seems to kill performance"): (1) `DrawHdr` waited for the previous frame's GPU work (`WaitPrevFrame`) on every
frame before rewriting its one descriptor set, so with HDR on the renderer never overlapped recording with the GPU; the real
image now has a set per frame in flight (`kHdrSets`), only generated images (frame generation) still wait. (2) On a window larger
than the picture (the Deck docked: 1080p picture, 3840x2160 window) the HDR shader ran per window pixel; it now runs at the
picture size into `hdr_small` (swapchain format, if it can be blitted and filtered) and is scaled like the SDR picture.
`KARTRECOMP_HDR_FULL=1` keeps the old way. Not measurable on this PC (GPU idle before the next frame; test window smaller than
the picture), checked visually with a 240p picture in a 630x655 window and at 1080p with FSR 3.

Fast exclusives (engine only): LDXR/STXR went through `StandaloneExclusiveMonitor` (one process-wide lock + page-table reads per
operation; about 2.3% of the main thread here, more with the game's worker threads contending). Each game thread (each
`ArmRecomp::Impl`) now keeps its own reservation (address, size, value read) and STXR is a compare-and-swap on the host pointer
(`GetPointerSilent`); pairs (LDXP/STXP), unaligned and unmapped addresses still use the monitor. Differs from a real monitor only
when another thread stores the same value in between (ABA), which value-based lock code tolerates. `KARTRECOMP_FAST_EXCLUSIVE=0`
off. Exclusive share 2.3% -> 1.2% of the main thread; fps +4% in both pairs (188/186 vs 178/183); main-thread us/frame did not
drop (3593/3596 vs 3479/3383: busier per frame, more frames; the metric's noise is about 3%).

Launcher: Output resolution, Graphics quality and Speed limit (Play/Display tabs) now show the in-game menu's choice from
kartrecomp_overlay.ini (`resolution`, `graphics`, `speed_percent`) and write it there when changed (`MainWindow::loadSharedRows`,
`saveSharedRow`); before, the launcher kept its own values while the game used the in-game ones.

Deck logs with perf2 (1080p, 2026-11-27): SDR 57.5 / 57.7 / 55.7 fps at 300-600 / 600-800 / 800-1000 draws; HDR 56.4 / 56.0 / 55.1
(HDR now costs about 1 fps; "HDR pass at picture size: yes" with the 3840x2160 window). RL1 (inline block-index lookup in generated
code) was tried and reverted: recomp_lookup 2.3% -> 1.5% of the main thread, the same time reappeared as game code (the index read is
the cost, not the call); fps unchanged.

Steam Deck profile removed (user: the Deck is fast enough now): the launcher no longer reacts to steamdeck=1 / --steamdeck / Steam's own
SteamDeck=1 (which had forced handheld quality, an 800p output and no frame generation on the user's Deck); the engine ignores
KARTRECOMP_DECK. The in-game Graphics quality row still offers Low.

## Engine class (cc) costs CPU (2026-12-01)

`tools/make-menu-tas.py --cc=N` (0 = 50cc, 1 = 100cc, 2 = 150cc, 3 = Mirror, 4 = 200cc; the class list is vertical) and `local/exp/cctas.py`
(CC=<n>) pick the class. **Every earlier TAS benchmark and profile raced at 50cc.** Uncapped, 4 cores, 4.0.1, plain race, game thread
(`mainus.sh`, 20 s profile from 65 s): 50cc 3,582 us/frame (186.7 fps), 150cc 3,732 (174.5 fps, +4%), 200cc 3,945 (168.8 fps, +10%).
Function diff 200cc vs 50cc (`fndiff.py`): the extra is spread over the NVN hook handlers, memcpy, ReadBlock and a dozen game blocks
(each +5-20 us); no single hot function. Part of it is the different track sections reached in the window. On a 60 fps-capped PC with headroom
nothing shows; on the Deck (main thread ~80% busy) 200cc has less margin. Benchmarks that matter for the Deck should be run at 150cc.


## Steam Deck LCD pass (2026-12-09)

Simulated, not run on a Deck: 4 cores of the desktop CPU held at 1.9 GHz (earlier Deck logs: this PC was 2.9x faster), 720p, Mesa's
shader cache off, storage slowed to a memory card (95 MB/s, 600 us) or eMMC (250 MB/s, 200 us). Mostly one run per setting.

| what | before | after |
|---|---|---|
| gaps over 25 ms in the race | 20 | 1 |
| first course load, memory card | 5.8 s | 3.5 s, 2.6 s from the second start on (read ahead) |
| engine CPU over 30 s of racing | 41.6 s | 37.7 s |
| of it the thread with the game's reverb | 2.56 s | under 0.65 s |

- **Native functions** (`common/kart_native_fns.h`, `core/arm/recomp/native_game_fns.cpp`): Yaz0 unpack (streamed, whole) and pack, the
  resource name list and the lookup by name. Found by a hash over the whole function (4.0.1 and 3.0.4). `KARTRECOMP_NATIVE_FNS=verify`
  runs the game's code too and compares: 0 mismatches over 131,072 lookups, 131,072 list inserts, 512 + 64 unpacks, 32 packs.
- **Quiet FP forms** (`recomp_fpq_*`, `arm64_to_c.h`): the native FP fast path needs FPSR.IXC set already. A thread that only works on
  zeros never sets it and took the software bodies for every operation. With the flag clear the operation now runs natively and the
  host's inexact flag decides IXC; tiny results are kept too. Compared with the exact bodies on random and special inputs, value and
  FPSR: 17.5 M scalar and 6.9 M vector results kept, 0 differences.
- **Read history** (`kart_runtime/read_history.h`): `KARTRECOMP_READ_AHEAD_MB` (0: only record). Less or nothing is read ahead when
  under 6 or 4 GB of memory are free.
- **Shader preparation in the background** when `prepared.txt` beside the pipeline cache names another driver, device or list: one
  quarter of the threads at low priority, one thread during races. The list now also gives the motion-vector variants (1,702).
- GPU: about 4.2 ms per frame at 720p without upscaler on the RX 9070 held near 530 MHz. Scaled by shader count that is about 10 ms
  on a Deck: an estimate only.
- In verify mode `sphere-from-bones` can report a mismatch where only the saved x30 differs (a return trap address, which exists only
  in that mode): the result is the same.
- Still there: about 215 ms for a course's first frame, shown behind the loading screen; a character or item effect whose shader is
  not in the list compiles once (16 ms here).


## 4-player split-screen at 1080p (2026-12-09/10)

Goal: a steady 60 fps on a Steam Deck LCD. **Simulated, not run on a Deck**: 4 CPUs of the desktop held at 1.9 GHz, the GPU (RX 9070) at
its lowest clock (about 500 MHz), 150cc, High, game version 4.0.1 with `split60`. CT 22 and CT 24 are CTGP tracks (the heaviest found),
cup 3 a normal one.

**The hitch every 64 frames.** Average frame rates hid it: capped at 60 a race ran at 60.00 fps, but once a second a frame took about
30 ms. Every 64 frames a background thread of the game thins out the last second of kart movement for the replay (17 ms of work at this
clock). It has a lower priority than the main thread, but ran on one of the game's virtual cores until it was done, while the thread it
had displaced held a lock the two others wait for. Cause: the scheduler's request to give the core back got lost when it came while the
thread was just starting to run (`RunThread` cleared the flag on entry, or the request went to the runner of the thread before it), and it
is made only once. Fixed in `ArmRecomp::RunThread` and `RecompExecutor::Run`. Frames 2,200 to 5,200, one run each:

| 4 players | over 25 ms before | after | slowest before | after |
|---|---|---|---|---|
| CT 22 | 34 | 1 | 36 ms | 28 ms |
| CT 24 | 14 | 0 | 32 ms | 24 ms |
| cup 3 | 22 | 0 | 29 ms | 20 ms |

A second run of CT 22 and CT 24 with the fix had 2 and 0. Single player had none before or after.

**Those runs used a game compiled with a speed profile (PGO), which Setup does not do.** The same test with a game built as Setup builds it
(no profile, final engine; no "before" run was made with this build): CT 22 59.92 fps, 8 frames over 25 ms, slowest 48 ms; CT 24 60.00 fps,
1, 34 ms; cup 3 60.00 fps, 0, 22 ms. So normal tracks hold 60 in this simulation and the heaviest CTGP track nearly does. The tables below
are from profiled builds too.

When watching test runs: `KARTRECOMP_NATIVE_SHOTS` stops the game for about 425 ms per picture. `local/exp/hitchper.py <label>` lists
the slow frames of a traced run and how far apart they are.

**Game thread** (uncapped, ms per frame; three alternating runs each):

| | CT 22 | CT 24 |
|---|---|---|
| start of the night | about 15.9 | 13.6 / 12.8 / 15.7 by section |
| 64-byte draw commands, repeated state skipped, direct calls | 14.8 | 12.9 / 12.5 / 15.0 |
| no global lock on the draw path, program lookup by address, `bind-material` | 13.8 | 11.9 / 11.3 / 13.7 |

**GPU**: a barrier followed every render pass (about 260 in a frame). Now `EndPass` puts it off until a draw reads, or a pass draws into,
something used since the last barrier, per mip level (`FlushPasses`, `NoteSampled`, `UsedSinceFlush` in `vk_shadow_backend.cpp`): about 150
are left. GPU busy time per frame, as the kernel counts it: 6.36 -> 5.77 ms (CT 24), 6.81 -> 5.92 ms (CT 22).
`KARTRECOMP_PASS_BARRIER=each` (after every pass) and `=full` switch back. High, Low and Ultra cost the same there, and 720p only 8% less:
most of it is work per draw, not per pixel. How that carries over to a Deck's GPU (fewer units, higher clock, slower memory) is not known.

**Tried and left out** (correct, but no gain in 3 to 4 alternating runs): native versions of the draw list's sort and of the lighting-area
test, fetching the draw list's objects ahead, ending a block chain early on a yield request.

Tools: `KARTRECOMP_FRAME_TRACE=<first frame>,<frames>` prints one line per frame (stderr).

## Do our changes alter the game? Input and sound delay (2026-12-10)

Asked after a play session that "felt slower" with weaker bots. `KARTRECOMP_KART_TRACE=<file>` writes the speed of all 12 karts for every
frame (needs no mod); `local/exp/kartcmp.py` compares traces. All runs without mods and on the current engine, so this compares game modules
and native functions, not older engines.

- 150cc Grand Prix, Mario Kart Stadium, three races each, mean speed of the 11 computer karts: module from before the Deck pass 5.85 / 5.93 /
  5.64, current module with native functions 5.87 / 5.95 / 5.67, without them 5.75 / 5.65 / 5.31. Races differ from run to run.
- Time trial with scripted input, native functions off: old and current module give the same speed, bit for bit, for 1,885 frames and then
  drift by about 1e-6; two runs of the same module drift too. The kart spends much of that run against a wall.
- **Trap:** builds that boot slower take the scripted menu presses on another screen (VS Race, 100cc, Normal COM instead of Grand Prix 150cc).
  Check the menu pictures before comparing (`local/exp/shifttas.py`, SHIFT=60).

Delay (`local/exp/latrig.py`: virtual pad, about 24 brake presses and 50 menu moves per run, 60 Hz, this desktop at full speed):

| | press to the frame that shows it being handed over | press to sound at the output |
|---|---|---|
| before | 25 to 27 ms | 61 to 63 ms |
| 256-sample device buffer | 23 to 28 ms | 45 to 50 ms |

A press waits half a frame on average and takes one frame, so about 25 ms is the floor at 60 fps. Rendering adds about 2 ms here; the
monitor and compositor are not included. SDL's default device buffer is 1024 samples; `SDLSink` now asks for 256
(`SDL_AUDIO_DEVICE_SAMPLE_FRAMES` overrides). The log says at exit how many samples came too late: none, also with the game on two cores
beside eight busy processes. Not tested: a Deck, Windows, Bluetooth, the cubeb output.

## Rendering, 2026-12-10 (4 players, 1080p High, RX 9070)
- The frame goes to the GPU in up to four parts while it is still being recorded, so pass times include waiting. With
  `KARTRECOMP_FRAME_PARTS=1` (measuring only) the GPU needs 1.6 ms, not the 3.7 ms the parts show. 4x the pixels cost 45% more; no single
  pass stands out (light and material passes 0.59 ms, normals 0.30 ms, bloom chain 0.18 ms).
- **Constant buffers:** shaders with arrays declare 64 KB, the game binds about 300 bytes. The rest was filled with zeros: 22.9 GB of zeros
  for 0.78 GB of data in one race, about 7 MB a frame. Now only what the game bound is copied and bound, plus up to 271 zero bytes
  (`KARTRECOMP_UBO_FILL=1` = old). Recording: 3.24 -> 3.00 ms a frame (average of three alternating runs), GPU time the same. Filling
  that area with garbage instead changed nothing in the picture (1P and 4P, one track), so no shader seen there reads it.
- Tried, left out: barriers that name only what draws read (1%, within the noise).
