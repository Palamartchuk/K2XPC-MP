#include "ui.h"
#include "sdl_start.h"
#include "pads.h"
#include "../../runtime/src/pad.h"
#include "../../runtime/src/runtime.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

bool Ui::game_mode() { static const bool on = [] { const char* d = getenv("XDG_CURRENT_DESKTOP"); return getenv("GAMESCOPE_WAYLAND_DISPLAY") || (d && !strcmp(d, "gamescope")); }(); return on; }
Ui::Ui(const char* title, bool windowed) {
    SDL_Rect r{ 0, 0, 1280, 800 }; SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &r); const bool whole = game_mode() || (!windowed && r.w <= 1280 && r.h <= 800);
    const float fit = std::min({ 1.f, r.w * .8f / 1280, r.h * .8f / 800 }); const int ww = (int)(1280 * fit), wh = (int)(800 * fit); // the window keeps clear of the title bar and the task bar: 1024x640 on a Deck
    w = SDL_CreateWindow(title, ww, wh, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (whole ? SDL_WINDOW_FULLSCREEN : 0)); if (!w) kz_log("window: %s", SDL_GetError()); else SDL_SetWindowMinimumSize(w, 640, 400); ds4_start(); SDL_ShowCursor();
    keys = windowed && !whole; switched = SDL_GetTicks(); arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT); hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER); // on a desktop the page starts for the mouse
}
bool Ui::full() const { return SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN; }
void Ui::full(bool on) { if (!SDL_SetWindowFullscreen(w, on)) kz_log("window: %s", SDL_GetError()); SDL_SyncWindow(w); over = -1; px = py = -1; down = false; switched = SDL_GetTicks(); changed = true; }
void Ui::people() { keys = true; if (pad) { pad = false; changed = true; SDL_ShowCursor(); } } // the keyboard or the mouse was used
Ui::~Ui() { SDL_ShowCursor(); if (arrow) { SDL_SetCursor(arrow); } if (hand) SDL_DestroyCursor(hand); if (w) SDL_DestroyWindow(w); }
Nav Ui::pads() { // the pads' thread reads them (pads.cpp)
    if (!pad && !keys && ds4_count() + xpad_count() > 0) { pad = changed = true; ps = ds4_count() > 0; }
    PadState s; uint32_t now = 0; for (int i = 0; i < ds4_count() + xpad_count(); i++) { const bool sony = i < ds4_count(); if (!(sony ? ds4_get(i, s) : xpad_get(i - ds4_count(), s))) continue; uint32_t b = 0; if (s.d1 & 0x10 || s.ly < 50) b |= 1; if (s.d1 & 0x40 || s.ly > 205) b |= 2; if (s.d1 & 0x80 || s.lx < 50) b |= 4; if (s.d1 & 0x20 || s.lx > 205) b |= 8; if (s.d2 & 0x40) b |= 16; if (s.d2 & 0x20) b |= 32; if (s.d2 & 0x80) b |= 64; if (s.d1 & 8) b |= 16; if (b) { if (!pad || ps != sony) changed = true; if (!pad) { SDL_HideCursor(); over = -1; way = 0; down = false; } pad = true; ps = sony; } now |= b; }
    static bool primed; static const Ui* whose; if (whose != this) { whose = this; primed = false; } if (!primed) { primed = true; held = now; again = SDL_GetTicks() + 400; return Nav::none; } // what is still held from before does not count here
    const uint32_t fresh = now & ~held; held = now; const uint64_t t = SDL_GetTicks(); if (fresh) again = t + 380; uint32_t use = fresh; if (!use && now & 15 && t >= again) { use = now & 15; again = t + 90; }
    for (int i = 0; i < 7; i++) if (use >> i & 1) return (Nav)(i + 1); return Nav::none;
}
// Tests: KZ_UI_KEYS, one step every 0.7 s. u d l r a b x q: a controller's buttons; '.' waits. Real events: f F11; m a click on the page's last area; e Esc; t Tab; n Enter; j k arrow down and up; p Backspace; h H Home and End;
// + - the wheel up and down; >X,Y; moves the pointer there (page units); @X,Y; moves and clicks; [X,Y; presses; ] releases
void Ui::scripted_input(char what) {
    int iw = 1, ih = 1, pw = 1, ph = 1; SDL_GetWindowSize(w, &iw, &ih); SDL_GetWindowSizeInPixels(w, &pw, &ph); const auto key = [](SDL_Keycode c) { SDL_Event e{}; e.type = SDL_EVENT_KEY_DOWN; e.key.key = c; SDL_PushEvent(&e); };
    const auto pointer = [&](SDL_EventType type, float x, float y) { SDL_Event e{}; e.type = type; const float wx = (ox + x * k) * iw / pw, wy = (oy + y * k) * ih / ph; if (type == SDL_EVENT_MOUSE_MOTION) { e.motion.x = wx; e.motion.y = wy; e.motion.xrel = 20; } else { e.button.button = 1; e.button.clicks = 1; e.button.x = wx; e.button.y = wy; } SDL_PushEvent(&e); };
    static float sx, sy; switch (what) {
    case 'f': key(SDLK_F11); break; case 'e': key(SDLK_ESCAPE); break; case 't': key(SDLK_TAB); break; case 'n': key(SDLK_RETURN); break; case 'j': key(SDLK_DOWN); break; case 'k': key(SDLK_UP); break; case 'p': key(SDLK_BACKSPACE); break; case 'h': key(SDLK_HOME); break; case 'H': key(SDLK_END); break;
    case 'm': { SDL_FRect s{}; if (!links.empty()) s = links.back().r; else if (!spots.empty()) s = spots.back(); else break; pointer(SDL_EVENT_MOUSE_BUTTON_DOWN, s.x + s.w / 2, s.y + s.h / 2); pointer(SDL_EVENT_MOUSE_BUTTON_UP, s.x + s.w / 2, s.y + s.h / 2); break; }
    case '+': case '-': { SDL_Event e{}; e.type = SDL_EVENT_MOUSE_WHEEL; e.wheel.y = what == '+' ? 1.f : -1.f; SDL_PushEvent(&e); break; }
    case '>': case '@': case '[': if (sscanf(script, "%f,%f", &sx, &sy) == 2) { while (*script && *script != ';') script++; if (*script) script++; pointer(SDL_EVENT_MOUSE_MOTION, sx, sy); if (what != '>') pointer(SDL_EVENT_MOUSE_BUTTON_DOWN, sx, sy); if (what == '@') pointer(SDL_EVENT_MOUSE_BUTTON_UP, sx, sy); } break;
    case ']': pointer(SDL_EVENT_MOUSE_BUTTON_UP, sx, sy); break; default: if (strchr("udlrabxq", what)) { pad = changed = true; over = -1; } }
}
Nav Ui::scripted() {
    static uint64_t due = SDL_GetTicks() + 1500; if (!script || !*script || SDL_GetTicks() < due) return Nav::none; due += 700; const char* const all = "udlrabxq"; const char c = *script++; scripted_input(c); const char* const p = strchr(all, c); return p ? (Nav)(p - all + 1) : Nav::none;
}
Nav Ui::next() {
    SDL_Event e; Nav n = Nav::none; hit = -1; typed.clear(); erase = moved = false; wheel = 0; const auto in = [&](const SDL_FRect& r) { return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h; };
    const auto area = [&] { for (size_t i = 0; i < spots.size(); i++) if (in(spots[i])) return (int)i; return -1; }; const auto link = [&] { for (size_t i = 0; i < links.size(); i++) if (in(links[i].r)) return (int)i; return -1; };
    const auto place = [&](float x, float y) { int iw = 1, ih = 1; SDL_GetWindowSize(w, &iw, &ih); int pw = iw, ph = ih; SDL_GetWindowSizeInPixels(w, &pw, &ph); px = (x * pw / std::max(iw, 1) - ox) / k; py = (y * ph / std::max(ih, 1) - oy) / k; };
    if (SDL_WaitEventTimeout(&e, 16)) do {
        switch (e.type) {
        case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: n = Nav::quit; break;
        case SDL_EVENT_WINDOW_EXPOSED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_ENTER_FULLSCREEN: case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: changed = true; break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE: px = py = -1; over = -1; changed = true; break;
        case SDL_EVENT_TEXT_INPUT: typed += e.text.text; changed = true; break;
        case SDL_EVENT_KEY_DOWN: if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && e.key.mod & SDL_KMOD_ALT)) { if (!e.key.repeat && !game_mode()) full(!full()); break; } people(); switch (e.key.key) {
            case SDLK_UP: n = Nav::up; break; case SDLK_DOWN: n = Nav::down; break; case SDLK_LEFT: case SDLK_PAGEUP: n = Nav::left; break; case SDLK_RIGHT: case SDLK_PAGEDOWN: n = Nav::right; break; case SDLK_HOME: n = Nav::first; break; case SDLK_END: n = Nav::last; break;
            case SDLK_RETURN: case SDLK_KP_ENTER: if (!e.key.repeat) n = Nav::ok; break; case SDLK_ESCAPE: if (!e.key.repeat) n = Nav::back; break; case SDLK_TAB: if (!e.key.repeat) n = Nav::extra; break; case SDLK_BACKSPACE: erase = changed = true; n = Nav::parent; break; default: break; } break;
        case SDL_EVENT_MOUSE_MOTION: {
            if (switched && SDL_GetTicks() - switched < 500) break; // the page moved, not the pointer: it must not choose what is now below it
            if (pad) { way += std::abs(e.motion.xrel) + std::abs(e.motion.yrel); if (way < 8) break; people(); } // a nudge of the table does not take the page from the controller
            const int l = link(); place(e.motion.x, e.motion.y); moved = true; if (const int o = area(); o != over) { over = o; changed = true; } if (link() != l || down) changed = true; break; }
        case SDL_EVENT_MOUSE_WHEEL: people(); wheel += e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y; break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: if (e.button.button == SDL_BUTTON_X1) { people(); n = Nav::parent; } if (e.button.button != 1) break; place(e.button.x, e.button.y); if (e.button.clicks > 1 && area() >= 0 && link() < 0 && once) break; /* the second half of a double click: the first one opened the row, this is another page */
            down = true; if (const int l = link(); l >= 0) n = links[l].n; else if ((hit = area()) >= 0) n = Nav::ok; people(); break;
        case SDL_EVENT_MOUSE_BUTTON_UP: if (e.button.button == 1) { down = false; if (e.button.which == SDL_TOUCH_MOUSEID) { px = py = -1; over = -1; } changed = true; } break;
        }
    } while (n == Nav::none && SDL_PollEvent(&e));
    if (const bool p = !pad && (area() >= 0 || link() >= 0); p != pointing) { pointing = p; if (SDL_Cursor* const s = p ? hand : arrow) SDL_SetCursor(s); }
    if (n == Nav::none) n = scripted(); return n != Nav::none ? n : pads();
}
Canvas& Ui::page() {
    int pw = 1280, ph = 800; SDL_GetWindowSizeInPixels(w, &pw, &ph); k = std::min(pw / 1280.f, ph / 800.f); ox = (pw - 1280 * k) / 2; oy = (ph - 800 * k) / 2;
    if (!c || c->w != pw || c->h != ph) { // the background: nearly black, with the warm light of the game's menus from the upper right
        c = std::make_unique<Canvas>(pw, ph); back.resize(c->px.size()); uint32_t noise = 1;
        for (int y = 0; y < ph; y++) for (int x = 0; x < pw; x++) { const float u = x / (float)pw, v = y / (float)ph, d = std::hypot((u - .86f) * 1.25f, v + .12f), g = std::exp(-d * d * 3.2f), low = std::exp(-std::pow((v - 1.05f) * 3, 2.f)) * .25f; noise = noise * 1664525 + 1013904223; const float n = (noise >> 24) / 255.f - .5f; uint8_t* p = &back[((size_t)y * pw + x) * 4];
            const float r = 11 + 74 * g + 10 * low, gr = 12 + 46 * g + 11 * low, b = 13 + 14 * g + 12 * low; p[0] = (uint8_t)std::clamp(b + n, 0.f, 255.f); p[1] = (uint8_t)std::clamp(gr + n, 0.f, 255.f); p[2] = (uint8_t)std::clamp(r + n, 0.f, 255.f); p[3] = 255; } }
    memcpy(c->px.data(), back.data(), back.size()); spots.clear(); links.clear(); return *c;
}
// The page is drawn by the processor. SDL would show it with OpenGL, and on X11 the program ends where that does not work, so there it goes without; Wayland has no other way in SDL.
void Ui::show() {
    static const bool plain = [] { const char* d = SDL_GetCurrentVideoDriver(); return d && !strcmp(d, "x11") && SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0"); }(); (void)plain;
    changed = false; SDL_Surface* s = SDL_GetWindowSurface(w); if (!s) { static bool told; if (!told) { told = true; kz_log("window: no picture: %s", SDL_GetError()); } return; } if (SDL_Surface* m = SDL_CreateSurfaceFrom(c->w, c->h, SDL_PIXELFORMAT_XRGB8888, c->px.data(), c->w * 4)) { SDL_BlitSurface(m, nullptr, s, nullptr); SDL_DestroySurface(m); } SDL_UpdateWindowSurface(w); if (const char* e = getenv("KZ_UI_OUT")) if (FILE* f = fopen(e, "wb")) { fwrite(&c->w, 4, 1, f); fwrite(&c->h, 4, 1, f); fwrite(c->px.data(), 1, c->px.size(), f); fclose(f); } } // tests
void Ui::text(Face f, float size, float x, float y, const std::wstring& s, uint32_t rgb, float a) { c->text(f, size * k, ox + x * k, oy + y * k, s, rgb, a); }
float Ui::wide(Face f, float size, const std::wstring& s) { return text_measure(f, size * k, s).w / k; }
void Ui::box(float x0, float y0, float x1, float y1, uint32_t rgb, float a) { c->box(ox + x0 * k, oy + y0 * k, ox + x1 * k, oy + y1 * k, rgb, a); }
float Ui::lines(Face f, float size, float x, float y, float room, int most, const std::wstring& s, uint32_t rgb) { std::wstring part; auto put = [&](const std::wstring& p) { for (auto& l : text_wrap(f, size * k, p, room * k, most)) { if (most-- <= 0) return; text(f, size, x, y, l, rgb); y += size * 1.36f; } }; for (size_t a = 0; a <= s.size() && most > 0;) { const size_t e = std::min(s.find(L'\n', a), s.size()); if (e > a) put(s.substr(a, e - a)); a = e + 1; } return y; }
void Ui::key(float& x, float y, Nav n, const std::wstring& what, bool main, const wchar_t* named) {
    if (!pad) { // a button to click, its key small beside the words
        const std::wstring kn = named ? named : n == Nav::ok ? L"ENTER" : n == Nav::back ? L"ESC" : n == Nav::parent ? L"BACKSPACE" : n == Nav::extra ? L"TAB" : L""; const float ww = wide(Face::bold, 18, what), kw = kn.empty() ? 0 : wide(Face::regular, 14, kn) + 14, all = ww + kw + 36, y0 = y - 6, y1 = y + 34; const bool lit = on(x, y0, x + all, y1);
        box(x, y0, x + all, y1, main ? UI_RED : 0x55554F, main ? lit ? 1.f : .8f : lit ? .95f : .5f); box(x, y1 - 2, x + all, y1, main || lit ? UI_WHITE : UI_GREY, lit ? .9f : .35f); text(Face::bold, 18, x + 18, y + 1, what, UI_WHITE); if (kw) text(Face::regular, 14, x + 32 + ww, y + 5, kn, main ? 0xF0C9C5 : UI_GREY);
        links.push_back({ { x, y0, all, y1 - y0 }, n }); x += all + 14; return; }
    const float x0 = x;
    struct K { const wchar_t* pad, * sony, * keys; uint32_t rgb, sony_rgb; }; const K t = n == Nav::ok ? K{ L"A", L"\x2715", L"ENTER", 0x6FBF4B, 0x8AA6E0 } : n == Nav::back ? K{ L"B", L"\x25CB", L"ESC", 0xE0523F, 0xE0707A } : K{ L"X", L"\x25A1", L"TAB", 0x4E8FE0, 0xD894C8 }; const std::wstring name = pad ? ps ? t.sony : t.pad : t.keys;
    const float nw = std::max(wide(Face::bold, 18, name) + 16, 30.f); box(x, y, x + nw, y + 30, 0x000000, .55f); box(x, y + 28, x + nw, y + 30, pad ? ps ? t.sony_rgb : t.rgb : UI_GREY); text(Face::bold, 18, x + (nw - wide(Face::bold, 18, name)) / 2, y + 2, name, pad ? ps ? t.sony_rgb : t.rgb : UI_WHITE); x += nw + 10; text(Face::regular, 18, x, y + 2, what, UI_GREY); x += wide(Face::regular, 18, what) + 30; links.push_back({ { x0, y, x - 30 - x0, 30 }, n }); // a finger can press it
}
void Ui::typing(bool on) { if (on) SDL_StartTextInput(w); else SDL_StopTextInput(w); }
void Ui::picture(const std::vector<uint8_t>& png, float x, float y, float pw, float ph) { c->picture(png, (int)(ox + x * k), (int)(oy + y * k), (int)(pw * k), (int)(ph * k)); }
