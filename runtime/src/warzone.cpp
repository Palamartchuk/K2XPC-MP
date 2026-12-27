#include "warzone.h"
#include "files.h"
#include "gpu/notice.h"
#include "net.h"
#include "net_settings.h"
#include "port_text.h"
#include "ranks.h"
#include "runtime.h"
#include "server_browse.h"
#include "services.h"
#include "tunnel.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace {
struct Goal { std::string id; uint32_t match = 0; bool watch = false, list = false; };  // a server, and what the player wants there: a match, to play or to watch, or its list of matches
struct Row { std::string id, server; OpenMatch m; int delay = -1; bool here = false; }; // of another server than the one the game is at. m.id 0: an older server, which tells only how many matches it has
struct Trip { ULONGLONG from = 0; std::optional<Goal> goal; bool going = false; NetSettings to; std::string id, wrong; bool over = false, lost = false; std::vector<std::string> tried; std::string said; }; // from the sign-out to the next sign-in. tried: servers the game chose by itself and did not get into; said: why not, if it was more than no answer
bool on = false, own_first = false;     // own_first: the server on this PC, or one entered by hand (KZ_NET). WARZONE leads there when nothing else was chosen
NetSettings first, rest; std::string first_id;
std::mutex lock; std::optional<Goal> due, there; std::shared_ptr<Trip> trip; bool choosing = false; std::vector<ServerSeen> shown; std::vector<Row> rows; std::vector<MatchFilter> asked; int left_out = 0; /* matches of all servers that only the search leaves out */ ULONGLONG searched = 0;
}
constexpr const char* kPlain = "ANsAAAAAAAAAADMe//////////8AAAAAAAAAAAAAAAAhCg/A/////wD4ADIKBTIFHgAAPAEDBQMFBAYeBQAAAAAAAAAAAAAA//gCPDwCWh4EtDwAAcgZChQDHhR4BQAAAAEAAgADAAQABQAGAAf/////////////////////AAIAAAAAAgAPgQEAIAYCAAAB/////wAAAAA="; // a match as CREATE GAME makes it: for a row without one, the game reads what every row has
static std::string plain(std::string s) { for (char& c : s) if (c == '<' || c == '>') c = ' '; else if (c == '&') c = '+'; return s; } // the pages would read them as their own signs
static std::string with(std::string s, const char* what, const std::string& to) { if (const size_t i = s.find(what); i != s.npos) s.replace(i, strlen(what), to); return s; }
static std::string name_of(const ServerSeen& s) { return s.here ? tr("THIS PC") : plain(s.name.empty() ? s.e.name : s.name); }
static std::string ranked(const std::string& name, const std::string& id) { // and which points count there
    for (const ServerSeen& s : browse_seen()) if (s.e.id == id) if (const char* w = ranks_word(ranks_at(fs_user_root(), s.e.tunnel)); *w) return name + "  -  " + tr(w); return name; }
static std::string state_of(const ServerSeen& s) { return !s.asked ? "..." : !s.wrong.empty() ? tr("NO ANSWER") : s.info.players < 0 ? "OK" : with(tr("{N} ONLINE"), "{N}", std::to_string(s.info.players)); }
static std::string far_of(const ServerSeen& s) { return s.delay < 0 || !s.up() ? "" : with(tr("{N} MS"), "{N}", std::to_string(s.delay)); }
static std::string all_of(const ServerSeen& s) { std::string r = s.main ? tr("MAIN SERVER") + ("  -  " + state_of(s)) : state_of(s); if (s.up() && s.info.matches > 0) r += "  -  " + with(tr("MATCHES: {N}"), "{N}", std::to_string(s.info.matches)); if (const std::string f = far_of(s); !f.empty()) r += "  -  " + f; return r; }
static bool online(const ServerSeen& s) { return s.up() && s.info.version == kServerVersion; }

bool warzone_on() { return on; }
bool warzone_start(const NetSettings& s) {
    const wchar_t* all = _wgetenv(L"KZ_NET_ALL"); if (!all || !*all) return false; if (const std::string w = net_settings_read(all, rest); !w.empty()) { if (rest.player_key.empty()) { kz_log("warzone: not all servers: %s", w.c_str()); return false; } kz_log("warzone: %s", w.c_str()); } // no server of the player's own: the public ones are there
    first = s; first_id = server_id(first.ca); own_first = !first.ca.empty() && !net_server_text(first).empty(); std::vector<ServerSeen> known;
    if (own_first) { ServerSeen x; x.here = first.server >> 24 == 127; x.own = true; x.e.id = first_id; x.e.root = first.ca; x.e.address = net_server_text(first); x.e.tunnel = first.tunnel; x.e.name = first.server_name.empty() || !files_json::shown_name(first.server_name) ? net_server_text(first) : first.server_name; known.push_back(x); }
    for (const ServerEntry& e : rest.servers.servers) { ServerSeen x; x.e = e; x.own = true; known.push_back(x); }
    on = true; browse_start(known, rest.player_key, fs_user_root(), true); kz_log("warzone: all servers, %zu known", known.size()); return true; }
std::vector<std::pair<std::string, std::string>> warzone_list() {
    std::lock_guard g(lock); std::vector<std::pair<std::string, std::string>> r; const bool pick = std::exchange(choosing, false); shown.clear();
    if (pick) { shown = browse_seen(); std::erase_if(shown, [](auto& s) { return s.hidden; }); std::stable_sort(shown.begin(), shown.end(), browse_before); if (shown.size() > 10) shown.resize(10); for (auto& s : shown) r.push_back({ s.e.id, ranked(name_of(s), s.e.id) + "  -  " + all_of(s) }); if (r.size() > 1) return r; r.clear(); shown.clear(); }
    if (const std::string id = net_at(); !own_first || id != first_id) for (const ServerSeen& s : browse_seen()) if (s.e.id == id) r.push_back({ id, name_of(s) }); return r; }

// ---- which server
static const ServerSeen* choose(const std::vector<ServerSeen>& all, const std::optional<Goal>& goal, const std::vector<std::string>& tried, ULONGLONG waited, bool& wait) { // null: none, or not yet (wait)
    auto of = [&](const std::string& id) { const auto i = std::find_if(all.begin(), all.end(), [&](auto& s) { return s.e.id == id; }); return i == all.end() ? nullptr : &*i; }; wait = false;
    if (goal) if (const ServerSeen* s = of(goal->id)) return s; if (own_first) return of(first_id); auto can = [&](const ServerSeen& s) { return online(s) && !s.hidden && std::find(tried.begin(), tried.end(), s.e.id) == tried.end(); };
    if (const ServerSeen* s = of(rest.servers.use)) { if (can(*s)) return s; if (!s->asked && !s->hidden && waited < 2500) { wait = true; return nullptr; } } // the one the player chose or joined last, if it is there
    const bool more = browse_waits(); if (more && waited < 2500) { wait = true; return nullptr; } const ServerSeen* best = nullptr; for (const ServerSeen& s : all) if (can(s) && (!best || (s.main != best->main ? s.main : s.info.players > best->info.players))) best = &s; // the project's own server, where most have their points; else where people are, and the player's own ones before the public ones
    if (!best) wait = browse_waits(true) && waited < 9000; return best; } // one that was off may be back
static std::string refused(const JoinAnswer& a, const std::string& w) { return a.why == Join::closed || a.why == Join::banned || a.why == Join::bad_code ? tr("NOT LET IN: THE HOST REMOVED OR BANNED YOU, OR YOUR INVITATION HAS ENDED. ASK THE HOST") : a.why == Join::lost ? tr("The server does not answer now. Choose another one, or try again later") : w; }
// An open server takes a player at the first visit; one that knows the player's key says under which name, whatever its door is now. Nothing of this is a question to the player
static std::string enter(const ServerSeen& s, NetSettings& to, bool& lost) {
    static std::mutex in_lock; static std::map<std::string, std::string> in; std::lock_guard g(in_lock); // where the player was let in since the start, and under which name: a server takes only so many tries from one address, which many may share
    const ServerRoute way = s.e.tunnel.empty() ? ServerRoute() : tunnel_route(s.e.address, s.e.tunnel); const std::string mark = files_json::lower(player_key_public(rest.player_key)); std::string w;
    for (int i = 0; i < 3; i++) { const std::string name = i ? rest.name.substr(0, 11) + "-" + mark.substr((size_t)i * 4, 4) : rest.name; JoinAnswer a; w = server_join(s.e, "", name, rest.player_key, &a, way); // somebody else has the name there: it gets an end that is this player's own
        if (w.empty() || (a.why == Join::has_name && !a.name.empty())) { in[s.e.id] = to.name = a.name.empty() ? name : a.name; return {}; } if (a.why == Join::name_taken || a.why == Join::bad_name) continue;
        if (const auto was = in.find(s.e.id); a.why == Join::later && was != in.end()) { to.name = was->second; return {}; } if (s.own && (a.why == Join::later || a.why == Join::full)) return {}; lost = a.why == Join::lost; return refused(a, w); } return w; }
static void go(std::shared_ptr<Trip> t, ServerSeen s) { // on a thread of its own
    std::string w; bool lost = false; Goal goal = t->goal.value_or(Goal{}); if (!own_first || s.e.id != first_id) w = enter(s, t->to, lost);
    if (w.empty() && goal.match) { // it may have ended since the list was made: then its server's list is the next best
        ServerInfo i; std::vector<OpenMatch> m; bool listed = false; const bool sealed = !s.e.tunnel.empty(); const std::string lost = server_matches(s.e, i, m, listed, !sealed ? ServerRoute() : s.e.open ? tunnel_route(s.e.address, s.e.tunnel) : tunnel_player_route(s.e.address, s.e.tunnel, rest.player_key, s.e.id));
        if (lost.empty() && listed && std::none_of(m.begin(), m.end(), [&](auto& x) { return x.id == goal.match; })) { goal.match = 0; goal.list = true; kz_log("warzone: that match is over"); } }
    std::lock_guard g(lock); if (t->goal) t->goal = goal; t->wrong = w; t->lost = lost; t->over = true; }
static std::string ready() { // asked again and again before the game connects: "0" not yet, "1" go on, anything else is what went wrong
    if (!on) return "1"; const ULONGLONG now = GetTickCount64(); std::unique_lock g(lock); if (!trip) { trip = std::make_shared<Trip>(); trip->from = now; trip->goal = std::exchange(due, std::nullopt); there.reset(); shown.clear(); rows.clear(); g.unlock(); browse_ask(5000); g.lock(); } auto t = trip;
    if (choosing) { if (browse_waits() && now - t->from < 2500) return "0"; trip.reset(); return "1"; }
    if (!t->going) { bool wait; const std::vector<ServerSeen> all = browse_seen(); const ServerSeen* s = choose(all, t->goal, t->tried, now - t->from, wait); if (!s) { if (wait) return "0"; trip.reset(); return !t->said.empty() ? t->said : !all.empty() && std::all_of(all.begin(), all.end(), [](auto& s) { return s.hidden; }) ? tr("You have hidden all servers. Start K2XPC again, choose ONLINE and show one") : tr("No server answers now. Check your internet connection, or try again later"); }
        t->going = true; t->id = s->e.id; t->to = own_first && s->e.id == first_id ? first : net_settings_for(rest, s->e); std::thread(go, t, *s).detach(); return "0"; }
    if (!t->over) return "0"; if (!t->wrong.empty() && !t->goal && !own_first) { t->tried.push_back(t->id); if (!t->lost && t->said.empty()) t->said = t->wrong; t->going = t->over = false; return "0"; } // the game's own choice: on to the next one
    trip.reset(); if (!t->wrong.empty()) return t->wrong; there = t->goal; g.unlock(); net_go(t->to, t->id);
    if (t->to.name != (own_first && t->id == first_id ? first : rest).name) rsx::notice_online(with(tr("YOUR NAME ON THIS SERVER IS {NAME}"), "{NAME}", t->to.name).c_str()); return "1"; }

// ---- the matches of the other servers, and what the pages ask
void warzone_search(const std::vector<MatchFilter>& all) { std::lock_guard g(lock); asked = all; }
// What the game asks when the player has chosen nothing in JOIN GAME: a match that fits this and not the search is one the search leaves out
static bool usual(const MatchFilter& f) { return (f.field == 11 && f.how == 3 && !f.value) || (f.field == 9 && f.how == 5 && !f.value) || (f.field == 7 && f.mask == 2 && f.how == 5 && !f.value) || (f.field == 5 && f.how == 5 && !f.value); }
// The order of the rows, of the own server's as of the others': where more people are, then the shorter delay, and what is full last. Below 2^24, which is what the pages can count
static int rank_of(u32 people, u32 room, int delay, bool here) { return room && people >= room ? 0 : (int)std::min<u32>(people, 256) * 1000 + 999 - (delay < 0 ? here ? 0 : 999 : std::min<int>(delay / 10, 998)); }
static u32 room_of(const OpenMatch& m) { return m.field[3] ? m.field[3] : m.most; } // the size its host chose
static void look() { // under the lock
    int all = 0; rows.clear(); left_out = 0; std::vector<MatchFilter> base; std::copy_if(asked.begin(), asked.end(), std::back_inserter(base), usual); const std::string at = net_at(); for (const ServerSeen& s : browse_seen()) { if (s.hidden || !online(s)) continue; for (const OpenMatch& m : s.matches) left_out += match_fits(m, base) && !match_fits(m, asked); if (s.e.id == at) continue; if (!s.listed) { if (s.info.matches > 0) { Row r{ s.e.id, name_of(s), {}, s.delay, s.here }; r.m.players = (u32)std::max<int>(s.info.players, 0); r.m.name = with(tr("MATCHES: {N}"), "{N}", std::to_string(s.info.matches)); rows.push_back(r); } continue; }
        all += (int)s.matches.size(); for (const OpenMatch& m : s.matches) if (match_fits(m, asked)) rows.push_back({ s.e.id, name_of(s), m, s.delay, s.here }); }
    std::stable_sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return rank_of(a.m.players, a.m.id ? room_of(a.m) : 0, a.delay, a.here) > rank_of(b.m.players, b.m.id ? room_of(b.m) : 0, b.delay, b.here); }); if (rows.size() > 50) rows.resize(50); if (static int said = -1; said != all * 100 + (int)rows.size()) { said = all * 100 + (int)rows.size(); kz_log("warzone: %d matches on other servers, %zu shown", all, rows.size()); if (getenv("KZ_NET_LOG")) for (auto& f : asked) kz_log("warzone: field %u & %x how %u value %d", f.field, f.mask, f.how, (int)f.value); } }
static bool accepted(const std::string& text, bool now = false) { // the licence pages that were accepted: a number of each, one in each line
    static const std::filesystem::path file = fs_user_root() / "servers_accepted.txt"; std::string t; files_json::slurp(file, t, 8192); const std::string line = server_id(text) + "\n"; if (text.empty()) return false;
    const bool had = t.starts_with(line) || t.find("\n" + line) != t.npos; if (now && !had) files_json::replace(file, line + t.substr(0, 17 * 200)); return had; } // the last 200
static const ServerSeen* at_now(const std::vector<ServerSeen>& all) { const std::string id = net_at(); for (auto& s : all) if (s.e.id == id) return &s; return nullptr; }
std::string warzone_call(const char* t) {
    if (*t == 'r') return ready(); if (*t == 'B') { static std::atomic<bool> bots{ false }; if (t[1]) bots = t[1] == '1'; return bots ? "1" : ""; } /* START WITH BOTS was pressed */ if (!on) return ""; const int i = atoi(t + 1); std::unique_lock g(lock); const Row* r = i >= 0 && i < (int)rows.size() ? &rows[(size_t)i] : nullptr;
    switch (*t) {
    case 'a': searched = GetTickCount64(); g.unlock(); browse_ask(); return "";                                        // JOIN GAME looks for matches
    case 'w': g.unlock(); return browse_waits() && GetTickCount64() - searched < 2500 ? "1" : "0";                      // are answers still to come
    case 'n': look(); return std::to_string(rows.size());                                                               // rows of other servers, and what is in them
    case 't': return r ? r->m.name.substr(0, std::max<size_t>(r->m.name.rfind('~'), 1)) : ""; /* the rest is a number that makes it unlike all others, which the game does not show either */ case 'v': return r ? ranked(r->server, r->id) : ""; case 'l': return r && r->m.locked ? "1" : "0"; case 'f': return !r ? "" : r->m.state.empty() ? kPlain : r->m.state; case 'd': return r && !r->m.state.empty() ? "1" : "";
    case 'o': return !r ? "" : r->m.id ? std::to_string(r->m.players) + "/" + std::to_string(room_of(r->m)) : std::to_string(r->m.players);
    case 'u': return r ? r->id + ":" + std::to_string(r->m.id) : "";                                                 // which match a row is, also after the list was made anew
    case 'V': return !r ? "" : r->delay < 0 ? r->server : r->server + "  -  " + with(tr("{N} MS"), "{N}", std::to_string(r->delay)); // where it is, and how far that is
    case 'R': { if (r) return std::to_string(rank_of(r->m.players, r->m.id ? room_of(r->m) : 0, r->delay, r->here)); unsigned n = 0, room = 0; if (sscanf_s(t + 1, "-1,%u,%u", &n, &room) != 2) return ""; g.unlock(); const auto all = browse_seen(); const ServerSeen* s = at_now(all); return std::to_string(rank_of(n, room, s ? s->delay : -1, !s || s->here)); } // its place in the order; R-1,<players>,<room>: that of a match on the server the game is at
    case 'L': return left_out ? std::to_string(left_out) : "";                                                         // how many matches only the search leaves out
    case 'z': { g.unlock(); browse_ask(15000); int n = 0, people = 0; bool some = false; for (auto& s : browse_seen()) if (!s.hidden && online(s)) { some = true; n += std::max<int>(s.info.matches, 0); people += std::max<int>(s.info.players, 0); } // for WARZONE's menu: what is going on everywhere. One online is the player
        std::string o = n ? with(tr("MATCHES: {N}"), "{N}", std::to_string(n)) : ""; if (people > 1) o += (o.empty() ? "" : "  -  ") + with(tr("{N} ONLINE"), "{N}", std::to_string(people)); if (some && !n) return "!" + (o.empty() ? "" : o + "  -  ") + tr("Nobody plays now: start with bots, others can join you"); return o; } // !: in the place of what stands there, there is no room for both
    case 'g': case 'h': if (!r) return ""; due = Goal{ r->id, r->m.id, *t == 'h', !r->m.id }; return "1";                // go to that match, to play or to watch
    case 'q': std::erase_if(asked, [](auto& f) { return f.field == 12; }); look(); /* ranked or not */ for (size_t k = 0; k < rows.size(); k++) if (const OpenMatch& m = rows[k].m; m.id && !m.locked && m.players < m.most) return std::to_string(k); return ""; // for QUICK JOIN
    case 'c': choosing = true; due.reset(); return "1";                                                                 // CHANGE SERVER
    case 'x': if (i < 0 || i >= (int)shown.size()) return ""; due = Goal{ shown[(size_t)i].e.id }; shown.clear(); return "1"; // chosen there
    case 'p': return due || choosing ? "1" : "";                                                                        // is a change due
    case 'j': return there && (there->match || there->list) ? "1" : "";                                                 // signed in: on to JOIN GAME
    case 'i': { if (!there) return ""; const Goal a = *std::exchange(there, std::nullopt); return a.match ? (a.watch ? "s" : "p") + std::to_string(a.match) : a.list ? "l" : ""; }
    case 'k': return accepted(t + 1) ? "1" : ""; case 'K': accepted(t + 1, true); return "";                            // the licence page with this text was accepted before; now
    case 'm': g.unlock(); { const auto all = browse_seen(); return std::count_if(all.begin(), all.end(), [](auto& s) { return !s.hidden; }) > 1 ? "1" : ""; } // more than one server
    case 'b': case 'y': { const std::string id = r ? r->id : net_at(); for (const ServerSeen& s : browse_seen()) if (s.e.id == id) return *t == 'b' ? name_of(s) : tr(ranks_word(ranks_at(fs_user_root(), s.e.tunnel))); return ""; } // a row's server, or else the one the game is at, where name and ranks have a line each
    case 's': { g.unlock(); const auto all = browse_seen(); const ServerSeen* s = at_now(all); if (!s) return ""; static std::string told; if (std::exchange(told, s->e.id) != s->e.id) if (const char* say = ranks_arrived(fs_user_root(), s->e.id, s->e.tunnel); *say) rsx::notice_online(say); return ranked(name_of(*s), s->e.id); } // where the game is
    case 'S': { g.unlock(); const auto all = browse_seen(); const ServerSeen* s = at_now(all); if (!s) return ""; const std::string f = far_of(*s); return f.empty() ? name_of(*s) : name_of(*s) + "  -  " + f; }
    case 'e': { g.unlock(); std::string o; int n = 0; auto all = browse_seen(); std::stable_sort(all.begin(), all.end(), browse_before); for (auto& s : all) if (!s.hidden && n++ < 5) /* and room for a line of something else: ten in all */ o += "<br>" + name_of(s) + ":  " + state_of(s) + (far_of(s).empty() ? "" : "  -  " + far_of(s)); return o.empty() ? "" : "<br>" + o; } // nothing was found: what there is
    default: return ""; }
}
