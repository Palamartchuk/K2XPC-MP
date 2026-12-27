#include "pad_map.h"
#include "pad.h"
#include "port_text.h"
#include "runtime.h"
#include "stick_curve.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>
std::filesystem::path fs_user_root(); int pad_prompts(); // input.cpp: 0 PlayStation, 2 Xbox, 3 a Steam Deck

// ---- the engine's functions by the names it has for them itself; the file uses them
static const char* const fn_id[PAD_FN] = { "PrimaryFire", "SecondaryFire", "ZoomSwitch", "ZoomModeSwitch", "SprintToggle", "Jump", "Use", "PickupWeapon", "QuickThrow", "Reload", "Crouch", "Cover", "DropWeapon", "NextWeapon", "DoItNow", "ToggleFlashlight", "CloseCombat", "TriggerC4", "Suicide", "PlanPath", "GrabLeftHand", "GrabRightHand", "RequestVoiceComm",
    "LandVehicleFirePrimary", "LandVehicleFireSecondary", "LandVehicleAccelerate", "LandVehicleReverse", "LandVehicleHandbreak", "LandVehicleTurretLeft", "LandVehicleTurretRight", "LandVehicleExit", "LandVehicleZoomSwitch", "LandVehicleReverseCamera", "LandVehicleAccelerateAnalog", "LandVehicleReverseAnalog", "BuggyHandbrake",
    "ExoSkeletonFirePrimary", "ExoSkeletonFireSecondary", "ExoSkeletonZoomSwitch", "ExoSkeletonCameraSwitch", "ExoSkeletonJump", "ExoSkeletonSprintToggle", "MountedGunFireSecondary", "AAGunFirePrimary", "AAGunFireSecondary", "AAGunZoomSwitch", "SelectUp", "SelectDown", "SelectLeft", "SelectRight", "IntelScreen", "OptionScreen", "InventoryQuickSelect1", "InventoryQuickSelect2", "InventoryQuickSelect3" };
static const char* const button_id[PB_COUNT] = { "triangle", "circle", "cross", "square", "L2", "R2", "L1", "R1", "start", "select", "L3", "R3", "up", "right", "down", "left" };
static const signed char first[PAD_FN] = { PB_R1, PB_R1, PB_R3, PB_UP, PB_L3, PB_CROSS, PB_CIRCLE, PB_SQUARE, PB_R2, PB_SQUARE, PB_L2, PB_L2, -1, PB_TRIANGLE, PB_CIRCLE, PB_R3, PB_L1, PB_L1, PB_CROSS, PB_UP, PB_L1, PB_R1, PB_UP, PB_L1, PB_R1, PB_CROSS, PB_SQUARE, PB_CIRCLE, PB_LEFT, PB_RIGHT, PB_CIRCLE, PB_R3, PB_L1, PB_R2, PB_L2, PB_R1,
    PB_L1, PB_R1, PB_R3, PB_TRIANGLE, PB_CROSS, PB_L3, PB_L1, PB_R1, PB_L1, PB_R3, PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_SELECT, PB_START, PB_LEFT, PB_DOWN, PB_RIGHT };
PadLayout pad_first_layout() { PadLayout l; memcpy(l.button, first, PAD_FN); return l; }

// ---- the rows that take a button. The first function is the one whose button is shown. `with`: a function that has a row of its own and goes along while it is on the same button. `where`: rows
// of the same place do not share a button, unless the game itself has them on one (LEAVE VEHICLE and the handbrake), or `shares`: it means something only at a moment of its own.
// Not here: valves and charges (L1 and R1, which every controller's turning is made for), the choice in the weapon wheel, respawning (its prompt names the button) and START.
enum : int { FOOT = 1, GUN = 2, TANK = 4, EXO = 8 };
struct Bind { const char* label; std::vector<int> fn; int where; int with = -1; bool shares = false; };
static const std::vector<Bind> binds = {
    { "FIRE", { 0, 1 }, FOOT, 43 }, { "AIM / ZOOM", { 2 }, FOOT, 15 }, { "THROW GRENADE", { 8 }, FOOT }, { "RELOAD / PICK UP WEAPON", { 9, 7 }, FOOT }, { "USE / INTERACT", { 6, 14 }, FOOT }, { "NEXT WEAPON", { 13 }, FOOT }, { "MELEE", { 16 }, FOOT, 17 }, { "CROUCH / COVER", { 10, 11 }, FOOT }, { "SPRINT", { 4 }, FOOT }, { "JUMP", { 5 }, FOOT },
    { "FLASHLIGHT", { 15 }, FOOT, -1, true }, { "DETONATE", { 17 }, FOOT, -1, true }, { "SNIPER ZOOM", { 3 }, FOOT, -1, true }, { "EXPLOSIVES", { 52 }, FOOT }, { "WEAPON WHEEL", { 53 }, FOOT }, { "KNIFE", { 54 }, FOOT }, { "SHOW DIRECTION", { 19, 22 }, FOOT }, { "SHOW OBJECTIVES", { 50 }, FOOT },
    { "TURRET FIRE", { 43 }, GUN }, { "TURRET SECONDARY FIRE", { 44, 42 }, GUN }, { "TURRET ZOOM", { 45 }, GUN },
    { "TANK FIRE", { 23 }, TANK }, { "TANK SECONDARY FIRE", { 24 }, TANK }, { "TANK ZOOM", { 31 }, TANK }, { "TANK LOOK BACK", { 32 }, TANK },
    { "EXO FIRE", { 36 }, EXO }, { "EXO SECONDARY FIRE", { 37 }, EXO }, { "EXO ZOOM", { 38 }, EXO }, { "EXO JUMP", { 40 }, EXO }, { "EXO SPRINT", { 41 }, EXO }, { "LEAVE VEHICLE", { 30 }, TANK | EXO } };
static const int BINDS = (int)binds.size(), PR_COPY = PR_BINDS + BINDS, PRESETS = 5, MODERN = PRESETS; // presets 0..4 are the player's

static std::atomic<bool> on{ false }, changed{ false }; static std::atomic<unsigned> version{ 1 };
static std::atomic<signed char> now_button[PAD_FN]; static std::atomic<int> now_flags{ 0 }, now_look{ 100 }, now_aim{ 100 }, now_vertical{ 100 }, now_vehicle{ 100 }, now_curve{ 0 };
static std::mutex lock; static PadLayout mine, kept[PRESETS]; static bool have = false, full[PRESETS]{}; static int preset = 0; static bool share = false; // under the lock. share: ACTIONS PER BUTTON is SEVERAL
static std::atomic<int> waiting{ -1 }; static std::atomic<unsigned long long> wait_since{ 0 }; static std::atomic<bool> armed{ false }, swallow{ false };
static int said_row = -1, ask_row = -1; // SAVE or LOAD was just done; SAVE asks before it replaces
static unsigned long long ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static void publish() { // the lock is held
    for (int f = 0; f < PAD_FN; f++) now_button[f] = mine.button[f]; now_flags = mine.swap | mine.invert_x << 1 | mine.invert_y << 2 | mine.aim_toggle << 3 | mine.sprint_toggle << 4 | mine.crouch_toggle << 5;
    now_look = mine.look; now_aim = mine.aim; now_vertical = mine.vertical; now_vehicle = mine.vehicle; now_curve = mine.curve; version++; changed = true;
}
bool pad_custom() { return on; } int pad_button(int f) { return f >= 0 && f < PAD_FN ? now_button[f].load() : -1; } unsigned pad_map_version() { return version; }
bool pad_swap() { return now_flags & 1; } bool pad_invert_x() { return now_flags & 2; } bool pad_invert_y() { return now_flags & 4; } bool pad_aim_toggle() { return now_flags & 8; } bool pad_sprint_toggle() { return now_flags & 16; } bool pad_crouch_toggle() { return now_flags & 32; }
float pad_look_factor(bool aiming, bool up) { return (aiming ? now_aim : now_look) * .005f * (up ? now_vertical * .01f : 1.f); } float pad_vehicle_factor() { return now_vehicle * .01f; } int pad_curve() { return on ? now_curve.load() : CURVE_ORIGINAL; }
bool pad_rows_changed() { return changed.exchange(false); }

// ---- the file: "custom 1", "preset 2", then a block for the layout in use (0) and for each preset (1..5): "layout 0", "PrimaryFire R1" ..
static std::filesystem::path file() { return fs_user_root() / "controller.txt"; }
struct Number { const char* id; int PadLayout::* at; int least, most; }; static const Number numbers[PAD_SLIDERS] = { { "look_sensitivity", &PadLayout::look, 10, 400 }, { "aim_sensitivity", &PadLayout::aim, 10, 400 }, { "vertical_sensitivity", &PadLayout::vertical, 25, 200 }, { "vehicle_sensitivity", &PadLayout::vehicle, 25, 300 } };
struct Flag { const char* id; bool PadLayout::* at; }; static const Flag flags[] = { { "aim_toggle", &PadLayout::aim_toggle }, { "sprint_toggle", &PadLayout::sprint_toggle }, { "crouch_toggle", &PadLayout::crouch_toggle }, { "invert_x", &PadLayout::invert_x }, { "invert_y", &PadLayout::invert_y }, { "swap_sticks", &PadLayout::swap } }; // in the order of the rows from PR_AIM on
static const char* const curve_id[CURVE_COUNT] = { "original", "linear", "dynamic" };
static void save() { // the lock is held
    auto f = file(), t = f; t += ".tmp"; { std::ofstream o(t, std::ios::trunc); o << "custom " << on << "\npreset " << preset + 1 << "\nshare_buttons " << share << "\n";
        auto put = [&](int n, const PadLayout& l) { o << "layout " << n << "\n"; for (auto& x : numbers) o << x.id << " " << l.*x.at << "\n"; for (auto& x : flags) o << x.id << " " << l.*x.at << "\n"; o << "stick_acceleration " << curve_id[l.curve] << "\n"; for (int i = 0; i < PAD_FN; i++) o << fn_id[i] << " " << (l.button[i] < 0 ? "none" : button_id[l.button[i]]) << "\n"; };
        if (have) put(0, mine); for (int i = 0; i < PRESETS; i++) if (full[i]) put(i + 1, kept[i]); if (!o.flush()) { kz_log("controller: cannot write %s", t.string().c_str()); return; } }
    std::error_code ec; std::filesystem::rename(t, f, ec); if (ec) kz_log("controller: cannot replace %s", f.string().c_str());
}
void pad_map_load() {
    std::lock_guard g(lock); mine = pad_first_layout(); have = false; for (bool& b : full) b = false; on = false; preset = 0; share = false; PadLayout* l = nullptr; std::ifstream f(file()); std::string k, v;
    while (f >> k >> v) { const int n = atoi(v.c_str()); bool known = true;
        if (k == "custom") on = n == 1; else if (k == "preset") preset = std::clamp(n - 1, 0, (int)MODERN); else if (k == "share_buttons") share = n == 1; else if (k == "layout") { l = n == 0 ? &mine : n >= 1 && n <= PRESETS ? &kept[n - 1] : nullptr; if (l) { *l = pad_first_layout(); (n ? full[n - 1] : have) = true; } }
        else if (!l) known = false; else { known = false; for (auto& x : numbers) if (k == x.id) { l->*x.at = std::clamp(n, x.least, x.most); known = true; } for (auto& x : flags) if (k == x.id) { l->*x.at = n == 1; known = true; } if (k == "stick_acceleration") for (int c = 0; c < CURVE_COUNT; c++) if (v == curve_id[c]) { l->curve = c; known = true; }
            for (int i = 0; i < PAD_FN; i++) if (k == fn_id[i]) { if (v == "none") { l->button[i] = -1; known = true; } for (int b = 0; b < PB_COUNT; b++) if (v == button_id[b]) { l->button[i] = (signed char)b; known = true; } } }
        if (!known) kz_log("controller: \"%s %s\" is ignored", k.c_str(), v.c_str()); }
    if (!have) on = false; for (int i = 0; i < PAD_FN; i++) { bool rows = false; for (auto& b : binds) for (int q : b.fn) rows |= q == i; if (!rows) { mine.button[i] = first[i]; for (auto& p : kept) p.button[i] = first[i]; } } // what has no row cannot be lost to a mistake in the file
    publish(); changed = false; if (on) kz_log("controller: CUSTOM CONTROLS are on");
}

// ---- changing a button
static int row_button(const PadLayout& l, int b) { return l.button[binds[b].fn[0]]; }
static void give(PadLayout& l, int b, int button) { for (int f : binds[b].fn) l.button[f] = (signed char)button; }
static bool clash(int a, int b) { return a != b && binds[a].where & binds[b].where && !binds[a].shares && !binds[b].shares && first[binds[a].fn[0]] != first[binds[b].fn[0]]; }
static bool taken(const PadLayout& l, int b, int button) { for (int o = 0; o < BINDS; o++) if (clash(b, o) && row_button(l, o) == button) return true; return false; }
static void bind(PadLayout& l, int b, int button) { // what was on that button gets the one that becomes free, or another free one; else it is left without. With ACTIONS PER BUTTON: SEVERAL it stays, and the button does both
    const int was = row_button(l, b); if (was == button) return; std::vector<int> out; if (!share) for (int o = 0; o < BINDS; o++) if (clash(b, o) && row_button(l, o) == button) out.push_back(o); give(l, b, button);
    auto along = [&](int r, int from, int to) { if (binds[r].with >= 0) for (int o = 0; o < BINDS; o++) if (binds[o].fn[0] == binds[r].with && row_button(l, o) == from) bind(l, o, to); }; along(b, was, button);
    bool room = was >= 0; for (int o : out) if (room && taken(l, o, was)) room = false; // those that shared the button go on sharing
    for (int o : out) { int to = -1; if (room) to = was; else for (int n = 0; n < PB_COUNT && to < 0; n++) if (n != PB_START && n != button && !taken(l, o, n)) to = n; give(l, o, to); along(o, button, to); }
}
static PadLayout modern(PadLayout l) { // triggers aim and fire, a stick click for melee, crouching on circle, using on the button that reloads: what players know from later games. Sensitivities and sticks stay the player's
    const PadLayout f = pad_first_layout(); memcpy(l.button, f.button, PAD_FN); auto put = [&](int button, std::initializer_list<int> fn) { for (int x : fn) l.button[x] = (signed char)button; };
    put(PB_R2, { 0, 1, 43, 37 }); put(PB_L2, { 2, 15, 42, 44, 36 }); put(PB_R1, { 8 }); put(PB_SQUARE, { 6, 14 }); put(PB_CIRCLE, { 10, 11 }); put(PB_R3, { 16, 17 }); l.aim_toggle = false; l.sprint_toggle = true; l.crouch_toggle = true; return l;
}

// ---- the rows
int pad_rows() { return PR_COPY + 1; }
int pad_row_kind(int r) { return r >= PR_LOOK && r <= PR_VEHICLE ? PK_SLIDER : r == PR_LOAD || r == PR_SAVE || r >= PR_BINDS ? PK_PRESS : PK_VALUE; }
const char* pad_row_label(int r) {
    static const char* const names[PR_BINDS] = { "CUSTOM CONTROLS", "LOOK SENSITIVITY", "AIM SENSITIVITY", "VERTICAL SENSITIVITY", "VEHICLE SENSITIVITY", "STICK ACCELERATION", "AIM", "SPRINT", "CROUCH", "INVERT LOOK X", "INVERT LOOK Y", "SWAP STICKS", "PRESET", "LOAD PRESET", "SAVE PRESET", "ACTIONS PER BUTTON" };
    return r < 0 || r > PR_COPY ? " " : r < PR_BINDS ? names[r] : r == PR_COPY ? "COPY THE GAME'S CONTROLS" : binds[r - PR_BINDS].label;
}
std::string pad_button_name(int b) {
    if (b < 0 || b >= PB_COUNT) return "-"; const int kind = pad_prompts(); static const char* const xbox[12] = { "Y", "B", "A", "X", "LT", "RT", "LB", "RB", "MENU", "VIEW", "LS", "RS" }, * const deck[12] = { "Y", "B", "A", "X", "L2", "R2", "L1", "R1", "MENU", "VIEW", "L3", "R3" }, * const ps[12] = { "TRIANGLE", "CIRCLE", "CROSS", "SQUARE", "L2", "R2", "L1", "R1", "START", "SELECT", "L3", "R3" };
    if (b >= PB_UP) return "D-PAD " + std::string(tr(b == PB_UP ? "UP" : b == PB_RIGHT ? "RIGHT" : b == PB_DOWN ? "DOWN" : "LEFT")); return kind == 2 ? xbox[b] : kind == 3 ? deck[b] : b < 4 ? tr(ps[b]) : ps[b];
}
std::string pad_row_value(int r) {
    std::lock_guard g(lock); auto of = [&](int n) { return std::to_string(n) + "%"; }; if (r == PR_CUSTOM) return tr(on ? "ON" : "OFF"); if (r < 0 || r >= PR_COPY) return " "; if (!on) return r == PR_LOAD || r == PR_SAVE ? " " : "-";
    if (r == PR_PRESET) return preset == MODERN ? tr("MODERN") : std::to_string(preset + 1) + (full[preset] ? "" : std::string(" (") + tr("EMPTY") + ")"); if (r == PR_LOAD) return said_row == r ? tr("LOADED") : " "; if (r == PR_SAVE) return ask_row == r ? tr("REPLACE?") : said_row == r ? tr("SAVED") : " ";
    if (r <= PR_VEHICLE) return of(mine.*numbers[r - PR_LOOK].at); if (r == PR_CURVE) return tr(mine.curve == CURVE_LINEAR ? "LINEAR" : mine.curve == CURVE_DYNAMIC ? "DYNAMIC" : "ORIGINAL"); if (r <= PR_CROUCH) return tr(mine.*flags[r - PR_AIM].at ? "TOGGLE" : "HOLD"); if (r <= PR_SWAP) return tr(mine.*flags[r - PR_AIM].at ? "ON" : "OFF");
    if (r == PR_SHARE) return tr(share ? "SEVERAL" : "ONE");
    return waiting == r ? std::string(tr("PRESS A BUTTON")) : pad_button_name(row_button(mine, r - PR_BINDS));
}
static void done(int row) { said_row = row; ask_row = -1; publish(); save(); } // row: the one that says so
static void copy_game() { PadLayout l = pad_first_layout(); if (!pad_game_layout(l)) kz_log("controller: no profile yet, so the game's first layout is taken"); mine = l; have = true; }
void pad_row_step(int r, int way) {
    if (r < 0 || r > PR_COPY || !way) return; std::lock_guard g(lock); way = way > 0 ? 1 : -1; if (!on && r != PR_CUSTOM) return;
    if (r == PR_CUSTOM) { on = !on; if (on && !have) copy_game(); kz_log("controller: CUSTOM CONTROLS %s", on ? "on" : "off"); } else if (r == PR_PRESET) preset = (preset + way + PRESETS + 1) % (PRESETS + 1);
    else if (pad_row_kind(r) == PK_SLIDER) { auto& n = numbers[r - PR_LOOK]; const int v = mine.*n.at; mine.*n.at = std::clamp(way > 0 ? v / 5 * 5 + 5 : (v + 4) / 5 * 5 - 5, n.least, n.most); } else if (r == PR_SHARE) share = !share; else if (r == PR_CURVE) mine.curve = (mine.curve + way + CURVE_COUNT) % CURVE_COUNT; else if (pad_row_kind(r) == PK_VALUE) mine.*flags[r - PR_AIM].at = !(mine.*flags[r - PR_AIM].at); else return;
    done(-1);
}
void pad_row_press(int r) {
    if (r < 0 || r > PR_COPY) return; if (pad_row_kind(r) == PK_VALUE) return pad_row_step(r, 1); std::lock_guard g(lock); if (!on || pad_row_kind(r) == PK_SLIDER) return;
    if (r == PR_LOAD) { if (preset == MODERN) { mine = modern(mine); share = true; /* using, reloading and picking up are one button there */ } else if (full[preset]) mine = kept[preset]; else return; kz_log("controller: preset %d loaded", preset + 1); done(r); return; }
    if (r == PR_SAVE) { if (preset == MODERN) return; if (full[preset] && ask_row != r) { ask_row = r; said_row = -1; changed = true; return; } kept[preset] = mine; full[preset] = true; kz_log("controller: preset %d saved", preset + 1); done(r); return; }
    if (r == PR_COPY) { copy_game(); kz_log("controller: the game's controls copied"); done(-1); return; }
    said_row = ask_row = -1; armed = false; wait_since = ms(); waiting = r; changed = true;
}
float pad_slider(int r) { if (r < PR_LOOK || r > PR_VEHICLE) return 0; std::lock_guard g(lock); auto& n = numbers[r - PR_LOOK]; return on ? (float)(mine.*n.at - n.least) / (n.most - n.least) : 0; }
void pad_slider(int r, float v) { if (r < PR_LOOK || r > PR_VEHICLE) return; std::lock_guard g(lock); if (!on) return; auto& n = numbers[r - PR_LOOK]; const int to = std::clamp((int)std::lround((n.least + std::clamp(v, 0.f, 1.f) * (n.most - n.least)) / 5) * 5, n.least, n.most); if (to == mine.*n.at) return; mine.*n.at = to; done(-1); }

// ---- waiting for a button. What was down when the row was pressed has to be let go first; START and any key keep what it was, and so does six seconds of nothing
bool pad_waiting() { return waiting >= 0; } void pad_wait_cancel() { if (waiting.exchange(-1) >= 0) { swallow = true; changed = true; } }
void pad_capture(PadState& p) {
    if (waiting < 0 && !swallow) return; const unsigned bits = p.d1 | p.d2 << 8; // select L3 R3 start up right down left, L2 R2 L1 R1 triangle circle cross square
    static const signed char at[16] = { PB_SELECT, PB_L3, PB_R3, PB_START, PB_UP, PB_RIGHT, PB_DOWN, PB_LEFT, PB_L2, PB_R2, PB_L1, PB_R1, PB_TRIANGLE, PB_CIRCLE, PB_CROSS, PB_SQUARE };
    if (waiting >= 0) { if (!bits) armed = true; if (ms() - wait_since > 6000) pad_wait_cancel(); else if (armed && bits) { int b = 0; while (!(bits >> b & 1)) b++; const int r = waiting.exchange(-1); swallow = true;
        if (r >= PR_BINDS && r < PR_COPY && at[b] != PB_START) { std::lock_guard g(lock); bind(mine, r - PR_BINDS, at[b]); kz_log("controller: %s is now on %s", binds[r - PR_BINDS].label, button_id[at[b]]); done(-1); } else changed = true; } }
    else if (!bits) swallow = false;
    p.d1 = p.d2 = 0; p.l2 = p.r2 = 0; p.lx = p.ly = p.rx = p.ry = 128;
}
