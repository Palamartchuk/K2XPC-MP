// Keyboard and mouse on Linux, part of kbm.cpp: SDL's events. In the game the mouse is taken by the window and gives its plain counts (relative mode); in menus it is a pointer.
#include <SDL3/SDL.h>
namespace rsx { extern void (*kz_window_event)(SDL_Window*, const SDL_Event&); extern void (*kz_window_tick)(SDL_Window*); } // window.inc
static SDL_Cursor* own_cursor; static bool captured;
static SDL_Cursor* make_cursor(int size) { std::vector<u32> px((size_t)size * size); cursor_pixels(size, px.data()); for (u32& p : px) { const u32 a = p >> 24; if (a) p = a << 24 | std::min((p >> 16 & 255) * 255 / a, 255u) << 16 | std::min((p >> 8 & 255) * 255 / a, 255u) << 8 | std::min((p & 255) * 255 / a, 255u); } // SDL takes colours that are not multiplied by the alpha
    SDL_Surface* s = SDL_CreateSurfaceFrom(size, size, SDL_PIXELFORMAT_ARGB8888, px.data(), size * 4); if (!s) return nullptr; SDL_Cursor* c = SDL_CreateColorCursor(s, 2 * size / 28, 2 * size / 28); SDL_DestroySurface(s); return c; }
static int key_of(SDL_Scancode s) { // the place on a PC keyboard: its scan code, +0x100 for the extended keys
    static const u16 t[] = { 0, 0, 0, 0, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C, // A to Z
        2, 3, 4, 5, 6, 7, 8, 9, 0x0A, 0x0B, 0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3A, // 1 to 0, enter .. caps lock
        0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58, 0x137, 0x46, 0, 0x152, 0x147, 0x149, 0x153, 0x14F, 0x151, 0x14D, 0x14B, 0x150, 0x148, // F1 .. up
        0x145, 0x135, 0x37, 0x4A, 0x4E, 0x11C, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49, 0x52, 0x53, 0x56, 0x15D }; // the number pad, the key beside the left shift, menu
    static_assert(sizeof t / sizeof *t == 102); if (s < 102) return t[s];
    switch (s) { case SDL_SCANCODE_LCTRL: return 0x1D; case SDL_SCANCODE_LSHIFT: return 0x2A; case SDL_SCANCODE_LALT: return 0x38; case SDL_SCANCODE_LGUI: return 0x15B; case SDL_SCANCODE_RCTRL: return 0x11D; case SDL_SCANCODE_RSHIFT: return 0x36; case SDL_SCANCODE_RALT: return 0x138; case SDL_SCANCODE_RGUI: return 0x15C; default: return 0; }
}
static char letter_of(int k) { // what the player's layout has at that place, 0: nothing to print
    for (int s = SDL_SCANCODE_A; s < 102; s++) if (key_of((SDL_Scancode)s) == k) { const SDL_Keycode c = SDL_GetKeyFromScancode((SDL_Scancode)s, SDL_KMOD_NONE, false); return c > 32 && c < 127 ? (char)toupper((int)c) : 0; } return 0;
}
static void on_window_event(SDL_Window* w, const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: if (!e.key.repeat) if (const int k = key_of(e.key.scancode)) key_event(k, e.key.down); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: { if (e.button.which == SDL_TOUCH_MOUSEID && in_game()) break; static const int b[] = { 0, KEY_MOUSE1, KEY_MOUSE3, KEY_MOUSE2, KEY_MOUSE4, KEY_MOUSE5 }; if (e.button.button < 6 && e.button.button) key_event(b[e.button.button], e.button.down); break; }
    case SDL_EVENT_MOUSE_WHEEL: { static float rest; rest += e.wheel.y; for (; rest >= 1; rest--) key_event(KEY_WHEEL_UP, true); for (; rest <= -1; rest++) key_event(KEY_WHEEL_DOWN, true); break; }
    case SDL_EVENT_MOUSE_MOTION: {
        if (captured) { static float rx, ry; rx += e.motion.xrel; ry += e.motion.yrel; const int x = (int)rx, y = (int)ry; rx -= x; ry -= y; mouse_event(x, y); break; }
        int iw = 0, ih = 0; SDL_GetWindowSize(w, &iw, &ih); const float ww = (float)iw, wh = (float)ih, shape = picture_shape(), pw = std::min(ww, wh * shape), k = std::min(pw / 1280, pw / shape / 720); if (k <= 0) break; // the menus stand on a 16:9 page in the middle of the picture
        const float x = (e.motion.x - (ww - 1280 * k) / 2) / k, y = (e.motion.y - (wh - 720 * k) / 2) / k; if (x != cursor_x || y != cursor_y) { cursor_x = x; cursor_y = y; cursor_moves++; } break; }
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: { const int size = std::min(std::max(e.window.data2 * 34 / 1080, 28), 96); if (static int was; size != was && e.window.data2) { was = size; SDL_Cursor* old = own_cursor; own_cursor = make_cursor(size); if (own_cursor) SDL_SetCursor(own_cursor); if (old) SDL_DestroyCursor(old); } break; }
    case SDL_EVENT_WINDOW_FOCUS_LOST: release_all(); break;
    }
}
static void on_window_tick(SDL_Window* w) {
    prompts_poll(); const bool want = in_game() && SDL_GetWindowFlags(w) & SDL_WINDOW_INPUT_FOCUS; if (want != captured) { captured = want; SDL_SetWindowRelativeMouseMode(w, want); }
    const bool show = menu_visible() && !in_game() && kbm_active(); if (show != SDL_CursorVisible()) { if (show) SDL_ShowCursor(); else SDL_HideCursor(); } // a player with a controller sees no pointer
}
