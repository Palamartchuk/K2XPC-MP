// Text and simple shapes on the CPU for the parts that Windows' own drawing does on Windows (counter, trophies, key caps, pause screen, launcher), and glyph outlines for cellFont.
// FreeType draws; the installed fonts are found with the system's own fontconfig, which every desktop has. A character that a font lacks comes from the next one that has it.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class Face { condensed, condensed_bold, regular, bold, narrow_bold }; // stand-ins for Bahnschrift Condensed (light and semi-bold), Arial, Arial bold, Arial Narrow bold
struct Canvas { // premultiplied BGRA, top row first
    int w = 0, h = 0; std::vector<uint8_t> px;
    Canvas(int w, int h) : w(w), h(h), px((size_t)w * h * 4) {}
    void box(float x0, float y0, float x1, float y1, uint32_t rgb, float a = 1);      // edges between pixels are soft
    void text(Face f, float size, float x, float top, const std::wstring& s, uint32_t rgb, float a = 1); // top: of the line, as wide and high as text_measure says
    bool picture(const std::vector<uint8_t>& png, int x, int y, int size, int high = 0); // size x size (or x high), over what is there
};
struct TextSize { float w = 0, h = 0, base = 0; };                                   // base: from the top of the line to the base line
TextSize text_measure(Face f, float size, const std::wstring& s);                    // size: of the em, in pixels
std::vector<std::wstring> text_wrap(Face f, float size, const std::wstring& s, float room, int lines); // at spaces (CJK: anywhere); what does not fit ends with ...
bool png_scaled(const std::vector<uint8_t>& png, int size, std::vector<uint8_t>& bgra, int high = 0); // size x size, premultiplied
struct GlyphOutline { float w = 0, h = 0, left = 0, top = 0, advance = 0; struct Pt { float x, y; uint8_t on; }; std::vector<Pt> pts; std::vector<uint16_t> ends; };
bool glyph_outline(uint32_t ch, int em, GlyphOutline& g);                            // quadratic, y up, units of 1/em; false: no font has it
