// SKIRMISH with sixteen bots. The page's own script asks for sixteen when it opens, though its list ends at 15, and the game state takes any number; but the function that keeps the teams filled (2DAAB8, every tick of a match)
// stops at sixteen fighters in all, the player among them, and takes a bot out again when there are more. Everything else is made for the 32 of the online game.
// The two functions that call it (2DB4C0, and 2DB590 for the same object seen as its second base class) are only reached through tables, so ours stand in front. With sixteen bots wanted and room for a seventeenth fighter they do
// the same steps, except that the player is not one of the sixteen. Any other match goes the engine's own way.
#include "runtime.h"
#include "services.h"
#include <cstdlib>
constexpr u32 TICK = 0x2DB4C0, TICK_2 = 0x2DB590, WORLD = 0xEFCF3C, RESOURCES = 0xF2A930, NET = 0xF3B84C, NAME_ISA = 0xBFDD4C, NAME_HGH = 0xBFDD54;
static PPUFunc *tick_orig, *tick_2_orig;
static PPUFunc*& code(u32 f) { return kz_func_table[(f - kz_text_begin) / 4]; }
static bool ok(u32 a) { return a >= 0x10000 && a < 0xE0000000 && !(a & 3); }
static u32 match() { const u32 world = ld32(P(WORLD)), session = ok(world) ? ld32(P(world + 76)) : 0, rules = ok(session) ? ld32(P(session + 60)) : 0; return ok(rules) ? rules : 0; } // +736 most fighters, +748 most bots, +752 the bots' faction: 0 either, 1 ISA, 2 Helghast

static void ticked(PPUContext& ctx, u8* base, u32 self, PPUFunc* orig) {
    const u32 rules = match(); if (!rules || ld32(P(rules + 748)) != 16 || (s32)ld32(P(rules + 736)) < 17) { orig(ctx, base); return; }
    const u64 sp = ctx.r[1], lr = ctx.lr; const u32 frame = (u32)sp - 192; st64(P(frame), sp); ctx.r[1] = frame; // room for what is handed over by its place: +112 and on
    auto call = [&](u32 f, u64 a = 0, u64 b = 0, u64 c = 0, u64 d = 0) { ctx.r[3] = a; ctx.r[4] = b; ctx.r[5] = c; ctx.r[6] = d; code(f)(ctx, base); return (u32)ctx.r[3]; };
    auto method = [&](u32 of, u32 slot) { return call(ld32(P(ld32(P(ld32(P(of)) + slot)))), of); };
    call(0x2DB1D0, self);
    if (ld32(P(ld32(P(ld32(P(ld32(P(WORLD)) + 76)) + 20)) + 8)) == 2) {
        call(0x2DAF58, self);
        if ((s32)method(ld32(P(NET)), 12) >= (s32)ld32(P(self + 44))) { const u32 net = ld32(P(NET)); st16(P(frame + 112), 30); st16(P(frame + 114), 4); const u32 to = call(0x6719C0, net); call(0x67DB20, net, frame + 112, to, 0); }
        call(0x2DAE30, self);
    }
    if (call(0x68E4D8, ld32(P(NET)))) { // this machine runs the match
        u32 side[2]; const u32 names[2] = { NAME_ISA, NAME_HGH }; for (int i = 0; i < 2; i++) { call(0x18708, frame + 112, names[i]); side[i] = call(0x588688, ld32(P(RESOURCES)), frame + 112); call(0x10BC8, frame + 112); }
        const u32 list = call(0x2520B8, ld32(P(WORLD))); int all[2] = {}, bots[2] = {}; // {how many, who}
        auto count = [&] { all[0] = all[1] = bots[0] = bots[1] = 0; for (u32 i = 0, n = ld32(P(list)); i < n; i++) { const u32 who = ld32(P(ld32(P(list + 4)) + i * 4)), of = ok(who) ? ld32(P(who + 100)) : 0; if (!of) continue; const int s = call(0x571DA8, of, side[0]) ? 0 : call(0x571DA8, of, side[1]) ? 1 : -1; if (s >= 0) { all[s]++; bots[s] += P(who + 97)[0] != 0; } } };
        count(); const u32 want = ld32(P(rules + 752)); const bool even = want || std::abs(all[0] - all[1]) <= 1;
        if (bots[0] + bots[1] > 16 || all[0] + all[1] < 16 || !even) call(0x2DAAB8, self);                   // as ever: fills up, or moves one to the smaller side
        else if (bots[0] + bots[1] < 16 && all[0] + all[1] < (int)ld32(P(rules + 736))) call(0x2DA340, self, side[want == 1 ? 0 : want == 2 ? 1 : all[0] <= all[1] ? 0 : 1]); // the sixteenth
#ifndef K2XPC_GUI
        static int was = -1; if (const int now = bots[0] * 1000000 + bots[1] * 10000 + all[0] * 100 + all[1]; now != was) { was = now; kz_log("skirmish: %d and %d bots among %d ISA and %d Helghast", bots[0], bots[1], all[0], all[1]); }
#endif
    }
    ctx.r[1] = sp; ctx.lr = lr;
}
static void tick(PPUContext& ctx, u8* base) { ticked(ctx, base, (u32)ctx.r[3], tick_orig); }
static void tick_2(PPUContext& ctx, u8* base) { ticked(ctx, base, (u32)ctx.r[3] - 4, tick_2_orig); }
void skirmish_init() {
    if (ld32(P(TICK)) != 0xF821FF71 || ld32(P(TICK_2)) != 0xF821FF71 || !code(TICK) || !code(TICK_2)) { kz_log("skirmish: %06X is not what it should be: 15 bots at most", TICK); return; }
    tick_orig = code(TICK); code(TICK) = tick; tick_2_orig = code(TICK_2); code(TICK_2) = tick_2;
}
