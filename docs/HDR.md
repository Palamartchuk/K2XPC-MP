# HDR (25 December 2026)

PC SETTINGS > DISPLAY: **HDR** (OFF on a first start), **HDR BRIGHTNESS** (white in nits; AUTO: the "SDR content brightness" of that screen in Windows, 203 on Linux), **HDR HIGHLIGHTS** (the brightest light in nits; AUTO: what the screen says it can, at most five times white). NOT AVAILABLE: switched on, but the screen shows no HDR now (Windows' own HDR switch is off, or it has none); the picture is then as without.

## What there is to show

The game's finished picture has 8 bits and nothing above white. Its alpha looks like hidden brightness, but is not: it is the light that falls on a surface (black soldiers have much of it, the bright sky none), which the bloom and the motion blur use. So there is no hidden HDR picture in the game, and K2XPC does not pretend so. What it does:

- up to a medium brightness (`KNEE` 0.6 of the picture's own values, 0.33 of white) everything stays exactly as bright as it is: gamma 2.2, white at the desktop's white;
- what is brighter in the scene goes on along a smooth curve to the screen's peak: sun, fire, muzzle flashes, lamps. All three colours by one factor, so no hue changes. Half a step of noise there keeps bright skies free of bands;
- HUD, menus, films, loading screens, subtitles, FPS counter and trophies stay at normal white.

## How the scene is told from the HUD

The game ends its scene with one draw (fragment program `CE1376EE86C36C11`, the post effects laid over the picture), then lays the HUD over it with blended draws into the same surface that leave alpha alone. `hdr_blend` changes only what happens to alpha: the last scene draw leaves 0, HUD draws leave how far they cover the scene, draws that only darken or tint (vignette, blood) leave it. Colours are never touched: 116 pictures of 32 recordings are the same bit for bit with HDR off, on, and in the build before. A frame without that draw (menus, films) is no scene, and nothing in it is made brighter.

## Output

`runtime/src/gpu/hdr.cpp`, `glsl/hdr.frag`: a swapchain in HDR10 (A2B10G10R10, ST 2084, BT.2020), one pass over the picture in the place of the blit. With something laid over it (counter, trophies) both are put together at 8 bits first. The screen is looked at once a second on a thread of its own, only while HDR is on. Linux: the desktop or gamescope lists HDR10 or it does not; it fits the picture to its screen itself.

## Measured (RTX 3080, 2560x1440 240 Hz screen: white 240 nits, peak 455)

- Cost on the graphics chip at 2160 lines: 3.51 -> 3.53 ms a frame, three times in turn. No hitches: 3,438 frames fullscreen at 1440p, longest 15 ms.
- What the desktop really shows (desktop duplication, FP16) against what was sent: 1.000 from 2 to 240 nits, brightest 457 of 457.
- Below the knee at most 1.5 nits from the picture without HDR (10 bits). With HDR OFF on a desktop with HDR on, Windows itself shows deep shadows up to 1.7 times too bright (its sRGB curve); with HDR ON they are as on a normal screen.
- No validation error: recordings, the game in a window and fullscreen, with and without the counter, moved between a screen with and one without HDR and back.
- Steam Deck (LCD): stays without HDR. With an HDR screen pretended by gamescope: HDR10, 60 fps with and without.

Not checked: a real HDR screen on Linux (Deck OLED, KDE), AMD and Intel on Windows, screens in Dolby Vision.

Tests: `KZ_HDR=WHITE,PEAK` (on, whatever screen and settings say), `KZ_SCREEN_SHOT=PREFIX` with `KZ_SCREEN_EVERY=N` (what goes to the screen, raw), `KZ_SHOT_ALPHA=1`, `tools/bench/hdr.py` (cost in the running game).
