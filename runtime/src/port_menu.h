// The "PC SETTINGS" entry of the main menu. The menu is a page of text with scripts inside data_ps3.psarc. When the engine opens that archive it gets
// the user's own file with one difference: the main menu page of each language has a few lines more. Nothing on the disc is changed.
#pragma once
#include "runtime.h"
#include <filesystem>
#include <vector>
struct ArchiveOverlay {
    u64 size = 0;                                                      // of the real file; `tail` follows it
    std::vector<u8> head, tail;                                        // head replaces the first bytes: the table of contents
    bool touches(u64 at, u64 n) const { return at < head.size() || at + n > size; }
    void apply(u64 at, u8* out, u64 n) const;                          // out holds what the real file has in that range
};
const ArchiveOverlay* port_menu_overlay(const std::filesystem::path& file); // nullptr when the file is another one or not understood (said in the log)
bool port_menu_hides(const std::string& patch_file);                  // a patch of update 1.29 the menu additions took over (fs.cpp hides it from the game)
void port_menu_init();                                                 // connects the script function the page uses to port_settings
extern std::atomic<unsigned long long> port_menu_refused; // GetTickCount64 of the moment the server refused the sign-in: the error page then says why (edit_error)
extern std::atomic<const char*> port_menu_refusal; // that: a text of port_text.cpp
