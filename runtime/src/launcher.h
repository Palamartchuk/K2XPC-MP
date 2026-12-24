// K2XPC's launcher: the window that opens when the exe starts without arguments (docs/K2XPC.md). The player points it at their
// own copy of the game; it shows the version found and the one required, checks the EBOOT, builds the game module on first launch,
// and returns the EBOOT to start.
#pragma once
#include <filesystem>

struct LaunchChoice { bool play = false; std::filesystem::path eboot, user, disc, dlc[10], online; }; // online: the settings of online play, empty when it is off; eboot: update 1.29's; disc: the folder holding PS3_GAME; dlc: map packs 1 to 9, empty when not there
extern int launcher_player; // whose settings and saves: 1, or 2 for a second player on this PC (--player 2, userdata/player2). main.cpp sets it before launcher_run
LaunchChoice launcher_run(bool direct = false); // direct: K2XPC.exe --play (the skip-launcher exe): no window when everything is ready
