<p align="center"><img src="assets/title.svg" alt="K2XPC: Killzone 2 on PC" width="760"></p>

> **This is a fork of [dodoflump/K2XPC](https://github.com/dodoflump/K2XPC)** that works on online multiplayer. It is an experiment for developers: two copies
> of the game have played in one Warzone match, on one PC, against a modified test server. There is no public server to join and no
> download here. What works, what doesn't and how it was tried: [docs/ONLINE.md](docs/ONLINE.md). Step by step: [docs/ONLINE-SETUP.md](docs/ONLINE-SETUP.md).
>
> **To play the campaign or Skirmish, get the original [K2XPC](https://github.com/dodoflump/K2XPC/releases/latest).** Everything below is its README, and all of that
> work is dodoflump's.

**K2XPC runs Killzone 2 natively on Windows, Linux and the Steam Deck, built from your own copy of the game.** It is not an emulator: the game's original
PS3 code (the main processor and all of its SPU programs) is translated into native x86-64 code on your PC, and its graphics run
on a Vulkan renderer of our own. You get the original game, at the original engine's pace, at the frame rates and resolutions
of a modern PC, and it looks the way it did on the PS3. **The European, US and Asian versions are supported.**

## STEAM DECK SUPPORTED NOW

Since 1.1.0 there is a native Linux version, one AppImage for the Steam Deck and desktop Linux. No Proton needed. See [Steam Deck and Linux](#steam-deck-and-linux).

![Campaign progress: 100%](assets/campaign_progress.svg)

The whole campaign has been played through on K2XPC, from the first mission to the final fight.

> K2XPC contains nothing of the game: no code, no data, no pictures, no sound. You need your own copy of Killzone 2 and its
> updates. K2XPC never decrypts anything.

**[Download K2XPC 1.1.0](https://github.com/dodoflump/K2XPC/releases/latest)** · **[How to set it up (video)](https://youtu.be/cZdSGMUft-o)** · **[Showcase (video)](https://www.youtube.com/watch?v=HRAVSuuN7tU)**

---

## What is K2XPC?

Killzone 2 came out in 2009, only on the PlayStation 3. K2XPC is a fan project that brings it to Windows, Linux and
the Steam Deck, so you can play your own copy on modern hardware.

**What it does**

- It takes the game files you provide and builds a native version of the game from them, once, on your own PC or Steam Deck.
- It plays the whole campaign, and Skirmish against bots on every map, including the map packs.
- It keeps the original look, sound and gameplay, and adds what you expect on a PC: higher resolutions and frame rates, wide
  screens, mouse and keyboard, modern controllers, gyro aiming, graphics options and cheats.
- The extras, like cheats, gyro aiming and saturation, start off or at the original game's value.

**What it doesn't do**

- It is not a remaster: no new textures, models or lighting.
- It has no online multiplayer you can join. This fork has an [experimental start](docs/ONLINE.md).
- It doesn't come with the game, and it can't decrypt your files for you.
- It can't promise smooth performance on every PC.

The full list is under [Limits of the port](#limits-of-the-port).

---

## Screenshots

![K2XPC on an RTX 3080 and i7-13700KF at 1440p, 104 fps](assets/screenshot1.png)
*RTX 3080 and i7-13700KF at 1440p: 104 fps with the FPS counter on.*

![K2XPC on an RTX 3080 and i7-13700KF at 4K with 4K post-processing](assets/screenshot2.png)
*RTX 3080 and i7-13700KF at 4K with post-processing at 4K too, frame rate set to 60. The prompt shows the mouse button, as it does when you play with mouse and keyboard.*

---

## Supported versions

| Region | Disc | Update | Status |
|---|---|---|---|
| Europe | BCES00081 | 1.29, with 1.28's data | Supported: the campaign played from start to finish |
| USA | BCUS98116 | 1.29, with 1.28's data | Supported: the same game, tested less than the European version |
| Asia | BCAS20066 | its own 1.29, with its own 1.28's data | Supported: the same game code, tested less than the European version |

## Faithful to the PS3

K2XPC is checked directly against a real PS3, not against memory of how the game looked.

- **The game's own shaders**: every one of the game's 3,629 shader programs is translated from your copy to Vulkan. Nothing is
  remade, replaced or "remastered".
- **Compared with a real PS3**: frames of the opening cutscene were lined up with a recording of the game running on a PS3. Colour
  agrees within 5 % in every channel, with a brightness correlation of up to 0.995. Whenever something looked off, the same spot
  was played on a real PS3 side by side; where the PS3 shows it too (like a flicker on one floor), it stays, because that is the
  original game.
- **Post-processing matches the console's own code**: motion blur, depth of field, bloom and the rest were checked frame by frame
  against the PS3's SPU programs over about 130,000 frames in nine missions. At most 0.3 % of the values differ, by 1 step of 255.
- **Even more faithful now**: since 1.0.9, gun smoke, dust and explosion smoke are as see-through as the original game intends. K2XPC
  drew them up to twice as opaque before. A player spotted it by comparing with the PS3
  ([issue 80](https://github.com/dodoflump/K2XPC/issues/80)).
- **ORIGINAL means original**: with the graphics options on ORIGINAL you get the console's own 2x anti-aliasing and filter, and its
  post-processing resolution, just at your resolution and frame rate.

## Built for speed

K2XPC was optimised from the ground up. Corinth Sands, the heaviest stretch of the first mission, with no frame limit
(RTX 3080 and i7-13700KF, graphics options on ORIGINAL). The performance of each tested PC while playing is under
[Tested on](#tested-on).

| Resolution | Average fps | 1 % low |
|---|---|---|
| 1280x720 | 245 | 155 |
| 2560x1440 | 234 | 146 |
| 3840x2160 | 208 | 146 |

- **Native code, no interpreter**: both the main game code and all of its SPU programs are translated ahead of time, once, on your PC.
- **Multithreaded from top to bottom**: the PS3's SPU work runs on up to six worker threads, plus helpers for the engine's tasks,
  sized to your processor. Four-core, eight-thread processors are taken into account too.
- **Post-processing on the GPU**: motion blur, depth of field, bloom, lens flares, vignette and film grain run as compute shaders,
  checked against the console's own SPU code frame by frame.
- **No shader stutter**: the first launch prepares every shader and pipeline the campaign uses, so nothing compiles while you play.
- **Less loading stutter than the original**: when a new part of a level was due, the game checked only ten times a second whether
  it had finished loading, which showed as a stutter around checkpoints. Since 1.1.0 it checks every millisecond.
- **Fast first launch**: building the game code takes about a minute on a fast PC, using as many threads as you choose.

## Graphics options

- Aspect ratio: automatic (your screen's), 16:9, 16:10, 21:9 or 32:9. Wider screens see more at the sides; the HUD, menus and films keep
  their shape.
- Resolution from 640x360 up to 3840x2160, or 5120x1440 on the widest screens, in windowed, borderless or fullscreen mode. The first
  start uses your screen's own.
- Frame rate: 30, 45, 60, 75, 90, 120, your monitor's refresh rate, half of it, or uncapped.
- Cutscene frame rate: original (30 fps, as on the console) or unlocked to your frame rate.
- MSAA: original, off, 2x, 4x or 8x.
- Post-processing resolution from the original 640x360 up to full resolution, and a switch for each effect.
- Shadow quality: automatic, the original 1024, 2048, 3072 or 4096.
- Level of detail: 50 % to 300 % of the original distances. It changes the scenery only, not soldiers.
- Saturation: 0 % to 200 %, 100 % is the original picture.
- Field of view, weapon field of view and aiming field of view.
- An FPS counter, simple or detailed (1 % low, longest frame, frame graph), drawn in the style of the game's menus.

## Controls

- **Mouse and keyboard, built in**: raw mouse input that moves the view every frame, every action rebindable, mouse,
  aiming and vehicle sensitivity with exact values, invert, hold or toggle for aim, sprint and crouch, sniper zoom on the wheel,
  a weapon wheel on held Q, and the game's valve and charge sections played with the mouse. Prompts show your keys.
- **Controllers**: Xbox controllers with Xbox button prompts, the DualShock 4 with its motion sensors (as on the PS3), the
  DualSense, and the PS3 controller over USB after a one-time setup in the launcher. Vibration on or off.
- **Gyro aiming**: with the Steam Deck, the DualShock 4 and the DualSense, on foot, in vehicles and at mounted guns. Off, while
  aiming or always, with its own sensitivity.
- **Dead zones** for the left and right stick.
- **Steady aim**: your view stays where you point it when you aim down sights, with the mouse and with a controller.
- **Reduced input delay**: an option that cuts controller latency from about 70 ms to about 19 ms.

## Skirmish options

Skirmish has the match options of multiplayer's Create Match: up to 16 bots, which game types are played with their time and score
limits, friendly fire, enemies on radar, bot faction, faction balancing, badge combinations, and 12 weapons to switch on or off.

## Cheats

A CHEATS page with infinite ammo, infinite grenades, god mode, the crosshair on Elite, all levels unlocked and Elite difficulty
unlocked. Everything is off until you turn it on. The two unlocks use a separate copy of your campaign save, so your own progress
stays as it is.

## Also included

- **DLC SUPPORT**: the three map packs (Steel & Titanium, Flash & Thunder, Napalm & Cordite) play in Skirmish, all six maps. Optional;
  see [DLC map packs](#dlc-map-packs-optional).
- **Trophies**: the game's trophies with their icons, a list in the main menu and a pop-up when you earn one. You can switch them off.
- **Surround sound**: 5.1 and 7.1, chosen from your Windows speaker setup.
- **16 languages**, including the game's own voices in French, Italian, German, Spanish, Polish and Russian. All of K2XPC's own
  menus and prompts are translated too.
- **A launcher** that finds your game files, builds the game once, and starts it. Put the game and both updates in one folder and
  it tells you what is there and what is missing.
- **Bugs fixed that the console never showed**, such as a crash in The Cruiser's landing bay at high frame rates.
- **F9 bug reports**: press F9 to save a picture and a recording of the frame for anyone helping you.

## Tested on

| PC | Graphics | Processor | Performance |
|---|---|---|---|
| Desktop | NVIDIA GeForce RTX 3080 (10 GB) | Intel Core i7-13700KF | 120 fps locked at 1440p, 80 to 90 fps constant at 4K |
| Desktop | AMD Radeon RX 6700 XT | AMD Ryzen 7 5800X3D | 90 fps nearly locked at 1440p, 60 fps locked at 4K |
| Handheld | Steam Deck LCD (native Linux version) | AMD APU | 1280x800: 30 to 60 fps in most places, 20 to 30 fps in the biggest battles later in the game |
| Handheld | ASUS ROG Ally | AMD Ryzen Z1 Extreme | 60 fps nearly locked at 900p (25 W), 30 fps locked at 15 W |

## What you need

- Windows 10 or 11 (64-bit), a Steam Deck or 64-bit Linux, a graphics card with Vulkan, a processor with AVX2 (Intel Core 4th generation or newer, AMD Ryzen or
  newer), about 300 MB of free space plus your game files. K2XPC is built for AVX2 and does not start without it.
- Your own Killzone 2: the European disc **BCES00081**, the USA disc **BCUS98116** or the Asian disc **BCAS20066**, copied to your PC (the
  folder with PS3_GAME) or as a decrypted .iso. The USA and Asian versions have been tested less than the European one.
- **Update 1.29**, with its EBOOT decrypted and saved as `USRDIR\EBOOT.elf`.
- **Update 1.28's data** (`added_data_ps3.psarc` and `patch_data_ps3`). Update 1.29 holds only the new EBOOT.

### DLC map packs (optional)

**DLC NEEDS THE NEW [PS3 BINARY DECRYPTER V2](https://www.mediafire.com/file/v6i41vwurtrbkof/PS3_Binary_DecrypterV2.rar/file) TO WORK.** USA DLC decryption has been fixed
in it. **Asian DLC is not supported with this decrypter.**

Decrypt these three files from your own map packs:

| Decrypt this | You get |
|---|---|
| `dlc_1_data_ps3.psarc.edat` | `dlc_1_data_ps3.psarc` |
| `dlc_2_data_ps3.psarc.edat` | `dlc_2_data_ps3.psarc` |
| `dlc_3_data_ps3.psarc.edat` | `dlc_3_data_ps3.psarc` |

Put the decrypted files in any folder inside **UPDATE AND GAME DATA HERE** and press **SCAN AGAIN**. The launcher shows which packs it
found and prepares their shaders. You can use one pack or all three, and add them later. The maps appear in Skirmish's map list.

### Tools for the updates and DLC

K2XPC does not decrypt or install anything. These third-party tools can, from your own files:

- **[PyKG](https://github.com/AphelionWasTaken/PyKG)**: extracts the update packages (.pkg). On Steam Deck and Linux, get
  **[PyKG for Linux](https://github.com/AphelionWasTaken/PyKG/releases/download/v0.1.5/PyKG_Linux.zip)**.
- **[PS3 Binary Decrypter V2](https://www.mediafire.com/file/v6i41vwurtrbkof/PS3_Binary_DecrypterV2.rar/file)** for Windows: decrypts the update's
  EBOOT.BIN to EBOOT.elf, and the European and USA DLC files.
- **[PS3 Decrypter for SteamOS](https://www.mediafire.com/file/7mwnq5s7z3acwgh/PS3Decrypter-SteamOS.zip/file)** for Steam Deck and
  Linux: decrypts the update's EBOOT.BIN to EBOOT.elf.
- **Or [RPCS3](https://rpcs3.net)**: install the updates in RPCS3, then use its *Utilities > Decrypt PS3 Binaries* on the EBOOT.BIN.

## Limits of the port

What K2XPC can't do, or hasn't been tested with. Some of this may change, but nothing here is promised.

**Not included**

- **Online multiplayer (Warzone).** This port was originally designed only to make the full campaign playable, not multiplayer. The
  official servers are gone, and playing on fan servers would need a sign-in system and the cooperation of the people who run them.
  As of now, that's beyond me. If you have experience with this, **I'd be more than happy to see a forked version with working
  multiplayer.** Everything else works so well that it would be great to have this too. Until then, Skirmish against bots works, with
  all maps. *(This fork is an attempt at it: [docs/ONLINE.md](docs/ONLINE.md).)*
- **PSN features**: friends, messages, clans, voice chat and syncing trophies. Trophies are kept on your PC only.
- **A macOS version.** A player made a fork for the Mac, [K2XMac](https://github.com/sub0x0ne/K2XMac/). It isn't made or tested by me.
- **HDR, save states, DLSS/FSR/XeSS and texture packs.**
- **Changing controller buttons.** Every mouse and keyboard action can be changed, but a controller uses the game's own layouts.
- **PS3 controllers over Bluetooth on Windows.** They work over USB only.
- **On Linux**: .iso files (copy the files out of them first).

**Hardware**

- **Processors without AVX2** can't start K2XPC.
- **Weak graphics cards** may still not run it smoothly. 640x360, 854x480 and 960x540 can help, but we haven't tested them on such a
  card, and the picture gets softer.
- **The Steam Deck** can drop below 30 fps in the biggest battles. Only the LCD model has been tested, not the OLED model or other
  Linux systems.
- **Integrated graphics** can struggle in heavy fights. Newer handhelds like the ROG Ally do fine, see [Tested on](#tested-on).
- **Most testing is done on one NVIDIA PC.** AMD and Intel graphics cards are supported, but some problems only show up on
  cards we don't have, so those fixes depend on players' reports.
- **Your processor can be the limit.** In heavy scenes a faster graphics card or a lower resolution may not raise the frame rate.

**The game itself**

- **The USA and Asian versions** have been tested less than the European one.
- **High frame rates go beyond what the PS3 ever ran.** If something acts strangely, try 60 fps, or set CUTSCENE FRAME RATE to ORIGINAL.
- **On wide screens**, the HUD, menus and films keep their original 16:9 shape.
- **Bugs of the original game** may still be there. Most are left as they were, unless they crash the game or stop you from playing.

**Your files**

- **K2XPC doesn't decrypt anything.** You need your own copy of the game, and you have to prepare the updates and map packs yourself.
- **Encrypted ISOs don't work.** The .iso of your disc has to be decrypted. This has only been tested with a USA disc on Windows 11.
- **The demo and other versions** of the game aren't supported yet.

## Setup on Windows

1. Download **K2XPC 1.1.0** from [Releases](https://github.com/dodoflump/K2XPC/releases/latest) and unzip it somewhere you can write to (not Program Files).
2. Put the game, update 1.29 and update 1.28's data in the folder **UPDATE AND GAME DATA HERE**, in folders of any name.
   A decrypted .iso of the disc can go in as it is. The text file in that folder shows an example. Your decrypted DLC files can go in there too.
3. Start **K2XPC.exe**. It checks the folder, then **BUILD GAME CODE** builds the game for your PC, once.
4. **PLAY**.

The [setup video](https://youtu.be/cZdSGMUft-o) walks through every step.

## Steam Deck and Linux

1. In Desktop Mode, download **K2XPC-x86_64.AppImage** from [Releases](https://github.com/dodoflump/K2XPC/releases/latest). Right click it, open Properties, then
   Permissions, and allow it to run as a program.
2. Start it once. It makes the folder `K2XPC` in your Home folder, with **UPDATE AND GAME DATA HERE** inside. Your saves and settings
   are kept in the `K2XPC` folder too.
3. Put the game, update 1.29 (with its decrypted `EBOOT.elf`) and update 1.28's data in there, or press **CHOOSE FOLDER** if they are
   somewhere else, like an SD card. The Linux tools are under [Tools for the updates and DLC](#tools-for-the-updates-and-dlc).
4. **BUILD GAME CODE**, once. It takes about 7 minutes on an LCD Steam Deck. Keep it plugged in.
5. **ADD TO STEAM** if you want to play in Game Mode, then **PLAY**.

It opens in a window on the desktop and in full screen in Game Mode. On the desktop, F11 switches between the two.

**To update**, press **CHECK FOR UPDATES** on the setup screen, then **UPDATE TO** the new version. K2XPC downloads it, puts it in place
and starts again. Your saves, settings and Steam entry stay.

**STEADY GRAPHICS CLOCK** on the setup screen stops the Deck from clocking its graphics chip too low in the middle of a fight. It uses
SteamOS's own service, gives the clock back when you stop playing, and can be switched off.

## Source code

The source of K2XPC is in this repository, and comes with each release (*K2XPC-source-1.1.0.zip*). It is built locally with
CMake, Ninja and clang-cl; see [docs/BUILD.md](docs/BUILD.md), and [docs/STEAMDECK.md](docs/STEAMDECK.md) for Linux. The game itself is never part of it.

---

*Killzone is a trademark of Sony Interactive Entertainment. K2XPC is a fan project, not made or endorsed by Sony Interactive
Entertainment or Guerrilla Games. It contains no part of the game.*
