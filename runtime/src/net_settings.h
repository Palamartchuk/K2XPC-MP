// The settings of online play (net.cpp, docs/ONLINE.md): one file, written by the launcher's ONLINE page or by hand. Read by both, so that
// the launcher can say what is wrong before the game starts.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include "rpcn.h"
#include "server_list.h"

struct NetSettings {
    bool log = false; uint32_t server = 0; std::string name = "Player1", region = "gb"; // server: IPv4, in host order; 0: none
    std::string host, server_name, told; uint32_t told_ip = 0;                                    // the server given as a name: then server is 0 until net_resolve; what its host calls it; another address (or name) the server gives for itself, which leads to it as well: a host playing on its own PC
    std::string tunnel;                                                                  // the encrypted way to the server (tunnel.h): "<64 hex>[:port]"; empty: none
    std::string player_key, kept_key;                                                    // from an invitation (invite.h): 96 bytes that sign the tickets; as it is in the file when this PC cannot read it
    RpcnAccount rpcn; // the sign-in; host empty: none, the game gets test tickets, which stay on the local network
    std::string kept_secret, kept_token; bool unread = false;                            // the sign-in as it is in the file when this PC cannot read it, to write it back; the file is there but cannot be opened
    std::filesystem::path servers_file; ServerList servers;                               // the servers the player has added: with any in it they take the place of server, ca and server_name
    std::filesystem::path ca_file, key_file; std::string ca, key;                        // the files named, and what is in them
};
std::string net_settings_read(const std::filesystem::path& file, NetSettings& s);        // what is wrong with it; empty: nothing
bool net_settings_write(const std::filesystem::path& file, const NetSettings& s);
NetSettings net_settings_for(const NetSettings& s, const ServerEntry& e);                // the same player on that server
bool net_ip(const std::string& text, uint32_t& ip);
std::string net_ip_text(uint32_t ip);
void net_server_set(NetSettings& s, const std::string& text);                            // an address or a name; empty: none
std::string net_server_text(const NetSettings& s);                                       // the server as it was entered, address or name; empty: none
std::string net_resolve(NetSettings& s);                                                 // looks the name up and checks the place again; may take seconds. Without a name it returns at once
bool net_local(uint32_t ip);                                                             // this PC or the local network
// What is wrong with an entry, in a sentence for the player; empty: nothing
std::string net_server_problem(const std::string& text);                                // an IPv4 address or a host name
std::string net_place_problem(const NetSettings& s);                                    // the server and the sign-in together
std::string net_name_problem(const std::string& name);
std::string net_root_read(const std::filesystem::path& file, std::string& der);          // a server's root certificate, .pem or .der
std::string net_root_check(std::string& cert, const std::string& name);                  // the same for one in memory, which becomes DER
