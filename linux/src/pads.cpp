// Controllers on Linux, through SDL: it knows the PlayStation ones over USB and Bluetooth (with their motion sensors), Xbox and other pads, and the virtual pad that Steam makes of the Deck's own controls.
// This is what ds4.cpp and ps3pad.cpp do on Windows (PlayStation controllers), and what XInput does there (all others).
#include "pads.h"
#include <windows.h>
#include "sdl_start.h"
#include "../../runtime/src/gyro.h"
#include "../../runtime/src/pad.h"
#include "../../runtime/src/runtime.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>
#include <vector>

static std::mutex start_lock; bool sdl_start(SDL_InitFlags what) {
    std::lock_guard g(start_lock); static const bool hints = [] { SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1"); SDL_SetHint(SDL_HINT_AUTO_UPDATE_JOYSTICKS, "0"); SDL_SetHint(SDL_HINT_APP_NAME, "Killzone 2"); SDL_SetHint(SDL_HINT_APP_ID, "k2xpc"); SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "Game"); SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0"); return true; }(); (void)hints; return SDL_InitSubSystem(what);
}
static uint16_t ps3_axis(float v) { return (uint16_t)std::clamp((int)std::lround(512.0f + v), 0, 1023); }
void pad_tilt(PadState& s, float t) { const float a = std::clamp(t, -1.0f, 1.0f) * 1.5707963f; s.sx = ps3_axis(113.0f * std::sin(a)); s.sy = ps3_axis(-113.0f * std::cos(a)); }

struct Pad { SDL_JoystickID id; SDL_Gamepad* g; const char* kind; PadState st; uint8_t small = 0, large = 0; bool changed = false; uint64_t sent = 0; bool deck = false, senses = false; GyroSense* turned = nullptr; }; // deck: a Steam Deck's own controls or a Steam Controller of 2026
static std::mutex lock; static std::vector<Pad> pads;
static const char* kind_of(SDL_Gamepad* g) { switch (SDL_GetGamepadType(g)) { case SDL_GAMEPAD_TYPE_PS3: return "PS3"; case SDL_GAMEPAD_TYPE_PS4: return "PS4"; case SDL_GAMEPAD_TYPE_PS5: return "PS5"; default: return nullptr; } }
static void read(Pad& p) {
    SDL_Gamepad* const g = p.g; PadState s; auto b = [&](SDL_GamepadButton k) { return SDL_GetGamepadButton(g, k) ? 1 : 0; }; auto ax = [&](SDL_GamepadAxis a) { return (uint8_t)((SDL_GetGamepadAxis(g, a) + 32768) >> 8); }; auto tr = [&](SDL_GamepadAxis a) { return (uint8_t)std::clamp(SDL_GetGamepadAxis(g, a) / 128, 0, 255); };
    s.lx = ax(SDL_GAMEPAD_AXIS_LEFTX); s.ly = ax(SDL_GAMEPAD_AXIS_LEFTY); s.rx = ax(SDL_GAMEPAD_AXIS_RIGHTX); s.ry = ax(SDL_GAMEPAD_AXIS_RIGHTY); s.l2 = tr(SDL_GAMEPAD_AXIS_LEFT_TRIGGER); s.r2 = tr(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    s.d1 = (uint8_t)(b(SDL_GAMEPAD_BUTTON_BACK) | (p.kind ? b(SDL_GAMEPAD_BUTTON_TOUCHPAD) : 0) | b(SDL_GAMEPAD_BUTTON_LEFT_STICK) << 1 | b(SDL_GAMEPAD_BUTTON_RIGHT_STICK) << 2 | b(SDL_GAMEPAD_BUTTON_START) << 3 | b(SDL_GAMEPAD_BUTTON_DPAD_UP) << 4 | b(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) << 5 | b(SDL_GAMEPAD_BUTTON_DPAD_DOWN) << 6 | b(SDL_GAMEPAD_BUTTON_DPAD_LEFT) << 7);
    s.d2 = (uint8_t)((s.l2 > 30) | (s.r2 > 30) << 1 | b(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) << 2 | b(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) << 3 | b(SDL_GAMEPAD_BUTTON_NORTH) << 4 | b(SDL_GAMEPAD_BUTTON_EAST) << 5 | b(SDL_GAMEPAD_BUTTON_SOUTH) << 6 | b(SDL_GAMEPAD_BUTTON_WEST) << 7);
    float a[3], w[3]; if (SDL_GamepadSensorEnabled(g, SDL_SENSOR_ACCEL) && SDL_GetGamepadSensorData(g, SDL_SENSOR_ACCEL, a, 3) && (a[0] || a[1] || a[2])) { // m/s2, the axes and signs of a DualShock 4 (ds4.cpp)
        const float k = -113.0f / SDL_STANDARD_GRAVITY; s.sx = ps3_axis(k * a[0]); s.sy = ps3_axis(k * a[1]); s.sz = ps3_axis(k * a[2]); if (SDL_GetGamepadSensorData(g, SDL_SENSOR_GYRO, w, 3)) s.sg = ps3_axis(-(123.0f / 90.0f) * w[1] * 57.29578f); s.motion = true;
        if (p.turned && SDL_GetGamepadSensorData(g, SDL_SENSOR_GYRO, w, 3)) { for (int i = 0; i < 3; i++) { w[i] *= 57.29578f; a[i] /= SDL_STANDARD_GRAVITY; } timespec t; clock_gettime(CLOCK_MONOTONIC, &t); gyro_add(p.turned, w, a, (double)t.tv_sec + t.tv_nsec * 1e-9); }
    } else if ((s.d2 & 12) == 12) pad_tilt(s, SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX) / 32768.0f); // no motion sensors: while both shoulder buttons are held (the grip the game asks for at valves) the left stick turns the pad
    p.st = s;
}
static void scan() { // they may come and go
    int n = 0; SDL_JoystickID* ids = SDL_GetGamepads(&n); std::lock_guard l(lock);
    for (size_t i = 0; i < pads.size();) { if (SDL_GamepadConnected(pads[i].g)) { i++; continue; } kz_log("controller gone: %s", SDL_GetGamepadName(pads[i].g)); SDL_CloseGamepad(pads[i].g); pads.erase(pads.begin() + i); }
    for (int i = 0; ids && i < n; i++) if (std::none_of(pads.begin(), pads.end(), [&](const Pad& p) { return p.id == ids[i]; })) if (SDL_Gamepad* g = SDL_OpenGamepad(ids[i])) {
        SDL_SetGamepadSensorEnabled(g, SDL_SENSOR_ACCEL, true); SDL_SetGamepadSensorEnabled(g, SDL_SENSOR_GYRO, true); pads.push_back({ ids[i], g, kind_of(g) }); Pad& p = pads.back(); const int made = SDL_GetGamepadVendor(g) == 0x28DE ? SDL_GetGamepadProduct(g) : 0; p.deck = made == 0x1205 || (made >= 0x1302 && made <= 0x1305); p.senses = SDL_GamepadHasSensor(g, SDL_SENSOR_ACCEL) && SDL_GamepadHasSensor(g, SDL_SENSOR_GYRO); if (p.senses) p.turned = gyro_new(); const char* name = SDL_GetGamepadName(g); kz_log("controller: %s (%s, %04X:%04X)%s", name ? name : "?", pads.back().kind ? pads.back().kind : "Xbox layout", SDL_GetGamepadVendor(g), SDL_GetGamepadProduct(g), SDL_GamepadHasSensor(g, SDL_SENSOR_ACCEL) ? ", with motion sensors" : ""); }
    SDL_free(ids);
}
static void rumble(Pad& p, uint64_t now) { // SDL's runs out by itself; one that goes on is asked for again
    const bool on = p.small || p.large; if (!p.changed && !(on && now - p.sent > 2000)) return; p.changed = false; p.sent = now; SDL_RumbleGamepad(p.g, (Uint16)(p.large * 257), (Uint16)(p.small ? 65535 : 0), on ? 5000 : 0);
}
static void pads_main() {
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH); if (!sdl_start(SDL_INIT_GAMEPAD)) { kz_log("controllers: SDL cannot start (%s)", SDL_GetError()); return; } SDL_SetGamepadEventsEnabled(false); SDL_SetJoystickEventsEnabled(false);
    for (uint64_t next = 0;; SDL_DelayNS(2000000)) { SDL_UpdateGamepads(); const uint64_t now = SDL_GetTicks(); if (now >= next) { next = now + 500; scan(); } std::lock_guard g(lock); for (auto& p : pads) { read(p); rumble(p, now); } } // the Deck's own controls report 250 times a second
}
void ds4_start() { static std::once_flag o; std::call_once(o, [] { std::thread(pads_main).detach(); for (int i = 0; i < 100; i++) { { std::lock_guard g(lock); if (!pads.empty()) return; } SDL_Delay(5); } }); } // the first look takes a moment; the game asks what is there right away
static Pad* at(int i, bool ps) { for (auto& p : pads) if ((p.kind != nullptr) == ps && !i--) return &p; return nullptr; }
static int count(bool ps) { std::lock_guard g(lock); int n = 0; for (auto& p : pads) n += (p.kind != nullptr) == ps; return n; }
static bool get(int i, bool ps, PadState& s) { std::lock_guard g(lock); const Pad* p = at(i, ps); if (!p) return false; s = p->st; return true; }
static void shake(int i, bool ps, uint8_t small, uint8_t large) { std::lock_guard g(lock); if (Pad* p = at(i, ps)) { p->changed |= p->small != small || p->large != large; p->small = small; p->large = large; } }
int ds4_count() { return count(true); } bool ds4_get(int i, PadState& s) { return get(i, true, s); } void ds4_rumble(int i, uint8_t small, uint8_t large) { shake(i, true, small, large); } const char* ds4_kind(int i) { std::lock_guard g(lock); const Pad* p = at(i, true); return p ? p->kind : nullptr; }
int xpad_kind(int i) { std::lock_guard g(lock); const Pad* p = at(i, false); return p && p->deck ? 3 : 2; } bool steam_deck_pad() { std::lock_guard g(lock); return std::any_of(pads.begin(), pads.end(), [](const Pad& p) { return p.deck && !p.senses; }); }
int xpad_count() { return count(false); } bool xpad_get(int i, PadState& s) { return get(i, false, s); } void xpad_rumble(int i, uint8_t small, uint8_t large) { shake(i, false, small, large); }
