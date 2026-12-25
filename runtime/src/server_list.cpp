#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")
#include "server_list.h"
#include "json.h"
#include "net_settings.h"
#include <algorithm>

namespace fs = std::filesystem;
std::string server_id(const std::string& root) { uint8_t h[32]; return root.empty() || BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)root.data(), (ULONG)root.size(), h, 32) ? std::string() : hex(std::string_view((char*)h, 8)); }

static bool from_base64(const std::string& t, std::string& out) { // no spaces, nothing left over: one way to write it
    const size_t pad = t.ends_with("==") ? 2 : t.ends_with("=") ? 1 : 0;
    if (t.empty() || t.size() % 4 || t.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") < t.size() - pad) return false;
    DWORD n = (DWORD)t.size(); std::string d(n, 0); if (!CryptStringToBinaryA(t.data(), (DWORD)t.size(), CRYPT_STRING_BASE64, (BYTE*)d.data(), &n, nullptr, nullptr)) return false; d.resize(n); out = d; return n != 0; }
static std::string to_base64(const std::string& d) {
    DWORD n = 0; if (!CryptBinaryToStringA((const BYTE*)d.data(), (DWORD)d.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &n)) return {};
    std::string t(n, 0); if (!CryptBinaryToStringA((const BYTE*)d.data(), (DWORD)d.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, t.data(), &n)) return {}; t.resize(n); return t; }

static bool tunnel_key(const std::string& t) { // 64 hex digits, and ":port" when it is not the usual one
    std::string k; if (t.size() < 64 || !unhex(t.substr(0, 64), 32, k) || lower(t) != t) return false; if (t.size() == 64) return true; const std::string p = t.substr(65);
    return t[64] == ':' && !p.empty() && p.size() <= 5 && p[0] != '0' && p.find_first_not_of("0123456789") == p.npos && std::stoi(p) < 65536; }
// What is wrong, as the end of a sentence
static std::string problem(const ServerEntry& e) {
    if (e.name.empty() || !shown_name(e.name)) return "its name cannot be shown"; if (!shown_name(e.who)) return "the name of who runs it cannot be shown"; if (!shown_name(e.rules, 300)) return "its rules cannot be shown";
    if (!net_server_problem(e.address).empty()) return "its address is not one"; std::string der = e.root; if (der.size() > 8192 || !net_root_check(der, "it").empty() || der != e.root) return "its certificate cannot be used";
    if (!e.tunnel.empty() && !tunnel_key(e.tunnel)) return "its tunnel key is not one"; if (e.id != server_id(e.root)) return "its number does not belong to its certificate"; return {};
}
std::string server_entry_check(const ServerEntry& e) { const std::string w = problem(e); return w.empty() ? w : "This server cannot be used: " + w + "."; }

static std::string take(const Json& j, ServerEntry& e) {
    if (j.kind != Json::object) return "it is damaged"; ServerEntry r; std::string root, entry;
    const struct { const char* k; std::string* to; bool need; } all[] = { { "id", &r.id, true }, { "name", &r.name, true }, { "address", &r.address, true }, { "root", &root, true }, { "entry", &entry, true }, { "operator", &r.who, false }, { "rules", &r.rules, false }, { "tunnel", &r.tunnel, false } };
    for (auto& f : all) if (const Json* v = j.at(f.k)) { if (v->kind != Json::text) return "it is damaged"; *f.to = v->s; } else if (f.need) return "it is not complete";
    if (entry != "open" && entry != "invited") return "it does not say who may enter"; r.open = entry == "open"; if (!from_base64(root, r.root)) return "its certificate cannot be used"; if (std::string w = problem(r); !w.empty()) return w; e = r; return {};
}
static void give(const ServerEntry& e, Json& j) {
    j.kind = Json::object; j.set("id", json_text(e.id)); j.set("name", json_text(e.name)); j.set("address", json_text(e.address)); j.set("root", json_text(to_base64(e.root))); j.set("entry", json_text(e.open ? "open" : "invited"));
    j.set("operator", json_text(e.who)); j.set("rules", json_text(e.rules)); j.set("tunnel", json_text(e.tunnel)); }
std::string server_entry_parse(std::string_view text, ServerEntry& e) { Json j; const std::string w = text.size() > 32768 || !json_read(text, j) ? "it is damaged" : take(j, e); return w.empty() ? w : "This server cannot be used: " + w + "."; }
std::string server_entry_text(const ServerEntry& e, std::string& text) { if (std::string w = server_entry_check(e); !w.empty()) return w; Json j; give(e, j); text.clear(); print(text, j); return {}; }

static std::string load(const fs::path& file, Json& j) { // an object with "version": 1
    std::string s; const Got g = slurp(file, s, 1 << 20); if (g == Got::missing) { j = {}; j.kind = Json::object; j.set("version", json_one()); return {}; }
    if (g == Got::no) return "The list of servers cannot be opened."; if (!json_read(s, j)) return "The list of servers is damaged."; const Json* v = j.at("version"); if (!v || v->kind != Json::number || v->s != "1") return "The list of servers is from another version.";
    if (const Json* l = j.at("servers"); l && l->kind != Json::list) return "The list of servers is damaged."; return {};
}
static std::string whole(const ServerList& l) {
    if (l.servers.size() > kServersMax) return "The list of servers is full: it holds " + std::to_string(kServersMax) + "."; for (size_t i = 0; i < l.servers.size(); i++) {
        if (std::string w = problem(l.servers[i]); !w.empty()) return "One of the servers in the list cannot be used: " + w + "."; for (size_t k = 0; k < i; k++) if (l.servers[k].id == l.servers[i].id) return "The list of servers has the same server twice."; }
    return !l.use.empty() && !server_list_find(l, l.use) ? "The server that was chosen is not in the list." : "";
}
std::string server_list_read(const fs::path& file, ServerList& l) {
    l = {}; Json j; if (std::string w = load(file, j); !w.empty()) return w; ServerList r; if (const Json* a = j.at("servers")) for (auto& e : a->l) { ServerEntry s; if (std::string w = take(e, s); !w.empty()) return "One of the servers in the list cannot be used: " + w + "."; r.servers.push_back(s); }
    if (const Json* u = j.at("use")) { if (u->kind != Json::text) return "The list of servers is damaged."; r.use = u->s; } if (std::string w = whole(r); !w.empty()) return w; l = r; return {};
}
std::string server_list_write(const fs::path& file, const ServerList& l) {
    if (std::string w = whole(l); !w.empty()) return w; Json j, list; if (std::string w = load(file, j); !w.empty()) return w; const Json* old = j.at("servers"); list.kind = Json::list;
    for (auto& s : l.servers) { Json e; if (old) for (auto& o : old->l) if (const Json* i = o.at("id"); i && i->s == s.id) { e = o; break; } give(s, e); list.l.push_back(e); }
    j.set("servers", list); j.set("use", json_text(l.use)); std::string s; print(s, j); return replace(file, s + "\n") ? "" : "The list of servers cannot be saved in K2XPC's userdata folder.";
}
const ServerEntry* server_list_find(const ServerList& l, const std::string& id) { for (auto& s : l.servers) if (s.id == id) return &s; return nullptr; }
std::string server_list_put(ServerList& l, const ServerEntry& e) {
    if (std::string w = server_entry_check(e); !w.empty()) return w; for (auto& s : l.servers) if (s.id == e.id) { s = e; return {}; }
    if (l.servers.size() >= kServersMax) return "The list of servers is full: it holds " + std::to_string(kServersMax) + ". Remove one first."; l.servers.push_back(e); return {};
}
void server_list_remove(ServerList& l, const std::string& id) { std::erase_if(l.servers, [&](const ServerEntry& s) { return s.id == id; }); if (l.use == id) l.use.clear(); }
