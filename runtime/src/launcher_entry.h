// Typing inside the launcher's window: a line of text with a keyboard drawn under it, for a controller or the mouse; a real keyboard types straight into it.
// One at a time. launcher.cpp passes keys, clicks and buttons on while it is open and draws it in place of the page's texts.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace entry {
struct Ask {
    std::wstring prompt, hint, value; size_t limit = 64; std::string why; // why: a sentence shown at once, as if `problem` had said it: why this is asked again
    bool suggested = false;                                        // value is only a proposal: the first letter typed takes its place
    bool secret = false, spaces = false, symbols = false;          // dots instead of letters; what else can be typed than letters, digits, - _ .
    std::function<std::string(const std::string&)> problem;        // a sentence for the player; empty: right. The text is UTF-8, without spaces around it
    std::function<void(const std::string&)> done;                  // may open the next one
    std::function<void()> cancel;
};
using Cell = std::function<void(const std::wstring& text, float x0, float y0, float x1, float y1, int look)>; // 0: a key, 1: the chosen key, 2: the line being typed

void open(Ask a);
void close();                                                      // without done or cancel
bool on();
bool keys_chosen();                                                // a key of the drawn keyboard is chosen, not a button below it
void letter(wchar_t c);                                            // WM_CHAR
bool steer(int dx, int dy);                                        // false: it goes on to the buttons, or stays with them
void press();                                                      // the chosen key (A of a controller)
void erase();
void accept();                                                     // DONE
void cancel();
bool click(float x, float y, bool down);                           // true: it was on a key
std::wstring state();                                              // everything shown that can change
void draw(const std::function<void(const std::wstring&, uint32_t)>& say, const Cell& cell, float& y);
}
