// friends.h: the player's friends, blocked players and players met, in userdata/friends.json (friends.cpp). Written by the launcher and by the running game: each
// change reads the file again first and replaces it as a whole, so neither loses what the other wrote.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

struct Friend { std::string name, mark; };                      // mark: "AB12-CD34", the short mark of the player's key; empty when unknown
struct PlayerMet { std::string name, mark; long long when = 0; }; // when: unix time of the last match together
struct Friends { std::vector<Friend> friends, blocked; std::vector<PlayerMet> met; }; // met: newest first, at most 50, without friends and blocked players

constexpr size_t kMaxFriends = 100, kMaxBlocked = 100, kMaxMet = 50; // the console's own limit for friends is 100

// `user` is the player's userdata folder. No file: empty lists. A broken file: empty lists and a sentence in *wrong; it is kept as friends.json.bad at the next change.
Friends friends_read(const std::filesystem::path& user, std::string* wrong = nullptr);

// Each gives "" when done, else a sentence for the player. Names are compared without case. Being blocked and being a friend exclude each other: the later one counts.
std::string friends_add(const std::filesystem::path& user, const std::string& name, const std::string& mark = "");
std::string friends_remove(const std::filesystem::path& user, const std::string& name);
std::string friends_block(const std::filesystem::path& user, const std::string& name, const std::string& mark = "");
std::string friends_unblock(const std::filesystem::path& user, const std::string& name);
std::string friends_met(const std::filesystem::path& user, const std::string& name, const std::string& mark = ""); // from the game: played with this player now
