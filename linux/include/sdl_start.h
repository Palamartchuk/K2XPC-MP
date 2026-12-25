// SDL's parts are started by the threads that use them: the window's, the controllers', the sound's. Starting is not made for several threads at once, so it goes through here.
#pragma once
#include <SDL3/SDL.h>
#include <functional>
bool sdl_start(SDL_InitFlags what);
// Windows and their events belong to one thread, "window and input". It starts with the first of these, and does what it is given in order: the setup screen, then the game's window, and dialogs while that one runs.
// false: this machine has no display to open (a test over the network), and `what` was not done
bool sdl_window_thread(std::function<void()> what, bool wait = true);
void sdl_window_turn();                       // the game window's loop calls this: does what has been given meanwhile
