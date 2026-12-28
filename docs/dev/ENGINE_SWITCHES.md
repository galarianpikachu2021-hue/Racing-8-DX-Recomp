# Engine switches not described elsewhere

Environment variables the engine reads for diagnosis or to turn one feature off when it misbehaves on a system. Players never need
them; the launcher sets the ones it uses itself. Switches with their own documentation (upscaler, HDR, profiling, CTGP, native GPU
...) are in those documents.

## Turn a feature off (`=0`)

| Switch | Feature it turns off |
|---|---|
| `KARTRECOMP_DISCARD_ZERO` | Windows: zero-filled guest pages are given back to the system instead of written |
| `KARTRECOMP_LAZY_COMMIT` | Windows: guest memory committed in 64 KB steps on first use |
| `KARTRECOMP_LATE_PIPELINES` | an effect whose pipeline is new shows up a few frames late instead of freezing the race |
| `KARTRECOMP_MARK_HIDDEN` | DLSS: no history for places that were hidden last frame, nor where a flash changed the light |
| `KARTRECOMP_SPLIT_UPSCALER` | a temporal upscaler for each split-screen view (default: DLSS only; `=1`: every plugin) |
| `KARTRECOMP_LIBC_DIRECT` | the game's C library calls answered on the host directly (hooks only) |
| `KARTRECOMP_FORMAT_LISTS` | image format lists for views of another format |
| `KARTRECOMP_INDEX_CACHE` | remembered index ranges of draws |
| `KARTRECOMP_PASS_CLEARS` | clears folded into the start of a render pass |
| `KARTRECOMP_PROGRAM_MEMO` | remembered program lookups |
| `KARTRECOMP_PUSH_DESC` | push descriptors (where the driver has them) |
| `KARTRECOMP_RESOLVE_CACHE` | remembered texture resolves (`=verify`: each one checked) |
| `KARTRECOMP_SCALE_SHADOWMAPS` | shadow maps scaled with the render resolution |
| `KARTRECOMP_STATE_MEMO` | render state the open pass already has is not set again |
| `KARTRECOMP_TEXCHECK_BACKOFF` | fewer texture change checks for textures that do not change |
| `KARTRECOMP_VERTEX_SHARE` | one vertex copy shared by draws of the same buffer |
| `KARTRECOMP_RENDER_PRIORITY` | Windows: the render thread's raised priority |
| `KARTRECOMP_TIMING_WAIT` | Windows: timer sleeps instead of the CPU's wait instruction on PCs with 8 or fewer threads (`=1` forces them) |
| `KARTRECOMP_NO_MEMORY_TRIM=1` | giving the allocator's free memory back to the system now and then |
| `KARTRECOMP_NO_WATCHDOG=1` | the stall report of the game threads |

## Diagnosis

| Switch | What it does |
|---|---|
| `KARTRECOMP_CHAR_LOG=1` | character slots (More than CTGP): screen events, icons, driver files opened |
| `KARTRECOMP_CTGP_MUSIC_LOG`, `_NAME_LOG`, `_PAGE_LOG`, `_TRACE_PARTS` | CTGP DX music, names, cup pages, HUD parts |
| `KARTRECOMP_CTGP_TABLES=<file>` | CTGP DX tables from another file |
| `KARTRECOMP_TEST_CEREMONY_PICK=<n>` | the Grand Prix ceremony replays race n (tests) |
| `KARTRECOMP_FS_LOG=1` | content files the game opens |
| `KARTRECOMP_HOOK_DEBUG=1` | game hooks as they run |
| `KARTRECOMP_GPU_PASSES=1` | GPU time per render pass kind over 600 frames |
| `KARTRECOMP_SLOW_DETAIL=1` | what the recording of a late picture spent its time on |
| `KARTRECOMP_NO_MASKS=<n>` | the upscaler gets no mask for 1: effects, 2: motion |
| `KARTRECOMP_NATIVE_TEX_RACE_BUDGET_MS=<ms>` | time a frame may spend on new textures during a race (default 4) |
| `KARTRECOMP_JITTER_LOG=1` | upscaler jitter per frame |
| `KARTRECOMP_NVN_STATS=1` | NVN calls per frame |
| `KARTRECOMP_NVN_DIRECT=0` / `=verify` | NVN handlers only / both ways, compared |
| `KARTRECOMP_NATIVE_DUMP_TRIGGERED=<n>` | dumps every pass of a triggered frame and prints its draws |
| `KARTRECOMP_NATIVE_SHOTS_AFTER=<file>,<frames>,<step>` (+ `_AFTER_HIT=<n>`) | screenshots after the n-th time a file opens |
| `KARTRECOMP_WAIT_SPIN_US=<us>`, `KARTRECOMP_WAIT_STATS=1` | how long a waiting game thread spins; wait times |
| `KARTRECOMP_ROOM_FAST=<bits>` | online rooms: 1 poll, 2 receive wait, 4 1 ms loops, 8 no throttle |
| `KARTRECOMP_PCORE_LIST=<cpus>` | Intel hybrid CPUs: the cores to run on |
| `KARTRECOMP_NAND_SAVES=1` | saves in the old NAND place (`KARTRECOMP_DATA_DIR` is set by the engine itself) |
| `KARTRECOMP_NATIVE_DEPTH=<n>` | exporter: inlining depth of native calls (48) |
