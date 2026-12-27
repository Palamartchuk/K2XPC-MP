// The display's refresh rate and size, from SDL, and its refreshes themselves, from the kernel. See runtime/src/display_sync.h and docs/PC_SETTINGS.md, "The frame rate".
#include "../../runtime/src/display_sync.h"
#include "../../runtime/src/runtime.h"
#include "sdl_start.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <vector>
#include <cerrno>
#include <cmath>
#include <ctime>
#include <mutex>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <libdrm/drm.h>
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
bool display_wait() { return false; }

// ---- Following the screen. The kernel tells when a screen last began a refresh (DRM_IOCTL_WAIT_VBLANK, asked for "none further": it answers at once, to the microsecond), whatever compositor
// is running and without rights beyond those of the person at the screen. The engine's blanks come from the timer in gcm.cpp as before; display_next says when the next one is due, so that they keep to
// a whole number of refreshes. Where in the refresh they lie matters as much: the compositor takes the newest finished picture shortly before each refresh, and frames that are finished at about that
// moment are shown one refresh early or late by chance. So the times at which the GPU finishes frames are watched, and the blanks shifted until that moment lies in the widest gap between them.
// A screen with a variable refresh shows frames as they come: its refreshes are not a whole number of periods apart, and it is not followed. KZ_DISPLAY_SYNC=0: never; 1: also without a window.
namespace {

const double pretend = [] { const char* e = getenv("KZ_PRETEND_HZ"); return e ? atof(e) : 0.0; }(); // tests: a screen of that refresh; negative: a variable one
struct Pipe { int card, index; u32 crtc; double hz; u32 w, h; };
int fd = -1; Pipe at; bool variable; u32 calls; double period, last_blank; u32 last_seq; bool known; u32 odd, seen; double real; // the vertical blank thread's own
std::mutex done_lock; double done[64]; u32 dones; double tick; // under it: when frames were finished, against the blank before them
double shift; bool shifted; u32 looked;                         // where the engine's blanks are to be, after a refresh
int call(int f, unsigned long what, void* a) { int r; do r = ioctl(f, what, a); while (r == -1 && (errno == EINTR || errno == EAGAIN)); return r; }
bool mode_of(int f, u32 crtc, Pipe& p) { drm_mode_crtc c{}; c.crtc_id = crtc; if (call(f, DRM_IOCTL_MODE_GETCRTC, &c) || !c.mode_valid || !c.mode.htotal || !c.mode.vtotal) return false; if (pretend) { p.crtc = crtc; p.w = c.mode.hdisplay; p.h = c.mode.vdisplay; p.hz = std::fabs(pretend); return true; }
    p.crtc = crtc; p.w = c.mode.hdisplay; p.h = c.mode.vdisplay; p.hz = c.mode.clock * 1000.0 / ((double)c.mode.htotal * c.mode.vtotal) * (c.mode.flags & DRM_MODE_FLAG_INTERLACE ? 2 : 1) / (c.mode.flags & DRM_MODE_FLAG_DBLSCAN ? 2 : 1) / std::max<int>(c.mode.vscan, 1); return p.hz > 10; }
int card(int n) { char path[32]; snprintf(path, sizeof path, "/dev/dri/card%d", n); const int f = open(path, O_RDWR | O_CLOEXEC | O_NONBLOCK); if (f >= 0) ioctl(f, DRM_IOCTL_DROP_MASTER, 0); return f; } // whoever opens a card first may set its modes: never us
bool blank(double& t, u32& seq) { // when the last refresh began, in seconds of CLOCK_MONOTONIC
    if (pretend) { timespec c; clock_gettime(CLOCK_MONOTONIC, &c); const double hz = std::fabs(pretend), now = c.tv_sec + c.tv_nsec / 1e9, n = std::floor(now * hz); t = n / hz; seq = (u32)(u64)n; if (pretend < 0) t += (double)((u64)n * 7919 % 97) / 97 * .4 / hz - .4 / hz; return true; }
    drm_wait_vblank v{}; v.request.type = (drm_vblank_seq_type)(_DRM_VBLANK_RELATIVE | (at.index == 1 ? _DRM_VBLANK_SECONDARY : at.index << _DRM_VBLANK_HIGH_CRTC_SHIFT)); v.request.sequence = 0;
    if (call(fd, DRM_IOCTL_WAIT_VBLANK, &v)) return false; t = v.reply.tval_sec + v.reply.tval_usec / 1e6; seq = v.reply.sequence; return t > 0; }
void shut() { if (fd >= 0) close(fd); fd = -1; known = false; real = 0; }
bool find() { // the screen the window is on: the only one that is lit, or the one with the size and refresh SDL tells
    shut(); variable = false; odd = seen = 0; shifted = false; std::vector<Pipe> all;
    for (int n = 0; n < 8; n++) { const int f = card(n); if (f < 0) continue; u32 ids[32]; drm_mode_card_res r{}; r.crtc_id_ptr = (uintptr_t)ids; r.count_crtcs = 32;
        if (!call(f, DRM_IOCTL_MODE_GETRESOURCES, &r)) for (u32 i = 0; i < std::min(r.count_crtcs, 32u); i++) { Pipe p{ n, (int)i }; if (mode_of(f, ids[i], p)) all.push_back(p); } close(f); }
    if (all.empty()) return false; const double hz = refresh; const u64 s = size; const u32 w = (u32)(s >> 32), h = (u32)s; const Pipe* best = nullptr; double worst = 1e9;
    for (auto& p : all) { const bool same = (p.w == w && p.h == h) || (p.w == h && p.h == w); const double off = std::fabs(p.hz - hz) + (same ? 0 : 1); if (all.size() > 1 && std::fabs(p.hz - hz) > 0.6) continue; if (off < worst) { worst = off; best = &p; } }
    if (!best) return false; at = *best; fd = card(at.card); double t; u32 q; if (fd < 0 || !blank(t, q)) { shut(); return false; } period = 1 / at.hz; real = at.hz; return true;
}
bool look_now(double now) { // the newest refresh and the time between two
    double t; u32 q; if (!blank(t, q)) { shut(); return false; }
    if (known && q != last_seq) { const double d = t - last_blank, n = std::round(d * at.hz); if (n >= 1 && n < 200) { const double p = d / n; const bool even = std::fabs(p * at.hz - 1) < 0.004 && (u32)n == q - last_seq; seen++; odd += !even; if (even) period += (p - period) * (n > 8 ? .1 : .02); }
        if (seen == 128) { const bool v = odd > 24; if (v != variable) { variable = v; kz_log("display: %s", v ? "its refresh is variable: frames keep to an even timer" : "its refresh is fixed again: frames follow it"); } seen = odd = 0; } }
    last_blank = t; last_seq = q; known = true; return now - t < 1; // a screen that is off does not refresh
}
void choose() { // where the blanks should be, from the last frames
    double v[64]; u32 n; { std::lock_guard g(done_lock); if (dones < looked + 24) return; looked = dones; n = std::min(dones, 64u); std::copy(done, done + n, v); } if (n < 24) return;
    for (u32 i = 0; i < n; i++) v[i] -= std::floor(v[i] / period) * period; std::sort(v, v + n);
    const u32 k = (n * 9 + 9) / 10; double least = period, end = 0; for (u32 i = 0; i < n; i++) { const u32 j = i + k - 1; const double a = v[i], b = v[j % n] + (j >= n ? period : 0); if (b - a < least) { least = b - a; end = b; } } // nine frames of ten are finished within `least`, the last of them at `end`
    const double gap = period - least; if (gap < period * .25) return;                   // finished at any time: no place is much better
    const double taken = std::min(.004, period * .25), room = std::clamp(gap * .4, 0.0005, 0.005);  // how long before a refresh the compositor takes the picture; how long before that the frames should be there
    double s = period - taken - room - end; s -= std::floor(s / period) * period; double d = s - shift; d -= std::round(d / period) * period; if (!shifted || std::fabs(d) > .0007) { shift = s; if (static const bool log = getenv("KZ_PRESENT_LOG") != nullptr; log) kz_log("display: frames finish within %.2f ms, the blanks go %.2f ms after a refresh", least * 1000, s * 1000); } shifted = true;
}
}
void display_frame_done(double t) { std::lock_guard g(done_lock); if (tick > 0 && t > tick - .2 && t < tick + .2) done[dones++ % 64] = t - tick; }
double display_follow(bool* sync) {
    *sync = false; look(); static const int way = [] { const char* e = getenv("KZ_DISPLAY_SYNC"); return e ? atoi(e) : 1; }(); if (!way) return refresh;
    if ((calls++ & 63) == 0) { Pipe p = at; // the mode may have changed, or the window moved
        static double told = 0; static u64 was = 0; static u32 idle = 0; const bool moved = told != refresh || was != size;
        if (fd >= 0 && (moved || !mode_of(fd, at.crtc, p) || std::fabs(p.hz - at.hz) > .001)) shut();
        if (moved) idle = 0; if (fd < 0 && idle < 32 && idle++ % 8 == 0) { /* four times: opening a card wakes a laptop's second one */ told = refresh; was = size; static std::string said; char b[160]; if (find()) snprintf(b, sizeof b, "display: screen %d of card%d, %u x %u, refreshes at %.3f Hz: frames follow it where the rates fit", at.index, at.card, at.w, at.h, at.hz); else snprintf(b, sizeof b, "display: its refreshes cannot be followed here; frames keep to a timer"); if (said != b) { said = b; kz_log("%s", b); } } }
    return real ? real : refresh.load();
}
bool display_next(double last, double blanks, double frames, double& next, bool& one) {
    one = false; if (fd < 0 || !look_now(last) || variable) { std::lock_guard g(done_lock); tick = 0; return false; }
    auto fits = [&](double rate) { const double q = at.hz / rate, r = std::round(q); return r >= 1 && std::fabs(q - r) < 0.006 * r ? (int)r : 0; };
    int every = fits(blanks); if (!every && frames < blanks) { every = fits(frames); one = every != 0; } if (!every) { std::lock_guard g(done_lock); tick = 0; return false; }
    if ((calls & 7) == 0) choose(); double e = 0; const double due = last + every * period; e = last_blank + shift - due; e -= std::round(e / period) * period; next = due + std::clamp(e, -.00015, .00015); // slowly: the engine measures its time step
    std::lock_guard g(done_lock); tick = last; return true;
}
