// The page CHEATS. The engine has most of it itself, left over from its makers' tests, and nothing here changes the game's code: functions the game only calls through tables get ours in front.
//  - INFINITE AMMO, INFINITE GRENADES: every tick the engine tells each thing the player carries whether ammunition is without end (253E18, from the profile's +A44, which nothing in the finished game
//    ever sets). It arrives at one function for guns and rocket launchers (19B5B0, a flag on both of the gun's ammunitions: the reserve fills itself up again on reloading) and at another for what is thrown
//    or placed (A9AC14: throwing does not count down). So each gets the answer of its own switch. Only the player's own things are asked, never an enemy's or a comrade's.
//  - GOD MODE: the profile's +54 is 1, "cannot die", also in a vehicle, and what a hit takes is given back in the same tick (cheats_heal), so hits are still seen and felt. (2 is "hits do nothing".) That field is part of what the game saves, so it is taken out of the save again (cheats_clean).
//  - CROSSHAIR ON ELITE: the crosshair of a weapon says itself that it hides on the highest difficulty (HideOnHighDifficulty, +25 of its resource); 29A768 draws it, and meanwhile the resource says no.
//    The game's own DISPLAY CROSSHAIR still turns it off.
//  - None of these does anything online (net_online), whatever the settings say. The settings stay as they are, for the campaign and SKIRMISH.
//  - UNLOCK ALL LEVELS: the menus ask the profile "is everything unlocked" (84040). UNLOCK ELITE DIFFICULTY is the same question asked by the page of the difficulties, which asks us instead (port_menu.cpp).
//    What is played with either of them on is a campaign of its own: its saves go to <name>-CHEATS, which begins as a copy of the player's. When both are off again the player's own campaign is back exactly
//    as it was, with CONTINUE, statistics and completed missions; the other one is kept for the next time. Settings are not part of it: they stay as they are now.
#include "cheats.h"
#include "net.h"
#include "port_settings.h"
#include "runtime.h"
#include "save_store.h"
#include "services.h"
#include <atomic>
#include <bit>
#include <cstring>
#include <fstream>
#include <mutex>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

constexpr u32 PROFILE = 0x11B0540 + 0x240, SAVING = 0xF0AFEC;          // the player profile; what the game's save thread is doing, 0: nothing
constexpr u32 SAVED = 0x24, SAVED_SIZE = 0x5AEC;                       // PROFILE.DAT is this part of the profile
constexpr u32 CAMPAIGN = 0xB98, CAMPAIGN_END = 0x5B0E;                 // of it: finished with .., the missions' history, statistics, the story's marks, where CONTINUE goes on. Before it stand settings and what belongs to the multiplayer game
static bool ok(u32 a) { return a >= 0x10000 && a < 0xE0000000 && !(a & 3); }
static u32 profile() { const u32 p = ld32(P(PROFILE)); return ok(p) ? p : 0; }
static PPUFunc*& code(u32 f) { return kz_func_table[(f - kz_text_begin) / 4]; }
u32 cheats_body;                                                       // tests: the player's soldier (kbm.cpp)
static PPUFunc *guns_orig, *thrown_orig, *crosshair_orig, *unlocked_orig;

static int play(int row) { return net_online() ? 0 : gfx_now(row); }      // a cheat's switch, as it counts in what is played now

static void full(u32 a) { // a gun's ammunition: +118 {.. +C in reserve, +10 in the gun}; its resource +C4: +170 has the larger magazine, +68 {+10 how many fit, +14 with the larger one}
    if (!ok(a)) return; const u32 n = ld32(P(a + 0x118)), r = ld32(P(a + 0xC4)); if (!ok(n) || !ok(r)) return; const u32 m = ld32(P(r + 0x68)); if (!ok(m)) return;
    s32 fit = (s32)ld32(P(m + 0x10)); if (P(r + 0x170)[0] && (s32)ld32(P(m + 0x14)) > 0) fit = (s32)ld32(P(m + 0x14)); if ((s32)ld32(P(n + 0x10)) < fit) st32(P(n + 0x10), (u32)fit);
}
static struct { u32 of, gun, most, in; } kept[16];
static void keep(u32 a) { // on reloading the engine makes the reserve two magazines, or adds what was left in a flamethrower; it stays what it was instead, so that nothing is lost or won by the cheat. What is picked up counts
    static int next; if (!ok(a)) return; const u32 n = ld32(P(a + 0x118)), gun = ld32(P(a + 0xC4)); if (!ok(n)) return; const u32 now = ld32(P(n + 0xC)), in = ld32(P(n + 0x10));
    for (auto& k : kept) if (k.of == n && k.gun == gun) { if ((s32)now < (s32)k.most || (s32)in > (s32)k.in) { if (now != k.most) st32(P(n + 0xC), k.most); } else k.most = now; k.in = in; return; }
    kept[next++ & 15] = { n, gun, now, in };
}
static void guns(PPUContext& ctx, u8* base) {
    const u32 self = (u32)ctx.r[3]; const int how = play(GFX_AMMO); static bool was; if (how) ctx.r[4] = 1; guns_orig(ctx, base); if (!how) { if (was) memset(kept, 0, sizeof kept); was = false; return; } was = true;
    if (how == 2) { full(ld32(P(self + 0x1A4))); full(ld32(P(self + 0x1A8))); }
    keep(ld32(P(self + 0x1A4))); keep(ld32(P(self + 0x1A8)));
}
static void thrown(PPUContext& ctx, u8* base) { if (play(GFX_GRENADES)) ctx.r[4] = 1; thrown_orig(ctx, base); }
static void crosshair(PPUContext& ctx, u8* base) { // (the HUD's crosshair {+8, +C, +10: what it belongs to}, ..)
    u32 hides = 0; const u32 self = (u32)ctx.r[3];
    if (play(GFX_CROSSHAIR) && ld32(P(self + 8)) && ld32(P(self + 12)) && ld32(P(self + 16))) { // the weapon's settings, found as the function itself does
        const u64 r3 = ctx.r[3], r4 = ctx.r[4]; const auto f1 = ctx.f[1], f2 = ctx.f[2]; ctx.r[3] = ld32(P(self + 12)); code(0x6AF698)(ctx, base);
        if (const u32 w = (u32)ctx.r[3]; ok(w)) { const u32 f = ld32(P(ld32(P(ld32(P(w)) + 128)))); code(f)(ctx, base); if (const u32 s = (u32)ctx.r[3]; ok(s) && P(s + 37)[0]) { hides = s; P(s + 37)[0] = 0; } }
        ctx.r[3] = r3; ctx.r[4] = r4; ctx.f[1] = f1; ctx.f[2] = f2;
    }
    crosshair_orig(ctx, base); if (hides) P(hides + 37)[0] = 1;
}
static void unlocked(PPUContext& ctx, u8* base) { cheats_menu(); unlocked_orig(ctx, base); if (gfx_now(GFX_LEVELS)) ctx.r[3] = 1; }

void cheats_init() {
    struct Mine { u32 at, first; PPUFunc* f, ** orig; }; static const Mine all[] = { { 0x19B5B0, 0x80A301A4, guns, &guns_orig }, { 0xA9AC14, 0x98830188, thrown, &thrown_orig }, { 0x29A768, 0xF821FF01, crosshair, &crosshair_orig }, { 0x84040, 0x88635B1C, unlocked, &unlocked_orig } };
    for (auto& m : all) if (ld32(P(m.at)) != m.first || !code(m.at)) kz_log("cheats: %06X is not what it should be (%08X)", m.at, ld32(P(m.at))); else { *m.orig = code(m.at); code(m.at) = m.f; }
}
#ifndef K2XPC_GUI // not in the package's exe
static bool there(u32 a) { MEMORY_BASIC_INFORMATION m; return ok(a) && VirtualQuery(P(a), &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)); }
void cheats_ride(u32 self) { // tests: what the object that steers a vehicle points at and has a health: +E0 {+C resource {+10 most}, +18 now}
    static const bool log = getenv("KZ_CHEAT_LOG") != nullptr; static u64 at; if (!log || GetTickCount64() - at < 500) return; at = GetTickCount64(); std::string s; char b[80];
    for (u32 o = 0; o < 0x60; o += 4) { const u32 v = there(self + o) ? ld32(P(self + o)) : 0; if (!there(v) || !there(v + 0xE0) || v == cheats_body) continue; const u32 h = ld32(P(v + 0xE0)); if (!there(h) || !there(h + 0x18) || !there(ld32(P(h + 0xC)) + 0x10)) continue;
        const float most = std::bit_cast<float>(ld32(P(ld32(P(h + 0xC)) + 0x10))), now = std::bit_cast<float>(ld32(P(h + 0x18))); if (most > 0 && most < 1e6f && now >= 0 && now <= most) { snprintf(b, 80, " +%X class %X %.1f of %.1f", o, ld32(P(v)), now, most); s += b; } }
    kz_log("cheats: riding:%s", s.c_str());
}
// Tests only, KZ_CHEAT_LOG=1: twice a second the player's health and what the soldier carries (guns: in the gun/in reserve; what is thrown: how many)
static void tell() {
    static const bool on = getenv("KZ_CHEAT_LOG") != nullptr; static u64 at; const u64 t = GetTickCount64(); if (!on || t - at < 500) return; at = t; const u32 game = ld32(P(0xEFCF3C)); if (!ok(game)) return;
    const u32 mode = ld32(P(game + 0x4C)); std::string s; if (!ok(mode)) return; const u32 body = cheats_body; if (!ok(body)) return; const u32 h = ld32(P(body + 0xE0)); if (!ok(h)) return; char b[96];
    const u32 g = ld32(P(mode + 0x3C)); snprintf(b, 96, "health %.1f difficulty %d state %X:", std::bit_cast<float>(ld32(P(h + 0x18))), ok(g) ? (int)ld32(P(g + 8)) : -1, ld32(P(body + 0x5C4))); s = b;
    const u32 n = ld32(P(body + 1008)), list = ld32(P(body + 1012)); for (u32 i = 0; i < n && i < 16 && ok(list); i++) { const u32 it = ld32(P(list + i * 4)); if (!ok(it)) continue; const u32 f = ld32(P(ld32(P(ld32(P(it)) + 536))));
        if (f == 0x19B5B0) { const u32 a = ld32(P(it + 0x1A4)), m = ok(a) ? ld32(P(a + 0x118)) : 0; if (ok(m)) { snprintf(b, 96, " gun %X %d/%d", ld32(P(it + 0xC4)) & 0xFFFFFF, (int)ld32(P(m + 0x10)), (int)ld32(P(m + 0xC))); s += b; } }
        else if (f == 0xA9AC14) { snprintf(b, 96, " thrown %X %d", ld32(P(it + 0xC4)) & 0xFFFFFF, (int)ld32(P(it + 0x17C))); s += b; } else { snprintf(b, 96, " other %X", ld32(P(it)) & 0xFFFFFF); s += b; } }
    kz_log("cheats: %s", s.c_str());
}
#else
static void tell() {}
#endif
static bool lost;                                                      // GOD MODE: falling and falling: who has left the level has to die to get back to the checkpoint
static void god(bool on) {
    static bool ours; if (!on && !ours) return; const u32 p = profile(); if (!p) return;
    st32(P(p + 0x54), on); ours = on;
}
void cheats_play() {
    tell(); god(play(GFX_GOD) && !lost);
}
void cheats_online() { god(false); }
void cheats_heal(u32 body) {
    static u32 whose; static float z0, z; static u64 since; const u64 t = GetTickCount64(); const float h0 = std::bit_cast<float>(ld32(P(body + 0xB8))); // the height, metres
    if (body != whose || !(h0 < z)) { whose = body; z0 = h0; since = t; if (lost) kz_log("cheats: no longer falling"); lost = false; } else if (!lost && t - since > 3000 && z0 - h0 > 40) { lost = true; kz_log("cheats: %.0f m down, god mode is off until the next life", z0 - h0); }
    z = h0; if (lost || !play(GFX_GOD)) return; const u32 h = ok(body) ? ld32(P(body + 0xE0)) : 0, r = ok(h) ? ld32(P(h + 0xC)) : 0; if (!ok(r)) return; // what is left of it: +18 now; resource +10 at most
    const u32 most = ld32(P(r + 0x10)); if (ld32(P(h + 0x18)) == most) return; if (static const bool log = getenv("KZ_CHEAT_LOG") != nullptr; log) kz_log("cheats: hit, %.1f left of %.1f", std::bit_cast<float>(ld32(P(h + 0x18))), std::bit_cast<float>(most)); st32(P(h + 0x18), most);
}
bool cheats_clean(const std::string& file, unsigned at, const unsigned char* d, unsigned size, std::vector<unsigned char>& out) {
    constexpr unsigned god = 0x54 - SAVED; if (file != "PROFILE.DAT" || at > god || at + size < god + 4 || ld32(const_cast<u8*>(d) + god - at) != 1) return false; // only what cheats_play puts there
    out.assign(d, d + size); memset(&out[god - at], 0, 4); return true;
}

// ---- the two campaigns
static bool wanted() { return gfx_now(GFX_LEVELS) || gfx_now(GFX_ELITE); }
static std::atomic<int> campaign{ -1 };                                // 1: the one with unlocked missions, 0: the player's own, -1: not settled yet
static int current() { if (campaign < 0) campaign = wanted(); return campaign; }
bool cheats_elite() { cheats_menu(); const u32 p = profile(); return gfx_now(GFX_ELITE) || (p && P(p + 0x5B1C)[0]); }
std::string cheats_save_dir(SaveStore& store, const std::string& name) {
    if (!current()) return name; const std::string other = name + "-CHEATS"; if (!SaveStore::valid_dir(other)) return name;
    static std::mutex m; std::lock_guard g(m); store.recover(name); store.recover(other); if (store.exists(other) || !store.exists(name)) return other;
    namespace fs = std::filesystem; const fs::path to = store.dir(other), half = store.dir(other + ".tmp"); std::error_code e; fs::remove_all(half, e); fs::copy(store.dir(name), half, fs::copy_options::recursive, e); if (!e) fs::rename(half, to, e); // recover() clears a half made one away
    if (e) kz_log("cheats: the campaign cannot be copied to %s: %s", to.string().c_str(), e.message().c_str()); else kz_log("cheats: %s begins as a copy of %s", other.c_str(), name.c_str()); return other;
}
static SaveStore* saves; static std::string save_name;                 // what the game saved or loaded last: its one save
static std::vector<u8> fresh;                                          // the campaign nobody has begun: how the profile is before the first save is read
void cheats_saves(SaveStore& s, const std::string& name) { saves = &s; save_name = name; if (const u32 p = profile(); p && fresh.empty()) fresh.assign(P(p + CAMPAIGN), P(p + CAMPAIGN_END + 1)); }
bool cheats_menu() {
    static std::atomic<int> levels{ -1 }; const int now = gfx_now(GFX_LEVELS); bool news = levels.exchange(now) != now; const int want = wanted();
    static int failed = -1; if (want == current()) { failed = -1; return news; } const u32 p = profile(); if (!p || !saves || ld32(P(SAVING)) || ld32(P(p + 0xC)) == 2 || P(p + 0x1C)[0]) return news; // the game is saving: at one of the next updates
    if (failed == want) return news;
    campaign = want; const std::string dir = cheats_save_dir(*saves, save_name); std::vector<u8> d; const u8* from; u8 none;
    if (!saves->exists(dir) && !fresh.empty()) { from = fresh.data(); none = fresh.back(); } // cheats from the very first start on: the player's own campaign is still to be begun
    else {
        std::ifstream f(saves->dir(dir) / "PROFILE.DAT", std::ios::binary); d.assign(std::istreambuf_iterator<char>(f), {});
        if (d.size() != SAVED_SIZE || memcmp(d.data(), P(p + SAVED), 4)) { kz_log("cheats: %s has no profile that fits (%zu bytes); the other campaign stays", dir.c_str(), d.size()); campaign = !want; failed = want; return news; }
        from = &d[CAMPAIGN - SAVED]; none = d[CAMPAIGN_END - SAVED];
    }
    memcpy(P(p + CAMPAIGN), from, CAMPAIGN_END - CAMPAIGN); u8& flags = P(p + CAMPAIGN_END)[0]; flags = (u8)((flags & ~1) | (none & 1)); // bit 0: nothing to continue; bit 1 is a setting
    st32(P(p + 0x20), 0); P(p + 0x1D)[0] = 1; P(p + 0x1C)[0] = 1;       // "is there a game to continue" is to be looked up again; and the game saves, so that the settings are the same in both
    kz_log("cheats: the campaign in %s", dir.c_str()); return true;
}
