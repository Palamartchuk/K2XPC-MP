// DualShock 4 and DualSense over USB and Bluetooth, read directly through the Windows HID interface; DualShock 3 over USB through WinUSB (ps3pad.cpp).
#include "pad.h"
#include "ps3pad.h"
#include "gyro.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>
#include <winusb.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#pragma comment(lib, "hid.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "winusb.lib")

static int s16le(const uint8_t* p) { return (int16_t)(p[0] | p[1] << 8); }
static uint16_t ps3_axis(float v) { return (uint16_t)std::clamp((int)std::lround(512.0f + v), 0, 1023); }

bool ds4_parse_calib(const uint8_t* r, size_t n, bool bt, Ds4Calib& out) {
    if (n < 35) return false;
    // biases (pitch, yaw, roll), gyro end points, gyro speeds, accelerometer end points. End points are ordered differently over Bluetooth.
    int yaw_bias = s16le(r + 3), yaw_plus = s16le(r + (bt ? 9 : 11)), yaw_minus = s16le(r + (bt ? 15 : 13)), speed = s16le(r + 19) + s16le(r + 21);
    Ds4Calib c;
    if (yaw_plus - yaw_minus < 1000 || speed < 100) return false;
    c.gyro_bias = (float)yaw_bias; c.gyro_per_dps = (float)(yaw_plus - yaw_minus) / speed;
    for (int i = 0; i < 3; i++) { const int plus = s16le(r + (bt ? 7 + i * 2 : 7 + i * 4)), minus = s16le(r + (bt ? 13 + i * 2 : 9 + i * 4)); c.zero[i] = (float)s16le(r + 1 + i * 2); if (plus - minus >= 1000) c.per_dps[i] = (float)(plus - minus) / speed; }
    for (int i = 0; i < 3; i++) {
        int hi = s16le(r + 23 + i * 4), lo = s16le(r + 25 + i * 4); if (hi - lo < 8192 || hi - lo > 32768) return false;
        c.acc_per_g[i] = (hi - lo) / 2.0f; c.acc_bias[i] = (hi + lo) / 2.0f;
    }
    out = c; return true;
}

static void sense(const uint8_t* w, const uint8_t* a, const Ds4Calib& c, PadState& s) { s.gyro = true; for (int i = 0; i < 3; i++) { s.w[i] = (s16le(w + i * 2) - c.zero[i]) / c.per_dps[i]; s.a[i] = (s16le(a + i * 2) - c.acc_bias[i]) / c.acc_per_g[i]; } }
bool ds4_decode(const uint8_t* r, size_t n, const Ds4Calib& c, PadState& s) {
    if (n >= 64 && r[0] == 0x01) {}                  // USB
    else if (n >= 78 && r[0] == 0x11) r += 2;        // Bluetooth, full report
    else return false;
    static const uint8_t hat[9] = { 0x10, 0x30, 0x20, 0x60, 0x40, 0xC0, 0x80, 0x90, 0 }; // up, then clockwise
    uint8_t f = r[5], g = r[6]; auto b = [](int v, int bit) { return v >> bit & 1; };
    s.lx = r[1]; s.ly = r[2]; s.rx = r[3]; s.ry = r[4]; s.l2 = r[8]; s.r2 = r[9];
    s.d1 = (uint8_t)(hat[std::min(f & 15, 8)] | (b(g, 4) | b(r[7], 1)) | b(g, 6) << 1 | b(g, 7) << 2 | b(g, 5) << 3); // Share or touchpad click = select, Options = start
    s.d2 = (uint8_t)(b(g, 2) | b(g, 3) << 1 | b(g, 0) << 2 | b(g, 1) << 3 | b(f, 7) << 4 | b(f, 6) << 5 | b(f, 5) << 6 | b(f, 4) << 7);
    // Both controllers sense the same axes, with opposite signs: lying flat, the PS4 pad reads +1 g on y and the PS3 pad 512 - 113.
    auto acc = [&](int i) { return -113.0f * (s16le(r + 19 + i * 2) - c.acc_bias[i]) / c.acc_per_g[i]; };
    s.sx = ps3_axis(acc(0)); s.sy = ps3_axis(acc(1)); s.sz = ps3_axis(acc(2));
    s.sg = ps3_axis(-(123.0f / 90.0f) * (s16le(r + 15) - c.gyro_bias) / c.gyro_per_dps); sense(r + 13, r + 19, c, s);
    s.motion = true; return true;
}

// DualSense input: report 0x01 over USB, 0x31 over Bluetooth (one byte more in front). Sticks 1-4, triggers 5-6, buttons 8-10 (the same bits as a DualShock 4's:
// the hat and the four face buttons, then L1 R1 L2 R2 Create Options L3 R3, then PS, the touch pad and the microphone button), gyro 16-21, accelerometer 22-27.
bool ds5_decode(const uint8_t* r, size_t n, const Ds4Calib& c, PadState& s) {
    if (n >= 64 && r[0] == 0x01) {}                  // USB
    else if (n >= 78 && r[0] == 0x31) r += 1;        // Bluetooth, full report
    else return false;
    static const uint8_t hat[9] = { 0x10, 0x30, 0x20, 0x60, 0x40, 0xC0, 0x80, 0x90, 0 };
    uint8_t f = r[8], g = r[9], h = r[10]; auto b = [](int v, int bit) { return v >> bit & 1; };
    s.lx = r[1]; s.ly = r[2]; s.rx = r[3]; s.ry = r[4]; s.l2 = r[5]; s.r2 = r[6];
    s.d1 = (uint8_t)(hat[std::min(f & 15, 8)] | (b(g, 4) | b(h, 1)) | b(g, 6) << 1 | b(g, 7) << 2 | b(g, 5) << 3); // Create or touch pad click = select, Options = start
    s.d2 = (uint8_t)(b(g, 2) | b(g, 3) << 1 | b(g, 0) << 2 | b(g, 1) << 3 | b(f, 7) << 4 | b(f, 6) << 5 | b(f, 5) << 6 | b(f, 4) << 7);
    auto acc = [&](int i) { return -113.0f * (s16le(r + 22 + i * 2) - c.acc_bias[i]) / c.acc_per_g[i]; };
    s.sx = ps3_axis(acc(0)); s.sy = ps3_axis(acc(1)); s.sz = ps3_axis(acc(2));
    s.sg = ps3_axis(-(123.0f / 90.0f) * (s16le(r + 18) - c.gyro_bias) / c.gyro_per_dps); sense(r + 16, r + 22, c, s);
    s.motion = true; return true;
}

void pad_tilt(PadState& s, float t) {
    float a = std::clamp(t, -1.0f, 1.0f) * 1.5707963f; s.sx = ps3_axis(113.0f * std::sin(a)); s.sy = ps3_axis(-113.0f * std::cos(a));
}

// ---- devices
struct Dev {
    HANDLE h = INVALID_HANDLE_VALUE; std::wstring path; bool bt = false, ds5 = false; Ds4Calib cal; std::mutex m; PadState st; bool ready = false, dead = false; uint16_t out_len = 0; uint8_t seq = 0; bool lit = false; // ds5: a DualSense; out_len: its output report's length
    uint8_t small = 0, large = 0; HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    WINUSB_INTERFACE_HANDLE usb = nullptr; YawZero yaw; // a PS3 controller
    ~Dev() { if (usb) WinUsb_Free(usb); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); CloseHandle(wake); }
};
static std::mutex lock; static std::vector<std::shared_ptr<Dev>> devs;

static bool transfer(HANDLE h, bool wr, uint8_t* b, DWORD n, DWORD& got, DWORD ms) {
    OVERLAPPED o{}; o.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr); got = 0;
    bool ok = wr ? WriteFile(h, b, n, nullptr, &o) : ReadFile(h, b, n, nullptr, &o);
    if (!ok && GetLastError() == ERROR_IO_PENDING) { if (WaitForSingleObject(o.hEvent, ms) != WAIT_OBJECT_0) CancelIoEx(h, &o); ok = true; }
    if (ok) ok = GetOverlappedResult(h, &o, &got, TRUE);
    CloseHandle(o.hEvent); return ok;
}
static uint32_t crc32(const uint8_t* p, size_t n, uint32_t c) { for (; n--; p++) { c ^= *p; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return c; }
static bool send_rumble(Dev& d, uint8_t small, uint8_t large) {
    uint8_t b[78] = {}; DWORD n, len; uint8_t* p = b;
    if (d.bt) { b[0] = 0x11; b[1] = 0xC0; b[3] = 0x03; p = b + 2; len = 78; } else { b[0] = 0x05; b[1] = 0x03; len = 32; }
    p[4] = small ? 255 : 0; p[5] = large; p[6] = 40; p[7] = 8; p[8] = 0;       // motors, then a dim orange light bar
    if (d.bt) { uint8_t seed = 0xA2; uint32_t c = ~crc32(b, 74, crc32(&seed, 1, ~0u)); memcpy(b + 74, &c, 4); }
    return transfer(d.h, true, b, len, n, 200);
}
// DualSense output: report 0x02 over USB, 0x31 over Bluetooth (with a sequence number, a tag and a CRC). Its motors take the PS3's two as they are: the right one (fine) on or off,
// the left one (strong) by strength, through the compatible vibration, not the haptics. The light bar is dim orange like the PS4 controller's, the first player light is on.
static bool send_ds5(Dev& d, uint8_t small, uint8_t large) {
    uint8_t b[78] = {}; DWORD n, len; uint8_t* p;
    if (d.bt) { b[0] = 0x31; b[1] = (uint8_t)(d.seq++ << 4); b[2] = 0x10; p = b + 3; len = 78; } else { b[0] = 0x02; p = b + 1; len = d.out_len ? d.out_len : 48; }
    p[0] = 0x03;                                     // compatible vibration, motors instead of haptics
    p[1] = 0x04 | 0x10;                              // the light bar and the player lights are set here
    p[2] = small ? 255 : 0; p[3] = large;
    if (!d.lit) { p[38] = 0x02; p[41] = 0x02; }      // once: end the light bar's start-up glow, so that the colour below shows
    p[43] = 0x04;                                    // player light: the middle one, player 1
    p[44] = 40; p[45] = 8; p[46] = 0;
    if (d.bt) { uint8_t seed = 0xA2; uint32_t c = ~crc32(b, 74, crc32(&seed, 1, ~0u)); memcpy(b + 74, &c, 4); }
    const bool ok = transfer(d.h, true, b, len, n, 200); if (ok) d.lit = true; return ok;
}
// ---- PS3 controllers
static bool usb_control(Dev& d, UCHAR type, UCHAR request, USHORT value, uint8_t* b, USHORT n) { WINUSB_SETUP_PACKET p{ type, request, value, 0, n }; ULONG got = 0; return WinUsb_ControlTransfer(d.usb, p, b, n, &got, nullptr); }
static bool start_ds3(Dev& d) { uint8_t b[17], s[4]; usb_control(d, 0xA1, 0x01, 0x03F2, b, 17); /* some want to be asked for this first */ memcpy(s, DS3_START, 4); return usb_control(d, 0x21, 0x09, 0x03F4, s, 4); }
static bool send_ds3(Dev& d, uint8_t small, uint8_t large) { uint8_t b[48]; ds3_output(b, small, large); return usb_control(d, 0x21, 0x09, 0x0201, b, 48); }
static bool read_ds3(Dev& d, uint8_t* b, DWORD& n) { // waits for a report, asking for them again when none come
    for (int i = 0; i < 5; i++) { ULONG got = 0; if (WinUsb_ReadPipe(d.usb, 0x81, b, 64, &got, nullptr)) { n = got; return true; } if (GetLastError() != ERROR_SEM_TIMEOUT) return false; start_ds3(d); } n = 0; return true;
}
static void read_loop(std::shared_ptr<Dev> d) {
    uint8_t b[547]; int silent = 0;
    std::thread([d] { // writes get their own thread so a slow one never delays input
        for (uint8_t s = 1, l = 1;;) { // values that force the first write
            { std::lock_guard g(d->m); if (d->dead) return; if (s == d->small && l == d->large && !(d->usb && (s || l))) goto wait; /* a PS3 controller's motors stop by themselves unless told again */ s = d->small; l = d->large; }
            if (!(d->usb ? send_ds3(*d, s, l) : d->ds5 ? send_ds5(*d, s, l) : send_rumble(*d, s, l))) fprintf(stderr, "%s controller: rumble command failed (error %lu)\n", d->usb ? "PS3" : d->ds5 ? "PS5" : "PS4", GetLastError());
            wait: WaitForSingleObject(d->wake, 1000);
        }
    }).detach();
    if (d->usb) for (;;) {
        DWORD n; if (!read_ds3(*d, b, n)) break; if (n >= 49 && b[0] == 1) d->yaw.add(b[47] << 8 | b[48]);
        PadState s; if (ds3_decode(b, n, d->yaw.known ? d->yaw.zero : (float)(b[47] << 8 | b[48]), s)) { std::lock_guard g(d->m); d->st = s; d->ready = true; }
    }
    else for (GyroSense* const turned = gyro_new();;) {
        DWORD n; if (!transfer(d->h, false, b, d->bt ? sizeof b : 64, n, 1000)) { if (GetLastError() == ERROR_OPERATION_ABORTED && ++silent < 5) continue; break; }
        silent = 0; PadState s; if (d->ds5 ? ds5_decode(b, n, d->cal, s) : ds4_decode(b, n, d->cal, s)) { LARGE_INTEGER t, hz; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&hz); gyro_add(turned, s.w, s.a, (double)t.QuadPart / hz.QuadPart); std::lock_guard g(d->m); d->st = s; d->ready = true; }
    }
    { std::lock_guard g(d->m); d->dead = true; } SetEvent(d->wake);
    std::lock_guard g(lock); devs.erase(std::remove(devs.begin(), devs.end(), d), devs.end());
}
static void scan_ds3() { // those that are set up (ps3pad.cpp)
    HDEVINFO set = SetupDiGetClassDevsW(&PS3_INTERFACE, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (set == INVALID_HANDLE_VALUE) return; SP_DEVICE_INTERFACE_DATA it{ sizeof it };
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &PS3_INTERFACE, i, &it); i++) {
        alignas(8) uint8_t buf[1200]; auto* det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)buf; det->cbSize = sizeof *det; if (!SetupDiGetDeviceInterfaceDetailW(set, &it, det, sizeof buf, nullptr, nullptr)) continue;
        std::wstring path = det->DevicePath; { std::lock_guard g(lock); if (std::any_of(devs.begin(), devs.end(), [&](auto& d) { return d->path == path; })) continue; }
        auto d = std::make_shared<Dev>(); d->path = path; d->h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (d->h == INVALID_HANDLE_VALUE || !WinUsb_Initialize(d->h, &d->usb)) { d->usb = nullptr; continue; } // another program has it
        ULONG ms = 1000; WinUsb_SetPipePolicy(d->usb, 0x81, PIPE_TRANSFER_TIMEOUT, sizeof ms, &ms); if (!start_ds3(*d)) fprintf(stderr, "PS3 controller: does not start (error %lu)\n", GetLastError());
        { std::lock_guard g(lock); devs.push_back(d); } std::thread(read_loop, d).detach();
    }
    SetupDiDestroyDeviceInfoList(set);
}
static void scan() {
    scan_ds3();
    GUID id; HidD_GetHidGuid(&id); HDEVINFO set = SetupDiGetClassDevsW(&id, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA it{ sizeof it };
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &id, i, &it); i++) {
        DWORD n = 0; SetupDiGetDeviceInterfaceDetailW(set, &it, nullptr, 0, &n, nullptr); if (!n) continue;
        std::vector<uint8_t> buf(n); auto* det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)buf.data(); det->cbSize = sizeof *det;
        if (!SetupDiGetDeviceInterfaceDetailW(set, &it, det, n, nullptr, nullptr)) continue;
        std::wstring path = det->DevicePath; { std::lock_guard g(lock); if (std::any_of(devs.begin(), devs.end(), [&](auto& d) { return d->path == path; })) continue; }
        HANDLE q = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); if (q == INVALID_HANDLE_VALUE) continue; // query only: no access to other devices
        HIDD_ATTRIBUTES a{ sizeof a }; const bool got = HidD_GetAttributes(q, &a) && a.VendorID == 0x054C, ds5 = got && (a.ProductID == 0x0CE6 || a.ProductID == 0x0DF2); // DualSense, DualSense Edge
        bool ours = got && (ds5 || a.ProductID == 0x05C4 || a.ProductID == 0x09CC || a.ProductID == 0x0BA0);
        HIDP_CAPS cap{}; PHIDP_PREPARSED_DATA pp; if (ours && HidD_GetPreparsedData(q, &pp)) { HidP_GetCaps(pp, &cap); HidD_FreePreparsedData(pp); }
        CloseHandle(q); if (!ours || cap.UsagePage != 1 || cap.Usage != 5) continue; // game pad collection
        auto d = std::make_shared<Dev>(); d->path = path; d->bt = cap.InputReportByteLength > 64; d->ds5 = ds5; d->out_len = cap.OutputReportByteLength;
        d->h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr); if (d->h == INVALID_HANDLE_VALUE) continue;
        uint8_t f[64] = { (uint8_t)(ds5 || d->bt ? 0x05 : 0x02) }; ULONG fl = ds5 || d->bt ? 41 : 37; // over Bluetooth this request also switches the pad to full reports
        if (HidD_GetFeature(d->h, f, fl)) ds4_parse_calib(f, fl, d->bt && !ds5, d->cal);              // a DualSense's has one layout for both
        { std::lock_guard g(lock); devs.push_back(d); } std::thread(read_loop, d).detach();
    }
    SetupDiDestroyDeviceInfoList(set);
}
void ds4_start() { static std::once_flag o; std::call_once(o, [] { scan(); std::thread([] { for (;;) { Sleep(1000); scan(); } }).detach(); }); }
static std::shared_ptr<Dev> at(int i) { std::lock_guard g(lock); for (auto& d : devs) { std::lock_guard k(d->m); if (d->ready && !i--) return d; } return nullptr; }
int ds4_count() { std::lock_guard g(lock); int n = 0; for (auto& d : devs) { std::lock_guard k(d->m); n += d->ready; } return n; }
bool ds4_get(int i, PadState& s) { auto d = at(i); if (!d) return false; std::lock_guard g(d->m); s = d->st; return true; }
const char* ds4_kind(int i) { auto d = at(i); return d ? (d->usb ? "PS3" : d->ds5 ? "PS5" : "PS4") : nullptr; }
void ds4_rumble(int i, uint8_t small, uint8_t large) { if (auto d = at(i)) { { std::lock_guard g(d->m); d->small = small; d->large = large; } SetEvent(d->wake); } }
