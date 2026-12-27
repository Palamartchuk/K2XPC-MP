// Replacing functions of the game module: see replace.h
#include "replace.h"
#include <cstdint>
#include <cstring>
#include <initializer_list>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32;

// The length of the instructions at p that fill at least n bytes, or 0. Only what a function begins with and what does not depend on where it stands: pushes and
// "sub rsp" (nothing a jump inside the function comes back to, either).
static u32 beginning(const u8* p, u32 n) {
    u32 i = 0;
    while (i < n) {
        if (p[i] >= 0x50 && p[i] <= 0x57) i += 1;
        else if (p[i] == 0x41 && p[i + 1] >= 0x50 && p[i + 1] <= 0x57) i += 2;
        else if (p[i] == 0x48 && p[i + 1] == 0x83 && p[i + 2] == 0xEC) i += 4;
        else if (p[i] == 0x48 && p[i + 1] == 0x81 && p[i + 2] == 0xEC) i += 7;
        else return 0;
    }
    return i;
}

// Memory for code that a five byte jump at p reaches.
static u8* room_near(const u8* p, u32 n) {
    static u8* at; static u32 left; auto reaches = [&](const u8* q) { const int64_t d = q - p; return d > -0x7ff00000ll && d < 0x7ff00000ll; };
    if (left >= n && reaches(at)) { u8* r = at; at += n; left -= n; return r; }
    constexpr u64 STEP = 0x10000; const u64 base = (u64)p & ~(STEP - 1);
    for (u64 d = STEP * 16; d < 0x7ff00000ull; d += STEP * 16) for (const u64 want : { base - d, base + d }) {
#ifdef _WIN32
        void* m = VirtualAlloc((void*)want, STEP, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
#else
        void* m = mmap((void*)want, STEP, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (m == MAP_FAILED) m = nullptr;
        if (m && !reaches((u8*)m)) { munmap(m, STEP); m = nullptr; }
#endif
        if (m) { at = (u8*)m + n; left = STEP - n; return (u8*)m; }
    }
    return nullptr;
}

static u8* far_jump(u8* p, const void* to) { static const u8 j[6] = { 0xFF, 0x25, 0, 0, 0, 0 }; memcpy(p, j, 6); memcpy(p + 6, &to, 8); return p + 14; } // jmp [rip]; the address

void* kz::replace_function(void* fn, void* with) {
    u8* p = (u8*)fn; const u32 n = beginning(p, 5); if (!n) return nullptr;
    u8* room = room_near(p, 48); if (!room) return nullptr;
    u8* there = room, * back = far_jump(room, with); back = (u8*)(((u64)back + 15) & ~15ull); memcpy(back, p, n); far_jump(back + n, p + n);
    u8 jump[16]; memset(jump, 0xCC, sizeof jump); jump[0] = 0xE9; const s32 d = (s32)(there - (p + 5)); memcpy(jump + 1, &d, 4);
#ifdef _WIN32
    DWORD old; if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    memcpy(p, jump, n); VirtualProtect(p, n, old, &old); FlushInstructionCache(GetCurrentProcess(), p, n);
#else
    const u64 page = (u64)sysconf(_SC_PAGESIZE), a = (u64)p & ~(page - 1), e = ((u64)p + n + page - 1) & ~(page - 1);
    if (mprotect((void*)a, e - a, PROT_READ | PROT_WRITE | PROT_EXEC)) return nullptr;
    memcpy(p, jump, n); mprotect((void*)a, e - a, PROT_READ | PROT_EXEC);
#endif
    return back;
}
