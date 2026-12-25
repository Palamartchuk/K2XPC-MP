// See notice.h. Part of trophies.cpp: painted here, shown as a trophy's pop-up is.
static bool toast_always = false; // with toast_lock: the picture is a message, not a trophy
#ifdef _WIN32
static bool paint_notice(const std::string& s, float u, Picture& out) {
    IWICImagingFactory* const wic = new_wic(); static Com<ID2D1Factory> d2d; static Com<IDWriteFactory> dw;
    if (!d2d.p) { D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.put()); DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.put()); } if (!wic || !d2d.p || !dw.p) return false;
    auto layout = [&](const std::string& t, float size, DWRITE_FONT_WEIGHT weight, float w, Com<IDWriteTextLayout>& l) {
        std::wstring x(MultiByteToWideChar(CP_UTF8, 0, t.data(), (int)t.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, t.data(), (int)t.size(), x.data(), (int)x.size());
        Com<IDWriteTextFormat> f; DWRITE_TEXT_METRICS m{}; if (FAILED(dw->CreateTextFormat(L"Bahnschrift", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_CONDENSED, size, L"en-us", f.put()))) return m;
        if (SUCCEEDED(dw->CreateTextLayout(x.c_str(), (UINT32)x.size(), f.p, w, 60 * u, l.put()))) l->GetMetrics(&m); return m; };
    Com<IDWriteTextLayout> head, one, name; layout("ONLINE", 17 * u, DWRITE_FONT_WEIGHT_SEMI_BOLD, 500 * u, head); const float want = layout(s, 27 * u, DWRITE_FONT_WEIGHT_NORMAL, 4000 * u, one).widthIncludingTrailingWhitespace;
    const float left = 16 * u, inner = std::clamp(want + 2 * u, 266 * u, 506 * u); const auto nm = layout(s, (want > 506 * u ? 23 : 27) * u, DWRITE_FONT_WEIGHT_NORMAL, inner, name); if (!head.p || !name.p) return false;
    const u32 w = (u32)std::ceil(left + inner + 16 * u), h = (u32)std::ceil(112 * u); const float W = (float)w, H = (float)h;
    Com<IWICBitmap> bm; if (FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, bm.put()))) return false;
    Com<ID2D1RenderTarget> rt; if (FAILED(d2d->CreateWicBitmapRenderTarget(bm.p, D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), rt.put()))) return false; rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); rt->SetDpi(96, 96);
    Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), b.put()); auto box = [&](float x0, float y0, float x1, float y1, u32 rgb, float a) { b->SetColor(D2D1::ColorF(rgb, a)); rt->FillRectangle(D2D1::RectF(x0, y0, x1, y1), b.p); };
    auto write = [&](Com<IDWriteTextLayout>& l, float x, float y, u32 rgb) { b->SetColor(D2D1::ColorF(rgb, 1)); rt->DrawTextLayout({ x, y }, l.p, b.p, D2D1_DRAW_TEXT_OPTIONS_CLIP); };
    rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0, 0, 0)); box(0, 0, W, H, 0x0A0B0C, 0.80f); box(0, 0, W, 34 * u, 0x000000, 0.35f); box(0, 0, 110 * u, 4 * u, 0xB21C16, 1); box(110 * u, 0, W, 1 * u, 0x5A5A55, 0.6f); box(0, H - 1 * u, W, H, 0x5A5A55, 0.35f);
    write(head, left, 9 * u, 0x96968F); write(name, left, 34 * u + std::max(0.f, (H - 34 * u - nm.height) / 2), 0xE8E8E2);
    if (FAILED(rt->EndDraw())) return false; out.w = w; out.h = h; out.px.resize((size_t)w * h * 4); WICRect r{ 0, 0, (INT)w, (INT)h }; return SUCCEEDED(bm->CopyPixels(&r, w * 4, (UINT)out.px.size(), out.px.data()));
}
#else
static bool paint_notice(const std::string&, float, Picture&) { return false; } // online play is only on Windows (linux/src/online_off.cpp)
#endif
void notice_online(const char* text) {
    static std::atomic<u64> last{ 0 }; const u64 t = GetTickCount64(); if (last && t - last < 6000) return; last = t;
    std::thread([s = std::string(tr(text))] {
        while (!lines()) Sleep(200); Picture p; if (!paint_notice(s, std::max(lines(), 360u) / 1080.f * 1.15f, p)) return;
        std::unique_lock g(toast_lock); toast_cv.wait(g, [] { return !toast_ready.load(); }); toast = std::move(p); toast_always = true; toast_ready = true;
    }).detach();
}
