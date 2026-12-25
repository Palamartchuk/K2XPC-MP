#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")
#include "invite.h"
#include <algorithm>
#include <cstring>
#include <fstream>

namespace fs = std::filesystem;
static std::string hex(std::string_view s) { std::string o; for (const uint8_t c : s) { o += "0123456789abcdef"[c >> 4]; o += "0123456789abcdef"[c & 15]; } return o; }
static bool unhex(const std::string& s, size_t bytes, std::string& out) {
    auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    if (s.size() != bytes * 2) return false; out.clear();
    for (size_t i = 0; i < s.size(); i += 2) { const int a = digit(s[i]), b = digit(s[i + 1]); if (a < 0 || b < 0) return false; out += (char)(a << 4 | b); }
    return true;
}
static std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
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

// ---- text: UTF-8 as the standard has it, each character looked at
static bool utf8_next(std::string_view s, size_t& i, uint32_t& c) {
    const uint8_t b = (uint8_t)s[i++]; if (b < 0x80) { c = b; return true; } const int n = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : 1; if (b < 0xC2 || b > 0xF4 || i + n > s.size()) return false;
    c = b & (0x3F >> n); for (int k = 0; k < n; k++) { const uint8_t d = (uint8_t)s[i++]; if ((d & 0xC0) != 0x80) return false; c = c << 6 | (d & 0x3F); }
    return c >= (n == 1 ? 0x80u : n == 2 ? 0x800u : 0x10000u) && c <= 0x10FFFF && (c < 0xD800 || c > 0xDFFF);
}
static void utf8_put(std::string& s, uint32_t c) {
    if (c < 0x80) s += (char)c; else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
}
static bool utf8_valid(std::string_view s) { uint32_t c; for (size_t i = 0; i < s.size();) if (!utf8_next(s, i, c)) return false; return true; }
// A name of a server comes from somebody else and is shown to the player: no line breaks, nothing invisible, nothing that turns the direction of the text around
static bool shown_name(const std::string& s) {
    size_t n = 0; uint32_t c; if (!s.empty() && (s.front() == ' ' || s.back() == ' ')) return false;
    for (size_t i = 0; i < s.size(); n++) {
        if (!utf8_next(s, i, c) || c < 0x20 || (c >= 0x7F && c < 0xA0) || c == 0xAD || c == 0x34F || c == 0x61C || c == 0x115F || c == 0x1160 || c == 0x17B4 || c == 0x17B5 || (c >= 0x180B && c <= 0x180F)
            || (c >= 0x2000 && c <= 0x200F) || (c >= 0x2028 && c <= 0x202F) || (c >= 0x205F && c <= 0x206F) || c == 0x2800 || c == 0x3000 || c == 0x3164 || (c >= 0xE000 && c <= 0xF8FF) || (c >= 0xFE00 && c <= 0xFE0F)
            || c == 0xFEFF || c == 0xFFA0 || (c >= 0xFFF0 && c <= 0xFFFF) || c >= 0xE0000 || (c & 0xFFFE) == 0xFFFE) return false; }
    return n <= 40;
}

// ---- JSON: only what the standard allows, no name twice in an object. A number stays as it is written, so that it goes back unchanged
namespace {
struct Json { enum Kind { null, yes, no, number, text, list, object } kind = null; std::string s; std::vector<Json> l; std::vector<std::pair<std::string, Json>> o;
    const Json* at(std::string_view k) const { for (auto& p : o) if (p.first == k) return &p.second; return nullptr; }
    void set(const char* k, Json v) { for (auto& p : o) if (p.first == k) { p.second = std::move(v); return; } o.emplace_back(k, std::move(v)); } };
Json json_text(const std::string& s) { Json j; j.kind = Json::text; j.s = s; return j; }
Json json_one() { Json j; j.kind = Json::number; j.s = "1"; return j; }
struct Reader {
    std::string_view t; size_t i = 0; int deep = 0;
    void space() { while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\r' || t[i] == '\n')) i++; }
    bool is(char c) { space(); if (i >= t.size() || t[i] != c) return false; i++; return true; }
    bool word(const char* w) { if (t.substr(i, strlen(w)) != w) return false; i += strlen(w); return true; }
    bool four(uint32_t& v) { v = 0; for (int k = 0; k < 4; k++, i++) { if (i >= t.size()) return false; const char c = t[i]; const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d < 0) return false; v = v << 4 | (uint32_t)d; } return true; }
    bool string(std::string& s) { // after its first quote
        for (;;) {
            if (i >= t.size() || (uint8_t)t[i] < 0x20) return false; const char c = t[i++]; if (c == '"') return true; if (c != '\\') { s += c; continue; }
            if (i >= t.size()) return false; const char e = t[i++]; const char* from = "\"\\/bfnrt", * at = e ? strchr(from, e) : nullptr; if (at) { s += "\"\\/\b\f\n\r\t"[at - from]; continue; }
            uint32_t v, w; if (e != 'u' || !four(v) || (v >= 0xDC00 && v < 0xE000)) return false;
            if (v >= 0xD800 && v < 0xDC00) { if (!word("\\u") || !four(w) || w < 0xDC00 || w > 0xDFFF) return false; v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00); }
            utf8_put(s, v); } }
    bool digits() { const size_t from = i; while (i < t.size() && t[i] >= '0' && t[i] <= '9') i++; return i > from; }
    bool value(Json& j) { if (++deep > 32) return false; const bool ok = inside(j); deep--; return ok; }
    bool inside(Json& j) {
        space(); if (i >= t.size()) return false; const char c = t[i];
        if (c == '"') { i++; j.kind = Json::text; return string(j.s); }
        if (c == '{') { i++; j.kind = Json::object; if (is('}')) return true;
            do { std::string k; Json v; if (!is('"') || !string(k) || j.at(k) || !is(':') || !value(v)) return false; j.o.emplace_back(std::move(k), std::move(v)); } while (is(',')); return is('}'); }
        if (c == '[') { i++; j.kind = Json::list; if (is(']')) return true; do { Json v; if (!value(v)) return false; j.l.push_back(std::move(v)); } while (is(',')); return is(']'); }
        if (word("true")) { j.kind = Json::yes; return true; } if (word("false")) { j.kind = Json::no; return true; } if (word("null")) return true;
        const size_t from = i; j.kind = Json::number; if (t[i] == '-') i++; if (i < t.size() && t[i] == '0') i++; else if (!digits()) return false;
        if (i < t.size() && t[i] == '.') { i++; if (!digits()) return false; } if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) { i++; if (i < t.size() && (t[i] == '+' || t[i] == '-')) i++; if (!digits()) return false; }
        j.s = t.substr(from, i - from); return true; }
};
void quote(std::string& o, const std::string& s) { o += '"'; for (const char c : s) if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((uint8_t)c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; } else o += c; o += '"'; }
void print(std::string& o, const Json& j, int in = 0) {
    const std::string line = "\n" + std::string((size_t)(in + 1) * 2, ' '), end = "\n" + std::string((size_t)in * 2, ' ');
    switch (j.kind) {
    case Json::null: o += "null"; break; case Json::yes: o += "true"; break; case Json::no: o += "false"; break; case Json::number: o += j.s; break; case Json::text: quote(o, j.s); break;
    case Json::list: o += '['; for (size_t k = 0; k < j.l.size(); k++) { o += k ? "," + line : line; print(o, j.l[k], in + 1); } o += j.l.empty() ? "]" : end + "]"; break;
    case Json::object: o += '{'; for (size_t k = 0; k < j.o.size(); k++) { o += k ? "," + line : line; quote(o, j.o[k].first); o += ": "; print(o, j.o[k].second, in + 1); } o += j.o.empty() ? "}" : end + "}"; break; }
}
bool json_read(std::string_view t, Json& j) { if (t.starts_with("\xEF\xBB\xBF")) t.remove_prefix(3); if (!utf8_valid(t)) return false; Reader r{ t }; if (!r.value(j) || j.kind != Json::object) return false; r.space(); return r.i == t.size(); }
}

// ---- files
enum class Got { missing, no, yes };
static Got slurp(const fs::path& p, std::string& s, size_t most) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? Got::missing : Got::no; }
    s.resize(most + 1); DWORD n = 0; const bool ok = ReadFile(f, s.data(), (DWORD)s.size(), &n, nullptr); CloseHandle(f); s.resize(n); return ok && n <= most ? Got::yes : Got::no;
}
static bool replace(const fs::path& p, const std::string& s) { // whole or not at all; the server may be reading the old one just now
    std::error_code ec; fs::create_directories(p.parent_path(), ec); auto t = p; t += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    HANDLE f = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0; bool ok = WriteFile(f, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size() && FlushFileBuffers(f); CloseHandle(f);
    if (ok) for (int i = 0; !(ok = MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) && i < 20; i++) Sleep(25);
    if (!ok) DeleteFileW(t.c_str()); return ok;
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
