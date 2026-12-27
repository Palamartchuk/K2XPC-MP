// What online/server.txt says beside the servers, in lines that begin with "# " and a word: which version is the newest, and when everybody meets. K2XPC-MP does not update itself, and
// players of two versions may not find each other; and a server on which nobody is at a given hour can still be full once a week. The file is read anyway (server_browse.h); versions before 0.1.3
// pass over these lines. Neither is there by default.
//   # newest 0.1.4
//   # meet Saturday 20:00            UTC, every week
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct PublicNews { std::string newest; int day = -1, minute = 0; std::vector<std::string> keys; }; // day: 0 Sunday to 6, -1: no meeting; minute: of that day, UTC; keys: of the public servers' ways in, 64 hex digits
PublicNews public_news_in(const std::string& text);
PublicNews public_news(const std::filesystem::path& folder);              // from the copy the launcher and the game keep there (servers_public.txt)
bool version_newer(const std::string& a, const std::string& b);           // "0.1.10" is newer than "0.1.9"
int64_t next_meeting(const PublicNews& n, int64_t now, int64_t lasts = 7200); // its next beginning, or that of the one that runs now. 0: none
