// The launcher's typing (launcher_entry.h): real keyboard, controller and mouse give the same text; what is not allowed does not get in.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <string>
#include "../../runtime/src/launcher_entry.h"
#include "../../runtime/src/launcher_text.h"

void test_entry(std::atomic<int>& checks, std::atomic<int>& failures) {
    auto check = [&](bool ok, const char* what) { checks++; if (!ok) { failures++; printf("FAILED entry: %s\n", what); } };
    std::string got; int done = 0, gone = 0; auto ask = [&](entry::Ask a) { a.done = [&](const std::string& s) { got = s; done++; }; a.cancel = [&] { gone++; }; entry::open(std::move(a)); };
    auto type = [](const char* s) { for (; *s; s++) entry::letter((wchar_t)*s); }; const auto name = [](const std::string& s) { return s.size() < 3 ? std::string("Too short.") : ""; };
    ask({ .prompt = L"NAME", .limit = 6, .problem = name }); check(entry::on() && entry::keys_chosen(), "opens with a key chosen"); type("ab"); entry::accept(); check(entry::on() && !done && entry::state().find(L"Too short.") != std::wstring::npos, "a wrong text stays, with the reason");
    type(" ?\"\tcdefgh"); entry::letter(L'\x263A'); entry::accept(); check(!entry::on() && done == 1 && got == "abcdef", "letters only, up to the limit");
    ask({ .prompt = L"NAME", .value = L"xy" }); entry::letter(L'\b'); entry::press(); entry::steer(1, 0); entry::press(); entry::steer(0, 1); entry::press(); entry::accept(); check(got == "xqws", "a controller's keys");
    ask({ .prompt = L"NAME" }); entry::steer(-1, 0); entry::press(); entry::steer(1, 0); entry::press(); check(entry::steer(0, 1) && entry::steer(0, 1) && entry::steer(0, 1), "down to the last row"); entry::press(); check(!entry::steer(0, 1) && !entry::keys_chosen(), "and on to the buttons"); check(!entry::steer(1, 0), "whose arrows are the buttons'"); check(entry::steer(0, -1) && entry::keys_chosen(), "and back"); entry::steer(0, -1); entry::steer(0, -1); entry::steer(0, -1); entry::press(); entry::accept(); check(got == "pqQ", "around the ends, and capitals");
    { float y = 100; int cells = 0; float cx = 0, cy = 0; ask({ .prompt = L"SERVER", .spaces = true, .symbols = true }); entry::draw([&](const std::wstring&, uint32_t) { y += 20; }, [&](const std::wstring& t, float x0, float y0, float x1, float y1, int) { cells++; if (t == L"m") cx = (x0 + x1) / 2, cy = (y0 + y1) / 2; }, y); check(cells == 1 + 40 + 4, "all keys are drawn");
      check(entry::click(cx, cy, true) && entry::click(cx, cy, false), "a click is on its key"); entry::click(cx, cy, true); entry::click(cx + 70, cy, false); check(!entry::click(10, 10, true), "beside them it is not"); Sleep(160); type("y PC! "); entry::accept(); check(got == "my PC!", "with spaces inside, none around"); }
    const int before = done; ask({ .prompt = L"PASSWORD", .secret = true }); type("secret"); { float y = 0; bool shown = false; entry::draw([](const std::wstring&, uint32_t) {}, [&](const std::wstring& t, float, float, float, float, int) { shown |= t.find(L"secret") != std::wstring::npos; }, y); check(!shown, "a password is not shown"); } entry::cancel(); check(gone == 1 && done == before && !entry::on(), "cancelled");
    ask({ .prompt = L"NAME", .value = L"Anna", .why = "Taken." }); check(entry::state().find(L"Taken.") != std::wstring::npos, "why it is asked again"); entry::letter(L'x'); check(entry::state().find(L"Taken.") == std::wstring::npos, "until something is typed"); entry::close();
    ask({ .prompt = L"NAME", .value = L"Player-1", .suggested = true }); check(!entry::keys_chosen(), "a suggestion waits on DONE"); entry::accept(); check(got == "Player-1", "and can be taken as it is"); ask({ .prompt = L"NAME", .value = L"Player-1", .suggested = true }); entry::letter(L'?'); type("Bob"); entry::accept(); check(got == "Bob", "or makes room for the first letter"); ask({ .prompt = L"NAME", .value = L"Player-1", .suggested = true }); entry::letter(L'\b'); type("Al"); entry::accept(); check(got == "Al", "or is deleted at once");
    // the ONLINE pages in Portuguese (launcher_text.h)
    check(!launcher_text_check(), "the table is whole"); auto pt = [](const wchar_t* t) { return launcher_say(t, true); }; check(launcher_say(L"PLAY", false) == L"PLAY" && launcher_say(L"@SERVER", false) == L"SERVER" && pt(L"PLAY") == L"JOGAR" && pt(L"Something else") == L"Something else" && pt(L"").empty(), "a text of the table, and one that is not in it");
    check(pt(L"FOR 16 PLAYERS") == L"PARA 16 JOGADORES" && pt(L"no players") == L"no players", "a number is a number"); check(pt(L"@SERVER NAME") == L"NOME" && pt(L"SERVER NAME") == L"NOME DO SERVIDOR" && pt(L"@UNKNOWN") == L"UNKNOWN", "names of rows are short");
    check(pt(L"This PC   \x00B7   running") == L"Este PC   \x00B7   ligado" && pt(L"Bob   \x00B7   by invitation   \x00B7   2 online") == L"Bob   \x00B7   por convite   \x00B7   2 online", "a line of a list, piece by piece");
    check(pt(L"Run by Zo\x00EB. You play there as Anna. Matches now: 3.") == L"Servidor de Zo\x00EB. L\x00E1 voc\x00EA joga como Anna. Partidas agora: 3." && pt(L"This invitation cannot be used: its code is damaged. Ask the host for a new one.").find(L"o c\x00F3") != std::wstring::npos, "names stay, reasons are looked up");
    ask({ .prompt = L"ONE" }); entry::close(); ask({ .prompt = L"ONE", .value = L"1" }); entry::accept(); check(got == "1" && gone == 1, "closed without a word");
}
