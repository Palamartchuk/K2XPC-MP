// sceNpTrophy with local progress. Definitions come from the disc's TROPHY.TRP; what is unlocked is kept as one text line per trophy
// ("<id> <Unix time>") in userdata/dev_hdd0/home/00000001/trophy/<set>.txt. Nothing is sent anywhere.
#include "trophy_store.h"
#include "services.h"
#include "port_settings.h"
#include "port_text.h"
#include <condition_variable>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <mutex>
#include <thread>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

// ---- TROPHY.TRP: big-endian {u32 magic DCA24D00, u32 version, u64 size, u32 entries, u32 entry size, ..}, entries from 0x40: {char name[32], u64 offset, u64 size, u32 flags}
bool TrophyStore::file(const char* name, std::vector<u8>& out) const {
    FILE* f = _wfopen(trp_.c_str(), L"rb"); if (!f) return false; u8 h[64]; bool ok = false;
    if (fread(h, 1, 64, f) == 64 && ld32(h) == 0xDCA24D00) {
        u32 n = ld32(h + 16), es = ld32(h + 20);
        for (u32 i = 0; i < n && es >= 48 && es <= 256 && !ok; i++) {
            u8 e[256]; if (_fseeki64(f, 64 + (s64)i * es, SEEK_SET) || fread(e, 1, es, f) != es) break; if (strncmp((char*)e, name, 32)) continue;
            u64 at = ld64(e + 32), sz = ld64(e + 40); if (sz > 64 << 20) break; out.resize(sz); ok = !_fseeki64(f, (s64)at, SEEK_SET) && fread(out.data(), 1, sz, f) == sz; break;
        }
    }
    fclose(f); return ok;
}
static std::string between(const std::string& s, const std::string& a, const std::string& b) { size_t i = s.find(a); if (i == s.npos) return ""; i += a.size(); size_t e = s.find(b, i); return e == s.npos ? "" : s.substr(i, e - i); }
static std::string unescape(std::string s) { static const char* m[][2] = { {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&amp;", "&"} }; for (auto& r : m) for (size_t i; (i = s.find(r[0])) != s.npos;) s.replace(i, strlen(r[0]), r[1]); return s; }
static std::string icon_name(int id) { char n[16]; snprintf(n, sizeof n, "TROP%03d.PNG", id); return n; }

bool TrophyStore::load(const std::filesystem::path& trp, const std::filesystem::path& progress) {
    trp_ = trp; progress_ = progress; t_.clear(); std::vector<u8> d; if (!file("TROPCONF.SFM", d)) return false;
    auto each = [](const std::string& x, auto fn) { for (size_t i = 0; (i = x.find("<trophy id=\"", i)) != x.npos;) { size_t e = x.find("<trophy id=\"", i + 1); std::string s = x.substr(i, e == x.npos ? e : e - i); fn(atoi(s.c_str() + 12), s); i = e == x.npos ? x.size() : e; } };
    each(std::string(d.begin(), d.end()), [&](int id, const std::string& s) { Trophy t; std::string g = between(s, "ttype=\"", "\""); t.grade = g.empty() ? 'B' : g[0]; t.platinum = atoi(between(s, "pid=\"", "\"").c_str()); t.hidden = between(s, "hidden=\"", "\"") == "yes"; t_[id] = t; });
    if (file("TROP.SFM", d)) each(std::string(d.begin(), d.end()), [&](int id, const std::string& s) { if (auto i = t_.find(id); i != t_.end()) { i->second.name = unescape(between(s, "<name>", "</name>")); i->second.detail = unescape(between(s, "<detail>", "</detail>")); } });
    if (read_file(progress_, d)) { std::string s(d.begin(), d.end()); for (size_t i = 0; i < s.size();) { size_t e = std::min(s.find('\n', i), s.size()); int id; long long w; if (sscanf(s.substr(i, e - i).c_str(), "%d %lld", &id, &w) == 2 && t_.count(id) && w > 0) t_[id].when = w; i = e + 1; } }
    return !t_.empty();
}
bool TrophyStore::save() const { std::string s; for (auto& [id, t] : t_) if (t.when) s += std::to_string(id) + " " + std::to_string(t.when) + "\n"; std::error_code ec; std::filesystem::create_directories(progress_.parent_path(), ec); return replace_file(progress_, s.data(), s.size()); }
std::vector<u8> TrophyStore::icon(int id) const { std::vector<u8> d; file(icon_name(id).c_str(), d); return d; }
std::map<int, TrophyStore::Text> TrophyStore::texts(int language) const {
    std::map<int, Text> r; char n[16]; snprintf(n, sizeof n, "TROP_%02d.SFM", language); std::vector<u8> d; if (language == 1 || !file(n, d)) { if (language != 1) return r; for (auto& [id, t] : t_) r[id] = { t.name, t.detail }; return r; } // 1, English, is the set's own TROP.SFM
    const std::string x(d.begin(), d.end()); for (size_t i = 0; (i = x.find("<trophy id=\"", i)) != x.npos;) { size_t e = x.find("<trophy id=\"", i + 1); const std::string s = x.substr(i, e == x.npos ? e : e - i); r[atoi(s.c_str() + 12)] = { unescape(between(s, "<name>", "</name>")), unescape(between(s, "<detail>", "</detail>")) }; i = e == x.npos ? x.size() : e; }
    return r;
}
TrophyStore::Unlock TrophyStore::mark(int id, long long now, int& plat) {
    plat = -1; auto i = t_.find(id); if (i == t_.end()) return Unlock::unknown; Trophy& t = i->second; if (t.grade == 'P') return Unlock::is_platinum; if (t.when) return Unlock::already;
    t.when = now; auto p = t_.find(t.platinum); bool all = p != t_.end() && !p->second.when; if (all) for (auto& [k, v] : t_) if (v.platinum == p->first && !v.when) all = false;
    if (all) { p->second.when = now; plat = p->first; } return Unlock::ok;
}
TrophyStore::Unlock TrophyStore::unlock(int id, long long now, int& plat) {
    const Unlock r = mark(id, now, plat); if (r != Unlock::ok) return r;
    if (!save()) { t_[id].when = 0; if (plat >= 0) t_[plat].when = 0; plat = -1; return Unlock::not_saved; }
    return r;
}

// ---- sceNpTrophy
enum : u32 { T_ALREADY_INIT = 0x80022901, T_NOT_INIT = 0x80022902, T_NOT_REGISTERED = 0x80022904, T_ARGUMENT = 0x80022906, T_UNKNOWN_CTX = 0x8002290A, T_ABORTED = 0x8002290F, T_ABORT = 0x80022910, T_UNKNOWN_HANDLE = 0x80022911,
    T_PLATINUM = 0x80022914, T_ALREADY = 0x80022915, T_NO_CONF = 0x8002291B, T_UNKNOWN_ID = 0x80022921 };
static std::mutex lock; static bool on; static u32 next_id = 1; struct Ctx { std::string set; bool ready = false; TrophyStore store; }; static std::map<u32, Ctx> ctxs; static std::map<u32, bool> handles; // handle -> aborted
static std::mutex note_lock; static std::deque<TrophyNotice> notes;
static std::condition_variable note_cv;
void notice_online(const char* text) { static u64 last = 0; const u64 t = GetTickCount64(); std::lock_guard g(note_lock); if (last && t - last < 6000) return; last = t; notes.push_back({ -1, 'N', text, "", {} }); note_cv.notify_one(); } // pressed again while it is there: once
bool trophy_wait_notice(TrophyNotice& o, unsigned ms) { std::unique_lock g(note_lock); if (!note_cv.wait_for(g, std::chrono::milliseconds(ms), [] { return !notes.empty(); })) return false; o = std::move(notes.front()); notes.pop_front(); return true; }
bool trophy_take_notice(TrophyNotice& o) { std::lock_guard g(note_lock); if (notes.empty()) return false; o = std::move(notes.front()); notes.pop_front(); return true; }
// Where the sets lie: update 1.29 brings its own (84 trophies with those of the map packs, the disc's has 52), and the console takes that one. The numbers are the same, so progress carries over.
static std::filesystem::path sets() { std::error_code ec; if (fs_updated()) if (auto u = fs_update_root() / "TROPDIR"; std::filesystem::is_directory(u, ec)) return u; return fs_disc_root() / "PS3_GAME/TROPDIR"; }

// ---- completing one costs the game nothing: its thread only marks it. The file, the icon and the notice are the business of a thread of ours.
static constexpr int sony[LANG_COUNT] = { 1, 2, 5, 4, 3, 6, 7, 14, 12, 15, 16, 13, 8, 0, 9, 10 }; // the console's numbers of our languages (port_text.h). The set has no Polish: English then, as on the console
static std::string text_of(const TrophyStore& s, int id, bool detail, int lang = -1) { static std::mutex m; static std::map<int, std::map<int, TrophyStore::Text>> known; std::lock_guard g(m); const int l = lang < 0 ? text_lang() : lang; auto it = known.find(l); if (it == known.end()) it = known.emplace(l, s.texts(sony[l])).first; auto t = it->second.find(id); auto& own = s.all().at(id); if (t == it->second.end() || t->second.name.empty()) return detail ? own.detail : own.name; return detail ? t->second.detail : t->second.name; }
struct Job { TrophyStore store; int id, platinum; }; static std::mutex job_lock; static std::condition_variable job_cv; static std::deque<Job> jobs;
static void keeper() {
    SetThreadDescription(GetCurrentThread(), L"trophies");
    for (;;) {
        Job j; { std::unique_lock g(job_lock); job_cv.wait(g, [] { return !jobs.empty(); }); j = std::move(jobs.front()); jobs.pop_front(); }
        bool saved = false; for (int n = 0; n < 5 && !(saved = j.store.save()); n++) Sleep(200); if (!saved) kz_log("trophy %d: progress could not be written", j.id);
        for (int id : { j.id, j.platinum }) if (id >= 0) { auto& t = j.store.all().at(id); kz_log("trophy %d completed (%c): %s", id, t.grade, t.name.c_str()); TrophyNotice n{ id, t.grade, text_of(j.store, id, false), text_of(j.store, id, true), j.store.icon(id) }; { std::lock_guard g(note_lock); notes.push_back(std::move(n)); if (notes.size() > 100) notes.pop_front(); } note_cv.notify_one(); }
    }
}
static TrophyStore::Unlock complete(TrophyStore& s, int id, int& plat) { // lock is held
    const auto r = s.mark(id, time(nullptr), plat); if (r != TrophyStore::Unlock::ok) return r;
    { std::lock_guard g(job_lock); static const bool started = [] { std::thread(keeper).detach(); return true; }(); (void)started; jobs.push_back({ s, id, plat }); } job_cv.notify_one(); return r;
}
// ---- the page TROPHIES
static TrophyStore* page_store() { // lock is held: the game's own set once it is registered, before that (or without it) the one on the disc
    for (auto& [k, c] : ctxs) if (c.ready) return &c.store;
    static TrophyStore own; static const bool there = [] { std::error_code ec; for (auto& d : std::filesystem::directory_iterator(sets(), ec)) if (own.load(d.path() / "TROPHY.TRP", fs_user_root() / "dev_hdd0/home/00000001/trophy" / (d.path().filename().string() + ".txt"))) return true; return false; }(); return there ? &own : nullptr;
}
static const std::pair<const int, Trophy>* nth(TrophyStore* s, int i) { if (!s || i < 0 || i >= (int)s->all().size()) return nullptr; return &*std::next(s->all().begin(), i); }
int trophy_count() { std::lock_guard g(lock); auto* s = page_store(); return s ? (int)s->all().size() : 0; }
int trophy_done() { std::lock_guard g(lock); int n = 0; if (auto* s = page_store()) for (auto& [k, t] : s->all()) n += t.when != 0; return n; }
bool trophy_complete(int i) { std::lock_guard g(lock); auto* t = nth(page_store(), i); return t && t->second.when; }
bool trophy_line(int i, TrophyLine& o, int lang) { std::lock_guard g(lock); auto* s = page_store(); auto* t = nth(s, i); if (!t) return false; o = { t->first, t->second.grade, t->second.when, text_of(*s, t->first, false, lang), text_of(*s, t->first, true, lang) }; return true; }
std::vector<u8> trophy_icon(int i) { TrophyStore s; int id; { std::lock_guard g(lock); auto* p = page_store(); auto* t = nth(p, i); if (!t) return {}; s = *p; id = t->first; } return s.icon(id); } // read without the lock
void trophy_test_unlock(int id) { std::lock_guard g(lock); int plat; if (auto* s = page_store(); s && port_settings().trophies) kz_log("trophy %d: test, %d", id, (int)complete(*s, id, plat)); else kz_log("trophy %d: left out, TROPHIES is off", id); }


HLE(sceNpTrophyInit) { std::lock_guard g(lock); if (on) RET(T_ALREADY_INIT); on = true; RET(OK); }
HLE(sceNpTrophyTerm) { std::lock_guard g(lock); if (!on) RET(T_NOT_INIT); on = false; ctxs.clear(); handles.clear(); RET(OK); }
HLE(sceNpTrophyCreateContext) { // (context*, {char id[9], zero, u8 number}*, signature*, options). The signature authenticates the set against PSN; locally it has no use.
    std::lock_guard g(lock); if (!on) RET(T_NOT_INIT); u32 c = A32(1); if (!A32(0) || !c) RET(T_ARGUMENT); char s[16]; snprintf(s, sizeof s, "%.9s_%02u", (char*)P(c), ld8(P(c + 10)));
    u32 id = next_id++; ctxs[id].set = s; st32(P(A(0)), id); RET(OK);
}
HLE(sceNpTrophyCreateHandle) { std::lock_guard g(lock); if (!on) RET(T_NOT_INIT); if (!A32(0)) RET(T_ARGUMENT); u32 id = next_id++; handles[id] = false; st32(P(A(0)), id); RET(OK); }
HLE(sceNpTrophyDestroyContext) { std::lock_guard g(lock); RET(!on ? T_NOT_INIT : ctxs.erase(A32(0)) ? OK : T_UNKNOWN_CTX); }
HLE(sceNpTrophyDestroyHandle) { std::lock_guard g(lock); RET(!on ? T_NOT_INIT : handles.erase(A32(0)) ? OK : T_UNKNOWN_HANDLE); }
HLE(sceNpTrophyAbortHandle) { std::lock_guard g(lock); auto i = handles.find(A32(0)); if (i == handles.end()) RET(T_UNKNOWN_HANDLE); i->second = true; RET(OK); } // a later call with this handle stops; calls here take milliseconds
static u32 check(u32 c, u32 h, bool ready) { if (!on) return T_NOT_INIT; auto i = ctxs.find(c); if (i == ctxs.end()) return T_UNKNOWN_CTX; auto k = handles.find(h); if (k == handles.end()) return T_UNKNOWN_HANDLE; if (k->second) return T_ABORT; return ready && !i->second.ready ? T_NOT_REGISTERED : OK; }
HLE(sceNpTrophyRegisterContext) { // (context, handle, status callback(context, status, done, total, argument), argument, options)
    // The console installs the set here and reports 0 not installed / 2 installed, then 4, 5, 6, 7 while working. The set is read straight from the disc, so it is always "installed".
    u32 c = A32(0), h = A32(1), fn = A32(2), arg = A32(3); { std::lock_guard g(lock); if (u32 e = check(c, h, false)) RET(e); }
    if (fn) { GuestFrame f(ctx, 16); if ((s32)guest_fn(ctx, fn, c, 2u, 0u, 0u, arg) < 0) RET(T_ABORTED); }
    std::lock_guard g(lock); Ctx& x = ctxs[c]; if (!x.store.load(sets() / x.set / "TROPHY.TRP", fs_user_root() / "dev_hdd0/home/00000001/trophy" / (x.set + ".txt"))) RET(T_NO_CONF);
    x.ready = true; int n = 0; for (auto& [k, t] : x.store.all()) n += t.when != 0; kz_log("trophies %s: %zu defined, %d unlocked", x.set.c_str(), x.store.all().size(), n); RET(OK);
}
HLE(sceNpTrophyGetTrophyUnlockState) { // (context, handle, u32 flags[4], count*)
    std::lock_guard g(lock); if (u32 e = check(A32(0), A32(1), true)) RET(e); u32 o = A32(2), b[4] = {}; if (!o || !A32(3)) RET(T_ARGUMENT); auto& all = ctxs[A32(0)].store.all();
    for (auto& [id, t] : all) if (t.when && id < 128) b[id >> 5] |= 1u << (id & 31); for (int i = 0; i < 4; i++) st32(P(o + i * 4), b[i]); st32(P(A(3)), (u32)all.size()); RET(OK);
}
HLE(sceNpTrophyUnlockTrophy) { // (context, handle, trophy, platinum*)
    std::lock_guard g(lock); if (u32 e = check(A32(0), A32(1), true)) RET(e); auto& s = ctxs[A32(0)].store; int id = (s32)A32(2), plat = -1;
    if (!port_settings().trophies) { kz_log("trophy %d: left out, TROPHIES is off", id); if (A32(3)) st32(P(A(3)), (u32)-1); RET(OK); } // the player switched them off: not completed, nothing shown
    const auto r = complete(s, id, plat);
    if (r != TrophyStore::Unlock::ok) { kz_log("trophy %d: %s", id, r == TrophyStore::Unlock::already ? "already completed" : "refused"); RET(r == TrophyStore::Unlock::already ? T_ALREADY : r == TrophyStore::Unlock::unknown ? T_UNKNOWN_ID : T_PLATINUM); }
    if (A32(3)) st32(P(A(3)), (u32)plat); RET(OK);
}
