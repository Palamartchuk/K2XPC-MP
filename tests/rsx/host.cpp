#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "host.h"
#include "../../runtime/src/gcm.h"
#include "../../runtime/src/trophy.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
u8* g_mem; unsigned short host_io[512];
void kz_log(const char* f, ...) { static bool quiet = [] { const char* e = getenv("QUIET"); return e && *e == '1'; }(); if (quiet) return; va_list v; va_start(v, f); vfprintf(stderr, f, v); va_end(v); fputc('\n', stderr); }
[[noreturn]] void kz_fatal(PPUContext*, const char* f, ...) { va_list v; va_start(v, f); fputs("FATAL: ", stderr); vfprintf(stderr, f, v); va_end(v); fputc('\n', stderr); fflush(nullptr); TerminateProcess(GetCurrentProcess(), 3); for (;;); }
u32 gcm_io_to_ea(u32 io) { unsigned short e = io >> 20 < 512 ? host_io[io >> 20] : 0xFFFF; return e == 0xFFFF ? 0 : (u32)e << 20 | (io & 0xFFFFF); }
u32 gcm_local(u32 o) { return 0xC0000000 + o; }
u32 gcm_report_ea(u32 dma, u32 o) { if (dma == 0x66626660) return 0xE0001400 + o; return gcm_io_to_ea(o); }
u64 gcm_time_ns() { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (u64)(t.QuadPart * 1e9 / f.QuadPart); }
static std::pair<u32, u32> live[] = { { 0xC0000000, 0x0F900000 }, { 0x20000000, 64 << 20 }, { 0xE0000000, 0x40000 } };
void host_init() {
    g_mem = (u8*)VirtualAlloc(nullptr, (1ull << 32) + 0x10000, MEM_RESERVE, PAGE_READWRITE); for (auto [a, n] : live) if (!VirtualAlloc(g_mem + a, n, MEM_COMMIT, PAGE_READWRITE)) kz_fatal(nullptr, "no memory");
    for (u32 i = 0; i < 512; i++) host_io[i] = i < 64 ? (unsigned short)(0x200 + i) : 0xFFFF;
}
#ifndef HOST_CAPTURE
bool rsx_capturing() { return false; }
void rsx_capture_memory(u32, u32) {}
#endif
void mem_commit(u32 a, u32 n) { if (!VirtualAlloc(g_mem + a, n, MEM_COMMIT, PAGE_READWRITE)) kz_fatal(nullptr, "no memory at %08X", a); }
#include "../../runtime/src/port_settings.h"
PortSettings port_settings() { return {}; } int gfx_now(int row) { return row == GFX_SATURATION ? 100 : 0; } std::atomic<unsigned> msaa_unsafe{ 0 };
float picture_shape() { return 16 / 9.f; }
// no trophies here: the thread that paints their pop-ups waits for ever
bool trophy_wait_notice(TrophyNotice&, unsigned) { Sleep(INFINITE); return false; }
int trophy_count() { return 0; } bool trophy_complete(int) { return false; } std::vector<unsigned char> trophy_icon(int) { return {}; }
void timeline(const char*, u32, u32) {}
void thread_critical() {}
int pad_prompts() { return 0; }
u64 gcm_flips() { return 0; }
void display_window(void*) {}
#ifndef _WIN32
void display_frame_done(double) {} // the tests have no screen to follow
#endif

#include <atomic>
std::atomic<int> shot_live{ 0 }; // port_settings.cpp
