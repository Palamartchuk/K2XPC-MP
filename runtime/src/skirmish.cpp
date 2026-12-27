// SKIRMISH with sixteen bots. The page's own script asks for sixteen when it opens, though its list ends at 15, and the game state takes any number; but the function that keeps the teams filled (2DAAB8, every tick of a match)
// stops at sixteen fighters in all, the player among them, and takes a bot out again when there are more. Everything else is made for the 32 of the online game.
// The two functions that call it (2DB4C0, and 2DB590 for the same object seen as its second base class) are only reached through tables, so ours stand in front. With sixteen bots wanted and room for a seventeenth fighter they do
// the same steps, except that the player is not one of the sixteen. Any other match goes the engine's own way.
//
// The rules of a match (WEAPONS, BADGES, BADGE COMBINATIONS). The engine keeps them for Skirmish too, but asks 7D678 first everywhere: "is this the offline match with bots?" (the kind of network, +20 of the network object, is 5), and
// then nothing is locked by rank and nothing is taken out by the match either. The first is right, the second made the choices on our page do nothing (GitHub issue 114). Those functions call each other directly, so we stand
// around them, where tables lead: the four questions of the character page, a fighter's tick (A3118: it equips him when he enters the field) and the match's tick (the bots get their badge there). While one of these asks,
// the kind of network is another one, and the engine's own code obeys the rules. Not for the player's own equipment: with the rules it would lock weapons by rank as well, so his choice is gone over before he gets it.
#include "runtime.h"
#include "services.h"
#include <cstdlib>
#include <vector>
constexpr u32 GAME = 0x11B0540, BADGES = 0x11F14C0, OFFLINE_BOTS = 5, ONLINE = 4; // GAME: +572 what holds the rules, +576 the player's profile, +592 the network
constexpr u32 FIGHTER = 0xA3118, ASKS[] = { 0xA67700 /* IsWeaponDisabled */, 0xA67624 /* IsAbilityDisabled */, 0xA675E4 /* IsBadgeDisabled */, 0x9E158 /* IsBadgeCombosDisabled */ };
constexpr u32 TICK = 0x2DB4C0, TICK_2 = 0x2DB590, WORLD = 0xEFCF3C, RESOURCES = 0xF2A930, NET = 0xF3B84C, NAME_ISA = 0xBFDD4C, NAME_HGH = 0xBFDD54;
static PPUFunc *tick_orig, *tick_2_orig;
static PPUFunc*& code(u32 f) { return kz_func_table[(f - kz_text_begin) / 4]; }
static bool ok(u32 a) { return a >= 0x10000 && a < 0xE0000000 && !(a & 3); }
static u32 match() { const u32 world = ld32(P(WORLD)), session = ok(world) ? ld32(P(world + 76)) : 0, rules = ok(session) ? ld32(P(session + 60)) : 0; return ok(rules) ? rules : 0; } // +736 most fighters, +748 most bots, +752 the bots' faction: 0 either, 1 ISA, 2 Helghast

struct Calls { // calls functions of the engine; frame + 112 and on is room for what is handed over by its place
    PPUContext& ctx; u8* base; const u64 sp, lr; const u32 frame;
    Calls(PPUContext& c, u8* b) : ctx(c), base(b), sp(c.r[1]), lr(c.lr), frame((u32)c.r[1] - 192) { st64(P(frame), sp); ctx.r[1] = frame; }
    ~Calls() { ctx.r[1] = sp; ctx.lr = lr; }
    u32 operator()(u32 f, u64 a = 0, u64 b = 0, u64 c = 0, u64 d = 0) { ctx.r[3] = a; ctx.r[4] = b; ctx.r[5] = c; ctx.r[6] = d; code(f)(ctx, base); return (u32)ctx.r[3]; }
};
static u32 rules() { const u32 a = ld32(P(GAME + 572)), r = ok(a) ? ld32(P(a + 60)) : 0; return ok(r) ? r : 0; } // +66 a byte for each weapon, +104 badge combinations, +160 + 80 badge + 20 ability a byte for each ability (1, 2)
static u32 network() { const u32 n = ld32(P(GAME + 592)); return ok(n) ? n : 0; }
static bool offline_bots() { const u32 n = network(); return n && ld32(P(n + 20)) == OFFLINE_BOTS && match(); }
struct AsOnline { u32 kind = 0; AsOnline(bool on = true) { if (on && offline_bots()) { kind = network() + 20; st32(P(kind), ONLINE); } } ~AsOnline() { if (kind) st32(P(kind), OFFLINE_BOTS); } };
static bool ability(u32 badge, u32 which) { const u32 r = rules(); return !badge || badge > 6 || !r || P(r + 160 + badge * 80 + which * 20)[0]; }
// The engine's list of what each badge can carry: +12 how many, +16 {.., badge, .., +20 how many, +24 items}; an item's +12 is its place (1 main, 2 support, 3 always there). A weapon's number is its place among all of them, each counted once.
static u32 badge_list(PPUContext& ctx, u8* base) {
    static u32 list; if (list) return list; const PPUContext keep = ctx; Calls call(ctx, base); const u32 name = call.frame + 112;
    st32(P(name), 0xED83EC); st32(P(name + 8), 2); call(0x11A88, name + 4); const u32 l = call(0x44B118, ld32(P(BADGES)), name); call(0x10BC8, name + 4); ctx = keep; return list = ok(l) ? l : 0;
}
struct Armoury { std::vector<u32> all; std::vector<u32> of(u32 list, u32 badge, u32 place) { // the weapons a badge can choose from, and every weapon once, in the engine's order
        std::vector<u32> r; all.clear(); for (u32 i = 0, n = ld32(P(list + 12)); i < n && i < 64; i++) { const u32 e = ld32(P(list + 16)) + i * 32; for (u32 k = 0, m = ld32(P(e + 20)); k < m && k < 64; k++) { const u32 w = ld32(P(ld32(P(e + 24)) + k * 4)); if (!ok(w)) continue;
            bool had = false; for (u32 a : all) had |= a == w; if (!had) all.push_back(w); if (ld32(P(e + 4)) == badge && ld32(P(w + 12)) == place) r.push_back(w); } } return r; }
    bool on(u32 w) const { const u32 r = rules(); for (size_t i = 0; r && i < all.size(); i++) if (all[i] == w) return P(r + 66 + (u32)i)[0] != 0; return true; } };
static bool weapons_out(u32 list) { Armoury a; a.of(list, 0, 0); for (u32 w : a.all) if (!a.on(w)) return true; return false; }

// A fighter enters the field: +180 / +184 are his badges, +188 / +192 the numbers of his two weapons; the player's come from his profile (+364 ..), which gets back what it had.
static PPUFunc* fighter_orig;
static void fighter(PPUContext& ctx, u8* base) {
    const u32 self = (u32)ctx.r[3]; const bool enters = ld32(P(self + 152)) == 1 && ld32(P(self + 268)) == 1 && offline_bots(); const u32 list = enters ? badge_list(ctx, base) : 0;
    if (!list) { fighter_orig(ctx, base); return; }
    if (P(self + 97)[0]) { AsOnline rule(weapons_out(list)); fighter_orig(ctx, base);
#ifndef K2XPC_GUI
        kz_log("skirmish: a bot enters with badges %d %d, weapons %d %d", ld32(P(self + 180)), ld32(P(self + 184)), ld32(P(self + 188)), ld32(P(self + 192)));
#endif
        return; } // a bot: the first weapon of his badge that is left; none: the pistol
    const u32 mine = ld32(P(GAME + 576)) + 364; u32 had[4]; for (u32 i = 0; i < 4; i++) had[i] = ld32(P(mine + i * 4)); u32 got[4] = { had[0], had[1], had[2], had[3] };
    if (!ability(got[0], 1)) got[0] = 0, got[2] = got[3] = 0;
    if (got[1] != got[0] && (!P(rules() + 104)[0] || !ability(got[1], 2) || !got[0])) got[1] = got[0];
    if (!ability(got[1], 2)) got[1] = 0;
    Armoury a; for (u32 i = 0; i < 2; i++) { const auto w = a.of(list, got[0], i + 1); if (w.empty() || got[2 + i] >= w.size() || a.on(w[got[2 + i]])) continue; u32 k = 0; while (k < w.size() && !a.on(w[k])) k++; got[2 + i] = k < w.size() ? k : ~0u; }
    for (u32 i = 0; i < 4; i++) if (got[i] != had[i]) st32(P(mine + i * 4), got[i]);
    fighter_orig(ctx, base);
    for (u32 i = 0; i < 4; i++) if (got[i] != had[i]) st32(P(mine + i * 4), had[i]);
#ifndef K2XPC_GUI
    kz_log("skirmish: the player enters with badges %d %d, weapons %d %d (chosen: %d %d, %d %d)", got[0], got[1], got[2], got[3], had[0], had[1], had[2], had[3]);
#endif
}
// The bots choose among all six badges when they join. One that the match takes out becomes one that is left, each in turn on both sides; with none left they are plain soldiers.
static void bots_badges(PPUContext& ctx, u8* base) {
    if (!offline_bots()) return; std::vector<u32> left; for (u32 b = 1; b <= 6; b++) if (ability(b, 1)) left.push_back(b); if (left.size() == 6) return;
    Calls call(ctx, base); const u32 list = call(0x2520B8, ld32(P(WORLD))); u32 k = 0;
    for (u32 i = 0, n = ld32(P(list)); i < n; i++) { const u32 who = ld32(P(ld32(P(list + 4)) + i * 4)); if (!ok(who) || !P(who + 97)[0]) continue; const u32 b = ld32(P(who + 180)), turn = k++; if (b - 1 >= 6 || ability(b, 1)) continue; const u32 to = left.empty() ? 0 : left[turn / 2 % left.size()]; st32(P(who + 180), to); st32(P(who + 184), to); }
}
static PPUFunc* ask_orig[4]; template <int I> static void ask(PPUContext& ctx, u8* base) { AsOnline rule; ask_orig[I](ctx, base); }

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
static void tick(PPUContext& ctx, u8* base) { ticked(ctx, base, (u32)ctx.r[3], tick_orig); bots_badges(ctx, base); }
static void tick_2(PPUContext& ctx, u8* base) { ticked(ctx, base, (u32)ctx.r[3] - 4, tick_2_orig); bots_badges(ctx, base); }
void skirmish_init() {
    if (ld32(P(TICK)) != 0xF821FF71 || ld32(P(TICK_2)) != 0xF821FF71 || !code(TICK) || !code(TICK_2)) { kz_log("skirmish: %06X is not what it should be: 15 bots at most", TICK); return; }
    if (ld32(P(FIGHTER)) == 0xF821FEC1 && code(FIGHTER)) { fighter_orig = code(FIGHTER); code(FIGHTER) = fighter; PPUFunc* const with[4] = { ask<0>, ask<1>, ask<2>, ask<3> }; for (int i = 0; i < 4; i++) {
#ifndef K2XPC_GUI
        if (getenv("KZ_SKIRMISH_PAGE_FREE")) break; // tests: the page lets one choose anything, the spawn has to sort it out
#endif
        ask_orig[i] = code(ASKS[i]); code(ASKS[i]) = with[i]; } } else kz_log("skirmish: %06X is not what it should be: the match's weapons and badges stay", FIGHTER);
    tick_orig = code(TICK); code(TICK) = tick; tick_2_orig = code(TICK_2); code(TICK_2) = tick_2;
}
