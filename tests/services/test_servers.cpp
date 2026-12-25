// The list of servers a player has added (server_list.cpp), and the settings that name it.
#include "../../runtime/src/invite.h"
#include "../../runtime/src/net_settings.h"
#include "../../runtime/src/server_list.h"
#include <atomic>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
namespace fs = std::filesystem;
static std::atomic<int>* checks, * failures;
#define CHECK(c, ...) do { ++*checks; if (!(c)) { ++*failures; printf("FAIL test_servers.cpp line %d: %s  ", __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); } } while (0)
static void put(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary).write(s.data(), (std::streamsize)s.size()); }
static std::string get(const fs::path& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static std::string swap(std::string s, const std::string& a, const std::string& b) { const size_t i = s.find(a); return i == s.npos ? s : s.replace(i, a.size(), b); }

void test_servers(std::atomic<int>& c, std::atomic<int>& f, const fs::path& folder, const std::string& root) { // root: a certificate, DER
    std::vector<std::string> roots; for (size_t i = 0; i <= kServersMax; i++) { roots.push_back(root); roots.back().back() = (char)i; } // eleven different ones: the last byte is of the signature
    checks = &c; failures = &f; fs::create_directories(folder); const fs::path file = folder / "servers.json"; std::error_code ec; fs::remove(file, ec);
    auto entry = [&](size_t i) { ServerEntry e; e.root = roots[i]; e.id = server_id(e.root); e.name = "Server " + std::to_string(i); e.address = "127.0.0." + std::to_string(i + 1); return e; };
    CHECK(roots.size() == kServersMax + 1); for (auto& r : roots) CHECK(server_id(r).size() == 16); CHECK(server_id("").empty());

    // one entry, there and back
    ServerEntry e = entry(0), b; e.open = true; e.who = "Zo\xC3\xAB"; e.rules = "Be kind. \"No\" shouting."; e.tunnel = std::string(64, 'a') + ":10999"; std::string t; CHECK(server_entry_text(e, t).empty()); CHECK(server_entry_parse(t, b).empty(), "%s", server_entry_parse(t, b).c_str());
    CHECK(b.id == e.id && b.name == e.name && b.address == e.address && b.root == e.root && b.open && b.who == e.who && b.rules == e.rules && b.tunnel == e.tunnel); CHECK(server_entry_parse(swap(t, "{", "{ \"later\": [1, {}],"), b).empty(), "what a newer version adds is passed over");
    const std::string was = b.name; auto bad = [&](const std::string& s) { const std::string w = server_entry_parse(s, b); return !w.empty() && w.ends_with(".") && b.name == was; };
    CHECK(bad("")); CHECK(bad("[]")); CHECK(bad("{}")); CHECK(bad(t + "x")); CHECK(bad(t.substr(0, t.size() - 1))); CHECK(bad(std::string(40000, ' ') + t)); CHECK(bad(std::string(5000, '[')));
    for (const char* k : { "id", "name", "address", "root", "entry" }) CHECK(bad(swap(t, std::string("\"") + k + "\"", "\"other\"")), "%s is missing", k);
    CHECK(bad(swap(t, "\"open\"", "\"closed\""))); CHECK(bad(swap(t, "\"open\"", "true"))); CHECK(bad(swap(t, e.id, std::string(16, '0'))), "the number of another"); CHECK(bad(swap(t, "\"root\": \"M", "\"root\": \" M")) || t.find("\"root\": \"M") == t.npos); CHECK(bad(swap(t, "MII", "MI")));

    // what may not be in one
    auto wrong = [&](auto change) { ServerEntry x = entry(0); change(x); return !server_entry_check(x).empty(); }; CHECK(server_entry_check(entry(0)).empty());
    CHECK(wrong([](auto& x) { x.name = ""; })); CHECK(wrong([](auto& x) { x.name = std::string(41, 'a'); })); CHECK(!wrong([](auto& x) { x.name = std::string(40, 'a'); })); CHECK(wrong([](auto& x) { x.name = "a\nb"; })); CHECK(wrong([](auto& x) { x.name = "a\xE2\x80\xAE" "b"; }), "letters that turn the line around"); CHECK(wrong([](auto& x) { x.name = "\xFF"; }));
    CHECK(wrong([](auto& x) { x.who = std::string(41, 'a'); })); CHECK(wrong([](auto& x) { x.rules = std::string(301, 'a'); })); CHECK(!wrong([](auto& x) { x.rules = std::string(300, 'a'); }));
    for (const char* a : { "", "0.0.0.0", "255.255.255.255", "224.0.0.1", "a b", "http://x.org", "x.org:80", "1.2.3", "-a.org" }) CHECK(wrong([&](auto& x) { x.address = a; }), "%s", a); for (const char* a : { "play.example.org", "203.0.113.5" }) CHECK(!wrong([&](auto& x) { x.address = a; }), "%s", a);
    CHECK(wrong([](auto& x) { x.root.pop_back(); })); CHECK(wrong([](auto& x) { x.root += 'x'; x.id = server_id(x.root); })); CHECK(wrong([](auto& x) { x.root = "text"; x.id = server_id(x.root); }));
    const std::string k(64, 'b'); for (const std::string& a : { k.substr(1), k + "b", k + ":", k + ":0", k + ":65536", k + ":080", k + ":1 ", std::string(64, 'B'), std::string(64, 'g') }) CHECK(wrong([&](auto& x) { x.tunnel = a; }), "%s", a.c_str()); for (const std::string& a : { k, k + ":65535" }) CHECK(!wrong([&](auto& x) { x.tunnel = a; }), "%s", a.c_str());

    // the list: ten, each once
    ServerList l; CHECK(server_list_read(file, l).empty() && l.servers.empty() && l.use.empty(), "no file: nothing in it"); for (size_t i = 0; i < kServersMax; i++) CHECK(server_list_put(l, entry(i)).empty()); CHECK(!server_list_put(l, entry(10)).empty() && l.servers.size() == 10, "full");
    e = entry(3); e.name = "Renamed"; CHECK(server_list_put(l, e).empty() && l.servers.size() == 10 && l.servers[3].name == "Renamed", "one that is there is replaced, also in a full list"); l.use = e.id; CHECK(server_list_write(file, l).empty()); ServerList r; CHECK(server_list_read(file, r).empty());
    CHECK(r.servers.size() == 10 && r.use == e.id && r.servers[3].name == "Renamed" && r.servers[9].root == roots[9]); CHECK(server_list_find(r, e.id) && !server_list_find(r, "x")); server_list_remove(r, entry(1).id); CHECK(r.servers.size() == 9 && r.use == e.id); server_list_remove(r, e.id); CHECK(r.servers.size() == 8 && r.use.empty());
    ServerList two = l; two.servers[1] = two.servers[0]; CHECK(!server_list_write(file, two).empty(), "the same twice"); two = l; two.servers.push_back(entry(10)); CHECK(!server_list_write(file, two).empty(), "eleven"); two = l; two.use = entry(10).id; CHECK(!server_list_write(file, two).empty(), "a choice that is not in it"); CHECK(server_list_read(file, r).empty() && r.servers.size() == 10, "nothing was written");

    // what a newer version has put into the file stays; a file that cannot be read is left as it is
    l = {}; server_list_put(l, entry(0)); server_list_put(l, entry(1)); CHECK(server_list_write(file, l).empty()); t = get(file); put(file, swap(swap(t, "{", "{ \"later\": 5,"), "\"entry\"", "\"mark\": [true], \"entry\"")); CHECK(server_list_read(file, l).empty()); l.servers[0].name = "New name"; CHECK(server_list_write(file, l).empty());
    CHECK(get(file).find("\"later\"") != t.npos && get(file).find("\"mark\"") != t.npos && get(file).find("New name") != t.npos);
    for (const std::string& s : { std::string("{"), std::string("[]"), swap(t, "\"version\": 1", "\"version\": 2"), swap(t, "\"servers\"", "\"servers\": 1, \"x\""), swap(t, entry(1).id, entry(0).id) }) { put(file, s); CHECK(!server_list_read(file, r).empty() && r.servers.empty(), "%.60s", s.c_str()); }
    put(file, "{"); CHECK(!server_list_write(file, l).empty() && get(file) == "{");

    // the settings of the game
    put(file, t); NetSettings s; const fs::path cfg = folder / "servers.cfg"; s.server = 0x7F000001; s.name = "Bob_2"; s.player_key = player_key_make(); s.servers_file = file; CHECK(server_list_read(file, s.servers).empty()); CHECK(net_place_problem(s).empty(), "%s", net_place_problem(s).c_str()); CHECK(net_settings_write(cfg, s));
    CHECK(get(cfg).find("servers = ") != t.npos); const NetSettings one = net_settings_for(s, s.servers.servers[1]); CHECK(one.server == 0x7F000002 && one.ca == roots[1] && one.name == "Bob_2" && one.player_key == s.player_key && one.servers.servers.empty() && one.server_name == "Server 1");
    ServerEntry far = entry(2); far.address = "203.0.113.5"; s.told = "203.0.113.9"; CHECK(net_settings_for(s, far).told.empty() && !net_settings_for(s, entry(2)).told.empty(), "`told` is for a server on this PC");
    s.servers.servers.push_back(far); CHECK(net_place_problem(s).empty(), "%s", net_place_problem(s).c_str()); s.player_key.clear(); CHECK(!net_place_problem(s).empty(), "test tickets do not go to a server on the internet, wherever it is in the list");
    fs::remove(file, ec); fs::remove(cfg, ec);
}
