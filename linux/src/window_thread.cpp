#include "sdl_start.h"
#include "../../runtime/src/runtime.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
static std::mutex lock; static std::condition_variable changed; static int state; // 0 not started, 1 starting, 2 there, -1 no display
struct WindowJob { std::function<void()> f; bool* done; }; static std::deque<WindowJob> jobs; static std::thread::id self;
void sdl_window_turn() { for (;;) { WindowJob j; { std::lock_guard g(lock); if (jobs.empty()) return; j = std::move(jobs.front()); jobs.pop_front(); } j.f(); if (j.done) { std::lock_guard g(lock); *j.done = true; changed.notify_all(); } } }
bool sdl_window_thread(std::function<void()> what, bool wait) {
    std::unique_lock g(lock); if (std::this_thread::get_id() == self) { g.unlock(); what(); return true; }
    if (!state) { state = 1; std::thread([] {
        SetThreadDescription(GetCurrentThread(), L"window and input"); const bool ok = sdl_start(SDL_INIT_VIDEO); if (!ok) kz_log("display: none can be opened (%s)", SDL_GetError());
        { std::lock_guard g(lock); state = ok ? 2 : -1; self = std::this_thread::get_id(); changed.notify_all(); } if (!ok) return;
        for (;;) { { std::unique_lock g(lock); if (jobs.empty()) { g.unlock(); SDL_PumpEvents(); g.lock(); } changed.wait_for(g, std::chrono::milliseconds(50), [] { return !jobs.empty(); }); } sdl_window_turn(); } }).detach(); }
    changed.wait(g, [] { return state != 1; }); if (state < 0) return false; bool done = false; jobs.push_back({ std::move(what), wait ? &done : nullptr }); changed.notify_all(); if (wait) changed.wait(g, [&] { return done; }); return true;
}
