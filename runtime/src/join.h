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
};
// Another way to the server than a connection to its address, for the tunnel: gives a connected socket for a port of the server, or ~0 and a sentence. Empty: straight to it, port 10061
using ServerRoute = std::function<uintptr_t(uint16_t port, std::string& wrong)>;
std::string server_info(const ServerEntry& e, ServerInfo& i, const ServerRoute& route = {});
// For an address typed by hand: asks the server for its own entry. Nobody has vouched for it yet: show the player its id (ServerEntry::id) to compare with the host's
std::string server_look(const std::string& address, ServerEntry& e, ServerInfo& i, const ServerRoute& route = {});

enum class Join { ok, name_taken, has_name, bad_name, bad_code, closed, full, banned, later, clock, version, lost }; // has_name: this key is there already, under JoinAnswer::name
struct JoinAnswer { Join why = Join::lost; std::string name; };
std::string server_join(const ServerEntry& e, const std::string& code, const std::string& name, const std::string& key, JoinAnswer* a = nullptr, const ServerRoute& route = {}); // the same key and name again is fine and uses up nothing
