// The two questions the game asks through the system (runtime/src/dialogs.h), as pages of their own window over the game: which save to delete when space runs out, and a line of text.
#include "../../runtime/src/dialogs.h"
#include "../../runtime/src/port_text.h"
#include "../../runtime/src/runtime.h"
#include "sdl_start.h"
#include "ui.h"
#include <algorithm>
#include <atomic>
#include <sys/wait.h>
#include <unistd.h>
std::wstring widen(const std::string& s) { return text_wide(s.c_str()); }
bool recycle(const std::filesystem::path& p) { // the desktop's own trash (KDE's, else GLib's), so that it can be taken back there
    const std::string f = std::filesystem::absolute(p).string(); for (const bool kde : { true, false }) {
        const pid_t c = fork(); if (c < 0) return false; if (!c) { if (kde) execlp("kioclient", "kioclient", "--noninteractive", "move", f.c_str(), "trash:/", (char*)nullptr); else execlp("gio", "gio", "trash", "--", f.c_str(), (char*)nullptr); _exit(127); } int st = 0; waitpid(c, &st, 0); std::error_code ec; if (!std::filesystem::exists(p, ec)) return true; }
    kz_log("trash: %s could not be moved there", f.c_str()); return false;
}
int dialog_pick(const wchar_t* title, const wchar_t* what, const std::vector<std::wstring>& rows, const wchar_t* ok, const wchar_t* cancel) {
    int chosen = -1; sdl_window_thread([&] {
        Ui u("Killzone 2"); if (!u.ok()) return; int at = 0, top = 0; const int fit = 12, n = (int)rows.size();
        for (;;) {
            if (u.changed) { u.page(); u.box(80, 56, 86, 100, UI_RED); u.text(Face::bold, 34, 102, 52, title, UI_WHITE); u.lines(Face::regular, 20, 80, 118, 1120, 2, what, UI_GREY); top = std::clamp(top, std::max(0, at - fit + 1), at); for (int i = top; i < std::min(n, top + fit); i++) { const float y = 190 + (i - top) * 42; if (i == at) { u.box(80, y, 1200, y + 40, 0x55554F); u.box(80, y, 86, y + 40, UI_RED); } else if (u.on(80, y, 1200, y + 40)) u.box(80, y, 1200, y + 40, 0x55554F, .4f); u.text(Face::regular, 22, 104, y + 5, rows[i], i == at ? UI_WHITE : UI_GREY); u.spots.push_back({ 80, y, 1120, 40 }); } float x = 80; u.key(x, 740, Nav::ok, ok, true); u.key(x, 740, Nav::back, cancel); u.show(); }
            const Nav k = u.next(); if (u.wheel && n > fit) { top = std::clamp(top - (int)(u.wheel * 3), 0, n - fit); at = std::clamp(at, top, top + fit - 1); u.changed = true; } if (k == Nav::up || k == Nav::down) { at = (at + (k == Nav::up ? n - 1 : 1)) % std::max(n, 1); u.changed = true; } if (k == Nav::ok) { if (u.hit >= 0) { at = u.hit + top; u.changed = true; continue; } /* a click on a row only chooses it: a save is deleted by the button, ENTER or A */ if (n) chosen = at; return; } if (k == Nav::back || k == Nav::quit) return;
        }
    }); return chosen;
}
static std::atomic<bool> stop_text;
TextResult dialog_text(const wchar_t* prompt, std::wstring& text, size_t limit) {
    TextResult r = TextResult::cancelled; stop_text = false; sdl_window_thread([&] {
        Ui u("Killzone 2"); if (!u.ok()) return; std::wstring t = text; u.typing(true);
        for (;;) {
            if (stop_text) { r = TextResult::aborted; break; }
            if (u.changed) { u.page(); u.box(80, 56, 86, 100, UI_RED); u.text(Face::bold, 34, 102, 52, prompt, UI_WHITE); u.box(80, 150, 1200, 210, 0x000000, .6f); u.box(80, 208, 1200, 210, UI_GREY); u.text(Face::regular, 28, 100, 160, t, UI_WHITE); const float x1 = 102 + u.wide(Face::regular, 28, t); u.box(x1, 162, x1 + 3, 198, UI_RED); if (u.pad) u.lines(Face::regular, 20, 80, 232, 1120, 2, L"STEAM + X  \x2328", UI_GREY); float x = 80; u.key(x, 740, Nav::ok, L"OK", true); u.key(x, 740, Nav::back, L"Cancel"); u.show(); }
            const Nav k = u.next(); if (!u.typed.empty()) { t += text_wide(u.typed.c_str()); if (t.size() > limit) t.resize(limit); } if (u.erase && !t.empty()) t.pop_back(); if (k == Nav::ok) { text = t; r = TextResult::ok; break; } if (k == Nav::back || k == Nav::quit) break;
        }
        u.typing(false);
    }); return r;
}
void dialog_text_abort() { stop_text = true; }
