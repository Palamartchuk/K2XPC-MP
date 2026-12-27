// The protocol is in docs/ONLINE.md, "The tunnel"; its other end is Servers/SVO/Tunnel of the server.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define SECURITY_WIN32
#include <winsock2.h>
#include <mswsock.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <security.h>
#define SCHANNEL_USE_BLACKLISTS
#include <subauth.h>
#include <schannel.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "secur32.lib")
#pragma comment(lib, "bcrypt.lib")
#include "tunnel.h"
#include "net_settings.h"
#include "player_key.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>
void kz_log(const char* f, ...);

using u8 = uint8_t; using u16 = uint16_t; using u64 = uint64_t;
static std::string hex(const void* p, size_t n) { std::string s; for (size_t i = 0; i < n; i++) { const u8 b = ((const u8*)p)[i]; s += "0123456789abcdef"[b >> 4]; s += "0123456789abcdef"[b & 15]; } return s; }
static void put16(std::string& s, u16 v) { s += (char)(v >> 8); s += (char)v; }
static u16 get16(const char* p) { return (u16)((u8)p[0] << 8 | (u8)p[1]); }
// Windows gives a connection up when what it sent has had no answer for about 20 s; the server keeps a silent player for 75 s. So a line that was cut for less than that stays
// one connection: Windows goes on trying for 90 s. Only for connections that stand: how long a server that says nothing is waited for at first is open()'s matter (7 s).
static void nodelay(SOCKET s) { int on = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&on, sizeof on); DWORD seconds = 90; setsockopt(s, IPPROTO_TCP, TCP_MAXRT, (char*)&seconds, sizeof seconds); }
static sockaddr_in here(u16 port) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(port); return a; }
static u16 port_of(SOCKET s) { sockaddr_in a{}; int n = sizeof a; return ::getsockname(s, (sockaddr*)&a, &n) ? (u16)0 : ntohs(a.sin_port); }
static u16 own_port(SOCKET s) { if (const u16 p = port_of(s)) return p; const sockaddr_in a = here(0); ::bind(s, (const sockaddr*)&a, sizeof a); return port_of(s); }

bool tunnel_text(const std::string& text, std::string& hash, u16& port) {
    if (text.size() < 64 || (text.size() > 64 && (text[64] != ':' || text.size() < 66 || text.size() > 70))) return false; std::string h = text.substr(0, 64);
    for (char& c : h) { if (c >= 'A' && c <= 'F') c += 32; if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false; }
    unsigned p = 0; for (size_t i = 65; i < text.size(); i++) { if (text[i] < '0' || text[i] > '9' || (i == 65 && text[i] == '0')) return false; p = p * 10 + (unsigned)(text[i] - '0'); } if (p > 65535) return false;
    hash = h; port = p ? (u16)p : kTunnelPort; return true; }
std::string tunnel_own(const std::filesystem::path& server) {
    std::ifstream f(server / "SVO" / "static" / "SSL" / "tunnel.txt"); std::string line, h; u16 p; if (!std::getline(f, line)) return {}; while (!line.empty() && (u8)line.back() <= ' ') line.pop_back(); return tunnel_text(line, h, p) ? line : std::string(); }

// ---- datagrams: session 8, number 8 (both also the additional data), what is sealed, tag 16
namespace {
struct Gcm { BCRYPT_ALG_HANDLE a = nullptr; Gcm() { if (BCryptOpenAlgorithmProvider(&a, BCRYPT_AES_ALGORITHM, nullptr, 0)) a = nullptr; else BCryptSetProperty(a, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof BCRYPT_CHAIN_MODE_GCM, 0); } };
struct Key { BCRYPT_KEY_HANDLE k = nullptr; explicit Key(const std::string& b) { static Gcm g; if (b.size() != 32 || !g.a || BCryptGenerateSymmetricKey(g.a, &k, nullptr, 0, (PUCHAR)b.data(), 32, 0)) k = nullptr; } ~Key() { if (k) BCryptDestroyKey(k); } Key(const Key&) = delete; Key& operator=(const Key&) = delete; };
constexpr size_t HEAD = 16, TAG = 16;
struct Auth : BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO { UCHAR nonce[12]{}; Auth(const char* head, char* tag) { BCRYPT_INIT_AUTH_MODE_INFO(*this); memcpy(nonce + 4, head + 8, 8); pbNonce = nonce; cbNonce = 12; pbAuthData = (PUCHAR)head; cbAuthData = HEAD; pbTag = (PUCHAR)tag; cbTag = TAG; } };
std::string seal(const Key& k, const std::string& session, u64 number, const std::string& plain) {
    std::string p = session; for (int i = 56; i >= 0; i -= 8) p += (char)(number >> i); p.resize(HEAD + plain.size() + TAG); Auth a(p.data(), p.data() + HEAD + plain.size()); ULONG n = 0;
    return k.k && session.size() == 8 && !BCryptEncrypt(k.k, (PUCHAR)plain.data(), (ULONG)plain.size(), &a, nullptr, 0, (PUCHAR)p.data() + HEAD, (ULONG)plain.size(), &n, 0) ? p : std::string(); }
bool unseal(const Key& k, const char* p, size_t size, u64& number, std::string& plain) {
    if (!k.k || size < HEAD + TAG) return false; number = 0; for (int i = 8; i < 16; i++) number = number << 8 | (u8)p[i]; std::string tag(p + size - TAG, TAG), head(p, HEAD); plain.resize(size - HEAD - TAG); Auth a(head.data(), tag.data()); ULONG n = 0;
    if (!BCryptDecrypt(k.k, (PUCHAR)p + HEAD, (ULONG)plain.size(), &a, nullptr, 0, (PUCHAR)plain.data(), (ULONG)plain.size(), &n, 0)) return true; plain.clear(); return false; }
}
std::string tunnel_seal(const std::string& key, const std::string& session, u64 number, const std::string& plain) { return seal(Key(key), session, number, plain); }
bool tunnel_unseal(const std::string& key, const std::string& packet, u64& number, std::string& plain) { return unseal(Key(key), packet.data(), packet.size(), number, plain); }
constexpr u64 QUIET = 13000, RECENT = 60000;
void TunnelEar::began(u64 now) { last = now; gap = 0; } // the first line: before it nobody sends beats, so a silence was none
void TunnelEar::heard(u64 now) { const u64 was = last.exchange(now); if (was && now > was + QUIET) gap = now; }
bool TunnelEar::interrupted(u64 now) const { const u64 g = gap, l = last; return g && now < g + RECENT && now <= l + QUIET; }
bool TunnelWindow::take(u64 n) { // the last 1024 numbers
    if (!n || n + 1024 <= top) return false;
    if (n > top) { if (n - top >= 1024) memset(seen, 0, sizeof seen); else for (u64 i = top + 1; i <= n; i++) seen[i / 64 % 16] &= ~(1ull << i % 64); top = n; }
    u64& w = seen[n / 64 % 16]; const u64 bit = 1ull << n % 64; if (w & bit) return false; w |= bit; return true; }

// ---- TLS by Windows, 1.3 (1.2 where Windows 10 has no 1.3), only the key's hash counts
namespace {
struct Tls {
    SOCKET s = INVALID_SOCKET; CredHandle cred{}; CtxtHandle ctx{}; bool have_cred = false, have_ctx = false; SecPkgContext_StreamSizes sizes{}; std::string raw, name; ULONGLONG until = 0; int took = -1; // took: milliseconds until the port answered
    ~Tls() { if (have_ctx) DeleteSecurityContext(&ctx); if (have_cred) FreeCredentialsHandle(&cred); if (s != INVALID_SOCKET) closesocket(s); }
    bool ready(bool write) const { const ULONGLONG now = GetTickCount64(); if (now >= until) return false; const long ms = (long)(until - now); timeval t{ ms / 1000, ms % 1000 * 1000 }; fd_set f, bad; FD_ZERO(&f); FD_SET(s, &f); bad = f;
        return select(0, write ? nullptr : &f, write ? &f : nullptr, &bad, &t) > 0 && FD_ISSET(s, &f); }
    bool put(const char* p, size_t n) { while (n) { const int k = send(s, p, (int)std::min<size_t>(n, 1 << 20), 0); if (k > 0) { p += k; n -= (size_t)k; continue; } if (WSAGetLastError() != WSAEWOULDBLOCK || !ready(true)) return false; } return true; }
    bool get() { char b[16384]; if (!ready(false)) return false; const int k = recv(s, b, sizeof b, 0); if (k <= 0) return false; raw.append(b, (size_t)k); return true; }
    bool open(const std::string& host, u16 port) {
        name = host; addrinfo hint{}, *all = nullptr; hint.ai_family = AF_UNSPEC; hint.ai_socktype = SOCK_STREAM; if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hint, &all)) return false;
        for (addrinfo* a = all; a; a = a->ai_next) {
            s = socket(a->ai_family, a->ai_socktype, a->ai_protocol); if (s == INVALID_SOCKET) continue; u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
            LARGE_INTEGER hz, from, now; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&from); const ULONGLONG end = until; until = std::min(end, GetTickCount64() + 7000); const bool ok = !connect(s, a->ai_addr, (int)a->ai_addrlen) || (WSAGetLastError() == WSAEWOULDBLOCK && ready(true)); until = end;
            if (ok) { QueryPerformanceCounter(&now); took = std::max(1, (int)((now.QuadPart - from.QuadPart + hz.QuadPart / 2000) * 1000 / hz.QuadPart)); break; } closesocket(s); s = INVALID_SOCKET; }
        freeaddrinfo(all); if (s != INVALID_SOCKET) nodelay(s); return s != INVALID_SOCKET; }
    // One step of the handshake with what is in raw; what is to be sent goes to out. Also for the messages TLS 1.3 sends later (tickets, new keys)
    SECURITY_STATUS step(std::string& out) {
        static char alpn[] = "\x0D\0\0\0\2\0\0\0\7\0\6k2mp/1"; // u32 size, u32 kind (ALPN), u16 size of the list, then u8 size and name
        SecBuffer in[2]{ { (ULONG)raw.size(), SECBUFFER_TOKEN, raw.data() }, { 0, SECBUFFER_EMPTY, nullptr } }, first{ 17, SECBUFFER_APPLICATION_PROTOCOLS, alpn }, o{ 0, SECBUFFER_TOKEN, nullptr };
        SecBufferDesc di{ SECBUFFER_VERSION, 2, in }, df{ SECBUFFER_VERSION, 1, &first }, od{ SECBUFFER_VERSION, 1, &o }; ULONG flags = 0;
        const SECURITY_STATUS r = InitializeSecurityContextA(&cred, have_ctx ? &ctx : nullptr, const_cast<char*>(name.c_str()), ISC_REQ_CONFIDENTIALITY | ISC_REQ_REPLAY_DETECT | ISC_REQ_SEQUENCE_DETECT | ISC_REQ_STREAM | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_MANUAL_CRED_VALIDATION | ISC_REQ_USE_SUPPLIED_CREDS,
            0, 0, have_ctx ? &di : &df, 0, have_ctx ? nullptr : &ctx, &od, &flags, nullptr);
        const bool had = have_ctx; if (r == SEC_E_OK || r == SEC_I_CONTINUE_NEEDED) have_ctx = true; if (o.pvBuffer) { out.append((char*)o.pvBuffer, o.cbBuffer); FreeContextBuffer(o.pvBuffer); }
        if (had && r != SEC_E_INCOMPLETE_MESSAGE) raw = in[1].BufferType == SECBUFFER_EXTRA ? raw.substr(raw.size() - in[1].cbBuffer) : std::string(); return r; }
    bool secure() {
        TLS_PARAMETERS p{}; p.grbitDisabledProtocols = ~(DWORD)(SP_PROT_TLS1_3_CLIENT | SP_PROT_TLS1_2_CLIENT); SCH_CREDENTIALS c{}; c.dwVersion = SCH_CREDENTIALS_VERSION; c.dwFlags = SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO; c.cTlsParameters = 1; c.pTlsParameters = &p;
        if (AcquireCredentialsHandleA(nullptr, const_cast<char*>(UNISP_NAME_A), SECPKG_CRED_OUTBOUND, nullptr, &c, nullptr, nullptr, &cred, nullptr)) return false; have_cred = true;
        for (;;) { std::string out; const SECURITY_STATUS r = step(out); if (!out.empty() && !put(out.data(), out.size())) return false; if (r == SEC_E_INCOMPLETE_MESSAGE) { if (raw.size() > 65536 || !get()) return false; continue; } if (r != SEC_E_OK && r != SEC_I_CONTINUE_NEEDED) return false;
            if (r == SEC_E_OK) return !QueryContextAttributes(&ctx, SECPKG_ATTR_STREAM_SIZES, &sizes) && strong(); if (raw.empty() && !get()) return false; } }
    bool strong() { // forward secrecy and an authenticated cipher, whatever Windows is set to
        SecPkgContext_CipherInfo i{}; i.dwVersion = SECPKGCONTEXT_CIPHERINFO_V1; if (QueryContextAttributes(&ctx, SECPKG_ATTR_CIPHER_INFO, &i)) return false; const std::wstring n = i.szCipherSuite; return i.dwProtocol == 0x0304 || (i.dwProtocol == 0x0303 && n.find(L"ECDHE") != n.npos && n.find(L"GCM") != n.npos); }
    std::string pin() { // SHA-256 of the certificate's SubjectPublicKeyInfo
        PCCERT_CONTEXT c = nullptr; if (QueryContextAttributes(&ctx, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &c) || !c) return {}; BYTE* b = nullptr; DWORD n = 0; std::string r; BYTE h[32]; DWORD hn = 32;
        if (CryptEncodeObjectEx(X509_ASN_ENCODING, X509_PUBLIC_KEY_INFO, &c->pCertInfo->SubjectPublicKeyInfo, CRYPT_ENCODE_ALLOC_FLAG, nullptr, &b, &n) && CryptHashCertificate2(L"SHA256", 0, nullptr, b, n, h, &hn)) r = hex(h, 32); if (b) LocalFree(b); CertFreeCertificateContext(c); return r; }
    bool seal(const char* p, size_t n, std::string& out) { // adds to out
        while (n) { const size_t k = std::min<size_t>(n, sizes.cbMaximumMessage), at = out.size(); out.resize(at + sizes.cbHeader + k + sizes.cbTrailer); char* b = out.data() + at; memcpy(b + sizes.cbHeader, p, k);
            SecBuffer v[4]{ { sizes.cbHeader, SECBUFFER_STREAM_HEADER, b }, { (ULONG)k, SECBUFFER_DATA, b + sizes.cbHeader }, { sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, b + sizes.cbHeader + k }, { 0, SECBUFFER_EMPTY, nullptr } }; SecBufferDesc d{ SECBUFFER_VERSION, 4, v };
            if (EncryptMessage(&ctx, 0, &d, 0)) return false; out.resize(at + v[0].cbBuffer + v[1].cbBuffer + v[2].cbBuffer); p += k; n -= k; }
        return true; }
    enum Got { MORE, END, BROKEN };
    Got unseal(std::string& plain, std::string& out) { // everything whole in raw; MORE: wait for more
        while (!raw.empty()) {
            SecBuffer v[4]{ { (ULONG)raw.size(), SECBUFFER_DATA, raw.data() }, {}, {}, {} }; SecBufferDesc d{ SECBUFFER_VERSION, 4, v }; const SECURITY_STATUS r = DecryptMessage(&ctx, &d, 0, nullptr);
            if (r == SEC_E_INCOMPLETE_MESSAGE) return MORE; if (r != SEC_E_OK && r != SEC_I_CONTEXT_EXPIRED && r != SEC_I_RENEGOTIATE) return BROKEN;
            std::string rest; for (const SecBuffer& b : v) { if (b.BufferType == SECBUFFER_DATA && r == SEC_E_OK) plain.append((char*)b.pvBuffer, b.cbBuffer); if (b.BufferType == SECBUFFER_EXTRA) rest.assign((char*)b.pvBuffer, b.cbBuffer); }
            raw = rest; if (r == SEC_I_CONTEXT_EXPIRED) return END; if (r == SEC_I_RENEGOTIATE && step(out) != SEC_E_OK) return BROKEN; }
        return MORE; }
    void goodbye(std::string& out) { DWORD t = SCHANNEL_SHUTDOWN; SecBuffer b{ sizeof t, SECBUFFER_TOKEN, &t }; SecBufferDesc d{ SECBUFFER_VERSION, 1, &b }; if (ApplyControlToken(&ctx, &d)) return; const std::string keep = raw; raw.clear(); step(out); raw = keep; }
    // While connecting: whole messages, within the time limit
    std::string plain; bool ended = false;
    bool write(const std::string& m) { std::string b; return seal(m.data(), m.size(), b) && put(b.data(), b.size()); }
    bool read(size_t n, std::string& out) { while (plain.size() < n) { std::string b; const Got g = unseal(plain, b); if (!b.empty() && !put(b.data(), b.size())) return false; if (plain.size() >= n) break; if (g != MORE || !get()) return false; } out = plain.substr(0, n); plain.erase(0, n); return true; }
};
struct Session { std::string id; Key out, in; std::atomic<u64> number{ 1 }; TunnelWindow window; Session(const std::string& i, const std::string& o, const std::string& n) : id(i), out(o), in(n) {} };
}

struct Tunnel {
    std::string host, hash; u16 port = 0; std::mutex lock; std::string wrong; bool told = false;
    std::map<u16, SOCKET> relays; std::set<u16> flows; std::shared_ptr<Session> session; std::vector<std::string> waiting; SOCKET net = INVALID_SOCKET; bool started = false; // datagrams: a socket on this PC for each port of the server; the game's own ports
    TunnelEar ear; std::deque<int> took; // milliseconds its port took to answer, the last four times
    std::string key, server; // who plays, and the server's id: what the proof is made of
    bool enter(Tls& t, u8 kind, u16 to, const std::string& more); bool player(std::string& k, std::string& id); void say(const std::string& w); void control(); void incoming(SOCKET s); void outgoing(SOCKET s, u16 to); void send_out(const std::string& plain); void begin();
};
static std::mutex all_lock; static std::map<std::string, Tunnel*> all; struct Local { Tunnel* t; u16 port; }; static std::map<u16, Local> locals; // by all_lock
Tunnel* tunnel_to(const std::string& address, const std::string& text, std::string& wrong) {
    std::string hash; u16 port; if (!tunnel_text(text, hash, port)) { wrong = "The server's tunnel key is not complete. Ask the host for a new invitation."; return nullptr; } if (address.empty()) { wrong = "No address is set for the server."; return nullptr; }
    static const bool ok = [] { WSADATA w; return !WSAStartup(MAKEWORD(2, 2), &w); }(); if (!ok) { wrong = "Windows sockets do not start."; return nullptr; }
    std::lock_guard g(all_lock); Tunnel*& t = all[address + ' ' + hash + ':' + std::to_string(port)]; if (!t) { t = new Tunnel; t->host = address; t->hash = hash; t->port = port; } wrong.clear(); return t; }
bool tunnel_interrupted(Tunnel* t) { return t->ear.interrupted(GetTickCount64()); }
int tunnel_delay(const std::string& address, const std::string& text) { std::string none; Tunnel* t = tunnel_to(address, text, none); if (!t) return -1; std::lock_guard g(t->lock); return t->took.empty() ? -1 : *std::min_element(t->took.begin(), t->took.end()); }
std::string tunnel_error(Tunnel* t) { std::lock_guard g(t->lock); return t->wrong; }
Tunnel* tunnel_from(u16 local, u16& port) { std::lock_guard g(all_lock); const auto i = locals.find(local); if (i == locals.end()) return nullptr; port = i->second.port; return i->second.t; }
void Tunnel::say(const std::string& w) { std::lock_guard g(lock); if (w != wrong || !told) kz_log("tunnel: %s:%u: %s", host.c_str(), port, w.empty() ? "connected" : w.c_str()); wrong = w; told = true; }
void tunnel_as(Tunnel* t, const std::string& key, const std::string& server) { std::lock_guard g(t->lock); t->key = key; t->server = server; }
bool Tunnel::player(std::string& k, std::string& id) { // told by tunnel_as, or the one of the settings the game runs with
    { std::lock_guard g(lock); if (!key.empty()) { k = key; id = server; return true; } } const wchar_t* path = _wgetenv(L"KZ_NET"); NetSettings s; if (!path || !*path || !net_settings_read(path, s).empty() || s.player_key.empty()) return false;
    auto here = [&](const NetSettings& n) { std::string h; u16 p; return net_server_text(n) == host && tunnel_text(n.tunnel, h, p) && h == hash && p == port; }; std::string found;
    for (const ServerEntry& e : s.servers.servers) if (here(net_settings_for(s, e))) found = e.id; if (s.servers.servers.empty() && here(s)) found = server_id(s.ca); if (found.empty()) return false;
    std::lock_guard g(lock); k = key = s.player_key; id = server = found; return true; }
constexpr u8 STREAM = 1, DATAGRAMS = 2, ENTRANCE = 3;
static std::string bytes_of(const std::string& h) { std::string b; auto v = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; }; for (size_t i = 0; i + 1 < h.size(); i += 2) b += (char)(v(h[i]) << 4 | v(h[i + 1])); return b; }
bool Tunnel::enter(Tls& t, u8 kind, u16 to, const std::string& more) { // connected, the right key, the player's proof, and the gateway agrees
    std::string own, id; if (kind != ENTRANCE && !player(own, id)) { say("This server needs an invitation."); return false; }
    t.until = GetTickCount64() + 15000; if (!t.open(host, port)) { say("The server cannot be reached."); return false; } { std::lock_guard g(lock); took.push_back(t.took); if (took.size() > 4) took.pop_front(); } if (!t.secure()) { say("The server does not answer as a K2XPC-MP server."); return false; }
    const std::string pin = t.pin(); if (pin.empty() || pin != hash) { say("Another server answers at this address than the one you were invited to. Nothing was sent to it."); return false; }
    std::string m = "K2T2", r; m += (char)kind; put16(m, to); bool ok = t.write(m) && t.read(kind == ENTRANCE ? 1 : 32, r); if (!ok) { say("The server ended the connection. It may be an older one, then its host has to get the new version of K2XPC-MP."); return false; }
    if (kind != ENTRANCE) { // the server's id and the key it has shown are signed too: of no use to anybody at another server
        const std::string open = player_key_public(own), sig = player_key_sign(own, "k2mp-tunnel|" + id + "|" + hash + "|" + hex(r.data(), 32) + "|" + std::to_string(kind) + "|" + std::to_string(to) + "|" + open); SecureZeroMemory(own.data(), own.size());
        if (sig.empty()) { say("Windows could not sign for this player."); return false; } m = bytes_of(open + sig) + more; ok = t.write(m) && t.read(1, r); SecureZeroMemory(m.data(), m.size()); if (!ok) { say("The server ended the connection."); return false; } }
    if (r[0]) { say(r[0] == 5 ? "You are not on this server's list of players. Its host has to invite you, or has taken you out." : r[0] == 4 ? "The server is newer than this K2XPC-MP. Get the new version of K2XPC-MP." : r[0] == 1 ? "The server's gateway is there, but the game server behind it is not running." : r[0] == 3 ? "The server takes no more connections from this address." : "The server does not take this connection."); return false; } say(""); return true; }
std::string tunnel_look(const std::string& address, u16 port, std::string& text) {
    std::string wrong; if (!tunnel_to(address, std::string(64, '0'), wrong)) return wrong; Tls t; t.until = GetTickCount64() + 15000; if (!t.open(address, port)) return "The server cannot be reached."; if (!t.secure()) return "There is no K2XPC-MP server at this address.";
    text = t.pin(); if (text.empty()) return "The server shows no key."; if (port != kTunnelPort) text += ':' + std::to_string(port); return {}; }

// ---- streams. A listener for this one connection, which says nothing to the game's socket until the server is reached; if it is not, the game sees a refused connection
static int CALLBACK only(LPWSABUF who, LPWSABUF, LPQOS, LPQOS, LPWSABUF, LPWSABUF, GROUP*, DWORD_PTR port) { const auto* a = (const sockaddr_in*)who->buf; return ntohs(a->sin_port) == (u16)port && a->sin_addr.s_addr == htonl(INADDR_LOOPBACK) ? CF_ACCEPT : CF_REJECT; }
static void carry(Tls& t, SOCKET game, TunnelEar& ear) {
    constexpr size_t FULL = 1 << 18; std::string to_net, to_game; to_game.swap(t.plain); bool game_ended = false, net_ended = false, told_net = false, told_game = false; u_long nb = 1; ioctlsocket(game, FIONBIO, &nb); std::vector<char> b(65536); bool broken = false;
    { const Tls::Got g = t.unseal(to_game, to_net); net_ended = g == Tls::END; broken = g == Tls::BROKEN; }
    while (!broken) {
        if (game_ended && !told_net) { t.goodbye(to_net); told_net = true; } if (net_ended && to_game.empty() && !told_game) { shutdown(game, SD_SEND); told_game = true; } if (told_net && told_game && to_net.empty()) break;
        fd_set r, w; FD_ZERO(&r); FD_ZERO(&w); if (!game_ended && to_net.size() < FULL) FD_SET(game, &r); if (!net_ended && to_game.size() < FULL) FD_SET(t.s, &r); if (!to_net.empty()) FD_SET(t.s, &w); if (!to_game.empty()) FD_SET(game, &w);
        const timeval half{ 60, 0 }; const int n = select(0, &r, &w, nullptr, game_ended || net_ended ? &half : nullptr); if (n <= 0) break; // one side is gone and the other has nothing to say
        if (FD_ISSET(game, &r)) { const int k = recv(game, b.data(), (int)b.size(), 0); if (k > 0) broken |= !t.seal(b.data(), (size_t)k, to_net); else if (!k) game_ended = true; else if (WSAGetLastError() != WSAEWOULDBLOCK) broken = true; }
        if (FD_ISSET(t.s, &r)) { const int k = recv(t.s, b.data(), (int)b.size(), 0); if (k > 0) { ear.heard(GetTickCount64()); t.raw.append(b.data(), (size_t)k); const Tls::Got g = t.unseal(to_game, to_net); if (g == Tls::END) net_ended = true; if (g == Tls::BROKEN) broken = true; } else if (!k || WSAGetLastError() != WSAEWOULDBLOCK) broken = true; } // an end without a goodbye is a lost connection
        auto push = [&](SOCKET s, std::string& d) { if (d.empty()) return; const int k = send(s, d.data(), (int)d.size(), 0); if (k > 0) d.erase(0, (size_t)k); else if (WSAGetLastError() != WSAEWOULDBLOCK) broken = true; }; push(t.s, to_net); push(game, to_game);
    }
    if (broken) { linger l{ 1, 0 }; setsockopt(game, SOL_SOCKET, SO_LINGER, (char*)&l, sizeof l); } closesocket(game);
}
static bool stream(Tunnel* t, uintptr_t game, u8 kind, u16 port, void* to, bool play = true) { // play: this player is at the server now, so its datagrams get a way as well
    const u16 from = own_port((SOCKET)game); SOCKET s = ::socket(AF_INET, SOCK_STREAM, 0); int on = 1; const sockaddr_in a = here(0); if (!from || s == INVALID_SOCKET) { if (s != INVALID_SOCKET) closesocket(s); return false; }
    setsockopt(s, SOL_SOCKET, SO_CONDITIONAL_ACCEPT, (char*)&on, sizeof on); if (::bind(s, (const sockaddr*)&a, sizeof a) || ::listen(s, 4)) { closesocket(s); return false; } const u16 local = port_of(s); { std::lock_guard g(all_lock); locals[local] = { t, port }; } *(sockaddr_in*)to = here(local);
    if (kind == STREAM && play) t->begin(); std::thread([=] { SOCKET s2 = s; { Tls tls; SOCKET g = INVALID_SOCKET;
        if (t->enter(tls, kind, port, "")) for (int i = 0; i < 100 && g == INVALID_SOCKET; i++) { fd_set f; FD_ZERO(&f); FD_SET(s2, &f); const timeval wait{ 0, 200000 }; if (select(0, &f, nullptr, nullptr, &wait) > 0) g = WSAAccept(s2, nullptr, nullptr, only, from); } // the game connects right after this, or never
        closesocket(s2); if (g != INVALID_SOCKET) { nodelay(g); carry(tls, g, t->ear); } }
        std::lock_guard g(all_lock); locals.erase(local); }).detach();
    return true; }
bool tunnel_tcp(Tunnel* t, uintptr_t game, u16 port, void* to) { return stream(t, game, STREAM, port, to); }
static uintptr_t connected(Tunnel* t, u8 kind, u16 port, std::string& wrong, bool play = true) {
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, 0); sockaddr_in to{}; if (s == INVALID_SOCKET || !stream(t, s, kind, port, &to, play)) { if (s != INVALID_SOCKET) closesocket(s); wrong = "Windows gives no socket."; return ~(uintptr_t)0; }
    if (!::connect(s, (sockaddr*)&to, sizeof to)) { nodelay(s); wrong.clear(); return s; } closesocket(s); wrong = tunnel_error(t); if (wrong.empty()) wrong = "The server cannot be reached."; return ~(uintptr_t)0; }
uintptr_t tunnel_socket(Tunnel* t, u16 port, std::string& wrong) { return connected(t, STREAM, port, wrong); }
std::function<uintptr_t(u16, std::string&)> tunnel_route(const std::string& address, const std::string& text) { return [=](u16 port, std::string& wrong) { Tunnel* t = tunnel_to(address, text, wrong); return t ? connected(t, ENTRANCE, port, wrong) : ~(uintptr_t)0; }; }
std::function<uintptr_t(u16, std::string&)> tunnel_player_route(const std::string& address, const std::string& text, const std::string& key, const std::string& server) {
    return [=](u16 port, std::string& wrong) { Tunnel* t = tunnel_to(address, text, wrong); if (!t) return ~(uintptr_t)0; tunnel_as(t, key, server); return connected(t, STREAM, port, wrong, false); }; }

// ---- datagrams. One thread keeps the session, one reads the net, one each socket the game sends to. Sockets and threads last as long as the program
void Tunnel::begin() { std::lock_guard g(lock); if (started) return; started = true; std::thread([this] { control(); }).detach(); }
void Tunnel::send_out(const std::string& plain) {
    std::shared_ptr<Session> k; SOCKET s; { std::lock_guard g(lock); k = session; s = net; if (!k) { if (waiting.size() < 64) waiting.push_back(plain); return; } }
    const std::string p = seal(k->out, k->id, k->number++, plain); if (!p.empty()) ::send(s, p.data(), (int)p.size(), 0); }
void Tunnel::control() {
    std::string resume(24, '\0'); int pause = 1; bool first = true;
    for (;; Sleep((DWORD)pause * 1000), pause = std::min(pause * 2, 15)) {
        Tls t; std::string r; if (!enter(t, DATAGRAMS, 0, resume) || !t.read(88, r)) { SecureZeroMemory(resume.data(), 24); continue; } pause = 1; if (std::exchange(first, false)) ear.began(GetTickCount64()); else ear.heard(GetTickCount64()); resume = r.substr(0, 24);
        sockaddr_storage to{}; int n = sizeof to; ::getpeername(t.s, (sockaddr*)&to, &n); SOCKET s = ::socket(to.ss_family, SOCK_DGRAM, 0); DWORD off = 0, got; WSAIoctl(s, SIO_UDP_CONNRESET, &off, sizeof off, nullptr, 0, &got, nullptr, nullptr); int room = 1 << 20; setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char*)&room, sizeof room);
        if (s == INVALID_SOCKET || ::connect(s, (sockaddr*)&to, n)) { if (s != INVALID_SOCKET) closesocket(s); continue; }
        auto k = std::make_shared<Session>(r.substr(0, 8), r.substr(24, 32), r.substr(56, 32)); SecureZeroMemory(r.data(), r.size()); std::vector<std::string> first; { std::lock_guard g(lock); session = k; net = s; first.swap(waiting); } std::thread([this, s] { incoming(s); }).detach();
        const std::string hello(4, '\0'); send_out(hello); send_out(hello); for (const std::string& p : first) send_out(p); // the empty one shows the gateway where this PC is
        ULONGLONG heard = GetTickCount64(), spoke = heard;
        for (;;) {
            const ULONGLONG now = GetTickCount64(); if (now - heard > 35000) break; if (now - spoke >= 10000) { spoke = now; t.until = now + 5000; if (!t.write(std::string(1, '\0'))) break; send_out(hello); }
            fd_set f; FD_ZERO(&f); FD_SET(t.s, &f); const timeval wait{ 1, 0 }; if (select(0, &f, nullptr, nullptr, &wait) <= 0) continue; t.until = GetTickCount64() + 5000; if (!t.get()) break; std::string b; t.plain.clear(); const Tls::Got g = t.unseal(t.plain, b); if (!b.empty()) t.put(b.data(), b.size()); if (g != Tls::MORE) break; heard = GetTickCount64(); ear.heard(heard); }
        kz_log("tunnel: %s:%u: the connection for datagrams is lost, making a new one", host.c_str(), port); { std::lock_guard g(lock); net = INVALID_SOCKET; session.reset(); } closesocket(s); // ends incoming
    }
}
void Tunnel::incoming(SOCKET s) {
    std::vector<char> b(65536); std::shared_ptr<Session> k; { std::lock_guard g(lock); if (net != s) return; k = session; }
    for (;;) {
        const int n = ::recv(s, b.data(), (int)b.size(), 0); if (n < 0) { const int e = WSAGetLastError(); if (e == WSAEMSGSIZE || e == WSAECONNRESET || e == WSAENETRESET) continue; return; }
        u64 number; std::string plain; if (n < 36 || memcmp(b.data(), k->id.data(), 8) || !unseal(k->in, b.data(), (size_t)n, number, plain) || !k->window.take(number)) continue; ear.heard(GetTickCount64());
        const u16 flow = get16(plain.data()), from = get16(plain.data() + 2); SOCKET out = INVALID_SOCKET; { std::lock_guard g(lock); if (flows.count(flow)) if (const auto i = relays.find(from); i != relays.end()) out = i->second; }
        if (out == INVALID_SOCKET) continue; const sockaddr_in to = here(flow); ::sendto(out, plain.data() + 4, (int)plain.size() - 4, 0, (const sockaddr*)&to, sizeof to); } }
void Tunnel::outgoing(SOCKET s, u16 to) {
    std::vector<char> b(65536);
    for (;;) {
        sockaddr_in a{}; int an = sizeof a; const int n = ::recvfrom(s, b.data(), (int)b.size(), 0, (sockaddr*)&a, &an); if (n < 0) { Sleep(1); continue; } const u16 flow = ntohs(a.sin_port);
        { std::lock_guard g(lock); if (a.sin_addr.s_addr != htonl(INADDR_LOOPBACK) || !flows.count(flow)) continue; } // another program of this PC
        if (n > 65535 - 8 - 20 - 36) continue; std::string p; put16(p, flow); put16(p, to); p.append(b.data(), (size_t)n); send_out(p); } }
bool tunnel_udp(Tunnel* t, uintptr_t game, u16 port, void* to) {
    const u16 from = own_port((SOCKET)game); if (!from) return false; t->begin(); std::lock_guard g(t->lock); if (t->flows.size() < 4096) t->flows.insert(from); SOCKET& s = t->relays.try_emplace(port, INVALID_SOCKET).first->second;
    if (s == INVALID_SOCKET) { if (t->relays.size() > 64) return false; s = ::socket(AF_INET, SOCK_DGRAM, 0); const sockaddr_in a = here(0); if (s == INVALID_SOCKET || ::bind(s, (const sockaddr*)&a, sizeof a)) { if (s != INVALID_SOCKET) closesocket(s); s = INVALID_SOCKET; return false; }
        DWORD off = 0, got; WSAIoctl(s, SIO_UDP_CONNRESET, &off, sizeof off, nullptr, 0, &got, nullptr, nullptr); { std::lock_guard a2(all_lock); locals[port_of(s)] = { t, port }; } std::thread([t, s2 = s, port] { t->outgoing(s2, port); }).detach(); }
    *(sockaddr_in*)to = here(port_of(s)); return true; }
