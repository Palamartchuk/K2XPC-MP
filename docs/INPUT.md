# Keyboard, mouse and controllers
Code: `runtime/src/kbm.cpp` (keyboard, mouse, menus, prompts, options), `hands.h`, `gpu/icons.cpp` (key caps), `input.cpp` and `ds4.cpp` (controllers), `port_menu.cpp` (options page). Functions of the engine that are answered natively: `tools/ppurecomp/hooks.txt`.

## How it gets in
Nothing passes through a controller. The engine asks a joystick object a few questions, and `kbm.cpp` hooks those functions (`orig_X` is the engine's version, `sub_X` ours):

| v1.00 | question | answer |
|---|---|---|
| 0x80578 | one update per logic tick | takes the state of keys and mouse for this tick; presses shorter than a tick are kept |
| 0x80D38, D80, DE0, E40, F08 | is action N down, pressed, released, how far, ignore it until released | from the bindings, `or` the controller |
| 0x80888 | movement | WASD: full value at once |
| 0x80A78 | looking | mouse counts |

Actions are the engine's own 55 (`EDeviceFunction`), so on foot, tank, exoskeleton and guns can have different keys. Windows side: raw input (`WM_INPUT`), scan codes (WASD stays a block on every layout), names from the layout.
**SWITCH / HOLD: WEAPON WHEEL (Q, `switch`; 24 December 2026)** took the place of SWITCH GRENADE (Z). Pressed for less than 0.2 s it takes the next weapon, when it is let go. Held, it is the engine's action 53, the d-pad down: the bar with explosives, grenade and knife stays on the screen, and letting go takes the grenade (in the last fight, where there are frag and Teslite grenades, again the other kind), as on the PS3. While it is held the mouse wheel up takes the explosives, down the knife. Bound to the mouse wheel it only switches. Held since a menu it does nothing. A `grenadeswitch` line in an older controls.txt is ignored.
Some actions are ours: 1/2/3 choose by the inventory group of the weapon in hand (data +0x70: 0 primary, 1 secondary) and press "next weapon" until it fits; a heavy weapon takes the primary's place in this game, so 1 and 3 lead to the same slot.
The wheel steps through a weapon's sights (weapon +0x188 of the list at data +0x1E0). Holding to aim sets the profile's own switch (+0x60) for the call; holding to sprint clears soldier +0x402 on release.
Crouching is held by the engine while its button is held (measured: the eye drops 0.38 m while C is down and comes back on release). CROUCH TOGGLE (`crouch_toggle 1` in

**Real-time cut scenes.** X on a controller skips them (Corinth Sands' landing, for one); START only pauses. With keyboard and mouse
Enter (either one) is X while a cut scene runs, held as long as Enter is (kbm_menu_pad). A cut scene is told by what the engine asks of
its joystick: function 12 but not FIRE (in play it asks for both; kbm.cpp, cut_scene). The skip reads the pad's X itself, not a joystick
function: pressing or holding function 12 did nothing. In play Enter stays unbound, since X would jump. The log says "kbm: a cut scene"
and "kbm: play". Checked: Enter at 55 s ended the landing scene and play began, as X does.

**SKIP on 1.29.** 1.29's intro page takes X only once a timer of 18 s (game time) has run; 1.01 took it at once. (Since 21 December 2026 the port's edit makes it half a second: LOADING is hardly ever seen.) The port's edit of
that page (port_menu.cpp, edit_intro, all 19 languages) reports the moment with ceTrace("PORTF"). Paused before it, the film's menu
shows LOADING with a bar filling in real time, drawn over the film's frames (pause_screen.cpp, flip_hidden) while the game runs on
unheard (audio_hush), since a frozen game would stop the timer too; Esc or START go back to the film. When the timer runs out the menu
becomes PAUSED with SKIP and the game stands still, or, after X, Enter, Space or a click, the film ends; SKIP then ends it at once (measured: 0.1 s). Should
the report not come, 21 s of game time stand in for it. Dropped on the way: tapping X until taken (clicks), holding X (never taken),
ending the film's file (its player stalls), and a black screen over the wait.

**Movies.** X, Enter, Space or a click ends the opening film (since 26 December 2026: with a mouse alone nobody got past it, and nobody guessed Esc). It does not end the credits.
START (controller) or Esc / the PAUSE key stops either and shows PAUSED with one entry, SKIP: X, Enter, Space or a click skips, START, Esc or O goes back. The menu's background movie, the dummy and attract movies are left alone. The game's movie player has a dozen threads, paces pictures
by the sound and waits on conditions with 4 s time limits; stopping only the sound clock or only the decoders left it stuck. So the whole game stands still
(movie_pause.cpp): game threads wait at their next system or library call, sound ports and the game's clock stop (the time base, system time, sound block times),
and time limits of waits run on that clock, so none passes during a pause. Checked: after a pause the movie matched an unpaused run frame for frame; SKIP reaches the title.
**INPUT DELAY** (PC SETTINGS > CONTROLLER; REDUCED by default, ORIGINAL keeps the console's): the engine reads the stick once per 15 Hz logic tick and frames show a blend of two
ticks. Measured from the moment the game sees the stick to the first turned frame: 70 ms (38 to 105) original, 19 ms (6 to 26) reduced. Reduced integrates the stick
500 times a second with the engine's own response (its own curves, see "Diagonal turning") and speeds, as mouse counts; the late turn shows it in the next
frame and the engine is handed exactly that turn, so a turn is as large as in the original (1.30 degrees for 0.3 s against 1.17 or 1.46 depending on the ticks). Like the mouse
it leaves out the engine's smoothing and pull towards targets (+30C). Movement, firing and everything else still follow the 15 Hz ticks.
Tools: `KZ_LATENCY=1` logs input, shown view and flips; `tools/bench/latin.sh` measures (`KZ_TEST_RX` sets the scripted stick). The camera of each frame (0x68A048) is hooked through hooks.txt: it is also called directly at D24E4 (Corinth Sands), which an entry in the table
of indirect calls did not catch, so there the late turn was missing for mouse and controller alike. Corinth Sands now: 13 ms reduced, 76 ms original.
While aiming the engine slows looking down by the sights' zoom inside its smoothing (+30C), which the direct modes leave out; the counts handed to the engine now carry
the zoom themselves, as the late turn already showed them. Before, an aimed stick turn came out 2.2 times too large and jumped at every tick; the same held for the mouse,
which now also turns by the zoom while aiming, as the view between ticks did. Aimed, measured with R3: a 0.3 s turn is 0.52 degrees (original 0.47 to 0.59), and the view
starts moving 10 ms after the game sees the stick (original 64 ms; 0.004 degree threshold). Scripts can press `l3` and `r3` now (`AIM=1 tools/bench/latin.sh`).
**Aiming with the controller, REDUCED (15 December 2026).** On 1.29 the weapon's sights are found through +304 of its table (1.01: +2F8, which on 1.29 found nothing, so the factor stayed 1 and
the controller turned at hip speed while aiming: 2.5 times too fast). The sights' factor (0.4 for the rifle's sight) now slows the controller only, and its speed rises as the game's does: measured
with ORIGINAL, full deflection takes about half a second to the top speed (58 degrees a second), a small push gets there at once, and letting go stops at once; `stick_main` lets the value rise by
2.3 of the top speed per second. Degrees after 0.5 / 1 / 2 s at full deflection: ORIGINAL 13.2 / 43.0 / 103.0, REDUCED now 16.4 / 46.4 / 106.4 (60 ms earlier: the delay that REDUCED removes),
before 73 / 148 / 298. `tools/bench/adsrate.py NAME SAVE` measures (live pad word `rx/N` holds the right stick at N). The mouse is not changed: it is not slowed by the sights on 1.29.
**From the hip as well (16 December 2026).** The game's speed build-up is the same from the hip: measured with ORIGINAL (`AIM=0 tools/bench/adsrate.py`), full deflection reaches the top speed
(150 degrees a second) after about 0.4 s, 2.3 of the top speed per second, as aimed. REDUCED had gone straight to the top speed; now `stick_main` lets the speed rise the same way, aimed or not.
Degrees at full deflection after 0.2 / 0.5 / 1 / 2.5 s: ORIGINAL 3.5 / 30.7 / 105.6 / 330.6, REDUCED now 6.7 / 41.7 / 116.8 / 341.8 (the same curve about 70 ms earlier), before 28.9 / 74.1 / 149.0 / 374.2.
Small pushes reach their lower top speed almost at once, in both. The mouse is not changed.
**Diagonal turning (22 December 2026, GitHub issue 79, released in 1.0.8).** REDUCED worked out the dead zone and the curve for each axis alone; the engine (81F10) does it once for the length of the push, after drawing
the angle towards the axes (81B50), and keeps the direction. A full push at 45 degrees turned sideways at 0.19 of the top speed instead of 0.71, a small one at even less. `response_learn` now reads the engine's own curves and
dead zone (0.29, or 0.1333 by a flag of the joystick) at its look tick, and `response_to` answers as the engine does: within 0.0003 of it over 522 ticks from the hip and 546 aimed. Seen in the view, REDUCED against ORIGINAL, sideways / up at
15, 30, 45, 60, 75 degrees: 0.99 / 0.11, 0.90 / 0.44, 0.71 / 0.71, 0.44 / 0.90, 0.11 / 0.99 in both, straight pushes as before. Vehicles and mounted guns always took the engine's reading of the stick. `tools/bench/diagonal.py NAME` measures
(`DELAY=1` ORIGINAL, `AIM=1` aimed; live pad word `ry/N`; `KZ_STICK_LOG=1` logs the engine's answer beside ours).
INPUT DELAY applies to the mouse as well: ORIGINAL leaves out the late turn, so the mouse view moves with the game's 15 Hz ticks and their blend, as the console's view did;
its counts and the absence of the stick's smoothing stay. Measured from the first mouse movement to the first change of the camera: 4.5 ms reduced, 34 ms (5 to 68) original.
Before, the setting changed only the controller, so a mouse player saw no difference. `KZ_LATENCY=1` also logs the camera of each frame ("lat view").

**Input read just in time, REDUCED (21 December 2026).** The engine starts a frame when the GPU is done with the last one, reads the input for its camera, and its commands are complete
1 to 2 ms later. The queue thread starts on them only at the blank on which the engine's vertical blank handler (48F40) lets the frame go, so they waited: at 60 fps about 9 ms, at 120 fps 1.5 to 3.5.
Now the main thread waits right before the camera reads the input (`input_soon` in gcm.cpp, called from the camera hooks in kbm.cpp) until that blank, less the time from the camera to the game's
flip that 95% of the last 30 frames kept to, less a margin (0.4 to 3 ms, more when over 5% of frames come after their blank). The frame leaves at the same blank, with newer input. As NVIDIA's Reflex does.
Mouse and controller alike; ORIGINAL, UNCAPPED and `KZ_JIT=0` do not wait; `KZ_JIT_LOG` logs each frame. Measured with `tools/bench/latency.py` and `latgaps.py` (camera to the queue showing that frame),
1440p, Corinth Sands, flicks: 60 fps 13.7 -> 5.0 ms (input read 8.9 ms later), 120 fps 6.5 -> 4.7 ms (4.1 ms later). Frame rate unchanged (sands.py: 240 limit 215.8 -> 215.0 fps, noise; 120 limit 119.9 both);
at 120 fps frames come a little less evenly (99% 8.8 -> 9.2 ms), all well inside one refresh. No frames shown late during the flicks. Tried before and taken back: handing the engine's blank on later
(the flip moved, not the camera) and calling the flip handler later (the engine does not wait for it).
Not done: frames are flipped about 2 ms after the blank and the blank follows the monitor's, so with V-sync the picture still waits for the next refresh. Moving the engine's blank to just before the
monitor's could take up to most of a frame more; it needs measuring in a real window. `KZ_TIMELINE` shows "camera", "game flip", "lets a frame go" and "input wait".

**Vehicles, REDUCED (16 December 2026).** Tanks, exoskeletons and mounted guns turn by the mouse through the same 81F10 hook, but their camera (also vtable F72DF0, `vehicle_view` in kbm.cpp) hangs
on the vehicle, not on the soldier, so the soldier's late turn never reached it. Now, with REDUCED, the vehicle's view shows the engine's newest state instead of the blend of the last two, plus the
mouse movement since that state, times how far the vehicle turned per degree asked (learnt per camera from its own ticks; the tank's turret: about 0.23). Several cameras of this kind are worked
out per frame; only one whose states follow the mouse is changed. When a new state differs from the guess, the difference fades out over about 40 ms instead of jumping. Tested on the tank
(Corinth River save): steady turn, frame by frame 0.12 to 0.4 degrees for a steady 0.23 average, no tick steps. Exoskeleton and mounted guns: same path, not tested here (no save there).
`KZ_CAM_LOG=1` logs each vehicle camera per frame. ORIGINAL leaves vehicles as the engine has them.
Side to side only the tank is turned early (its controller, table F71D14, in the 81F10 hook): on exoskeletons and mounted guns the player found the early horizontal turn worse, so there the view keeps
the engine's own horizontal turning (the blend) and only up and down are shown early. Not measured: the player tests exos and guns.
**VEHICLE SENSITIVITY** (MOUSE AND KEYBOARD, second row; `vehicle_sensitivity` in controls.txt, 1..41, default 10): the turning speed for tanks, exoskeletons and mounted guns in place of MOUSE SENSITIVITY. Since 21 December 2026 it and `sensitivity` are 0.1..41 in tenths, and AIM SENSITIVITY (`aim_sensitivity`, 10..200 per cent, default 100) counts while the weapon's sights in use are not the first of its list (none).
controls.txt, the CROUCH row under SPRINT) turns a press into a held button until the next press; sprinting or jumping lets it go, a pause keeps it, another life or level starts standing.
Tested live: tap, tap, hold kept the player down, up, down.

**Even turning with the controller (22 December 2026, GitHub issue 33).** The stick's turn was added in whole mouse counts (0.005 degrees x MOUSE SENSITIVITY) by a thread that woke every 2 ms or so, which does not line up with the frames. At 60 fps the turn differed by 7.6 per cent
from one frame to the next (ORIGINAL 3.0), and slow turns with sensitivity 41 by 203 per cent. Now `hand()` works the stick's way out up to the moment of asking, in fractions, for each frame and each logic tick, and the ramp of the speed inside it exactly: 0.2 to 0.8 per cent at 60 and
120 fps, whatever the sensitivity. The delay is the same (10 ms from the stick to the first turn at 120 fps, before 11) and so is the size of a turn. The mouse's counts go the same way, unchanged. Tool: `smooth.py` on runs of `gunfilm.py` with PAD=1, KZ_LATENCY=1 and steps named hold...

## Aiming
- **AIM ASSIST** (MOUSE AND KEYBOARD, below INVERT MOUSE; `aim_assist` in controls.txt, 0 at first; 22 December 2026). OFF: none with keyboard and mouse, as described next. ON: bent shots, automatic lead and the tank view's help work with the mouse as in 1.0.6.
  The pull and slowing of the view on foot and at mounted guns stay off either way: the same part of the engine would smooth the mouse. A controller is not touched by the switch. It works at once, also from the pause menu; SET TO DEFAULT turns it off.
- **No aim assist with keyboard and mouse (22 December 2026), unless AIM ASSIST is on.** The game has four kinds. Pull and slowing of the view near a target: off for the mouse on foot (+30C) and at mounted guns (+104) since the start, now in the tank too (its camera, BF250:
  +14 and +1C of the settings at +1A0 are out for the call; the smoothing of the turning stays). Bent shots and automatic lead: they still worked with the mouse everywhere. Where the player's controls work out the aimed point, 2F8360 looks for an enemy
  in a shape around the crosshair: 3 degrees each way within 25 m for the rifles (10 m for one other weapon), 1.5 by 1 degrees up to 1000 m for the exoskeleton. Now the weapon's aim part answers "no shape" and "no time of flight" (AimFree, kbm.cpp),
  which the engine has a way for. Used in 1774E0 soldier, 1017E0 mounted gun, 14DC88 tank and buggy, 1502C8, 22C7E8 exoskeleton: all the player's own controls, so squad and enemies aim as before. Whichever device was used last decides.
  No game code to build again: the engine calls all of them through tables. `KZ_AIM_ASSIST=1` keeps the console's way.
  Checked by working the aim out both ways in the same tick, from 12 m before real enemies with the crosshair 0 to 2 m beside them: on foot bent by up to 2.2 degrees before, 0 now; exoskeleton 1.1 before, 0 now; aiming at the body still counts
  as on target. The view's pull (called directly, as the tank does): slower near an enemy in 139 of 344 tries, 0 without the two settings. With a controller both ways are the same. Not played: tank, buggy and mounted machine guns.
  Weapons that lock on (rocket launcher, lightning gun) keep that, it is how they work. The test bot is in build/snapshots/aimassist/kbm.with-tests.cpp.
- **The anti-air gun of The Cruiser keeps its aiming (23 December 2026, issue 82).** With AIM ASSIST off its homing missiles never locked on and its cannon hit next to nothing: both find their target in the shape that was taken away, once per weapon (1017E0). A mounted gun
  whose resource has a shape for the second weapon (+1A4; the first one's is +1A0, function FFD20) is now left as on the console, with or without the mouse. Mounted machine guns have none there and stay without assist. Only The Cruiser has homing missiles; the exoskeleton's
  have no lock and stay as they were. The view's pull at the gun stays off for the mouse. The test bot that follows aircraft with the mouse is in build/snapshots/before-turret/kbm.with-turret-bot.cpp (`KZ_TURRET_BOT=c` cannon, `m` missiles, `KZ_AIM_OLD=1` as in 1.0.8).
- The caller multiplies the look value by the top turning speed (character data +0x2A8 for a soldier's heading, +0x74 elsewhere, +0x88 pitch), the sights' factor and the tick. The mouse is divided by exactly that: 0.005 degrees times sensitivity (1..41, default 10) per count, at any frame rate. Measured: 2000 counts = 100.000 degrees.
- In the tank the mouse did not turn the view: the looking hook (81F10) reads the turning speeds from a soldier at +10 of the controller, which a tank's controller does not have. Then the speeds last seen on foot are used, so a count turns by the same angle (15 December).
- The aim help and smoothing of the stick (+0x30C of the soldier's controller, +0x104 of a mounted gun's) is left out while the mouse is in use.
- **Scripts** ask `IsJoystickIdle` (2D93B8), once in the campaign: the courtyard of Visari Palace starts when it says no. Keys and mouse count there too.
- **The game's logic runs at 15 Hz** and frames blend the last two states, so a mouse would lag about 100 ms. `camera_update` (camera object, 0x68A048, per drawn frame) adds what the blend lacks: all the mouse did until now minus the part already in the blend. Camera and mouse agree to 0.0001 degrees in every frame at 120 fps. The weapon is drawn relative to the camera and needs nothing.
- **Arms and weapon** hang on the soldier's matrix (a held weapon is *hand bone x soldier*, `sub_00187490`), and so does the camera. `sub_00678680` blends the matrix of everything that moves; for the player's soldier it then gets the same turn, about the eye, so the weapon keeps its place on the screen however fast the mouse is. The camera follows by itself and must not be turned again (`body_turned`). Until 14 Dec 2026 only the camera was turned and the weapon trailed by up to 100 ms. `KZ_CAM_LOG=1` logs both per frame.
- A shot uses the aim of the moment the button went down; the rest of the movement counts for the next tick.
- Movement and shots still happen on the 15 Hz ticks, as on the console.

**The aim stays where it is pointed** (`aim_steady` in kbm.cpp, 21 and 22 December 2026, GitHub issue 22): always, with the mouse and with a controller, in both INPUT DELAY modes. What players called drift is not the drawn weapon: with some sights (the revolver's; the
rifle's have none) the soldier's LOOKING gets an offset, added to the heading and pitch in 173E80. Controller +314, settings (+30 of it) at +28 of the sights, else +124 of the weapon's data. 1FA000: two springs pushed by the change of the turning speed (settings +40 +44;
revolver 0.5 and 1.0) and of the walking speed (+38 +3C). 1F9D40: the slow wander, with a curve over the turning speed at +18. With the mouse a flick of 37 degrees left the view 9.9 degrees off after the hand stood still, fast circles up to 26; with the stick it went back
0.3 to 0.8 degrees after letting go. The four factors and the curve are 0 for the length of the soldier's tick: mouse 0.03 after a flick, 0.07 at most in fast circles; stick 0.02 at most. The wander of the held breath and recoil stay. `KZ_AIM_LAG=1`: as on the console, for
tests. Tools: `gunfilm.py` (KZ_CAM_LOG=1, WEAPON=2 for the sidearm, PAD=1 for the controller), then `aimview.py` and `overshoot.py`; `worldtrack.py` follows the world in a film. The rifle's sight shows nothing of it.
**The drawn weapon sways as in the original game.** 1.0.4 had an option for it, WEAPON SWAY (REDUCED by default); the user had it taken out on 22 December 2026, as it was not what players meant. How it worked, should it be wanted again: 190CB0 pushes two springs of the weapon's model
(+158, +15C) with the turning speed times the AimLagSettings (its resource +120: +14 +1C turning, +18 +20 walking), and 1606F8 draws arms and weapon; the code is in build/snapshots/kbm-aim-drift-fixed.cpp, its tools in build/snapshots/bench-sway. An old controls.txt may still have
`weapon_sway_reduced`, which is read over, and userdata an `aim_rests.txt`, which nothing uses any more.

## Valves and charges
The console player holds L1 and R1 and turns the controller. Here both mouse buttons are held (the engine's actions GrabLeftHand and GrabRightHand, so they follow the player's own keys for fire and aim) and the mouse goes round in circles of any size, or left (anticlockwise) and right (clockwise) in straight strokes, or A and D are held. One circle is a third of a turn of a valve, half a turn of a charge.
- The wheel turns the way the mouse turns, clockwise or anticlockwise. In strokes the buttons have to be let go on the way back, as on the console.
- `Turning` tells circles from strokes by how much the mouse went up and down in the last third of a second, and follows the direction averaged over 80 ms, so that a trembling hand turns nothing. `tests/pad` draws circles of many sizes, speeds and shapes and strokes, in both directions.
- `Hands`: at the end of the reach the hands open, go back and take hold again by themselves. Without both buttons they are open and wait at the beginning.
- `sub_00120670` is the valve, `sub_00121DE8` the one who turns it, called during the valve's update; our values are written after its own. Controller +104 and +108 are 0 while a hand **holds on** and 1 while it is open. An earlier version had that the wrong way round, which turned valves into their stop.
- The hint's words are exchanged while `sub_000BF958` lays them out (every language: docs/LANGUAGES.md).
- Charges (Blood Meridian, 16 December 2026): the console shows "Hold" with the right grab button, then a hint to tilt the controller. With keyboard and mouse the second says "Tilt the mouse";
  with an Xbox controller the first asks for both LB and RB (the left stick only turns things while both are held, input.cpp) and the second says "Move the left analog stick". The texts were read from the
  game's English data (data_ps3.psarc, `build/runs/psarc.py`), matched whole so that other "Hold" hints stay; the rule list is in HOOK(000C49B0). Not seen in a test run: the player checks it at the charge.
- 17 December 2026: with the mouse the charge's "Hold" is always the port's own text with the right button (the engine's GrabRightHand, the aim key), in every language; the player found that the right button alone arms it.
- The sniper rifle (Salamun Bridge, Visari Square), with the mouse: "Press [button] to change zoom mode" says "Scroll [wheel] to change zoom mode" while SNIPER ZOOM IN and OUT are on the wheel (a cap of the wheel rolled either way, icons.cpp mouse 9; otherwise the key of SNIPER ZOOM IN stands for the engine's ZoomModeSwitch), and "Hold the wireless controller steady for increased accuracy" says "Hold the mouse steady". Seen in a test with the text forced on another hint; the two at their places not yet.
- Checked on 14 Dec 2026 in the first mission with the buttons held: the floodgate valve was turned anticlockwise, back clockwise to its stop, and then opened. A and D and strokes in this version were only tested outside the game, a charge was not tried.

## Menus
Keys work as the buttons the menus know: arrows or WASD, Enter or Space accept, Esc or Backspace back, Q and E for L1 and R1, X square, Z triangle, Tab select. What was down when a menu opened does nothing in it, and what is down when it closes does nothing in the game.
The cursor: every list entry (0x46B1A0), slider (0x471E10) and the button legend (0x4933D8) reports its place while it is drawn; the function that gives the menu its buttons (0xAFC370) chooses the entry under the cursor in the same frame with the engine's own function (`choose_entry`: a widget's +10 is the id of its tag, 484570 finds the tag, 490510 chooses by number and P(11F2520) asks for the click sound); a list to the side is entered with a press. Left button accepts, works the arrows of value rows, drags sliders, and works on the legend; right button goes back; the wheel moves the selection. The pointer is a real Windows cursor, shown only while a menu is drawn.
- Only the tip of the cursor counts. A row answers as far as its bar would light up (since 21 December 2026; before, only its words did, and the strips between two rows were dead). In taller entries only what can be seen counts: the words (label +C8 width, +100 place, alignment in its text at +E8), boxes, pictures and sliders, collected while the entry is drawn (`seen_parts`). Entries that were not drawn in this frame (+64) do not answer: the lists of pages one has left stay in memory and used to. `tools/bench/mb.py` draws these boxes over pictures of the menus.
- A tall entry in a list that does not listen is the description of a mission; it is no button.
- The matches found online (JOIN GAME): a panel (table FAB234) lies over the list with rows at the same places and is never the chosen one. The list's row answers;
  before, a click on a match did nothing.
- The screens of a match (`match_cursor`, 1.29 addresses) are known by their row of tabs, a widget of table FAB8B0. Tabs: only a click opens one, with as many presses of L1 or R1 as it takes (`MatchScreen::tabs`), each when the page before has opened. Spawn map: drawn by 2DFAF8 (table F9CD20; its points at +B4, 28CBC8 gives their place in the picture),
  hooked through the function table, so no new hook of the game code; its tag has the points at +170, the chosen one at +194, the accepted one at +198 and the player's faction at +16C. 3915D8 chooses a point, as the d-pad does; the same test as the d-pad's (392E78: it has an owner, 58C490 says no enemy). Loadout rows (lists of which one value shows) and squads: steps of up, down, left and right until the one under the cursor is chosen, three tries at most.
  Of a tag's functions +54 is SetSelectable and +58 IsSelectable: calling the wrong one switches the page's entries off.
- A question of the game (popupgeneric.jsp) is known by its line of buttons, a label at 320,404 530 wide. While it is there nothing behind it answers. Both buttons are one text: where the second begins is reckoned from the letters of both. With one button a click anywhere in the box will do.

## DualSense (PS5 controllers), 16 December 2026
`ds4.cpp` reads DualSense and DualSense Edge controllers (054C:0CE6, 0DF2) as themselves, over USB and Bluetooth, beside the DualShock 4: its input report (0x01 over USB, 0x31 over Bluetooth with one byte more in front:
sticks 1-4, triggers 5-6, buttons 8-10 with the DualShock 4's bit meanings, gyro 16-21, accelerometer 22-27), its factory calibration (feature 0x05, the layout `ds4_parse_calib` reads for USB; reading it also switches
Bluetooth to full reports), and its own output report (0x02 over USB, 0x31 over Bluetooth with sequence, tag and CRC): the PS3's two motors on the compatible vibration (right on/off, left by strength), the light bar
dim orange, the player 1 light. Create or a touch pad click is SELECT, Options is START. The prompts are the game's PlayStation ones. Its sensors turn valves and arm charges as a PS4 controller's do.
Checked: 30 decode checks in `tests/pad` (USB and Bluetooth layouts, every button, triggers, sensors); live on a DualSense over USB: found as PS5, sticks resting at 126-132, accelerometer flat on the desk 400 (1 g = 399),
no yaw. Not checked: buttons pressed live, rumble felt, Bluetooth on real hardware. The launcher reads XInput controllers only.

## PS3 controllers (DualShock 3, SIXAXIS), 22 December 2026
Over USB only, read directly (`ps3pad.cpp` the reports and the driver, `ds4.cpp` the device). **They need another driver**, measured on a real one (054C:0268): until it gets feature report F4 (42 0C 00 00) it sends nothing, and Windows' game pad driver refuses F2 and F4
(error 87) because the controller's own list has reports 01, 02, EE and EF only. Asked for its state (HidD_GetInputReport 01) it answers every time, but always with the same resting values: 2861 answers while it was used, no change. Output reports are accepted, and change nothing about that.
- **Setup**: SET UP PS3 CONTROLLER in the launcher (there while `ps3_waiting()`) starts `K2XPC.exe --ps3-setup` as administrator. It gives the controller "WinUsb Device" from Windows\INF\winusb.inf: its class has to be changed to USBDevice first, as a device's driver list has its own class only;
  `DeviceInterfaceGUIDs` in the device's settings names an interface of our own, by which ds4.cpp finds it. Log: `userdata/ps3_controller.log`. The controller has no serial number, so Windows takes it for another one in another USB port: once for each port. Sony's sixaxis.sys and DsHidMini are left alone.
  `--ps3-undo` (as administrator) takes it off again, untested; so does uninstalling it in Device Manager.
- **Reports**: 100 a second. Buttons and pressures as cellPad has them; `PadState::press` hands the real pressures to the game. Accelerometer: x is turned round (left side down: 609 raw, 414 for the game), z and y as they are (flat: y 399). Yaw: its zero is taken while the controller lies still (491 here).
- **Motors**: output report 01, five seconds at most and told again every second, so that a game that stopped leaves none running.
- Tests: 51 checks more in `tests/pad`; `run.sh live`. On the real controller: both motors measured with its own sensor (small 4, large 27 to 41 against 0.5 at rest), pressure (L1 74 to 228), tilt to the left, some buttons and sticks, found by the game. **Not checked**: a valve turned in the game, the yaw's direction
  (taken as the PS4 controller's), all buttons one by one, the setup from the launcher's button to the end, copies of the controller, Bluetooth (not supported: it would need a driver of its own).

## Prompts
In the game an icon is looked up by action (0x289410), button (0x289390) or stick (0x289488) on a 1024x512 sheet of HUD pictures. While keyboard and mouse were used last, the lookup returns key caps that stand in the empty part of a copy of that sheet, four times as fine, which the renderer uses instead (`gpu/icons.h`). The grenade tab and the two "turn the controller" pictures are replaced in place.
**Xbox controllers (16 December 2026).** While an XInput controller was used last (`pad_prompts`, input.cpp; before any is used: when no PS4 controller is connected), the copy of the sheet carries
Xbox buttons of our own drawing (gpu/icons.cpp `draw_pad`, in the dark style of the game's caps) over the game's PlayStation pictures, at the same places and sizes, so the game's own lookups find them
unchanged: the 16 buttons (slots 0..15: triangle, circle, cross, square, L2, R2, L1, R1, START, SELECT, L3, R3, d-pad; Y, B, A, X, LT, RT, LB, RB, MENU, VIEW, LS, RS, the d-pad stays), both sticks,
the greyed and large L1/R1, the grenade tab and the two "turn the controller" pictures (the left stick with an arrow round it: an Xbox controller turns valves with LB+RB held and the left stick).
Menus: `[A]`, `[B]`, `[Y]`, `[X]`, `[LB]` .. as text (the d-pad keeps the game's picture); the valve hints say "turn the left stick". A PS4 controller keeps the game's own pictures. `KZ_PROMPTS=xbox` or `=ps`
forces one for tests. Checked in pictures: "Press RB to Fire", the RT on the grenade tab, the pause menu's `[A] SELECT [B] BACK`; keyboard and PlayStation prompts unchanged. A hint laid out while
the keyboard was in use keeps pointing at its key cap, which the Xbox sheet does not carry, until the game lays it out again (seen only when switching in the middle of a hint).
In menus `<buttonimage name=ok>` becomes `[ENTER]` (0x2D1888). "PRESS START BUTTON" on the title screen is plain text and unchanged: Enter or a click does it. `KZ_ICONS_OUT`, `KZ_CURSOR_OUT` write the pictures to a file.

**Steam Deck (24 December 2026).** With the Deck's own controls (Steam's virtual pad, 28DE:1205; `pad_prompts` = 3) the same sheet carries L1, R1, L2, R2, L3, R3, grey A B X Y and the pictures on the View and Menu buttons. Another controller used on the Deck gets its own. Tests: `KZ_PROMPTS=deck`.

## Gyro aiming (24 December 2026)

PC SETTINGS > CONTROLLER: GYRO AIMING (`gyro_aiming` 0 OFF, 1 WHILE AIMING, 2 ALWAYS) and GYRO SENSITIVITY (`gyro_sensitivity`, 25 to 600 %, 200). OFF until the player chooses, since 24 December 2026 on a Steam Deck too (the user wants every extra off at first; it was WHILE AIMING there).
- 100 %: the view turns as far as the controller; through the sights times the factor the stick has there (0.4 for the rifle).
- `runtime/src/gyro.h`: up and down is the turn about the controller's left-right axis, sideways the turn about the world's upright, however the controller is held. Gravity comes from the accelerometer, only its direction. A second of complete rest sets the zero. Turning slower than 0.5 degrees a second fades out.
- GYRO TYPE (`gyro_type` 0 PLAYER SPACE, 1 WORLD SPACE; since 26 December 2026). The line above is player space. World space takes both directions from the room: sideways exactly the turn about the upright, up and down the turn about the level line that the left-right axis points along, so a controller held leaning still moves the view level and upright; with the controller on its side up and down fades out (83 to 76 degrees). Held level both are the same.
- It joins the stick's way in `hand()` (kbm.cpp), so it needs INPUT DELAY REDUCED: turning gyro on sets that, choosing ORIGINAL turns gyro off. While a controller is in use. Since 24 December 2026 also in tanks, exoskeletons and at mounted guns, there always, in WHILE AIMING too, because their guns are always aimed (`ride_tick`, `gyro_turns`); a vehicle turns no faster than its own top speed. Not in menus, at valves.
- Who feeds it: PS4 and PS5 controllers on Windows (ds4.cpp, with their own calibration), pads with sensors in SDL (linux/src/pads.cpp), the Deck's own (linux/src/steam_hid.cpp). Not the PS3 controller, not Xbox ones.
- Tests: `tests/pad`; `KZ_GYRO_LOG=1`; `gx/30 gy/10` in `KZ_PAD_LIVE`'s file turns a made-up controller at so many degrees a second to the right and up, `lean/30` holds it with the right side 30 degrees down (it takes about 3 s until that is believed: the made-up gyroscope does not feel the leaning itself).

## Settings
PC SETTINGS > MOUSE AND KEYBOARD, saved in `userdata/controls.txt` (readable, one `action key` per line). Choosing a key takes it from another action of the same group (on foot or vehicle); Delete leaves an action without a key, Esc cancels.

## Tests without a window
`KZ_KBM="12:w~2,15:look/400/0~1"` holds keys from a time on and moves the mouse by counts per second; `KZ_KBM_LIVE=file` takes words from a file: key names, `look/x/y`, `cursor/x/y` (1280x720), `goto/x/y`, `path/x/y/x/y..`, `circle/RADIUS/HZ` (negative: anticlockwise), `face/x/y`, `give/NAME` (a weapon), `quit`. `KZ_KBM_LOG=1` says what happens, `KZ_CAM_LOG=1` logs camera against mouse per frame, `KZ_TEST_UNLOCK=1` opens every mission for that run, `KZ_RAW_TEST=1` logs raw input even without focus. `tests/pad/run.sh` checks circling and the hands.

## Trackpad aiming: taken out for now (24 December 2026)

Built and taken out the same day at the user's wish ("for now, just keep it in mind"). The sources with it and what they need are in `build/snapshots/src-with-trackpad`. Old settings lines (`trackpad_aiming`, `trackpad_sensitivity`) are ignored. The reports of the Deck and of the Steam Controller of 2026 are still read, for the gyro only (`steam_hid.cpp`, `steam_pad.h`).

## Dead zones (24 December 2026)

PC SETTINGS > CONTROLLER, LEFT and RIGHT STICK DEAD ZONE (`left_deadzone`, `right_deadzone` in port_settings.txt): the part of the push that does nothing. The default is the game's own, 29 %, and changes nothing at all.

- The engine has its dead zone inside its curves, so `stick_zone.h` moves the push instead: what lies between the player's dead zone and the full push is spread over what lies between the engine's and the full push, for the length of the push, so diagonals keep their direction. It is done once in input.cpp, behind every way a controller comes in (XInput, DualSense, PS3 pad, SDL on Linux), and so it is the same for every controller, with INPUT DELAY REDUCED and ORIGINAL.
- Checked: `tests/pad`; in the game at 8 %, 29 % and 40 % for both sticks; `diagonal.py` as before in both delay modes at the default. No real controller was used.

## CUSTOM CONTROLS: controller remapping (26 December 2026)
PC SETTINGS > CONTROLLER, OFF at first. `runtime/src/pad_map.{h,cpp}` holds the rows, the lookup and the file `userdata/controller.txt`; `kbm.cpp` answers the engine's questions; `port_menu.cpp` builds the rows (`pad_list`).
- **How the game maps**: 55 functions, each with a button number in the player's profile (`pr = [0x11B0540 + 0x240]`): `+0x64 + 4 * function` (0 triangle, 1 circle, 2 cross, 3 square, 4 L2, 5 R2, 6 L1, 7 R1, 8 START, 9 SELECT, 10 L3, 11 R3, 12 up, 13 right, 14 down, 15 left, -1 none), `+0x140 .. 14C` the sticks, `+0x5A / 5B` inversion, `+0x60` hold to zoom, `+0x160 / 164` sensitivity. We only read it, never write it.
- The first ON copies the game's layout, sensitivity, inversion, sticks and hold or toggle. OFF and ON again keeps the player's own; COPY THE GAME'S CONTROLS copies again.
- 31 actions can be bound. A button that is taken inside the same group (on foot, turret, tank, exo) swaps. Waiting for a button ends with START, a key or after 6 s. **Not bindable**: L1 and R1 on valves and charges, START, menus, choosing in the weapon wheel, respawn. Functions 25 to 29, 33 to 35 (a buggy's driving) and 39 are asked by nothing that can be played: no rows.
- AIM, SPRINT, CROUCH: HOLD or TOGGLE. LOOK and AIM SENSITIVITY 10 to 400 % (100 % is the game's middle), VERTICAL 25 to 200 %, VEHICLE 25 to 300 % of the game's own speed. INVERT LOOK X and Y, SWAP STICKS. Mouse and gyro keep their own settings.
- **STICK ACCELERATION** (26 December 2026; `stick_curve.h`, `stick_acceleration` in the file; ORIGINAL at first). The game has two layers: a curve over the push (81F10: half a push 3 % of the top speed, 80 % 36 %; with its own HIGH PRECISION on another one: 14 and 44 %), with the direction drawn towards the axes, and a limit on how fast the speed rises (2EEEE0: about 0.4 s to the top; on foot, mounted guns, tank).
  LINEAR: a straight line from the edge of the dead zone to the top speed. DYNAMIC: a reverse S, `1.5t^3 - 3t^2 + 2.5t`: 2.5 times as steep as LINEAR at first, half as steep at two thirds, as steep at the rim. Both keep the stick's direction and leave the limit out (`NoRise`: its curve, +18 of the help's settings, is 0 for the length of the call; the pull towards targets in the same help stays; `stick_goes` for INPUT DELAY: REDUCED).
  The dead zone is the player's own, or the game's: 29 %, 13 % with HIGH PRECISION. Mouse, gyro and walking are not touched.
  Measured against the formula (`padrate.py`, 15 places each, both types, both INPUT DELAY modes): 60 of 60 within 1 degree a second. Exo, anti-air gun and tank follow it too. A full push is at full speed after about 10 ms, ORIGINAL about 200 (half the rise).
- INVERT LOOK Y with INPUT DELAY: REDUCED was learnt from the first push above 30 %, so small pushes before it went the wrong way; now it is read from the setting, as X.
- **ACTIONS PER BUTTON** (26 December 2026; `share_buttons` in the file; ONE at first). SEVERAL: a button that is taken does not swap, it does all its actions. Back at ONE what is shared stays; those that shared a button move together when another action takes it. The switch is not part of a preset, the shared buttons are.
  **Which action a press means** (`pad_share.h`, once per game tick in `pad_tick`): +628 of the soldier's controller (something to use, its prompt is up): USE only, until the button is let go. +640 (a weapon to pick up): holding picks up, a short press does the other actions when let go; after 0.3 s letting go does nothing more (the engine forgets +665 before that). Mounted gun or vehicle with the way out on a shared button: the other action at once, holding for 0.45 s gets out; crouching goes by presses there. If the other action is one that is held (triggers, grips): circle gets out, or the first button after it that does nothing there. Where one is, is told by the actions the engine asks for; it asks for reloading (7, 9) at valves and guns too, which counts for nothing there (`THERE`). The gun's hint "Hold .. to take cover" is exchanged then (HOOK(000C49B0)).
  Pairs that are possible at any moment (jump + melee, reload + crouch) still happen together:
  The engine is asked for every action of the button; what it cannot do at once it leaves out, as with separate buttons. Seen on one press: reload + use, reload + crouch, jump + melee. Jump, melee and grenade win over a reload (checked with separate buttons for jump and grenade: no reload either).
- PRESETS 1 to 5 hold everything on the page; MODERN is built in (fire R2, aim L2 held, grenade R1, use, reload and pick up on square, crouch circle); loading it sets ACTIONS PER BUTTON to SEVERAL, which stays until the player changes it.
- Prompts and the tab on the HUD's grenades show the player's buttons.
- **Older faults found on the way**: with INPUT DELAY: REDUCED the game's own southpaw layouts and INVERT X did nothing; the grenade tab showed the original R2 until the first prompt, for Xbox controllers and the keyboard too.
- The frame of a slider was drawn outside its list when the page scrolled (the engine cuts off words, not frames): `slider_outside` leaves it out, in the hook on every widget's drawing (0x474578, through the function table, so nobody builds the game code again).
- **Tests**: `tests/pad` (57,026 checks), `tests/text`. In play, without a window: `tools/bench/padmenu.py` (the page), `padplay.py`, `padcheck.py` (every button), `padrate.py` (turning speed). `KZ_PAD_CHECK=1` compares each answer with the engine's own as long as the copied layout is unchanged. `KZ_TEXT_LANG=0..15` shows our texts in that language.
