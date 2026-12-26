// See launcher_entry.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <utility>
#include <vector>
#include "launcher_entry.h"

namespace entry {
namespace {
constexpr int COLS = 10; constexpr wchar_t SHIFT = 1, DEL = 2, MORE = 3, SPACE = L' ';
bool shown = false; Ask ask; std::string wrong; bool upper = false, marks = false, grid = true; int cx = 0, cy = 1, held = -1; ULONGLONG since = 0; float top = 1e9f;
constexpr float X0 = 544, STEP_X = 65, STEP_Y = 46;
struct Key { wchar_t c; int at, wide; }; // column, and columns taken

std::wstring widen(const std::string& s) { std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
std::string narrow(const std::wstring& t) { std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), s.data(), (int)s.size(), nullptr, nullptr); return s; }
std::vector<std::vector<Key>> layout() {
    static const wchar_t* const plain[] = { L"1234567890", L"qwertyuiop", L"asdfghjkl-", L"zxcvbnm._:" }, * const other[] = { L"1234567890", L"!\"#$%&'()*", L"+,-./:;<=>", L"?@[\\]^_`{|" };
    std::vector<std::vector<Key>> r; for (int n = 0; n < 4; n++) { const wchar_t* l = marks ? other[n] : plain[n]; r.emplace_back(); for (int k = 0; l[k]; k++) r.back().push_back({ upper && !marks ? (wchar_t)towupper(l[k]) : l[k], k, 1 }); }
    r.emplace_back(); int at = 0; auto add = [&](wchar_t c, int w) { r.back().push_back({ c, at, w }); at += w; }; if (!marks) add(SHIFT, 2); if (ask.symbols) add(MORE, 2); if (ask.spaces) add(SPACE, 3); add(DEL, 3); return r;
}
const Key& key_at(const std::vector<Key>& row, int x) { for (auto& k : row) if (x >= k.at && x < k.at + k.wide) return k; return row.back(); }
bool fits(wchar_t c) { return c == L' ' ? ask.spaces : c < 32 || c == 127 ? false : ask.symbols || ask.spaces || (c < 128 && (iswalnum(c) || c == L'-' || c == L'_' || c == L'.' || c == L':')); }
void own() { if (std::exchange(ask.suggested, false)) ask.value.clear(); }
void put(wchar_t c) { if (fits(c)) own(); if (fits(c) && ask.value.size() < ask.limit) { ask.value += c; wrong.clear(); } }
void hit(wchar_t c) { if (c == SHIFT) upper = !upper; else if (c == MORE) marks = !marks; else if (c == DEL) erase(); else put(c); }
std::wstring name(wchar_t c) { return c == SHIFT ? (upper ? L"abc" : L"ABC") : c == MORE ? (marks ? L"abc" : L"#+=") : c == DEL ? L"DELETE" : c == SPACE ? L"SPACE" : std::wstring(1, c); }
void paste() { if (!OpenClipboard(nullptr)) return; if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (const wchar_t* t = (const wchar_t*)GlobalLock(h)) { for (size_t n = 0; t[n] && n < 1000; n++) put(t[n]); GlobalUnlock(h); } CloseClipboard(); }
}
void open(Ask a) { ask = std::move(a); shown = true; grid = !ask.suggested; /* then DONE is chosen, and one button takes it */ wrong = ask.why; upper = marks = false; cx = 0; cy = 1; held = -1; since = GetTickCount64(); }
void close() { shown = false; if (!ask.value.empty()) SecureZeroMemory(ask.value.data(), ask.value.size() * sizeof(wchar_t)); ask = {}; }
bool on() { return shown; }
bool keys_chosen() { return shown && grid; }
void letter(wchar_t c) { if (c == L'\b') erase(); else if (c == 0x16) paste(); else if (c != L' ' || GetTickCount64() - since > 150) put(c); } // not the space that pressed the button which opened this
void erase() { own(); if (!ask.value.empty()) ask.value.pop_back(); wrong.clear(); }
bool steer(int dx, int dy) {
    const auto l = layout(); const int rows = (int)l.size(); if (!grid) { if (dy >= 0) return false; grid = true; cy = rows - 1; return true; }
    if (dx) { const Key& k = key_at(l[cy], cx), & last = l[cy].back(); const int to = dx > 0 ? k.at + k.wide : k.at - 1; cx = to < 0 ? last.at + last.wide - 1 : to >= last.at + last.wide ? 0 : to; }
    if (dy && cy + dy >= rows) { grid = false; return false; } cy = std::clamp(cy + dy, 0, rows - 1); return true;
}
void press() { if (grid) hit(key_at(layout()[cy], cx).c); }
void accept() {
    std::wstring t = ask.value; t.erase(0, t.find_first_not_of(L" \t")); t.erase(t.find_last_not_of(L" \t") + 1); std::string s = narrow(t);
    if (ask.problem) if (wrong = ask.problem(s); !wrong.empty()) return; auto f = std::move(ask.done); close(); if (f) f(s); if (!s.empty()) SecureZeroMemory(s.data(), s.size());
}
void cancel() { auto f = std::move(ask.cancel); close(); if (f) f(); }
bool click(float x, float y, bool down) {
    if (!shown || y < top || x < X0) return false; const auto l = layout(); const int r = (int)((y - top) / STEP_Y), c = (int)((x - X0) / STEP_X); if (r >= (int)l.size() || c >= COLS) return false;
    for (auto& k : l[r]) if (c >= k.at && c < k.at + k.wide) { const int id = r * COLS + k.at; if (down) held = id; else if (std::exchange(held, -1) == id) { grid = true; cx = k.at; cy = r; hit(k.c); } return true; } return false;
}
static bool blink() { return GetTickCount64() / 500 & 1; }
std::wstring state() { return !shown ? L"" : ask.prompt + L'|' + ask.value + L'|' + widen(wrong) + L'|' + std::to_wstring(cx * 1000 + cy * 10 + upper * 4 + marks * 2 + grid) + (blink() ? L"_" : L""); }
void draw(const std::function<void(const std::wstring&, uint32_t)>& say, const Cell& cell, float& y) {
    say(ask.prompt, 0xFFB98A); std::wstring t = ask.secret ? std::wstring(ask.value.size(), L'\x2022') : ask.value; if (t.size() > 60) t = L"\x2026" + t.substr(t.size() - 59);
    cell(t + (blink() ? L"|" : L""), X0, y, X0 + COLS * STEP_X - 6, y + 40, 2); y += 48;
    if (!wrong.empty()) say(widen(wrong), 0xFF9484); else if (!ask.hint.empty()) say(ask.hint, 0xDDD5CD);
    top = y; const auto l = layout(); for (int r = 0; r < (int)l.size(); r++) for (auto& k : l[r]) { const float x = X0 + k.at * STEP_X, v = y + r * STEP_Y; cell(name(k.c), x, v, x + k.wide * STEP_X - 6, v + STEP_Y - 6, grid && r == cy && key_at(l[r], cx).at == k.at ? 1 : 0); }
    y += l.size() * STEP_Y;
}
}
