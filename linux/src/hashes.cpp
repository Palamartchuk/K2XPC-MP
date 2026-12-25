#include "hashes.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/random.h>
static uint32_t rol(uint32_t v, int n) { return v << n | v >> (32 - n); } static uint32_t ror(uint32_t v, int n) { return v >> n | v << (32 - n); }
void md5(const void* data, size_t n, uint8_t out[16]) { // RFC 1321
    static const uint8_t s[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } }; std::string m((const char*)data, n); m += (char)0x80; while (m.size() % 64 != 56) m += '\0'; const uint64_t bits = (uint64_t)n * 8; m.append((const char*)&bits, 8);
    uint32_t h[4] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476 };
    for (size_t at = 0; at < m.size(); at += 64) {
        uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3]; memcpy(w, &m[at], 64);
        for (int i = 0; i < 64; i++) { uint32_t f; int g; switch (i / 16) { case 0: f = (b & c) | (~b & d); g = i; break; case 1: f = (d & b) | (~d & c); g = (5 * i + 1) % 16; break; case 2: f = b ^ c ^ d; g = (3 * i + 5) % 16; break; default: f = c ^ (b | ~d); g = 7 * i % 16; }
            const uint32_t k = (uint32_t)(int64_t)std::floor(std::fabs(std::sin((double)(i + 1))) * 4294967296.0), t = d; d = c; c = b; b += rol(a + f + k + w[g], s[i / 16][i % 4]); a = t; }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    }
    memcpy(out, h, 16);
}
static const uint32_t K[64] = { 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
static void block(uint32_t h[8], const uint8_t* p) { // FIPS 180-4
    uint32_t w[64], v[8]; for (int i = 0; i < 16; i++) { memcpy(&w[i], p + i * 4, 4); w[i] = __builtin_bswap32(w[i]); } for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(v, h, 32); for (int i = 0; i < 64; i++) { const uint32_t a = v[0], e = v[4], t1 = v[7] + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & v[5]) ^ (~e & v[6])) + K[i] + w[i], t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2])); memmove(v + 1, v, 28); v[4] += t1; v[0] = t1 + t2; }
    for (int i = 0; i < 8; i++) h[i] += v[i];
}
Sha256::Sha256() : h{ 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 } {}
void Sha256::add(const void* data, size_t k) { const uint8_t* p = (const uint8_t*)data; for (size_t at = n % 64; k;) { const size_t t = std::min(k, 64 - at); if (!at && t == 64) block(h, p); else { memcpy(buf + at, p, t); if (at + t == 64) block(h, buf); } n += t; p += t; k -= t; at = n % 64; } }
std::string Sha256::hex() { const uint64_t bits = __builtin_bswap64(n * 8); const uint8_t one = 0x80, no = 0; add(&one, 1); while (n % 64 != 56) add(&no, 1); add(&bits, 8); std::string r; char b[9]; for (uint32_t v : h) { snprintf(b, 9, "%08x", v); r += b; } return r; }
void random_bytes(void* out, size_t n) { if (getrandom(out, n, 0) != (ssize_t)n) { fprintf(stderr, "no random numbers from the system\n"); abort(); } }
