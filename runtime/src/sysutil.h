// System events for the window owner (renderer): they reach the game at its next cellSysutilCheckCallback.
#pragma once
#include "runtime.h"
void sysutil_event(u64 status, u64 param);
bool sysutil_request_exit();          // window closed: asks the game to quit; false when it was asked before
extern bool (*kz_online_page)();       // set when the launcher started the game: has it come back at its ONLINE page once this process has ended (launcher_online.cpp); null: nobody to come back to
void sysutil_menu(bool open);         // pauses and resumes the game the way the console's system menu does
float video_gamma();                // cellVideoOutSetGamma, 0.8 to 1.2; the finished picture is raised to this power. The brightness slider lowers it to brighten (0xA47BA0)
