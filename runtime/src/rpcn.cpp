#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define SECURITY_WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wincrypt.h>
#include <security.h>
#include <schannel.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "secur32.lib")
#include "rpcn.h"
#include <array>
#include <bit>
#include <cstring>

static std::string hex(const void* p, size_t n, const char* digits = "0123456789abcdef") { std::string s; for (size_t i = 0; i < n; i++) { const uint8_t b = ((const uint8_t*)p)[i]; s += digits[b >> 4]; s += digits[b & 15]; } return s; }

// ---- the password: PBKDF2 with HMAC-SHA3-256 (Windows has SHA-3 only since 11 24H2)
using Hash = std::array<uint8_t, 32>;
static void keccak(uint64_t* a) {
    static const auto rc = [] { std::array<uint64_t, 24> r{}; uint8_t l = 1; for (auto& c : r) for (int j = 0; j < 7; j++) { if (l & 1) c |= 1ull << ((1 << j) - 1); l = (uint8_t)(l << 1 ^ (l >> 7 ? 0x71 : 0)); } return r; }();
    for (const uint64_t c : rc) {
        uint64_t s[5], b[25]; for (int x = 0; x < 5; x++) s[x] = a[x] ^ a[x + 5] ^ a[x + 10] ^ a[x + 15] ^ a[x + 20];
        for (int x = 0; x < 5; x++) { const uint64_t d = s[(x + 4) % 5] ^ std::rotl(s[(x + 1) % 5], 1); for (int y = 0; y < 25; y += 5) a[x + y] ^= d; }
        b[0] = a[0]; for (int x = 1, y = 0, t = 0; t < 24; t++) { const int n = (2 * x + 3 * y) % 5; b[y + 5 * n] = std::rotl(a[x + 5 * y], (t + 1) * (t + 2) / 2 % 64); x = y; y = n; }
        for (int y = 0; y < 25; y += 5) for (int x = 0; x < 5; x++) a[x + y] = b[x + y] ^ (~b[(x + 1) % 5 + y] & b[(x + 2) % 5 + y]);
        a[0] ^= c; }
}
struct Sha3 { // SHA3-256
    uint64_t a[25]{}; size_t n = 0;
    void add(const void* p, size_t len) { for (size_t i = 0; i < len; i++) { a[n / 8] ^= (uint64_t)((const uint8_t*)p)[i] << n % 8 * 8; if (++n == 136) { keccak(a); n = 0; } } }
    Hash end() { a[n / 8] ^= 6ull << n % 8 * 8; a[16] ^= 1ull << 63; keccak(a); Hash h; memcpy(h.data(), a, 32); return h; }
};
std::string rpcn_secret(const std::string& password) {
    uint8_t in[136]{}, out[136]; if (password.size() > sizeof in) { Sha3 s; s.add(password.data(), password.size()); const Hash h = s.end(); memcpy(in, h.data(), 32); } else memcpy(in, password.data(), password.size());
    for (int i = 0; i < 136; i++) { out[i] = in[i] ^ 0x5C; in[i] ^= 0x36; }
    Sha3 inner, outer; inner.add(in, 136); outer.add(out, 136);
    auto mac = [&](const void* p, size_t n) { Sha3 i = inner, o = outer; i.add(p, n); const Hash h = i.end(); o.add(h.data(), 32); return o.end(); };
    const std::string salt("No matter where you go, everybody's connected.\0\0\0\1", 50); // the same for everybody, then the number of the block
    Hash u = mac(salt.data(), salt.size()), r = u; for (int k = 1; k < 200000; k++) { u = mac(u.data(), 32); for (int i = 0; i < 32; i++) r[i] ^= u[i]; }
    SecureZeroMemory(in, sizeof in); SecureZeroMemory(out, sizeof out); return hex(r.data(), 32, "0123456789ABCDEF");
}
std::string rpcn_seal(const std::string& secret) {
    DATA_BLOB i{ (DWORD)secret.size(), (BYTE*)secret.data() }, o{}; if (secret.empty() || !CryptProtectData(&i, L"K2XPC", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &o)) return {};
    std::string s = hex(o.pbData, o.cbData); LocalFree(o.pbData); return s;
}
std::string rpcn_unseal(const std::string& h) {
    std::string b(h.size() / 2, 0); DWORD n = (DWORD)b.size(); if (h.empty() || !CryptStringToBinaryA(h.data(), (DWORD)h.size(), CRYPT_STRING_HEXRAW, (BYTE*)b.data(), &n, nullptr, nullptr)) return {};
    DATA_BLOB i{ n, (BYTE*)b.data() }, o{}; if (!CryptUnprotectData(&i, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &o)) return {};
    std::string s((char*)o.pbData, o.cbData); SecureZeroMemory(o.pbData, o.cbData); LocalFree(o.pbData); return s;
}

// ---- the connection: TLS by Windows. Every step has its time limit; false: over
namespace {
struct Link {
    SOCKET s = INVALID_SOCKET; CredHandle cred{}; CtxtHandle ctx{}; bool have_cred = false, have_ctx = false; SecPkgContext_StreamSizes sizes{}; std::string raw, plain; ULONGLONG until = GetTickCount64() + 15000;
    ~Link() { if (have_ctx) DeleteSecurityContext(&ctx); if (have_cred) FreeCredentialsHandle(&cred); if (s != INVALID_SOCKET) closesocket(s); }
    bool ready(bool write) { const ULONGLONG now = GetTickCount64(); if (now >= until) return false; const long ms = (long)(until - now); timeval t{ ms / 1000, ms % 1000 * 1000 }; fd_set f, bad; FD_ZERO(&f); FD_SET(s, &f); bad = f;
        return select(0, write ? nullptr : &f, write ? &f : nullptr, &bad, &t) > 0 && FD_ISSET(s, &f); }
    bool open(const std::string& host, const std::string& port) {
        addrinfo hint{}, *all = nullptr; hint.ai_family = AF_UNSPEC; hint.ai_socktype = SOCK_STREAM; if (getaddrinfo(host.c_str(), port.c_str(), &hint, &all)) return false;
        for (addrinfo* a = all; a; a = a->ai_next) { // at most five seconds each
            s = socket(a->ai_family, a->ai_socktype, a->ai_protocol); if (s == INVALID_SOCKET) continue; u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
            const ULONGLONG end = until; until = std::min(end, GetTickCount64() + 5000); const bool ok = !connect(s, a->ai_addr, (int)a->ai_addrlen) || (WSAGetLastError() == WSAEWOULDBLOCK && ready(true)); until = end;
            if (ok) break; closesocket(s); s = INVALID_SOCKET; }
        freeaddrinfo(all); return s != INVALID_SOCKET; }
    bool put(const char* p, size_t n) { while (n) { if (!ready(true)) return false; const int k = send(s, p, (int)n, 0); if (k <= 0) return false; p += k; n -= (size_t)k; } return true; }
    bool get() { char b[8192]; if (!ready(false)) return false; const int k = recv(s, b, sizeof b, 0); if (k <= 0) return false; raw.append(b, (size_t)k); return true; }
    bool secure(const std::string& host) {
        SCHANNEL_CRED c{}; c.dwVersion = SCHANNEL_CRED_VERSION; c.dwFlags = SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO; // the certificate is checked by its pin
        if (AcquireCredentialsHandleA(nullptr, const_cast<char*>(UNISP_NAME_A), SECPKG_CRED_OUTBOUND, nullptr, &c, nullptr, nullptr, &cred, nullptr)) return false; have_cred = true;
        for (;;) {
            SecBuffer in[2]{ { (ULONG)raw.size(), SECBUFFER_TOKEN, raw.data() }, { 0, SECBUFFER_EMPTY, nullptr } }, out{ 0, SECBUFFER_TOKEN, nullptr }; SecBufferDesc di{ SECBUFFER_VERSION, 2, in }, od{ SECBUFFER_VERSION, 1, &out }; ULONG flags = 0;
            const SECURITY_STATUS r = InitializeSecurityContextA(&cred, have_ctx ? &ctx : nullptr, const_cast<char*>(host.c_str()), ISC_REQ_CONFIDENTIALITY | ISC_REQ_REPLAY_DETECT | ISC_REQ_SEQUENCE_DETECT | ISC_REQ_STREAM | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_MANUAL_CRED_VALIDATION, 0, 0, have_ctx ? &di : nullptr, 0, &ctx, &od, &flags, nullptr);
            if (!have_ctx && (r == SEC_E_OK || r == SEC_I_CONTINUE_NEEDED)) have_ctx = true;
            bool sent = true; if (out.pvBuffer) { sent = put((char*)out.pvBuffer, out.cbBuffer); FreeContextBuffer(out.pvBuffer); } if (!sent) return false;
            if (r == SEC_E_INCOMPLETE_MESSAGE) { if (raw.size() > 65536 || !get()) return false; continue; }
            if (r != SEC_E_OK && r != SEC_I_CONTINUE_NEEDED) return false;
            raw = in[1].BufferType == SECBUFFER_EXTRA ? raw.substr(raw.size() - in[1].cbBuffer) : std::string();
            if (r == SEC_E_OK) return !QueryContextAttributes(&ctx, SECPKG_ATTR_STREAM_SIZES, &sizes);
            if (raw.empty() && !get()) return false; } }
    std::string certificate() { // its SHA-256
        PCCERT_CONTEXT c = nullptr; if (QueryContextAttributes(&ctx, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &c) || !c) return {}; BYTE h[32]; DWORD n = 32;
        const bool ok = CryptHashCertificate2(L"SHA256", 0, nullptr, c->pbCertEncoded, c->cbCertEncoded, h, &n); CertFreeCertificateContext(c); return ok ? hex(h, 32) : std::string(); }
    bool write(const std::string& m) {
        std::string b(sizes.cbHeader + m.size() + sizes.cbTrailer, 0); memcpy(b.data() + sizes.cbHeader, m.data(), m.size());
        SecBuffer v[4]{ { sizes.cbHeader, SECBUFFER_STREAM_HEADER, b.data() }, { (ULONG)m.size(), SECBUFFER_DATA, b.data() + sizes.cbHeader }, { sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, b.data() + sizes.cbHeader + m.size() }, { 0, SECBUFFER_EMPTY, nullptr } };
        SecBufferDesc d{ SECBUFFER_VERSION, 4, v }; if (m.size() > sizes.cbMaximumMessage || EncryptMessage(&ctx, 0, &d, 0)) return false; const bool ok = put(b.data(), v[0].cbBuffer + v[1].cbBuffer + v[2].cbBuffer); SecureZeroMemory(b.data(), b.size()); return ok; }
    bool read(size_t n, std::string& out) {
        while (plain.size() < n) {
            SecBuffer v[4]{ { (ULONG)raw.size(), SECBUFFER_DATA, raw.data() }, {}, {}, {} }; SecBufferDesc d{ SECBUFFER_VERSION, 4, v }; const SECURITY_STATUS r = raw.empty() ? SEC_E_INCOMPLETE_MESSAGE : DecryptMessage(&ctx, &d, 0, nullptr);
            if (r == SEC_E_INCOMPLETE_MESSAGE) { if (!get()) return false; continue; } if (r != SEC_E_OK) return false; // also the end of the connection
            std::string rest; for (const SecBuffer& b : v) { if (b.BufferType == SECBUFFER_DATA) plain.append((char*)b.pvBuffer, b.cbBuffer); if (b.BufferType == SECBUFFER_EXTRA) rest = raw.substr(raw.size() - b.cbBuffer); }
            raw = rest; }
        out = plain.substr(0, n); plain.erase(0, n); return true; }
};

// ---- the protocol. A packet: u8 type, u16 command, u32 size with this header, u64 id, all little endian; then the data
enum : uint8_t { REQUEST, REPLY, NOTIFICATION, SERVER_INFO };
enum : uint16_t { LOGIN = 0, TERMINATE = 1, REQUEST_TICKET = 28 };
constexpr uint32_t HEADER = 15, VERSION = 34;
uint64_t le(const std::string& s, size_t at, int n) { uint64_t v = 0; while (n--) v = v << 8 | (uint8_t)s[at + (size_t)n]; return v; }
void put_le(std::string& s, uint64_t v, int n) { while (n--) { s += (char)v; v >>= 8; } }
bool packet(Link& l, uint8_t& type, uint64_t& id, std::string& data) {
    std::string h; if (!l.read(HEADER, h)) return false; type = (uint8_t)h[0]; id = le(h, 7, 8); const uint64_t n = le(h, 3, 4); return n >= HEADER && n <= 0x100000 && l.read((size_t)n - HEADER, data); }
bool ask(Link& l, uint16_t command, uint64_t id, const std::string& data, std::string* reply) {
    std::string p; put_le(p, REQUEST, 1); put_le(p, command, 2); put_le(p, HEADER + data.size(), 4); put_le(p, id, 8); p += data; const bool sent = l.write(p); SecureZeroMemory(p.data(), p.size()); if (!sent || !reply) return sent;
    uint8_t type; uint64_t from; do if (!packet(l, type, from, *reply)) return false; while (type != REPLY || from != id); return !reply->empty(); } // between them come notifications about friends
}
static std::string reach(Link& l, const std::string& server, const std::string& lost, std::string& pin) { // connected, and which certificate it has
    const size_t colon = server.rfind(':'); const std::string host = server.substr(0, colon), port = colon == server.npos ? "31313" : server.substr(colon + 1);
    if (!l.open(host, port)) return lost + "cannot be reached."; if (!l.secure(host)) return lost + "does not answer as an RPCN server."; pin = l.certificate(); return pin.empty() ? lost + "has no certificate." : "";
}
struct Sockets { WSADATA w; const bool ok = !WSAStartup(MAKEWORD(2, 2), &w); ~Sockets() { if (ok) WSACleanup(); } };
std::string rpcn_look(const std::string& host, std::string& pin) { pin.clear(); Sockets w; if (!w.ok) return "Windows sockets do not start."; Link l; return reach(l, host, "The sign-in server \"" + host + "\" ", pin); }
std::string rpcn_pin_text(const std::string& pin) { std::string s; for (size_t i = 0; i < pin.size(); i++) { if (i && i % 4 == 0) s += ' '; s += (char)(pin[i] >= 'a' && pin[i] <= 'f' ? pin[i] - 32 : pin[i]); } return s; }
std::string rpcn_ticket(RpcnAccount& a, const std::string& service, const std::string& cookie, std::string& ticket) {
    Sockets w; if (!w.ok) return "Windows sockets do not start."; const std::string lost = "The sign-in server \"" + a.host + "\" ";
    Link l; std::string pin, wrong = reach(l, a.host, lost, pin); a.seen = pin; if (!wrong.empty()) return wrong; if (!a.pin.empty() && pin != a.pin) return lost + "shows another certificate than before. If its owner has changed it, sign in again in the launcher."; // nothing of the account was sent
    uint8_t type; uint64_t id; std::string r; if (!packet(l, type, id, r) || type != SERVER_INFO || r.size() < 4) return lost + "does not answer as an RPCN server.";
    if (const uint32_t v = (uint32_t)le(r, 0, 4); v != VERSION) return lost + "speaks version " + std::to_string(v) + " of the protocol, K2XPC version " + std::to_string(VERSION) + ".";
    a.pin = pin; std::string m = a.user + '\0' + a.secret + '\0' + a.token + '\0'; const bool ok = ask(l, LOGIN, 1, m, &r); SecureZeroMemory(m.data(), m.size()); if (!ok) return lost + "ended the connection.";
    switch ((uint8_t)r[0]) {
    case 0: break;
    case 6: return "This account is already signed in somewhere else. Wait a moment, or sign out there.";
    case 7: return "The sign-in server does not know the account \"" + a.user + "\"."; case 8: return "The password of the account is wrong."; case 9: return "The token of the account is wrong. It is in the mail of the sign-in server.";
    default: return "The sign-in server refuses the account (error " + std::to_string((uint8_t)r[0]) + ").";
    }
    m = service + '\0'; put_le(m, cookie.size(), 4); m += cookie; if (!ask(l, REQUEST_TICKET, 2, m, &r)) return lost + "ended the connection."; ask(l, TERMINATE, 3, "", nullptr);
    if (r[0] || r.size() < 5 || le(r, 1, 4) != r.size() - 5 || r.size() > 5 + 4096) return "The sign-in server gives no ticket (error " + std::to_string((uint8_t)r[0]) + ").";
    ticket = r.substr(5); return {};
}
