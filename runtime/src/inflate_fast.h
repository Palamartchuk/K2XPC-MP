// Unpacking (RFC 1951) of data whose unpacked size is known: what the game reads while it plays (ppu_native.cpp). inflate.h does the same for what the port itself opens, where speed does not matter.
#pragma once
#include <bit>
#include <cstdint>
#include <cstring>
#include <emmintrin.h>

namespace kz {
class InflateFast {
    using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
    // An entry: what to add in the upper half, then what it is (4 bits), extra bits (4 of the lower byte's neighbour), bits of the code. 0: no such code.
    static constexpr u32 LITERAL = 0x8000, SUB = 0x4000, END = 0x2000, BASE = 0x1000; // extra bits: 8..11, code bits: 0..4
    static constexpr u32 LB = 11, DB = 9; u32 lit[(1 << LB) + 288 * 16], dist[(1 << DB) + 32 * 64], lens[1 << 7];
    static u32 turned(u32 code, u32 n) { u32 r = 0; for (; n--; code >>= 1) r = r << 1 | (code & 1); return r; }

    // The table of a set of codes: `bits` look one up at once, longer ones go on in a table of their own. what(symbol) gives the entry without the number of its bits.
    template <class F> static bool build(u32* t, u32 room, u32 bits, const u8* len, u32 n, bool one_may_do, F what) {
        u32 count[16] = {}, next[16], code = 0, left = 1, used = 0; for (u32 i = 0; i < n; i++) count[len[i]]++; count[0] = 0;
        for (u32 l = 1; l < 16; l++) { left <<= 1; if (count[l] > left) return false; left -= count[l]; used += count[l]; next[l] = code; code = (code + count[l]) << 1; }
        if (left && !(one_may_do && used <= 1 && count[1] == used)) return false; // zlib takes a set with gaps only for distances, and only if it is a single code of one bit, or none
        const u32 size = 1u << bits; memset(t, 0, size * 4); u32 end = size;
        u8 deep[1 << LB]; bool any = false; for (u32 l = bits + 1; l < 16; l++) any |= count[l] != 0;
        if (any) { memset(deep, 0, size); u32 at[16]; memcpy(at, next, sizeof at); for (u32 i = 0; i < n; i++) if (const u32 l = len[i]) { const u32 r = turned(at[l]++, l); if (l > bits) { u8& d = deep[r & (size - 1)]; if (l - bits > d) d = (u8)(l - bits); } }
            for (u32 i = 0; i < size; i++) if (deep[i]) { if (end + (1u << deep[i]) > room) return false; t[i] = end << 16 | SUB | (u32)deep[i] << 8 | bits; memset(t + end, 0, 4u << deep[i]); end += 1u << deep[i]; } }
        for (u32 i = 0; i < n; i++) if (const u32 l = len[i]) {
            const u32 r = turned(next[l]++, l), e = what(i);
            if (l <= bits) for (u32 k = r; k < size; k += 1u << l) t[k] = e | l;
            else { const u32 s = t[r & (size - 1)], d = s >> 8 & 15; for (u32 k = r >> bits; k < 1u << d; k += 1u << (l - bits)) t[(s >> 16) + k] = e | (l - bits); }
        }
        return true;
    }
    static u32 literal(u32 s) {
        static const u16 base[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }; static const u8 extra[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
        return s < 256 ? s << 16 | LITERAL : s == 256 ? END : s < 286 ? (u32)base[s - 257] << 16 | BASE | (u32)extra[s - 257] << 8 : 0;
    }
    static u32 distance(u32 s) { return s >= 30 ? 0 : (s < 4 ? s + 1 : ((2 + (s & 1)) << ((s >> 1) - 1)) + 1) << 16 | BASE | (s < 4 ? 0 : (s >> 1) - 1) << 8; }

public:
    // Unpacks n bytes to exactly size bytes. Writes nothing outside them and reads nothing outside the n. false: not such data; then what is in `to` is of no use.
    bool run(const u8* in, size_t n, u8* to, size_t size) {
        const u8* p = in, * const last = in + n; u8* o = to, * const end = to + size; u64 hold = 0; u32 have = 0, short_of = 0;
        // At least 56 bits afterwards. Behind the end of the data come zeros, which are counted: none of them may have been used in the end.
        const auto fill = [&] { if (last - p >= 8) { u64 v; memcpy(&v, p, 8); hold |= v << have; p += (63 - have) >> 3; have |= 56; } else while (have < 56) { if (p < last) hold |= (u64)*p++ << have; else short_of += 8; have += 8; } };
        const auto drop = [&](u32 k) { hold >>= k; have -= k; }; const auto take = [&](u32 k) { const u32 v = (u32)hold & ((1u << k) - 1); drop(k); return v; };
        for (bool final = false; !final;) {
            fill(); if (short_of > 64) return false; final = take(1); const u32 type = take(2);
            if (type == 0) {
                drop(have & 7); fill(); const u32 len = take(16), inv = take(16); if (len != (inv ^ 0xffff) || short_of > have) return false; p -= (have - short_of) >> 3; hold = 0; have = 0; short_of = 0; // whole bytes go back
                if ((size_t)(last - p) < len || (size_t)(end - o) < len) return false; memcpy(o, p, len); o += len; p += len; continue;
            }
            u8 len[320];
            if (type == 1) { memset(len, 8, 144); memset(len + 144, 9, 112); memset(len + 256, 7, 24); memset(len + 280, 8, 8); if (!build(lit, sizeof lit / 4, LB, len, 288, false, literal)) return false; memset(len, 5, 32); if (!build(dist, sizeof dist / 4, DB, len, 32, false, distance)) return false; }
            else if (type == 2) {
                const u32 hl = take(5) + 257, hd = take(5) + 1, hc = take(4) + 4; if (hl > 286 || hd > 30) return false; static const u8 order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
                u8 cl[19] = {}; for (u32 i = 0; i < hc; i++) { if (have < 3) fill(); cl[order[i]] = (u8)take(3); } if (!build(lens, 1 << 7, 7, cl, 19, false, [](u32 s) { return s << 16 | LITERAL; })) return false;
                for (u32 i = 0; i < hl + hd;) {
                    fill(); if (short_of > 64) return false; const u32 e = lens[hold & 127]; if (!e) return false; drop(e & 31); const u32 s = e >> 16; if (s < 16) { len[i++] = (u8)s; continue; } if (s == 16 && !i) return false;
                    const u8 v = s == 16 ? len[i - 1] : 0; const u32 k = s == 16 ? 3 + take(2) : s == 17 ? 3 + take(3) : 11 + take(7); if (i + k > hl + hd) return false; memset(len + i, v, k); i += k;
                }
                if (!len[256] || !build(lit, sizeof lit / 4, LB, len, hl, false, literal) || !build(dist, sizeof dist / 4, DB, len + hl, hd, true, distance)) return false;
            } else return false;
            const auto look = [&](const u32* t, u32 bits) { u32 e = t[hold & ((1u << bits) - 1)]; if (e & SUB) { drop(bits); e = t[(e >> 16) + (hold & ((1u << (e >> 8 & 15)) - 1))]; } return e; };
            for (;;) {
                fill(); u32 e = look(lit, LB); // up to three plain bytes for one filling: 45 bits at most
                if (e & LITERAL) { drop(e & 31); if (o == end) return false; *o++ = (u8)(e >> 16); e = look(lit, LB);
                    if (e & LITERAL) { drop(e & 31); if (o == end) return false; *o++ = (u8)(e >> 16); e = look(lit, LB); if (e & LITERAL) { drop(e & 31); if (o == end) return false; *o++ = (u8)(e >> 16); if (short_of > 64) return false; continue; } } }
                if (!(e & BASE)) { if (!(e & END)) return false; drop(e & 31); break; }
                drop(e & 31); fill(); const u32 count = (e >> 16) + take(e >> 8 & 15); const u32 d = look(dist, DB); if (!(d & BASE)) return false; drop(d & 31); const size_t back = (d >> 16) + take(d >> 8 & 15); // 5 + 15 + 13 bits
                if (back > (size_t)(o - to) || count > (size_t)(end - o) || short_of > 64) return false; const u8* from = o - back; u8* const stop = o + count;
                if (back >= 16 && end - stop >= 16) { do { _mm_storeu_si128((__m128i*)o, _mm_loadu_si128((const __m128i*)from)); o += 16; from += 16; } while (o < stop); o = stop; }
                else if (back >= 8 && end - stop >= 8) { do { memcpy(o, from, 8); o += 8; from += 8; } while (o < stop); o = stop; }
                else if (back == 1) { memset(o, *from, count); o = stop; } else while (o < stop) *o++ = *from++;
            }
        }
        return o == end && short_of <= have; // the zeros are still there, untouched
    }
};
}
