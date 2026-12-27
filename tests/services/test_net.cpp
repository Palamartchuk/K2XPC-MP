// Tests of online play; part of test.cpp, whose helpers they use. "net", "strangers" and "rpcn" run only when they are asked for by name: the first two because the runtime decides once
// whether it is offline, the last because it needs an account (KZ_TEST_RPCN).
#ifdef _WIN32
#include "../../runtime/src/local_server.h"
#include "../../runtime/src/net_settings.h"
#include "../../runtime/src/friends.h"
#include <fstream>
#include <iterator>
#include <sstream>
#include <winsock2.h>

static bool by_name(const char* test) { const bool r = only && !strcmp(only, test); if (!r) printf("  not asked for\n"); return r; }
// Online play against sockets of this process; only with "net" as the test's name, because the runtime decides once whether it is offline
static u32 guest_to(u32 ip, u16 port) { u32 a = galloc(16); st8(P(a), 16); st8(P(a + 1), 2); st16(P(a + 2), port); st32(P(a + 4), ip); return a; }
PPU_FUNC(sub_004B1118); PPU_FUNC(sub_00A6152C); // game_fixes.cpp
static void test_net() {
    if (!by_name("net")) return;
    const u32 v = galloc(4), a = galloc(16), al = galloc(4), buf = galloc(4096), rd = galloc(128), wr = galloc(128), tv = galloc(16);
    auto err = [] { return ld32(P(lib("_sys_net_errno_loc"))); };
    auto opt = [&](u32 s, u32 l, u32 o, u32 x) { st32(P(v), x); return lib("setsockopt", s, l, o, v, 4); };
    auto wait = [&](u32 s, bool write, u32 ms) {
        memset(P(rd), 0, 128); memset(P(wr), 0, 128); st32(P((write ? wr : rd) + (s >> 5) * 4), 1u << (s & 31));
        st64(P(tv), ms / 1000); st64(P(tv + 8), ms % 1000 * 1000); return lib("socketselect", s + 1, rd, wr, 0, tv);
    };
    CHECK(!lib("cellNetCtlInit")); CHECK(!lib("cellNetCtlGetState", v) && ld32(P(v)) == 3); CHECK(!lib("cellNetCtlGetInfo", 19, buf));
    const u32 dns = lib("inet_addr", buf); CHECK(dns == 0xC0000235, "%s", (char*)P(buf));
    // TCP: listen, a connection that does not block, data both ways, the end of it
    const u32 l = lib("socket", 2, 1, 0); CHECK((s32)l > 0); CHECK(!lib("bind", l, guest_to(0, 0), 16)); CHECK(!lib("listen", l, 4)); CHECK(!net_online(), "nobody signed in yet");
    CHECK(!lib("getsockname", l, a, al)); const u16 port = ld16(P(a + 2));
    CHECK(port && ld8(P(a)) == 16 && ld8(P(a + 1)) == 2 && ld32(P(al)) == 16);
    const u32 c = lib("socket", 2, 1, 0); CHECK(!opt(c, 0xFFFF, 0x1100, 1)); CHECK(!opt(c, 6, 1, 1));
    CHECK(lib("recv", c, buf, 10, 0) == ~0u && err() == 57, "not connected: %u", err());
    CHECK(lib("connect", c, guest_to(0x7F000001, port), 16) == ~0u && err() == 36, "in progress: %u", err());
    CHECK(wait(c, true, 2000) == 1); const u32 d = lib("accept", l, a, al); CHECK((s32)d > 0 && ld32(P(a + 4)) == 0x7F000001); CHECK(net_online(), "connected: no cheats");
    CHECK(lib("recv", c, buf, 10, 0) == ~0u && err() == 35, "nothing yet: %u", err()); CHECK(wait(c, false, 30) == 0 && !ld32(P(rd)));
    strcpy((char*)P(buf), "killzone"); CHECK(lib("send", d, buf, 9, 0) == 9);
    CHECK(wait(c, false, 2000) == 1 && ld32(P(rd + (c >> 5) * 4)) == 1u << (c & 31)); memset(P(buf), 0, 16);
    CHECK(lib("recv", c, buf, 4096, 0) == 9 && !strcmp((char*)P(buf), "killzone"));
    { // memory the renderer has protected: the first access by the program lifts it (gpu/watch.cpp), one by Windows would not
        const u32 page = mem_alloc(4096, 4096); static u8* at; at = P(page); strcpy((char*)at, "helghast"); DWORD was;
        void* lift = AddVectoredExceptionHandler(1, [](EXCEPTION_POINTERS* e) -> LONG { const auto& x = *e->ExceptionRecord; DWORD w; return x.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && (u8*)x.ExceptionInformation[1] >= at && (u8*)x.ExceptionInformation[1] < at + 4096 && VirtualProtect(at, 4096, PAGE_READWRITE, &w) ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH; });
        VirtualProtect(at, 4096, PAGE_NOACCESS, &was); CHECK(lib("send", d, page, 9, 0) == 9, "sent from protected memory: %u", err()); CHECK(wait(c, false, 2000) == 1); memset(at, 0, 16);
        VirtualProtect(at, 4096, PAGE_READONLY, &was); CHECK(lib("recv", c, page, 4096, 0) == 9 && !strcmp((char*)at, "helghast"), "received into protected memory: %u", err());
        CHECK(lib("send", d, buf, 9, 0) == 9 && wait(c, false, 2000) == 1 && lib("recv", c, page, 16, 0) == 9, "the connection still works"); RemoveVectoredExceptionHandler(lift); }
    CHECK(!lib("socketclose", d));
    CHECK(wait(c, false, 2000) == 1); CHECK(lib("recv", c, buf, 10, 0) == 0, "the other side closed"); CHECK(!lib("socketclose", c)); CHECK(!net_online(), "signed out");
    CHECK(!lib("socketclose", l)); CHECK(lib("socketclose", l) == ~0u && err() == 9);
    { // closed without an answer: an error, not the end of the data
        const u32 l2 = lib("socket", 2, 1, 0), c2 = lib("socket", 2, 1, 0); lib("bind", l2, guest_to(0, 0), 16); lib("listen", l2, 4); lib("getsockname", l2, a, al); CHECK(!lib("connect", c2, guest_to(0x7F000001, ld16(P(a + 2))), 16));
        const u32 d2 = lib("accept", l2, a, al); CHECK(lib("send", c2, buf, 5, 0) == 5 && lib("recv", d2, buf, 5, 0) == 5); lib("socketclose", d2); CHECK(lib("recv", c2, buf, 10, 0) == ~0u && err() == 54, "%u", err()); lib("socketclose", c2); lib("socketclose", l2); }
    // nobody listens there any more: BSD shows a failed connection as writable
    const u32 r = lib("socket", 2, 1, 0); opt(r, 0xFFFF, 0x1100, 1); lib("connect", r, guest_to(0x7F000001, port), 16);
    CHECK(wait(r, true, 5000) == 1); CHECK(lib("send", r, buf, 1, 0) == ~0u); lib("socketclose", r);
    // UDP, and a name asked of the console's DNS server the way the Medius library does it
    const u32 u = lib("socket", 2, 2, 0), w = lib("socket", 2, 2, 0); CHECK(!lib("bind", u, guest_to(0, 0), 16));
    lib("getsockname", u, a, al); const u32 to = guest_to(0x7F000001, ld16(P(a + 2))); CHECK(lib("sendto", w, buf, 100, 0, to, 16) == 100);
    CHECK(wait(u, false, 2000) == 1); st32(P(al), 16);
    CHECK(lib("recvfrom", u, buf, 40, 0, a, al) == 40, "a datagram is cut to the buffer");
    auto ask = [&](const char* host) { // the address, 0 for "no such name"
        u8* q = P(buf); memset(q, 0, 512); q[0] = 0x12; q[1] = 0x34; q[2] = 1; q[5] = 1; u32 n = 12;
        for (const char* s = host; *s;) {
            const char* e = strchr(s, '.'); if (!e) e = s + strlen(s);
            q[n++] = (u8)(e - s); memcpy(q + n, s, e - s); n += (u32)(e - s); s = *e ? e + 1 : e;
        }
        n++; q[n + 1] = 1; q[n + 3] = 1; n += 4;
        CHECK(lib("sendto", w, buf, n, 0, guest_to(dns, 53), 16) == n); CHECK(wait(w, false, 2000) == 1);
        const u32 g = lib("recvfrom", w, buf, 512, 0, a, al);
        CHECK(ld32(P(a + 4)) == dns && ld16(P(a + 2)) == 53 && q[0] == 0x12 && q[1] == 0x34, "the answer comes from who was asked");
        return q[7] ? ld32(q + g - 4) : (q[3] & 15) == 3 ? 0u : ~0u;
    };
    CHECK(ask("killzoneps3.online.scee.com") == 0x7F000001); CHECK(ask("example.com") == 0, "other names are not looked up"); CHECK(ask("notscee.com") == 0);
    CHECK(lib("sendto", w, buf, 4, 0, guest_to(0x08080808, 53), 16) == ~0u && err() == 51, "nothing leaves the local network");
    const u32 t = lib("socket", 2, 1, 0); CHECK(lib("connect", t, guest_to(0x01010101, 80), 16) == ~0u && err() == 51);
    lib("socketclose", t); lib("socketclose", u); lib("socketclose", w);
    const u32 h = lib("gethostbyname", gstr("killzoneps3.online.scee.com"));
    CHECK(h && ld32(P(h + 12)) == 4 && ld32(P(ld32(P(ld32(P(h + 16)))))) == 0x7F000001); CHECK(!lib("gethostbyname", gstr("example.com")));
    // signing in: the ticket arrives as event 255 on the game's thread
    u32 size = 0;
    CHECK(!lib("sceNpManagerRegisterCallback", callback<5>([&](PPUContext& ctx) -> u64 { CHECK(ARG(0) == 255 && ARG(2) == 0x77); size = ARG(1); return 0; }), 0x77));
    st16(P(v), 2); st16(P(v + 2), 1);
    CHECK(!lib("sceNpManagerRequestTicket2", 0, v, gstr("EP9000-BCES00081_00"), 0, 0, 0, 0)); CHECK(!size); lib("cellSysutilCheckCallback");
    CHECK(size > 0); st32(P(al), 0); CHECK(!lib("sceNpManagerGetTicket", 0, al) && ld32(P(al)) == size);
    CHECK(!lib("sceNpManagerGetTicket", buf, al)); CHECK(size == 8u + ld16(P(buf + 6)), "the length in its header");
    CHECK(ld16(P(buf)) == 0x2101, "%04X", ld16(P(buf))); CHECK(ld16(P(buf + 8)) == 0x3000);
    { PPUContext c{}; memset(P(buf), 0, 64); st32(P(buf + 8), buf + 16); c.r[3] = buf; sub_004B1118(c, g_mem); CHECK(c.r[3] == buf, "no party left: nobody is joined, and address 0 is not read"); }
    { // closing the game from the menus after a match: the weapon's name for the next level, at +23336, was in memory that is gone by then
      const u32 o = galloc(0x6000), s = galloc(64), none = galloc(16), was = ld32(P(0x011B0830)); st32(P(0x011B0830), none);
      auto end = [&](u32 name) { memset(P(o), 0, 0x6000); st32(P(s), 9); st32(P(none), 5); for (u32 i : { 23312u, 23316u, 23328u }) st32(P(o + i), s); st32(P(o + 23336), name); PPUContext c = self(); c.r[1] -= 0x400; c.r[3] = o; sub_00A6152C(c, g_mem); };
      CHECK(!readable(0x308A24F0)); end(0x308A24F0); CHECK(ld32(P(s)) == 6 && ld32(P(none)) == 5, "%u %u: the others are counted down, the empty one is as before", ld32(P(s)), ld32(P(none)));
      end(s); CHECK(ld32(P(s)) == 5 && ld32(P(none)) == 5, "%u %u: a name that is there is counted down itself", ld32(P(s)), ld32(P(none))); st32(P(0x011B0830), was); }
    st32(P(al), 7); CHECK(!lib("sceNpBasicAddPlayersHistoryAsync", a, 1, 0, al) && !ld32(P(al)), "no request left open: the game would wait for its end");
    { // friends and blocked players: from the file, and to it when the game adds or blocks somebody
        const fs::path u = fs_user_root(); fs::remove(u / "friends.json"); std::vector<u32> told; const u32 list = buf, info = buf + 64, id = buf + 700;
        auto npid = [&](u32 at, const char* name) { memset(P(at), 0, 36); strcpy((char*)P(at), name); return at; }; auto count = [&](const char* f) { st32(P(al), 99); lib(f, al); return ld32(P(al)); };
        CHECK(!lib("sceNpBasicRegisterContextSensitiveHandler", 0, callback<6>([&](PPUContext& ctx) -> u64 { CHECK(ARG(3) == 0x55); told.push_back(ARG(0)); return 0; }), 0x55));
        CHECK(count("sceNpBasicGetFriendListEntryCount") == 0 && count("sceNpBasicGetBlockListEntryCount") == 0); CHECK(lib("sceNpBasicGetFriendListEntry", 0, list), "nobody is there"); CHECK((u32)lib("sceNpBasicGetEvent", al, info, 0, 0) == 0x8002A66E);
        CHECK(!lib("sceNpBasicAddFriend", npid(id, "Anna"), 0, 0) && !lib("sceNpBasicAddBlockListEntry", npid(id, "Troll_1"))); CHECK(count("sceNpBasicGetFriendListEntryCount") == 1 && count("sceNpBasicGetBlockListEntryCount") == 1);
        CHECK(!lib("sceNpBasicGetFriendListEntry", 0, list) && !strcmp((char*)P(list), "Anna")); CHECK(!lib("sceNpBasicGetBlockListEntry", 0, list) && !strcmp((char*)P(list), "Troll_1")); memset(P(info), 0xEE, 400);
        CHECK(!lib("sceNpBasicGetFriendPresenceByIndex", 0, info, info + 216, 0) && !strcmp((char*)P(info), "Anna") && !strcmp((char*)P(info + 36), "Anna") && !ld8(P(info + 88)) && !ld32(P(info + 216)) && ld8(P(info + 220)) == 0xEE); CHECK(lib("sceNpBasicGetFriendPresenceByIndex", 1, info, 0, 0));
        lib("cellSysutilCheckCallback"); CHECK(!told.empty(), "the handler is told"); std::string events; for (int i = 0; i < 9 && !lib("sceNpBasicGetEvent", al, info, 0, 0); i++) events += std::to_string(ld32(P(al))) + " "; CHECK(events == "1 11 ", "%s", events.c_str());
        npid(id, "Anna"); npid(id + 36, "Bobby"); npid(id + 72, "Tester_1"); CHECK(!lib("sceNpBasicAddPlayersHistoryAsync", id, 3, 0, al)); const Friends f = friends_read(u); CHECK(f.met.size() == 1 && f.met[0].name == "Bobby", "friends and the player's own name are not among those met"); }
    { // the list of friends who play, asked for behind the game's back, when the line fails: the game deletes it, or its owner waits for it before it signs out
        constexpr u32 SENDER = 0xF21224, NP = 0xF21220, LIST = 0xF20F84, OWNER_CLASS = 0xFAF948; enum { WAITING = 0, READY = 1, ENDING = 2 };
        friends_add(fs_user_root(), "Anna"); const u32 m = galloc(512), o = galloc(16), list = galloc(20), array = galloc(8), kind = galloc(48); memset(P(m), 0, 512); u32 state = READY, asked = 0, made = 0, given_back = 0;
        const std::pair<u32, u32> was[] = { { OWNER_CLASS + 20, ld32(P(OWNER_CLASS + 20)) }, { OWNER_CLASS + 84, ld32(P(OWNER_CLASS + 84)) }, { OWNER_CLASS + 88, ld32(P(OWNER_CLASS + 88)) } };
        st32(P(OWNER_CLASS + 20), callback<0>([&](PPUContext&) -> u64 { return state; })); st32(P(kind + 20), callback<1>([&](PPUContext& ctx) -> u64 { CHECK(ARG(0) == list && ld32(P(list)) == kind, "asked of a list that is there"); asked++; return WAITING; }));
        st32(P(OWNER_CLASS + 84), callback<2>([&](PPUContext&) -> u64 { made++; st32(P(list), kind); st32(P(array), list); st32(P(m + 236), 1); st32(P(LIST), list); return list; })); auto gone = [&] { memset(P(list), 0, 20); st32(P(array), 0); st32(P(m + 236), 0); st32(P(LIST), 0); };
        st32(P(OWNER_CLASS + 88), callback<3>([&](PPUContext& ctx) -> u64 { CHECK(ARG(1) == list && ld32(P(list)) == kind, "a list that is there is given back"); given_back++; gone(); return 0; }));
        auto sign_in = [&] { state = READY; st32(P(m), OWNER_CLASS); st32(P(m + 240), array); st32(P(m + 252), 1); st32(P(NP), 1); st32(P(o + 12), m); st32(P(SENDER), o); }; auto sign_out = [&] { st32(P(SENDER), 0); st32(P(NP), 0); }; auto frame = [] { lib("cellSysutilCheckCallback"); };
        sign_in(); frame(); frame(); CHECK(made == 1 && asked == 1 && !given_back, "%u %u %u", made, asked, given_back); gone(); frame(); frame(); CHECK(made == 1 && asked == 1 && !given_back, "the game has deleted it: not asked again, not given back"); // stopped the game: address 14
        sign_out(); frame(); sign_in(); frame(); frame(); CHECK(made == 2 && asked == 2, "signed in again: %u %u", made, asked); state = ENDING; frame(); CHECK(given_back == 1 && asked == 2, "its owner ends: given back at once"); frame(); CHECK(made == 2 && given_back == 1, "and no other asked for");
        sign_out(); frame(); for (auto [at, v] : was) st32(P(at), v); friends_remove(fs_user_root(), "Anna"); }
    CHECK(!lib("sceNpManagerGetNpId", a) && !strcmp((char*)P(a), "Tester_1"));
}
// The file of friends, blocked players and players met: what the launcher and the game do to it
static void test_friends() {
    const fs::path d = fs_user_root() / fs::u8path("friends \xC3\xA1rea"), p = d / "friends.json"; fs::remove_all(d); std::string wrong = "x";
    auto put = [&](const std::string& s) { fs::create_directories(d); FILE* o = _wfopen(p.c_str(), L"wb"); if (o) { fwrite(s.data(), 1, s.size(), o); fclose(o); } };
    CHECK(friends_read(d, &wrong).friends.empty() && wrong.empty(), "no file: no friends, and nothing wrong");
    CHECK(friends_met(d, "Anna", "AB12-CD34").empty() && friends_met(d, "Bobby").empty()); Friends f = friends_read(d); CHECK(f.met.size() == 2 && f.met[0].name == "Bobby" && f.met[0].when > 1700000000 && f.met[1].mark == "AB12-CD34");
    CHECK(friends_add(d, "ANNA").empty()); f = friends_read(d); CHECK(f.friends.size() == 1 && f.friends[0].mark == "AB12-CD34" && f.met.size() == 1, "the mark comes from the players met");
    CHECK(friends_add(d, "anna").empty() && friends_read(d).friends.size() == 1, "the same name once"); CHECK(friends_block(d, "Anna").empty()); f = friends_read(d); CHECK(f.friends.empty() && f.blocked.size() == 1 && f.blocked[0].mark == "AB12-CD34");
    CHECK(friends_met(d, "Anna").empty() && friends_read(d).met.size() == 1, "a blocked player is not offered as met"); CHECK(!friends_remove(d, "Anna").empty() && friends_unblock(d, "Anna").empty() && !friends_unblock(d, "Anna").empty());
    for (const char* s : { "", "ab", "12345678901234567", "a b c", "a\"b\\c", "\xC3\xA1\xC3\xA1" }) CHECK(!friends_add(d, s).empty(), "%s", s); CHECK(friends_add(d, "Carla", "no mark").empty() && friends_read(d).friends[0].mark.empty());
    for (int i = 1; i < 100; i++) friends_add(d, "p" + std::to_string(1000 + i)); CHECK(friends_read(d).friends.size() == 100 && !friends_add(d, "one_more").empty()); for (int i = 0; i < 55; i++) friends_met(d, "m" + std::to_string(100 + i)); f = friends_read(d); CHECK(f.met.size() == 50 && f.met[0].name == "m154");
    put("{\"version\":1,\"new\":[1,{\"a\":\"b\\\"c\"},null,-2.5e3],\"friends\":[{\"name\":\"Dora\",\"mark\":\"\",\"x\":true},{\"name\":\"bad\\u0041\"},{\"name\":\"dora\"}]}"); f = friends_read(d, &wrong); CHECK(wrong.empty() && f.friends.size() == 1 && f.friends[0].name == "Dora");
    const std::string deep(5000, '['); for (const std::string& s : { std::string("{"), std::string("[]"), std::string("{\"friends\":[{\"name\":\"Ann"), "{\"x\":" + deep, std::string("{} x"), std::string("\0\0", 2), std::string() }) { put(s); f = friends_read(d, &wrong); CHECK(f.friends.empty() && !wrong.empty(), "%.20s", s.c_str()); }
    put("{broken"); CHECK(friends_add(d, "Anna").empty() && fs::exists(d / "friends.json.bad") && friends_read(d, &wrong).friends.size() == 1 && wrong.empty()); fs::remove_all(d);
}
// The online settings as the launcher writes them and net.cpp reads them
static void test_net_settings() {
    const fs::path d = fs_user_root() / fs::u8path("online \xC3\xA1rea"), f = d / "online.cfg"; NetSettings a, b; fs::remove_all(d); fs::create_directories(d);
    auto put = [&](const fs::path& p, const std::string& s) { FILE* o = _wfopen(p.c_str(), L"wb"); if (o) { fwrite(s.data(), 1, s.size(), o); fclose(o); } };
    auto problem = [&](const std::string& s) { put(f, s); NetSettings n; return net_settings_read(f, n); };
    CHECK(!net_settings_read(d / "missing.cfg", b).empty());
    a.server = 0xC0A8000A; a.name = "Tester_1"; a.region = "br"; a.log = true; CHECK(net_settings_write(f, a)); CHECK(net_settings_read(f, b).empty());
    CHECK(b.server == a.server && b.name == a.name && b.region == a.region && b.log && b.ca.empty() && b.key.empty());
    CHECK(problem("server = 127.0.0.1\r\n# a comment\r\n\r\nname=abc\r\n").empty()); CHECK(!problem("name = abc\n").empty(), "no server"); CHECK(!problem("server = 127.0.0.1\nother = 1\n").empty(), "unknown entry");
    for (const char* ip : { "8.8.8.8", "172.32.0.1", "192.169.0.1" }) CHECK(!problem(std::string("server = ") + ip + "\n").empty(), "%s without a sign-in", ip);
    { NetSettings n; n.server = 0x08080808; n.rpcn = { "rpcn.test:31313", "Tester_2", rpcn_secret("test"), "0123ABCD", std::string(64, 'a') }; CHECK(n.rpcn.secret == "3FDD0D3D9F6FFD430AFFCACF79936AD76B02E6E0B81CBA0F14F878BAC1E046B2"); // Python's hashlib says the same
      std::string lots; for (int i = 0; i < 150; i++) lots += (char)('A' + i % 26); CHECK(rpcn_secret(lots) == "4F5679F4087A18BB8F54DD621633590362E449357DDAB181924F77D58B9CED5B");
      CHECK(net_settings_write(f, n)); NetSettings r; CHECK(net_settings_read(f, r).empty() && r.name == "Tester_2" && r.rpcn.host == n.rpcn.host && r.rpcn.secret == n.rpcn.secret && r.rpcn.token == n.rpcn.token && r.rpcn.pin == n.rpcn.pin);
      std::ifstream in(f); const std::string all((std::istreambuf_iterator<char>(in)), {}); CHECK(all.find(n.rpcn.secret) == all.npos && all.find(n.rpcn.token) == all.npos, "readable on disk"); in.close();
      CHECK(!problem("server = 127.0.0.1\nrpcn = a.test\nrpcn_user = Tester_2\nrpcn_secret = 00112233\n").empty(), "somebody else's secret");
      // what this PC cannot read is written back as it was, and gives way to a new sign-in
      const std::string other = "server = 127.0.0.1\nrpcn = a.test\nrpcn_user = Tester_2\nrpcn_secret = 00112233\nrpcn_token = 44556677\nrpcn_cert = " + std::string(64, 'B') + "\n"; auto text = [&] { std::ifstream i(f); return std::string((std::istreambuf_iterator<char>(i)), {}); };
      CHECK(!problem(other).empty()); net_settings_read(f, r); r.server = 0x7F000002; CHECK(net_settings_write(f, r)); CHECK(text().find("rpcn_secret = 00112233\nrpcn_token = 44556677\n") != std::string::npos && text().find("127.0.0.2") != std::string::npos);
      net_settings_read(f, r); r.rpcn.secret = n.rpcn.secret; CHECK(net_settings_write(f, r) && text().find("00112233") == std::string::npos && text().find("44556677") == std::string::npos); CHECK(net_settings_read(f, r).empty() && r.rpcn.pin == std::string(64, 'b'), "a certificate in capitals");
      const std::string sealed = "server = 127.0.0.1\nrpcn = a.test\nrpcn_secret = " + rpcn_seal("x") + "\n", pin = "rpcn_cert = " + std::string(64, 'a') + "\n", user = "rpcn_user = Tester_2\n"; CHECK(problem(sealed + user + pin).empty()); CHECK(!problem(sealed + user).empty(), "no certificate"); CHECK(!problem(sealed + pin).empty(), "no name"); }
    CHECK(problem("\xEF\xBB\xBF# from an editor\nserver = 127.0.0.1\n").empty(), "a byte order mark");
    { const fs::path c = d / "C# x"; fs::create_directories(c); put(c / "k.bin", std::string(96, 'k')); put(f, "server = 127.0.0.1\nkey = C# x/k.bin\n"); NetSettings n; CHECK(net_settings_read(f, n).empty() && n.key.size() == 96, "# in a folder's name");
      put(f, "ca = C:\\\xE1rea\\root.pem\nserver = 127.0.0.1\nname = After\n"); CHECK(!net_settings_read(f, n).empty() && n.name == "After" && n.server == 0x7F000001, "the lines after a bad one");
      HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr); CHECK(!net_settings_read(f, n).empty() && n.unread, "used by another program"); CloseHandle(h); net_settings_read(d / "missing.cfg", n); CHECK(!n.unread); }
    for (const char* ip : { "127.0.0.1", "10.1.2.3", "172.16.0.1", "172.31.9.9", "192.168.1.2", "169.254.1.1", "8.8.8.8" }) CHECK(net_server_problem(ip).empty(), "%s", ip);
    for (const char* ip : { "", "0.0.0.0", "224.0.0.1", "255.255.255.255", "1.2.3", "server", "192.168.0.10 ", "::1" }) CHECK(!net_server_problem(ip).empty(), "\"%s\"", ip);
    for (const char* n : { "abc", "Tester-1_x", "0123456789abcdef" }) CHECK(net_name_problem(n).empty(), "%s", n);
    for (const char* n : { "", "ab", "0123456789abcdefg", "with space", "caf\xC3\xA9" }) CHECK(!net_name_problem(n).empty(), "\"%s\"", n);
    // certificates: made for this test, RSA 1024 (their keys were thrown away): a root as .pem and .der, one signed with SHA-256, one that is not a root, and one that is too large
    static const char pem[] = "-----BEGIN CERTIFICATE-----\n"
        "MIICCDCCAXGgAwIBAgIUHsRqWA9BUYnFCSk07EL1UkzJU74wDQYJKoZIhvcNAQEF\n"
        "BQAwFTETMBEGA1UEAwwKSzJYUEMgdGVzdDAgFw0yNjEyMjQwMzI0MDJaGA8yMTI2\n"
        "MTEzMDAzMjQwMlowFTETMBEGA1UEAwwKSzJYUEMgdGVzdDCBnzANBgkqhkiG9w0B\n"
        "AQEFAAOBjQAwgYkCgYEA1mWkSVOQP76Fv5Ktpj+MVHk2s8uCJ80InvRcODte7+hI\n"
        "KJAWS2bHAIfP92TSy3FTqTGMva8nVHpBNlHL3u+h2hhduA2M/BC/aFzQhwNHjcqc\n"
        "oOxDl6jTeW3Id3wZi6NwMOX4858a4C0fga4EX7EIrGv0Vt+4QZWIsGjAba9zymEC\n"
        "AwEAAaNTMFEwHQYDVR0OBBYEFF0zPDtoGKsSNauGiz4/JqWJ/j8xMB8GA1UdIwQY\n"
        "MBaAFF0zPDtoGKsSNauGiz4/JqWJ/j8xMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZI\n"
        "hvcNAQEFBQADgYEAdNjIRguyL+V0nsBmNG6WOh7Ny3Tszbh7u4mCUta5Q0bthcLl\n"
        "gMgiU1b5xAP299PNEq2wQHVKPLyLvX9RGIr8dUZYgi+/I4KIPM3lDuU3/APz9V1Z\n"
        "kERdP0irn2BlJ7TiOc+7p3el+p9YSN9CLI4Ma1Fza1L45w9UcBKS561JUQU=\n"
        "-----END CERTIFICATE-----\n";
    static const char sha256[] = "-----BEGIN CERTIFICATE-----\n"
        "MIICCDCCAXGgAwIBAgIUR/87M6Fysn5S2/UX/P2LQv8FbkIwDQYJKoZIhvcNAQEL\n"
        "BQAwFTETMBEGA1UEAwwKSzJYUEMgdGVzdDAgFw0yNjEyMjQwMzI0MDJaGA8yMTI2\n"
        "MTEzMDAzMjQwMlowFTETMBEGA1UEAwwKSzJYUEMgdGVzdDCBnzANBgkqhkiG9w0B\n"
        "AQEFAAOBjQAwgYkCgYEA3sRVx95GTV+wMAzVgvATf9D/15UpLDF4jzliKaBKHVNY\n"
        "7x+kfZR2VfDw8TzpvLMhXxP9j777BxivdLqtNIA1Nu1f8CO4YRomtLtHM2/jqNqa\n"
        "noiPBY3ckBnmn6okZAwFFaOUwvAtXbCJtu3mWZ1Avq7Olj9sLslNa05Bn7HBnD0C\n"
        "AwEAAaNTMFEwHQYDVR0OBBYEFIuWBuhHGAZVqV+QxRHiNmLEAirRMB8GA1UdIwQY\n"
        "MBaAFIuWBuhHGAZVqV+QxRHiNmLEAirRMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZI\n"
        "hvcNAQELBQADgYEAnYSwH6xpdxJFIWMU18TEKfcohvU9u9uLnFfykqEQsm/WrB5Q\n"
        "oDMTJDmezZ8V5AAKokkEuzFqcjEgaBRZ5TMfJVt8nWimQFIMV9nxPD1c8y5UyQp7\n"
        "xrxaKkKh876hYKSBpC/5WC1izEyHOy8LogrzMi9L6IFjtLqFXM2V/BomdYk=\n"
        "-----END CERTIFICATE-----\n";
    static const char leaf[] = "-----BEGIN CERTIFICATE-----\n"
        "MIIB8zCCAVygAwIBAgIUUCevyFHm5/j+/2eAUOtA3mGA78QwDQYJKoZIhvcNAQEF\n"
        "BQAwFTETMBEGA1UEAwwKSzJYUEMgdGVzdDAgFw0yNjEyMjQxNDU2MjFaGA8yMTI2\n"
        "MTEzMDE0NTYyMVowETEPMA0GA1UEAwwGc2VydmVyMIGfMA0GCSqGSIb3DQEBAQUA\n"
        "A4GNADCBiQKBgQD2ypFPQL4yILXRyovr4FyMsIxV3cNBv4gZ4c2JWvyv+6AXM43h\n"
        "q7A9+9ivQ8RAt48aiLnt6i1v4jZUubEX/9LspHl3Iyp+UJOcg/MrN9sAjgMfCRqJ\n"
        "ttOP0U8NMGzQ5SFgmObuzMbMzGwt/mnqeznQT1XnsukaR2yDDb0y4DRv1QIDAQAB\n"
        "o0IwQDAdBgNVHQ4EFgQU24esMt9Uc9u3Yw9faQxYKvfFoRswHwYDVR0jBBgwFoAU\n"
        "pKiETRye7v+5X3OKWz+cWbth/cMwDQYJKoZIhvcNAQEFBQADgYEASCTeEEjTFCQ3\n"
        "/r9AeEnZZuPDouOyCm8YlbJxiCYirdm86Q8sWQwbGms/mlia5Y+qWub7MjK81Kgf\n"
        "22X3VLQHyQUrI7MADyYGtO37XmGKyslNtVHU5cMgWEt/WLSjirLVLfXif12PmW48\n"
        "p0O3N8KysQcKzVSNCG5dyPsPI47Q4cY=\n"
        "-----END CERTIFICATE-----\n";
    static const char big[] = "-----BEGIN CERTIFICATE-----\n"
        "MIIDfzCCAiegAwIBAgIUCkn3x5bhKpEEFSIxgJdUzj1NsbgwDQYJKoZIhvcNAQEL\n"
        "BQAwDjEMMAoGA1UEAwwDYmlnMCAXDTI2MTIyNDE0NTYyMVoYDzIxMjYxMTMwMTQ1\n"
        "NjIxWjAOMQwwCgYDVQQDDANiaWcwggFiMA0GCSqGSIb3DQEBAQUAA4IBTwAwggFK\n"
        "AoIBQQCpFuwEQ7aVcWHKpYr+oScYgkcAnzAWuM9APBUPUO06eK2nUveOBhEZIlZO\n"
        "IFX/iYPys52Nx/baqPFDkzeFJjcsozTiIhVMVOAJUufcpKNeSr/5vFU8oeeRulz/\n"
        "uK/Bx8NLLa3S87tTlV6RPNskhEcv6AVpAt8Lm6f9tcODhRYyyQWfDCg7ayqTRz+C\n"
        "tTqANEO3yNZVvnjAHT2qpu3cLsFndPUGnFQjhM+mtOQdDhpIagFGTx986zgFYqU8\n"
        "lXmFL+X1Zo7phuinSozV4kHuy6DKhix1rvTUEZCdtDER6EuLNcXOT3g59Yy5tK1H\n"
        "Tw2i+pG7C2lU+8brYNTy3/vZ00rw7QnfGiHNeTQjs4YLBumHgk5SWr/ydVVVNUot\n"
        "9IfJEUm+LWAXbNV69nqekRWt+6J3ZO2+/+eUxb0J3VffKo7hPQIDAQABo1MwUTAd\n"
        "BgNVHQ4EFgQUfYrAjvpRKvqZW4KeFjHb7JaomnEwHwYDVR0jBBgwFoAUfYrAjvpR\n"
        "KvqZW4KeFjHb7JaomnEwDwYDVR0TAQH/BAUwAwEB/zANBgkqhkiG9w0BAQsFAAOC\n"
        "AUEADoqvHMXMczO4XrBVtbnsSpGF1+apGEDaVy3DKePGFVUef3TQXPZ8OmO1JdW2\n"
        "eyh62Y8Pbj0mhX0u6tSajGwb0j/H/BGH8rXqUtgX4b6fjXOWrM/PKZM1OMHtdbCJ\n"
        "VNJvf+TJMs6m5e/q3QqxIpj+vE6Ayet1gDb4J2MWYmrF5bHBr1nAHc813NGU/zLq\n"
        "xiy6mfO7goQYFjIjQha9eK/UF0jVMc6YIIIfKZb3gwmFncqtOaasrxJx8JtbShWl\n"
        "nC8I9ecs5P9lvJsgjCjw0rT7h0jH/CgI2LgaqjGe1K2ojfdCLXpun0jlsM9uq3v0\n"
        "e1U2szEcFNwzReB2kCS8rJuDwORw6eAhxG2cuy68hxZhdWTZlL2IxKqt4kXNLAQq\n"
        "1f48AQLX7wmfSzNEWyvfCCaPO0XXosUgzz/1XXXxtQXfwMQ=\n"
        "-----END CERTIFICATE-----\n";
    std::string der, again; put(d / "root.pem", pem); CHECK(net_root_read(d / "root.pem", der).empty() && der.size() > 300 && (u8)der[0] == 0x30); put(d / "root.der", der); CHECK(net_root_read(d / "root.der", again).empty() && again == der);
    put(d / "new.pem", sha256); CHECK(net_root_read(d / "new.pem", again).empty(), "SHA-256"); put(d / "leaf.pem", leaf); CHECK(!net_root_read(d / "leaf.pem", again).empty(), "not a root"); put(d / "big.pem", big); CHECK(!net_root_read(d / "big.pem", again).empty(), "2560 bits"); put(d / "text.pem", "hello"); CHECK(!net_root_read(d / "text.pem", again).empty()); put(d / "cut.der", der.substr(0, 200)); CHECK(!net_root_read(d / "cut.der", again).empty()); CHECK(!net_root_read(d / "none.pem", again).empty());
    a.ca_file = d / "root.der"; CHECK(net_settings_write(f, a)); CHECK(net_settings_read(f, b).empty() && b.ca == der); // named without its folder: both can be moved
    const fs::path moved = fs_user_root() / "moved"; fs::remove_all(moved); fs::rename(d, moved); CHECK(net_settings_read(moved / "online.cfg", b).empty() && b.ca == der); fs::remove(moved / "root.der"); CHECK(!net_settings_read(moved / "online.cfg", b).empty(), "its certificate is gone");
}
// The sign-in, against an RPCN server for tests: KZ_TEST_RPCN="host user password". Runs only by name
static void test_rpcn() {
    if (!by_name("rpcn")) return;
    const char* e = getenv("KZ_TEST_RPCN"); CHECK(e != nullptr, "KZ_TEST_RPCN is not set"); if (!e) return; std::istringstream in(e); RpcnAccount a; std::string password, t; in >> a.host >> a.user >> password; a.secret = rpcn_secret(password);
    std::string pin; CHECK(rpcn_look(a.host, pin).empty() && pin.size() == 64 && rpcn_pin_text(pin).size() == 79); CHECK(!rpcn_look("127.0.0.1:9", pin).empty() && pin.empty()); rpcn_look(a.host, pin);
    const std::string service = "EP9000-BCES00081_00", cookie("\1\0\2", 3); std::string w = rpcn_ticket(a, service, cookie, t); CHECK(w.empty(), "%s", w.c_str()); CHECK(a.pin.size() == 64 && a.pin == pin); CHECK(t.size() > 200 && t.find(service) != t.npos && t.find(a.user) != t.npos && t.find("RPCN") != t.npos && t.find(cookie) != t.npos);
    w = rpcn_ticket(a, service, "", t); CHECK(w.empty(), "a second time at once: %s", w.c_str());
    auto refused = [&](const char* what, void (*change)(RpcnAccount&)) { RpcnAccount b = a; change(b); std::string none; const std::string r = rpcn_ticket(b, service, "", none); printf("  %s: %s\n", what, r.c_str()); CHECK(!r.empty() && none.empty(), "%s", what); };
    refused("password", [](RpcnAccount& b) { b.secret[0] ^= 1; }); refused("account", [](RpcnAccount& b) { b.user = "Nobody_77"; }); refused("certificate", [](RpcnAccount& b) { b.pin[0] = b.pin[0] == '0' ? '1' : '0'; });
    refused("no server", [](RpcnAccount& b) { b.host = "127.0.0.1:9"; }); refused("no name", [](RpcnAccount& b) { b.host = "nowhere.invalid"; });
}
// The server on this PC (local_server.cpp), with copies of this program in place of its two, on other ports, and of other K2XPCs that use it
static HANDLE other_program(const std::wstring& exe, const std::wstring& args) {
    std::wstring line = L"\"" + exe + L"\" " + args; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{}; if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return nullptr;
    CloseHandle(pi.hThread); return pi.hProcess;
}
static int server_stand_in(int argc, char** argv) { // -1: this is the test itself
    if (argc == 3 && !strcmp(argv[1], "--use-server")) { // another K2XPC
        local_server_start(fs::path(argv[2])); while (local_server_state() == ServerState::starting) Sleep(20); if (local_server_state() != ServerState::on) return 3;
        HANDLE e = OpenEventA(EVENT_MODIFY_STATE, FALSE, "Local\\K2XPC-test-user-ready"); if (e) SetEvent(e); Sleep(INFINITE); }
    const std::string n = fs::path(argv[0]).stem().string(); if (argc != 1 || (n != "Horizon" && n != "SVO")) return -1;
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); { std::ofstream f(n == "SVO" ? "runs.txt" : "static/MediusSimulatedDatabase/runs.txt", std::ios::app); f << "x"; } printf("%s here, %s\n", n.c_str(), getenv("DOTNET_RUNNING_IN_CONTAINER"));
    { auto makes = [](const char* f) { std::ofstream o(f); const bool r = o.is_open(); o.close(); std::error_code e2; fs::remove(f, e2); return r; }; wchar_t me[1024]; GetModuleFileNameW(nullptr, me, 1024); STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{}; const bool child = CreateProcessW(me, nullptr, nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &si, &pi); if (child) TerminateProcess(pi.hProcess, 0);
      printf("may: own folder %d, server folder %d, outside %d, the user's %d, a program %d, status %d, settings %d, private keys %d\n", makes("x.tmp"), makes("../x.tmp"), makes("../../x.tmp"), std::ifstream("../../private.txt").is_open(), child, std::ofstream("../status.json", std::ios::in | std::ios::out).is_open(), makes("../Horizon/static/new.json") || std::ifstream("../Horizon/static/new.json").is_open(), std::ifstream("../SVO/static/SSL/tunnel.pfx").is_open()); } fflush(stdout); Sleep(300); if (getc(stdin) != EOF) return 4;
    std::error_code ec; if (fs::exists("refuse", ec)) return 5; const int shift = atoi(getenv("KZ_SERVER_PORT_SHIFT"));
    for (int port : n == "SVO" ? std::vector<int>{ 10060, 10061 } : std::vector<int>{ 10071, 10073, 10075, 10078 }) { SOCKET s = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)(port + shift)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (bind(s, (sockaddr*)&a, sizeof a) || listen(s, 5)) return 6; }
    while (!fs::exists("die", ec)) { if (n == "SVO" && fs::exists("talk", ec)) { fs::remove("talk", ec); const std::string line(999, 'x'); for (int i = 0; i < 9000; i++) puts(line.c_str()); fflush(stdout); Sleep(3000); puts("after"); fflush(stdout); } Sleep(50); } return 7;
}
static void test_local_server() {
    const fs::path root = fs_user_root() / "server test"; std::error_code ec; fs::remove_all(root, ec); _putenv_s("KZ_SERVER_PORT_SHIFT", "20000"); wchar_t me[1024]; GetModuleFileNameW(nullptr, me, 1024); std::string why;
    CHECK(!local_server_installed(root)); CHECK(local_server_state() == ServerState::off); local_server_start(root); CHECK(local_server_state() == ServerState::missing);
    const fs::path dir[2] = { root / "server/Horizon", root / "server/SVO" }; for (int i = 0; i < 2; i++) { fs::create_directories(dir[i]); fs::copy_file(me, dir[i] / (i ? "SVO.exe" : "Horizon.exe")); } CHECK(local_server_installed(root));
    auto runs = [&](int i) { const fs::path f = dir[i] / (i ? "runs.txt" : "static/MediusSimulatedDatabase/runs.txt"); return fs::exists(f, ec) ? (int)fs::file_size(f, ec) : 0; };
    fs::create_directories(dir[1] / "static/SSL"); std::ofstream(dir[1] / "static/SSL/tunnel.pfx") << 1; // as after copying the folder: open to whom the disk allows
    { std::ofstream(root / "private.txt") << 1; HANDLE t; OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t); char b[256]; DWORD n = 0; GetTokenInformation(t, TokenUser, b, sizeof b, &n); CloseHandle(t); char acl[256]; InitializeAcl((ACL*)acl, sizeof acl, ACL_REVISION); AddAccessAllowedAce((ACL*)acl, ACL_REVISION, FILE_ALL_ACCESS, ((TOKEN_USER*)b)->User.Sid); // as the user's own files are: for them alone
      SECURITY_DESCRIPTOR sd; InitializeSecurityDescriptor(&sd, SECURITY_DESCRIPTOR_REVISION); SetSecurityDescriptorDacl(&sd, TRUE, (ACL*)acl, FALSE); SetSecurityDescriptorControl(&sd, SE_DACL_PROTECTED, SE_DACL_PROTECTED); CHECK(SetFileSecurityW((root / "private.txt").c_str(), DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, &sd)); }
    // Installed and asked about, it stays off: only local_server_start starts it
    local_server_stop(); for (int i = 0; i < 20; i++) { local_server_installed(root); local_server_certificate(root); CHECK(local_server_state(&why) == ServerState::off && why.empty()); Sleep(50); } CHECK(runs(0) == 0 && runs(1) == 0 && !fs::exists(root / "userdata", ec), "nothing was started");
    auto wait = [&](ServerState s) { for (int i = 0; i < 1000 && local_server_state() == ServerState::starting; i++) Sleep(20); const bool ok = local_server_state(&why) == s; if (!ok) printf("  state %d %s\n", (int)local_server_state(), why.c_str()); return ok; };
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); auto open = [&](int port) { SOCKET s = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)(port + 20000)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); const bool r = !bind(s, (sockaddr*)&a, sizeof a) && !listen(s, 1); if (r) return s; closesocket(s); return (SOCKET)INVALID_SOCKET; };
    auto gone = [&] { for (int i = 0; i < 100; i++) { SOCKET a = open(10071), b = open(10061); const bool r = a != INVALID_SOCKET && b != INVALID_SOCKET; if (a != INVALID_SOCKET) closesocket(a); if (b != INVALID_SOCKET) closesocket(b); if (r) return true; Sleep(50); } return false; };
    double t = seconds(); local_server_start(root); CHECK(seconds() - t < 0.1, "returns at once"); CHECK(local_server_state() == ServerState::starting); local_server_start(root); CHECK(wait(ServerState::on)); CHECK(runs(0) == 1 && runs(1) == 1);
    t = seconds(); for (int i = 0; i < 100000; i++) local_server_state(); CHECK(seconds() - t < 0.1, "cheap for every frame"); { std::ifstream f(root / "userdata/server_svo.log"); std::string l; std::getline(f, l); CHECK(l.starts_with("SVO here, true"), "%s", l.c_str()); std::getline(f, l); CHECK(l == "may: own folder 1, server folder 1, outside 1, the user's 1, a program 0, status 1, settings 1, private keys 1", "%s", l.c_str()); }
    { std::ifstream f(root / "userdata/server_horizon.log"); std::string l; std::getline(f, l); std::getline(f, l); CHECK(l == "may: own folder 0, server folder 0, outside 0, the user's 0, a program 0, status 1, settings 1, private keys 0", "%s", l.c_str()); }
    // Its log does not grow without end
    { const fs::path log = root / "userdata/server_svo.log", old = root / "userdata/server_svo.old.log"; std::ofstream(dir[1] / "talk") << 1; for (int i = 0; i < 150 && !fs::exists(old, ec); i++) Sleep(100); Sleep(4000); CHECK(fs::exists(old, ec) && fs::file_size(old, ec) > (8 << 20), "the old one"); CHECK(fs::file_size(log, ec) < (1 << 20), "%llu", (unsigned long long)fs::file_size(log, ec));
      std::ifstream f(log, std::ios::binary); std::string all((std::istreambuf_iterator<char>(f)), {}); CHECK(all.find('\0') == all.npos && all.find("after") != all.npos, "it goes on at the start"); }
    // Two more at once use the same one; it outlives this one's stop and the crash of one of them, and ends with the last
    HANDLE ready = CreateEventA(nullptr, FALSE, FALSE, "Local\\K2XPC-test-user-ready"), user[2]; const std::wstring arg = L"--use-server \"" + root.wstring() + L"\""; for (auto& u : user) { u = other_program(me, arg); CHECK(u != nullptr); } for (int i = 0; i < 2; i++) CHECK(!WaitForSingleObject(ready, 15000));
    CHECK(runs(0) == 1 && runs(1) == 1, "still one server");
    // A file written now is news to that server. Stopped and started here it goes on, for the others hold it
    const fs::path news = root / "server/host.json"; CHECK(!local_server_older(root, news), "no such file"); Sleep(50); std::ofstream(news) << 1; CHECK(local_server_older(root, news)); local_server_stop(); local_server_start(root); CHECK(wait(ServerState::on)); CHECK(runs(0) == 1 && local_server_older(root, news), "still the old one"); CHECK(!local_server_elsewhere(root), "this one has it too");
    local_server_stop(); CHECK(local_server_state() == ServerState::off); Sleep(300); CHECK(open(10071) == INVALID_SOCKET); CHECK(local_server_elsewhere(root), "it runs for the others"); TerminateProcess(user[0], 1); Sleep(300); CHECK(open(10071) == INVALID_SOCKET, "the other one still has it");
    TerminateProcess(user[1], 1); CHECK(gone(), "ends with the last"); CHECK(!local_server_elsewhere(root));
    // Two started at the same moment start it once
    for (auto& u : user) { CloseHandle(u); u = other_program(me, arg); } for (int i = 0; i < 2; i++) CHECK(!WaitForSingleObject(ready, 15000)); CHECK(runs(0) == 2 && runs(1) == 2, "%d %d", runs(0), runs(1)); for (auto& u : user) { TerminateProcess(u, 1); CloseHandle(u); } CHECK(gone()); CloseHandle(ready);
    // Half of it dies: said, the other half ends too, and it can be started again
    local_server_start(root); CHECK(wait(ServerState::on)); std::ofstream(dir[1] / "die") << 1; for (int i = 0; i < 100 && local_server_state() == ServerState::on; i++) Sleep(50); CHECK(wait(ServerState::failed)); CHECK(why.find("server_svo.log") != why.npos, "%s", why.c_str()); CHECK(gone()); fs::remove(dir[1] / "die"); local_server_start(root); CHECK(wait(ServerState::on)); local_server_stop(); CHECK(gone());
    std::ofstream(dir[0] / "refuse") << 1; local_server_start(root); CHECK(wait(ServerState::failed)); CHECK(why.find("server_horizon.log") != why.npos, "%s", why.c_str()); fs::remove(dir[0] / "refuse"); CHECK(gone());
    // A port of another program (this one), then free
    SOCKET s = open(10075); CHECK(s != INVALID_SOCKET); local_server_start(root); CHECK(wait(ServerState::failed)); printf("  %s\n", why.c_str()); CHECK(why.find("30075") != why.npos && why.find("services_tests") != why.npos); closesocket(s); local_server_start(root); CHECK(wait(ServerState::on));
    local_server_stop(); local_server_start(root); CHECK(wait(ServerState::on), "stopped and started at once"); { const int n = runs(0); std::ofstream(root / "server/host.json") << 2; CHECK(local_server_older(root, root / "server/host.json")); local_server_stop(); local_server_start(root); CHECK(wait(ServerState::on)); CHECK(runs(0) == n + 1 && !local_server_older(root, root / "server/host.json"), "a new one, which knows the file"); } local_server_start(root); local_server_stop(); CHECK(gone()); local_server_start(root); local_server_stop(); Sleep(1000); CHECK(gone() && local_server_state() == ServerState::off, "stopped while starting"); CHECK(!local_server_older(root, root / "server/host.json"), "none runs"); fs::remove_all(root, ec);
}

int test_enter(const char* what, const char* name, const fs::path& folder); // test_invite.cpp
static int net_main(int argc, char** argv) { // before anything else in main; -1: go on
    if (argc == 5 && !strcmp(argv[1], "enter")) return test_enter(argv[2], argv[3], argv[4]);
    if (getenv("KZ_SERVER_PORT_SHIFT")) if (const int r = server_stand_in(argc, argv); r >= 0) return r;
    if (argc > 3 && !strcmp(argv[3], "net")) {
        fs::create_directories(argv[2]); const std::string c = std::string(argv[2]) + "/net.cfg"; FILE* f = fopen(c.c_str(), "w"); if (!f) return 2;
        fputs("# test\nserver = 127.0.0.1\nname = Tester_1\n", f); fclose(f); _putenv_s("KZ_NET", c.c_str());
    } else _putenv_s("KZ_NET", "");
    return -1;
}
void test_invite(std::atomic<int>&, std::atomic<int>&, const fs::path&);
void test_strangers(std::atomic<int>&, std::atomic<int>&, const fs::path&);
void test_servers(std::atomic<int>&, std::atomic<int>&, const fs::path&, const std::string&);
std::string test_root();
void test_browse(std::atomic<int>&, std::atomic<int>&, const fs::path&);
void test_ranks(std::atomic<int>&, std::atomic<int>&, const fs::path&);
void test_tunnel(std::atomic<int>&, std::atomic<int>&);
void test_entry(std::atomic<int>&, std::atomic<int>&);
void test_join(std::atomic<int>&, std::atomic<int>&, const fs::path&);
#define NET_TESTS { "net", test_net }, \
    { "rpcn", test_rpcn }, \
    { "net_settings", test_net_settings }, \
    { "local_server", test_local_server }, \
    { "invite", [] { test_invite(checks, failures, fs_user_root()); } }, \
    { "servers", [] { test_servers(checks, failures, fs_user_root(), test_root()); } }, \
    { "browse", [] { test_browse(checks, failures, fs_user_root()); } }, \
    { "ranks", [] { test_ranks(checks, failures, fs_user_root()); } }, \
    { "tunnel", [] { test_tunnel(checks, failures); } }, \
    { "entry", [] { test_entry(checks, failures); } }, \
    { "join", [] { test_join(checks, failures, fs_user_root()); } }, \
    { "friends", test_friends }, \
    { "strangers", [] { if (by_name("strangers")) test_strangers(checks, failures, fs_user_root()); } },
#else
#define NET_TESTS
static int net_main(int, char**) { return -1; }
#endif
