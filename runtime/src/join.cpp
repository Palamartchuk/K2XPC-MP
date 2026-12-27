#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "tls_link.h"
#include "join.h"
#include "files.h"
#include "server_browse.h"
#include <chrono>

using namespace files_json;
constexpr uint16_t kPort = 10061;
static std::string called(const ServerEntry& e) { return "The server " + (e.name.empty() ? e.address : "\"" + e.name + "\"") + " "; }

// ---- what answers must have a certificate the entry's root has signed. The root is the server's own, so nothing else is asked of the certificate
static bool signed_by(PCCERT_CONTEXT c, const std::string& root) {
    PCCERT_CONTEXT r = CertCreateCertificateContext(X509_ASN_ENCODING, (const BYTE*)root.data(), (DWORD)root.size()); if (!r) return false;
    const bool ok = CertCompareCertificateName(X509_ASN_ENCODING, &c->pCertInfo->Issuer, &r->pCertInfo->Subject)
        && CryptVerifyCertificateSignatureEx(0, X509_ASN_ENCODING, CRYPT_VERIFY_CERT_SIGN_SUBJECT_CERT, (void*)c, CRYPT_VERIFY_CERT_SIGN_ISSUER_CERT, (void*)r, 0, nullptr); CertFreeCertificateContext(r); return ok;
}
// One request, one answer. check: is it the right server? Before that nothing is sent
template<class F> static std::string ask(const std::string& who, const std::string& address, const ServerRoute& route, const std::string& request, std::string& body, F&& check, bool* unknown = nullptr) {
    Sockets w; if (!w.ok) return "Windows sockets do not start."; Link l;
    if (route) { std::string wrong; l.s = (SOCKET)route(kPort, wrong); if (l.s == INVALID_SOCKET) return wrong.empty() ? who + "cannot be reached." : wrong; u_long nb = 1; ioctlsocket(l.s, FIONBIO, &nb); }
    else if (!l.open(address, std::to_string(kPort))) return who + "cannot be reached. Is it running, and is its address right?";
    if (!l.secure(address)) return who + "answers, but not as a server of K2XPC-MP. It may be an older one.";
    PCCERT_CONTEXT c = nullptr; if (QueryContextAttributes(&l.ctx, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &c) || !c) return who + "has no certificate.";
    const std::string wrong = check(c); CertFreeCertificateContext(c); if (!wrong.empty()) return wrong;
    if (!l.write(request)) return who + "ended the connection."; std::string h; while (h.size() < 8192 && !h.ends_with("\r\n\r\n")) { std::string b; if (!l.read(1, b)) return who + "ended the connection."; h += b; }
    if (unknown) *unknown = h.starts_with("HTTP/1.1 404 "); if (!h.starts_with("HTTP/1.1 200 ")) return who + (h.starts_with("HTTP/1.1 503") ? "is busy. Try again in a moment." : "does not know this request. It may be an older one.");
    const size_t at = h.find("\r\nContent-Length: "); size_t n = 0; if (at == h.npos) return who + "gave an answer that cannot be read."; for (size_t i = at + 18; h[i] >= '0' && h[i] <= '9' && n <= 65536; i++) n = n * 10 + (size_t)(h[i] - '0');
    if (n > 65536 || !l.read(n, body)) return who + "gave an answer that cannot be read."; return {};
}
static std::string get(const std::string& path, const std::string& body = {}) {
    return (body.empty() ? "GET " : "POST ") + path + " HTTP/1.1\r\nHost: k2mp\r\nConnection: close\r\n" + (body.empty() ? "" : "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n") + "\r\n" + body; }

static bool said(const Json& j, const char* k, std::string& to, size_t most) { const Json* v = j.at(k); if (!v) return true; to = v->s; return v->kind == Json::text && shown_name(to, most); }
static bool info_of(const Json& j, ServerInfo& i) {
    int64_t n; const Json* v = j.at("server_version"), * e = j.at("entry"); if (!v || !json_whole(*v, n) || n < 1 || n > 1000000) return false; i.version = (int)n;
    if (!said(j, "name", i.name, 40) || !said(j, "operator", i.who, 40) || !said(j, "rules", i.rules, 300) || !e || e->kind != Json::text) return false; i.open = e->s == "open";
    if (const Json* t = j.at("tunnel")) { if (t->kind != Json::text || t->s.size() > 80) return false; i.tunnel = lower(t->s); }
    for (auto [k, to] : { std::pair{ "players", &i.players }, std::pair{ "matches", &i.matches } }) if (const Json* x = j.at(k)) { if (!json_whole(*x, n) || n > 1000000) return false; *to = (int)n; }
    if (const Json* x = j.at("waiting"); x && json_whole(*x, n) && n >= 0) i.waiting = (int)std::min<int64_t>(n, 1000); if (const Json* x = j.at("last"); x && json_whole(*x, n) && n > 0) i.last = n; // only said to the player: a strange one is left out
    if (const Json* x = j.at("hours"); x && x->kind == Json::list && x->l.size() == 24) for (int k = 0; k < 24; k++) i.hours[k] = json_whole(x->l[k], n) && n > 0 && n <= 7 ? (int)n : 0; return true;
}
static std::string version_problem(const std::string& who, int theirs) {
    return theirs == kServerVersion ? "" : theirs > kServerVersion ? who + "is newer than this K2XPC-MP. Get the new version of K2XPC-MP." : who + "is older than this K2XPC-MP. Its host has to get the new version."; }

static std::string info_from(const std::string& path, const ServerEntry& e, ServerInfo& i, const ServerRoute& route) {
    i = {}; if (std::string w = server_entry_check(e); !w.empty()) return w; const std::string who = called(e); std::string b;
    if (std::string w = ask(who, e.address, route, get(path), b, [&](PCCERT_CONTEXT c) { return signed_by(c, e.root) ? std::string() : who + "is not the one this entry is for: its certificate is another one. Ask the host for a new invitation."; }); !w.empty()) return w;
    Json j; ServerInfo r; if (!json_read(b, j) || !info_of(j, r)) return who + "gave an answer that cannot be read."; i = r; return version_problem(who, r.version);
}
std::string server_info(const ServerEntry& e, ServerInfo& i, const ServerRoute& route) { return info_from("/k2mp/info", e, i, route); }
std::string server_wait(const ServerEntry& e, const std::string& id, ServerInfo& i, const ServerRoute& route) { return info_from("/k2mp/wait/" + id, e, i, route); }
static bool match_of(const Json& j, OpenMatch& m) { // nothing of it is used unless all of it is as it should be
    auto num = [&](const char* k, uint32_t& to, int64_t most) { int64_t n; const Json* v = j.at(k); if (!v || !json_whole(*v, n) || n > most) return false; to = (uint32_t)n; return true; }; const Json* name = j.at("name"), * state = j.at("state"), * lock = j.at("lock"), * f = j.at("fields");
    if (j.kind != Json::object || !num("id", m.id, 0x7FFFFFFF) || !m.id || !num("on", m.players, 256) || !num("min", m.least, 256) || !num("max", m.most, 256) || !num("level", m.level, 0xFFFFFFFF) || !num("skill", m.skill, 0xFFFFFFFF) || !num("rules", m.rules, 0xFFFFFFFF)) return false;
    if (!name || name->kind != Json::text || !state || state->kind != Json::text || !lock || (lock->kind != Json::yes && lock->kind != Json::no) || !f || f->kind != Json::list || f->l.size() != 8) return false;
    for (int k = 0; k < 8; k++) { int64_t n; if (!json_whole(f->l[k], n) || n > 0xFFFFFFFF) return false; m.field[k] = (uint32_t)n; } m.locked = lock->kind == Json::yes; m.name = name->s; if (!shown_name(m.name, 64)) return false;
    DWORD n = 0; if (state->s.size() > 400 || !CryptStringToBinaryA(state->s.data(), (DWORD)state->s.size(), CRYPT_STRING_BASE64, nullptr, &n, nullptr, nullptr) || n > 256) return false; m.state.resize(n); if (!CryptStringToBinaryA(state->s.data(), (DWORD)state->s.size(), CRYPT_STRING_BASE64, (BYTE*)m.state.data(), &n, nullptr, nullptr)) return false;
    m.state.resize(std::min(m.state.find('\0'), m.state.size())); if (!match_state_ok(m.state)) m.state.clear(); return true; // its host has not said the settings yet, or what is there is none
}
std::string server_matches(const ServerEntry& e, ServerInfo& i, std::vector<OpenMatch>& m, bool& listed, const ServerRoute& route) {
    i = {}; m.clear(); listed = false; if (std::string w = server_entry_check(e); !w.empty()) return w; const std::string who = called(e); std::string b; bool old = false;
    if (std::string w = ask(who, e.address, route, get("/k2mp/matches"), b, [&](PCCERT_CONTEXT c) { return signed_by(c, e.root) ? std::string() : who + "is not the one this entry is for: its certificate is another one. Ask the host for a new invitation."; }, &old); !w.empty()) return old ? server_info(e, i, route) : w;
    Json j; ServerInfo r; if (!json_read(b, j) || !info_of(j, r)) return who + "gave an answer that cannot be read."; i = r;
    if (const Json* l = j.at("list"); l && l->kind == Json::list) { listed = true; for (const Json& x : l->l) if (OpenMatch one; m.size() < 64 && match_of(x, one)) m.push_back(one); } return version_problem(who, r.version);
}
std::string server_look(const std::string& address, ServerEntry& e, ServerInfo& i, const ServerRoute& route) {
    e = {}; i = {}; if (std::string w = net_server_problem(address); !w.empty()) return w; const std::string who = "The server " + address + " "; std::string b, der;
    if (std::string w = ask(who, address, route, get("/k2mp/info"), b, [&](PCCERT_CONTEXT c) { der.assign((const char*)c->pbCertEncoded, c->cbCertEncoded); return std::string(); }); !w.empty()) return w;
    Json j; ServerInfo r; ServerEntry x; const std::string bad = who + "gave an answer that cannot be read."; if (!json_read(b, j) || !info_of(j, r)) return bad; const Json* root = j.at("root"), * t = j.at("tunnel"); if (!root || root->kind != Json::text || (t && t->kind != Json::text)) return bad;
    DWORD n = (DWORD)root->s.size(); x.root.resize(n); if (!n || !CryptStringToBinaryA(root->s.data(), n, CRYPT_STRING_BASE64, (BYTE*)x.root.data(), &n, nullptr, nullptr)) return bad; x.root.resize(n);
    x.id = server_id(x.root); x.name = r.name.empty() ? address : r.name; if (!shown_name(x.name, 40)) x.name = "Server"; x.address = address; x.open = r.open; x.who = r.who; x.rules = r.rules; if (t) x.tunnel = t->s; if (!server_entry_check(x).empty()) return bad;
    PCCERT_CONTEXT c = CertCreateCertificateContext(X509_ASN_ENCODING, (const BYTE*)der.data(), (DWORD)der.size()); const bool own = c && signed_by(c, x.root); if (c) CertFreeCertificateContext(c); if (!own) return bad;
    i = r; if (std::string w = version_problem(who, r.version); !w.empty()) return w; e = x; return {};
}

static std::string signed_ask(const ServerEntry& e, const std::string& kind, const char* field, const std::string& what, const std::string& name, const std::string& key, JoinAnswer& r, const ServerRoute& route) {
    if (std::string w = net_name_problem(name); !w.empty()) { r.why = Join::bad_name; return w; } if (!player_key_valid(key)) return "This player's key is damaged.";
    if (std::string w = server_entry_check(e); !w.empty()) return w;
    if (!e.tunnel.empty()) { ServerInfo i; if (std::string w = server_info(e, i, route); !w.empty()) { if (i.version) r.why = Join::version; return w; }
        if (!i.tunnel.empty() && i.tunnel.substr(0, 64) != e.tunnel.substr(0, 64)) { r.why = Join::astray; return called(e) + "is not where this invitation leads. Nothing was told to anybody. Ask the host for a new invitation."; } }
    const std::string who = called(e), time = std::to_string(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()), open = player_key_public(key);
    const std::string sig = player_key_sign(key, "k2mp-" + kind + "|" + what + "|" + name + "|" + open + "|" + time + "|" + e.id); if (sig.empty()) return "Windows could not sign for this player.";
    Json q; q.kind = Json::object; q.set("version", json_number(kServerVersion)); q.set(field, json_text(what)); q.set("name", json_text(name)); q.set("key", json_text(open)); q.set("time", json_number(std::stoll(time))); q.set("sig", json_text(sig)); std::string body, b; print(body, q);
    if (std::string w = ask(who, e.address, route, get("/k2mp/" + kind, body), b, [&](PCCERT_CONTEXT c) { return signed_by(c, e.root) ? std::string() : who + "is not the one this invitation is for: its certificate is another one. Ask the host for a new invitation."; }); !w.empty()) return w;
    Json j; int64_t v = 0; if (!json_read(b, j)) return who + "gave an answer that cannot be read."; const Json* ok = j.at("ok"), * why = j.at("why"), * n = j.at("name"), * sv = j.at("server_version");
    if (!ok || !sv || !json_whole(*sv, v) || v > 1000000) return who + "gave an answer that cannot be read."; if (ok->kind == Json::yes) { r.why = Join::ok; r.name = name; return {}; }
    const std::string x = why && why->kind == Json::text ? why->s : ""; if (n && n->kind == Json::text && net_name_problem(n->s).empty()) r.name = n->s;
    static const struct { const char* s; Join j; const char* text; } all[] = {
        { "name_taken", Join::name_taken, "Somebody else on this server has this name, or one that looks like it. Choose another name." }, { "bad_name", Join::bad_name, "This server does not allow this name. Choose another name." },
        { "bad_code", Join::bad_code, "This invitation is not valid any more: it was used up, taken back, or its last day is over. Ask the host for a new one." }, { "closed", Join::closed, "This server lets in only invited players. Ask its host for an invitation." },
        { "full", Join::full, "This server takes no more new players." }, { "banned", Join::banned, "The host of this server does not let you in." }, { "later", Join::later, "There were too many tries from your connection. Try again later." },
        { "wait", Join::wait, "You got another name there not long ago. That is possible once in 30 days." },
        { "clock", Join::clock, "The clock of this PC or of the server is wrong. Set the time of this PC and try again." } };
    if (x == "version") { r.why = Join::version; const std::string w = version_problem(who, (int)v); return w.empty() ? who + "is of another version." : w; }
    if (x == "unknown") { r.why = Join::unknown; return "You are not on this server's list of players. Its host has to invite you, or has taken you out."; }
    if (x == "has_name") { r.why = Join::has_name; return "You are on this server already, as " + (r.name.empty() ? "another name" : r.name) + "."; }
    for (auto& k : all) if (x == k.s) { r.why = k.j; return k.text; } return who + "did not let you in.";
}
std::string server_join(const ServerEntry& e, const std::string& code, const std::string& name, const std::string& key, JoinAnswer* a, const ServerRoute& route) { JoinAnswer none; JoinAnswer& r = a ? *a : none; r = {}; return signed_ask(e, "join", "code", code, name, key, r, route); }
std::string server_account(const ServerEntry& e, bool remove, const std::string& name, const std::string& key, JoinAnswer* a, const ServerRoute& route) { JoinAnswer none; JoinAnswer& r = a ? *a : none; r = {}; return signed_ask(e, "account", "what", remove ? "delete" : "rename", name, key, r, route); }
