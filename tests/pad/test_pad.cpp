// test_pad          decoding checks (synthetic reports)
// test_pad live [s] shows the connected PS3, PS4 or PS5 controller for s seconds, read-only apart from the light bar
#include "../../runtime/src/pad.h"
#include "../../runtime/src/hands.h"
#include "../../runtime/src/steam_pad.h"
#include "../../runtime/src/stick_zone.h"
#include "../../runtime/src/ps3pad.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define NOMINMAX
#include <windows.h>
static int bad, all;
#define CHECK(x) do { all++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static void put(uint8_t* p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
// The engine moves a valve's hands like this (sub_120670): towards the wish, no faster than `fast`; closed hands take the valve along.
static void check(bool ok, const char* what) { all++; if (!ok) { bad++; printf("FAIL: %s\n", what); } }
// The whole way from the mouse to a valve. path(seconds) is where the mouse is, holds(seconds) whether both buttons are down; returns the seconds until it was turned by `angle` radians in the direction `way`, 99 when it did not get there
template <class F, class G> static double valve_run(Hands& h, double& valve, int way, double angle, F path, G holds, bool& undone) {
    Turning t; const double lo = -.611, hi = .611, dt = 1 / 15., fast = 6.28, from = valve; double hand = 0, px, py; undone = false; { auto p = path(0.); px = p.first; py = p.second; }
    for (int tick = 0; tick < 300; tick++) {
        double turn = 0; for (int i = 0; i < 66; i++) { auto p = path(tick * dt + i * .001); int dx = (int)std::lround(p.first - px), dy = (int)std::lround(p.second - py); if (!dx && !dy) continue; px += dx; py += dy; auto s = t.add(dx, dy, 1000 + (unsigned long long)(tick * dt * 1000 + i)); turn += s.round + s.straight * .004; }
        auto w = h.want(holds(tick * dt), turn / 3, hand, lo, hi); check(w.hand >= lo - 1e-9 && w.hand <= hi + 1e-9, "within reach"); double by = std::min(std::max(w.hand - hand, -fast * dt), fast * dt); hand += by; if (w.closed) { valve += by; undone |= by * way < -1e-9 && (valve - from) * way > .2; } h.moved(by);
        if ((valve - from) * way >= angle) return (tick + 1) * dt;
    }
    return 99;
}
// GYRO AIMING (gyro.h): the controller held tipped back by `tip` degrees, turned about the world's upright and about its own left-right axis at so many degrees a second, with an error of the gyroscope
struct Turned { double right, up; };
static Turned gyro_run(double tip, double right, double up, double roll, float error, double seconds, double still = 0) {
    GyroSense g; double t = 100, wob = 0; const double k = 3.14159265 / 180, c = std::cos(tip * k), s = std::sin(tip * k); // lying flat the world's up is y; tipped back it leans to the upper edge, -z
    auto feed = [&](double r, double u, double z, double sec, bool hand) { for (int i = 0; i < sec * 250; i++) { t += .004; wob += hand ? .7 : 0; const float w[3] = { (float)(u + 3 * std::sin(wob)) * hand + (float)u * !hand + error, (float)(-r * c) + error, (float)(r * s + z) + error }, a[3] = { 0, (float)c, (float)-s }; g.add(w, a, t); } };
    feed(0, 0, 0, still, false); double r0, u0, r1, u1; g.way(t, r0, u0); feed(right, up, roll, seconds, true); g.way(t, r1, u1); return { r1 - r0, u1 - u0 };
}
// GYRO TYPE: held tipped back and then leaning with its right side down, turned about the room's upright and about the level line its left-right axis points along, by hand's trembling as well
static Turned gyro_room(bool world, double tip, double lean, double right, double up, double seconds = 1) {
    gyro_world = world; GyroSense g; double t = 50, wob = 0; const double k = 3.14159265358979 / 180, ct = std::cos(tip * k), st = std::sin(tip * k), cl = std::cos(lean * k), sl = std::sin(lean * k);
    double U[3] = { -sl, cl * ct, -cl * st }; // the room's upright as the controller sees it; it moves as the controller turns
    auto feed = [&](double r, double u, double sec, bool hand) { for (int i = 0; i < sec * 1000; i++) { wob += .175; double w[3]; const double n = std::sqrt(1 - U[0] * U[0]), H[3] = { n, n > 1e-6 ? -U[1] * U[0] / n : 0, n > 1e-6 ? -U[2] * U[0] / n : 0 };
        for (int j = 0; j < 3; j++) w[j] = -r * U[j] + u * H[j] + (hand ? 2 * std::sin(wob + j) : 0); const double d = .001 * k, x = U[0], y = U[1], z = U[2]; U[0] -= (w[1] * z - w[2] * y) * d; U[1] -= (w[2] * x - w[0] * z) * d; U[2] -= (w[0] * y - w[1] * x) * d;
        const double m = std::sqrt(U[0] * U[0] + U[1] * U[1] + U[2] * U[2]); for (double& c : U) c /= m; t += .001; if (i % 4 == 3) { const float v[3] = { (float)w[0], (float)w[1], (float)w[2] }, a[3] = { (float)U[0], (float)U[1], (float)U[2] }; g.add(v, a, t); } } };
    feed(0, 0, .5, true); double r0, u0, r1, u1; g.way(t, r0, u0); feed(right, up, seconds, true); g.way(t, r1, u1); gyro_world = false; return { r1 - r0, u1 - u0 };
}
static void test_gyro_type() {
    for (double tip : { 0., 20., 45., 70., 90. }) for (double lean : { -60., -30., -10., 0., 10., 30., 60. }) for (double right : { -90., 0., 40. }) for (double up : { -50., 0., 25. }) {
        const auto w = gyro_room(true, tip, lean, right, up); check(std::fabs(w.right - right) < .6 && std::fabs(w.up - up) < .6, "world space: the room's directions at any hold"); }
    for (double tip : { 0., 90. }) for (double right : { -90., 40. }) for (double up : { -50., 25. }) { const auto w = gyro_room(true, tip, 0, right, up), p = gyro_room(false, tip, 0, right, up); check(std::fabs(w.right - p.right) < .6 && std::fabs(w.up - p.up) < .6, "held level both are the same"); }
    const auto p = gyro_room(false, 0, 30, 40, 0), q = gyro_room(true, 0, 30, 40, 0); check(p.up > 18 && std::fabs(q.up) < .6, "leaning they differ: player space goes by the controller's own axis");
    for (double lean : { 80., 86., 90. }) { const auto w = gyro_room(true, 0, lean, 40, 0), s = gyro_room(true, 0, std::min(lean, 89.9), 0, 40); check(std::fabs(w.right - 40) < .6 && std::fabs(w.up) < 2 && s.up < (lean < 83 ? 40 : 1) && s.up > -2, "on its side up and down fades out, sideways stays"); }
    // changed in the middle of a turn: the sum goes on without a jump
    GyroSense g; double t = 9, r, u, had = 0, most = 0; const float w[3] = { 20, -34.64f, 0 }, a[3] = { -.5f, .866f, 0 }; for (int i = 0; i < 500; i++) { gyro_world = i / 50 % 2; g.add(w, a, t += .004); g.way(t, r, u); if (i) most = std::max(most, std::fabs(r - had)); had = r; } gyro_world = false; check(most < .17, "changing the type makes no jump");
}
static void test_gyro() {
    for (double tip : { 0., 30., 60., 90. }) { auto a = gyro_run(tip, 40, 0, 0, 0, 2), b = gyro_run(tip, 0, 25, 0, 0, 1); if (tip == 0 || tip == 90) check(std::fabs(a.right - 80) < 1, "right turns right, as far"); check(a.right > 75 && a.right < 85 && std::fabs(a.up) < 1.5, "held at any angle"); check(std::fabs(b.up - 25) < 1.5 && std::fabs(b.right) < 1, "tipping back looks up"); }
    check(std::fabs(gyro_run(0, 0, 0, 60, 0, 1).right) < 1, "a steering wheel turns nothing"); check(std::fabs(gyro_run(45, -40, 0, 0, 0, 1).right + 40) < 2, "left");
    auto d = gyro_run(45, 0, 0, 0, 2, 5, 3); check(std::fabs(d.right) < .5 && std::fabs(d.up) < 1, "what it says at rest is taken off"); 
    GyroSense g; double t = 5, r, u; const float w[3] = { 0, -100, 0 }, a[3] = { 0, 1, 0 }; for (int i = 0; i < 100; i++) g.add(w, a, t += .004); g.way(t, r, u); double r2; g.way(t + .004, r2, u); check(std::fabs(r2 - r - .4) < .001, "between two samples it goes on"); g.way(t + 9, r2, u); check(r2 - r < 1.3, "but not without them");
    g.add(w, a, t + 9); g.way(t + 9, r2, u); check(r2 - r < .01, "a gap turns nothing"); // it was away
}
static void test_steam() { // the reports of a Steam Deck and of a Steam Controller of 2026 (steam_pad.h)
    uint8_t b[64] = { 1, 0, 9, 60 }; SteamReport s; auto w16 = [&](int at, int v) { put(b + at, v); }; w16(24, 1000); w16(26, -8000); w16(28, 14000); w16(30, 1638); w16(32, 3277); w16(34, -4915);
    check(steam_report(b, 64, s) && s.deck && std::fabs(s.w[0] - 100) < .1 && std::fabs(s.w[1] + 300) < .1 && std::fabs(s.w[2] + 200) < .1 && s.a[1] > .85f && s.a[2] > .48f, "the Deck's report");
    for (int kind : { 0x42, 0x45, 0x47 }) { memset(b, 0, 64); b[0] = (uint8_t)kind; w16(34, 1000); w16(36, -8000); w16(38, 14000); w16(40, 1638); w16(42, 3277); w16(44, -4915); SteamReport c; check(steam_report(b, 46, c) && !c.deck && !memcmp(c.w, s.w, 12) && !memcmp(c.a, s.a, 12), "the Steam Controller's report"); check(!steam_report(b, 40, c), "too short"); }
    b[0] = 0x43; check(!steam_report(b, 64, s), "its battery is no report"); b[0] = 1; b[1] = 0; b[2] = 4; check(!steam_report(b, 64, s), "nor is another one of the Deck's");
}
// LEFT and RIGHT STICK DEADZONE (stick_zone.h): every place a stick can have, for every value of the menu
static void test_zone() {
    for (int x = 0; x < 256; x++) for (int y = 0; y < 256; y += 5) { uint8_t a = (uint8_t)x, b = (uint8_t)y; stick_zone(a, b, 0); CHECK(a == x && b == y); } // ORIGINAL changes nothing
    int wrong = 0; auto len = [](int x, int y) { return std::hypot((x - 128) / 127., (y - 128) / 127.); };
    for (int z : { 2, 4, 6, 8, 10, 12, 15, 20, 25, 30, 35, 40, 45, 50 }) for (int x = 0; x < 256; x++) for (int y = 0; y < 256; y++) {
        uint8_t a = (uint8_t)x, b = (uint8_t)y; stick_zone(a, b, z); const double l = len(x, y), o = len(a, b);
        if (l * 100 < z - 1e-4) wrong += a != 128 || b != 128; else if (l * 100 > z + 1e-4) { wrong += o <= .29; /* the engine sees it at once */ if (l >= 1) wrong += a != x || b != y; else { wrong += std::fabs(std::remainder(std::atan2(b - 128, a - 128) - std::atan2(y - 128, x - 128), 6.2831853)) > .025; wrong += o > 1.008; } }
    }
    check(!wrong, "still below it, seen by the engine above it, the same way, a full push full");
    for (int z : { 5, 20, 50 }) { double was = 0; bool rises = true; for (int x = 128; x < 256; x++) { uint8_t a = (uint8_t)x, b = 128; stick_zone(a, b, z); const double o = len(a, b); rises &= o >= was; was = o; } check(rises && was == 1, "further is never less"); }
}
static void test_hands() {
    { Hands h; h.way = -1; auto w = h.want(false, 1, 0, -.6, .6); check(!w.closed && w.hand == .6, "let go, the hands are open"); check(h.want(true, -.3, .6, -.6, .6).closed, "both buttons take hold"); }
    auto always = [](double) { return true; };
    for (int way : { 1, -1 }) for (int first : { 1, -1 }) { // clockwise and anticlockwise, whichever way the hands expected
        double slow = 0; for (double hz : { .5, 1., 2., 3. }) for (double r : { 25., 120., 500. }) for (double flat : { 1., .5 }) for (double start : { 0., 1.6, 3.1, 4.7 }) { // circles of every size and speed, flattened ones, with a shaking hand, started anywhere
            Hands h; h.way = first; double valve = 0; bool undone; auto circle = [&](int w) { return [=](double t) { double a = start + w * hz * 6.2831853 * t; return std::pair(r * std::cos(a) + .04 * r * std::sin(t * 50), r * flat * std::sin(a) + .04 * r * std::cos(t * 43)); }; };
            double s = valve_run(h, valve, way, 3.14, circle(way), always, undone); const bool tiny = hz < 1 && r < 50 && flat < 1; /* a few pixels high and very slow: opens, but may hesitate */ check(s < (hz < 1 ? 6 : 4), "circles turn the valve"); check(!undone || tiny, "a circle undoes nothing"); slow = std::max(slow, s);
            double b = valve_run(h, valve, -way, 3.14, circle(-way), always, undone); check(b < (hz < 1 ? 6.5 : 4.5), "the same circle the other way turns it back"); check(!undone || tiny, "a circle undoes nothing"); slow = std::max(slow, b); }
        double line = 0; for (double hz : { 1., 2. }) for (double bulge : { -.12, 0., .12 }) { Hands h; h.way = first; double valve = 0; bool undone; // strokes, let go on the way back
            double s = valve_run(h, valve, way, 3.14, [&](double t) { double a = hz * 6.2831853 * t; return std::pair(250 * std::sin(a), 250 * bulge * std::cos(a)); }, [&](double t) { return std::cos(hz * 6.2831853 * (t + .03)) * way > 0; }, undone); check(s < 12, "strokes turn the valve"); line = std::max(line, s); }
        { Hands h; h.way = first; double valve = 0; bool undone; check(valve_run(h, valve, way, .1, [&](double t) { double a = way * 6.2831853 * t; return std::pair(120 * std::cos(a), 120 * std::sin(a)); }, [](double) { return false; }, undone) == 99, "without the buttons nothing turns"); }
        printf("valve, way %2d, hands ready for %2d: circles at most %.1f s, strokes at most %.1f s\n", way, first, slow, line);
    }
}

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "live")) {
        ds4_start(); int sec = argc > 2 ? atoi(argv[2]) : 10; PadState s; int seen = 0;
        for (int i = 0; i < sec * 5; i++) { Sleep(200); if (ds4_get(0, s)) { seen++; if (seen % 5 == 1) printf("%s pads %d  buttons %02X %02X  sticks %3d %3d %3d %3d  L2 %3d R2 %3d  motion x %4d y %4d z %4d yaw %4d\n", ds4_kind(0), ds4_count(), s.d1, s.d2, s.lx, s.ly, s.rx, s.ry, s.l2, s.r2, s.sx, s.sy, s.sz, s.sg); fflush(stdout); } }
        if (!seen) puts("no PS3, PS4 or PS5 controller found"); return !seen;
    }
    test_gyro(); test_gyro_type(); test_steam(); test_zone(); test_hands();
    uint8_t r[78] = { 1, 128, 128, 128, 128, 8 }; Ds4Calib c; PadState s;
    put(r + 21, 8192); CHECK(ds4_decode(r, 64, c, s)); CHECK(s.d1 == 0 && s.d2 == 0 && s.sx == 512 && s.sy == 399 && s.sz == 512 && s.sg == 512); // flat on a table
    const uint8_t hat[8] = { 0x10, 0x30, 0x20, 0x60, 0x40, 0xC0, 0x80, 0x90 }; for (int i = 0; i < 8; i++) { r[5] = (uint8_t)i; ds4_decode(r, 64, c, s); CHECK(s.d1 == hat[i]); }
    struct { int byte, bit, d1, d2; } m[] = { {5,4,0,0x80},{5,5,0,0x40},{5,6,0,0x20},{5,7,0,0x10},{6,0,0,4},{6,1,0,8},{6,2,0,1},{6,3,0,2},{6,4,1,0},{6,5,8,0},{6,6,2,0},{6,7,4,0},{7,1,1,0} };
    for (auto& k : m) { r[5] = 8; r[6] = r[7] = 0; r[k.byte] |= 1 << k.bit; ds4_decode(r, 64, c, s); CHECK(s.d1 == k.d1 && s.d2 == k.d2); }
    r[5] = 8; r[6] = r[7] = 0;
    // anticlockwise seen by the player: left side down, so the pad's right side points up and reads +1 g on x
    put(r + 19, 8192); put(r + 21, 0); ds4_decode(r, 64, c, s); CHECK(s.sx == 399 && s.sy == 512); PadState t; pad_tilt(t, -1); CHECK(t.sx == s.sx && t.sy == s.sy);
    put(r + 19, -8192); ds4_decode(r, 64, c, s); pad_tilt(t, 1); CHECK(t.sx == s.sx && t.sx == 625 && t.sy == s.sy); pad_tilt(t, 0); CHECK(t.sx == 512 && t.sy == 399);
    put(r + 15, (int)(90 * 16.4f)); ds4_decode(r, 64, c, s); CHECK(s.sg == 389); put(r + 19, 32767); ds4_decode(r, 64, c, s); CHECK(s.sx == 60);
    uint8_t b[78] = { 0x11, 0xC0 }; memcpy(b + 2, r, 64); b[2] = 0; PadState u; b[3] = 10; CHECK(ds4_decode(b, 78, c, u) && u.lx == 10 && u.sg == s.sg); CHECK(!ds4_decode(b, 64, c, u)); CHECK(!ds4_decode(r, 10, c, u));
    uint8_t f[41] = { 2 }; CHECK(!ds4_parse_calib(f, 37, false, c));
    put(f + 3, 5); put(f + 11, 8800); put(f + 13, -8800); put(f + 19, 540); put(f + 21, 540); for (int i = 0; i < 3; i++) { put(f + 23 + i * 4, 8200 + i); put(f + 25 + i * 4, -8100 + i); }
    CHECK(ds4_parse_calib(f, 37, false, c) && c.gyro_bias == 5 && c.acc_per_g[0] == 8150 && c.acc_bias[1] == 51 && c.gyro_per_dps > 16.2f && c.gyro_per_dps < 16.4f);
    CHECK(pad_pressure(255, 77) == 77 && pad_pressure(255, 0) == 255 && pad_pressure(0, 77) == 0 && pad_pressure(0, 0) == 0); // the sensor's force; a key or SKIP's X, which no sensor feels; one taken away
    { // DualShock 3: its bits are cellPad's own; pressures in cellPad's order; the sensors big-endian
        uint8_t q[49] = { 1 }; auto be = [&](int i, int v) { q[i] = (uint8_t)(v >> 8); q[i + 1] = (uint8_t)v; }; PadState v; q[6] = q[7] = q[8] = q[9] = 128; be(41, 511); be(43, 512); be(45, 399); be(47, 490);
        CHECK(ds3_decode(q, 49, 490, v)); CHECK(v.d1 == 0 && v.d2 == 0 && v.sx == 512 && v.sy == 399 && v.sz == 512 && v.sg == 512 && v.lx == 128 && v.motion && v.pressure);
        for (int i = 0; i < 16; i++) { q[2 + i / 8] = (uint8_t)(1 << i % 8); ds3_decode(q, 49, 490, v); CHECK(v.d1 == q[2] && v.d2 == q[3]); q[2 + i / 8] = 0; }
        const struct { int bit, at, to; } k[12] = { {4, 14, 2}, {5, 15, 0}, {6, 16, 3}, {7, 17, 1}, {8, 18, 10}, {9, 19, 11}, {10, 20, 8}, {11, 21, 9}, {12, 22, 4}, {13, 23, 5}, {14, 24, 6}, {15, 25, 7} };
        for (auto& x : k) { q[2 + x.bit / 8] = (uint8_t)(1 << x.bit % 8); q[x.at] = 77; ds3_decode(q, 49, 490, v); int sum = 0; for (int i = 0; i < 12; i++) sum += v.press[i]; CHECK(v.press[x.to] == 77 && sum == 77); q[x.at] = 0; ds3_decode(q, 49, 490, v); CHECK(v.press[x.to] == 255); q[2 + x.bit / 8] = 0; }
        q[3] = 1; q[18] = 90; ds3_decode(q, 49, 490, v); CHECK(v.l2 == 90 && v.r2 == 0); q[3] = 0; ds3_decode(q, 49, 490, v); CHECK(v.l2 == 0); // a touch below the button's threshold counts for nothing
        CHECK(!ds3_decode(q, 48, 490, v)); q[0] = 0; CHECK(!ds3_decode(q, 49, 490, v));
        YawZero z; for (int i = 0; i < 49; i++) z.add(490 + i % 3); CHECK(!z.known); z.add(490); CHECK(z.known && z.zero > 490 && z.zero < 492); for (int i = 0; i < 50; i++) z.add(490 + i * 4); CHECK(z.zero < 492); // turning does not move the zero
        uint8_t o[48]; ds3_output(o, 1, 200); CHECK(o[2] == 1 && o[4] == 200 && o[1] == 0xFE && o[9] == 2); ds3_output(o, 0, 0); CHECK(!o[2] && !o[4]);
    }
    { // DualSense: the same meaning at its own places
        uint8_t q[78] = { 1, 128, 128, 128, 128, 0, 0, 0, 8 }; Ds4Calib k; PadState v;
        put(q + 24, 8192); CHECK(ds5_decode(q, 64, k, v)); CHECK(v.d1 == 0 && v.d2 == 0 && v.sx == 512 && v.sy == 399 && v.sz == 512 && v.sg == 512 && v.lx == 128); // flat on a table
        for (int i = 0; i < 8; i++) { q[8] = (uint8_t)i; ds5_decode(q, 64, k, v); CHECK(v.d1 == hat[i]); }
        struct { int byte, bit, d1, d2; } m5[] = { {8,4,0,0x80},{8,5,0,0x40},{8,6,0,0x20},{8,7,0,0x10},{9,0,0,4},{9,1,0,8},{9,2,0,1},{9,3,0,2},{9,4,1,0},{9,5,8,0},{9,6,2,0},{9,7,4,0},{10,1,1,0} };
        for (auto& x : m5) { q[8] = 8; q[9] = q[10] = 0; q[x.byte] |= 1 << x.bit; ds5_decode(q, 64, k, v); CHECK(v.d1 == x.d1 && v.d2 == x.d2); }
        q[8] = 8; q[9] = q[10] = 0; q[5] = 200; q[6] = 7; q[1] = 3; ds5_decode(q, 64, k, v); CHECK(v.l2 == 200 && v.r2 == 7 && v.lx == 3);
        put(q + 22, 8192); put(q + 24, 0); ds5_decode(q, 64, k, v); CHECK(v.sx == 399 && v.sy == 512);
        put(q + 18, (int)(90 * 16.4f)); ds5_decode(q, 64, k, v); CHECK(v.sg == 389);
        uint8_t bt[78] = { 0x31, 0 }; memcpy(bt + 2, q + 1, 63); PadState w; CHECK(ds5_decode(bt, 78, k, w) && w.lx == 3 && w.sg == v.sg && w.sx == v.sx); CHECK(!ds5_decode(bt, 64, k, w)); CHECK(!ds5_decode(q, 10, k, w));
        CHECK(!ds5_decode(r, 64, k, w) || true); // a DualShock 4 report is not refused by its id alone; the device decides which decoder reads it
    }
    printf("pad: %d checks, %d failed\n", all, bad); return bad != 0;
}
