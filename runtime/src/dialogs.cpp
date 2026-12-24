#include "dialogs.h"
#include "runtime.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <atomic>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")

std::wstring widen(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
bool recycle(const std::filesystem::path& p) {
    std::wstring f = std::filesystem::absolute(p).wstring() + L'\0'; SHFILEOPSTRUCTW o{}; o.wFunc = FO_DELETE; o.pFrom = f.c_str(); o.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    return !SHFileOperationW(&o) && !o.fAnyOperationsAborted;
}

// dialog templates are built in memory: header, then one aligned record per control
struct Template {
    std::vector<WORD> w;
    void dw(DWORD v) { w.push_back((WORD)v); w.push_back((WORD)(v >> 16)); }
    void str(const wchar_t* s) { do w.push_back(*s); while (*s++); }
    Template(const wchar_t* title, int cx, int cy, int items) { dw(WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER | DS_SETFONT | DS_SETFOREGROUND | WS_VISIBLE); dw(WS_EX_TOPMOST); for (int v : { items, 0, 0, cx, cy, 0, 0 }) w.push_back((WORD)v); str(title); w.push_back(9); str(L"Segoe UI"); }
    void item(WORD cls, DWORD style, int x, int y, int cx, int cy, int id, const wchar_t* text) { if (w.size() & 1) w.push_back(0); dw(style | WS_CHILD | WS_VISIBLE); dw(0); for (int v : { x, y, cx, cy, id, 0xFFFF, (int)cls }) w.push_back((WORD)v); str(text); w.push_back(0); }
};
enum : WORD { BUTTON = 0x80, EDIT = 0x81, STATIC = 0x82, LISTBOX = 0x83 };
static constexpr int ID_TEXT = 100; static constexpr UINT WM_ABORT = WM_APP + 1;

static INT_PTR CALLBACK pick_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_INITDIALOG) { auto& r = *(const std::vector<std::wstring>*)lp; for (auto& s : r) SendDlgItemMessageW(h, ID_TEXT, LB_ADDSTRING, 0, (LPARAM)s.c_str()); SendDlgItemMessageW(h, ID_TEXT, LB_SETCURSEL, 0, 0); return TRUE; }
    if (m == WM_COMMAND && LOWORD(wp) == IDOK) { EndDialog(h, SendDlgItemMessageW(h, ID_TEXT, LB_GETCURSEL, 0, 0)); return TRUE; }
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(wp) == IDCANCEL)) { EndDialog(h, -1); return TRUE; } return FALSE;
}
int dialog_pick(const wchar_t* title, const wchar_t* text, const std::vector<std::wstring>& rows, const wchar_t* ok, const wchar_t* cancel) {
    Template t(title, 300, 150, 4); t.item(STATIC, 0, 8, 6, 284, 10, 1000, text); t.item(LISTBOX, WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOINTEGRALHEIGHT, 8, 20, 284, 102, ID_TEXT, L"");
    t.item(BUTTON, WS_TABSTOP | BS_DEFPUSHBUTTON, 184, 128, 52, 15, IDOK, ok); t.item(BUTTON, WS_TABSTOP, 240, 128, 52, 15, IDCANCEL, cancel);
    return (int)DialogBoxIndirectParamW(nullptr, (LPCDLGTEMPLATEW)t.w.data(), nullptr, pick_proc, (LPARAM)&rows);
}

static std::atomic<HWND> text_window; static std::atomic<bool> text_abort;
struct TextArg { std::wstring* s; size_t limit; };
static INT_PTR CALLBACK text_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_INITDIALOG) {
        auto* a = (TextArg*)lp; SetWindowLongPtrW(h, DWLP_USER, lp); SendDlgItemMessageW(h, ID_TEXT, EM_LIMITTEXT, a->limit, 0); SetDlgItemTextW(h, ID_TEXT, a->s->c_str());
        text_window = h; if (text_abort) PostMessageW(h, WM_ABORT, 0, 0); return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(wp) == IDOK) {
        auto* a = (TextArg*)GetWindowLongPtrW(h, DWLP_USER); std::wstring s(a->limit + 1, 0); s.resize(GetDlgItemTextW(h, ID_TEXT, s.data(), (int)s.size())); *a->s = s; EndDialog(h, (INT_PTR)TextResult::ok); return TRUE; }
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(wp) == IDCANCEL)) { EndDialog(h, (INT_PTR)TextResult::cancelled); return TRUE; }
    if (m == WM_ABORT) { EndDialog(h, (INT_PTR)TextResult::aborted); return TRUE; } return FALSE;
}
TextResult dialog_text(const wchar_t* prompt, std::wstring& text, size_t limit, void* owner, bool secret) {
    Template t(owner ? L"K2XPC" : L"Killzone 2", 260, 62, 4); t.item(STATIC, 0, 8, 6, 244, 10, 1000, prompt); t.item(EDIT, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL | (secret ? ES_PASSWORD : 0), 8, 20, 244, 13, ID_TEXT, L"");
    t.item(BUTTON, WS_TABSTOP | BS_DEFPUSHBUTTON, 144, 40, 52, 15, IDOK, L"OK"); t.item(BUTTON, WS_TABSTOP, 200, 40, 52, 15, IDCANCEL, L"Cancel");
    text_abort = false; TextArg a{ &text, limit }; INT_PTR r = DialogBoxIndirectParamW(nullptr, (LPCDLGTEMPLATEW)t.w.data(), (HWND)owner, text_proc, (LPARAM)&a); text_window = nullptr;
    return r < 0 ? TextResult::aborted : (TextResult)r;
}
void dialog_text_abort() { text_abort = true; if (HWND h = text_window) PostMessageW(h, WM_ABORT, 0, 0); }
