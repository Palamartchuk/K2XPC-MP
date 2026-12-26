// Pausing a movie (docs/INPUT.md, "Movies"). On the console X skips the intro and the credits. Here START on a controller or the key for PAUSE (Esc) stops the
// movie and shows a menu with one entry, SKIP; X, Enter, Space or a click takes it, START, Esc or O goes back to the movie. The opening film also ends with one of
// those four alone, without the menu: whoever has only a mouse could not get past it, and nobody guessed Esc. The credits do not.
//
// The movie player of the engine has a dozen threads and paces pictures by the sound; stopping only the sound clock or only the decoders leaves it stuttering
// or stopped for good. So the whole game stands still: every game thread waits at its next system call (runtime.cpp, kz_freeze), the sound ports and the game's
// clock stop, and the renderer shows the last picture with the menu. Afterwards nothing has seen time pass. SKIP presses X for the game once it runs again.
#include "runtime.h"
#include "kbm.h"
#include "pad.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

extern std::atomic<bool> audio_paused, audio_hush;                     // audio.cpp
void rsx_pause_progress(float done);                                   // gpu/pause_screen.cpp: the LOADING bar, 0..1
bool pad_host_state(PadState& p);                                      // input.cpp: all controllers, read here and now
void rsx_pause_screen(int state, bool keyboard);                       // gpu/pause_screen.cpp: 0 off, 1 the menu (game frozen), 2 LOADING (game running)
void gcm_skip_vblanks();                                               // gcm.cpp: blanks that passed while frozen are not handed to the game
u32 kbm_presses(int key);                                              // kbm.cpp

static std::mutex lock; static std::string movie_name; static std::atomic<u64> last_picture{ 0 }, skip_until{ 0 }; static std::atomic<bool> paused{ false }, video_open{ false };
static u64 now_ms() { return GetTickCount64(); }
// Only the films: the menu's background and the dummy are movies too, and attract movies end with any button anyway.
// SKIP waits for the game: 1.29's intro takes X only once a timer (18 s of game time; half a second with the port's edit of the page) has run, which its page reports (port_menu.cpp,
// edit_intro, ceTrace("PORTF")). The credits have no timer. Should the report not come, 3 s more stand in for it.
static std::atomic<bool> can_skip{ true }; static std::atomic<u64> film_open_us{ 0 }; static std::atomic<double> intro_wait_s{ 18 };
void movie_intro_wait(double seconds) { intro_wait_s = seconds; }
void movie_opened(const char* path) {
    std::string n = path; size_t s = n.find_last_of("/\\"); if (s != n.npos) n = n.substr(s + 1); std::lock_guard g(lock); movie_name = n;
    if (!_strnicmp(n.c_str(), "GameIntro", 9)) { can_skip = false; film_open_us = kz_guest_us(); } else if (!_strnicmp(n.c_str(), "Credits", 7)) can_skip = true;
}
void movie_can_skip() { if (!can_skip.exchange(true)) kz_log("movie: the game lets the film be skipped now"); }
static double since_open_s() { return (kz_guest_us() - film_open_us) / 1e6; }
static bool ready() { return can_skip || since_open_s() > intro_wait_s + 3; }
void movie_video(bool open) { video_open = open; if (!open) last_picture = 0; }
void movie_picture() { last_picture = now_ms(); }
static bool opening() { std::lock_guard g(lock); return !_strnicmp(movie_name.c_str(), "GameIntro", 9); }
static bool film() {
    if (!video_open || now_ms() - last_picture > 1000) return false; if (opening()) return true; std::lock_guard g(lock); return !_strnicmp(movie_name.c_str(), "Credits", 7);
}
bool movie_paused() { return paused; }
// Every controller read the game makes (input.cpp): during a film X and START are ours; after SKIP the game sees X for a moment.
void movie_filter_pad(PadState& p) {
    if (static const bool off = [] { const char* e = getenv("KZ_MOVIE_FILTER"); return e && *e == '0'; }(); off) return; // tests: the game sees the controller as it is
    // After SKIP the game sees X tapped (200 ms down, 200 ms up) until the film has closed, three seconds at most: SKIP is offered only once
    // the game takes X (ready()), so the first press ends the film.
    if (const u64 now = now_ms(); now < skip_until) { if (!video_open) { skip_until = 0; return; } if ((now / 200) % 2 == 0) p.d2 |= 0x40; else p.d2 &= ~0x40; p.d1 &= ~8; return; }
    if (film()) { p.d2 &= ~0x40; p.d1 &= ~8; }
}
static void set_paused(bool on, bool keyboard) {
    if (on == paused) return;
    if (on) { kz_freeze(true); kz_clock_stop(true); audio_paused = true; rsx_pause_screen(1, keyboard); kz_log("movie: paused (%s)", movie_name.c_str()); }
    else { rsx_pause_screen(0, keyboard); gcm_skip_vblanks(); audio_paused = false; kz_clock_stop(false); kz_freeze(false); kz_log("movie: goes on"); }
    paused = on;
}
void movie_pause_start() {
    if (const char* e = getenv("KZ_MOVIE_FILTER"); e && *e == '0') return;      // tests: no pause either, the game alone decides
    std::thread([] {
        SetThreadDescription(GetCurrentThread(), L"movie pause"); bool start = false, cross = false, circle = false, loading = false, at_once = false, keyboard = false; u32 keys[5]{}; u64 skipped_at = 0;
        const int watch[5] = { kbm_binding(A_PAUSE), 0x1C, 0x39, KEY_MOUSE1, 0x01 };
        auto skip = [&](bool pad) { skipped_at = now_ms(); skip_until = skipped_at + 3000; set_paused(false, !pad); kz_log("movie: skipped (%s)", pad ? "X" : "Enter, Space or a click"); };
        for (;;) {
            Sleep(8); PadState p; pad_host_state(p); const bool s = p.d1 & 8, x = p.d2 & 0x40, o = p.d2 & 0x20, s_hit = s && !start, x_hit = x && !cross, o_hit = o && !circle; start = s; cross = x; circle = o;
            bool k[5]; for (int i = 0; i < 5; i++) { const u32 n = kbm_presses(watch[i]); k[i] = n != keys[i]; keys[i] = n; } // Esc counts as PAUSE if that is bound elsewhere
            const bool back = k[0] || k[4], take = k[1] || k[2] || k[3];
            if (skipped_at && !video_open) { kz_log("movie: closed %.1f s after SKIP", (now_ms() - skipped_at) / 1000.0); skipped_at = 0; }
            if (loading) { // before the game takes X: the menu shows LOADING over the film, which plays on unheard, as the game's timer must run
                auto leave = [&] { loading = false; audio_hush = false; rsx_pause_screen(0, keyboard); }; if (x_hit || take) { at_once = true; keyboard = take; }
                if (!film()) { leave(); continue; }
                if (ready()) { leave(); if (at_once) skip(!keyboard); else set_paused(true, keyboard); continue; } // now a pause like any other, with SKIP, or the end of the film
                rsx_pause_progress((float)std::min(1.0, since_open_s() / intro_wait_s));
                if (s_hit || back || o_hit) { leave(); kz_log("movie: back to the film"); }
                continue;
            }
            if (!paused) {
                const bool now = !s_hit && !back && (x_hit || take); if ((s_hit || back || now) && film() && (!now || opening())) {
                    if (ready()) { if (now) skip(x_hit); else set_paused(true, back); }
                    else { loading = true; at_once = now; keyboard = back || (now && take); audio_hush = true; rsx_pause_progress((float)std::min(1.0, since_open_s() / intro_wait_s)); rsx_pause_screen(2, keyboard); kz_log("movie: LOADING, SKIP in %.1f s of the film", std::max(0.0, intro_wait_s - since_open_s())); }
                }
                continue;
            }
            if (s_hit || back || o_hit) set_paused(false, back);
            else if (x_hit || take) skip(x_hit);
        }
    }).detach();
}
