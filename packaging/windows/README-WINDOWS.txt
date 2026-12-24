Racing 8 DX Recomp for Windows

1. Keep this folder anywhere you like (a USB drive works). Everything the program writes goes into the "userdata" folder inside it.
2. Run kartrecomp.exe. On the Setup tab pick your own files: base game (.nsp), the 3.0.4, 3.0.5 or 4.0.1 update (.nsp), prod.keys, firmware (folder or .zip),
   and optionally DLC. The launcher will MOVE the .nsp files into userdata (it asks first).
3. Press Build game (about 5-15 minutes, needs ~3 GB free RAM and ~7 GB free disk), then Play.
4. If anything goes wrong, run Collect-Logs.cmd: it writes kartrecomp-logs.zip in this folder (logs and settings only, no game files or keys).
   Send that file back.

In the game: F11 switches fullscreen on and off. F10 (or both stick buttons) opens the settings menu.

NVIDIA DLSS (NVIDIA GPUs only): NVIDIA's files cannot be shipped with the game, so the launcher builds the plugin on your PC. First install the
free "Build Tools for Visual Studio" (https://aka.ms/vs/17/release/vs_BuildTools.exe) with the "Desktop development with C++" workload. Then open
the Enhancements tab in kartrecomp.exe and press "Set up NVIDIA DLSS...". It downloads NVIDIA's SDK from github.com/NVIDIA/DLSS and puts the plugin
in userdata\data\kartrecomp\plugins. Afterwards choose NVIDIA DLSS as the upscaler (launcher, or F10 in game).

No game files, keys or firmware are included. Windows SmartScreen may warn about an unsigned program: choose "More info", then "Run anyway".
