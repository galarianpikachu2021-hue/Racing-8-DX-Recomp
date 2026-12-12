# Racing 8 DX Recomp v0.2.7

You bring your own game files; nothing from the game is in this release. No JIT anywhere.

Download for **Linux / Steam Deck**: `Racing_8_DX_Recomp-x86_64.AppImage`. **The Windows version is not in this release yet**; it will be added
to this page. Until then, Windows players stay on v0.2.5b.

Already on v0.2.6? *Check for updates* in the launcher replaces it for you.  The game does not need to be built again.

## Ultrawide, second pass (#59)

Tested on a real 32:9 window this time (a virtual 5120x1440 screen).

- **The loading screen fills the whole width.** Its pattern and the row of karts repeat sideways instead of showing a small panel in the middle.
- **The pause menu stays wide** instead of switching the picture to 16:9 and back.
- Full-screen fades, dimmers and backgrounds fill the whole width; stale picture left over in the side bars of menu screens is cleared.
- Checked through a whole Grand Prix at 32:9: race HUD, results board, pause menu, loading screens, the Grand Prix emblem, trophy,
  Congratulations screen and credits. The emblem animation matches the original game (a centred box with the spinning coin over the frozen replay).
- Plain 16:9 was re-checked through the same Grand Prix: unchanged.

## Controls

- **Mouse buttons can really be bound now** (#62), including the **extra buttons** (back, forward and others): in the launcher's
  Controllers tab and in the in-game Controls page (F10), click the mouse button when it asks for a key.

## Online play and the antivirus report (#64)

- **The Nextendo service is gone** (it was shut down). Its sign-in, server pins and network code were removed completely, so the engine
  no longer carries any private-service networking; Online play offers *Off* and *Rooms* only. This was the most likely cause of the
  antivirus report; whether scanners now accept the AppImage can only be seen after upload.
- The launcher still checks GitHub for updates.

## Other

- Mouse buttons and the multiplayer page have tests; the multiplayer test passes.
- A debug aid: **F9** in the game marks a moment in the log (for bug reports).

## Known issues

- Not checked at 32:9 yet: the results banner over the highlight reel, the character-select 3D preview, 21:9 and split-screen.
- **Mario Kart TV**: thumbnails can be black and replays can record wrongly (reported again on v0.2.6). Not fixed in this version.
- **HDR (#61)**: crushed highlights in some scenes were reported again on v0.2.6. Not fixed in this version.
- **#67**: Squeaky Clean Sprint goes black with the `split60` patch on AMD (Linux). Not fixed in this version; building without
  that patch is fine.
- **#68**: the launcher showing Chinese on some systems: the cause is not found yet. New: start it with `KARTRECOMP_LANGUAGE=en` (or
  any language code from its list) to get English once, whatever is saved; then pick the language in the launcher's settings.
- As before: the ceremony trophy of a CTGP cup is the game's own; sound may not come back after Bluetooth headphones drop out until the
  game is restarted; NVIDIA-only reports (#42, #43) are untested here.

## Credits

Logo by **tfundeca**. Built on the suyu/Eden emulator code (GPL-3.0), AMD FidelityFX (MIT) for FSR 3.1 and frame generation, NVIDIA's
public NGX SDK for the DLSS plugin (its libraries are never redistributed). Not endorsed by any of them.
