#include "port_menu.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <array>
#include <fstream>
#include <windows.h>
#ifdef _WIN32
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#else
#include "hashes.h"
#endif
#include "sysutil.h"
#include "net.h"
#include "hle.h"
#include "inflate.h"
#include "pad_map.h"
#include "kbm.h"
#include "cheats.h"
#include "port_settings.h"
#include "port_text.h"
#include "server_browse.h"
#include "services.h"
#include "trophy.h"
#include "trophy_rows.h"
#include "warzone.h"
#include <ctime>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <string>

namespace {
}
static u64 be(const u8* p, int n) { u64 v = 0; while (n--) v = v << 8 | *p++; return v; }
static void put(u8* p, int n, u64 v) { while (n--) { p[n] = (u8)v; v >>= 8; } }

// ---- the page
static bool replace_once(std::string& s, const std::string& a, const std::string& b) { size_t i = s.find(a); if (i == s.npos || s.find(a, i + 1) != s.npos) { kz_log("port menu: \"%.60s\" is not in the page exactly once", a.c_str()); return false; } s.replace(i, a.size(), b); return true; }
// The page being edited is in this language (its path in the archive says which): what we add is said in it. The page reports it as it opens (says_lang).
static int page_lang = LANG_EN; static std::string T(const char* english) { return tr(english, page_lang); }
static const std::string nl = "\r\n"; static std::string tag(const char* what, int g) { return std::string("<_") + what + ": name=\"!\" g=\"" + std::to_string(g) + "\" />"; }
// The graphics options, the same in the main and in the pause menu: rows like the button mapping of the original menu, a value between two arrows. The value is a list with one entry; what the arrows do to it is up to us (PORTD, PORTG).
// Five lists: DISPLAY (rows 0 .. GFX_QUALITY - 1, then SET FOV TO DEFAULT), GRAPHICS (up to GFX_PAD), CONTROLLER (up to GFX_CHEATS), CHEATS (up to GFX_TROPHIES, in the pause menus up to GFX_LEVELS) and, in the main menu only, TROPHIES > OPTIONS (the rest). Tags are numbered: DISPLAY gets g, its rows g + 1 .., the default
// g + 1 + GFX_QUALITY; then each further list and its rows after it (GFX_OWN in all). The values are numbered from `inner` on, two for each row (2 * GFX_ROWS). Thirteen rows fit into the panel; DISPLAY has more and scrolls. SATURATION and LEVEL OF DETAIL have a slider in the place of the arrows: the buttons go the same way as in the other rows
// (they are told nothing of them, so they do not move twice), and the mouse knows them by their width (kbm.cpp).
static constexpr int GFX_OWN = GFX_ROWS + 6, GFX_NUMBERS = GFX_OWN + 2 * GFX_ROWS;
static std::string pad_list(const std::string& script, int g);
static std::string gfx_list(const std::string& script, int g, int inner, bool trophies, int pads) { // pads: the first number for the rows of CUSTOM CONTROLS
    auto rows = [&](const char* name, int first, int end, int at) {
        std::string list = " <_l name=\"" + std::string(name) + "\" c=\"_Normal\" p=\"16,14,620," + std::to_string(std::min(std::max<int>(GFX_QUALITY, GFX_PAD - GFX_QUALITY) + 2, 13) * 29) + "\" a=\"true\" bn=\"DOWN_BUTTON\" bp=\"UP_BUTTON\" g=\"" + std::to_string(at) + "\" />";
        for (int i = first; i < end; i++) { const std::string n = std::to_string(i); const int v = inner + i * 2, k = i - first;
            list += " <_i name=\"gi" + n + "\" c=\"_Medium\" p=\"," + (k ? std::to_string(k * 29) : "") + ",620,29\" g=\"" + std::to_string(at + 1 + k) + "\" /> <_t name=\"gn" + n + "\" c=\"_Medium\" >" + T(gfx_label(i)) + "</_t> ";
            if (int s = -1; [&] { for (int q = 0; q < GFX_SLIDERS; q++) if (gfx_slider_row(q) == i) s = q; return s >= 0; }()) { char step[24]; snprintf(step, 24, "%.7f", 1. / gfx_slider_steps(i)); list += "<_r name=\"sliderGfx" + n + "\" c=\"_SliderMedium\" p=\"270,," + std::to_string(GFX_SLIDER_WIDTH + s) + ",\" a=\"true\" m=\"0\" s=\"" + step + "\" u=\"1\" x=\"1\" /> <_t name=\"gv" + n + "\" c=\"_Medium\" p=\"423,,,\" a=\"true\" > </_t> " + tag("i", at + 1 + k); }
            else list += "<_l name=\"gl" + n + "\" c=\"ArrowedListbox\" p=\"" + (first == GFX_PAD ? "330" : "280") + ",,220,29\" a=\"true\" bn=\"RIGHT_BUTTON\" bp=\"LEFT_BUTTON\" g=\"" + std::to_string(v) + "\" m=\"true\" /> <_i name=\"go" + n + "\" c=\"TransparentCenteredItem\" p=\",,220,\" g=\"" + std::to_string(v + 1) + "\" />" + tag("i", v + 1) + " " + tag("l", v) + " " + tag("i", at + 1 + k); }
        return list; };
    const int quality = g + 2 + GFX_QUALITY, pad = quality + 1 + GFX_PAD - GFX_QUALITY, cheats = pad + 1 + GFX_CHEATS - GFX_PAD, own = cheats + 1 + GFX_TROPHIES - GFX_CHEATS;
    return rows("listPortDisplay", 0, GFX_QUALITY, g) + " <_i name=\"giR\" c=\"_Medium\" p=\"," + std::to_string(GFX_QUALITY * 29 + 29) + ",620,29\" g=\"" + std::to_string(g + 1 + GFX_QUALITY) + "\" h=\"static://script." + script + ".GR()\" t=\"" + T("SET FOV TO DEFAULT") + "\" />" + tag("i", g + 1 + GFX_QUALITY) + " " + tag("l", g)
        + rows("listPortGraphics", GFX_QUALITY, GFX_PAD, quality) + " " + tag("l", quality) + rows("listPortPad", GFX_PAD, GFX_CHEATS, pad) + pad_list(script, pads) + " " + tag("l", pad) + rows("listPortCheats", GFX_CHEATS, trophies ? GFX_TROPHIES : GFX_LEVELS, cheats) + " " + tag("l", cheats) + (trophies ? rows("listPortTrophyOptions", GFX_TROPHIES, GFX_ROWS, own) + " " + tag("l", own) : "");
}
// CUSTOM CONTROLS (pad_map.h): more rows of the list CONTROLLER, below the settings. Their tags: one for each row, then two for each value (PAD_NUMBERS in all). Names: pi the row, pn its words, pv its value, or pl and po for a value between two arrows, sliderPad.
#define PAD_NUMBERS (pad_rows() * 3) // not a constant: the rows are counted in pad_map.cpp
static std::string pad_list(const std::string& script, int g) {
    std::string list; for (int i = 0; i < pad_rows(); i++) { const std::string n = std::to_string(i), y = std::to_string((GFX_CHEATS - GFX_PAD + i) * 29); const int kind = pad_row_kind(i), v = g + pad_rows() + i * 2;
        list += " <_i name=\"pi" + n + "\" c=\"_Medium\" p=\"," + y + ",620,29\" g=\"" + std::to_string(g + i) + "\"" + (kind == PK_SLIDER ? std::string() : " h=\"static://script." + script + ".PK(" + n + ")\"") + " /> <_t name=\"pn" + n + "\" c=\"_Medium\" >" + T(pad_row_label(i)) + "</_t> ";
        if (kind == PK_SLIDER) list += "<_r name=\"sliderPad" + n + "\" c=\"_SliderMedium\" p=\"320,," + std::to_string(PAD_SLIDER_WIDTH + i - PR_LOOK) + ",\" a=\"true\" m=\"0\" s=\"0.0128205\" u=\"1\" x=\"1\" /> <_t name=\"pv" + n + "\" c=\"_Medium\" p=\"485,,,\" a=\"true\" > </_t> ";
        else if (kind == PK_VALUE) list += "<_l name=\"pl" + n + "\" c=\"ArrowedListbox\" p=\"330,,220,29\" a=\"true\" bn=\"RIGHT_BUTTON\" bp=\"LEFT_BUTTON\" g=\"" + std::to_string(v) + "\" m=\"true\" /> <_i name=\"po" + n + "\" c=\"TransparentCenteredItem\" p=\",,220,\" g=\"" + std::to_string(v + 1) + "\" />" + tag("i", v + 1) + " " + tag("l", v) + " ";
        else list += "<_t name=\"pv" + n + "\" c=\"_Medium\" p=\"330,,220,\" a=\"true\" ah=\"center\" > </_t> ";
        list += tag("i", g + i); }
    return list;
}
static std::string pad_functions() {
    std::string f = "function PK(n)" + nl + "ceTrace(\"PORTI\" .. n)" + nl + "PV()" + nl + "end" + nl + "function PV()" + nl; for (int i = 0; i < pad_rows(); i++) { const std::string n = std::to_string(i); const int kind = pad_row_kind(i); if (i >= PR_BINDS) break;
        if (kind == PK_SLIDER) f += "gBrowser:GetTagByName(\"sliderPad" + n + "\"):SetCurrentValue(tonumber(ceTrace(\"PORTi" + n + "\")))" + nl; f += "gBrowser:GetTagByName(\"" + std::string(kind == PK_VALUE ? "po" : "pv") + n + (kind == PK_VALUE ? "\"):SetCaption(" : "\"):SetValue(") + "ceTrace(\"PORTJ" + n + "\"))" + nl; }
    return f + "for i = " + std::to_string(PR_BINDS) + ", " + std::to_string(pad_rows() - 1) + nl + "do" + nl + "gBrowser:GetTagByName(\"pv\" .. i):SetValue(ceTrace(\"PORTJ\" .. i))" + nl + "end" + nl + "end" + nl;
}
// MOUSE AND KEYBOARD, in the main and in the pause menu: a slider and rows with what kbm.cpp says. The list is longer than its window and scrolls.
// Tags: the list gets g, the sliders' rows g + 1 .., the other rows after them (KEY_NUMBERS in all)
static constexpr int KEY_NUMBERS = ROW_COUNT + SLIDE_COUNT + 1;
static std::string keys_list(const std::string& script, int g) {
    std::string list = " <_l name=\"listPortKeys\" c=\"TransparentListScroll\" p=\"16,-12,620,401\" a=\"true\" bn=\"DOWN_BUTTON\" bp=\"UP_BUTTON\" g=\"" + std::to_string(g) + "\" m=\"true\" sa=\"300\" sh=\"false\" />";
    for (int s = 0; s < SLIDE_COUNT; s++) { const std::string n = std::to_string(s), at = std::to_string(g + 1 + s); char step[24]; snprintf(step, 24, "%.7f", kbm_slider_step(s)); // the value stands beside the slider as a number
        list += " <_i name=\"ks" + n + "\" c=\"_Medium\" p=\"," + (s ? std::to_string(s * 29) : "") + ",600,29\" g=\"" + at + "\" t=\"" + T(kbm_slider_label(s)) + "\" /> <_r name=\"sliderPort" + n + "\" c=\"_SliderMedium\" p=\"330,," + std::to_string((int)kbm_slider_width(s)) + ",\" a=\"true\" d=\"LEFT_BUTTON\" i=\"RIGHT_BUTTON\" m=\"0\" s=\"" + step + "\" u=\"1\" x=\"1\" /> <_t name=\"kn" + n + "\" c=\"_Medium\" p=\"535,,,\" a=\"true\" > </_t> " + tag("i", g + 1 + s); }
    for (int i = 0; i < ROW_COUNT; i++) { std::string n = std::to_string(i); const int at = g + 1 + SLIDE_COUNT + i; list += " <_i name=\"k" + n + "\" c=\"_Medium\" p=\"," + std::to_string((SLIDE_COUNT + i) * 29) + ",600,29\" g=\"" + std::to_string(at) + "\" h=\"static://script." + script + ".K(" + n + ")\" /> <_t name=\"a" + n + "\" c=\"_Medium\" >" + T(kbm_row_label(i)) + "</_t> <_t name=\"b" + n + "\" c=\"_Medium\" p=\"330,,,\" a=\"true\" > </_t> " + tag("i", at); }
    return list + " " + tag("l", g);
}
static std::string keys_functions() {
    std::string f = "function K(n)" + nl + "ceTrace(\"PORTK\" .. n)" + nl + "end" + nl, all;
    for (int s = 0; s < SLIDE_COUNT; s++) { const std::string n = std::to_string(s), say = "gBrowser:GetTagByName(\"kn" + n + "\"):SetValue(ceTrace(\"PORTv" + n + "\"))" + nl;
        f += "function KS" + n + "()" + nl + "ceTrace(\"PORTS" + n + "\" .. gBrowser:GetTagByName(\"sliderPort" + n + "\"):GetCurrentValue())" + nl + say + "end" + nl; all += "gBrowser:GetTagByName(\"sliderPort" + n + "\"):SetCurrentValue(tonumber(ceTrace(\"PORTs" + n + "\")))" + nl + say; }
    return f + "function KV()" + nl + all + "for i = 0, " + std::to_string(ROW_COUNT - 1) + nl + "do" + nl + "gBrowser:GetTagByName(\"b\" .. i):SetValue(ceTrace(\"PORTV\" .. i))" + nl + "end" + nl + "end" + nl;
}
static std::string keys_listen(const std::string& script) { std::string f; for (int s = 0; s < SLIDE_COUNT; s++) f += "gBrowser:GetTagByName(\"sliderPort" + std::to_string(s) + "\"):SetOnChange(\"" + script + ".KS" + std::to_string(s) + "\")" + nl; return f; }
// QUIT TO DESKTOP, in the main and in the pause menu: the game's own question, then the same request to quit as closing the window (PORTQ)
static std::string quit_item(const std::string& script, int y, int g) { return " <_i name=\"itemQuitDesktop\" c=\"_Medium\" p=\"," + std::to_string(y) + ",,29\" g=\"" + std::to_string(g) + "\" h=\"static://script." + script + ".QD()\" t=\"" + T("QUIT TO DESKTOP") + "\" />" + tag("i", g); }
static std::string quit_functions(const std::string& script) {
    return "function QD()" + nl + "gBrowserContext:SetPageValue(\"popup.scriptname\", \"" + script + "\")" + nl + "gBrowserContext:SetPageValue(\"popup.id\", \"quitdesktop\")" + nl +
        "gBrowserContext:SetPageValue(\"popup.message\", \"" + T("Are you sure you want to close the game?") + "\")" + nl + "gBrowserContext:SetPageValue(\"popup.ok\", \"" + T("OK") + "\")" + nl + "gBrowserContext:SetPageValue(\"popup.cancel\", \"" + T("CANCEL") + "\")" + nl +
        "gBrowser:OpenPopup(\"file:///kin/menu/popups/popupgeneric.jsp\")" + nl + "end" + nl;
}
static const std::string quit_answer = "if (id == \"quitdesktop\" and value == \"ok\") then" + nl + "ceTrace(\"PORTQ\")" + nl + "end" + nl
    + "if (id == \"cutfps\" and value ~= \"ok\") then" + nl + "ceTrace(\"PORTU\")" + nl + "GV()" + nl + "end" + nl; // CUTSCENE FRAME RATE: only on OK does it stay UNLOCKED
// The warning when CUTSCENE FRAME RATE becomes UNLOCKED: the same popup as QUIT TO DESKTOP
static std::string cut_functions(const std::string& script) {
    return "function CW()" + nl + "gBrowserContext:SetPageValue(\"popup.scriptname\", \"" + script + "\")" + nl + "gBrowserContext:SetPageValue(\"popup.id\", \"cutfps\")" + nl +
        "gBrowserContext:SetPageValue(\"popup.message\", \"" + T("Above 30 frames a second some cutscenes may crash the game. Unlock the cutscene frame rate?") + "\")" + nl + "gBrowserContext:SetPageValue(\"popup.ok\", \"" + T("OK") + "\")" + nl + "gBrowserContext:SetPageValue(\"popup.cancel\", \"" + T("CANCEL") + "\")" + nl +
        "gBrowser:OpenPopup(\"file:///kin/menu/popups/popupgeneric.jsp\")" + nl + "end" + nl;
}
static std::string entry_text(const char* title, const char* about) { return "title = \"" + T(title) + "\", description = \"" + T(about) + "\""; }
static std::string quit_menu() { return "{ " + entry_text("QUIT TO DESKTOP", "Close the game and return to Windows") + ", links = nil }"; }
static std::string says_lang() { return "ceTrace(\"PORTL" + std::to_string(page_lang) + "\")" + nl; }
static std::string gfx_functions(bool trophies) {
    auto step = [](const char* list, int first, const std::string& after = "") { const std::string l = "gBrowser:GetTagByName(\"" + std::string(list) + "\")"; return "if " + l + ":IsVisible() then" + nl + "ceTrace(\"PORTG\" .. (" + l + ":GetSelectedIndex() + " + std::to_string(first) + "))" + nl + "GV()" + nl + after + "end" + nl; };
    std::string skip, slide; for (int q = 0; q < GFX_SLIDERS; q++) { const std::string r = std::to_string(gfx_slider_row(q)); skip += (q ? " and i ~= " : "i ~= ") + r;
        slide += "gBrowser:GetTagByName(\"sliderGfx" + r + "\"):SetCurrentValue(tonumber(ceTrace(\"PORTl" + r + "\")))" + nl + "gBrowser:GetTagByName(\"gv" + r + "\"):SetValue(ceTrace(\"PORTT" + r + "\"))" + nl; }
    const std::string display = "gBrowser:GetTagByName(\"listPortDisplay\"):GetSelectedIndex() < " + std::to_string(GFX_QUALITY);
    return "function GV()" + nl + says_lang() + "for i = 0, " + std::to_string((trophies ? GFX_ROWS : GFX_LEVELS) - 1) + nl + "do" + nl + "if " + skip + " then" + nl + "gBrowser:GetTagByName(\"go\" .. i):SetCaption(ceTrace(\"PORTT\" .. i))" + nl + "end" + nl + "end" + nl
        + slide + "end" + nl
        + "function GD()" + nl + "if " + display + " then" + nl + step("listPortDisplay", 0, "if ceTrace(\"PORTX\") then" + nl + "CW()" + nl + "end" + nl) + "end" + nl // not on SET FOV TO DEFAULT, the row after the last value
        + step("listPortGraphics", GFX_QUALITY) + "if gBrowser:GetTagByName(\"listPortPad\"):IsVisible() then" + nl + "if gBrowser:GetTagByName(\"listPortPad\"):GetSelectedIndex() < " + std::to_string(GFX_CHEATS - GFX_PAD) + " then" + nl + "ceTrace(\"PORTG\" .. (gBrowser:GetTagByName(\"listPortPad\"):GetSelectedIndex() + " + std::to_string(GFX_PAD) + "))" + nl + "GV()" + nl + "else" + nl + "ceTrace(\"PORTH\" .. (gBrowser:GetTagByName(\"listPortPad\"):GetSelectedIndex() - " + std::to_string(GFX_CHEATS - GFX_PAD) + "))" + nl + "PV()" + nl + "end" + nl + "end" + nl + step("listPortCheats", GFX_CHEATS) + (trophies ? step("listPortTrophyOptions", GFX_TROPHIES) : "") + "end" + nl + "function GR()" + nl + "ceTrace(\"PORTR\")" + nl + "GV()" + nl + "end" + nl;
}
static const std::string gfx_poll = "if ceTrace(\"PORTD\") then" + nl + "GD()" + nl + "end" + nl;
// The entries of PC SETTINGS, and of OPTIONS in the pause menu from `first` on; the language only in the main menu, as a mission loads its texts and voices when it starts
// (there the game has an entry DISPLAY of its own, its brightness, so ours is called PC DISPLAY)
static const char* const grey_online = "disabled = ceTrace(\"PORTg\"), "; // CHEATS in the pause menu, which a mission, SKIRMISH and an online match share
static std::string port_entries(const std::string& script, int first, bool language) {
    auto entry = [&](int k, const char* list, const char* title, const char* about, const char* more = "") { return "{ " + entry_text(title, about) + ", " + more + "link = \"static://script." + script + ".ShowOptionsSubMenu(" + std::to_string(first + k) + ")\", sub_menu_list=\"" + list + "\", links = {}}," + nl; };
    return entry(0, "listPortDisplay", language ? "DISPLAY" : "PC DISPLAY", "Display mode, resolution, frame rate and field of view") + entry(1, "listPortGraphics", "GRAPHICS", "Antialiasing, shadows, level of detail and post effects")
        + entry(2, "listPortKeys", "MOUSE AND KEYBOARD", "Change the controls") + entry(3, "listPortPad", "CONTROLLER", "Buttons, sensitivity, presets, vibration and gyro") + entry(4, "listPortCheats", "CHEATS", language ? "Unlocked missions are played in a campaign of their own. Yours stays as it is" : "Endless ammunition and god mode", language ? "" : grey_online)
        + (language ? "{ " + entry_text("LANGUAGE", "Change the language of the game") + ", link = \"file:///kin/menu/options/languageselect.jsp\", links = {}}," + nl : "");
}
// TROPHIES, in the main menu: a row for each trophy of the set on the disc, in a list that scrolls like the controls': its name, what it asks for, and its grade or when it was completed. The
// icons are laid over the rows by gpu/trophies.cpp. Tags: the list gets g, the rows g + 1 .. The texts come when the page opens (PORTN, E, M: name, what for, state), in the language in use.
static std::map<int, std::vector<std::pair<int, int>>> trophy_places; // of each language: where its rows begin, and how high they are. Written while the pages are edited, before the game starts
int trophy_row_at(float top, float height) { auto p = trophy_places.find(text_lang()); if (p == trophy_places.end()) return -1; for (size_t i = 0; i < p->second.size(); i++) if (std::fabs(p->second[i].first - top) < 2 && std::fabs(p->second[i].second - height) < 1) return (int)i; return -1; }
static int text_lines(const std::string& s, float wide, float sign) { // how many lines of that width a text takes, with letters `sign` wide (all of them capitals): rather one too many. Chinese, Japanese and Korean signs are about twice as wide, and break anywhere
    int n = 1; float at = 0, word = 0; for (size_t i = 0; i < s.size(); i++) { const u8 c = (u8)s[i]; if ((c & 0xC0) == 0x80) continue; const bool big = c >= 0xE3 && c < 0xF0; word += c == 'I' || c == 'i' || c == ' ' || c == '.' || c == ',' || c == '\'' ? sign * .6f : big ? sign * 1.75f : c == 0xD0 || c == 0xD1 || c == 'W' || c == 'w' || c == 'M' || c == 'm' ? sign * 1.2f : sign;
        if (at + word > wide) { n++; at = 0; } if (c == ' ' || big) { at += word; word = 0; } }
    return std::min(n, 3);
}
static std::string trophy_list(int g, int rows) {
    std::string list = " <_l name=\"listPortTrophies\" c=\"TransparentListScroll\" p=\"16,-12," + std::to_string((int)TROPHY_LIST) + ",401\" a=\"true\" bn=\"DOWN_BUTTON\" bp=\"UP_BUTTON\" g=\"" + std::to_string(g) + "\" m=\"true\" sa=\"300\" sh=\"false\" />"; int y = 0; auto& places = trophy_places[page_lang]; places.clear();
    for (int i = 0; i < rows; i++) {
        TrophyLine l; trophy_line(i, l, page_lang); const int n1 = text_lines(l.name, 530, 10.6f), n2 = text_lines(l.detail, 530, 9.6f), y2 = 21 + 23 * (n1 - 1), y3 = y2 + 16 + 20 * (n2 - 1), h = y3 + 20; const std::string n = std::to_string(i); auto at = [](int y, int h) { return "p=\"64," + std::to_string(y) + ",530," + std::to_string(h) + "\" a=\"true\" > </_t> "; };
        list += " <_i name=\"ti" + n + "\" c=\"_Medium\" p=\"," + (i ? std::to_string(y) : "") + ",600," + std::to_string(h) + "\" g=\"" + std::to_string(g + 1 + i) + "\" /> <_t name=\"tn" + n + "\" c=\"_Small\" " + at(2, 22 + 23 * (n1 - 1)) + "<_t name=\"td" + n + "\" c=\"_Tiny\" " + at(y2, 18 + 20 * (n2 - 1)) + "<_t name=\"ts" + n + "\" c=\"_Tiny\" " + at(y3, 18) + tag("i", g + 1 + i); places.push_back({ y, h }); y += h; }
    return list + " " + tag("l", g);
}
static std::string trophy_functions(int rows) {
    std::string f = "function TV()" + nl; if (!rows) return f + "end" + nl;
    f += "for i = 0, " + std::to_string(rows - 1) + nl + "do" + nl; for (const char* t : { "nN", "dE", "sM" }) f += std::string("gBrowser:GetTagByName(\"t") + t[0] + "\" .. i):SetValue(ceTrace(\"PORT" + t[1] + "\" .. i))" + nl;
    return f + "end" + nl + "end" + nl;
}
static std::string trophy_menu(int rows) {
    auto entry = [&](int k, const char* list, const char* title, const char* about) { return "{ " + entry_text(title, about) + ", link = \"static://script.mainmenuscript.ShowOptionsSubMenu(" + std::to_string(k) + ")\", sub_menu_list=\"" + list + "\", links = {}}," + nl; };
    return "{ " + entry_text("TROPHIES", "The trophies of Killzone 2") + ", links = {" + nl + (rows ? entry(1, "listPortTrophies", "ALL TROPHIES", "See every trophy and what it asks for") : "") + entry(rows ? 2 : 1, "listPortTrophyOptions", "TROPHY OPTIONS", "Turn trophies on or off") + "} }";
}
// The port's widget numbers (g) follow the page's own: they were chosen just above 1.01's highest (62 on both pages), and update 1.29
// uses 63 for an item of its own (the engine asserts on a number used twice). So they move up by as much as the page's highest did.
static int numbers_after(const std::string& s, int was_top) { int top = 0; for (size_t i = 0; (i = s.find(" g=\"", i)) != s.npos; i += 4) top = std::max(top, atoi(s.c_str() + i + 4)); return std::max(0, top - was_top); }
// WARZONE over all servers (warzone.cpp). The main menu's script signs out when the page opens and in when WARZONE is chosen. Between the two it asks now to which server ("PORTnr"), and when a match
// or a server was chosen that needs another one ("PORTnp"), it signs in again by itself as soon as it is out
static std::string popup(const std::string& message, const std::string& more = "") { return more + "gBrowserContext:SetPageValue(\"popup.message\", " + message + ")" + nl + "gBrowser:OpenPopup(\"file:///kin/menu/popups/popupgeneric.jsp\")" + nl; }
static bool edit_network(std::string& s) {
    const std::string idle = "netstate = gNETSTATE_IDLE" + nl, out = "if (gNet:GetState() == DEINITIALIZED) then ceTrace(\"netupdate - connect to network\")", update = "function OnUpdatePage()" + nl + "if (netstate == gNETSTATE_CLOSE) then" + nl, start = "gBrowser:DisableNavigation()" + nl + "netstate = gNETSTATE_INIT_ONLINE" + nl, gone = "ceTrace(\"Netcreate 3. Network deinitialized\")" + nl + "gBrowser:EnableNavigation()" + nl + idle; // gone: the game ends a sign-in that begins while the last one is still being taken down
    return replace_once(s, "global " + idle, "global " + idle + "global gPortReady = \"0\"" + nl + "global gPortSay = nil" + nl + "global gPortTries = 0" + nl) && replace_once(s, start, start + "gPortReady = \"0\"" + nl + "gPortTries = 0" + nl)
        && replace_once(s, idle + "gBrowser:ClosePopup()" + nl, idle + "if ceTrace(\"PORTnp\") then" + nl + "gBrowserContext:SetApplicationValue(\"port.warzone\", \"1\")" + nl + "StartOnlineGame(\"optionSCERT\")" + nl + "else" + nl + "gBrowser:ClosePopup()" + nl + "end" + nl)
        && replace_once(s, out, "if gPortReady ~= \"1\" then" + nl + "gPortReady = ceTrace(\"PORTnr\") or \"1\"" + nl + "if gPortReady == \"0\" then" + nl + "if gBrowser:IsPopupOpened() then" + nl + "gBrowserContext:SetPageValue(\"popup.refresh.message\", \"" + T("Looking for servers") + "...\")" + nl + "else" + nl + popup("\"" + T("Looking for servers") + "...\"") + "end" + nl
            + "elseif gPortReady ~= \"1\" then" + nl + "gPortSay = gPortReady" + nl + "gBrowser:ClosePopup()" + nl + "gBrowser:EnableNavigation()" + nl + idle + "end" + nl + "elseif (gNet:GetState() == DEINITIALIZED) then ceTrace(\"netupdate - connect to network\")")
        && replace_once(s, gone, "ceTrace(\"Netcreate 3. Network deinitialized\")" + nl + "gPortTries = gPortTries + 1" + nl + "if gPortTries ~= 5 then" + nl + "netstate = gNETSTATE_INIT_ONLINE" + nl + "else" + nl + "gPortSay = \"" + T("The server does not answer now. Choose another one, or try again later") + "\"" + nl + "gBrowser:ClosePopup()" + nl + "gBrowser:EnableNavigation()" + nl + idle + "end" + nl)
        && replace_once(s, update, "function OnUpdatePage()" + nl + "if gPortSay and not gBrowser:IsPopupOpened() then" + nl + popup("gPortSay", "gBrowserContext:SetPageValue(\"popup.scriptname\", \"mainmenuscript\")" + nl + "gBrowserContext:SetPageValue(\"popup.id\", \"portservers\")" + nl + "gBrowserContext:SetPageValue(\"popup.ok\", \"OK\")" + nl) + "gPortSay = nil" + nl + "end" + nl + update.substr(update.find(nl) + 2)); }
static bool edit_page(std::string& s) { // the main menu
    const int d = numbers_after(s, 62);
    // The main list: two entries more below OPTIONS, the two after them move down, and the panel grows by an entry.
    const int pads = 71 + KEY_NUMBERS + GFX_NUMBERS + d, quit_g = pads + PAD_NUMBERS, trophies_g = quit_g + 1, rows = trophy_count(); // after the numbers of the graphics and controller lists; the trophies last
    std::string entry = tag("i", 5) + " <_i name=\"itemPort\" c=\"_Medium\" p=\",116,,29\" g=\"" + std::to_string(63 + d) + "\" h=\"static://script.mainmenuscript.SetFocusFirstMenu()\" t=\"" + T("PC SETTINGS") + "\" />" + tag("i", 63 + d) + " <_i name=\"itemTrophies\" c=\"_Medium\" p=\",145,,29\" g=\"" + std::to_string(trophies_g) + "\" h=\"static://script.mainmenuscript.SetFocusFirstMenu()\" t=\"" + T("TROPHIES") + "\" />" + tag("i", trophies_g), list = tag("l", 29) + "";
    list += gfx_list("mainmenuscript", 71 + KEY_NUMBERS + 2 * GFX_ROWS + d, 71 + KEY_NUMBERS + d, true, pads); // after every other number on this page: 71 on belong to the key list, which grows with the actions
    // MOUSE AND KEYBOARD: a slider and rows with what kbm.cpp says. The list is longer than its window and scrolls.
    list += keys_list("mainmenuscript", 71 + d); if (rows) list += trophy_list(trophies_g + 1, rows);
    const std::string hide = (rows ? "gBrowser:GetTagByName(\"listPortTrophies\"):SetVisible(false)" + nl : "") + "gBrowser:GetTagByName(\"listPortTrophyOptions\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortDisplay\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortGraphics\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortPad\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortCheats\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortKeys\"):SetVisible(false)" + nl;
    // CONTINUE and MISSION SELECT: what the page finds out as it opens is found out again when a cheat changed it
    const std::string from = "gCanContinueGame = gGameState:CanContinueGame()" + nl, to = "gMenu[1].links[3].disabled = not gCanSelectMission" + nl; const size_t a = s.find(from), b = s.find(to, a); if (a == s.npos || b == s.npos || b - a > 1500) { kz_log("port menu: the main menu does not look up CONTINUE where it should"); return false; }
    const std::string look = "function MC()" + nl + s.substr(a, b - a) + to + "end" + nl;
    return replace_once(s, "name=\"itemCredits\" c=\"_Medium\" p=\",145,", "name=\"itemCredits\" c=\"_Medium\" p=\",203,") && replace_once(s, "name=\"panelMenu\" c=\"_Normal\" p=\"196,196,316,250\"", "name=\"panelMenu\" c=\"_Normal\" p=\"196,196,316,279\"") && replace_once(s, "name=\"listMainMenu\" c=\"_Normal\" p=\"14,14,400,236\"", "name=\"listMainMenu\" c=\"_Normal\" p=\"14,14,400,265\"") && replace_once(s, tag("i", 7), tag("i", 7) + quit_item("mainmenuscript", 232, quit_g))
        && replace_once(s, "function OnPopupClose(id, value)" + nl, "function OnPopupClose(id, value)" + nl + quit_answer) && replace_once(s, "name=\"itemWebaccess\" c=\"_Medium\" p=\",116,", "name=\"itemWebaccess\" c=\"_Medium\" p=\",174,") && replace_once(s, tag("i", 5), entry) && replace_once(s, tag("l", 29), list)
        && replace_once(s, "function OnEnterPage()" + nl + "gModule:CheckCampaignTrophyUnlocks()",
            "function OnEnterPage()" + nl + says_lang() + "if getn(gMenu) == 6 then" + nl + "gMenu[9] = " + quit_menu() + nl + "gMenu[8] = gMenu[6]" + nl + "gMenu[7] = gMenu[5]" + nl + "gMenu[6] = " + trophy_menu(rows) + nl + "gMenu[5] = { " + entry_text("PC SETTINGS", "Settings of the PC version") + ", links = {" + nl + port_entries("mainmenuscript", 1, true) + "} }" + nl + "end" + nl + keys_listen("mainmenuscript") + hide + "ceTrace(\"PORTW\")" + nl + "gModule:CheckCampaignTrophyUnlocks()")
        && replace_once(s, "function HideAllSettingOptions()" + nl, "function HideAllSettingOptions()" + nl + hide)
        // Back from WARZONE, also when it could not be reached (offline.cpp says why, and that WARZONE once more leads to the launcher), the cursor stands on WARZONE and not on CAMPAIGN
        && replace_once(s, "gBrowser:CallFunction(\"networkscript\", \"StartOnlineGame(optionSCERT)\")" + nl, "gBrowserContext:SetApplicationValue(\"port.warzone\", \"1\")" + nl + "gBrowser:CallFunction(\"networkscript\", \"StartOnlineGame(optionSCERT)\")" + nl)
        && replace_once(s, "SetFocusSubMenu(gList)" + nl + "else" + nl + "SetFocusMainMenu()" + nl, "SetFocusSubMenu(gList)" + nl + "elseif gBrowserContext:GetApplicationValue(\"port.warzone\") == \"1\" then" + nl + "gBrowserContext:SetApplicationValue(\"port.warzone\", \"\")" + nl + "gList:SetSelectedIndex(1)" + nl + "SetFocusMainMenu()" + nl + "ChangeMainSelection()" + nl + "else" + nl + "SetFocusMainMenu()" + nl)
        && replace_once(s, "function ShowOptionsSubMenu(subMenuIdx)" + nl, "function ShowOptionsSubMenu(subMenuIdx)" + nl + "gOptionsTable = gMenu[4]" + nl + "if gList:GetSelectedIndex() == 4 then" + nl + "gOptionsTable = gMenu[5]" + nl + "GV()" + nl + "PV()" + nl + "KV()" + nl + "end" + nl + "if gList:GetSelectedIndex() == 5 then" + nl + "gOptionsTable = gMenu[6]" + nl + "GV()" + nl + "TV()" + nl + "gDescription:SetValue(ceTrace(\"PORTO\"))" + nl + "end" + nl)
        && replace_once(s, "function TestMenu()" + nl, gfx_functions(true) + pad_functions() + keys_functions() + trophy_functions(rows) + quit_functions("mainmenuscript") + cut_functions("mainmenuscript") + look + "function TestMenu()" + nl)
        && replace_once(s, "function OnUpdatePage()" + nl + "if (gMenuSelectChange", "function OnUpdatePage()" + nl + "if ceTrace(\"PORTC\") then" + nl + "KV()" + nl + "PV()" + nl + "GV()" + nl + "end" + nl + gfx_poll + "if ceTrace(\"PORTA\") then" + nl + "MC()" + nl + "end" + nl + "if (gMenuSelectChange") && edit_network(s);
}
// The pause menu: PC DISPLAY, GRAPHICS, MOUSE AND KEYBOARD and CONTROLLER are the fourth to seventh of its OPTIONS, and CHEATS the eighth. The one of a mission and the one of a match (SKIRMISH, GitHub issue 56) are nearly the
// same page: they differ in the numbers of the CONTROLS list, of the last place for an entry and of the item OPTIONS, and in how many items the menu has before ours.
static bool edit_paused(std::string& s, int controls_g, int place_g, int options_g, int items) {
    const std::string hide = "gBrowser:GetTagByName(\"listPortDisplay\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortGraphics\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortPad\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortCheats\"):SetVisible(false)" + nl + "gBrowser:GetTagByName(\"listPortKeys\"):SetVisible(false)" + nl, go = "function ShowOptionsSubMenu(subMenuIdx)" + nl; // the descriptions are in the player's language, so the line is found by its list
    const size_t from = s.find("sub_menu_list=\"listControlSettings\""), to = from == s.npos ? from : s.find("links = {}}," + nl, from); if (to == s.npos || to - from > 1000) { kz_log("port menu: the options of the pause menu are not where they should be"); return false; } const std::string controls = s.substr(from, to - from) + "links = {}}," + nl;
    const int d = numbers_after(s, 62), keys = 63 + GFX_NUMBERS + d, pads = keys + KEY_NUMBERS, quit_g = pads + PAD_NUMBERS; // after the graphics list's numbers, then after the key list's
    return replace_once(s, tag("l", controls_g), tag("l", controls_g) + gfx_list("ingameoptionsscript", 63 + d, 63 + GFX_OWN + d, false, pads) + keys_list("ingameoptionsscript", keys))
        && replace_once(s, controls, controls + port_entries("ingameoptionsscript", 4, false))
        && replace_once(s, tag("i", place_g), tag("i", place_g) + " <_i name=\"item6\" c=\"_Medium\" p=\",174,,29\" g=\"" + std::to_string(quit_g + 1) + "\" />" + tag("i", quit_g + 1) + " <_i name=\"item7\" c=\"_Medium\" p=\",203,,29\" g=\"" + std::to_string(quit_g + 2) + "\" />" + tag("i", quit_g + 2)) // the page has six places for the entries of OPTIONS; these are the seventh and the eighth
        && replace_once(s, tag("i", options_g), tag("i", options_g) + quit_item("ingameoptionsscript", items * 29, quit_g)) && replace_once(s, "global gPanel = nil", "gMenu[" + std::to_string(items + 1) + "] = " + quit_menu() + nl + "global gPanel = nil")
        && replace_once(s, "function OnPopupClose(id, value)" + nl, "function OnPopupClose(id, value)" + nl + quit_answer)
        && replace_once(s, "function HideAllSettingOptions()" + nl, "function HideAllSettingOptions()" + nl + hide)
        && replace_once(s, go, go + "GV()" + nl + "PV()" + nl + "KV()" + nl + keys_listen("ingameoptionsscript"))
        && replace_once(s, "function DebugMenu()" + nl, gfx_functions(false) + pad_functions() + keys_functions() + quit_functions("ingameoptionsscript") + cut_functions("ingameoptionsscript") + "function DebugMenu()" + nl)
        && replace_once(s, "function OnUpdatePage()" + nl + "if (gMenuSelectChange", "function OnUpdatePage()" + nl + "if ceTrace(\"PORTC\") then" + nl + "KV()" + nl + "PV()" + nl + "GV()" + nl + "end" + nl + gfx_poll + "if (gMenuSelectChange");
}
static bool edit_pause(std::string& s) { return edit_paused(s, 29, 15, 5, 4); }       // RESUME, RESTART, QUIT, OPTIONS
static bool edit_match_pause(std::string& s) { return edit_paused(s, 27, 13, 4, 3); } // RESUME, QUIT, OPTIONS
// The title screen of update 1.29: "Press START button" (in each language) says "Press ENTER to start" while the keyboard or the mouse was
// used last (asked with ceTrace("PORTP") as the page updates), MENU for START with an Xbox controller, and the game's own text with any other.
// Other languages get ENTER for START in their own sentence; a text without START (en-gb's placeholder) stays as it is.
static bool edit_title(std::string& s) {
    const size_t at = s.find("<_t name=\"textPressStart\""), from = at == s.npos ? at : s.find('>', at), to = from == s.npos ? from : s.find("</_t>", from);
    if (to == s.npos || to - from > 200) { kz_log("port menu: the title screen has no START text where it should be"); return false; }
    const std::string text = s.substr(from + 1, to - from - 1); const size_t w = text.find("START"); if (w == text.npos) return true;
    if (text.find_first_of("\"\\\r\n") != text.npos) { kz_log("port menu: the START text of the title screen has signs a script cannot hold"); return false; }
    const std::string keys = page_lang == LANG_EN ? "Press ENTER to start" : std::string(text).replace(w, 5, "ENTER"), xbox = std::string(text).replace(w, 5, "MENU"), set = "gBrowser:GetTagByName(\"textPressStart\"):SetValue(\"";
    const std::string first = "function OnEnterPage()" + nl + "gBrowser:GetTagByName(\"itemPressStart\")"; // the title's own script, not the music's
    return replace_once(s, first, "global gPortKeys = \"0\"" + nl + "function OnUpdatePage()" + nl + "local k = ceTrace(\"PORTP\")" + nl + "if k ~= gPortKeys then" + nl + "gPortKeys = k" + nl +
        "if k == \"1\" then" + nl + set + keys + "\")" + nl + "elseif k == \"2\" then" + nl + set + xbox + "\")" + nl + "else" + nl + set + text + "\")" + nl + "end" + nl + "end" + nl + "end" + nl + "function OnEnterPage()" + nl + says_lang() + "gBrowser:GetTagByName(\"itemPressStart\")");
}
// The intro of update 1.29 lets X skip it only once a timer of 18 s has run (SetCanAdvanceFlag; 1.01 took X at once), however long the loading behind it takes: the
// main menu was there half a second after a skip at 0.5 s as at 18 s. Here it runs half a second. The film's pause menu (movie_pause.cpp) offers SKIP from that moment:
// the timer tells it with ceTrace("PORTF"). A page without the timer stays as it is. KZ_SLOW_START=1: the game's own times, here and for the notice before it.
static bool slow_start() { static const bool on = [] { const char* e = getenv("KZ_SLOW_START"); return e && *e == '1'; }(); return on; }
void movie_intro_wait(double seconds); // movie_pause.cpp
static bool edit_intro(std::string& s) {
    const std::string enter = "function OnEnterPage()" + nl + "gMovie = "; if (s.find(enter) != s.npos && !replace_once(s, enter, "function OnEnterPage()" + nl + says_lang() + "gMovie = ")) return false; // the film's pause menu speaks it too
    const std::string at = "function SetCanAdvanceFlag()" + nl + "gForward = false" + nl; if (s.find(at) == s.npos) return true;
    if (!slow_start()) { if (!replace_once(s, "\"SetCanAdvanceFlag\", 18000)", "\"SetCanAdvanceFlag\", 500)")) return false; movie_intro_wait(.5); }
    return replace_once(s, at, at + "ceTrace(\"PORTF\")" + nl);
}
// "This game saves data automatically ..": five seconds on the console, two here (X still ends it sooner). What is loaded behind it goes on behind the next page.
static bool edit_notice(std::string& s) { return slow_start() || replace_once(s, "\"NextPage()\", 5000)", "\"NextPage()\", 2000)"); }
// The page on which the game asks for the language at its first start. PC SETTINGS > LANGUAGE opens it as well: then its title says LANGUAGE (in the
// language under the cursor) instead of the welcome, and it can be left without choosing. The European game leaves out Japanese, Chinese and
// Korean, although their texts are on the disc: they are added in the places the Asian versions have them, and the rows move together for 16 of them.
#ifndef _WIN32
static int windows_lang() { // what the system speaks: LC_ALL, LC_MESSAGES or LANG, as de_DE.UTF-8. Steam in Game Mode gives the language chosen in Steam as well
    const char* v = nullptr; for (const char* k : { "LC_ALL", "LC_MESSAGES", "LANG" }) if ((v = getenv(k)) && *v) break; const std::string id = v ? std::string(v).substr(0, 2) : "";
    static const struct { const char* id; int lang; } all[] = { { "fr", LANG_FR }, { "it", LANG_IT }, { "de", LANG_DE }, { "es", LANG_ES }, { "nl", LANG_NL }, { "pt", LANG_PT }, { "da", LANG_DA }, { "fi", LANG_FI }, { "nb", LANG_NO }, { "nn", LANG_NO }, { "no", LANG_NO }, { "pl", LANG_PL }, { "sv", LANG_SV }, { "ru", LANG_RU }, { "ja", LANG_JA }, { "ko", LANG_KO }, { "zh", LANG_ZH } };
    for (auto& a : all) if (id == a.id) return a.lang; return LANG_EN;
}
#else
static int windows_lang() {
    const LANGID id = GetUserDefaultUILanguage();
    switch (PRIMARYLANGID(id)) { case LANG_FRENCH: return LANG_FR; case LANG_ITALIAN: return LANG_IT; case LANG_GERMAN: return LANG_DE; case LANG_SPANISH: return LANG_ES; case LANG_DUTCH: return LANG_NL; case LANG_PORTUGUESE: return LANG_PT; case LANG_DANISH: return LANG_DA; case LANG_FINNISH: return LANG_FI; case LANG_NORWEGIAN: return LANG_NO;
    case LANG_POLISH: return LANG_PL; case LANG_SWEDISH: return LANG_SV; case LANG_RUSSIAN: return LANG_RU; case LANG_JAPANESE: return LANG_JA; case LANG_KOREAN: return LANG_KO; case LANG_CHINESE: return LANG_ZH; default: return LANG_EN; }
}
#endif
static bool edit_language(std::string& s) {
    for (int i = 0; i < 18; i++) { const std::string n = std::to_string(i); if (!replace_once(s, "name=\"itemLanguage" + n + "\" c=\"_Medium\" p=\"," + (i ? std::to_string(i * 29) : "") + ",,29\"", "name=\"itemLanguage" + n + "\" c=\"_Medium\" p=\"," + (i ? std::to_string(i * 23) : "") + ",,23\"")) return false; }
    const size_t other = s.find("else" + nl + "gLanguages = {"), russian = other == s.npos ? other : s.find("{ val = RUSSIAN,", other); if (russian == s.npos) { kz_log("port menu: the list of languages is not where it should be"); return false; }
    s.insert(russian, "{ val = JAPANESE, caption = \"日本語\", select_button = \"選択\", page_title = \"KILLZONE<trademark>2 へようこそ\" }," + nl + "{ val = CHINESE_TRADITIONAL, caption = \"繁體中文\", select_button = \"確定\", page_title = \"歡迎來到KILLZONE<trademark>2\" }," + nl + "{ val = KOREAN, caption = \"한국어\", select_button = \"선택\", page_title = \"KILLZONE<trademark>2에 오신 것을 환영합니다.\" }," + nl);
    std::string titles = "gPortTitles = { "; static const char* const names[LANG_COUNT] = { "ENGLISH", "FRENCH", "ITALIAN", "GERMAN", "SPANISH", "DUTCH", "PORTUGUESE", "DANISH", "FINNISH", "NORWEGIAN", "POLISH", "SWEDISH", "RUSSIAN", "JAPANESE", "KOREAN", "CHINESE_TRADITIONAL" };
    for (int l = 0; l < LANG_COUNT; l++) titles += std::string("[") + names[l] + "] = { \"" + tr("LANGUAGE", l) + "\", \"" + tr("BACK", l) + "\", " + std::to_string(l) + " }, ";
    return replace_once(s, "global gTagLanguageList = nil" + nl, "global " + titles + "}" + nl + "global gTagLanguageList = nil" + nl)
        && replace_once(s, "gHeader:SetValue(gLanguages[selectedlanguage].page_title)" + nl, "if gModule:GetLanguage() == LANGUAGE_UNKNOWN then" + nl + "gHeader:SetValue(gLanguages[selectedlanguage].page_title)" + nl + "else" + nl + "gHeader:SetValue(gPortTitles[gLanguages[selectedlanguage].val][1])" + nl + "gBrowserContext:SetPageValue(\"buttonlegend.cancel\", gPortTitles[gLanguages[selectedlanguage].val][2])" + nl + "end" + nl)
        && replace_once(s, "if (gModule:GetLanguage() == LANGUAGE_UNKNOWN) then" + nl, "local first = gModule:GetLanguage() == LANGUAGE_UNKNOWN" + nl + "if first then" + nl)
        && replace_once(s, "gModule:SetLanguage(0+gTagLanguageList:GetValue())" + nl, "gModule:SetLanguage(0+gTagLanguageList:GetValue())" + nl + "ceTrace(\"PORTL\" .. gPortTitles[0+gTagLanguageList:GetValue()][3])" + nl + "if not first then" + nl + "gPlayerProfile:SavePlayerProfile()" + nl + "end" + nl) // as the game's options do; at the first start it saves the new profile by itself
        && replace_once(s, "gTagLanguageList:SetValue(\"\"..gModule:GetLanguage())" + nl, "if gModule:GetLanguage() == LANGUAGE_UNKNOWN then" + nl + "gTagLanguageList:SetValue(\"\".." + names[windows_lang()] + ")" + nl + "else" + nl + "gTagLanguageList:SetValue(\"\"..gModule:GetLanguage())" + nl + "end" + nl) // the first start begins at the language of Windows
        && replace_once(s, "function ClosePage()" + nl, "function ClosePage()" + nl + "if gModule:GetLanguage() == LANGUAGE_UNKNOWN then" + nl + "return" + nl + "end" + nl)
        && replace_once(s, " <_g name=\"ButtonLegend\"", " <_q a=\"static://script.selectlanguagescript.ClosePage()\" b=\"CIRCLE_BUTTON\" name=\"quicklink.back\" /> <_g name=\"ButtonLegend\"");
}
// The difficulties: Elite can be chosen when the campaign is finished or the game says that everything is unlocked. The second is now asked of UNLOCK ELITE, so that UNLOCK ALL LEVELS does not unlock it too.
static bool edit_difficulty(std::string& s) { return replace_once(s, "if not gPlayerProfile:IsSPAllUnlocked() then", "if ceTrace(\"PORTY\") ~= \"1\" then"); }
// SKIRMISH: the page of the offline match has a map, how many bots and how good they are. Below them now stand the rules of the online CREATE GAME that mean something without other players, in the page's own rows (_Spinner): the page
// hands them to the same functions of the engine's game state (SetGameState). What was chosen is kept in userdata/skirmish.txt: ceTrace("PORTB5") is the value of row 5, "PORTB5=2" keeps one, "PORTB-1" forgets all; from 100 on
// the weapons and from 51 on the badges, 0 for one that is taken out (skirmish.cpp has the engine obey). With nothing changed the match gets what it always got.
enum { R_BOTS, R_LEVEL, R_FACTION, R_BALANCE, R_FRIENDLY, R_RADAR, R_COMBOS, R_BC, R_BC_KILLS, R_AS, R_AS_DEFEND, R_SR, R_SR_FLAGS, R_CH, R_CH_POINTS, R_CH_TIME, R_SD, R_SD_FUSE, R_COUNT, R_BADGE = 50, R_WEAPON = 100 }; // a badge: its number, 1 to 6
struct Rule { const char* id, * label; int first; const char* unit; std::vector<int> values; std::vector<const char*> names; }; // label "=bc": the game type's name as the page itself has it. A game type's value is its time limit in minutes, 0 leaves it out
static const std::vector<int> MINUTES = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 15, 20, 25, 30 };
static const Rule rules[R_COUNT] = { { "bots", nullptr, 1 } /* the game's own page shows 1 */, { "difficulty", nullptr, 0 }, { "bot_faction", "BOT FACTION", 0, "", { 0, 1, 2 }, { "RANDOM", "ISA", "HELGHAST" } }, { "faction_balancing", "FACTION BALANCING", 0, "", { 0, 1 }, { "OFF", "ON" } }, { "friendly_fire", "FRIENDLY FIRE", 0, "", { 0, 1 }, { "OFF", "ON" } },
    { "enemies_on_radar", "ENEMIES ON RADAR", 2, "", { 0, 1, 2 }, { "OFF", "ON", "WHEN FIRING" } }, { "badge_combos", "BADGE COMBINATIONS", 1, "", { 0, 1 }, { "OFF", "ON" } }, { "body_count", "=bc", 5, "MIN", MINUTES }, { "body_count_kills", "MAXIMUM KILLS", 50, "", { 5, 10, 15, 20, 25, 50, 100, 200 } },
    { "assassination", "=as", 5, "MIN", MINUTES }, { "assassination_defend", "TARGET DEFEND TIME", 1, "MIN", { 1, 2, 3, 4, 5, 10 } }, { "search_retrieve", "=sr", 5, "MIN", MINUTES }, { "search_retrieve_score", "MAXIMUM RETRIEVED", 3, "", { 1, 2, 3, 4, 5 } }, { "capture_hold", "=ch", 5, "MIN", MINUTES },
    { "capture_hold_points", "MAXIMUM POINTS", 50, "", { 25, 50, 100, 150, 200, 250, 500 } }, { "capture_hold_time", "CAPTURE TIME", 10, "SEC", { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 15, 20 } }, { "search_destroy", "=sd", 5, "MIN", MINUTES }, { "search_destroy_fuse", "DETONATION TIME", 30, "SEC", { 5, 10, 15, 20, 25, 30, 45, 60, 90, 120 } } };
static std::mutex rule_lock; static std::map<int, int> rule_now; static std::filesystem::path rule_file() { return fs_user_root() / "skirmish.txt"; }
static const char* const badge_ids[7] = { "", "badge_1", "badge_2", "badge_3", "badge_4", "badge_5", "badge_6" };
static bool is_badge(int r) { return r > R_BADGE && r <= R_BADGE + 6; }
static std::string rule_id(int r) { return is_badge(r) ? badge_ids[r - R_BADGE] : r >= R_WEAPON ? "weapon_" + std::to_string(r - R_WEAPON) : rules[r].id; }
static void rule_load() { // once; the lock is held
    static bool ready; if (ready) return; ready = true; std::ifstream f(rule_file()); std::string k; int v;
    while (f >> k >> v) { int r = 0; while (r < R_COUNT && k != rules[r].id) r++; if (r < R_COUNT) { const auto& l = rules[r].values; if (r == R_BOTS ? v >= 1 && v <= 16 : r == R_LEVEL ? v >= 0 && v < 16 : std::find(l.begin(), l.end(), v) != l.end()) rule_now[r] = v; else kz_log("skirmish: \"%s %d\" is ignored", k.c_str(), v); } else if (k.size() == 7 && !k.compare(0, 6, "badge_") && k[6] >= '1' && k[6] <= '6' && !v) rule_now[R_BADGE + k[6] - '0'] = 0; else if (!k.compare(0, 7, "weapon_") && !v) rule_now[R_WEAPON + std::clamp(atoi(k.c_str() + 7), 0, 199)] = 0; }
}
static std::string rule_call(const char* t) { // what follows PORTB
    std::lock_guard g(rule_lock); rule_load(); const int r = atoi(t); const char* set = strchr(t, '='); if (r >= R_COUNT && !is_badge(r) && (r < R_WEAPON || r >= R_WEAPON + 200)) return " ";
    if (!set && r >= 0) { auto i = rule_now.find(r); return std::to_string(i != rule_now.end() ? i->second : r >= R_BADGE ? 1 : rules[r].first); }
    const auto was = rule_now; if (r < 0) rule_now.clear(); else { const int v = atoi(set + 1), first = r >= R_BADGE ? 1 : rules[r].first; if (v == first) rule_now.erase(r); else rule_now[r] = v; } if (rule_now == was) return " ";
    auto f = rule_file(), n = f; n += ".tmp"; { std::ofstream o(n, std::ios::trunc); for (auto& [k, v] : rule_now) o << rule_id(k) << " " << v << "\n"; if (!o.flush()) { kz_log("skirmish: cannot write %s", n.string().c_str()); return " "; } } std::error_code ec; std::filesystem::rename(n, f, ec); return " ";
}
// UPLOAD TO KILLZONE.COM in the campaign's statistics: the site is gone, a K2XPC server has no place for them, and the page that would send them (syncstatistics.jsp) opens the first
// server of the list without asking and then crashes the game. The question whether they are sent already is always answered with yes, and the message says what is the case
static bool edit_upload(std::string& s) {
    const std::string ask = "if (gPlayerProfile:UploadedSPStats()) then", say = "\"popup.message\", \""; const size_t i = s.find(ask); if (i == s.npos || s.find(ask, i + 1) != s.npos) return false;
    size_t a = s.find(say, i), b = a == s.npos ? a : s.find('"', a + say.size()); if (b == s.npos || a - i > 200) return false; a += say.size();
    s.replace(a, b - a, T("NOTHING WAS SENT: CAMPAIGN STATISTICS STAY ON THIS PC")); s.replace(i, ask.size(), "if (true) then"); return true;
}
// The page for every end of a connection speaks of an "unrecoverable error" and of the player's own network. For the codes of a server that is off, a host who left and a refused sign-in
// it says that instead (PORTZ). The page is in two packages as well, where it must keep its length: what it does not need makes room, blanks fill the rest.
std::atomic<unsigned long long> port_menu_refused{ 0 }; std::atomic<const char*> port_menu_refusal{ "" };
static bool edit_error(std::string& s) {
    const size_t was = s.size(); auto drop = [&](const std::string& a, const std::string& b, bool ends) { const size_t i = s.find(a), e = i == s.npos ? i : s.find(b, i + a.size()); if (e == s.npos) return false; if (ends) s.erase(i, e + b.size() - i); else s.erase(i + a.size(), e - i - a.size()); return true; };
    if (!drop("<_t name=\"pageSubTitleRight\"", "/> ", true) || !drop("l=\"#FFFFFFC0\" >", "</_t>", false) || !replace_once(s, "ceTrace(\"Show general network error message\")", "")
        || !replace_once(s, ":SetValue(error_message)", ":SetValue(ceTrace(\"PORTZ\"..gBrowser:GetErrorCode()) or error_message)")
        || !replace_once(s, ":SetValue(error_str .. \"<br>\" .. error_message)", ":SetValue(ceTrace(\"PORTZ\"..gNet:GetResolvingErrorCodeStr()) or error_str .. \"<br>\" .. error_message)")) return false;
    if (s.size() > was) return false; s.append(was - s.size(), ' '); return true;
}
static std::string error_says(const std::string& code) { // empty: the game's own text
    const unsigned long long at = port_menu_refused.exchange(0); if (at && GetTickCount64() - at < 30000) return std::string(tr(port_menu_refusal)) + "<br>(" + code + ")";
    static const std::set<std::string> gone = { "-10", "4002", "5021", "3505", "4512", "20011" }; kz_log("the game's error page: %s", code.c_str());
    // A server drops a player whose line was cut and says so when the line is back: then it is not the host who left
    const char* why = (code == "-16" || gone.count(code)) && net_interrupted() ? "The connection between you and the server was interrupted. The server answers again" : code == "-16" ? "The server ended the connection: it was switched off, or the host removed you" : gone.count(code) ? "Connection lost: the host has left or removed you, the server is off, or your internet connection failed" : nullptr;
    return why ? std::string(tr(why)) + "<br>" + tr("You can go back to WARZONE and try again") + "<br>(" + code + ")" : "";
}
static bool edit_inside(std::vector<u8>& d, const char* id, bool (*edit)(std::string&)) { // in a package, at the same length
    const std::string first = std::string("<SVML> <PAGEID name=\"") + id + "\"", all((char*)d.data(), d.size()); const size_t i = all.find(first), e = i == all.npos ? i : all.find("</SVML>", i); if (e == all.npos || all.find(first, i + 1) != all.npos) return false;
    std::string page = all.substr(i, e - i); if (!edit(page) || page.size() != e - i) return false; memcpy(d.data() + i, page.data(), page.size()); return true;
}
// The line under the title of a match's pages (lobby, spawning, scores, after the match) has its name and "2 / 32". It says there too whether the match counts, and why not. Eleven pages of the package
// have it, at the same length. Behind the pages are their scripts, compiled and found by their text: the game compiles a changed one when the page opens.
static bool edit_titles(std::vector<u8>& d) {
    const std::string rest = " gBrowser:EncodeRichText(netgame:GetGameDisplayName())", was = "format('%s - %i / %i'," + rest, now = "format(ceTrace\"PORTk\"," + rest, all((char*)d.data(), d.size()); const size_t end = all.find("\x1BLua"); int n = 0;
    for (size_t i = 0; was.size() == now.size() && (i = all.find(was, i)) < end; i += now.size()) { memcpy(d.data() + i, now.data(), now.size()); n++; } return n == 11;
}
static std::string title_line() { // the pattern for that line
    const u32 state = ld32(P(0x11B0790)), rules = ld32(P(0x11B077C)), set = rules ? ld32(P(rules + 60)) : 0; const std::string line = "%s - %i / %i"; if (!state || !set || ld32(P(state + 20)) == 5) return line; // SKIRMISH: nobody expects points
    const bool bots = ld32(P(set + 748)) != 0; return line + " - " + (bots ? std::string(tr("UNRANKED MATCH")) + " (" + tr("BOTS") + ")" : tr(ld8(P(set + 759)) ? "RANKED MATCH" : "UNRANKED MATCH")); // as gGameState:IsRankedMatch() has it
}
// The two pages that send the result (after a match, and for who leaves) show a box if the player was removed from the match, and go on to the ranks or the menu from there. A server that does not count a
// result, or not all of it, says why with ceTrace("PORTw...") in its answer: the same box shows it, at the same length
static bool edit_results(std::vector<u8>& d) {
    const std::string kicked = "gLocalizer:GetUTF8StringByInGameID(\"neterror.\"..gNet:GetErrorCode()))" + nl, was = "ceTrace(\"FINISHED SCOREPROCESSING\")" + nl + "if(gIsPlayerKicked) then" + nl + "CloseFakePopup()" + nl + "OpenKickedPopup(" + kicked + "gHandlingError = true",
        now = "w=gIsPlayerKicked or ceTrace\"PORTw\"" + nl + "if w then" + nl + "CloseFakePopup()" + nl + "OpenKickedPopup(w~=true and w or " + kicked + "gHandlingError=true", all((char*)d.data(), d.size()); const size_t end = all.find("\x1BLua"); int n = 0;
    for (size_t i = 0; was.size() == now.size() && (i = all.find(was, i)) < end; i += now.size()) { memcpy(d.data() + i, now.data(), now.size()); n++; } return n == 2;
}
// A server's text for new players, shown once, on the game's page for the licence. The cursor stood on DECLINE, which leaves WARZONE: here it stands on ACCEPT. Nothing is accepted without the player, and DECLINE says what it means
static bool edit_license(std::string& s) { const std::string keep = "gPlayerProfile:SetPolicyHash(gNet:GetUniverse():GetPolicyHash())" + nl; return replace_once(s, "gBrowser:GetTagByName(\"decline\"):SetSelected(true)", "gBrowser:GetTagByName(\"accept\"):SetSelected(true)")
    && replace_once(s, keep, keep + "ceTrace(\"PORTnK\"..gNet:GetUniverse():GetPolicy())" + nl) // edit_accepted
    && replace_once(s, "gBrowserContext:SetPageValue(\"popup.scriptname\", \"licensescript\")", "gBrowserContext:SetPageValue(\"popup.message\", \"" + T("YOU CAN ONLY PLAY ON THIS SERVER IF YOU ACCEPT. LEAVE WARZONE?") + "\")" + nl + "gBrowserContext:SetPageValue(\"popup.scriptname\", \"licensescript\")"); }
static bool edit_skirmish(std::string& s) {
    constexpr int ROW = 24, SPIN = 517, FIRST = 3, WEAPONS = 7, SHOWN = 16, ARMS = 12; const int extra = 108 + numbers_after(s, 107); int g = extra + 1, row = FIRST; /* The engine looks for a tag's end from the tag with that number on: a number has to stand behind as many tags at least, so the sixteenth bot gets the first */ std::string list; // three rows of the page's own; WEAPONS stands after so many of ours
    auto num = [](int v) { return std::to_string(v); }; auto item = [&](const std::string& label) { return " <_i name=\"pi" + num(row) + "\" c=\"RoundedBoxListItem\" p=\"," + num(row * ROW) + ",," + num(ROW) + "\" g=\"" + num(g) + "\" t=\"" + label + "\" /> "; };
    auto between = [&](size_t from, const std::string& a, const std::string& b) { const size_t i = from == s.npos ? from : s.find(a, from), e = i == s.npos ? i : s.find(b, i + a.size()); return e == s.npos ? std::string() : s.substr(i + a.size(), e - i - a.size()); };
    for (int r = R_FACTION; r < R_COUNT; r++) {
        const Rule& u = rules[r]; std::string label = u.label[0] == '=' ? between(s.find("prefix = \"" + std::string(u.label + 1) + "\""), "name = \"", "\"") : T(u.label); if (const size_t et = label.find(" et "); page_lang == LANG_FR && label.size() > 25 && et != label.npos) label.replace(et, 4, " & "); /* else it touches its value */ if (label.empty() || label.find_first_of("<>\\") != label.npos) { kz_log("port menu: Skirmish has no name for %s", u.id); return false; }
        if (row == FIRST + WEAPONS - 2) { for (const char* own : { "WEAPONS", "BADGES" }) { list += item(T(own)); list += tag("i", g++); row++; } } const int own = g++, spin = g++; g = own; list += item(label); g = spin + 1;
        list += "<_l name=\"pm" + num(r) + "\" c=\"_Spinner\" p=\"267,,250," + num(ROW) + "\" a=\"true\" bn=\"RIGHT_BUTTON\" bp=\"LEFT_BUTTON\" g=\"" + num(spin) + "\" m=\"true\" /> ";
        for (size_t k = 0; k < u.values.size(); k++) { const int v = u.values[k]; const std::string say = !u.names.empty() ? T(u.names[k]) : !v ? T("OFF") : num(v) + (*u.unit ? " " + T(u.unit) : ""); list += "<_i name=\"pm" + num(r) + "v" + num((int)k) + "\" c=\"_Medium\" p=\"" + (k ? num((int)k * SPIN) : "") + ",,," + num(ROW) + "\" g=\"" + num(g) + "\" t=\"" + say + "\" v=\"" + num(v) + "\" />" + tag("i", g) + " "; g++; }
        list += tag("l", spin) + " " + tag("i", own); row++;
    }
    list += item(T("SET TO DEFAULT")); list += tag("i", g++); const int reset = row++;
    const int panel = g++; std::string arms = " <_l name=\"listPortWeapons\" c=\"_Normal\" p=\"14,14,," + num(SHOWN * ROW) + "\" a=\"true\" bn=\"DOWN_BUTTON\" bp=\"UP_BUTTON\" g=\"" + num(panel) + "\" sh=\"false\" />"; // a row for each weapon a match can leave out; the script fills them
    for (int k = 0; k < ARMS; k++) { const std::string n = num(k); arms += " <_i name=\"pw" + n + "\" c=\"RoundedBoxListItem\" p=\"," + (k ? num(k * ROW) : "") + ",," + num(ROW) + "\" g=\"" + num(g) + "\" /> <_t name=\"pwn" + n + "\" c=\"_Medium\" a=\"true\" > </_t> <_t name=\"pwv" + n + "\" c=\"_Medium\" p=\"400,,,\" a=\"true\" > </_t> " + tag("i", g) + " "; g++; } arms += tag("l", panel);
    const std::string start = between(0, "SetPageValue(\"buttonlegend.ok\", \"", "\""), change = between(0, "SetPageValue(\"buttonlegend.leftright\", \"", "\""), weapons = num(FIRST + WEAPONS - 2), badges = num(FIRST + WEAPONS - 1); if (start.empty() || change.empty()) { kz_log("port menu: Skirmish has no legend where it should be"); return false; }
    auto pv = [&](int r) { return "PV(" + num(r) + ")"; }; std::string f; auto line = [&](const std::string& l) { f += l + nl; };
    line("function PV(i)"); line("return 0 + gBrowser:GetTagByName(\"pm\" .. i):GetIntValue()"); line("end");
    line("function PortLoad()"); line("for i = " + num(R_FACTION) + ", " + num(R_COUNT - 1)); line("do"); line("gBrowser:GetTagByName(\"pm\" .. i):SetIntValue(0 + ceTrace(\"PORTB\" .. i))"); line("end"); line("gBotCountTag:SetIntValue(0 + ceTrace(\"PORTB" + num(R_BOTS) + "\"))");
    line("gDifficultyList:SetIntValue(0 + ceTrace(\"PORTB" + num(R_LEVEL) + "\"))"); line("end");
    line("function PortSave()"); line("for i = " + num(R_FACTION) + ", " + num(R_COUNT - 1)); line("do"); line("ceTrace(\"PORTB\" .. i .. \"=\" .. PV(i))"); line("end"); line("ceTrace(\"PORTB" + num(R_BOTS) + "=\" .. gBotCountTag:GetIntValue())"); line("ceTrace(\"PORTB" + num(R_LEVEL) + "=\" .. gDifficultyList:GetIntValue())"); line("end");
    line("function PortOn(r)"); line("return ceTrace(\"PORTB\" .. r) ~= \"0\""); line("end"); line("function PortOnText(r)"); line("if PortOn(r) then"); line("return \"" + T("ON") + "\""); line("end"); line("return \"" + T("OFF") + "\""); line("end");
    const std::string W = num(R_WEAPON - 1) + " + ix"; line("function PortRow(list, r, name)"); line("local item = list:AddItem()"); line("item:SetIntValue(r)"); line("item:GetItem(0):SetValue(name)"); line("item:GetItem(1):SetValue(PortOnText(r))"); line("end");
    line("function PortOut(badges)"); line("local rows = 0"); line("local list = gBrowser:GetTagByName(\"listPortWeapons\")"); line("list:Clear()"); line("if badges then"); line("for b = 1, 6"); line("do"); line("PortRow(list, " + num(R_BADGE) + " + b, gLocalizer:GetUTF8StringByInGameID(\"Badge_\" .. gBadgeManager:GetBadgeName(b)))"); line("end"); line("else"); line("for ix = 1, gBadgeManager:AllWeaponCount()"); line("do"); line("local w = gBadgeManager:AllWeapon(ix - 1)"); line("if (w:IsBadgeItem() and not gBadgeManager:IsFallBackWeapon(w)) then"); line("rows = rows + 1"); line("if rows <= " + num(ARMS) + " then"); line("PortRow(list, " + W + ", gLocalizer:GetUTF8StringByInGameID(\"Weapon_\" .. w:GetName()))"); line("end"); line("end"); line("end"); line("end"); line("list:Refresh()"); line("list:SetOnClick(CROSS_BUTTON, \"creategameselectcampaign.PortWeapon()\")"); line("list:SetOnClick(CIRCLE_BUTTON, \"creategameselectcampaign.PortBack()\")");
    line("gCriteriaList:SetSelected(false)"); line("gCriteriaList:SetVisible(false)"); line("list:SetVisible(true)"); line("list:SetSelected(true)"); line("gBrowserContext:SetPageValue(\"buttonlegend.leftright\", \"\")"); line("end");
    line("function PortWeapon()"); line("local item = gBrowser:GetTagByName(\"listPortWeapons\"):GetSelectedItem()"); line("local r = item:GetIntValue()"); line("if PortOn(r) then"); line("ceTrace(\"PORTB\" .. r .. \"=0\")"); line("else"); line("ceTrace(\"PORTB\" .. r .. \"=1\")"); line("end"); line("item:GetItem(1):SetValue(PortOnText(r))"); line("end");
    line("function PortBack()"); line("local list = gBrowser:GetTagByName(\"listPortWeapons\")"); line("list:SetSelected(false)"); line("list:SetVisible(false)"); line("gCriteriaList:SetVisible(true)"); line("gCriteriaList:SetSelected(true)"); line("UpdateLegend()"); line("UpdateDescription()"); line("end");
    line("function PortRules()"); line("local bots = gBotCountTag:GetIntValue()"); line("if bots > 15 then"); line("gGameState:SetMaxPlayerCount(bots + 2)"); line("end"); line("gGameState:SetAutoFactionBalancingEnabled(" + pv(R_BALANCE) + " == 1)"); // the player needs a place too, and the places are an even number
    line("local factions = { FACTION_SHORT_NONE, FACTION_SHORT_ISA, FACTION_SHORT_HGH }"); line("gGameState:SetBotFaction(factions[" + pv(R_FACTION) + " + 1])"); line("gGameState:SetFriendlyFireEnabled(" + pv(R_FRIENDLY) + " == 1)"); line("gGameState:SetEnemiesOnRadar(" + pv(R_RADAR) + ")"); line("gGameState:SetBadgeCombosEnabled(" + pv(R_COMBOS) + " == 1)");
    line("local left = 0"); line("for ix = 1, gBadgeManager:AllWeaponCount()"); line("do"); line("local w = gBadgeManager:AllWeapon(ix - 1)"); line("if (w:IsBadgeItem() and not gBadgeManager:IsFallBackWeapon(w)) then"); line("if PortOn(" + W + ") then"); line("left = left + 1"); line("else"); line("gGameState:SetWeaponEnabled(ix - 1, false)"); line("end"); line("end"); line("end");
    line("if left == 0 then"); line("for ix = 1, gBadgeManager:AllWeaponCount()"); line("do"); line("if gBadgeManager:AllWeapon(ix - 1):GetName() == \"HGH_StA18_Pistol\" then"); line("gGameState:SetWeaponEnabled(ix - 1, true)"); line("end"); line("end"); line("end"); line("end"); // as the online page does: at least this one stays
    line("function PortBadges()"); // the two things a badge can do, as the online page's ALLOWED BADGES
    for (auto& [badge, what] : { std::pair<const char*, std::array<const char*, 2>>{ "BADGE_TACTICAL", { "TacticalAirSupport", "TacticalSpawnArea" } }, { "BADGE_ENGINEERING", { "EngineerSentryTurrets", "EngineerActivateRepair" } }, { "BADGE_MEDICAL", { "MedicRevive", "MedicHealthPack" } }, { "BADGE_SABOTAGE", { "SaboteurDisguise", "SaboteurC4" } }, { "BADGE_ASSAULT", { "AssaultHeavyArmour", "AssaultBoost" } }, { "BADGE_SCOUT", { "ScoutCloakSuit", "ScoutSpotAndMark" } } }) {
        line("if not PortOn(" + num(R_BADGE) + " + " + badge + ") then"); for (const char* w : what) line("gGameState:Set" + std::string(w) + "Enabled(false)"); line("end"); }
    line("end");
    line("function PortMissions( inGameState )"); line("if " + pv(R_BC) + " + " + pv(R_AS) + " + " + pv(R_SR) + " + " + pv(R_CH) + " + " + pv(R_SD) + " == 0 then"); line("AddAllMissions( inGameState )"); line("return"); line("end"); line("local m = nil"); line("local t = 0"); // none left: all of them
    auto type = [&](const char* id, int r, const std::string& add) { line("t = " + pv(r)); line("m = GetMissionByType(" + std::string(id) + ")"); line("if t > 0 then"); f += add; line("else"); line("inGameState:ClearAllowedMissionByType(m.type)"); line("end"); };
    type("MISSION_CAPTURE_AND_HOLD", R_CH, "inGameState:SetMissionCaptureAndHold(true, " + pv(R_CH_POINTS) + ", " + pv(R_CH_TIME) + ", t * 60)" + nl); type("MISSION_ASSASSINATION", R_AS, "local d = " + pv(R_AS_DEFEND) + nl + "if t <= d then" + nl + "t = d + 1" + nl + "end" + nl + "inGameState:SetMissionAssassination(true, m.target, d * 60, m.targetcount, m.selectcount, t * 60)" + nl); // longer than its target has to last, as online
    type("MISSION_BODY_COUNT", R_BC, "inGameState:SetMissionBodyCount(true, " + pv(R_BC_KILLS) + ", t * 60)" + nl); type("MISSION_SEARCH_AND_RETRIEVE", R_SR, "inGameState:SetMissionSearchAndRetrieve(true, " + pv(R_SR_FLAGS) + ", t * 60)" + nl); type("MISSION_SEARCH_AND_DESTROY", R_SD, "inGameState:SetMissionSearchAndDestroy(true, m.explosive_place_time, m.explosive_defuse_time, " + pv(R_SD_FUSE) + ", t * 60)" + nl); line("end");
    std::string said, says; bool plain = false; for (int k = FIRST; k < row; k++) said += "," + nl + "\"" + (num(k) == weapons ? T("Choose the weapons of the match") : num(k) == badges ? T("Choose the badges of the match") : k == reset ? " " : T("Change the rules of the match")) + "\"";
#ifndef K2XPC_GUI
    if (getenv("KZ_LUA_LOG")) { plain = getenv("KZ_SKIRMISH_PLAIN") != nullptr; f += "function PortSays(a)" + nl; for (const char* n : { "GetMaxPlayerCount", "GetMaxBotCount", "GetBotFaction", "GetDifficulty", "GetAutoFactionBalancingEnabled", "GetFriendlyFireEnabled", "GetEnemiesOnRadar", "GetBadgeCombosEnabled", "GetAllowedMissionTypeCount" }) line("ceTrace(a .. \" " + std::string(n) + " \" .. tostring(gGameState:" + n + "()))");
        line("for ix = 1, gBadgeManager:AllWeaponCount()"); line("do"); line("local w = gBadgeManager:AllWeapon(ix - 1)"); line("ceTrace(a .. \" \" .. ix .. \" \" .. w:GetName() .. \" \" .. tostring(gGameState:GetWeaponEnabled(ix - 1)) .. \" badge \" .. tostring(w:IsBadgeItem()) .. \" fallback \" .. tostring(gBadgeManager:IsFallBackWeapon(w)))"); line("end"); line("for b = 0, 6"); line("do"); line("ceTrace(a .. \" badge \" .. b .. \" \" .. gBadgeManager:GetBadgeName(b) .. \" weapons \" .. gBadgeManager:GetWeaponCount(b, 1) .. \" \" .. gBadgeManager:GetWeaponCount(b, 2) .. \" off \" .. tostring(gBadgeManager:IsBadgeDisabled(b)))"); line("end"); line("ceTrace(a .. \" \" .. gGameState:ToString())"); line("end"); says = "PortSays(\"set\")" + nl; }
#endif
    const std::string last = "<_i: name=\"!\" g=\"101\" />", close = tag("i", 102) + " " + tag("l", 1);
    return replace_once(s, "p=\"196,196,700,100\"", "p=\"196,196,700," + num(SHOWN * ROW + 28) + "\"") && replace_once(s, "name=\"listCriteria\" c=\"_Normal\" p=\"14,14,,72\"", "name=\"listCriteria\" c=\"_Normal\" p=\"14,14,," + num(SHOWN * ROW) + "\"")
        && replace_once(s, last, last + " <_i name=\"botnr15\" c=\"_Medium\" p=\"" + num(15 * SPIN) + ",,,24\" g=\"" + num(extra) + "\" t=\"16\" v=\"16\" />" + tag("i", extra)) && replace_once(s, close, tag("i", 102) + list + " " + tag("l", 1) + arms)
        && replace_once(s, "\"" + nl + "}" + nl + "function OnEnterPage()" + nl + "gMapOptions", "\"" + said + nl + "}" + nl + "function OnEnterPage()" + nl + "gMapOptions")
        && replace_once(s, "gBotCountTag:SetIntValue(16)" + nl, "PortLoad()" + nl) && replace_once(s, "function StartGame()" + nl + "SetGameState()" + nl, f + "function StartGame()" + nl + "local at = gCriteriaList:GetSelectedIndex()" + nl + "if at == " + weapons + " or at == " + badges + " then" + nl + "PortOut(at == " + badges + ")" + nl + "return" + nl + "end" + nl + "if at == " + num(reset) + " then" + nl + "ceTrace(\"PORTB-1\")" + nl + "PortLoad()" + nl + "return" + nl + "end" + nl + "PortSave()" + nl + "SetGameState()" + nl)
        && replace_once(s, "function ClosePage()" + nl + "gBrowser:Back()", "function ClosePage()" + nl + "PortSave()" + nl + "gBrowser:Back()")
        && replace_once(s, ":SetValue(gCriteriaDescription[listbox:GetSelectedIndex()+1])" + nl, ":SetValue(gCriteriaDescription[listbox:GetSelectedIndex()+1])" + nl + "if listbox:GetSelectedIndex() == " + weapons + " or listbox:GetSelectedIndex() == " + badges + " or listbox:GetSelectedIndex() == " + num(reset) + " then" + nl + "gBrowserContext:SetPageValue(\"buttonlegend.ok\", \"" + change + "\")" + nl + "else" + nl + "gBrowserContext:SetPageValue(\"buttonlegend.ok\", \"" + start + "\")" + nl + "end" + nl)
        && replace_once(s, "AddAllMissions( gGameState)" + nl, (plain ? "AddAllMissions( gGameState)" + nl : "PortMissions( gGameState )" + nl + "PortRules()" + nl + "PortBadges()" + nl) + says) && (says.empty() || replace_once(s, "function SetGameState()" + nl + "gGameState:ResetGame()" + nl + "gGameState:SetMaxPlayerCount(16)", "function SetGameState()" + nl + "gGameState:ResetGame()" + nl + "PortSays(\"reset\")" + nl + "gGameState:SetMaxPlayerCount(16)"));
}
static const struct Page { const char* package, * file, * id; bool (*edit)(std::string&); } pages[] = { { "(no package)", "/kin/menu/startscreen.jsp", "", edit_title }, { "(no package)", "/kin/menu/intro/introfmvmov.jsp", "", edit_intro }, { "(no package)", "/kin/menu/intro/introsavewarning.jsp", "", edit_notice }, { "(no package)", "/kin/menu/options/languageselect.jsp", "", edit_language }, { "(no package)", "/kin/menu/campaign/campaigndifficultyselect.jsp", "", edit_difficulty }, { "(no package)", "/kin/menu/campaign/campaignstatistics.jsp", "", edit_upload }, { "(no package)", "/kin/menu/botzone/botzonecreategame.jsp", "", edit_skirmish }, { "(no package)", "/kin/menu/misc/networkerror.jsp", "", edit_error }, { "(no package)", "/kin/menu/online/connect/license.jsp", "", edit_license }, { "CachedJspMainMenu.core", "/kin/menu/mainmenu.jsp", "kin-preparsed_menu_mainmenu", edit_page }, { "CachedJspIngameSP.core", "/kin/menu/campaign/options.jsp", "kin-preparsed_menu_campaign_options", edit_pause }, { "CachedJspIngameMP.core", "/kin/menu/online/game/options.jsp", "kin-preparsed_menu_online_game_options", edit_match_pause } };
// The package is a dump of objects: a table with the size of each, then the objects. A page is {size of what follows, text}, the text {FE, 16-bit length, bytes}.
static bool edit_package(std::vector<u8>& d, const Page& what, size_t blanks) {
    const std::string first = std::string("<SVML> <PAGEID name=\"") + what.id + "\""; std::string all((char*)d.data(), d.size()); size_t i = all.find(first); if (i == all.npos || i < 12 || all.find(first, i + 1) != all.npos) { kz_log("port menu: the page %s is not there exactly once", what.id); return false; }
    const bool wide = d[i - 5] == 0xFF && !d[i - 4]; const u32 turn = wide ? 0 : 2; /* we always write the long form */ u32 lb = wide ? 4 : 2, sb = lb + 1 + 4, len = (u32)be(&d[i - lb], lb), size = (u32)be(&d[i - sb], 4); // a length of 65535 or more takes {FF, 32 bits}
    if (d[i - lb - 1] != (wide ? 0xFF : 0xFE) || d[i - sb - 1] != 0x80 || size != len + lb + 1 || i + len > d.size()) { kz_log("port menu: unexpected package layout: %s", [&] { std::string h; for (int k = 10; k; k--) { char b[4]; snprintf(b, 4, "%02X ", d[i - k]); h += b; } return h; }().c_str()); return false; }
    std::string page = all.substr(i, len); size_t t = all.npos; u32 extra = 0, hits = 0; // the table counts a few bytes more: the page's name and flags
    for (extra = 8; extra < 64; extra++) { u8 key[11] = { 0x80, 0, 0, 0, 0, 0x10, 0x81, 0, 0xFF, 0xFF, 0xFF }; put(key + 1, 4, size + extra); size_t at = all.substr(0, 8192).find(std::string((char*)key, 11)); if (at != all.npos) { t = at; hits++; break; } }
    if (!hits) { kz_log("port menu: no table entry for a page of %X", size); return false; }
    if (static const bool log = getenv("KZ_MENU_LOG") != nullptr; log) kz_log("port menu: %s at %zX, %u bytes (head %u), table entry at %zX counts %u (+%u), package %zu bytes", what.id, i, len, wide ? 4u : 2u, t, size + extra, extra, d.size());
    if (!what.edit(page)) return false; page.append(blanks, ' '); while ((page.size() + turn - len) % 16) page += ' '; // compiled scripts further on are aligned
    const u32 now = (u32)page.size() + 5; put(&d[t + 1], 4, now + extra); u8 head[10] = { 0x80 }; put(head + 1, 4, now); head[5] = 0xFF; put(head + 6, 4, page.size()); d.erase(d.begin() + (i - sb - 1), d.begin() + i + len); std::vector<u8> in(head, head + 10); in.insert(in.end(), page.begin(), page.end()); d.insert(d.begin() + (i - sb - 1), in.begin(), in.end()); return true;
}


// ---- pages on the way into a match
// The first page of all. A new player's first start went on to the brightness before anything else was seen; it stays where the options have it (GoToGammaCorrection)
static bool edit_first(std::string& s) { return replace_once(s, "\"index.gotogammacorrection\", \"true\")", "\"index.gotogammacorrection\", \"false\")"); }
// A new player's first WARZONE asks for a region, from the server's list. With one entry there is nothing to choose: the page takes it by itself, as a press on it does. OPTIONS, CHANGE REGION is another page
static bool edit_region(std::string& s) {
    return replace_once(s, "<_s name=\"regionselect\" >" + nl, "<_s name=\"regionselect\" >" + nl + "local gTaken = false" + nl)
        && replace_once(s, "function RenderLegend()" + nl, "function OnUpdatePage()" + nl + "if not gTaken and gNet:GetUniverse():GetLocationCount() == 1 and gListTag and gListTag:GetSelectedItem() then" + nl + "gTaken = true" + nl + "OnClick()" + nl + "end" + nl + "end" + nl + "function RenderLegend()" + nl);
}
// JOIN GAME. The search always asked the server for one kind of match, ranked or unranked, and began with ranked: a match with bots, which the game makes unranked, was never found by who did not know.
// RANKED MATCH now has ALL as well, in the words of the row above it, and begins with it; YES and NO stay what they were, for as long as the game runs (the profile only has room for those two). With ALL the
// request goes out without that question: ceTrace("PORTj"), search_filters. QUICK JOIN looks for a ranked match first, as before, and when there is none, or none lets the player in, for an unranked one.
// Where nothing is found the page says what to do. Update 1.28 brought a new page for its 13 languages (added_data_ps3.psarc); the others have the disc's, without the row and with a call the update's engine no longer has.
// The matches of all servers stand in one list: where more people are first, then the shorter delay, full ones last (warzone.cpp, rank_of). A press on one of another server goes there. Their numbers are below -1,
// those of the rows that are no match below -1000. The page of 13 languages has 50 rows and more pages, the disc's as many as its list holds. While the player looks at the list it is asked for again every 15 seconds,
// without the box that says so, and the row chosen stays the one chosen.
// With no match anywhere the list was empty, with nothing to press. Now it has rows that start one, on the game's own page for it (edit_create), and one that takes the player's choices back when only those hide what is there.
static std::string lua(std::string s) { std::erase(s, '\r'); for (size_t i = 0; (i = s.find('\n', i)) != s.npos; i += nl.size()) s.replace(i, 1, nl); return s; }
static std::string filled(std::string s, const std::string& what, const std::string& with) { for (size_t i = 0; (i = s.find(what, i)) != s.npos; i += with.size()) s.replace(i, what.size(), with); return s; }
static bool edit_others(std::string& s, bool wide) {
    const std::string id = "local game_id = gGameList:GetSelectedItem():GetIntValue()" + nl, render = "function RenderResults(filteredgamelist)" + nl, clear = "gGameList:Clear()" + nl, refresh = "gGameList:Refresh()" + nl;
    std::string rows = lua(R"lua(global gPortNext = 0
global gPortUntil = 0
global gPortQuiet = false
global gPortKey = nil
global gPortIx = 0
function PortKey(id)
if id < -1 and id > -1000 then
return ceTrace("PORTnu"..(-2 - id))
end
return ""..id
end
function PortKeep()
gPortKey = nil
gPortIx = 0
if gGameList:Count() > 0 and gGameList:GetSelectedIndex() ~= -1 then
gPortIx = gGameList:GetSelectedIndex()
gPortKey = PortKey(0 + gGameList:GetSelectedItem():GetIntValue())
end
end
function PortOther(item, nr, i)
RenderGameItem(item, nr, -2 - i, ceTrace("PORTnt"..i) or " ", ceTrace("PORTnl"..i) == "1", 0, 0, ceTrace("PORTnf"..i) or "", 0)
@OTHER@end
function PortStartRow(id, words)
local item = gGameList:AddItem()
@PLAIN@item:SetIntValue(id)
item:GetItem(1):SetValue(words)
end
function PortRender(list)
local own = list:Count()
local first = 0
local last = true
@PAGE@if own > @ROOM@ then
own = @ROOM@
end
local order = {}
for i = 0, own - 1 do
order[i + 1] = { id = first + i, own = true, key = 0 + (ceTrace("PORTnR-1,"..list:GetPlayerCount(first + i)..","..list:GetMaxPlayerCount(first + i)) or 0) }
end
local more = 0
if last then
more = 0 + (ceTrace("PORTnn") or 0)
end
if more > @ROOM@ - own then
more = @ROOM@ - own
end
for i = 0, more - 1 do
order[getn(order) + 1] = { id = i, own = false, key = 0 + (ceTrace("PORTnR"..i) or 0) }
end
for i = 2, getn(order) do
local row = order[i]
local k = i - 1
while k > 0 and order[k].key < row.key do
order[k + 1] = order[k]
k = k - 1
end
order[k + 1] = row
end
local chosen = -1
for i = 1, getn(order) do
if gGameList:Count() < @ROOM@ then
local nr = gGameList:Count()
local item = gGameList:AddItem()
local k = order[i].id
if order[i].own then
RenderGameItem(item, nr, list:GetId(k), list:GetName(k), list:GetHasPassword(k), list:GetPlayerCount(k), list:GetMaxPlayerCount(k), list:GetGameState(k), list:GetLocationID(k))
@OWN@else
PortOther(item, nr, k)
end
if gPortKey ~= nil and PortKey(0 + item:GetIntValue()) == gPortKey then
chosen = nr
end
end
end
gSearchMsg:SetValue(" ")
if gGameList:Count() == 0 then
local left = ceTrace("PORTnL")
local words = "@NOBODY@"
if left then
PortStartRow(-1003, "@ALL@")
words = "@LEFT@"
end
PortStartRow(-1002, "@BOTS@")
PortStartRow(-1001, "@START@")
gSearchMsg:SetValue(words.."<br>@HERE@<br>"..(ceTrace("PORTne") or ""))
for i = 0, gGameList:Count() - 1 do
if PortKey(0 + gGameList:GetItem(i):GetIntValue()) == gPortKey then
chosen = i
end
end
gBrowser:GetTagByName("listContextMenu"):GetItem(1):SetSelectable(false)
else
gBrowser:GetTagByName("listContextMenu"):GetItem(1):SetSelectable(true)
end
if chosen < 0 then
chosen = gPortIx
if chosen > gGameList:Count() - 1 then
chosen = gGameList:Count() - 1
end
end
gGameList:SetSelectedIndex(chosen)
gPortQuiet = false
gPortNext = gBrowser:GetTime() + 15
end
function PortAgain()
if gStatus == STATUS_SEARCHING and gPortQuiet and gBrowser:GetTime() > gPortUntil then
gPortQuiet = false
gStatus = STATUS_IDLE
gPortNext = gBrowser:GetTime() + 15
end
if gStatus == STATUS_IDLE and gPortNext > 0 and gBrowser:GetTime() > gPortNext then
gPortNext = gBrowser:GetTime() + 1
if gGameList:IsSelected()@FIRST@ and not gBrowser:IsPopupOpened() and not gBrowser:GetTagByName("clippingPanelContextMenu"):IsSelected() then
gPortQuiet = true
gPortUntil = gBrowser:GetTime() + 10
ceTrace("PORTna")
SetSearchOptions()
gStatus = STATUS_SEARCHING
end
end
end
function PortStart(id)
gStatus = STATUS_IDLE
gPortNext = 0
gPortQuiet = false
if id == -1003 then
gBrowser:CallFunction("joinscript", "PortAll()")
else
DeInitGameList()
gBrowserContext:SetApplicationValue("port.create", ""..id)
gBrowser:OpenPage("file:///kin/menu/online/creategame/creategamepresetmenu.jsp")
end
end
)lua");
    auto fill = [&](const char* what, const std::string& with) { rows = filled(rows, what, with); }; auto L = [](const char* t) { return lua(t); };
    fill("@ROOM@", wide ? "gGameList:MaxItems()" : "gClientPageSize"); fill("@PAGE@", wide ? "" : L("first = GetListIndex(0)\nown = own - first\nlast = IsMaxServerPageReached()\n")); fill("@FIRST@", wide ? "" : " and gPageNumber == 0"); // further pages stay as they are
    // The game takes a page of the server for the last one only when it is empty, also when the first one was not full: then the others' matches stood alone on a second page, and NEXT PAGE led to nothing
    if (!wide && !(replace_once(s, "return (IsMaxClientPageReached() and game_list:IsLastPage())" + nl, "return (IsMaxClientPageReached() and (game_list:IsLastPage() or game_list:Count() < gServerPageSize))" + nl) && replace_once(s, "if( IsFirstServerPageReached() ) then" + nl, "if( IsFirstServerPageReached() and IsMaxServerPageReached() ) then" + nl + "gBrowserContext:SetPageValue(\"buttonlegend.leftright\", \"\")" + nl + "elseif( IsFirstServerPageReached() ) then" + nl))) return false;
    fill("@OTHER@", wide ? L("item:GetItem(2):SetValue(ceTrace(\"PORTnV\"..i) or \" \")\nif ceTrace(\"PORTnd\"..i) == nil then\nitem:GetItem(3):SetValue(\"(\"..(ceTrace(\"PORTno\"..i) or \"\")..\")\")\nend\n") : L("if ceTrace(\"PORTnd\"..i) == nil then\nitem:GetItem(2):SetValue(ceTrace(\"PORTno\"..i) or \" \")\nitem:GetItem(3):SetValue(\"-\")\nend\n"));
    fill("@OWN@", wide ? L("item:GetItem(2):SetValue(ceTrace(\"PORTnS\") or \" \")\n") : ""); fill("@PLAIN@", wide ? L("RenderSelectedMissionList(\"texture_mission\"..(gGameList:Count() - 1), {})\nitem:GetItem(2):SetValue(\" \")\nitem:GetItem(3):SetValue(\" \")\nitem:GetItem(5):SetValue(\"Transparent\")\nitem:GetItem(5):SetMarked(false)\n") : L("item:GetItem(2):SetValue(\" \")\nitem:GetItem(3):SetValue(\"-\")\nitem:GetItem(0):SetValue(\"Transparent\")\nitem:GetItem(0):SetMarked(false)\n"));
    fill("@NOBODY@", T("Nobody has a match open now")); fill("@LEFT@", filled(T("Open matches your search leaves out: {N}"), "{N}", "\"..left..\"")); fill("@HERE@", T("Start one here: everybody sees it in this list and can join you")); fill("@ALL@", T("SHOW ALL MATCHES")); fill("@START@", T("START A MATCH")); fill("@BOTS@", T("START WITH BOTS"));
    // The page's own rows are put in by PortRender as well
    { const size_t f = s.find(render + clear), from = f == s.npos ? f : f + render.size() + clear.size(), to = s.find(refresh, from); if (to == s.npos) return false; const std::string end = "gGameList:SetSelectedIndex(0)" + nl; const size_t a = s.find(wide ? "if (filteredgamelist:Count()~=0) then" : "for i =0, count - 1" + nl, from), b = wide ? to : s.find(end, from) + end.size(); if (a >= b || b > to) return false;
      s.insert(to, "PortRender(filteredgamelist)" + nl); s.erase(a, b - a); s.insert(from - clear.size(), "PortKeep()" + nl); }
    // A row says how many players are in it, 1/32: with six bots in the match that looks empty. Its settings have their number
    const std::string count = "gGameState:GetPlayerCount()..\"/\"..gGameState:GetMaxPlayerCount()", size = wide ? "item:GetItem(3):SetValue(\"(\".." + count + "..\")\")" + nl : "item:GetItem(2):SetValue(\"\".." + count + ")" + nl;
    if (!replace_once(s, size, size + "if gGameState:GetMaxBotCount() ~= 0 then" + nl + size.substr(0, size.size() - 3) + "..\"  " + T("BOTS") + ": \"..gGameState:GetMaxBotCount())" + nl + "end" + nl)) return false;
    auto all = [&](const std::string& from, const std::string& to) { int k = 0; for (size_t i = 0; (i = s.find(from, i)) != s.npos; k++) { s.replace(i, from.size(), to); i += to.size(); } return k == 50; }; // room for it in each row: from the name, which moves along when it is longer; on the disc's page from the place, where the server's name is
    if (!(wide ? all("_loc\" c=\"_MediumScrollX\" p=\"373,,290,\"", "_loc\" c=\"_SmallScrollX\" p=\"373,,120,\"") && all("_ply\" c=\"_Medium\" p=\"508,,135,\"", "_ply\" c=\"_Small\" p=\"495,,145,\"") : all("_nam\" c=\"_SmallScrollX\" p=\"35,,280,\"", "_nam\" c=\"_SmallScrollX\" p=\"35,,215,\"") && all("_ply\" c=\"_Small\" p=\"320,,100,\"", "_ply\" c=\"_Small\" p=\"255,,165,\""))) { kz_log("port menu: the rows of the search are not as expected"); return false; }
    // Beside the list the update's page has the place of a match, which is the same for all here: the server is told there. A server that does not tell its matches has no more to show
    const std::string detail = "if( gGameList:GetSelectedIndex() ~= -1", ends = "ceTrace(\"UpdateGameInfo() end: \"", tell = "function PortServer()" + nl + "local server = \" \"" + nl + "local ranks = \"" + T("SERVER") + "\"" + nl + "if gGameList:GetSelectedIndex() ~= -1 then" + nl + "local at = 0 + gGameList:GetSelectedItem():GetIntValue()" + nl + "server = ceTrace(\"PORTnS\")" + nl + "if at < -1 and at > -1000 then" + nl + "server = ceTrace(\"PORTnV\"..(-2 - at))" + nl + "end" + nl + "ranks = ceTrace(\"PORTny\"..(-2 - at)) or ranks" + nl + "end" + nl
        + "if server then" + nl + "gBrowser:GetTagByName(\"textStatus\"):SetValue(ranks)" + nl + "gBrowser:GetTagByName(\"text_region\"):SetValue(server)" + nl + "end" + nl + "end" + nl;
    if (!wide && !(replace_once(s, detail + ") then" + nl, detail + " and gGameList:GetSelectedItem():GetItem(3):GetValue() ~= \"-\") then" + nl) && replace_once(s, ends, "PortServer()" + nl + ends) && replace_once(s, "<_t name=\"text_region\" c=\"_Small\" p=\"14,37,120,24\"", "<_t name=\"text_region\" c=\"_Small\" p=\"14,37,240,24\"") && replace_once(s, "function UpdateGameInfo()" + nl, tell + "function UpdateGameInfo()" + nl))) return false;
    const std::string go = "function PortGo(how, i)" + nl + "if ceTrace(\"PORTn\"..how..i) then" + nl + "gStatus = STATUS_IDLE" + nl + "DeInitGameList()" + nl + "gBrowser:DisableNavigation()" + nl + "gBrowser:BackToPage(\"file:///kin/menu/mainmenu.jsp\")" + nl + "return true" + nl + "end" + nl + "end" + nl;
    // Come here to a match on this server (PORTni): on into it, as a press on its row does. Else to the list at once: what to search for was asked first, and is now one step back
    const std::string come = "function PortCome()" + nl + "local to = ceTrace(\"PORTni\")" + nl + "if to == nil or to == \"l\" then" + nl + "gBrowser:CallFunction(\"joinscript\", \"SearchGame()\")" + nl + "elseif to then" + nl + "gBrowser:DisableNavigation()" + nl + "if strsub(to, 1, 1) == \"s\" then" + nl + "gBrowser:CallFunction(\"joingamefunctions\", \"JoinAsSpectator(\"..strsub(to, 2)..\")\")" + nl + "else" + nl + "gBrowser:CallFunction(\"joingamefunctions\", \"JoinAsPlayer(\"..strsub(to, 2)..\")\")" + nl + "end" + nl + "end" + nl + "end" + nl;
    const std::string press = id + "if ( game_id ~= -1 ) then" + nl; for (const char* how : { "h", "g" }) { const size_t i = s.find(press); if (i == s.npos) return false; s.replace(i, press.size(), "local game_id = 0 + gGameList:GetSelectedItem():GetIntValue()" + nl + "gPortNext = 0" + nl + "gPortQuiet = false" + nl + "gStatus = STATUS_IDLE" + nl + "if ( game_id < -1000 ) then" + nl + (*how == 'g' ? "PortStart(game_id)" + nl : "") + "elseif ( game_id < -1 ) then" + nl + "PortGo(\"" + how + "\", -2 - game_id)" + nl + "elseif ( game_id ~= -1 ) then" + nl); } // to watch comes first, then to play
    const std::string update = "function OnUpdatePage()" + nl + "if (gStatus == STATUS_SEARCHING or gStatus == STATUS_SEARCHING_QUICKJOIN) then" + nl, last = "if( gQuickJoinGameIndex < gameinfo:Count() ) then" + nl, none = "if (list:Count() == 0) then" + nl + "gStatus = STATUS_IDLE" + nl;
    for (const char* f : { "function SetSearchRequest()", "function SetQuickJoinSearchRequest()" }) if (!replace_once(s, f + nl, f + nl + "gPortQuiet = false" + nl + "ceTrace(\"PORTna\")" + nl)) return false;
    size_t n = 0; for (size_t i = 0; (i = s.find("list:GetState() == INITIALIZED)", i)) != s.npos; n++) { const std::string to = "list:GetState() == INITIALIZED and ceTrace(\"PORTnw\") ~= \"1\")"; s.replace(i, 31, to); i += to.size(); } // the others' answers, for a moment
    if (wide) for (size_t i = 0; (i = s.find("if (list:GetState() == INITIALIZED", i)) != s.npos; i += 20) s.insert(i + 4, "list ~= nil and "); // the player may have gone back while it was asked for
    const std::string closes = "gBrowser:ClosePopup()" + nl + "if (list:Count() == 0) then", fails = "else" + nl + "DisplayError( "; // a box that is open while the list is asked for quietly is not this page's
    return n && replace_once(s, fails, "else" + nl + "PortRender(gameinfo)" + nl + fails.substr(4 + nl.size())) && replace_once(s, closes, "if not gPortQuiet then" + nl + "gBrowser:ClosePopup()" + nl + "end" + nl + closes.substr(closes.find(nl) + 2)) && replace_once(s, render, rows + go + come + render) && replace_once(s, "function ResetSearch()" + nl, lua("function PortAll()\ngPlayerProfile:ResetJoinGame()\ngBrowserContext:SetApplicationValue(\"port.ranked\", \"-1\")\nLoadJoinGameOptions()\nSearchGame()\nend\nfunction ResetSearch()\n"))
        && replace_once(s, update, "global gPortCome = false" + nl + "function OnUpdatePage()" + nl + "if not gPortCome then" + nl + "gPortCome = true" + nl + "PortCome()" + nl + "end" + nl + "PortAgain()" + nl + update.substr(update.find(nl) + 2))
        && replace_once(s, last, "if gQuickJoinGameIndex >= gameinfo:Count() and PortGo(\"g\", ceTrace(\"PORTnq\") or \"-1\") then" + nl + "return" + nl + "end" + nl + last)
        && (!wide || replace_once(s, none, "if (list:Count() == 0 and gStatus == STATUS_SEARCHING_QUICKJOIN and PortGo(\"g\", ceTrace(\"PORTnq\") or \"-1\")) then" + nl + "return" + nl + "elseif (list:Count() == 0 and gStatus == STATUS_SEARCHING_QUICKJOIN) then" + nl + "RenderResults(list)" + nl + "gStatus = STATUS_IDLE" + nl)); }
// The game's page with the servers opens only for OPTIONS, CHANGE SERVER: with one entry it goes on by itself. What is chosen there is where the main menu signs in next
static bool words(std::string& s, const std::string& name, const std::string& to) { const size_t a = s.find("<_t name=\"" + name + "\""), b = a == s.npos ? a : s.find('>', a), e = b == s.npos ? b : s.find("</_t>", b); if (e == s.npos) return false; s.replace(b + 1, e - b - 1, to); return true; }
static bool edit_servers(std::string& s) { const std::string press = "if( ix >= 0 ) then" + nl + "OpenUniverse( ix )" + nl; return words(s, "pageTitle", T("SERVERS")) && words(s, "pageSubTitle", T("Choose the server you want to play on")) && replace_once(s, press, "if( ix >= 0 and ceTrace(\"PORTnx\"..ix) ) then" + nl + "Back()" + nl + "elseif( ix >= 0 ) then" + nl + "OpenUniverse( ix )" + nl); }
// WARZONE's own menu says on which server the player is, that a new match will be there, and beside JOIN GAME what is going on everywhere, looked at again every five seconds
static bool edit_online(std::string& s) {
    const std::string first = "global gIsFirstFrame = true" + nl, enter = "function OnEnterPage()" + nl + "if( gBrowser:IsPopupOpened() ) then" + nl, update = "function OnUpdatePage()" + nl + "if (gMenuSelectChange", make = "function CreateClan()" + nl;
    return replace_once(s, first, first + lua("global gPortGone = false\nglobal gPortLook = 0\nglobal gPortJoin = nil\nglobal gPortNow = nil\nfunction PortLook()\nif gBrowser:GetTime() < gPortLook then\nreturn\nend\ngPortLook = gBrowser:GetTime() + 5\nlocal now = ceTrace(\"PORTnz\")\nif now == gPortNow then\nreturn\nend\ngPortNow = now\nif gPortJoin == nil then\ngPortJoin = gMenu[1].links[1].description\nend\ngMenu[1].links[1].description = gPortJoin\nif now ~= nil then\ngMenu[1].links[1].description = gPortJoin..\"  -  \"..now\nif strsub(now, 1, 1) == \"!\" then\ngMenu[1].links[1].description = strsub(now, 2)\nend\nend\nif gDescription ~= nil then\nRenderDescription()\nend\nend\n"))
        && replace_once(s, enter, "function OnEnterPage()" + nl + "local server = ceTrace(\"PORTns\")" + nl + "if server then" + nl + "gBrowser:GetTagByName(\"pageSubTitle\"):SetValue(\"" + T("SERVER") + ": \"..server)" + nl + "gMenu[1].links[2].description = \"" + T("Your match will be on this server") + ": \"..server" + nl + "end" + nl
            + "if ceTrace(\"PORTnm\") then" + nl + "local at = 3" + nl + "if gPlayerProfile:ShowBuildInfo() then" + nl + "at = 4" + nl + "end" + nl + "gMenu[5].links[at] = { title = \"" + T("CHANGE SERVER") + "\", link = \"static://script.menuscript.PortServers\", description = \"" + T("Choose the server you want to play on") + "\" }" + nl + "end" + nl + enter.substr(enter.find(nl) + 2))
        && replace_once(s, update, "function OnUpdatePage()" + nl + "if not gPortGone and ceTrace(\"PORTnj\") then" + nl + "gPortGone = true" + nl + "gBrowser:OpenPage(\"file:///kin/menu/online/joingame/joinsearch.jsp\")" + nl + "end" + nl + "PortLook()" + nl + update.substr(update.find(nl) + 2))
        && replace_once(s, make, "function PortServers()" + nl + "ceTrace(\"PORTnc\")" + nl + "gBrowser:BackToPage(\"file:///kin/menu/mainmenu.jsp\")" + nl + "end" + nl + make); }
// CREATE GAME: the first of its matches a second time, with bots for the places that nobody has taken: a match of one is no match. It is never a ranked one. JOIN GAME leads here when nobody plays (PortStart), and then the match is made at once: one press there is all it takes
constexpr int kBots = 11; // six against six with the one who starts it
static bool edit_create(std::string& s) {
    const std::string menu = "global gMenu = {" + nl; const size_t m = s.find(menu), a = m == s.npos ? m : s.find("title = \"", m), b = a == s.npos ? a : s.find('"', a + 9), end = b == s.npos ? b : s.find("}," + nl, b); if (end == s.npos || end - b > 20) return false; const std::string title = s.substr(a + 9, b - a - 9);
    const bool update = s.find("SetIntValue(-1*ix)") != s.npos; // the disc's page, in the languages the update leaves alone, has a fixed number of rows: one more would push out a match the player saved
    if (update) { s.insert(end + 2 + nl.size(), lua("{\nprefab_id = 21,\ntitle = \"" + title + "  +  " + T("BOTS") + "\"\n},\n"));
        if (!replace_once(s, "SetPrefab( gMenu[preset_index].prefab_id, gGameState )" + nl + "gGameState:SetCustomGame(false)" + nl, lua("SetPrefab( gMenu[preset_index].prefab_id, gGameState )\ngGameState:SetCustomGame(false)\nif gMenu[preset_index].prefab_id == 21 then\nceTrace(\"PORTnB1\")\nend\n"))) return false; }
    const std::string by = "gBrowser:TruncateString(gNet:GetCurrentPlayer():GetPlayerName(), 16)"; // a match gets the name of the player who starts it: else all are called WARZONE, and nobody finds a friend's in the list
    return replace_once(s, update ? "CreateGame(gBrowser:DecodeRichText(gMenu[preset_index].title), " : "CreateGame(gMenu[preset_index].title, ", "CreateGame(" + by + ", ") && replace_once(s, "if( inNumber == 1 ) then" + nl, lua("if( inNumber == 21 ) then\nPrefabWarzone( inGameState )\ninGameState:SetMaxBotCount(" + std::to_string(kBots) + ")\ninGameState:SetRankedMatch(false)\nelseif( inNumber == 1 ) then\n"))
        && replace_once(s, "function ClickAccept()" + nl, lua("function ClickAccept()\nceTrace(\"PORTnB0\")\n"))
        && replace_once(s, "gPanel:SetMarked(true)" + nl + "gList:SetOnClick(SQUARE_BUTTON", lua(std::string("gPanel:SetMarked(true)\nlocal port = gBrowserContext:GetApplicationValue(\"port.create\")\nif port == \"-1001\" then\ngPortMake = 1\nelseif port == \"-1002\" then\ngPortMake = 21\n") + (update ? "gList:SetSelectedIndex(1)\n" : "") + "end\ngBrowserContext:SetApplicationValue(\"port.create\", \"\")\ngList:SetOnClick(SQUARE_BUTTON"))
        && replace_once(s, "global gMenuSelectChange = -1" + nl, lua("global gMenuSelectChange = -1\nglobal gPortMake = 0\n"))
        && replace_once(s, "function OnUpdatePage()" + nl + "if (gMenuSelectChange", lua(std::string("function OnUpdatePage()\nif gPortMake ~= 0 then\nSetPrefab(gPortMake, gGameState)\ngGameState:SetCustomGame(false)\nif gPortMake == 21 then\nceTrace(\"PORTnB1\")\nelse\nceTrace(\"PORTnB0\")\nend\ngPortMake = 0\nCreateGame(") + by + ", \"\", \"\", gGameState)\nend\nif (gMenuSelectChange")); }
// A match with bots needs nobody else. The page with the teams took half a minute, and in the lobby stood "Waiting for Players to Join" until the player said to be ready, which who is alone there waited for in vain.
// The one who made it goes on by themselves, once; whoever joins has the game's own pages. That it is such a match the port keeps (PORTnB): with the match the game begins its pages anew and forgets their values
static bool edit_faction(std::string& s) { // at the same length: two lines for the makers' own log make room
    const size_t was = s.size(); const std::string call = "gBrowser:CallTimedFunction(\"factionselectscript\", \"SelectFaction\", "; if (!replace_once(s, "ceTrace(\"Syncing gamestate...\")" + nl, "") || !replace_once(s, "ceTrace(\"Faction is: \" .. faction)" + nl, "") || !replace_once(s, call + "30000)" + nl, "local port = 30000 if ceTrace(\"PORTnB\") then port = 1000 end" + nl + call + "port)" + nl) || s.size() > was) return false;
    const size_t end = s.find(nl, s.find("local port = 30000")); s.insert(end, was - s.size(), ' '); return true; }
static bool edit_lobby(std::string& s) {
    return replace_once(s, "global gLeavingPage = false" + nl, lua("global gLeavingPage = false\nglobal gPortReady = 0\n"))
        && replace_once(s, "UpdateScoreProcessing()" + nl + "UpdateGameState()" + nl, lua("UpdateScoreProcessing()\nUpdateGameState()\nif ceTrace(\"PORTnB\") then\nif gPortReady == 0 then\ngPortReady = gBrowser:GetTime() + 2\nelseif gBrowser:GetTime() > gPortReady and not gLeavingPage and not gBrowser:IsPopupOpened() then\nceTrace(\"PORTnB0\")\nSetReady()\nend\nend\n")); }
static const Page lobby{ "CachedJspIngameMP.core", "", "kin-preparsed_menu_online_game_pregamelobby", edit_lobby }; // both are in the package that has the match's OPTIONS, which is where the game takes them from
static bool edit_start(std::vector<u8>& d) { const bool a = edit_package(d, lobby, 0), b = edit_inside(d, "kin-preparsed_menu_online_game_factionselect", edit_faction); return a && b; }
// Every server has a licence page of its own, with its rules, and the game remembers only the last one that was accepted: each change of server would ask again (edit_license)
static bool edit_accepted(std::string& s) { const std::string differs = "gPlayerProfile:GetPolicyHash( ) ~= gNet:GetUniverse():GetPolicyHash()"; return replace_once(s, "if ( " + differs + " ) then", "if not ( " + differs + " ) then" + nl + "ceTrace(\"PORTnK\"..gNet:GetUniverse():GetPolicy())" + nl + "end" + nl + "if ( " + differs + " and ceTrace(\"PORTnk\"..gNet:GetUniverse():GetPolicy()) ~= \"1\" ) then"); }
static bool edit_search(std::string& s) {
    const std::string how = "<br><br>" + T("To start one yourself, go back to WARZONE and choose CREATE GAME. Others can then join you"); int said = 0;
    for (const char* say : { "gSearchMsg:SetValue(\"", "DisplayError( \"" }) for (size_t i = 0; (i = s.find(say, i)) != s.npos;) { i += strlen(say); const size_t e = s.find('"', i); if (e == s.npos) return false; if (e - i > 1) { if (*say == 'g') s.replace(i, e - i, " "); else s.insert(e, how); said++; } } // what the list says is PortRender's matter
    if (said < 2 || s.find("<_i name=\"itemGameEmptyList\"") == s.npos) { kz_log("port menu: the search does not say where it should that nothing was found"); return false; }
    auto within = [&](const std::string& from, const std::string& a, const std::string& b) { const size_t i = s.find(from), e = i == s.npos ? i : s.find(" />", i), k = e == s.npos ? e : s.find(a, i); if (k >= e) return false; s.replace(k, a.size(), b); return true; };
    const std::string row = "<_l name=\"options_ranked_only\"", call = "gNet:InitFilteredGameList("; const size_t at = s.find(row); const bool wide = at == s.npos; // below the rows that start a match
    if (!within("<_i name=\"itemGameEmptyList\"", ",42,,42\"", wide ? ",180,800,240\"" : ",176,420,250\"") || !within("<_t name=\"textGameEmpty\"", "c=\"_Medium\"", "c=\"_Small\"") || !within("<_t name=\"textGameEmpty\"", "av=\"middle\"", "av=\"top\"") || !within("<_t name=\"textGameEmpty\"", wide ? ",,-25,\"" : ",,-10,\"", wide ? ",,740,\"" : ",,400,\"")) return false;
    if (wide) { // the disc's page: how many, and whether only maps that are there, are new in the update; ranked or not is the last
        const std::string old = "mission_type_id, mission_only, map_id, map_only, min_players, max_players, worldwide, rank, secured)", now = "50, mission_type_id, mission_only, map_id, false, min_players, max_players, worldwide, rank, secured, true)";
        int n = 0; for (size_t i = 0; (i = s.find(call + old, i)) != s.npos; n++) { const std::string to = "ceTrace(\"PORTj\")" + nl + call + now; s.replace(i, call.size() + old.size(), to); i += to.size(); } return n == 2 && edit_others(s, true);
    }
    std::string word[3]; const char* const id[3] = { "all", "yes", "no" }; // as PASSWORD PROTECTED has them
    for (int k = 0; k < 3; k++) { const size_t i = s.find(std::string("<_i name=\"options_secured_") + id[k] + "\""), a = i == s.npos ? i : s.find(" t=\"", i), b = a == s.npos ? a : s.find('"', a + 4); if (b == s.npos || b - i > 200) return false; word[k] = s.substr(a + 4, b - a - 4); }
    const size_t first = s.find("<_i name=", at), end = s.find("<_l: name=\"!\"", at), g_at = first == s.npos ? first : s.find(" g=\"", first); if (end == s.npos || g_at > end) return false; const int g = atoi(s.c_str() + g_at + 4);
    std::string items; for (int k = 0; k < 3; k++) items += std::string("<_i name=\"options_ranked_") + id[k] + "\" c=\"_Medium\" p=\"" + std::to_string(400 * (k + 1)) + ",,,\" g=\"" + std::to_string(g + k) + "\" t=\"" + word[k] + "\" v=\"" + (k ? k == 1 ? "1" : "0" : "-1") + "\" />" + tag("i", g + k) + " ";
    std::string after; for (size_t i = end;;) { const size_t n = s.find(" g=\"", i); if (n == s.npos) { after += s.substr(i); break; } const int v = atoi(s.c_str() + n + 4); const size_t q = s.find('"', n + 4); after += s.substr(i, n + 4 - i) + std::to_string(v >= g + 2 ? v + 1 : v); i = q; } // one more: the numbers behind it move up
    s = s.substr(0, first) + items + after;
    const std::string box = "gBrowser:GetTagByName(\"options_ranked_only\")", keep = "gBrowserContext:SetApplicationValue(\"port.ranked\", ";
    return replace_once(s, "local ranked = " + box + ":GetBoolValue()" + nl + "gPlayerProfile:SaveJoinGameOptions(", "local ranked = " + box + ":GetIntValue()" + nl + keep + "\"\"..ranked)" + nl + "ranked = ranked ~= 0" + nl + "gPlayerProfile:SaveJoinGameOptions(")
        && replace_once(s, box + ":SetBoolValue(gPlayerProfile:GetJoinGameRankedMatch())" + nl, "local ranked = gBrowserContext:GetApplicationValue(\"port.ranked\")" + nl + "if ranked == nil or ranked == \"\" then" + nl + "ranked = \"-1\"" + nl + "end" + nl + box + ":SetIntValue(0+ranked)" + nl)
        && replace_once(s, "gPlayerProfile:ResetJoinGame()" + nl, "gPlayerProfile:ResetJoinGame()" + nl + keep + "\"-1\")" + nl)
        && replace_once(s, "local ranked = " + box + ":GetBoolValue()" + nl + "local worldwide = not myregion" + nl, "local ranked = " + box + ":GetIntValue()" + nl + "if ranked == -1 then" + nl + "ceTrace(\"PORTj\")" + nl + "end" + nl + "ranked = ranked ~= 0" + nl + "local worldwide = not myregion" + nl)
        && replace_once(s, "global gQuickJoinGameIndex = 0" + nl, "global gQuickJoinGameIndex = 0" + nl + "global gPortUnranked = false" + nl)
        && replace_once(s, "\"popup.id\", \"quickjoinsearch\")" + nl, "\"popup.id\", \"quickjoinsearch\")" + nl + "gPortUnranked = false" + nl + "gQuickJoinGameIndex = 0" + nl)
        && replace_once(s, "local ranked = true" + nl, "local ranked = not gPortUnranked" + nl)
        && replace_once(s, "if (list ~= nil and list:GetState() == INITIALIZED) then" + nl + "gBrowser:ClosePopup()" + nl, "if (gStatus == STATUS_SEARCHING_QUICKJOIN and not gPortUnranked and list ~= nil and list:GetState() == INITIALIZED and gQuickJoinGameIndex >= list:Count()) then" + nl + "gPortUnranked = true" + nl + "gQuickJoinGameIndex = 0" + nl + "SetQuickJoinSearchOptions()" + nl + "elseif (list ~= nil and list:GetState() == INITIALIZED) then" + nl + "gBrowser:ClosePopup()" + nl) && edit_others(s, false);
}
// CREATE GAME, OPTIONS: with AI bots the game makes the match unranked, and only the box further down that loses its mark tells. The game takes the page from the main menu's package
static bool edit_match_options(std::string& s) {
    const std::string at = "elseif (gBotCountTag:IsSelected()) then" + nl + "msg = \""; const size_t i = s.find(at), a = i + at.size(), b = i == s.npos ? i : s.find('"', a); if (b == s.npos || b - a > 200) return false;
    s.replace(a, b - a, T("With AI bots the match is unranked: no points")); return true;
}
static const Page create_options = { "(no package)", "/kin/menu/online/creategame/options.jsp", "kin-preparsed_menu_online_creategame_options", edit_match_options };
static const Page match_pages[] = { { "(no package)", "/kin/index.jsp", "", edit_first }, { "(no package)", "/kin/menu/online/connect/regionselect.jsp", "", edit_region }, { "(no package)", "/kin/menu/online/joingame/joinsearch.jsp", "", edit_search }, { "(no package)", "/kin/menu/online/connect/universeselect.jsp", "", edit_servers }, { "(no package)", "/kin/menu/online/creategame/creategamepresetmenu.jsp", "", edit_create }, { "(no package)", "/kin/menu/online/menu.jsp", "", edit_online }, { "(no package)", "/kin/menu/online/connect/authorizationsuccess.jsp", "", edit_accepted }, create_options };
// 0x269C58 makes the list of what the server has to compare: {how many, address, room}, the fourth of its arguments on the stack, then sixteen bytes each, {field, mask, comparison, value}. Field 12 is ranked or
// not. Field 5 is MY RANK ONLY, the player's own group of ranks. Online everybody is in one, 0 (net.cpp), and every match says so, but this list asks for the group the points give: from 200 points on nobody found any match
static std::atomic<bool> any_rank{ false }; static PPUFunc* filters_orig;
static void search_filters(PPUContext& ctx, u8* base) {
    const u32 list = ld32(P((u32)ctx.r[1] + 140)); filters_orig(ctx, base); const bool any = any_rank.exchange(false); u32 n = ld32(P(list)); const u32 at = ld32(P(list + 4)); if (n > 64) return;
    for (u32 i = 0; i < n; i++) { u8* const f = P(at + i * 16); const u32 field = ld32(f); if (field == 5) st32(f + 12, 0); else if (field == 12 && any) { memmove(f, f + 16, (n - i - 1) * 16); st32(P(list), --n); i--; } }
    std::vector<MatchFilter> all; for (u32 i = 0; i < n; i++) { const u32 f = at + i * 16; all.push_back({ ld32(P(f)), ld32(P(f + 4)), ld32(P(f + 8)), ld32(P(f + 12)) }); } warzone_search(all); // the same question goes for the other servers
}

// ---- update 1.29: its binary patches (USRDIR/patch_data_ps3/*.pspatch, tools/versions/pspatch.py). A patch rewrites one entry of
// data_ps3.psarc and is named by the MD5 of "/DATA_PS3/<path>" in capitals. A package the port edits is patched here first, then
// edited, and its patch is hidden from the game (fs.cpp): otherwise the game would patch the edited bytes again, which breaks the page.
static std::mutex hidden_lock; static std::set<std::string> hidden;    // file names of patches, in capitals
bool port_menu_hides(const std::string& file) { std::string u = file; for (char& c : u) c = (char)toupper((unsigned char)c); std::lock_guard g(hidden_lock); return hidden.count(u) != 0; }
static std::string patch_name(const std::string& entry) {
    std::string s = "/DATA_PS3/" + entry; for (char& c : s) c = (char)toupper((unsigned char)c);
    unsigned char d[16] = {};
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_MD5_ALGORITHM, nullptr, 0) == 0) { if (BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) { BCryptHashData(h, (PUCHAR)s.data(), (ULONG)s.size(), 0); BCryptFinishHash(h, d, 16, 0); BCryptDestroyHash(h); } BCryptCloseAlgorithmProvider(alg, 0); }
#else
    md5(s.data(), s.size(), d);
#endif
    std::string r; char b[3]; for (unsigned char c : d) { snprintf(b, 3, "%02X", c); r += b; } return r + ".PSPATCH";
}
// {u32 head, u32 count, u32 size}, then runs {u32 at (bit 31: from the original), u32 from} up to 8 + head, then the new bytes
static bool patch_apply(std::vector<u8>& d, const std::vector<u8>& p) {
    if (p.empty()) return true;                                          // an empty patch: the update leaves the entry as it is
    if (p.size() < 12) return false; const u32 head = (u32)be(&p[0], 4), count = (u32)be(&p[4], 4), size = (u32)be(&p[8], 4), data = 8 + head;
    if ((u64)data + count != p.size() || data < 12 || (data - 12) % 8) return false;
    std::vector<u8> out(size); const u32 runs = (data - 12) / 8;
    for (u32 i = 0; i < runs; i++) {
        const u32 at = (u32)be(&p[12 + i * 8], 4), from = (u32)be(&p[16 + i * 8], 4), start = at & 0x7FFFFFFF, end = i + 1 < runs ? (u32)be(&p[12 + (i + 1) * 8], 4) & 0x7FFFFFFF : size;
        if (start > end || end > size) return false; const u32 n = end - start;
        if (at >> 31) { if ((u64)from + n > d.size()) return false; memcpy(out.data() + start, d.data() + from, n); }
        else { if ((u64)from + n > count) return false; memcpy(out.data() + start, p.data() + data + from, n); }
    }
    d.swap(out); return true;
}
// The entry as update 1.29 has it: patched when it has a patch, which the game is then not to see
static void as_updated(const std::string& entry, std::vector<u8>& d) {
    if (!fs_updated()) return;
    const std::string n = patch_name(entry); const std::filesystem::path dir = fs_update_root() / "USRDIR" / "patch_data_ps3";
    std::string lower = n; for (char& c : lower) c = (char)tolower((unsigned char)c); lower.replace(lower.size() - 8, 8, ".pspatch"); std::string mixed = n.substr(0, 32) + ".pspatch";
    std::filesystem::path f; for (auto* c : { &mixed, &lower }) if (std::filesystem::exists(dir / *c)) { f = dir / *c; break; }
    if (f.empty()) return;
    std::vector<u8> p; if (!read_file(f, p)) return;
    if (!patch_apply(d, p)) { kz_log("port menu: the update's patch of %s does not apply: the page stays the console's", entry.c_str()); return; }
    std::lock_guard g(hidden_lock); hidden.insert(n);
}

// ---- the archive
void ArchiveOverlay::apply(u64 at, u8* out, u64 n) const {
    if (at < head.size()) memcpy(out, head.data() + at, (size_t)std::min<u64>(n, head.size() - at));
    if (at + n > size) { u64 from = std::max(at, size), o = from - size; if (o < tail.size()) memcpy(out + (from - at), tail.data() + o, (size_t)std::min<u64>(at + n - from, tail.size() - o)); }
}
static std::unique_ptr<ArchiveOverlay> build(const std::filesystem::path& file) {
    FILE* f = _wfopen(file.c_str(), L"rb"); if (!f) return nullptr; std::unique_ptr<FILE, int (*)(FILE*)> close(f, fclose); u8 h[32]; _fseeki64(f, 0, SEEK_END); auto v = std::make_unique<ArchiveOverlay>(); v->size = (u64)_ftelli64(f); rewind(f);
    if (fread(h, 1, 32, f) != 32 || memcmp(h, "PSAR", 4) || memcmp(h + 8, "zlib", 4) || be(h + 16, 4) != 30 || be(h + 28, 4) & 4) return nullptr;
    u32 toc = (u32)be(h + 12, 4), count = (u32)be(h + 20, 4), block = (u32)be(h + 24, 4); if (block != 65536 || toc > 64 << 20 || 32 + (u64)count * 30 > toc) return nullptr; v->head.resize(toc); rewind(f); if (fread(v->head.data(), 1, toc, f) != toc) return nullptr;
    u8* e = v->head.data() + 32, * sizes = e + count * 30; u32 blocks = (toc - 32 - count * 30) / 2;
    auto load = [&](const u8* t, std::vector<u8>& out) {
        u32 b = (u32)be(t + 16, 4); u64 left = be(t + 20, 5), at = be(t + 25, 5); out.clear(); std::vector<u8> z; _fseeki64(f, (s64)at, SEEK_SET);
        for (; left; b++) { if (b >= blocks) return false; u32 want = (u32)std::min<u64>(left, block), n = (u32)be(sizes + b * 2, 2); if (!n) n = want; z.resize(n); if (fread(z.data(), 1, n, f) != n) return false; size_t had = out.size(); if (n > 1 && z[0] == 0x78) { if (!Inflate{ z.data(), z.data() + n, 0, 0, false, out }.run()) return false; } else out.insert(out.end(), z.begin(), z.end()); if (out.size() - had != want) return false; left -= want; }
        return true; };
    std::vector<u8> names, d; if (!load(e, names)) return nullptr; std::map<u32, std::vector<u8>> done; u32 changed = 0, skipped = 0, files = 0; std::vector<u16> added; // sizes of blocks that the table did not have
    auto store = [&](const u8* d, size_t size, auto&& block_size) { // whole blocks are stored as they are (size 0), the last one as a zlib stream without compression
        for (size_t o = 0; o < size; o += 65536) { size_t n = std::min<size_t>(65536, size - o); if (n == 65536) { v->tail.insert(v->tail.end(), d + o, d + o + n); block_size(0); continue; }
            u32 s1 = 1, s2 = 0; for (size_t k = 0; k < n; k++) { s1 = (s1 + d[o + k]) % 65521; s2 = (s2 + s1) % 65521; } u8 z[7] = { 0x78, 0x01, 1, (u8)n, (u8)(n >> 8), (u8)~n, (u8)(~n >> 8) }, sum[4]; put(sum, 4, s2 << 16 | s1); v->tail.insert(v->tail.end(), z, z + 7); v->tail.insert(v->tail.end(), d + o, d + o + n); v->tail.insert(v->tail.end(), sum, sum + 4); block_size((u32)n + 11); } };
    std::string all((char*)names.data(), names.size()); size_t p = 0; const bool patched = _stricmp(file.filename().string().c_str(), "added_data_ps3.psarc") != 0; // the update's patches are for the disc's archive
    for (u32 i = 1; i < count && p < all.size(); i++) {
        size_t q = all.find('\n', p); if (q == all.npos) q = all.size(); std::string name = all.substr(p, q - p); p = q + 1; while (!name.empty() && (name.back() == '\r' || !name.back())) name.pop_back();
        auto ends = [&](const std::string& e) { return name.size() >= e.size() && !_stricmp(name.c_str() + name.size() - e.size(), e.c_str()); /* the archive has some files under two spellings; the engine takes either */ }; const Page* what = nullptr; bool plain = false; auto look = [&](const Page& q) { if (ends(q.package) || ends(q.file)) { what = &q; plain = ends(q.file); } }; for (auto& q : pages) look(q); for (auto& q : match_pages) look(q); if (!what) continue; page_lang = text_lang_from(name);
        if (plain) { // the same page as a file of its own: the menu comes from there after it went online
            u8* t = e + i * 30; std::vector<u8> pd; if (!load(t, pd)) continue; if (patched) as_updated(name, pd); std::string page((char*)pd.data(), pd.size()); if (!what->edit(page)) { kz_log("port menu: %s stays as it is", name.c_str()); skipped++; continue; } if (page.size() % 65536 > 65000) page.append(65536 - page.size() % 65536 + 256, ' '); put(t + 16, 4, blocks + added.size()); put(t + 20, 5, page.size()); put(t + 25, 5, v->size + v->tail.size()); store((const u8*)page.data(), page.size(), [&](u32 n) { added.push_back((u16)n); }); files++; continue; }
        u8* t = e + i * 30; u32 b = (u32)be(t + 16, 4); auto it = done.find(b); if (it != done.end()) { memcpy(t + 16, it->second.data(), 14); changed++; continue; } // the archive names the same data twice
        u64 size = be(t + 20, 5); if (!load(t, d)) { kz_log("port menu: cannot unpack %s", name.c_str()); skipped++; continue; } as_updated(name, d); const auto original = d;
        auto change = [&](size_t blanks) { if (!edit_package(d, *what, blanks)) return false; if (!strcmp(what->id, "kin-preparsed_menu_online_game_options") && !edit_start(d)) kz_log("port menu: a match with bots does not start by itself in %s", name.c_str());
            if (what->edit == edit_page && !edit_package(d, create_options, 0)) kz_log("port menu: CREATE GAME in %s stays as it is", name.c_str()); return true; }; // the main menu's package has the pages of CREATE GAME too
        bool ok = change(0); const bool error_page = !strcmp(what->id, "kin-preparsed_menu_mainmenu") || !strcmp(what->id, "kin-preparsed_menu_online_game_options");
        // The last block is stored with 11 bytes round it and has to stay below 64 KB. Otherwise blanks at the end of the page take it into another one.
        if (ok && d.size() % 65536 > 65000) { const size_t blanks = 65536 - d.size() % 65536 + 256; d = original; ok = change(blanks); }
        if (!ok) { kz_log("port menu: %s stays as it is", name.c_str()); skipped++; continue; } if (error_page && !edit_inside(d, "kin-preparsed_menu_misc_networkerror", edit_error)) kz_log("port menu: the error page in %s stays as it is", name.c_str()); if (what->edit == edit_match_pause && !edit_results(d)) kz_log("port menu: the pages of a result in %s do not say why it does not count", name.c_str()); if (what->edit == edit_match_pause && !edit_titles(d)) kz_log("port menu: the pages of a match in %s do not all say whether it is ranked", name.c_str());
        if (name.find("English") != name.npos) kz_log("port menu: %s %zu -> %zu bytes", name.c_str(), original.size(), d.size());
        // The sizes of its blocks take the place of the old ones, or new places at the end when there is one block more.
        const bool more = (d.size() + 65535) / 65536 != (size + 65535) / 65536; u32 to = b;
        u64 at = v->size + v->tail.size();
        if (more) put(t + 16, 4, blocks + added.size()); store(d.data(), d.size(), [&](u32 n) { if (more) added.push_back((u16)n); else put(sizes + to++ * 2, 2, n); });
        put(t + 20, 5, d.size()); put(t + 25, 5, at); done[b] = std::vector<u8>(t + 16, t + 30); changed++;
    }
    if (!added.empty()) { // the table grows over the beginning of the data, so the files there move behind the end
        const u32 now = toc + (u32)added.size() * 2; for (u32 i = 0; i < count; i++) { u8* t = e + i * 30; u64 at = be(t + 25, 5), left = be(t + 20, 5), size = 0; if (at >= now) continue; for (u32 b = (u32)be(t + 16, 4); left; b++) { u32 want = (u32)std::min<u64>(left, 65536), n = (u32)be(sizes + b * 2, 2); size += n ? n : want; left -= want; } std::vector<u8> z((size_t)size); _fseeki64(f, (s64)at, SEEK_SET); if (fread(z.data(), 1, z.size(), f) != z.size()) return nullptr; put(t + 25, 5, v->size + v->tail.size()); v->tail.insert(v->tail.end(), z.begin(), z.end()); }
        for (u16 n : added) { v->head.push_back((u8)(n >> 8)); v->head.push_back((u8)n); } put(v->head.data() + 12, 4, now); }
    kz_log("port menu: added to %u menu packages and %u pages, %u left alone", changed, files, skipped); if (!changed && !files) return nullptr; return v;
}
const ArchiveOverlay* port_menu_overlay(const std::filesystem::path& file) {
    if (file.filename() != "data_ps3.psarc" && file.filename() != "added_data_ps3.psarc") return nullptr;
    static const bool off = [] { const char* e = getenv("KZ_NO_PORT_MENU"); return e && *e == '1'; }(); if (off) return nullptr;
    static std::mutex m; static std::map<std::filesystem::path, std::unique_ptr<ArchiveOverlay>> known; std::lock_guard g(m); auto it = known.find(file); if (it == known.end()) it = known.emplace(file, build(file)).first; return it->second.get();
}

// ---- the script function. ceTrace does nothing in the retail game; here "PORTD" tells whether left or right was pressed, "PORTX" whether the cut scene warning is due, "PORTA" whether a cheat changed what the campaign offers, "PORTY" whether Elite can be chosen, "PORTg" whether this is online play, without cheats, "PORTU" undoes UNLOCKED, "PORTG2" moves row 2 of the graphics page that way, "PORTT2" is its text and "PORTR" puts the angles back; "PORTl" is the place of LEVEL OF DETAIL on its slider, "PORTj" lets the next search for matches find ranked and unranked ones.
void movie_can_skip(); // movie_pause.cpp
int pad_prompts(); // input.cpp
static std::string trophy_state(const TrophyLine& l) { // "BRONZE", and when it is completed "BRONZE - COMPLETED 2026-12-22"
    std::string s = tr(l.grade == 'P' ? "PLATINUM" : l.grade == 'G' ? "GOLD" : l.grade == 'S' ? "SILVER" : "BRONZE"); if (!l.when) return s; const time_t w = (time_t)l.when; tm d{}; localtime_s(&d, &w); char b[24]; strftime(b, sizeof b, "%Y-%m-%d", &d); return s + " - " + tr("COMPLETED") + " " + b;
}
static void trace_call(PPUContext& ctx, u8* base) { // "PORTK5": row 5 of the controls is pressed, "PORTV5": its value as text, "PORTC": did one change, "PORTS10.2" and "PORTs1": slider 1 of the controls is at 0.2, where is it; "PORTv1": its value as text
    auto call = [&](u32 f) { kz_func_table[(f - kz_text_begin) / 4](ctx, base); }; const u64 state = ctx.r[3]; ctx.r[4] = 1; ctx.r[5] = 0; call(0x3FCDD0); // lua_tolstring(L, 1, nullptr)
    u32 s = (u32)ctx.r[3]; const char* t = s ? (const char*)P(s) : ""; if (strncmp(t, "PORT", 4)) { 
#ifndef K2XPC_GUI
        if (static const bool log = getenv("KZ_LUA_LOG") != nullptr; log) kz_log("script: %s", t);
#endif
        ctx.r[3] = 0; return; } std::string text;
    switch (t[4]) {
    case 'Q': sysutil_request_exit(); ctx.r[3] = 0; return; // QUIT TO DESKTOP, as closing the window does
    case 'L': text_lang_set(atoi(t + 5)); ctx.r[3] = 0; return; // the page's language (says_lang)
    case 'F': movie_can_skip(); ctx.r[3] = 0; return;      // the intro's timer ran out: X skips it now (edit_intro)
    case 'j': any_rank = true; ctx.r[3] = 0; return;       // JOIN GAME with RANKED MATCH: ALL (edit_search)
    case 'K': kbm_row_press(atoi(t + 5)); ctx.r[3] = 0; return; case 'S': if (t[5] >= '0' && t[5] < '0' + SLIDE_COUNT) kbm_slider(t[5] - '0', (float)atof(t + 6)); ctx.r[3] = 0; return; case 'G': gfx_step(atoi(t + 5), kbm_menu_side(true)); ctx.r[3] = 0; return; case 'R': gfx_default(); ctx.r[3] = 0; return; case 'l': { char b[16]; const int r = atoi(t + 5); if (r != GFX_LOD && r != GFX_SATURATION) break; snprintf(b, 16, "%.6f", gfx_slider(r)); text = b; break; } case 'T': text = gfx_value(atoi(t + 5)); break;
    case 'Y': text = cheats_elite() ? "1" : "0"; break;       // the page of the difficulties: may Elite be chosen
    case 'P': text = kbm_active() ? "1" : pad_prompts() ? "2" : "0"; break; // used last: keyboard or mouse, an Xbox controller or a Steam Deck (both have MENU), any other
    case 'C': case 'D': case 'X': case 'A': case 'g': ctx.r[3] = state; ctx.r[4] = t[4] == 'C' ? (int)kbm_rows_changed() | (int)pad_rows_changed() : t[4] == 'A' ? cheats_menu() : t[4] == 'X' ? gfx_cut_warning() : t[4] == 'g' ? net_online() : kbm_menu_side(false) != 0; call(0x3FD650); ctx.r[3] = 1; return; // X: CUTSCENE FRAME RATE became UNLOCKED
    case 'W': trophy_rows_prepare(); ctx.r[3] = 0; return; // the main menu opened: the trophies' icons get ready behind it
    case 'O': trophy_rows_prepare(); /* some may have been completed since */ text = std::string(tr("TROPHIES")) + " " + std::to_string(trophy_done()) + " / " + std::to_string(trophy_count()); break;
    case 'N': case 'E': case 'M': { TrophyLine l; if (!trophy_line(atoi(t + 5), l)) { text = " "; break; } text = t[4] == 'N' ? l.name : t[4] == 'E' ? l.detail : trophy_state(l); if (text.empty()) text = " "; break; }
    case 'Z': text = error_says(t + 5); break;                // the page of a network error (edit_error)
    case 'k': text = title_line(); break;                     // the line under the title of a match's pages (edit_titles)
    case 'w': { static std::string why; if (t[5]) { why = std::string(t + 5).substr(0, 300); break; } text.swap(why); why.clear(); break; } // why the server does not count a result (edit_results)
    case 'n': text = warzone_call(t + 5); break;              // WARZONE over all servers (edit_network, edit_others, edit_servers, edit_online)
    case 'B': text = rule_call(t + 5); break;                 // a rule of SKIRMISH (edit_skirmish)
    case 'I': pad_row_press(atoi(t + 5)); ctx.r[3] = 0; return; case 'H': pad_row_step(atoi(t + 5), kbm_menu_side(true)); ctx.r[3] = 0; return; case 'J': text = pad_row_value(atoi(t + 5)); break; case 'i': { char b[16]; snprintf(b, 16, "%.6f", pad_slider(atoi(t + 5))); text = b; break; } // CUSTOM CONTROLS: a row pressed, moved, its value; where its slider stands
    case 'U': gfx_cut_original(); ctx.r[3] = 0; return; // the warning was declined
    case 'V': { int r = atoi(t + 5); text = r >= 0 && r < ROW_COUNT ? kbm_row_value(r) : " "; break; } case 's': case 'v': { const int r = t[5] - '0'; if (r < 0 || r >= SLIDE_COUNT) break; if (t[4] == 'v') { text = kbm_slider_value(r); break; } char b[16]; snprintf(b, 16, "%.6f", kbm_slider(r)); text = b; break; }
    default: ctx.r[3] = 0; return; }
    if (!text.empty()) { static const u32 at = svc_alloc(1024, 16); snprintf((char*)P(at), 1024, "%s", text.c_str()); ctx.r[3] = state; ctx.r[4] = at; call(0x3FD220); ctx.r[3] = 1; return; } // lua_pushstring
    ctx.r[3] = 0;
}
#ifndef K2XPC_GUI // not in the package's exe
// Tests only, KZ_LUA_LIVE=FILE: a line of script put into FILE runs inside the level's script (which asks GetGameTime every update), and the log gets what it returns. tools/bench/lua.py.
static PPUFunc* game_time_orig;
static void game_time(PPUContext& ctx, u8* base) {
    static const char* file = getenv("KZ_LUA_LIVE"); static u64 looked; static bool inside; const u64 state = ctx.r[3]; const u32 L = (u32)state, top = L + 8, bottom = L + 12;
    if (const u64 t = GetTickCount64(); !inside && t - looked > 50 && ld32(P(top)) == ld32(P(bottom))) {
        looked = t; std::string text; if (FILE* f = fopen(file, "rb")) { char b[4000]; text.assign(b, fread(b, 1, sizeof b, f)); fclose(f); }
        if (text.size() > 1 && text.back() == '\n') { // whole; emptied so it runs once
            if (FILE* f = fopen(file, "wb")) fclose(f);
            inside = true; auto call = [&](u32 f) { kz_func_table[(f - kz_text_begin) / 4](ctx, base); }; static const u32 at = svc_alloc(4096, 16); snprintf((char*)P(at), 4096, "%s", text.c_str());
            ctx.r[3] = state; ctx.r[4] = at; call(0x3FD220); ctx.r[3] = state; call(0x404180); // lua_pushstring, loadstring
            if ((u32)ctx.r[3] == 1) { const u32 b = ld32(P(bottom)), t8 = ld32(P(top)) - 8; st32(P(b), ld32(P(t8))); st32(P(b + 4), ld32(P(t8 + 4))); st32(P(top), b + 8); ctx.r[3] = state; call(0x404BE8); } // the function alone on the stack: pcall
            ctx.r[3] = state; ctx.r[4] = (u64)(s64)-1; ctx.r[5] = 0; call(0x3FCDD0); const u32 s = (u32)ctx.r[3]; kz_log("lua: %s", s ? (const char*)P(s) : "(nothing)"); st32(P(top), ld32(P(bottom))); inside = false;
        }
    }
    ctx.r[3] = state; game_time_orig(ctx, base);
}
#endif
void port_menu_init() {
#ifndef K2XPC_GUI
    if (getenv("KZ_LUA_LIVE")) { PPUFunc*& f = kz_func_table[(0x2B9B80 - kz_text_begin) / 4]; game_time_orig = f; f = game_time; }
#endif
    port_menu_overlay(fs_disc_root() / "PS3_GAME" / "USRDIR" / "data_ps3.psarc"); // now: the patches it takes over are hidden before the game lists them
    if (constexpr u32 filters = 0x269C58; ld32(P(filters)) == 0xF821FEF1) { PPUFunc*& f = kz_func_table[(filters - kz_text_begin) / 4]; filters_orig = f; f = search_filters; } else kz_log("port menu: the search for matches is not where it should be");
    // Japanese with English voices is a folder Japanese_English to the engine, as on the Asian discs. The European and American ones have the same thing as Japanese.
    if (constexpr u32 folder = 0xBD95F8; !strcmp((const char*)P(folder), "Japanese_English")) *(char*)P(folder + 8) = 0; else kz_log("port menu: the name of the Japanese folder is not where it should be");
    // v1.00: the table of global script functions has {"ceTrace", function} at BF1B2C, the function being "return 0" at 3E2630
    constexpr u32 entry = 0xC09134, name = 0xC09094, stub = 0x3EEA80, slot = stub + 4; if (ld32(P(entry)) != name || strcmp((char*)P(name), "ceTrace") || ld32(P(stub)) != 0x38600000 || ld32(P(slot)) != 0x4E800020 || kz_func_table[(slot - kz_text_begin) / 4]) { kz_log("port menu: not the expected executable, the menu cannot change settings"); return; }
    u32 toc = ld32(P(ld32(P(entry + 4)) + 4)); kz_func_table[(slot - kz_text_begin) / 4] = trace_call; st32(P(stub), slot); st32(P(stub + 4), toc); st32(P(entry + 4), stub); // the stub's own words, which nothing executes, serve as the descriptor
}
