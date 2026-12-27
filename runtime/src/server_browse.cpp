#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "server_browse.h"
#include "json.h"
#include "runtime.h"
#include "tunnel.h"
#include "updater.h"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <atomic>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
constexpr const wchar_t* kPublic = L"https://raw.githubusercontent.com/Palamartchuk/K2XPC-MP/main/online/server.txt"; // nobody's address is in the program
static std::vector<PublicLink> links_in(const std::string& t) {
    std::vector<PublicLink> r; for (size_t at = 0; at < t.size() && r.size() < kPublicMax;) { const size_t end = std::min(t.find('\n', at), t.size()); const std::string line = t.substr(at, end - at);
        if (PublicLink l; t[at] != '#' && invite_link_find(line, l) && l.code.empty() && std::none_of(r.begin(), r.end(), [&](auto& o) { return o.tunnel == l.tunnel; })) { std::istringstream words(line); for (std::string w; words >> w;) l.main |= w == "main"; /* words behind the link, in any order; who does not know one leaves it out */ r.push_back(l); } at = end + 1; } return r; }
std::vector<PublicLink> public_links(const fs::path& folder) { // KZ_ONLINE_PUBLIC: another place for it, a file or an https address; a launcher in a test asks nobody without it
    const wchar_t* e = _wgetenv(L"KZ_ONLINE_PUBLIC"); if (!e && getenv("KZ_LAUNCHER_SHOTS")) return {}; const std::wstring from = e ? e : kPublic; const fs::path kept = folder / "servers_public.txt"; std::string t, was; const bool had = files_json::slurp(kept, was, 16384) == files_json::Got::yes;
    if (from.starts_with(L"https://")) https_text(from, t, 16384); else { std::ifstream i(from, std::ios::binary); t.assign(std::istreambuf_iterator<char>(i), {}); t.resize(std::min<size_t>(t.size(), 16384)); }
    std::vector<PublicLink> r = links_in(t); if (t.empty()) return had ? links_in(was) : r; if (!had || was != t) files_json::replace(kept, t); return r; // an empty list is an answer too: there is no public server now
}

static uint32_t field_of(const OpenMatch& m, uint32_t f, bool& known) {
    known = true; switch (f) { case 1: return m.players; case 2: return m.least; case 3: return m.most; case 4: return m.level; case 5: return m.skill; case 6: return m.rules; } if (f >= 7 && f <= 14) return m.field[f - 7]; known = false; return 0; }
bool match_fits(const OpenMatch& m, const std::vector<MatchFilter>& all) { // (field & mask) how value, in the game's own numbers (0x269C58), which it changes into those of the server later
    for (const MatchFilter& f : all) { bool known; const int64_t a = (int32_t)(field_of(m, f.field, known) & f.mask), b = (int32_t)f.value; if (!known) return false; const bool ok = f.how == 1 ? a < b : f.how == 2 ? a <= b : f.how == 3 ? a > b : f.how == 4 ? a >= b : f.how == 5 ? a == b : f.how == 6 && a != b; if (!ok) return false; } return true; }
bool match_state_ok(const std::string& s) { const size_t n = std::min(s.find('='), s.size()); return !s.empty() && s.size() < 256 && s.size() % 4 == 0 && s.size() - n <= 2 && s.find_first_not_of('=', n) == s.npos && s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") >= n; }

// ---- the servers. A public one is known by its link until it has said who it is
namespace {
struct Server { ServerSeen s; InviteLink link; bool busy = false, pub = false; ULONGLONG at = 0; };
std::mutex lock; std::vector<std::shared_ptr<Server>> all; std::string own_key; std::vector<std::string> hidden, mains; /* the ways (way_of) of the servers left out, and of the project's own */ fs::path keep; bool with_public = false, reading = false; ULONGLONG read_at = 0; std::atomic<int> news{ 0 }; std::string wait_id;
}
static bool same_way(const ServerEntry& a, const ServerEntry& b) { return a.address == b.address && a.tunnel == b.tunnel; }
static const std::string& way_of(const Server& v) { return !v.link.tunnel.empty() ? v.link.tunnel : !v.s.e.tunnel.empty() ? v.s.e.tunnel : v.s.e.id; } // what stays the same of a server, also when it moves or takes another name, and is known before it has said who it is: its key
static bool one_of(const std::vector<std::string>& l, const std::string& s) { return std::find(l.begin(), l.end(), s) != l.end(); }
static fs::path hidden_file() { return keep / "servers_hidden.txt"; }
static void read_hidden() { hidden.clear(); std::string t; if (files_json::slurp(hidden_file(), t, 16384) != files_json::Got::yes) return; std::istringstream in(t); for (std::string l; std::getline(in, l);) { while (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty()) hidden.push_back(l); } } // under the lock
static void likely(ServerInfo& i) { if (i.players > 4096) i.players = -1; if (i.matches > 2048) i.matches = -1; } // the numbers are only what the server says
static void ask(std::shared_ptr<Server> v) { // on a thread of its own
    ServerSeen s; InviteLink link; std::string key, wait; { std::lock_guard g(lock); s = v->s; link = v->link; key = own_key; wait = wait_id; }
    s.wrong.clear(); s.matches.clear(); s.listed = false; const bool first = s.e.id.empty();
    if (first) { // which server is it? Only the one with the link's key gets an answer through
        ServerInfo i; s.wrong = server_look(link.address, s.e, i, tunnel_route(link.address, link.tunnel)); if (s.wrong.empty() && (s.e.tunnel != link.tunnel || !s.e.open)) { s.wrong = "This is not a public server."; s.e = {}; }
    }
    if (s.wrong.empty()) { // where only invited players see the matches, this player's key is the way to them; everywhere else a server is asked without saying who asks
        const bool sealed = !s.e.tunnel.empty(), invited = s.own && !s.e.open && sealed && !key.empty(); s.wrong = server_matches(s.e, s.info, s.matches, s.listed, !sealed ? ServerRoute() : invited ? tunnel_player_route(s.e.address, s.e.tunnel, key, s.e.id) : tunnel_route(s.e.address, s.e.tunnel));
        if (!s.wrong.empty() && invited) s.wrong = server_matches(s.e, s.info, s.matches, s.listed, tunnel_route(s.e.address, s.e.tunnel)); // no longer on its list: it is still there
        if (!s.wrong.empty()) s.info = {}; else { likely(s.info); s.delay = sealed ? tunnel_delay(s.e.address, s.e.tunnel) : -1; if (!s.info.name.empty() && files_json::shown_name(s.info.name)) s.e.name = s.info.name; s.e.open = s.info.open;
            if (ServerInfo w; !wait.empty() && !s.here && !s.hidden && server_wait(s.e, wait, w, sealed ? tunnel_route(s.e.address, s.e.tunnel) : ServerRoute()).empty()) s.info.waiting = w.waiting; }
    }
    std::lock_guard g(lock); v->busy = false; v->at = GetTickCount64(); s.asked = true; const bool changed = !same_way(v->s.e, s.e) && !first; if (changed) return; // it was given another address meanwhile
    if (s.wrong != v->s.wrong || !v->s.asked) kz_log("servers: %s: %s", s.e.name.empty() ? "a public one" : s.e.name.c_str(), s.wrong.empty() ? (std::to_string(s.info.players) + " online, " + std::to_string(s.info.matches) + " matches").c_str() : s.wrong.c_str()); s.own = v->s.own; s.here = v->s.here; v->s = s;
    if (first && !s.e.id.empty()) for (auto& o : all) if (o != v && o->s.e.id == s.e.id) { // the player has it already: its new address, if it moved
        if (!o->s.here && !same_way(o->s.e, s.e) && (!o->s.asked || !o->s.wrong.empty())) { const bool own = o->s.own; o->s = s; o->s.own = own; o->at = v->at; } o->pub = true; std::erase(all, v); break; }
    news++; }
static void ask_now(const std::shared_ptr<Server>& v) { if (v->busy || (v->s.asked && one_of(hidden, way_of(*v)))) return; /* a hidden one says once what it is called */ v->busy = true; std::thread([v] { ask(v); }).detach(); } // under the lock
static void read_public() { // under the lock
    if (!with_public || reading || (read_at && GetTickCount64() - read_at < 600000)) return; reading = true; std::thread([folder = keep] {
        const std::vector<PublicLink> l = public_links(folder); std::lock_guard g(lock); reading = false; read_at = GetTickCount64() - (l.empty() ? 570000 : 0); news++; mains.clear(); for (auto& k : l) if (k.main) mains.push_back(k.tunnel); if (l.empty()) return; // none: again in half a minute
        auto listed = [&](const Server& v) { return std::any_of(l.begin(), l.end(), [&](auto& k) { return k.tunnel == v.link.tunnel && k.address == v.link.address; }); }; std::erase_if(all, [&](auto& v) { return !v->s.own && !v->s.here && !listed(*v); });
        for (const PublicLink& k : l) { if (std::any_of(all.begin(), all.end(), [&](auto& v) { return v->link == (const InviteLink&)k || (v->s.e.tunnel == k.tunnel && v->s.e.address == k.address); })) continue; auto v = std::make_shared<Server>(); v->link = k; v->pub = true; all.push_back(v); ask_now(v); } }).detach(); }
void browse_start(const std::vector<ServerSeen>& known, const std::string& key, const fs::path& folder, bool ask_public) {
    std::lock_guard g(lock); own_key = key; keep = folder; read_hidden(); if (ask_public && !with_public) read_at = 0; with_public = ask_public; std::vector<std::shared_ptr<Server>> r;
    for (const ServerSeen& k : known) { if (k.e.id.empty() || std::any_of(r.begin(), r.end(), [&](auto& v) { return v->s.e.id == k.e.id; })) continue; auto was = std::find_if(all.begin(), all.end(), [&](auto& v) { return v->s.e.id == k.e.id; });
        std::shared_ptr<Server> v = was != all.end() && same_way((*was)->s.e, k.e) ? *was : std::make_shared<Server>(); if (v->s.e.id.empty()) v->s = k; v->s.here = k.here; v->s.own = k.own; r.push_back(v); }
    for (auto& v : all) if (v->pub && ask_public && std::none_of(r.begin(), r.end(), [&](auto& o) { return o == v || (!v->s.e.id.empty() && o->s.e.id == v->s.e.id); })) { v->s.own = v->s.here = false; r.push_back(v); }
    all.swap(r); news++; read_public(); for (auto& v : all) if (!v->at) ask_now(v); }
void browse_ask(unsigned older) { std::lock_guard g(lock); read_public(); for (auto& v : all) if (!v->at || GetTickCount64() - v->at >= older) ask_now(v); }
std::vector<ServerSeen> browse_seen() {
    std::lock_guard g(lock); std::vector<ServerSeen> r; for (auto& v : all) if (!v->s.e.id.empty()) { r.push_back(v->s); auto& s = r.back(); s.name = s.e.name; s.main = !s.e.tunnel.empty() && one_of(mains, s.e.tunnel); s.hidden = !s.here && one_of(hidden, way_of(*v)); }
    for (auto& s : r) if (!s.main) for (auto& o : r) { if (&o == &s) { if (std::any_of(&s + 1, r.data() + r.size(), [&](auto& m) { return m.main && files_json::lower(m.e.name) == files_json::lower(s.e.name); })) s.name += " #" + s.e.id.substr(0, 4); break; } if (files_json::lower(o.e.name) == files_json::lower(s.e.name)) { s.name += " #" + s.e.id.substr(0, 4); break; } } // the main one and the first keep the bare name
    return r; }
void browse_hide(const ServerEntry& e, bool hide) {
    std::lock_guard g(lock); const std::string way = e.tunnel.empty() ? e.id : e.tunnel; if (way.empty() || keep.empty() || one_of(hidden, way) == hide) return; std::erase(hidden, way); if (hide) hidden.push_back(way); if (hidden.size() > 200) hidden.erase(hidden.begin());
    std::string t; for (auto& h : hidden) t += h + "\n"; files_json::replace(hidden_file(), t); news++; if (!hide) for (auto& v : all) if (way_of(*v) == way) ask_now(v); }
bool browse_before(const ServerSeen& a, const ServerSeen& b) {
    auto place = [](const ServerSeen& s) { return s.hidden ? 3 : !s.asked ? 1 : s.up() ? 0 : 2; }; auto away = [](const ServerSeen& s) { return s.delay < 0 ? s.here ? 0 : 9999 : s.delay / 10; }; // ten milliseconds more or less are none
    if (place(a) != place(b)) return place(a) < place(b); if (place(a)) return false; if (a.info.players != b.info.players) return a.info.players > b.info.players; return away(a) < away(b); }
bool browse_waits(bool any) { std::lock_guard g(lock); if (reading && !read_at && all.empty()) return true; for (auto& v : all) if (v->busy && !one_of(hidden, way_of(*v)) && (any || !v->s.asked || v->s.wrong.empty())) return true; return false; }
int browse_news() { return news; }
void browse_wait(bool on) { std::lock_guard g(lock); if (!on) { wait_id.clear(); return; } if (!wait_id.empty()) return; uint8_t r[16]; if (BCryptGenRandom(nullptr, r, sizeof r, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return; for (uint8_t b : r) { char h[3]; snprintf(h, 3, "%02x", b); wait_id += h; } for (auto& v : all) if (!v->at || v->s.wrong.empty()) ask_now(v); }
Company company(const std::vector<ServerSeen>& all) { // a player is on one server, but waits at all of them
    Company c; int hours[24] = {}, sum = 0, best = 0; for (auto& s : all) if (s.up() && !s.hidden) { c.up++; c.people += std::max(s.info.players, 0); c.matches += std::max(s.info.matches, 0); c.waiting = std::max(c.waiting, s.info.waiting); c.last = std::max(c.last, s.info.last); for (int h = 0; h < 24; h++) hours[h] = std::max(hours[h], s.info.hours[h]); }
    for (int h : hours) sum += h; for (int h = 0; h < 24; h++) if (const int n = hours[h] + hours[(h + 1) % 24] + hours[(h + 2) % 24]; n > best) { best = n; if (n >= 4 && n * 2 > sum) c.from = h; } return c; }
