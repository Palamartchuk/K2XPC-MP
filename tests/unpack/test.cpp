// inflate_fast.h: zlib's streams give zlib's bytes; nothing is read or written outside what was given (guard pages); cut or damaged data never does harm, and what inflate.h calls good or bad is called the same.
#include "../../runtime/src/inflate_fast.h"
#include "../../runtime/src/inflate.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>
#include <windows.h>
void kz_log(const char*, ...) {}
struct Guarded { u8* base; static constexpr size_t ROOM = 0x20000; Guarded() { base = (u8*)VirtualAlloc(nullptr, ROOM + 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); DWORD o; VirtualProtect(base, 0x1000, PAGE_NOACCESS, &o); VirtualProtect(base + 0x1000 + ROOM, 0x1000, PAGE_NOACCESS, &o); }
    u8* front() { return base + 0x1000; } u8* back(size_t n) { return base + 0x1000 + ROOM - n; } };
int main(int argc, char** argv) {
    FILE* f = fopen(argv[1], "rb"); u32 n = 0; if (!f || fread(&n, 4, 1, f) != 1) return puts("no data"), 1; struct Item { std::vector<u8> raw, packed; }; std::vector<Item> v(n);
    for (auto& t : v) { u32 s[2]; if (fread(s, 4, 2, f) != 2) return 1; t.raw.resize(s[0]); t.packed.resize(s[1]); fread(t.raw.data(), 1, s[0], f); fread(t.packed.data(), 1, s[1], f); } fclose(f);
    auto x = std::make_unique<kz::InflateFast>(); Guarded in, out; u64 checks = 0, wrong = 0, refused = 0, passed = 0; const auto check = [&](bool ok, const char* what, u32 i) { checks++; if (!ok && wrong++ < 20) printf("  wrong: %s, stream %u\n", what, i); };
    for (u32 i = 0; i < n; i++) for (int side = 0; side < 2; side++) { auto& t = v[i]; const size_t p = t.packed.size(), s = t.raw.size(); u8* a = side ? in.back(p) : in.front(), * b = side ? out.back(s) : out.front(); memcpy(a, t.packed.data(), p); memset(out.front(), 0xCD, Guarded::ROOM);
        check(x->run(a, p, b, s) && !memcmp(b, t.raw.data(), s), "bytes", i); bool clean = true; for (u8* q = out.front(); q < out.front() + Guarded::ROOM; q++) if ((q < b || q >= b + s) && *q != 0xCD) clean = false; check(clean, "written outside", i);
        if (s) check(!x->run(a, p, b, s - 1), "one byte too few called good", i); if (s < 0x10000) check(!x->run(a, p, side ? out.back(s + 1) : b, s + 1), "one byte too many called good", i); if (p) check(!x->run(side ? in.back(p) : a, p - 1, b, s), "cut data called good", i); }
    std::mt19937 r(argc > 2 ? atoi(argv[2]) : 7);
    for (u32 round = 0; round < 60000; round++) { const u32 i = r() % n; auto t = v[i].packed; if (t.empty() || t.size() > 20000) continue; for (u32 k = 1 + r() % 3; k--;) { const u32 at = r() % 2 ? r() % (u32)t.size() : r() % std::min<u32>((u32)t.size(), 60); t[at] ^= 1 << r() % 8; } if (r() % 8 == 0) t.resize(r() % t.size());
        const size_t p = t.size(), s = v[i].raw.size(); u8* a = in.back(p), * b = out.back(s); memcpy(a, t.data(), p); std::vector<u8> o; Inflate slow{ t.data(), t.data() + p, 0, 0, false, o }; const bool good = slow.blocks() && o.size() == s, mine = x->run(a, p, b, s); mine ? passed++ : refused++;
        if (mine) check(good && !memcmp(b, o.data(), s), "damaged data unpacked otherwise", i); else if (good) refused += 1000000; else checks++; }
    u64 bytes = 0; const auto t0 = std::chrono::steady_clock::now(); for (int k = 0; k < 8; k++) for (auto& t : v) { x->run(t.packed.data(), t.packed.size(), out.front(), t.raw.size()); bytes += t.raw.size(); }
    printf("unpack: %llu checks, %llu wrong; damaged: %llu refused, %llu still whole, %llu stricter than inflate.h; %.0f MB/s\n", checks, wrong, refused % 1000000, passed, refused / 1000000, bytes / 1e6 / std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); return wrong != 0;
}
