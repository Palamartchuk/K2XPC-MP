// CUSTOM CONTROLS: one button with several actions (pad_map.h). The engine asks for every action by itself, so one press would do all of them. Here each press is given to what the player means by it:
//   - something to use is in reach (its prompt is on the screen): the press uses it and does nothing else, until the button is let go;
//   - a weapon to pick up is in reach: holding picks it up, as ever, and a short press does the button's other actions when it is let go;
//   - at a mounted gun or in a vehicle, with the button that gets one out also on something else: a press does the other thing at once, holding it for HOLD_MS gets one out. Crouching there goes down and up again by presses;
//   - if that other thing is one that is held (a trigger, the grips of a valve or a charge), another button gets one out: circle, or the first after it that does nothing there.
// Everything else is as with separate buttons. No engine and no game in here: tests/pad/test_share.cpp.
#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>
struct PadShare {
    static constexpr int FNS = 55, BUTTONS = 16; static constexpr uint64_t HOLD_MS = 450; static constexpr uint64_t PICK_MS = 300; bool took[BUTTONS]{}; /* held long enough to pick a weapon up: letting go does nothing more */ using Set = uint64_t; // a set of functions
    static constexpr Set of(std::initializer_list<int> l) { Set s = 0; for (int f : l) s |= 1ull << f; return s; }
    enum : signed char { NOBODY, USE, WAIT, HOLD, GONE };                                         // who has the press
    struct In { const uint32_t* raw; const signed char* button; Set asked; bool foot, near_use, near_weapon, picked, crouch_toggles, sprint_toggles; uint64_t now; }; // raw: the engine's word for each button, 3 pressed, 1 held, 2 let go, 4 ignored; asked: the functions it asked for since the last tick
    bool own[FNS]{}; uint32_t val[FNS]{};                                                         // what to answer in place of the button
    bool duck = false, crouch_press = false, stand = false, ride = false;                         // duck: crouching goes by presses now; stand: whatever was toggled is over
    signed char claim[BUTTONS]{}; uint64_t since[BUTTONS]{}; Set after = 0;

    void clear() { *this = {}; }

    void tick(const In& in) {
        constexpr Set LEAVE_USE = of({ 6, 14 }), GRIPS = of({ 20, 21 }), DRIVING = of({ 25, 26, 27, 28, 29, 33, 34, 35 }), THERE = of({ 0, 1, 2, 10, 11, 19, 20, 21, 23, 24, 31, 32, 36, 37, 38, 40, 41, 42, 43, 44, 45 }), /* what means something at a gun, a valve or in a vehicle: reloading is asked for there too and does nothing */ HELD = GRIPS | of({ 0, 1, 23, 24, 32, 36, 37, 42, 43, 44 });
        const Set TAPS = of({ 3, 5, 6, 13, 15, 16, 17, 19, 50, 52, 53, 54 }) | (in.crouch_toggles ? of({ 10, 11 }) : 0) | (in.sprint_toggles ? of({ 4 }) : 0);
        memset(own, 0, sizeof own); crouch_press = stand = false;
        auto on = [&](int b) { Set s = 0; for (int f = 0; f < FNS; f++) if (in.button[f] == b) s |= 1ull << f; return s; };
        auto say = [&](Set s, uint32_t v) { for (int f = 0; f < FNS; f++) if (s >> f & 1) { own[f] = true; val[f] = v; } };
        const bool rides = !in.foot && in.asked & of({ 20, 23, 36, 42, 44 }); if (in.foot || rides) { stand = rides != ride; ride = rides; }
        const int leave = in.asked >> 30 & 1 ? 30 : 6, out = in.button[leave]; const Set others = rides && out >= 0 ? on(out) & in.asked & THERE : 0;
        int alt = -1; if (others & HELD) for (int b : { 1, 2, 0, 3, 12, 14, 15, 13, 10, 11 }) if (alt < 0 && !(on(b) & in.asked & THERE)) alt = b;
        duck = ride && in.button[10] >= 0 && in.button[10] == in.button[6] && !(others & HELD);
        for (int b = 0; b < BUTTONS; b++) if (in.raw[b] == 3) {
            const Set mine = on(b); claim[b] = NOBODY; since[b] = in.now; took[b] = false;
            if (in.foot) claim[b] = in.near_weapon && mine >> 7 & 1 && mine & TAPS ? WAIT : in.near_use && mine >> 6 & 1 ? USE : NOBODY;
            else if (rides) claim[b] = b == alt ? GONE : b != out || alt >= 0 ? NOBODY : others ? HOLD : USE;
        }
        if (in.button[10] >= 0) { const int b = in.button[10]; crouch_press = in.raw[b] == 3 && (in.foot || in.asked >> 10 & 1) && (claim[b] == NOBODY || claim[b] == HOLD); }
        if (alt >= 0) say(1ull << leave, in.raw[alt]);
        for (int b = 0; b < BUTTONS; b++) { const Set mine = on(b); const bool down = in.raw[b] & 1;
            if (claim[b] == USE) say(mine & ~(LEAVE_USE | GRIPS | DRIVING | 1ull << 30), 0);
            else if (claim[b] == GONE) say(mine, 0);
            else if (claim[b] == HOLD) { say(1ull << leave, 0); if (down && in.now - since[b] >= HOLD_MS) { say(1ull << leave, 3); claim[b] = GONE; stand = true; } }
            else if (claim[b] == WAIT) { took[b] |= in.picked || in.now - since[b] >= PICK_MS; say(took[b] ? mine & ~(1ull << 7) : mine & TAPS, 0); if (in.near_use && mine >> 6 & 1) say(mine & of({ 9 }), 0); /* using is no reloading */ if (in.raw[b] == 2 && !took[b]) { const Set now = in.near_use && mine >> 6 & 1 ? LEAVE_USE & mine : mine & TAPS & ~LEAVE_USE; say(now, 3); after = now; crouch_press |= now >> 10 & 1; if (!down) claim[b] = NOBODY; continue; } }
            if (!down) claim[b] = NOBODY; }
        if (after) { bool fresh = false; for (int f = 0; f < FNS; f++) fresh |= after >> f & 1 && own[f] && val[f] == 3; if (!fresh) { say(after, 2); after = 0; } }
    }
};
