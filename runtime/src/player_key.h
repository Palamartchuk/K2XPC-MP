// The player's own key (docs/ONLINE.md, "Players"): P-256, made on this PC at the first use and the same for every server. A server gets the public half only.
// Every text that comes back is what went wrong, in a sentence for the player; empty: nothing.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

// A whole key is 96 bytes (x, y, d); the public half, 64 bytes, is written as 128 hex digits in the files and messages
std::string player_key_make();                                                            // empty: Windows made none
bool player_key_valid(const std::string& key);                                            // the halves belong together
std::string player_key_public(const std::string& key);                                    // 128 hex digits, as in players.json
std::string player_key_mark(const std::string& key);                                      // short, to compare two by eye: "AB12-CD34"; of a whole key or of the 128 digits
std::string player_key_sign(const std::string& key, const std::string& text);             // ECDSA with SHA-256: r and s, 128 hex digits; empty: it failed

// player.cfg, in the folder of the player (userdata, userdata/player2): the key, encrypted for this Windows user, and the name used last
struct Player { std::string key, name, mark; int64_t saved = 0; };                        // name may be empty; mark: of the key, not in the file; saved: when the player last made a file of it (account.h), 0: never
std::string player_load(const std::filesystem::path& folder, Player& p, bool make = true); // make: a missing file is made, with a new key. One that cannot be read (from another PC or Windows user) is not touched
std::string player_save(const std::filesystem::path& folder, const Player& p);
std::string player_aside(const std::filesystem::path& folder);                            // makes room for another key: the old file stays beside it as player.old.cfg. Ask first: names at servers belong to the old key
