#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")
#include "invite.h"
#include "json.h"
#include <algorithm>
#include <cstring>
#include <fstream>

namespace fs = std::filesystem;
static std::string file_text(const fs::path& p) { const auto u = p.filename().u8string(); return "\"" + std::string(u.begin(), u.end()) + "\""; }

// ---- P-256 by Windows
namespace {
struct Key { // 64 bytes: the public half, to check; 96: to sign
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_KEY_HANDLE k = nullptr;
    explicit Key(std::string_view key) {
        uint8_t blob[8 + 96]; const bool whole = key.size() == 96; if (!whole && key.size() != 64) return;
        const BCRYPT_ECCKEY_BLOB head{ whole ? (ULONG)BCRYPT_ECDSA_PRIVATE_P256_MAGIC : (ULONG)BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32 }; memcpy(blob, &head, 8); memcpy(blob + 8, key.data(), key.size());
        if (BCryptOpenAlgorithmProvider(&a, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) || BCryptImportKeyPair(a, nullptr, whole ? BCRYPT_ECCPRIVATE_BLOB : BCRYPT_ECCPUBLIC_BLOB, &k, blob, (ULONG)(8 + key.size()), 0)) k = nullptr;
        SecureZeroMemory(blob, sizeof blob); }
    ~Key() { if (k) BCryptDestroyKey(k); if (a) BCryptCloseAlgorithmProvider(a, 0); }
    Key(const Key&) = delete; Key& operator=(const Key&) = delete;
};
}
std::string player_key_make() {
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_KEY_HANDLE k = nullptr; uint8_t blob[8 + 96]; ULONG n = 0; std::string key;
    if (!BCryptOpenAlgorithmProvider(&a, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) && !BCryptGenerateKeyPair(a, &k, 256, 0) && !BCryptFinalizeKeyPair(k, 0)
        && !BCryptExportKey(k, nullptr, BCRYPT_ECCPRIVATE_BLOB, blob, sizeof blob, &n, 0) && n == sizeof blob) key.assign((char*)blob + 8, 96);
    SecureZeroMemory(blob, sizeof blob); if (k) BCryptDestroyKey(k); if (a) BCryptCloseAlgorithmProvider(a, 0); return key;
}
bool player_key_valid(const std::string& key) { // Windows does not compare the halves: what one signs the other must accept
    if (key.size() != 96) return false; const Key whole(key), open(std::string_view(key).substr(0, 64)); if (!whole.k || !open.k) return false;
    uint8_t h[20] = { 1 }, sig[64]; ULONG n; return !BCryptSignHash(whole.k, nullptr, h, 20, sig, 64, &n, 0) && !BCryptVerifySignature(open.k, nullptr, h, 20, sig, 64, 0);
}
std::string player_key_public(const std::string& key) { return key.size() == 96 ? hex(std::string_view(key).substr(0, 64)) : std::string(); }
std::string player_key_mark(const std::string& key) {
    std::string open; uint8_t h[32]; if (key.size() == 96) open = key.substr(0, 64); else if (!unhex(key, 64, open)) return {};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)open.data(), 64, h, 32)) return {};
    std::string s, d = hex(std::string_view((char*)h, 8)); for (size_t i = 0; i < 16; i++) { if (i && i % 4 == 0) s += ' '; s += (char)toupper(d[i]); } return s;
}

// ---- the invitation
static bool whole_root(const std::string& der) { // its signature of itself: a byte that was lost on the way would only show when the menus do not open
    const CERT_CONTEXT* c = CertCreateCertificateContext(X509_ASN_ENCODING, (const BYTE*)der.data(), (DWORD)der.size()); if (!c) return false;
    const bool ok = CryptVerifyCertificateSignatureEx(0, X509_ASN_ENCODING, CRYPT_VERIFY_CERT_SIGN_SUBJECT_CERT, (void*)c, CRYPT_VERIFY_CERT_SIGN_ISSUER_CERT, (void*)c, 0, nullptr); CertFreeCertificateContext(c); return ok; }
static std::string problem(const Invitation& i, std::string& der) { // der: the root as it is to be used
    if (!net_server_problem(i.server).empty()) return "its server's address is not one"; if (!shown_name(i.server_name)) return "its server's name cannot be shown"; if (!net_name_problem(i.player).empty()) return "its player's name is not allowed";
    der = i.root; if (!net_root_check(der, "root").empty() || der != i.root || !whole_root(der)) return "its certificate cannot be used"; if (!player_key_valid(i.key)) return "its key is damaged"; return {};
}
std::string invite_parse(std::string_view text, Invitation& out) {
    out = {}; auto no = [](const std::string& why) { return "This invitation cannot be used: " + why + ". Ask the host for a new one."; }; Json j; if (text.size() > 16384 || !json_read(text, j)) return no("the file is damaged, or not an invitation");
    const Json* v = j.at("k2invite"); if (!v || v->kind != Json::number) return no("the file is not an invitation"); if (v->s != "1") return "This invitation is from another version of K2XPC. Update K2XPC, or ask the host for one from this version.";
    std::string s[6]; static const char* names[6] = { "server", "server_name", "player", "root", "key", "k2invite" };
    for (auto& [k, x] : j.o) { const size_t n = (size_t)(std::find(names, names + 6, k) - names); if (n == 6 || (n < 5 && x.kind != Json::text)) return no("it has an entry that does not belong there"); s[n] = x.s; }
    for (const char* k : { "server", "server_name", "player", "root", "key" }) if (!j.at(k)) return no("it is not complete");
    Invitation i{ s[0], s[1], s[2] }; if (!unhex(s[4], 96, i.key)) return no("its key is damaged");
    { const std::string& b = s[3]; const size_t pad = b.ends_with("==") ? 2 : b.ends_with("=") ? 1 : 0; if (b.empty() || b.size() % 4 || b.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") < b.size() - pad) return no("its certificate cannot be used");
      DWORD n = (DWORD)b.size(); i.root.resize(n); if (!CryptStringToBinaryA(b.data(), (DWORD)b.size(), CRYPT_STRING_BASE64, (BYTE*)i.root.data(), &n, nullptr, nullptr)) return no("its certificate cannot be used"); i.root.resize(n); }
    std::string der; if (const std::string w = problem(i, der); !w.empty()) return no(w); out = i; return {};
}
std::string invite_text(const Invitation& i, std::string& text) {
    text.clear(); std::string der; if (const std::string w = problem(i, der); !w.empty()) return "The invitation cannot be made: " + w + ".";
    DWORD n = 0; CryptBinaryToStringA((const BYTE*)i.root.data(), (DWORD)i.root.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &n); std::string b(n, 0); if (!CryptBinaryToStringA((const BYTE*)i.root.data(), (DWORD)i.root.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, b.data(), &n)) return "The invitation cannot be made."; b.resize(n);
    Json j; j.kind = Json::object; j.set("k2invite", json_one()); j.set("server", json_text(i.server)); j.set("server_name", json_text(i.server_name)); j.set("player", json_text(i.player)); j.set("root", json_text(b)); j.set("key", json_text(hex(i.key)));
    print(text, j); text += '\n'; if (text.size() > 16384) { text.clear(); return "The invitation cannot be made: the server's certificate is too long."; } return {};
}
std::string invite_read(const fs::path& file, Invitation& i) { i = {}; std::string s; if (slurp(file, s, 16384) != Got::yes) return "The invitation " + file_text(file) + " cannot be opened, or is not one."; return invite_parse(s, i); }
std::string invite_write(const fs::path& file, const Invitation& i) { std::string s; if (std::string w = invite_text(i, s); !w.empty()) return w; return replace(file, s) ? "" : "The invitation " + file_text(file) + " cannot be saved there."; }
std::string invite_accept(const Invitation& i, const fs::path& settings, NetSettings& s) {
    std::string der; if (const std::string w = problem(i, der); !w.empty()) return "This invitation cannot be used: " + w + "."; if (s.unread) return "The online settings cannot be opened: another program uses them. Try again in a moment.";
    NetSettings n; n.log = s.log; n.region = s.region; n.name = i.player; n.server_name = i.server_name; n.player_key = i.key; n.ca_file = settings.parent_path() / "online_root.der"; n.ca = i.root; if (!net_ip(i.server, n.server)) n.host = i.server;
    std::string was; const Got had = slurp(n.ca_file, was, 1 << 20); if (had == Got::no || !replace(n.ca_file, i.root)) return "The invitation's certificate cannot be saved in K2XPC's userdata folder.";
    if (!net_settings_write(settings, n)) { std::error_code ec; if (had == Got::yes) replace(n.ca_file, was); else fs::remove(n.ca_file, ec); return "The online settings cannot be saved in K2XPC's userdata folder."; } // as it was
    s = n; return {};
}

// ---- the host's files
static std::string load(const fs::path& file, Json& j) { // an object with "version": 1
    std::string s; const Got g = slurp(file, s, 4 << 20); if (g == Got::missing) { j = {}; j.kind = Json::object; j.set("version", json_one()); return {}; }
    if (g == Got::no) return "The server's file " + file_text(file) + " cannot be opened."; if (!json_read(s, j)) return "The server's file " + file_text(file) + " is damaged.";
    const Json* v = j.at("version"); return v && v->kind == Json::number && v->s == "1" ? "" : "The server's file " + file_text(file) + " is from another version.";
}
static std::string players_problem(const std::vector<HostPlayer>& players) {
    std::string k; for (size_t i = 0; i < players.size(); i++) {
        const HostPlayer& p = players[i]; if (!net_name_problem(p.name).empty()) return "The list of players has a name that is not allowed."; if (!unhex(p.key, 64, k) || !Key(k).k) return "The key of " + p.name + " in the list of players is damaged.";
        for (size_t n = 0; n < i; n++) if (lower(players[n].name) == lower(p.name)) return "The list of players has the name " + p.name + " twice."; }
    return {};
}
std::string host_players_read(const fs::path& file, std::vector<HostPlayer>& players) {
    players.clear(); Json j; if (std::string w = load(file, j); !w.empty()) return w; const Json* l = j.at("players"); if (!l) return {}; const std::string bad = "The server's file " + file_text(file) + " is damaged."; if (l->kind != Json::list) return bad;
    std::vector<HostPlayer> r; for (auto& e : l->l) { const Json* n = e.at("name"), * k = e.at("key"), * on = e.at("enabled"); if (!n || n->kind != Json::text || !k || k->kind != Json::text || !on || (on->kind != Json::yes && on->kind != Json::no)) return bad; r.push_back({ n->s, lower(k->s), on->kind == Json::yes }); }
    if (std::string w = players_problem(r); !w.empty()) return w; players = r; return {};
}
std::string host_players_write(const fs::path& file, const std::vector<HostPlayer>& players) {
    if (std::string w = players_problem(players); !w.empty()) return w; Json j; if (std::string w = load(file, j); !w.empty()) return w; std::vector<Json> old; if (const Json* l = j.at("players")) { if (l->kind != Json::list) return "The server's file " + file_text(file) + " is damaged."; old = l->l; }
    Json list; list.kind = Json::list; for (auto& p : players) {
        Json e; e.kind = Json::object; for (auto& o : old) if (const Json* n = o.at("name"); n && n->kind == Json::text && lower(n->s) == lower(p.name)) { e = o; break; }
        Json on; on.kind = p.enabled ? Json::yes : Json::no; e.set("name", json_text(p.name)); e.set("key", json_text(lower(p.key))); e.set("enabled", on); list.l.push_back(e); }
    j.set("players", list); std::string s; print(s, j); return replace(file, s + "\n") ? "" : "The list of players cannot be saved in the server's folder.";
}
static std::string host_problem(const HostSettings& h) {
    uint32_t ip; if (!net_ip(h.listen, ip) || ip >= 0xE0000000) return "The address the server listens on must be an IPv4 address of this PC."; if (std::string w = net_server_problem(h.address); !w.empty()) return w;
    return {};
}
std::string host_settings_read(const fs::path& file, HostSettings& h) {
    h = {}; Json j; if (std::string w = load(file, j); !w.empty()) return w; HostSettings r; for (auto [k, to] : { std::pair{ "listen", &r.listen }, std::pair{ "address", &r.address } }) if (const Json* v = j.at(k)) { if (v->kind != Json::text) return "The server's file " + file_text(file) + " is damaged."; *to = v->s; }
    if (std::string w = host_problem(r); !w.empty()) return w; h = r; return {};
}
std::string host_settings_write(const fs::path& file, const HostSettings& h) {
    if (std::string w = host_problem(h); !w.empty()) return w; Json j; if (std::string w = load(file, j); !w.empty()) return w; j.set("listen", json_text(h.listen)); j.set("address", json_text(h.address));
    std::string s; print(s, j); return replace(file, s + "\n") ? "" : "The server's settings cannot be saved in its folder.";
}

// ---- the ticket
static std::string sign(const std::vector<uint8_t>& m, const std::string& key) { // ECDSA with SHA-1 over m, in DER, always 70 bytes: the ticket's lengths are part of what is signed
    const Key k(key); uint8_t h[20], sig[64]; ULONG n; if (key.size() != 96 || !k.k || BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, (PUCHAR)m.data(), (ULONG)m.size(), h, 20)) return {};
    for (int i = 0; i < 1000 && !BCryptSignHash(k.k, nullptr, h, 20, sig, 64, &n, 0); i++)
        if (sig[0] - 1u < 127 && sig[32] - 1u < 127) return std::string("\x30\x44\x02\x20", 4) + std::string((char*)sig, 32) + "\x02\x20" + std::string((char*)sig + 32, 32);
    return {};
}
std::vector<uint8_t> ticket_make(const TicketFor& f, const std::string& key) {
    std::vector<uint8_t> b, t; auto put = [](std::vector<uint8_t>& o, uint64_t v, int n) { while (n--) o.push_back((uint8_t)(v >> n * 8)); };
    auto item = [&](std::vector<uint8_t>& o, uint32_t type, const std::string& d, size_t len) { put(o, type, 2); put(o, len, 2); for (size_t i = 0; i < len; i++) o.push_back(i < d.size() ? (uint8_t)d[i] : 0); };
    auto num = [&](uint32_t type, uint64_t v, int n) { put(b, type, 2); put(b, (uint64_t)n, 2); put(b, v, n); };
    std::string serial = f.serial; if (serial.empty()) { uint8_t r[10]; if (BCryptGenRandom(nullptr, r, 10, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return {}; serial = hex(std::string_view((char*)r, 10)); }
    uint64_t user = 14695981039346656037ull; for (char c : f.name) user = (user ^ (uint8_t)c) * 1099511628211ull;
    item(b, 8, serial, 20); num(1, 0x100, 4); num(7, (uint64_t)f.issued, 8); num(7, (uint64_t)f.expires, 8);
    num(2, user >> 1, 8); item(b, 4, f.name, 32); item(b, 8, f.region, 4);
    item(b, 4, "un", 4); item(b, 8, f.service, 24); num(1, 0, 4); num(0, 0, 0); num(0, 0, 0);
    const std::string none("\x30\x06\x02\x01\x01\x02\x01\x01", 8); const size_t len = key.empty() ? none.size() : 70; // unsigned: the numbers 1 and 1, which sign nothing
    put(t, f.major << 12 | 0x100 | f.minor, 2); put(t, 0, 4); put(t, b.size() + 8 + 8 + 4 + len, 2);
    put(t, 0x3000, 2); put(t, b.size(), 2); t.insert(t.end(), b.begin(), b.end());
    put(t, 0x3002, 2); put(t, 8 + 4 + len, 2); item(t, 8, f.signer, 4); put(t, 8, 2); put(t, len, 2);
    const std::string sig = key.empty() ? none : sign(t, key); if (sig.empty()) return {}; t.insert(t.end(), sig.begin(), sig.end()); return t;
}
