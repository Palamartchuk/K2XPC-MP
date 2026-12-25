// The servers a player has added (docs/ONLINE.md, "Several servers"): userdata/servers.json, at most ten, which is what the game's own page in WARZONE shows.
// K2XPC has none built in. Every text that comes back is what went wrong, in a sentence for the player; empty: nothing.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

struct ServerEntry {           // what a client has to know of one server; also a part of an invitation
    std::string id;            // 16 hex digits, the start of the SHA-256 of root: server_id(root)
    std::string name;          // up to 40 characters, UTF-8
    std::string address;       // IPv4 address or host name
    std::string root;          // its root certificate, DER
    bool open = false;         // anybody may enter; otherwise by invitation
    std::string who;           // "operator" in the file: who runs it, up to 40 characters, may be empty
    std::string rules;         // up to 300 characters, may be empty
    std::string tunnel;        // SHA-256 of the tunnel's public key, 64 hex digits, and ":port" for an unusual one; empty: no tunnel, then only addresses of this PC or the local network
};
struct ServerList {
    std::vector<ServerEntry> servers; // in the order shown
    std::string use;                  // the id the game goes to without asking; empty: with more than one, the game's page asks
};
constexpr size_t kServersMax = 10;

std::string server_id(const std::string& root);
std::string server_entry_check(const ServerEntry& e);                                 // all of it, strictly; nothing of an entry may be shown or used before
std::string server_entry_parse(std::string_view json, ServerEntry& e);                // one entry as JSON (contract 2), with the check
std::string server_entry_text(const ServerEntry& e, std::string& json);

std::string server_list_read(const std::filesystem::path& file, ServerList& l);       // a missing file is an empty list
std::string server_list_write(const std::filesystem::path& file, const ServerList& l); // replaces the file at once; what a newer version has put into it stays. Says no when the file there cannot be read
const ServerEntry* server_list_find(const ServerList& l, const std::string& id);
std::string server_list_put(ServerList& l, const ServerEntry& e);                     // adds it, or replaces the one with its id; says no when it is full
void server_list_remove(ServerList& l, const std::string& id);                        // `use` is emptied when it was that one

// The game is told through its settings file (KZ_NET), by the line `servers = <file>` (NetSettings::servers_file). With servers in that file `server`, `ca` and
// `server_name` of the settings are not used; name, region and player_key are, for all of them, and told for a server on this PC. Without the line, or with an empty list, everything is as with one server.
