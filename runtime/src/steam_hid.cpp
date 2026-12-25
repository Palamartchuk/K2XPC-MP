// The Steam Controller of 2026 on Windows, read beside Steam (steam_pad.h): Steam makes an Xbox controller of it, which XInput has, and its own reports bring what that lacks. Only while such an Xbox controller is there:
// without Steam the controller plays keyboard and mouse. A device Steam keeps to itself cannot be opened and is left out.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>
#include "steam_pad.h"
#include "port_settings.h"
#include "runtime.h"
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

bool xinput_there(); // input.cpp
static double seconds() { static const double hz = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (double)f.QuadPart; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart / hz; }
static std::atomic<double> last_heard{ -10 }; bool steam_hid_live() { return seconds() - last_heard < 1; }
static const char* const file = getenv("KZ_HIDRAW"); static bool wanted() { return gfx_now(GFX_GYRO) && (file || xinput_there()); }
static std::mutex open_lock; static std::set<std::wstring> opened;
static SteamSense* sense_of(const std::wstring& path) { static std::mutex m; static std::vector<std::pair<std::wstring, std::unique_ptr<SteamSense>>> all; std::lock_guard g(m); for (auto& [p, s] : all) if (p == path) return s.get(); return all.emplace_back(path, std::make_unique<SteamSense>()).second.get(); } // stays: the sums must not leap back
static void read_one(std::wstring path, HANDLE h, DWORD in, DWORD feature) {
    SteamSense& s = *sense_of(path); std::vector<uint8_t> b(std::max<DWORD>(in, 64)); HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr); bool told = false, asked = false;
    while (wanted()) {
        OVERLAPPED o{}; o.hEvent = done; ResetEvent(done); DWORD n = 0; bool ok = ReadFile(h, b.data(), (DWORD)b.size(), nullptr, &o), late = false;
        if (!ok && GetLastError() == ERROR_IO_PENDING) { if (WaitForSingleObject(done, 500) != WAIT_OBJECT_0) { CancelIoEx(h, &o); late = true; } ok = true; } if (ok) ok = GetOverlappedResult(h, &o, &n, TRUE); if (!ok) { if (late && GetLastError() == ERROR_OPERATION_ABORTED) continue; break; }
        const double t = seconds(); bool deck = false; if (!s.feed(b.data(), n, t, deck)) continue; last_heard = t; if (!told) { told = true; kz_log("steam pad: the %s is read beside Steam", deck ? "Steam Deck" : "Steam Controller"); }
        if (s.asleep(t)) { if (feature) { std::vector<uint8_t> w(feature); if (feature > 8) { steam_wake(w.data(), feature, deck); HidD_SetFeature(h, w.data(), feature); } } if (!asked) { asked = true; kz_log("steam pad: the motion sensors were off; asked for them"); } }
    }
    CloseHandle(h); CloseHandle(done); std::lock_guard g(open_lock); opened.erase(path);
}
static void take(const std::wstring& path) {
    { std::lock_guard g(open_lock); if (opened.count(path)) return; } DWORD in = 64, feature = 0;
    if (!file) { HANDLE q = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); if (q == INVALID_HANDLE_VALUE) return; // only asks what it is
        HIDD_ATTRIBUTES a{ sizeof a }; const bool ours = HidD_GetAttributes(q, &a) && a.VendorID == 0x28DE && a.ProductID >= 0x1302 && a.ProductID <= 0x1305; HIDP_CAPS c{}; PHIDP_PREPARSED_DATA pp; if (ours && HidD_GetPreparsedData(q, &pp)) { HidP_GetCaps(pp, &c); HidD_FreePreparsedData(pp); } CloseHandle(q); if (!ours || c.InputReportByteLength < 46) return; in = c.InputReportByteLength; feature = c.FeatureReportByteLength; }
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr); if (h == INVALID_HANDLE_VALUE) { static bool said; if (!said && !file) { said = true; kz_log("steam pad: a Steam Controller is there, but cannot be opened (error %lu)", GetLastError()); } return; }
    { std::lock_guard g(open_lock); opened.insert(path); } std::thread(read_one, path, h, in, feature).detach();
}
static void look() {
    if (file) { take(std::wstring(file, file + strlen(file))); return; }
    GUID id; HidD_GetHidGuid(&id); HDEVINFO set = SetupDiGetClassDevsW(&id, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (set == INVALID_HANDLE_VALUE) return; SP_DEVICE_INTERFACE_DATA it{ sizeof it };
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &id, i, &it); i++) { DWORD n = 0; SetupDiGetDeviceInterfaceDetailW(set, &it, nullptr, 0, &n, nullptr); if (!n) continue; std::vector<uint8_t> buf(n); auto* det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)buf.data(); det->cbSize = sizeof *det;
        if (SetupDiGetDeviceInterfaceDetailW(set, &it, det, n, nullptr, nullptr)) { std::wstring p = det->DevicePath; std::wstring low = p; for (auto& c : low) c = towlower(c); if (low.find(L"28de") != low.npos) take(p); } }
    SetupDiDestroyDeviceInfoList(set);
}
void steam_hid_start() { std::thread([] { for (;;) { const bool now = wanted(); if (now) look(); Sleep(now ? 2000 : 200); } }).detach(); }
#endif
