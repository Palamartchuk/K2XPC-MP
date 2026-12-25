K2XPC-MP source code (0.1.0 experimental)

This is a fork: K2XPC 1.1.0 (24 December 2026) by dodoflump, https://github.com/dodoflump/K2XPC, with online play added.
The fork's own changes are under the MIT License (LICENSE). K2XPC itself is not covered by it.
The game server for online play is a separate program with a source archive of its own (GNU GPL, version 3).

What is here: everything written for the port, as it builds.
  runtime/    the runtime, renderer, launcher and input (runtime/src), the game module's side (runtime/game), headers, icon
  linux/      the Linux and Steam Deck version: window, sound, controllers, setup screen, AppImage (docs/STEAMDECK.md)
  tools/      the PPU and SPU recompilers, shader tools, package scripts, benchmark and analysis tools
  tests/      the test suites (services, SPURS, pad, PPU, renderer, post effects)
  docs/       how it works, what was found and measured (STATUS.md, BUILD.md, K2XPC.md, ...)
  CMakeLists.txt, env.sh, run.sh, the Play scripts

What is not here, on purpose:
  generated/  the code the recompilers translate from your EBOOT: made again by the build (docs/BUILD.md)
  gamedata/   the game's shaders, translated from your copy
  reference/  pictures from the game's movies
  bug_reports/, build/, userdata/  captures of play, build output, saves and settings
Nothing of the game is in this zip. Building it needs your own copy (docs/BUILD.md; docs/K2XPC.md for the player's package).
