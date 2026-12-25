// See counter.h. The look follows the game's menus: a dark, see-through panel with a short red bar at its top left, light condensed capitals
// (Bahnschrift Condensed stands in for the game's own face), and grey labels.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#ifdef _WIN32
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#else
#include "canvas.h"
#endif
#include "counter.h"
#include "memory.h"
#include "pipeline.h"
#include "../gcm.h"
#include "../port_settings.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace rsx {
static constexpr u32 RING = 1024; static std::atomic<u64> flips[RING]; static std::atomic<u32> flip_n{ 0 }; // flip times, ns
struct Panel { std::vector<u8> px; u32 w = 0, h = 0; u64 serial = 0; }; static std::mutex panel_lock; static Panel panel; static std::atomic<bool> running{ false };
#ifdef _WIN32
template <class T> struct Com { T* p = nullptr; ~Com() { if (p) p->Release(); } T** put() { return &p; } T* operator->() const { return p; } };
#endif

static void draw_panel(int mode, u32 lines) {
    // the frames of the last 3 seconds
    const u32 n = flip_n.load(); std::vector<double> ms; const u64 now = gcm_time_ns(); u64 newer = 0;
    for (u32 k = 0; k + 1 < std::min(n, RING); k++) { const u64 a = flips[(n - 1 - k) % RING], b = flips[(n - 2 - k) % RING]; if (!a || !b || a <= b || now - b > 3000000000ull) break; ms.push_back((a - b) / 1e6); if (!k) newer = a; }
    double fps = 0, avg = 0, low = 0, worst = 0, med = 0; u32 in_half = 0; double half = 0;
    for (double m : ms) { if (half >= 500) break; half += m; in_half++; }
    if (in_half) { avg = half / in_half; fps = 1000.0 / avg; }
    if (!ms.empty()) { std::vector<double> s = ms; std::sort(s.begin(), s.end()); med = s[s.size() / 2]; worst = s.back(); const size_t k = std::max<size_t>(1, s.size() / 100); double t = 0; for (size_t i = 0; i < k; i++) t += s[s.size() - 1 - i]; low = 1000.0 * k / t; }
    if (newer && now - newer > 1000000000ull) fps = avg = 0; // standing still (a pause)

    const float u = std::max(lines, 360u) / 1080.f; const bool full = mode == 2; const u32 w = (u32)std::lround((full ? 236 : 132) * u), h = (u32)std::lround((full ? 104 : 50) * u);
#ifdef _WIN32
    static Com<IWICImagingFactory> wic; static Com<ID2D1Factory> d2d; static Com<IDWriteFactory> dw; static Com<IDWriteTextFormat> big, label; static float made_for = 0;
    if (!wic.p) { CoInitializeEx(nullptr, COINIT_MULTITHREADED); CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put())); D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.put()); DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.put()); }
    if (!wic.p || !d2d.p || !dw.p) return;
    if (made_for != u) {
        made_for = u; if (big.p) { big.p->Release(); big.p = nullptr; } if (label.p) { label.p->Release(); label.p = nullptr; }
        auto make = [&](Com<IDWriteTextFormat>& f, float size, DWRITE_FONT_WEIGHT weight) { if (FAILED(dw->CreateTextFormat(L"Bahnschrift", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_CONDENSED, size, L"en-us", f.put()))) dw->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put()); f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); };
        make(big, 34 * u, DWRITE_FONT_WEIGHT_SEMI_LIGHT); make(label, 13 * u, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
    Com<IWICBitmap> bm; if (FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, bm.put()))) return;
    Com<ID2D1RenderTarget> rt; D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(d2d->CreateWicBitmapRenderTarget(bm.p, rp, rt.put()))) return; rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), b.put());
    auto box = [&](float x0, float y0, float x1, float y1, u32 rgb, float a) { b->SetColor(D2D1::ColorF(rgb, a)); rt->FillRectangle(D2D1::RectF(x0, y0, x1, y1), b.p); };
    auto text = [&](const std::wstring& s, IDWriteTextFormat* f, float x, float y, float x1, u32 rgb, DWRITE_TEXT_ALIGNMENT al) { f->SetTextAlignment(al); b->SetColor(D2D1::ColorF(rgb, 1)); rt->DrawText(s.c_str(), (UINT32)s.size(), f, D2D1::RectF(x, y, x1, y + 60 * u), b.p); };
    IDWriteTextFormat* const BIG = big.p, * const LABEL = label.p; const auto LEFT = DWRITE_TEXT_ALIGNMENT_LEADING, RIGHT = DWRITE_TEXT_ALIGNMENT_TRAILING; rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0, 0, 0));
#else
    Canvas c((int)w, (int)h); enum { BIG, LABEL }; enum { LEFT, RIGHT }; auto box = [&](float x0, float y0, float x1, float y1, u32 rgb, float a) { c.box(x0, y0, x1, y1, rgb, a); };
    auto text = [&](const std::wstring& s, int f, float x, float y, float x1, u32 rgb, int al) { const Face k = f == BIG ? Face::condensed : Face::condensed_bold; const float size = (f == BIG ? 31 : 12) * u; const TextSize z = text_measure(k, size, s); c.text(k, size, al == RIGHT ? x1 - z.w : x, y + ((f == BIG ? 41 : 15.6f) * u - z.h) / 2, s, rgb); }; // in the middle of a line as high as Bahnschrift's
#endif
    auto num = [](double v, int digits) { wchar_t t[32]; swprintf(t, 32, L"%.*f", digits, v); return std::wstring(t); };
    const u32 WHITE = 0xE8E8E2, GREY = 0x96968F, RED = 0xB21C16;
    box(0, 0, (float)w, (float)h, 0x0A0B0C, 0.62f); box(0, 0, 40 * u, 2.5f * u, RED, 1); box(0, 2.5f * u, (float)w, 3.5f * u, 0x5A5A55, 0.35f);
    // the frame rate, large; beside it FPS and the frame time
    text(fps ? num(fps, 0) : L"--", BIG, 6 * u, 5 * u, 74 * u, WHITE, RIGHT);
    text(L"FPS", LABEL, 80 * u, 11 * u, 130 * u, GREY, LEFT);
    text(avg ? num(avg, 1) + L" MS" : L"-- MS", LABEL, 80 * u, 27 * u, 130 * u, WHITE, LEFT);
    if (full) {
        text(L"1% LOW", LABEL, 136 * u, 11 * u, 188 * u, GREY, LEFT); text(low ? num(low, 0) : L"--", LABEL, 180 * u, 11 * u, 228 * u, WHITE, RIGHT);
        text(L"MAX", LABEL, 136 * u, 27 * u, 188 * u, GREY, LEFT); text(worst ? num(worst, 1) + L" MS" : L"--", LABEL, 170 * u, 27 * u, 228 * u, WHITE, RIGHT);
        // the time of each of the last frames, newest at the right; the top line is twice the usual time, longer ones are red and cut off
        const float gx0 = 8 * u, gx1 = w - 8 * u, gy0 = 52 * u, gy1 = h - 8 * u; box(gx0, gy0, gx1, gy1, 0x000000, 0.35f); box(gx0, gy0 + (gy1 - gy0) / 2 - 0.5f * u, gx1, gy0 + (gy1 - gy0) / 2 + 0.5f * u, 0x5A5A55, 0.6f);
        const float bar = 2 * u; const u32 bars = (u32)((gx1 - gx0) / bar); const double top = std::max(2 * med, 1.0);
        for (u32 k = 0; k < bars && k < ms.size(); k++) { const double m = ms[k]; const float x1 = gx1 - k * bar, hgt = (float)std::min(m / top, 1.0) * (gy1 - gy0); const bool spike = m > 1.5 * med; box(x1 - bar + 0.5f * u, gy1 - hgt, x1, gy1, spike ? RED : 0xCDCDC8, spike ? 1.f : 0.8f); }
    }
#ifdef _WIN32
    if (FAILED(rt->EndDraw())) return;
    Panel p; p.w = w; p.h = h; p.px.resize((size_t)w * h * 4); WICRect r{ 0, 0, (INT)w, (INT)h }; if (FAILED(bm->CopyPixels(&r, w * 4, (UINT)p.px.size(), p.px.data()))) return;
#else
    Panel p; p.w = w; p.h = h; p.px = std::move(c.px);
#endif
    std::lock_guard g(panel_lock); p.serial = panel.serial + 1; panel = std::move(p);
}
static void painter() {
    SetThreadDescription(GetCurrentThread(), L"fps counter"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) { const int mode = port_settings().counter; const u32 lines = present_height.load(); if (mode && lines) draw_panel(mode, lines); Sleep(mode ? 250 : 500); }
}
void counter_present(Present& p) {
    const u64 now = gcm_time_ns(); const u32 k = flip_n.load(std::memory_order_relaxed); flips[k % RING].store(now, std::memory_order_relaxed); flip_n.store(k + 1, std::memory_order_release);
    const int mode = port_settings().counter; if (!mode || !present_height.load()) return;
    if (!running.exchange(true)) std::thread(painter).detach();
    static Image* img = nullptr; static u64 have = 0; static VkPipeline pipe = VK_NULL_HANDLE; static int shown_mode = 0;
    { std::lock_guard g(panel_lock);
      if (panel.serial != have && panel.w) {
        have = panel.serial; if (img && (img->w != panel.w || img->h != panel.h)) { image_release(img); img = nullptr; }
        if (!img) img = image_create({ VK_FORMAT_B8G8R8A8_UNORM, panel.w, panel.h, 1, 1, 1, 1, false, false, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT });
        pass_end(); ring_room(panel.px.size() + 64, 0); RingPtr r = ring_alloc((u32)panel.px.size(), 16); memcpy(r.p, panel.px.data(), panel.px.size());
        image_use(img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true); VkImage i = img->i; VkBufferImageCopy c{}; c.bufferOffset = r.off; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { panel.w, panel.h, 1 };
        cmd_fn([=](VkCommandBuffer cb) { vkCmdCopyBufferToImage(cb, ring.b, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); }); image_use(img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, false); shown_mode = mode;
        if (const char* d = getenv("KZ_SHOT_DIR"); d && getenv("KZ_SHOT")) { static u64 n; if (n++ % 8 == 0) image_to_bmp(img, (std::string(d) + "/counter.bmp").c_str()); } // tests
      } }
    if (!img || shown_mode != mode) return;
    if (!pipe) { TargetKey t; t.color[0] = (u16)VK_FORMAT_B8G8R8A8_UNORM; pipe = util_pipeline(U_OVERLAY, t, 15, false, 0); }
    SamplerKey sk; sk.min = sk.mag = 0; TexBind tb{ image_view(img, VK_IMAGE_VIEW_TYPE_2D, img->fmt, VK_IMAGE_ASPECT_COLOR_BIT), sampler_get(sk), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, img->uid };
    img->last_batch = cur->id; p.overlay = img; p.overlay_set = texture_set(&tb, 1); p.overlay_pipe = pipe;
}
}
