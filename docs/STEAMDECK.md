# K2XPC on the Steam Deck (Linux)

A native Linux program, not Windows under Proton: the same runtime sources as on Windows, the same recompilers, built for Linux and packed as one file, `K2XPC-x86_64.AppImage`.
As on Windows it contains nothing of the game. The player's own Deck builds the game code from the player's own copy, once.

## For players

1. Copy `K2XPC-x86_64.AppImage` to the Deck (Desktop Mode), right click it, Properties, Permissions, "Is executable". Start it once: it makes `~/K2XPC` with the folder `UPDATE AND GAME DATA HERE`.
2. Put the game folder, update 1.29 (with its decrypted `EBOOT.elf`) and update 1.28's data there, or choose another folder (an SD card, for example) with CHOOSE FOLDER.
3. BUILD GAME CODE (about seven minutes on an LCD Deck, plugged in), then PLAY.
4. For Game Mode: ADD TO STEAM on the setup screen, or in Steam "Add a Non-Steam Game" and choose the AppImage. The setup screen is steered with the Deck's own buttons there.

Everything K2XPC writes is in `~/K2XPC`: `game` (the built code), `userdata` (saves, settings, shader cache, `k2xpc.log`), `k2xpc.cfg`. `--play` as launch option skips the setup screen when everything is ready.

**Mouse and keyboard, or a controller.** The page looks like what was used last: with mouse or keyboard its buttons are there to click, each with its key beside it, and no controller buttons are named; the first press on a controller brings those back. On the desktop it starts for the mouse, in Game Mode for the controller. CHOOSE FOLDER has BACK (ESC, to the setup screen), the path to click on, UP ONE FOLDER (Backspace, the mouse's back button), the wheel, a scroll bar, Page Up/Down, Home and End; one click opens a folder and the second click of a double click does not count; USE THIS FOLDER (TAB) takes the one that is open. It starts in Home when the data folder is empty. In the game's own question which save to delete a click only chooses, the button deletes.

On the desktop the setup screen opens in a window, in Game Mode full screen. X (TAB or F11 on a keyboard, or a click on "Full screen" at the bottom) switches on the desktop; in Game Mode there is nothing to switch, since gamescope gives every window the whole display.

Speed on an LCD Deck at 1280x800: 60 fps in most places. The battle on the beach of the first mission runs at about 45, with LEVEL OF DETAIL 50 % and MSAA OFF at about 49. A lower resolution helps little there (960x600: 46), because the processor sets the pace.

**STEADY GRAPHICS CLOCK** (setup screen, on; kept in `~/K2XPC/deck.cfg`): while a mission is played, the graphics chip is held at 1000 MHz through SteamOS's own service, without a password. It is given back five seconds after play stops (menus, loading, films) and when the program ends, in a crash as well.
It keeps away when the player has set a clock of their own or a power limit below 14 W, gives up for two minutes when the chip is busy all the time (a large picture on a TV), and stops for good when something else changes the clock. Only on a Steam Deck. `KZ_STEADY_CLOCK=0` or `1` overrides the choice. Why: STATUS.md, 24 December 2026.

**ADD TO STEAM** asks Steam to add this AppImage, the way SteamOS's own "Add to Steam" does (`/tmp/addnonsteamgamefile` and `steam://addnonsteamgame/`), through `userdata/K2XPC.desktop`, so the entry gets a name and a picture. K2XPC only reads Steam's list (`shortcuts.vdf`), never writes it. The line is there only while the AppImage is not in the list; when Steam has not added it after a minute it says how to do it by hand.

**Trackpad aiming** was taken out again on 24 December 2026 (INPUT.md).

**Gyro aiming** is OFF until switched on (PC SETTINGS > CONTROLLER; INPUT.md; until 24 December 2026 it was on while aiming). Steam's virtual pad has no motion sensors, so K2XPC reads the Deck's own beside Steam (`linux/src/steam_hid.cpp`), only while the option is on. Whoever has set a gyro in Steam Input as well should switch one of the two off. A PlayStation controller connected through Steam brings no gyro.

**Updates**, as on Windows (K2XPC.md, "Updating"): the setup screen looks up the newest release when it opens, and with CHECK FOR UPDATES; UPDATE TO <version> downloads the new AppImage beside the old one, checks size and SHA-256, puts it in its place under the same name (so the entry in Steam stays right) and starts it. WHAT CHANGED shows the notes. Only releases with a file named exactly `K2XPC-x86_64.AppImage` count. The system's `curl` does the https. `linux/include/updater.inc`.

Not there on Linux, and said so where it matters: opening `.iso` files (copy the files out), the PS3 controller's driver setup (Linux has a driver of its own).

## How it is made

| Part | Where |
|---|---|
| The part of Win32 the runtime uses (threads, events, fibers, files, virtual memory, faults) | `linux/include/winlite`, `linux/src/winlite.cpp` |
| Window, input, full screen (SDL 3) | `linux/include/window.inc`, `kbm_window.inc`, `linux/src/window_thread.cpp`, `display_sync.cpp` |
| Controllers, rumble, tilt (SDL 3) | `linux/src/pads.cpp` |
| Sound (SDL 3, through PipeWire) | `linux/include/audio_device.inc` |
| Text and pictures (FreeType, fontconfig, libpng) | `linux/src/canvas.cpp` |
| Films (FFmpeg's H.264 decoder, `lib/libffh264.so`) | `linux/src/h264.cpp`, `linux/ffmpeg`, `linux/tools/ffmpeg.py` |
| The Deck's motion sensors | `linux/src/steam_hid.cpp`, `runtime/src/gyro.h`, `runtime/src/steam_pad.h` |
| Steam's library | `linux/src/steam_library.cpp` |
| The graphics clock | `linux/src/deck_clock.cpp` |
| Setup screen, dialogs | `linux/src/launcher.cpp`, `ui.cpp`, `dialogs.cpp`; what the launcher knows is shared: `runtime/src/launcher_data.inc` |
| The game module's exports and imports | `linux/game/exports.py`, `runtime/src/game_link.cpp` |
| Package | `linux/tree.sh`, `linux/package`, `linux/tools/appdir_tar.py` |

`K2XPC_LINUX` and `#ifdef _WIN32` mark what differs in shared sources. Neither `runtime/include/kz` nor the tools or the sdk differ: the launcher's stamp covers them, and a change makes every player build again.

Things that are different on purpose:
- **RADV rounds `packHalf2x16` toward zero**, whatever rounding is asked for. On RADV the shaders convert through real 16-bit floats (`vk.real_half`). Before: 378 wrong fragment results of the renderer's test programs; after: 8, each one step off.
- **The program ends with `_exit`.** glibc waits in the destructor of a condition variable for the threads that still wait on it; Windows does not. Ending normally hung for ever.
- **Windows and dialogs belong to one thread** (`sdl_window_thread`), which starts with the first question about the display.
- The H.264 decoder and SDL are libraries of their own in `lib`, so that a player can replace them (LGPL).

## Building it (on Windows, from `port/`)

Needs in `build/linux`: a Linux sysroot (Valve's Steam Runtime sniper), clang 19.1.7 and Python 3.12 for Linux, SDL 3 and FFmpeg 7.1.1 sources, the AppImage type 2 runtime. SDL is built once with `bash linux/sdl.sh`; it runs an old wayland-scanner on a Linux machine with Steam's sniper runtime.

```
. ./env.sh; . linux/tc.sh
python linux/tools/ffmpeg.py      # once
bash linux/build.sh all         # K2XPC, ppurecomp and the test programs
bash linux/tree.sh                # build/linux/AppDir; builds K2XPC once more with counts (below), and that one goes in
bash linux/pack.sh                # packs on the Deck (mksquashfs), an AppImage is the runtime followed by a squashfs
```

Tests run on the Deck, in a folder of their own that can be deleted afterwards (`services_tests EBOOT.elf FRESH_FOLDER`, `spurs_tests EBOOT.elf inflate.bin`, `rsx_tests scenes --no-validate`): `services_tests`, `spurs_tests`, `rsx_tests`; missions with `linux/tools/section.py`. `KZ_UI_KEYS` presses the setup screen's buttons (a letter each, 0.7 s apart: `u d l r`, `a` select, `b` back, `x`), `KZ_UI_KEYS` also sends real mouse and keyboard events (list in `ui.cpp`), `KZ_UI_OUT` writes the page it shows.

`section.py NAME -1 0` continues from the save in `~/K2XPC/dev/save`; `WINDOW=1` works in Game Mode as well, but Steam stays in front until its `GAMESCOPECTRL_BASELAYER_APPID` names the game. Capped frame rates must be measured on the screen, in front. `python linux/tools/same_names.py` (on the PC) looks for types of one name with different contents.

Gyro, prompts and ADD TO STEAM have scripts of their own in `build/linux`: `gyro.py` (the view against made-up turns, `fakedeck.py`; `KZ_HIDRAW=FILE` stands for the device), `rest.sh` (the real sensors lying still), `prompts.py` (pictures of menus and HUD), `uitest.sh` with `fakesteam` (`KZ_STEAM_LIST=FILE` stands for Steam's list), `realgo.sh` with `realwrap.sh` (one start by the real Steam). A scripted controller (`KZ_PAD`, `KZ_PAD_LIVE`) leaves the real ones alone unless `KZ_PAD_REAL=1` is set. End only your own test processes, by their id: the player may be playing.

## Sources

- Valve: [recommendations](https://partner.steamgames.com/doc/steamhardware/recommendations) and [compatibility](https://partner.steamgames.com/doc/steamhardware/compat) for the Deck: 1280x800, no text under 9 pixels, the Deck's button names, everything usable with the controller
- AppImage: [type 2 runtime](https://github.com/AppImage/type2-runtime), [architecture](https://docs.appimage.org/reference/architecture.html)
- [PAGEMAP_SCAN](https://lwn.net/Articles/940767/), [Steam Runtime sniper](https://repo.steampowered.com/steamrt-images-sniper/snapshots/), [Gamescope](https://wiki.archlinux.org/index.php/Gamescope)
