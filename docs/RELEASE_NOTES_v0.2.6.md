# Racing 8 DX Recomp v0.2.6

You bring your own game files; nothing from the game is in this release. No JIT anywhere.

Download for **Linux / Steam Deck**: `Racing_8_DX_Recomp-x86_64.AppImage`. **The Windows version is coming soon**; it will be added to this page.
Until then, Windows players stay on v0.2.5b.

Already on v0.2.5 or v0.2.5b? *Check for updates* in the launcher replaces it for you.

## New look

- **New logo**, drawn by **tfundeca**: the launcher and game windows, the AppImage and the Windows `.exe` use it. Thank you!

## Smoother and faster to load, above all on the Steam Deck

**The game has to be built once more in the launcher for this** (it asks by itself).

- **The regular hitch in races is gone.** The game packs its Mario Kart TV replay every 64 frames; that routine is now native code.
- **Shorter loading**, most of all from a memory card or the 64 GB Deck's storage: unpacking game files is native, and the engine
  remembers which parts of the game files it needs and reads them ahead while you are in the menus (from the second start on).
- **Shaders are prepared again by themselves after a graphics driver update** (SteamOS brings them). Until now such an update threw
  the prepared shaders away and races stuttered until every effect had been seen once. Only for game version 4.0.1.
- **4-player split-screen is smoother.** About once a second the whole game could stop for a moment on slower PCs, while a background task
  of the game prepared the replay. That is fixed, and drawing needs less CPU and GPU time.
- **Sound follows your button presses more closely**, about 14 ms sooner.
- Less CPU work overall: the game's sound effects no longer run through slow software arithmetic while they process silence.

- The renderer copies far less memory for each frame, which also helps the Steam Deck, where processor and graphics share it.

## Frame generation

- **Works properly now.** Up to v0.2.5b most "generated" frames were just repeats. They are now real in-between frames at every render
  scale, also at 150% and 200%.
- **Kart shadows stay whole** in generated frames, instead of breaking up over the moving road.
- HDR highlights move along with the picture.

## HDR, redone (#61)

- Highlights now come from the game's own scene. The game grades its picture with a colour table whose range ends at SDR white, so
  the sun, lights, sparks and glints were all cut to the same white ("crushed highlights"). The engine now reads how far past that
  end each part of the scene really is and lets exactly those parts rise up to your display's peak. Everything else keeps the game's
  own colours, shown at your paper white.
- No more white blobs during the transition wipes: the HUD, wipes, fades and menus are never brightened.
- **Peak brightness** goes up to 4000 nits (400 to 4000: set it to your display's real peak). New **HDR highlights** setting (Off /
  Subtle / Natural / Strong) and **HDR colours** (Game = as graded, Vivid = the deeper, more saturated look of earlier versions). All
  are in the launcher's Graphics tab and in the in-game menu (F10).

## Ultrawide (all shapes: 21:9, 32:9, match screen)

- The race results board, Grand Prix standings, the after-race menu and the highlight reel are no longer stretched: their layouts are
  adapted like the race HUD (the launcher remakes the ultrawide UI by itself on the next start).
- Scenes the game films with its 16:9 replay cameras (the title screen's demo race, the award ceremony replay, Mario Kart TV) are
  shown in 16:9 in the middle with the chequered side bars instead of being stretched across the screen (#59). The picture is only
  wide when the game's camera really is wide.

## Controls

- **Mouse buttons** can be mapped (#62): in the Controllers tab, for a keyboard player, click a mouse button (left, right, middle,
  back, forward) in the "Press the key" window instead of pressing a key.

## Mods

- **Every mod now takes priority over the High-resolution character and kart models pack.** The pack acts like the game's own models:
  a character or kart mod always replaces it, and whatever no mod changes uses the high-resolution version. Before, it depended on the
  folder names, and the pack could hide other mods.

## Other fixes

- The game no longer crashes while it quits (after everything was saved).

## Known issues

As in v0.2.5b: the ceremony trophy of a CTGP cup is the game's own; sound may not come back
after Bluetooth headphones drop out until the game is restarted; a rare freeze at the start-up movies; NVIDIA-only reports (#42,
#43) are untested here.

## Credits

Logo by **tfundeca**. Built on the suyu/Eden emulator code (GPL-3.0), AMD FidelityFX (MIT) for FSR 3.1 and frame generation, NVIDIA's
public NGX SDK for the DLSS plugin (its libraries are never redistributed). Not endorsed by any of them.

## Downloads

- `Racing_8_DX_Recomp-x86_64.AppImage` (Linux and Steam Deck, x86-64 CPU, Vulkan 1.3 GPU) and its `.sha256`.
- Windows: coming soon.
