// The tunnel (tunnel.cpp). What needs no server always runs. KZ_TEST_TUNNEL="<address> <64 hex>[:port] <server folder>": also against the gateway of that folder, whose servers are tools/net/echo.py
// (streams at 10073 and 10078, datagrams at 50000 and 50001, a page at 10060, nobody at 10075).
#include "../../runtime/src/tunnel.h"
#include "../../runtime/src/invite.h"
#include "../../runtime/src/join.h"
#include "../../runtime/src/player_key.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <list>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
static std::atomic<int>* checks, * failures;
#define CHECK(c, ...) do { ++*checks; if (!(c)) { ++*failures; printf("FAIL test_tunnel.cpp line %d: %s  ", __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); } } while (0)
static double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static bool all_of(SOCKET s, size_t n, std::string& out) { out.clear(); std::vector<char> b(65536); while (out.size() < n) { const int k = ::recv(s, b.data(), (int)std::min(b.size(), n - out.size()), 0); if (k <= 0) return false; out.append(b.data(), (size_t)k); } return true; }
static std::string noise(size_t n, unsigned seed) { std::string s(n, 0); for (char& c : s) { seed = seed * 1664525 + 1013904223; c = (char)(seed >> 24); } return s; }

static std::string own_key, own_server; static std::filesystem::path people; // the player of these tests, whom the server has in its list; the server's id
static void alone() {
    std::string h, w; uint16_t p = 0; const std::string hash(64, 'a');
    CHECK(tunnel_text(hash, h, p) && h == hash && p == 10443); CHECK(tunnel_text(std::string(64, 'A') + ":5000", h, p) && h == hash && p == 5000);
    for (const std::string& bad : { std::string(), hash.substr(1), hash + ":", hash + ":0", hash + ":05", hash + ":65536", hash + ":1234567", hash + "a", hash + ":12a", std::string(64, 'g'), hash + " " }) CHECK(!tunnel_text(bad, h, p), "%s", bad.c_str());
    CHECK(!tunnel_to("", hash, w) && !w.empty()); CHECK(!tunnel_to("127.0.0.1", "abc", w) && !w.empty()); Tunnel* t = tunnel_to("127.0.0.1", hash + ":1", w); CHECK(t && w.empty()); CHECK(t == tunnel_to("127.0.0.1", hash + ":1", w)); CHECK(t != tunnel_to("127.0.0.1", hash + ":2", w));
    // sealed datagrams
    const std::string key = noise(32, 1), session = noise(8, 2); uint64_t n = 0; std::string out;
    for (size_t size : { size_t(4), size_t(5), size_t(1400), size_t(65000) }) { const std::string plain = noise(size, 3), pack = tunnel_seal(key, session, 7, plain); CHECK(pack.size() == size + 32 && pack.substr(0, 8) == session); CHECK(tunnel_unseal(key, pack, n, out) && n == 7 && out == plain);
        for (size_t i : { size_t(0), size_t(8), size_t(15), size_t(16), pack.size() - 17, pack.size() - 1 }) { std::string x = pack; x[i] ^= 1; CHECK(!tunnel_unseal(key, x, n, out), "changed at %zu", i); } CHECK(!tunnel_unseal(noise(32, 9), pack, n, out)); CHECK(!tunnel_unseal(key, pack.substr(0, pack.size() - 1), n, out)); }
    CHECK(tunnel_seal(key, session, 1, "aaaa") != tunnel_seal(key, session, 2, "aaaa")); CHECK(!tunnel_unseal(key, "", n, out)); CHECK(tunnel_seal("short", session, 1, "aaaa").empty());
    // the example of the server's tests: both sides make the same bytes
    std::string k(32, 0), s(8, 0); for (int i = 0; i < 32; i++) k[i] = (char)i; for (int i = 0; i < 8; i++) s[i] = (char)(0xA0 + i); std::string hex; for (unsigned char c : tunnel_seal(k, s, 1, std::string("\x17\x70\xC3\x50hello", 9))) { char b[3]; snprintf(b, 3, "%02x", c); hex += b; } printf("tunnel: example %s\n", hex.c_str());
    TunnelWindow v; CHECK(!v.take(0)); CHECK(v.take(1)); CHECK(!v.take(1)); CHECK(v.take(5)); CHECK(v.take(3)); CHECK(!v.take(3)); CHECK(v.take(1028)); CHECK(!v.take(4)); CHECK(!v.take(5)); CHECK(v.take(6)); CHECK(!v.take(6)); CHECK(v.take(100000)); CHECK(!v.take(1028)); CHECK(v.take(100000 - 1023)); CHECK(!v.take(100000 - 1024));
    { TunnelWindow q; std::vector<bool> had(6000); unsigned seed = 5; uint64_t top = 0; int wrong = 0; for (int i = 0; i < 200000; i++) { seed = seed * 1664525 + 1013904223; const uint64_t x = 1 + (uint64_t)i * 5900 / 200000 + (seed >> 24) % 90; const bool fresh = !had[x] && x + 1024 > top; if (q.take(x) != fresh) wrong++; if (fresh) { had[x] = true; top = std::max(top, x); } } CHECK(!wrong, "%d", wrong); }
    // nobody there: refused, with a reason, and soon
    std::string why; CHECK(tunnel_socket(t, 10060, why) == ~(uintptr_t)0 && why.find("invitation") != why.npos, "without a player: %s", why.c_str()); tunnel_as(t, player_key_make(), "0123456789abcdef");
    const double t0 = seconds(); CHECK(tunnel_socket(t, 10060, why) == ~(uintptr_t)0 && !why.empty()); CHECK(seconds() - t0 < 12, "%.1f s", seconds() - t0); CHECK(!tunnel_look("127.0.0.1", 1, out).empty());
}
static void against(const std::string& address, const std::string& text) {
    std::string w, got; Tunnel* t = tunnel_to(address, text, w); if (!t) { CHECK(false, "%s", w.c_str()); return; } tunnel_as(t, own_key, own_server); double t0 = seconds(); SOCKET s = tunnel_socket(t, 10073, w); CHECK(s != INVALID_SOCKET && w.empty(), "%s", w.c_str()); if (s == INVALID_SOCKET) return; printf("tunnel: connected in %.0f ms\n", (seconds() - t0) * 1000);
    std::string hash, other = text, seen; uint16_t port; tunnel_text(text, hash, port); CHECK(tunnel_look(address, port, seen).empty() && seen == text, "%s", seen.c_str());
    other[0] = other[0] == '0' ? '1' : '0'; { Tunnel* o = tunnel_to(address, other, w); tunnel_as(o, own_key, own_server); CHECK(tunnel_socket(o, 10073, w) == ~(uintptr_t)0 && w.find("Another server") == 0, "%s", w.c_str()); }
    CHECK(tunnel_socket(t, 10075, w) == ~(uintptr_t)0 && w.find("not running") != w.npos, "%s", w.c_str()); CHECK(tunnel_socket(t, 22, w) == ~(uintptr_t)0 && !w.empty(), "%s", w.c_str());
    // a stream: small ones back at once, then much in both directions, then an end that is passed on
    { std::vector<double> took; for (int i = 0; i < 300; i++) { t0 = seconds(); ::send(s, "ping", 4, 0); if (!all_of(s, 4, got) || got != "ping") { CHECK(false); break; } took.push_back(seconds() - t0); } std::sort(took.begin(), took.end()); if (!took.empty()) printf("tunnel: stream there and back %.2f ms, 99%% %.2f ms\n", took[took.size() / 2] * 1000, took[took.size() * 99 / 100] * 1000); }
    { const std::string much = noise(20 << 20, 4); t0 = seconds(); std::thread out([&] { size_t at = 0; while (at < much.size()) { const int k = ::send(s, much.data() + at, (int)std::min<size_t>(much.size() - at, 100000), 0); if (k <= 0) break; at += (size_t)k; } ::shutdown(s, SD_SEND); }); const bool ok = all_of(s, much.size(), got); out.join(); CHECK(ok && got == much); char c; const int last = ::recv(s, &c, 1, 0); CHECK(last == 0, "the end comes back: %d, %d", last, WSAGetLastError()); printf("tunnel: 20 MB there and back in %.2f s\n", seconds() - t0); } closesocket(s);
    { std::vector<std::thread> many; std::atomic<int> good{ 0 }; for (int i = 0; i < 16; i++) many.emplace_back([&, i] { std::string why, g; const SOCKET x = tunnel_socket(t, i & 1 ? 10073 : 10078, why); if (x == INVALID_SOCKET) { printf("%s\n", why.c_str()); return; } const std::string m = noise(200000, (unsigned)i); std::thread o([&] { ::send(x, m.data(), (int)m.size(), 0); }); if (all_of(x, m.size(), g) && g == m) good++; o.join(); closesocket(x); }); for (auto& x : many) x.join(); CHECK(good == 16, "%d", good.load()); }
    { const SOCKET x = tunnel_socket(t, 10060, w); if (x != INVALID_SOCKET) { ::send(x, "GET / HTTP/1.0\r\n\r\n", 18, 0); char b[64]; const int k = ::recv(x, b, 64, 0); CHECK(k > 8 && !memcmp(b, "HTTP/1.", 7), "%d", k); closesocket(x); } else CHECK(false, "%s", w.c_str()); }
    // datagrams of two sockets to two ports; the address they come from is the one they went to
    SOCKET u[2]; sockaddr_in to[2][2]{}, from{}; DWORD ms = 2000; for (int i = 0; i < 2; i++) { u[i] = ::socket(AF_INET, SOCK_DGRAM, 0); ::setsockopt(u[i], SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, 4); for (int j = 0; j < 2; j++) CHECK(tunnel_udp(t, u[i], (uint16_t)(50000 + j), &to[i][j])); }
    std::vector<char> b(65536); auto pass = [&](int i, int j, const std::string& m) { ::sendto(u[i], m.data(), (int)m.size(), 0, (sockaddr*)&to[i][j], sizeof to[i][j]); int n = sizeof from; const int k = ::recvfrom(u[i], b.data(), (int)b.size(), 0, (sockaddr*)&from, &n); return k == (int)m.size() && !memcmp(b.data(), m.data(), m.size()) && from.sin_port == to[i][j].sin_port; };
    for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) CHECK(pass(i, j, "hello " + std::to_string(i * 2 + j)), "socket %d port %d: %d", i, j, WSAGetLastError()); for (size_t size : { 1, 100, 1200, 1436, 1437, 1500, 4000, 16000, 60000 }) CHECK(pass(0, 0, noise(size, 7)), "%zu bytes", size);
    uint16_t local = ntohs(to[1][1].sin_port), real = 0; CHECK(tunnel_from(local, real) == t && real == 50001); CHECK(!tunnel_from(1, real));
    { std::vector<double> took; int lost = 0; for (int i = 0; i < 1000; i++) { t0 = seconds(); if (!pass(0, 0, noise(300, (unsigned)i))) lost++; else took.push_back(seconds() - t0); } std::sort(took.begin(), took.end()); CHECK(lost < 5, "%d", lost); if (!took.empty()) printf("tunnel: datagram there and back %.2f ms, 99%% %.2f ms, lost %d of 1000\n", took[took.size() / 2] * 1000, took[took.size() * 99 / 100] * 1000, lost); }
    { const SOCKET x = ::socket(AF_INET, SOCK_DGRAM, 0); ::setsockopt(x, SOL_SOCKET, SO_RCVTIMEO, (char*)&(ms = 300), 4); ::sendto(x, "hello", 5, 0, (sockaddr*)&to[0][0], sizeof to[0][0]); CHECK(::recv(x, b.data(), 100, 0) < 0, "a socket that is not the game's"); closesocket(x); } for (SOCKET x : u) closesocket(x);
}
// Between the client and the gateway: can cut all connections, stay shut, and lose datagrams.
struct Relay {
    SOCKET tcp, udp; sockaddr_in to{}; uint16_t port = 0; std::atomic<bool> shut{ false }, over{ false }; std::atomic<int> lose{ 0 }, made{ 0 }; std::mutex m; std::vector<SOCKET> open; std::list<std::thread> threads; // a list: the first one adds to it
    Relay(const std::string& address, uint16_t gate) {
        for (int tries = 0; tries < 50 && !port; tries++) take(address, gate); // a port that is free for both
        if (port) run(); }
    void take(const std::string& address, uint16_t gate) {
        to.sin_family = AF_INET; to.sin_port = htons(gate); inet_pton(AF_INET, address.c_str(), &to.sin_addr); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); int n = sizeof a; tcp = ::socket(AF_INET, SOCK_STREAM, 0); udp = ::socket(AF_INET, SOCK_DGRAM, 0);
        ::bind(tcp, (sockaddr*)&a, sizeof a); ::getsockname(tcp, (sockaddr*)&a, &n); port = ntohs(a.sin_port); ::listen(tcp, 16); if (::bind(udp, (sockaddr*)&a, sizeof a)) { port = 0; closesocket(tcp); closesocket(udp); } }
    void run() {
        threads.emplace_back([this] { for (;;) { const SOCKET c = ::accept(tcp, nullptr, nullptr); if (c == INVALID_SOCKET) return; if (shut) { closesocket(c); continue; } const SOCKET s = ::socket(AF_INET, SOCK_STREAM, 0); if (::connect(s, (sockaddr*)&to, sizeof to)) { closesocket(c); closesocket(s); continue; }
            made++; std::lock_guard g(m); open.push_back(c); open.push_back(s); for (int i = 0; i < 2; i++) threads.emplace_back([a = i ? s : c, b = i ? c : s] { char d[16384]; int k; while ((k = ::recv(a, d, sizeof d, 0)) > 0 && ::send(b, d, k, 0) == k) {} ::shutdown(b, SD_SEND); }); } });
        threads.emplace_back([this] { const SOCKET up = ::socket(AF_INET, SOCK_DGRAM, 0); ::connect(up, (sockaddr*)&to, sizeof to); sockaddr_in from{}; char d[65536]; unsigned n = 0; while (!over) { fd_set r; FD_ZERO(&r); FD_SET(udp, &r); FD_SET(up, &r); timeval t{ 0, 50000 }; if (::select(0, &r, nullptr, nullptr, &t) <= 0) continue;
            for (const SOCKET x : { udp, up }) if (FD_ISSET(x, &r)) { int f = sizeof from; const int k = x == udp ? ::recvfrom(udp, d, sizeof d, 0, (sockaddr*)&from, &f) : ::recv(up, d, sizeof d, 0); if (k <= 0 || shut || (lose && ++n % (unsigned)lose == 0)) continue; if (x == udp) ::send(up, d, k, 0); else ::sendto(udp, d, k, 0, (sockaddr*)&from, sizeof from); } } closesocket(up); }); }
    void cut() { std::lock_guard g(m); for (SOCKET s : open) ::shutdown(s, SD_BOTH); }
    ~Relay() { over = true; closesocket(tcp); cut(); for (auto& x : threads) x.join(); for (SOCKET s : open) closesocket(s); closesocket(udp); }
};
static void cut_off(const std::string& address, const std::string& text) {
    std::string hash, w; uint16_t gate; tunnel_text(text, hash, gate); Relay r(address, gate); Tunnel* t = tunnel_to("127.0.0.1", hash + ":" + std::to_string(r.port), w); CHECK(r.port && t, "%s", w.c_str()); if (!r.port || !t) return; tunnel_as(t, own_key, own_server);
    const SOCKET u = ::socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in to{}; DWORD ms = 20; ::setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, 4); CHECK(tunnel_udp(t, u, 50000, &to)); int number = 0;
    auto until = [&](double most) { const double t0 = seconds(); while (seconds() - t0 < most) { const std::string m = "n" + std::to_string(++number); ::sendto(u, m.data(), (int)m.size(), 0, (sockaddr*)&to, sizeof to); char b[100]; const int k = ::recv(u, b, sizeof b, 0); if (k == (int)m.size() && !memcmp(b, m.data(), m.size())) return seconds() - t0; } return -1.0; };
    CHECK(until(5) >= 0); const int before = r.made;
    r.cut(); Sleep(100); double back = until(10); CHECK(back >= 0 && r.made > before, "%.1f s, %d connections", back, r.made.load()); printf("tunnel: cut off, back after %.2f s\n", back + 0.1);
    r.shut = true; r.cut(); Sleep(4000); r.shut = false; back = until(15); CHECK(back >= 0, "after 4 s without a way"); printf("tunnel: 4 s without a way, back %.2f s after it\n", back);
    r.lose = 10; int got = 0; for (int i = 0; i < 300; i++) if (const double x = until(0.03); x >= 0) got++; CHECK(got > 200 && got < 300, "%d of 300 with every tenth lost", got); r.lose = 0; CHECK(until(1) >= 0);
    std::string why; const SOCKET s = tunnel_socket(t, 10073, why); CHECK(s != INVALID_SOCKET, "%s", why.c_str()); if (s != INVALID_SOCKET) { ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&(ms = 3000), 4); ::send(s, "x", 1, 0); char b[4]; CHECK(::recv(s, b, 1, 0) == 1); r.cut(); const int k = ::recv(s, b, 1, 0); CHECK(k <= 0 && !(k < 0 && WSAGetLastError() == WSAETIMEDOUT), "a stream that was cut ends"); closesocket(s); }
    closesocket(u); }
// Who gets in: only a player of the list, who signs with their own key for this server; and no longer than they are in it
static void who(const std::string& address, const std::string& text) {
    std::string hash, w; uint16_t gate; tunnel_text(text, hash, gate); std::list<Relay> ways; auto way = [&]() -> Tunnel* { ways.emplace_back(address, gate); return tunnel_to("127.0.0.1", hash + ":" + std::to_string(ways.back().port), w); }; // a relay each: they are tunnels of their own
    auto refused = [&](Tunnel* t, const char* text2, const char* what) { const SOCKET s = tunnel_socket(t, 10073, w); CHECK(s == INVALID_SOCKET && w.find(text2) != w.npos, "%s: %s", what, w.c_str()); if (s != INVALID_SOCKET) closesocket(s); };
    auto echo = [&](SOCKET s) { char b; ::send(s, "x", 1, 0); return ::recv(s, &b, 1, 0) == 1; }; const char* const no = "not on this server's list";
    { Tunnel* t = way(); refused(t, "needs an invitation", "nobody"); tunnel_as(t, player_key_make(), own_server); refused(t, no, "a key that is not in the list"); }
    { Tunnel* t = way(); tunnel_as(t, own_key, "0123456789abcdef"); refused(t, no, "signed for another server"); }
    // the entrance needs no proof: that is where one becomes a player
    { ServerEntry e; ServerInfo i; const ServerRoute r = tunnel_route(address, text); w = server_look(address, e, i, r); CHECK(w.empty() && e.id == own_server && i.version == kServerVersion, "%s", w.c_str()); w = server_info(e, i, r); CHECK(w.empty(), "%s", w.c_str());
      const std::filesystem::path access = people.parent_path().parent_path().parent_path() / "access.json"; CHECK(host_access_set(access, false, "", "", "").empty()); // the join tests leave it open
      JoinAnswer j; const std::string k = player_key_make(); w = server_join(e, "", "Closed_1", k, &j, r); CHECK(j.why == Join::closed, "%s", w.c_str()); CHECK(host_access_set(access, true, "", "", "").empty());
      w = server_join(e, "", "Tunnel_2", k, &j, r); CHECK(j.why == Join::ok, "%s", w.c_str()); Tunnel* t = way(); tunnel_as(t, k, own_server); const SOCKET s = tunnel_socket(t, 10073, w); CHECK(s != INVALID_SOCKET && echo(s), "an open server lets in who has just joined: %s", w.c_str()); if (s != INVALID_SOCKET) closesocket(s);
      CHECK(host_access_set(access, false, "", "", "").empty() && host_player_remove(people, "Tunnel_2").empty()); }
    // a ban ends what is open, both kinds
    { Tunnel* t = way(); tunnel_as(t, own_key, own_server); const SOCKET s = tunnel_socket(t, 10073, w), u = ::socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in to{}; DWORD ms = 6000; ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, 4); ms = 100; ::setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, 4); CHECK(s != INVALID_SOCKET && echo(s), "%s", w.c_str()); CHECK(tunnel_udp(t, u, 50000, &to));
      auto passes = [&](double most) { const double t0 = seconds(); while (seconds() - t0 < most) { ::sendto(u, "x", 1, 0, (sockaddr*)&to, sizeof to); char b[8]; if (::recv(u, b, sizeof b, 0) == 1) return true; } return false; }; CHECK(passes(5));
      CHECK(host_player_ban(people, "Tunnel_1", true).empty()); const double t0 = seconds(); char b; const int k = ::recv(s, &b, 1, 0); CHECK(k == 0 || (k < 0 && WSAGetLastError() != WSAETIMEDOUT), "the stream ends: %d", k); printf("tunnel: banned, the stream ended after %.1f s\n", seconds() - t0); closesocket(s);
      Sleep(1500); while (::recv(u, &b, 1, 0) > 0) {} CHECK(!passes(1.5), "datagrams of a banned player"); refused(t, no, "banned"); CHECK(host_player_ban(people, "Tunnel_1", false).empty()); const SOCKET again = tunnel_socket(t, 10073, w); CHECK(again != INVALID_SOCKET && echo(again), "let in again: %s", w.c_str()); if (again != INVALID_SOCKET) closesocket(again); CHECK(passes(20), "datagrams too"); closesocket(u); }
}
void test_tunnel(std::atomic<int>& c, std::atomic<int>& f) {
    checks = &c; failures = &f; WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd); alone();
    { TunnelEar e; CHECK(!e.interrupted(500000)); e.heard(500000); CHECK(!e.interrupted(500001), "the first word is no return"); for (uint64_t t = 510000; t <= 540000; t += 10000) e.heard(t); CHECK(!e.interrupted(540001), "a word every 10 s: a line that holds");
      CHECK(!e.interrupted(556000), "silent: whose line it is cannot be known"); e.heard(556000); CHECK(e.interrupted(556000) && e.interrupted(568000), "16 s without a word, and it answers again"); CHECK(!e.interrupted(575000), "silent again"); for (uint64_t t = 566000; t <= 616000; t += 10000) e.heard(t); CHECK(!e.interrupted(617000), "long over");
      e.heard(700000); e.began(700050); CHECK(!e.interrupted(700100), "no line was there before WARZONE"); e.heard(710000); CHECK(!e.interrupted(710001)); e.heard(730000); CHECK(e.interrupted(730001), "but this one was cut"); }
    const char* e = getenv("KZ_TEST_TUNNEL"); if (!e) { printf("tunnel: not against a server (KZ_TEST_TUNNEL)\n"); return; }
    const std::string s = e; const size_t space = s.find(' '), folder = s.find(' ', space + 1); CHECK(folder != s.npos, "KZ_TEST_TUNNEL has no server folder"); if (folder == s.npos) return; const std::string address = s.substr(0, space), text = s.substr(space + 1, folder - space - 1); const std::filesystem::path there = std::filesystem::u8path(s.substr(folder + 1));
    std::string root, w = net_root_read(there / "SVO/static/SSL/MultiServer_rootca.pem", root); CHECK(w.empty(), "%s", w.c_str()); own_server = server_id(root); own_key = player_key_make(); people = there / "Horizon/static/players.json"; host_player_remove(people, "Tunnel_1"); HostPlayer me{ "Tunnel_1", player_key_public(own_key) }; w = host_player_put(people, me); CHECK(w.empty(), "%s", w.c_str());
    against(address, text); cut_off(address, text); who(address, text); host_player_remove(people, "Tunnel_1"); }
