// HDR (PC SETTINGS > DISPLAY). The game's finished picture has eight bits and no light above white (docs/HDR.md: its alpha is the light that falls on a surface, not what the eye sees). So HDR here is what a good
// screen can add without changing the picture: everything up to a medium brightness stays exactly as bright as it is, and what shines (the sun, lamps, muzzle flashes, fire) goes on towards the screen's peak
// (glsl/hdr.frag). HUD, menus and films stay at normal white: the game finishes its scene with one draw and lays the HUD over it afterwards, so that draw leaves alpha 0 and the HUD's leave how far they cover
// the scene (hdr_blend). With HDR off nothing in here changes anything.
#include "pipeline.h"
#include "state.h"
#include "hdr.h"
#include "../port_settings.h"
#include "../runtime.h"
#include <algorithm>
#include <cstdlib>
#include <cwchar>
#include <mutex>
#include <thread>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef min
#undef max
#ifdef _WIN32
#include <dxgi1_6.h>
namespace rsx { extern HWND window; }
#endif
std::atomic<bool> hdr_listed{ false };
static std::atomic<int> can{ 0 }, white{ 0 }, peak{ 0 };
HdrScreen hdr_screen() { return { can.load() != 0, white.load(), peak.load() }; }
// Tests: KZ_HDR=WHITE,PEAK: HDR on, whatever the settings and the screen say
static const int* fixed() { static int v[2]; static const bool on = [] { const char* e = getenv("KZ_HDR"); return e && sscanf(e, "%d,%d", &v[0], &v[1]) == 2; }(); return on ? v : nullptr; }
int hdr_white() { if (auto* f = fixed()) return f[0]; const int v = gfx_now(GFX_HDR_WHITE); return v ? v : white ? std::clamp(white.load(), 80, 500) : 203; } // 203: what BT.2408 has for white, and what desktops without a word on it use
int hdr_peak() { // AUTO: the screen's own, but never more than five times white, which would no longer be the game's picture
    const int w = hdr_white(); if (auto* f = fixed()) return f[1]; const int v = gfx_now(GFX_HDR_PEAK); return std::max(w, v ? v : std::min(peak ? peak.load() : 1000, w * 5));
}
#ifdef _WIN32
static IDXGIFactory1* factory; // made again when the screens have changed
static bool look_at(HMONITOR m, DXGI_OUTPUT_DESC1& d) {
    static HRESULT(WINAPI * make)(REFIID, void**) = [] { HMODULE h = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); return h ? (HRESULT(WINAPI*)(REFIID, void**))GetProcAddress(h, "CreateDXGIFactory1") : nullptr; }(); if (!make) return false;
    if (factory && !factory->IsCurrent()) { factory->Release(); factory = nullptr; } if (!factory && FAILED(make(__uuidof(IDXGIFactory1), (void**)&factory))) { factory = nullptr; return false; }
    bool found = false; IDXGIAdapter1* a; for (UINT i = 0; !found && factory->EnumAdapters1(i, &a) == S_OK; i++) { IDXGIOutput* o; for (UINT k = 0; !found && a->EnumOutputs(k, &o) == S_OK; k++) {
        IDXGIOutput6* six; if (SUCCEEDED(o->QueryInterface(__uuidof(IDXGIOutput6), (void**)&six))) { found = SUCCEEDED(six->GetDesc1(&d)) && d.Monitor == m; six->Release(); } o->Release(); } a->Release(); } return found;
}
static int white_of(HMONITOR m) { // "SDR content brightness" of that screen in Windows' settings
    MONITORINFOEXW mi{}; mi.cbSize = sizeof mi; if (!GetMonitorInfoW(m, &mi)) return 0; UINT32 np = 0, nm = 0; if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm)) return 0; std::vector<DISPLAYCONFIG_PATH_INFO> p(np); std::vector<DISPLAYCONFIG_MODE_INFO> md(nm);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, p.data(), &nm, md.data(), nullptr)) return 0;
    for (UINT32 i = 0; i < np; i++) { DISPLAYCONFIG_SOURCE_DEVICE_NAME n{}; n.header = { DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof n, p[i].sourceInfo.adapterId, p[i].sourceInfo.id }; if (DisplayConfigGetDeviceInfo(&n.header) || wcscmp(n.viewGdiDeviceName, mi.szDevice)) continue;
        DISPLAYCONFIG_SDR_WHITE_LEVEL w{}; w.header = { DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL, sizeof w, p[i].targetInfo.adapterId, p[i].targetInfo.id }; if (!DisplayConfigGetDeviceInfo(&w.header)) return (int)(w.SDRWhiteLevel * 80 / 1000); } return 0;
}
void hdr_look() {
    static std::mutex m; std::lock_guard g(m); const HMONITOR mon = rsx::window ? MonitorFromWindow(rsx::window, MONITOR_DEFAULTTONEAREST) : nullptr; DXGI_OUTPUT_DESC1 d{}; const bool on = hdr_listed && mon && look_at(mon, d) && d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
    const int w = on ? white_of(mon) : 0, p = on ? (int)d.MaxLuminance : 0; if (on != (can != 0) || w != white || p != peak) { if (on) kz_log("hdr: the screen shows HDR; the desktop's white is %d nits, the brightest %d", w, p); else kz_log("hdr: the screen does not show HDR now%s", hdr_listed ? " (it is off in Windows, or it has none)" : ": the driver offers none"); }
    white = w; peak = p; can = on;
}
#else
void hdr_look() { // the driver lists HDR10 only where the desktop (or gamescope) takes it, and fits what is sent to its screen itself
    static std::mutex m; std::lock_guard g(m); const bool on = hdr_listed; if (on != (can != 0)) kz_log(on ? "hdr: the desktop takes HDR" : "hdr: the desktop does not take HDR now"); can = on;
}
#endif
namespace rsx {
static bool wanted() { // looks once a second, on a thread of its own: Windows' HDR switch and brightness, the window on another screen
    if (fixed()) return true; if (!gfx_now(GFX_HDR)) return false; static const bool started = [] { std::thread([] { SetThreadDescription(GetCurrentThread(), L"hdr"); for (;; Sleep(1000)) if (gfx_now(GFX_HDR)) hdr_look(); }).detach(); return true; }(); (void)started; return can;
}
Surface* hdr_target = nullptr; static Surface*& scene = hdr_target; // where the scene of this frame was finished
void hdr_blend(u32& blend, Surface* target, bool finishes, bool vignette) { // for each draw onto a picture of the screen's size
    if (finishes) { scene = nullptr; if (!wanted()) return; scene = target; const u32 on = blend & 1; // alpha 0; the colours as before
        blend = blend_bits(true, on ? blend >> 1 & 31 : VK_BLEND_FACTOR_ONE, on ? blend >> 6 & 31 : VK_BLEND_FACTOR_ZERO, on ? blend >> 11 & 7 : VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, blend >> 27); return; }
    if (!scene || target != scene || !(blend & 1)) return; const u32 s = blend >> 1 & 31, d = blend >> 6 & 31, mask = blend >> 27;
    if (vignette || s == VK_BLEND_FACTOR_ZERO || d == VK_BLEND_FACTOR_ZERO) { blend = blend_bits(true, s, d, blend >> 11 & 7, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, mask); return; } // only darkens or tints what is there: still the scene
    blend = blend_bits(true, s, d, blend >> 11 & 7, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, mask | 8);
}
bool hdr_scene(Surface* shown) { const bool is = shown && shown == scene; scene = nullptr; return is; } // at the flip: a menu, a film or a loading screen has no scene
bool hdr_present(Present& p) { // queue thread; false: the screen gets the picture as always
    if (!wanted()) return p.hdr = false; static VkPipeline pipe = VK_NULL_HANDLE; if (!pipe) { TargetKey t; t.color[0] = (u16)VK_FORMAT_A2B10G10R10_UNORM_PACK32; pipe = util_pipeline(U_HDR, t, 15, false, 0); }
    p.hdr_pipe = pipe; p.white = (float)hdr_white(); p.peak = (float)hdr_peak(); return p.hdr = true;
}
}
