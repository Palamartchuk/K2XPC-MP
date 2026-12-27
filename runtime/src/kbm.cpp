#include "kbm.h"
#include "steam_pad.h"
#include "cheats.h"
#include "gpu/icons.h"
#include "hands.h"
#include "hle.h"
#include "pad.h"
#include "pad_map.h"
#include "pad_share.h"
#include "stick_curve.h"
#include "port_settings.h"
#include "trophy.h"
#include "trophy_rows.h"
#include "port_text.h"
#include "services.h"
#include "sysutil.h"
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <mutex>
#include <thread>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

// ---- what can be bound. `fn` are the engine's own actions (its EDeviceFunction), which its code asks for one by one.
const ActInfo kbm_actions[A_COUNT] = {
    { "forward", "MOVE FORWARD", 0x11 }, { "back", "MOVE BACKWARD", 0x1F }, { "left", "MOVE LEFT", 0x1E }, { "right", "MOVE RIGHT", 0x20 },
    { "fire", "FIRE", KEY_MOUSE1 }, { "aim", "AIM / ZOOM", KEY_MOUSE2 }, { "altfire", "SECONDARY FIRE / DETONATE", KEY_MOUSE3 }, { "reload", "RELOAD / PICK UP WEAPON", 0x13 }, { "use", "USE / INTERACT", 0x12 }, { "switch", "SWITCH / HOLD: WEAPON WHEEL", 0x10 },
    { "crouch", "CROUCH / COVER", 0x2E }, { "sprint", "SPRINT", 0x2A }, { "jump", "JUMP", 0x39 }, { "melee", "MELEE", 0x2F }, { "grenade", "THROW GRENADE", 0x22 },
    { "primary", "PRIMARY WEAPON", 0x02 }, { "sidearm", "SIDEARM", 0x03 }, { "heavy", "HEAVY WEAPON", 0x04 }, { "c4", "EXPLOSIVES", 0x05 }, { "knife", "KNIFE", 0x06 }, { "light", "FLASHLIGHT", 0x21 }, { "zoomin", "SNIPER ZOOM IN", KEY_WHEEL_UP }, { "zoomout", "SNIPER ZOOM OUT", KEY_WHEEL_DOWN },
    { "direction", "SHOW DIRECTION", 0x2D }, { "objectives", "SHOW OBJECTIVES", 0x0F }, { "pause", "PAUSE", 0x01 },
    { "v_fire", "VEHICLE FIRE", KEY_MOUSE1, true }, { "v_fire2", "VEHICLE SECONDARY FIRE", KEY_MOUSE2, true }, { "v_zoom", "VEHICLE ZOOM", KEY_MOUSE3, true }, { "v_brake", "HANDBRAKE / EXO JUMP", 0x39, true }, { "v_boost", "EXO SPRINT", 0x2A, true },
    { "v_view", "VEHICLE CAMERA", 0x2F, true }, { "v_turretl", "TURRET LEFT", 0x10, true }, { "v_turretr", "TURRET RIGHT", 0x12, true }, { "v_exit", "LEAVE VEHICLE", 0x21, true } };
constexpr int FN = 55, A_WHEEL = -2; // A_WHEEL: action 53, the d-pad down, which holds the bar with explosives, grenades and knife on the screen and takes a grenade when let go; pressed again the other kind (the last fight). The key of A_SWITCH, held
static const s8 fn_act[FN] = { // engine action -> ours
    A_FIRE, A_ALTFIRE, A_AIM, -1, A_SPRINT, A_JUMP, A_USE, A_RELOAD, A_GRENADE, A_RELOAD, A_CROUCH, A_CROUCH, -1, A_SWITCH, A_USE, A_LIGHT, A_MELEE, A_ALTFIRE, -1, A_DIRECTION, A_FIRE, A_AIM, -1,
    A_VFIRE, A_VFIRE2, A_FORWARD, A_BACK, A_VBRAKE, A_VTURRETL, A_VTURRETR, A_VEXIT, A_VZOOM, A_VVIEW, A_FORWARD, A_BACK, A_VBRAKE, A_VFIRE, A_VFIRE2, A_VZOOM, A_VVIEW, A_VBRAKE, A_VBOOST, A_VFIRE2, A_VFIRE, A_VFIRE2, A_VZOOM,
    -1, -1, -1, -1, A_OBJECTIVES, A_PAUSE, A_C4, A_WHEEL, A_KNIFE };

static std::atomic<int> bound[A_COUNT];
int kbm_binding(int act) { return bound[act]; }

// ---- names. The table gives what files and scripts use; what the player sees follows the keyboard layout.
static const struct { int key; const char* id, * shown; } key_names[] = {
    { 0x01, "escape", "ESC" }, { 0x0E, "backspace", "BACKSPACE" }, { 0x0F, "tab", "TAB" }, { 0x1C, "enter", "ENTER" }, { 0x1D, "lctrl", "L CTRL" }, { 0x2A, "lshift", "L SHIFT" }, { 0x36, "rshift", "R SHIFT" }, { 0x37, "num*", "NUM *" }, { 0x38, "lalt", "L ALT" }, { 0x39, "space", "SPACE" }, { 0x3A, "capslock", "CAPS LOCK" },
    { 0x3B, "f1", "F1" }, { 0x3C, "f2", "F2" }, { 0x3D, "f3", "F3" }, { 0x3E, "f4", "F4" }, { 0x3F, "f5", "F5" }, { 0x40, "f6", "F6" }, { 0x41, "f7", "F7" }, { 0x42, "f8", "F8" }, { 0x44, "f10", "F10" }, { 0x58, "f12", "F12" },
    { 0x47, "num7", "NUM 7" }, { 0x48, "num8", "NUM 8" }, { 0x49, "num9", "NUM 9" }, { 0x4A, "num-", "NUM -" }, { 0x4B, "num4", "NUM 4" }, { 0x4C, "num5", "NUM 5" }, { 0x4D, "num6", "NUM 6" }, { 0x4E, "num+", "NUM +" }, { 0x4F, "num1", "NUM 1" }, { 0x50, "num2", "NUM 2" }, { 0x51, "num3", "NUM 3" }, { 0x52, "num0", "NUM 0" }, { 0x53, "num.", "NUM ." },
    { 0x11C, "numenter", "NUM ENTER" }, { 0x11D, "rctrl", "R CTRL" }, { 0x135, "num/", "NUM /" }, { 0x138, "ralt", "R ALT" }, { 0x147, "home", "HOME" }, { 0x148, "up", "UP" }, { 0x149, "pageup", "PAGE UP" }, { 0x14B, "left", "LEFT" }, { 0x14D, "right", "RIGHT" }, { 0x14F, "end", "END" }, { 0x150, "down", "DOWN" }, { 0x151, "pagedown", "PAGE DOWN" }, { 0x152, "insert", "INSERT" }, { 0x153, "delete", "DELETE" },
    { KEY_MOUSE1, "mouse1", "MOUSE 1" }, { KEY_MOUSE2, "mouse2", "MOUSE 2" }, { KEY_MOUSE3, "mouse3", "MOUSE 3" }, { KEY_MOUSE4, "mouse4", "MOUSE 4" }, { KEY_MOUSE5, "mouse5", "MOUSE 5" }, { KEY_WHEEL_UP, "wheelup", "WHEEL UP" }, { KEY_WHEEL_DOWN, "wheeldown", "WHEEL DOWN" } };
static const char us_keys[] = "\0\0" "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./"; // scan codes 0..0x35
static std::string key_id(int k) {
    if (!k) return "none"; for (auto& n : key_names) if (n.key == k) return n.id; if (k < (int)sizeof us_keys - 1 && us_keys[k]) return std::string(1, us_keys[k]); char b[16]; snprintf(b, 16, "key%03x", k); return b;
}
static int key_from(const std::string& s) {
    if (s == "none") return 0; for (auto& n : key_names) if (s == n.id) return n.key; if (s.size() == 1) for (int i = 2; i < (int)sizeof us_keys - 1; i++) if (us_keys[i] == s[0]) return i;
    if (s.size() == 6 && !s.compare(0, 3, "key")) { int k = (int)strtol(s.c_str() + 3, nullptr, 16); if (k > 0 && k < KEY_COUNT) return k; } return -1;
}
#ifndef _WIN32
static char letter_of(int k); // kbm_window.inc: what the player's layout has there
#endif
std::string kbm_key_name(int k) {
    if (!k) return "-"; for (auto& n : key_names) if (n.key == k) { // those a keyboard shows as a word or a sign are named in the game's language
        if (k >= KEY_MOUSE1 && k <= KEY_MOUSE5) return std::string(tr("MOUSE")) + " " + std::to_string(k - KEY_MOUSE1 + 1);
        return k == 0x39 || k == 0x148 || k == 0x14B || k == 0x14D || k == 0x150 || k == KEY_WHEEL_UP || k == KEY_WHEEL_DOWN ? tr(n.shown) : n.shown; }
#ifdef _WIN32
    if (k < 0x100) { UINT c = MapVirtualKeyW(MapVirtualKeyW(k, MAPVK_VSC_TO_VK), MAPVK_VK_TO_CHAR) & 0x7FFF; if (c > 32 && c < 127) return std::string(1, (char)c); if (c >= 0xA1 && c < 0x250) { char b[3] = { (char)(0xC0 | c >> 6), (char)(0x80 | (c & 63)) }; return b; } /* the umlauts and accents of other layouts */ if (k < (int)sizeof us_keys - 1 && us_keys[k]) return std::string(1, (char)toupper(us_keys[k])); }
#else
    if (k < 0x100) if (const char c = letter_of(k)) return std::string(1, c); if (k < (int)sizeof us_keys - 1 && us_keys[k]) return std::string(1, (char)toupper(us_keys[k]));
#endif
    char b[16]; snprintf(b, 16, "KEY %02X", k); return b;
}

// ---- events, written by the window thread (or a test script), read by the game at its own pace. Counters never go back, so nothing is lost or seen twice.
static std::atomic<bool> held[KEY_COUNT]; static std::atomic<u32> presses[KEY_COUNT]; u32 kbm_presses(int key) { return key > 0 && key < KEY_COUNT ? presses[key].load() : 0; } static std::atomic<s64> moved_x, moved_y; static std::atomic<u64> kbm_time, pad_time;
static std::atomic<float> mouse_speed{ 10 }, aim_speed{ 100 }, vehicle_speed{ 10 }; /* VEHICLE SENSITIVITY: tanks, exoskeletons, mounted guns. AIM SENSITIVITY: per cent of the mouse's while looking through a weapon's sights */ static std::atomic<float> aim_now{ 1 }; static u32 aim_sight; /* the sights looked through (0: none) */ static std::atomic<bool> invert_y, aim_assist /* AIM ASSIST: with the mouse, off unless asked for */, toggle_aim, toggle_sprint, toggle_crouch, crouch_latched;
// Where the hand has turned to: the mouse's counts, and what the controller's stick adds, in fractions of a count. The stick (stick_main) says how fast it wants to turn; the way is worked out up to the very moment somebody asks, so a
// frame shows its own moment. It used to be added in whole counts every 2 ms or so: at 60 fps the turn differed by 7.5 % from frame to frame, 3.3 % in the original (GitHub issue 33). Speeds are parts of the top speed; `full`: counts a second at the top.
static u64 now_ms() { return GetTickCount64(); }
static std::atomic<float> stick_zoom{ 1 }; // what the sights slow the controller's turning by
struct Way { double x = 0, y = 0; }; static struct Stick { std::mutex lock; Way way, speed, want, full; s64 upto = 0, seen = 0; } stick; static constexpr double STICK_RISE = 2.3; // of the top speed, per second (stick_main)
static double stick_goes(double& v, double want, double dt) { // over dt; the speed rises at a limited rate and falls at once; with LINEAR and DYNAMIC it is there at once
    if (pad_curve()) { v = want; return want * dt; }
    if (want * v < 0) v = 0; const double left = std::fabs(want) - std::fabs(v); if (left <= 0) { v = want; return v * dt; }
    const double up = std::min(left / STICK_RISE, dt), was = v, s = want > 0 ? 1 : -1; v = up < dt ? want : v + s * STICK_RISE * up; return was * up + s * STICK_RISE * up * up / 2 + want * (dt - up);
}
static void stick_until(s64 now) { // the lock is held. No further than 50 ms after the stick was last read
    static const double hz = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (double)f.QuadPart; }(); const s64 end = std::min(now, stick.seen + (s64)(hz * .05)); const double dt = (end - stick.upto) / hz; if (now > stick.upto) stick.upto = now; if (dt <= 0) return;
    stick.way.x += stick_goes(stick.speed.x, stick.want.x, dt) * stick.full.x; stick.way.y += stick_goes(stick.speed.y, stick.want.y, dt) * stick.full.y;
}
// GYRO AIMING: what the controller itself is turned joins the stick's way, asked for at the same moments, so it reaches the next frame as well.
bool pad_mine(); /* two_copies.cpp */ static bool gyro_steers(bool& ride); static std::atomic<u64> gyro_time; static bool gyro_turns() { return now_ms() - gyro_time < 500; } // it turned a vehicle or its gun just now
static void gyro_until(s64 ticks) { // the stick's lock is held
    static const double hz = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (double)f.QuadPart; }(); static double had_r, had_u; static s64 had_at; static bool was; static u64 said;
    gyro_world = gfx_now(GFX_GYRO_TYPE) != 0; bool ride = false; const bool on = gyro_steers(ride) && pad_mine(); if (!on && !was) return; double r, u; if (!gyro_way(ticks / hz, r, u)) return; const double dr = r - had_r, du = u - had_u; const bool on_from = was && ticks - had_at < hz * .25; had_r = r; had_u = u; had_at = ticks; was = on; if (!on || !on_from) return; // what was turned before it steers does not count
    const double k = gfx_now(GFX_GYRO_SENS) / 100. * (ride ? 1 / (.005 * vehicle_speed) : stick_zoom / (.005 * mouse_speed * aim_now)); if (ride) gyro_time = now_ms(); stick.way.x += dr * k; stick.way.y += (invert_y ? 1 : -1) * du * k; // INVERT belongs to the mouse and is undone by what the counts become
    if (static const bool log = getenv("KZ_GYRO_LOG") != nullptr; log && now_ms() - said > 100) { said = now_ms(); kz_log("gyro: right %.2f up %.2f, sights factor %.3f%s", r, u, stick_zoom.load(), ride ? ", vehicle" : ""); }
}
static Way hand() { LARGE_INTEGER t; std::lock_guard g(stick.lock); QueryPerformanceCounter(&t); stick_until(t.QuadPart); gyro_until(t.QuadPart); return { moved_x + stick.way.x, moved_y + stick.way.y }; }
static std::atomic<double> shot_x, shot_y;                             // where the hand was when the fire key went down
static std::atomic<int> waiting{ -1 }, swallow{ 0 }; static void key_chosen(int k); // an options row waits for a key; the one it gets does nothing else
static void key_event(int k, bool down) {
    if (static const bool log = getenv("KZ_RAW_TEST") != nullptr; log) kz_log("raw: key %03X %s", k, down ? "down" : "up");
    if (pad_waiting() && down && k > 0 && k < KEY_COUNT && !held[k]) { pad_wait_cancel(); if (k < KEY_WHEEL_UP) swallow = k; return; } // a row of CONTROLLER waits for a button: a key means no
    if (k > 0 && k < KEY_COUNT && swallow == k) { if (!down) swallow = 0; return; } if (waiting >= 0 && down && k > 0 && k < KEY_COUNT && !held[k]) { if (k < KEY_WHEEL_UP) swallow = k; key_chosen(k); return; }
    if (k <= 0 || k >= KEY_COUNT) return; if (down) { if (!held[k].exchange(true) || k >= KEY_WHEEL_UP) { if (k == bound[A_FIRE]) { const Way w = hand(); shot_x = w.x; shot_y = w.y; } presses[k]++; } kbm_time = now_ms(); } else held[k] = false; if (k >= KEY_WHEEL_UP) held[k] = false;
}
static void release_all() { for (auto& h : held) h = false; swallow = 0; }
static std::atomic<s64> circled, sided;                                // for valves: thousandths of a radian the mouse went round clockwise, and counts to the right in straight strokes
static void mouse_event(int dx, int dy) { if (!dx && !dy) return; if (static const bool lat = getenv("KZ_LATENCY") != nullptr; lat) { static u64 last; LARGE_INTEGER q; QueryPerformanceCounter(&q); if ((u64)q.QuadPart - last > 3000000) kz_log("lat input %lld", q.QuadPart); last = q.QuadPart; } /* the first movement after 0.3 s still */ if (static const bool log = getenv("KZ_RAW_TEST") != nullptr; log) kz_log("raw: mouse %d %d", dx, dy); moved_x += dx; moved_y += dy; kbm_time = now_ms(); static Turning t; const auto [round, straight] = t.add(dx, dy, kbm_time); circled += (s64)std::lround(round * 1000); sided += (s64)straight; }
bool kbm_active() { return kbm_time >= pad_time; }
void kbm_pad_used() { pad_time = now_ms(); }

// ---- the engine's joystick object: one state word per button, {1 down, 2 changed in this tick, 4 ignored until released}. Ours has the same, per action.
constexpr u32 MODES = 0x11B0540, GAME = 0xEFCF3C, DT = 0xF3B454;        // v1.00: {.. +230 depth, +234 stack of input modes, +240 player profile}; the game mode; seconds of this tick
static bool mem_ok(u32 a) { return a >= 0x10000 && a < 0xE0000000 && !(a & 3); }
static float ldf(u32 a) { u32 v = ld32(P(a)); float f; memcpy(&f, &v, 4); return f; }
static void stf(u32 a, float f) { u32 v; memcpy(&v, &f, 4); st32(P(a), v); }
static bool game_listens() { u32 top = ld32(P(MODES + 0x234)) - 4 + ld32(P(MODES + 0x230)) * 4; return mem_ok(top) && ld32(P(top)) == ld32(P(GAME)); } // the engine's own test: is the game, and not a menu, on top
struct Joy { bool was_on = false, crouch_key = false; int want = -1, tries = 0; u64 again = 0; u64 push = 0; u32 at = 0; u64 used = 0; u32 st[A_COUNT]{}, fn[FN]{}, seen[KEY_COUNT]{}; s64 round = 0, side = 0; u64 wheel_since = 0; int wheel = 0; bool pad_low = false; u32 pad_crouch = 0; /* CUSTOM CONTROLS, CROUCH: TOGGLE */ PadShare share; u64 asked = 0; double mx = 0, my = 0, dx = 0, dy = 0, spin = 0; };
static u32 wheel_seen[2]; static Joy joys[4]; static std::atomic<u64> last_tick;
static Joy* joy(u32 at) { for (auto& j : joys) if (j.at == at) return &j; return nullptr; }
static u32 step(u32 was, bool down) { // as in sub_80578
    u32 n = (down ? 1u : 0u) | ((was & 1) != (u32)down ? 2u : 0u); if (was & 4 && n & 1) n = (n | 4) & ~3u; return n;
}
static Joy* player_joy() { Joy* r = nullptr; for (auto& j : joys) if (j.at && (!r || j.used > r->used)) r = &j; return r; }
#define HOOK(a) PPU_FUNC(orig_##a); PPU_FUNC(sub_##a)
// A real-time cut scene: the engine asks for function 12 (X, which skips it) but not for FIRE, as it does in play. Enter then presses 12.
static std::atomic<u64> skip_asked_ms{ 0 }, fire_asked_ms{ 0 }, x_prompt_ms{ 0 }; static std::atomic<bool> in_cut_scene{ false }; // x_prompt_ms: when a text naming the X button was last drawn
// The same when the player lies wounded or is being revived: the engine blocks the same actions then (control +14 is F in both). Its own state of the soldier tells them apart (+5C4: 1 alive, 2 falling,
// 4 down, 8 getting up after being revived; it asks "is he down" as state & 6; 1 throughout a cut scene). GitHub issue 59: down in a match ran at CUTSCENE FRAME RATE.
static std::atomic<u64> down_ms{ 0 }; // when the soldier was last not alive and well
static bool cut_scene() { const u64 t = GetTickCount64(); return t - skip_asked_ms < 300 && t - fire_asked_ms > 300; }
static bool soldier_down() { return GetTickCount64() - down_ms < 700; } // longer than the 300 ms above, so that neither getting up nor leaving the body looks like a cut scene for a moment
bool kbm_cut_scene() { return cut_scene() && !soldier_down(); }

// ---- CUSTOM CONTROLS (pad_map.h). The joystick object: +0 a state word for each of the 16 buttons, +40 how hard each is pressed, +64 the four axes, left x y, right x y. The profile: +60 zoom while held, +5A +5B look inverted up, sideways, +64 the button of each
// function, +140 the axes for walking and looking, +160 +164 the sensitivity sideways and up. The game's own layouts change these; here they are only read.
static u32 pad_profile() { const u32 pr = ld32(P(MODES + 0x240)); return mem_ok(pr) ? pr : 0; }
static bool profile_swap(u32 pr) { return pr && ld32(P(pr + 0x148)) == 0; } // looking with the left stick
static bool look_left() { const u32 pr = pad_profile(); return pad_custom() ? pad_swap() : profile_swap(pr); }
bool pad_game_layout(PadLayout& l) {
    const u32 pr = pad_profile(); if (!pr) return false; for (int f = 0; f < FN; f++) { const s32 b = (s32)ld32(P(pr + 0x64 + f * 4)); if (b < -1 || b >= 16) { kz_log("controller: the profile has %d for function %d", b, f); return false; } l.button[f] = (signed char)b; }
    auto per_cent = [](float p) { return (int)std::lround((p > .5f ? p : .25f + p * .5f) * 200); }; const float x = ldf(pr + 0x160), y = ldf(pr + 0x164); if (!(x >= 0 && x <= 1 && y >= 0 && y <= 1)) return false;
    l.swap = profile_swap(pr); l.invert_y = P(pr + 0x5A)[0] != 0; l.invert_x = P(pr + 0x5B)[0] != 0; l.aim_toggle = P(pr + 0x60)[0] == 0; l.sprint_toggle = true; l.crouch_toggle = false; // the engine's stick button starts and ends sprinting; crouching is held
    l.look = l.aim = per_cent(x); l.vertical = std::clamp((int)std::lround(100. * per_cent(y) / per_cent(x)), 25, 200); l.vehicle = 100; return true;
}
static u64 foot_ms; // when the player was last on foot
static u32 soldier; // the controller of the player on foot, if it was at work since the last tick: +628 what can be used now, +640 the weapon that can be picked up, both 16 behind the thing itself; +665 it was picked up while the button is held
static u32 pad_state(u32 at, u32 f) { Joy* const j = joy(at); if ((f == 10 || f == 11) && j && (pad_crouch_toggle() || j->share.duck)) return j->pad_crouch; if (j && j->share.own[f]) return j->share.val[f]; const int b = pad_button((int)f); return b < 0 ? 0 : ld32(P(at + b * 4)); }
static bool pad_pressed(u32 at, u32 f) { return pad_custom() && !kbm_active() && pad_state(at, f) == 3; }
static void pad_tick(Joy* j, u32 at, bool listens) { // after the engine has read the controller
    const u32 who = soldier; const u64 asked = j->asked; soldier = 0; j->asked = 0; if (!pad_custom()) { j->pad_low = false; j->pad_crouch = 0; j->share.clear(); return; }
    if (!listens || kbm_active()) j->share.clear(); else { u32 raw[16]; signed char button[FN]; for (int b = 0; b < 16; b++) raw[b] = ld32(P(at + b * 4)); for (int f = 0; f < FN; f++) button[f] = (signed char)pad_button(f); const bool foot = mem_ok(who); if (foot) foot_ms = now_ms();
        j->share.tick({ raw, button, asked, foot, foot && ld32(P(who + 628)), foot && ld32(P(who + 640)), foot && P(who + 665)[0], pad_crouch_toggle(), pad_sprint_toggle(), now_ms() }); }
    if (listens && pad_swap() != profile_swap(pad_profile())) for (u32 a : { at + 0x64, at + 0x68 }) { const u32 v = ld32(P(a)); st32(P(a), ld32(P(a + 8))); st32(P(a + 8), v); } // the engine's functions for walking and looking read them by the profile's axes
    if (!(pad_crouch_toggle() || j->share.duck) || kbm_active()) j->pad_low = false; else if (listens) { if (j->share.crouch_press) j->pad_low = !j->pad_low; if (j->share.stand) j->pad_low = false; if (pad_state(at, 4) == 3 || pad_state(at, 5) == 3) j->pad_low = false; } // sprinting or jumping stands up
    j->pad_crouch = step(j->pad_crouch & 3, j->pad_low && listens);
}

HOOK(000819E8) { // (joystick, port)
    const u32 at = (u32)ctx.r[3]; orig_000819E8(ctx, base);
    Joy* j = joy(at); if (!j) { j = &joys[0]; for (auto& k : joys) if (k.used < j->used) j = &k; *j = {}; j->at = at; for (int k = 0; k < KEY_COUNT; k++) j->seen[k] = presses[k]; const Way w = hand(); j->mx = w.x; j->my = w.y; }
    const bool on = game_listens(); j->used = now_ms(); pad_tick(j, at, on); if (on) { last_tick = j->used; cheats_play(); }
    auto [x, y] = hand(); if (int k = bound[A_FIRE]; k && on && presses[k] != j->seen[k]) { x = shot_x; y = shot_y; } // a shot goes where the player aimed when pressing; the rest of the way counts for the next tick
    j->dx = on ? x - j->mx : 0; j->dy = on ? y - j->my : 0; j->mx = x; j->my = y; { const s64 c = circled, l = sided; j->spin = on ? (c - j->round) / 1000. + (l - j->side) * .0004 * mouse_speed : 0; j->round = c; j->side = l; } // radians
    bool down[A_COUNT]{};
    for (int a = 0; a < A_COUNT; a++) { int k = bound[a]; if (!k) continue; bool d = held[k]; u32 n = presses[k]; if (k >= KEY_WHEEL_UP) d = n != j->seen[k] && !(j->st[a] & 1); else d |= n != j->seen[k]; down[a] = d && on; }
    if (on) in_cut_scene = cut_scene(); else in_cut_scene = false; if (static bool was = false; in_cut_scene != was) { was = !was; kz_log("kbm: %s", !was ? "play" : soldier_down() ? "down (Enter respawns)" : "a cut scene (Enter skips it)"); }

    for (int k = 0; k < KEY_COUNT; k++) if (u32 n = presses[k]; n != j->seen[k]) { if (k >= KEY_WHEEL_UP && on && n - j->seen[k] < 8) { bool took = false; for (int a = 0; a < A_COUNT; a++) took |= bound[a] == k && down[a]; j->seen[k] += took; } else j->seen[k] = n; } // each notch of the wheel is a press of its own
    if (toggle_crouch) { // the engine crouches while the button is held: a press holds it until the next press. Sprinting or jumping lets it go; a pause keeps it
        const bool key = down[A_CROUCH]; if (key && !j->crouch_key) crouch_latched = !crouch_latched; j->crouch_key = key;
        if ((down[A_SPRINT] && !(j->st[A_SPRINT] & 1)) || (down[A_JUMP] && !(j->st[A_JUMP] & 1))) crouch_latched = false;
        down[A_CROUCH] = crouch_latched && on;
    } else crouch_latched = false;
    bool bar = false; if (const int k = bound[A_SWITCH]; k && k < KEY_WHEEL_UP) { // short: the next weapon, when the key is let go. Held: the weapon wheel, until it is let go
        enum { IDLE, SHORT, BAR, SPENT }; const bool d = down[A_SWITCH]; down[A_SWITCH] = false; if (!on) j->wheel = held[k] ? SPENT : IDLE; // held since a menu it does nothing
        else if (!d) { down[A_SWITCH] = j->wheel == SHORT; j->wheel = IDLE; }
        else { if (j->wheel == IDLE) { j->wheel = SHORT; j->wheel_since = now_ms(); } if (j->wheel == SHORT && now_ms() - j->wheel_since >= 200) j->wheel = BAR;
            if (j->wheel == BAR) { bar = true; for (int way : { KEY_WHEEL_UP, KEY_WHEEL_DOWN }) if (presses[way] != wheel_seen[way - KEY_WHEEL_UP]) { j->push |= 1ull << (way == KEY_WHEEL_UP ? 52 : 54); j->fn[53] = 4; j->wheel = SPENT; bar = false; } } } // the mouse wheel takes what stands to the left (explosives) or to the right (the knife)
    }
    for (int way : { KEY_WHEEL_UP, KEY_WHEEL_DOWN }) wheel_seen[way - KEY_WHEEL_UP] = presses[way];
    if (on && !j->was_on) { for (int a = 0; a < A_COUNT; a++) if (down[a] && !(a == A_CROUCH && toggle_crouch)) j->st[a] = 4; for (int f = 0; f < FN; f++) if (fn_act[f] >= 0 && down[fn_act[f]] && !(fn_act[f] == A_CROUCH && toggle_crouch)) j->fn[f] = 4; } j->was_on = on; // the click on RESUME is not a shot
    for (int a = 0; a < A_COUNT; a++) j->st[a] = step(j->st[a], down[a]);
    for (int f = 0; f < FN; f++) { bool d = (fn_act[f] == A_WHEEL ? bar : fn_act[f] >= 0 && down[fn_act[f]]) || (j->push >> f & 1 && !(j->fn[f] & 1)); j->fn[f] = step(j->fn[f], d); }
    j->push = 0;
}
// With CUSTOM CONTROLS on, `mine` answers for the controller from the player's own table, with the engine's words for the buttons, so that everything else about them stays the engine's.
#ifndef K2XPC_GUI // tests, KZ_PAD_CHECK=1: with the game's own layout copied, both tables have to say the same every time; the actions that are pressed go to the log
static void ask_check(PPUContext& ctx, u8* base, u32 which, PPUFunc* engine, u32 f, u32 at) {
    static const bool on = getenv("KZ_PAD_CHECK") != nullptr; if (!on) return; if (static u64 ever; f >= 20 && f < 46 && !(ever >> f & 1)) { ever |= 1ull << f; kz_log("asked: first about function %u", f); } static u64 asked, wrong, next; static u8 was[FN]; const u32 ours = (u32)ctx.r[3]; static const u32 sets_ignored = 0x82418; PadLayout g; static u64 looked; static bool same; if (now_ms() - looked > 200) { looked = now_ms(); same = pad_game_layout(g) && !pad_crouch_toggle(); for (int i = 0; i < FN && same; i++) same = g.button[i] == pad_button(i); }
    if (which != sets_ignored) { const bool d = ours != 0; if (d && !was[f]) kz_log("asked: function %u is down", f); was[f] = d; if (same) { PPUContext c = ctx; c.r[3] = at; c.r[4] = f; engine(c, base); asked++; if ((u32)c.r[3] != ours && wrong++ < 20) kz_log("asked: %X function %u: the engine says %X, we %X", which, f, (u32)c.r[3], ours); } }
    if (now_ms() > next) { next = now_ms() + 5000; kz_log("asked: %llu times, %llu wrong%s", asked, wrong, same ? "" : ", another layout"); }
}
#else
#define ask_check(...) (void)0
#endif
#define ASK(a, test, mine) HOOK(a) { const u32 at = (u32)ctx.r[3], f = (u32)ctx.r[4]; if (f == 12) skip_asked_ms = GetTickCount64(); else if (f == 0) fire_asked_ms = GetTickCount64(); if (f < FN && pad_custom()) { if (Joy* j = joy(at)) j->asked |= 1ull << f; [[maybe_unused]] const u32 p = pad_state(at, f); mine; ask_check(ctx, base, 0x##a, orig_##a, f, at); } else orig_##a(ctx, base); if (Joy* j = f < FN ? joy(at) : nullptr) { const u32 s = j->fn[f]; test; } }
ASK(00082248, if (s & 1) ctx.r[3] = 1, ctx.r[3] = p & 1)
ASK(00082290, if (s == 3) ctx.r[3] = 1, ctx.r[3] = p == 3)
ASK(000822F0, if (s == 2) ctx.r[3] = 1, ctx.r[3] = p == 2)
ASK(00082350, if (s & 1) ctx.r[3] = 255, const int b = pad_button((int)f); Joy* const k = joy(at); ctx.r[3] = b < 0 || (k && k->share.own[f] && !(k->share.val[f] & 1)) ? 0 : P(at + 0x40 + b)[0])
ASK(00082418, j->fn[f] = (s | 4) & ~3u, if (const int b = pad_button((int)f); b >= 0) { st32(P(at + b * 4), (ld32(P(at + b * 4)) | 4) & ~3u); if (Joy* const k = joy(at)) for (int g = 0; g < FN; g++) if (pad_button(g) == b) k->share.val[g] = 0; })

HOOK(00081D00) { // movement: (joystick, float* right, float* forward, curve). Keys give the full value at once.
    const u32 at = (u32)ctx.r[3], px = (u32)ctx.r[4], py = (u32)ctx.r[5]; orig_00081D00(ctx, base); Joy* j = joy(at); if (!j) return;
    int x = (j->st[A_RIGHT] & 1) - (j->st[A_LEFT] & 1), y = (j->st[A_FORWARD] & 1) - (j->st[A_BACK] & 1); if (!x && !y) return; float k = x && y ? .70710678f : 1.f; stf(px, x * k); stf(py, y * k);
}

// The level scripts' IsJoystickIdle. The engine looks at the controller's 20 buttons and 4 stick axes (sub_7CD70), where keys and mouse never show. One script asks: the courtyard of Visari
// Palace brings in Rico, Natko and every enemy only once the player touches the controller, so with keyboard and mouse the section stayed empty (GitHub issue 54).
HOOK(002D93B8) {
    orig_002D93B8(ctx, base); if (!(u32)ctx.r[3]) return;
    const u64 used = kbm_time; bool busy = now_ms() - used < 300; for (int k = 1; k < KEY_COUNT && !busy; k++) busy = held[k];
    if (busy) ctx.r[3] = 0;
}

static std::atomic<u32> give_item; static std::string give_name; static std::atomic<float> me_x, me_y, me_z, me_dir;                      // for test scripts: where the player is and which way they look (degrees, clockwise from north)
// ---- looking. The callers take a fraction of the top turning speed: {pitch +88, heading +74, for a soldier +2A8} degrees per second of the character's data, times the weapon's zoom factor, times the tick.
// The mouse is divided by exactly that, so a count is always the same angle, whatever the frame rate, without curve, dead zone or acceleration.
static bool look_ok; static thread_local bool soldier_look;
// ---- the controller without the console's delay (INPUT DELAY: REDUCED). The engine reads the stick once per logic tick, 15 times a second, and frames show a blend of
// two ticks: a turn reached the screen 70 to 80 ms after the stick moved (measured). Here a thread reads the stick 500 times a second and turns by it (hand) with the engine's own response
// (response_to) and turning speeds, as mouse counts. The late turn of the mouse then shows it in the
// next frame, and the engine is handed exactly that turn at its tick. As for the mouse, the engine's smoothing and its pull towards targets (+30C) are left out.
static std::atomic<float> stick_vx{ 0 }, stick_vy{ 0 }; static std::atomic<int> stick_sign_y{ 1 }, stick_sign_x{ 1 }; static std::atomic<bool> stick_left{ false }; /* the left stick looks */ static std::atomic<u64> soldier_tick{ 0 }; static float weapon_zoom = 1; static u32 player_body; static std::atomic<u32> own_camera, camera_entity;
static float profile_factor(float p);
static void look_speed(float& vx, float& vy, float* ratio = nullptr) { // the soldier's turning speeds times what the sensitivity makes of them; ratio: CUSTOM CONTROLS against the game's own, for what the engine works out itself
    const u32 pr = ld32(P(MODES + 0x240)); if (!mem_ok(pr)) return; const float x = profile_factor(ldf(pr + 0x160)), y = profile_factor(ldf(pr + 0x164)); vx *= x; vy *= y; if (ratio) { const bool aims = aim_sight != 0; ratio[0] = pad_look_factor(aims, false) / x; ratio[1] = pad_look_factor(aims, true) / y; }
}
static float profile_factor(float p) { return p > .5f ? p : .25f + p * .5f; } // what the sensitivity slider for the stick does to the soldier's turning
// The game's logic, aiming included, runs 15 times a second, and frames show a blend of its last two states. For a stick that is fine; a mouse has to move the view in the very next frame.
// So the camera of each frame gets what the blend lacks: all the mouse has turned until now, minus the part of it that is in the blend (measured: exact to 0.0003 degrees).
static struct Late { double yaw[2]{}, pitch[2]{}, mx = 0, my = 0, kx = 0, ky = 0, at = 0, lo = 0, hi = 0; u64 time = 0; bool on = false, took = false; } late; static std::mutex late_lock;
// The same for tanks, exoskeletons and mounted guns (INPUT DELAY: REDUCED). Their turning speed is not known here, so the view shows the engine's newest state (not the blend of the last two) plus what the
// mouse did since that tick, times r: how far the view turned per degree asked, learnt from the ticks themselves. yaw, pitch: asked since the last state that was seen.
static struct VehLate { u64 time = 0; double mx = 0, my = 0, kx = 0, ky = 0, yaw = 0, pitch = 0, r_yaw = 1, r_pitch = 1; float seen_yaw = 1e9f, seen_pitch = 0; bool on = false, tank = false; } vlate; // under late_lock
static void aim_steady(PPUContext& ctx, u8* base, u32 weapon, u32 self), aim_steady_end();
// What the engine makes of a pushed stick (81F10), read from its own curves: the push as a whole counts, not each axis for itself. Its length, at most 1, below a dead zone is nothing and else goes through one curve; its angle is
// drawn towards the axes by another (81B50), and the direction stays. Working out each axis alone, as here until 23 December 2026, slowed a diagonal push down twice (GitHub issue 79: 0.19 of the top speed sideways instead of 0.71).
static struct Response { static constexpr int N = 256; float length[N + 1]{}, angle[N + 1]{}, dead = .29f; u32 from[2]{}; u64 at = 0; bool have = false; } response; static std::mutex response_lock;
static bool mapped(u32 a);
static void response_learn(PPUContext& ctx, u8* base, u32 joystick, u32 curves) { // at the engine's look tick; again once a second, for another level may have others in the same place
    if (!curves) curves = ld32(P(joystick + 192)); const u32 profile = ld32(P(MODES + 0x240)); if (!mapped(curves) || !mapped(curves + 20) || !mapped(profile + 23308)) return;
    u32 of[2] = { ld32(P(curves + 12)), ld32(P(curves + 20)) }; if (const u32 other = ld32(P(curves + 16)); (ld8(P(profile + 23310)) & 2) && other) of[0] = other;
    const float dead = ld8(P(joystick + 188)) ? .1333f : .29f; auto& r = response; if (r.have && r.from[0] == of[0] && r.from[1] == of[1] && r.dead == dead && now_ms() - r.at < 1000) return;
    if (!mapped(of[0]) || !mapped(ld32(P(of[0] + 20)))) return; PPUFunc* const at_curve = kz_func_table[(0x66BC08 - kz_text_begin) / 4]; if (!at_curve) return; // (curve {.., +10 how many, +14 {float at, value}*}, -, float* out), f1 where: the value there. By the table and not by name, so that the game code need not be built again
    auto value = [&](u32 curve, float x) { PPUContext c = ctx; c.r[1] -= 0x300; const u32 out = (u32)c.r[1] + 0x180; c.r[3] = curve; c.r[5] = out; c.f[1].d = x; at_curve(c, base); return ldf(out); };
    Response n; n.dead = dead; n.from[0] = of[0]; n.from[1] = of[1]; n.at = now_ms(); n.have = true; const bool angled = mapped(of[1]) && mapped(ld32(P(of[1] + 20)));
    for (int i = 0; i <= n.N; i++) { const float t = (float)i / n.N; n.length[i] = value(of[0], t); n.angle[i] = angled ? value(of[1], t * 90) : t * 90; } std::lock_guard g(response_lock); r = n;
}
static std::atomic<float> engine_dead{ .29f }; // where the game's own turning begins: at 13 % with HIGH PRECISION of its CONTROLS page (another curve, +10 of the curves), else at 29 %
static float curve_dead() { return gfx_now(stick_left ? GFX_ZONE_LEFT : GFX_ZONE_RIGHT) ? .30f : engine_dead.load(); } // .30: where stick_zone.h puts the edge of the player's own dead zone
static Way response_to(float x, float y) { // the stick's place, -1 to 1 each, to parts of the top speeds
    if (const int curve = pad_curve()) { const Push p = stick_curve(curve, x, y, curve_dead()); return { p.x, p.y }; }
    const float length = std::min(std::sqrt(x * x + y * y), 1.f); std::lock_guard g(response_lock); const auto& r = response; if (!r.have || length <= r.dead) return {};
    auto look = [](const float* t, float at) { at = std::clamp(at, 0.f, 1.f) * Response::N; const int i = std::min((int)at, Response::N - 1); return t[i] + (t[i + 1] - t[i]) * (at - i); };
    const float a = look(r.angle, std::atan2(std::fabs(x), std::fabs(y)) / 1.5707963f) * .017453293f, v = look(r.length, length); return { x ? std::copysign(std::sin(a) * v, x) : 0, y ? std::copysign(std::cos(a) * v, y) : 0 };
}
bool pad_host_state(PadState& p); // input.cpp
static std::atomic<u64> ride_tick; // when a vehicle or a mounted gun last asked for the turning
static bool gyro_steers(bool& ride) { // with a controller in use; on foot in WHILE AIMING only through a weapon's sights, in vehicles and at mounted guns always: their guns are always aimed
    const int how = gfx_now(GFX_GYRO); if (!how || gfx_now(GFX_INPUT) != 0 || kbm_active() || movie_paused()) return false; const u64 t = now_ms(), s = soldier_tick, v = ride_tick; ride = v > s; return t - std::max(s, v) <= 250 && (ride || how == 2 || aim_sight); }
struct NoRise { // LINEAR and DYNAMIC: the engine's limit on how fast the turning may rise (2EEEE0; the curve at +18 of the help's settings, which it does without when there is none) is left out for the length of a call. The pull towards targets, in the same help, stays
    u32 at = 0, was = 0; explicit NoRise(u32 help) { if (!pad_curve() || kbm_active() || !mapped(help)) return; const u32 set = ld32(P(help + 8)); if (!mapped(set)) return; at = set + 0x18; was = ld32(P(at)); st32(P(at), 0); } ~NoRise() { if (at) st32(P(at), was); } NoRise(const NoRise&) = delete;
};
HOOK(00081F10) { // (joystick, float* right, float* up, curve)
    const u32 at = (u32)ctx.r[3], px = (u32)ctx.r[4], py = (u32)ctx.r[5], self = (u32)ctx.r[31]; const u32 weapon = (u32)ctx.r[28], curves = (u32)ctx.r[6]; orig_00081F10(ctx, base);
    float ratio[2] = { 1, 1 }; if (pad_custom()) { // the player's own inversion and sensitivity, for the controller only: the mouse's counts come below
        const u32 pr = pad_profile(); if (const int curve = pad_curve(); curve && pr) { const u32 cs = curves ? curves : ld32(P(at + 192)); engine_dead = mapped(pr + 23308) && ld8(P(pr + 23310)) & 2 && mapped(cs) && ld32(P(cs + 16)) && ld8(P(at + 188)) ? .1333f : .29f; stick_left = look_left(); const u32 ix = ld32(P(pr + 0x148)), iy = ld32(P(pr + 0x14C)); if (ix < 4 && iy < 4) { const Push p = stick_curve(curve, (ldf(at + 100 + ix * 4) * 127.5f - .5f) / 127, (ldf(at + 100 + iy * 4) * 127.5f + .5f) / 127, curve_dead()); /* the engine has the middle, 128, half a step off */ stf(px, P(pr + 0x5B)[0] ? -p.x : p.x); stf(py, P(pr + 0x5A)[0] ? -p.y : p.y); } } // for what the engine turns itself: vehicles, and all with INPUT DELAY: ORIGINAL
        float x = 1, y = 1; if (soldier_look) look_speed(x, y, ratio); else ratio[0] = ratio[1] = pad_vehicle_factor(); const float turn_x = pr && (P(pr + 0x5B)[0] != 0) != pad_invert_x() ? -1.f : 1.f, turn_y = pr && (P(pr + 0x5A)[0] != 0) != pad_invert_y() ? -1.f : 1.f;
        stf(px, ldf(px) * ratio[0] * turn_x); stf(py, ldf(py) * ratio[1] * turn_y); }
    if (soldier_look && port_settings().direct_input) response_learn(ctx, base, at, curves); if (soldier_look && mem_ok(self)) aim_steady(ctx, base, weapon, self);
    if (soldier_look && port_settings().direct_input) { // the controller turns through the counts (stick_main); the engine's own reading of it would come twice
        u32 who = mem_ok(self) ? ld32(P(self + 0x10)) : 0, data = mem_ok(who) ? ld32(P(who + 0xC4)) : 0;
        if (mem_ok(data)) { const u32 pr = pad_profile(); float vx = ldf(data + 0x2A8), vy = ldf(data + 0x88); look_speed(vx, vy); stick_vx = vx * ratio[0]; stick_vy = vy * ratio[1]; stick_left = look_left(); stick_sign_x = (pad_custom() ? pad_invert_x() : mem_ok(pr) && P(pr + 0x5B)[0]) ? -1 : 1; stick_sign_y = (pad_custom() ? pad_invert_y() : mem_ok(pr) && P(pr + 0x5A)[0]) ? -1 : 1; soldier_tick = now_ms(); }
        if (static const bool log = getenv("KZ_STICK_LOG") != nullptr; log) { const u32 pr = ld32(P(MODES + 0x240)), ix = ld32(P(pr + 0x148)), iy = ld32(P(pr + 0x14C)); const float x = ldf(at + 100 + ix * 4), y = ldf(at + 100 + iy * 4); if (x || y) { const Way w = response_to(x, y); PadState p; pad_host_state(p);
            kz_log("stick: axes %u %u, engine reads %.4f %.4f, pad %d %d, engine %.4f %.4f, ours %.4f %.4f", ix, iy, x, y, p.rx, p.ry, ldf(px), ldf(py), w.x, w.y); } } // tests: the engine's answer beside ours
        stf(px, 0); stf(py, 0);
    }
    Joy* j = joy(at); if (!j) return; if (soldier_look) late.took = true;
#ifndef K2XPC_GUI
    if (!soldier_look) cheats_ride(self);
    if (static const bool log = getenv("KZ_STICK_LOG") != nullptr; log && !soldier_look) { static int n; PadState p; pad_host_state(p); if ((p.rx != 128 || p.ry != 128) && n++ % 8 == 0) kz_log("stick: vehicle %08X weapon %08X pad %d %d engine %.4f %.4f dt %.4f, mouse %.2f %.2f, keyboard %d", ld32(P(self)), weapon, p.rx, p.ry, ldf(px), ldf(py), ldf(DT), j->dx, j->dy, (int)kbm_active()); }
#endif
    if (!soldier_look) { ride_tick = now_ms(); const double d = .005 * vehicle_speed; std::lock_guard g(late_lock); auto& v = vlate; v.on = port_settings().direct_input && (kbm_active() || gyro_turns()); v.tank = mem_ok(self) && ld32(P(self)) == 0xF71D14; v.time = now_ms(); v.mx = j->mx; v.my = j->my; v.kx = d; v.ky = invert_y ? d : -d; v.yaw += j->dx * d; v.pitch += j->dy * v.ky; }
    if (static const bool log = getenv("KZ_KBM_LOG") != nullptr; log) { static u32 was; if (u32 v = mem_ok(self) ? ld32(P(self)) : 0; v != was) { was = v; kz_log("in control: %08X", v); } }
    if (!j->dx && !j->dy) return;
    u32 who = mem_ok(self) ? ld32(P(self + 0x10)) : 0, data = mem_ok(who) ? ld32(P(who + 0xC4)) : 0; float dt = ldf(DT); if (!(dt > 1e-4f)) return;
    // The turning speeds at full stick, degrees per second. A soldier has them (+2A8 or +74, +88 of its settings). A tank's controller holds no soldier at +10, so nothing valid is found there:
    // then the speeds last seen on foot stand in, and the mouse turns the tank's view by the same amount per count (it did not turn it at all before, 15 December).
    static float foot_vx = 120, foot_vy = 90; float vx = mem_ok(data) ? ldf(data + (soldier_look ? 0x2A8 : 0x74)) : 0, vy = mem_ok(data) ? ldf(data + 0x88) : 0;
    if (vx > .1f && vx < 5000 && vy > .1f && vy < 5000) { foot_vx = vx; foot_vy = vy; } else { vx = foot_vx; vy = foot_vy; }
    if (soldier_look) { u32 pr = ld32(P(MODES + 0x240)); vx *= profile_factor(ldf(pr + 0x160)); vy *= profile_factor(ldf(pr + 0x164)); }
    // Degrees per count. While aiming the engine slows looking down by the sights' zoom (weapon_zoom) in its smoothing (+30C), which the mouse and the direct controller
    // leave out: so the counts carry it themselves, as the late turn shows them. Measured: without it an aimed turn came out 2.2 times too large and jumped at each tick.
    const float deg = soldier_look ? .005f * mouse_speed * aim_now * weapon_zoom : .005f * vehicle_speed; stf(px, ldf(px) + j->dx * deg / (vx * dt)); stf(py, ldf(py) + (invert_y ? 1 : -1) * j->dy * deg / (vy * dt));
}
PPU_FUNC(sub_00135448); // the weapon in a character's hands
template <class... A> static u32 guest(PPUContext& ctx, u8* base, PPUFunc* f, A... a) { PPUContext c = ctx; c.r[1] -= 0x200; int i = 3; ((c.r[i++] = a), ...); f(c, base); return (u32)c.r[3]; } // a call out of the engine's own flow: its registers stay as they are
static u32 guest_virtual(PPUContext& ctx, u8* base, u32 object, u32 slot) { // 0 when the object, its table or the entry is not what a call needs
    if (!mem_ok(object) || (object & 3)) return 0; const u32 t = ld32(P(object)); if (!mem_ok(t) || (t & 3)) return 0; const u32 d = ld32(P(t + slot)); if (!mem_ok(d) || (d & 3)) return 0;
    const u32 code = ld32(P(d)); if (code - kz_text_begin >= kz_text_end - kz_text_begin || (code & 3)) return 0; PPUFunc* f = kz_func_table[(code - kz_text_begin) / 4]; if (!f) return 0;
    PPUContext c = ctx; c.r[1] -= 0x200; c.r[2] = ld32(P(d + 4)); c.r[3] = object; f(c, base); return (u32)c.r[3];
}
// The angles of view the player chose. They are part of the game's data: a camera has {+68 zoom, +6C the horizontal angle of the world, +70 the one of weapon and arms}. The soldier has one (80 and 60 degrees) and so have the
// settings of each of a weapon's sights, at +C (a pistol 70 and 50). Changed there, the engine itself goes from one to the other. The player's numbers stand for 80, 60 and 70; other cameras change in proportion, and
// telescopic sights, which show less than 40 degrees, stay as they are.
PPU_FUNC(sub_001976A0); // a weapon's sights: {how many, list}. The first is without any; a sniper rifle has several, which one button goes through in a circle
// The sights of what is in the player's hand: how many, and the address of the list. A grenade has none, and what the function finds in it is something else (0.5 where the list's address would
// be: "guest read of unmapped address 3F000000" whenever one was thrown). So the list is believed only if every entry is an object.
static bool mapped(u32 a) { MEMORY_BASIC_INFORMATION m; return mem_ok(a) && VirtualQuery(P(a), &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & PAGE_NOACCESS); } // mem_ok only looks at the number; this asks Windows
static u32 sights(PPUContext& ctx, u8* base, u32 weapon, u32& items) {
    const u32 list = guest(ctx, base, sub_001976A0, weapon); if (!mapped(list)) return 0; const u32 n = ld32(P(list)); items = ld32(P(list + 4)); if (!n || n > 8 || !mapped(items) || !mapped(items + n * 4 - 4)) return 0;
    for (u32 i = 0; i < n; i++) { const u32 z = ld32(P(items + i * 4)); if (!mapped(z) || !mapped(z + 0xC)) return 0; } return n;
}
static void camera_angles(PPUContext& ctx, u8* base, u32 weapon) {
    struct Cam { float world, arms, put_world, put_arms; bool aims; }; static std::map<u32, Cam> cams; constexpr float k = 3.14159265f / 360; auto scale = [](float a, int chosen, float normal) { return (float)chosen == normal ? a : atanf(tanf(a * k) * tanf(chosen * k) / tanf(normal * k)) / k; };
    auto add = [&](u32 c, bool aims) { if (!mem_ok(c) || (c & 3) || ld32(P(c)) != 0xF72EE4) return; const float w = ldf(c + 0x6C), a = ldf(c + 0x70); auto i = cams.find(c); if (i != cams.end() && i->second.put_world == w && i->second.put_arms == a) return; cams[c] = { w, a, w, a, aims }; };
    static u32 was; add(own_camera, false); if (weapon && weapon != was) { u32 items = 0; for (u32 i = 0, n = sights(ctx, base, weapon, items); i < n; i++) add(ld32(P(ld32(P(items + i * 4)) + 0xC)), true); } was = weapon;
    const PortSettings p = port_settings(); for (auto i = cams.begin(); i != cams.end();) {
        const u32 c = i->first; Cam& m = i->second; if (ld32(P(c)) != 0xF72EE4 || ldf(c + 0x6C) != m.put_world || ldf(c + 0x70) != m.put_arms) { i = cams.erase(i); was = 0; continue; } // another level
        const float zoom = std::max(ldf(c + 0x68), .1f), shown = atanf(tanf(m.world * k) / zoom) / k; const bool scope = m.aims && shown < 40;
        const float old = m.put_world; m.put_world = scope ? m.world : m.aims ? scale(m.world, p.aim_fov, 70) : scale(m.world, p.fov, 80); m.put_arms = scope ? m.arms : scale(m.arms, p.weapon_fov, 60); stf(c + 0x6C, m.put_world); stf(c + 0x70, m.put_arms); ++i;
        if (c == own_camera && m.put_world != m.world) if (const u32 e = camera_entity; mem_ok(e) && ld32(P(e + 0xC4)) == c) if (const float now = ldf(e + 0x130); now != m.put_world && (now == m.world || now == old)) stf(e + 0x130, m.put_world); // the camera looked its angle up when the level began and would not again before the next aiming
        if (c == own_camera && m.put_world == m.world && old != m.world) if (const u32 e = camera_entity; mem_ok(e) && ld32(P(e + 0xC4)) == c && ldf(e + 0x130) == old) stf(e + 0x130, m.world);
    }
}
// The aim stays where it is pointed (21 and 22 December 2026, GitHub issue 22), with the mouse and with a controller. With some sights (the revolver's; the rifle's have none) the soldier's looking gets an offset of its own (controller
// +314, settings at the sights' +28, else the weapon's +124): 1FA000 pushes two springs with the change of the turning speed and of the walking speed (settings +40 +44 look, +38 +3C move), and 1F9D40 lets the aim wander, more the
// faster it turns (the curve at +18). A flick of the mouse threw the view 5 to 26 degrees past where it pointed, and it came back by itself for a second. The four factors and the curve are out for the length of the soldier's tick.
// The wander of a held breath (about 0.1 degrees), recoil, and the way the drawn weapon trails behind a turn (its own springs, 190CB0) stay the game's.
static struct { u32 at, was[5]; } steadied[2]; static constexpr u32 steady_at[5] = { 0x38, 0x3C, 0x40, 0x44, 0x18 };
static void aim_steady(PPUContext& ctx, u8* base, u32 weapon, u32 self) { // called where the engine has the weapon in hand and is about to look its sights up the same way
    if (static const bool lag = getenv("KZ_AIM_LAG") != nullptr; lag) return; /* tests: as on the console */ const u32 z = mem_ok(weapon) ? guest_virtual(ctx, base, weapon, 0x304) : 0, res = mem_ok(weapon) ? ld32(P(weapon + 0xC4)) : 0;
    const u32 sets[2] = { ld32(P(self + 0x314 + 0x30)), mem_ok(z) ? ld32(P(z + 0x28)) : mem_ok(res) ? ld32(P(res + 0x124)) : 0 }; // the ones in use, and the ones that will be after a change of weapon or sights in this tick
    for (int n = 0; n < 2; n++) { const u32 a = sets[n]; if (!mapped(a) || !mapped(a + 0x44) || (n && a == sets[0])) continue; auto& e = steadied[n]; e.at = a; for (int i = 0; i < 5; i++) { e.was[i] = ld32(P(a + steady_at[i])); st32(P(a + steady_at[i]), 0); }
        if (static const bool log = getenv("KZ_CAM_LOG") != nullptr; log) { static std::set<u32> said; if (said.insert(a).second) { auto f = [&](int i) { float v; memcpy(&v, &e.was[i], 4); return v; }; kz_log("aim lag: settings %08X move %.4f %.4f look %.4f %.4f curve %08X", a, f(0), f(1), f(2), f(3), e.was[4]); } } }
}
static void aim_steady_end() { for (auto& e : steadied) { if (e.at) for (int i = 0; i < 5; i++) st32(P(e.at + steady_at[i]), e.was[i]); e.at = 0; } }
HOOK(00173E80) { // the soldier. +30C smooths the stick and bends it towards targets; a mouse needs neither.
    soldier = (u32)ctx.r[3];
    const u32 self = (u32)ctx.r[3], who = ld32(P(self + 0x10)); const bool direct = port_settings().direct_input, mouse = kbm_active() || direct; /* the counts steer, without the stick's smoothing: always for the mouse, for the controller when direct (stick_main) */ const u32 help = ld32(P(self + 0x30C)); if (mouse) st32(P(self + 0x30C), 0);
    if (give_item.exchange(0)) { PPU_FUNC(sub_00143630); static const u32 at = svc_alloc(64, 16); snprintf((char*)P(at), 64, "%s", give_name.c_str()); kz_log("test: giving %s", give_name.c_str()); PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = who; c.r[4] = at; c.f[1].d = 200; sub_00143630(c, base); }
    if (who != player_body) { crouch_latched = false; for (auto& j : joys) j.pad_low = false; } // another life or level
    player_body = cheats_body = who; if (mem_ok(who)) cheats_heal(who); if (mem_ok(who) && ld32(P(who + 0x5C4)) != 1) down_ms = GetTickCount64(); me_x = ldf(who + 0xB0); me_y = ldf(who + 0xB4); me_z = ldf(who + 0xB8); me_dir = atan2f(ldf(who + 0x90), ldf(who + 0x94)) * 57.29578f;
    const double before = ldf(self + 0x78) * 57.29578; soldier_look = true; late.took = false; { const NoRise rise(mouse ? 0 : help); orig_00173E80(ctx, base); } soldier_look = false; aim_steady_end(); if (mouse && !ld32(P(self + 0x30C))) st32(P(self + 0x30C), help);
    // What the engine scales looking with: the zoom of the sights, and injuries. The weapon is asked only in a tick in which the engine itself went the way that reads the look input (late.took),
    // because on that way it asks the weapon the same. In other states (seen once, minutes into a mission) the object it holds is not a weapon whose table can be called: it read 3F000000.
    look_ok = late.took;
    if (late.took && mem_ok(who)) { u32 w = guest(ctx, base, sub_00135448, who); if (!mem_ok(w)) w = 0; const u32 z = w ? guest_virtual(ctx, base, w, 0x304) : 0; camera_angles(ctx, base, w); // the sights in use (1.29: +304 of the weapon's table; 1.01 had +2F8)
        // The mouse keeps the turning it had (sights not counted: +2F8 found nothing on 1.29 and the mouse was set up that way); the controller gets the sights' factor (stick_main).
        weapon_zoom = ldf(self + 0x310); const float f = mem_ok(z) ? ldf(z + 0x34) : 1.f; stick_zoom = f > .01f && f <= 1.f ? f : 1.f;
        { u32 items = 0; const bool aims = w && mem_ok(z) && sights(ctx, base, w, items) && z != ld32(P(items)); aim_now = aims ? aim_speed / 100 : 1.f; aim_sight = aims ? z : 0; } // the first of a weapon's sights is none
        if (static const bool dbg = getenv("KZ_DBG_ZOOM"); dbg) { static float was = -1; if (stick_zoom != was) { was = stick_zoom; kz_log("controller: sights factor %.3f", (float)stick_zoom); } } }
    if (Joy* j = player_joy()) {
        const double deg = .005 * mouse_speed * aim_now * weapon_zoom, lo = ldf(who + 0x1A4) * 57.29578, hi = ldf(who + 0x1A8) * 57.29578; std::lock_guard g(late_lock); auto& l = late; l.on = l.took && direct; /* INPUT DELAY: ORIGINAL keeps the console's 15 Hz view for the mouse too */ l.time = now_ms(); l.kx = deg; l.ky = invert_y ? deg : -deg; l.lo = lo; l.hi = hi; l.at = ldf(self + 0x78) * 57.29578; l.mx = j->mx; l.my = j->my;
        l.yaw[0] = l.yaw[1]; l.pitch[0] = l.pitch[1]; if (l.took) { l.yaw[1] += j->dx * l.kx; double to = before + j->dy * l.ky; if (lo < hi) to = std::min(std::max(to, lo), hi); l.pitch[1] += to - before; }
    }
    if (static const bool log = getenv("KZ_CAM_LOG") != nullptr; log) kz_log("%llu tick mouse %.2f %.2f pitch %.4f zoom %.3f on %d limits %.1f %.1f heading %.4f sum %.4f %.4f aim %.3f", now_ms(), late.mx, late.my, late.at, weapon_zoom, late.on, late.lo, late.hi, ldf(self + 0x74) * 57.29578, late.yaw[1], late.pitch[1], aim_now.load()); if (static const bool log = getenv("KZ_CAM_LOG") != nullptr; log) kz_log("offsets: aim %.3f %.3f  shot %.3f %.3f  body %.4f %.4f  mouse in use %d", ldf(self + 0x348), ldf(self + 0x34C), ldf(self + 0x374), ldf(self + 0x378), ldf(who + 0x58C), ldf(who + 0x590), (int)kbm_active());
}
struct Basis { float m[12]; };                                                // rows {right, forward, up, position}, at +B0 of everything that is drawn
static Basis basis(u32 at) { Basis b; for (int i = 0; i < 12; i++) b.m[i] = ldf(at + i / 3 * 16 + i % 3 * 4); return b; }
static void turn_about(Basis& b, const float* eye, const float* right, double pitch, double yaw) { // up about `right`, then to the right about the world's up, both through the eye
    const float c = cosf((float)pitch / 57.29578f), n = sinf((float)pitch / 57.29578f), C = cosf((float)yaw / 57.29578f), N = sinf((float)yaw / 57.29578f);
    for (int i = 0; i < 12; i += 3) {
        float v[3]; for (int k = 0; k < 3; k++) v[k] = b.m[i + k] - (i == 9 ? eye[k] : 0); const float d = (v[0] * right[0] + v[1] * right[1] + v[2] * right[2]) * (1 - c), x[3] = { right[1] * v[2] - right[2] * v[1], right[2] * v[0] - right[0] * v[2], right[0] * v[1] - right[1] * v[0] };
        for (int k = 0; k < 3; k++) v[k] = v[k] * c + x[k] * n + right[k] * d; const float w[3] = { v[0] * C + v[1] * N, v[1] * C - v[0] * N, v[2] }; for (int k = 0; k < 3; k++) b.m[i + k] = w[k] + (i == 9 ? eye[k] : 0);
    }
}
// What the mouse did that is not in the blend of this frame. The camera and the soldier, whose arms and weapon hang on one matrix, ask for it once per frame each and have to get the same answer.
static struct { u64 time = 0; float a = -1; double yaw = 0, pitch = 0, mx = 0, my = 0; bool on = false, used[2]{}; } turn_now; // under late_lock
static bool late_turn(int who, float blend, double& yaw, double& pitch) {
    auto& l = late; auto& t = turn_now; const float a = std::min(std::max(blend, 0.f), 1.f);
    if (t.used[who] || t.a != a || t.time != l.time) {
        t = {}; t.a = a; t.time = l.time; const Way w = hand(); t.mx = w.x; t.my = w.y; t.on = l.on && now_ms() - l.time <= 200 && game_listens();
        if (t.on) { t.yaw = l.yaw[1] + (t.mx - l.mx) * l.kx - (l.yaw[0] + (l.yaw[1] - l.yaw[0]) * a); double more = (t.my - l.my) * l.ky; if (l.lo < l.hi) more = std::min(std::max(l.at + more, l.lo), l.hi) - l.at; t.pitch = l.pitch[1] + more - (l.pitch[0] + (l.pitch[1] - l.pitch[0]) * a); }
    }
    t.used[who] = true; yaw = t.yaw; pitch = t.pitch; return t.on;
}
static Basis body; static bool body_turned; static float eye_in_body[6]; static u64 eye_time; // the soldier's matrix in this frame and whether it has the mouse in it; where the eye is and which way its right points, seen from there. Under late_lock
void input_soon(); // gcm.h
PPU_FUNC(orig_006977E0); // per drawn frame: a camera object. +B0 its matrix, +68 how far the blend between the last two states is
static u32 view_rep, view_lr; static void view_logged(const Basis& b, int how) { if (static const bool lat = getenv("KZ_LATENCY") != nullptr; lat) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("lat view %lld %.4f %d %08X %08X %.4f", q.QuadPart, atan2f(b.m[3], b.m[4]) * 57.29578f, how, view_rep, view_lr, asinf(std::clamp(b.m[5], -1.f, 1.f)) * 57.29578f); } } // KZ_LATENCY: the camera each frame; how: 0 not turned, 1 turned here, 2 left as the body has it
static bool vehicle_view(PPUContext& ctx, u8* base, u32 rep) {
    if (ld32(P(rep)) != 0xF72DF0) return false; double kx, ky, asked_x, asked_y, mx, my; bool tank; const Way w = hand();
    { std::lock_guard g(late_lock); const u64 t = now_ms(); if (!vlate.on || t - vlate.time > 200 || t - late.time <= 200 || !game_listens()) return false; kx = vlate.kx; ky = vlate.ky; mx = vlate.mx; my = vlate.my; asked_x = vlate.yaw; asked_y = vlate.pitch; tank = vlate.tank; }
    const float a = ldf(rep + 0x68); stf(rep + 0x68, 1.f); { PPUContext c = ctx; orig_006977E0(c, base); } stf(rep + 0x68, a); const Basis now = basis(rep + 0xB0); // the newest state
    orig_006977E0(ctx, base); Basis b = basis(rep + 0xB0);                                                                                                                // the blend, which the engine would show
    if (const u32 who = ld32(P(rep + 0x84)); mem_ok(who)) { own_camera = ld32(P(who + 0xC4)); camera_entity = who; }
    // Several cameras of this kind are worked out per frame, and only one is the view. A camera gets the mouse once its states were seen to follow what was asked.
    struct Cam { float yaw = 1e9f, pitch = 0; double at_x = 0, at_y = 0, r_yaw = 1, r_pitch = 1, bias_yaw = 0, bias_pitch = 0; bool follows = false; u64 used = 0; }; static std::map<u32, Cam> cams;
    const float yaw = atan2f(now.m[3], now.m[4]) * 57.29578f, pitch = asinf(std::min(std::max(now.m[5], -1.f), 1.f)) * 57.29578f; double extra_yaw = 0, extra_pitch = 0; bool follows;
    {
        std::lock_guard g(late_lock); Cam& c = cams[rep]; const u64 was_used = c.used; c.used = now_ms();
        auto guess = [&](double& gy, double& gp) { gy = c.yaw + (asked_x - c.at_x + (w.x - mx) * kx) * c.r_yaw; gp = c.pitch + (asked_y - c.at_y + (w.y - my) * ky) * c.r_pitch; }; if (cams.size() > 16) for (auto i = cams.begin(); i != cams.end();) if (c.used - i->second.used > 5000) i = cams.erase(i); else ++i;
        if (c.yaw >= 1e8f) { c.yaw = yaw; c.pitch = pitch; c.at_x = asked_x; c.at_y = asked_y; }
        else if (yaw != c.yaw || pitch != c.pitch) { // a new state: how far did it turn for what was asked since the last one?
            double oy = 0, op = 0; if (c.follows) guess(oy, op); // what this frame would have shown without it
            float dy = yaw - c.yaw; while (dy > 180) dy -= 360; while (dy < -180) dy += 360; const float dp = pitch - c.pitch; const double ax = asked_x - c.at_x, ay = asked_y - c.at_y;
            if (std::fabs(ax) > .3) { const double q = dy / ax; if (std::fabs(q) > .1 && std::fabs(q) < 10) { c.r_yaw = c.follows ? c.r_yaw * .7 + q * .3 : q; c.follows = true; } }
            if (std::fabs(ay) > .3) { const double q = dp / ay; if (std::fabs(q) > .1 && std::fabs(q) < 10) c.r_pitch = c.r_pitch * .7 + q * .3; }
            c.yaw = yaw; c.pitch = pitch; c.at_x = asked_x; c.at_y = asked_y;
            if (c.follows && oy == oy) { double ny, np; guess(ny, np); double j = oy - ny; while (j > 180) j -= 360; while (j < -180) j += 360; // the guess was a little off: no jump, the difference fades out instead
                if (std::fabs(j) < 20 && std::fabs(op - np) < 20) { c.bias_yaw += j; c.bias_pitch += op - np; } else c.bias_yaw = c.bias_pitch = 0; }
        }
        if (was_used) { const double k = std::exp(-(double)(c.used - was_used) / 40.0); c.bias_yaw *= k; c.bias_pitch *= k; } // fades in about a tick
        follows = c.follows; if (follows) { extra_yaw = (asked_x - c.at_x + (w.x - mx) * kx) * c.r_yaw + c.bias_yaw; extra_pitch = (asked_y - c.at_y + (w.y - my) * ky) * c.r_pitch + c.bias_pitch; }
        if (static const bool log = getenv("KZ_CAM_LOG") != nullptr; log) kz_log("%llu vehicle rep %08X yaw %.4f pitch %.4f extra %.3f %.3f r %.3f %.3f follows %d", now_ms(), rep, yaw, pitch, extra_yaw, extra_pitch, c.r_yaw, c.r_pitch, (int)follows);
    }
    if (!follows) return true;                                                                                                                                             // not the view: as the engine has it
    // Only the tank (its controller: table F71D14) is turned sideways early. Exoskeletons and mounted guns keep the engine's own horizontal turning, the blend, as before 16 December
    // (the player found it better there); up and down are shown early in all of them.
    if (!tank) { const float want = pitch + (float)extra_pitch, had = asinf(std::min(std::max(b.m[5], -1.f), 1.f)) * 57.29578f; const Basis was = b; turn_about(b, was.m + 9, was.m, want - had, 0); for (int i = 0; i < 12; i++) stf(rep + 0xB0 + i / 3 * 16 + i % 3 * 4, b.m[i]); return true; }
    for (int i = 0; i < 9; i++) b.m[i] = now.m[i]; const Basis was = b; turn_about(b, was.m + 9, was.m, extra_pitch, extra_yaw); for (int i = 0; i < 12; i++) stf(rep + 0xB0 + i / 3 * 16 + i % 3 * 4, b.m[i]);
    return true;
}
PPU_FUNC(sub_006977E0) { // the player's camera hangs on the soldier like the weapon, so it has been turned along with them
    const u32 rep = (u32)ctx.r[3]; view_rep = rep; view_lr = (u32)ctx.lr; input_soon(); if (vehicle_view(ctx, base, rep)) return; orig_006977E0(ctx, base); if (ld32(P(rep)) != 0xF72DF0) return; if (const u32 who = ld32(P(rep + 0x84)); mem_ok(who)) { own_camera = ld32(P(who + 0xC4)); camera_entity = who; } // the first person camera
    Basis b = basis(rep + 0xB0); double yaw, pitch;
    {
        std::lock_guard g(late_lock); for (int i = 0; i < 3; i++) { const float* r = body.m + i * 3; eye_in_body[i] = (b.m[9] - body.m[9]) * r[0] + (b.m[10] - body.m[10]) * r[1] + (b.m[11] - body.m[11]) * r[2]; eye_in_body[3 + i] = b.m[0] * r[0] + b.m[1] * r[1] + b.m[2] * r[2]; } eye_time = now_ms();
        const bool on = late_turn(0, ldf(rep + 0x68), yaw, pitch), done = body_turned; body_turned = false; if (!on || done) view_logged(b, done ? 2 : 0); if (!on) return; if (done) yaw = pitch = 0;
    }
    const Basis was = b; turn_about(b, was.m + 9, was.m, pitch, yaw); for (int i = 0; i < 9; i++) stf(rep + 0xB0 + i / 3 * 16 + i % 3 * 4, b.m[i]); view_logged(b, 1);
    if (static const bool log = getenv("KZ_CAM_LOG") != nullptr; log) kz_log("%llu frame alpha %.4f yaw %.4f pitch %.4f mouse %.2f %.2f, eye %.4f %.4f %.4f turned %.3f %.3f roll %.4f aims %d", now_ms(), ldf(rep + 0x68), atan2f(b.m[3], b.m[4]) * 57.29578f, asinf(b.m[5]) * 57.29578f, turn_now.mx, turn_now.my, b.m[9], b.m[10], b.m[11], yaw, pitch, asinf(b.m[2]) * 57.29578f, (int)(aim_sight != 0));
}
void timeline(const char* what, u32 a = 0, u32 b = 0);
static void shown_yaw(const Basis& b) { timeline("camera"); if (static const bool lat = getenv("KZ_LATENCY") != nullptr; lat) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("lat cam %lld %.4f", q.QuadPart, atan2f(b.m[3], b.m[4]) * 57.29578f); } } // KZ_LATENCY: the view each frame shows
HOOK(00685D70) { // anything that moves gets its matrix for this frame: +B0, from the last two states of its entity +84. The models, and what hangs on their bones, are placed after it
    const u32 rep = (u32)ctx.r[3], who = ld32(P(rep + 0x84));
    if (static const bool log = getenv("KZ_MOVERS") != nullptr; log && who) { // tests: what moves in the level, by class (the vtables), once in 2 s
        static std::map<u32, u32> seen; static u64 t0 = GetTickCount64(); static std::mutex m; std::lock_guard g(m); seen[who] = ld32(P(who));
        if (const u64 t = GetTickCount64(); t - t0 > 2000) { std::map<u32, u32> n; for (auto& [w, v] : seen) n[v]++; std::string l; for (auto& [v, c] : n) { char b[32]; snprintf(b, sizeof b, " %08X:%u", v, c); l += b; } kz_log("movers: %zu%s", seen.size(), l.c_str()); seen.clear(); t0 = t; } }
    if (!who || who != player_body) { orig_00685D70(ctx, base); return; } input_soon();
    static Basis blended, ours; static u32 last; if (last == rep) { Basis b = basis(rep + 0xB0); if (!memcmp(&b, &ours, sizeof b)) for (int i = 0; i < 12; i++) stf(rep + 0xB0 + i / 3 * 16 + i % 3 * 4, blended.m[i]); } // it does not write what has not changed
    orig_00685D70(ctx, base); last = rep; Basis b = blended = basis(rep + 0xB0); double yaw, pitch; float eye[3], right[3];
    {
        std::lock_guard g(late_lock); body = b; body_turned = false; const bool on = late_turn(1, ldf(rep + 0x68), yaw, pitch) && now_ms() - eye_time < 200; ours = b; if (!on) { shown_yaw(b); return; }
        for (int k = 0; k < 3; k++) { eye[k] = b.m[9 + k]; right[k] = 0; for (int i = 0; i < 3; i++) { eye[k] += eye_in_body[i] * b.m[i * 3 + k]; right[k] += eye_in_body[3 + i] * b.m[i * 3 + k]; } }
    }
    turn_about(b, eye, right, pitch, yaw); for (int i = 0; i < 12; i++) stf(rep + 0xB0 + i / 3 * 16 + i % 3 * 4, b.m[i]); ours = basis(rep + 0xB0); shown_yaw(b); { std::lock_guard g(late_lock); body = b; body_turned = true; }
    if (static const bool log = getenv("KZ_CAM_LOG") != nullptr; log) kz_log("%llu body %08X alpha %.4f at %.4f %.4f %.4f yaw %.4f, eye %.4f %.4f %.4f turned %.3f %.3f", now_ms(), rep, ldf(rep + 0x68), blended.m[9], blended.m[10], blended.m[11], atan2f(blended.m[3], blended.m[4]) * 57.29578f, eye[0], eye[1], eye[2], yaw, pitch);
}
HOOK(00101CC0) { // a mounted gun: the same help at +104
    const u32 self = (u32)ctx.r[3]; const bool mouse = kbm_active(); const u32 help = ld32(P(self + 0x104)); if (mouse) st32(P(self + 0x104), 0); { const NoRise rise(help); orig_00101CC0(ctx, base); } if (mouse && !ld32(P(self + 0x104))) st32(P(self + 0x104), help);
}
HOOK(00174DD8) {
    soldier = (u32)ctx.r[3];
    const u32 self = (u32)ctx.r[3];
    if (Joy* j = player_joy()) {
        if (!toggle_sprint && j->st[A_SPRINT] == 2) P(self + 0x402)[0] = 0; // +402: sprinting, which the stick button toggles. A key is held.
        if (pad_custom() && !pad_sprint_toggle() && !kbm_active() && pad_state(j->at, 4) == 2) P(self + 0x402)[0] = 0; // SPRINT: HOLD on a controller
        // +29C: the weapon in hand or about to be, data +70: its group {primary, secondary, grenades ..}. The soldier carries one of the first two each; a heavy weapon takes the primary's place.
        auto group = [&] { u32 w = ld32(P(self + 0x29C)); u32 d = mem_ok(w) ? ld32(P(w - 12 + 0xC4)) : 0; return mem_ok(d) ? (int)ld32(P(d + 0x70)) : -1; };
        for (int a : { A_PRIMARY, A_SIDEARM, A_HEAVY }) if (j->st[a] == 3) { j->want = a == A_SIDEARM; j->tries = 3; j->again = 0; }
        if (j->want >= 0 && now_ms() >= j->again) { if (group() == j->want || !j->tries--) j->want = -1; else { j->push |= 1ull << 13; j->again = now_ms() + 400; } }
        if (static const bool log = getenv("KZ_KBM_LOG") != nullptr; log) { static u32 was; u32 w = ld32(P(self + 0x29C)); if (w != was) { was = w; kz_log("weapon %08X group %d", w, group()); u32 pr = ld32(P(MODES + 0x240)); std::string m; for (int f = 0; f < FN; f++) m += std::to_string(f) + ":" + std::to_string((s32)ld32(P(pr + 0x64 + f * 4))) + " "; kz_log("map %s", m.c_str()); } }
    }
    orig_00174DD8(ctx, base);
}
static void wheel_zoom(PPUContext& ctx, u8* base, u32 self) {
    Joy* j = player_joy(); if (!j) return; static int want; static u64 again; static int tries; const u32 who = ld32(P(self + 0x10)); if (!look_ok || !mem_ok(who)) { want = 0; return; } // the same state as for looking
    const u32 w = guest(ctx, base, sub_00135448, who); if (!mem_ok(w)) { want = 0; return; } u32 items = 0; const u32 have = sights(ctx, base, w, items); if (!have) { want = 0; return; }
    const int now = (int)ld32(P(w + 0x188)), count = (int)have, way = (j->st[A_ZOOMIN] == 3) - (j->st[A_ZOOMOUT] == 3); if (now < 1 || count < 3) { want = 0; return; }
    if (way) { want = std::min(std::max((want ? want : now) + way, 1), count - 1); tries = count; again = 0; } if (want == now) want = 0; if (want && now_ms() >= again) { if (tries-- <= 0) want = 0; else { j->push |= 1ull << 3; again = now_ms() + 200; } }
    if (static const bool log = getenv("KZ_KBM_LOG") != nullptr; log && (way || want)) kz_log("zoom: %d of %d, wanted %d", now, count, want);
}
HOOK(00176040) { // profile +60: zoom while held, else the button toggles it
    soldier = (u32)ctx.r[3];
    wheel_zoom(ctx, base, (u32)ctx.r[3]);
    const u32 pr = ld32(P(MODES + 0x240)); if (!mem_ok(pr) || (!kbm_active() && !pad_custom())) { orig_00176040(ctx, base); return; } u8 was = P(pr + 0x60)[0]; P(pr + 0x60)[0] = kbm_active() ? !toggle_aim : !pad_aim_toggle(); orig_00176040(ctx, base); P(pr + 0x60)[0] = was;
}
// ---- things the console turns with the controller in the player's hands: valves and charges. Here the mouse goes round in circles, or left (anticlockwise) and right, or A and D are held.
static double turning(Joy* j, double speed) { return j->spin + ((j->st[A_RIGHT] & 1) - (int)(j->st[A_LEFT] & 1)) * speed * ldf(DT); }
static bool holding_on(Joy* j) { return j->fn[20] & j->fn[21] & 1; }      // the engine's actions GrabLeftHand and GrabRightHand: both mouse buttons
PPU_FUNC(sub_00127368); static u32 valve_control; static Hands::Want valve_want; static bool valve_ours;
static void valve_controller(PPUContext& ctx, u8* base) { // who turns a valve: {+100 where the hands want to be, +104 +108 0 while the left and right hand hold on, 1 while they are open}. It writes the controller's values during the valve's update, so ours come after
    const u32 who = (u32)ctx.r[3]; sub_00127368(ctx, base); valve_control = who; if (valve_ours) { stf(who + 0x100, (float)valve_want.hand); stf(who + 0x104, !valve_want.closed); stf(who + 0x108, !valve_want.closed); }
}
HOOK(00125BF0) { // a valve. +11C who turns it, +240 how far it is turned, +248 where the hands are; data +174..178 the valve's range, +180..184 how far arms reach, +188 how fast, in degrees. Clockwise is positive
    const u32 self = (u32)ctx.r[3], who = ld32(P(self + 0x11C)); Joy* j = player_joy(); if (!who || who != valve_control || !j || !kbm_active()) { valve_ours = false; orig_00125BF0(ctx, base); return; }
    static u32 valve; static Hands hands; const u32 data = ld32(P(self + 0xC4)); const double rad = .01745329, lo = ldf(data + 0x180) * rad, hi = ldf(data + 0x184) * rad, fast = ldf(data + 0x188) * rad, hand = ldf(self + 0x248), now = ldf(self + 0x240);
    if (valve != self) { valve = self; hands = {}; hands.way = ldf(data + 0x178) * rad - now > now - ldf(data + 0x174) * rad ? 1 : -1; }                  // most likely it has to go to the end that is further away: the hands begin there
    valve_want = hands.want(holding_on(j), turning(j, fast) / 3, hand, lo, hi); valve_ours = true; orig_00125BF0(ctx, base); valve_ours = false; hands.moved(ldf(self + 0x248) - hand);
    if (static const bool log = getenv("KZ_KBM_LOG") != nullptr; log) kz_log("valve: owed %.3f hand %.3f of %.3f..%.3f at %.1f, %s, valve %.3f of %.1f..%.1f, way %d", hands.owed, ldf(self + 0x248), lo, hi, fast, valve_want.closed ? "hold" : "back", ldf(self + 0x240), ldf(data + 0x174), ldf(data + 0x178), hands.way);
}
HOOK(00119C90) { // a charge being armed: +100 how far the hands are turned, +10C held still
    const u32 self = (u32)ctx.r[3]; orig_00119C90(ctx, base); Joy* j = player_joy(); if (!j || !kbm_active()) return; static u32 charge; static double at; static u64 seen; if (charge != self || now_ms() - seen > 500) { charge = self; at = 0; } seen = now_ms();
    at = std::min(std::max(at + turning(j, 4) / 2, -1.5708), 1.5708); stf(self + 0x100, (float)at); if (static const bool log = getenv("KZ_KBM_LOG") != nullptr; log) kz_log("charge: %.3f still %d hands %.0f %.0f", at, P(self + 0x10C)[0], ldf(self + 0x104), ldf(self + 0x108));
}

static bool in_game() { return now_ms() - last_tick < 150; }
bool kbm_in_play() { return in_game(); }
// ---- menus know a controller's buttons only
void kbm_menu_pad(PadState& p) {
    if (waiting >= 0) return;
    if (static const bool unlock = getenv("KZ_TEST_UNLOCK") != nullptr; unlock) if (u32 pr = ld32(P(MODES + 0x240)); mem_ok(pr)) P(pr + 0x5B1C)[0] = 1; // tests: every mission can be chosen
    static bool old[KEY_COUNT]; static std::mutex m; std::lock_guard g(m);
    if (in_game()) { // what was down when the menu opened does nothing in it. In a real-time cut scene Enter is X, held as long as Enter is: X skips it, as on a controller. In play Enter is not bound (X would jump)
        // Down in a skirmish match looks the same to us, and "PRESS X TO RESPAWN" shows the key for jumping (Space): that key respawns too, while the text is there (GitHub issue 46). Cut scenes have no such text, so Space does not skip them.
        const bool named = in_cut_scene && GetTickCount64() - x_prompt_ms < 200 && bound[A_JUMP] > 0 && held[bound[A_JUMP]];
        if (static bool was; named != was) { was = named; if (named) kz_log("kbm: the key of the prompt respawns"); }
        if (const bool skip = named || (in_cut_scene && (held[0x1C] || held[0x11C]))) { p.d2 |= 0x40; if (static u64 said; GetTickCount64() - said > 2000) { said = GetTickCount64(); if (!named) kz_log("kbm: Enter skips the cut scene"); } }
        for (int k = 0; k < KEY_COUNT; k++) old[k] = held[k]; return; }
    auto h = [](int k) { if (!held[k]) old[k] = false; return held[k] && !old[k]; };
    p.d1 |= (u8)((h(0x148) || h(0x11)) << 4 | (h(0x14D) || h(0x20)) << 5 | (h(0x150) || h(0x1F)) << 6 | (h(0x14B) || h(0x1E)) << 7 | h(0x1C) << 3 | h(bound[A_OBJECTIVES])); p.d2 |= (u8)((h(0x1C) || h(0x39) || h(0x11C)) << 6 | (h(0x01) || h(0x0E)) << 5 | h(0x10) << 2 | h(0x12) << 3 | h(0x2D) << 7 | h(0x2C) << 4);
}

// ---- the cursor in menus. The menu system ("widgets") asks for the buttons once per frame and draws every entry of a list; both are hooked. An entry under the cursor gets selected the way
// the menu expects it, with steps of up, down, accept and back, one per two frames, or chosen at once with the engine's own function (choose_entry); its scripts cannot tell the difference. Widget: +5C selected, +78 parent, +98 x y w h in a picture of 1280x720, +A8 opacity
static std::atomic<float> cursor_x{ -1 }, cursor_y{ -1 }; static std::atomic<u32> cursor_moves; static std::atomic<u64> menu_seen;
struct Box { float x0, y0, x1, y1; bool has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; } };
struct Entry { u32 at, list, row; float x, y, w, h, cx0, cy0, cx1, cy1; bool selected, focus; std::vector<Box> parts; bool whole = false; /* a high row that answers like a low one */ bool hit(float px, float py) const { if (px < std::max(x, cx0) || px >= std::min(x + w, cx1) || py < std::max(y, cy0) || py >= std::min(y + h, cy1)) return false; if ((h < 60 || whole) && !parts.empty()) return true; /* a row answers wherever its bar would light up: no dead strips between the rows */ for (auto& b : parts) if (b.has(px, py)) return true; return false; } }; static std::vector<Entry> drawing, entries; static std::vector<TrophyRow> trophies; static u32 drawing_frame; // of the frame being drawn, of the one before
PPU_FUNC(sub_004776E8); PPU_FUNC(sub_0049FD48); PPU_FUNC(sub_00B12268); PPU_FUNC(sub_00478BD8); PPU_FUNC(sub_0047BA48);
static bool widget(u32 a) { return a >= 0x20000000 && a < 0x30000000 && !(a & 3) && ld32(P(a)) >= 0xFAA790 && ld32(P(a)) < 0xFAE7C0; }
// What can be seen of an entry: its words, boxes and sliders. Only they answer to the cursor, not the empty rest of the row. Drawn inside the entry's own drawing.
static std::vector<Box> seen_parts; static int entry_depth;
static Box text_box(u32 a) { // a label: +C8 the width and height of its text, +100 the corners of its place, +E8 the text with its alignment
    const float x0 = ldf(a + 0x100), y0 = ldf(a + 0x104), x1 = ldf(a + 0x108), y1 = ldf(a + 0x10C), w = std::min(ldf(a + 0xC8), x1 - x0), mid = (y0 + y1) / 2, half = ldf(a + 0xCC) * .4f; float x = x0;
    if (u32 t = ld32(P(a + 0xE8)); mem_ok(t)) { std::string s; for (u32 i = 0, n = std::min(ld32(P(t + 8)), 24u); i < n; i++) s += (char)P(t + 0x11 + i * 2)[0]; if (s.find("align=right") != s.npos) x = x1 - w; else if (s.find("align=cent") != s.npos) x = (x0 + x1 - w) / 2; }
    return { x - 2, mid - half, x + w + 2, mid + half };
}
// The game's questions ("ARE YOU SURE YOU WANT TO LEAVE THIS GAME?") are a page in front of the page, which goes on being drawn: popupgeneric.jsp, a box at 320,254 550x206 with its message and one line of text for both buttons
static int prompt_mode(); static struct { u64 at; Box line; std::string text; } question;
static std::string label_text(u32 a) { std::string s; if (u32 t = ld32(P(a + 0xE8)); mem_ok(t)) for (u32 i = 0, n = std::min(ld32(P(t + 8)), 300u); i < n; i++) { const u8* c = P(t + 0x10 + i * 2); s += c[0] > 0x10 ? '\1' : c[0] ? '?' : (char)c[1]; } /* 1: a Chinese, Japanese or Korean sign */ return s; }
static void label_drawn(PPUContext& ctx, u8* base) { const u32 a = (u32)ctx.r[3]; sub_00478BD8(ctx, base); if (!entry_depth && ld32(P(a)) == 0xFAAB28 && std::fabs(ldf(a + 0x98) - 320) < 2 && std::fabs(ldf(a + 0x9C) - 404) < 2 && std::fabs(ldf(a + 0xA0) - 530) < 2 && ldf(a + 0xA8) > .02f && ldf(a + 0xC8) > 1) question = { now_ms(), text_box(a), label_text(a) };
    if (entry_depth && ld32(P(a)) == 0xFAAB28 && ldf(a + 0xA8) > .02f && ldf(a + 0xC8) > 1 && seen_parts.size() < 2000) seen_parts.push_back(text_box(a)); }
static void image_drawn(PPUContext& ctx, u8* base) { const u32 a = (u32)ctx.r[3]; sub_0047BA48(ctx, base); if (entry_depth && ld32(P(a)) == 0xFAB054 && ldf(a + 0xA8) > .02f && ldf(a + 0xA0) > 4 && ldf(a + 0xA4) > 4 && seen_parts.size() < 2000) { const float more = ldf(a + 0xA0) < 14 ? 5.f : 0; seen_parts.push_back({ ldf(a + 0x98) - more, ldf(a + 0x9C), ldf(a + 0x98) + ldf(a + 0xA0) + more, ldf(a + 0x9C) + ldf(a + 0xA4) }); } } // a thin arrow is a little wider for the cursor
static void entry_drawn(PPUContext& ctx, u8* base) {
    const u32 a = (u32)ctx.r[3]; if (!entry_depth) seen_parts.clear(); const size_t first = seen_parts.size(); entry_depth++; sub_004776E8(ctx, base); entry_depth--; if (ld32(P(a)) != 0xFAA9E4 || ldf(a + 0xA8) < .02f || ld32(P(ld32(P(0xF1CA90)) + 8)) - ld32(P(a + 0x64)) > 1) return; menu_seen = now_ms(); u32 up = ld32(P(a + 0x78)), list = widget(up) ? ld32(P(up + 0x78)) : 0; if (!widget(list)) list = up;
    const u32 frame = ld32(P(ld32(P(0xF1CA90)) + 8)); if (frame != drawing_frame) { drawing_frame = frame; entries.swap(drawing); drawing.clear(); static bool had = false; if (had || !trophies.empty()) trophy_rows_set(trophies); had = !trophies.empty(); trophies.clear(); } for (auto& e : drawing) if (e.at == a) return;
    Entry e{ a, list, 0, ldf(a + 0x98), ldf(a + 0x9C), ldf(a + 0xA0), ldf(a + 0xA4), 0, 0, 1280, 720, P(a + 0x5C)[0] == 1, widget(list) && P(list + 0x5C)[0] == 1, { seen_parts.begin() + first, seen_parts.end() } }; std::erase_if(e.parts, [&](const Box& b) { return b.x1 - b.x0 > e.w * .9f && b.x1 - b.x0 > 300; }); // not a bar behind the whole row
    int deep = 0; for (u32 p = up; widget(p) && deep < 16; p = ld32(P(p + 0x78)), deep++) { // everything round it cuts it off, except the plain groups, which scroll along; an entry inside an entry is one value of a row like "MAP < ALL >"
        float x = ldf(p + 0x98), y = ldf(p + 0x9C), w = ldf(p + 0xA0), h = ldf(p + 0xA4); if (w > 1 && h > 1 && ld32(P(p)) != 0xFAA854) { e.cx0 = std::max(e.cx0, x); e.cy0 = std::max(e.cy0, y); e.cx1 = std::min(e.cx1, x + w); e.cy1 = std::min(e.cy1, y + h); } if (!e.row && ld32(P(p)) == 0xFAA9E4) e.row = p; } // +64: the frame a widget was last drawn in. A hidden panel still goes through its entries
    if (widget(list) && std::fabs(ldf(list + 0xA0) - TROPHY_LIST) < .3f) { // the page TROPHIES: its rows stand one below the other in a group that scrolls
        e.whole = true; if (const int row = trophy_row_at(e.y - ldf(up + 0x9C), e.h); row >= 0 && e.y + e.h > e.cy0 && e.y < e.cy1) trophies.push_back({ row, e.x + 6, e.y + 4, e.cx0, e.cy0, e.cx1, e.cy1, std::clamp(ldf(a + 0xA8), 0.f, 1.f) }); }
    if (drawing.size() < 400) drawing.push_back(e);
}
float kbm_slider_width(int s) { return 190.f + s; } // in the page (port_menu.cpp): each of ours has its own, by which it is known again
static std::atomic<bool> rows_changed;
struct Slider { u32 row; float x, w, at; int own; }; static std::vector<Slider> sliders; PPU_FUNC(sub_0047E358);
// The list draws the row before its first and the one after its last too: words are cut off at the panel's edge, the frame of a slider is not. The list moves with its rows, the panel around it stays.
static bool slider_outside(u32 a) {
    const float wide = ldf(a + 0xA0); if (!(wide > GFX_SLIDER_WIDTH - .5f && wide < GFX_SLIDER_WIDTH + GFX_SLIDERS) && !(wide > PAD_SLIDER_WIDTH - .5f && wide < PAD_SLIDER_WIDTH + PAD_SLIDERS)) return false; // the list of keys cuts by itself
    u32 row = 0, list = 0; int deep = 0; for (u32 p = ld32(P(a + 0x78)); widget(p) && deep < 12; p = ld32(P(p + 0x78)), deep++) {
        if (!row) { if (ld32(P(p)) == 0xFAA9E4) row = p; } else if (!list) { if (ld32(P(p)) == 0xFAA854) list = p; } else if (ldf(p + 0xA4) >= 100) return ldf(row + 0x9C) < ldf(p + 0x9C) - 1 || ldf(row + 0x9C) + ldf(row + 0xA4) > ldf(p + 0x9C) + ldf(p + 0xA4) + 1; } return false;
}
static PPUFunc* widget_picture_orig; static void widget_picture(PPUContext& ctx, u8* base) { const u32 a = (u32)ctx.r[3]; if (mem_ok(a) && ld32(P(a)) == 0xFAB7C8 && slider_outside(a)) return; widget_picture_orig(ctx, base); } // what every plain widget is drawn with
static void slider_drawn(PPUContext& ctx, u8* base) { // +D0 least, +D4 most, +D8 now
    const u32 a = (u32)ctx.r[3]; sub_0047E358(ctx, base); if (ld32(P(a)) != 0xFAB7C8) return; if (entry_depth) seen_parts.push_back({ ldf(a + 0x98), ldf(a + 0x9C) + 6, ldf(a + 0x98) + ldf(a + 0xA0), ldf(a + 0x9C) + ldf(a + 0xA4) - 6 }); static u32 frame; if (frame != drawing_frame) { frame = drawing_frame; sliders.clear(); } u32 row = 0; int deep = 0; for (u32 p = ld32(P(a + 0x78)); widget(p) && !row && deep < 8; p = ld32(P(p + 0x78)), deep++) if (ld32(P(p)) == 0xFAA9E4) row = p;
    const float lo = ldf(a + 0xD0), hi = ldf(a + 0xD4); if (row && hi > lo && sliders.size() < 50) { int own = -1; for (int s = 0; s < SLIDE_COUNT; s++) if (std::fabs(ldf(a + 0xA0) - kbm_slider_width(s)) < .3f) own = s; for (int k = 0; k < GFX_SLIDERS; k++) if (std::fabs(ldf(a + 0xA0) - GFX_SLIDER_WIDTH - k) < .3f) own = SLIDE_COUNT + k; for (int k = 0; k < PAD_SLIDERS; k++) if (std::fabs(ldf(a + 0xA0) - PAD_SLIDER_WIDTH - k) < .3f) own = SLIDE_COUNT + GFX_SLIDERS + k; sliders.push_back({ row, ldf(a + 0x98), ldf(a + 0xA0), (ldf(a + 0xD8) - lo) / (hi - lo), own }); }
}
struct LegendKey { int button; float x, y, w, h; }; static std::vector<LegendKey> legend;
static void legend_drawn(PPUContext& ctx, u8* base) { // "[ENTER] SELECT": +B0, 21 times 28h {text, .., +C the widget that shows it}. The picture's name is in the text: ok, cancel ..
    const u32 a = (u32)ctx.r[3]; sub_0049FD48(ctx, base); menu_seen = now_ms(); legend.clear(); if (ld32(P(a)) != 0xFAE344) return;
    for (int i = 0; i < 21; i++) {
        const u32 e = a + 0xB0 + i * 0x28, t = ld32(P(e)), w = ld32(P(e + 12)); if (!mem_ok(t) || !widget(w)) continue; const u32 n = std::min(ld32(P(t + 8)), 60u); std::string s; for (u32 k = 0; k < n; k++) s += (char)P(t + 16 + k * 2 + 1)[0]; size_t q = s.find("name="); if (q == s.npos) continue; s = s.substr(q + 5); s = s.substr(0, s.find_first_of(" >/"));
        static const std::map<std::string, int> b = { { "ok", 2 }, { "cancel", 1 }, { "square", 3 }, { "triangle", 0 }, { "start", 8 }, { "select", 9 }, { "L1", 6 }, { "R1", 7 } }; if (auto f = b.find(s); f != b.end()) { Box q{ ldf(w + 0x98), ldf(w + 0x9C), ldf(w + 0x98) + ldf(w + 0xA0), ldf(w + 0x9C) + ldf(w + 0xA4) }; if (ld32(P(w)) == 0xFAAB28 && ldf(w + 0xC8) > 1) q = text_box(w); legend.push_back({ f->second, q.x0, q.y0, q.x1 - q.x0, q.y1 - q.y0 }); }
    }
}
// 484570(id): the tag of a page (what its scripts work with); +16 of a widget is the id of the tag it shows
static u32 tag_call(PPUContext& ctx, u8* base, u32 tag, u32 slot, u32 a = 0) { const u32 vt = ld32(P(tag)), d = mem_ok(vt) ? ld32(P(vt + slot)) : 0, f = mem_ok(d) ? ld32(P(d)) : 0; if (f < kz_text_begin || !kz_func_table[(f - kz_text_begin) / 4]) return 0; ctx.r[3] = tag; ctx.r[4] = a; kz_func_table[(f - kz_text_begin) / 4](ctx, base); return (u32)ctx.r[3]; }
static u32 tag_of(PPUContext& ctx, u8* base, u32 w) { const u32 id = ld32(P(w + 16)); if (!id) return 0; ctx.r[3] = id; kz_func_table[(0x484570 - kz_text_begin) / 4](ctx, base); return (u32)ctx.r[3]; }
// The engine's own way to choose an entry of a list (490510, "SetSelectedIndex" of its scripts), which its up and down buttons end in as well: an entry any number of rows away
// is chosen in the same frame. List tag: +18C how many entries, +190 their tags. False: not such a list, then steps of up and down do it.
static bool choose_entry(PPUContext& ctx, u8* base, const Entry& to) {
    const u64 r3 = ctx.r[3], r4 = ctx.r[4]; bool done = false; const u32 list = tag_of(ctx, base, to.list), item = tag_of(ctx, base, to.at), vt = mem_ok(list) ? ld32(P(list)) : 0;
    if (mem_ok(item) && mem_ok(vt) && mem_ok(ld32(P(vt + 0xB8))) && ld32(P(ld32(P(vt + 0xB8)))) == 0x490510) { const u32 n = ld32(P(list + 0x18C)), at = ld32(P(list + 0x190)); if (n < 1000 && mem_ok(at)) for (u32 i = 0; i < n && !done; i++) if (ld32(P(at + i * 4)) == item) { if (tag_call(ctx, base, list, 0xB4) != i) { tag_call(ctx, base, list, 0xB8, i); P(0x11F2520)[0] = 1; /* the menus' sound for it, as after a button (490FC8) */ } done = true; } }
    ctx.r[3] = r3; ctx.r[4] = r4; return done;
}
enum { B_BACK = 1, B_ACCEPT = 2, B_L1 = 6, B_R1 = 7, B_UP = 12, B_RIGHT, B_DOWN, B_LEFT }; // the engine's order of buttons
// ---- the screens of a match (GitHub issue 56): spawn map, character, score, factions, squads. They have a row of tabs, which L1 and R1 go through, and below it things that are no lists with an entry above the other.
// The map of spawn points (a widget of table F9CD20): +B0 how many points, +B4 {point - 0xC, .., ..}, +E4 the map. Its tag: +170 {how many, list} of the points that can be chosen, +194 the one chosen, +198 the one accepted.
constexpr u32 TAB_BOX = 0xFAB8B0, LIST = 0xFAAD90, PANEL = 0xFAB234;
struct SpawnPoint { u32 at; float x, y; }; static std::vector<SpawnPoint> spawns; static u32 spawn_map; static u64 spawns_at; static PPUFunc* spawn_map_orig;
static void spawn_map_drawn(PPUContext& ctx, u8* base) {
    const u32 a = (u32)ctx.r[3]; spawn_map_orig(ctx, base); const u32 n = ld32(P(a + 0xB0)), list = ld32(P(a + 0xB4)), map = ld32(P(a + 0xE4)); if (!mem_ok(list) || !mem_ok(map) || n > 200) return;
    spawns.clear(); spawn_map = a; spawns_at = now_ms(); const u32 out = ((u32)ctx.r[1] - 0x80) & ~15u;
    for (u32 i = 0; i < n; i++) { const u32 p = ld32(P(list + i * 12)); if (!mem_ok(p) || !(ld32(P(p - 0xC + 0xE4)) & 2)) continue; guest(ctx, base, kz_func_table[(0x28CBC8 - kz_text_begin) / 4], out, map, p - 0xC + 0xB0, 0u); spawns.push_back({ p - 0xC, ldf(out), ldf(out + 4) }); } // the engine's own way from the world to the menu's 1280x720
}
struct MatchScreen { // the way to something that takes more than one step
    int goal = -1, tab = -1; u64 until = 0, again = 0;                      // the tab clicked, the one we were on when L1 or R1 was pressed last
    u32 to = 0, from = 0; int tries = 0; u64 step = 0;                      // the way to a thing: what was chosen before the last step
    bool tabs(int& press) {                                                // on the way to a tab: each one is a page of its own, which opens first
        std::vector<const Entry*> t; for (auto& e : entries) if (e.list && ld32(P(e.list)) == TAB_BOX) t.push_back(&e); std::sort(t.begin(), t.end(), [](auto* a, auto* b) { return a->x < b->x; });
        press = 0; if (goal < 0) return false; const u64 now = now_ms(); int at = -1; for (int i = 0; i < (int)t.size(); i++) if (t[i]->selected) at = i; if (now > until || at == goal || goal >= (int)t.size()) { if (now > until || at == goal) { goal = -1; return false; } return true; }
        if (at >= 0 && (at != tab || now >= again)) { tab = at; again = now + 700; press = at < goal ? B_R1 : B_L1; } return true;
    }
};
static MatchScreen match_screen;
static bool on_match_screen() { for (auto& e : entries) if (e.list && ld32(P(e.list)) == TAB_BOX) return true; return false; }
// True: the cursor was dealt with here. False: a plain list, for the code below. `press` a button, or 0; `done`: nothing more to do until the cursor moves
static bool match_cursor(PPUContext& ctx, u8* base, float x, float y, bool click, int& press, bool& done) {
    auto& m = match_screen; press = 0; done = true; const u64 t = now_ms(); std::vector<const Entry*> tabs; for (auto& e : entries) if (e.list && ld32(P(e.list)) == TAB_BOX) tabs.push_back(&e);
    std::sort(tabs.begin(), tabs.end(), [](auto* a, auto* b) { return a->x < b->x; });
    for (int i = 0; i < (int)tabs.size(); i++) if (auto& e = *tabs[i]; x >= e.x && x < e.x + e.w && y >= e.y - 4 && y < e.y + e.h + 4) { if (click && !e.selected) { m.goal = i; m.tab = -1; m.until = t + 2500; } return true; } // only a click opens a tab
    if (t - spawns_at < 150) { // the spawn point under the cursor is chosen, a click spawns there
        const SpawnPoint* found = nullptr; float best = 20; const u64 r3 = ctx.r[3], r4 = ctx.r[4]; const u32 tag = tag_of(ctx, base, spawn_map); ctx.r[3] = r3; ctx.r[4] = r4; if (!mem_ok(tag) || ld32(P(tag + 0x198))) return true;
        const u32 n = ld32(P(tag + 0x170)), list = ld32(P(tag + 0x174)), side = ld32(P(tag + 0x16C)); auto usable = [&](u32 p) { // as 392E78 sees to it for the d-pad: a point that belongs to someone, and not to the enemy
            const u64 r3 = ctx.r[3], r4 = ctx.r[4]; const u32 owner = tag_call(ctx, base, p, 0x5C); bool ok = owner && side; if (ok) { ctx.r[3] = owner; ctx.r[4] = side; kz_func_table[(0x58C490 - kz_text_begin) / 4](ctx, base); ok = !(ctx.r[3] & 0xFF); } ctx.r[3] = r3; ctx.r[4] = r4; return ok; };
        for (auto& p : spawns) if (const float d = std::hypot(p.x - x, p.y - y); d < best && n < 200 && mem_ok(list)) for (u32 i = 0; i < n; i++) if (ld32(P(list + i * 4)) == p.at && usable(p.at)) { found = &p; best = d; }
        if (found) { if (ld32(P(tag + 0x194)) != found->at) { guest(ctx, base, kz_func_table[(0x3915D8 - kz_text_begin) / 4], tag, found->at); P(0x11F2520)[0] = 1; } /* what its up, down, left and right end in */ if (click) press = B_ACCEPT; } return true;
    }
    // The other things: rows of which only one value shows (badges and weapons), and panels (squads). Where they are, which one is chosen now
    struct Thing { const Entry* e; Box box; bool now, strip; float mid() const { return (box.y0 + box.y1) / 2; } }; std::vector<Thing> things;
    for (auto& e : entries) { if (!e.list) continue; const u32 kind = ld32(P(e.list)); const float cw = e.cx1 - e.cx0; const Box shown{ std::max(e.x, e.cx0), std::max(e.y, e.cy0), std::min(e.x + e.w, e.cx1), std::min(e.y + e.h, e.cy1) }; if (shown.x1 - shown.x0 < 4 || shown.y1 - shown.y0 < 4) continue;
        if (kind == LIST && e.selected && std::fabs(cw - e.w) < 3 && std::fabs(e.cy1 - e.cy0 - e.h) < 3 && e.h > 60) { Box b{ e.cx0, e.cy0, e.cx1, e.cy1 }; for (auto& o : entries) if (!o.row && std::fabs(o.y - e.y) < 3 && std::fabs(o.x - b.x0) < 3) b.x1 = std::max(b.x1, std::min(o.x + o.w, o.cx1)); things.push_back({ &e, b, e.focus, true }); }
        else if (kind == PANEL && !e.row && e.selected) { const Box all{ e.cx0, e.cy0, e.cx1, e.cy1 }; things.push_back({ &e, all.x1 - all.x0 > 800 ? shown : all, e.focus, false }); } } // the head of each squad is the chosen one of its panel: the whole panel answers
    std::erase_if(things, [&](const Thing& a) { if (a.strip) return false; for (auto& b : things) if (b.strip && std::fabs(a.box.y0 - b.box.y0) < 3 && std::fabs(a.box.x0 - b.box.x0) < 3) return true; return false; }); // the frame round such a row
    const Thing* to = nullptr, * at = nullptr; for (auto& q : things) { if (q.box.has(x, y)) to = &q; if (q.now) at = &q; } if (!to) return !things.empty();
    if (to == at) { m.to = 0; if (!click) return true; if (!to->strip) press = B_ACCEPT; else { const Entry& e = *to->e; press = x < e.cx0 + (e.cx1 - e.cx0) / 2 ? B_LEFT : B_RIGHT; } return true; } // the arrows stand at both ends of the row's value: its left half is the one, the rest of the row the other
    done = false; if (m.to != to->e->list) { m.to = to->e->list; m.from = 0; m.tries = 0; m.step = 0; } const u32 now = at ? at->e->list ^ at->e->at : 1; if (now == m.from && t < m.step) return true; if (now == m.from ? ++m.tries > 2 : false) { m.to = 0; done = true; return true; } if (now != m.from) m.tries = 0; m.from = now; m.step = t + 250; // one step at a time, as with the buttons; none of them helped: enough
    if (!at) press = B_DOWN; else if (std::fabs(to->mid() - at->mid()) > 12) press = to->mid() > at->mid() ? B_DOWN : B_UP; else press = to->box.x0 > at->box.x0 ? B_RIGHT : B_LEFT; return true;
}
static void menu_cursor(PPUContext& ctx, u8* base) { // (provider, {float sticks[4], .., +14 u8 buttons[16]}*)
    const u32 out = (u32)ctx.r[4]; sub_00B12268(ctx, base);
    if (!(ctx.r[3] & 0xFF)) return;
    static u32 seen_move, seen_click, seen_back, seen_up, seen_down, target; static bool follow, click, pressed, drag; static int drag_way; static int steps, button, tries; static u64 wait, cross; const u64 t = now_ms();
    const u32 mv = cursor_moves, cl = presses[KEY_MOUSE1], bk = presses[KEY_MOUSE2], up = presses[KEY_WHEEL_UP], dn = presses[KEY_WHEEL_DOWN];
    if (in_game() || t - last_tick < 400 || waiting >= 0) { seen_move = mv; seen_click = cl; seen_back = bk; seen_up = up; seen_down = dn; follow = click = false; steps = 0; return; }
    static const bool log = getenv("KZ_KBM_LOG") != nullptr; if (log && (mv != seen_move || cl != seen_click || bk != seen_back)) { kz_log("menu: cursor %.0f %.0f click %u back %u, %zu entries", cursor_x.load(), cursor_y.load(), cl, bk, entries.size()); for (auto& e : entries) kz_log("menu:   %08X of %08X (%X) at %.0f %.0f %.0f %.0f clip %.0f %.0f %.0f %.0f%s%s%s", e.at, e.list, e.list ? ld32(P(e.list)) : 0, e.x, e.y, e.w, e.h, e.cx0, e.cy0, e.cx1, e.cy1, e.selected ? " selected" : "", e.focus ? " focus" : "", e.row ? " inside" : ""); for (auto& e : entries) for (auto& b : e.parts) kz_log("menu:   part %.0f %.0f %.0f %.0f", b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0); }
    static u32 frame; static int holding = -1; const u32 gui = ld32(P(0xF1CA90)), f = mem_ok(gui) ? ld32(P(gui + 8)) : 0; if (f == frame) { if (holding >= 0) P(out + 0x14)[holding] = 255; return; } frame = f; holding = -1; // buttons are asked for more often than the menu looks at them: one decision per frame
    auto press = [&](int b) { if (log) kz_log("menu: press %d", b); P(out + 0x14)[b] = 255; holding = b; pressed = true; }; if (pressed) { pressed = false; return; } // a frame without it makes the next one a new press
    static u64 moved_at; static int asked; if (log) asked++; if (mv != seen_move) { if (!follow) { moved_at = t; asked = 0; } seen_move = mv; follow = true; }
    if (bk != seen_back) { seen_back = bk; follow = click = false; steps = 0; wait = t + 200; press(B_BACK); return; }
    if (up != seen_up) { seen_up++; follow = false; steps = 0; press(B_UP); return; } if (dn != seen_down) { seen_down++; follow = false; steps = 0; press(B_DOWN); return; }
    if (cl != seen_click) { seen_click = cl; follow = click = true; tries = 0; }
    static struct { u64 t; float x, y; } path[16]; static int pi; if (t - path[pi].t >= 15) { pi = (pi + 1) & 15; path[pi] = { t, cursor_x, cursor_y }; } // where the cursor was lately
    static std::map<u32, std::pair<u64, u64>> lists; for (auto& e : entries) { auto& l = lists[e.list]; if (t - l.second > 150) l.first = t; l.second = t; } if (lists.size() > 200) lists.clear(); // since when each list has been there
    static u32 chosen; static u64 chosen_at; for (auto& e : entries) if (!e.row && e.focus && e.selected && e.at != chosen) { chosen = e.at; chosen_at = t; }
    if (drag) { // a slider follows the cursor while the button is down, in the steps it has
        const Slider* sl = nullptr; for (auto& e : sliders) if (e.row == target) sl = &e; if (!held[KEY_MOUSE1] || !sl) { drag = false; drag_way = 0; return; }
        if (sl->own >= 0) { static float was = -1; if (cursor_x != was) { was = cursor_x; if (sl->own >= SLIDE_COUNT + GFX_SLIDERS) { pad_slider(PR_LOOK + sl->own - SLIDE_COUNT - GFX_SLIDERS, (cursor_x - sl->x) / sl->w); return; } if (sl->own >= SLIDE_COUNT) { const int r = gfx_slider_row(sl->own - SLIDE_COUNT); const float before = gfx_slider(r); gfx_slider(r, (cursor_x - sl->x) / sl->w); if (gfx_slider(r) != before) rows_changed = true; return; } const std::string before = kbm_slider_value(sl->own); kbm_slider(sl->own, (cursor_x - sl->x) / sl->w); if (kbm_slider_value(sl->own) != before) rows_changed = true; } return; } // one of ours goes straight to where the cursor is
        static float from; float d = (cursor_x - sl->x) / sl->w - sl->at; if (cursor_x != from) { from = cursor_x; drag_way = 0; } int way = d > .015f ? 1 : d < -.015f ? -1 : 0; if (!way || (sl->at <= 0 && way < 0) || (sl->at >= 1 && way > 0) || way == -drag_way) return; drag_way = way; press(way > 0 ? B_RIGHT : B_LEFT); return; }
    { int b = 0; if (match_screen.tabs(b)) { follow = click = false; if (b) press(b); return; } } // on the way to the tab that was clicked
    if (steps) { steps--; press(button); if (!steps) wait = t + 80; return; } if (!follow || t < wait) return;
    if (t - question.at < 150) { // a question: only its buttons answer, not the page behind it. One button: anywhere in its box
        const Box& l = question.line; const std::string& s = question.text; const size_t ok = s.find("name=ok"), no = s.find("name=cancel"); follow = false; if (!click) return; click = false; int b = 0;
        if (ok == s.npos || no == s.npos) { if (Box{ 320, 254, 870, 460 }.has(cursor_x, cursor_y)) b = ok != s.npos ? B_ACCEPT : no != s.npos ? B_BACK : 0; }
        else if (cursor_x >= l.x0 && cursor_x < l.x1 && cursor_y >= l.y0 - 6 && cursor_y < l.y1 + 6) { // where the second one begins: by the letters of both
            const int mode = prompt_mode(); auto letters = [&](size_t from, size_t to, int key) { float n = mode ? (float)key : 2; bool tag = true; for (size_t i = from; i < to; i++) { if (s[i] == '<') tag = true; else if (s[i] == '>') tag = false; else if (!tag) n += s[i] == 1 ? 1.8f : 1; } return n; };
            const float first = letters(ok, s.rfind('<', no), mode == 1 ? 7 : 3), second = letters(no, s.size(), mode == 1 ? 5 : 3); b = cursor_x < l.x0 + (l.x1 - l.x0) * first / (first + second) ? B_ACCEPT : B_BACK; }
        if (b) { press(b); wait = t + 200; } return; }
    if (click) for (auto& l : legend) if (cursor_x >= l.x && cursor_x < l.x + l.w && cursor_y >= l.y && cursor_y < l.y + l.h) { follow = click = false; press(l.button); wait = t + 200; return; } // the legend at the bottom can be clicked, and that of a question ("ARE YOU SURE ..") in front of everything else
    if (on_match_screen()) {
        int b = 0; bool done = true; if (match_cursor(ctx, base, cursor_x, cursor_y, click, b, done)) { if (done) follow = click = false; if (b) { press(b); wait = t + (b == B_ACCEPT ? 200 : 60); } return; } }
    const Entry* to = nullptr, * at = nullptr, * any = nullptr; const float x = cursor_x, y = cursor_y; // a tall one in a list that does not listen is the description of a mission
   
    // Values between two arrows: only the selected row shows its arrows, but the places of the others count as well
    auto arrow_place = [&](const Entry& e) { bool style = false; for (auto& n : entries) if (n.row) for (auto& o : entries) if (o.at == n.row && o.list == e.list) for (auto& b : o.parts) style |= b.x1 - b.x0 < 24 && fabsf((b.x0 + b.x1) / 2 - ldf(n.list + 0x98)) < 12;
        if (style && y >= e.y + 4 && y < e.y + e.h - 4) for (auto& n : entries) if (n.row == e.at) { const float a = ldf(n.list + 0x98), w = ldf(n.list + 0xA0); if (fabsf(x - a) < 10 || fabsf(x - a - w) < 10) return true; } return false; };
    // The matches found (JOIN GAME): a panel that is never the chosen one lies over the list and has rows at the same places; the list's row is the one that answers
    auto picked = [&](u32 list) { for (auto& e : entries) if (e.selected && e.list == list) return true; return false; };
    auto behind = [&](const Entry& e, const Entry* to) { return to && to->focus && e.list && !picked(e.list) && to->list && ld32(P(e.list)) == PANEL && ld32(P(to->list)) == LIST && std::fabs(e.y - to->y) < 3; };
    for (auto& e : entries) if (!e.row && (e.focus || e.h < 60 || e.whole) && (e.hit(x, y) || arrow_place(e) || (entries.size() == 1 && x >= e.x && x < e.x + e.w && y >= e.y && y < e.y + e.h)) && (!to || e.focus || !to->focus) && !behind(e, to)) to = &e;
    if (!to) { follow = click = false; return; } if (to->at != target) { target = to->at; tries = 0; } if (++tries > 6) { follow = click = false; return; }
    for (auto& e : entries) { if (e.row) continue; if (e.selected && e.list == to->list) at = &e; if (e.focus && (e.selected || !any)) any = &e; }
    if (to->selected && to->focus) { if (log && follow && !click && asked) kz_log("menu: chosen %llu ms and %d frames after the cursor moved", t - moved_at, asked); follow = false; if (!click) return; click = false;
        for (auto& e : entries) if (e.row == to->at && widget(e.list) && ld32(P(e.list)) == LIST) { // a row of values: its arrows stand at the right end of the value's box
            float x0 = ldf(e.list + 0x98), w = ldf(e.list + 0xA0), mid = x0 + w + 29; bool ends = false; for (auto& b : to->parts) ends |= b.x1 - b.x0 < 24 && b.x0 < x0 + 12 && b.x1 > x0 - 12; // or at both ends of it
            if (x < x0 - 12 || (!ends && x < x0 - 4)) return; if (ends) press(x < x0 + 14 ? B_LEFT : B_RIGHT); else press(x >= x0 + w - 4 && x < mid ? B_LEFT : B_RIGHT); wait = t + 60; return; }
        for (auto& e : sliders) if (e.row == to->at) { if (x >= e.x - 3 && x <= e.x + e.w + 3) { drag = true; drag_way = 0; } return; }
        press(B_ACCEPT); wait = t + 200; return; }
    if (!click) { bool panel = false; // on the way to the panel at the right the cursor crosses other entries of this list: they wait while it goes that way
        for (auto& e : entries) panel |= !e.row && !e.parts.empty() && e.list != to->list && e.x > to->x + 100; float wx = x, wy = y; u64 old = t; for (auto& q : path) if (t - q.t < 110 && q.t < old) { old = q.t; wx = q.x; wy = q.y; } if (panel && x - wx > 8 && x - wx > 2 * std::fabs(y - wy)) { tries--; return; } }
    if (to->focus) { // in the list that listens: so many entries up or down
        if (choose_entry(ctx, base, *to)) return;
        if (!at) { button = B_DOWN; steps = 1; return; } const bool side = fabsf(to->y - at->y) < to->h * .5f; button = side ? (to->x > at->x ? B_RIGHT : B_LEFT) : to->y > at->y ? B_DOWN : B_UP; steps = 0;
        for (auto& e : entries) if (!e.row && e.list == to->list && &e != at) { float a = side ? at->x : at->y, b = side ? to->x : to->y, c = side ? e.x : e.y; if (side != (fabsf(e.y - at->y) < to->h * .5f)) continue; steps += b > a ? c > a && c <= b : c < a && c >= b; } if (!steps) steps = 1; return;
    }
    if (any) { if (t < cross || (to->x > any->x && t - chosen_at < 700 && lists[to->list].first <= chosen_at)) { tries--; return; } press(to->x > any->x ? B_ACCEPT : B_BACK); cross = t + 400; if (tries > 3) follow = click = false; return; } // not at once when it was there before the entry was chosen: the panel of the entry before stands there a little longer // a list to the right belongs to the selected entry, one to the left is where this one came from
    if (click) { press(B_ACCEPT); wait = t + 200; } follow = click = false;
}
static int side; static u64 side_at; int kbm_menu_side(bool take) { int s = now_ms() - side_at < 200 ? side : 0; if (take) side = 0; return s; }
static void menu_buttons(PPUContext& ctx, u8* base) {
    const u32 out = (u32)ctx.r[4]; menu_cursor(ctx, base); if (!mem_ok(out)) return; const u8* b = P(out + 0x14); const int way = (b[B_RIGHT] > 127) - (b[B_LEFT] > 127); static int was; static u64 next; const u64 t = now_ms();
    if (way != was) { was = way; if (way) { side = way; side_at = t; } next = t + 450; } else if (way && t >= next) { side = way; side_at = t; next = t + 60; }
}
static bool menu_visible() { return now_ms() - menu_seen < 300; }

// ---- the options page (port_menu.cpp) and the file
static std::atomic<u32> bindings_version{ 1 }; static std::mutex controls_lock;
static std::filesystem::path controls_file() { return fs_user_root() / "controls.txt"; }
static void controls_save() {
    std::lock_guard g(controls_lock); auto f = controls_file(), t = f; t += ".tmp"; { std::ofstream o(t, std::ios::trunc); o << "sensitivity " << mouse_speed << "\naim_sensitivity " << aim_speed << "\nvehicle_sensitivity " << vehicle_speed << "\ninvert " << invert_y << "\naim_assist " << aim_assist << "\naim_toggle " << toggle_aim << "\nsprint_toggle " << toggle_sprint << "\ncrouch_toggle " << toggle_crouch << "\n"; for (int a = 0; a < A_COUNT; a++) o << kbm_actions[a].id << " " << key_id(bound[a]) << "\n"; if (!o.flush()) { kz_log("controls: cannot write %s", t.string().c_str()); return; } }
    std::error_code ec; std::filesystem::rename(t, f, ec); if (ec) kz_log("controls: cannot replace %s", f.string().c_str());
}
static const struct Slide { const char* label; std::atomic<float>& value; float least, most, step; } slides[SLIDE_COUNT] = { { "MOUSE SENSITIVITY", mouse_speed, .1f, 41, .1f }, { "AIM SENSITIVITY", aim_speed, 10, 200, 1 }, { "VEHICLE SENSITIVITY", vehicle_speed, .1f, 41, .1f } };
static bool slide_set(int s, float v) { auto& d = slides[s]; if (!(v > 0)) return false; v = std::min(std::max(std::round(v / d.step) * d.step, d.least), d.most); if (std::fabs(v - d.value) < d.step / 2) return false; d.value = v; return true; }
static void controls_default() { mouse_speed = 10; aim_speed = 100; vehicle_speed = 10; invert_y = aim_assist = toggle_aim = toggle_sprint = toggle_crouch = false; for (int a = 0; a < A_COUNT; a++) bound[a] = kbm_actions[a].key; bindings_version++; }
static void controls_load() {
    controls_default(); std::ifstream f(controls_file()); std::string k, v; while (f >> k >> v) {
        if (k == "sensitivity") slide_set(SLIDE_MOUSE, (float)atof(v.c_str())); else if (k == "aim_sensitivity") slide_set(SLIDE_AIM, (float)atof(v.c_str())); else if (k == "vehicle_sensitivity") slide_set(SLIDE_VEHICLE, (float)atof(v.c_str())); else if (k == "invert") invert_y = v == "1"; else if (k == "aim_assist") aim_assist = v == "1"; else if (k == "aim_toggle") toggle_aim = v == "1"; else if (k == "sprint_toggle") toggle_sprint = v == "1"; else if (k == "crouch_toggle") toggle_crouch = v == "1"; else if (k == "weapon_sway_reduced" || k == "grenadeswitch") {} /* an option of 1.0.4, and the key that SWITCH WEAPON, held, took the place of; both gone since */
        else { int a = 0; while (a < A_COUNT && k != kbm_actions[a].id) a++; int key = key_from(v); if (a < A_COUNT && key >= 0) bound[a] = key; else kz_log("controls: \"%s %s\" is ignored", k.c_str(), v.c_str()); } }
    if (!bound[A_PAUSE]) bound[A_PAUSE] = kbm_actions[A_PAUSE].key;
}
const char* kbm_row_label(int r) { return r == ROW_INVERT ? "INVERT MOUSE" : r == ROW_ASSIST ? "AIM ASSIST" : r == ROW_AIM ? "AIM" : r == ROW_SPRINT ? "SPRINT" : r == ROW_CROUCH ? "CROUCH" : r == ROW_RESET ? "SET TO DEFAULT" : kbm_actions[r - ROW_ACTIONS].label; }
std::string kbm_row_value(int r) { if (r == ROW_INVERT) return tr(invert_y ? "ON" : "OFF"); if (r == ROW_ASSIST) return tr(aim_assist ? "ON" : "OFF"); if (r == ROW_AIM) return tr(toggle_aim ? "TOGGLE" : "HOLD"); if (r == ROW_SPRINT) return tr(toggle_sprint ? "TOGGLE" : "HOLD"); if (r == ROW_CROUCH) return tr(toggle_crouch ? "TOGGLE" : "HOLD"); if (r == ROW_RESET) return " "; return waiting == r ? std::string(tr("PRESS A KEY")) : kbm_key_name(bound[r - ROW_ACTIONS]); }
void kbm_row_press(int r) {
    if (r < 0 || r >= ROW_COUNT) return; if (r == ROW_INVERT) invert_y = !invert_y; else if (r == ROW_ASSIST) aim_assist = !aim_assist; else if (r == ROW_AIM) toggle_aim = !toggle_aim; else if (r == ROW_SPRINT) toggle_sprint = !toggle_sprint; else if (r == ROW_CROUCH) toggle_crouch = !toggle_crouch; else if (r == ROW_RESET) controls_default(); else { waiting = r; rows_changed = true; return; } rows_changed = true; controls_save();
}
static void key_chosen(int k) { // Esc keeps what it was, Delete leaves the action without a key. A key does one thing on foot and one in vehicles, so another action loses it.
    const int a = waiting.exchange(-1) - ROW_ACTIONS; rows_changed = true; if (a < 0 || (k == 0x01 && a != A_PAUSE) || k == 0x43 || k == 0x57 || k == 0x15B || k == 0x15C) return; // F9, F11 and the Windows keys are taken
    if (k == 0x153 && a != A_PAUSE) k = 0;
    if (k) for (int b = 0; b < A_COUNT; b++) if (b != a && bound[b] == k && kbm_actions[b].vehicle == kbm_actions[a].vehicle) bound[b] = b == A_PAUSE ? 0x01 : 0; bound[a] = k; bindings_version++; kz_log("controls: %s is now %s", kbm_actions[a].id, key_id(k).c_str()); controls_save();
}
bool kbm_rows_changed() { return rows_changed.exchange(false); }
const char* kbm_slider_label(int s) { return slides[s].label; } float kbm_slider_step(int s) { auto& d = slides[s]; return d.step / (d.most - d.least); }
float kbm_slider(int s) { auto& d = slides[s]; return (d.value - d.least) / (d.most - d.least); }
void kbm_slider(int s, float v) { auto& d = slides[s]; if (slide_set(s, d.least + std::min(std::max(v, 0.f), 1.f) * (d.most - d.least))) controls_save(); }
std::string kbm_slider_value(int s) { char b[16]; snprintf(b, 16, slides[s].step < 1 ? "%.1f" : "%.0f%%", (float)slides[s].value); return b; }

// ---- prompts. In the game: "Press (icon) for close combat". The engine looks the icon up by action, button or stick on a sheet of HUD pictures; ours come from gpu/icons.h, with a place of their own
// on that sheet. Entry for the engine: four corners {u, v} and {width, height}.
int pad_prompts(); // input.cpp: 2 an Xbox controller was used last, 3 a Steam Deck's own controls
static u32 cap_table; static std::map<int, int> cap_of; // key -> index. -1 the movement keys, -2 moving the mouse
// Which pictures the copy of the sheet carries: 1 key caps (keyboard and mouse in use), 2 Xbox buttons drawn over the game's PlayStation buttons, at their places, so that the game's own lookups find them; 3 the same with a Steam Deck's names;
// 0 none, the game's own sheet (a PS4 controller).
static int prompt_mode() { return kbm_active() ? 1 : pad_prompts(); }
static std::mutex caps_lock; static u32 caps_version, caps_sheet; static int caps_mode = -1, caps_lang = -1; static bool caps_ok;
static void grenade_tab(std::vector<rsx::KeyCap>& caps) { // CUSTOM CONTROLS: the tab on the grenades in the HUD shows one of the four shoulder buttons, in two sizes; all of them get the button that throws now
    const int b = pad_button(8), kind = pad_prompts(); static const struct { int pad; const char* t; u32 color; } xbox[PB_COUNT] = { { 1, "Y", 0xF2C230 }, { 1, "B", 0xE5473A }, { 1, "A", 0x62C23E }, { 1, "X", 0x3A8DE8 }, { 3, "LT", 0xFFFFFF }, { 3, "RT", 0xFFFFFF }, { 2, "LB", 0xFFFFFF }, { 2, "RB", 0xFFFFFF }, { 5, "MENU", 0xFFFFFF }, { 5, "VIEW", 0xFFFFFF }, { 4, "LS", 0xFFFFFF }, { 4, "RS", 0xFFFFFF }, { 14, "", 0xFFFFFF }, { 15, "", 0xFFFFFF }, { 16, "", 0xFFFFFF }, { 17, "", 0xFFFFFF } };
    static const char* const other[12] = { "", "", "", "", "L2", "R2", "L1", "R1", "START", "SELECT", "L3", "R3" };
    for (auto [y, w] : { std::pair{ 259, 53 }, { 286, 53 }, { 313, 63 }, { 340, 63 }, { 367, 53 }, { 394, 53 }, { 421, 63 }, { 448, 63 } }) { rsx::KeyCap c; c.over = true; c.x = 949; c.y = y; c.w = w; c.h = 26; if (b >= 0) { c.pad = xbox[b].pad; c.text = xbox[b].t; c.color = xbox[b].color; if (kind != 2) { if (b >= 4 && b < 12) c.text = other[b]; else if (b < 4 && kind == 3) c.color = 0xDCDCDC; else if (b < 4) { static const u32 colors[4] = { 0x58C9A8, 0xE8626C, 0x86AEEA, 0xDC92C6 }; c.pad = 10 + b; c.text = ""; c.color = colors[b]; } } } else { c.pad = 2; c.text = "-"; } caps.push_back(c); }
}
static void xbox_caps(std::vector<rsx::KeyCap>& caps, bool deck) { // the places are those of the game's pictures on its 1024x512 sheet
    auto add = [&](int x, int y, int w, int h, int pad, const char* text, u32 color = 0xFFFFFF, bool dim = false) { rsx::KeyCap c; c.over = true; c.x = x; c.y = y; c.w = w; c.h = h; c.pad = pad; c.text = text; c.color = color; c.dim = dim; caps.push_back(c); };
    const char* const LB = deck ? "L1" : "LB", * const RB = deck ? "R1" : "RB", * const LT = deck ? "L2" : "LT", * const RT = deck ? "R2" : "RT"; const u32 grey = 0xDCDCDC; // the Deck's letters have no colours
    add(76, 248, 38, 38, 1, "Y", deck ? grey : 0xF2C230); add(114, 248, 38, 38, 1, "B", deck ? grey : 0xE5473A); add(38, 248, 38, 38, 1, "A", deck ? grey : 0x62C23E); add(0, 248, 38, 38, 1, "X", deck ? grey : 0x3A8DE8); // triangle, circle, cross, square
    add(513, 211, 50, 24, 2, LB); add(513, 239, 50, 24, 2, LB, 0xFFFFFF, true); add(513, 269, 50, 24, 2, RB); add(513, 297, 50, 24, 2, RB, 0xFFFFFF, true); add(515, 323, 58, 30, 2, RB); // L1, R1 and greyed, a large R1
    add(513, 353, 51, 28, 3, LT); add(513, 382, 51, 28, 3, RT);                                                      // L2, R2
    if (deck) { add(513, 411, 51, 28, 8, ""); add(513, 440, 51, 29, 9, ""); } else { add(513, 411, 51, 28, 5, "VIEW"); add(513, 440, 51, 29, 5, "MENU"); }                                                  // SELECT, START
    add(646, 243, 41, 27, 4, "L"); add(688, 243, 41, 27, 4, "R"); add(646, 271, 41, 40, 4, deck ? "L3" : "LS"); add(688, 271, 41, 40, 4, deck ? "R3" : "RS"); // the sticks, and pressing them
    const struct { int y, w; const char* t; } tab[] = { { 259, 53, LT }, { 286, 53, RT }, { 313, 63, RT }, { 340, 63, LT }, { 367, 53, LB }, { 394, 53, RB }, { 421, 63, RB }, { 448, 63, LB } };
    if (pad_custom()) grenade_tab(caps); else for (auto& t : tab) add(949, t.y, t.w, 26, t.w > 53 ? 3 : 2, t.t);                                                   // the tab on the grenades in the HUD
    add(731, 168, 78, 54, 7, "L"); add(813, 168, 78, 54, 6, "L");                                                      // "turn the controller": the left stick with both shoulder buttons held (input.cpp)
}
static int sheet_mode() { const int m = prompt_mode(); return m || !pad_custom() ? m : 4; } // 4: the game's own PlayStation pictures, but for the tab on the grenades
static void sheet_caps(u32 ea, int mode) { // caps_lock held
    static u32 pad_version; static bool pad_was; if (pad_version != pad_map_version() || pad_was != pad_custom()) { pad_version = pad_map_version(); pad_was = pad_custom(); caps_version = 0; }
    if (!mode || (caps_version == bindings_version && caps_sheet == ea && caps_mode == mode && caps_lang == text_lang())) return; caps_lang = text_lang(); caps_version = bindings_version; caps_sheet = ea; caps_mode = mode; cap_of.clear();
        std::vector<rsx::KeyCap> caps; cap_of.clear(); auto add = [&](int k) { if (!k || cap_of.count(k)) return; cap_of[k] = (int)caps.size(); rsx::KeyCap c; if (k == -2) c.mouse = 6; else if (k == -3) c.mouse = 9; else if (k == KEY_MOUSE1 || k == KEY_MOUSE2 || k == KEY_MOUSE3) c.mouse = k - KEY_MOUSE1 + 1; else if (k == KEY_WHEEL_UP) c.mouse = 4; else if (k == KEY_WHEEL_DOWN) c.mouse = 5;
            else if (k == -1) { for (int a : { A_FORWARD, A_LEFT, A_BACK, A_RIGHT }) c.text += kbm_key_name(bound[a]) + (a == A_RIGHT ? "" : " "); } else c.text = kbm_key_name(k); caps.push_back(c); };
        auto over = [&](int x, int y, int w, int h, int mouse, int key) { rsx::KeyCap c; c.over = true; c.x = x; c.y = y; c.w = w; c.h = h; c.mouse = mouse; if (key >= KEY_MOUSE1 && key <= KEY_MOUSE3) c.mouse = key - KEY_MOUSE1 + 1; else if (!mouse) c.text = kbm_key_name(key); caps.push_back(c); };
        add(-1); add(-2); add(-3); for (auto& b : bound) add(b); add(KEY_MOUSE1); const size_t own = caps.size();
        // With an Xbox controller the key caps stay on the sheet, at the same places: a hint laid out for the keyboard shows them until it is gone, instead of nothing.
        if (mode >= 2) { if (mode == 4) grenade_tab(caps); else xbox_caps(caps, mode == 3); caps_ok = false; if (!rsx::icon_caps(ea, caps)) { kz_log("prompts: the Xbox buttons do not fit"); } return; }
        static const int labels[][4] = { { 950, 260, 51, 24 }, { 950, 287, 51, 24 }, { 950, 313, 61, 27 }, { 950, 340, 61, 27 }, { 950, 367, 51, 24 }, { 950, 394, 51, 24 }, { 950, 421, 61, 26 }, { 950, 448, 61, 26 } }; for (auto& l : labels) over(l[0], l[1], l[2], l[3], 0, bound[A_GRENADE]); // the tab on the grenades in the HUD
        over(731, 168, 78, 54, 8, 0); over(813, 168, 78, 54, 7, 0); // "turn the controller" clockwise and anticlockwise
        if (!cap_table) cap_table = svc_alloc(48 * 64, 16); caps_ok = own <= 64 && rsx::icon_caps(ea, caps); if (!caps_ok) kz_log("prompts: %zu key caps do not fit", caps.size());
        if (caps_ok) for (size_t i = 0; i < own; i++) { auto& c = caps[i]; u32 at = cap_table + (u32)i * 48; float u0 = c.x / 1024.f, v0 = c.y / 512.f, u1 = (c.x + c.w) / 1024.f, v1 = (c.y + c.h) / 512.f; const float uv[8] = { u0, v0, u1, v0, u1, v1, u0, v1 }; for (int n = 0; n < 8; n++) stf(at + n * 4, uv[n]); st32(P(at + 32), c.w); st32(P(at + 36), c.h); }
}
static u32 sheet_of(u32 group) { const u32 tex = mem_ok(group) ? ld32(P(group + 0x28)) : 0; if (!mem_ok(tex) || ld32(P(tex + 0x10)) != 1024 || ld32(P(tex + 0x14)) != 512 || (ld32(P(tex + 0x48)) & 3) != 1) return 0; return 0xC0000000 + ld32(P(tex + 0x44)); }
static void prompt_sheet(u32 group) { if (const u32 ea = sheet_of(group)) { std::lock_guard g(caps_lock); sheet_caps(ea, sheet_mode()); } }
static void prompts_poll() { static u32 pad_version; const u32 v = pad_map_version(); const int m = sheet_mode(); static u32 met; const u32 now = rsx::icon_sheet_seen(); const bool other = now != met; met = now; std::lock_guard g(caps_lock); const u32 ea = other ? now : caps_sheet; if (m && ea && (other || m != caps_mode || caps_lang != text_lang() || v != pad_version)) sheet_caps(ea, m); pad_version = v; rsx::icon_caps_show(m != 0); }
static int cap_index(u32 group, int key) { // 48 bytes per cap in guest memory; -1 when the sheet is not the known one
    const u32 ea = sheet_of(group); if (!ea) return -1; std::lock_guard g(caps_lock); sheet_caps(ea, 1); auto it = cap_of.find(key); return caps_ok && caps_mode == 1 && it != cap_of.end() ? it->second : -1;
}
static bool cap_answer(PPUContext& ctx, u32 group, int key, u32 pu, u32 ps) { // true: answered
    if (!kbm_active() || !key) return false; int i = cap_index(group, key); if (i < 0) return false; u32 at = cap_table + i * 48; st32(P(pu), at); st32(P(ps), ld32(P(at + 32))); st32(P(ps + 4), ld32(P(at + 36))); ctx.r[3] = 0; return true;
}
static bool zoom_wheel() { return bound[A_ZOOMIN] == KEY_WHEEL_UP && bound[A_ZOOMOUT] == KEY_WHEEL_DOWN; } // the sniper's zoom is on the wheel, as it is at first
static const s8 button_act[16] = { A_SWITCH, A_USE, A_JUMP, A_RELOAD, A_CROUCH, A_GRENADE, A_MELEE, A_FIRE, A_PAUSE, A_OBJECTIVES, A_SPRINT, A_AIM, A_DIRECTION, A_KNIFE, A_LIGHT, A_C4 }; // texts that name a button itself: what it does on foot
HOOK(00293950) { if (ctx.r[4] == 2) x_prompt_ms = GetTickCount64(); u32 g = (u32)ctx.r[3], b = (u32)ctx.r[4], pu = (u32)ctx.r[5], ps = (u32)ctx.r[6]; prompt_sheet(g); if (b < 16 && cap_answer(ctx, g, bound[button_act[b]], pu, ps)) return; orig_00293950(ctx, base); }                 // (sheet, button, corners**, size*)
HOOK(002939D0) { u32 g = (u32)ctx.r[3], f = (u32)ctx.r[4], pu = (u32)ctx.r[5], ps = (u32)ctx.r[6]; prompt_sheet(g); if (f == 3 && cap_answer(ctx, g, zoom_wheel() ? -3 : bound[A_ZOOMIN].load(), pu, ps)) return; if (const int a = f < FN ? fn_act[f] == A_WHEEL ? A_SWITCH : fn_act[f] : -1; a >= 0 && cap_answer(ctx, g, bound[a], pu, ps)) return; if (pad_custom() && f < FN) if (const int b = pad_button((int)f); b >= 0) { ctx.r[4] = b; orig_00293950(ctx, base); return; } /* CUSTOM CONTROLS: the picture of the button it is on now */ orig_002939D0(ctx, base); } // the same by action; 3 ZoomModeSwitch: the sniper's zoom, on the wheel (wheel_zoom)
HOOK(00293A48) { u32 g = (u32)ctx.r[3], a = (u32)ctx.r[4], pu = (u32)ctx.r[5], ps = (u32)ctx.r[6]; prompt_sheet(g); if (a < 4 && cap_answer(ctx, g, a < 2 ? -1 : -2, pu, ps)) return; orig_00293A48(ctx, base); }                          // and by stick axis

// In menus a button picture is a character of a symbol font inside the text, written <buttonimage name=ok>. With the keyboard in use the name of the key stands there instead.
PPU_FUNC(sub_00517D18); PPU_FUNC(sub_00517398); PPU_FUNC(sub_00064768);
// The words of a hint with pictures in it, before they are laid out: (.., {+10 text}). Text: {-, references, -1, length, room, 16-bit characters}, kept by the game; ours is only looked at during the call
HOOK(000C49B0) {
    const u32 at = (u32)ctx.r[4] + 0x10, old = mem_ok(at) ? ld32(P(at)) : 0; const int mode = prompt_mode();
    const bool duck = pad_custom() && !kbm_active() && pad_button(10) >= 0 && pad_button(10) == pad_button(6) && now_ms() - foot_ms > 100; // at a mounted gun "Hold (button) to take cover" would get the player off it (pad_share.h)
    if ((mode || duck) && mem_ok(old)) if (const u32 n = ld32(P(old + 8)); n > 7 && n < 1000) {
        std::wstring t; for (u32 i = 0; i < n; i++) { const u8* c = P(old + 0x10 + i * 2); t += (wchar_t)(c[0] << 8 | c[1]); }
        const char* now = mode ? hint_for(t, mode == 1, zoom_wheel()) : nullptr; if (duck && t.find(L"id=Cover]") != t.npos) now = "Press {C} to take cover, hold it to leave the gun";
        if (static const char* const test = getenv("KZ_HINT_TEST"); test && t.find(L"[ICON ") != t.npos) now = test;      // tests: every hint with a picture says this text of port_text.cpp
        if (static const bool log = getenv("KZ_HINT_LOG") != nullptr; log && (now || t.find(L"[ICON ") != t.npos)) if (static std::set<std::wstring> said; said.insert(t).second) kz_log("hint: %s%s%s", text_utf8(t).c_str(), now ? " -> " : "", now ? tr(now) : "");
        if (now) {
            static std::map<std::wstring, u32> made; const std::wstring w = hint_text(now); u32& ours = made[w];
            if (!ours) { const u32 len = (u32)w.size(), a = svc_alloc(0x12 + len * 2, 16); st32(P(a), 0x10000000); st32(P(a + 4), ~0u); st32(P(a + 8), len); st32(P(a + 12), len); for (u32 i = 0; i < len; i++) { P(a + 0x10 + i * 2)[0] = (u8)(w[i] >> 8); P(a + 0x10 + i * 2)[1] = (u8)w[i]; } ours = a; }
            st32(P(at), ours); orig_000C49B0(ctx, base); if (ld32(P(at)) == ours) st32(P(at), old); return;
        }
    }
    orig_000C49B0(ctx, base);
}
HOOK(002DC278) { // (text being laid out, attributes). With an Xbox controller or on a Steam Deck the button's letters stand there instead, [A]; the d-pad keeps the game's pictures
    const int mode = prompt_mode(); if (!mode) { orig_002DC278(ctx, base); return; }
    const u32 text = (u32)ctx.r[3], attr = (u32)ctx.r[4], at = (u32)ctx.r[1] - 0x40; st32(P(at), ~0u); const bool cross = guest(ctx, base, sub_00064768) & 0xFF; guest(ctx, base, sub_00517D18, text, attr, cross ? 0xBFDD58u : 0xBFDE30u, at, 0u); const u32 n = ld32(P(at)); // its place in the list of names
    static const std::vector<std::string> names = [] { std::vector<std::string> v; for (u32 l : { 0xBFDD58u, 0xBFDE30u }) { std::string s = (const char*)P(l) + 5; for (size_t p = 0;;) { size_t q = s.find('|', p); v.push_back(s.substr(p, q - p)); if (q == s.npos) break; p = q + 1; } if (l == 0xBFDD58) while (v.size() < 64) v.push_back(""); } return v; }();
    static const std::map<std::string, const char*> keys = { { "ok", "ENTER" }, { "cancel", "ESC" }, { "triangle", "Z" }, { "square", "X" }, { "left", "LEFT" }, { "right", "RIGHT" }, { "up", "UP" }, { "down", "DOWN" }, { "L1", "Q" }, { "R1", "E" }, { "updown", "UP/DOWN" }, { "leftright", "LEFT/RIGHT" }, { "leftrightupdown", "ARROWS" }, { "start", "ENTER" }, { "select", "TAB" } };
    static const std::map<std::string, const char*> xbox = { { "triangle", "Y" }, { "circle", "B" }, { "cross", "A" }, { "square", "X" }, { "L1", "LB" }, { "R1", "RB" }, { "L2", "LT" }, { "R2", "RT" }, { "L3", "LS" }, { "R3", "RS" }, { "start", "MENU" }, { "select", "VIEW" } };
    static const std::map<std::string, const char*> deck = [] { auto m = xbox; m["L1"] = "L1"; m["R1"] = "R1"; m["L2"] = "L2"; m["R2"] = "R2"; m["L3"] = "L3"; m["R3"] = "R3"; return m; }();
    const u32 slot = n + (cross ? 0 : 64); std::string name = slot < names.size() ? names[slot] : ""; if (mode >= 2 && name == "ok") name = cross ? "circle" : "cross"; if (mode >= 2 && name == "cancel") name = cross ? "cross" : "circle"; // `cross` is set where circle confirms (seen: false in the European game, whose menus confirm with cross) // the same places: the XInput pad is read by position (input.cpp)
    const auto& table = mode == 3 ? deck : mode == 2 ? xbox : keys; auto k = table.find(name); if (k == table.end()) { if (mode >= 2 && !name.empty()) if (static std::set<std::string> said; said.insert(name).second) kz_log("prompts: menu button \"%s\" keeps the game's picture", name.c_str()); orig_002DC278(ctx, base); return; }
    std::string t = k->second; if (mode == 1) { if (t == "UP/DOWN") t = std::string(tr("UP")) + "/" + tr("DOWN"); else if (t == "LEFT/RIGHT") t = std::string(tr("LEFT")) + "/" + tr("RIGHT"); else if (t == "UP" || t == "DOWN" || t == "LEFT" || t == "RIGHT" || t == "ARROWS") t = tr(t.c_str()); }
    for (wchar_t c : L"[" + text_wide(t.c_str()) + L"]") guest(ctx, base, sub_00517398, text, (u32)c); ctx.r[3] = 1;
}

// ---- window
static void cursor_pixels(int size, u32* bits) { // a blade in the light grey of the menus, with the red mark that stands at the selected entry; premultiplied BGRA
    static const float blade[][2] = { { 2, 2 }, { 2, 23.5f }, { 8.2f, 17.6f }, { 18.5f, 17.6f } }, mark[][2] = { { 9.5f, 20.2f }, { 20.5f, 20.2f }, { 19.2f, 23.4f }, { 8.2f, 23.4f } };
    auto dist = [](const float (*q)[2], float x, float y) { float d = 1e9f; bool in = false; for (int i = 0, j = 3; i < 4; j = i++) { float ex = q[j][0] - q[i][0], ey = q[j][1] - q[i][1], wx = x - q[i][0], wy = y - q[i][1], t = std::min(std::max((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.f), 1.f); d = std::min(d, std::hypot(wx - ex * t, wy - ey * t)); if ((q[i][1] > y) != (q[j][1] > y) && x < ex * (y - q[i][1]) / ey + q[i][0]) in = !in; } return in ? -d : d; };
    const float k = 28.f / size; auto cover = [&](float d) { return std::min(std::max(.5f - d / k, 0.f), 1.f); };
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        float u = (x + .5f) * k, v = (y + .5f) * k, a = dist(blade, u, v), m = dist(mark, u, v), solid = std::max(cover(a - 1.2f), cover(m - 1.f)), light = cover(a), red = cover(m); float g = 236 - 3.2f * v; float r = (g * light + 178 * red), gr = (g * light + 8 * red), bl = ((g - 8) * light + 8 * red);
        auto c = [](float f) { return (u32)std::min(std::max(f, 0.f), 255.f); }; bits[y * size + x] = (u32)(solid * 255 + .5f) << 24 | c(r * solid) << 16 | c(gr * solid) << 8 | c(bl * solid); }
}
#ifdef _WIN32
namespace rsx { extern bool (*kz_window_message)(void* window, unsigned message, u64 w, s64 l, s64* result); } // gpu/vk.cpp
static bool captured; static HCURSOR own_cursor;
static HCURSOR make_cursor(int size) {
    BITMAPV5HEADER h{}; h.bV5Size = sizeof h; h.bV5Width = size; h.bV5Height = -size; h.bV5Planes = 1; h.bV5BitCount = 32; h.bV5Compression = BI_BITFIELDS; h.bV5RedMask = 0xFF0000; h.bV5GreenMask = 0xFF00; h.bV5BlueMask = 0xFF; h.bV5AlphaMask = 0xFF000000; void* bits = nullptr; HDC dc = GetDC(nullptr); HBITMAP b = CreateDIBSection(dc, (BITMAPINFO*)&h, DIB_RGB_COLORS, &bits, nullptr, 0); ReleaseDC(nullptr, dc); if (!b) return nullptr;
    cursor_pixels(size, (u32*)bits); const float k = 28.f / size;
    HBITMAP none = CreateBitmap(size, size, 1, 1, nullptr); ICONINFO ii{ FALSE, (DWORD)(2 / k), (DWORD)(2 / k), none, b }; HCURSOR r = (HCURSOR)CreateIconIndirect(&ii); if (const char* e = getenv("KZ_CURSOR_OUT")) if (FILE* f = fopen(e, "wb")) { fwrite(bits, 4, (size_t)size * size, f); fclose(f); } DeleteObject(none); DeleteObject(b); return r;
}
static void capture(HWND h, bool on) { if (on) { RECT r; GetClientRect(h, &r); MapWindowPoints(h, nullptr, (POINT*)&r, 2); ClipCursor(&r); } else if (captured) ClipCursor(nullptr); captured = on; }
// Raw input. Each report is a WM_INPUT message; a fast mouse sends 1000 to 8000 a second, and handled one message at a time they can fall
// behind the hand: the view lags and then goes on turning after the mouse has stopped. So every WM_INPUT also takes all that waits
// (GetRawInputBuffer), and how long reports waited is noted: over 30 ms, the log says so every 10 seconds.
static void raw_event(const RAWINPUT& r) {
    if (r.header.dwType == RIM_TYPEMOUSE) {
        auto& q = r.data.mouse; if (!(q.usFlags & MOUSE_MOVE_ABSOLUTE)) mouse_event(q.lLastX, q.lLastY); else { static LONG x, y; static bool known; if (known) mouse_event((q.lLastX - x) / 16, (q.lLastY - y) / 16); x = q.lLastX; y = q.lLastY; known = true; } // absolute: remote desktops and tablets
        for (int i = 0; i < 5; i++) { if (q.usButtonFlags & (1 << i * 2)) key_event(KEY_MOUSE1 + i, true); if (q.usButtonFlags & (2 << i * 2)) key_event(KEY_MOUSE1 + i, false); }
        if (q.usButtonFlags & RI_MOUSE_WHEEL) { static int rest; rest += (SHORT)q.usButtonData; for (; rest >= WHEEL_DELTA; rest -= WHEEL_DELTA) key_event(KEY_WHEEL_UP, true); for (; rest <= -WHEEL_DELTA; rest += WHEEL_DELTA) key_event(KEY_WHEEL_DOWN, true); }
    } else if (r.header.dwType == RIM_TYPEKEYBOARD) {
        auto& q = r.data.keyboard; if (q.MakeCode == KEYBOARD_OVERRUN_MAKE_CODE || q.MakeCode > 0xFF || q.VKey == 0xFF || q.Flags & RI_KEY_E1) return; key_event(q.MakeCode | (q.Flags & RI_KEY_E0 ? 0x100 : 0), !(q.Flags & RI_KEY_BREAK)); // VKey FF: half of a longer sequence
    }
}
static void raw_waited(LONG posted) { // the message's time against now, both GetTickCount's
    static u64 since; static u32 reports, late; static LONG worst; const LONG wait = (LONG)GetTickCount() - posted; reports++; if (wait > 30) { late++; worst = std::max(worst, wait); }
    if (const u64 t = now_ms(); t - since >= 10000) { if (late) kz_log("input: %u of %u reports waited over 30 ms, up to %ld ms", late, reports, worst); since = t; reports = late = 0; worst = 0; }
}
static bool on_message(void* window, unsigned m, u64 w, s64 l, s64* result) {
    HWND h = (HWND)window;
    switch (m) {
    case WM_CREATE: {
        const DWORD sink = getenv("KZ_RAW_TEST") ? RIDEV_INPUTSINK : 0; RAWINPUTDEVICE d[2] = { { 1, 2, sink, h }, { 1, 6, sink, h } }; if (!RegisterRawInputDevices(d, 2, sizeof d[0])) kz_log("mouse and keyboard: cannot register (%lu)", GetLastError()); SetTimer(h, 1, 15, nullptr); return false; }
    case WM_INPUT: {
        raw_waited(GetMessageTime());
        RAWINPUT r; UINT n = sizeof r; if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &r, &n, sizeof r.header) != (UINT)-1) raw_event(r); // a handle already read by GetRawInputBuffer gives -1
        alignas(8) static BYTE buf[32768]; // all the reports still waiting, oldest first
        for (int rounds = 0; rounds < 64; rounds++) { UINT size = sizeof buf; const UINT k = GetRawInputBuffer((PRAWINPUT)buf, &size, sizeof(RAWINPUTHEADER)); if (!k || k == (UINT)-1) break; PRAWINPUT q = (PRAWINPUT)buf; for (UINT i = 0; i < k; i++, q = (PRAWINPUT)(((ULONG_PTR)q + q->header.dwSize + 7) & ~(ULONG_PTR)7) /* NEXTRAWINPUTBLOCK */) raw_event(*q); }
        return false; }
    case WM_SIZE: { int size = std::min(std::max((int)HIWORD(l) * 34 / 1080, 28), 96); if (static int was; size != was && HIWORD(l)) { was = size; HCURSOR old = own_cursor; own_cursor = make_cursor(size); if (old) DestroyCursor(old); } return false; }
    case WM_KILLFOCUS: release_all(); capture(h, false); return false;
    case WM_TIMER: if (w == 1) { prompts_poll(); capture(h, GetForegroundWindow() == h && in_game()); *result = 0; return true; } return false;
    case WM_MOUSEMOVE: { // where in the picture, which keeps its shape inside the window
        RECT r; GetClientRect(h, &r); const float ww = (float)r.right, wh = (float)r.bottom, shape = picture_shape(), pw = std::min(ww, wh * shape), k = std::min(pw / 1280, pw / shape / 720); /* the menus stand on a 16:9 page in the middle of the picture (ASPECT RATIO) */ if (k <= 0) return false; float x = ((short)LOWORD(l) - (ww - 1280 * k) / 2) / k, y = ((short)HIWORD(l) - (wh - 720 * k) / 2) / k; if (x != cursor_x || y != cursor_y) { cursor_x = x; cursor_y = y; cursor_moves++; } return false; }
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { const bool show = menu_visible() && !in_game(); SetCursor(show ? own_cursor : nullptr); if (static const bool log = getenv("KZ_RAW_TEST") != nullptr; log) kz_log("cursor: %s", show ? own_cursor ? "own" : "missing" : "hidden"); *result = TRUE; return true; } return false;
    }
    return false;
}

#else
#include "kbm_window.inc"
#endif

// ---- scripts for tests without a window. KZ_KBM="12:w~2,14:mouse1,15:look/400/0~1": keys held from a time on, the mouse moving by so many counts per second.
// KZ_KBM_LIVE=file: the words in the file hold as long as they stand there ("w lshift look/100/0").
#ifdef _WIN32
static void cover_spots() { // tests: where the level lets the player lean on something (LeanAndPeekArea objects), into the log
    static bool done; if (done) return; done = true; int n = 0;
    for (u32 page = 0x10000; page < 0xE0000000; page += 0x1000) { MEMORY_BASIC_INFORMATION mi; if (!VirtualQuery(P(page), &mi, sizeof mi)) break; if (mi.State != MEM_COMMIT || mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) { page += (u32)((((u8*)mi.BaseAddress + mi.RegionSize - (u8*)P(page)) & ~0xFFFull) - 0x1000); continue; }
        for (u32 a = page; a < page + 0x1000; a += 4) { const u32 v = ld32(P(a)), k = v - 0xF773BC < 12 ? 1 : v - 0xF7648C < 12 ? 2 : v - 0xF7784C < 12 ? 3 : 0; if (k && mem_ok(a + 0x100) && n++ < 400) kz_log("spot %08X class %d.%X at %.2f %.2f %.2f facing %.0f", a, k, v & 15, ldf(a + 0xB0), ldf(a + 0xB4), ldf(a + 0xB8), atan2f(ldf(a + 0x90), ldf(a + 0x94)) * 57.29578f); } }
    kz_log("spots: %d", n);
}
#else
static void cover_spots() {}
#endif
static void script_main() {
    struct Ev { double at, hold; int key; double dx, dy, round = 0, hz = 0; }; std::vector<Ev> ev; const char* s = getenv("KZ_KBM"), * live = getenv("KZ_KBM_LIVE"); if (s) kz_log("keyboard and mouse: script %s", s);
    static double to_x, to_y; static bool go, face; static std::string way; static size_t way_at; // "path/x/y/x/y..": one point after the other
    // "goto/x/y" walks there in a straight line, "face/x/y" only looks
    auto word = [](const std::string& w, Ev& e) { e.key = 0; e.dx = e.dy = 0; if (!w.compare(0, 7, "cursor/")) { char* p; float x = (float)strtod(w.c_str() + 7, &p), y = *p ? (float)strtod(p + 1, nullptr) : 0; if (x != cursor_x || y != cursor_y) { cursor_x = x; cursor_y = y; cursor_moves++; kbm_time = now_ms(); } return true; } if (!w.compare(0, 4, "gfx/")) { static std::string was; if (was != w) { was = w; char* p; int row = (int)strtol(w.c_str() + 4, &p, 10), n = *p ? atoi(p + 1) : 0; for (; n; n -= n > 0 ? 1 : -1) gfx_step(row, n); } return true; } if (!w.compare(0, 7, "trophy/")) { static std::string was; if (was != w) { was = w; trophy_test_unlock(atoi(w.c_str() + 7)); } return true; } if (!w.compare(0, 5, "give/")) { static std::string was; if (was != w) { was = w; give_name = w.substr(5); give_item = 1; } return true; } if (!w.compare(0, 5, "path/")) { if (way != w) { way = w; way_at = 5; } for (;;) { char* p; const char* q = way.c_str() + way_at; to_x = strtod(q, &p); if (*p != '/') break; to_y = strtod(p + 1, &p); go = face = true; if (std::hypot(to_x - me_x, to_y - me_y) > .6 || *p != '/') break; way_at = p + 1 - way.c_str(); } return true; } if (!w.compare(0, 5, "goto/") || !w.compare(0, 5, "face/")) { char* p; to_x = strtod(w.c_str() + 5, &p); to_y = *p ? strtod(p + 1, nullptr) : 0; go = w[0] == 'g'; face = true; return true; } if (!w.compare(0, 7, "circle/")) { char* p; const double r = strtod(w.c_str() + 7, &p), hz = *p ? strtod(p + 1, nullptr) : 1; e.round = r; e.hz = hz; return true; } if (!w.compare(0, 5, "look/")) { char* p; e.dx = strtod(w.c_str() + 5, &p); e.dy = *p ? strtod(p + 1, nullptr) : 0; return true; } e.key = key_from(w); return e.key > 0; };
    for (std::string t = s ? s : ""; !t.empty();) { size_t c = t.find(','); std::string e = t.substr(0, c); t = c == t.npos ? "" : t.substr(c + 1); size_t q = e.find(':'), h = e.find('~'); Ev v{ atof(e.c_str()), h == e.npos ? .1 : atof(e.c_str() + h + 1) }; if (q == e.npos || !word(e.substr(q + 1, h == e.npos ? h : h - q - 1), v)) kz_fatal(nullptr, "KZ_KBM: cannot read \"%s\"", e.c_str()); ev.push_back(v); }
    const u64 t0 = GetTickCount64(); bool was[KEY_COUNT]{}; double rx = 0, ry = 0, last = 0; std::vector<Ev> file;
    for (u64 n = 0;; n++) {
        Sleep(2); prompts_poll(); double t = (GetTickCount64() - t0) / 1000.0; bool now[KEY_COUNT]{}; double dt = t - last; last = t; auto use = [&](const Ev& e) { if (e.key) now[e.key] = true; rx += e.dx * dt; ry += e.dy * dt; if (e.hz) { static double a; a += dt * e.hz * 6.2831853; const double v = e.round * e.hz * 6.2831853 * dt; rx -= sin(a) * v; ry += cos(a) * v; } }; // "circle/RADIUS/HZ": clockwise, so many times per second
        if (live && n % 5 == 0) { file.clear(); go = face = false; std::ifstream f(live); std::string w; while (f >> w) { Ev e{}; if (w == "quit") sysutil_request_exit(); else if (w == "spots") cover_spots(); else if (word(w, e)) file.push_back(e); } }
        if (live && n % 500 == 0) kz_log("me %.2f %.2f %.2f looking %.0f", me_x.load(), me_y.load(), me_z.load(), me_dir.load());
        for (auto& e : ev) if (t >= e.at && t < e.at + e.hold) use(e); for (auto& e : file) use(e);
        if (face) { double x = to_x - me_x, y = to_y - me_y, d = atan2(x, y) * 57.29578 - me_dir; while (d > 180) d -= 360; while (d < -180) d += 360; rx += std::min(std::max(d * 4, -300.), 300.) * 10 / mouse_speed * dt * 20 / 2; if (go && fabs(d) < 20 && x * x + y * y > .3) now[bound[A_FORWARD]] = true; }
        for (int k = 1; k < KEY_COUNT; k++) if (now[k] != was[k]) key_event(k, was[k] = now[k]);
        int x = (int)rx, y = (int)ry; rx -= x; ry -= y; mouse_event(x, y);
    }
}

bool pad_host_state(PadState& p); // input.cpp
static void stick_main() {
    SetThreadDescription(GetCurrentThread(), L"controller turning");
    auto wants = [](Way want, Way full) { LARGE_INTEGER t; std::lock_guard g(stick.lock); QueryPerformanceCounter(&t); stick_until(t.QuadPart); stick.want = want; stick.full = full; stick.seen = t.QuadPart; }; auto still = [] { std::lock_guard g(stick.lock); stick.want = stick.speed = {}; };
    for (;;) {
        Sleep(2);
        if (!port_settings().direct_input || now_ms() - soldier_tick > 250 || movie_paused()) { still(); continue; }
        PadState p; pad_host_state(p); if (stick_left) { p.rx = p.lx; p.ry = p.ly; } const float sx = (p.rx - 128) / 127.f, up = (128 - p.ry) / 127.f; const float deg = .005f * mouse_speed * aim_now; const Way want = response_to(sx, up);
        // While the mouse and the keyboard were used last, a controller lying by does not steer: a stick resting off its middle by more than
        // the dead zone but less than what counts as using the controller (37 %, input.cpp) turned the view by itself and pulled against
        // the mouse. A button, or a stick pushed further, makes the controller the one in use again (kbm_pad_used).
        if (kbm_active()) {
            if (want.x || want.y) if (static u64 said; now_ms() - said > 60000) { said = now_ms(); kz_log("controller: the right stick rests at %.0f %% %.0f %%; left out while the mouse is in use", sx * 100, up * 100); }
            still(); continue;
        }
        // The game lets the stick's speed rise at a limited rate, aimed and from the hip alike (aimed it also turns slower by the sights' factor): at full deflection about 0.4 s to the top speed,
        // a small push gets there at once; letting go stops at once (measured with INPUT DELAY ORIGINAL in Corinth Sands, tools/bench/adsrate.py, AIM=0 from the hip). The same here, without the delay.
        const float zoom = stick_zoom; wants(want, { stick_sign_x * zoom * stick_vx / deg, (invert_y ? 1 : -1) * stick_sign_y * zoom * stick_vy / deg }); // the inverse of what HOOK(00081F10) does with counts
    }
}
// ---- aim assist: none with the mouse, unless AIM ASSIST is on (then as below for a controller, except +30C and +104: those would smooth the mouse as well). Besides the pull and the slowing of the view near a target (+30C of the soldier, +104 of a mounted gun, above) the engine bends the shots: where the player's controls work out the point
// that is aimed at, 2F8360 looks for a target in a shape around the crosshair, the larger the weapon's (resource +E0), takes that one's middle and adds how far it will have moved when the shot arrives. The weapon has a part that
// answers for it, a table of its own: +C the shape, +1C the time of flight. For the length of the player's aiming that part gets a copy of its table in which both are nothing, and the engine takes the way it has for "no shape":
// straight ahead, and only what is really under the crosshair counts (it still turns red). Soldiers of the game aim elsewhere: all five places belong to the player's own controls. A controller keeps all of it.
static u32 aim_none; // two descriptors {code, toc}: "no shape", "no time"
static bool aim_free() { static const bool keep = getenv("KZ_AIM_ASSIST") != nullptr; /* tests: as on the console */ return kbm_active() && !aim_assist && !keep; }
static void no_shape(PPUContext& ctx, u8*) { ctx.r[3] = 0; }
static void no_time(PPUContext& ctx, u8*) { ctx.f[1].d = 0; }
struct AimFree { // parts of up to two weapons
    struct One { u32 at = 0, table = 0; } one[2]; int n = 0; static constexpr u32 WORDS = 24;
    void add(u32 weapon, u32 offset) {
        if (!aim_none || !mapped(weapon) || (weapon & 3)) return; const u32 at = weapon + offset; if (!mapped(at)) return; const u32 t = ld32(P(at)); if (!mapped(t) || (t & 3) || !mapped(t + WORDS * 4)) return;
        for (u32 k : { 3u, 7u }) { const u32 d = ld32(P(t + k * 4)); if (!mapped(d) || (d & 3) || ld32(P(d)) - kz_text_begin >= kz_text_end - kz_text_begin) return; } // not such a part
        static std::map<u32, u32> copies; u32& c = copies[t]; if (!c) { c = svc_alloc((WORDS + 4) * 4, 16) + 16; for (u32 i = 0; i < WORDS + 4; i++) st32(P(c - 16 + i * 4), ld32(P(t - 16 + i * 4))); st32(P(c + 0xC), aim_none); st32(P(c + 0x1C), aim_none + 8); kz_log("aim: no assist with the mouse, weapon part %08X", t); }
        one[n++] = { at, t }; st32(P(at), c);
    }
    ~AimFree() { while (n--) st32(P(one[n].at), one[n].table); }
};
static PPUFunc* aim_orig[6]; // soldier, mounted gun, tank, tank gun, exoskeleton; the tank's camera
static void aim_with(PPUContext& ctx, u8* base, int n, std::initializer_list<u32> guns, u32 offset) { AimFree f; if (aim_free()) for (u32 g : guns) f.add(g, offset); aim_orig[n](ctx, base); }
static void aim_soldier(PPUContext& ctx, u8* base) { const u32 who = ld32(P((u32)ctx.r[3] + 0x10)); aim_with(ctx, base, 0, { mem_ok(who) ? guest(ctx, base, sub_00135448, who) : 0 }, 312); }
static void aim_mounted(PPUContext& ctx, u8* base) { // The anti-air gun of The Cruiser keeps all of it (issue 82): its homing missiles lock on to what the shape finds, and against the fighters its cannon needs the lead. Its resource has a shape for the
    // second weapon as well (+1A4, the first one's is +1A0: FFD20); the machine guns have none there.
    const u32 gun = ld32(P((u32)ctx.r[3] + 0x10)), res = mapped(gun) ? ld32(P(gun + 0xC4)) : 0; if (mapped(res) && ld32(P(res + 0x1A4))) { aim_orig[1](ctx, base); return; } aim_with(ctx, base, 1, { gun }, 580);
}
template <int N> static void aim_vehicle(PPUContext& ctx, u8* base) { // its guns: +254, +258
    const u32 who = ld32(P((u32)ctx.r[3] + 0x10)); const bool ok = mapped(who); aim_with(ctx, base, N, { ok ? ld32(P(who + 0x254)) : 0, ok ? ld32(P(who + 0x258)) : 0 }, 280);
}
static void tank_camera(PPUContext& ctx, u8* base) { // its help (+1A0) also smooths the turning, which stays. In its settings (+8) +14 leads to the slowing near targets, +1C to the pull: without them the engine looks for none
    const u32 self = (u32)ctx.r[3], help = ld32(P(self + 0x1A0)), set = mapped(help) ? ld32(P(help + 8)) : 0; const NoRise rise(help); if (!aim_free() || !mapped(set)) { aim_orig[5](ctx, base); return; }
    const u32 slow = ld32(P(set + 0x14)), pull = ld32(P(set + 0x1C)); st32(P(set + 0x14), 0); st32(P(set + 0x1C), 0); aim_orig[5](ctx, base); st32(P(set + 0x14), slow); st32(P(set + 0x1C), pull);
}
void kbm_init() {
    std::thread(stick_main).detach();
    steam_hid_start();
    auto hook = [](u32 a, PPUFunc* f) { kz_func_table[(a - kz_text_begin) / 4] = f; }; // functions the engine only calls through pointers
    hook(0x4776E8, entry_drawn); hook(0x49FD48, legend_drawn); hook(0x47E358, slider_drawn); widget_picture_orig = kz_func_table[(0x474578 - kz_text_begin) / 4]; hook(0x474578, widget_picture); hook(0x478BD8, label_drawn); hook(0x47BA48, image_drawn); hook(0x127368, valve_controller); hook(0xB12268, menu_buttons); spawn_map_orig = kz_func_table[(0x2DFAF8 - kz_text_begin) / 4]; hook(0x2DFAF8, spawn_map_drawn);
    { int n = 0; for (auto [a, f] : { std::pair<u32, PPUFunc*>{ 0x1774E0, aim_soldier }, { 0x1017E0, aim_mounted }, { 0x14DC88, aim_vehicle<2> }, { 0x1502C8, aim_vehicle<3> }, { 0x22C7E8, aim_vehicle<4> }, { 0xBF250, tank_camera } }) { aim_orig[n++] = kz_func_table[(a - kz_text_begin) / 4]; hook(a, f); }
      const u32 a = 0x19AB7C; if (!kz_func_table[(a - kz_text_begin) / 4] && !kz_func_table[(a + 4 - kz_text_begin) / 4]) { hook(a, no_shape); hook(a + 4, no_time); aim_none = svc_alloc(16, 16); st32(P(aim_none), a); st32(P(aim_none + 8), a + 4); } } // inside a function, where none begins
    controls_load(); pad_map_load();
#ifdef _WIN32
    rsx::kz_window_message = on_message;
#else
    rsx::kz_window_event = on_window_event; rsx::kz_window_tick = on_window_tick;
#endif
    if (getenv("KZ_CURSOR_OUT")) make_cursor(128);
    if (getenv("KZ_KBM") || getenv("KZ_KBM_LIVE")) std::thread(script_main).detach();
}
