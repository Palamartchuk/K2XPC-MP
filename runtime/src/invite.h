// Play by invitation (docs/ONLINE.md, "Invitations"): the player's key, the file that carries it to a friend, the host's list of players, and the ticket signed
// with the key. Every text that comes back is what went wrong, in a sentence for the player; empty: nothing.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "net_settings.h"

// ---- the key of a player: P-256, 96 bytes (x, y, d). The server knows only the first 64
std::string player_key_make();                                                            // empty: Windows made none
bool player_key_valid(const std::string& key);                                            // the halves belong together
std::string player_key_public(const std::string& key);                                    // 128 hex digits, as in players.json
std::string player_key_mark(const std::string& key);                                      // short, to compare two by eye: "3F2A 91C0 77DE 05B4"; of a whole key or of the 128 digits

// ---- the invitation, <player>.k2invite: a credential of that one player
struct Invitation {
    std::string server;      // IPv4 address or host name
    std::string server_name; // what the host calls it, up to 40 characters; may be empty
    std::string player;      // the name online
    std::string root;        // the server's root certificate, DER
    std::string key;         // 96 bytes
};
std::string invite_parse(std::string_view text, Invitation& i);                           // strict: nothing of i may be shown or used when this says something
std::string invite_text(const Invitation& i, std::string& text);                          // the other way; checks the same
std::string invite_read(const std::filesystem::path& file, Invitation& i);
std::string invite_write(const std::filesystem::path& file, const Invitation& i);         // replaces the file
// Puts it into the settings file and the certificate beside it (online_root.der), in place of the server, the name and the sign-in that were there. The key is kept
// encrypted for this Windows user. Ask the player first when net_settings_read finds a server there. s: the settings as they are now
std::string invite_accept(const Invitation& i, const std::filesystem::path& settings, NetSettings& s);

// ---- the host's files, in the server's folder. A missing file reads as an empty list and as this PC only. What a newer version has put into them stays
struct HostPlayer { std::string name, key; bool enabled = true; };                        // key: 128 hex digits
std::string host_players_read(const std::filesystem::path& file, std::vector<HostPlayer>& players); // server/Horizon/static/players.json
std::string host_players_write(const std::filesystem::path& file, const std::vector<HostPlayer>& players); // says no when the file there cannot be read: it is not replaced then
struct HostSettings { std::string listen = "127.0.0.1", address = "127.0.0.1"; };         // where the server listens (an address of this PC, 0.0.0.0: all), what players are told (address or name)
std::string host_settings_read(const std::filesystem::path& file, HostSettings& h);        // server/host.json
std::string host_settings_write(const std::filesystem::path& file, const HostSettings& h);

// ---- the ticket the game shows to the server, as the console's: version 2.1 for the game
struct TicketFor { std::string name, region = "gb", service, signer = "K2MP", serial; int64_t issued = 0, expires = 0; uint32_t major = 2, minor = 1; }; // times: ms since 1970
std::vector<uint8_t> ticket_make(const TicketFor& t, const std::string& key);             // key: 96 bytes; empty: not signed. Empty result: the signing failed
