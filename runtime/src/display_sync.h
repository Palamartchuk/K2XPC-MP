// The monitor's own refresh, for the engine's vertical blank (gcm.cpp): frames that start on the display's refresh are shown for one refresh each,
// instead of drifting against it (120 frames a second on a 144 Hz monitor show every fifth frame twice).
#pragma once


void display_window(void* window); // the game window (vk.cpp); the monitor it is on is the one followed
void display_size(int& w, int& h); // that monitor's mode in pixels, looked up once a second; 0 while unknown. Any thread
double display_hz();                // the refresh of that monitor's mode (the highest for a variable refresh); 0 while unknown. Any thread
double display_follow(bool* sync);  // the same, after looking which monitor the window is on now; sync: its blanks can be followed (a fixed refresh). The vertical blank thread only
bool display_wait();                // waits for that monitor's next refresh; false when the system cannot tell it. The vertical blank thread only
#ifndef _WIN32 // Linux: linux/src/display_sync.cpp
bool display_next(double last, double blanks, double frames, double& next, bool& one); // when the engine's next blank is due (seconds, as gcm_time_ns), `blanks` a second, on a whole number of the screen's refreshes; one: a blank a frame, though the engine would count two. false: the timer's own time. The vertical blank thread only
void display_frame_done(double t);                                                     // the GPU finished a frame for the screen at that time. Any thread
#endif
