# Racing 8 DX Recomp v0.2.8

You bring your own game files; nothing from the game is in this release. No JIT anywhere.

**Linux / Steam Deck only**: `Racing_8_DX_Recomp-x86_64.AppImage`. There is no Windows build of this version; Windows users stay on the
[v0.2.7](https://github.com/galarianpikachu2021-hue/Racing-8-DX-Recomp/releases/tag/v0.2.7) zip.
Already on v0.2.6 or v0.2.7? *Check for updates* in the launcher replaces it for you. The game does not need to be built again.

## New: LAN play (#71)

The game's own LAN mode now works. On the main menu, hold **L + R** and click the **left stick**: *Wireless Play* becomes **LAN Play**.
One player creates a room, the others on the same network pick it from the lobby list. There is nothing to switch on in the launcher,
and the game does not use your network for this until you choose LAN Play.

Tested with two copies of the game on one computer over a virtual network (create, join, race). **Not tested** between two computers or
with a console. It needs a normal network with a router (a bare cable between two computers is not found), and a firewall can hide your
room from others.

## Fixed

- **Squeaky Clean Sprint going black** (#67, reported on AMD). The cause was in the renderer, not in the `split60` patch as the v0.2.7
  notes said. #43 is probably the same fault (not checked on NVIDIA).
- **Split-screen views zoomed into one corner with Ultra quality** (#69).
- **Ultrawide split-screen**: the two-player views are no longer squeezed.
- **"Match screen" on a 16:9 display** could give a wrong picture shape.

## Checked, not changed

- **HDR (#61)**: every setting, including 4000 nits, produced no broken pixels on the tracks tried here. If you still see crushed
  highlights, please say which track, and which HDR settings.
- **Motion controls**: tilt reaches the game exactly and steers, checked with a simulated DualShock 4. Real DualSense, Switch and Steam
  controllers were not tested.

## Known issues

- **Mario Kart TV**: thumbnails can be black and replays can record wrongly.
- Plain *Wireless Play* without a room (Online play: Off) shows "A communication error has occurred" when you create a room, as before.
- **#68**: the launcher showing Chinese on some systems; `KARTRECOMP_LANGUAGE=en` gets English once.
- Sound may not come back after Bluetooth headphones drop out until the game is restarted; NVIDIA-only reports (#42) are untested here.
