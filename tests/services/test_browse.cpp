// All servers at once: the public ones, what a server tells of its matches, the game's own question put to them (server_browse.cpp, join.cpp).
// KZ_TEST_BROWSE="<folder> <link> <link>": also against two servers that run, open to everybody; the folder is that of the first.
#include "../../runtime/src/invite.h"
#include "../../runtime/src/join.h"
#include "../../runtime/src/net.h"
#include "../../runtime/src/net_settings.h"
#include "../../runtime/src/public_news.h"
#include "../../runtime/src/server_browse.h"
#include "../../runtime/src/tunnel.h"
#include "../../runtime/src/warzone.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
namespace fs = std::filesystem;
static std::atomic<int>* checks, * failures;
#define CHECK(c, ...) do { ++*checks; if (!(c)) { ++*failures; printf("FAIL test_browse.cpp line %d: %s  ", __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); } } while (0)
static void put(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary).write(s.data(), (std::streamsize)s.size()); }
static std::string get(const fs::path& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static std::string link_of(int n, char key) { return "https://github.com/Palamartchuk/K2XPC-MP#join=127.0.0." + std::to_string(n) + "/" + std::string(64, key); }
static bool wait_for(auto done, double most = 10) { for (int i = 0; i < most * 20; i++) { if (done()) return true; Sleep(50); } return done(); }

static void links(const fs::path& folder) { // online/server.txt: comments, then a link in each line
    const fs::path file = folder / "public.txt", kept = folder / "servers_public.txt"; std::error_code ec; fs::remove(kept, ec); _wputenv_s(L"KZ_ONLINE_PUBLIC", file.c_str());
    auto of = [&](const std::string& t) { put(file, t); return public_links(folder); }; fs::remove(file, ec); CHECK(public_links(folder).empty() && !fs::exists(kept), "never an answer");
    auto l = of("# K2XPC-MP\n#" + link_of(9, 'd') + "\n\n" + link_of(1, 'a') + "\r\n" + link_of(2, 'b') + "\n"); CHECK(l.size() == 2 && l[0].address == "127.0.0.1" && l[1].address == "127.0.0.2" && l[1].tunnel.starts_with("bb"), "%zu", l.size()); CHECK(get(kept) == get(file));
    { InviteLink one; std::string s = get(file), bare; std::istringstream in(s); for (std::string x; std::getline(in, x);) if (!x.starts_with("#")) bare += x + "\n"; CHECK(invite_link_find(bare, one) && one == l[0], "K2XPC-MP before 0.1.2 looks for one link in the whole text: the first"); }
    l = of(link_of(1, 'a') + "\nnothing\n" + link_of(3, 'a') + "\n" + link_of(2, 'b') + "/" + std::string(26, 'A') + "\n" + link_of(4, 'c')); CHECK(l.size() == 2 && l[1].address == "127.0.0.4", "each server once, and no invitation of somebody's: %zu", l.size());
    std::string many; for (int i = 1; i <= 40; i++) many += link_of(i, "0123456789abcdef"[i % 16]).substr(0, 80) + std::string(1, 'a' + i % 6) + std::string(1, "0123456789"[i % 10]) + link_of(i, "0123456789abcdef"[i % 16]).substr(82) + "\n"; CHECK(of(many).size() <= kPublicMax);
    of(link_of(1, 'a')); fs::remove(file, ec); l = public_links(folder); CHECK(l.size() == 1 && l[0].address == "127.0.0.1", "no answer now: those of the last time"); l = of("# none now\n"); CHECK(l.empty()); fs::remove(file, ec); CHECK(public_links(folder).empty(), "and no server is an answer too");
}
static void news(const fs::path& folder) { // the same file: the newest version and the weekly meeting, in lines that older versions pass over
    PublicNews n = public_news_in("# The servers\r\n# newest 0.1.10\r\n# meet Saturday 20:30\r\n" + link_of(1, 'a') + "\n" + link_of(2, 'b') + "/" + std::string(26, 'A') + "\n"); CHECK(n.newest == "0.1.10" && n.day == 6 && n.minute == 1230 && n.keys.size() == 1 && n.keys[0] == std::string(64, 'a'), "%s %d %d %zu", n.newest.c_str(), n.day, n.minute, n.keys.size());
    _wputenv_s(L"KZ_ONLINE_PUBLIC", (folder / "public.txt").c_str()); put(folder / "public.txt", "# newest 0.1.10\n# meet Saturday 20:30\n" + link_of(1, 'a') + "\n"); CHECK(public_links(folder).size() == 1 && public_news(folder).newest == "0.1.10", "the kept copy has it"); fs::remove(folder / "servers_public.txt"); CHECK(public_news(folder).newest.empty() && public_news(folder).day == -1);
    for (const char* bad : { "", "#newest 0.1.4", "# newest", "# newest soon", "# newest 0.1.", "# newest 1.2.3.4.5", "# newest 0.1.4 beta", "# meet", "# meet Caturday 20:00", "# meet Saturday 24:00", "# meet Saturday 20:60", "# meet Saturday 20", "# meet Saturday 20:00 or so", "# meet saturday 20:00" }) { n = public_news_in(bad); CHECK(n.newest.empty() && n.day == -1 && n.keys.empty(), "%s", bad); }
    CHECK(version_newer("0.1.10", "0.1.9") && version_newer("0.2", "0.1.9") && version_newer("1.0", "0.9.9") && !version_newer("0.1.3", "0.1.3") && !version_newer("0.1.2", "0.1.3") && !version_newer("", "0.1.3") && !version_newer("0.1.4", ""));
    n = public_news_in("# meet Saturday 20:00"); constexpr int64_t SAT = 1766779200, DAY = 86400; /* Friday 26 December 2025 20:00 UTC */ CHECK(next_meeting(n, SAT) == SAT + DAY, "%lld", (long long)next_meeting(n, SAT)); CHECK(next_meeting(n, SAT + DAY) == SAT + DAY && next_meeting(n, SAT + DAY + 7199) == SAT + DAY, "while it lasts"); CHECK(next_meeting(n, SAT + DAY + 7200) == SAT + 8 * DAY, "then the next"); CHECK(!next_meeting(PublicNews{}, SAT)); }
static void filters() { // as the game asks when nothing was chosen in JOIN GAME, and with one thing chosen each
    OpenMatch m; m.id = 2; m.players = 1; m.least = 1; m.most = 40; m.level = 255; m.skill = 0; m.rules = 31; const uint32_t f[8] = { 0, 1, 0, 32, 31, 1, 0x3D49D10D, 13086 }; for (int i = 0; i < 8; i++) m.field[i] = f[i];
    const std::vector<MatchFilter> usual = { { 11, ~0u, 3, 0 }, { 9, ~0u, 5, 0 }, { 7, 2, 5, 0 }, { 5, ~0u, 5, 0 } }; CHECK(match_fits(m, usual)); CHECK(match_fits(m, {})); auto also = [&](MatchFilter x) { auto a = usual; a.push_back(x); return match_fits(m, a); };
    CHECK(also({ 12, ~0u, 5, 1 }) && !also({ 12, ~0u, 5, 0 }), "ranked or not"); CHECK(also({ 10, ~0u, 4, 32 }) && !also({ 10, ~0u, 4, 33 }) && also({ 10, ~0u, 2, 32 }) && !also({ 10, ~0u, 2, 31 }), "its size, from and to");
    CHECK(also({ 6, 4, 5, 4 }) && !also({ 6, 64, 5, 64 }), "a mission"); CHECK(also({ 4, 1, 5, 1 }) && !also({ 4, ~0u, 5, 1 }), "a map"); m.field[0] = 2; CHECK(!match_fits(m, usual)); m.field[0] = 0; m.field[4] = 0; CHECK(!match_fits(m, usual), "no missions, no match"); m.field[4] = 31;
    CHECK(also({ 1, ~0u, 1, 2 }) && !also({ 1, ~0u, 1, 1 }) && also({ 1, ~0u, 6, 2 }) && !also({ 1, ~0u, 6, 1 }) && !also({ 1, ~0u, 3, 1 })); CHECK(!also({ 15, ~0u, 5, 0 }) && !also({ 1, ~0u, 0, 1 }) && !also({ 1, ~0u, 7, 1 }), "what is not known fits nothing");
    const std::string s = "ANsAAAAAAAAAADMe//////////8AIV1dAgAAAAAAAAAhCg/A/////wD4ADIKBTIFHgAAPAEDBQMFBAYeBQAAAAAAAAAAAAAA//gCPDwCWh4EtDwAAcgZChQDHhR4BQAAAAEAAgADAAQABQAGAAf/////////////////////AAIAAAAAAgAPgQEAIAYCAAAB/////wAAAAA="; CHECK(match_state_ok(s));
    for (const std::string& b : { std::string(), s.substr(1), s + "=", s + s, std::string("AA=A"), std::string("A==="), std::string("AAA\""), std::string("AA A"), std::string(256, 'A') }) CHECK(!match_state_ok(b), "%s", b.c_str()); CHECK(match_state_ok("AAA=") && match_state_ok("AA==") && match_state_ok(std::string(252, 'A')));
}
static void who_is_there() { // on all servers together, for a player who finds nobody
    std::vector<ServerSeen> v(3); for (auto& s : v) s.asked = true; auto c = company(v); CHECK(c.up == 3 && !c.people && !c.waiting && !c.last && c.from == -1);
    v[0].info.players = 2; v[0].info.matches = 1; v[1].info.players = 1; v[2].info.players = 50; v[2].wrong = "off"; v[0].info.waiting = 2; v[1].info.waiting = 3; v[0].info.last = 1000; v[1].info.last = 2000; v[2].info.last = 3000; c = company(v);
    CHECK(c.up == 2 && c.people == 3 && c.matches == 1 && c.waiting == 3 && c.last == 2000, "%d %d %d %d %lld", c.up, c.people, c.matches, c.waiting, (long long)c.last);
    v[0].info.hours[23] = 2; v[1].info.hours[23] = 1; CHECK(company(v).from == -1, "two visits say nothing"); v[1].info.hours[0] = 2; v[0].info.hours[1] = 1; v[0].info.hours[12] = 1; CHECK(company(v).from == 23, "%d", company(v).from); for (int h = 2; h < 23; h++) v[0].info.hours[h] = 2; CHECK(company(v).from == -1, "at all hours alike");
}
static void against(const fs::path& server, const std::string& l1, const std::string& l2, const fs::path& folder) {
    if (_wputenv_s(L"KZ_ONLINE_PUBLIC", (folder / "public.txt").c_str())) return;
    const fs::path file = folder / "public.txt", status = server / "status.json"; std::error_code ec; fs::remove(folder / "servers_public.txt", ec); std::string dead = l1; dead.replace(dead.find("join=") + 5, dead.find('/', dead.find("join=")) - dead.find("join=") - 5, "127.0.0.110"); dead[dead.size() - 1] = dead.back() == '0' ? '1' : '0';
    InviteLink a, b; CHECK(invite_link_find(l1, a) && invite_link_find(l2, b)); ServerEntry ea, eb; ServerInfo i; std::string w = server_look(a.address, ea, i, tunnel_route(a.address, a.tunnel)); CHECK(w.empty() && i.open, "%s", w.c_str()); w = server_look(b.address, eb, i, tunnel_route(b.address, b.tunnel)); CHECK(w.empty() && i.open, "%s", w.c_str()); if (!w.empty()) return;
    // what the server says of its matches; its file stands in for a match here. The lobby server writes it anew when something changed or after 30 s, so each question comes at once
    const std::string good = R"({"id":7,"name":"Warzone~1","lock":true,"on":3,"min":1,"max":32,"level":4294967295,"skill":0,"rules":31,"fields":[0,1,0,32,31,1,2,3],"state":"QUFBQQAA"})"; std::vector<OpenMatch> m; bool listed;
    auto tell = [&](const std::string& list) { put(status, "{\"version\": 1, \"time\": " + std::to_string(time(nullptr)) + ", \"players\": 3, \"matches\": 1, \"list\": [" + list + "]}"); return server_matches(ea, i, m, listed, tunnel_route(ea.address, ea.tunnel)); };
    w = tell(good); CHECK(w.empty() && listed && i.players == 3 && i.matches == 1, "%s", w.c_str()); CHECK(m.size() == 1 && m[0].id == 7 && m[0].name == "Warzone~1" && m[0].locked && m[0].players == 3 && m[0].most == 32 && m[0].level == ~0u && m[0].field[7] == 3 && m[0].state == "AAAA");
    auto with = [&](const std::string& x, const std::string& y) { std::string s = good; s.replace(s.find(x), x.size(), y); return s; };
    for (const std::string& bad : { with("7", "0"), with("7", "-1"), with("\"on\":3", "\"on\":300"), with("\"on\":3", "\"on\":\"3\""), with("4294967295", "4294967296"), with("[0,", "["), with("Warzone~1", "a\\nb"), with("Warzone~1", std::string(80, 'x')), with("\"lock\":true,", ""), std::string("[]"), std::string("7") }) { w = tell(bad + "," + good); CHECK(w.empty() && m.size() == 1 && m[0].id == 7, "%s: %zu", bad.c_str(), m.size()); }
    w = tell(with("QUFBQQAA", "QSJBQQAA")); CHECK(m.size() == 1 && m[0].state.empty(), "a match without its settings is a match"); std::string many = good; for (int k = 0; k < 100; k++) many += "," + good; tell(many); CHECK(m.size() == 64, "%zu", m.size());
    ServerEntry other = ea; other.root = eb.root; other.id = eb.id; CHECK(!server_matches(other, i, m, listed, tunnel_route(ea.address, ea.tunnel)).empty() && m.empty() && !listed, "another server than the one that was meant");
    // all at once: one that is off, two that are there, one of which the player has already
    put(file, "# test\n" + dead + "\n" + l1 + "\n" + l2 + "\n"); ServerSeen own; own.e = ea; own.own = true; tell(good); const double t0 = GetTickCount64() / 1000.0; browse_start({ own }, player_key_make(), folder, true); CHECK(GetTickCount64() / 1000.0 - t0 < 0.5, "nobody waits for it");
    CHECK(browse_seen().size() == 1 && browse_seen()[0].e.id == ea.id && browse_seen()[0].own, "the player's own are there at once"); CHECK(wait_for([] { const auto s = browse_seen(); return s.size() == 2 && s[0].up() && s[1].up(); }), "%zu", browse_seen().size()); auto s = browse_seen();
    CHECK(s.size() == 2 && s[0].e.id == ea.id && s[1].e.id == eb.id && !s[1].own && s[1].e.tunnel == b.tunnel && s[1].e.root == eb.root, "each once, the player's own first"); CHECK(s.size() == 2 && s[0].listed && s[0].matches.size() == 1 && s[1].listed && s[1].info.version == kServerVersion);
    CHECK(wait_for([] { return !browse_waits(); }, 15)); const int news = browse_news(); tell(good + "," + good); browse_ask(0); CHECK(wait_for([] { return browse_seen()[0].matches.size() == 2; }) && browse_news() != news, "asked anew");
    browse_wait(true); CHECK(wait_for([] { const auto s = browse_seen(); return s[0].info.waiting == 1 && s[0].up() && s[1].up(); }, 15), "a launcher that waits is counted, and a server that does not know this is still there"); browse_ask(0); CHECK(wait_for([] { return !browse_waits(); }, 15) && browse_seen()[0].info.waiting == 1, "once"); CHECK(server_info(ea, i, tunnel_route(ea.address, ea.tunnel)).empty() && i.waiting == 1); browse_wait(false);
    own.e.address = "127.0.0.110"; browse_start({ own }, player_key_make(), folder, true); CHECK(browse_seen().size() == 2 && browse_seen()[1].e.id == eb.id, "what is known of the others stays"); put(file, "# none\n"); browse_start({}, "", folder, false); CHECK(browse_seen().empty(), "%zu", browse_seen().size());
}
// WARZONE over both, as the pages of the game ask for it: where it begins, a match of the other server chosen, one that is over, one server closed to strangers. Each run is a new player there: "per_address" in its access.json has to allow that
static void warzone(const fs::path& server, const std::string& l1, const std::string& l2, const fs::path& folder) {
    InviteLink a, b; invite_link_find(l1, a); invite_link_find(l2, b); ServerEntry ea, eb; ServerInfo i; CHECK(server_look(a.address, ea, i, tunnel_route(a.address, a.tunnel)).empty() && server_look(b.address, eb, i, tunnel_route(b.address, b.tunnel)).empty());
    const fs::path file = folder / "public.txt", status = server / "status.json", list = folder / "servers.json", all = folder / "all.cfg", access = server / "access.json"; const std::string was = get(access), key = player_key_make(), name = "Br" + std::to_string(GetTickCount64() % 100000000); std::string w; std::error_code ec;
    ServerList own; server_list_put(own, eb); own.use = eb.id; CHECK(server_list_write(list, own).empty()); NetSettings n; n.name = name; n.player_key = key; n.servers_file = "servers.json"; CHECK(net_settings_write(all, n)); put(file, l1 + "\n" + l2 + "\n"); _wputenv_s(L"KZ_NET_ALL", all.c_str());
    auto row = [](int id) { return "{\"id\":" + std::to_string(id) + ",\"name\":\"Warzone~12\",\"lock\":false,\"on\":3,\"min\":1,\"max\":40,\"level\":255,\"skill\":0,\"rules\":31,\"fields\":[0,1,0,32,31,1,2,3],\"state\":\"\"}"; };
    auto tell = [&](const std::string& l) { put(status, "{\"version\": 1, \"time\": " + std::to_string(time(nullptr)) + ", \"players\": 3, \"matches\": 1, \"list\": [" + l + "]}"); }; auto say = [](const char* t) { return warzone_call(t); };
    auto ready = [&] { std::string r; wait_for([&] { return (r = say("r")) != "0"; }, 15); return r; }; auto search = [&](const std::string& list, const std::string& want) { std::string r; wait_for([&] { tell(list); say("a"); wait_for([&] { return say("w") == "0"; }, 5); return (r = say("n")) == want; }, 10); return r; }; // an answer counts for two seconds
    CHECK(warzone_start(n) && warzone_on()); w = ready(); CHECK(w == "1" && net_at() == eb.id, "%s: at the one joined last, though more play on the other", w.c_str()); CHECK(say("s") == eb.name && say("m") == "1" && say("p").empty() && say("j").empty() && say("i").empty()); auto l = warzone_list(); CHECK(l.size() == 1 && l[0].first == eb.id);
    warzone_search({ { 11, ~0u, 3, 0 }, { 12, ~0u, 5, 1 } }); w = search(row(7), "1"); CHECK(w == "1", "%s", w.c_str()); CHECK(say("t0") == "Warzone" && say("v0") == ea.name && say("l0") == "0" && say("o0") == "3/32" && say("d0").empty() && !say("f0").empty() && say("t1").empty() && say("v-1").empty()); CHECK(say("g5").empty() && say("p").empty());
    tell(row(7)); CHECK(say("g0") == "1" && say("p") == "1"); w = ready(); CHECK(w == "1" && net_at() == ea.id, "%s", w.c_str()); CHECK(say("p").empty() && say("j") == "1"); w = say("i"); CHECK(w == "p7", "%s", w.c_str()); CHECK(say("i").empty() && say("j").empty(), "once");
    say("c"); CHECK(say("p") == "1"); CHECK(ready() == "1"); l = warzone_list(); CHECK(l.size() == 2, "%zu", l.size()); const int at = l.size() == 2 && l[1].first == eb.id; CHECK(l.size() == 2 && l[at].second.starts_with(eb.name + "  -  ")); CHECK(say("x9").empty()); CHECK(say(at ? "x1" : "x0") == "1"); w = ready(); CHECK(w == "1" && net_at() == eb.id && say("j").empty(), "%s", w.c_str());
    w = search(row(7), "1"); CHECK(w == "1", "%s", w.c_str()); tell(""); CHECK(say("h0") == "1"); w = ready(); CHECK(w == "1" && net_at() == ea.id && say("j") == "1", "%s", w.c_str()); w = say("i"); CHECK(w == "l", "that match is over, the list is not: %s", w.c_str()); w = search(row(7), "0"); CHECK(w == "0", "the matches of the server one is at are the game's own list");
    // for invited players: strangers learn how many, its players which ones
    CHECK(host_access_set(access, false, "", "", "").empty()); std::vector<OpenMatch> m; bool listed; tell(row(7)); w = server_matches(ea, i, m, listed, tunnel_route(ea.address, ea.tunnel)); CHECK(w.empty() && !listed && m.empty() && i.players == 3 && !i.open, "%s", w.c_str());
    w = server_matches(ea, i, m, listed, tunnel_player_route(ea.address, ea.tunnel, key, ea.id)); CHECK(w.empty() && listed && m.size() == 1, "%s", w.c_str()); w = server_matches(ea, i, m, listed, tunnel_player_route(ea.address, ea.tunnel, player_key_make(), ea.id)); CHECK(!w.empty() && !listed, "a key it does not know");
    // no server of the player's own: where the most people are, or the next one when that has closed its door meanwhile; none at all
    auto again = [&](const std::string& links) { browse_start({}, "", folder, false); put(file, links); NetSettings p; p.name = name + "b"; p.player_key = player_key_make(); CHECK(net_settings_write(all, p)); CHECK(warzone_start(p)); }; put(access, was); tell(row(7)); again(l1 + "\n" + l2 + "\n");
    CHECK(wait_for([] { auto s = browse_seen(); return s.size() == 2 && s[0].up() && s[1].up(); }, 15)); CHECK(host_access_set(access, false, "", "", "").empty()); w = ready(); CHECK(w == "1" && net_at() == eb.id, "%s", w.c_str()); put(access, was);
    std::string dead = l1; dead.replace(dead.find("join=") + 5, dead.find('/', dead.find("join=")) - dead.find("join=") - 5, "127.0.0.110"); again(dead + "\n"); w = ready(); CHECK(w.starts_with("No server answers"), "%s", w.c_str());
    _wputenv_s(L"KZ_NET_ALL", L""); fs::remove(status, ec); browse_start({}, "", folder, false);
}
void test_browse(std::atomic<int>& c, std::atomic<int>& f, const fs::path& folder) {
    checks = &c; failures = &f; WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd); fs::create_directories(folder); links(folder); news(folder); filters(); who_is_there();
    if (const char* e = getenv("KZ_TEST_BROWSE")) { std::istringstream s(e); std::string server, a, b; s >> server >> a >> b; CHECK(!b.empty(), "KZ_TEST_BROWSE: a folder and two links"); if (!b.empty()) { against(fs::u8path(server), a, b, folder); warzone(fs::u8path(server), a, b, folder); } } else printf("browse: not against servers (KZ_TEST_BROWSE)\n"); _wputenv_s(L"KZ_ONLINE_PUBLIC", (folder / "none.txt").c_str()); // never empty: without it the real list is read, and a test would enter the servers in it
}
