# Racing 8 DX Recomp v0.2.5b

A small update to v0.2.5. You bring your own game files; nothing from the game is in this release. No JIT anywhere.

Download: **Linux** `Racing_8_DX_Recomp-x86_64.AppImage` and **Windows** `KartRecomp-windows-x64.zip` (each with a `.sha256`).
The in-app updater offers this one to v0.2.5 and to the betas.

**You do not need to run Setup again for the Linux build:** the game your v0.2.5 Setup made keeps working (the engine stamp
`afda4cad2b-abi6` is new, so the launcher may ask you to Build once; it is quick when nothing in your game changed).

## Fixed

- **Ultrawide (21:9, 32:9):** the menus, the title and the loading screens keep the game's own 16:9 layouts. They are drawn in the middle of
  the window with a checker pattern at the sides instead of being stretched. Only the race is wide: the picture, the camera and the race HUD
  (made from your own UI files; the result screens after the race stay 16:9). The character and kart select previews are no longer
  squeezed.
- **Updater:** a tag with a letter ("v0.2.5b") is a revision of its version: newer than v0.2.5 and the betas, older than v0.2.6.
- **Windows** (the zip): NVIDIA DLSS can be set up from the launcher (#60), RecompLauncher support (#39), build fixes. See the Windows notes
  in `COOPERATE.md`.

## Known issues

As in v0.2.5 (see its notes): the ceremony trophy of a CTGP cup is the game's own; a rare freeze at the start-up movies (the watchdog writes
"WATCHDOG" lines to `suyu_log.txt`); NVIDIA-only reports (#42, #43) are untested here.

## Downloads

- `Racing_8_DX_Recomp-x86_64.AppImage` (Linux, x86-64 CPU, Vulkan 1.3 GPU) and its `.sha256`; the Windows zip and its `.sha256` are added by
  the Windows build.
