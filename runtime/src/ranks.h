// Where a player's points count (docs/ONLINE.md, "Points on several servers"). Every server keeps points of its own. The ones with the word `official` behind their link in online/server.txt have the official
// ones. Only that list says so, never the server itself: whoever runs a server can write any number into it.
#pragma once
#include <filesystem>
#include <string>

enum class Ranks { unknown, official, own }; // unknown: the list was never read, so nothing is said
Ranks ranks_in(const std::string& list, const std::string& tunnel);              // tunnel: the server's (ServerEntry::tunnel). Its key cannot be shown by another server
Ranks ranks_at(const std::filesystem::path& folder, const std::string& tunnel); // by the copy of the list in this folder (public_links, server_browse.h)
const char* ranks_word(Ranks r);                                                  // for tr(); empty: unknown
// The game has signed in at this server. What the player is to be told, for tr(), when the points are others than at the last one: remembered in <folder>/ranks_last.txt, so also since the last time the game ran. Empty: nothing
const char* ranks_arrived(const std::filesystem::path& folder, const std::string& id, const std::string& tunnel);
