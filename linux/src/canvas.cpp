#include "canvas.h"
#include "../../runtime/src/port_text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <dlfcn.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_MULTIPLE_MASTERS_H
#include FT_BITMAP_H
#include <map>
#include <mutex>
#include <png.h>
#include <set>

void kz_log(const char* fmt, ...);
static std::mutex lock;                                                              // FreeType's faces belong to one thread at a time
static FT_Library lib;

// ---- finding fonts
namespace fc {
#define F(n) static decltype(&::n) n
F(FcInit); F(FcPatternCreate); F(FcPatternDestroy); F(FcPatternAddString); F(FcPatternAddInteger); F(FcPatternAddBool); F(FcConfigSubstitute); F(FcDefaultSubstitute); F(FcFontSort); F(FcFontSetDestroy); F(FcPatternGetString); F(FcPatternGetInteger); F(FcPatternGetCharSet); F(FcCharSetHasChar);
#undef F
static bool load() {
    static const bool ok = [] { void* h = dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL); if (!h) { kz_log("text: fontconfig is not installed (%s)", dlerror()); return false; } bool all = true;
#define F(n) all &= (n = (decltype(n))dlsym(h, #n)) != nullptr
        F(FcInit); F(FcPatternCreate); F(FcPatternDestroy); F(FcPatternAddString); F(FcPatternAddInteger); F(FcPatternAddBool); F(FcConfigSubstitute); F(FcDefaultSubstitute); F(FcFontSort); F(FcFontSetDestroy); F(FcPatternGetString); F(FcPatternGetInteger); F(FcPatternGetCharSet); F(FcCharSetHasChar);
#undef F
        return all && FcInit(); }(); return ok;
}
}
struct Font { std::string file; int index = 0, width = 100; FT_Face face = nullptr; float narrow = 1; bool tried = false; };
struct Family { FcFontSet* set = nullptr; std::vector<Font> fonts; int weight, width; };  // in fontconfig's order of preference
static Family& family(Face f) {
    const int l = text_lang(), han = l == LANG_JA ? 1 : l == LANG_KO ? 2 : l == LANG_ZH ? 3 : 0; static Family all[5][4]; Family& a = all[(int)f][han]; static bool made[5][4]; if (made[(int)f][han]) return a; made[(int)f][han] = true; // Chinese and Japanese write some characters differently
    const bool thin = f == Face::condensed || f == Face::condensed_bold || f == Face::narrow_bold; a.width = thin ? 75 : 100; a.weight = f == Face::condensed ? FC_WEIGHT_BOOK : f == Face::condensed_bold ? FC_WEIGHT_DEMIBOLD : f == Face::regular ? FC_WEIGHT_REGULAR : FC_WEIGHT_BOLD;
    if (!lib && FT_Init_FreeType(&lib)) return a; if (!fc::load()) return a;
    FcPattern* p = fc::FcPatternCreate(); for (const char* n : { "Bahnschrift", "Noto Sans", "Open Sans", "Liberation Sans", "DejaVu Sans", "sans-serif" }) fc::FcPatternAddString(p, FC_FAMILY, (const FcChar8*)n);
    fc::FcPatternAddInteger(p, FC_WEIGHT, a.weight); fc::FcPatternAddInteger(p, FC_WIDTH, a.width); fc::FcPatternAddInteger(p, FC_SLANT, FC_SLANT_ROMAN); fc::FcPatternAddBool(p, FC_SCALABLE, FcTrue);
    static const char* const tags[] = { "en", "ja", "ko", "zh-cn" }; fc::FcPatternAddString(p, FC_LANG, (const FcChar8*)tags[han]);
    fc::FcConfigSubstitute(nullptr, p, FcMatchPattern); fc::FcDefaultSubstitute(p); FcResult r; a.set = fc::FcFontSort(nullptr, p, FcTrue, nullptr, &r); fc::FcPatternDestroy(p); if (!a.set) return a;
    for (int i = 0; i < a.set->nfont; i++) { FcChar8* file; int ix = 0, w = 100; Font t; if (fc::FcPatternGetString(a.set->fonts[i], FC_FILE, 0, &file) == FcResultMatch) { t.file = (const char*)file; if (fc::FcPatternGetInteger(a.set->fonts[i], FC_INDEX, 0, &ix) == FcResultMatch) t.index = ix; if (fc::FcPatternGetInteger(a.set->fonts[i], FC_WIDTH, 0, &w) == FcResultMatch) t.width = w; } a.fonts.push_back(t); }
    if (!a.fonts.empty()) kz_log("text: %s, width %d, for %s", a.fonts[0].file.c_str(), a.fonts[0].width, f == Face::condensed ? "condensed" : f == Face::condensed_bold ? "condensed bold" : f == Face::regular ? "regular" : f == Face::bold ? "bold" : "narrow bold");
    return a;
}
static FT_Face open_font(Family& a, Font& t) {
    if (t.tried) return t.face; t.tried = true; if (t.file.empty() || FT_New_Face(lib, t.file.c_str(), t.index, &t.face)) { t.face = nullptr; return nullptr; }
    if (FT_HAS_MULTIPLE_MASTERS(t.face) && !(t.index >> 16)) { // a variable font: set the weight and, where it has one, the width
        FT_MM_Var* v; if (!FT_Get_MM_Var(t.face, &v)) { std::vector<FT_Fixed> c(v->num_axis); for (unsigned i = 0; i < v->num_axis; i++) { c[i] = v->axis[i].def; if (v->axis[i].tag == FT_MAKE_TAG('w', 'g', 'h', 't')) c[i] = std::clamp<FT_Fixed>((a.weight >= FC_WEIGHT_BOLD ? 700 : a.weight >= FC_WEIGHT_DEMIBOLD ? 600 : 400) << 16, v->axis[i].minimum, v->axis[i].maximum); if (v->axis[i].tag == FT_MAKE_TAG('w', 'd', 't', 'h')) { c[i] = std::clamp<FT_Fixed>(a.width << 16, v->axis[i].minimum, v->axis[i].maximum); t.width = (int)(c[i] >> 16); } } FT_Set_Var_Design_Coordinates(t.face, v->num_axis, c.data()); FT_Done_MM_Var(lib, v); }
    }
    if (t.width > a.width + 10) t.narrow = .8f; return t.face;                       // no condensed one installed: made narrower
}
static Font* font_for(Family& a, uint32_t ch) {
    static std::map<std::pair<Family*, uint32_t>, Font*> kept; auto [it, fresh] = kept.emplace(std::make_pair(&a, ch), nullptr); if (!fresh) return it->second;
    for (size_t i = 0; i < a.fonts.size(); i++) { FcCharSet* cs; if (fc::FcPatternGetCharSet(a.set->fonts[i], FC_CHARSET, 0, &cs) != FcResultMatch || !fc::FcCharSetHasChar(cs, ch)) continue; FT_Face f = open_font(a, a.fonts[i]); if (f && FT_IS_SCALABLE(f) && FT_Get_Char_Index(f, ch)) return it->second = &a.fonts[i]; }
    return nullptr;
}

// ---- text
static bool size_font(Font* f, float size) { return !FT_Set_Char_Size(f->face, 0, (FT_F26Dot6)std::lround(size * 64), 72, 72); }
static TextSize measure(Family& a, float size, const std::wstring& s) {
    TextSize z; Font* main = font_for(a, 'M'); if (!main || !size_font(main, size)) return z; const auto& m = main->face->size->metrics; z.base = m.ascender / 64.f; z.h = (m.ascender - m.descender) / 64.f;
    for (wchar_t c : s) if (Font* f = font_for(a, (uint32_t)c)) if (size_font(f, size) && !FT_Load_Char(f->face, (FT_ULong)c, FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING)) z.w += f->face->glyph->linearHoriAdvance / 65536.f * f->narrow;
    return z;
}
TextSize text_measure(Face f, float size, const std::wstring& s) { std::lock_guard g(lock); return measure(family(f), size, s); }
static inline void over(uint8_t* p, uint32_t rgb, float a) { const float k = 1 - a; p[0] = (uint8_t)(p[0] * k + (rgb & 255) * a + .5f); p[1] = (uint8_t)(p[1] * k + (rgb >> 8 & 255) * a + .5f); p[2] = (uint8_t)(p[2] * k + (rgb >> 16 & 255) * a + .5f); p[3] = (uint8_t)(p[3] * k + 255 * a + .5f); }
void Canvas::text(Face fc, float size, float x, float top, const std::wstring& s, uint32_t rgb, float a) {
    std::lock_guard g(lock); Family& fam = family(fc); const float base = std::round(top + measure(fam, size, L"").base);
    for (wchar_t c : s) {
        Font* f = font_for(fam, (uint32_t)c); if (!f || !size_font(f, size)) continue; FT_Face t = f->face; if (FT_Load_Char(t, (FT_ULong)c, FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING) || t->glyph->format != FT_GLYPH_FORMAT_OUTLINE) continue; const float adv = t->glyph->linearHoriAdvance / 65536.f * f->narrow;
        FT_Matrix m{ (FT_Fixed)(f->narrow * 65536), 0, 0, 65536 }; FT_Outline_Transform(&t->glyph->outline, &m); const int ix = (int)std::floor(x); FT_Outline_Translate(&t->glyph->outline, (FT_Pos)((x - ix) * 64), 0);
        if (!FT_Render_Glyph(t->glyph, FT_RENDER_MODE_NORMAL)) { const FT_Bitmap& b = t->glyph->bitmap; const int px0 = ix + t->glyph->bitmap_left, py0 = (int)base - t->glyph->bitmap_top;
            for (int j = 0; j < (int)b.rows; j++) for (int i = 0; i < (int)b.width; i++) { const int X = px0 + i, Y = py0 + j; if (X < 0 || Y < 0 || X >= w || Y >= h) continue; if (const uint8_t v = b.buffer[j * b.pitch + i]) over(&px[((size_t)Y * w + X) * 4], rgb, v / 255.f * a); } }
        x += adv;
    }
}
static bool cjk(wchar_t c) { return (c >= 0x2E80 && c < 0xA4D0) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFF0); }
std::vector<std::wstring> text_wrap(Face f, float size, const std::wstring& s, float room, int lines) {
    std::vector<std::wstring> o; std::wstring rest = s; auto wide = [&](const std::wstring& t) { return text_measure(f, size, t).w; };
    while (!rest.empty()) {
        if (wide(rest) <= room) { o.push_back(rest); break; } const bool last = (int)o.size() + 1 >= lines; size_t n = 0, cut = 0;
        const float r = last ? room - wide(L"\u2026") : room; for (n = 1; n <= rest.size() && wide(rest.substr(0, n)) <= r; n++) if (n < rest.size() && (rest[n] == L' ' || cjk(rest[n - 1]) || rest[n - 1] == L'-')) cut = n; n--;
        if (last) { o.push_back(rest.substr(0, std::max<size_t>(n, 1)) + L"\u2026"); break; } if (!cut) cut = std::max<size_t>(n, 1); o.push_back(rest.substr(0, cut)); while (cut < rest.size() && rest[cut] == L' ') cut++; rest.erase(0, cut);
    }
    return o;
}
void Canvas::box(float x0, float y0, float x1, float y1, uint32_t rgb, float a) {
    x0 = std::max(x0, 0.f); y0 = std::max(y0, 0.f); x1 = std::min(x1, (float)w); y1 = std::min(y1, (float)h); if (x1 <= x0 || y1 <= y0) return; auto part = [](float a, float b, int i) { return std::min(b, i + 1.f) - std::max(a, (float)i); };
    for (int y = (int)y0; y < (int)std::ceil(y1); y++) { const float v = part(y0, y1, y); for (int x = (int)x0; x < (int)std::ceil(x1); x++) if (const float c = v * part(x0, x1, x) * a; c > 0) over(&px[((size_t)y * w + x) * 4], rgb, c); }
}

// ---- pictures
bool png_scaled(const std::vector<uint8_t>& png, int size, std::vector<uint8_t>& o, int high) { // each pixel is the mean of what it covers; enlarged: between the four nearest
    if (png.empty() || size <= 0) return false; if (!high) high = size; png_image im{}; im.version = PNG_IMAGE_VERSION; if (!png_image_begin_read_from_memory(&im, png.data(), png.size())) return false; im.format = PNG_FORMAT_BGRA; if (im.width > 4096 || im.height > 4096) { png_image_free(&im); return false; }
    std::vector<uint8_t> s(PNG_IMAGE_SIZE(im)); if (!png_image_finish_read(&im, nullptr, s.data(), 0, nullptr)) { png_image_free(&im); return false; } const int sw = (int)im.width, sh = (int)im.height; o.assign((size_t)size * high * 4, 0);
    for (size_t i = 0; i < s.size(); i += 4) for (int c = 0; c < 3; c++) s[i + c] = (uint8_t)((s[i + c] * s[i + 3] + 127) / 255);
    const float kx = (float)sw / size, ky = (float)sh / high, rx = std::max(kx, 1.f), ry = std::max(ky, 1.f);
    for (int y = 0; y < high; y++) for (int x = 0; x < size; x++) {
        const float cx = (x + .5f) * kx - .5f, cy = (y + .5f) * ky - .5f; float sum[4] = {}, all = 0;
        for (int j = (int)std::ceil(cy - ry); j <= (int)std::floor(cy + ry); j++) for (int i = (int)std::ceil(cx - rx); i <= (int)std::floor(cx + rx); i++) { const float k = (1 - std::fabs(i - cx) / rx) * (1 - std::fabs(j - cy) / ry); if (k <= 0) continue; const uint8_t* p = &s[((size_t)std::clamp(j, 0, sh - 1) * sw + std::clamp(i, 0, sw - 1)) * 4]; for (int c = 0; c < 4; c++) sum[c] += p[c] * k; all += k; }
        for (int c = 0; c < 4; c++) o[((size_t)y * size + x) * 4 + c] = (uint8_t)std::clamp(sum[c] / all + .5f, 0.f, 255.f);
    }
    return true;
}
bool Canvas::picture(const std::vector<uint8_t>& png, int x0, int y0, int size, int high) {
    if (!high) high = size; std::vector<uint8_t> p; if (!png_scaled(png, size, p, high)) return false;
    for (int y = 0; y < high; y++) for (int x = 0; x < size; x++) { const int X = x0 + x, Y = y0 + y; if (X < 0 || Y < 0 || X >= w || Y >= h) continue; const uint8_t* s = &p[((size_t)y * size + x) * 4]; uint8_t* d = &px[((size_t)Y * w + X) * 4]; for (int c = 0; c < 4; c++) d[c] = (uint8_t)std::min(255, s[c] + d[c] * (255 - s[3]) / 255); }
    return true;
}

// ---- outlines
namespace { struct Walk { GlyphOutline* g; FT_Vector at; size_t first; bool open; }; }
bool glyph_outline(uint32_t ch, int em, GlyphOutline& g) {
    std::lock_guard l(lock); Family& a = family(Face::regular); Font* f = font_for(a, ch); if (!f || FT_Load_Char(f->face, ch, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP)) return false; const auto* s = f->face->glyph; if (s->format != FT_GLYPH_FORMAT_OUTLINE) return false; g = {}; const float k = (float)em / f->face->units_per_EM;
    g.advance = s->metrics.horiAdvance * k; g.left = s->metrics.horiBearingX * k; g.top = s->metrics.horiBearingY * k; g.w = s->metrics.width * k; g.h = s->metrics.height * k;
    auto close = [](Walk& w) { auto& p = w.g->pts; if (!w.open) return; while (p.size() > w.first + 1 && p.back().on && p.back().x == p[w.first].x && p.back().y == p[w.first].y) p.pop_back(); w.g->ends.push_back((uint16_t)(p.size() - 1)); w.open = false; }; static thread_local decltype(close)* end; end = &close;
    static thread_local float scale; scale = k; auto put = [](Walk& w, float x, float y, uint8_t on) { w.g->pts.push_back({ x * scale, y * scale, on }); }; static thread_local decltype(put)* add; add = &put;
    FT_Outline_Funcs fn{}; fn.move_to = [](const FT_Vector* to, void* u) { auto& w = *(Walk*)u; (*end)(w); w.first = w.g->pts.size(); w.open = true; (*add)(w, (float)to->x, (float)to->y, 1); w.at = *to; return 0; };
    fn.line_to = [](const FT_Vector* to, void* u) { auto& w = *(Walk*)u; (*add)(w, (float)to->x, (float)to->y, 1); w.at = *to; return 0; };
    fn.conic_to = [](const FT_Vector* c, const FT_Vector* to, void* u) { auto& w = *(Walk*)u; (*add)(w, (float)c->x, (float)c->y, 0); (*add)(w, (float)to->x, (float)to->y, 1); w.at = *to; return 0; };
    fn.cubic_to = [](const FT_Vector* c1, const FT_Vector* c2, const FT_Vector* to, void* u) { // CFF fonts (Noto Sans CJK): each cubic as four quadratics, which differ from it by less than a unit
        auto& w = *(Walk*)u; const double x0 = w.at.x, y0 = w.at.y, x1 = c1->x, y1 = c1->y, x2 = c2->x, y2 = c2->y, x3 = to->x, y3 = to->y; auto at = [](double a, double b, double c, double d, double t) { const double s = 1 - t; return s * s * s * a + 3 * s * s * t * b + 3 * s * t * t * c + t * t * t * d; }; auto slope = [](double a, double b, double c, double d, double t) { const double s = 1 - t; return 3 * (s * s * (b - a) + 2 * s * t * (c - b) + t * t * (d - c)); };
        for (int i = 0; i < 4; i++) { const double t0 = i / 4., t1 = (i + 1) / 4., h = t1 - t0, ax = at(x0, x1, x2, x3, t0), ay = at(y0, y1, y2, y3, t0), bx = at(x0, x1, x2, x3, t1), by = at(y0, y1, y2, y3, t1), dx = slope(x0, x1, x2, x3, t0) - slope(x0, x1, x2, x3, t1), dy = slope(y0, y1, y2, y3, t0) - slope(y0, y1, y2, y3, t1); (*add)(w, (float)((ax + bx) / 2 + h * dx / 4), (float)((ay + by) / 2 + h * dy / 4), 0); (*add)(w, (float)bx, (float)by, 1); }
        w.at = *to; return 0; };
    Walk w{ &g, {}, 0, false }; FT_Outline o = s->outline; if (o.n_contours && FT_Outline_Decompose(&o, &fn, &w)) return false; close(w); return true;
}
