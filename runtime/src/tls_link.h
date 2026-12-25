// A TLS connection to a server whose certificate is known, by Windows (rpcn.cpp, join.cpp).
#pragma once
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wincrypt.h>
#include <security.h>
#include <schannel.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "secur32.lib")
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

inline std::string tls_hex(const void* p, size_t n) { std::string s; for (size_t i = 0; i < n; i++) { const uint8_t b = ((const uint8_t*)p)[i]; s += "0123456789abcdef"[b >> 4]; s += "0123456789abcdef"[b & 15]; } return s; }
// ---- the connection: TLS by Windows. Every step has its time limit; false: over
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
        const bool ok = CryptHashCertificate2(L"SHA256", 0, nullptr, c->pbCertEncoded, c->cbCertEncoded, h, &n); CertFreeCertificateContext(c); return ok ? tls_hex(h, 32) : std::string(); }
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
struct Sockets { WSADATA w; const bool ok = !WSAStartup(MAKEWORD(2, 2), &w); ~Sockets() { if (ok) WSACleanup(); } };
