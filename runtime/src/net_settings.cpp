#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wincrypt.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "crypt32.lib")
#include "net_settings.h"
#include "tunnel.h"
#include <algorithm>
#include <string_view>
#include <fstream>
#include <iterator>

static std::string trimmed(std::string s) { const char* w = " \t\r\n"; s.erase(0, s.find_first_not_of(w)); const auto e = s.find_last_not_of(w); s.erase(e == s.npos ? 0 : e + 1); return s; }
static std::string to_utf8(const std::filesystem::path& p) { const auto u = p.u8string(); return std::string(reinterpret_cast<const char*>(u.data()), u.size()); }
static bool slurp(const std::filesystem::path& p, std::string& s, size_t most) {
    std::ifstream f(p, std::ios::binary); if (!f) return false; s.resize(most + 1); f.read(s.data(), (std::streamsize)s.size()); s.resize((size_t)f.gcount()); return true; }

bool net_ip(const std::string& text, uint32_t& ip) { in_addr a; if (inet_pton(AF_INET, text.c_str(), &a) != 1) return false; ip = ntohl(a.s_addr); return true; }
std::string net_ip_text(uint32_t ip) { return std::to_string(ip >> 24) + "." + std::to_string(ip >> 16 & 255) + "." + std::to_string(ip >> 8 & 255) + "." + std::to_string(ip & 255); }
bool net_local(uint32_t ip) { return ip >> 24 == 127 || ip >> 24 == 10 || ip >> 20 == 0xAC1 || ip >> 16 == 0xC0A8 || ip >> 16 == 0xA9FE; }

static bool host_name(const std::string& s) { // with a dot, so that a mistyped word is not looked up; the last part begins with a letter, or it is a mistyped address
    size_t from = 0, parts = 0; if (s.empty() || s.size() > 253) return false;
    for (;; parts++) {
        const size_t e = std::min(s.find('.', from), s.size()); const std::string_view p(s.data() + from, e - from); if (p.empty() || p.size() > 63 || p.front() == '-' || p.back() == '-') return false;
        for (const char c : p) if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-')) return false;
        if (e == s.size()) return parts && p.front() > '9'; from = e + 1; }
}
void net_server_set(NetSettings& s, const std::string& text) { s.host.clear(); if (!net_ip(text, s.server)) { s.server = 0; s.host = text; } }
std::string net_server_text(const NetSettings& s) { return !s.host.empty() ? s.host : s.server ? net_ip_text(s.server) : std::string(); }
std::string net_server_problem(const std::string& text) {
    uint32_t ip; if (host_name(text)) return {}; if (!net_ip(text, ip)) return "The server must be an IPv4 address, like 192.168.0.10, or a name, like game.example.com.";
    if (!ip || ip >= 0xE0000000) return text + " is not the address of a server."; return {};
}
NetSettings net_settings_for(const NetSettings& s, const ServerEntry& e) {
    NetSettings n = s; n.servers = {}; n.servers_file.clear(); n.ca_file.clear(); n.ca = e.root; n.server_name = e.name; n.tunnel = e.tunnel; net_server_set(n, e.address); if (n.server >> 24 != 127) n.told.clear(); return n; }
std::string net_place_problem(const NetSettings& s) { // without a sign-in the tickets are test tickets: they must not go to a server of other people
    for (auto& e : s.servers.servers) if (std::string w = net_place_problem(net_settings_for(s, e)); !w.empty()) return w; if (!s.servers.servers.empty()) return {};
    if (!s.server && s.host.empty()) return "No server is set."; if (!s.kept_key.empty() && s.player_key.empty()) return "The key of the invitation cannot be read on this PC. Open the invitation again.";
    if (!s.rpcn.host.empty() && !s.player_key.empty()) return "The settings have an invitation and a sign-in. Only one of them can be used.";
    if (!s.tunnel.empty()) { if (s.rpcn.host.empty() && s.player_key.empty()) return "This server needs an invitation."; }
    else if (s.server && s.rpcn.host.empty() && s.player_key.empty() && !net_local(s.server)) return net_server_text(s) + " is not on your local network: it needs an invitation or a sign-in (SIGN-IN)."; // a name: again when it was looked up
    if (!s.rpcn.host.empty() && s.rpcn.secret.empty()) return "The sign-in cannot be read on this PC. Sign in again (SIGN-IN).";
    if (!s.rpcn.host.empty() && (!net_name_problem(s.rpcn.user).empty() || s.rpcn.pin.size() != 64 || s.rpcn.pin.find_first_not_of("0123456789abcdef") != s.rpcn.pin.npos)) return "The sign-in is not complete. Sign in again (SIGN-IN)."; return {}; // without the certificate anybody could pose as that server
}
static bool look_up(const std::string& host, uint32_t& ip) {
    if (net_ip(host, ip)) return true; WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) return false; addrinfo hint{}, *all = nullptr; hint.ai_family = AF_INET; hint.ai_socktype = SOCK_STREAM; bool ok = false;
    if (!getaddrinfo(host.c_str(), nullptr, &hint, &all)) for (addrinfo* a = all; a && !ok; a = a->ai_next) { ip = ntohl(((sockaddr_in*)a->ai_addr)->sin_addr.s_addr); ok = net_server_problem(net_ip_text(ip)).empty(); }
    if (all) freeaddrinfo(all); WSACleanup(); return ok;
}
std::string net_resolve(NetSettings& s) {
    if (!s.tunnel.empty()) return net_place_problem(s); // the tunnel looks it up itself
    if (!s.told.empty() && !look_up(s.told, s.told_ip)) s.told_ip = 0; // not needed to reach the server
    if (!s.host.empty() && !look_up(s.host, s.server)) { s.server = 0; return "The server \"" + s.host + "\" was not found. Is this PC connected to the internet?"; } return net_place_problem(s);
}
std::string net_name_problem(const std::string& name) {
    bool ok = name.size() >= 3 && name.size() <= 16; for (char c : name) ok &= (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_';
    return ok ? "" : "The online name must have 3 to 16 letters, digits, - or _.";
}
std::string net_root_read(const std::filesystem::path& file, std::string& der) {
    const std::string name = "\"" + to_utf8(file.filename()) + "\""; std::string s; if (!slurp(file, s, 16384)) return "The certificate " + name + " cannot be opened.";
    std::string wrong = net_root_check(s, name); if (wrong.empty()) der = s; return wrong;
}
std::string net_root_check(std::string& cert, const std::string& name) {
    std::string s = cert;
    if (s.find("-----BEGIN CERTIFICATE-----") != s.npos) {
        DWORD n = 0; if (!CryptStringToBinaryA(s.data(), (DWORD)s.size(), CRYPT_STRING_BASE64HEADER, nullptr, &n, nullptr, nullptr)) return name + " is not a certificate.";
        std::string d(n, 0); if (!CryptStringToBinaryA(s.data(), (DWORD)s.size(), CRYPT_STRING_BASE64HEADER, (BYTE*)d.data(), &n, nullptr, nullptr)) return name + " is not a certificate.";
        d.resize(n); s = d; }
    const CERT_CONTEXT* c = CertCreateCertificateContext(X509_ASN_ENCODING, (const BYTE*)s.data(), (DWORD)s.size()); if (!c) return name + " is not a certificate (.pem or .der).";
    const CERT_INFO& i = *c->pCertInfo; const std::string_view alg = i.SignatureAlgorithm.pszObjId;
    const bool rsa = !strcmp(i.SubjectPublicKeyInfo.Algorithm.pszObjId, szOID_RSA_RSA) && (alg == szOID_RSA_SHA1RSA || alg == szOID_RSA_SHA256RSA || alg == szOID_RSA_SHA384RSA || alg == szOID_RSA_SHA512RSA);
    const bool root = CertCompareCertificateName(X509_ASN_ENCODING, const_cast<CERT_NAME_BLOB*>(&i.Issuer), const_cast<CERT_NAME_BLOB*>(&i.Subject)); const DWORD bits = CertGetPublicKeyLength(X509_ASN_ENCODING, const_cast<CERT_PUBLIC_KEY_INFO*>(&i.SubjectPublicKeyInfo)), size = c->cbCertEncoded; CertFreeCertificateContext(c);
    if (!root) return name + " is not a root certificate, but one made with it. For MultiServer3 choose MultiServer_rootca.pem.";
    if (!rsa || bits > 2048) return name + " cannot be used: the game knows only RSA certificates of up to 2048 bits."; // the game keeps 256 bytes for a signature
    s.resize(size); cert = s; return {};
}

std::string net_settings_read(const std::filesystem::path& file, NetSettings& s) try {
    s = {}; std::ifstream f(file, std::ios::binary); std::error_code ec; if (!f) s.unread = std::filesystem::exists(file, ec) || ec; if (!f) return "The online settings cannot be opened: " + to_utf8(file);
    std::string wrong, l; auto fail = [&](const std::string& w) { if (wrong.empty()) wrong = w; }; // the first one is told, the rest is still read
    auto path = [&](const std::string& v) { const auto p = std::filesystem::u8path(v); return p.is_absolute() ? p : file.parent_path() / p; };
    for (bool first = true; std::getline(f, l); first = false) try {
        if (first && l.starts_with("\xEF\xBB\xBF")) l.erase(0, 3); l = trimmed(l); if (l.empty() || l[0] == '#') continue; // not further on in a line: folders may have a # in their names
        const auto e = l.find('='); const std::string k = trimmed(l.substr(0, e)), v = e == l.npos ? "" : trimmed(l.substr(e + 1));
        if (k == "server") { if (auto w = net_server_problem(v); !w.empty()) fail(w); else net_server_set(s, v); }
        else if (k == "tunnel") { std::string h; uint16_t p; if (tunnel_text(v, h, p)) s.tunnel = v; else fail("The server's tunnel key is not complete. Ask the host for a new invitation."); }
        else if (k == "server_name") s.server_name = v; else if (k == "told") { if (auto w = net_server_problem(v); w.empty()) s.told = v; else fail(w); }
        else if (k == "player_key") { s.player_key = rpcn_unseal(s.kept_key = v); if (s.player_key.size() == 96) s.kept_key.clear(); else s.player_key.clear(); }
        else if (k == "name") { if (auto w = net_name_problem(v); w.empty()) s.name = v; else fail(w); }
        else if (k == "region") { if (v.size() == 2) s.region = v; else fail("The online settings' region must be two letters."); }
        else if (k == "ca") { s.ca_file = path(v); if (auto w = net_root_read(s.ca_file, s.ca); !w.empty()) fail(w); }
        else if (k == "key") { s.key_file = path(v); if (!slurp(s.key_file, s.key, 96) || s.key.size() != 96) { s.key.clear(); fail("\"" + to_utf8(s.key_file.filename()) + "\" is not a ticket key (96 bytes)."); } }
        else if (k == "rpcn") s.rpcn.host = v; else if (k == "rpcn_user") { if (auto w = net_name_problem(v); w.empty()) s.rpcn.user = v; else fail(w); }
        else if (k == "rpcn_secret") s.rpcn.secret = rpcn_unseal(s.kept_secret = v); else if (k == "rpcn_token") s.rpcn.token = rpcn_unseal(s.kept_token = v);
        else if (k == "rpcn_cert") { s.rpcn.pin = v; for (char& c : s.rpcn.pin) if (c >= 'A' && c <= 'F') c += 32; }
        else if (k == "servers") { s.servers_file = path(v); if (auto w = server_list_read(s.servers_file, s.servers); !w.empty()) fail(w); }
        else if (k == "log") s.log = v == "1";
        else fail("The online settings have an unknown entry: \"" + k + "\".");
    } catch (const std::exception&) { fail("The online settings have a file name that cannot be read. They must be saved as UTF-8."); }
    if (!s.kept_token.empty() && s.rpcn.token.empty()) s.rpcn.secret.clear(); if (!s.rpcn.secret.empty()) s.kept_secret.clear(), s.kept_token.clear(); // both or none
    if (!s.rpcn.host.empty()) s.name = s.rpcn.user; if (auto w = net_place_problem(s); !w.empty()) fail(w); return wrong;
} catch (const std::exception& e) { return std::string("The online settings cannot be read: ") + e.what(); }

bool net_settings_write(const std::filesystem::path& file, const NetSettings& s) {
    const RpcnAccount& a = s.rpcn; const bool kept = a.secret.empty(); const std::string secret = kept ? s.kept_secret : rpcn_seal(a.secret), token = kept ? s.kept_token : a.token.empty() ? "" : rpcn_seal(a.token), key = s.player_key.empty() ? s.kept_key : rpcn_seal(s.player_key);
    if (key.empty() && !s.player_key.empty()) return false;
    if (!kept && (secret.empty() || (token.empty() && !a.token.empty()))) return false; // Windows did not encrypt them
    std::error_code ec; std::filesystem::create_directories(file.parent_path(), ec); auto t = file; t += ".tmp";
    auto path = [&](const std::filesystem::path& p) { return to_utf8(p.parent_path() == file.parent_path() ? p.filename() : p); }; // beside it: only the name, so that the folder can be moved
    { std::ofstream f(t, std::ios::trunc | std::ios::binary); f << "# Online play: written by K2XPC's launcher (ONLINE). docs/ONLINE.md\n"; if (const std::string v = net_server_text(s); !v.empty()) f << "server = " << v << "\n"; if (!s.tunnel.empty()) f << "tunnel = " << s.tunnel << "\n"; if (!s.server_name.empty()) f << "server_name = " << s.server_name << "\n"; if (!s.told.empty()) f << "told = " << s.told << "\n"; if (!key.empty()) f << "player_key = " << key << "\n"; f << "name = " << s.name << "\nregion = " << s.region << "\n";
      if (!s.servers_file.empty()) f << "servers = " << path(s.servers_file) << "\n";
      if (!s.ca_file.empty()) f << "ca = " << path(s.ca_file) << "\n"; if (!s.key_file.empty()) f << "key = " << path(s.key_file) << "\n"; if (s.log) f << "log = 1\n";
      if (!a.host.empty()) { f << "rpcn = " << a.host << "\nrpcn_user = " << a.user << "\nrpcn_secret = " << secret << "\n"; if (!token.empty()) f << "rpcn_token = " << token << "\n"; if (!a.pin.empty()) f << "rpcn_cert = " << a.pin << "\n"; } if (!f.flush()) return false; }
    std::filesystem::rename(t, file, ec); return !ec;
}
