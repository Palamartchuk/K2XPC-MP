// Replacements for functions of the engine's own threads: docs/NATIVE.md, "Waiting".
#include "inflate_fast.h"
#include "replace.h"
#include "runtime.h"
#include "spu.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
#include <atomic>
#include <memory>
#include <vector>
u64 gcm_time_ns(); void nap(u64 us);
static PPUFunc* function_at(u32 addr) { for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == addr) return kz_func_entries[i].fn; return nullptr; }

// sub_003CA678(chain, queue): until the SPUs have taken all jobs of a chain, looking without a pause. On the console the processor had nothing better to do; here the jobs waited for need
// the core. As long as there is something to wait for, sleep in short steps; the function itself then finds nothing left to wait for.
static PPUFunc* chain_wait;
static u32 chain_taken(u8* base, u32 at) { u32 n = 0xffff; for (u32 i = 1; i < 8; i++) n = std::min<u32>(n, ld16(base + at + 2 * i)); return n; }
static u32 chain_given(u8* base, u32 chain, u32 queue) { // the last entry that has been put in
    const u32 o = ld32(base + chain); u32 n = ld16(base + (u32)(o + queue * 16 + 64)), at = ld32(base + (u32)(o + queue * 4 + 48)) + n * 8 + 2; while (ld16(base + at)) { n++; at += 8; } return n;
}
static void wait_chain(PPUContext& __restrict ctx, u8* base) {
    const u32 chain = (u32)ctx.r[3], queue = (u32)ctx.r[4], end = chain_given(base, chain, queue);
    for (u32 i = 0; chain_taken(base, ld32(base + chain) + queue * 16 + 64) < end; i++) { std::atomic_thread_fence(std::memory_order_seq_cst); if (i < 64) _mm_pause(); else nap(20); }
    chain_wait(ctx, base);
}

// sub_003C8E40(queue, packed, its size, to, size, counter, flag, bits; kind): one more piece for the task that unpacks (EDGE zlib). Every file of the game comes this way, in pieces of 64 KB, and the one who gives a piece waits
// for it, holding the lock that the next one needs: more SPUs would not help. So the piece is unpacked at once, on the thread that would only wait. It then finds the counter where it should be.
bool event_flag_from_task(u32 flag); void event_flag_set(u32 flag, u16 bits); // spurs_sync.cpp
static PPUFunc* unpack_later; static bool unpack_check;
static void unpack_now(PPUContext& __restrict ctx, u8* base) {
    const u32 from = (u32)ctx.r[4], packed = (u32)ctx.r[5], to = (u32)ctx.r[6], size = (u32)ctx.r[7], counter = (u32)ctx.r[8], flag = (u32)ctx.r[9], kind = ld32(base + (u32)(ctx.r[1] + 116)); static thread_local std::unique_ptr<kz::InflateFast> f;
    if (kind != 1 || !from || !to || !counter || (counter & 3) || !packed || packed > 0x10000 || !size || size > 0x10000 || from > 0xFFFE0000 || to > 0xFFFE0000 || (flag && !event_flag_from_task(flag))) { unpack_later(ctx, base); return; }
    if (!f) f = std::make_unique<kz::InflateFast>();
    if (unpack_check) { // KZ_NATIVE=check: both, and compared; what the console's program makes is what the game gets
        static std::atomic<u64> pieces, bytes, wrong, ns; std::vector<u8> mine(size); const u64 t = gcm_time_ns(); const bool ok = f->run(base + from, packed, mine.data(), size); ns += gcm_time_ns() - t; const u32 before = ld32(base + counter); unpack_later(ctx, base);
        while (ld32(base + counter) >= before) sleep_us(20); if (!ok || memcmp(mine.data(), base + to, size)) { wrong++; kz_log("native unpack: %u bytes to %u: %s", packed, size, ok ? "other bytes" : "given up"); }
        bytes += size; if (const u64 n = ++pieces; !(n & (n - 1)) && n >= 64) kz_log("native unpack: %llu pieces, %.1f MB, %llu wrong, %.0f MB/s", (unsigned long long)n, bytes / 1e6, (unsigned long long)wrong.load(), bytes * 1e3 / ns); return;
    }
    if (!f->run(base + from, packed, base + to, size)) { unpack_later(ctx, base); return; } // the recompiled one says what is wrong with it
    u32 v = *(u32*)(base + counter); while (!guest_cas32(counter, v, __builtin_bswap32(__builtin_bswap32(v) - 1))) {} if (flag && __builtin_bswap32(v) == 1) event_flag_set(flag, (u16)ctx.r[10]); ctx.r[3] = 0; // the last piece tells whoever waits
}

// KZ_LOAD_LOG=1: what sub_256EE0(game) is asked for, once per update: a part of the level, 1: to be loaded while the game goes on, 0: to be switched to. Also every pause of more than 45 ms between two updates.
static PPUFunc* part_due;
static void part_logged(PPUContext& __restrict ctx, u8* base) {
    static u64 last = 0; const u64 now = gcm_time_ns(); if (last && now - last > 45000000) kz_log("update: %.0f ms after the last", (now - last) / 1e6); last = now;
    const u32 game = (u32)ctx.r[3]; if (ld8(base + game + 472)) { const u32 name = ld32(base + game + 476), m = ld32(base + game + 416); kz_log("part: %.40s, mode %u, active %X, coming %X, busy %u", name ? (const char*)base + name + 16 : "?", ld32(base + game + 480), ld32(base + m + 132), ld32(base + m + 136), ld8(base + m + 72)); }
    part_due(ctx, base);
}

void ppu_native_start() {
    if (getenv("KZ_LOAD_LOG")) if (PPUFunc* f = function_at(0x256EE0)) part_due = (PPUFunc*)kz::replace_function((void*)f, (void*)&part_logged);
    const char* how = getenv("KZ_NATIVE"); unpack_check = how && strstr(how, "check"); if (!how || unpack_check || strstr(how, "unpack")) if (PPUFunc* f = function_at(0x3C8E40)) unpack_later = (PPUFunc*)kz::replace_function((void*)f, (void*)&unpack_now);
    kz_log("native code: %s", unpack_later ? "files are unpacked where they are read" : "files are unpacked by the SPU task");
#ifndef _WIN32                                          // Windows does not sleep for so short a time
    const char* e = getenv("KZ_NATIVE"); if (e && *e == '0') return;
    if (PPUFunc* f = function_at(0x3CA678)) chain_wait = (PPUFunc*)kz::replace_function((void*)f, (void*)&wait_chain);
    kz_log("native code: %s", chain_wait ? "waits for job chains sleep" : "the wait for job chains is as it was");
#endif
}
