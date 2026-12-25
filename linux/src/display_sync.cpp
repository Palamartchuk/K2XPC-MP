// The display's refresh rate and size, from SDL. See runtime/src/display_sync.h.
#include "../../runtime/src/display_sync.h"
#include "../../runtime/src/runtime.h"
#include "sdl_start.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
static std::atomic<SDL_Window*> game_window{ nullptr }; static std::atomic<double> refresh{ 0 }; static std::atomic<u64> size{ 0 };
static void read_mode() { // on the window's thread
    SDL_Window* const w = game_window; const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(w ? SDL_GetDisplayForWindow(w) : SDL_GetPrimaryDisplay()); if (!m) return; const double hz = m->refresh_rate_denominator ? (double)m->refresh_rate_numerator / m->refresh_rate_denominator : m->refresh_rate; const float k = m->pixel_density > 0 ? m->pixel_density : 1; const u64 s = (u64)(u32)(m->w * k + .5f) << 32 | (u32)(m->h * k + .5f);
    if (hz > 1 && (hz != refresh || s != size)) kz_log("display: %d x %d, %.3f Hz", (int)(s >> 32), (int)(u32)s, hz); if (hz > 1) refresh = hz; if (m->w >= 320 && m->h >= 200) size = s;
}
static void look() { // the mode of the display the window is on (before there is one: the first display), at most once a second. SDL keeps the list itself; asking does not touch the display
    static const bool none = [] { const char* e = getenv("KZ_NO_WINDOW"); return e && *e == '1'; }(); if (none) return;
    static std::atomic<bool> first{ true }; if (first.exchange(false)) { sdl_window_thread(read_mode); return; }
    static std::atomic<u64> next{ 0 }; const u64 now = SDL_GetTicks(); u64 due = next; if (now < due || !next.compare_exchange_strong(due, now + 1000)) return; sdl_window_thread(read_mode, false);
}
void display_window(void* w) { game_window = (SDL_Window*)w; read_mode(); }
void display_size(int& w, int& h) {
    static const u64 told = [] { int a = 0, b = 0; const char* e = getenv("KZ_SCREEN"); return e && sscanf(e, "%dx%d", &a, &b) == 2 ? (u64)a << 32 | (u32)b : 0; }(); // tests: as if the screen were WxH
    if (!told) look(); const u64 s = told ? told : size.load(); w = (int)(s >> 32); h = (int)(u32)s;
}
double display_hz() { look(); return refresh; }
double display_follow(bool* sync) { *sync = false; look(); return refresh; }
bool display_wait() { return false; }
