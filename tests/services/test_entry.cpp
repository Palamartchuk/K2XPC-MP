// The launcher's typing (launcher_entry.h): real keyboard, controller and mouse give the same text; what is not allowed does not get in.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <string>
#include "../../runtime/src/launcher_entry.h"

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
    ask({ .prompt = L"ONE" }); entry::close(); ask({ .prompt = L"ONE", .value = L"1" }); entry::accept(); check(got == "1" && gone == 1, "closed without a word");
}
