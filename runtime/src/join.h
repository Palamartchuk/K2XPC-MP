// Asking a server who it is and entering it for the first time (docs/ONLINE.md, "Entering a server"). The calls wait for the server, up to 15 seconds: not for the
// thread that draws. The connection is TLS, and what answers has to have a certificate made with the entry's root, before anything is told to it.
// Every text that comes back is what went wrong, in a sentence for the player; empty: nothing.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include "net_settings.h"
#include "player_key.h"
#include "server_list.h"

constexpr int kServerVersion = 2; // the number both sides compare. 2: the tunnel asks for the player's proof
struct ServerInfo {
    int version = 0; std::string name, who, rules; bool open = false; // who: "operator" of the server
    int players = -1, matches = -1;                                   // online now; -1: it does not say
    std::string tunnel;                                               // the key of its tunnel, as in an entry; empty: it has none, or is too old to say
    int waiting = 0, hours[24] = {}; int64_t last = 0;                // launchers that wait for other players; for each hour of the day, UTC, on how many of the last seven days somebody was here; when that was the last time, 0: not known
};
// Another way to the server than a connection to its address, for the tunnel: gives a connected socket for a port of the server, or ~0 and a sentence. Empty: straight to it, port 10061
using ServerRoute = std::function<uintptr_t(uint16_t port, std::string& wrong)>;
std::string server_info(const ServerEntry& e, ServerInfo& i, const ServerRoute& route = {});
// An open match as its server tells it: what the game's own list has of one. The numbers are the ones the game's filters compare (server_browse.h); state: its settings, in the game's own form
struct OpenMatch { uint32_t id = 0, players = 0, least = 0, most = 0, level = 0, skill = 0, rules = 0, field[8] = {}; std::string name, state; bool locked = false; };
// server_info with the matches. listed: it gave them. Not when it is an older server, which has the numbers alone, or one for invited players, which tells its players only (tunnel_player_route)
std::string server_matches(const ServerEntry& e, ServerInfo& i, std::vector<OpenMatch>& m, bool& listed, const ServerRoute& route = {});
// server_info, and for a minute the server counts this launcher as one that waits for other players. id: 32 hex digits, made up anew at each start, so that it says nothing of the player. A server before 0.1.3 does not know it
std::string server_wait(const ServerEntry& e, const std::string& id, ServerInfo& i, const ServerRoute& route = {});
// For an address typed by hand: asks the server for its own entry. Nobody has vouched for it yet: show the player its id (ServerEntry::id) to compare with the host's
std::string server_look(const std::string& address, ServerEntry& e, ServerInfo& i, const ServerRoute& route = {});

// Before anything of the player's is told, the server is asked for the key of its tunnel: an entry with one server's certificate and somebody else's tunnel would lead through a stranger, who
// could read along and sign in there as the player (astray). A server in the home network, without a tunnel, has nothing to compare
enum class Join { ok, name_taken, has_name, bad_name, bad_code, closed, full, banned, later, clock, version, lost, unknown, wait, astray }; // has_name: this key is there already, under JoinAnswer::name
struct JoinAnswer { Join why = Join::lost; std::string name; };
std::string server_join(const ServerEntry& e, const std::string& code, const std::string& name, const std::string& key, JoinAnswer* a = nullptr, const ServerRoute& route = {}); // the same key and name again is fine and uses up nothing
// The player's entry at a server: another name for it, or (remove) all of it, name, points, matches and clan. unknown: this key is not there, so there is nothing to change; wait: the last change of the name is not long ago
std::string server_account(const ServerEntry& e, bool remove, const std::string& name, const std::string& key, JoinAnswer* a = nullptr, const ServerRoute& route = {});
