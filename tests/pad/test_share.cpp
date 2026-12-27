// The rules for a button with several actions (runtime/src/pad_share.h), without the game. tests/pad/run.sh
#include "../../runtime/src/pad_share.h"
#include <cstdio>
#include <random>
#include <vector>
enum { TRI, CIR, CRO, SQU, L2, R2, L1, R1, STA, SEL, L3, R3, UP, RIGHT, DOWN, LEFT };
static int all, bad;
#define CHECK(x) do { all++; if (!(x)) { bad++; if (bad < 40) printf("line %d: %s\n", __LINE__, #x); } } while (0)
static const signed char first[55] = { R1, R1, R3, UP, L3, CRO, CIR, SQU, R2, SQU, L2, L2, -1, TRI, CIR, R3, L1, L1, CRO, UP, L1, R1, UP, L1, R1, CRO, SQU, CIR, LEFT, RIGHT, CIR, R3, L1, R2, L2, R1, L1, R1, R3, TRI, CRO, L3, L1, R1, L1, R3, UP, DOWN, LEFT, RIGHT, SEL, STA, LEFT, DOWN, RIGHT };
typedef PadShare::Set Set; static constexpr Set FOOT = PadShare::of({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 16, 17, 19 }), VALVE = PadShare::of({ 6, 20, 21 }), GUN = PadShare::of({ 0, 2, 6, 10, 19, 42 }), AA = PadShare::of({ 6, 10, 19, 43, 44, 45 }), TANK = PadShare::of({ 19, 23, 24, 30, 31, 32 }), EXO = PadShare::of({ 19, 30, 36, 37, 38, 40, 41 });
struct Pad { // the engine's side: a word for each button, and how often each action was pressed
    PadShare s; signed char b[55]; uint32_t raw[16]{}; Set asked = FOOT; bool use = false, weapon = false, picked = false, toggle = true, low = false; uint64_t now = 1000; int hits[55]{}; bool is[55]{}; uint32_t v[55]{}; int step_ms = 16; float held = 0;
    Pad() { memcpy(b, first, 55); }
    void put(int to, std::initializer_list<int> f) { for (int x : f) b[x] = (signed char)to; }
    void tick(unsigned down) {
        now += step_ms; for (int i = 0; i < 16; i++) { const bool d = down >> i & 1; raw[i] = d ? (raw[i] & 1 ? 1 : 3) : raw[i] & 1 ? 2 : 0; }
        s.tick({ raw, b, asked | (asked == FOOT ? 0 : 1ull << 7 | 1ull << 9), /* the engine asks for reloading there too */ asked == FOOT, use, weapon, picked && held < .35f, /* the engine forgets it before the button is let go */ toggle, true, now }); if (toggle || s.duck) { if (s.crouch_press) low = !low; if (s.stand) low = false; } else low = false;
        for (int f = 0; f < 55; f++) { const uint32_t x = s.own[f] ? s.val[f] : b[f] < 0 ? 0 : raw[(int)b[f]]; if ((f == 10 || f == 11) && (toggle || s.duck)) { v[f] = 0; is[f] = low; continue; } v[f] = x; is[f] = x & 1; hits[f] += x == 3 && asked >> f & 1; }
        if (asked == FOOT && weapon && is[7]) { held += step_ms * .001f; if (held >= .3f && !picked) { picked = true; hits[7] += 100; } } else { held = 0; picked = false; } // the engine: held for 0.3 s
    }
    void hold(int button, int ms) { for (int t = 0; t < ms; t += step_ms) tick(1u << button); } void rest(int ms = 100) { for (int t = 0; t < ms; t += step_ms) tick(0); } void tap(int button, int ms = 80) { hold(button, ms); rest(); } void fresh() { memset(hits, 0, sizeof hits); }
};
int main() {
    for (int ms : { 8, 16, 33 }) {
        { Pad p; p.step_ms = ms; p.put(CIR, { 10, 11 }); // use and crouch on circle, crouching toggled: the player's report
          p.tap(CIR); CHECK(p.low); p.tap(CIR); CHECK(!p.low); p.use = true; p.fresh(); p.tap(CIR); CHECK(!p.low && p.hits[6] == 1); p.hold(CIR, 60); p.use = false; p.hold(CIR, 600); CHECK(!p.low && p.hits[6] == 2); p.rest(); CHECK(!p.low); p.tap(CIR); CHECK(p.low); // the prompt goes while it is held
          p.use = true; p.tap(CIR); CHECK(p.low && p.hits[6] == 4); } // using while crouched stays crouched (without a prompt it was asked for too: nothing in reach)
        { Pad p; p.step_ms = ms; p.toggle = false; p.put(CIR, { 10, 11 }); p.hold(CIR, 100); CHECK(p.is[10]); p.rest(); CHECK(!p.is[10]); p.use = true; p.hold(CIR, 100); CHECK(!p.is[10] && p.hits[6] == 2); p.rest(); } // held crouching
        { Pad p; p.step_ms = ms; p.put(CIR, { 10, 11 }); p.asked = GUN; p.rest(); for (int i = 1; i <= 4; i++) { p.tick(1u << CIR); CHECK(p.low == (i & 1)); p.hold(CIR, 150); p.rest(); CHECK(p.low == (i & 1)); } CHECK(!p.hits[6]); // a mounted gun: down and up at once, never off
          p.hold(CIR, 400); CHECK(!p.hits[6]); p.hold(CIR, 150); CHECK(p.hits[6] == 1 && !p.low); p.asked = FOOT; p.hold(CIR, 500); CHECK(p.hits[6] == 1 && !p.low); p.rest(); CHECK(!p.low); p.tap(CIR); CHECK(p.low); }
        { Pad p; p.step_ms = ms; p.put(CIR, { 10, 11 }); p.toggle = false; p.asked = AA; p.rest(); p.tap(CIR); CHECK(p.low); p.tap(CIR); CHECK(!p.low && !p.hits[6]); p.hold(CIR, 600); CHECK(p.hits[6] == 1 && !p.is[10]); p.asked = FOOT; p.rest(); CHECK(!p.is[10]); p.hold(CIR, 90); CHECK(p.is[10]); p.rest(); CHECK(!p.is[10]); } // the same with CROUCH: HOLD
        { Pad p; p.step_ms = ms; p.put(CIR, { 10, 11 }); p.use = true; p.hold(CIR, 60); p.asked = GUN; p.use = false; p.hold(CIR, 900); CHECK(p.hits[6] == 1 && !p.low); p.rest(); } // the press that got one on does not get one off
        { Pad p; p.step_ms = ms; p.put(L1, { 6, 14 }); p.put(CIR, { 10, 11 }); p.put(R2, { 0, 1 }); p.put(R1, { 8 }); p.put(R3, { 16, 17 }); p.use = true; p.tap(L1); CHECK(p.hits[6] == 1); p.asked = VALVE; p.use = false; p.rest(); p.fresh(); // MODERN at a valve
          for (int i = 0; i < 5; i++) { p.hold(L1, 200); CHECK(p.is[20] && !p.is[21]); p.tick(1u << L1 | 1u << R1); CHECK(p.is[20] && p.is[21]); p.rest(); } CHECK(!p.hits[6] && !p.low); p.hold(CIR, 50); CHECK(p.hits[6] == 1); p.asked = FOOT; p.hold(CIR, 200); p.rest(); CHECK(!p.low && p.hits[6] == 1);
          p.use = true; p.hold(L1, 60); p.asked = VALVE; p.hold(L1, 300); CHECK(p.is[20]); } // L1 held on from the press that took hold
        { Pad p; p.step_ms = ms; p.asked = VALVE; p.rest(); p.hold(CIR, 40); CHECK(p.hits[6] == 1); p.rest(); p.hold(L1, 40); CHECK(p.hits[6] == 1 && p.is[20]); } // the game's own buttons at a valve
        { Pad p; p.step_ms = ms; p.put(SQU, { 10, 11 }); p.weapon = true; p.tap(SQU, 120); CHECK(p.low && p.hits[7] < 100); p.fresh(); p.hold(SQU, 500); p.rest(); CHECK(p.low && p.hits[7] >= 100); p.weapon = false; p.tick(1u << SQU); CHECK(!p.low); p.rest(); } // reload, pick up and crouch
        { Pad p; p.step_ms = ms; p.put(SQU, { 5, 6 }); p.weapon = p.use = true; p.tap(SQU, 120); CHECK(p.hits[6] == 1 && !p.hits[5]); p.fresh(); p.hold(SQU, 500); p.rest(); CHECK(!p.hits[6] && !p.hits[5] && p.hits[7] >= 100); p.use = false; p.fresh(); p.tap(SQU, 120); CHECK(p.hits[5] == 1 && !p.hits[6]); p.weapon = false; p.fresh(); p.tap(SQU); CHECK(p.hits[5] == 1); }
        { Pad p; p.step_ms = ms; p.put(L1, { 6 }); p.put(L1, { 10 }); p.asked = GUN; p.rest(); p.hold(L1, 900); CHECK(!p.hits[6]); p.rest(); p.hold(CIR, 50); CHECK(p.hits[6] == 1); } // shared with the gun's second trigger: circle
        { Pad p; p.step_ms = ms; p.asked = TANK; p.put(R3, { 30 }); p.rest(); p.tap(R3); CHECK(p.hits[31] == 1 && !p.hits[30]); p.hold(R3, 600); CHECK(p.hits[30] == 1 && p.hits[31] == 2); p.rest(); p.put(L1, { 30 }); p.rest(); p.hold(L1, 900); CHECK(p.hits[30] == 1); p.rest(); p.hold(CIR, 40); CHECK(p.hits[30] == 2); }
        { Pad p; p.step_ms = ms; p.asked = EXO; p.put(CRO, { 30 }); p.rest(); p.tap(CRO); CHECK(p.hits[40] == 1 && !p.hits[30]); p.hold(CRO, 600); CHECK(p.hits[30] == 1); }
        for (bool toggle : { false, true }) for (Set where : { VALVE, TANK }) { Pad p; p.step_ms = ms; p.toggle = toggle; p.put(CIR, { 10, 11 }); p.asked = where; const int f = where == TANK ? 30 : 6; p.rest(); p.hold(CIR, 60); CHECK(p.hits[f] == 1 && !p.low); p.asked = FOOT; for (int i = 0; i < 20; i++) { p.tick(1u << CIR); CHECK(!p.is[10]); } p.rest(); CHECK(!p.is[10]); p.hold(CIR, 60); CHECK(p.is[10]); } // getting out of what has no crouching
    }
    for (int ms : { 8, 16, 33 }) { Pad p; p.step_ms = ms; p.put(SQU, { 6, 14 }); auto reloads = [&](int t) { int n = 0; for (int i = 0; i < t; i += ms) { p.tick(1u << SQU); n += p.v[9] != 0; } p.tick(0); n += p.v[9] == 2; p.rest(); return n; }; // MODERN: use, reload and pick up on square
        CHECK(reloads(100)); p.use = true; p.fresh(); CHECK(!reloads(100) && p.hits[6] == 1); p.weapon = true; p.fresh(); CHECK(!reloads(100) && p.hits[6] == 1 && p.hits[7] < 100); p.fresh(); p.hold(SQU, 500); p.rest(); CHECK(!p.hits[6] && p.hits[7] >= 100); p.use = false; p.fresh(); CHECK(reloads(100) && !p.hits[6]); p.fresh(); p.hold(SQU, 500); p.rest(); CHECK(!p.hits[6] && p.hits[7] >= 100); }
    for (int ms : { 8, 16, 33 }) for (Set where : { VALVE, GUN, AA }) { Pad p; p.step_ms = ms; p.put(SQU, { 6, 14 }); p.put(CIR, { 10, 11 }); p.put(R2, { 0, 1, 43, 37 }); p.put(L2, { 2, 15, 42, 44, 36 }); p.asked = where; p.rest(); p.hold(SQU, 40); CHECK(p.hits[6] == 1); p.asked = FOOT; int again = 0; for (int i = 0; i < 20; i++) { p.tick(1u << SQU); again += p.is[9] || p.is[7]; } CHECK(!again && !p.low); } // MODERN: a short press on square lets go or gets off, and does not reload afterwards
    // the game's own layout, and any other without a button that is shared: never a different answer, whatever is pressed. Crouching held
    std::mt19937 rnd(7); for (int run = 0; run < 400; run++) { Pad p; p.toggle = false; if (run & 1) { std::swap(p.b[2], p.b[13]); std::swap(p.b[10], p.b[8]); p.b[11] = p.b[10]; } const Set where[] = { FOOT, VALVE, GUN, AA, TANK, EXO }; unsigned down = 0;
        for (int i = 0; i < 400; i++) { if (rnd() % 40 == 0) { p.asked = where[rnd() % 6]; p.use = rnd() & 1; p.weapon = rnd() & 1; } if (rnd() % 3 == 0) down ^= 1u << rnd() % 16; const bool was_foot = p.asked == FOOT; p.tick(down); for (int f = 0; f < 55; f++) if (p.asked >> f & 1 && !(was_foot && f == 6)) { const bool same = p.v[f] == (p.b[f] < 0 ? 0 : p.raw[(int)p.b[f]]) || f == 10 || f == 11; CHECK(same || p.s.claim[(int)p.b[f]] == PadShare::USE || p.raw[(int)p.b[f]] == 2); } } }
    printf("shared buttons: %d checks, %d wrong\n", all, bad); return bad != 0;
}
