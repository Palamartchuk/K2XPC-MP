// See trophies.h. The pop-up follows the look of the game's menus, as the FPS counter does. Nothing here waits for anything on the queue thread: a finished picture is copied into
// upload memory once (a pop-up is about 0.4 MB at 1440 lines), after that a pop-up is one small rectangle per frame, and without one there is only the look at two flags.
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
#include "trophies.h"
#include "counter.h"
#include "memory.h"
#include "pipeline.h"
#include "../gcm.h"
#include "../runtime.h"
#include "../port_settings.h"
#include "../port_text.h"
#include "../trophy.h"
#include "../trophy_rows.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace rsx {
#ifdef _WIN32
template <class T> struct Com { T* p = nullptr; ~Com() { if (p) p->Release(); } T** put() { return &p; } T* operator->() const { return p; } };
#endif
struct Picture { std::vector<u8> px; u32 w = 0, h = 0; };
static u32 lines() { static const bool test = getenv("KZ_SHOT") && getenv("KZ_NO_WINDOW"); const u32 h = present_height.load(); return h || !test ? h : (u32)port_settings().height; } // tests without a window: see note_shot
static float page_scale() { const float h = (float)lines(), s = picture_shape(); return std::min(h * s / 1280, h / 720); } // the menus stand on a 16:9 page in the middle of the picture
#ifdef _WIN32
static bool scaled(IWICImagingFactory* wic, const std::vector<u8>& png, u32 size, IWICBitmapSource** out) { // a PNG as size x size premultiplied BGRA
    if (png.empty() || !size) return false; Com<IWICStream> st; Com<IWICBitmapDecoder> dec; Com<IWICBitmapFrameDecode> fr; Com<IWICFormatConverter> conv; Com<IWICBitmapScaler> sc;
    if (FAILED(wic->CreateStream(st.put())) || FAILED(st->InitializeFromMemory((BYTE*)png.data(), (DWORD)png.size())) || FAILED(wic->CreateDecoderFromStream(st.p, nullptr, WICDecodeMetadataCacheOnLoad, dec.put())) || FAILED(dec->GetFrame(0, fr.put()))) return false;
    if (FAILED(wic->CreateFormatConverter(conv.put())) || FAILED(conv->Initialize(fr.p, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(wic->CreateBitmapScaler(sc.put())) || FAILED(sc->Initialize(conv.p, size, size, WICBitmapInterpolationModeFant))) return false;
    Com<IWICBitmap> kept; if (FAILED(wic->CreateBitmapFromSource(sc.p, WICBitmapCacheOnLoad, kept.put()))) return false; *out = kept.p; kept.p = nullptr; return true; // decoded now, while the PNG is there
}
static IWICImagingFactory* new_wic() { CoInitializeEx(nullptr, COINIT_MULTITHREADED); IWICImagingFactory* w = nullptr; CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&w)); return w; }
#endif

// ---- the pop-up
static std::mutex toast_lock; static std::condition_variable toast_cv; static Picture toast; static std::atomic<bool> toast_ready{ false };
#ifdef _WIN32
static bool paint_toast(const TrophyNotice& n, float u, Picture& out) {
    static IWICImagingFactory* const wic = new_wic(); static Com<ID2D1Factory> d2d; static Com<IDWriteFactory> dw;
    if (!d2d.p) { D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.put()); DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.put()); } if (!wic || !d2d.p || !dw.p) return false;
    auto wide = [](const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); std::wstring c(w.size() + 8, 0); const int n = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, w.data(), (int)w.size(), c.data(), (int)c.size(), nullptr, nullptr, 0); if (n > 0) { c.resize(n); return c; } return w; }; // capitals, as everywhere in the game
    auto layout = [&](const std::wstring& s, float size, DWRITE_FONT_WEIGHT weight, float w, float h, Com<IDWriteTextLayout>& l) {
        Com<IDWriteTextFormat> f; if (FAILED(dw->CreateTextFormat(L"Bahnschrift", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_CONDENSED, size, L"en-us", f.put())) && FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put()))) return DWRITE_TEXT_METRICS{};
        Com<IDWriteInlineObject> dots; dw->CreateEllipsisTrimmingSign(f.p, dots.put()); DWRITE_TRIMMING tr{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 }; f->SetTrimming(&tr, dots.p); DWRITE_TEXT_METRICS m{}; if (SUCCEEDED(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f.p, w, h, l.put()))) l->GetMetrics(&m); return m; };
    const char* const grade = n.grade == 'P' ? "PLATINUM" : n.grade == 'G' ? "GOLD" : n.grade == 'S' ? "SILVER" : "BRONZE"; const u32 metal = n.grade == 'P' ? 0xB9CBDD : n.grade == 'G' ? 0xD9A93C : n.grade == 'S' ? 0xB8BDC2 : 0xB87443;
    // as wide as its name needs, between 400 and 640; a longer name takes a second line
    Com<IDWriteTextLayout> head, name, kind; const auto hm = layout(wide(tr("TROPHY EARNED")), 17 * u, DWRITE_FONT_WEIGHT_SEMI_BOLD, 500 * u, 24 * u, head), km = layout(wide(tr(grade)), 17 * u, DWRITE_FONT_WEIGHT_SEMI_BOLD, 300 * u, 24 * u, kind); if (!head.p || !kind.p) return false;
    float want; { Com<IDWriteTextLayout> one; want = layout(wide(n.name), 27 * u, DWRITE_FONT_WEIGHT_NORMAL, 4000 * u, 40 * u, one).widthIncludingTrailingWhitespace; }
    const float left = 118 * u, inner = std::clamp(std::max(want + 2 * u, hm.width + km.width + 60 * u), 266 * u, 506 * u); const auto nm = layout(wide(n.name), (want > 506 * u ? 23 : 27) * u, DWRITE_FONT_WEIGHT_NORMAL, inner, 60 * u, name); if (!name.p) return false;
    const u32 w = (u32)std::ceil(left + inner + 16 * u), h = (u32)std::ceil(112 * u);
    Com<IWICBitmap> bm; if (FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, bm.put()))) return false;
    Com<ID2D1RenderTarget> rt; if (FAILED(d2d->CreateWicBitmapRenderTarget(bm.p, D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), rt.put()))) return false; rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); rt->SetDpi(96, 96);
    Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), b.put()); auto box = [&](float x0, float y0, float x1, float y1, u32 rgb, float a) { b->SetColor(D2D1::ColorF(rgb, a)); rt->FillRectangle(D2D1::RectF(x0, y0, x1, y1), b.p); };
    auto write = [&](Com<IDWriteTextLayout>& l, float x, float y, u32 rgb) { b->SetColor(D2D1::ColorF(rgb, 1)); rt->DrawTextLayout({ x, y }, l.p, b.p, D2D1_DRAW_TEXT_OPTIONS_CLIP); };
    const float W = (float)w, H = (float)h; const u32 WHITE = 0xE8E8E2, GREY = 0x96968F, RED = 0xB21C16;
    rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0, 0, 0)); box(0, 0, W, H, 0x0A0B0C, 0.80f); box(0, 0, W, 34 * u, 0x000000, 0.35f); box(0, 0, left - 8 * u, 4 * u, RED, 1); box(left - 8 * u, 0, W, 1 * u, 0x5A5A55, 0.6f); box(0, H - 1 * u, W, H, 0x5A5A55, 0.35f);
    const u32 is = (u32)std::lround(88 * u); const float ix = std::round(12 * u), iy = std::round(14 * u); box(ix - 1, iy - 1, ix + is + 1, iy + is + 1, 0x000000, 0.8f);
    Com<IWICBitmapSource> pic; Com<ID2D1Bitmap> icon; if (scaled(wic, n.png, is, pic.put()) && SUCCEEDED(rt->CreateBitmapFromWicBitmap(pic.p, nullptr, icon.put()))) rt->DrawBitmap(icon.p, D2D1::RectF(ix, iy, ix + is, iy + is));
    write(head, left, 9 * u, GREY); const float kx = W - 16 * u - km.width; write(kind, kx, 9 * u, WHITE); box(kx - 17 * u, 13 * u, kx - 7 * u, 23 * u, metal, 1);
    write(name, left, 34 * u + std::max(0.f, (H - 34 * u - nm.height) / 2), WHITE);
    if (FAILED(rt->EndDraw())) return false; out.w = w; out.h = h; out.px.resize((size_t)w * h * 4); WICRect r{ 0, 0, (INT)w, (INT)h }; return SUCCEEDED(bm->CopyPixels(&r, w * 4, (UINT)out.px.size(), out.px.data()));
}
#else
static bool paint_toast(const TrophyNotice& n, float u, Picture& out) { // the same with canvas.h
    std::wstring what = text_wide(n.name.c_str()); const char* const grade = n.grade == 'P' ? "PLATINUM" : n.grade == 'G' ? "GOLD" : n.grade == 'S' ? "SILVER" : "BRONZE"; const u32 metal = n.grade == 'P' ? 0xB9CBDD : n.grade == 'G' ? 0xD9A93C : n.grade == 'S' ? 0xB8BDC2 : 0xB87443;
    const std::wstring head = text_wide(tr("TROPHY EARNED")), kind = text_wide(tr(grade)); const float small = 15.5f * u, hw = text_measure(Face::condensed_bold, small, head).w, kw = text_measure(Face::condensed_bold, small, kind).w, want = text_measure(Face::condensed, 25 * u, what).w; // as wide as its name needs, between 400 and 640; a longer name takes a second line
    const float left = 118 * u, inner = std::clamp(std::max(want + 2 * u, hw + kw + 60 * u), 266 * u, 506 * u), size = (want > 506 * u ? 21 : 25) * u; const auto lines = text_wrap(Face::condensed, size, what, inner, 2); const int w = (int)std::ceil(left + inner + 16 * u), h = (int)std::ceil(112 * u); Canvas c(w, h); const float W = (float)w, H = (float)h; const u32 WHITE = 0xE8E8E2, GREY = 0x96968F, RED = 0xB21C16;
    c.box(0, 0, W, H, 0x0A0B0C, 0.80f); c.box(0, 0, W, 34 * u, 0x000000, 0.35f); c.box(0, 0, left - 8 * u, 4 * u, RED); c.box(left - 8 * u, 0, W, 1 * u, 0x5A5A55, 0.6f); c.box(0, H - 1 * u, W, H, 0x5A5A55, 0.35f);
    const int is = (int)std::lround(88 * u), ix = (int)std::lround(12 * u), iy = (int)std::lround(14 * u); c.box(ix - 1.f, iy - 1.f, ix + is + 1.f, iy + is + 1.f, 0x000000, 0.8f); c.picture(n.png, ix, iy, is);
    c.text(Face::condensed_bold, small, left, 8 * u, head, GREY); const float kx = W - 16 * u - kw; c.text(Face::condensed_bold, small, kx, 8 * u, kind, WHITE); c.box(kx - 17 * u, 13 * u, kx - 7 * u, 23 * u, metal);
    const float lh = size * 1.18f; float y = 34 * u + std::max(0.f, (H - 34 * u - lh * lines.size()) / 2) - (text_measure(Face::condensed, size, what).h - lh) / 2; for (auto& l : lines) { c.text(Face::condensed, size, left, y, l, WHITE); y += lh; }
    out.w = (u32)w; out.h = (u32)h; out.px = std::move(c.px); return true;
}
#endif
#include "notice.h"
#include "notice.inc"
static void toast_painter() { // asleep until a trophy is completed
    SetThreadDescription(GetCurrentThread(), L"trophy pop-ups"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        TrophyNotice n; if (!trophy_wait_notice(n, 3600000)) continue; while (!lines()) Sleep(200);
        Picture p; if (!paint_toast(n, std::max(lines(), 360u) / 1080.f * 1.15f, p)) { kz_log("trophy %d: the pop-up could not be painted", n.id); continue; }
        std::unique_lock g(toast_lock); toast_cv.wait(g, [] { return !toast_ready.load(); }); toast = std::move(p); toast_ready = true; // the one before has been taken
    }
}

// ---- the icons of the page: all of them in one picture, those of trophies that are not completed grey and dark
static constexpr int ACROSS = 10; static std::mutex sheet_lock; static std::condition_variable sheet_cv; static Picture sheet; static u32 sheet_cell; static std::atomic<u64> sheet_serial{ 0 }; static std::atomic<u32> sheet_want{ 0 }; // the size of an icon
static std::atomic<u32> wake{ 0 };
static void sheet_painter() {
    SetThreadDescription(GetCurrentThread(), L"trophy icons"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#ifdef _WIN32
    IWICImagingFactory* const wic = new_wic(); if (!wic) return;
#endif
    u32 have = 0; std::vector<bool> done; for (u32 seen = 0;; wake.wait(seen)) {
        seen = wake.load(); const u32 size = sheet_want; const int n = trophy_count(); std::vector<bool> now(n); for (int i = 0; i < n; i++) now[i] = trophy_complete(i); if (!size || !n || (size == have && now == done)) continue;
        Picture p; p.w = size * ACROSS; p.h = size * ((n + ACROSS - 1) / ACROSS); p.px.assign((size_t)p.w * p.h * 4, 0); std::vector<u8> one((size_t)size * size * 4);
        for (int i = 0; i < n; i++) {
#ifdef _WIN32
            Com<IWICBitmapSource> pic; WICRect r{ 0, 0, (INT)size, (INT)size }; if (!scaled(wic, trophy_icon(i), size, pic.put()) || FAILED(pic->CopyPixels(&r, size * 4, (UINT)one.size(), one.data()))) continue;
#else
            if (!png_scaled(trophy_icon(i), (int)size, one)) continue;
#endif
            if (!now[i]) for (size_t k = 0; k < one.size(); k += 4) { const u8 g = (u8)((one[k] * 29 + one[k + 1] * 150 + one[k + 2] * 77) / 256 * 45 / 100); one[k] = one[k + 1] = one[k + 2] = g; }
            for (u32 y = 0; y < size; y++) memcpy(&p.px[(((size_t)(i / ACROSS) * size + y) * p.w + (size_t)(i % ACROSS) * size) * 4], &one[(size_t)y * size * 4], (size_t)size * 4);
        }
        have = size; done = now; std::lock_guard g(sheet_lock); sheet = std::move(p); sheet_cell = size; sheet_serial++;
    }
}
static std::mutex rows_lock; static std::vector<TrophyRow> rows; static u64 rows_at;
void sheet_prepare() { if (const u32 s = (u32)std::lround(TROPHY_ICON * page_scale())) { sheet_want = s; static const bool started = [] { std::thread(sheet_painter).detach(); return true; }(); (void)started; wake++; wake.notify_one(); } }

// ---- queue thread
static void upload(Image*& img, const Picture& p) {
    if (img && (img->w != p.w || img->h != p.h)) { image_release(img); img = nullptr; }
    if (!img) img = image_create({ VK_FORMAT_B8G8R8A8_UNORM, p.w, p.h, 1, 1, 1, 1, false, false, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT });
    pass_end(); ring_room(p.px.size() + 64, 0); RingPtr r = ring_alloc((u32)p.px.size(), 16); memcpy(r.p, p.px.data(), p.px.size());
    image_use(img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true); VkImage i = img->i; VkBufferImageCopy c{}; c.bufferOffset = r.off; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { p.w, p.h, 1 };
    cmd_fn([=](VkCommandBuffer cb) { vkCmdCopyBufferToImage(cb, ring.b, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); }); image_use(img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, false);
}
static VkDescriptorSet use(Image* img) { SamplerKey sk; sk.min = sk.mag = 0; TexBind tb{ image_view(img, VK_IMAGE_VIEW_TYPE_2D, img->fmt, VK_IMAGE_ASPECT_COLOR_BIT), sampler_get(sk), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, img->uid }; img->last_batch = cur->id; return texture_set(&tb, 1); }
extern u64 stat_flips;
static void note_shot(const Present& p, Image* ti, Image* si) { // tests: KZ_SHOT pictures are the game's own frame, so what lies over it is written beside them (tools/bench/trophies.py puts them together)
    static const char* const d = getenv("KZ_SHOT") ? getenv("KZ_SHOT_DIR") : nullptr; static const u64 every = d ? (u64)atoi(getenv("KZ_SHOT")) : 0; if (!d || !every || stat_flips % every || p.over.empty()) return;
    static u64 sn = 0; char n[64]; snprintf(n, sizeof n, "/%06llu.ov", stat_flips); if (FILE* f = fopen((std::string(d) + n).c_str(), "w")) { for (auto& o : p.over) fprintf(f, "%d %g %g %g %g %g %g %g %g %d %d %g\n", (int)o.page, o.x, o.y, o.w, o.h, o.cx0, o.cy0, o.cx1, o.cy1, o.sx, o.sy, o.fade); fclose(f); }
    if (ti && !p.over.empty() && !p.over.back().page) { snprintf(n, sizeof n, "/toast%06llu.bmp", stat_flips); static u64 last; if (stat_flips - last > 60) { last = stat_flips; image_to_bmp(ti, (std::string(d) + n).c_str()); } } if (si && sheet_serial != sn) { sn = sheet_serial; image_to_bmp(si, (std::string(d) + "/sheet.bmp").c_str()); }
}
void trophies_present(Present& p) {
    static VkPipeline pipe = VK_NULL_HANDLE; if (!pipe) { TargetKey t; t.color[0] = (u16)VK_FORMAT_B8G8R8A8_UNORM; pipe = util_pipeline(U_OVERLAY, t, 15, false, 0); std::thread(toast_painter).detach(); } // at the first frame, so that no pop-up has to wait for it
    p.overlay_pipe = pipe; static Image* ti = nullptr, * si = nullptr;
    // the pop-up: slides in from the right, stays, slides out. Its clock stands still while no frame is shown (loading), so that none is missed
    static bool active = false; static double t = 0; static u64 last = 0; const u64 now = gcm_time_ns(); static constexpr double COME = .30, STAY = 5.0, LEAVE = .30;
    if (!active && toast_ready.load(std::memory_order_acquire)) {
        bool on = port_settings().trophies; { std::lock_guard g(toast_lock); on |= std::exchange(toast_always, false); if (on) { upload(ti, toast); active = true; t = 0; last = now; } toast_ready = false; } toast_cv.notify_one(); // switched off meanwhile: not shown
        if (on) kz_log("trophy pop-up: %u x %u at flip %llu", ti->w, ti->h, stat_flips);
    }
    const u64 serial = sheet_serial.load(std::memory_order_relaxed); static std::vector<TrophyRow> mine; mine.clear(); static u64 have = 0; static u32 cell = 0;
    if (serial) { { std::lock_guard g(rows_lock); if (now - rows_at < 100000000ull) mine = rows; } if (!mine.empty() && serial != have) { std::lock_guard g(sheet_lock); have = sheet_serial; cell = sheet_cell; upload(si, sheet); } }
    if (!mine.empty() && si) {
        const float k = page_scale(); if ((u32)std::lround(TROPHY_ICON * k) != sheet_want) sheet_prepare(); // the window has another size now
        const VkDescriptorSet set = use(si); for (auto& r : mine) { const int sx = r.index % ACROSS * (int)cell, sy = r.index / ACROSS * (int)cell; if (r.index < 0 || sy + (int)cell > (int)si->h) continue; p.over.push_back({ set, true, r.x, r.y, (float)cell, (float)cell, r.cx0, r.cy0, r.cx1, r.cy1, sx, sy, 1 - r.alpha }); }
    }
    if (active) {
        t += std::min((now - last) / 1e9, .05); last = now; if (t >= COME + STAY + LEAVE || !port_settings().trophies) active = false; else {
            const double a = t < COME ? 1 - t / COME : t > COME + STAY ? (t - COME - STAY) / LEAVE : 0, away = t < COME ? a * a * a : a * a; // how far it is out
            p.over.push_back({ use(ti), false, (float)(away * ti->w * .6), 0, (float)ti->w, (float)ti->h, 0, 0, 0, 0, 0, 0, (float)std::min(1.0, away * 1.2) }); }
    }
    note_shot(p, active ? ti : nullptr, mine.empty() ? nullptr : si);
}
}
void trophy_rows_set(const std::vector<TrophyRow>& r) { std::lock_guard g(rsx::rows_lock); rsx::rows = r; rsx::rows_at = gcm_time_ns(); }
void trophy_rows_prepare() { rsx::sheet_prepare(); }
