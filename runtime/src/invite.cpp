#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")
#include "invite.h"
#include "p256.h"
#include "files.h"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;
using namespace files_json;
static std::string file_text(const fs::path& p) { const auto u = p.filename().u8string(); return "\"" + std::string(u.begin(), u.end()) + "\""; }

// ---- the invitation
static bool whole_root(const std::string& der) { // its signature of itself: a byte that was lost on the way would only show when the menus do not open
    const CERT_CONTEXT* c = CertCreateCertificateContext(X509_ASN_ENCODING, (const BYTE*)der.data(), (DWORD)der.size()); if (!c) return false;
    const bool ok = CryptVerifyCertificateSignatureEx(0, X509_ASN_ENCODING, CRYPT_VERIFY_CERT_SIGN_SUBJECT_CERT, (void*)c, CRYPT_VERIFY_CERT_SIGN_ISSUER_CERT, (void*)c, 0, nullptr); CertFreeCertificateContext(c); return ok; }
static bool code_valid(const std::string& c) { return c.size() == 26 && c.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ234567") == c.npos; }
static int64_t unix_now() { return (int64_t)_time64(nullptr); }
static std::string problem(const Invitation& i, std::string& der) { // der: the root as it is to be used
    if (!net_server_problem(i.server).empty()) return "its server's address is not one"; if (!shown_name(i.server_name, 40)) return "its server's name cannot be shown"; if (!net_name_problem(i.player).empty()) return "its player's name is not allowed";
    der = i.root; if (!net_root_check(der, "root").empty() || der != i.root || !whole_root(der)) return "its certificate cannot be used"; if (!player_key_valid(i.key)) return "its key is damaged"; return {};
}
std::string invite_parse(std::string_view text, Invitation& out) {
    out = {}; auto no = [](const std::string& why) { return "This invitation cannot be used: " + why + ". Ask the host for a new one."; }; Json j; if (text.size() > 16384 || !json_read(text, j)) return no("the file is damaged, or not an invitation");
    const Json* v = j.at("k2invite"); if (!v || v->kind != Json::number) return no("the file is not an invitation"); if (v->s == "2") {
        for (auto& [k, x] : j.o) if (k != "k2invite" && k != "server" && k != "code" && k != "until") return no("it has an entry that does not belong there");
        const Json* e = j.at("server"), * c = j.at("code"), * u = j.at("until"); if (!e || !c || !u) return no("it is not complete"); if (e->kind != Json::object || c->kind != Json::text || u->kind != Json::number) return no("the file is damaged");
        Invitation i; std::string t; print(t, *e); if (!server_entry_parse(t, i.entry).empty()) return no("what it says about the server cannot be used"); i.code = c->s; if (!json_whole(*u, i.until)) return no("its date cannot be read");
        if (i.code.empty() ? !i.entry.open : !code_valid(i.code)) return no("its code is damaged"); if (i.until && i.until <= unix_now()) return "This invitation has ended. Ask the host for a new one."; out = i; return {}; }
    if (v->s != "1") return "This invitation is from another version of K2XPC. Update K2XPC, or ask the host for one from this version.";
    std::string s[6]; static const char* names[6] = { "server", "server_name", "player", "root", "key", "k2invite" };
    for (auto& [k, x] : j.o) { const size_t n = (size_t)(std::find(names, names + 6, k) - names); if (n == 6 || (n < 5 && x.kind != Json::text)) return no("it has an entry that does not belong there"); s[n] = x.s; }
    for (const char* k : { "server", "server_name", "player", "root", "key" }) if (!j.at(k)) return no("it is not complete");
    Invitation i; i.version = 1; i.server = s[0]; i.server_name = s[1]; i.player = s[2]; if (!unhex(s[4], 96, i.key)) return no("its key is damaged");
    { const std::string& b = s[3]; const size_t pad = b.ends_with("==") ? 2 : b.ends_with("=") ? 1 : 0; if (b.empty() || b.size() % 4 || b.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") < b.size() - pad) return no("its certificate cannot be used");
      DWORD n = (DWORD)b.size(); i.root.resize(n); if (!CryptStringToBinaryA(b.data(), (DWORD)b.size(), CRYPT_STRING_BASE64, (BYTE*)i.root.data(), &n, nullptr, nullptr)) return no("its certificate cannot be used"); i.root.resize(n); }
    std::string der; if (const std::string w = problem(i, der); !w.empty()) return no(w); out = i; return {};
}
std::string invite_text(const Invitation& i, std::string& text) {
    text.clear(); if (i.version == 2) {
        const std::string bad = "The invitation cannot be made: "; std::string t; if (const std::string w = server_entry_text(i.entry, t); !w.empty()) return w; if (i.code.empty() ? !i.entry.open : !code_valid(i.code)) return bad + "it has no code."; if (i.until < 0 || (i.until && i.until <= unix_now())) return bad + "its last day is over.";
        Json e, j; if (!json_read(t, e)) return bad + "the server cannot be described."; j.kind = Json::object; j.set("k2invite", json_number(2)); j.set("server", e); j.set("code", json_text(i.code)); j.set("until", json_number(i.until));
        print(text, j); text += '\n'; if (text.size() > 16384) { text.clear(); return bad + "the server's certificate is too long."; } return {}; }
    std::string der; if (const std::string w = problem(i, der); !w.empty()) return "The invitation cannot be made: " + w + ".";
    DWORD n = 0; CryptBinaryToStringA((const BYTE*)i.root.data(), (DWORD)i.root.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &n); std::string b(n, 0); if (!CryptBinaryToStringA((const BYTE*)i.root.data(), (DWORD)i.root.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, b.data(), &n)) return "The invitation cannot be made."; b.resize(n);
    Json j; j.kind = Json::object; j.set("k2invite", json_number(1)); j.set("server", json_text(i.server)); j.set("server_name", json_text(i.server_name)); j.set("player", json_text(i.player)); j.set("root", json_text(b)); j.set("key", json_text(hex(i.key)));
    print(text, j); text += '\n'; if (text.size() > 16384) { text.clear(); return "The invitation cannot be made: the server's certificate is too long."; } return {};
}
std::string invite_read(const fs::path& file, Invitation& i) { i = {}; std::string s; if (slurp(file, s, 16384) != Got::yes) return "The invitation " + file_text(file) + " cannot be opened, or is not one."; return invite_parse(s, i); }
std::string invite_write(const fs::path& file, const Invitation& i) { std::string s; if (std::string w = invite_text(i, s); !w.empty()) return w; return replace(file, s) ? "" : "The invitation " + file_text(file) + " cannot be saved there."; }
static bool tunnel_word(const std::string& t) { // as in a server entry: 64 hex digits, and ":port" when it is not the usual one
    if (t.size() < 64 || t.find_first_not_of("0123456789abcdef") < 64) return false; if (t.size() == 64) return true; const std::string p = t.substr(65); return t[64] == ':' && !p.empty() && p.size() <= 5 && p[0] != '0' && p.find_first_not_of("0123456789") == p.npos && std::stoi(p) <= 65535; }
bool invite_link_find(std::string_view text, InviteLink& l) {
    l = {}; constexpr std::string_view mark = "#join="; for (size_t at = 0; (at = text.find(mark, at)) != text.npos;) {
        at += mark.size(); const size_t end = text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-:/", at); std::string t(text.substr(at, end == text.npos ? end : end - at)); while (!t.empty() && (t.back() == '.' || t.back() == '/' || t.back() == ':')) t.pop_back(); // the end of a sentence
        const size_t a = t.find('/'), b = a == t.npos ? a : t.find('/', a + 1); if (a == t.npos) continue; InviteLink r{ t.substr(0, a), t.substr(a + 1, b == t.npos ? b : b - a - 1), b == t.npos ? "" : t.substr(b + 1) };
        if (r.address.size() <= 253 && net_server_problem(r.address).empty() && tunnel_word(r.tunnel) && (r.code.empty() ? b == t.npos : code_valid(r.code))) { l = r; return true; } } return false;
}
std::string invite_link(const ServerEntry& e, const std::string& code) { const InviteLink want{ e.address, e.tunnel, code }; InviteLink l; const std::string s = kJoinPage + e.address + "/" + e.tunnel + (code.empty() ? "" : "/" + code); return invite_link_find(s, l) && l == want ? s : std::string(); }
std::string invite_accept(const Invitation& i, const fs::path& settings, NetSettings& s) {
    if (i.version != 1) return "This invitation is for a server's list of players, not for the settings."; std::string der; if (const std::string w = problem(i, der); !w.empty()) return "This invitation cannot be used: " + w + "."; if (s.unread) return "The online settings cannot be opened: another program uses them. Try again in a moment.";
    NetSettings n; n.log = s.log; n.region = s.region; n.name = i.player; n.server_name = i.server_name; n.player_key = i.key; n.ca_file = settings.parent_path() / "online_root.der"; n.ca = i.root; if (!net_ip(i.server, n.server)) n.host = i.server;
    std::string was; const Got had = slurp(n.ca_file, was, 1 << 20); if (had == Got::no || !replace(n.ca_file, i.root)) return "The invitation's certificate cannot be saved in K2XPC's userdata folder.";
    if (!net_settings_write(settings, n)) { std::error_code ec; if (had == Got::yes) replace(n.ca_file, was); else fs::remove(n.ca_file, ec); return "The online settings cannot be saved in K2XPC's userdata folder."; } // as it was
    s = n; return {};
}

// ---- the host's files
static std::string damaged(const fs::path& f) { return "The server's file " + file_text(f) + " is damaged."; }
static std::string load(const fs::path& file, Json& j, const char* newest = "1") { // an object with "version", from 1 on
    std::string s; const Got g = slurp(file, s, 4 << 20); if (g == Got::missing) { j = {}; j.kind = Json::object; j.set("version", json_number(1)); return {}; }
    if (g == Got::no) return "The server's file " + file_text(file) + " cannot be opened."; if (!json_read(s, j)) return damaged(file);
    const Json* v = j.at("version"); return v && v->kind == Json::number && (v->s == "1" || v->s == newest) ? "" : "The server's file " + file_text(file) + " is from another version.";
}
static const char kBusy[] = "The server's files are in use. Try again in a moment.";
static std::string players_problem(const std::vector<HostPlayer>& players) {
    std::string k; std::unordered_set<std::string> names; for (const HostPlayer& p : players) {
        if (!net_name_problem(p.name).empty()) return "The list of players has a name that is not allowed."; if (!unhex(p.key, 64, k) || !P256(k).k) return "The key of " + p.name + " in the list of players is damaged.";
        if (!shown_name(p.note, 200) || !shown_name(p.by, 40) || p.added < 0) return "The note about " + p.name + " in the list of players cannot be used."; if (!names.insert(lower(p.name)).second) return "The list of players has the name " + p.name + " twice."; }
    return {};
}
static bool player_of(const Json& e, HostPlayer& p) { // version 1 has the first three
    const Json* n = e.at("name"), * k = e.at("key"), * on = e.at("enabled"), * bad = e.at("banned"), * by = e.at("by"), * note = e.at("note"), * added = e.at("added"); auto flag = [](const Json* f) { return f->kind == Json::yes || f->kind == Json::no; };
    if (!n || n->kind != Json::text || !k || k->kind != Json::text || !on || !flag(on) || (bad && !flag(bad)) || (by && by->kind != Json::text) || (note && note->kind != Json::text) || (added && !json_whole(*added, p.added))) return false;
    p.name = n->s; p.key = lower(k->s); p.enabled = on->kind == Json::yes; p.banned = bad && bad->kind == Json::yes; p.by = by ? by->s : ""; p.note = note ? note->s : ""; return true;
}
static std::string players_take(const fs::path& file, Json& j, std::vector<HostPlayer>& players) {
    if (std::string w = load(file, j, "2"); !w.empty()) return w; const Json* l = j.at("players"); if (!l) return {}; if (l->kind != Json::list) return damaged(file);
    std::vector<HostPlayer> r; for (auto& e : l->l) { HostPlayer p; if (!player_of(e, p)) return damaged(file); r.push_back(p); }
    if (std::string w = players_problem(r); !w.empty()) return w; players = r; return {};
}
static std::string players_give(const fs::path& file, Json& j, const std::vector<HostPlayer>& players) {
    if (std::string w = players_problem(players); !w.empty()) return w; std::unordered_map<std::string, const Json*> old; std::vector<Json> were; if (const Json* l = j.at("players")) { if (l->kind != Json::list) return damaged(file); were = l->l; }
    for (auto& o : were) if (const Json* n = o.at("name"); n && n->kind == Json::text) old.emplace(lower(n->s), &o);
    Json list; list.kind = Json::list; for (auto& p : players) {
        Json e; e.kind = Json::object; if (const auto o = old.find(lower(p.name)); o != old.end()) e = *o->second;
        e.set("name", json_text(p.name)); e.set("key", json_text(lower(p.key))); e.set("enabled", json_flag(p.enabled)); e.set("banned", json_flag(p.banned)); e.set("added", json_number(p.added)); e.set("by", json_text(p.by)); e.set("note", json_text(p.note)); list.l.push_back(e); }
    j.set("version", json_number(2)); j.set("players", list); std::string s; print(s, j); return replace(file, s + "\n") ? "" : "The list of players cannot be saved in the server's folder.";
}
std::string host_players_read(const fs::path& file, std::vector<HostPlayer>& players) { players.clear(); Json j; return players_take(file, j, players); }
std::string host_players_write(const fs::path& file, const std::vector<HostPlayer>& players) {
    if (std::string w = players_problem(players); !w.empty()) return w; const FileLock l(file); if (!l) return kBusy; Json j; if (std::string w = load(file, j, "2"); !w.empty()) return w; return players_give(file, j, players); }
template<class F> static std::string players_change(const fs::path& file, F&& change) {
    const FileLock l(file); if (!l) return kBusy; Json j; std::vector<HostPlayer> all; if (std::string w = players_take(file, j, all); !w.empty()) return w; if (std::string w = change(all); !w.empty()) return w; return players_give(file, j, all); }
static HostPlayer* named(std::vector<HostPlayer>& all, const std::string& name) { for (auto& p : all) if (lower(p.name) == lower(name)) return &p; return nullptr; }
std::string host_player_put(const fs::path& file, const HostPlayer& p) { return players_change(file, [&](auto& all) { HostPlayer n = p; if (HostPlayer* o = named(all, p.name)) { if (!n.added) n.added = o->added; *o = n; } else { if (!n.added) n.added = unix_now(); all.push_back(n); } return std::string(); }); }
std::string host_player_remove(const fs::path& file, const std::string& name) { return players_change(file, [&](auto& all) { std::erase_if(all, [&](auto& p) { return lower(p.name) == lower(name); }); return std::string(); }); }
std::string host_player_ban(const fs::path& file, const std::string& name, bool banned) { return players_change(file, [&](auto& all) { HostPlayer* p = named(all, name); if (!p) return name + " is not in the list of players any more."; p->banned = banned; return std::string(); }); }

static bool hex_word(const std::string& s, size_t digits) { return s.size() == digits && s.find_first_not_of("0123456789abcdef") == s.npos; }
static std::string access_take(const fs::path& file, Json& j, HostAccess& a) {
    if (std::string w = load(file, j); !w.empty()) return w; HostAccess r; auto text = [&](const char* k, std::string& to, size_t most) { const Json* v = j.at(k); if (v) to = v->s; return !v || (v->kind == Json::text && shown_name(to, most)); };
    std::string entry = "invited"; if (!text("entry", entry, 10) || (entry != "open" && entry != "invited") || !text("name", r.name, 40) || !text("operator", r.who, 40) || !text("rules", r.rules, 300)) return damaged(file); r.open = entry == "open";
    if (const Json* l = j.at("codes")) { if (l->kind != Json::list) return damaged(file); for (auto& e : l->l) {
        const Json* id = e.at("id"), * h = e.at("code_sha256"), * n = e.at("left"), * u = e.at("until"), * t = e.at("note"); int64_t left; AccessCode c; if (!id || !h || !n || !u || id->kind != Json::text || h->kind != Json::text || (t && (t->kind != Json::text || !shown_name(t->s, 200))) || !json_whole(*n, left) || !json_whole(*u, c.until) || !hex_word(id->s, 8) || !hex_word(h->s, 64) || left > 1000) return damaged(file);
        c.id = id->s; c.sha256 = h->s; c.left = (int)left; if (t) c.note = t->s; r.codes.push_back(c); } }
    a = r; return {};
}
static std::string access_give(const fs::path& file, const Json& j) { std::string s; print(s, j); return replace(file, s + "\n") ? "" : "The server's settings cannot be saved in its folder."; }
std::string host_access_read(const fs::path& file, HostAccess& a) { a = {}; Json j; return access_take(file, j, a); }
std::string host_access_set(const fs::path& file, bool open, const std::string& name, const std::string& who, const std::string& rules) {
    if (!shown_name(name, 40)) return "The server's name can have up to 40 characters."; if (!shown_name(who, 40)) return "The name of who runs it can have up to 40 characters."; if (!shown_name(rules, 300)) return "The rules can have up to 300 characters, in one line.";
    const FileLock l(file); if (!l) return kBusy; Json j; HostAccess a; if (std::string w = access_take(file, j, a); !w.empty()) return w; j.set("entry", json_text(open ? "open" : "invited")); j.set("name", json_text(name)); j.set("operator", json_text(who)); j.set("rules", json_text(rules)); return access_give(file, j);
}
std::string host_code_make(const fs::path& file, int uses, int64_t until, const std::string& note, std::string& code, std::string* id) {
    code.clear(); if (uses < 1 || uses > 1000) return "An invitation can be for 1 to 1000 players."; if (until < 0 || (until && until <= unix_now())) return "The last day of the invitation is over."; if (!shown_name(note, 200)) return "The note can have up to 200 characters.";
    uint8_t r[26 + 4], h[32]; if (BCryptGenRandom(nullptr, r, sizeof r, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return "Windows gave no random numbers."; std::string c; for (int i = 0; i < 26; i++) c += "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"[r[i] & 31];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)c.data(), 26, h, 32)) return "The invitation cannot be made.";
    const FileLock l(file); if (!l) return kBusy; Json j; HostAccess a; if (std::string w = access_take(file, j, a); !w.empty()) return w; Json e, list; list.kind = Json::list; e.kind = Json::object;
    if (const Json* o = j.at("codes")) for (auto& x : o->l) { int64_t u = 0, n = 0; json_whole(*x.at("until"), u); json_whole(*x.at("left"), n); if (n && (!u || u > unix_now())) list.l.push_back(x); } // those that are over go
    if (list.l.size() >= 200) return "There are too many invitations. Take some back first.";
    const std::string mark = hex(std::string_view((char*)r + 26, 4)); e.set("id", json_text(mark)); e.set("code_sha256", json_text(hex(std::string_view((char*)h, 32)))); e.set("left", json_number(uses)); e.set("until", json_number(until)); e.set("note", json_text(note)); list.l.push_back(e);
    if (!j.at("entry")) j.set("entry", json_text("invited")); j.set("codes", list); if (std::string w = access_give(file, j); !w.empty()) return w; code = c; if (id) *id = mark; return {};
}
std::string host_code_remove(const fs::path& file, const std::string& id) {
    const FileLock l(file); if (!l) return kBusy; Json j; HostAccess a; if (std::string w = access_take(file, j, a); !w.empty()) return w; Json list; list.kind = Json::list; if (const Json* o = j.at("codes")) for (auto& x : o->l) if (x.at("id")->s != id) list.l.push_back(x); j.set("codes", list); return access_give(file, j);
}

static std::string host_problem(const HostSettings& h) {
    uint32_t ip; if (!net_ip(h.listen, ip) || ip >= 0xE0000000) return "The address the server listens on must be an IPv4 address of this PC."; if (std::string w = net_server_problem(h.address); !w.empty()) return w;
    if (h.tunnel < 0 || h.tunnel > 65535) return "The port must be a number from 1 to 65535."; return h.outside.empty() ? std::string() : net_server_problem(h.outside);
}
std::string host_settings_read(const fs::path& file, HostSettings& h) {
    h = {}; Json j; if (std::string w = load(file, j); !w.empty()) return w; HostSettings r; for (auto [k, to] : { std::pair{ "listen", &r.listen }, std::pair{ "address", &r.address }, std::pair{ "outside", &r.outside } }) if (const Json* v = j.at(k)) { if (v->kind != Json::text) return damaged(file); *to = v->s; }
    if (const Json* t = j.at("tunnel")) { const Json* p = t->at("port"); int64_t n; if (t->kind != Json::object || !p || !json_whole(*p, n) || n < 1 || n > 65535) return damaged(file); r.tunnel = (int)n; }
    if (std::string w = host_problem(r); !w.empty()) return w; h = r; return {};
}
std::string host_settings_write(const fs::path& file, const HostSettings& h) {
    if (std::string w = host_problem(h); !w.empty()) return w; const FileLock l(file); if (!l) return kBusy; Json j; if (std::string w = load(file, j); !w.empty()) return w; j.set("listen", json_text(h.listen)); j.set("address", json_text(h.address)); auto drop = [&](const char* k) { std::erase_if(j.o, [&](auto& p) { return p.first == k; }); };
    if (h.outside.empty()) drop("outside"); else j.set("outside", json_text(h.outside)); if (!h.tunnel) drop("tunnel"); else { Json t; if (const Json* o = j.at("tunnel"); o && o->kind == Json::object) t = *o; t.kind = Json::object; if (!t.at("listen")) t.set("listen", json_text("0.0.0.0")); t.set("port", json_number(h.tunnel)); j.set("tunnel", t); }
    std::string s; print(s, j); return replace(file, s + "\n") ? "" : "The server's settings cannot be saved in its folder.";
}

// ---- the ticket
static std::string sign(const std::vector<uint8_t>& m, const std::string& key) { // ECDSA with SHA-1 over m, in DER, always 70 bytes: the ticket's lengths are part of what is signed
    const P256 k(key); uint8_t h[20], sig[64]; ULONG n; if (key.size() != 96 || !k.k || BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, (PUCHAR)m.data(), (ULONG)m.size(), h, 20)) return {};
    for (int i = 0; i < 1000 && !BCryptSignHash(k.k, nullptr, h, 20, sig, 64, &n, 0); i++)
        if (sig[0] - 1u < 127 && sig[32] - 1u < 127) return std::string("\x30\x44\x02\x20", 4) + std::string((char*)sig, 32) + "\x02\x20" + std::string((char*)sig + 32, 32);
    return {};
}
std::vector<uint8_t> ticket_make(const TicketFor& f, const std::string& key) {
    std::vector<uint8_t> b, t; auto put = [](std::vector<uint8_t>& o, uint64_t v, int n) { while (n--) o.push_back((uint8_t)(v >> n * 8)); };
    auto item = [&](std::vector<uint8_t>& o, uint32_t type, const std::string& d, size_t len) { put(o, type, 2); put(o, len, 2); for (size_t i = 0; i < len; i++) o.push_back(i < d.size() ? (uint8_t)d[i] : 0); };
    auto num = [&](uint32_t type, uint64_t v, int n) { put(b, type, 2); put(b, (uint64_t)n, 2); put(b, v, n); };
    std::string serial = f.serial; if (serial.empty()) { uint8_t r[12]; if (BCryptGenRandom(nullptr, r, 12, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return {}; // 20 bytes: 8 of the server it is for, 12 by chance
        std::string at; if (!unhex(f.server, 8, at)) at.assign(8, 0); serial = at + std::string((char*)r, 12); }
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
