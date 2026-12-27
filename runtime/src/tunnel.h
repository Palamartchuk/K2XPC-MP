// The encrypted connection to a server that is not on this PC or in the home network (docs/ONLINE.md, "The tunnel"). Each of the game's connections becomes one TLS connection to the
// server's one open port, its datagrams go sealed with AES-256-GCM to the same port. The game's sockets stay ordinary ones: they lead to sockets on 127.0.0.1 that this file answers.
// The server shows a key whose SHA-256 has to be the one of its entry; before that is checked nothing is sent. Then the player's own key signs what the server asks: only players on
// the host's list get further than its entrance, where one asks about it and joins (join.h). There is no way around it: no tunnel, no connection.
#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

struct Tunnel; // one for each server, never destroyed
constexpr uint16_t kTunnelPort = 10443;

bool tunnel_text(const std::string& text, std::string& hash, uint16_t& port);                      // "<64 hex>" or "<64 hex>:<port>", as in a server entry and in `tunnel =` of the settings
Tunnel* tunnel_to(const std::string& address, const std::string& text, std::string& wrong);        // the tunnel to that server; connects to nothing yet. Null: `wrong` says why
void tunnel_as(Tunnel* t, const std::string& key, const std::string& server);                      // who plays there: the player's whole key (player_key.h) and the server's id. Without this it is the player of the settings the game runs with (KZ_NET)
int tunnel_delay(const std::string& address, const std::string& text);                            // milliseconds to that server and back: how long its port took to answer, the shortest of the last four times. -1: not known
std::string tunnel_error(Tunnel* t);                                                               // why the last connection did not come about, a sentence for the player; empty: it did

// For the launcher and for join.h: a connected socket to a port of the server; ~0 and a sentence when it fails. Waits up to 15 seconds
uintptr_t tunnel_socket(Tunnel* t, uint16_t port, std::string& wrong);
std::function<uintptr_t(uint16_t port, std::string& wrong)> tunnel_route(const std::string& address, const std::string& text); // a ServerRoute
std::function<uintptr_t(uint16_t port, std::string& wrong)> tunnel_player_route(const std::string& address, const std::string& text, const std::string& key, const std::string& server); // the same with the player's proof (tunnel_as), for what only the server's players are told
// For an address typed by hand: which key answers there. It says nothing about whose it is: go on with tunnel_route(address, text) and server_look, compare the entry's `tunnel` with text, and let the player compare the id
std::string tunnel_look(const std::string& address, uint16_t port, std::string& text);
std::string tunnel_own(const std::filesystem::path& server);                                       // the text of the server in that folder (it holds SVO/), made at its first start with a tunnel; empty: none yet

// For the game's sockets (net.cpp): puts the local address that leads to `port` of the server into `to` (a sockaddr_in). The game's socket is bound to 127.0.0.1 if it was not yet
bool tunnel_tcp(Tunnel* t, uintptr_t game, uint16_t port, void* to);
bool tunnel_udp(Tunnel* t, uintptr_t game, uint16_t port, void* to);
bool tunnel_interrupted(Tunnel* t);                                                                // nothing came from the server for a while, less than a minute ago, and now it answers again
Tunnel* tunnel_from(uint16_t local, uint16_t& port);                                               // whose local port that is, and which port of the server it stands for; null: none of these

// The sealed datagram, for the tests: keys of 32 bytes; number starts at 1
std::string tunnel_seal(const std::string& key, const std::string& session, uint64_t number, const std::string& plain);
bool tunnel_unseal(const std::string& key, const std::string& packet, uint64_t& number, std::string& plain);
struct TunnelEar { std::atomic<uint64_t> last{ 0 }, gap{ 0 }; void began(uint64_t now), heard(uint64_t now); bool interrupted(uint64_t now) const; }; // milliseconds. The server sends something every 10 s (its beats), so 13 s without anything is a line that was cut
struct TunnelWindow { uint64_t top = 0; uint64_t seen[16]{}; bool take(uint64_t number); };           // false: had it already, or too old to tell
