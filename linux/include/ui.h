// Pages for the setup screen and the dialogs: drawn on the CPU (canvas.h) at 1280x800 and scaled to the window, steered with a controller, the keyboard, the mouse or a finger. On the window's thread only.
#pragma once
#include "canvas.h"
#include <SDL3/SDL.h>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>
enum class Nav { none, up, down, left, right, ok, back, extra, quit, parent, first, last }; // extra: X on an Xbox pad and the Deck, square on a PlayStation one, TAB. parent: Backspace and the mouse's back button; first, last: Home and End
constexpr uint32_t UI_WHITE = 0xEDEDE6, UI_GREY = 0x9C9C94, UI_DIM = 0x5F5F59, UI_RED = 0xC4251C, UI_GREEN = 0x8FE6A4, UI_AMBER = 0xFFD56A, UI_BAD = 0xFF9484;
struct Ui {
    explicit Ui(const char* title, bool windowed = false); ~Ui(); bool ok() const { return w != nullptr; } // windowed: a window on a desktop, whatever the display's size; Game Mode is always full screen
    bool full() const; void full(bool on); static bool game_mode();     // full screen or a window; F11 and Alt+Enter switch too. game_mode: Steam's, where gamescope gives every window the whole display
    Nav next();                                // what the player did since; none at the latest after 1/60 s
    Canvas& page();                            // an empty page; then draw, then show
    void show();
    float k = 1, ox = 0, oy = 0;               // from the 1280x800 page to pixels
    void text(Face f, float size, float x, float y, const std::wstring& s, uint32_t rgb, float a = 1); float wide(Face f, float size, const std::wstring& s);
    float lines(Face f, float size, float x, float y, float room, int most, const std::wstring& s, uint32_t rgb); // wrapped; the y below it
    void box(float x0, float y0, float x1, float y1, uint32_t rgb, float a = 1);
    void picture(const std::vector<uint8_t>& png, float x, float y, float wide, float high);
    void key(float& x, float y, Nav n, const std::wstring& what, bool main = false, const wchar_t* named = nullptr); // with a controller: the button's name in its colour and what it does. With mouse or keyboard: a button to click, with its key (or `named`). x moves on; main: the one that matters
    bool on(float x0, float y0, float x1, float y1) const { return !pad && px >= x0 && px < x1 && py >= y0 && py < y1; } // the pointer is there
    int hit = -1; std::vector<SDL_FRect> spots; // areas the pointer can press, in page units: next() gives ok with `hit` = which one, and `over` is the one under the pointer
    int over = -1; bool moved = false, down = false; float px = -1, py = -1, wheel = 0; // the pointer: moved since the last next(), pressed, where on the page, notches turned (up: positive)
    std::string typed; bool erase = false; void typing(bool on); // text from a keyboard, real or on the screen
    bool ps = false, pad = false, keys = false;              // how the page looks: a controller was used last (pad; ps: a PlayStation one), or it is there in Game Mode or over the game and neither keyboard nor mouse was used (keys)
    bool once = false;                         // a click on an area opens it: the second click of a double click must not count
    bool changed = true;                       // the window has to be drawn again
private:
    SDL_Window* w = nullptr; std::unique_ptr<Canvas> c; std::vector<uint8_t> back; uint32_t held = 0; uint64_t again = 0, switched = 0; float way = 0; struct Link { SDL_FRect r; Nav n; }; std::vector<Link> links; SDL_Cursor* arrow = nullptr, * hand = nullptr; bool pointing = false; const char* script = getenv("KZ_UI_KEYS"); Nav pads(); void people(); void scripted_input(char what); Nav scripted();
};
