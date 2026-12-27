// Where a player's points count (ranks.cpp): what the public list says, and when the player is told.
#include "../../runtime/src/ranks.h"
#include "../../runtime/src/invite.h"
#include "../../runtime/src/port_text.h"
#include <atomic>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
namespace fs = std::filesystem;

void test_ranks(std::atomic<int>& checks, std::atomic<int>& failures, const fs::path& base) {
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; printf("FAIL test_ranks.cpp line %d: %s\n", __LINE__, #c); } } while (0)
    const fs::path folder = base / "ranks"; std::error_code ec; fs::remove_all(folder, ec); fs::create_directories(folder, ec);
    auto key = [](char c) { return std::string(64, c); }; auto link = [&](int n, char c) { return "https://github.com/Palamartchuk/K2XPC-MP#join=127.0.0." + std::to_string(n) + "/" + key(c); };
    auto list = [&](const std::string& t) { std::ofstream(folder / "servers_public.txt", std::ios::binary) << t; }; auto is = [](const char* a, const char* b) { return !strcmp(a, b); };

    // the mark: a word of its own behind the link, in a line that counts
    const std::string t = "# the servers, official or not\r\n" + link(1, 'a') + " official\r\n" + link(2, 'b') + "\r\n#" + link(3, 'c') + " official\r\n" + link(4, 'd') + " unofficial\n" + link(5, 'e') + ":10444\tnew official";
    CHECK(ranks_in(t, key('a')) == Ranks::official); CHECK(ranks_in(t, key('a') + ":10444") == Ranks::official); for (char c : { 'b', 'c', 'd', 'f' }) CHECK(ranks_in(t, key(c)) == Ranks::own); CHECK(ranks_in(t, key('e')) == Ranks::official); CHECK(ranks_in("", key('a')) == Ranks::own);
    // K2XPC-MP 0.1.0 and 0.1.1 join the lines without # and take the first link, 0.1.2 takes one from each line: the word changes neither
    { std::string bare; std::istringstream in(t); for (std::string x; std::getline(in, x);) if (!x.starts_with("#")) bare += x + "\n"; InviteLink l; CHECK(invite_link_find(bare, l) && l.address == "127.0.0.1" && l.tunnel == key('a') && l.code.empty()); }

    // without the list nothing is claimed, but a server without a tunnel is one of this PC or the local network
    CHECK(ranks_at(folder, key('a')) == Ranks::unknown); CHECK(ranks_at(folder, "") == Ranks::own); CHECK(is(ranks_arrived(folder, "1111111111111111", key('a')), "")); CHECK(!fs::exists(folder / "ranks_last.txt", ec));
    list(t); CHECK(ranks_at(folder, key('a')) == Ranks::official); CHECK(ranks_at(folder, key('b')) == Ranks::own);

    // told once at each change of the points, and never at the first visit to the official ones
    const char* own = "THIS SERVER HAS ITS OWN RANKS. YOUR POINTS ON OTHER SERVERS ARE KEPT", * official = "THIS SERVER HAS THE OFFICIAL RANKS"; const std::string A = "1111111111111111", B = "2222222222222222", D = "4444444444444444", E = "5555555555555555";
    CHECK(is(ranks_arrived(folder, A, key('a')), "")); CHECK(is(ranks_arrived(folder, A, key('a')), "")); CHECK(is(ranks_arrived(folder, B, key('b')), own)); CHECK(is(ranks_arrived(folder, B, key('b')), "")); CHECK(is(ranks_arrived(folder, D, key('d')), own));
    CHECK(is(ranks_arrived(folder, A, key('a')), official)); CHECK(is(ranks_arrived(folder, E, key('e')), "")); CHECK(is(ranks_arrived(folder, A, key('a')), "")); // two servers with the official ones: the same points
    fs::remove(folder / "ranks_last.txt", ec); CHECK(is(ranks_arrived(folder, B, key('b')), own));
    for (const char* w : { own, official, ranks_word(Ranks::own), ranks_word(Ranks::official) }) CHECK(*w && !is(tr(w, LANG_PT), w)); CHECK(!*ranks_word(Ranks::unknown)); fs::remove_all(folder, ec);
#undef CHECK
}
