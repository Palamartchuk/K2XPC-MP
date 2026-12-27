# K2XPC: the launcher, and the game built on the player's PC

K2XPC ships without anything of the game: no data, no translated code. The player points it at their own copy, with a decrypted
EBOOT, and on first launch it translates and compiles the game code on their PC. The result runs exactly as a development build:
the same compiler, the same flags, the same code (Corinth Sands at 1440p without a limit: 126.0 and 126.2 fps, against 122.5 to
126.1 for the development build).

## Two modules
- **The exe**: runtime, renderer and launcher, no game code. `K2XPC.exe` in the package, `kz2.exe` in development (see "The package build"). It exports the runtime's
  functions the game code calls: those marked `KZ_RT` in `runtime/include/kz/*.h`, plus `runtime/game/exe_exports.txt` (the runtime's
  versions of hooked functions, and `_setjmp`, `exp2f`, `log2f`, `memcpy`, `memset` from its C library).
- **The game module** (`k2xpc_game.dll`): everything the recompilers write, plus `runtime/game/game_module.cpp`. No C library and no
  entry point (`/NODEFAULTLIB /NOENTRY`); it imports only from the exe. Its exports are `runtime/game/k2xpc_game.def`: `kz_game_link`,
  the original of every hooked function and the game functions the runtime calls directly.
- The exe loads the module delay-loaded: it starts without one (the launcher), and links it with `kz_game_attach` (`game_link.cpp`)
  when the game starts. Its import library for the module comes from the `.def` file alone (`llvm-lib /def`), so building the exe
  needs no game code.
- `game_link.h`: `kz_game_link` hands the module the runtime's lock table (`reservation.h`: one table for both, or locks between game
  threads and the runtime would silently break) and receives the recompilers' tables. The module keeps its own copy of the pointer to
  `kz_func_table`, so that its indirect calls cost no more than before. `kGameLinkVersion` changes with any change of this contract;
  the runtime refuses a module with another number, and the launcher rebuilds it.

## Game code without a C library
The player has no Visual Studio, so the game code is compiled with clang's own headers only: `/X` (no INCLUDE), `-Zl` (no default
library) and `-D__MM_MALLOC_H` (the one clang header that wants the C library). The headers use compiler built-ins instead of
`<cmath>`, `<bit>` and `<atomic>`, and the recompilers write built-ins (`__builtin_sqrt`, `__builtin_rotateleft64`, `__builtin_clzg`,
`__atomic_thread_fence`, `__builtin_memcpy`): the same instructions as before. `-fno-math-errno` lets the square root stay an
instruction. The build stays hosted, not `-ffreestanding`: that would make `_setjmp` an ordinary function, without the frame
Microsoft's `longjmp` unwinds to and without "returns twice" (tried: the game stopped after loading the checkpoint).

## Building on the player's PC (`game_build.cpp`)
`K2XPC.exe --build-game EBOOT.elf [folder]` (`kz2.exe` in development) does it on the console; the launcher will run the same function with a progress bar.
1. The EBOOT: a still encrypted one (`SCE` at the start) is refused with a message; K2XPC never decrypts. The SHA-256 of its entry and
   loaded segments must be `kGameRequired` (`game_build.h`): BCES00081 with update 1.29, the update's EBOOT (`<update>/USRDIR/EBOOT.elf`,
   segments `7aace058…`). The launcher finds the disc folder (holding PS3_GAME) and the updates of its TITLE_ID in
   `UPDATE AND GAME DATA HERE` (below), or in a folder of their own (CHOOSE FOLDER). PLAY
   sets `KZ_DISC` to the disc, and the shaders are collected from the disc's data_ps3.psarc with the update's .pspatch applied
   (`prepare.py --patches`, `tools/versions/pspatch.py`). The
   segments rather than the whole file, because decryption tools may write the same code and data with different headers.
2. `tools/ppurecomp.exe` (3.4 s; 11.5 s on one thread) and `tools/spurecomp/spurecomp.py` (3.3 s; 13.4 s on one, Python with `-E -s`)
   write the code into `game/build`. Both take `--jobs N`; what they write does not depend on it.
3. `ppu_funcs.h` (50,000 declarations, the first line of every PPU file) is read once into a precompiled header, which saves each
   PPU file a quarter of its time. Then the bundled clang compiles the 555 files with the flags of `CMakeLists.txt` (Release), the largest first, as many at once as the
   processors and the free memory allow (about 1.5 GB each), or as many as the player chose (THREADS, below).
4. `lld-link` against `sdk/lib/kz2.lib` only. `game/k2xpc_game.stamp` records what it was built from (the EBOOT's segments, the game
   link version, every file of `sdk/`, `tools/` and the compiler): `game_build_current` says whether a rebuild is needed.
   The 300 MB of sources and objects are deleted afterwards (`KZ_KEEP_BUILD=1` keeps them).

### ONLINE
Beside PLAY: the settings of online play: server, sign-in, name, certificate (off by default; ONLINE.md).

### THREADS
The launcher counts the PC's threads and shows a THREADS button where the build is started: AUTO, all, then two fewer at a time down
to 2 and 1 (`build_threads` in k2xpc.cfg, 0 = AUTO; `--build-game EBOOT folder --threads N` on the console). AUTO gives every thread to
the stages that need little memory and as many compilers as the free memory carries. A number chosen by hand is used as it is, in
every stage. i7-13700KF, EU copy, 16 December 2026, code and shaders, in fresh copies of the package:

| THREADS | before | now |
|---|---|---|
| 16 | 87.4 s (files not in memory yet) | 50.6 s |
| AUTO (15 compilers) | 78.5 s | 51.5 s |
| 8 | 97.3 s | 67.4 s |
| 4 | | 121.7 s |

The module is the same with every number, and the same as before these changes, but for the time stamp in its header.

## Shaders on first launch
The renderer compiles a pipeline the first time a draw needs it, and the draw waits for it: on an empty cache that is stutter
(Corinth Sands at 1440p: 211 waits, 1.57 s in all, frames up to 73.7 ms). So the first launch prepares them all, after the game code:
1. **SHADERS** (`tools/shaders/prepare.py`, Python, 6 s): every RSX program of the player's `data_ps3.psarc` and EBOOT, as
   `extract.py` collects them, written as the renderer's program pack (`game/shaders/programs.bin`, as `pack.py` writes it).
2. It fills in `sdk/shaders/pipelines.k2x` with that code and adds the pipelines to `<user>/gpu/pipelines.bin`.
3. **PIPELINES** (`kz2 --prepare-shaders GPU_DIR PROGRAMS [THREADS]`, 3 s on an RTX 3080 whose driver knows them already): Vulkan without a window compiles every one of
   them into the driver's cache (`driver_cache.bin`), with progress.
The game then finds them all in the cache: 0 waits on the same run.
`<user>/gpu/translator.txt` holds the shader translator's version (`kShaderTranslator`, game_build.h). When K2XPC is updated to one that writes other shader code, the launcher shows
"The shaders are to be prepared again" and PREPARE SHADERS, which empties the driver's cache and fills it anew. `K2XPC.exe --build-game EBOOT.elf --shaders-only` does the same on the console.

`pipelines.k2x` is what K2XPC ships of the shaders: for each pipeline the render state (the renderer's `PipeKey`) and the first
16 bytes of the SHA-256 of its two programs, no code. `tools/shaders/pipeline_list.py PIPELINES.bin PROGRAMS.bin OUT.k2x` makes it
from a played game's cache (4,534 pipelines, 866 KB: every mission section played once, 17 December 2026; 4,917 since 22 December 2026, 939 KB, with Skirmish on the six pack maps; a copy without the packs leaves their 195 out). The depth is written as
D24S8 in the list and translated to the format of the card when it is read (AMD: D32S8). With the first list of 2,414, rebuilt on this PC
from the game's files alone, the program pack and all its pipeline records were identical, byte for byte, to the ones the game
recorded. Pipelines not in the list (levels not yet played for it) are compiled while playing, as before, and kept for the next
start. When the renderer's key changes, the list is made again (its key version must match the renderer's).
When K2XPC starts the game, `KZ_PROGRAMS` and `KZ_GPU_CACHE` point at `game/shaders/programs.bin` and `<user>/gpu`.

## The package build
`tools/package/make_package.sh` configures `build/pkg` with `-DK2XPC_PACKAGE=ON` when it is missing, builds the exe there and lays out
the install. That build is the same program as development's `kz2.exe`, except:
- It is named **K2XPC.exe**, and its import library is `K2XPC.lib` (`sdk/lib`). The game module records the exe's name when it is
  linked, so the builder links it against the import library named like the running exe: `kz2.lib` in development, `K2XPC.lib` in the
  package. A module built for one does not load in the other.
- It is a **windowed program** (`/SUBSYSTEM:WINDOWS`, still entered through `main`): no console window. With nowhere to print, as when
  started from Explorer, its log goes to `<install>/userdata/k2xpc.log`. The four runs before
  are kept as `k2xpc.1.log` to `k2xpc.4.log` (main.cpp, keep_logs; a run that logged nothing takes no place). Given somewhere (a redirected file, or the pipe the builder
  gives its own `--prepare-shaders`), it keeps it; `--build-game` started from a terminal attaches to it and prints there.
- Development stays a console program, so that every script and log works as before.
Both carry `runtime/res/k2xpc.rc`: K2XPC's icon, also on the launcher's and the game's windows, and version details.

### Version
K2XPC-MP has a version of its own, 0.1.2, which says nothing about the original's: it is based on K2XPC 1.1.2. The launcher shows both. The program is still called
K2XPC.exe, and `userdata`, `game` and `k2xpc.cfg` keep their names, so saves and settings made with K2XPC stay where they are.
K2XPC-MP does not look for updates (`kFork` in `updater.h`): what "UPDATE" below says is about the original.

The icon is drawn for K2XPC (`tools/package/make_icon.py` makes it): a dark tile with a sweep of warm light like the launcher's, and
"K2" over "XPC" in the angular stencil letters of the GitHub page's title, "K2" alone at 16 and 24 pixels (20 December 2026; the
earlier "K2X" in Bahnschrift is in build/snapshots/icon-before-1.0). `runtime/res/k2xpc_1024.png` is the large version.

Tested as a player starts it: K2XPC.exe from PowerShell's Start-Process (no console, no handles), a fresh install, nothing installed:
the log went to `userdata/k2xpc.log`, the first launch built the game code and shaders, and PLAY ran the game.

## The install folder
`tools/package/make_package.sh` lays it out from a build (183 MB, nearly all of it clang and lld):

    K2XPC.exe                     sdk/include/kz/*.h    sdk/game/game_module.cpp, fltused.cpp, k2xpc_game.def    sdk/lib/K2XPC.lib
    tools/ppurecomp.exe, hooks.txt                      tools/spurecomp/spurecomp.py, spu_isa.py, programs.py, analyze.py
    toolchain/llvm/bin/clang-cl.exe, lld-link.exe       toolchain/llvm/lib/clang/19/include    toolchain/llvm/LICENSE.TXT
    sdk/shaders/pipelines.k2x     tools/shaders/prepare.py, extract.py, sho.py    tools/psarc/psarc.py
    toolchain/python/             Python's embeddable package, whole (python.exe, python312.zip, its modules, LICENSE.txt)
    THIRD_PARTY.txt               what of others is included, and where its licence is
    server/                       only with SERVER=folder: the game server for online play on this PC (ONLINE.md)
    game/                         written on first launch

173 MB as shipped, about 300 MB after the first launch (the game module, the program pack and the driver's cache). The install folder
must be writable (not Program Files).

**The toolchain** (`tools/package/get_toolchain.sh`, into `build/toolchain`; `make_package.sh` takes it from there):
- LLVM 19.1.5 for Windows from the LLVM project's GitHub release (`clang+llvm-19.1.5-x86_64-pc-windows-msvc.tar.xz`, 845 MB), checked
  against its GPG signature with the LLVM release keys (signed by the release manager's key B6C8 F982 82B9 44E3 B0D5 C253 0FC3 042E
  345A D05D). Only clang-cl, lld-link, clang's headers and the licence are kept: 148 MB. The same version as Visual Studio's clang,
  and the same code: six generated files (PPU and SPU) compiled with both give identical objects, byte for byte.
- Python 3.12.10's embeddable package for x64 from python.org (11 MB, 22 MB unpacked), checked against python.org's MD5 (python.org
  lists no SHA-256 for it; its Sigstore bundle would need the Sigstore tool). Its `python312._pth` leaves the script's folder off the
  module path, so `spurecomp.py` and `prepare.py` add their own.
- A first launch with nothing else (no Visual Studio, no installed Python, PATH only System32): game code and shaders in 69.6 s; the
  game then ran Corinth Sands at 1440p at its 120 fps limit, with 0 waits for pipelines.

## Versions: Europe and USA (16 December 2026)
The USA disc (BCUS98116) and its update 1.29 are the European ones byte for byte except for the title ID in PARAM.SFO: the update's EBOOT.elf,
the disc's data_ps3.psarc, EBOOT, icon and movies are identical. One game module serves both. `kGameVersions` (game_build.h) lists them;
the update's place on the console's drive follows the copy's title ID (`fs_title_id`, /dev_hdd0/game/<id>), and the launcher shows a NOTE
for the USA version: the same game, tested less. Tested on the USA copy (16 December 2026): a fresh start through the language screen, gamma,
the title screen, the main menu with PC SETTINGS, a new campaign into Corinth River's first scene and the pause menu, with no errors; the launcher
shows it as found and matching, with the NOTE. Not played further than that.
**Update 1.28's data**: the 1.29 package holds only the new EBOOT. Its code needs what update 1.28 installed into the same folder
(`USRDIR/added_data_ps3.psarc`, `USRDIR/patch_data_ps3/*.pspatch`); without it the game stopped before its first screen (tried with the
European copy's data hidden). `update_has_data` checks for both: the launcher says so (status "Your 1.29 folder needs update 1.28's data"),
and a direct start stops with the same message instead of crashing.
**Separate 1.28 and 1.29 folders** (as the two update packages come out when extracted): when the 1.29 folder lacks the data, the launcher looks for an
update folder of the same title ID that has it (in the data folder, APP_VER 01.28 first), shows it as 1.28 DATA and puts both together in `userdata/update/<TITLE_ID>`
(`combine`): 1.29's top level and USRDIR (its files win), 1.28's added_data_ps3.psarc, patch_data_ps3 and TROPDIR (its 84 trophies; the disc has 52). Hard links where the drive allows, else
copies; `combined.txt` records the sources, and it is made again when they change. The player's folders are not changed. The game and the build use
the combined folder's EBOOT. Folders next to the disc with the same title ID: 1.29 is taken as the update before others.
Tested 16 December 2026 with the European update split into a 1.29 folder (PARAM.SFO, decrypted EBOOT) and a 1.28 folder (the data): none, next to
the disc, and chosen one level deep; a fresh start from the combined folder into Corinth River's first scene.

## The launcher (`launcher.cpp`)
The exe started without arguments opens it (a console it was started with alone is hidden); with arguments it runs the game
directly, as before. Direct2D, DirectWrite and WIC, all part of Windows. A design of K2XPC's own: a dark field, drifting ribbons of
warm light, a clock, and the player's own game art (`ICON0.PNG`, `PIC1.PNG` from their PS3_GAME, read at run time).
- **The copy** (since 19 December 2026; before, CHOOSE GAME FOLDER, CHOOSE UPDATE 1.29 and CHOOSE 1.28 FOLDER): the player puts everything in
  `<install>/UPDATE AND GAME DATA HERE`, which the package ships with `READ ME - WHAT GOES HERE.txt` (the launcher makes both again when they are
  missing). `find_in` in launcher.cpp looks four folders deep, whatever they are called, without going into a PS3_GAME, an update folder or any
  USRDIR; links to folders elsewhere count. A disc K2XPC knows wins over another; the update of its TITLE_ID with APP_VER 01.29 and an
  EBOOT.elf; 1.28's data from that update or from another of the same TITLE_ID. The page shows DATA FOLDER and a row each for GAME, UPDATE 1.29
  and UPDATE 1.28 (found where, or not found), and NEXT, one sentence that says what to do now (STATUS once all is there). When something is missing, `scan` also notes what could be it: a `.pkg`
  or an archive with the game's name or number in its own, and a folder with PARAM.SFO and `USRDIR/data_ps3.psarc` that is not called PS3_GAME (`Info::hint`). SHOW ME HOW opens the README's part on the game files. OPEN DATA FOLDER opens it in Explorer, SCAN
  AGAIN looks again, and so does coming back to the window. Folders chosen with earlier launchers (`game_folder`, `update_folder`, `data_folder`
  in k2xpc.cfg) are still used when the data folder holds no game, so an existing install keeps working. Status: no game there, EBOOT missing, still
  encrypted (an `EBOOT.BIN` only, or a SELF), not this copy, needs building, building, failed (with the log's end), ready.
- **The disc as an .iso** (22 December 2026, `iso.cpp`): looked for in the same places as the folders and used when no known game folder is there, so an existing install is not
  touched. A decrypted one only. `iso_look` reads the file's own list (ISO 9660): PARAM.SFO (readable on an encrypted disc too), whether `data_ps3.psarc` begins as an archive, and whether
  any file lies beyond the end. Encrypted, cut off or another disc: STATUS names the file and says what to do; nothing is decrypted. `iso_open` has Windows attach it (virtdisk.dll, no
  administrator rights) read-only and without a drive letter, bound to a handle of the process: it is gone when K2XPC ends, a crash included. The path is `\\.\Volume{..}\` and not `\\?\Volume{..}\`,
  because only there Windows takes a `/`. One the player opened in Explorer is used as it is and stays. While K2XPC runs the .iso cannot be moved or deleted.
- **Where it cannot work** (`place_problem`, 27 December 2026) is said before anything else: K2XPC.exe alone, without `tools` and without a built game, as Explorer starts it from inside a .zip; and a folder
  that cannot be written to.
- **CHOOSE FOLDER** (20 December 2026): another folder to look in besides `UPDATE AND GAME DATA HERE` (a Windows folder picker; `use_folder`). While something is missing it adds one, up to four, so that
  the game can be on one drive and the updates on another; when all is there it replaces them. Each is a line `scan_folder` in k2xpc.cfg, the newest last: versions before 0.1.3 use only that one.
  PS3_GAME and USRDIR stand for the folder around them. While something is missing, a folder, an .iso or a .pkg dropped on the window does the same. Choosing K2XPC's own data folder goes back to it alone. Nothing is written into
  a chosen folder (the READ ME goes only into K2XPC's own). Any folder may be chosen, a whole drive too: what cannot be read is passed over
  (`subdirs`, `there` in launcher.cpp; before, a step of a directory iterator that failed ended the program). With many buttons they get narrower.
- **The first build**: BUILD GAME CODE runs `game_build_run` on a thread with a progress bar (stage, files, time); CANCEL stops it. No button is chosen meanwhile and ESC only goes to CANCEL,
  because a stopped build starts from nothing.
  The check after starting (`game_build_current`) hashes about 180 MB, in the background.
- **Play** returns the EBOOT and `<install>/userdata` to `main`, which runs the game in the same process. SAVES opens that folder.
  TOOLS has what is seldom needed: the folders, THREADS, REBUILD, CLEAR SHADER CACHE.
- **Languages**: Portuguese on a Portuguese Windows, English on any other (`launcher_text.cpp`). A test with `KZ_LAUNCHER_SHOTS` logs each text that the table lacks.
- Keyboard (arrows, Tab, Enter, Esc), mouse, and XInput controllers (D-pad or stick, A, B). Laid out on 1280x720 and scaled; per
  monitor DPI.
- Tests: `KZ_LAUNCHER_SHOTS=folder` draws off screen, without a window, and saves the page every 2 s; `KZ_LAUNCHER_KEYS="4:enter,90:esc"`
  presses keys. A first launch tested so: the build from the launcher (13 compilers at once), then PLAY into the game.

## Which folder is update 1.29 (21 December 2026, issues 28 and 31)
Until then the version and title ID in a folder's PARAM.SFO decided. Players extract one package over the other, or take the other region's update, and the launcher said "not found" beside a folder that held the right EBOOT. Now the contents decide (`look_at`, `pick` in launcher.cpp):
a folder with a USRDIR that has an EBOOT or the updates' data is looked at, and 1.29 is the one whose EBOOT.elf (or EBOOT.BIN, decrypted but not renamed) has update 1.29's segments, which are the same for Europe and the USA. 1.28's data may come from either region: the archives of both discs are
the same, and so are the 737 patches, except for the Norwegian pause page. When the PARAM.SFO is missing or says something else, `combine` puts the update together in `userdata/update/<TITLE_ID>` with a PARAM.SFO of its own, and a NOTE says what is odd. Otherwise the status says what each folder
claims to be and what is wrong. The log lists every update folder looked at. Tests: `tools/bench/updatefolders.sh`, sixteen kinds of folders.

**The Asian disc, BCAS20066 (issues 6 and 52).** Its update 1.29 has the same EBOOT, and players ran it with 1.0.3. 1.0.4 turned every disc but the European and USA ones away by its title ID, before looking at its update: wrong. It is a listed version now (`kGameVersions`),
less tested, like the USA one. Its data was never compared with ours, as we have no Asian copy, so its 1.28 data has to be its own (`alike`). A disc that is not listed runs too when its own update holds this EBOOT, with a NOTE; else the status says what it would need.

## What the launcher's window costs (21 December 2026, issues 51 and 53)
`draw` puts four things together: the field (background art, a layer), the ribbons, the chosen button's light, and the page (texts, panels and buttons, a second layer). The page's layer is drawn again when `page_key` differs, and once a second: what the page shows and can change has to be in the key.
The ribbons are a picture of 320x88 made on the processor (0.5 ms) and stretched. `follow` runs every tick, drawn or not. Empty controller sockets are asked every 1.5 s only, as asking is slow. `KZ_LAUNCHER_COST=1` logs the cost of a frame.

## Legibility (21 December 2026, issue 25)
The player's picture showed the ribbons as solid orange over the texts: on that PC the transparency of Direct2D's gradients does nothing (here it works; the cause there is not known). Now: the ribbons' colours are mixed with the dark field beforehand and drawn in
soft layers, so they look nearly the same without transparency (`KZ_LAUNCHER_SOLID=1` draws them that way); texts stand on dark panels as high as they need, with a shadow, larger, bold and brighter; long paths are one line with their middle left out; REQUIRED is shown only while
something is missing; the window takes 72 % of the screen's height (at least 1280x720) and the page grows with it.

## Map packs (DLC), optional (22 December 2026, issue 36)
The launcher looks for `dlc_1_data_ps3.psarc` to `dlc_9` anywhere in the data folder (any USRDIR too, and beside a game chosen with an earlier launcher), and shows a row DLC: the packs, "none (optional)", or why one is not used. Nothing else depends on it.
- **They have to be decrypted** PSARC archives, like the EBOOT; the store's files (`.psarc.edat`, starting with NPD) are encrypted, and K2XPC does not decrypt. `pack_check` (game_build.cpp) reads the archive's whole index: every block has to be inside the file. A decrypted file may still be called .edat.
- **One set for every region**: the store's three files for Europe and the USA are the same, byte for byte. No Asian ones were seen; with BCAS20066 the game looks for the same names.
- **How the game gets them**: `fs_set_dlc` puts them where 1.29 looks, `<update>/USRDIR/dlc_N_data_ps3.psarc` (fs.cpp, `find_packs`); encrypted or damaged ones are hidden from it, also those a player puts into the update's folder. `KZ_DLC_1=file` .. `KZ_DLC_9` without the launcher.
- **The maps**: update 1.29 knows them already (names, loading pictures, trophies). A map is offered when the game can open its `LocalCachePS3/lumps/levels.multi_player.mp_level_09.core` .. `_16` (9E958), and Skirmish's map list then has it.
- **What is in them**: two maps each, three files a map (level, assets, ambient sound). 1: Wasteland Bullet (09), Vekta Cruiser (10). 2: Beach Head (11), Southern Hills (12). 3: Suljeva Cliffside (13), Arctower Landing (14). The user's EU and USA files are the same, byte for byte.
- **Shaders**: the packs hold 194 programs the game does not have (80, 73 and 41). The renderer refuses programs it does not know until they have come back in four frames (the reused-memory fault of 21 December 2026), so 16 to 256 draws were left out in each map's first moments. Now the launcher's shader
  step reads the packs too (`prepare.py --pack N FILE`) and writes beside the program pack what is in it (`game/shaders/packs.txt`, number and size). With a pack that is not in it (added later, or another file) the launcher asks for PREPARE SHADERS; one that cannot be read is marked `!` and not asked for again.
  Started without the launcher (`KZ_DLC_N`) and with packs not in it, the renderer takes unknown programs at once (`programs_incomplete`), with their constants in the buffer.
- **Tested**: all six maps in Skirmish with 12 bots at 60 fps and 720p (RTX 3080), walked through by a script for about three minutes each: loading pictures, names, radar, objectives, bots, shooting, respawning; no draw left out, no unknown program, no fatal error, no gap in the sound; long frames only while loading, as on an original map. Leaving a match and starting another pack map in the same run. The launcher with the real packs: first build, a pack added later, one marked unreadable. **Not tested**: the sound by ear, a match to its end, Warzone, Asian packs, AMD and Intel cards.

## SET UP PS3 CONTROLLER (22 December 2026)
At the top, left of the updates, while a PS3 controller is plugged in that still has Windows' driver for game pads (looked for every two seconds). It says what will happen, then starts `K2XPC.exe --ps3-setup` as administrator and tells how it ended. docs/INPUT.md has the reasons. Test: `KZ_PS3_WAITING=1` shows the button.

## Updating (`updater.cpp`, 21 December 2026)
When the launcher opens it asks GitHub's public API for the project's releases (nothing about the player or the PC is sent; `update_check 0` in k2xpc.cfg turns it off; no answer, no message). The version, from the program's own version details, stands beside the
name. CHECK FOR UPDATES beside the clock asks again (with `update_check 0` too) and says so when GitHub cannot be reached. When a release is newer, the button becomes UPDATE TO <version>, and only pressing that changes anything:
1. The release's `K2XPC-<version>.zip` is downloaded over https, only from the project's own release address, and has to have the size and the SHA-256 GitHub lists. **So a release needs a tag like v1.0.4 and a zip of exactly that name.**
2. It is unpacked into `update.tmp/new`. Entries outside `K2XPC/` or with a path that leaves it stop the update. Files that are the same as the installed ones are left alone. `userdata`, `game`, `k2xpc.cfg` and `UPDATE AND GAME DATA HERE` are never written.
3. The rest is swapped in, K2XPC.exe last; what was there goes to `update.tmp/old`. If a file cannot be replaced, all go back. After a power cut the next start puts back what is missing.
4. `what changed.txt` gets the release notes of every version since the one before, as plain text, and opens; the new K2XPC starts and removes `update.tmp`. If the update changed what the game code is built from, it asks for the build as always.
On Linux the AppImage is the only file to replace: STEAMDECK.md, "Updates". **A release for the Deck needs the file `K2XPC-x86_64.AppImage`, exactly that name.**
The skip-launcher start does not ask GitHub. Tests: `tools/bench/updatetest.sh`; `KZ_UPDATE_AS=1.0.2` (as if it were that version), `KZ_UPDATE_FAIL_AT=N`, `KZ_UPDATE_LIST=https://..`, `KZ_NO_UPDATE=1`.

## Still to do
- Settings in the launcher (resolution, frame rate, input delay; they are in PC SETTINGS in the game).
- PlayStation controllers in the launcher (the game reads them, the launcher only XInput).
- A longer pipeline list: play every level once with a development build and make `pipelines.k2x` again.

## K2XPC Skip Launcher.exe (20 December 2026)

A small program next to K2XPC.exe (`runtime/skip/skip_launcher.cpp`, target `k2xpc_skip`) that starts `K2XPC.exe --play` and waits for it. With
`--play` K2XPC makes the launcher's checks without a window (`launcher_run(true)`); when the copy is ready the game starts at once, otherwise
the launcher opens and shows what is missing or what is still to do (a build, the shaders). For a shortcut on the desktop or in another launcher.
