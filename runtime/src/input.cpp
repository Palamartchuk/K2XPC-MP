// cellPad on PS4 controllers (ds4.cpp, with real motion sensors) and XInput pads. PS4 controllers take the first ports.
// Keyboard and mouse do not pass through here, except that menus take keys as buttons (kbm.cpp). Port 0 always exists, so the game never asks for a controller.
#include "hle.h"
#include "port_settings.h"
#include "kbm.h"
#include "gyro.h"
#include "stick_zone.h"
#include "pad.h"
#include "pad_map.h"
#include "sysutil.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <cstring>
#include <mutex>
#include <windows.h>
#ifdef _WIN32
#include <xinput.h>
#else
#include "pads.h"
#endif
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <string>
#include <vector>
#pragma comment(lib, "xinput9_1_0.lib")

static std::atomic<bool> pad_on{ false };
static std::atomic<u32> pad_setting[7];
static constexpr u32 PAD_UNINIT = 0x80121103, PAD_PARAM = 0x80121104, PAD_NODEV = 0x80121107;

#ifdef _WIN32
// port -> XInput user index, or -1. Absent users are re-checked once a second, because asking about them is slow.
static int xinput_at(int n) {
    static std::atomic<u64> next[4]; static std::atomic<bool> here[4]; u64 now = GetTickCount64();
    for (int i = 0; i < 4; i++) {
        if (!here[i] && now < next[i]) continue;
        XINPUT_STATE s; here[i] = XInputGetState(i, &s) == ERROR_SUCCESS; if (!here[i]) { next[i] = now + 1000; continue; }
        if (!n--) return i;
    }
    return -1;
}
static bool xinput_read(int user, PadState& p) {
    XINPUT_STATE s; if (XInputGetState(user, &s) != ERROR_SUCCESS) return false;
    auto& g = s.Gamepad; auto on = [&](u32 m) { return (g.wButtons & m) != 0; };
    p.d1 = (u8)(on(XINPUT_GAMEPAD_BACK) | on(XINPUT_GAMEPAD_LEFT_THUMB) << 1 | on(XINPUT_GAMEPAD_RIGHT_THUMB) << 2 | on(XINPUT_GAMEPAD_START) << 3 |
        on(XINPUT_GAMEPAD_DPAD_UP) << 4 | on(XINPUT_GAMEPAD_DPAD_RIGHT) << 5 | on(XINPUT_GAMEPAD_DPAD_DOWN) << 6 | on(XINPUT_GAMEPAD_DPAD_LEFT) << 7);
    p.d2 = (u8)((g.bLeftTrigger > 30) | (g.bRightTrigger > 30) << 1 | on(XINPUT_GAMEPAD_LEFT_SHOULDER) << 2 | on(XINPUT_GAMEPAD_RIGHT_SHOULDER) << 3 |
        on(XINPUT_GAMEPAD_Y) << 4 | on(XINPUT_GAMEPAD_B) << 5 | on(XINPUT_GAMEPAD_A) << 6 | on(XINPUT_GAMEPAD_X) << 7);
    auto ax = [](SHORT v) { return (u8)((v + 32768) >> 8); };
    p.lx = ax(g.sThumbLX); p.ly = 255 - ax(g.sThumbLY); p.rx = ax(g.sThumbRX); p.ry = 255 - ax(g.sThumbRY);
    p.l2 = g.bLeftTrigger; p.r2 = g.bRightTrigger;
    // No motion sensors: while both shoulder buttons are held (the grip the game asks for at valves) the left stick turns the pad.
    if ((p.d2 & 12) == 12) pad_tilt(p, g.sThumbLX / 32768.0f);
    return true;
}
static bool xinput_rumble(int user, u8 small, u8 large) { XINPUT_VIBRATION v{ (WORD)(large * 257), (WORD)(small ? 65535 : 0) }; return XInputSetState(user, &v) == ERROR_SUCCESS; }
bool steam_hid_live(); bool xinput_there() { return xinput_at(0) >= 0; }
static int xinput_kind(int) { return steam_hid_live() ? 3 : 2; } // a Steam Controller, which Steam passes on as an Xbox one, has the Deck's buttons
#else // linux/src/pads.cpp
static int xinput_kind(int i) { return xpad_kind(i); }
static int xinput_at(int n) { return n >= 0 && n < xpad_count() ? n : -1; } static bool xinput_read(int i, PadState& p) { return xpad_get(i, p); } static bool xinput_rumble(int i, u8 small, u8 large) { xpad_rumble(i, small, large); return true; }
#endif
static int dualshocks() { return ds4_count(); }
// KZ_PAD="12:cross,15.5:down*3": presses on port 0 at the given seconds after start, for unattended runs; "60:quit" asks the game to quit. Real pads are then left alone, unless KZ_PAD_REAL is set too.
// "70:walk~8" holds for 8 s. Sticks: walk, back, left step "stepl", "stepr", "lookl", "lookr", "looku", "lookd".
static bool script_read(PadState& p) {
    struct Press { double at; u8 d1, d2; double hold = 0.15; int stick = -1; }; static double quit_at = 1e9; static const std::vector<Press> v = [] {
        std::vector<Press> r; const char* s = getenv("KZ_PAD"); if (!s) return r; kz_log("controller: scripted presses: %s", s);
        static const struct { const char* n; u8 d1, d2; } k[] = { {"select", 1, 0}, {"l3", 2, 0}, {"r3", 4, 0}, {"start", 8, 0}, {"up", 16, 0}, {"right", 32, 0}, {"down", 64, 0}, {"left", 128, 0}, {"l2", 0, 1}, {"r2", 0, 2}, {"l1", 0, 4}, {"r1", 0, 8}, {"triangle", 0, 16}, {"circle", 0, 32}, {"cross", 0, 64}, {"square", 0, 128} };
        for (std::string t = s; !t.empty();) { size_t c = t.find(','); std::string e = t.substr(0, c); t = c == t.npos ? "" : t.substr(c + 1); if (size_t z = e.find(":quit"); z != e.npos) { quit_at = atof(e.c_str()); r.push_back({ 1e9, 0, 0 }); continue; } size_t q = e.find(':'), m = e.find('*'); bool ok = false; double hold = 0.15; if (size_t h = e.find('~'); h != e.npos) { hold = atof(e.c_str() + h + 1); e.resize(h); }
            static const char* const sticks[] = { "walk", "back", "stepl", "stepr", "lookl", "lookr", "looku", "lookd" }; if (q != e.npos) for (int i = 0; i < 8; i++) if (e.substr(q + 1) == sticks[i]) { r.push_back({ atof(e.c_str()), 0, 0, hold, i }); ok = true; }
            if (q != e.npos) for (auto& b : k) if (e.substr(q + 1, m == e.npos ? m : m - q - 1) == b.n) { for (int i = 0, n = m == e.npos ? 1 : atoi(e.c_str() + m + 1); i < n; i++) r.push_back({ atof(e.c_str()) + i * 0.4, b.d1, b.d2, hold }); ok = true; }
            if (!ok) kz_fatal(nullptr, "KZ_PAD: cannot read \"%s\"", e.c_str()); }
        return r; }();
    if (v.empty()) return false; static const u64 t0 = GetTickCount64(); double t = (GetTickCount64() - t0) / 1000.0; if (t >= quit_at) sysutil_request_exit();
    for (auto& k : v) if (t >= k.at && t < k.at + k.hold) { p.d1 |= k.d1; p.d2 |= k.d2;
        switch (k.stick) { case 0: p.ly = 0; break; case 1: p.ly = 255; break; case 2: p.lx = 0; break; case 3: p.lx = 255; break; case 4: p.rx = 64; break; case 5: { static const int v = getenv("KZ_TEST_RX") ? atoi(getenv("KZ_TEST_RX")) : 192; p.rx = (u8)v; break; } case 6: p.ry = 64; break; case 7: p.ry = 192; break; } } return true;
}
// KZ_PAD_LIVE=file: the words in this file are held for as long as they stand there ("walk lookr", "start"), so a running game can be steered step by step.
static bool live_read(PadState& p) {
    static const char* path = getenv("KZ_PAD_LIVE"); if (!path) return false; static std::mutex m; static u64 next; static PadState now; static float turn, spin[2], lean; std::lock_guard g(m);
    if (u64 t = GetTickCount64(); t >= next) {
        next = t + 15; char w[256] = ""; if (FILE* f = fopen(path, "rb")) { size_t n = fread(w, 1, 255, f); w[n] = 0; fclose(f); } now = {}; turn = spin[0] = spin[1] = lean = 0;
        static const struct { const char* n; u8 d1, d2, lx, ly, rx, ry; } k[] = { {"select", 1}, {"l3", 2}, {"r3", 4}, {"start", 8}, {"up", 16}, {"right", 32}, {"down", 64}, {"left", 128}, {"l2", 0, 1}, {"r2", 0, 2}, {"l1", 0, 4}, {"r1", 0, 8}, {"triangle", 0, 16}, {"circle", 0, 32}, {"cross", 0, 64}, {"square", 0, 128}, {"l3", 2}, {"r3", 4},
            {"walk", 0, 0, 128, 1}, {"back", 0, 0, 128, 255}, {"stepl", 0, 0, 1, 128}, {"stepr", 0, 0, 255, 128}, {"lookl", 0, 0, 0, 0, 48, 128}, {"lookr", 0, 0, 0, 0, 208, 128}, {"looku", 0, 0, 0, 0, 128, 64}, {"lookd", 0, 0, 0, 0, 128, 192} };
        for (char* s = strtok(w, " \r\n"); s; s = strtok(nullptr, " \r\n")) { if (!strcmp(s, "quit")) sysutil_request_exit(); if (!strncmp(s, "rx/", 3)) now.rx = (u8)atoi(s + 3); if (!strncmp(s, "ry/", 3)) now.ry = (u8)atoi(s + 3); if (!strncmp(s, "lx/", 3)) now.lx = (u8)atoi(s + 3); if (!strncmp(s, "ly/", 3)) now.ly = (u8)atoi(s + 3); /* tests: the sticks at this value */ if (!strncmp(s, "gx/", 3)) spin[0] = (float)atof(s + 3); if (!strncmp(s, "gy/", 3)) spin[1] = (float)atof(s + 3); /* the controller itself turned right and up about its own axes, degrees a second */ if (!strncmp(s, "lean/", 5)) lean = (float)atof(s + 5) / 57.29578f; /* held with its right side so many degrees down */ if (!strcmp(s, "tiltr")) turn = .5f; if (!strcmp(s, "tiltl")) turn = -.5f; for (auto& b : k) if (!strcmp(s, b.n)) { now.d1 |= b.d1; now.d2 |= b.d2; if (b.lx && b.lx != 128) now.lx = b.lx == 1 ? 0 : b.lx; if (b.ly && b.ly != 128) now.ly = b.ly == 1 ? 0 : b.ly; if (b.rx && b.rx != 128) now.rx = b.rx; if (b.ry && b.ry != 128) now.ry = b.ry; } }
    }
    if (gfx_now(GFX_GYRO)) { static GyroSense* const s = gyro_new(); LARGE_INTEGER t, hz; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&hz); const float w[3] = { spin[1], -spin[0], 0 }, a[3] = { -sinf(lean), cosf(lean), 0 }; gyro_add(s, w, a, (double)t.QuadPart / hz.QuadPart); }
    if (turn) pad_tilt(p, turn); p.d1 |= now.d1; p.d2 |= now.d2; if (p.d2 & 1) p.l2 = 255; if (p.d2 & 2) p.r2 = 255; /* the engine goes by how far these two are pressed */ if (now.lx != 128) p.lx = now.lx; if (now.ly != 128) p.ly = now.ly; if (now.rx != 128) p.rx = now.rx; if (now.ry != 128) p.ry = now.ry; return true;
}
// Which kind of controller did something last: 1 a PS4 controller, 2 an XInput one (an Xbox controller), 3 a Steam Deck's own controls. The prompts follow it (kbm.cpp). Before any is used: an XInput one when no PS4 controller is there.
static std::atomic<int> last_kind{ 0 };
static bool doing(const PadState& p) { auto off = [](u8 v) { return v < 80 || v > 176; }; return p.d1 || p.d2 || off(p.lx) || off(p.ly) || off(p.rx) || off(p.ry); }
int pad_prompts() { // 0 the game's own PlayStation buttons, 2 Xbox ones, 3 a Steam Deck's
    if (static const char* e = getenv("KZ_PROMPTS"); e) return !strcmp(e, "xbox") ? 2 : !strcmp(e, "deck") ? 3 : 0; // tests: KZ_PROMPTS=xbox, =deck or =ps
    if (int k = last_kind) return k == 1 ? 0 : k; static std::atomic<u64> next; static std::atomic<int> x; if (u64 t = GetTickCount64(); t >= next) { next = t + 1000; x = dualshocks() == 0 && xinput_at(0) >= 0 ? xinput_kind(xinput_at(0)) : 0; } return x;
}
static void zones(PadState& p) { stick_zone(p.lx, p.ly, gfx_now(GFX_ZONE_LEFT)); stick_zone(p.rx, p.ry, gfx_now(GFX_ZONE_RIGHT)); } // LEFT and RIGHT STICK DEADZONE, for every kind of controller: all are read through here
bool pad_mine(); // two_copies.cpp
static bool port_read2(int port, PadState& p) {
    if (!pad_mine()) { PadState q; const int n = dualshocks(); return port < n ? ds4_get(port, q) : xinput_at(port - n) >= 0; } // still connected, nothing pressed
    int n = dualshocks(); if (port < n) { const bool r = ds4_get(port, p); if (r) zones(p); if (r && doing(p)) last_kind = 1; return r; }
    int u = xinput_at(port - n); const bool r = u >= 0 && xinput_read(u, p); if (r) zones(p); if (r && doing(p)) last_kind = xinput_kind(u); return r;
}
bool pad_host_state(PadState& p) { // every controller now, for a menu of the port while the game stands still
    p = {}; if (getenv("KZ_PAD") || getenv("KZ_PAD_LIVE")) { script_read(p); live_read(p); zones(p); if (!getenv("KZ_PAD_REAL")) return true; }
    // Buttons of all controllers together; of each stick axis, the one pushed furthest from the middle (the direct controller turning in kbm.cpp reads the right stick here)
    auto outer = [](u8 a, u8 b) { return std::abs(b - 128) > std::abs(a - 128) ? b : a; };
    for (int i = 0; i < 4; i++) { PadState q; if (port_read2(i, q)) { p.d1 |= q.d1; p.d2 |= q.d2; p.lx = outer(p.lx, q.lx); p.ly = outer(p.ly, q.ly); p.rx = outer(p.rx, q.rx); p.ry = outer(p.ry, q.ry); p.l2 = std::max(p.l2, q.l2); p.r2 = std::max(p.r2, q.r2); } } return true;
}
void movie_filter_pad(PadState& p); // movie_pause.cpp
static bool scripted() { static const bool s = (getenv("KZ_PAD") || getenv("KZ_PAD_LIVE")) && !getenv("KZ_PAD_REAL"); return s; }
static bool port_read(int port, PadState& p) {
    if (scripted()) { if (port) return false; script_read(p); live_read(p); zones(p); } else { bool r = port_read2(port, p); if (port) return r; script_read(p); }
    auto off = [](u8 v) { return v < 80 || v > 176; }; if (p.d1 || p.d2 || off(p.lx) || off(p.ly) || off(p.rx) || off(p.ry)) kbm_pad_used(); if (!port) pad_capture(p); /* a row of CONTROLLER waits for a button: the menu does not see it */ kbm_menu_pad(p); if (!port) movie_filter_pad(p);
    if (static const bool lat = getenv("KZ_LATENCY") != nullptr; lat && !port) { static bool was; const bool on = p.rx > 140 || p.rx < 116; if (on && !was) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("lat input %lld", q.QuadPart); } was = on; }
    return true;
}

HLE(cellPadInit) { if (pad_on.exchange(true)) RET(0x80121101); if (!scripted()) ds4_start(); RET(OK); } // error: already initialised
HLE(cellPadEnd) { for (int i = 0; i < 4; i++) ds4_rumble(i, 0, 0); pad_on = false; RET(OK); }
HLE(cellPadGetInfo2) { // {max, now, system info, status[7], setting[7], capability[7], type[7]}
    if (!pad_on) RET(PAD_UNINIT);
    u32 o = A32(0), now = 0; memset(P(o), 0, 124); st32(P(o), 7); PadState s;
    for (u32 i = 0; i < 7; i++) if (port_read((int)i, s)) { now++; st32(P(o + 12 + i * 4), 1); st32(P(o + 40 + i * 4), pad_setting[i]); st32(P(o + 68 + i * 4), 0x1F); } // PS3 conforming, pressure, sensor, HP analog, rumble
    static std::atomic<u32> last{ ~0u }; if (last.exchange(now) != now) kz_log("controllers: %u (%d PlayStation)", now, dualshocks());
    st32(P(o + 4), now); RET(OK);
}
HLE(cellPadSetPortSetting) { if (!pad_on) RET(PAD_UNINIT); if (A32(0) > 6) RET(PAD_PARAM); pad_setting[A32(0)] = A32(1); RET(OK); }
HLE(cellPadGetData) { // (port, {s32 length, u16 button[64]}*)
    if (!pad_on) RET(PAD_UNINIT); u32 port = A32(0), o = A32(1); if (port > 6 || !o) RET(PAD_PARAM);
    PadState s; if (!port_read((int)port, s)) { st32(P(o), 0); RET(PAD_NODEV); }
    u16 b[24] = { 0, 0, s.d1, s.d2, s.rx, s.ry, s.lx, s.ly }; auto full = [](int v) { return (u16)(v ? 255 : 0); };
    b[8] = full(s.d1 & 0x20); b[9] = full(s.d1 & 0x80); b[10] = full(s.d1 & 0x10); b[11] = full(s.d1 & 0x40);                  // right, left, up, down
    b[12] = full(s.d2 & 0x10); b[13] = full(s.d2 & 0x20); b[14] = full(s.d2 & 0x40); b[15] = full(s.d2 & 0x80);                // triangle, circle, cross, square
    b[16] = full(s.d2 & 4); b[17] = full(s.d2 & 8); b[18] = s.d2 & 1 ? s.l2 : 0; b[19] = s.d2 & 2 ? s.r2 : 0;                  // L1, R1, L2, R2
    if (s.pressure) for (int i = 0; i < 12; i++) b[8 + i] = pad_pressure(b[8 + i], s.press[i]);                                 // a PS3 controller says how hard
    b[20] = s.sx; b[21] = s.sy; b[22] = s.sz; b[23] = s.sg;
    st32(P(o), 24); for (int i = 0; i < 24; i++) st16(P(o + 4 + i * 2), b[i]); RET(OK);
}
// VIBRATION OFF (PC SETTINGS > CONTROLLER): the motors stay still; the game is told it worked.
void pad_rumble_stop() { for (int i = 0; i < 4; i++) { ds4_rumble(i, 0, 0); xinput_rumble(i, 0, 0); } }
HLE(cellPadSetActDirect) { // (port, {u8 small motor on/off, u8 large motor 0..255}*)
    if (!pad_on) RET(PAD_UNINIT); u32 port = A32(0); if (port > 6) RET(PAD_PARAM); u8* p = P(A(1)); int n = dualshocks(); u8 off[2] = { 0, 0 }; if (!port_settings().vibration || !pad_mine()) p = off;
    if ((int)port < n) { ds4_rumble((int)port, p[0], p[1]); RET(OK); }
    int u = xinput_at((int)port - n); if (u < 0) RET(PAD_NODEV);
    RET(xinput_rumble(u, p[0], p[1]) ? OK : PAD_NODEV);
}
HLE(cellKbInit) { RET(OK); }
HLE(cellKbEnd) { RET(OK); }
HLE(cellKbGetInfo) { u32 o = A32(0); memset(P(o), 0, 12 + 127); st32(P(o), 127); RET(OK); }
HLE(cellMouseInit) { RET(OK); }
HLE(cellMouseEnd) { RET(OK); }
HLE(cellMouseGetInfo) { u32 o = A32(0); memset(P(o), 0, 12 + 127 * 5); st32(P(o), 127); RET(OK); }
