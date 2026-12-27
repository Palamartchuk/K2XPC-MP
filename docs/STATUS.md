# Status (2026-12-14)

## AppImage 1.1.2, 27 December 2026 (on the user's Deck, NOT released)

- Everything of 26 December's night plus the airlock fix of issue 127; `runtime/res/k2xpc.rc` says 1.1.2 since this build. sha256 e7ac46ae, build/release/1.1.2. The one before: build/snapshots/K2XPC-deck-before-1.1.2.AppImage (83d8a809). Draft of the notes: build/release/notes-1.1.2.md.
- **Tested on the Deck**, a home of its own: mission 1 section 3 and Tharsis Refinery: Central Observatory at the 30 fps limit, 30.0 fps, no error, clean end; packed in a hidden gamescope the same as the one before (30.0 fps once loaded). The airlock itself, the crash fix and the shared buttons were not played there.
- **Windows zip and source zip** made the same day, build/release/1.1.2. The K2XPC.exe installed on the user's PC has the same fixes and still calls itself 1.1.1.

## Issue 127, Tharsis Refinery, the lift button and the airlock, 26 December 2026 (fixed and installed on the PC and the Deck 27 December, NOT released)

- The place is real: mission 6 section 6, S06_Interogation. The player presses E_BUT_S01_LIFTUP upstairs, Natko opens E_S07_Door02, and state 67350 goes on only when Rico, Natko and the player are in trigger T_Airlock at the same moment. No time limit and no rescue in the script.
- Seen in hidden test games (fight steps moved on by script, god mode, button pressed by script): with Helghast left alive Rico stayed below for minutes; he left when they were killed. With all dead he needs 35 to 45 s to come up; 6 of 7 such games went on (60 and 120 fps).
- **One of them got stuck** (120 fps, all enemies dead): Natko stood in area AirlockHold but just outside T_Airlock for about two minutes, until the test ended. There the player had been put into the airlock by script; the five times the player walked in, it went on. Whether a PS3 does this too is not known. Not reproduced: Rico himself stopping there with no enemies left.
- **Fix** (`runtime/src/spawn_guard.cpp`): in states 67350 and 67359, with the player inside, whoever of the two stands in AirlockHold but outside T_Airlock for four seconds gets the script's own kind of order to walk to MM_AIRLOCK (again every six seconds). The game's check is untouched, nothing goes into a save. K2XPC.exe only, no rebuild of the game code. Log line: "script: Natko stands in the doorway of the airlock and is sent inside".
- **Checked** in hidden games: Natko stopped in the doorway by script, without the fix (KZ_NO_AIRLOCK=1, test program only) stuck until the end, with it through after four seconds, and the level went on (outer door open, both moving). Rico's half with the two names swapped. Two runs in which nobody stopped: no order given. Mission 1 section 1 with the test program and the installed one. Suites pad, text, services, spurs, unpack 0 wrong; rsx, ppu not run (nothing of theirs changed).
- It does not fetch a Rico who is still fighting below; that is the script's behaviour.
- Before it: build/snapshots/before-airlock.
- Tools: tools/bench/lift.py, liftwalk.py.

## AppImage of 26 December 2026, night (on the user's Deck, NOT released)

- Has the Tharsis Refinery crash fix, the shared buttons with the new MODERN, and the camera hitch fix. sha256 83d8a809, build/release/latest-unreleased; still calls itself 1.1.1. The one before: build/snapshots/K2XPC-deck-before-26dec-night.AppImage.
- **Tested on the Deck** in a home of its own: first mission, section 3, 30 fps limit, steady turn: 30.0 fps, change from frame to frame 4.4 %, one frame missed at a fixed moment of the level, the same in the old one. The waits there are 19 ms (longest 24.7), under the old limit of 26.7, so the hitch of issue 123 did not show in either. Menu in a hidden gamescope. The crash fix and the shared buttons were not played there.

## Camera hitches at 30 fps, issue 123, 26 December 2026 (installed on the PC and the Deck, NOT released)

- **Cause, ours**: `input_soon` (gcm.cpp, INPUT DELAY REDUCED) waited only if the wait was under 80 % of a frame. At 30 fps on a fast computer the right wait is about 27 ms and the limit was 26.7, so single frames did not wait: they showed the view 27 ms too old, then the next made up for it (20 % of the turn, then 180 %). Frames themselves came evenly, so no frame counter shows it. Not tied to Linux.
- **The reporter's video** (30 fps, measured frame by frame in the browser): 47 pixels a frame, single frames of 9 to 13, about a dozen in 6 s of turning. The same 20 %.
- **Fix**: no limit on the wait. Steady turning, change from frame to frame, before -> after: 30 fps slow 6.1 -> 0.3 %, fast 15.5 -> 3.1 % (what is left is the stick's rise at the start), hitches 10 -> 0; 60 fps slow 1.5 -> 0.9 %; after it 45 fps 1.5 %, 120 fps 3.0 %, 30 fps at 2160p 0.3 %.
- **Not covered**: 30 or 60 on a screen whose refresh they do not divide (160 Hz: 5, 5, 6 refreshes a frame) stays a little uneven unless the screen's refresh is variable; MONITOR or half of it is even. On Linux run on the Deck only (above), where the fault did not show; a real screen and controller not judged by a person.
- Before it: build/snapshots/before-even-wait.

## Buttons with several actions, 26 December 2026 (installed on the PC, NOT released, not on the Deck)

- **Reported by the user**: with USE and CROUCH on one button a press did both; at a mounted gun taking cover got the player off it. Found on the way, also in 1.1.1: MODERN has USE on L1, so gripping a valve with L1 let go of it.
- **Rules** (`runtime/src/pad_share.h`; INPUT.md, CUSTOM CONTROLS): a prompt on the screen makes the press USE and nothing else; at a mounted gun a press ducks or stands up at once, 0.45 s of holding gets off; on valves and charges circle lets go when USE is on a grip. K2XPC.exe only, no new setting. One new hint in 16 languages.
- **Checked in play**, test controller: the valve of mission 1 with USE on L1 and with USE + CROUCH on circle; the machine gun of its overlook at 60 fps (CROUCH: TOGGLE) and 120 (HOLD); crouching with no prompt; the hint in English, German and Italian. The game's own layout with CUSTOM CONTROLS on: about 31000 answers each at the valve and at the gun, 0 different from the engine's.
- Suites: pad (new: `test_share.cpp`, 1.29 million checks) and text, 0 failed. **Not played**: charges, tank, exoskeleton, the anti-air gun (rules tested outside the game only); a real controller.
- Before it: build/snapshots/before-shared-buttons.
- **MODERN, later that evening (user's wish)**: USE from L1 to square, and loading MODERN sets ACTIONS PER BUTTON to SEVERAL. Two faults of the rules came out and were fixed before it was installed: square had to be held to let go of a valve, and letting go after picking a weapon up used what was near as well. Checked in play: valve, machine gun, picking a rifle up beside the gun at 60 and 120 fps. A player who loaded MODERN before keeps the old buttons until LOAD PRESET is pressed again. Before it: build/snapshots/before-modern-square.

## Crash in Tharsis Refinery after the cart ride, 26 December 2026 (installed on the PC, NOT released, not on the Deck)

- **Seen**: "FATAL on thread .. (main): guest write of unmapped address 00000000" on the way from the cart ride to the track room, every time from the user's checkpoint. The line before it: engine assertion "Could not find marker or area named MS_HGH_Stairs_ReSpawn_02". The engine writes to address 0 on purpose there.
- **Cause**: the level's own script. State 76036 (S04_Processing) makes two endless enemy spawners for the stairs; seen on the ride and back past the same place it is entered twice and makes them again. The script knows the newer pair only and switches only that off. The older pair stays on, is saved with the checkpoint, and wants to replace its enemies once the refinery with their markers is unloaded. Not LOD, shadows or frame rate: the same at 60 fps with default settings. Whether a PS3 does it too cannot be tested here; nor was it tested whether the port enters that state twice more often than a PS3.
- **Fix**: `runtime/src/spawn_guard.cpp`. The timer of a spawner whose marker is not loaded says "not yet". No change to script or save, so checkpoints that already hold the older pair work again. K2XPC.exe only, no rebuild of the game code. Log line: "script: a spawner waits, its place .. is not loaded".
- **Checked**: the walk that crashed, at 60 fps with default settings and at 120 fps with LOD 300, shadows 4096, MSAA 4, HDR: no crash; at 60 fps on to Cross-Facility Shipping, where it saves; that new checkpoint loads (it holds the older pair too). Ordinary spawners: five killed at the stairs, five came back. Missions 1 and 5 one section each without a message. Suites pad, text, services, spurs, unpack 0 failed. rsx, ppu not run (nothing of theirs changed).
- Release programs on that new checkpoint: the one before ends with the very line of the report (k2xpc_game.dll+1169905) as it starts, the installed one plays on.
- Not walked: the rest of the level after Cross-Facility Shipping.
- Before it: build/snapshots/before-spawn-guard/K2XPC.exe.

## Skirmish: weapons and badges of the match, 26 December 2026 (released in 1.1.1 the same day)

- GitHub issue 114: turning weapons or badge combinations off did nothing, and badges could not be taken out. Cause and fix in PC_SETTINGS.md (SKIRMISH). K2XPC.exe only, no rebuild of the game code. New texts in 16 languages.
- **Checked in play**, logs and pictures: all weapons off (16 bots and the player with the pistol only), only the shotgun, only the scout (16 of 16 bots), medic and scout, no badge at all, combinations off, a choice the match takes out (page and spawn), nothing changed (as before), bots coming back after dying, mission 1. The page in German, Polish, Russian and Japanese; text suite 230 cases.
- Two matches of three minutes, 16 bots, all weapons off and only the scout: bots coming back after dying (24 and 4 times) still follow the rules, no crash. They hold on the next map too.
- **On the Deck**, the packed AppImage in a hidden gamescope: the BADGES page, a match with only the scout and no weapons (8 of 8 bots, the player with the pistol), mission 1. Suites on the PC: pad, text, services, spurs, unpack, rsx, ppu 0 failed; longjmp fails as before.
- Not done, as the user wished: the two extra requests of that issue (another Helghast model, helmets that stay).
- Before it: build/snapshots/install-before-skirmish-rules, src-before-skirmish-rules.

## Everything of 1.1.1 on the Deck, 26 December 2026 (installed there, NOT released)

- AppImage build/release/1.1.1 (sha256 5d0de879..), the same file as `~/K2XPC` on the user's Deck: HDR, remapping, stick acceleration, shared buttons, the shorter freeze, gyro types. The one before on the Deck: build/snapshots/K2XPC-1.1.1-before-hdr.AppImage.
- **Measured on the LCD Deck**, 1280x800: Overlook asked for by script stops the game for 1,065 ms (2,863 with the old loading), the first load of the level 1,598 ms (3,440); playing 33 to 36 s after the start (40). Speed in mission 1, no limit: 44.9 fps before, 44.5 after (runs differ by 3). Unpacking: 8,192 pieces, 0 wrong.
- Gyro types with a made-up Deck, level and leaning 30 degrees: right in both (`build/linux/gyrotype.py`, `freeze.sh`, `lastlook.sh`).
- **Not checked there**: remapping and shared buttons in play, the gyro in hands, HDR (LCD).

## Gyro type, 26 December 2026 (installed on the user's PC, NOT released)

- GYRO TYPE on CONTROLLER: PLAYER SPACE (as before, the default) and WORLD SPACE, 16 languages: INPUT.md, "Gyro aiming". Runtime only.
- **Checked**: tests/pad with made-up controllers at 35 holds (39,597 checks, 0 failed; world space at most 0.25 degrees off); both types in play with a made-up controller, level and leaning up to 60 degrees; saved and loaded; main menu in all languages, pause menu; text and services suites. Linux builds without errors.
- **Not checked**: a real controller in hands. PC before: build/snapshots/src-before-gyro-type.

## The long freeze at a new part of a level, 26 December 2026 (installed on the user's PC, NOT released)

- Asked for by the user, with a film: 0.73 s of a still picture with LOADING in Corinth River, at the wooden stairs. The PS3 has it too. The main thread waits in 668C30 until the "Asset Streaming Thread" (6682E8) has the next part.
- **What the stop was made of**: 45 ms until that thread looked (it sleeps 60 ms); 130 ms for four frames of a loading screen that draws every 33 ms; about 485 ms unpacking on one SPU task, a piece at a time under a lock (reading: 19 ms); 110 ms setting up; 85 ms until it said that it was done (60 ms again).
- **Changes**, runtime only: the pieces are unpacked by the thread that read them (NATIVE.md, "Unpacking"); the loading thread is woken by the waiting game and else looks every 10 ms, its limit of 500 looks for frames still counts 10 ms looks; the four frames come at up to 120 a second (`game_sleep`, runtime.cpp).
- **Measured**, by script: Overlook then Yard, no head start: 936 and 1,820 ms before, about 460 and 670 after; at 30 fps 1,065 and 1,801 -> 632 and 933. The Yard with 0.9 s of head start: 794 and 813 ms before; after, no pause over 45 ms in two of three runs, 85 ms in one (before the loader looked every 10 ms). With 0.3 s: 326 ms. A very slow disk (`KZ_FS_SLOW=80`): 33.2 and 32.2 s, the disk decides. The frame rate standing still is the same (243 and 245).
- **Checked**: unpacking compared with the console's program in 8 missions, 4,096 to 16,384 pieces each, 0 wrong; tests/unpack (2 seeds, 127,000 checks, damaged data); services 23,061, spurs 15.8 million, rsx, ppu 303,800, pad, text: 0 failed. Eight switches in a row. Linux builds without errors.
- The spurs suite found a fault on the way: the first version did not set the event flag of the last piece. Fixed (`event_flag_set`, spurs_sync.cpp).
- **Not checked**: the place of the film reached by playing; the Deck. PC before: build/snapshots/src-before-freeze.
- Tests: `KZ_LOAD_LOG=1` logs every wait for loading, what part is asked for and pauses over 45 ms. `KZ_LOAD_POLL=5000`: the old waiting.

## Several actions on one button, 26 December 2026 (installed on the user's PC, NOT released)

- ACTIONS PER BUTTON (ONE, SEVERAL) in CUSTOM CONTROLS, 16 languages: INPUT.md, last section. Runtime only.
- **Checked** with a scripted controller: bound in the pause menu and played, five combinations by picture; pad suite 126,177 checks, text suite, 0 wrong; Linux builds without errors. Frame rate before 155.0, after 157.1, shared 158.6.
- **Not checked**: a real controller; shared buttons in vehicles in play (unit tests only); the Deck. PC before: build/snapshots/src-before-share.

## Stick acceleration types, 26 December 2026 (installed on the user's PC, NOT released)

- STICK ACCELERATION in CUSTOM CONTROLS: ORIGINAL, LINEAR, DYNAMIC, 16 languages, saved in presets: INPUT.md, last section. Runtime only.
- **Checked** with a scripted controller: 60 of 60 places on the formula on foot, aiming, sliders, inverted and swapped sticks, dead zones 10 % and default, exo, anti-air gun, tank, gyro, mouse, switching from the pause menu; ORIGINAL and OFF turn as before. Suites: pad (125,856 checks), text, services, spurs, rsx, ppu 0 failed. Linux builds without errors.
- Frame rate at the user's settings: before 156.8, after 156.8, DYNAMIC 158.3 fps.
- **Confirmed by the user** on their PC, 26 December 2026: "Feels right" (asked about DYNAMIC).
- **Not checked**: the Deck. PC before: build/snapshots/src-before-accel.

## Controller remapping, 26 December 2026 (installed on the user's PC, NOT released)

- CUSTOM CONTROLS on the page CONTROLLER, OFF at first, 16 languages: INPUT.md, last section. Runtime only; nobody builds the game code again.
- **Checked** with a scripted controller: copied layout against the engine in play, some 23,900 answers in one run, none different; every button of a modern layout on foot, turret, tank, anti-air gun and exo; hold and toggle; turning speed (OFF 260.0, ON after the copy 259.8 degrees a second); inversion, swapped sticks, dead zones, gyro; keyboard and mouse beside it; the page in main menu, mission and match, all languages by picture; presets; missions 0, 2, 4, 6, 7, 8. The save's PROFILE.DAT stays the same to the byte.
- Frame rate at the user's settings, one at a time: before 157.3 and 158.0, after 157.2, ON 157.7 and 157.2 fps. Suites: pad, text, services, spurs, rsx, ppu 0 failed; longjmp fails as before. The Linux build has no errors.
- **Confirmed by the user** on their PC, 26 December 2026: "works good".
- **Not checked**: a valve or a charge with CUSTOM CONTROLS on (L1 and R1 are fixed there, only tested outside the game); Linux and the Deck in play.
- PC before: build/snapshots/src-before-remap (sources and K2XPC.exe). No AppImage with it yet.

## HDR, 25 December 2026 (installed on the user's PC, NOT released)

- DISPLAY has HDR, HDR BRIGHTNESS and HDR HIGHLIGHTS, 16 languages, OFF at first: HDR.md has what it does, how, and what was measured. Runtime only; nobody builds the game code again.
- **What it is**: the game has no light above white anywhere. Middle and dark tones stay, highlights of the scene go up to the screen's peak, HUD, menus and films stay at normal white.
- **Checked** on the user's HDR monitor: film, paused film, main menu, loading screen, play, subtitles, pause menu, dialogs, the DISPLAY page, FPS counter, SATURATION 0 and 140, window, borderless, fullscreen, the second screen without HDR. Suites: rsx 535, post 10 captures, spurs, services, text 230: no failure.
- The list of DISPLAY is longer than its panel now and scrolls (13 rows fit; port_menu.cpp).
- One Deck run showed 45 ms a frame for some seconds; three repeats of it held 60, with HDR and without. That run had the steady graphics clock off, as all test runs there.
- **Confirmed by the user** on their HDR monitor, 26 December 2026: "looks right".
- **Lower load on the graphics card, asked by the user**: no regression. Copy of their save, their settings (1440p, LEVEL OF DETAIL 300, FOV 110, no limit, about 2,900 draws), one version at a time (tools/bench/exes.py): 1.1.0 142.0 and 145.2 fps at 75 and 65 % load, before the processor work 142.5 at 66 %, before HDR 140.5 at 63 %, now 141.7 at 61 %; processor time a frame 60 -> 56 ms. The processor is the limit there.
- **Not checked**: a real HDR screen on Linux, AMD and Intel.
- AppImage with it: build/release/1.1.1, not installed on the Deck. The one before (it is on the Deck): build/snapshots/K2XPC-1.1.1-before-hdr.AppImage. PC before: build/snapshots/install-before-hdr.

## Uneven camera at 60 and 30 fps on Linux, issue 83, 25 December 2026 (installed on the user's Deck, NOT released)

- **Cause**: on Linux the frame limit never followed the screen: a 59.94 Hz timer beside a 60 Hz screen, so frames were shown twice or not at all. Windows follows a fixed refresh since December 15.
- **Fix**: PC_SETTINGS.md, "The frame rate", Linux. Runtime only; Windows does as before.
- **Measured on the LCD Deck** (59.997 Hz; 22 s each, without a window: when frames were finished against the screen's own refreshes, for a compositor that takes them 1, 2.5, 4 or 5.5 ms before): mission 8 at 60: 1.7 to 2.8 uneven frames a second -> 0 (0.4 at 5.5 ms);
  at 30: 2.2 to 3.6 -> 0. Bridge fight at 30: 1.8 to 2.7 -> 0.9 to 1.9; there the frames themselves take 5 to 13 ms more or less.
- New AppImage: build/release/1.1.1 (sha256 e0e888d0), the one before: build/snapshots/K2XPC-1.1.1-before-linux-sync.AppImage. The packed file at 60: 1 of 1,321 frames uneven.
- Checked: hidden gamescope with a window, pretended 90, 160 and variable screens, rsx 535, Windows build. **Not checked**: seen on a real screen by a person, KDE or GNOME desktops, NVIDIA and Intel, two screens, Proton (it has no such call there, it stays on the timer).
- Seen, not from this: at a limit of 120 or 160 the start-up screens run some 10 to 25 % over the limit, with the old timer too.

## Processor cost in big fights, Steam Deck and Windows, 25 December 2026 (installed on the user's Deck and PC, NOT released)

- Asked for by the user: "Bridge East" fell to 17 fps on the Deck. Found again in a hidden run of the same place with the user's settings: 1.1.1 at the 30 fps limit falls to 18.0 fps in its worst quarter of a second.
- **What it was**: the processor, not the graphics chip. The game's own SPU programs, copies for the job manager, waking every job thread for every job, thousands of tiny sleeps and driver questions.
- **What changed** and how each part is switched off, checked and measured: NATIVE.md. Only the runtime; nobody builds the game code again.
- **Steam Deck, same fight, 1280x800, old and new in turn**: no limit 33.8 -> 46.4 fps on average, 1 % slowest frames 57 -> 40 ms; 30 fps limit 28.6 -> 29.9 fps, worst quarter of a second 18.0 -> 26.2 fps, 10.3 -> 8.3 W. Blood Meridian, first section, 60 fps limit: 37.1 -> 46.5 fps. Same place and same fight in both, seen in pictures.
- **Confirmed by the user on their Deck**, 25 December 2026: "runs way alot better". Their logs, second section played, 30 fps limit, 1.1.1 against this build (their own play, not the same moves): 28.9 -> 29.8 fps on average,
  slowest 300 frames 25.2 -> 28.9 fps, 300-frame blocks whose 1 % slowest took over 50 ms 13 of 19 -> 2 of 15. First section with the limit at 45: 41.5 to 43.7 fps. No error, no audio underrun (2 at a time in 8 lines before).
- **Installed on the PC** at the user's word: K2XPC.exe only (build/pkg), no new build of the game code. The same file with the installed game module and a copy of the installed shader cache, same fight, 60 fps limit: 44.0 -> 40.1 ms of processor time a frame. Before: build/snapshots/install-before-cpu-work.
- **60 fps in that fight is not reached.** Processor and graphics chip share 15 W, and both are near their end there.
- **Windows** (16 logical processors): 3 to 10 % less processor time a frame; the frame rate was at its cap before and after.
- **Checked**: 116 pictures each at 800 with MSAA ORIGINAL, OFF, 4X and 8X and at 1440: none differs from before. 229,376 jobs run twice in missions 4, 5 and 7: none differs. Missions 0 to 8 start, play and end on Windows, 1 and 4 on the Deck. Suites on the PC: rsx, services, spurs, pad, text, ppu 0 failed; longjmp fails as before. On the Deck: spurs three times, 0 failed. New AppImage: build/release/1.1.1 (sha256 1a97cda7), the one before: build/snapshots/K2XPC-1.1.1-before-cpu-work.AppImage.
- **Not checked**: by ear; the services suite on the Deck (it wants the European disc); hours of play; an Intel or desktop AMD card.
- An F9 recording made with the new build plays back without a validation error, to the pixel the same in the old and the new replay.
- The list of pipelines keeps the form older versions know (`plain` in pipeline.cpp): with the first builds of this work, going back to 1.1.1 crashed at the start.

## Processor use, issue 113 (25 December 2026, looked at, nothing changed)

- User's own game on the 13700KF, Windows, 120 fps held: 4.2 to 6.1 of 16 logical processors. SPURS workers 3.0 to 3.75, main 0.9, gpu queue 1.0 (awake on purpose, `queue_pause`: a whole core that does nothing but wait; Linux sleeps there instead).
- Steam Deck, first mission's checkpoint, 1280x800, 30 fps: 5.45 of 8, 185 ms of processor time a frame. Samples: the game's SPU programs 72 %, its main program 7 %, our layers 13 %, waiting 3.4 % (nearly all `report_wait`). LOD 300 with shadows 4096: 205 ms, 27.5 fps. Clock 2970 MHz.
- Laptop in issue 113 (i5-1135G7, Linux Mint): MangoHud shows all cores at 1900 to 2000 MHz and the GPU at 950 to 1000. Held back by a power or heat limit. 9800X3D log: held at its limit of 120 and 90 fps; "maxed out" not confirmed.
- Tools: `build/linux/deckcpu.py`, `cpucat.py`. Possible: let the gpu queue sleep on Windows without losing frame time.

## GPU load twice as high in cover (GitHub issue 110), 25 December 2026 (installed, NOT released)

- **Cause**: in cover, facing it, the engine draws a second out-of-focus picture for the raised weapon (640x360 times the scale, normally cleared to black) and adds the blur amount of the distance to it. `hd_read` only knew the black one, refused the graph ("not on images: step 5 (enlarge)") and every such frame went through post.cpp: 46 steps and four copies of whole pictures. Only with POST EFFECTS RESOLUTION above ORIGINAL; shadows and LOD only add to the load.
- **Fix**: that picture is `HdPlan::close`; one more small step (`ADD`) puts the two together, then everything runs as usual.
- **Measured** (RTX 3080, 4K, LOD 300, back to back, same route): effects at 2160 GPU 10.4 -> 5.4 to 5.8 ms a frame in cover (looking away 5.3), 83 -> 135 fps. Effects at 1440, shadows 4096, field of view 110 (another run, card at a lower clock): 14.2 to 14.7 -> 10.8 to 12.1 ms (looking away 9.1 to 10.8).
- **Picture**: compared with the way above in cover at 1080p, 1440p and 2160p in the running game: at most 0.3 of 255 apart on average, as out of cover. `post_tests --hd` on nine new recordings, three of them in cover, 16:9 and 32:9: none refused.
- **What is left**: a wall that is slightly out of focus costs what blur costs (`FINAL`, up to 2.2 ms at 2160 if the whole picture is), in cover as anywhere else.
- **Steam Deck** (hidden run, effects at 720, not limited): effects in cover 5.1 and 5.5 -> 2.9 and 3.0 ms a frame. The Deck's default ORIGINAL never had the fault. AppImage packed (sha256 2a43fa96) and put on the user's Deck on 25 December 2026. Not tested on a desktop AMD or an Intel card.
- Tests: `KZ_POST_HD=nocover` is the behaviour up to 1.1.0. Cover locks only at places the level has for it (LeanAndPeekArea): `tools/bench/spots.sh NAME MISSION SECTION` lists them, `covercont.sh` or `secrun.sh` starts, `coverat.py NAME X/Y/FACING ..` goes there and measures. `KZ_GPU_PASSES` now writes a file for every period (FILE, FILE.1, ..).

## K2XPC 1.1.1: starts on older Linux systems, 25 December 2026 (built, NOT released)

- **Cause**: the AppImage carried the SDL 3 of Valve's sysroot, which is linked to 17 desktop libraries and needs libdecor 0.2. On Ubuntu 22.04 (libdecor 0.1) 1.1.0 ended at once with `undefined symbol: libdecor_frame_get_min_content_size`; with one of the libraries missing it did not start either. Found by the AppImage catalog's automatic test (AppImage/appimage.github.io pull request 14369).
- **Fix**: `linux/sdl.sh` builds the same SDL 3.4.22 from its source so that it looks for each library while it runs and does without. The library now needs only glibc (2.30). `linux/tree.sh` takes it from `build/linux/sdl3/out`.
- The setup page no longer goes through OpenGL on X11 (`Ui::show`): SDL ended the program where OpenGL did not work. Wayland keeps it, SDL has no other way there.
- **Tested on the Deck**: with a stand-in for the old libdecor and with a broken one 1.1.0 fails and 1.1.1 opens; with nine libraries broken at once, on Debian 11's own glibc and libraries (sniper's), and on Wayland 1.1.1 opens. Corinth River in a hidden gamescope: 53 s of play, median 33.3 ms (30 fps limit), controller and PipeWire found, no crash; the frame times up to the mission are those of 1.1.0. The sound was muted, nobody has listened to it.
- **A crash seen with a test command only**: `gModule:LoadSection("Section_02_Facility")` over KZ_LUA_LIVE a few seconds after the start of that same mission ends the game in 1.1.0 (guest 00066060) and in 1.1.1 (guest 002D4F0C, a script gets no object from the engine and the game does not check). Players have no such command; started normally the mission runs. Not looked into further.
- **Not tested**: a real Ubuntu 22.04 or Mint; a player's own report.
- **Test scripts**: never take GAMESCOPE_WAYLAND_DISPLAY away inside a hidden gamescope. Its Vulkan layer then talks to `wayland-0`, the user's desktop: the test's windows and an error box ("Hooking has failed somewhere!") appeared on the user's Deck, and the game waited 48 s for the click. Use a runtime folder of the test's own (`XDG_RUNTIME_DIR=/dev/shm/k2dev/xdg`).

## Updates on Linux and the Steam Deck, 24 December 2026 (1.1.0)

- Asked for by the user. The setup screen has CHECK FOR UPDATES, UPDATE TO <version> and WHAT CHANGED; what it does: STEAMDECK.md. The list, version and notes code is the Windows one (`updater.cpp`); the download and the replacing are in `linux/include/updater.inc`.
- **Tested on the Deck** (gamescope, AppImages of the test's own): GitHub's real list; a whole update to a stand-in 1.1.0 with restart and notes; a real download from GitHub that is no AppImage; a wrong checksum; cancelled; a folder that cannot be written; no connection; no curl; a file from another address; a release without an AppImage; `update_check 0`. Whenever it does not succeed the old AppImage is untouched.
- **Not tested**: a full drive, a slow connection that breaks off, starting the update from Steam's Game Mode itself.

## Stutter when a new part of a level is due, 24 December 2026 (1.1.0)

- Players told of stutter "around saves" and when a level goes on (issue 16). **Saving is not the cause**: six checkpoints made by script at 60 fps, no frame over 23 ms; the save has a thread of its own.
- **The cause is the engine's own**: three functions (667E38, 667EC8, 668C30) wait for loading with "not there yet, sleep 100 ms" on the main thread. `gModule:LoadSection` gave four or five frames of exactly 100 ms. Seen in a real session on a Steam Deck too (99 % of 100.09 and 100.10 ms in two stretches).
- **Fix**: `game_sleep` (runtime.cpp) sleeps 1 ms when 100 ms are asked for; those loops look at their flag again themselves, so only the waiting ends sooner. `KZ_LOAD_POLL=100000` is the old way. Only the runtime changed, nobody builds the game code again.
- **Measured** (60 fps, mission 1, section entered by script): Facility 1.50 to 1.20 s until play goes on, Yard 2.89 to 2.45 s, Dam 2.31 to 1.91 s; frames over 45 ms there: 4 to 15 before, none after. LCD Deck, 1280x800: 18 before, 2 after (about 70 and 200 ms), twice.
- What is left of the pause is the game's own (picture at 30 fps while the scene is set up).
- **Checked**: nine other missions load, play and save; services 23,061, spurs, rsx 535, ppu 303,800 checks, pad, text: 0 failed. longjmp fails as before this change. **Not checked**: these places reached by playing.
- Tools: `tools/bench/savehitch.py`; `KZ_MAIN_STACKS` showed the waiting function.

## Setup screen for mouse and keyboard, 24 December 2026, installed on the Deck and on the PC, released in 1.1.0

- Asked for by the user while setting up from scratch: a way back out of CHOOSE FOLDER, and no controller buttons on the page while mouse and keyboard are used. What it does: STEAMDECK.md. Files: `linux/src/ui.cpp`, `launcher.cpp`, `dialogs.cpp`, `linux/include/ui.h`.
- Windows: the launcher's bottom line names the keys or the controller's buttons, whichever was used last, no longer both. Its CHOOSE FOLDER is Windows' own window.
- Tested on the Deck without touching the user's setup: 15 cases on the page and 9 in the two dialogs with scripted events in gamescope, a real pointer and real keys through xdotool, a double click, a 640x400 window, the full screen button under KDE. **Not tested:** a finger on the touch screen, a real wheel (xdotool's does not get through gamescope), the Windows line after a real controller press.
- `linux/pack.sh` packs in `/dev/shm/k2pack` on the Deck, no longer in the user's `~/K2XPC`.

## SATURATION, every extra off at first, map packs with 16 bots (24 December 2026, installed on the Deck and on the PC, released in 1.1.0)

Asked for by the user: every bonus feature off until chosen (trophies and the graphics settings stay as they are), a slider for stronger colours that tells which value is the original, no loss of speed, the map packs with 16 bots.

- **First start checked** on both machines without a settings file, page by page: gyro aiming OFF (it was WHILE AIMING on a Steam Deck), cheats OFF, dead zones, LEVEL OF DETAIL and SATURATION at ORIGINAL, aim assist with the mouse OFF, Skirmish as on the game's own page with 1 bot (it was 16). What differs from the console by default: FRAME RATE (the monitor's), CUTSCENE FRAME RATE UNLOCKED, resolution, post effects at 1080 lines, INPUT DELAY REDUCED, trophies, on the Deck STEADY GRAPHICS CLOCK. Who has settings already keeps them.
- **SATURATION** on DISPLAY, 0 to 200 %, 100 % (ORIGINAL): PC_SETTINGS.md. Measured in a real window against the formula: colours x 0.50 at 50 %, 1.24 at 125 %, 1.50 at 150 %, 1.99 at 200 %, brightness and place unchanged; menus, loading screen, play, film, paused film, 21:9; keys and mouse; saved; all 16 languages; on the Deck with pictures from gamescope. The Vulkan checker is silent.
- **Fixed on the way**: the pass that draws the FPS counter and the trophies on the screen had other dependencies than its pipelines were made for (the checker's vkCmdDraw-renderPass-02684); harmless on the cards here. `tests/rsx`, `tests/services` and `tests/spurs` went on with the old program when the build had failed; now they stop and say so.
- **Map packs**: all six maps with 16 bots, about a minute of each match: everyone in, spawning, capturing, killing; nothing left out, no error.
- **Speed against 1.0.9 and the version before, release builds in turn.** Corinth Sands 720p: 1.0.9 240.2, before 242.8, new 243.4 fps; 4K: 189.8, 191.4, 190.3. Deck 1280x800, six pairs: before 42.9, new 43.1 (single runs 38.7 to 46.2). Skirmish with 15 bots at 1440p at the same spot (9.9 104.1 on Pyrrhus Rise): 1.0.9 212 fps with 1,447 draws, new 199 to 208 with 1,405 to 1,553. The slider in use: nothing measurable on the PC; Deck 42.8 against 43.6 over four pairs, within the scatter.
- **Skirmish is only comparable at one spot**: where one spawns decides the frame rate (199 to 328 fps on that map). `build/linux/spots.py` sorts runs by place, `spot.py` walks there. And `KZ_SHOT` without a frame limit writes over 100 MB a second: the disk then stands still for up to 40 s, and the game with it, which looks like a freeze.
- **Suites**: Windows services 23,061, spurs, rsx 535, pad 39,269, text 230 (178 texts); Deck services 23,061, spurs 80,371, rsx 535: 0 failed; same_names.py 0; diagonal.py run in both delay modes. Backups: build/snapshots/install-before-saturation, before-saturation (sources).

## Skirmish options and 16 bots, weapon wheel on Q, dead zones, gyro in vehicles; trackpad aiming taken out (24 December 2026, installed on the Deck and on the PC, released in 1.1.0)

All asked for by the user. Details: PC_SETTINGS.md (SKIRMISH), INPUT.md.

- **Gyro in vehicles** seen turning the anti-air gun of The Cruiser, the exoskeleton and the tank, both ways and up; the stick works beside it.
- **Found while testing: a damaged `driver_cache.bin` kept the game from starting** (vkCreatePipelineCache -13, a FATAL at every start). Test games running side by side had damaged it; a power cut could do the same. Now it is dropped with a line in the log and built anew (pipeline.cpp), tried with the damaged file; and a second running game no longer writes the same temporary file (Windows).
- **Suites**: Windows services 23,061, spurs, rsx, pad 39,269, text 230 cases; Deck services 23,061, spurs 68,748, rsx 535: 0 failed (services_tests needs a new user folder each time: a used one gives 2 failures). same_names.py 0. diagonal.py as before in both delay modes. Corinth Sands 230.2 fps on the PC; on the Deck 41.6 against 40.4 of the version before, one after the other.
- Only K2XPC.exe changed: players would not rebuild the game code. Backups: build/snapshots/install-before-deadzone, src-with-trackpad, before-skirmish.
- Not checked: a real controller or a real hand turning the Deck in a vehicle; the buggy; map packs with 16 bots; translations by native speakers.

## Trackpad aiming, the Steam Controller of 2026, ADD TO STEAM with the real Steam (24 December 2026, installed on the Deck and on the PC, released in 1.1.0)

Asked for by the user: "like the gyro, not a right stick emulation", and of use to the new Steam Controller too. INPUT.md has the details.

- **TRACKPAD AIMING** (OFF, ON, TRACKBALL) and **TRACKPAD SENSITIVITY** (25 to 400 %) on PC SETTINGS > CONTROLLER. On a Steam Deck TRACKBALL until the player chooses, everywhere else OFF. On foot and in vehicles.
- **Checked** with made-up reports (`build/linux/track.py`, 18 cases): 18 of 18 on Windows with the Deck's report and with report 47 of the Steam Controller, 18 of 18 on the Deck. Half the pad's width gives 29.94 of 30 degrees, through the rifle's sights 11.98 of 12. Report 42 only in the unit checks and before the clock fix below, 45 only in the unit checks. Exoskeleton (mission 8, section 2): the finger turns as far as a mouse asking for the same.
- Started by the real Steam: the real Deck's reports are read beside Steam, and the view stands still without a finger.
- **ADD TO STEAM with the real Steam** (the user agreed): 53 entries became 54, "Killzone 2 (K2XPC)" with its picture; no other name changed, and the row is gone afterwards.
- **Not checked**: a finger on the real trackpad, and any real Steam Controller (none here). On Windows it is only known from others that Steam leaves the device open to programs beside it; if it cannot be opened the log says so and all stays as Steam passes it on. Tank and mounted guns: same path as the exoskeleton, not tried.
- A mistake found on the way: on Windows the reader stamped the finger with QueryPerformanceCounter and the view asked with GetTickCount64, which differ; a finger then counted as absent. Both use GetTickCount64 now.
- **Suites**: Windows services 23,061, spurs, rsx, pad 25,974, text 230; Deck services 23,061, spurs 69,620, rsx 535: 0 failed; same_names.py 0. The stick turns as before (diagonal.py). Corinth Sands 224.9 fps in one run (227.6 and 230.2 before). Backups: build/snapshots/install-before-trackpad, src-before-trackpad.

## Steam Deck: gyro aiming, the Deck's own buttons, ADD TO STEAM (24 December 2026, installed on the Deck and on the PC, released in 1.1.0)

Asked for by the user; the ideas are FafnirTheGreedy's (issue 103: credit them at a release), the code is our own. INPUT.md has gyro and prompts in detail, STEAMDECK.md the button.

- **Gyro aiming**: PC SETTINGS > CONTROLLER, GYRO AIMING (OFF, WHILE AIMING, ALWAYS) and GYRO SENSITIVITY (25 to 600 %, 200 at first). On a Steam Deck WHILE AIMING until the player chooses, everywhere else OFF. Also for PS4 and PS5 controllers on Windows (only their number crunching is tested, not a controller in the hand).
- **Prompts**: with the Deck's own controls L1/R1/L2/R2/L3/R3, grey A B X Y, and the pictures on its View and Menu buttons.
- **ADD TO STEAM** on the setup screen, only while this AppImage is not in Steam's list.
- **Checked on the Deck**: with made-up sensor data in Corinth Sands every turn gave the expected view (30 degrees at 200 %: 60.08 from the hip, 24.03 through the rifle's sights, which are 0.4), nothing when off, paused or from the hip with WHILE AIMING. Started by the real Steam: the Deck's pad (28DE:1205) is recognised, its buttons are shown, the real sensors are found and woken. The real sensors at rest: 0.02 degrees in 20 s. The new texts seen in EN, ES, PL, ZH, RU, all 16 in the table.
- **Not checked**: whether the real sensors' directions feel right in the hands (they follow SDL's and the kernel's published axes), (the real Steam's answer to ADD TO STEAM was checked later, see above). OLED Decks.
- This Deck's accelerometer says 1.58 g at rest instead of 1. It does no harm: only gravity's direction is used, and an error of up to 45 degrees in it changes nothing about the speed sideways.
- **Suites**: Windows services 23,061, spurs, pad 25,944, text 230, rsx 535; Deck services 23,061, spurs, rsx 535: 0 failed. The stick turns as before with gyro off, on, and INPUT DELAY ORIGINAL (diagonal.py). Corinth Sands 228 to 230 fps. Backups: build/snapshots/install-before-gyro, src-before-gyro.

## Steam Deck: the random crash and the drops below 30 (24 December 2026, installed on the Deck and on the PC, released in 1.1.0)

**The crash** (`realloc(): invalid pointer`, three times within 100 s on the user's Deck). Two source files each had a `struct Job` of their own, of different sizes (`trophy.cpp`, `linux/src/window_thread.cpp`). That breaks C++'s one-definition rule: the linker kept one copy
of `std::deque<Job>`'s code for both, so the window thread's to-do list got nodes of the wrong size (408 bytes for entries of 40), never came to their end, and wrote on over other memory, one entry a second (`display_sync.cpp` asks for the mode of the display). Steam's overlay then failed on what was overwritten.
- Fixed: the types have names of their own now; so has `Port` in `audio.cpp` and `spurs.h`, a second such pair that did no harm that was seen. `python linux/tools/same_names.py` (from port/) finds such pairs in all sources: 0 now. Run it after adding types.
- Shown under gdb with Steam's overlay: after 14 s the old build's list had run 600 bytes on in a node of 408; the new one is where it should be, in nodes of 480. The finished AppImage, started by Steam, ran 4 minutes in the same battle without a crash.
- Windows has no `window_thread.cpp`; nothing that was released is affected.

**The drops** (the bridge battle, CONTINUE from a copy of the user's save, FRAME RATE 30, MSAA 2x, on the Deck's screen):

| graphics clock | fps | frames over 40 ms |
|---|---|---|
| left to the system (about 460 to 500 of 1600 MHz) | 28.6 | 23 % |
| held at 1000 MHz | **30.0** | 1 % |
| held at 800 / 1200 / 1500 MHz | 28.7 / 29.0 / 28.8 | 9 / 1 / 7 % |

- The graphics chip was given so low a clock that it only just kept up (busy 87 to 93 % of the time); now and then a frame came too late. New: **STEADY GRAPHICS CLOCK** (`linux/src/deck_clock.cpp`, on; a line on the setup screen), the idea of FafnirTheGreedy (issue 103). STEAMDECK.md has the rules. Power is the same (14.8 and 15.1 W).
- Without a limit it makes no certain difference on average (bridge -1.6 +- 1.5 ms); on the beach at 900 and 1100 MHz it cost 1.1 +- 0.5 and 0.5 +- 0.4 ms of 21.6.
- **Tried, no gain**: the whole game code built with counts (PGO): about 1 % fewer cycles in the jobs, and every player would have built again.
- **Not improved**: the processor's work. The bridge runs at 36 to 40 fps without a limit, so FRAME RATE 60 cannot be held there, and a still heavier fight can go below 30. Loading screens run at 22 fps, as before.
- **Suites**: Windows services 23,061, spurs, pad 25,928, text 230, rsx: 0 failed; Corinth Sands 215.7 fps. Deck services 23,061, spurs: 0 failed; rsx not run again there (the renderer is unchanged). Not checked: OLED Decks, a dock, sleep and waking up in the middle of a mission.

## Steam Deck: faster in battles (24 December 2026, installed on the Deck and on the PC, released in 1.1.0)

Asked for by the user: closer to 60 fps at default settings and 1280x800, second part of the first mission (Corinth Sands). Picture unchanged.

| Corinth Sands, 1280x800, no limit, each started four times in turn | ms a frame | fps |
|---|---|---|
| version of 23 December | 23.31 +- 0.25 | 42.9 |
| now | 21.98 +- 0.16 | **45.5** |
| now, LEVEL OF DETAIL 50 % and MSAA OFF | 20.36 +- 0.28 | 49.1 |
| now, 960x600 | 21.53 +- 0.21 | 46.4 |

- **60 is not reached there, and a lower resolution does not help**: the processor's work (about 390 million cycles a frame on 4 cores) sets the pace, and it takes the power (15 W for the whole chip) from the graphics chip, which is left with about 550 of 1600 MHz.
- What was changed: the shaders read the samples of a 32-bit depth directly on Mesa (RENDERER.md; graphics work -10 %, a frame -1.0 ms +- 0.2); the graphics thread sleeps 20 us at a time instead of waiting awake, and textures up to 1 KB are compared instead of write-protected (together -1.3 ms +- 0.5);
  the runtime is built with link-time optimisation and counts of its own (BUILD.md; graphics thread 39.4 to 35.1 million cycles a frame). The gains overlap: together 1.3 ms.
- Only the small textures concern Windows too. There Corinth Sands runs as before (218.6 / 216.6 against 219.1 / 215.2 fps).
- **Tried, no gain, taken out**: job code whose helpers keep the vector registers (`preserve_all`: a tenth fewer cycles, the same frame time, and every player would have built the game code again); the game's code on 2 MB pages; tuning for Zen 2 (1 %); job threads with lower priority (nice 5, 10);
  handing the tone mapped picture's image on instead of converting it back. The driver's `gewave32` saves 3 % of the graphics work, but is an experimental switch of Mesa's and stays off.
- **Pictures**: 116 of the recordings, 1280x800, new ways against old, with 24-bit and with 32-bit depth: 0 differ. On the Deck ten frames of this battle: 0 differ.
- **Suites**: Windows rsx, pad, services, spurs, text: 0 failed. Deck: services 23,061, spurs, rsx 535 checks: 0 failed; beside a running game three checks of speed fail there (time per call, film decoding, sleep).
- **The AppImage**: with a copy of the user's game code and shader cache it plays at once at 60 fps, on the desktop and in a nested gamescope; the build tools inside are the same byte for byte, so nobody builds again. Real Game Mode with this version: not checked.
- Every bench run on the Deck before 23 December, night, was in fact 1280x720 (`section.py` set only the height), the numbers in the section below as well.
- New tools: `linux/tools/{abn,launches,gpucost}.py` (settings in turn in one running game; in fresh starts; graphics work of a recording in clock cycles, good to 1 %), `tools/bench/samepics.sh`.

## Steam Deck: a native Linux build as an AppImage (23 December 2026, released in 1.1.0)

Asked for by the user. The same runtime sources, built for Linux; how, and what differs: STEAMDECK.md. Everything below was run on the user's LCD Deck (SteamOS 3.9.3, Mesa 26.2 RADV).

- **From nothing to playing with the AppImage alone**: the setup screen finds the copy, BUILD GAME CODE takes 6.5 to 7 minutes, PLAY starts the game. Also inside a nested gamescope (Game Mode's compositor): 59.9 fps, 99 % of frames within 17.1 ms.
- **Speed**, 1280x800, no limit, default settings, walking about: mission 2: 80 fps, 3: 91, 4: 85, 5 (a large battle, the heaviest seen): 50, 7: 73. In mission 5 the package is at its 15 W limit and the graphics chip gets 600 to 750 of its 1600 MHz: what the processor saves, the graphics gain. LEVEL OF DETAIL 50 %: 61 fps instead of 53, with MSAA OFF too 65.
- Tried in one running game (`linux/tools/ab.py`): fewer processor threads (4 cores without SMT: 42 fps, 6 threads: 47, all 8: 53), so all stay in use. The main thread sleeps where it waited awake: +1 to 2 %. A copy routine of our own instead of glibc's: no gain, taken out. Depth surfaces in the optimal layout instead of GENERAL: no difference.
- **Found on the way**: the Deck's own speaker chip can crash after sleep (kernel log: cs35l41), then SteamOS plays to the empty headphone jack until a restart. Not ours.
- **Suites on the Deck** (final sources): services 23,061 checks, spurs all 9 tests, rsx scenes 532 checks: 0 failed. services_tests needs a fresh user folder each time. rsx was run without the validation layer there.
- **Five minutes in mission 7** at 60 fps on the Deck's own screen: 59.9 fps, 99 % within 22.6 ms, longest frame 29.9 ms, 0 sound underruns. Before that, while loading, one frame took 5.6 s; the disk was stalled at about that time and the test was still writing pictures. Probably the same as a 9.8 s freeze seen once in an earlier test, not proven.
- **The final AppImage** (95.8 MB, `build/release/K2XPC-x86_64.AppImage`, on the Deck in `~/K2XPC`): starts the game at 60 fps on the desktop and in a nested gamescope. Searched for game files, generated code and private data: none.
- **Confirmed by the user** (23 December 2026, LCD Deck): works in real Game Mode, with sound. The log of that session: gamescope, 1280x800, 59.4 fps after loading, no errors. There Steam hands the game a virtual controller **without motion sensors** (28DE:1205, no "with motion sensors" in the log); on the desktop the sensors are there.
- **Setup screen** (same day, asked for by the user): a window on the desktop, full screen in Game Mode, X, F11 or a click switches. Checked on the Deck: each way there and back, PLAY from both, in a nested gamescope full screen without the switch.
- **Not checked**: rumble and tilt by hand, an OLED Deck, other Linux systems, map packs, whole missions.
- Windows was built again from the changed sources: services, spurs, text, pad and rsx suites pass, a mission plays. `tests/longjmp` fails, and did before this work: its test program returns values in registers that the recompiler no longer keeps for a caller (suspected, not looked into; the game's own setjmp works).
- New for all: 16:10 has 960x600 and 1152x720.

## CHEATS page (23 December 2026, installed, released in 1.1.0)

Asked for by the user. PC SETTINGS > CHEATS, and CHEATS in the pause menu of a mission and a match (there without the two unlocks). K2XPC.exe only (`cheats.cpp`): no rebuild of the game code. All off by default. What each row does: PC_SETTINGS.md; the second save folder: SERVICES.md.

- **INFINITE AMMO** (WITH RELOADING / NO RELOADING): rifle, revolver, sniper, M80, grenade launcher, shotgun, StA3 LMG, flamethrower and lightning gun fired in both modes, the reserve never changed; off again, the gun counts down as before.
- **INFINITE GRENADES**: the count stays with it on and drops with it off.
- **GOD MODE**: hit by soldiers and by an own grenade at no distance on Elite: blood on the screen, health stays 100; exoskeleton 500 to 352 without, 500 all along with it. A fall of more than 40 m and 3 s still kills, so nobody falls for ever.
- **CROSSHAIR ON ELITE**: off, on, off, on in a mission on Elite follows the switch at once.
- **UNLOCK ALL LEVELS / UNLOCK ELITE DIFFICULTY**: played in a campaign of its own (save folder `<name>-CHEATS`, begins as a copy). After switching and playing a mission there, the player's own save folder was the same byte for byte, and CONTINUE went back to the right place in each, also after a restart. Works for a player without a save.
- **Speed**, Corinth Sands, 720p, no limit: off 241 / 235 / 239 fps, all on 236 / 234 fps (a further run with 217 overlapped with other work on the PC). No measurable cost.
- **Menus**: main menu, mission and match; keys, mouse, simulated controller; all 16 languages looked at (translations not checked by native speakers).
- **Suites**: pad, rsx, spurs, text, services (new: "cheats", the switch between the two campaigns, a damaged save among them): 0 failed. `tests/post` not run: it needs recordings, and its code was not touched.
- **Not checked**: C4, a real bottomless pit, every mission from start to end with cheats. Trophies still count with cheats on.

## DISPLAY page, SHADOW QUALITY and LEVEL OF DETAIL (23 December 2026, installed, released in 1.1.0)

Asked for by the user. PC SETTINGS has DISPLAY (display mode, aspect ratio, resolution, frame rates, counter, fields of view) and GRAPHICS (MSAA, SHADOW QUALITY, LEVEL OF DETAIL and all the post effects; the page POST PROCESSING is gone). K2XPC.exe only: no rebuild of the game code. Old settings files load as they are, and nothing looks different until something is changed.

Cost, Corinth Sands, standing, no limit, RTX 3080 and i7-13700KF (`options.py`; runs differ by about 3 %):

| | fps | GPU | draws |
|---|---|---|---|
| 720p, LEVEL OF DETAIL 50 % | 226 | 1.9 ms | 1,430 |
| 100 % (ORIGINAL) | 216 | 2.0 ms | 1,700 |
| 200 % | 183 | 2.2 ms | 2,220 |
| 300 % | 173 | 2.2 ms | 2,420 |
| 720p, SHADOW QUALITY AUTO (1024) / 4096 | 220 / 222 | 2.05 / 2.39 ms | |
| 2160p, 1024 / AUTO (3072) / 4096 | 196 / 182 and 192 / 181 | | |

- **What the slider leaves out**: below 50 % whole sign boxes went missing and nothing got faster, above 300 % only the cost grew (800 %: 130 fps). The engine's other scale, for whole zones, gives +36 % fps at a quarter but takes soldiers and walls with it, so it is not touched.
- **Found on the way**: the first build of SHADOW QUALITY fell back to AUTO in every frame without anyone seeing it, and the next one crashed the graphics card (RENDERER.md). Both came out by replaying recordings.
- **Checked**: 31 recordings with the default, 106 pictures the same as before, byte for byte; maps of 1024 to 4096 in 7 recordings at 1440 lines, 4096 in 4 recordings at 360, 540 and 2160 with MSAA ORIGINAL and 4X, no validation errors. Played by the test bot: Corinth Sands, mission 5 at 300 %/4096 and at 50 %/1024, mission 2, a skirmish. Both pages in the main menu, a mission and a match, keys, mouse and a simulated controller, all 16 languages (translations not checked by native speakers), saved and loaded again. All suites pass.
- **Not checked**: AMD and Intel cards, a weak PC, cut scenes at the extremes.

## K2XPC 1.0.9 (23 December 2026)

Smoke and dust as in the original (issue 80), the anti-air gun with AIM ASSIST off (issue 82), 640x360 to 960x540 (issue 84) and a message for a wrong data_ps3.psarc (issue 81). K2XPC.exe only: players on 1.0.5 to 1.0.8 do not rebuild the game code.

## 640x360, 854x480 and 960x540 (23 December 2026, released in 1.0.9)

RESOLUTION offers three sizes below the console's at 16:9 (and with AUTO on a 16:9 screen). The renderer refused anything under 1280x720 before.

- **What needed care**: shadow maps, small pictures for textures and the pictures the post effects start from keep the console's size; scaled down with the rest they made rooms darker (RENDERER.md, "Below 1280x720"). 854x480 counts as 16:9 everywhere. POST PROCESSING > RESOLUTION shows 640X360 below 720 lines and keeps what was chosen for larger pictures.
- **Checked**: 31 recordings at the three sizes with MSAA ORIGINAL, OFF, 2X, 4X and 8X, no validation errors; at 720, 900 and 1440 lines all 318 pictures are the same as before, byte for byte. Played: Corinth River, Blood Meridian, Salamun District, Salamun Bridge, Tharsis Refinery, Maelstra Barrens (exoskeleton), a skirmish; switched live in the main menu (up to 4K and back) and in a mission; a window. All suites pass.
- **What it brings**: on the RTX 3080 next to nothing (Corinth Sands 221 fps at 360 lines, 215 at 720: the processor is the limit). It is meant for weak graphics. Not measured on any.
- **Softer, as expected**: at 640x360 lines one pixel wide (the stripes of the ammunition bar) and the smallest print are lost.
- Installed; before: build/snapshots/before-lowres.

## A wrong data_ps3.psarc is named (23 December 2026, released in 1.0.9)

GitHub issue 81: a player had the update's added_data_ps3.psarc under the name data_ps3.psarc. K2XPC only looked whether it was an archive at all, built from it, and the game closed at the start without a word. Now the launcher, the build and a start past the launcher look for the game's first file (system.core) in the archive's table, by the MD5 of its name as the engine does. If it is not there, STATUS says so, names the update's file or a map pack when it is one, and says what to copy; GAME gets a cross. A missing data_ps3.psarc is said there too, no longer only after BUILD GAME CODE.

- A programs.bin under 1 MB was collected from such a file (46 KB; the real one is over 4 MB): the launcher then asks for PREPARE SHADERS, so CLEAR SHADER CACHE is not needed after the right file is in place.
- Tried in the launcher: the update's file, a map pack, none, the European and USA folders and a USA .iso. The Asian disc was not there to try; its EBOOT is the same and asks for the same file.
- K2XPC.exe only, no new build of the game code. All suites pass; installed; before: build/snapshots/before-archive-check.

## Anti-air gun of The Cruiser with AIM ASSIST off (23 December 2026, released in 1.0.9)

GitHub issue 82, our bug since 1.0.7: with keyboard and mouse and AIM ASSIST off, the gun's homing missiles never locked on and its cannon hit almost nothing. Both find their target in the aim shape that switch takes away. This gun now keeps it (INPUT.md, "The anti-air gun of The Cruiser"); K2XPC.exe only.

- A test bot followed the aircraft with the mouse. First phase, missiles, about 35 s: 0 locks and 0 aircraft before, 11 and 8 now. Cannon, about 50 s, twice: 1 before, 12 now.
- Second phase, cannon, about 80 s from its checkpoint: 0 of 10 aircraft shot at went down before, 6 of 12 now, 5 of 10 with the console's own aiming.
- The two kinds of mounted machine gun found in memory do not match the rule and stay without assist. Not played: those guns themselves, the whole scene by hand, a controller at this gun (its path is the same as before).
- Suites: services 23,026, renderer 532 and all programs, text 230, pad 25,928, spurs 15.0 million, none wrong. Installed and seen locking on; before: build/snapshots/before-turret.

## Smoke and dust too opaque (23 December 2026, released in 1.0.9)

GitHub issue 80, our bug: smoke and dust were up to twice as opaque as in the original. The shader translator read the limits on instruction operands from the wrong bits (RENDERER.md, "Each operand has a limit of three bits"). The renderer tests had the same mistake in their own evaluator, so they agreed with it.

- Fire at the ground, Corinth River, 720p at 60 fps, both builds: hidden detail 77 % before, 62 % now (68 % in another run with the installed program; the dust is random). Aimed fire and a grenade: thinner as well.
- One moment in eight more missions, recorded and drawn by both: only smoke, dust and haze differ, and one dark corridor by at most 7 of 255. Two are the same to the pixel.
- Corinth Sands, 2160p, no limit: 176.2 fps before, 179.8 now, within the spread.
- Suites: renderer 532 (new: "operand limits", 240 checks, 84 of them fail with the old code) and all 2,724 programs, services 23,026, text 230, pad 25,928, spurs 9.9 million, none wrong. Installed; before: build/snapshots/before-smoke.
- Not measured: whether smoke now clears as fast as on the PS3. The water, glass and Teslite grenade programs that change were not looked at one by one.

## K2XPC 1.0.8 is out (22 December 2026)

Tag v1.0.8, a small patch: diagonal turning with a controller (issue 79) and the disc as an .iso. Players on 1.0.5 to 1.0.7 do not rebuild the game code.

## Diagonal turning with a controller (22 December 2026, released in 1.0.8)

GitHub issue 79, our bug: with INPUT DELAY on REDUCED a diagonal push of the stick turned at about a quarter of the right speed. Now the same as ORIGINAL in every direction, from the hip and aimed (INPUT.md, "Diagonal turning"). All suites pass; installed.

## The disc as an .iso (22 December 2026, released in 1.0.8)

The launcher takes a decrypted .iso of the disc in the data folder, beside folders as before. Windows opens it without a drive letter for as long as K2XPC runs (`iso.cpp`; K2XPC.md, "The disc as an .iso"). A game folder wins, so installs do not change. Encrypted, cut off or wrong ones: named in STATUS, with what to do.

- Read through Windows, the user's USA .iso is the USA game folder byte for byte: 41 files, 13.2 GB, `data_ps3.psarc` in seven pieces; also with its UDF listing taken out, as some tools make them.
- New install from the .iso: found, game code and shaders built (programs.bin the same as from the folder), started with --play, language page, intro film, quit. Killed while running: the disc is gone from Windows. One already open in Windows is used and stays.
- Corinth Sands, 720p, no limit, in turns: folder 236.5 and 239.9 fps, .iso 234.8 and 235.8; loading the same.
- Suites: services 23,026, renderer 292, text 230, pad 25,928, spurs 16.5 million, none wrong. Installed; before: build/snapshots/before-iso.
- Not tried: an .iso on a USB, exFAT or network drive, a real encrypted one (only a made-up one), European and Asian ones, the campaign from an .iso beyond the beach, Windows 10.

## K2XPC 1.0.7 is out (22 December 2026)

Tag v1.0.7. In it: everything below down to 1.0.6. Players on 1.0.5 and 1.0.6 do not rebuild the game code. Unconfirmed on the players' cards: issue 30 (RX 580), the faster effects on AMD and Intel.

## 1.0.6 as released against the 1.0.7 candidate (22 December 2026)

`sands.py` without a limit, both programs in turn, 2160p with the effects at 2160 once each, 720p three times each, the rest twice each. CPU: all threads together, waiting in a loop included.

| | fps | GPU per frame | CPU per frame |
|---|---|---|---|
| 2160p, effects 2160 | 100.2 -> 181.3 | 9.4 -> 5.0 ms | 59.6 -> 43.6 ms |
| 2160p | 153.7 -> 192.2 | 5.9 -> 4.7 | 49.3 -> 44.2 |
| 1440p | 208.4 -> 225.5 | 4.0 -> 3.1 | 43.0 -> 40.6 |
| 720p | 242.9 -> 240.1 (noise) | 2.2 -> 1.9 | 38.3 -> 38.6 (same) |

The 235 fps at 1440p measured earlier that day was not reached again. No gain where the processor is the limit.

## AIM ASSIST switch for keyboard and mouse (22 December 2026, released in 1.0.7)

Asked by the user: PC SETTINGS > MOUSE AND KEYBOARD > AIM ASSIST, OFF at first (INPUT.md, "Aiming"). ON is what 1.0.6 did with the mouse. K2XPC.exe only.
- Measured in Skirmish from 12 m before the bots, switched in the pause menu while playing: OFF 0 of 287 shots bent, ON 61 of 250 and in every one the same as the console's way (up to 2.4 degrees), OFF again 0 of 131.
- Saved, loaded at the next start, SET TO DEFAULT turns it off. The row was looked at in all 16 languages (translations not checked by native speakers). All suites pass. Test bot: build/snapshots/aimswitch/kbm.with-tests.cpp.
- Not played: tank, buggy, exoskeleton and mounted guns with it on.

## Freeze when pausing fixed (issue 70, 22 December 2026, released in 1.0.7)

**What one saw**: ESC in a busy fight, mostly in Skirmish, and sometimes the picture stopped for good. 1.0.5 and 1.0.6 do it too. Log line: "gpu: waiting 10 s at IO xxxx60DC for commands that a job should have written".

**Cause**: a job was wiped out before it ran. The particle jobs (wws02, wws03 in jm_particles) add jobs of their own to another list, jm_gfx. The main thread empties jm_gfx every frame (`622C0` from `50580`) once the library says that it is idle.
While paused it does so with particle jobs still running. A job added between "idle" and the clearing never ran. wws03 waited for ever for the lock that this job (wws05) returns, and the main thread for wws03.
A recording of a frozen game shows it: list idle, lock taken 12 us later, job added 0.5 us after that, and the next job added landed at the start of the emptied list.

**Fix** (`runtime/src/spurs.cpp`, `list_open`): `cellSpursGetWorkloadInfo` reports a list as busy as long as a list or task that adds jobs to it still runs. Who adds to whom is learnt from the ready counts the programs raise (`fed_by`, `feeders`).
Of a taskset only the tasks that add jobs count, otherwise the wait was for the shadow map tasks (elf06) too. After 2 s it gives up and says so in the log. `KZ_FEED_WAIT=0`: as before. K2XPC.exe only, players do not rebuild the game code.

**Checked**:
- The recording build, same keys: 3 of 3 copies froze within 26 presses without the fix, 0 of 3 with it. Then the keys with which 4 of 5 had frozen before: 0 of 5, 372 presses.
- Final build: 0 of 5 in Skirmish (362 presses), 0 of 3 in campaign missions 2, 4 and 6 (196 presses).
- **The final build without the fix did not freeze either** in 3 copies (258 presses): the build with the recorder hits the gap far more often. So the proof is the pair above, not the final build alone.
- Speed the same: `sands.py` 720p 235.2, 233.2 fps without, 242.3, 242.5 with; a section of mission 1 472 and 471 on average.
- All suites pass; new test `fed` in tests/spurs.
- Not covered: a list that is emptied before the first job was ever added to it from elsewhere in that session (nothing learnt yet).

## What shadows and distant detail cost (22 December 2026, measured only; nothing built or installed)

Asked by the user before deciding on LOD and shadow options. `sands.py` without a limit, RTX 3080 and i7-13700KF, the fast effects build; one switch at a time, set in the game's memory by a test file that is gone again. Two numbers are two runs.

| | 720p fps | against now | 2160p fps | against now | what one sees |
|---|---|---|---|---|---|
| now | 238.1, 239.7 | | 189.5, 188.5 | | |
| no shadows (sun and lamps) | 256.8, 258.0 | +8 % | 213.8, 213.8 | +13 % | no shadows |
| shadow maps 512 instead of 1024 | 238.2 | 0 | 191.8 | +1 % (noise) | coarser shadows |
| lowest version of every object | 248.0, 251.5 | +5 % | 193.9 | +3 % | coarse models up close |
| objects that end at a distance end at half of it | 257.6 | +8 % | 198.5 | +5 % | walls and fences in the background missing |
| nothing with versions beyond 40 m | 279.1 | +17 % | 200.8 | +6 % | holes in the background |
| no shadows + lowest version + 40 m | 302.4 | +27 % | 224.5 | +19 % | all of it |
| all distances times 4 | 207.4 | -13 % | 173.6 | -8 % | more detail far away than on the PS3 |

- Processor time of all threads per frame at 720p: 39.2 ms now, 36.7 without shadows, 31.4 with everything lowered. Draws per frame about 1,650, 1,050, 820; 2,150 with the distances times 4.
- Drawing the shadow maps takes 0.13 ms of the GPU; at 2160p the rest of the 0.6 ms is reading them for every pixel of the screen. So their size saves nothing. The engine refuses maps above 1024 (it draws them at 1024): sharper shadows need the renderer to enlarge the map.
- Not measured: other missions, a weak PC, two of the sun's three steps (CascadeCount 2 works and draws 1,346 instead of 1,650).
- For whoever builds it. Sun (`SunLight`, vtable FB211C): +104 CascadeCount (0: no shadows; 1 draws as little as 0), +158 + 12k map size of step k. Lamps (FB2090, FB21A8): byte +CA CastShadows. Versions: `LodMeshResource` (FAA4B4) +50 farthest distance, +54 count, +58 parts {mesh, start}, but this is read only when an object is placed. Each placed object has its own record, about 4,960 in Corinth Sands: mesh, count<<16 | 3<<8 | flags, corners at +20 and +30, count + 1 distances from +44 (first 0, last 7F7FFFEE = never ends). elf13 reads those. The same two words also occur in front of other data (about 115 times): check that the distances rise and are at least 0.5, or a pointer gets changed (that crashed the test when quitting).

## Post effects on images: 4K 75 % faster; the processor side has no such gain (22 December 2026, released in 1.0.7)

The user asked for 50 % more on both sides, GPU measured at 4K and CPU at 720p. `sands.py` without a limit, 1.0.6 against now:

| | 1.0.6 | now | GPU per frame |
|---|---|---|---|
| 2160p | 102.3 | 179.3, 179.7 | 9.2 -> 5.2 ms |
| 1440p | 196.0 | 234.2 | 4.8 -> 3.1 ms |
| 720p | 240.9, 241.9 | 243.8 | 2.3 -> 2.0 ms |

That table is with POST PROCESSING at the size of the picture (3840x2160 at 4K). With the default, 1920x1080 (`KZ_POST_HD=0` against now, measured later the same day): 2160p 157.5 -> 191.5, 1440p 211.5 -> 235.6. (`KZ_POST_HD=0` with the effects at 2160 gives 102.5, the same as 1.0.6.)

- **GPU**: the post effects above ORIGINAL work on images instead of a buffer (POST.md, "On images"; `gpu/post_hd.cpp`). ORIGINAL and everything the new way does not know go the old way, bit for bit.
- A fault found before installing: the depth was read in the wrong form, so the whole game was out of focus while all recordings were right. Seen in mission 5; now compared in the game in all ten missions and two bot matches.
- **CPU: not reached.** 720p stays at about 240 fps. A frame is the main thread's own code (0.9 ms), then about 455 particle jobs it waits for (0.87 ms), then engine tasks one after another (elf13 0.65, elf08 1.33 ms ..).
  Tried without gain: elf13 beside the particle jobs (not allowed: it reads some 29 KB per frame they have just written), jobs for the task group (229 fps), particle workers on the fast cores (wait 0.87 -> 0.65 ms, but the main
  thread is slower: 223 to 244 fps), main thread at the highest priority (241), a seventh worker (hangs, the job manager knows six), renewed PGO counts (no change). The profile is flat; what is left is to give the engine less to do
  (LOD and shadow options, postponed by the user on 21 December).
- PGO counts of the runtime renewed (a 2160p and a 720p run); the ones before: build/snapshots/src-before-fast-post.
- Tested: services 23,026, renderer 292 (0 validation errors), text 230, pad 25,928, none wrong; effects on 13 recordings, also 21:9 and 32:9. Not tried: AMD and Intel cards, a real window. Only K2XPC.exe changed (players would not
  have to rebuild). Before: build/snapshots/install-before-fast-effects.

## K2XPC 1.0.6 is out (22 December 2026)

A hotfix with one change, the pause menu's frame rate (next section). Tag v1.0.6, commit f6c7467. Tested: 1.0.6 unzipped over a built 1.0.5 (no rebuild, the game starts at 60 fps), and a 1.0.5 that updated itself from GitHub (2 files new, save and files kept).

## The pause menu ran at half the frame rate (22 December 2026, released in 1.0.6)

The user saw "a regression in fps by a lot" after 1.0.5. Their run (last_run.log, 1440p) had 70 to 98 fps under the limit of 120 with thousands of waits for the GPU: that is the pause menu. Its blurred backdrop is a row of small pictures (320x180 to 20x11) that overlap in the console's video memory; whenever one covered another in part, `surface_prepare` brought them all back to memory and loaded them again, 11 copies and 12 waits a frame.
Fix: `load(s, around)` (surface.cpp) reads from memory only what no surface holds (`watch_peek`, watch.cpp) and the rest is put over it on the GPU. `KZ_LOAD_AROUND=0`: as before. User's checkpoint at 1440p without a limit, pause menu: 100 to 103 fps before, 222 now, 0 copies.
Pictures: `build/runs/caps/pause.kzc` bit for bit the same at 720p; at 1440p at most 3 of 255 apart (the way through memory was at PS3 size); the nine other recordings the same. Suites: renderer 292, services 23,026, text 230, pad 25,928, none wrong.
Not a regression of 1.0.5: released 1.0.4 has 103 fps there too. Playing (`sands.py`, 1440p, no limit): 1.0.4 183, evening build 186 and 185, now 185 and 181; the first run after a new shader cache is slower (178). Only K2XPC.exe changed. Installed; before: build/snapshots/install-before-pause-fps. Not tried: AMD and Intel cards, a real window.

## K2XPC 1.0.5 is out (22 December 2026)

Everything below marked "not released" and dated 22 December 2026 or earlier is in it. Tested: 1.0.5 unzipped over a built 1.0.4 (one rebuild, the map packs found, the game starts), and a 1.0.4 that updated itself from GitHub. Unconfirmed on the players' cards: issues 1, 30 (both closed, to be reopened if still there) and 44 (open).
The services suite's `ring` (audio) fails 5 checks when every core is overloaded: it allows 0.5 s for the first audio event. Alone or under normal load it passes.

## GitHub issue 44: walls and objects vanish for half a second on Intel Iris Xe (22 December 2026, fix installed, not released, not confirmed)

Not textures. When the engine swaps an object's level of detail it draws the old and the new one together for 15 frames with complementary polygon stipple patterns (30 patterns, all repeating every 4 x 4 pixels). In the player's video (i5-1135G7, 720p, 30 fps; mission 7, section 0) both lose their pixels for that time: each gap lasts 13 to 14 video frames, and frame 903 still shows the 4 x 4 dots.
Proof here: with every pattern set to 0, walls on the same path dropped out in the same way, one after another, with the same emptiness behind them. Untouched, the RTX 3080 shows nothing wrong.
Likely reason, NOT proven (no Intel graphics here): the shader fetched the pattern's row with a computed index into the uniform block and read it as a float, the only such place in all fragment programs. The offsets agree on both sides, and none of the 30 patterns is a value that float handling would change.
Fix: `shader_fp.cpp` reads the 32 rows as whole numbers at fixed places and picks one with selects. Public 1.0.4 has the old code. Checked: a new test with an irregular pattern (4096 pixels), renderer 292 in four variants, programs, services 23,026, text 230, pad 25,928, none wrong; the path walked with it, nothing missing. Backup: build/snapshots/install-before-issue44.
Ruled out before: pixel counts, four processor cores, fields of view. If the player still sees it, ask for the log and an F9 recording.

## Being down is no cut scene (GitHub issue 59, 22 December 2026, released in 1.1.0)

With CUTSCENE FRAME RATE on ORIGINAL the game dropped to 30 frames a second when the player went down in Skirmish, and stayed there for 2 s after getting up. A cut scene was told by what the engine asks of its joystick (function 12, not FIRE), and lying wounded blocks the same actions (mask at control +14: F in both). The engine's own state of the soldier (+5C4: 1 alive, 2 falling, 4 down, 8 getting up) is 1 throughout a cut scene, so `kbm_cut_scene` now also wants that (kbm.cpp, `soldier_down`, held 0.7 s). The respawn keys work as before; the log says "kbm: down".
Checked with old and new exe side by side: down and respawned, down and revived (the engine's own heal, 13E1C0, called by a temporary test build): the old one ran 30 fps from the fall until 2 s after, the new one 60 throughout; a real cut scene (Salamun Bridge) still gets its 30 and the 2 s. Suites: services 23,026, renderer 292, text 230, pad 25,928, none wrong. Not tried: a revive by a real medic, other cut scenes, the end of a round. UNLOCKED (the setting of a first launch) never had this. Only K2XPC.exe changed. Installed; the one before is in build/snapshots/install-before-issue59.

## GitHub issue 43: the gate at the end of Salamun Bridge (22 December 2026: no fault found in the gate, nothing changed)

A player cleared the bridge and got no marker for the gate; a second report came with a video (1.0.4). Section1 waits for: all enemies dead (state 13), 4 s, 2 s and a checkpoint (66342), 5 s, then "Secure the bridge" is ticked off and Rico's scene SB_SQU01 starts (66337), to which he has to run; at its end the marker comes (GoDown, 66339), and seconds later an ISA soldier kicks the gate in.
The video: the bridge objective is ticked off, so no living enemy holds it back (the earlier guess was wrong). The checkpoint lies in the guard booth at about 138/75, Rico beside the player. After each load the player waits 9, 4 and 11 s after the tick and then pauses or restarts.
Measured from that same booth, Rico inside it (`booth.py`, `gatetry.py`): the marker came 9 times of 9, 13.5 to 17.7 s after the tick, at 30, 60 fps and the monitor's rate, also with the doorway blocked, waiting on the steps, running ahead to the gate and shooting; in a tenth load the gate was open and could be walked through. Up to 35.6 s when Rico starts at the far end. So the player very likely never waited long enough. Not tried: the public 1.0.4 itself, only the current source; the enemies were killed through the script.
Second thing in the video, OPEN: after the frame cap was changed from 45 to MONITOR (100 Hz) and the checkpoint restarted, the whole picture stood still three times (about 80.4-81.7, 82.0-85.9, 87.2-90.0 s), and the tick came as much later, so the game itself stood. Cause unknown. A candidate, not shown: with MONITOR the engine's vertical blank waits in `display_wait()` (display_sync.cpp) for the display driver without a time limit. Test runs have no window and never go there. The player's log is needed.
Beware in tests: a script function put into a state machine is not kept in a checkpoint; the state then never ends after loading (that looked like the fault once).
Tools: `KZ_LUA_LIVE=FILE` with `tools/bench/lua.py` runs script inside a level; `bridge.py` drives this section, `booth.py` makes the player's checkpoint, `gate.py` watches it, `gatetry.py` repeats it with different behaviour. The switch is in the source only, not in the installed version.

## Map packs (22 December 2026, released in 1.1.0)

- The launcher finds the three map packs (DLC) in the data folder, optional, decrypted, any region's; their maps are in Skirmish's list. **All six maps play** since the user brought decrypted packs: docs/K2XPC.md, "Map packs".
- Found and fixed: the packs hold 194 shader programs the game does not have. Unknown programs are refused for four frames (the fault of 21 December below), so each pack map lost 16 to 256 draws in its first moments. The shader step now reads the packs, and the shipped pipeline list has the pack maps' pipelines, by hash only.
- Installed, backup build/snapshots/install-before-dlc-shaders. `tools/bench/skirmap.py` opens Skirmish's setup page for tests.
- A pack added later: the launcher asks for PREPARE SHADERS. Not judged: the sound by ear (it plays, no gaps counted), a match played to its end, Warzone (needs servers).
- **SKIP of the intro did nothing with a PS3 controller plugged in** (3 of 3 runs, black screen until the film was over): the game takes a PS3 controller's real pressures, which are 0 for buttons K2XPC presses itself. `pad_pressure` (pad.h): a pressed button always has a force, one taken away none. Never released.

## PS3 controllers (22 December 2026, released in 1.1.0)

- DualShock 3 and SIXAXIS over USB: buttons with real pressure, sticks, tilt, yaw, both motors, the game's own button pictures. They need Windows' WinUSB driver once for each USB port: SET UP PS3 CONTROLLER in the launcher. The user chose this over DsHidMini (no download, but no Bluetooth).
- Tried on the user's own controller, which has been switched to WinUSB. What was measured and what was not: docs/INPUT.md.

## Blood in the corners with VIGNETTE off (22 December 2026, released in 1.1.0)

- Issue 57 is true. The blood on the screen when the player is hurt is a mesh of rings around the middle of the page (vp C44B179DA3D70AC7, fp 85024BD585568A6E, radii 29, 187, 345, 503); the corners are 509 away, so each keeps a small bare triangle (37x13 pixels at 1080p). The game's dark corners hide it in the campaign. The two bot matches recorded have no dark corners, so there it shows with the default settings too.
- **With VIGNETTE off** the outermost ring is drawn 2% larger from a copy of the vertices (`is_bare_blood`, `widen_blood`, gpu/state.cpp). With VIGNETTE on everything stays as the game draws it, Skirmish's gaps included (the user's decision: faithful by default).
- **Tested**: `build/runs/caps/mp_hurt.kzc` (45 frames of being hurt) with ON and OFF, no validation errors; live in mission 5, section 2 with ON and OFF, in a match at 21:9 with OFF and at 16:9 with ON. All suites pass. Not checked: PS3 footage of a hurt player in a match.

## Skirmish: the mouse on every screen, PC settings in the pause menu (22 December 2026, released in 1.1.0)

GitHub issue 56. The cursor only knew lists with an entry above the other; the screens of a match have tabs, a map, strips of values and panels. Now (kbm.cpp, docs/INPUT.md): a click opens a tab, spawn points are chosen under the cursor and a click spawns there, the loadout's rows are
chosen under the cursor and their arrows can be clicked, the squads are chosen under the cursor. The pause menu of a match (port_menu.cpp, `edit_match_pause`) has GRAPHICS, POST PROCESSING, MOUSE AND KEYBOARD and CONTROLLER in its OPTIONS and QUIT TO DESKTOP, like the one of a mission.
Found on the way and fixed: with one of the game's questions open ("Are you sure you want to leave this game?") a click on the entry behind it counted as OK and left the match, in every menu. Now only the question's own OK and CANCEL answer.
Checked in bot matches with pictures: lobby, spawn screen (all five tabs), respawn after a death, score screen in play, pause menu with all four pages and a setting changed; the main menu and the campaign's pause menu; German, Japanese, Russian. Suites: services 23,026, renderer 291, text 230, pad 25,876, none wrong.
Choosing between several spawn points was tried by letting the player change sides for the test; not seen in a match where one side holds several. Not tried: a squad with members (the save's rank is too low to make one), the screens after a match, a controller in hand.
Only K2XPC.exe changed. Installed; the one before is in build/snapshots/install-before-skirmish, the sources in build/snapshots/src-before-skirmish-mouse.

## No aim assist with keyboard and mouse (22 December 2026, installed, released in 1.1.0)

The game bent shots towards enemies near the crosshair (up to about 2 degrees) and led moving ones, with the mouse as well. Off now for keyboard and mouse only, on foot and in vehicles; a controller keeps it. Only K2XPC.exe changed. The one before: build/snapshots/aimassist.
Suites: services 23,026, text 230, pad 25,928, renderer 292, none wrong. Not played: tank, buggy, mounted guns. Details: INPUT.md, "Aiming".

## Fog and light beams cut out on an RX 580 (second fix 22 December 2026, installed, not released, NOT confirmed on such a card)

GitHub issue 30. The fix in 1.0.5 (16-bit depth kept as 32-bit) did nothing: the player's new recordings show the same holes. That explanation was wrong and the rule is taken out again.

- **Cause**: the card misreads the colour copy of the depth, because the game reads its bytes in another order than they are stored in. Where a wall is nearly flat the high byte comes out as high + middle - low.
- **Fix**: on these cards the copy is written in the order the game reads. Other AMD cards are tested when the game starts.
- **Evidence**: imitating exactly this on the RTX 3080 gives the player's picture, down to the contour lines in the sky and the blotches on a face; with the fix it is gone. Nobody has run it on an RX 580 yet.
- Details and switches: RENDERER.md, "RX 580".

## Visari Palace: the courtyard was empty with keyboard and mouse (22 December 2026, released in 1.1.0)

GitHub issue 54: in "Secure the Palace Courtyard" (mission 10, section 3) there were no enemies and no squad. The level's script waits there until the player touches the controller (`not gGame:IsJoystickIdle()`), then brings in Rico, Natko, the ATAC and all enemies. The engine answers that from the controller's buttons and sticks alone (sub_7CD70), where our keys and mouse never show, so without a controller nobody came; with one, a touch of it was enough.
Fix: hook 2D93B8 (kbm.cpp). A key held or any key, button or mouse movement in the last 0.3 s counts as well. Without any input the script still waits, as on the console. It is the only place in the campaign that asks (all level scripts of the European and USA disc searched).
Checked: unfixed, half a second of a scripted stick took the soldiers from 1 to 18; fixed, one key: 1 to 17, mouse alone: 1 to 17, nothing touched: 1. Rico's lines, enemy fire and ATACs seen on the way to the courtyard. Suites: text 230, pad 25,876, renderer 291, services 23,026, none wrong. Not tried: coming from the section before by the elevator (the same script runs then), and playing the section to its end.
A new hook: the game code has to be built again, which the launcher does by itself (1 minute here). Installed; the one before is in build/snapshots/install-before-empty-level (exe, sdk, tools, game).
Tools: `tools/bench/levelscript.py LEVEL REGEX` prints a level's script, `tools/bench/section.py` starts any section, `tools/bench/steer.py` walks in it, `KZ_MOVERS=1` counts what moves (00F7F6DC: soldiers, the player included).

## Lines on the RX 6600 and RX 6800 XT (22 December 2026, not released, NOT confirmed on such a card)

GitHub issue 1. AMD's Windows driver misreads the game's two-sample depth on the chips Navi 21 and Navi 23. The game now tests AMD cards at every start and leaves MSAA off where the reading is wrong, and always on those chips. MSAA OFF is a setting for everyone again.
Checked on the RTX 3080: 70 pictures of ORIGINAL, 2X, 4X, 8X and the AMD path are bit for bit as before; with the fault imitated the players' recordings show the lines, and none with the fix; Corinth Sands at 1440p 201 to 205 fps with the fix, 205 without, no stalls; menu switching.
Only K2XPC.exe changed. Installed; the one before is in build/snapshots/install-before-msaa-off. Details: RENDERER.md. The earlier entries that name the image layout as the cure are wrong.

## Trophies (22 December 2026, released in 1.1.0)

The main menu has TROPHIES below PC SETTINGS. ALL TROPHIES lists the set with icons (grey until completed), what each asks for, its grade and the day it was completed; TROPHY OPTIONS has the switch TROPHIES, ON at first. A completed one shows a pop-up in the look of the game's menus, top right (under the FPS counter), for 5 s, one after the other.
OFF: nothing is completed or shown. What the game asks for at the main menu (15 all intel, 16 all symbols) it asks for again at the next start; anything else has to be done again. With update 1.29 the set is the update's 84 (52 of the game, 32 of the map packs), as on the console. Trophies that need Warzone cannot be earned: there are no servers.
Cost, Corinth Sands at 1440p without a limit (about 195 fps, `tools/bench/trophyfps.py`): 5.14 ms a frame with a pop-up, 5.11 without, 5.10 in the same stretch with TROPHIES off; no long frame when one is completed. Tried in the menu (`tools/bench/trophies.py`): English, Italian, German, Russian, French, Japanese; 16:9, 16:10, 21:9; keys, mouse and a simulated controller. Not tried: a trophy earned by playing a mission.
Only K2XPC.exe changed. Installed; the one before is in build/snapshots/install-before-trophies. Details: SERVICES.md, "Trophies".

## Space respawns in Skirmish (22 December 2026, released in 1.1.0)

GitHub issue 46: down in a match the prompt says PRESS SPACE TO RESPAWN, but only Enter did it. Now the key the prompt names (the one for jumping) respawns too, Enter as before. Only while the game draws that prompt (hook 293950, button 2), so Space does not skip campaign cut scenes. A press in the first moment after the prompt appears does nothing, with Enter neither. Seen, not looked into: in some test matches the key's name was missing from the prompt, once for over 5 s. `tools/bench/skirmish.py`: `key+key*s` holds keys; `look/0/4000*.5 g*4` kills the player. Only K2XPC.exe changed. Installed; the one before is in build/snapshots/install-before-space-respawn.

## Controller turning is even (22 December 2026, released in 1.1.0)

GitHub issue 33: with INPUT DELAY on REDUCED the view turned unevenly with the stick, 7.6 per cent from frame to frame at 60 fps, now 0.2 to 0.8 (docs/INPUT.md). Whether that was all the player saw is not known. Only K2XPC.exe changed. Installed; the one before is in build/snapshots/install-before-smooth-stick.

## The revolver's aim no longer drifts; WEAPON SWAY is gone (22 December 2026, released in 1.1.0)

GitHub issue 22: the view itself was thrown past where one aimed by a spring of the revolver's sights. Off for mouse and controller, always (docs/INPUT.md, "The aim stays where it is pointed"). The option WEAPON SWAY of 1.0.4 was taken out at the user's wish; the drawn weapon sways as in the original. Only K2XPC.exe changed: players need not build the game code again. Installed in build/package/K2XPC; the ones before are in build/snapshots/install-before-aim-drift and install-before-sway-removed. Public 1.0.4 has the option and the drift.

## K2XPC 1.0.4 hotfix (21 December 2026)
The files of release 1.0.4 were replaced with ones that hold the two launcher fixes below and LLVM's full licence text. The version number stayed 1.0.4, so a launcher of the first 1.0.4 does not offer it: those players download it by hand. The first files: build/release/original-1.0.4.

## Fixed: what the launcher uses while it is open (21 December 2026, issues 51 and 53)
It drew the whole page at every refresh of the monitor, and 1.0.4 had made a page dear: 24 ribbon shapes, each text four times. Minimised, nothing made it wait, and it took a whole core (1.0.3 too). Now the page is drawn when it changes, the ribbons are one small picture
worked out on the processor, there are 30 frames a second in front, none behind another window unless something changes, and none minimised. `tools/bench/launchercost.py`, RTX 3080, 1440p at 143 Hz, share of one core / of the graphics card: 1.0.3 26 / 14 % in front, 98 % minimised;
1.0.4 84 to 92 / 30 to 35 %, 98 % minimised; now 4 to 5 / 3 to 4 % in front, under 1 / 0 % behind and minimised. Not checked on a Steam Deck. Installed (backup: build/snapshots/install-before-light-launcher); in the K2XPC 1.0.4 hotfix. Details: K2XPC.md.

## Fixed: the Asian disc in the launcher (21 December 2026, issue 52)
1.0.4 refused BCAS20066, which 1.0.3 had run: the launcher judged the disc by its title ID. The update's EBOOT decides again, and the Asian disc is a supported version (K2XPC.md). Tested with the USA copy posing as BCAS20066: the build from the launcher, PLAY, the game starts. A real
Asian copy was not available here. Installed in build/package/K2XPC (backup: build/snapshots/install-before-asia); in the K2XPC 1.0.4 hotfix.

## New: INPUT DELAY REDUCED reads the input just in time (21 December 2026)
With REDUCED (mouse and controller), the game's main thread now waits right before the camera reads the input, until just before the blank that lets the frame go, as NVIDIA's Reflex does.
Camera to the frame leaving (1440p, Corinth Sands): 60 fps 13.7 -> 5.0 ms, 120 fps 6.5 -> 4.7 ms. Frame rate unchanged; ORIGINAL and UNCAPPED as before; KZ_JIT=0 switches it off.
Installed in build/package/K2XPC (backup: build/snapshots/install-before-jit); in K2XPC 1.0.4. Details, and what could still be gained with V-sync: docs/INPUT.md.

## New: quicker menus, WEAPON SWAY, updates from the launcher (21 December 2026)
- **The cursor in the menus**: an entry under it is now chosen with the engine's own function (490510, "SetSelectedIndex" of its scripts; `choose_entry` in kbm.cpp) in the same frame, however many rows away, with the menus' click sound. Before, presses of up and
  down went there one by one, with 80 ms of rest after each move and up to 220 ms while the cursor went to the right. The whole lit row answers now, so there are no dead strips between rows. Measured at 120 fps (`tools/bench/menucursor.py`): one row 94 ms before, 16 ms now;
  six or seven rows 172 to 204 ms before, 15 to 31 ms now; a half-second sweep over eight entries lit one before, all eight now. Pause menu 16 to 31 ms at 120 fps (`pausemenu.py`), 46 to 78 ms at 60 fps with two games at once on the PC.
- **To the main menu**: update 1.29 lets its film be skipped only after a fixed timer of 18 s, and shows its notice about saving for 5 s; nothing is read from the disk behind the film. Now 0.5 s and 2 s (port_menu.cpp, edit_intro, edit_notice; `KZ_SLOW_START=1`: the game's own). SKIP possible after
  4.1 s instead of 24.7 s, the menu half a second later (`tools/bench/menuload.py`). With a simulated hard disk of 60 MB/s (`KZ_FS_SLOW=60`) 37.2 s instead of 57.8 s, title, menu and CONTINUE as always.
- **WEAPON SWAY** (MOUSE AND KEYBOARD, main and pause menu, 16 languages): ORIGINAL or REDUCED (the default from the first start since the evening of 21 December): the weapon no longer trails behind the mouse, on foot only (`weapon_held` in kbm.cpp, INPUT.md). Revolver from the hip, a flick of 45 degrees in 0.3 s, place on the screen of 1280x720 (`sway.py`, `guntrack.py`): ORIGINAL 16 px off
  after the view stops, back after 0.7 s; REDUCED 0 px (1 px up and down). Strafing: 38 px and 1.7 s against 21 px and 0.4 s, which is the walking animation. Backup before this last change: `build/snapshots/install-before-sway-zero`.
  Aiming (same day, from the player's report about the revolver): it swung 3.5 px past its place when raised and up to 14 px while walking; now 0 to 1 px sideways and 1 px up and down through raising, walking, strafing, stopping and flicks, the rifle within 2 px
  (`gunfilm.py`, `gunplot.py`). Recoil, reloading, melee, crouching and changing weapons looked at. Not tried: every other weapon, sniper scopes. A weapon's very first raise ever still shows its own swing, as its place is learnt then. Backup before: `install-before-aim-steady`. Controllers and vehicles keep the game's own.
- **The round map of a match on wide screens** (issue 39, in 1.0.3): with ASPECT RATIO other than 16:9 the map itself was pulled wide while its icons stood in the right places; the map of the spawn screen was off as well. Their vertex programs keep the page's matrix in c[256..259], not c[0..3], so
  `flat_draw` (gpu/state.cpp) did not know them as HUD. Looked at in bot matches at 16:10, 21:9 and 32:9 (`tools/bench/skirmish.py`; recording `build/runs/caps/mp_match.kzc`). `KZ_FLAT_LOG=1` now names any draw that uses the page's matrix and is not moved: none in all recordings and three matches. Backup before:
  `install-before-minimap`.
- **The launcher finds update 1.29 by its EBOOT**, not by what its PARAM.SFO says, and says what is wrong when something does not fit (issues 28 and 31; K2XPC.md, "Which folder is update 1.29"). Eleven kinds of folders tried; the game was started from two that failed before (1.28 extracted
  over 1.29, and the European 1.29 with a USA disc). Whether issue 28's player had one of these is not known: their PARAM.SFO was not seen. Backup before: `install-before-update-detect`.
- **The launcher is easier to read** (issue 25; K2XPC.md, "Legibility"), and has CHECK FOR UPDATES. Looked at in all its states, and in real windows of 884x521, 1284x961 and 1781x1002.
- **UPDATE in the launcher** (updater.cpp, K2XPC.md): tested for real with a copy that said it was 1.0.2: found 1.0.3 on GitHub, downloaded 72 MB, checked, installed and started it; saves, settings, data folder and built game untouched; a failure halfway put everything back.
- In the installed copy (before: `build/snapshots/install-before-qol`). In K2XPC 1.0.4. The first release with the update button still has to be installed by hand; from then on it updates itself.
- Not checked: the notes opening in Notepad (the tests run without a window), and the feel of all this with a real mouse.

## New: lighter first settings on integrated graphics (21 December 2026; from GitHub issue 16)

- **Reported**: 40 to 60 fps and stutter on an Intel Arc built into the processor, at 1080p with the post effects at 1080 lines (K2XPC 1.0.2). Their log: 17 to 20 ms of GPU time per frame; 3 of 4,537 pipelines were made during play (0.3 s in 23 minutes), so it is **not shaders being compiled**; bursts of frames of 50 to 180 ms in fights while the GPU's time hardly changes, with controller reports late as well, so on the processor's side; their processor needs about 3.5 times as long as the i7-13700KF per draw for our own code (index lists). Not reproduced: the 8 slow cores alone (`KZ_AFFINITY=FF00`) hold 75 fps here. The sound stutter is not explained (0 underruns).
- **Change**: without a graphics card of its own (`gpu_integrated`, vk.cpp) what the player has not chosen starts lighter: at most 1080 lines, post effects ORIGINAL. Saved values stay; a card of its own starts as before. It does not make such graphics faster. The log's `vulkan:` line names them "(integrated)".
- **Tested**: 19 cases of screen, graphics and saved settings with `KZ_INTEGRATED=1` or `0`; services_tests 22,997, rsx_tests 291, text 230, 0 failures. Costs 0.1 s at the start, only until both are chosen. **Not seen on integrated graphics**: there are none in this PC.
- In the installed copy (before: `build/snapshots/install-before-integrated`). In K2XPC 1.0.4.

## New: ASPECT RATIO, and exact values for the sensitivities (21 December 2026)

- **ASPECT RATIO** (GRAPHICS): AUTO (the shape of the screen, the default), 16:9, 16:10, 21:9, 32:9. RESOLUTION offers the sizes of that shape and switches at once. Until the player chooses one it is the screen's own, whatever that is (first start; before: 1920x1080). With AUTO the screen's own size is among the choices even if it is none of the usual ones. How it works: PC_SETTINGS.md, "Aspect ratio".
- **What is seen**: wide pictures show more at the sides, 16:10 more above and below; nothing is stretched. HUD, menus and loading screens stand on a 16:9 page in the middle, films too, with black beside them; fades, post effects and the menus' backdrop fill the picture. Marks on things in the world (the arrow over a comrade) sit where the thing is.
- **Checked**: 16:9 draws the same pictures as before, bit for bit (20 pictures of 7 recordings, 720 and 1440 lines); rsx_tests 291, services_tests 22,997, text tests 230, 0 failures; no Vulkan validation errors at 21:9. Looked at in 21:9: Corinth River (three sections), Visari Square, mission 5 with the sniper's scope in 16:9, 21:9 and 16:10, Maelstra Barrens (exoskeleton), objectives, pause menu, main menu, loading, the first films; in 32:9 at 5120x1440 and in 16:10 at 1280x800 Corinth River. A window takes the shape as well.
- **Glow and blur keep their shape** (`ROUND` in post.comp, POST.md): the bloom of a round light measured 0.99 to 1.01 times as wide as high at 21:9, 32:9 and 16:10 (1.21, 1.63 and 0.92 before). Compared with memory of the console at 16:9: unchanged.
- **Known**: Cut scenes drawn by the engine use the whole width; only the first of them was looked at. Not tried: a real ultrawide screen, the tank, multiplayer.
- **AIM SENSITIVITY** (MOUSE AND KEYBOARD): the mouse while looking through a weapon's sights, 10 to 200 per cent of MOUSE SENSITIVITY. All three sliders show their value; MOUSE and VEHICLE SENSITIVITY go from 0.1 to 41.0 in steps of 0.1 (before: 1 to 41 in whole steps; the old values mean the same). Measured at 12.5: 0.0625 degrees a count from the hip; aiming 0.0312, 0.0625 and 0.1250 at 50, 100 and 200 per cent. The controller is not changed.
- In the installed copy (before: `build/snapshots/install-before-aspect` and `install-before-glow`). In K2XPC 1.0.3.

## Fixed: surround sound played only from the two front speakers (21 December 2026; GitHub issue 13)

- **Reported**: with surround sound, only front left and front right are heard, and only while the source is at their angle; turn towards somebody who talks and they fall silent. Reproduced on this PC, which has stereo, with `KZ_AUDIO_CHANNELS=6` or `8` (what the game is told): in the game the six other channels were digital silence. Movies were right.
- **Cause**: the synth keeps its channel mask in a block of 256 bytes (01092D80). Its SPU job reads the block at the start and writes all of it back at the end. The library starts in stereo with the first job, and at once the game sets 5.1 or 7.1. Here that first job is still running at that moment, and its old copy comes back over the new mask, for good. So voices were panned around the listener, but only two channels were mixed.
- **Fix**: `game_fixes.cpp` hooks `sub_009BC6C0`, which starts a job when none is running: if the mask is not that of the channel number the library remembers, it is set again with the library's own `sub_009BA668`. `KZ_SURROUND_FIX=0` turns it off. The log then has a line "surround: the mix had channel mask 42 ...".
- **Second mistake, 7.1 only**: the console has the side speakers at channels 4 and 5 and the back ones at 6 and 7, Windows the other way round; they were passed on as they are. `mix_down` now swaps them.
- **Tested** (Corinth River, the channels recorded before the sound card): 7.1 fills all eight, 5.1 its six; without the fix two. Turning on the spot to the right, the sounds pass centre, left, side left, back left, back right, side right, right, and the other way round to the left. That channel 4 is a side: it shares its sound with front left (correlation 0.64; channel 6: 0.10). Stereo does not go through the fix. services_tests 22,997 checks, 0 failures.
- **Not tested**: listening on real surround speakers; that needs the player who reported it.
- In the installed copy (before: `build/snapshots/install-before-surround`). In K2XPC 1.0.3.

## Fixed: the crash at the mounted gun of Corinth River, "opcode 35" (21 December 2026; GitHub issue 6)

- **Reported** for an Asian and a USA copy as a missing fragment program opcode, BEMLUM. **It is neither a missing opcode nor a matter of the region**: the 3,629 programs of the USA and the European disc are the same and none has it; the files of that section and their update patches are the same too. Reproduced with the European copy (Verdran Overlook West, the building that falls apart in front of the gun), each time with other words in the message.
- **Cause**: the engine builds a frame in blocks of 256 KB, commands from the front, its patched copies of fragment programs from the back. When a job goes on to a new block it does not copy a program again whose copy is in the old one, and the label at the start of the new block (E0010480) gives the old one back. On the console the chip has read ahead by the time a label is written. Here the queue can stand at that place waiting for the job; another job (a later pass of the same frame) fills the old block meanwhile, and the first draw of the new block finds something else in place of its program. Seen in about a third of the uncapped runs, less often at 120 fps.
- **Second effect**: the damaged program was written to pipelines.bin, so that the game stopped at every start until the shader cache was cleared.
- **Fix** (`fprog_get` in pipeline.cpp): what each address held at its last use is kept (which program, and its patched constants), and a draw that finds no program there uses that. Memory that holds none of the game's programs is no longer translated or remembered, unless it comes back unchanged in four frames; such entries of old lists are dropped when they are read.
- **Tested**: 9 uncapped runs at the gun: 3 draws got their kept copy, none was left out, no stop. Seven recordings with every repeated program taken from the kept copies (`KZ_TEST_KEPT=1`): all pictures the same. rsx_tests 291 checks, 0 failures. 6.37 us per draw before and after. A list with a damaged entry: left out at the first start, clean at the second.
- **Not tested**: a run with the USA copy itself, and whether other data of an old block (a light probe texture) can be lost in the same way; it would show on one object for one frame.
- In the installed copy (before: `build/snapshots/install-before-program-fix`). In K2XPC 1.0.3.

## Fixed: muzzle flashes were seen for one frame, not for 1/30 s (21 December 2026)

- **What it was**: above 30 fps the flash of a shot was drawn in one frame only (8.3 ms at 120), and the rest of the shot was the even glow of the fire light; aiming with the ISA rifle, that glow over the whole sight looked like a flash that sits too high. At 30 fps the picture is the PS3's (flash.mp4, 571 to 772 s).
- **Cause**: a shot restarts the weapon's particle effect (FireParticles, FirstPersonFireParticles, FirstPersonZoomedFireParticles; sub_001F8710 -> sub_001F6E98 -> sub_004DCD38). The layers that are the flash live 0.01 to 0.03 s. Each particle is drawn once at the age 0; on the console the next step is 1/30 s later, so it was seen for 1/30 s whatever its life. (Earlier guesses here, the MuzzleFlash mesh and a byte at +B3 of the drawables, were wrong: the first is never drawn for these weapons, the second is the visibility.)
- **Fix**: `game_fixes.cpp` hooks `sub_004DCD38`: a layer that lives less than 1/30 s gets 0.0285 s, with the size and colour of its age 0. It works on the effect, not on a weapon, so it holds for every weapon whose flash is made this way, enemies' too. `KZ_FLASH_HOLD=0` turns it off, `KZ_FLASH_LOG=1` lists the layers. The layout of a particle resource is in the comment there.
- **Checked** at 720p. ISA rifle aimed, Corinth River: the arms are seen for one frame at 30 fps, two at 60, four at 120. Added brightness in 8 bands, top to bottom: PS3 31 39 51 70 87 100 105 86; 120 fps 47 53 63 85 103 114 118 95; arms centred at 0.64 of the height (PS3 0.64 to 0.69). Light machine gun (mission 7, section 2) from the hip at 120 fps: four frames a shot, with `KZ_FLASH_HOLD=0` one.
- **Not the same as the PS3**: within the 1/30 s the arms fly outwards a little; there they stand still. Their speed cannot be taken away: they are drawn out along it (tried: they became blobs).
- **Not tried**: the other weapons one by one, the tank and the exoskeleton, frame rates above 120.
- In the installed copy (before: `build/snapshots/install-before-muzzle-flash`), which played Corinth River at 120 fps with it; the whole build from the EBOOT ran through (61 s). In K2XPC 1.0.3.

## Checked: are sounds missing? Not in stereo; with 5.1 and 7.1 before 1.0.3, yes (21 December 2026; GitHub issue 23)

- **Reported**: many sounds missing, most of all voices and reloading, voices muted or far away. The report does not say which speakers.
- **Stereo against the PS3 recording** (KILLZONE2_PS3.mp4, 246 to 299 s, the first scene, unskipped, at 30 fps and uncapped): lined up by correlation, up to 0.95. No moment where the PS3 has a sound the port lacks (24 bands, 50 ms); the port is 2.5 dB louder (median).
- **Reload of the ISA rifle** (its clicks found by correlation, against one shot): 7 dB below the shot in KILLZONE2_PS3.mp4, 8 dB in flash.mp4, 7 dB in the port in stereo. The same.
- **Surround**: voices ahead and the reload are in the centre channel only (front left 19 to 33 dB, front right 39 to 48 dB below it). With the mistake of issue 13 (`KZ_SURROUND_FIX=0`) that channel is silent: shots stay, the reload cannot be found any more. It depends on timing: two of three starts had it. This is what the report describes; fixed in 1.0.3.
- **Not known**: whether that player has 5.1 or 7.1 set. Only Corinth River was compared.

## Game build: says at once when data_ps3.psarc cannot be used (21 December 2026)

- A player's build stopped at "collecting the shaders" with `not a PSARC file` (folder `Compile error`): their data_ps3.psarc does not start with PSAR. `game_build.cpp` now looks at the file before anything else and says what is wrong: missing, empty, still encrypted, only zeros, or something else. In K2XPC 1.0.3.

## AMD RX 6600, second report: it is the depth, not the colour; AMD depth surfaces changed (20 December 2026)

- **The player ran 1.0.1** on the same driver (26.11.2; the log's `vulkan:` line has `view formats named`) and cleared the shader cache: the stripes and flashes are as before (folder `issues on rx 6600 2`, two more F9 recordings). So naming the view formats (below) was not it. It stays: it is what other programs do, and pictures are the same with it.
- **What is wrong, shown in their buffers**: 21D21A00, which the engine makes from the depth, holds one constant value (0x80, 0x00) in rows 2 and 3 of every 4 (rows 4 to 7 of every 8 of the 1080 rows) over 64 % of those rows, in runs that start every 8 pixels, everywhere but along the edges of things. On NVIDIA the same recording has that value in 2 % (the sky). So when the multisampled 32-bit depth is read as a texture, the card gives the lower half of each block of 8x8 pixels it holds packed one constant; blocks with an edge in them, which it holds unpacked, are right. The colours follow from that: the colour pass by distance (draw 1854) takes its row of the table from the depth, and in the wrong blocks the picture has the hue of the lit buffer times one factor (1.0 to 2.8), as that table gives for one fixed distance. The lit buffer itself is right (their dump against NVIDIA's: 1 to 2 % of pixels differ, in no pattern). The earlier reading below, that the colour pass's own writes were lost, was wrong: leaving rows out of that pass only looks alike.
- **When**: the depth becomes texels twice a frame, at the first light and after the forward draws (`convert util 2`, both of the whole picture). The lights use the first and are right; the second is the wrong one. Between them the depth surface is drawn to again (stencil by every light, depth by a few forward draws) and made readable again.
- **Change**: on AMD cards the 32-bit depth and stencil surfaces stay in `VK_IMAGE_LAYOUT_GENERAL` (`image_layout` in vk.h, `vk.depth_general`; `KZ_DEPTH_GENERAL=0` turns it off, `=1` on for other cards). In that layout an image must be readable at any time, so the driver has nothing to unpack when the depth becomes a texture. That the driver keeps the depth unpacked in that layout is what Vulkan's rules and the open AMD driver say, not something seen on the card. RENDERER.md.
- **Tested here** (RTX 3080, `KZ_DEPTH_GENERAL=1 KZ_VIEW_LISTS=1 KZ_D32=1`): 28 recordings at 720p to 1440p with 2, 4 and 8 samples: 0 validation errors, 224 pictures the same as without; rsx_tests 291 checks, 0 failures; Corinth Sands played live at 1080p with the player's settings. The log's `vulkan:` line ends in `depth kept readable` where it is on.
- **Not seen on an AMD card.** The player's driver is still 26.11.2; 26.12.1 showed none of this on the RX 6700 XT. This build is K2XPC 1.0.2.

## Launcher: CHOOSE FOLDER, and K2XPC Skip Launcher.exe (20 December 2026)

- **CHOOSE FOLDER**: the launcher looks in a folder the player picks instead of `UPDATE AND GAME DATA HERE` (`scan_folder` in k2xpc.cfg). K2XPC.md.
- **Fixed with it**: looking through a large folder (the whole project folder here) ended the launcher with 0xC0000409, a filesystem error thrown by a step of a directory iterator. Now unreadable folders are passed over, and an error while looking shows "No game found" and goes to the log.
- **K2XPC Skip Launcher.exe**: starts `K2XPC.exe --play`: the game at once when everything is ready, else the launcher with the reason.
- **Tested** off screen in a copy of the install whose chosen folder was the project folder: the game, 1.29 and 1.28 data found, "(chosen)" shown, all seven buttons on one row; PLAY loaded the game. The skip exe started the game with no launcher (stopped by its PID after 25 s); with an empty chosen folder it opened the launcher on "No game found", and nothing was written into that folder. The Windows folder picker itself was not driven by a test.

## AMD RX 6600, first report: dark stripes and flashes (20 December 2026; the cause given here was wrong, see the second report above)

- **What it was**: a player's RX 6600 (driver 26.11.2, with an Intel CPU), 1080p with the post effects at 1080p: dark stripes across things near the camera and flashes, from the first cut scene on. Not on an RX 6700 XT (driver 26.12.1), a ROG Ally or an RTX 3080. Their folder: `issues on rx 6600` (log, a video, two F9 recordings).
- **What the recordings show**: of every 8 rows of the picture, rows 4 to 7 are wrong in places, in pieces 8 pixels wide. The pieces hold the lit picture as it was before the engine's colour pass by distance, the pass that draws into the lit buffer as 2560x720 while it reads it (draw 1917 of the frame, fragment program FED13F69). Shown here by replaying the recording on the RTX 3080 with rows 4 to 7 of that pass left out: the same stripes in the same colours. Everything made from that buffer afterwards has them: the resolved picture, the picture for the post effects (219D5E00) and so the final one, where they show on near things because the pass changes those most. The depth read as texels (in 21D21A00) differs in the same rows.
- **Cause, as far as it can be known without the card**: for some blocks the card gives back what an image held before the last draw into it, when the image is read as a texture straight after. The commands are valid (0 validation errors), and the same recordings give the right picture on NVIDIA with either depth format. Ruled out here: which sample is taken when samples are read as texels (pushed both ways, and by rows: no stripes), and the 32-bit depth path (`KZ_D32=1`: right).
- **Change**: images that are also viewed as sRGB were made so that any format of their size may view them. AMD's driver then cannot let its texture units read a render target in the packed form it keeps it in, and unpacks it at every change from target to texture; old blocks are what that step can leave. On AMD cards such images now name their two formats (`VK_KHR_image_format_list`), as other programs' render targets do. The one other view the engine asks for, a colour surface read as two half floats, reads a copy in that format (`surface_alias`). `KZ_VIEW_LISTS=0` turns this off, `=1` turns it on for other cards. RENDERER.md.
- **Tested here** (RTX 3080, `KZ_VIEW_LISTS=1` and `KZ_D32=1`): 26 recordings at 720p to 1440p with 2, 4 and 8 samples: 0 validation errors, 316 pictures the same as without it; rsx_tests 291 checks, 0 failures; Corinth Sands played live at 1080p with the player's settings. The log's `vulkan:` line ends in `view formats named` where it is on.
- **Not seen on an AMD card**: none is here. Whether the stripes are gone on that RX 6600 has to come from the player. Their driver is the other thing to try: 26.12.1 showed none of this on the RX 6700 XT.
- This build is K2XPC 1.0.1. No shaders change: the launcher does not ask for PREPARE SHADERS.

## Keyboard: SWITCH GRENADE on Z (19 December 2026)

- The d-pad down switches between the frag and the Teslite grenade in the last fight; keyboard and mouse had no key for it. Now SWITCH GRENADE, Z by default, in all 16 languages (INPUT.md).
- Tested: Z presses the same engine action (53) as a scripted d-pad down, in play. Not played to the last fight here.

## Launcher: one folder for the game and both updates; MONITOR by default (19 December 2026)

- The game, update 1.29 and update 1.28's data go in `UPDATE AND GAME DATA HERE` next to K2XPC.exe, in folders of any name; the launcher finds them
  there and names what is missing (K2XPC.md, the launcher). No more choosing folders one by one. Folders chosen with earlier launchers still work.
- Tested off screen (`KZ_SDK_ROOT`, `KZ_LAUNCHER_SHOTS`) with links to the player's folders: an empty folder, the game alone, the game and one
  update holding both, 1.29 and 1.28 apart (put together, then BUILD GAME CODE), and the old k2xpc.cfg on the installed copy.
- First launch (no port_settings.txt): FRAME RATE MONITOR and CUTSCENE FRAME RATE UNLOCKED, instead of 60 and ORIGINAL. Players with settings
  keep theirs.

## Fixed: The Cruiser, Landing Bay cut scenes crashed above 30 fps (19 December 2026)

- **What it was**: the game stopped in the Landing Bay cut scenes of The Cruiser ("guest read of unmapped address", each time elsewhere; three of the player's logs). Reproduced from the player's checkpoint
  (`build/runs/cut.py`, `crashrate.sh`): about half of the runs at 2160p UNCAPPED with cut scenes at that rate, 1 of 6 at 60 fps, none of 4 at 30 fps.
- **Cause**: an animation job worked with the skeleton of the figure before it. The engine sends a figure's animation to an SPU as a command list (EDGE animation, job wws24). With the list it has the WWS job
  manager load the skeleton into a buffer of the job, and asks for that input to be kept for the next job (`sub_007A84E0` with r8 = 2, called by `sub_006C9C70`). The job manager keeps by address: it loads
  nothing when the job before on that SPU asked for the same address and size. But the address is that of a two-entry transfer list inside the command list (list+0x80), not of the skeleton it names, and the
  engine builds the list of a single figure in one fixed buffer per thread (`sub_00640118`). So the figures a thread works through one after the other all ask with the same address, whatever their skeleton
  (in the cut scene: 37 of 100 lists named another skeleton than the list before at that address). Whenever one SPU ran two of them in a row, the second was worked out with the skeleton of the first.
  One figure of the Landing Bay has 102 joints, the others 91. A figure after it got 102 joints and matrices written into a pose with room for 91: 704 bytes of matrices and 528 of joints over whatever the
  heap had put behind (objects of the animation network, the heap's own lists). The game stopped later and somewhere else, which is why every log named another place.
- **How it was found**: `tools/debug/free_trace.cpp` (KZ_FREE_TRACE=1, not built). Guard bytes behind every heap block showed that exactly the pose buffers were overrun; poses put at the end of pages with
  a page that cannot be written behind them (KZ_POSE_GUARD=1) stopped the game at the writer, wws24, sending 6,528 bytes (102 matrices) to a buffer of 5,824; its local store held the skeleton 35A91490
  (0x1B00 bytes, 102 joints) while its list named 300CF080 (0x1890, 91); the record of that SPU's transfers showed the job before loading 35A91490 and the job that stopped loading no skeleton at all.
- **Fix**: `runtime/src/game_fixes.cpp` hooks `sub_007A84E0` and has that one input not kept (r8 = 0, which the engine itself uses for the same kind of input in `sub_00528E58`), so every animation job loads
  the skeleton its list names: 6 KB more per job. `KZ_ANIM_SKELETON=0`: as the engine has it. The same fault with two skeletons of equal size gave a figure the wrong skeleton for a frame; that is gone too.
- **Proof**: the same runs (2160p UNCAPPED, cut scenes UNLOCKED, 100 s from the checkpoint). With the page behind the poses: 12 of 24 runs stopped at the writer before, 0 of 6 with the fix. Without
  any test code: 0 of 6 with the fix; with `KZ_ANIM_SKELETON=0` in the same build 1 of 4 stopped, in the character update as in the player's logs. 291 renderer checks and 230 text cases unchanged.
- **Not the cause** (all tried on the way): the field of view, our mouse and camera code, the number of SPUs, a listener freed while its list is gone through, a blend of poses of two skeletons (the "99" in
  the job's commands is the number of further values of a pose, not joints), and the engine's wait for a list's job (`sub_006CA020` waits only until a job is taken, but in 50,000 waits no job still ran).
- **Why above 30 fps**: the fault does not depend on the frame rate as such. Each frame has the same small chance (one SPU must run the jobs of two such figures back to back, the 102 joints before the
  91, and what is overwritten must matter), and a cut scene at 250 frames a second has eight times the frames of one at 30. The rates fit: about 1 of 2 runs UNCAPPED, 1 of 6 at 60, 0 of 4 at 30,
  where about 1 of 16 would be expected. So ORIGINAL only made it rare. Whether the console ever showed it is not known; which SPU takes a job is decided differently there.
- **Seen once, not explained**: in one of those test runs (tracing on, before the fix) the movie player's stream thread stopped instead ("movie sound: frame 4986: not an AC-3 frame", then a read of 40FE2F68). Not seen in the 16 runs since.
- **Not examined**: `sub_00549300` asks the job manager to keep an input of the same kind (a transfer list, buffer set 7) for another job. Whether that list can change under one address was not looked at.
- **CUTSCENE FRAME RATE stays**: ORIGINAL (the default) runs cut scenes, and 2 s after one ends, at the console's 30 frames a second whatever FRAME RATE says (`game_fps` in gcm.cpp; the game says it plays
  one by asking for its skip button and not for fire, `kbm_cut_scene`); UNLOCKED runs them at FRAME RATE and asks first, with the game's own popup, in 16 languages. The warning stays because only this
  cut scene was run at high rates; others were not tried.

## AMD RX 6700 XT: green backdrops, cause found and fixed here (18 December 2026)

- **What it was**: flat green shapes in the distance of Corinth Sands on an RX 6700 XT with driver 26.12.1 (8 recordings, at 1080p and 2160p), not on a ROG Ally or an RTX 3080. The textures on the card were right (texture check: 0 differ).
- **Cause**: the shape is a board drawn with a constant colour, (0.366, 0.345, 0.304). In the card's buffers it is (0, 88, 0): green right, red and blue 0. The translator rounded constants to half precision with `packHalf2x16` and `unpackHalf2x16`, two values at a time, and that driver's compiler works out the pack of two constants with the first one lost. The same recording replayed on NVIDIA, also with the AMD depth path, is right.
- **Fix**: the translator rounds constants itself and hands no driver a pack of constants (RENDERER.md). 74 of the game's 2,176 fragment programs had such a pair with a first value other than 0, so more than this backdrop was green ("green textures" of 17 December). Here: all 44 recorded pictures unchanged at 720p and 1080p, 291 renderer checks, 0 validation errors, the rounding equal to numpy's for 3.7 million values, a run of the game with 0 stalls after PREPARE SHADERS.
- **Not yet seen on that card**: the fix follows from its recordings; no AMD card of that kind is here. After the update the launcher asks for PREPARE SHADERS once, on every PC.

## Fixed: striped buildings in the sky, Cableway Rooftops (17 December 2026)

- **What it was**: pale vertical stripes of buildings in the smoky sky (F9 recordings 032859 to 032919; the PS3 at 48:06 of the reference video shows plain smoke). Not the post effects: they matched the SPU code to one step, and the stripes were already in the picture the post effects start from.
- **Cause**: the game never clears its G-buffer colour. Its sky draw writes targets 1 to 3 and leaves target 0, the albedo, to the hardware, which writes 0 there. The renderer left that target alone, so sky pixels kept old albedo, and the stencil pass that keeps the sky out of the lights (albedo alpha <= 0.004) let them through: the lights lit an old picture of the skyline.
- **Fix**: every enabled colour target gets the program's output register, 0 when the program never writes it (`KZ_FP_EVERY_OUTPUT=0`: as before). A replay with the live albedo put back (`rsxreplay --seed`) shows the stripes before the fix and none after; all 44 recorded pictures are unchanged, and 0 validation errors. Only the sky program is concerned in 52 recordings; the shipped pipeline list is adjusted when it is read (0 stalls in a test at that place).
- Not yet seen by the player in the game.

## Flicker on a floor: the game's own boards (17 December 2026)
Eight F9 recordings (2160p, MSAA ORIGINAL; now `bug_reports/bug_20261217_015325` and `_015328`): two boards on the floor of the same mesh (132 vertices, the same programs, draws 3011 and 3013 of a frame) cross
at exactly the same height. Where they overlap their depth is equal to the last of its 24 bits, and the game draws with LESS_OR_EQUAL, so the rounding of each board's plane decides each sample, and the sway of the view
changes it from frame to frame. No polygon offset is involved (5 draws of the frame use one, all later). The replay shows the same, every time. At 720p it is there as faint stripes, at 2160p as patches: more samples fall
in the strip where it is undecided. Not changed: any rule that let the later board win would change every surface that the game draws twice on purpose. The user played the spot on a real PS3 (17 December 2026): the same flicker. As on the console, so it stays.
The pulsing white of a dropped weapon in the same pictures is the game's sign that it can be picked up.
- Replays of two of the eight (015323, 015326) show the floor green; the old renderer (`build/ref`) replays them the same, and the pictures the game wrote are right. A limit of those recordings, not seen in play.

## AMD cards: stutter fixed, green textures open (17 December 2026)
A player's PC (RX 6700 XT, 5800X3D, build of 16 December) stuttered and showed green textures; a ROG Ally (Z1 Extreme) did not. From its log and caches:
- **Stutter, fixed**: the shipped pipeline list was made on an NVIDIA card, with D24S8 depth. AMD has no such format and draws with D32S8, so nearly every pipeline prepared at the first launch was for the wrong format: 747 were compiled
  again while the game was played, 412 of them with a draw waiting (7.6 s in seven minutes, 45 to 100 ms each time). 733 of the 747 were in the list but for the format, 13 more but for how the lights read the depth. `for_card`
  in pipeline.cpp now translates the list. Measured here with KZ_D32=1 KZ_SLOW_PIPELINES=30: mission 1 181 -> 0 stalls, mission 2 153 -> 25.
- **The list is complete now**: every mission section was played once (59 runs): 4,534 pipelines instead of 2,414. This helps every card: sections had up to 59 stalls on a first visit. From a fresh package: 0, 0 and 1 stalls in three places.
- **Green textures, cause not known**. Ruled out with the AMD depth path here: pictures of 20 recordings equal (a few pixels by a little); 0 validation errors, also with the checks of shader reads (VK_LAYER_SYNCVAL_SHADER_ACCESSES_HEURISTIC=1);
  25 million put-off copies, none of a game texture wrong. Suspected, not shown: the card reads multisampled surfaces through compression data that RDNA3 and NVIDIA do not have; the driver (2.0.320 to 2.0.383); the card itself.
  The 2,171 pipelines made for a format the card does not support are gone, which may or may not have to do with it. F9 now works in the shipped version and will tell (RENDERER.md, KZ_BUGS): **waiting for a recording from that PC**.
  With it: compare `bug_*.bmp` and the surfaces with `KZ_D32=1 rsxreplay FILE --shot X --surfaces`, and look for "texture check" in k2xpc.log. KZ_MS_READ=0 makes the lights read converted surfaces.
- **Crash at the start of a mission, fixed** (found on the way, 2 of 2 in mission 4): "post effects: 219D5E00 is gone", since POST PROCESSING resolutions exist. post_run waited for the card to make its buffer larger, and a copy to the guest that
  ended meanwhile took the picture away. 12 of 12 starts are fine now.
- Frames of films are copied at once (one of 4,468 copies had been overwritten before it was read).

## Languages (16 December 2026)
- LANGUAGE in PC SETTINGS: 16 languages, changed at once and kept. Our menus, values, key names, hints and the film's menu are in all of them. LANGUAGES.md.
- A hint that is up while the player changes from keyboard to an Xbox controller keeps its pictures (it was blank before).
- Not checked: native speakers have not read the translations. The launcher is English only.

## A faster first launch, and THREADS in the launcher (16 December 2026)
- The player chooses how many threads build the game (AUTO or a number); every stage follows it. 78.5 s -> 51.5 s with AUTO here, 97 s -> 67 s with 8 threads. K2XPC.md, "THREADS".
- The PPU recompiler runs on all threads (19.5 s -> 3.4 s), the SPU one too (13.4 s -> 3.3 s), the PPU files share a precompiled header, and the pipelines use every thread instead of 7.
- Checked: both recompilers write the same files as before at 1, 4, 8 and 16 threads; the module is the same but for its time stamp; PPU suite 303,800 cases. Not checked: real 4- or 8-thread PCs (measured by limiting the threads here).

## More frame rates and an FPS counter (15 December 2026, night)
- FRAME RATE: 30, **45**, 60, **75**, **90**, 120, MONITOR, HALF MONITOR, **UNCAPPED** (docs/PC_SETTINGS.md). UNCAPPED shows frames at once (may tear): 1440p Corinth Sands 203 to 205 fps in a window, 221 windowless.
- **FPS COUNTER** in GRAPHICS: OFF, FPS, DETAILED (1 % low, longest frame, a bar per frame), top right, drawn in the style of the menus over the picture, not into it.
- Checked: each rate measured, the counter in a real window by screen captures, both menus, all suites, 28 recorded frames unchanged. Not checked: monitors other than this 144 Hz one (75 and 90 on a 75/90 Hz monitor follow it, by the same code as 60 and 120).

## MSAA, post-processing resolution and effect switches (16 December 2026)
GRAPHICS has MSAA (ORIGINAL, OFF, 2X, 4X, 8X), and a new page POST PROCESSING has the resolution of the post effects (ORIGINAL 640x360 up to the picture's own) and a switch for each of seven effects. RENDERER.md, POST.md, PC_SETTINGS.md.
RTX 3080, Corinth Sands, no limit:

| | fps at 2160p | fps at 1440p |
|---|---|---|
| everything ORIGINAL | 205 | 241 |
| MSAA 2X | 207 | |
| MSAA 4X | 152 | 227 |
| MSAA 8X | 95 | 181 |
| post effects 1280x720 / 1920x1080 | 194 / 169 | |
| post effects 2560x1440 / 3840x2160 | 150 / 103 | |

With everything on ORIGINAL the pictures of 20 recordings at 720p and 1440p are the same as before, and the effects agree with the console's jobs (`KZ_POST_CHECK`, 19,500 frames). Only tested on one NVIDIA card; on a card without
D24 depth (AMD) the lights take the two main samples at 4X and 8X, not each pair. Backup of the program before: `build/snapshots/K2XPC.before-gfx-options.exe`.
- **Open: one stop, not explained.** "guest read of unmapped address 00000040" in the main thread, once, in the first run of mission 4 section 0 with MSAA 4X and effects at 1440 (1 of 17 runs; the version before 0 of 14). The
  engine's 6B1360 (in 6B0FA8) calls an object from a list (+536, +532 entries) whose memory is already cleared. It came in a run that compiled many pipelines; six runs each with an empty cache did not repeat it.

## Post effects on the GPU, and less GPU overhead (15 December 2026, evening)
`tools/bench/sands.py` (Corinth Sands, no limit), installed program before and after, RTX 3080 and i7-13700KF:

| | before | now | GPU time per frame |
|---|---|---|---|
| 1080p | 164.6 fps, 1 % low 114 | 206 to 208, 128 to 135 | 3.3 -> 2.3 ms |
| 1440p | 160.1, 102 | 204 to 209, 131 to 136 | 4.7 -> 3.0 ms |
| 2160p | 129.8, 83 | 197, 122 to 127 | 8.1 -> 4.5 to 4.8 ms |

- **Motion blur, depth of field, bloom, lens reflections, vignette and grain weight are compute shaders** (docs/POST.md): 414 SPU jobs and 14 ms of processor time per frame less, 0.12 ms of GPU time more. Compared with the
  SPU programs stage by stage (100 recorded frames) and frame by frame in the running game (nine missions, some 130,000 frames, with turning, aiming, firing, grenades, dying): 0.04 to 0.3 % of the values differ by
  1 of 255. More than that only where the engine changed its eye adaptation while the SPUs were working (cut scenes, 2 to 4 of 255), and in a handful of frames some 100 of 921,600 values by up to 34, whose cause is not
  known; recorded stages of the same mission are exact.
- **The lights read the multisampled G-buffer and depth themselves**, a surface is not converted again for channels nobody changed, and shared memory moves straight from image to image (RENDERER.md): 4K 133 -> 192 fps. 28 recorded frames
  (seven from F9, seven missions) are identical to the old renderer's, pixel by pixel, at 2160p and 1080p; 0 validation errors.
- All three resolutions now run at about the same speed: the processor is the limit on this machine again. Not measured: other graphics cards. Not checked: the rest of the campaign, Warzone.
- Backup of the program before: `build/snapshots/install-before-gpu-post`.

- **Controller aiming in REDUCED fixed** (15 December): it turned 2.5 times too fast while aiming and at full speed at once. The sights' factor was not found on 1.29; now it slows the controller,
  and its speed rises as in the game (docs/INPUT.md). Mouse unchanged. Measured against ORIGINAL in Corinth Sands; not felt with a real controller here.

## 15 December 2026, afternoon
- **PORT OPTIONS is now PC SETTINGS.** New: DISPLAY MODE (WINDOWED, BORDERLESS, FULLSCREEN) at the top of GRAPHICS, and a CONTROLLER page with VIBRATION (ON/OFF) and INPUT DELAY (moved there from GRAPHICS),
  in the main menu and in the pause menu's OPTIONS. docs/PC_SETTINGS.md. Checked windowless (both menus, saving) and in a real window (all three modes switched live, 120 fps). Not checked: a controller's
  motors with VIBRATION OFF (no controller here), and whether the driver really gives the monitor to the game in FULLSCREEN (it says it can).
- The start scripts no longer force fullscreen; DISPLAY MODE decides (borderless until changed).
- Cleared out 216 GB of old test output (`build/runs`), and leftover experiment builds and old source backups (`build`): the folder went from 222 GB to 6 GB. Kept: saves, benchmark saves, scripts,
  the current builds, the last backups.

## Fixed: draws lost after some playing time (15 December, night)
After about nine loads (checkpoints, restarts, new sections) the ground under a window turned white with stripes, and the log filled with "draw left out ... unmapped IO offset 7FFxxxxx". The game frees its
mapping of main memory for the GPU (cellGcmUnmapEaIoAddress) before it maps the same 54 MB again at every load; ours freed only the first megabyte. The 512 MB of IO space filled up, the next
mapping failed, and the game's own address conversion (it reads the table from cellGcmGetOffsetTable, also on the SPUs) gave FFFxxxxx for everything there. Mappings are now undone as a whole
(gcm.cpp, `map_runs`). Old since the beginning; "seen once, seconds after RESTART SECTION" in RENDERER.md was the same. `KZ_IOWATCH=1` logs every change of the table.
The deferred copies of the evening (`KZ_CHORES`) were switched off first on suspicion; they were not the cause. They bring nothing measurable (720p 235 fps on against 234 off, 4+4 cores 164 both) and are on again for the player to test; `KZ_CHORES=0` turns them off.

## Processor, 15 December 2026 (evening): the CPU side after the post effects went to the GPU
Corinth Sands (`tools/bench/sands.py`, FPS=-1), installed program. The benchmark varies by about 2 % from run to run.

| | before | now |
|---|---|---|
| 720p | 221 to 224 fps, 1 % low 127 | 245, 1 % low 155 |
| 1440p | 223, 1 % low 124 | 234, 1 % low 146 |
| 2160p | 197, 1 % low 122 to 127 (with the 240 limit) | 208, 1 % low 146 (no limit) |
| 4 fast + 4 slow cores (KZ_AFFINITY=F0F), 720p | 148 to 151, 1 % low 73 | 164, 1 % low 85 |
| 4 fast cores (KZ_AFFINITY=F), 720p | 94, 1 % low 43 | 104 to 108, 1 % low 56 to 62 |

A real processor with 4 cores and 8 threads was not available; the two last rows frame it. The quiet part of the scene runs at 334, the heaviest at 205.
- **Registers of the main game code in host variables** (`tools/ppurecomp/regs.cpp`): main thread 2.78 -> 2.46 ms per frame. Every PPU register used to live in memory. Now functions exchange only arguments, results and the stack
  pointer. That all 49,451 functions restore what the calling convention says is proven at generation, none is left out. `KZ_PPU_POISON=1 ppurecomp` fills what nobody should read with nonsense: plays the benchmark and
  missions 2, 3 and 7. `KZ_PPU_ODD=1` lists what cannot be proven, `KZ_PPU_PLAIN=1` gives the old code.
- **Float checks of SPU code** (`tools/spurecomp/floatrun.py`): a run looks at the few numbers from which the size of all others follows, with one instruction instead of two per result. Skinning and ray casts 11 to 13 % faster.
  The self-checking build (`--verify`) found no difference in the benchmark. Jump tables instead of searches, no gather instruction (slow on Intel's 6th to 11th generation).
- **Drawing thread**: textures are remembered by their own pages and images (a recycled light probe made it forget all of them once per frame), light probes reordered in one pass, vertex and texture copies done by the recorder
  shader programs compared only after new commands. Handing vertex and texture copies to the recorder (`chores` in vk.cpp) is **off** since the same evening (`KZ_CHORES=1` turns it on): the engine may reuse memory once the queue has read past a draw, without a label, and a late copy probably made the water at a window disappear for a while (your F9 recording `bug_20261215_215348`). The gain was not measurable.
- **Threads**: drawing thread and engine tasks run at high priority; 4 SPUs on up to 5 logical processors, 5 on 6 and 7, 6 from 8 on. Decisions use the processors the game may use (`cpus.h`); `KZ_AFFINITY=mask` and `KZ_CPUS=n` simulate others.
- What limits now: one chain per frame, main thread 1.9 ms -> elf13 0.7 -> elf08 1.3 -> elf09/elf06 0.4. More workers do not shorten it.
- Tried without gain, taken out: idle workers helping with the other group's jobs; a cache of index lists; SPU numbers in integer registers over the whole program; storing SPU numbers without the 16 bytes around them.
- Tools: `lines.py`, `hotasm.py`, `mix.py` (hot lines, hot machine code, kinds of instructions), `KZ_TIMELINE=path` with sands.py records the measured part.

## Speed, 15 December 2026 (benchmark: `tools/bench/sands.py`, Corinth Sands, no limit)
| | before | now |
|---|---|---|
| 1080p | 135.5 fps, 1 % low 79 | 167.3, 113 |
| 1440p | 133.6, 85 | 160 to 163, 102 to 106 |
| 2160p | 111.8, 76 | 132.1, 81 |

The processor is an i7-13700KF with hyper-threading off: 16 logical processors, 8 fast and 8 slow cores (not 24 threads, as noted before). Three loops overlap and were each about as long as the frame:
the engine's (main thread, then the tasks that write the drawing commands, then the main thread again), the drawing thread with the GPU behind it, and the post effects (jobs, picture, jobs). Tools: `KZ_TIMELINE`
with `tools/bench/{chart,tl,seq,chain,cyc}.py`; `KZ_MAIN_STACKS` + `mainstacks.py`; `KZ_SPU_STACKS` + `spustacks.py`; `KZ_GPU_PASSES`.
- **SPU registers across calls** (`tools/spurecomp/regflow.py`, docs/SPU.md): 139 -> 155 fps. Up to a third of the time of the branchy programs went into storing and reloading all registers at each call.
- **Main thread waits** exactly (`game_sleep`): +3.5 %. Windows' timers ended its waits for jobs and GPU 0.3 to 1.5 ms late.
- **Depth is not converted again when only the stencil changed**: 155 -> 162 fps, GPU 5.0 -> 4.1 ms per frame. **Uploads no longer stop the GPU** at the start of every batch: 3.9 ms.
- **Frame label released early** (state.cpp, "Labels that only say ..."): +2 %. Plain DMA inside the game module, runtime built with counts (`KZ_PGO_RT`): +1 % each.
- **Flashing screen edges fixed** (seen since 14 December): for single frames the darkening at the sides and corners was missing. The end of a frame that is set aside ran with the next frame's
  conditional rendering still on, so the GPU left out its last draws whenever an object of the next frame was hidden. That switch is now exchanged with the rest of the state. Found with your F9 recordings
  and a detector (`KZ_DBG_FLASH` was temporary): 9 flashes in a benchmark run before, none in three runs after.
- **Hitch of 50 to 100 ms in quick turns** gone: light probes ran out of recycled images (`reclaim`, texture.cpp).
- **Stop fixed**: "guest read of unmapped address 3F000000" when a grenade is in the hand, with keyboard and mouse (`sights`, kbm.cpp). It is the stop of 14 December below, whose cause was not known then.
- Checked: all suites; 30 recorded 1440p frames of three missions, old renderer against new, every pixel the same; a build that poisons dead registers played Corinth Sands, a skirmish map and missions 3, 5, 7 and 9
  (counted from 1) without a report. Not checked: the rest of the campaign, other processors and graphics cards.
- Tried without gain, not kept: counts for the game code; more or separate workers; workers on standby; threads tied to the fast cores; drawing the next picture before the post effects are done (the GPU works in order,
  so the end of the old frame then came later).
- Next was: the post effects as compute shaders. Done, see above.


## Keyboard and mouse (14 December 2026)
- **Stop fixed (14 December)**: "guest read of unmapped address 3F000000" in the main thread, minutes into a mission. The hook on the soldier's look (sub_16E620, kbm.cpp) asked the weapon in
  hand for its sights before the engine's own code ran, in every state; the engine asks only on the way that reads the look input. In another state the object held was no weapon and its
  table entry held 0.5. Now the hook asks after the engine did in the same tick, and every pointer and table entry is checked before a call. Not reproduced; the state that caused it is not known.
- Main menu: the graphics list's numbers collided with the key list once it had more rows; it is numbered after everything else now.
- **Pause menu > OPTIONS > MOUSE AND KEYBOARD**: the same page as in the main menu (sensitivity, invert, aim, sprint, crouch, every binding); checked in Corinth Sands, CROUCH set there was saved.
- **Movies pause** (START / Esc, menu with SKIP; X no longer skips) and **INPUT DELAY: REDUCED** (controller view 19 ms instead of 70 ms): INPUT.md. The benchmark scripts skip the intro with START, X.
- Native keyboard and mouse: movement, all on-foot actions, raw mouse aiming that moves the view in every drawn frame, sniper zoom on the wheel, valves and charges by holding both mouse buttons and circling the mouse or moving it left and right, menu cursor, key caps in prompts, and PC SETTINGS > MOUSE AND KEYBOARD. See INPUT.md.
- Checked in the game: aiming (exact at 30 and 120 fps), weapons 1/2/3, grenade, knife, melee, crouch, sprint, objectives, direction, pause, scope 2X/5X, main and pause menu by mouse, rebinding and saving. Corinth Sands 119.2 fps at 1080p/120.
- Not tried in the game: arming a charge with the mouse, mounted guns, tank, anti-air gun.
- All 52 campaign sections were loaded once and played for about 25 s (`KZ_TEST_UNLOCK=1`): 49 were fine. Maelstra Barrens, sections 2 and 3 (exoskeleton), stopped while loading until 14 Dec 2026; both were then played for about half a minute with mouse and keyboard: walking, gun, rocket, taking damage, one objective reached. The cause is in SPURS.md, "The sixth SPU". The Cruiser, section 1 stopped once with a read of 3F260295 at 0069A014 and not again in a second run; the cause is not known.
- The list of prepared pipelines (`userdata/gpu/pipelines.bin`) was damaged when several games ran at once, which then stopped every start. Entries now carry a checksum, one game writes, damaged ones are left out.
- Going to WARZONE loads the main menu from unpacked pages in the archive; these now get the additions too.

## Verified by running
- All reachable PPU code in v1.00 recompiles: 2,909,992 instructions, 49,507 functions, 237 of 237 jump tables.
  The single untranslated word (0x7205C) is a trap behind the engine's own context switch, which does not continue there.
- The engine's cooperative threads run on host stacks of their own (fiber.cpp). Saves, audio, movies, trophies: `tests/services/run.sh`, 23,000 checks, 0 failures.
- Instruction semantics: `tests/ppu/run.sh` compares all 270 instruction forms the game uses with an independent model.
  304,036 cases with a new seed, 0 failures. It found and fixed seven floating-point bugs.
- `setjmp`/`longjmp` work across native stacks: `tests/longjmp/run.sh`, 100,000 round trips through the game's own routines.
- SPU code: 58 programs recompile and link. `tools/spurecomp/tests/run_tests.ps1`: 55,107 checks, 0 failures.
- SPU threads and SPURS scheduling: `tests/spurs/run.sh`, 4,105 checks, 0 failures, including 600,000 jobs through the game's own job manager
  and 1,440 zlib streams through its decompression task. See SPURS.md.
- Boot with the null renderer (`KZ_GPU=null`, which answers GPU pixel counts with a fixed number): language menu, saving the profile, intro movie with
  sound to its end, main menu with music at 30 fps and 274 draw calls, offline answer to the online mode, loading a checkpoint, and then the first level with
  600 to 2,300 draw calls per frame, built by the SPU rendering tasks; particle, animation, skinning, light probe, AI, Havok and sound jobs run. 6 of 6
  loads succeeded, the longest stay was about a minute, without input. Repeated separately from a fresh profile: level reached, checkpoint written. Quitting shuts the engine down in order. SERVICES.md.
- PS4 controller (DualShock 4, USB): found, calibrated and read; lying flat it gives x 514, y 400, z 486 against the PS3's ideal 512, 399, 512.
  `tests/pad/run.sh`: 34 checks, 0 failures; `tests/pad/run.sh live` shows the connected pad.
- The engine's own sensor history (0xF5E068 + 4 + 0x2BC, four rings of 128) holds exactly the values the PS4 pad sends. The engine averages the
  last 5 and scales them by 1/511.5 - 1 (0xAFC370).

- Renderer (RENDERER.md): 32 frames of the opening cutscene matched to KILLZONE2_PS3.mp4 have mean RGB within 7 % of the recording, most within 4 %; the red
  tint on characters is gone. Gameplay frames from the beach and the lift match views in the recording closely (compared by eye).
- Speed, RTX 3080 and i7-13700KF at 1280x720: 30.0 fps, the engine's own cap, through the ship, the beach and the floodgate building. The whole game uses about
  1.5 cores. It ran at 19 to 28 fps before `sleep_us` (runtime.cpp) and `lines_written` (spu.cpp): the physics code polls with sleeps of 1 us, which Windows
  stretched to 1 to 2 ms, and SPUs sleeping on a line were not woken by DMA. Measure with `KZ_PROFILE` (profile.cpp).
- Played by hand with a DualShock 4 from the beach landing past the floodgate valve, about 12 minutes in two runs, no crash. The valve was turned with the sensors; the user confirmed that it turns the same way as the controller.
- The allocator crashes at level start (writes to 00000008, 3F800008) all date from before the 16-byte conditional store. 18 of 18 stress runs passed since.
- Sound plug-ins: the mixer (wws27) loads effect and decoder modules next to itself; the scheduler finds them by their C0DEC0DE header (`find_plugin`).

- Fixed 2026-12-14 after the user's reports: the pause screen (an older surface overwrote newer texels in shared memory, `surface_prepare`) and dark speckles on lit
  floors (0 / sqrt(0) must be 0; the shipped programs write square roots as x / sqrt(x) 4,946 times). Both seen correct: the pause screen in the running game,
  the floor in a replayed frame. No regression test for the first one yet.
- Fixed 2026-12-14, second round:
  - Glows through walls: a pixel count went on growing after the game had read it. Tested (`primitives`) and seen in a replayed capture; not yet looked at in play.
  - Washed-out movies: a 32-bit shader output without blending must not be encoded to sRGB (inferred, RENDERER.md). 77 frames of the intro differ from the PS3
    recording by 1.6 of 255 on average. The same mistake turned the held black picture grey while the next section loads after a skipped scene: its pixel values
    are exactly those of black encoded once more. That moment has not been replayed with the fix.
  - Crash "the renderer touched 2199C120": data in the same memory page as a surface. Two silent cases of stale reads had the same cause. Three tests (`shared memory`).
    Six games wandering for four minutes each ran without it; before the fix one of them met the condition.
- Subtitles stay for five seconds whatever happens, on the PS3 too; after a skipped scene they run on into the next section. Taken to be original behaviour.

- **PC SETTINGS > GRAPHICS in the main menu**: 1080p, 1440p, 2160p and 30, 60, 120 fps or the monitor's refresh (or half of it; frames follow a fixed refresh, keep to an even timer on a variable one), QUIT TO DESKTOP in the main and pause menus, switched while the game runs and kept in `userdata/port_settings.txt` (PC_SETTINGS.md).
  Walked through with a simulated pad, also in a window with validation on.
  - Game speed: the first cutscene takes the same time as on the PS3 at every setting (1.005, 0.998 and 0.999 at 30, 60 and 120 fps). The same pad input moves and turns the player alike.
  - Resolution: recorded frames at 1080p, 1440p and 2160p, reduced to 720p, differ from the 720p picture by 1 to 5 of 255 on average, with no shift in brightness (at most 0.4).
  - **Corinth Sands as benchmark** (`build/runs/bench.sh`, the first beach with fixed input, 42 s; i7-13700KF with 16 threads, RTX 3080), longest frame in brackets: 1080p/120: 119.2 fps (11 ms),
    in a fullscreen window 118.7 (13 ms); 1440p/120: 118.5 (11 ms); 2160p/120: 95.7 (15 ms); 1080p and 2160p/60: 59.9 (19 ms). Without a limit 125 fps at 1080p. It began at 88 with 3% of the frames over 16.7 ms.
    Walking through other places at 1080p/120 stayed at 119.9. What was done: SPURS.md, SPU.md (float runs), RENDERER.md (speed).
  - **1440p, 14 December 2026** (`tools/bench/ov.sh` without a limit, `bench.sh` with it): the end of each frame is now set aside so that the queue and the GPU begin the next one while the post
    effects finish (RENDERER.md, "Speed"), indices are read with AVX2, and the slow float path is cheaper (SPU.md). Without a limit 120.4 -> 126 to 128 fps (median 8.25 -> 7.8 ms, 99% 10.0 ms);
    2160p 95.6 -> 108.7. With the 120 limit 119.0 fps as before, 1% of frames over 10 ms, the longest 12 to 35 ms: the frames start on the 120 Hz tick and the flips follow 1 ms earlier or later.
    That is not yet a steady 120 with room to spare. Checked: test suites (rsx, spurs, services, pad, SPU with `--steps`), pictures with and without, missions 3, 8 (exoskeleton) loaded and played at 2160p.
  - Three games of random play for 200 s each, at 2160p/60, 1440p/120 and 1080p/120, ran without an error.

## Not working
- 2160p at 120 fps: 96 fps on the first beach (RTX 3080); the GPU is the limit there.
- Behaviour above 30 fps was only compared for speed (below), not for physics, AI and scripts in detail.
- Everything after the floodgate of the first mission is untried. An unsupported GPU command or import stops the program with its name.
- One frame-long black cut in the launch bay scene (flip 3900 of run b5) has not been compared with the recording.
- 20 imports without a caller are missing. Online services answer "offline" (SERVICES.md).

## Known gaps
- VSCR[NJ] (flush denormals in vector code) is assumed 0; the console's default is not verified.
- Estimate instructions, PPU and SPU, differ from the Cell's own lookup tables in the last bits.
- Atomicity between PPU and SPU has four small documented races, all from plain stores not being tracked (SPURS.md).
- The console's system fonts are not on the disc. Windows fonts stand in (runtime/src/font.cpp); the engine appears to use them only for characters
  its own fonts lack, and each such character is logged.
- Thread priorities are recorded, not applied.
- System settings (language, region) are fixed values in runtime/src/system.cpp.
- Keyboard and mouse are not supported. DualSense (PS5) pads are not read natively.
- Motion over Bluetooth is written, but only USB was tested.
- Xbox-style pads have no sensors: holding both shoulder buttons makes the left stick tilt the controller.

## Speed on 1.29 toward 200 fps at 1440p (2026-12-15)
- Benchmark: `H=1440 FPS=240 tools/bench/bench.sh NAME` (intro paused and skipped at 27 s; the play window is the last 44 s). Baseline
  126 fps, median 7.9 ms, 99% 10.3 ms. The GPU takes 4.5 ms per frame there: the CPU side is the limit.
- Timeline (KZ_TIMELINE=15711 KZ_TIMELINE_FRAMES=60, tools/bench/stages.py): the main thread runs 2.9 ms before it starts the frame's
  SPU jobs, the jobs then take 4.2 ms, 0.7 ms to the flip. Jobs: 31.7 ms of work per frame on 12 workers (wws04 6.1, wws20 4.5,
  wws01 4.5, wws05 4.2, wws02 3.3, wws19 3.2 ms); the workers run about half the time and wait the rest (job chains).
- Sampling profiler: KZ_SAMPLE=FROM,SECONDS[,FILE] (runtime/src/sampler.cpp), tools/bench/prof.py FILE [TOP [THREAD]]. Code without
  a source line is shown as "(no line) near X": the nearest symbol is often wrong (it named texture and timing loops after a sort).
  KZ_ICF=-OPT:NOICF (CMake) keeps functions apart for profiles.
- The gpu queue thread looks 93% busy but spins on purpose while it waits for jobs (gcm.cpp queue_pause, up to 6 ms, reading the
  clock each turn). Texture and surface conversions cost only 0.35 ms per frame (KZ_CONV_LOG=1 lists them every 600 frames).
- Tried and dropped: workers spinning longer before they sleep (KZ_SPINS 2000: 124, 20000: 116 fps); fewer task workers (0: 109,
  2: 66, 4: 113); 8 task workers (the game stalls in loading: its tasks expect SPU numbers below 6).
- Inside the SPU code (KZ_SPU_LINES=ON in CMake gives the generated SPU code line tables; tools/bench/lines.py SAMPLES FUNCTION maps
  samples to generated lines): the hot functions spend their time on real work. wws19 f_05a00: reciprocals (fi) 18%, float/int
  conversions 8.5%, loads; the helpers are short vector code. The float runs' exact second pass is needed in 0.02% of checks. Jump
  tables (bi through a table) compile to compare chains; a dense table of case numbers made no measurable difference (125.5 fps) and
  was taken out. Entry stubs and exits (registers reloaded and written back) are 10 to 15% of some functions, calls little.
- (The conclusion that stood here, that the frame is one chain of main thread and jobs, was wrong: see "Speed, 15 December 2026" at the top.)

- More job workers: 8 task workers stall the game in loading (its tasks expect SPU numbers below 6); 8 SPU workers (KZ_SPUS=8) crash the
  game's job manager on SPU 7 (policy0: DMA read of unmapped memory: its per-SPU data exists for 6). Both stay at 6. Inside the job
  phase the SPU workers are busy 76 to 78% and the task workers 54 to 58%: dependencies between jobs leave the rest idle anyway.
- The main thread (KZ_PPU_LINES=ON in CMake gives the generated PPU code line tables): 37% of its time is game code, the rest
  waiting. Of the game code: loads from game memory 40% (pointer chasing through the game's own data: cache misses), arithmetic 37%,
  compares into the condition register 12%, stores 5%, indirect calls 4%; flat over many functions (the largest 3.4%). Fusing a
  compare with the branch that reads it would save part of the 12%: about 0.1 to 0.2 ms per frame.
- (Summary withdrawn: see "Speed, 15 December 2026".)
