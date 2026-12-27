// WARZONE over all servers (docs/ONLINE.md, "All servers at once"): at which one the game signs in, the matches of the others in JOIN GAME, and the way to them. The game itself knows one server at a
// time. To go to another it signs out, as on the way back to the main menu, and in at the other one, which the pages do by themselves (port_menu.cpp). On only when the launcher says so
// (KZ_NET_ALL, the settings with the player's list of servers): with KZ_NET alone the game stays at what that names.
#pragma once
#include <string>
#include <utility>
#include <vector>
struct NetSettings; struct MatchFilter;
bool warzone_start(const NetSettings& first);                     // the settings of KZ_NET. False: not over all servers
bool warzone_on();
std::vector<std::pair<std::string, std::string>> warzone_list(); // the servers for the game's page: {id, name}. Empty: the game asks the server itself, as it always did
std::string warzone_call(const char* what);                       // ceTrace("PORTn<what>"): the pages. Empty: nil
void warzone_search(const std::vector<MatchFilter>& all);         // what JOIN GAME looks for just now
