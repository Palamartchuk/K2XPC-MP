// All servers this player can play on, and what is open on them just now: the ones the player has added, the public ones, and the one on this PC (docs/ONLINE.md, "All servers"). Each is asked
// on a thread of its own, away from the menu, so that one that is off or slow holds up nothing. A server that is asked learns nothing of the others.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "invite.h"
#include "join.h"

struct ServerSeen {
    ServerEntry e; bool here = false, own = false;     // here: the one on this PC; own: the player has added it. Neither: a public one
    bool asked = false; std::string wrong;             // its last answer, or why there was none, in a sentence for the player
    ServerInfo info; std::vector<OpenMatch> matches; bool listed = false; // listed: the matches are known one by one (join.h). Numbers no such server can have are -1, as if it had said none
    int delay = -1; bool main = false, hidden = false; // milliseconds there and back (-1: not known); the project's own server, which only our list can say; left out by the player: not asked and never chosen
    std::string name;                                  // the one to show: e.name, with a piece of the server's code behind it when another server before it has the same one
    bool up() const { return asked && wrong.empty(); } // it answers, and is of this version
};
void browse_start(const std::vector<ServerSeen>& known, const std::string& key, const std::filesystem::path& folder, bool ask_public); // known: this PC's and the player's own; key: the player's, for the servers where only invited players see the matches; folder: remembers the public ones. Again with other servers is fine: what is known of them stays
void browse_ask(unsigned older = 2000);                // asks all of them again whose last answer is older than that, in milliseconds
std::vector<ServerSeen> browse_seen();                 // this PC's, the player's own, the public ones as their list has them. A public server that has never answered is not in it
bool browse_waits(bool any = false);                   // an answer is on its way that can come soon: not that of a server which did not answer the last time, unless any is wanted
int browse_news();                                     // another number whenever something changed
void browse_hide(const ServerEntry& e, bool hide);     // leaves that server out, or takes it back, for good (servers_hidden.txt in the folder), after browse_start. The game reads it at its start
bool browse_before(const ServerSeen& a, const ServerSeen& b); // the order in a list: those that answer, then where more people are, then the shorter delay; hidden ones last. For stable_sort: what is alike stays as the lists have it
void browse_wait(bool on);                             // from now on each question also says that a player waits here for others (server_wait)
// Who is there, on all of these servers together. waiting: launchers that wait, this one too if it does; from: the hour, UTC, at which the three hours begin that have most of the visits of the last week, -1: too few to say
struct Company { int up = 0, people = 0, matches = 0, waiting = 0, from = -1; int64_t last = 0; };
Company company(const std::vector<ServerSeen>& all);

// The public servers: links in one file, the most important first, one in each line (online/server.txt). The word "main" after a link: the project's own server. K2XPC-MP before 0.1.2 takes the first link and passes over the rest
constexpr size_t kPublicMax = 16;
struct PublicLink : InviteLink { bool main = false; };
std::vector<PublicLink> public_links(const std::filesystem::path& folder); // waits for the net. Without an answer the ones it had the last time

struct MatchFilter { uint32_t field, mask, how, value; }; // what the game asks a server for, in its own numbers: 1 to 6 how many players, at least, at most, maps, rank, missions, 7 to 14 the generic fields; 1 <, 2 <=, 3 >, 4 >=, 5 ==, 6 !=
bool match_fits(const OpenMatch& m, const std::vector<MatchFilter>& all);
bool match_state_ok(const std::string& state);            // the game makes numbers of it without looking: only its own letters, and no more than it has room for
