// Invitations, the host's files and the signed tickets (invite.cpp); and what the game's sockets do with datagrams of strangers (net.cpp), with 127.0.0.2 as the stranger
// and settings of its own, so that one runs only by name. KZ_TEST_VECTORS=<folder>: writes tickets and keys there, to test a server's check with.
#include "../../runtime/src/invite.h"
#include "../../runtime/src/net.h"
#include "../../runtime/src/services.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <thread>
namespace fs = std::filesystem;
static std::atomic<int>* checks, * failures;
#define CHECK(c, ...) do { ++*checks; if (!(c)) { ++*failures; printf("FAIL test_invite.cpp line %d: %s  ", __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); } } while (0)
static double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void put(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary).write(s.data(), (std::streamsize)s.size()); }
static std::string get(const fs::path& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static std::string hex_of(const std::string& s) { std::string o; char b[3]; for (uint8_t c : s) { snprintf(b, 3, "%02x", c); o += b; } return o; }
static const char root64[] = // a root certificate made for the tests, RSA 1024
    "MIICCDCCAXGgAwIBAgIUHsRqWA9BUYnFCSk07EL1UkzJU74wDQYJKoZIhvcNAQEF"
    "BQAwFTETMBEGA1UEAwwKSzJYUEMgdGVzdDAgFw0yNjEyMjQwMzI0MDJaGA8yMTI2"
    "MTEzMDAzMjQwMlowFTETMBEGA1UEAwwKSzJYUEMgdGVzdDCBnzANBgkqhkiG9w0B"
    "AQEFAAOBjQAwgYkCgYEA1mWkSVOQP76Fv5Ktpj+MVHk2s8uCJ80InvRcODte7+hI"
    "KJAWS2bHAIfP92TSy3FTqTGMva8nVHpBNlHL3u+h2hhduA2M/BC/aFzQhwNHjcqc"
    "oOxDl6jTeW3Id3wZi6NwMOX4858a4C0fga4EX7EIrGv0Vt+4QZWIsGjAba9zymEC"
    "AwEAAaNTMFEwHQYDVR0OBBYEFF0zPDtoGKsSNauGiz4/JqWJ/j8xMB8GA1UdIwQY"
    "MBaAFF0zPDtoGKsSNauGiz4/JqWJ/j8xMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZI"
    "hvcNAQEFBQADgYEAdNjIRguyL+V0nsBmNG6WOh7Ny3Tszbh7u4mCUta5Q0bthcLl"
    "gMgiU1b5xAP299PNEq2wQHVKPLyLvX9RGIr8dUZYgi+/I4KIPM3lDuU3/APz9V1Z"
    "kERdP0irn2BlJ7TiOc+7p3el+p9YSN9CLI4Ma1Fza1L45w9UcBKS561JUQU=";
std::string test_root() { std::string s = std::string("-----BEGIN CERTIFICATE-----\n") + root64 + "\n-----END CERTIFICATE-----\n"; net_root_check(s, "root"); return s; }
static std::string swap(std::string s, const std::string& a, const std::string& b) { const size_t i = s.find(a); return i == s.npos ? s : s.replace(i, a.size(), b); }

static bool signed_by(const std::vector<u8>& t, const std::string& open) { // as a server checks it: over the ticket up to the signature's own header
    if (t.size() < 90 || open.size() != 64) return false; const size_t at = t.size() - 70; const u8* d = &t[at]; if (d[0] != 0x30 || d[1] != 68 || d[2] != 2 || d[3] != 32 || d[36] != 2 || d[37] != 32) return false;
    u8 blob[72], h[20], sig[64]; const BCRYPT_ECCKEY_BLOB head{ BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32 }; memcpy(blob, &head, 8); memcpy(blob + 8, open.data(), 64); memcpy(sig, d + 4, 32); memcpy(sig + 32, d + 38, 32);
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_KEY_HANDLE k = nullptr; bool ok = !BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, (PUCHAR)t.data(), (ULONG)at, h, 20) && !BCryptOpenAlgorithmProvider(&a, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) && !BCryptImportKeyPair(a, nullptr, BCRYPT_ECCPUBLIC_BLOB, &k, blob, 72, 0) && !BCryptVerifySignature(k, nullptr, h, 20, sig, 64, 0);
    if (k) BCryptDestroyKey(k); if (a) BCryptCloseAlgorithmProvider(a, 0); return ok;
}
static s64 now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
static const char SERVICE[] = "EP9000-BCES00081_00";

static void write_vectors(const fs::path& d) {
    fs::create_directories(d); const std::string anna = player_key_make(), bob = player_key_make(), off = player_key_make(), nobody = player_key_make(); const s64 now = now_ms(), MIN = 60000;
    CHECK(host_players_write(d / "players.json", { { "Anna", player_key_public(anna) }, { "Bob_2", player_key_public(bob) }, { "Carl-3", player_key_public(off), false } }).empty());
    std::string list; auto add = [&](const char* name, bool good, const char* why, std::vector<u8> t) { put(d / (std::string(name) + ".bin"), std::string(t.begin(), t.end())); list += (list.empty() ? "    " : ",\n    ") + std::string("{ \"file\": \"") + name + ".bin\", \"accept\": " + (good ? "true" : "false") + ", \"why\": \"" + why + "\" }"; };
    auto of = [&](const char* name) { TicketFor t; t.name = name; t.service = SERVICE; t.issued = now - MIN; t.expires = now + 15 * MIN; return t; }; auto t = of("Anna");
    add("valid", true, "Anna with her key", ticket_make(t, anna)); add("valid2", true, "Bob_2 with his key", ticket_make(of("Bob_2"), bob)); add("other_case", true, "ANNA is Anna: names are compared without case", ticket_make(of("ANNA"), anna));
    add("wrong_key", false, "Anna, signed with a key nobody knows", ticket_make(t, nobody)); add("other_name", false, "Bob_2, signed with Anna's key", ticket_make(of("Bob_2"), anna)); add("unknown_name", false, "a name that is not in the list", ticket_make(of("Dora"), nobody)); add("disabled", false, "Carl-3 is not enabled", ticket_make(of("Carl-3"), off));
    auto x = ticket_make(t, anna); x[8 + 4 + 24 + 8 + 12 + 12 + 12 + 4] ^= 1; add("altered_name", false, "one bit of the name changed after signing", x); x = ticket_make(t, anna); x.back() ^= 1; add("altered_signature", false, "one bit of the signature changed", x);
    x = ticket_make(t, anna); x[4 + 4 + 4 + 4] ^= 1; add("altered_serial", false, "one bit of the serial changed", x); x = ticket_make(t, anna); x.push_back(0); add("longer", false, "a byte after the end", x); x = ticket_make(t, anna); x.resize(x.size() - 1); add("shorter", false, "the last byte is missing", x);
    auto e = t; e.issued = now - 30 * MIN; e.expires = now - 15 * MIN; add("expired", false, "ended 15 minutes before now", ticket_make(e, anna)); e.expires = now + 15 * MIN; add("old", false, "issued 30 minutes before now, not expired", ticket_make(e, anna)); e.issued = now + 30 * MIN; e.expires = now + 45 * MIN; add("future", false, "issued 30 minutes after now", ticket_make(e, anna));
    e = t; e.signer = "TEST"; add("signer_test", false, "signer TEST, signed with Anna's key", ticket_make(e, anna)); add("unsigned", false, "signer K2MP, the empty signature (1, 1)", ticket_make(t, "")); e.signer = "RPCN"; add("signer_rpcn", false, "signer RPCN, signed with Anna's key", ticket_make(e, anna)); e = t; e.service = "EP9000-BCES00001_00"; add("other_game", false, "for another game", ticket_make(e, anna));
    put(d / "vectors.json", "{\n  \"now\": " + std::to_string(now) + ",\n  \"players\": \"players.json\",\n  \"tickets\": [\n" + list + "\n  ]\n}\n");
    put(d / "README.txt", "Tickets to test the server's check with, made by K2XPC's services_tests (KZ_TEST_VECTORS). The keys were thrown away.\r\nvectors.json: \"now\" is the time (ms since 1970) to check them at, \"accept\" what the server must say with players.json beside it.\r\nSigned are all bytes before the DER signature, which is the last 70 bytes: header, body, 0x3002 with the signer's id, and the 4 bytes 0008 0046.\r\nThe name in altered_name differs in one bit of its first letter.\r\n");
}

void test_invite(std::atomic<int>& c, std::atomic<int>& f, const fs::path& folder) {
    checks = &c; failures = &f; const fs::path d = folder / fs::u8path("invite \xC3\xA1rea"); fs::remove_all(d); fs::create_directories(d);
    // keys
    const std::string key = player_key_make(), two = player_key_make(); CHECK(key.size() == 96 && two.size() == 96 && key != two); CHECK(player_key_valid(key)); CHECK(!player_key_valid("")); CHECK(!player_key_valid(std::string(96, 0))); CHECK(!player_key_valid(std::string(96, '\xFF')));
    CHECK(!player_key_valid(key.substr(0, 64) + two.substr(64)), "halves of two keys"); CHECK(player_key_public(key).size() == 128 && player_key_mark(key).size() == 19 && player_key_mark(key) == player_key_mark(player_key_public(key)) && player_key_mark(key) != player_key_mark(two)); CHECK(player_key_mark("xy").empty());
    // the invitation, there and back
    Invitation i{ "203.0.113.5", "Anna's server \xC3\xA9 \xF0\x9F\x8E\xAE", "Bob_2", "", key }; { std::string s = std::string("-----BEGIN CERTIFICATE-----\n") + root64 + "\n-----END CERTIFICATE-----\n"; CHECK(net_root_check(s, "root").empty()); i.root = s; }
    std::string text, w; CHECK((w = invite_text(i, text)).empty(), "%s", w.c_str()); Invitation r; CHECK((w = invite_parse(text, r)).empty(), "%s", w.c_str()); auto same = [](const Invitation& a, const Invitation& b) { return a.server == b.server && a.server_name == b.server_name && a.player == b.player && a.root == b.root && a.key == b.key; }; CHECK(same(i, r));
    const fs::path file = d / "Bob_2.k2invite"; CHECK(invite_write(file, i).empty()); CHECK(invite_read(file, r).empty() && same(i, r)); CHECK(invite_write(file, i).empty(), "replaced"); CHECK(!invite_read(d / "none.k2invite", r).empty() && r.key.empty());
    for (const char* s : { "game.example.com", "a.b", "192.168.0.10", "xn--caf-dma.example" }) { i.server = s; CHECK(invite_text(i, text).empty(), "%s", s); } i.server = "203.0.113.5"; i.server_name = ""; CHECK(invite_text(i, text).empty(), "no name for the server"); i.server_name = "Anna's";
    CHECK(invite_text(i, text).empty()); auto refused = [&](const std::string& t, const char* what) { Invitation x; x.player = "before"; CHECK(!invite_parse(t, x).empty() && x.player.empty() && x.key.empty() && x.root.empty(), "%s", what); };
    CHECK(invite_parse("\xEF\xBB\xBF" + text, r).empty(), "a byte order mark"); CHECK(invite_parse(swap(text, "Anna's", "\\u0041nna \\ud83c\\udfae"), r).empty() && r.server_name == "Anna \xF0\x9F\x8E\xAE", "escapes");
    // hostile and broken ones
    for (const char* s : { "", " ", "null", "[]", "{}", "{", "\"", "{\"k2invite\": 1}", "{\"k2invite\": true}", "{\"k2invite\": 2}", "\xFF\xFE{", "PK\3\4" }) refused(s, s); refused(text + "x", "text after the end"); refused(text + text, "two of them"); refused(std::string(20000, '['), "deep"); refused(text + std::string(17000, ' '), "too long"); refused(std::string(text).append(1, '\0'), "a zero at the end");
    refused(swap(text, "1,", "1.0,"), "version 1.0"); refused(swap(text, "1,", "\"1\","), "version as text"); refused(swap(text, "\"player\"", "\"Player\""), "another entry"); refused(swap(text, "{", "{ \"server\": \"127.0.0.1\","), "an entry twice"); refused(swap(text, "{", "{ \"extra\": 1,"), "one too many"); refused(swap(text, "\"Bob_2\"", "7"), "a number for a name"); refused(swap(text, "\"Bob_2\"", "[\"Bob_2\"]"), "a list for a name"); refused(swap(text, "\"Bob_2\"", "null"), "nothing for a name");
    for (const char* s : { "", "ab", "with space", "0123456789abcdefg", "..\\\\..\\\\x", "a/b/c", "Bob\\n", "Bob\\u0000x", "caf\\u00e9", "%s%n%s" }) refused(swap(text, "Bob_2", s), s);
    for (const char* s : { "", "0.0.0.0", "255.255.255.255", "224.0.0.1", "1.2.3", "localhost", "http://a.b", "a.b/x", "a.b:80", "a..b", ".a.b", "a.b.", "-a.b", "a-.b", "a b.c", "a.b\\nlog = 1", "::1", "0x7f.1", "a.0x7f000001", "a.1", "\\u0430.com", "203.0.113.5 " }) refused(swap(text, "203.0.113.5", s), s); refused(swap(text, "203.0.113.5", std::string(64, 'a') + ".com"), "a long part"); { std::string l = "a"; while (l.size() < 256) l += ".a"; refused(swap(text, "203.0.113.5", l), "a long name"); }
    for (const char* s : { " x", "x ", "a\\nserver = 1.2.3.4", "a\\tb", "a\\u0000b", "a\\u007fb", "a\\u0085b", "\\u202eevil", "a\\u200bb", "a\\u2066b", "a\\ufeffb", "a\\u00adb", "\\u3164", "\\ud83c", "\\udfae\\ud83c", "\\ud83cx", "\\ufffe", "\\udb40\\udc41", "\\ue000", "\\x", "\\u12", "a\nb", "\xC0\xAF", "\xED\xA0\x80", "\xF5\x80\x80\x80", "\xE2\x80", "12345678901234567890123456789012345678901" }) refused(swap(text, "Anna's", s), s);
    { const std::string h = hex_of(key); refused(swap(text, h, h.substr(2)), "a short key"); refused(swap(text, h, h + "00"), "a long key"); refused(swap(text, h, "zz" + h.substr(2)), "not digits"); refused(swap(text, h, hex_of(key.substr(0, 64) + two.substr(64))), "a key of two"); refused(swap(text, h, std::string(192, '0')), "zeros"); std::string up = h; for (char& x : up) x = (char)toupper(x); CHECK(invite_parse(swap(text, h, up), r).empty() && r.key == key, "capitals");
      const size_t a = text.find("\"root\": \"") + 9, e = text.find('"', a); const std::string b = text.substr(a, e - a); for (const std::string& x : { std::string(), b.substr(4), b.substr(0, b.size() - 4), b + "AAAA", "*" + b.substr(1), b.substr(0, 8) + "\\n" + b.substr(8), b.substr(0, b.size() - 1), std::string("QUJD") }) refused(swap(text, b, x), "certificate"); }
    { std::mt19937 g(7); int kept = 0; for (size_t n = 0; n < text.size() - 1; n++) refused(text.substr(0, n), "cut off"); // then bytes changed, taken out, doubled
      for (int n = 0; n < 6000; n++) { std::string t = text; for (int k = 1 + (int)(g() % 3); k; k--) { const size_t at = g() % t.size(); switch (g() % 4) { case 0: t[at] = (char)g(); break; case 1: t.erase(at, 1 + g() % 9); break; case 2: t.insert(at, t.substr(g() % t.size(), g() % 40)); break; default: t[at] = "{}[]\",:\\u0"[g() % 10]; } }
          Invitation x; if (invite_parse(t, x).empty()) { kept++; std::string back; CHECK(invite_text(x, back).empty() && x.key == key && x.root == i.root, "what is accepted is whole"); } else CHECK(x.key.empty() && x.server.empty()); } printf("  6000 damaged invitations, %d still good (spaces, names)\n", kept); }
    { Invitation x = i; x.server_name = "a\nb"; CHECK(!invite_text(x, w).empty() && w.empty()); x = i; x.root += 'x'; CHECK(!invite_text(x, w).empty()); x = i; x.key.clear(); CHECK(!invite_text(x, w).empty()); CHECK(!invite_write(d / "bad.k2invite", x).empty() && !fs::exists(d / "bad.k2invite")); }
    // taken into the settings: in place of what was there
    const fs::path cfg = d / "user/online.cfg"; NetSettings s, n; s.server = 0x7F000001; s.region = "br"; s.log = true; s.rpcn = { "a.test", "Old_1", "secret", "", std::string(64, 'a') }; s.told = "192.0.2.1";
    CHECK((w = invite_accept(i, cfg, s)).empty(), "%s", w.c_str()); CHECK((w = net_settings_read(cfg, n)).empty(), "an address outside the local network, with a key: %s", w.c_str());
    CHECK(n.server == 0xCB007105 && n.name == "Bob_2" && n.server_name == "Anna's" && n.player_key == key && n.ca == i.root && n.region == "br" && n.log && n.rpcn.host.empty() && n.told.empty() && n.key.empty()); CHECK(s.player_key == key && s.name == "Bob_2");
    { const std::string t = get(cfg); std::string low = t; for (char& x : low) x = (char)tolower(x); CHECK(low.find(hex_of(key.substr(64))) == low.npos && t.find(key.substr(64)) == t.npos, "the key readable on disk"); CHECK(get(d / "user/online_root.der") == i.root); }
    i.server = "game.example.com"; CHECK(invite_accept(i, cfg, s).empty() && net_settings_read(cfg, n).empty() && n.host == "game.example.com" && !n.server && net_server_text(n) == "game.example.com"); net_server_set(n, "10.0.0.7"); CHECK(net_settings_write(cfg, n) && net_settings_read(cfg, n).empty() && n.host.empty() && n.server == 0x0A000007 && n.player_key == key);
    { NetSettings x = n; x.unread = true; const std::string before = get(cfg); CHECK(!invite_accept(i, cfg, x).empty() && get(cfg) == before); Invitation b = i; b.player = "x"; x.unread = false; CHECK(!invite_accept(b, cfg, x).empty() && get(cfg) == before);
      put(d / "user/online_root.der", "old"); SetFileAttributesW(cfg.c_str(), FILE_ATTRIBUTE_READONLY); fs::path blocked = cfg; blocked += ".tmp"; fs::create_directories(blocked); CHECK(!invite_accept(i, cfg, x).empty() && get(cfg) == before && get(d / "user/online_root.der") == "old", "all or nothing"); fs::remove(blocked); SetFileAttributesW(cfg.c_str(), FILE_ATTRIBUTE_NORMAL); }
    put(cfg, "server = 203.0.113.5\nplayer_key = 00112233\n"); w = net_settings_read(cfg, n); CHECK(w.find("Open the invitation again") != w.npos, "%s", w.c_str()); CHECK(net_settings_write(cfg, n) && get(cfg).find("player_key = 00112233\n") != std::string::npos, "a key of another PC stays");
    put(cfg, "server = 203.0.113.5\n"); CHECK(!net_settings_read(cfg, n).empty(), "no key"); put(cfg, "server = game.example.com\n"); CHECK(net_settings_read(cfg, n).empty() && n.host == "game.example.com", "told when it is looked up"); put(cfg, "server = 127.0.0.1\nrpcn = a.test\nrpcn_user = Tester_2\nrpcn_secret = " + rpcn_seal("x") + "\nrpcn_cert = " + std::string(64, 'a') + "\nplayer_key = " + rpcn_seal(key) + "\n"); CHECK(!net_settings_read(cfg, n).empty(), "both");
    { NetSettings x; x.host = "nowhere.invalid"; CHECK(!net_resolve(x).empty() && !x.server); x.host.clear(); x.server = 0x7F000001; x.told = "10.1.2.3"; CHECK(net_resolve(x).empty() && x.server == 0x7F000001 && x.told_ip == 0x0A010203); x.server = 0x08080808; CHECK(!net_resolve(x).empty(), "outside without a key"); x.player_key = key; CHECK(net_resolve(x).empty()); }
    // the host's files: what others have put into them stays, a damaged one is not replaced
    const fs::path list = d / "server/Horizon/static/players.json"; std::vector<HostPlayer> p, q; CHECK(host_players_read(list, p).empty() && p.empty()); p = { { "Anna", player_key_public(key) }, { "Bob_2", player_key_public(two), false } }; CHECK((w = host_players_write(list, p)).empty(), "%s", w.c_str());
    CHECK(host_players_read(list, q).empty() && q.size() == 2 && q[0].name == "Anna" && q[0].key == p[0].key && q[0].enabled && q[1].name == "Bob_2" && !q[1].enabled); put(list, swap(swap(get(list), "\"version\": 1,", "\"version\": 1, \"note\": { \"a\": [1.50, null, \"\\u00e9\"] },"), "\"name\": \"Anna\"", "\"since\": 12345678901234567890, \"name\": \"Anna\""));
    q[0].name = "ANNA"; q[0].enabled = false; q.pop_back(); CHECK(host_players_write(list, q).empty()); { const std::string t = get(list); CHECK(t.find("12345678901234567890") != t.npos && t.find("1.50") != t.npos && t.find("\xC3\xA9") != t.npos && t.find("Bob_2") == t.npos && t.find("\"Anna\"") == t.npos, "%s", t.c_str()); }
    auto bad = [&](const std::string& t, const char* what) { put(list, t); std::vector<HostPlayer> x{ p[0] }; CHECK(!host_players_read(list, x).empty() && x.empty(), "%s", what); }; const std::string one = "{ \"name\": \"Anna\", \"key\": \"" + p[0].key + "\", \"enabled\": true }", head = "{ \"version\": 1, \"players\": [ ";
    bad("{ \"version\": 1, \"players\": [", "cut off"); CHECK(!host_players_write(list, p).empty() && get(list) == "{ \"version\": 1, \"players\": [", "a damaged list is not replaced"); bad("", "empty"); bad("{ \"version\": 2, \"players\": [] }", "another version"); bad(head + one + ", " + swap(one, "Anna", "aNNA") + " ] }", "a name twice"); bad(head + swap(one, "true", "1") + " ] }", "enabled as a number"); bad(head + swap(one, p[0].key, std::string(128, '1')) + " ] }", "not a point of the curve"); bad(head + "7 ] }", "not an entry"); bad("{ \"version\": 1, \"players\": {} }", "not a list");
    put(list, head + one + " ] }"); CHECK(!host_players_write(list, { p[0], { "anna", p[1].key } }).empty()); CHECK(!host_players_write(list, { { "a", p[0].key } }).empty()); CHECK(host_players_read(list, q).empty() && q.size() == 1);
    { HANDLE h = CreateFileW(list.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); std::thread t([&] { Sleep(120); CloseHandle(h); }); CHECK(host_players_write(list, p).empty(), "while the server reads it"); t.join(); int files = 0; for (auto& e : fs::directory_iterator(list.parent_path())) files += e.is_regular_file(); CHECK(files == 1, "nothing left beside it"); }
    const fs::path hf = d / "server/host.json"; HostSettings h; h.listen = "1.1.1.1"; CHECK(host_settings_read(hf, h).empty() && h.listen == "127.0.0.1" && h.address == "127.0.0.1"); h.listen = "0.0.0.0"; h.address = "game.example.com"; CHECK(host_settings_write(hf, h).empty()); put(hf, swap(get(hf), "{", "{ \"other\": true,")); h.address = "203.0.113.5"; CHECK(host_settings_write(hf, h).empty() && get(hf).find("other") != std::string::npos); { HostSettings x; CHECK(host_settings_read(hf, x).empty() && x.listen == "0.0.0.0" && x.address == "203.0.113.5"); }
    for (const char* x : { "", "example.com", "224.0.0.1" }) { HostSettings b; b.listen = x; CHECK(!host_settings_write(hf, b).empty(), "%s", x); } { HostSettings b; b.address = "0.0.0.0"; CHECK(!host_settings_write(hf, b).empty()); put(hf, "{ \"version\": 1, \"listen\": 1 }"); CHECK(!host_settings_read(hf, b).empty() && b.listen == "127.0.0.1"); }
    // tickets
    { TicketFor t; t.name = "Anna"; t.service = SERVICE; t.issued = now_ms(); t.expires = t.issued + 1000; const auto a = ticket_make(t, key), b = ticket_make(t, key); const std::string open = key.substr(0, 64), all(a.begin(), a.end()); CHECK(a.size() == 8u + a[6] * 256u + a[7] && a[0] == 0x21 && a[1] == 1 && all.find("K2MP") != all.npos && all.find(SERVICE) != all.npos);
      CHECK(signed_by(a, open) && signed_by(b, open) && a != b && !signed_by(a, two.substr(0, 64))); for (size_t k = 0; k < a.size() - 70; k += 7) { auto x = a; x[k] ^= 4; CHECK(!signed_by(x, open)); } CHECK(ticket_make(t, "short").empty()); t.serial = "K2XPC-TEST"; t.signer = "TEST"; const auto x = ticket_make(t, ""); CHECK(x.size() == a.size() - 62); for (int k = 0; k < 300; k++) CHECK(ticket_make(t, key).size() == a.size()); }
    if (const char* v = getenv("KZ_TEST_VECTORS")) write_vectors(v); std::error_code ec; fs::remove_all(d, ec);
}

// ---- strangers
template <class... T> static u32 lib(const char* name, T... a) {
    ImportFn f = import_lookup(name); if (!f) kz_fatal(nullptr, "%s is not implemented", name); PPUContext& c = thread_self()->ctx; const u64 keep = c.r[1], v[] = { (u64)a..., 0 }; c.r[1] -= 0x200;
    for (u32 i = 0; i < sizeof...(a); i++) c.r[3 + i] = v[i]; f(c, g_mem); c.r[1] = keep; return (u32)c.r[3]; }
void test_strangers(std::atomic<int>& c, std::atomic<int>& f, const fs::path& folder) {
    checks = &c; failures = &f; fs::create_directories(folder); const std::string key = player_key_make(); { NetSettings s; s.server = 0x7F000001; s.name = "Bob_2"; s.player_key = key; s.told = "203.0.113.5"; CHECK(net_settings_write(folder / "strangers.cfg", s)); } _wputenv_s(L"KZ_NET", (folder / "strangers.cfg").c_str());
    const u32 v = svc_alloc(16, 16), a = svc_alloc(16, 16), al = svc_alloc(16, 16), buf = svc_alloc(4096, 16), rd = svc_alloc(128, 16), tv = svc_alloc(16, 16); auto err = [] { return ld32(P(lib("_sys_net_errno_loc"))); };
    auto to = [&](u32 ip, u16 port) { memset(P(a), 0, 16); st8(P(a), 16); st8(P(a + 1), 2); st16(P(a + 2), port); st32(P(a + 4), ip); return a; }; auto nonblocking = [&](u32 s, u32 on) { st32(P(v), on); lib("setsockopt", s, 0xFFFF, 0x1100, v, 4); };
    auto wait = [&](u32 s, u32 ms) { memset(P(rd), 0, 128); st32(P(rd + (s >> 5) * 4), 1u << (s & 31)); st64(P(tv), ms / 1000); st64(P(tv + 8), ms % 1000 * 1000); return lib("socketselect", s + 1, rd, 0, 0, tv); };
    const u32 u = lib("socket", 2, 2, 0); CHECK(!lib("bind", u, to(0, 0), 16)); CHECK(!lib("getsockname", u, a, al)); CHECK(ld32(P(a + 4)) == 0x7F000001, "bound where only this PC can reach it: %08X", ld32(P(a + 4))); const u16 port = ld16(P(a + 2));
    auto open = [](u32 ip) { SOCKET s = ::socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in h{}; h.sin_family = AF_INET; h.sin_addr.s_addr = htonl(ip); if (::bind(s, (sockaddr*)&h, sizeof h)) return (SOCKET)INVALID_SOCKET; return s; }; const SOCKET bad = open(0x7F000002), good = open(0x7F000001); CHECK(bad != INVALID_SOCKET && good != INVALID_SOCKET);
    auto say = [&](SOCKET s, const char* t) { sockaddr_in h{}; h.sin_family = AF_INET; h.sin_addr.s_addr = htonl(INADDR_LOOPBACK); h.sin_port = htons(port); CHECK(::sendto(s, t, (int)strlen(t) + 1, 0, (sockaddr*)&h, sizeof h) > 0); }; auto got = [&](const char* t) { return !strcmp((char*)P(buf), t); }; auto clear = [&] { memset(P(buf), 0, 64); };
    // not waiting: nothing is there, whatever a stranger sends
    nonblocking(u, 1); say(bad, "x"); Sleep(20); CHECK(lib("recvfrom", u, buf, 100, 0, a, al) == ~0u && err() == 35); say(bad, "x"); say(bad, "x"); say(good, "one"); say(bad, "x"); say(good, "two"); Sleep(20); clear(); CHECK(lib("recvfrom", u, buf, 100, 0, a, al) == 4 && got("one") && ld32(P(a + 4)) == 0x7F000001);
    CHECK(wait(u, 1000) == 1); CHECK(lib("recv", u, buf, 100, 2) == 4 && got("two"), "looked at"); CHECK(lib("recv", u, buf, 2, 0) == 2, "cut to the buffer"); CHECK(lib("recv", u, buf, 100, 0) == ~0u && err() == 35); say(bad, "x"); Sleep(20); CHECK(lib("recv", u, buf, 100, 2) == ~0u && err() == 35, "a stranger's looked at");
    // select: not ready for a stranger, the time is kept, and it does not turn in circles
    say(bad, "x"); Sleep(20); CHECK(wait(u, 0) == 0); double t = seconds(); say(bad, "x"); CHECK(wait(u, 150) == 0 && !ld32(P(rd))); t = seconds() - t; CHECK(t > 0.12 && t < 1, "%.3f s", t);
    { std::atomic<bool> stop{ false }; std::thread other([&] { while (!stop) { say(bad, "x"); Sleep(5); } }); FILETIME n1, n2, k1, k2, u1, u2; GetThreadTimes(GetCurrentThread(), &n1, &n2, &k1, &u1); t = seconds(); CHECK(wait(u, 1000) == 0); t = seconds() - t; GetThreadTimes(GetCurrentThread(), &n1, &n2, &k2, &u2); stop = true; other.join();
      const double cpu = (double)(k2.dwLowDateTime - k1.dwLowDateTime + u2.dwLowDateTime - u1.dwLowDateTime) / 1e7; CHECK(t > 0.9 && t < 2, "%.3f s", t); CHECK(cpu < 0.3, "%.3f s of the processor", cpu); }
    { std::thread other([&] { Sleep(50); say(bad, "x"); Sleep(100); say(good, "late"); }); t = seconds(); CHECK(wait(u, 3000) == 1); t = seconds() - t; other.join(); CHECK(t > 0.1 && t < 1, "%.3f s", t); clear(); CHECK(lib("recv", u, buf, 100, 0) == 5 && got("late")); }
    { std::thread other([&] { for (int i = 0; i < 20000; i++) say(bad, "flood"); }); double most = 0; for (int i = 0; i < 200; i++) { t = seconds(); lib("recv", u, buf, 100, 0); most = std::max(most, seconds() - t); Sleep(1); } other.join(); CHECK(most < 0.25, "a call that must not wait took %.3f s in a flood", most); while (lib("recv", u, buf, 100, 0) != ~0u) {} for (int i = 0; i < 40 && wait(u, 0); i++) {} }
    // waiting: goes on over a stranger's, ends with the time limit, and when the socket is closed
    nonblocking(u, 0); say(bad, "x"); Sleep(20); CHECK(lib("recv", u, buf, 100, 0x80) == ~0u && err() == 35, "MSG_DONTWAIT"); { std::thread other([&] { Sleep(50); say(bad, "x"); Sleep(100); say(good, "after"); }); t = seconds(); clear(); CHECK(lib("recvfrom", u, buf, 100, 0, a, al) == 6 && got("after")); t = seconds() - t; other.join(); CHECK(t > 0.1 && t < 1, "%.3f s", t); }
    st64(P(tv), 0); st64(P(tv + 8), 200000); CHECK(!lib("setsockopt", u, 0xFFFF, 0x1006, tv, 16)); { std::atomic<bool> stop{ false }; std::thread other([&] { while (!stop) { say(bad, "x"); Sleep(20); } }); t = seconds(); CHECK(lib("recv", u, buf, 100, 0) == ~0u && err() == 35); t = seconds() - t; stop = true; other.join(); CHECK(t > 0.15 && t < 1, "%.3f s", t); }
    st64(P(tv + 8), 0); CHECK(!lib("setsockopt", u, 0xFFFF, 0x1006, tv, 16)); { std::thread other([&] { Sleep(150); PPUContext x{}; x.r[3] = u; import_lookup("socketclose")(x, g_mem); }); t = seconds(); CHECK(lib("recv", u, buf, 100, 0) == ~0u); t = seconds() - t; other.join(); CHECK(t < 1, "closed while waiting: %.3f s", t); }
    // the address the server tells everybody leads to it, and its answers show that address; one that is only this PC's own does too
    for (const u32 ip : { 0xCB007105u, lib("inet_addr", (lib("cellNetCtlInit"), lib("cellNetCtlGetInfo", 16, buf), buf)) }) {
        const u32 w = lib("socket", 2, 2, 0); sockaddr_in h{}; int n = sizeof h; ::getsockname(good, (sockaddr*)&h, &n); const u16 there = ntohs(h.sin_port); strcpy((char*)P(buf), "hello"); CHECK(lib("sendto", w, buf, 6, 0, to(ip, there), 16) == 6, "%08X", ip); char b[16] = {}; n = sizeof h; CHECK(::recvfrom(good, b, 16, 0, (sockaddr*)&h, &n) == 6 && !strcmp(b, "hello"));
        ::sendto(good, "answer", 7, 0, (sockaddr*)&h, n); CHECK(wait(w, 1000) == 1); clear(); CHECK(lib("recvfrom", w, buf, 100, 0, a, al) == 7 && got("answer") && ld32(P(a + 4)) == ip && ld16(P(a + 2)) == there, "%08X", ld32(P(a + 4)));
        if (ip == 0xCB007105) { const u32 x = lib("socket", 2, 2, 0); lib("sendto", x, buf, 6, 0, to(0x7F000001, there), 16); h = {}; n = sizeof h; ::recvfrom(good, b, 16, 0, (sockaddr*)&h, &n); ::sendto(good, "answer", 7, 0, (sockaddr*)&h, n); CHECK(wait(x, 1000) == 1); lib("recvfrom", x, buf, 100, 0, a, al); CHECK(ld32(P(a + 4)) == 0x7F000001, "asked by its own address again"); lib("socketclose", x); }
        lib("socketclose", w); }
    { const u32 w = lib("socket", 2, 2, 0); CHECK(lib("sendto", w, buf, 6, 0, to(0xCB007106, 9), 16) == ~0u && err() == 51, "an address nobody told"); lib("socketclose", w); }
    // the ticket is signed with the invitation's key
    st16(P(v), 2); st16(P(v + 2), 1); const u32 service = svc_alloc(32, 16); strcpy((char*)P(service), SERVICE); CHECK(!lib("sceNpManagerRequestTicket2", 0, v, service, 0, 0, 0, 0)); st32(P(al), 4096); CHECK(!lib("sceNpManagerGetTicket", buf, al)); const std::vector<u8> k(P(buf), P(buf) + ld32(P(al))); CHECK(signed_by(k, key.substr(0, 64))); const std::string all(k.begin(), k.end()); CHECK(all.find("K2MP") != all.npos && all.find("Bob_2") != all.npos);
    ::closesocket(bad); ::closesocket(good); std::error_code ec; fs::remove(folder / "strangers.cfg", ec);
}
