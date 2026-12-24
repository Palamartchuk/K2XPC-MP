// Trophies for the renderer: a notice to show without holding up the game.
#pragma once
#include <string>
#include <vector>
struct TrophyNotice { int id; char grade; std::string name, detail; std::vector<unsigned char> png; }; // grade P, G, S or B; texts in UTF-8; N: no trophy but a message about online play
void notice_online(const char* text);                                  // shows it as the pop-up, also with trophies switched off; text: a key of port_text.cpp. Any thread
bool trophy_take_notice(TrophyNotice& out);
bool trophy_wait_notice(TrophyNotice& out, unsigned ms);              // waits for one up to so long
// For the page TROPHIES (port_menu.cpp) and its icons (gpu/trophies.cpp), any thread. i counts from 0 in the order of the set, as the console's list does
struct TrophyLine { int id = 0; char grade = 'B'; long long when = 0; std::string name, detail; }; // in the language in use (or lang, port_text.h); when: 0 not completed
int trophy_count(); int trophy_done(); bool trophy_line(int i, TrophyLine& out, int lang = -1);
std::vector<unsigned char> trophy_icon(int i); bool trophy_complete(int i); // the PNG on the disc, 240x240
void trophy_test_unlock(int id);                                       // tests (KZ_KBM word trophy/ID): as if the game had asked for it
