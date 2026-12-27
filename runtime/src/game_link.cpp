// The runtime's side of game_link.h: loads the game module the launcher built from the player's EBOOT, links it and builds
// kz_func_table. The test programs have the game code linked in and call this without a module.
#include "replace.h"
#include "runtime.h"
#include "kz/reservation.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

KzGameInfo kz_game;
#ifndef _WIN32
#include <dlfcn.h>
extern "C" void* kz_export_slots[] __attribute__((weak)); extern "C" const unsigned kz_export_slots_count __attribute__((weak)); // trampolines.S; the test programs have none
extern "C" __attribute__((weak)) const KzGameInfo* kz_game_link(const KzRuntimeLink* rt); static const KzGameInfo* (*link_from_module)(const KzRuntimeLink*);
#endif

const char* kz_game_attach(const wchar_t* module) {
#ifdef _WIN32
    if (module && !LoadLibraryExW(module, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) return "the game module cannot be loaded";
#else
    if (module) { // the functions of the module that the runtime calls go through trampolines (linux/game/exports.py)
        void* const so = dlopen(narrow(module).c_str(), RTLD_NOW | RTLD_LOCAL); if (!so) { kz_log("%s", dlerror()); return "the game module cannot be loaded"; }
        const auto count = (const unsigned*)dlsym(so, "kz_exports_count"); void* const* const fn = (void* const*)dlsym(so, "kz_exports"); link_from_module = (decltype(link_from_module))dlsym(so, "kz_game_link");
        if (!count || !fn || !link_from_module || !&kz_export_slots_count || *count != kz_export_slots_count) return "the game module was built for another version of K2XPC"; memcpy(kz_export_slots, fn, *count * sizeof(void*));
    }
#endif
    // kz_game_link comes from that module (delay-loaded by name: Windows takes the module already loaded)
    const KzRuntimeLink rt{ kGameLinkVersion, kz::res_table, reinterpret_cast<void (*)(void*)>(kz::res_wake), kz::res_yield };
#ifdef _WIN32
    const KzGameInfo* g = kz_game_link(&rt);
#else
    const KzGameInfo* g = link_from_module ? link_from_module(&rt) : kz_game_link ? kz_game_link(&rt) : nullptr;
#endif
    if (!g || g->version != kGameLinkVersion) return "the game module was built for another version of K2XPC";
    kz_game = *g;
    kz_func_table = (PPUFunc**)VirtualAlloc(nullptr, (kz_text_end - kz_text_begin) / 4 * sizeof(void*), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!kz_func_table) return "out of memory";
    for (u32 i = 0; i < kz_func_count; i++) kz_func_table[(kz_func_entries[i].addr - kz_text_begin) / 4] = kz_func_entries[i].fn;
    *kz_game.func_table = reinterpret_cast<PPUFuncLinked**>(kz_func_table); // the module's copy: the same table
    kz::native_code_start(); return nullptr;
}
