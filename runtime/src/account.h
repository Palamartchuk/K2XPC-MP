// The player's account outside K2XPC's folder (docs/ONLINE.md, "Keeping your account"). player.cfg is good for one Windows user on one PC only; these are the two ways it lasts longer:
// a file that the player saves and can open on any PC, and a copy that this PC keeps by itself, so that a new K2XPC in another folder finds the player again.
#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include "player_key.h"

// <name>.k2account: name and key as they are. Whoever has the file is the player; the file says so itself, first
bool account_is(const std::filesystem::path& f);                                          // by its ending
std::string account_write(const std::filesystem::path& f, const Player& p);
std::string account_read(const std::filesystem::path& f, Player& p);
std::wstring account_name(const Player& p);                                               // of the file: it says what it is
std::filesystem::path account_file(const Player& p);                                      // where SAVE puts it: in Documents. The same account takes the place of its older file, another one's stays. Empty: Windows names no such folder

// Copies like player.cfg, encrypted for this Windows user, in %LOCALAPPDATA%\K2XPC-MP: one folder for each account
void account_keep(const Player& p);
void account_forget(const Player& p);

struct Account { Player p; std::filesystem::path file; int64_t time = 0; };                // file: empty for one that this PC keeps. time: when it was saved or used
std::vector<Account> accounts_kept();                                                     // the last used first
std::vector<Account> accounts_saved();                                                    // files in Documents, on the desktop, in Downloads and on USB drives, the newest first
// KZ_ACCOUNT_HOME=<folder> stands for all these places in tests; without it a launcher that draws off screen (KZ_LAUNCHER_SHOTS) uses none of them
