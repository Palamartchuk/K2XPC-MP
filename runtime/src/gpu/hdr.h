// HDR (PC SETTINGS > DISPLAY), see hdr.cpp
#pragma once
#include <atomic>
struct HdrScreen { bool can = false; int white = 0, peak = 0; };            // can: the screen the game is on shows HDR now; white: the brightness of the desktop's white, peak: the screen's brightest, both nits, 0 unknown
HdrScreen hdr_screen();                                                      // as last looked at; any thread
void hdr_look();                                                             // looks now; any thread
int hdr_white(); int hdr_peak();                                             // what the settings make of it, nits
extern std::atomic<bool> hdr_listed;                                         // gpu/vk.cpp: the driver offers HDR10 for the game's window
