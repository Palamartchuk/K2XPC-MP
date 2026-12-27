// See launcher.h. Drawn with Direct2D and DirectWrite, in a design of K2XPC's own: a dark field with slowly drifting ribbons of
// warm light, the player's own game art (ICON0 and PIC1 from their PS3_GAME folder, read at run time, never shipped) and a row of
// actions for keyboard, mouse or controller. Everything is laid out on a 1280x720 page and scaled to the window.
#include "launcher.h"
#include "launcher_entry.h"
#include "launcher_online.h"
#include "launcher_text.h"
#include "game_build.h"
#include "ps3pad.h"
#include "runtime.h"
#include "updater.h"
#include "iso.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "xinput.lib")

namespace fs = std::filesystem;

namespace {
template <class T> struct Com { T* p = nullptr; Com() = default; Com(const Com&) = delete; Com(Com&& o) noexcept : p(o.p) { o.p = nullptr; }
    Com& operator=(Com&& o) noexcept { if (this != &o) { if (p) p->Release(); p = o.p; o.p = nullptr; } return *this; } ~Com() { if (p) p->Release(); } T* operator->() const { return p; } T** put() { if (p) { p->Release(); p = nullptr; } return &p; } operator T*() const { return p; } };

constexpr char SYSTEM[] = "Windows"; // what opens the .iso
constexpr wchar_t kHowTo[] = L"https://github.com/Palamartchuk/K2XPC-MP#game-files"; // SHOW ME HOW
#include "launcher_data.inc"

// CHOOSE FOLDER: another folder to look in for the game and the updates, kept in k2xpc.cfg. Choosing K2XPC's own folder goes back to it.
bool pick_data_folder(HWND owner) {
    IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return false;
    DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST); d->SetTitle(launcher_say(L"Choose the folder that has your game or its updates").c_str());
    IShellItem* start = nullptr; std::error_code ec; if (fs::is_directory(data_folder, ec) && SUCCEEDED(SHCreateItemFromParsingName(data_folder.c_str(), nullptr, IID_PPV_ARGS(&start)))) { d->SetFolder(start); start->Release(); }
    bool ok = false; IShellItem* r = nullptr; wchar_t* p = nullptr;
    if (SUCCEEDED(d->Show(owner)) && SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
        use_folder(p); save_folder(); ok = true; }
    if (p) CoTaskMemFree(p); if (r) r->Release(); d->Release(); return ok;
}

// The same by dropping it on the window: a folder, the .iso or a packed update in it
bool drop_data(const fs::path& f) {
    std::error_code ec; const std::wstring e = f.extension().wstring(); const bool dir = fs::is_directory(f, ec); bool one = dir; for (const wchar_t* k : { L".iso", L".pkg", L".rar", L".zip", L".7z" }) one |= !_wcsicmp(e.c_str(), k);
    if (!one || !missing_something()) return false; /* once all is there, only CHOOSE FOLDER changes it */ use_folder(dir ? f : f.parent_path()); save_folder(); check(); return true;
}
void open_url(const wchar_t* u) { if (!getenv("KZ_LAUNCHER_SHOTS")) ShellExecuteW(nullptr, L"open", u, nullptr, nullptr, SW_SHOWNORMAL); }

// ---- the page
constexpr float W = 1280, H = 720;
struct Button { std::wstring label; std::function<void()> act; D2D1_RECT_F r{}; bool top = false, ps3 = false; }; // top: UPDATE, beside the clock, and left of it SET UP PS3 CONTROLLER

// UPDATE (updater.h). The launcher looks up the newest release when it opens and when CHECK FOR UPDATES is pressed; downloading and installing it is the player's decision.
Updater updater; std::thread update_thread;
// SET UP PS3 CONTROLLER: there while one is plugged in that Windows cannot read yet (ps3pad.cpp). Looked for every two seconds, away from the window.
std::atomic<int> ps3_left{ 0 }, ps3_result{ -1 }; std::atomic<bool> ps3_busy{ false }, ps3_watch{ false }; std::thread ps3_thread, ps3_setup_thread;
void ps3_look() { ps3_watch = true; ps3_thread = std::thread([] { while (ps3_watch) { const char* e = getenv("KZ_PS3_WAITING"); /* tests */ if (!ps3_busy) ps3_left = e ? atoi(e) : ps3_waiting(); for (int i = 0; i < 20 && ps3_watch; i++) Sleep(100); } }); }
void ps3_start_setup(HWND w) {
    if (ps3_busy || MessageBoxW(w, L"Windows cannot read a PS3 controller by itself. K2XPC can set it up with WinUSB, a driver that is already part of Windows. Nothing is downloaded.\n\nWindows will ask for administrator rights once.\n\n"
        L"- Use the controller with its USB cable. Bluetooth does not work.\n- The setup counts for this USB port. In another port, do it again.\n- Other programs cannot use the controller after this. To undo it, open Device Manager, uninstall \"PLAYSTATION(R)3 Controller\" and plug it in again.\n\nSet it up now?", L"K2XPC - PS3 controller", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return;
    ps3_busy = true; if (ps3_setup_thread.joinable()) ps3_setup_thread.join();
    ps3_setup_thread = std::thread([] { // the same program as administrator, for this and nothing else
        wchar_t exe[1024] = L""; GetModuleFileNameW(nullptr, exe, 1024); SHELLEXECUTEINFOW x{ sizeof x }; x.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC; x.lpVerb = L"runas"; x.lpFile = exe; x.lpParameters = L"--ps3-setup"; x.nShow = SW_HIDE; DWORD r = PS3_FAILED;
        if (!ShellExecuteExW(&x) || !x.hProcess) r = GetLastError() == ERROR_CANCELLED ? (DWORD)-1 : PS3_FAILED; else { WaitForSingleObject(x.hProcess, INFINITE); GetExitCodeProcess(x.hProcess, &r); CloseHandle(x.hProcess); }
        kz_log("PS3 controller: setup ended with %d (userdata/ps3_controller.log)", (int)r); ps3_left = ps3_waiting(); ps3_result = (int)r; ps3_busy = false; });
}
void ps3_tell(HWND w) { // what came of it, once
    const int r = ps3_result.exchange(-1); if (r < 0) return;
    if (r == PS3_READY) MessageBoxW(w, L"The PS3 controller is ready. It works in the game; the launcher itself takes keyboard, mouse and Xbox controllers.", L"K2XPC - PS3 controller", MB_OK | MB_ICONINFORMATION);
    else if (r == PS3_REPLUG) MessageBoxW(w, L"Almost done: unplug the PS3 controller and plug it in again, in the same USB port.", L"K2XPC - PS3 controller", MB_OK | MB_ICONINFORMATION);
    else if (r == PS3_NONE) MessageBoxW(w, L"No PS3 controller was found. Plug it in with its USB cable and try again.", L"K2XPC - PS3 controller", MB_OK | MB_ICONWARNING);
    else MessageBoxW(w, L"The PS3 controller could not be set up. userdata\\ps3_controller.log says why.", L"K2XPC - PS3 controller", MB_OK | MB_ICONERROR);
}
void look_for_update(bool asked = false) { if (const char* e = getenv("KZ_NO_UPDATE"); !asked && ((e && *e == '1') || !look_up)) return; updater.state = UpdateState::checking; if (update_thread.joinable()) update_thread.join(); update_thread = std::thread([] { updater.look(root); }); }
void start_update() { if (updater.busy()) return; if (update_thread.joinable()) update_thread.join(); updater.state = UpdateState::downloading; update_thread = std::thread([] { updater.install(root); }); }

struct Ui {
    HWND hwnd = nullptr; Com<ID2D1Factory> d2d; Com<ID2D1RenderTarget> rt; Com<ID2D1HwndRenderTarget> hrt; Com<IWICBitmap> offscreen; Com<IDWriteFactory> dw; Com<IWICImagingFactory> wic; // offscreen: KZ_LAUNCHER_SHOTS, for tests
    Com<IDWriteTextFormat> f_brand, f_sub, f_title, f_label, f_value, f_button, f_small, f_clock;
    Com<ID2D1Bitmap> icon, pic; fs::path art_from;
    std::vector<Button> buttons; int focus = 0; float scale = 1, ox = 0, oy = 0; double t0 = 0; bool quit = false, updated = false, asked = false, tools = false; /* TOOLS is open: what is seldom needed */ LaunchChoice choice;
    // What costs is drawn once and kept: the field, and the page with its texts, on layers of the window's size. A frame is then the field, the ribbons (one small picture), the chosen button's light and
    // the page. The page is drawn again when what it says changes (page_key), and once a second. Before (1.0.4) everything was drawn at every refresh of the monitor: 24 shapes and each text four times (GitHub issues 51 and 53).
    Com<ID2D1BitmapRenderTarget> field, page_layer; Com<ID2D1Bitmap> ribbon_picture; bool by_pad = false; LPARAM mouse_last = -1; /* a controller was used last: its buttons are named */ std::wstring drawn_key; double drawn_at = -9, painted = -9; bool active = true, shown = true;
    float ends = 536; double cost = 0, cost_ribbons = 0, cost_wait = 0; int cost_n = 0, page_n = 0; // KZ_LAUNCHER_COST
    static double now() { static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return (double)q.QuadPart; }(); LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart / f; }
    void drop_layers() { field = {}; page_layer = {}; ribbon_picture = {}; drawn_key.clear(); }
    WORD pad_last = 0; float stick_last = 0; double pad_look[4]{}; std::wstring own_version = wide(updater_own_version()) + (kFork ? L"  \x00B7  based on K2XPC 1.1.2 by dodoflump" : L"");

    void font(Com<IDWriteTextFormat>& f, const wchar_t* family, float size, DWRITE_FONT_WEIGHT w, DWRITE_TEXT_ALIGNMENT a = DWRITE_TEXT_ALIGNMENT_LEADING) {
        dw->CreateTextFormat(family, nullptr, w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put()); f->SetTextAlignment(a); f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }
    void init_fonts() {
        font(f_brand, L"Bahnschrift", 36, DWRITE_FONT_WEIGHT_BOLD); font(f_sub, L"Bahnschrift", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_title, L"Bahnschrift", 32, DWRITE_FONT_WEIGHT_SEMI_BOLD); font(f_label, L"Bahnschrift", 14.5f, DWRITE_FONT_WEIGHT_BOLD);
        font(f_value, L"Segoe UI", 17, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_button, L"Bahnschrift", 17.5f, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER); font(f_small, L"Segoe UI", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_clock, L"Bahnschrift", 26, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    Com<ID2D1Bitmap> image(const fs::path& p) {
        Com<ID2D1Bitmap> out; Com<IWICBitmapDecoder> dec; Com<IWICBitmapFrameDecode> fr; Com<IWICFormatConverter> cv;
        if (FAILED(wic->CreateDecoderFromFilename(p.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, dec.put())) || FAILED(dec->GetFrame(0, fr.put())) || FAILED(wic->CreateFormatConverter(cv.put()))) return out;
        if (FAILED(cv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return out;
        rt->CreateBitmapFromWicBitmap(cv, nullptr, out.put()); return out;
    }
    D2D1_COLOR_F rgb(uint32_t c, float a = 1) { return D2D1::ColorF(((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, a); }
    // Every text stands on its own dark shadow, so that nothing that moves behind it can swallow it
    void text(const std::wstring& s, IDWriteTextFormat* f, D2D1_RECT_F r, uint32_t c, float a = 1) {
        Com<ID2D1SolidColorBrush> b, d; rt->CreateSolidColorBrush(rgb(c, a), b.put()); rt->CreateSolidColorBrush(rgb(0x000000, 0.55f * a), d.put());
        for (const auto [dx, dy] : { std::pair{ 0.f, 1.5f }, std::pair{ 1.2f, 1.2f }, std::pair{ -1.f, .8f } }) rt->DrawText(s.c_str(), (UINT32)s.size(), f, { r.left + dx, r.top + dy, r.right + dx, r.bottom + dy }, d, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        rt->DrawText(s.c_str(), (UINT32)s.size(), f, r, b, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    D2D1_SIZE_F measure(const std::wstring& s, IDWriteTextFormat* f, float width) { Com<IDWriteTextLayout> l; DWRITE_TEXT_METRICS m{}; if (SUCCEEDED(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, width, 1000, l.put()))) l->GetMetrics(&m); return { m.widthIncludingTrailingWhitespace, m.height }; }
    std::wstring fit(const std::wstring& s, IDWriteTextFormat* f, float width) { // one line: a long path loses its middle, its beginning and its end say more
        if (measure(s, f, 5000).width <= width) return s; for (size_t cut = 1; cut + 8 < s.size(); cut++) { const size_t keep = s.size() - cut, head = keep * 2 / 5; const std::wstring t = s.substr(0, head) + L"\x2026" + s.substr(s.size() - (keep - head)); if (measure(t, f, 5000).width <= width) return t; } return s;
    }
    void panel(D2D1_RECT_F r) { fill(r, 0x090B10, 0.88f, 10); Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(rgb(0xFFFFFF, 0.13f), b.put()); rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 10, 10), b, 1); }
    void fill(D2D1_RECT_F r, uint32_t c, float a, float radius = 0) { Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(rgb(c, a), b.put()); if (radius > 0) rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), b); else rt->FillRectangle(r, b); }
    // What the ONLINE pages put on the panel beside their texts: 0, 1: a key of the drawn keyboard, the chosen one; 2: a line being typed; 3, 4: an entry of a list, the chosen one
    void cell(const std::wstring& t, D2D1_RECT_F r, int look) {
        fill(r, look == 1 || look == 4 ? 0xFF6A2B : look == 2 ? 0x000000 : 0xFFFFFF, look == 1 ? 0.45f : look == 4 ? 0.30f : look == 2 ? 0.45f : look == 3 ? 0.05f : 0.10f, 6); if (look == 1 || look == 4) { Com<ID2D1SolidColorBrush> e; rt->CreateSolidColorBrush(rgb(0xFFA36B, 0.95f), e.put()); rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 6, 6), e, 1.5f); }
        const float mid = (r.top + r.bottom) / 2; if (look < 2) text(t, f_button, { r.left, mid - 12, r.right, r.bottom }, 0xFFFFFF); else text(look == 2 ? t : fit(t, f_value, r.right - r.left - 24), f_value, { r.left + 12, mid - 12, r.right - 6, r.bottom }, 0xF4F0EB);
    }
    void line(D2D1_POINT_2F a, D2D1_POINT_2F b, uint32_t c, float al, float w = 1) { Com<ID2D1SolidColorBrush> br; rt->CreateSolidColorBrush(rgb(c, al), br.put()); rt->DrawLine(a, b, br, w); }

    // Ribbons of light: bands between two moving curves with soft edges, in a warm colour that fades at both ends. They are worked out here, column by column, into a picture of a quarter of the page's
    // resolution, which the graphics card stretches (that softens them further): a fraction of a millisecond, whatever the graphics card or its driver. The transparency is in the picture, not in a gradient brush:
    // on a player's PC (issue 25) that of gradients did nothing, and the ribbons were solid orange over the texts.
    void ribbons(double t) {
        struct R { float y, amp, k, speed, phase, thick; uint32_t c; float a; };
        static const R rs[] = { { 462, 58, 0.0035f, 0.06f, 3.1f, 64, 0xC2361E, 0.20f }, { 488, 46, 0.0046f, 0.11f, 0.0f, 38, 0xFF6A2B, 0.26f }, { 520, 34, 0.0061f, -0.08f, 1.7f, 22, 0xFF9A4A, 0.24f }, { 545, 22, 0.0080f, 0.14f, 4.4f, 10, 0xFFD2A0, 0.24f } };
        constexpr int PW = 320, PH = 88; constexpr float TOP = 352, STEP = 4, SOFT = 24; static float px[PH][PW][4]; static uint32_t out[PH][PW]; memset(px, 0, sizeof px); // rows 352 to 704 of the page, premultiplied
        const D2D1_COLOR_F f = rgb(0x120D10); constexpr int FINE = 64; static float cover[PW][FINE + 1]; // how much a ribbon covers, by the column and by how far inside its edge: the same in every frame
        static const bool ready = [] { for (int x = 0; x < PW; x++) for (int k = 0; k <= FINE; k++) cover[x][k] = 1 - powf(1 - 0.8f * (1 - std::abs((x + .5f) * STEP / W * 2 - 1)), 6.f * k / FINE); return true; }(); (void)ready;
        for (const R& r : rs) { const D2D1_COLOR_F q = rgb(r.c); for (int x = 0; x < PW; x++) {
            const float X = (x + .5f) * STEP, top = r.y + r.amp * sinf(r.k * X + (float)(t * r.speed * 6.283) + r.phase) + 10 * sinf(0.013f * X - (float)t * 0.3f + r.phase), bot = top + r.thick * (0.55f + 0.45f * sinf(0.004f * X + (float)t * 0.21f + r.phase * 2));
            const int y0 = std::max(0, (int)((top - SOFT - TOP) / STEP)), y1 = std::min(PH - 1, (int)((bot + SOFT - TOP) / STEP) + 1);
            for (int y = y0; y <= y1; y++) { const float Y = TOP + (y + .5f) * STEP, in = std::min(Y - top, bot - Y), e = std::clamp(1 + in / SOFT, 0.f, 1.f); if (e <= 0) continue; // 1 inside the band, down to 0 at 24 lines outside it
                const float m = r.a * e, a = cover[x][(int)(e * FINE + .5f)], b = 1 - a; float* d = px[y][x];
                d[0] = (f.b + (q.b - f.b) * m) * a + d[0] * b; d[1] = (f.g + (q.g - f.g) * m) * a + d[1] * b; d[2] = (f.r + (q.r - f.r) * m) * a + d[2] * b; d[3] = a + d[3] * b; } } }
        for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) { const float* d = px[y][x]; out[y][x] = (uint32_t)(int)(d[0] * 255 + .5f) | (uint32_t)(int)(d[1] * 255 + .5f) << 8 | (uint32_t)(int)(d[2] * 255 + .5f) << 16 | (uint32_t)(int)(d[3] * 255 + .5f) << 24; }
        if (!ribbon_picture || FAILED(ribbon_picture->CopyFromMemory(nullptr, out, PW * 4))) { ribbon_picture = {}; rt->CreateBitmap(D2D1::SizeU(PW, PH), out, PW * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), ribbon_picture.put()); }
        if (ribbon_picture) rt->DrawBitmap(ribbon_picture, { 0, TOP, W, TOP + PH * STEP }, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    static std::wstring packed_say(const Info& i) { // the update is there, but as it was downloaded
        return i.hint.empty() ? L"" : i.hint_is == 2 ? wide("\"" + i.hint + "\" is still packed. Unpack it here.") : wide("\"" + shorter(i.hint) + "\" is an update that is still packed. In RPCS3 press File, Install Packages, then copy its folder dev_hdd0\\game\\" + i.sfo.title_id + " here."); }
    static std::string shorter(const std::string& s) { return s.size() <= 34 ? s : s.substr(0, 22) + "\xE2\x80\xA6" + s.substr(s.size() - 11); }
    std::wstring status_line(const Info& i, uint32_t& color) {
        constexpr uint32_t BAD = 0xFF9484; color = 0xFFD56A;
        switch (i.status) {
        case Status::checking: return L"Checking\x2026";
        case Status::combining: return L"Putting update 1.29 and 1.28's data together\x2026";
        case Status::no_place: color = BAD; return wide(i.detail);
        case Status::no_folder: case Status::no_game: if (!i.hint.empty()) return i.hint_is == 3 ? wide("\"" + i.hint + "\" has what belongs in a folder PS3_GAME. Rename it to PS3_GAME.") : wide("\"" + i.hint + "\" is still packed. Unpack it here.");
            return i.have_update ? L"The updates are there. The game is missing: put the disc, as a decrypted .iso or a folder, into the DATA FOLDER, or press CHOOSE FOLDER to show where it is." : L"Put your Killzone 2 into the DATA FOLDER: the disc, as a decrypted .iso or a folder, and updates 1.28 and 1.29. Or press CHOOSE FOLDER to show where they are.";
        case Status::iso_problem: case Status::bad_archive: color = BAD; return wide(i.detail);
        case Status::other_disc: color = 0xFF9484; return L"This disc is " + wide(i.sfo.title_id) + (i.detail == "other" ? L", and its update holds other game code than K2XPC is made for. Use the European (BCES00081), USA (BCUS98116) or Asian disc (BCAS20066)."
            : L", which K2XPC does not know. It works if the disc's own update 1.29 is the same game code: put that update with its decrypted EBOOT.elf, and update 1.28's data, in the DATA FOLDER, then SCAN AGAIN.");
        case Status::no_update: if (const std::wstring h = packed_say(i); !h.empty()) return h;
            return !i.detail.empty() ? L"The game is there, but not update 1.29: " + wide(i.detail) + L". Extract update 1.29 again into an empty folder of its own, with its decrypted EBOOT.elf in USRDIR." : L"The game is there. Now update 1.29, extracted and with its EBOOT decrypted. SHOW ME HOW has the steps.";
        case Status::no_eboot: return L"Update 1.29 is there, but without a program: USRDIR has neither EBOOT.BIN nor EBOOT.elf. Extract the update again.";
        case Status::no_update_data: if (const std::wstring h = packed_say(i); !h.empty()) return h; color = i.detail.empty() ? 0xFFD56A : BAD;
            return !i.detail.empty() ? L"Putting 1.29 and 1.28 together failed: " + wide(i.detail) : L"Almost: update 1.28 is needed too, because 1.29 has only the program. Extract it into the DATA FOLDER.";
        case Status::encrypted: return L"The update's EBOOT.BIN is still encrypted. In RPCS3 press Utilities, Decrypt PS3 Binaries and choose it: EBOOT.elf appears beside it.";
        case Status::not_elf: color = 0xFF9484; return L"EBOOT.elf is not a PS3 executable.";
        case Status::other_copy: color = 0xFF9484; return L"This EBOOT is not that of update 1.29. K2XPC needs the decrypted EBOOT of update 1.29 (Europe, USA or Asia).";
        case Status::needs_build: color = 0x8FE6A4; return L"Everything is there. Press BUILD GAME CODE.";
        case Status::building: color = 0x8FE6A4; return L"Everything is there.";
        case Status::build_failed: color = BAD; return L"Building the game code failed.";
        case Status::needs_shaders: return L"Press PREPARE SHADERS, then you can play.";
        case Status::ready: color = 0x8FE6A4; return L"Ready to play \x2713";
        }
        return {};
    }

    void rebuild_buttons(Status s) {
        if (updater.busy()) { buttons.clear(); if (updater.state == UpdateState::downloading) buttons.push_back({ L"CANCEL", [] { updater.cancel = true; } }); focus = 0; return; } // nothing else while files are being replaced
        const std::wstring keep = focus >= 0 && focus < (int)buttons.size() ? buttons[focus].label : L""; buttons.clear();
        auto add = [&](const std::wstring& l, std::function<void()> f) { buttons.push_back({ l, std::move(f) }); };
        if (const int at = online::buttons(add, keep); at != -1) { focus = at; return; } // -2: none of them, a key of the drawn keyboard is chosen
        auto threads = [&] { const size_t at = buttons.size(); add(threads_label(), [this, at] { next_threads(); save_folder(); if (at < buttons.size()) buttons[at].label = threads_label(); }); };
        auto bye = [this] { quit = true; }; auto open_data = [] { ensure_data_folder(); ShellExecuteW(nullptr, L"open", data_folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL); };
        auto rescan = [] { check(); }; auto choose = [&] { add(L"CHOOSE FOLDER", [this] { if (pick_data_folder(hwnd)) check(); }); }; auto data_buttons = [&] { add(L"OPEN DATA FOLDER", open_data); choose(); add(L"SHOW ME HOW", [] { open_url(kHowTo); }); add(L"SCAN AGAIN", rescan); };
        auto more = [&] { add(L"TOOLS", [this, s] { tools = true; rebuild_buttons(s); }); }; auto close = [&] { add(L"BACK", [this] { back(); }); }; if (s != Status::ready && s != Status::needs_build && s != Status::needs_shaders) tools = false;
        switch (s) {
        case Status::ready:
            if (tools) { add(L"OPEN DATA FOLDER", open_data); choose(); add(L"REBUILD", [this] { tools = false; start_build(); }); add(L"CLEAR SHADER CACHE", [this] { tools = false; game_shaders_clear(root / "game", root / "userdata/gpu"); std::lock_guard g(info_lock); info.status = Status::needs_shaders; }); close(); break; }
            add(L"PLAY", [this] { std::lock_guard g(info_lock); choice = ready_choice(); quit = true; }); add(L"SAVES", [] { fs::create_directories(root / "userdata"); ShellExecuteW(nullptr, L"open", (root / "userdata").c_str(), nullptr, nullptr, SW_SHOWNORMAL); }); more(); add(L"QUIT", bye); break;
        case Status::needs_build: case Status::needs_shaders:
            if (tools) { threads(); add(L"OPEN DATA FOLDER", open_data); choose(); close(); break; }
            if (s == Status::needs_build) add(L"BUILD GAME CODE", [this] { start_build(); }); else add(L"PREPARE SHADERS", [this] { start_build(true); }); more(); add(L"QUIT", bye); break;
        case Status::build_failed: add(L"TRY AGAIN", [this] { start_build(); }); threads(); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"QUIT", bye); break;
        case Status::building: add(L"CANCEL", [] { if (build) build->cancel = true; }); break;
        case Status::no_place: add(L"QUIT", bye); break;
        case Status::checking: case Status::combining: add(L"QUIT", bye); break;
        default: data_buttons(); add(L"QUIT", bye); break;
        }
        if (const UpdateState u = updater.state; s != Status::building) { // beside the clock: UPDATE TO .. when there is one, else CHECK FOR UPDATES
            if (u == UpdateState::available || u == UpdateState::failed) buttons.push_back({ u == UpdateState::failed ? L"TRY THE UPDATE AGAIN" : L"UPDATE TO " + wide(updater.version), [] { start_update(); } });
            else buttons.push_back({ u == UpdateState::checking ? L"CHECKING\x2026" : L"CHECK FOR UPDATES", [this] { if (updater.state != UpdateState::checking) { asked = true; look_for_update(true); } } });
            buttons.back().top = true;
            if (ps3_left > 0) { buttons.push_back({ ps3_busy ? L"SETTING UP\x2026" : L"SET UP PS3 CONTROLLER", [this] { ps3_start_setup(hwnd); } }); buttons.back().top = buttons.back().ps3 = true; } }
        if (kFork) std::erase_if(buttons, [](const Button& b) { return b.top && !b.ps3; }); // no CHECK FOR UPDATES
        if (s == Status::ready && !tools) { buttons[0].act = online::play; size_t at = 1; online::main_buttons([&](const std::wstring& l, std::function<void()> f) { buttons.insert(buttons.begin() + at++, { l, std::move(f) }); }); }
        focus = s == Status::building || s == Status::combining || s == Status::checking ? -1 : 0; (void)keep; // a new state: its main action first. While it works none, so that ENTER or the space bar does not end it
    }
    void online_attach() {
        online::attach({ hwnd, [this](const wchar_t* choose) { Status s; { std::lock_guard g(info_lock); s = info.status; } rebuild_buttons(s); for (size_t k = 0; k < buttons.size(); k++) if (buttons[k].label == choose) focus = (int)k; },
            [this] { std::lock_guard g(info_lock); choice = ready_choice(); quit = true; }, [] { save_folder(); }, [] { std::lock_guard g(info_lock); return info.status == Status::ready; } });
    }
    void back() { // ESC: while it builds it only goes to CANCEL
        Status s; { std::lock_guard g(info_lock); s = info.status; } if (online::back()) return; if (tools) { tools = false; rebuild_buttons(s); for (size_t k = 0; k < buttons.size(); k++) if (buttons[k].label == L"TOOLS") focus = (int)k; } else if (s == Status::building) focus = 0; else quit = true; }
    void start_build(bool shaders_only = false) {
        Info i; { std::lock_guard g(info_lock); i = info; } if (i.eboot.empty() || (build && build->stage != BuildStage::done && build->stage != BuildStage::failed && build->stage != BuildStage::cancelled && build->stage != BuildStage::idle)) return;
        if (build_thread.joinable()) build_thread.join();
        build = std::make_unique<GameBuild>(); build->root = root; build->eboot = i.eboot; build->disc = i.folder; build->out = root / "game"; build->gpu = root / "userdata/gpu"; build->shaders_only = shaders_only; build->jobs = build_threads; std::copy(std::begin(i.dlc.file), std::end(i.dlc.file), build->dlc); std::error_code ec; fs::create_directories(build->out, ec);
        build_started = GetTickCount64(); { std::lock_guard g(info_lock); info.status = Status::building; }
        build_thread = std::thread([b = build.get()] {
            bool ok = false; try { ok = game_build_run(*b); } catch (const std::exception& e) { { std::lock_guard g(b->lock); b->error = std::string("a folder or file could not be made or read (") + e.what() + ")"; } if (b->stage != BuildStage::cancelled) b->stage = BuildStage::failed; kz_log("game build: %s", b->message().c_str()); } std::lock_guard g(info_lock);
            if (ok) info.status = Status::ready; else { info.status = b->stage == BuildStage::cancelled ? (b->shaders_only ? Status::needs_shaders : Status::needs_build) : Status::build_failed; info.detail = b->stage == BuildStage::cancelled ? "" : b->message(); }
        });
    }
    // Every tick, drawn or not (the window may be minimised): new states and their buttons, and the end of an update
    void follow() {
        Status bs; { std::lock_guard g(info_lock); bs = info.status; }
        static Status last = (Status)-1; static UpdateState ulast = UpdateState::idle; static int plast = 0; const int ps = ps3_busy ? -1 : ps3_left > 0; const UpdateState us = updater.state; if (bs != last || us != ulast || ps != plast) { const int at = focus; const bool same = bs == last && !updater.busy() && ulast < UpdateState::downloading; rebuild_buttons(bs); if (same && at < (int)buttons.size()) focus = at; last = bs; ulast = us; plast = ps; }
        if (offscreen == nullptr) ps3_tell(hwnd);
        online::follow();
        if (us == UpdateState::done) { updated = true; quit = true; }
    }
    // Everything the page shows that can change: another key, another page
    std::wstring page_key() {
        std::wstring k; auto add = [&](auto v) { k += std::to_wstring((long long)v); k += L' '; }; RECT cr; GetClientRect(hwnd, &cr); SYSTEMTIME st; GetLocalTime(&st);
        add(cr.right); add(cr.bottom); add(st.wMinute); add(focus); add(by_pad); add(tools); add((int)updater.state.load()); add(asked); if (updater.busy()) add((uint64_t)updater.got / 500000); if (build) { add((int)build->stage.load()); add(build->done.load()); add(build->total.load()); }
        k += online::key_of_page(); for (auto& b : buttons) k += b.label + L'|'; std::lock_guard g(info_lock); add((int)info.status); if (info.status == Status::building) add((GetTickCount64() - build_started) / 1000); k += info.folder.wstring() + L'|' + info.iso.wstring() + L'|' + info.update.wstring() + L'|' + info.data.wstring() + L'|' + data_folder.wstring() + L'|' + wide(info.detail) + wide(info.note) + wide(info.hint); return k;
    }
    bool changed() { return page_key() != drawn_key; }
    Com<ID2D1BitmapRenderTarget> layer() { Com<ID2D1BitmapRenderTarget> l; rt->CreateCompatibleRenderTarget(l.put()); if (l) l->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); return l; }
    // Draws with everything this struct has into a layer instead of the window
    template <class F> void into(Com<ID2D1BitmapRenderTarget>& l, F&& f) { Com<ID2D1RenderTarget> window = std::move(rt); rt = {}; l->QueryInterface(rt.put()); rt->BeginDraw(); rt->SetTransform(D2D1::Matrix3x2F::Identity()); f(); rt->SetTransform(D2D1::Matrix3x2F::Identity()); rt->EndDraw(); rt = std::move(window); }
    void stamp(Com<ID2D1BitmapRenderTarget>& l) { Com<ID2D1Bitmap> b; l->GetBitmap(b.put()); if (!b) return; const D2D1_SIZE_F z = b->GetSize(); rt->DrawBitmap(b, { 0, 0, z.width, z.height }, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); }
    void draw() {
        const double from = now(), t = GetTickCount64() / 1000.0 - t0; Info i; { std::lock_guard g(info_lock); i = info; }
        if (i.ps3_game != art_from) { drop_layers(); art_from = i.ps3_game; icon = {}; pic = {}; if (!i.ps3_game.empty()) { icon = image(i.ps3_game / "ICON0.PNG"); pic = image(i.ps3_game / "PIC1.PNG"); } }
        RECT cr; GetClientRect(hwnd, &cr); const D2D1_SIZE_F sz = rt->GetSize(); scale = std::min(sz.width / W, sz.height / H); ox = (sz.width - W * scale) / 2; oy = (sz.height - H * scale) / 2;
        const D2D1_MATRIX_3X2_F at = D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(ox, oy);
        if (!field) { field = layer(); if (field) into(field, [&] { // the player's background art, very dim, over a dark gradient
            rt->Clear(rgb(0x07080B)); rt->SetTransform(at); D2D1_GRADIENT_STOP st[2] = { { 0, rgb(0x0A0C11) }, { 1, rgb(0x1A0E0F) } }; Com<ID2D1GradientStopCollection> sc; rt->CreateGradientStopCollection(st, 2, sc.put()); Com<ID2D1LinearGradientBrush> b;
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, 0 }, { 0, H }), sc, b.put()); rt->FillRectangle({ 0, 0, W, H }, b);
            if (pic) rt->DrawBitmap(pic, { 0, 0, W, H }, 0.12f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR); }); }
        if (std::wstring key = page_key(); key != drawn_key || !page_layer || now() - drawn_at > 1) { if (!page_layer) page_layer = layer(); for (int again = 0; page_layer && again < 2; again++) { const float before = ends; into(page_layer, [&] { rt->Clear(D2D1::ColorF(0, 0.f)); rt->SetTransform(at); page_texts(i); }); if (ends == before) break; } drawn_key = std::move(key); drawn_at = now(); page_n++; }
        rt->BeginDraw(); rt->SetTransform(D2D1::Matrix3x2F::Identity()); rt->Clear(rgb(0x07080B)); if (field) stamp(field);
        rt->SetTransform(at); { const double r = now(); ribbons(t); cost_ribbons += now() - r; }
        if (focus >= 0 && focus < (int)buttons.size()) { const D2D1_RECT_F& r = buttons[focus].r; fill(r, 0x12151C, 0.94f, 7); fill(r, 0xFF6A2B, 0.42f + 0.10f * (0.5f + 0.5f * sinf((float)t * 3.2f)), 7); } // the chosen button's light moves; its frame and label are on the page
        rt->SetTransform(D2D1::Matrix3x2F::Identity()); if (page_layer) stamp(page_layer);
        const double e = now(); const HRESULT ended = rt->EndDraw(); cost_wait += now() - e;
        if (ended == D2DERR_RECREATE_TARGET) { drop_layers(); icon = {}; pic = {}; art_from.clear(); if (!make_target()) quit = true; }
        painted = now(); cost += painted - from; cost_n++;
    }
    void page_texts(const Info& i) {
        const UpdateState us = updater.state;
        // the brand and the clock
        text(kFork ? L"K2XPC-MP" : L"K2XPC", f_brand, { 64, 28, 400, 76 }, 0xFFFFFF); text(launcher_say(L"RUNS YOUR OWN COPY ON THIS PC"), f_sub, { 66, 76, 600, 98 }, 0xD9D0C7);
        if (!own_version.empty()) { uint32_t vc = 0xD9D0C7; std::wstring v = L"version " + own_version; if (us == UpdateState::newest) { v += L"  \x2713 up to date"; vc = 0x8FE6A4; } else if (us == UpdateState::unknown && asked) { v += L"  \x00B7  GitHub could not be reached"; vc = 0xFFD56A; } text(v, f_sub, { kFork ? 252.f : 186.f, 45, 800, 68 }, vc); }
        SYSTEMTIME st; GetLocalTime(&st); wchar_t clk[16]; swprintf(clk, 16, L"%02d:%02d", st.wHour, st.wMinute); text(clk, f_clock, { W - 200, 44, W - 64, 84 }, 0xFFFFFF);
        line({ 64, 112 }, { W - 64, 112 }, 0xFFFFFF, 0.22f);
        // the game: art and name, from the player's files
        const D2D1_RECT_F art{ 64, 134, 64 + 432, 134 + 238 };
        panel({ art.left - 1, art.top - 1, art.right + 1, i.sfo.title_id.empty() ? 454.f : 482.f });
        if (icon) rt->DrawBitmap(icon, art, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR); else { fill(art, 0x000000, 0.35f, 6); text(launcher_say(L"Your game's art appears here"), f_small, { art.left + 20, art.top + 106, art.right, art.bottom }, 0xD0C9C2); }
        const std::wstring title = i.sfo.title.empty() ? launcher_say(L"No game found") : wide(i.sfo.title); text(title, f_title, { art.left + 20, 392, art.right - 10, 440 }, 0xFFFFFF);
        if (!i.sfo.title_id.empty()) text(wide(i.sfo.title_id) + L"   \x00B7   version " + wide(i.have_update ? std::string(kGameRequired.app_ver) : !i.update_sfo.app_ver.empty() ? i.update_sfo.app_ver : i.sfo.app_ver.empty() ? i.sfo.version : i.sfo.app_ver), f_sub, { art.left + 21, 442, art.right - 10, 466 }, 0xE3DAD1);
        // what was found and what is still required, on a panel of its own
        const D2D1_RECT_F box{ 520, 133, W - 64, 536 }; panel({ box.left, box.top, box.right, std::min(ends, box.bottom) }); // as high as its texts need (found by drawing them: when it was another height, draw() has the page drawn once more)
        float y = box.top + 18; const float lx = box.left + 24, vx = lx + 134, rx = box.right - 22;
        auto row = [&](const wchar_t* label, const std::wstring& v, uint32_t c = 0xF4F0EB, bool one_line = false) { const std::wstring t = one_line ? fit(v, f_value, rx - vx) : v; const float h = std::max(measure(t, f_value, rx - vx).height, 22.f); text(label, f_label, { lx, y + 3, vx - 8, y + 24 }, 0xFFB98A); text(t, f_value, { vx, y, rx, y + h + 2 }, c); y += h + 11; };
        if (online::open()) online::texts([&](const wchar_t* label, const std::wstring& v, uint32_t c) { const std::wstring l = label; row(launcher_say(L"@" + l).c_str(), l == L"RULES" || l == L"RUN BY" || l == L"SERVER NAME" ? v : launcher_say(v), c); } /* what others wrote stays as it is */, [&](const std::wstring& en, uint32_t c) { const std::wstring t = launcher_say(en); const float h = measure(t, f_small, rx - lx).height; text(t, f_small, { lx, y, rx, y + h + 2 }, c); y += h + 7; }, [&](const std::wstring& t, float x0, float y0, float x1, float y1, int look) { cell(look == 2 ? t : launcher_say(t), { x0, y0, x1, y1 }, look); }, y);
        else {
        const online::Row say_row = [&](const wchar_t* label, const std::wstring& v, uint32_t c) { row(launcher_say(std::wstring(L"@") + label).c_str(), launcher_say(v), c); };
        auto path_row = [&](const wchar_t* label, const std::wstring& v, uint32_t c) { row(launcher_say(std::wstring(L"@") + label).c_str(), v, c, true); }; // a path is not looked up
        auto where = [&](const fs::path& p) { if (p.empty()) return L"\x2717  " + launcher_say(L"not found"); std::error_code ec; for (const fs::path& d : { data_folder, default_data_folder() }) { fs::path r = p.lexically_relative(d); if (r.empty() || *r.begin() == L"..") continue; if (r == L".") return L"\x2713  " + launcher_say(L"right in the DATA FOLDER"); return L"\x2713  " + (d == data_folder ? r : fs::path(kDataFolderName) / r).make_preferred().wstring(); } return L"\x2713  " + fs::path(p).make_preferred().wstring(); };
        const bool have_data = !i.data.empty() || (!i.update.empty() && update_has_data(i.update)), have_update = i.have_update; constexpr uint32_t WHITE = 0xF4F0EB, WARN = 0xFFD56A;
        const GameVersion* gv = game_version(i.sfo.title_id); const bool details = i.status != Status::no_place && (i.status != Status::ready || tools); // who only wants to play does not read where the files are
        if (details) path_row(L"DATA FOLDER", fs::path(data_folder).make_preferred().wstring(), WHITE);
        if (details && i.status != Status::checking) { path_row(L"GAME", i.status == Status::iso_problem ? L"\x2717  " + i.iso.filename().wstring() : i.status == Status::bad_archive ? L"\x2717" + where(i.iso.empty() ? i.folder : i.iso).substr(1) : where(i.ps3_game.empty() ? fs::path() : i.iso.empty() ? i.folder : i.iso), i.ps3_game.empty() || i.status == Status::bad_archive ? WARN : WHITE);
            if (i.status != Status::other_disc) { path_row(L"UPDATE 1.29", where(have_update ? i.update : fs::path()), have_update ? WHITE : WARN); path_row(L"UPDATE 1.28", have_data ? where(!i.data.empty() ? i.data : i.update) : where({}), have_data ? WHITE : WARN); } }
        if (details && i.status != Status::checking) { const std::string have = dlc_list(i.dlc, 0), locked = dlc_list(i.dlc, 1), odd = dlc_list(i.dlc, 2); std::wstring t; auto add = [&](const std::string& l, const wchar_t* mark, const wchar_t* tail) { if (!l.empty()) t += (t.empty() ? L"" : L"\n") + std::wstring(mark) + (l.size() > 1 ? L"  map packs " : L"  map pack ") + wide(l) + tail; };
            add(have, L"\x2713", L""); add(locked, L"\x2717", L" still encrypted, not used (K2XPC does not decrypt)"); add(odd, L"\x2717", L" damaged, not used"); if (!t.empty()) row(L"DLC", t, locked.empty() && odd.empty() ? WHITE : WARN); }
        if (!i.note.empty()) row(L"NOTE", wide(i.note), WHITE);
        if (!gv && !i.eboot.empty()) row(L"NOTE", L"K2XPC was not tested with " + wide(i.sfo.title_id) + L", but its update 1.29 is the same game code. Please report anything that looks wrong.", WARN);
        if (gv && !gv->tested) row(L"NOTE", std::wstring(L"The ") + gv->region + L" version is the same game, but less tested than the European one. Please report anything that looks wrong.", WARN); // the European copy is what K2XPC was played through on
        uint32_t sc; const std::wstring sl = status_line(i, sc); say_row(sc == 0xFFD56A && i.status > Status::combining ? L"NEXT" : L"STATUS", sl, sc);
        if (i.status != Status::no_place && !tools) online::main_texts(say_row, i.status == Status::ready ? 2 : i.status >= Status::needs_build ? 1 : 0);
        auto said = [&](const std::wstring& t, uint32_t c) { const float h = measure(t, f_small, rx - lx).height; text(t, f_small, { lx, y, rx, y + h + 2 }, c); y += h + 7; }; auto say = [&](const std::wstring& en, uint32_t c = 0xDDD5CD) { said(launcher_say(en), c); };
        auto bar = [&](float part) { const D2D1_RECT_F b{ lx, y + 3, rx, y + 15 }; fill(b, 0xFFFFFF, 0.16f, 6); if (part > .01f) fill({ b.left, b.top, b.left + (b.right - b.left) * std::min(part, 1.f), b.bottom }, 0xFF7A35, 1, 6); y += 24; };
        // an update, the build while it runs, or its error when it failed
        if (updater.busy() || (us == UpdateState::failed && i.status != Status::building)) {
            const double g = (double)updater.got, n = (double)std::max<uint64_t>(updater.size, 1), f = std::min(g / n, 1.0); wchar_t b[200];
            if (us == UpdateState::failed) say(L"The update was not installed: " + wide(updater.error()) + L". K2XPC still works as it is.", 0xFFB3A6);
            else { bar((float)(us == UpdateState::downloading ? .8 * f : us == UpdateState::checking_file ? .8 : us == UpdateState::unpacking ? .8 + .15 * f : .95 + .05 * f));
                if (us == UpdateState::downloading) swprintf(b, 200, L"Downloading K2XPC %ls from GitHub   %.0f of %.0f MB", wide(updater.version).c_str(), g / 1e6, n / 1e6); else swprintf(b, 200, L"%ls", us == UpdateState::checking_file ? L"Checking the download" : us == UpdateState::unpacking ? L"Unpacking" : L"Installing");
                say(b, 0xFFFFFF); say(L"Your saves, settings and game files stay as they are. K2XPC restarts by itself and shows what changed."); }
        } else if (i.status == Status::building && build) {
            static const wchar_t* names[] = { L"", L"Checking the EBOOT", L"Translating the PPU code", L"Translating the SPU programs", L"Compiling", L"Linking", L"Collecting the shaders from your copy", L"Preparing the shaders", L"Done", L"Failed", L"Cancelled" };
            const BuildStage s = build->stage; const uint32_t d = build->done, n = build->total; const double el = (GetTickCount64() - build_started) / 1000.0;
            bar(s == BuildStage::compile && n ? 0.10f + 0.70f * d / n : s == BuildStage::link ? 0.81f : s == BuildStage::shaders ? 0.84f : s == BuildStage::pipelines ? 0.90f + (n ? 0.10f * d / n : 0) : s == BuildStage::spu ? 0.06f : s == BuildStage::ppu ? 0.03f : 0.01f);
            const bool counts = n && (s == BuildStage::compile || s == BuildStage::pipelines); wchar_t b[60]; swprintf(b, 60, L"   \x00B7   %d:%02d", (int)el / 60, (int)el % 60);
            said(launcher_say(names[(int)s]) + (counts ? L"   \x00B7   " + std::to_wstring(d) + L" / " + std::to_wstring(n) : L"") + b, 0xFFFFFF); say(L"This happens once. Leave this window open; you can use the PC meanwhile.");
            say(L"Then, in the game, WARZONE is the online mode: JOIN GAME shows who is playing, CREATE GAME starts a match, with bots if you like. The campaign and Skirmish need no server.");
        } else if (i.status == Status::build_failed) {
            text(wide(i.detail), f_small, { lx, y, rx, box.bottom - 12 }, 0xFFB3A6); y = box.bottom;
        } else if (i.status == Status::needs_shaders) {
            say(L"The shaders are made from your copy once more, because K2XPC is new, a map pack was added or their cache was cleared. It takes about ten seconds.");
        } else if (i.status == Status::needs_build) {
            say(tools ? L"THREADS: more is faster. Each compiler can use up to 1.5 GB of memory; AUTO uses as many as the free memory allows." : L"It takes one to five minutes, only once. Nothing is downloaded, and nothing of the game leaves this PC.");
        }
        }
        ends = y + 8;
        // the actions
        auto label = [&](const Button& b) { return b.top ? b.label : launcher_say(b.label); };
        float bx = 64; const float by = 560, bh = 56; float pad = 26, gap = 14, least = 120; // narrower buttons when there are many
        auto wide_as = [&](const Button& b) { return std::max(least, measure(label(b), f_button, 2000).width + 2 * pad); };
        for (int pass = 0; pass < 3; pass++) { float sum = 0; for (auto& b : buttons) if (!b.top) sum += wide_as(b) + gap; if (64 + sum - gap <= W - 64) break; least = pass ? 0 : 90; pad = pass ? 12.f : 18.f; gap = 10; }
        float top_right = W - 164; for (size_t k = 0; k < buttons.size(); k++) {
            Button& b = buttons[k]; if (b.top) { const float bw = measure(b.label, f_button, 2000).width + 44; b.r = { top_right - bw, 38, top_right, 38 + 48 }; top_right -= bw + 12; } else { const float bw = wide_as(b); b.r = { bx, by, bx + bw, by + bh }; bx += bw + gap; }
            const bool on = (int)k == focus, news = b.ps3 || (b.top && (us == UpdateState::available || us == UpdateState::failed));
            if (!on) { fill(b.r, 0x12151C, 0.94f, 7); fill(b.r, news ? 0xFF6A2B : 0xFFFFFF, news ? 0.30f : 0.07f, 7); } // the chosen one's is drawn every frame
            { Com<ID2D1SolidColorBrush> e; rt->CreateSolidColorBrush(on ? rgb(0xFFA36B, 0.95f) : news ? rgb(0xFF8A45, 0.8f) : rgb(0xFFFFFF, 0.26f), e.put()); rt->DrawRoundedRectangle(D2D1::RoundedRect(b.r, 7, 7), e, on ? 2.f : 1.f); }
            text(label(b), f_button, { b.r.left, (b.r.top + b.r.bottom) / 2 - 12, b.r.right, b.r.bottom }, 0xFFFFFF);
        }
        const std::wstring keys = entry::on() ? std::wstring(by_pad ? L"\x24B6  letter     \x24CD  delete     START  done     \x24B7  cancel" : L"type it     ENTER  done     ESC  cancel") : (by_pad ? L"\x2190 \x2192  choose     \x24B6  select     \x24B7  " : L"\x2190 \x2192  choose     ENTER  select     ESC  ") + std::wstring(tools && !online::open() ? L"back" : online::back_word()); if (i.status != Status::building || online::open()) text(launcher_say(keys), f_small, { 64, H - 58, 640, H - 34 }, 0xD9D0C7);
        { const std::wstring need = L"K2XPC needs your own copy of the game. It ships nothing of it.", own = launcher_say(need); text(own, f_small, { W - 64 - measure(own, f_small, 2000).width - 2, H - 58, W - 60, H - 34 }, 0xC4BBB2); }
    }
    bool make_target() {
        drop_layers(); rt = {}; hrt = {};
        if (offscreen) { d2d->CreateWicBitmapRenderTarget(offscreen, D2D1::RenderTargetProperties(), rt.put()); return rt != nullptr; }
        RECT r; GetClientRect(hwnd, &r); const D2D1_SIZE_U px = D2D1::SizeU(std::max<LONG>(1, r.right), std::max<LONG>(1, r.bottom));
        HRESULT h = d2d->CreateHwndRenderTarget(D2D1::RenderTargetProperties(), D2D1::HwndRenderTargetProperties(hwnd, px), hrt.put());
        if (FAILED(h)) { // the graphics driver would not: Direct2D's own software renderer then
            kz_log("launcher: no hardware render target (%08lX), drawing in software", (unsigned long)h);
            h = d2d->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE), D2D1::HwndRenderTargetProperties(hwnd, px), hrt.put());
        }
        if (FAILED(h) || !hrt) { kz_log("launcher: cannot draw its window (%08lX)", (unsigned long)h); return false; }
        const UINT dpi = GetDpiForWindow(hwnd); hrt->SetDpi((float)dpi, (float)dpi); hrt->QueryInterface(rt.put()); return rt != nullptr;
    }
    void save_shot(const fs::path& p) { // the offscreen page as PNG
        Com<IWICStream> st; Com<IWICBitmapEncoder> e; Com<IWICBitmapFrameEncode> fr;
        if (FAILED(wic->CreateStream(st.put())) || FAILED(st->InitializeFromFilename(p.c_str(), GENERIC_WRITE)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, e.put()))) return;
        e->Initialize(st, WICBitmapEncoderNoCache); e->CreateNewFrame(fr.put(), nullptr); fr->Initialize(nullptr); fr->WriteSource(offscreen, nullptr); fr->Commit(); e->Commit();
    }
    std::wstring pressed; // the button the mouse went down on
    void activate() { if (focus >= 0 && focus < (int)buttons.size()) { auto f = buttons[focus].act; f(); } }
    void go(int dx, int dy) { if (online::steer(dx, dy)) { if (entry::keys_chosen()) focus = -1; } else if (focus < 0) focus = 0; else move(dx + dy); }
    void move(int d) { if (!buttons.empty()) focus = focus < 0 ? (d > 0 ? 0 : (int)buttons.size() - 1) : (focus + d + (int)buttons.size()) % (int)buttons.size(); }
    D2D1_POINT_2F page(LPARAM lp) { const float dpi = (float)GetDpiForWindow(hwnd) / 96.f; return { (GET_X_LPARAM(lp) / dpi - ox) / scale, (GET_Y_LPARAM(lp) / dpi - oy) / scale }; }
    int hit(D2D1_POINT_2F p) { for (size_t k = 0; k < buttons.size(); k++) { auto& r = buttons[k].r; if (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom) return (int)k; } return -1; }
    void pad() {
        XINPUT_STATE s; WORD held = 0; float sx = 0; const double now_s = now();
        for (DWORD u = 0; u < 4; u++) if (now_s < pad_look[u]) continue; else if (XInputGetState(u, &s) != ERROR_SUCCESS) pad_look[u] = now_s + 1.5; else { held |= s.Gamepad.wButtons; if (std::abs(s.Gamepad.sThumbLX) > std::abs(sx)) sx = s.Gamepad.sThumbLX; } // asking for a controller that is not there is slow: every 1.5 s
        const WORD down = held & ~pad_last; pad_last = held; if (down || std::abs(sx) > 16000) by_pad = true;
        const float st = sx > 16000 ? 1.f : sx < -16000 ? -1.f : 0.f; if (st != stick_last && st) go((int)st, 0); stick_last = st; pad_down(down);
    }
    void pad_down(WORD down) {
        if (down & XINPUT_GAMEPAD_DPAD_LEFT) go(-1, 0); if (down & XINPUT_GAMEPAD_DPAD_RIGHT) go(1, 0); if (down & XINPUT_GAMEPAD_DPAD_UP) go(0, -1); if (down & XINPUT_GAMEPAD_DPAD_DOWN) go(0, 1);
        if (entry::on() && down & XINPUT_GAMEPAD_X) entry::erase(); if (entry::on() && down & XINPUT_GAMEPAD_START) { entry::accept(); return; }
        if (down & XINPUT_GAMEPAD_A) { if (entry::on() && focus < 0) entry::press(); else activate(); } if (down & XINPUT_GAMEPAD_B) back();
    }
};
Ui* ui;

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: if (ui) { ui->shown = w != SIZE_MINIMIZED; if (ui->hrt && ui->shown) { ui->hrt->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l))); ui->drop_layers(); } } return 0;
    case WM_PAINT: ValidateRect(h, nullptr); if (ui) ui->drawn_key.clear(); return 0;
    case WM_DPICHANGED: { const RECT* r = (const RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); if (ui && ui->hrt) { ui->hrt->SetDpi((float)HIWORD(w), (float)HIWORD(w)); ui->drop_layers(); } return 0; }
    case WM_MOUSEMOVE: if (ui) { if (l != ui->mouse_last) { if (ui->mouse_last != -1) ui->by_pad = false; ui->mouse_last = l; } // Windows also sends it when nothing moved
        const int k = ui->hit(ui->page(l)); if (k >= 0) ui->focus = k; } return 0;
    case WM_DROPFILES: { wchar_t f[1024] = L""; if (DragQueryFileW((HDROP)w, 0, f, 1024) && !drop_data(f)) online::drop(f); DragFinish((HDROP)w); return 0; }
    case WM_CHAR: if (w == 0x16 && online::paste()) return 0; if (entry::on()) entry::letter((wchar_t)w); return 0;
    case WM_LBUTTONDOWN: if (ui) { const D2D1_POINT_2F p = ui->page(l); if (online::click(p.x, p.y, true) && entry::on()) ui->focus = -1; const int k = ui->hit(ui->page(l)); ui->pressed = k >= 0 ? ui->buttons[k].label : L""; } return 0;
    case WM_LBUTTONUP: if (ui) { const D2D1_POINT_2F p = ui->page(l); online::click(p.x, p.y, false); const int k = ui->hit(ui->page(l)); if (std::exchange(ui->pressed, L"") == (k >= 0 ? ui->buttons[k].label : L"") && k >= 0) { /* only a click that began on it, not the end of one that closed a dialog */ ui->focus = k; ui->activate(); } } return 0;
    case WM_KEYDOWN: if (ui) ui->by_pad = false;
        if (!ui) break;
        if (w == VK_TAB) ui->move(GetKeyState(VK_SHIFT) < 0 ? -1 : 1); else if (w == VK_LEFT) ui->go(-1, 0); else if (w == VK_RIGHT) ui->go(1, 0); else if (w == VK_UP) ui->go(0, -1); else if (w == VK_DOWN) ui->go(0, 1);
        else if (entry::on() && (ui->focus < 0 || w == VK_SPACE)) { if (w == VK_RETURN) entry::accept(); else if (w == VK_ESCAPE) ui->back(); } else if (w == VK_RETURN || w == VK_SPACE) ui->activate(); else if (w == VK_ESCAPE) ui->back();
        return 0;
    case WM_CLOSE: if (ui) ui->quit = true; return 0;
    case WM_ACTIVATE: if (ui && LOWORD(w) != WA_INACTIVE) online::focus(); if (ui) ui->active = LOWORD(w) != WA_INACTIVE; if (ui && LOWORD(w) != WA_INACTIVE) { Status st; { std::lock_guard g(info_lock); st = info.status; } // back from Explorer: look at the data folder again
        if (st == Status::no_folder || st == Status::no_game || st == Status::other_disc || st == Status::bad_archive || st == Status::no_update || st == Status::no_update_data || st == Status::no_eboot || st == Status::encrypted || st == Status::other_copy || st == Status::not_elf) check(); } break;
    }
    return DefWindowProcW(h, m, w, l);
}
}

// The new version starts in a process of its own, with the notes beside it
static void restart_updated() {
    const fs::path exe = root / "K2XPC.exe", notes = root / "what changed.txt"; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{}; std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    if (!getenv("KZ_LAUNCHER_SHOTS")) ShellExecuteW(nullptr, L"open", notes.c_str(), nullptr, root.c_str(), SW_SHOWNORMAL);
    SetEnvironmentVariableW(L"KZ_UPDATE_AS", nullptr); kz_log("update: starting the new version"); FILE* x; _wfreopen_s(&x, L"NUL", L"w", stderr); _wfreopen_s(&x, L"NUL", L"w", stdout); // lets go of k2xpc.log, which the new one keeps as the log before
    if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } else MessageBoxW(nullptr, L"The update is installed. Start K2XPC.exe again.", L"K2XPC", MB_OK | MB_ICONINFORMATION);
}
static LaunchChoice run_page(bool checked = false) {
    Ui u; ui = &u; u.t0 = GetTickCount64() / 1000.0;
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, u.d2d.put());
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(u.dw.put()));
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(u.wic.put()));
    u.init_fonts();
    WNDCLASSEXW c{ sizeof c }; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"k2xpc_launcher";
    c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));   /* the arrow */
    c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));        /* K2XPC's (runtime/res/k2xpc.rc) */
    if (!RegisterClassExW(&c)) kz_log("launcher: RegisterClassExW failed (%lu)", GetLastError());
    const UINT dpi = GetDpiForSystem(); RECT work{ 0, 0, 1920, 1080 }; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0); const int ww = work.right - work.left, wh = work.bottom - work.top;
    // The page grows with its window: on a large screen the window takes 72 % of its height, so that the texts are not tiny on 1440 or 2160 lines without Windows' scaling
    const int ph = std::min({ std::max(MulDiv(720, dpi, 96), wh * 72 / 100), wh * 92 / 100, ww * 92 / 100 * 9 / 16 }), pw = ph * 16 / 9; RECT r{ 0, 0, pw, ph }; AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    u.hwnd = CreateWindowExW(0, c.lpszClassName, kFork ? L"K2XPC-MP" : L"K2XPC", WS_OVERLAPPEDWINDOW, work.left + (ww - (r.right - r.left)) / 2, work.top + std::max(0L, (wh - (r.bottom - r.top)) / 2), r.right - r.left, r.bottom - r.top, nullptr, nullptr, c.hInstance, nullptr);
    if (!u.hwnd) kz_log("launcher: CreateWindowExW failed (%lu)", GetLastError());
    DragAcceptFiles(u.hwnd, TRUE); u.online_attach();
    // Tests: KZ_LAUNCHER_SHOTS=folder draws off screen (no window shown) and saves the page every 2 s; KZ_LAUNCHER_KEYS="2:right,3:enter" presses keys
    fs::path shots; if (const wchar_t* e = _wgetenv(L"KZ_LAUNCHER_SHOTS")) { shots = e; fs::create_directories(shots); u.wic->CreateBitmap(1280, 720, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, u.offscreen.put()); }
    struct Key { double at; WPARAM vk; }; std::vector<Key> keys; std::vector<std::pair<double, std::string>> acts;
    if (const char* e = getenv("KZ_LAUNCHER_KEYS")) for (std::string k : [&] { std::vector<std::string> v; std::string x = e; size_t a = 0; for (size_t b; (b = x.find(',', a)) != std::string::npos; a = b + 1) v.push_back(x.substr(a, b - a)); v.push_back(x.substr(a)); return v; }()) {
        const size_t c = k.find(':'); if (c == std::string::npos) continue; const std::string n = k.substr(c + 1);
        keys.push_back({ atof(k.c_str()), (WPARAM)(n == "left" ? VK_LEFT : n == "right" ? VK_RIGHT : n == "enter" ? VK_RETURN : n == "esc" ? VK_ESCAPE : n == "up" ? VK_UP : n == "down" ? VK_DOWN : 0) });
        if (n.starts_with("=") || n.starts_with("pad-") || n.starts_with("click=")) acts.push_back({ atof(k.c_str()), n }); // "=text" types it, "pad-a", "click=x/y" on the page of 1280x720
    }
    if (!u.make_target()) {
        MessageBoxW(nullptr, L"K2XPC cannot draw its window on this PC (Direct2D). Updating the graphics driver may help; userdata\\k2xpc.log has the details.", L"K2XPC", MB_OK | MB_ICONERROR);
        DestroyWindow(u.hwnd); UnregisterClassW(c.lpszClassName, c.hInstance); ui = nullptr; return {};
    }
    if (shots.empty()) ShowWindow(u.hwnd, SW_SHOWNORMAL);
    double next_shot = 1.0; int shot_n = 0;
    ps3_look(); Updater::tidy(root); look_for_update(); ensure_data_folder(); if (!checked) check(); // checked: the skip-launcher start already looked, and found something to show
    while (!u.quit) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (u.quit || !u.rt) break;
        // In front: 30 frames a second, and at once when something changes. Behind another window: the ribbons stand still, and it is drawn only when it says something new. Minimised: nothing is drawn.
        const bool front = u.active || !shots.empty(); if (front) u.pad(); u.follow(); if (u.shown && (front ? Ui::now() - u.painted > 0.031 || u.changed() : u.changed())) u.draw(); if (u.quit) break;
        if (shots.empty()) MsgWaitForMultipleObjectsEx(0, nullptr, front && u.shown ? 10 : 200, QS_ALLINPUT, MWMO_INPUTAVAILABLE); // sleeps until then or until the mouse, a key or Windows has something
        { const double t = GetTickCount64() / 1000.0 - u.t0; for (auto& k : keys) if (k.vk && t >= k.at) { proc(u.hwnd, WM_KEYDOWN, k.vk, 0); k.vk = 0; }
            for (auto& [when, n] : acts) if (!n.empty() && t >= when) { const std::string a = std::exchange(n, ""); if (a[0] == '=') for (char ch : a.substr(1)) proc(u.hwnd, WM_CHAR, (WPARAM)(uint8_t)ch, 0);
                else if (a[0] == 'p') { static const std::pair<const char*, WORD> all[] = { { "a", XINPUT_GAMEPAD_A }, { "b", XINPUT_GAMEPAD_B }, { "x", XINPUT_GAMEPAD_X }, { "start", XINPUT_GAMEPAD_START }, { "left", XINPUT_GAMEPAD_DPAD_LEFT }, { "right", XINPUT_GAMEPAD_DPAD_RIGHT }, { "up", XINPUT_GAMEPAD_DPAD_UP }, { "down", XINPUT_GAMEPAD_DPAD_DOWN } }; for (auto& [w, b] : all) if (a.substr(4) == w) { u.by_pad = true; u.pad_down(b); } }
                else { const float x = (float)atof(a.c_str() + 6), y = (float)atof(a.c_str() + a.find('/') + 1); const int k = u.hit({ x, y }); online::click(x, y, true); online::click(x, y, false); if (k >= 0) { u.focus = k; u.activate(); } } } }
        if (!shots.empty()) {
            const double t = GetTickCount64() / 1000.0 - u.t0; Sleep(16);
            if (t >= next_shot) { wchar_t n[32]; swprintf(n, 32, L"launcher_%03d.png", shot_n++); u.save_shot(shots / n); next_shot += 2; }
            if (shot_n > 120) u.quit = true;
        }
    }
    if (getenv("KZ_LAUNCHER_COST")) kz_log("launcher: cost %.3f ms a frame, of it the ribbons %.3f, handing it over and waiting for the monitor %.3f; %d frames, the page %d times", 1000 * u.cost / std::max(u.cost_n, 1), 1000 * u.cost_ribbons / std::max(u.cost_n, 1), 1000 * u.cost_wait / std::max(u.cost_n, 1), u.cost_n, u.page_n);
    online::detach(); ps3_watch = false; if (ps3_thread.joinable()) ps3_thread.join(); if (ps3_setup_thread.joinable()) ps3_setup_thread.join();
    if (build) build->cancel = true; if (build_thread.joinable()) build_thread.join(); updater.cancel = true; if (update_thread.joinable()) update_thread.join();
    if (u.updated) { u.choice = {}; restart_updated(); }
    DestroyWindow(u.hwnd); UnregisterClassW(c.lpszClassName, c.hInstance); ui = nullptr;
    return u.choice;                                                // u and its COM objects go here, before CoUninitialize
}

LaunchChoice launcher_run(bool direct) {
    root = game_install_root(); config_file = root / "k2xpc.cfg"; load_folder(); online::load(); kz_log("launcher: %s%s", kFork ? "K2XPC-MP " : "K2XPC ", updater_own_version().c_str());
    if (direct) { // the skip-launcher exe: the same checks without a window; when all is ready the game starts at once, else the launcher shows what is missing
        ensure_data_folder(); check();
        for (;;) { { std::lock_guard g(info_lock); if (info.status != Status::checking && info.status != Status::combining) { if (info.status == Status::ready && online::direct()) return online::finish(ready_choice()); break; } } Sleep(10); }
        kz_log("launcher: skip-launcher start, but not ready: the launcher shows why");
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    LaunchChoice out = run_page(direct);
    CoUninitialize(); return online::finish(out);
}
