// Play by invitation (docs/ONLINE.md, "Invitations"): the player's key, the file that carries it to a friend, the host's list of players, and the ticket signed
// with the key. Every text that comes back is what went wrong, in a sentence for the player; empty: nothing.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "net_settings.h"
#include "player_key.h"
#include "server_list.h"

// ---- the invitation, a .k2invite file. Version 2 is for one player or a group: the server and a code that lets so many in until a date; no key is in it.
// Version 1, <player>.k2invite, is a credential of that one player; it is still read
struct Invitation {
    int version = 2;
    ServerEntry entry;       // version 2: the server
    std::string code;        // 26 letters and digits; empty: for an open server
    int64_t until = 0;       // seconds since 1970; 0: no end
    // version 1 only
    std::string server;      // IPv4 address or host name
    std::string server_name; // what the host calls it, up to 40 characters; may be empty
    std::string player;      // the name online
    std::string root;        // the server's root certificate, DER
    std::string key;         // 96 bytes
};
std::string invite_parse(std::string_view text, Invitation& i);                           // strict: nothing of i may be shown or used when this says something. An invitation whose time is over is refused as well
std::string invite_text(const Invitation& i, std::string& text);                          // the other way; checks the same
std::string invite_read(const std::filesystem::path& file, Invitation& i);
std::string invite_write(const std::filesystem::path& file, const Invitation& i);         // replaces the file
// The same as one line for a chat: <page>#join=<address>/<tunnel key>[/<code>]. The page explains how to play; what stands behind # is not sent to it. The rest of the entry (name, certificate) the
// server says itself, through the tunnel that opens only to the one with this key (server_look, tunnel_route). Without a code: a server open to everybody
constexpr const char* kJoinPage = "https://github.com/Palamartchuk/K2XPC-MP#join=";
struct InviteLink { std::string address, tunnel, code; bool operator==(const InviteLink&) const = default; };
std::string invite_link(const ServerEntry& e, const std::string& code);                   // empty: a server without a tunnel has none
bool invite_link_find(std::string_view text, InviteLink& l);                              // the first good one in a text, as it was copied
// Version 1: puts it into the settings file and the certificate beside it (online_root.der), in place of the server, the name and the sign-in that were there. The key is
// kept encrypted for this Windows user. Ask the player first when net_settings_read finds a server there. s: the settings as they are now. Version 2: server_join (join.h),
// then the entry goes into the list of servers and the player's name and key into the settings
std::string invite_accept(const Invitation& i, const std::filesystem::path& settings, NetSettings& s);

// ---- the host's files, in the server's folder. A missing file reads as an empty list, nobody without a code, and this PC only. What a newer version has put into them stays.
// The server writes players.json and access.json too, when somebody enters: change them with the calls that take one thing, which read, change and write under one lock
struct HostPlayer { std::string name, key; bool enabled = true, banned = false; std::string by, note; int64_t added = 0; }; // key: 128 hex digits; by: the id of the code; added: seconds since 1970
std::string host_players_read(const std::filesystem::path& file, std::vector<HostPlayer>& players); // server/Horizon/static/players.json, version 1 or 2
std::string host_players_write(const std::filesystem::path& file, const std::vector<HostPlayer>& players); // all of it; says no when the file there cannot be read: it is not replaced then
std::string host_player_put(const std::filesystem::path& file, const HostPlayer& p);       // adds the player, or changes the one with this name
std::string host_player_remove(const std::filesystem::path& file, const std::string& name); // may enter again with a code, or at an open server
std::string host_player_ban(const std::filesystem::path& file, const std::string& name, bool banned); // stays in the list, so that neither the name nor the key gets in again

struct AccessCode { std::string id, sha256; int left = 1; int64_t until = 0; std::string note; }; // the code itself is not kept; id: 8 hex digits
struct HostAccess { bool open = false; std::string name, who, rules; std::vector<AccessCode> codes; }; // what the server says of itself: up to 40, 40 and 300 characters
std::string host_access_read(const std::filesystem::path& file, HostAccess& a);           // server/access.json
std::string host_access_set(const std::filesystem::path& file, bool open, const std::string& name, const std::string& who, const std::string& rules);
std::string host_code_make(const std::filesystem::path& file, int uses, int64_t until, const std::string& note, std::string& code, std::string* id = nullptr); // for an invitation; uses 1 to 1000, until 0: no end
std::string host_code_remove(const std::filesystem::path& file, const std::string& id);   // who came in with it stays

struct HostSettings {
    std::string listen = "127.0.0.1", address = "127.0.0.1"; // where the server listens (an address of this PC, 0.0.0.0: all), what players are told (address or name)
    int tunnel = 0; std::string outside;                     // the port of the encrypted way in, 0: none; the address or name others use, only for the launcher
};
std::string host_settings_read(const std::filesystem::path& file, HostSettings& h);        // server/host.json
std::string host_settings_write(const std::filesystem::path& file, const HostSettings& h);

// ---- the ticket the game shows to the server, as the console's: version 2.1 for the game
struct TicketFor { std::string name, region = "gb", service, signer = "K2MP", serial, server; int64_t issued = 0, expires = 0; uint32_t major = 2, minor = 1; }; // times: ms since 1970; server: server_id of the server it is for, which takes no other
std::vector<uint8_t> ticket_make(const TicketFor& t, const std::string& key);             // key: 96 bytes; empty: not signed. Empty result: the signing failed
