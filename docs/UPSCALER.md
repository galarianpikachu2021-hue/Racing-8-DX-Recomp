# Upscaler and frame-generation hook

The native renderer (`KARTRECOMP_NATIVE_GPU=native`) has a hook for temporal upscalers and frame generators.
The game binary carries no third-party SDK code: backends are shared libraries loaded at run time.

## Status (2026-10-21)

| Piece | State |
|---|---|
| Output resolution: 720p / 1080p / 1440p / 4K (launcher "Native output resolution", overlay "Output resolution") | works |
| 3D render scale: Off, 100% (DLAA / native AA), 67%, 58%, 50%, 33% of the output (overlay) | works: exact pixel sizes at 1080p (1280x720, 1120x630, 960x540, 640x360) |
| **Upscale point before the HUD** (3D at the scene scale, upscaled, HUD and final pass at the output size) | works: found by `FindUpscalePoint()` from the pass structure |
| Built-in **FSR 1** (EASU + RCAS) at the upscale point | works (overlay "Upscaler: FSR 1", "Sharpening") |
| Bilinear at the upscale point (Upscaler = Off with a render scale) | works |
| Hook backends at the upscale point (passthrough test, plugins via `kr_upscaler_get_api`) | works with zero motion vectors; input is the tonemapped (LDR) 3D image |
| Camera jitter (`KARTRECOMP_JITTER=1`, overlay row) | works (render-pixel offsets) |
| Motion vectors | **missing**: the hook passes an RG16F image of zeros |
| FSR 3.1 plugin (AMD FidelityFX SDK v1.1.4, last release with a Vulkan backend) | done, `plugins/fsr3/` (see below) |
| FSR 4.1.2 (SDK 2.4.0 added official Vulkan, Windows DLLs) | plugin `plugins/fsr4/` (in the Windows zip since v0.2.1); not yet run on an RX 9000; see `docs/WINDOWS_PLUGINS.md` |
| DLSS (NVIDIA) | plugin `plugins/dlss/`; never redistributed. Windows: `build-windows.ps1`. Linux: the launcher's **Set up NVIDIA DLSS** button (Graphics tab) runs `plugins/dlss/install-linux.sh`, which downloads NVIDIA's SDK to the user's PC, builds the plugin with the PC's own g++ and installs it in `~/.local/share/kartrecomp/plugins` (the engine searches that folder after `plugins/`; `KARTRECOMP_PLUGIN_DIR` adds another). Linux build checked for compiling and loading only, not on an NVIDIA GPU |
| Model select (overlay row under Upscaler) | FSR 4 providers (FP8 / INT8 / lightweight INT8 / FSR 3.1), DLSS presets; optional plugin exports `kr_upscaler_set_model`, `kr_upscaler_models`, `kr_upscaler_active_model` |
| XeSS | slot only |
| DLAA | the 100% render scale: the hook backends run at 1:1 before the HUD; meaningful once a temporal backend and motion vectors exist |
| Frame generation | not started; the HUD is already separate (drawn after the upscale point), which is what it needs |
| HDR output | done: highlights from the scene (see "HDR from the game's scene") |

## Use

```
KARTRECOMP_UPSCALER=passthrough            built in
KARTRECOMP_UPSCALER=fsr3                   loads plugins/libkr_upscaler_fsr3.so (relative to local/game)
KARTRECOMP_UPSCALER_LIB=/path/to/lib.so    explicit library
KARTRECOMP_JITTER=1                        sub-pixel camera jitter (also fixed:<px> for tests)
```

## Where the hook runs

`RunUpscalerHook()` in `vk_shadow_backend.cpp`: at the first half-size, no-depth render pass after the full-size HDR scene
(the start of the game's bloom chain). Scene colour = the last full-size B10G11R11 target written before it; depth =
the last full-size depth target; the output replaces the scene colour for everything after. HUD, menus and the bloom/tonemap
chain are never given to the upscaler. All images are in `VK_IMAGE_LAYOUT_GENERAL`, the command buffer is recording and
outside a render pass.

## Plugin ABI

See `suyu_cmd/native_gpu/upscaler.h` in the fork (patch 0001): `KrUpscalerApi { abi_version, name, create, configure,
dispatch, destroy }` and `KrUpscalerFrame` (colour, depth, motion, output images and views, render and output sizes,
jitter in pixels, delta time, camera near/far/fov, sharpness, exposure, reset, frame index). Export
`const KrUpscalerApi* kr_upscaler_get_api(void)`. A plugin creates its own FidelityFX/NGX context in `create` from the
Vulkan instance, device and queue it is given.

## Next steps

1. Motion vectors: camera-only from depth plus the camera's previous and current view-projection (matrices not yet found
   in the captured uniforms), then per-object velocity (each vertex shader run with the previous frame's uniforms).
2. A render-scale split so the scene passes run below output size, then the plugin upscales to full size.
3. The FSR 3.1 plugin, built outside this repo from AMD's v1.1.4 sources (MIT-style license; fetch, don't commit).
4. HDR output: replace the game's tonemap/LUT pass with an HDR-aware one (peak and paper-white nits, brightness, gamma,
   LUT and bloom strength, UI nits: the control set of the RenoDX MK8 add-on, which is Windows-only and not usable here).

## In-game overlay menu (2026-10-21)

Open it with **F10** or by pressing **both stick buttons (L3 + R3)**. Up/Down select, Left/Right change a value, A or
Enter changes it too, B / Esc / Backspace / F10 close it. While it is open the keyboard drives the menu and the game
gets only key releases; a controller gives the game neutral input (releases, centred hat, sticks at rest) but the game
keeps running. Live today: Upscaler (Off, FSR 1, hook test, any `plugins/libkr_upscaler_*.so`), Render scale, Sharpening (FSR 1), Camera
jitter, Present mode (Mailbox / FIFO / Immediate, rebuilds the swapchain), Speed limit (50 / 75 / 100 / 125 / 150 / 200 % / Off), FPS
counter (top right). Greyed until the feature exists: HDR output.

- Model and layout: `suyu_cmd/native_gpu/overlay_menu.{h,cpp}` (pure data, no Vulkan). Drawing: `DrawOverlay()` in
  `vk_shadow_backend.cpp` after the final blit, a small pipeline with a font atlas (DejaVu Sans Mono, generated by
  `tools/make-overlay-font.py`) and shaders from `tools/overlay-shaders/` (`tools/make-overlay-shaders.sh`).
- Input path: `common/kart_overlay.h` (open flag + event queue); the window's key handler and
  `SDLDriver::HandleGameControllerEvent` push events.
- Test without a keyboard: `KARTRECOMP_OVERLAY_SCRIPT=toggle,down,right,...` (one key per 30 frames from frame
  `KARTRECOMP_OVERLAY_SCRIPT_AT`, default 300) and `KARTRECOMP_OVERLAY_SHOTS=1` with `KARTRECOMP_NATIVE_SHOTS=N` to
  capture the final image with the overlay on it (`shot_<frame>_ov*.ppm`).
- Not tested here: the real F10 key and the controller combo (no input injection in this setup); the same code paths are
  exercised by the script for everything after the key is read. Not saved between sessions yet: the menu starts from
  the launcher's settings and the environment variables.

### FSR 1 and render scale (2026-10-21)

- Pick Upscaler = FSR 1 and lower Render scale: the game draws at the smaller size, then the window image goes through EASU
  (edge-adaptive upscale) to the output size, optionally RCAS (sharpening), and is copied into the swapchain image. It
  needs no motion vectors or jitter, works on any GPU, and is the lowest-risk path to real fps gains.
- Render scale: up_scale / 2^down_shift in `Settings::values.resolution_info` (100 = 1/1, 67 = 43/64, 58 = 37/64, 50 = 1/2,
  33 = 21/64). Screen-size render targets (`guest_height > 288`, one level) are destroyed and recreated at the new size
  on next use; their old contents are not kept, so the first frame after a change can show a flash.
  `KARTRECOMP_NATIVE_NOSCALE` still works for tests but the overlay's scale overrides it.
- Menu rows persist in `user/config/kartrecomp_overlay.ini` (upscaler, jitter, quality, sharpness, present,
  speed_percent, fps). The speed limit option order is now ascending.
- Tested with scripted menu presses and final-image captures: FSR 1 at 100% and 67% looked clean. Not yet measured: the
  actual fps gain at 1440p, and comparison against the plain blit.

### Output resolution, render scale and the upscale point (2026-10-21)

- Output resolution is a pixel height (720, 1080, 1440, 2160), not a multiplier: `out_scale = height / 1080`.
  `KARTRECOMP_NATIVE_HEIGHT=<h>` (the launcher sets it) is the default; the overlay's "Output resolution" row overrides it.
- The 3D render scale is a share of that: `scene_scale = out_scale * ratio`. The ratios 2/3, 7/12, 1/2 and 1/3 give
  whole pixels at 1080p; the earlier steps (43/64, 37/64) did not, which shifted the picture a little per setting.
- With a render scale on, every frame that has a 3D scene and a recognisable HUD pass is split in two:
  1. passes up to the tonemap draw at `scene_scale` (screen-size render targets follow `cur_scale`; a target whose
     scale no longer matches is recreated in place on its next use, `ResizeImageScale`);
  2. at the first HUD pass (the second pass that draws into the tonemap's RGB10A2 full-size image, or the pass that
     reads it into the window image), the tonemapped 3D image is upscaled into `up_image` (output size) and the HUD and
     final pass see `up_image` in its place (`GetImage` alias), at `out_scale`.
  Frames without a found HUD pass but with a 3D scene render whole at `scene_scale` and the present step upscales them;
  frames without a 3D scene (menus) render whole at the output size.
- With the render scale off the whole frame renders at the output size and FSR 1, if selected, runs at present time.
- Inputs for a future temporal upscaler or frame generator: the tonemapped colour at the scene scale (LDR), the scene
  depth at the scene scale, zero motion vectors (to do) and the jitter in render pixels; output at the output size,
  HUD not included. A pre-tonemap (HDR) hook point would be a further option for FSR 3 / DLSS quality.
- Saved in `user/config/kartrecomp_overlay.ini`: upscaler, jitter, quality, resolution, sharpness, present,
  speed_percent, fps.

## Camera motion vectors (2026-10-21)

The hook (`KARTRECOMP_UPSCALER=...` or the overlay's Upscaler row, with the 3D render scale on) now gets a real RG16F motion image
(render pixels, prev = cur + mv) instead of zeros, and `reset` = 1 when there was no camera last frame.

- **Finding the camera:** the game keeps the main view-projection in a vertex-stage constant block of the scene passes (a block
  of 176/192/224 bytes: view 3x4, then view-projection rows, then the projection's inverse in another block). `FindCamera` scans
  those blocks (first 1 KB, only for depth-target passes at screen size, once per frame) for four consecutive rows
  `clip = row . (world, 1)` whose last row is a unit vector and whose first two rows are perpendicular to it. Game clip space:
  y up, depth 0..1, infinite far (near plane about 2 units).
- **Shader:** `tools/mv-shaders/mv.comp` (`tools/make-mv-shader.sh` -> `mv_spv.h`). M = previous VP x inverse(current VP) (inverted
  in double precision on the CPU), applied to (ndc, depth, 1); y is flipped for Vulkan's top-left origin.
- **Check:** `KARTRECOMP_MV_DEBUG=1` paints the vectors over the 3D image (grey = still, red = right, green = down; 8 px
  saturates; the upscaler is skipped). In a race the ground flows outward and downward as expected, sky and HUD are clean.
- **Object motion (second layer), per 8x8 tile:** the camera vector is exact for the static world, wrong for anything that moves on
  its own (the player's kart, which follows the camera, other karts, items). Each pixel's camera vector is checked against last
  frame's luminance (`prev_luma`, an R8 image the same dispatch writes for the next frame; 5 taps, each a 2x2 box average, so
  texture aliasing isn't read as motion; the previous frame's jitter is compensated). A tile with at least 36 of 64 "bad" pixels
  searches last frame together (50 coarse candidates: a 5x5 grid around "didn't move" and one around the tile's camera vector, then
  a 1 px refinement), and its bad pixels take the winner. The winner must beat the camera vectors clearly, match well in absolute
  terms (< 0.06), differ by at least 2 px, and not be ambiguous (repeating road stripes match in several places: rejected).
  Everything else keeps the camera vector.
- **Jitter** is applied only to frames that have an upscale point and a game camera found last frame, so menu backgrounds with
  depth (title, character select) stay still. `KARTRECOMP_JITTER` / the overlay row still switch it on.
- **Cost:** a GPU timer around the pass logs "motion vectors: GPU x ms per frame" every 600 frames. 1080p race: about 0.03 ms
  for the camera layer alone, 0.1 ms with the per-pixel check, 0.3-0.4 ms with tile searches (about 2% of a 60 fps frame); menus
  0.02 ms. (The first per-pixel version cost 1.7 ms and made speckle on textures; the tiling, the blur and the ambiguity test fixed
  both.)
- **Cuts:** a camera turn of more than about 30 degrees or a jump of 150 units in one frame zeroes the vectors and sets `reset`.
- **Debug and tuning:** `KARTRECOMP_MV_DEBUG=1` paints the vectors (grey = still, red/green = right/down, 8 px saturates),
  `=2` paints only the object layer's corrections; `KARTRECOMP_MV_NOMATCH=1` turns the object layer off;
  `KARTRECOMP_MV_MINBAD=<n>` changes the tile trigger.
- **Superseded (2026-11-19):** per-object vectors from the game's own vertex shaders, next section. Old note:
  marking the kart's draws (stencil written by the renderer). The draws before the game's first
  stencil-enabled draw include the road ahead and scenery, so the mask was far too wide; the game's draws carry nothing that
  identifies the kart. True per-object vectors would need each draw's previous transform (a second vertex pass), which the
  recompiled shaders don't offer.
- **Limits:** the kart is corrected on most but not all frames (partial coverage inside its silhouette); disocclusions behind a
  moving object have no vector; the match uses luminance, so flashing effects can fool it; tiles are 8x8, so vectors on object
  edges are blocky.

## FSR 3.1 plugin and the FSR 4.1.1 test (2026-10-21)

- **Plugin:** `plugins/fsr3/build.sh` fetches AMD's FidelityFX SDK v1.1.4 into `~/.cache/kartrecomp-fsr3`, ports its shader compiler to
  Linux, builds the FSR 3.1 upscaler and the Vulkan backend with a few local edits, and links our wrapper (`kr_upscaler_fsr3.cpp`) into
  `libkr_upscaler_fsr3.so`; copy that to `local/game/plugins/` and pick FSR 3.1 in the overlay (or `KARTRECOMP_UPSCALER=fsr3`).
  Nothing from the SDK is committed.
- **What the wrapper does:** allocates the three shared images FSR 3 needs (dilated depth, dilated motion, reconstructed previous
  depth), keeps its own RGBA16F output and converts it into the host's output image, returns every image to GENERAL after the dispatch,
  and wraps the device's function loader (some KHR/EXT names, debug-utils no-ops). The colour is passed as it comes (gamma-encoded): AMD's
  own 3.1.5 doesn't convert it either, and the output matches only without a conversion (`KARTRECOMP_FSR3_OPT=lin` for the experiment).
- **The bug that smeared everything:** on AMD GPUs FSR 3.1 picks a Lanczos look-up-table history filter, but the Vulkan backend of this
  SDK release never uploads the table's data, so the filter ran on zeros (blocky, over-smooth, trailing). `build.sh` turns the table path
  off (the shader's own approximation is used). Before: 32 dB against AMD's 3.1.5 output on the same inputs; after: 58.9 dB.
- **Reactive mask:** AMD's guidance for alpha-blended objects (particles, glass, boost flames), which have no motion vectors. The host
  copies the 3D scene colour aside before the first alpha-blended draw of the scene pass (`CaptureOpaqueColor`) and hands the plugin that
  copy and the finished scene colour (`KrUpscalerFrame::opaque_color`, `scene_color`); the plugin has FSR generate a reactive mask from the
  pair. `KARTRECOMP_FSR3_OPT=noreactive` turns it off. Other plugin switches: `KARTRECOMP_FSR3_OPT` (`lin`, `jflipx`, `jflipy`, `mvflipx`,
  `mvflipy`, `noinf`, `hdr`, `autoexp`, `jcancel`) and `KARTRECOMP_FSR3_PARAMS` (`vs2m`, `near`, `fov`, `rscale`, `rcutoff`, `rvalue`).
- **Jitter phases:** now 8 x (output / render)^2 (8 at 100%, 18 at 67%, 32 at 50%, capped at 72), FSR's recommendation.
- **Host fixes made on the way:** menu and loading frames (no game camera) are a plain upscale and the temporal history restarts at the next
  3D frame (the plugin used to return without writing, leaving stale output); the upscaler plugin is unloaded before the Vulkan device is
  destroyed (it crashed on exit); the plugin library is never dlclosed.
- **FSR 4.1.1:** AMD ships it only as signed DX12 DLLs (SDK 2.x says Vulkan isn't supported), so it can't be linked into this process.
  `tools/archive/fsr4-test/` runs it under GE-Proton on frames the game dumped (`plugins/dump`), next to AMD's 3.1.5 and our plugin, same inputs.
  On a 120-frame race dump at 50% scale: edge energy bicubic 0.0226, ours 0.0183, AMD 3.1.5 0.0182, FSR 4.1.1 0.0200. FSR 4 is visibly
  cleaner on thin detail (the MKTV signs in the stands stay readable); it needs RDNA 3/4 and the DX12 path, so it is a quality yardstick here.
- **Motion vectors, round three:** object matching skips pixels farther than 1500 view units (the crowd keeps the exact camera vector),
  has a per-pixel refinement inside accepted tiles, and a GPU timer logs the cost (about 0.15 ms in a race at 1080p; `KARTRECOMP_MV_DEBUG`
  modes 1-4: vectors, object corrections, distance, reprojection error; `KARTRECOMP_MV_GAIN` scales the colours).

## Sharpening, supersampling, texture bursts (2026-10-21, later)

- **Sharpening row** (Off / Low / Medium / High, default High): a contrast-adaptive sharpen of the upscaled 3D image before the HUD
  (`tools/sharpen-shaders/sharpen.comp`, `SharpenUp`), for every upscaler alike (FSR 1 keeps its own RCAS; the FSR 3 plugin now gets
  sharpness 0 from the host). It has coring (tiny differences = texture grain are left alone, which removed the dotted artifacts) and a
  limiter (no overshoot past the neighbourhood).
- **Supersampling:** 3D render scale 150% and 200% (appended to the row so saved indexes keep their meaning): the scene is rendered
  larger and averaged down at the upscale point; no temporal upscaler, no jitter. 60 fps held in a 1440p test at both.
- **Shadow maps follow the resolution** (checked with `KARTRECOMP_DEPTH_LOG=1`): at 4K the 1024^2 cascades come out at 2048^2, 1536^2 at
  3072^2 and the 2048^2 map at 4096^2 (the same factor as the screen).
- **The race-load texture burst:** the first frame of a course wants about 600 textures (500 MB decoded). Taking them in one frame was a
  ~160 ms stall; now the frame takes about 20 ms worth (`KARTRECOMP_NATIVE_TEX_BUDGET_MS`, 0 = old behaviour), draws that need a waiting
  texture are skipped for those frames (not drawn white), and the rest is decoded in the background and created in the next frames
  (worst frame ~80 ms, mostly shader building, under the loading-screen fade). A background pre-decoder also decodes descriptors that
  appear in the pool early (a sample hash of the guest bytes guards against data that is still streaming in; `KARTRECOMP_NATIVE_NOPREDECODE=1`
  turns it off). Most of a course's textures are only registered on that first frame, so the pre-decoder helps less than hoped.

## Ghosting, reflections (2026-10-21, latest)

- **Reflections on the bike went dark** after the texture-burst spreading: the game renders its reflection probe once at the race start,
  and draws that waited for a texture were skipped, so the probe stayed empty. Now only draws into the main screen image can be skipped;
  off-screen passes create what they need at once. (The background pre-decoder is opt-in, `KARTRECOMP_NATIVE_PREDECODE=1`: a texture
  decoded early can be a stale copy of one the game is still filling in.)
- **DLAA ghosting:** the motion pass now also writes a "mismatch" mask (R8, 0..0.9: how little the camera vector explains this pixel; animated
  characters, effects) and the FSR 3 plugin gives FSR the larger of that and its own alpha-blend mask (`combine.comp`) as the reactive input;
  FSR's shading-change scale is 2 (SDK default 1). Switches: `KARTRECOMP_FSR3_OPT=nomismatch`, `noreactive`; `KARTRECOMP_FSR3_PARAMS` also takes
  `velocity`, `reactscale`, `shadescale`, `accumadd`, `mindisocc`. Offline loop: `plugins/dump` (now also dumps the mask) + `tools/archive/fsr4-test/replay_host`
  + a ghost metric (output vs input in flat areas); the numeric differences were small, the visible effect is on in-place animations.

## HDR10 output, texture LOD, bloom (2026-10-21, latest)

- **HDR output** (overlay row, saved as `hdr`, `hdr_paper`, `hdr_peak`; enabled only when the surface offers A2B10G10R10 with
  the HDR10 ST 2084 colour space, which needs `VK_EXT_swapchain_colorspace`). The present step is a fragment pass
  (`tools/hdr-shaders/hdr.{vert,frag}`, `tools/make-hdr-shader.sh` -> `hdr_spv.h`) instead of a blit: sRGB -> linear, a steeper
  curve (gamma 1.25) and saturation 1.12 on everything, then a gentle highlight stretch (square root of peak/paper, wide ramp from
  30% brightness) on the 3D image only, then Rec.709 -> Rec.2020 and PQ. The 3D part is found by comparing the finished frame
  with `hdr_clean`, a copy of the upscaled image taken before the HUD. The stretch fades in and out over a few frames so
  menus and loading screens cannot flicker. The overlay's own shader PQ-encodes its colours at paper white. HDR forces the
  upscale point on (so the clean copy exists) even with the render scale off. Defaults: paper 150 nits, peak 400 (the user's
  monitor is HDR400). Phase 2 (replace the game's tonemap with the pre-tonemap scene) is not started.
- **Texture LOD:** `SceneLodBias()`: -1 per output resolution step above 1080p (1440p -1, 4K -2), plus log2(render ratio) (and
  -0.5 with jitter) when a temporal upscaler renders below the output. Applied only to *material* textures (`IsMaterialTexture`: 2D, at most 2048 px, RGBA8/sRGB/BC1-BC3, uploaded from guest memory). On every sampler it broke the lighting and shadows (user-confirmed by A/B with `KARTRECOMP_LOD_RES=0`): baked light-map atlases, shadow masks, normal maps and look-up tables are data and keep the game's own detail level. `KARTRECOMP_LOD_RES=0` turns the
  per-resolution part off.
- **Bloom:** the 480x272 bloom chain is a scalable target now (`KARTRECOMP_BLOOM_SCALE=0` to disable).

## Frame generation (2026-10-21, latest)

Overlay row "Frame generation" (`framegen` in the ini): Off / On (2x). Works only with a temporal upscaler (FSR 3.1 plugin), on frames
that have an upscale point and a game camera; menus, loading screens and the first frame after a camera cut present normally.

- Per game frame the host keeps two clean 3D images (`hdr_clean` = this frame's upscaled, sharpened 3D image before the HUD, and
  `fg_prev`, rotated by a swap in `CaptureHdrClean`).
- `GenerateInterp` (compute, `tools/fg-shaders/interp.comp`, `tools/make-fg-shader.sh` -> `fg_spv.h`) builds the frame half way
  between them: sample the current image at `uv - mv*(1-t)` and the previous at `uv + mv*t` (the motion vectors are the ones the
  upscaler uses: camera plus the object layer), pick the motion-compensated pair when it agrees at least as well as the unmoved pair
  (disocclusions fall back to a plain blend), then lay the current frame's HUD over it (where the finished frame differs from the
  clean 3D image). It also writes an R8 HUD mask for the HDR pass.
- Presenting: `Render` presents the generated frame first (in the main command buffer), sleeps until half a frame (a running
  average of the frame period) later, then presents the real frame from a second command buffer (`PresentRealFrame`, own fence and
  semaphores). The display therefore shows N-1, interpolated, N: half a frame of added latency.
- Measured on the scripted race: game fps 58.1 with it, 58.2 without (the extra cost is one compute pass and one more present).
- **Backends.** The overlay row lists Off, Built-in (the interpolator above) and every `plugins/libkr_framegen_<name>.so`. A backend
  exports `kr_framegen_get_api()` (`KrFrameGenApi` in `upscaler.h`, mirrored in `plugins/fsr3/kr_upscaler_abi.h`): it gets the previous
  and current HUD-less 3D images (output size, display-referred), the motion vectors and depth the upscaler used, jitter, camera
  near/fov and both view-projection matrices, a reset flag and `interpolation_t`, and writes an RGBA16F image; the host lays the HUD over it
  (`interp.comp`, mode 1), presents it, waits half a frame, presents the real frame. A backend that fails drops back to the built-in
  interpolator for the session. The ini key is `framegen=<off|builtin|name>`.
- **FSR 3 frame generation** is in the fsr3 plugin library (AMD's FfxOpticalflow + FfxFrameInterpolation from SDK v1.1.4, Vulkan
  backend): optical flow on the clean current image, then the interpolation with the upscaler's dilated depth / motion vectors /
  previous nearest depth (it shares them, so the library is loaded under both names: `build.sh` makes the `libkr_framegen_fsr3.so`
  symlink, keep it a symlink so the loader hands both names one mapping). `gen-ffx-shaders.sh` also generates the frame-interpolation
  and optical-flow shader blobs; the SDK files must be compiled with `-DFFX_FI=1 -DFFX_OF=1` or the shader-blob table is empty and the
  driver crashes creating the first optical-flow pipeline. Verified on the scripted race: the generated frame sits half way between the
  real ones, game fps unchanged.
- **FSR 4 / DLSS 4 frame generation:** not implemented, but they fit the same ABI. FSR 4 frame generation (AMD's SDK 2.x) is DX12-only
  with signed DLLs, so like the FSR 4.1.1 upscaler test it can only run offline through Proton; DLSS 4 (multi frame generation) needs an
  NVIDIA GPU and NVIDIA's Streamline/NGX, which hooks the swapchain (the host presents its own images, so a Streamline backend would
  have to take the generated image through its tagged-resource API instead). This machine has an AMD RX 9070, so neither can be tested
  here; the ABI carries what they ask for (depth, motion vectors, HUD-less colour, camera matrices, jitter).

## GPU cost, time-trial clock (2026-10-21, latest)

- `GPU frame time` log line (every 600 race frames): scripted race at 1440p on the RX 9070. FSR 3 at 100% (DLAA): 3.4-3.5 ms (scene 1.4-1.5, upscale + motion vectors + sharpening 1.9-2.0, HUD/present 0.1); FSR 3 at 67%: 2.4-2.6 ms; with HDR and the built-in frame generation 2.6-2.7 ms. The GPU is nowhere near the 16.7 ms budget, so the in-game frame drops are CPU-side (the recompiled game), not renderer-bound; GPU-side AMD/Mesa features (async compute, graphics pipeline libraries, ReBAR upload ring) would not change fps.
- Time-trial clock: `KARTRECOMP_HITCH=<period>,<ms>[,<from frame>]` sleeps in the renderer. A `--time-trial` TAS run with a 120 ms hitch every 30 frames from frame 2000 reads the same race timer at the same frame numbers as the clean run (3-10 ms apart; one 51 ms outlier from load alignment), so the race clock is frame-based and hitches cannot change time-trial results. `tools/make-menu-tas.py --time-trial` picks Time Trials (Down at frame 615).

## Split point fix: tonemap with depth bound (2026-11-19)

User report: with render scale below 100% the race HUD (placement, map, laps, coins), the results list and the "Next Race" menu
looked low-resolution, and jitter was very visible. Cause: the game's tonemap pass sometimes runs with the scene's depth target
still bound (pass log `85/1:1920x1080dt`). `FindUpscalePoint` took the last depth pass as the end of the scene, so that tonemap
pass counted as scene, the HUD pass counted as the tonemap, and the split landed after the HUD (HUD drawn at the scene scale and
upscaled). The jitter (viewport shift on colour+depth passes) also shifted that full-screen tonemap draw every frame.
Fix: a depth pass into the tonemap-format image is not a scene pass (unless no other depth pass exists: menus drawing 3D straight
into it keep the old rule), and the tonemap pass (`tm_cmd`) is never jittered. Supersampling (`ss_cmd`) also uses the real scene now.
Diagnostics: `KARTRECOMP_PASS_LOG=<n>` (every n frames) / `KARTRECOMP_PASS_LOG_FROM=<frame>` (20 frames from there) log each
pass as `index/draws:WxH[d][t]` with `*` on the split, plus the upscale point's images and the targets after it.
Checked: Cloudtop Cruise at 33% (HUD and results board sharp at 2560x1440, split on the 37-draw HUD pass).
Also fixed (2026-11-19, found from the user's core dump on the rtk2 AppImage): at render scales above 100% (supersampling)
`FindUpscalePoint` read `passes[last_depth + 1]` with `last_depth == SIZE_MAX` in frames with no 3D pass (boot, loading
screens) and crashed at start-up. Debugging on the user's real install: `local/exp/userrun.sh`-style runs (the AppImage's
engine started with the launcher's arguments and environment, working directory = the engine's folder or the plugins are
not found; config/saves/nand/log backed up and restored).

## Per-object motion vectors (2026-11-19)

User report: below 100% render scale the picture looked blocky, "not like it's using the upscaler". Measured on the user's
install: FSR 3 ran, and the scenery was smoothed, but the player's kart and character were blocky. The motion-vector debug
view showed why: on the kart the patch-matching layer guessed noisy vectors (pink/purple specks, worst on dark low-detail
surfaces), so FSR 3 dropped its history there every frame and showed the raw low-resolution pixels.

Now the scene's opaque draws carry exact vectors:
- **Capture variant of the vertex shader:** `AddPositionCapture` (core/nvn_host/shader_translate.cpp) patches the finished
  SPIR-V of a vertex + fragment program's vertex stage: TransformFeedback capability, Xfb execution mode, XfbBuffer 0 /
  XfbStride 16 / Offset 0 on the Position output; otherwise word-for-word the normal shader (`TranslatedShader::spirv_xfb`, the
  renderer's `module_xfb`). A first version emitted the program a second time with a recompiler flag; replaced because a second
  emission is not guaranteed identical. `KARTRECOMP_OBJMV_DUMP=1` writes every pair to `log/objmv_spv/`: a full race gave 2200
  capture shaders, all valid (`spirv-val --target-env vulkan1.3 --uniform-buffer-standard-layout --scalar-block-layout`).
- **Renderer (`vk_shadow_backend.cpp`, "per-object motion vectors"):** on race frames with a temporal upscaler, every opaque
  draw (depth test + write) into the screen-size scene with a vertex + fragment program, triangles, one instance, is kept
  (`RecordObjMvDraw`: motion pipeline, descriptor set or a copy of its push-descriptor writes, push constants, viewport with and
  without jitter, scissor, depth bias, vertex/index buffers). At the upscale point, after `mv.comp`, `RunObjectMotion` draws them
  again with the motion pipeline (`CreatePipeline(..., motion = true)`: the capture variant of the vertex stage + `objmv.frag`, no
  attachments) while transform feedback writes each triangle's 3 clip positions into this frame's capture buffer (3 rotating 64 MB
  buffers). The fragment shader keeps only the visible surface (its depth equals the scene depth within `KARTRECOMP_OBJMV_TOL`,
  default 4e-7), takes the same triangle from last frame's capture of the same draw (`gl_PrimitiveID`, perspective-correct
  `gl_BaryCoordEXT`), maps it with the unjittered viewport and writes prev - cur into the motion image and 0 into the mismatch
  mask. Draws are matched across frames by programs, index buffer address, counts, base vertex, topology, vertex buffer
  addresses and occurrence number (uniform data is left out: it is what changes); the triangle count must agree.
- **Needs** `VK_EXT_transform_feedback`, `VK_KHR_fragment_shader_barycentric`, `fragmentStoresAndAtomics`, `geometryShader`
  (primitive id); without them, or with `KARTRECOMP_OBJMV=0`, the camera and matching layers work as before.
- **Shader source:** `tools/mv-shaders/objmv.frag`, `tools/make-objmv-shader.sh > <fork>/src/suyu_cmd/native_gpu/objmv_spv.h`.
- **Measured (user's install, Mario Kart Stadium, 33%, RX 9070):** 160-335 draws kept per frame, ~99% matched to last frame;
  the debug view (`KARTRECOMP_MV_DEBUG=1`, object layer tinted blue) is clean on the kart and the ground; the kart's outline at 33%
  lost most of its 3-pixel steps and the background got sharper. Cost about 1 ms GPU per frame (1.4 -> 2.3-2.7 ms total).
  Fine texture detail (hair) stays grainy at 33%: FSR 3 rebuilds 9 output pixels from 1 there while the kart moves.
- **Not covered:** instanced draws, programs with tessellation/geometry stages, transparent draws (no depth write): they keep
  the camera/matching vectors. Ideas to cut the cost: skip draws whose clip positions only move with the camera.

**Only moving objects (2026-11-24).** Drawing every opaque draw again cost 2 ms of CPU and 3 ms of GPU time on heavy courses (user
report: slowdown on Sydney Sprint). The camera vector is already exact for the still world, so a draw is now kept only when its own
matrices changed since last frame: a vertex stage that reads uniform block 4 is skinned (the bone block is hashed), one that reads only
block 1 is rigid (the first 48 bytes, the world matrix). Draws with the same identity are paired by nearest position. The matching
layer no longer guesses vectors while object motion runs (it painted "didn't move" specks on the near road); it still fills the mismatch
mask. Stadium: 88-129 draws kept, ~99% matched, 0.07 ms GPU for `mv.comp`; Sydney Sprint holds 60 with it on.

**Jitter follows the upscaler (2026-11-19):** with the menu row hidden (normal), camera jitter is on exactly when a temporal
upscaler plugin is active (FSR 3, DLSS; not Off / FSR 1 / passthrough); `KARTRECOMP_DEV_MENU=1` shows the row and lets it decide,
`KARTRECOMP_JITTER` still forces it. And nothing is jittered after the upscale point any more: the end-of-Grand-Prix results
board is drawn with a depth target bound, so it got the sub-pixel shift every frame (user report: "jitter is very visible" on
the results screen; seen live as the board's text outlines changing between consecutive screenshots).
**End-of-Grand-Prix screen (2026-11-19, from the user's pass log):** `226 d | 227 dt 1 | 228 1 | 229 dt 1 | 230 t | 231 t 40 (board) |
... | *234 present`. The first tonemap-format pass (227) writes a different image than the board passes, so the search never found
"a later pass into the same image" and fell back to the present pass: everything at the scene scale. Now the tonemap candidate
moves to each tonemap-format pass into a new image, and the HUD is the first later pass without depth into the candidate's image.
Also never jittered: any pass into a screen-size tonemap-format (A2B10G10R10) image (227/229 kept the depth target bound and
shifted the whole picture every frame).
**UI composited into the final image (2026-11-19, end-of-Grand-Prix screen, pass log with image ids `#xxxx`):** the board's 12
rows are drawn into the FINAL image (`#1089`) before any 3D (each row: 840x96 / 210x24 blur, then 14-17 draws), the trophy scene
is tonemapped into its own image (`#f889`), and a 1-draw pass composites it into `#1089`. Upscaling `#1089` gave a low-resolution
board. Now, when a tonemap-format image gets draws before the frame's first depth pass (races only clear it), `FindUpscalePoint`
takes the first tonemap-format image after the scene that is not one of those as the image to upscale (`tm_desc`, `tm_key`) and the
first later pass into the UI image as the upscale point; `ApplyUiScale` draws every pass into the UI image (`ui_key`) at the output
size, before the split too. Only the trophy goes through FSR. (User: "i just want the trophy upscaled on the results screen".)
Debug switch `KARTRECOMP_DUMP_MULTI_TONEMAP=1` (dumps two frames of a screen that tonemaps into two images; the title screen does too).

## Bloom at 150% / 200% supersampling (2026-12-02)
The effect chain after the averaging point ran at the scene scale (`ApplyUiScale` put `cur_scale` back to the scene scale for every pass but the UI one), so the bloom chain was twice as large as at 100% and its fixed kernels half as wide on screen: the glow shrank. From the averaging point (`ss_alias` set) the passes now run at the output scale. Checked by the bloom chain sizes (640x363 at 100%, 1280x725 before the fix at 200%) and by screenshots of the lit signs in Mario Kart Stadium.

## HDR from the game's scene (2026-12-09, issue #61)

The game's tonemap (race frames) is one full-screen draw: `out = LUT3D((scene * exposure + bloom * (1 - luma)) * scale + offset)`
(fragment shader at 4.0.1 `4001d1a00`; exposure comes from the auto-exposure texture in the vertex shader; the table is 32 texels and
clamps at its edge). Everything brighter than the table's range came out as the same white, which is why phase 1 (stretching the SDR
picture) crushed highlights and lit up white transition wipes.

Now, with HDR on, every tonemap-pass draw whose fragment shader has exactly that shape gets a **twin** (`MakeLutCoordTwin`: the
translated SPIR-V with the stores to output 0 replaced by the table coordinate in rgb and the table's green in alpha; made on first use,
`ProgramEntry::Stage::module_lut`). `DrawLutTwin` draws it right after the game's draw into `hdr_lut` (RGBA16F, tonemap target size;
the game's pass is ended and begins again at its next draw, bound descriptors/buffers carry over). The present pass (`hdr.frag`) keeps
the game's SDR colour and multiplies it by `1 + (peak/paper - 1) * (1 - exp(-strength * f(h - 0.85)))`, `h` = brightest channel's
coordinate relative to the table's end, `f(e) = e^2 / (e + 0.25)`. Not where the pixel differs from what the tonemap drew (HUD, wipes,
fades: the table green sRGB-encoded must match the picture within 0.05-0.15), nor without a twin this frame (menus, title: plain SDR at
paper white). Options (overlay + launcher): paper white, peak 400-4000 nits, highlights off/subtle/natural/strong (0/0.3/0.6/1.2),
colours game/vivid (vivid = the old pow 1.25 + saturation 1.12). Measured on a Mario Kart Stadium race: median `h` 0.07-0.26, 99.9th
percentile 3.7-7.4, max ~70 (stadium lights, camera flashes, glare); about 2% of pixels get a gain above 1.1.

Debug: `KARTRECOMP_HDR_LUT_DUMP=<frame>[,...]` draws the twin without an HDR display and writes `native_dump/lut_<frame>.f16`
(480x270 RGBA16F raw); `KARTRECOMP_HDR_LUT_OFFSET` (default 1/64); `KARTRECOMP_TM_LOG=<frame>` logs that frame's tonemap draws
(program, shader addresses for `KARTRECOMP_SPV_DUMP`, textures, uniform blocks).

## Kart shadows in generated frames (2026-12-10)
User report (v0.2.6test8, 3x): the kart's shadow came out cut up, doubled or speckled. Only the generated frames: the road moves, the shadow
stays with the kart, and the colours alone do not say which is which. `interp.comp` now reads the game's sun-shadow mask (RGBA8 written over
the normal buffer, raw green = karts and other moving things), kept for two frames (`CaptureShadowMask`, copied at the pass after the mask's):
the surface's colour is taken to linear light and from the light it had to the light this place has at time t. Lit in one frame and shadowed in
the other: a straight line between the two colours. Otherwise the ratio of the same-light colours around both places (7x7 samples, only there).
Scored against a hidden real frame (`local/exp/fgv7.py`, wrong pixels around the kart): 14.7 -> 11.0 %, 10.8 -> 3.2 %, 4.1 -> 4.2 %, 17.9 ->
14.5 %. `KARTRECOMP_FG_SHADOWS=0` = old. FSR 3's own frame generation does not use it.

## Split-screen and hidden places (2026-12-28)

**One upscaler per view.** The game draws the views one after the other into the same scene images and ends each with a tonemap draw into
its part of the shared picture. A temporal upscaler keeps the last frames of what it is given, so one instance cannot serve several views.
`UpscalerHost::ConfigureView` / `DispatchView` give each view an instance of its own, made on first use from the loaded plugin (the plugin
ABI does not change). The view's tonemap draw goes into an image of its own at the scene scale; before the next view overwrites the depth,
the view is upscaled with its own camera, motion vectors and history (`ViewHistory`) into its part of the picture at the output size. The
HUD is drawn over it as before. DLSS only by default: the other plugins have not been tried with several instances
(`KARTRECOMP_SPLIT_UPSCALER=1` allows them, `0` turns it off).

**Second wheels behind the karts.** DLSS took the kart's old picture for the road that comes out from behind it. `mv.comp` now keeps last
frame's depth next to its luminance and marks world points that were hidden then with a motion vector from outside the picture, which
means "no history". The same where a flash (a boost) changes the light of a whole patch at once; `objmv.frag` respects that mark. Off with
frame generation, which needs the real vectors. `KARTRECOMP_MARK_HIDDEN=0` = old.
