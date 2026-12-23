# Racing 8 DX Recomp v0.2.9

You bring your own game files; nothing from the game is in this release. No JIT anywhere.

Files: `Racing_8_DX_Recomp-x86_64.AppImage` (Linux / Steam Deck) and `more-than-ctgp.zip` (the first plugin, optional).
Windows: coming later on this page.

**Build the game once after updating.** This version adds new places where the engine takes over game code, so the launcher asks to
build the game again (Setup → Build, a few minutes). Your save, mods and settings stay.

## New: plugins

Plugins are zips of data and launcher pages, no code. Add them on the new **Plugins** tab (**Add plugin…**). How to make one:
`docs/PLUGINS.md`.

### More than CTGP (the first plugin)

Needs CTGP DX (Mods tab). It adds a **More** tab:

- **Your track mods as extra tracks.** They go into your own Grand Prix cups (Custom GP 1-8, four tracks each) after CTGP DX's cups,
  with their own names, colours and emblems, music, trophy and ceremony. Your normal courses are never replaced. A track can also be set
  to replace the course it was made for.
- **Battle arena mods** are added as extra arenas, with their own names: on the battle arena screen press **L / R** (shown above the
  arena box) for more pages; places without an arena stay empty. An arena can also replace the one it was made for.
- Custom Cup and arena names no longer go missing when several mods change the game's texts.
- **Your character mods as extra characters.** Each one is a **new slot** on extra pages of the character screen (move past the right or
  left edge of the grid) or **replaces** its character. A new slot has its own model, icons and name, and races as its own character
  (stats, voice and animations of the character it was made for). Computer racers may pick it (a switch per character).
- **Character packs**: a zip, rar or 7z holding several characters (variants of one character, or a big costume pack) adds each of them
  as its own slot, named after its folder. Icons that come as PNG files are used. Tried with a 115-costume pack.
- Several players on one character screen: everyone shares the page; a player who has locked in keeps that choice when someone else
  turns the page, and each player sees their own character's name.

## New

- **60 fps split-screen is standard** (#39): 3-4 player races draw every player's view every frame (the console's own draws each view
  at 30 fps there). It is no longer a Setup choice, and Setup no longer has to be run again to get it.
- **amiibo** (main menu → amiibo, for Mii racing suits):
  - **Real amiibo**: hold one to a Pro Controller or a right Joy-Con **connected over Bluetooth**, as on a Switch. (Over a USB cable the
    reader stays off: a wired Pro Controller stopped answering as soon as its reader was switched on. `KARTRECOMP_WIRED_NFC=1` tries anyway.) The Pro Controller is now read
    by the engine's own Switch-controller driver, which can read NFC (`KARTRECOMP_PROCON_DRIVER=0` hands it back to SDL). Switching the
    reader on and off happens in the background, so the amiibo screen never waits for the controller.
  - **amiibo files** (.bin dumps): in-game menu (F10) → *Amiibo* → *Choose file...*. The file is scanned when the game asks for an amiibo.
    Choosing another file takes the first one off the reader and scans the new one, so you can collect several suits in one visit.
    A file never gets written to a real amiibo, and a real one never to a file.
- **Achievements tab**: cups and classes won, read from your save (the save is only read, never written).
- **Discord Rich Presence** (option on the Play tab): shows the course you are racing. It needs a Discord Application ID entered there.
- **Separate save folder** (#75): Storage tab → *Save folder*, for example a cloud-synced folder. *Move my save there* copies it and
  removes the old copy only after the copy worked.
- **CTGP DX and other mods** can be on together; the launcher no longer asks you to choose. With More than CTGP on, CTGP DX is switched
  on at Play (its cups are needed).
- Keyboard sticks can be rebound (#62).

## Fixed

- **Storage folder after RecompLauncher** (#39): choosing RecompLauncher's folder (or its data/kartrecomp folder) under Storage →
  *Keep the game on* now uses the game data already there, instead of making a new KartRecomp folder inside it.
- **Popup that could not be closed** when changing settings before the game was built (#73).
- **Ultrawide** (#59): the quit confirmation over a race and the Grand Prix award coin keep their shape.
- **HDR** (#61): highlights no longer jump during the white fades at the start and end of a race.
- The in-game **Mods** page no longer lists folders the launcher or a plugin makes by itself.
- **Character packs with many costumes**: every slot keeps its own icon (pointing at one costume no longer changed the icons of all
  costumes of that character), Play no longer stalls while the icons are made, and a pack asks once whether its characters are new
  slots (the default) or replace the originals.

## Checked

- Grand Prix, VS Race and Time Trial as a custom character slot (here: a Cat Mario costume): own model in the race and on the map.
- A Bob-omb Battlefield track mod as an extra track in a Custom GP (raced).
- A Victini character mod (three variants in one zip) and a 115-costume pack: icons, names and models on the character screen.

## Known issues

- **Temporal upscalers and frame generation work in single-player only** (#72); split-screen keeps the render scale with plain
  scaling.
- **Booster Course Pass cups in LAN / Wireless Play** end the session (#74). This also happens in Eden and Ryubing; not solved yet.
- **Windows frame generation locked at 60** (#76): Windows only, not reproducible here.
- An extra track's name banner at the start of a race shows the name of the course it was made for.
- In a race, every racer on a custom character's base shows the same name; the character screen is right.
- Code patches inside mods (`exefs` .ips files) do nothing on this build; most of them were made for the old 32-bit game anyway. Their
  track and character files still work.
- Mario Kart TV thumbnails can be black; the launcher may show Chinese on some systems (#68, `KARTRECOMP_LANGUAGE=en`).
