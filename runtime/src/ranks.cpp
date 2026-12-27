#include "ranks.h"
#include "invite.h"
#include "json.h"
#include <sstream>

Ranks ranks_in(const std::string& list, const std::string& tunnel) {
    std::istringstream lines(list); for (std::string line, word; std::getline(lines, line);) { InviteLink l; if (line.starts_with('#') || !invite_link_find(line, l) || l.tunnel.substr(0, 64) != tunnel.substr(0, 64)) continue;
        for (std::istringstream rest(line.substr(line.find(l.tunnel) + l.tunnel.size())); rest >> word;) if (word == "official") return Ranks::official; }
    return Ranks::own; }
Ranks ranks_at(const std::filesystem::path& folder, const std::string& tunnel) {
    std::string list; if (tunnel.empty()) return Ranks::own; /* this PC or the local network */ return files_json::slurp(folder / "servers_public.txt", list, 16384) == files_json::Got::yes ? ranks_in(list, tunnel) : Ranks::unknown; }
const char* ranks_word(Ranks r) { return r == Ranks::official ? "OFFICIAL RANKS" : r == Ranks::own ? "OWN RANKS" : ""; }
const char* ranks_arrived(const std::filesystem::path& folder, const std::string& id, const std::string& tunnel) {
    const Ranks r = ranks_at(folder, tunnel); if (r == Ranks::unknown || id.empty()) return ""; const std::string now = r == Ranks::official ? "official" : id; std::string was;
    files_json::slurp(folder / "ranks_last.txt", was, 64); if (was == now) return ""; files_json::replace(folder / "ranks_last.txt", now);
    return r == Ranks::own ? "THIS SERVER HAS ITS OWN RANKS. YOUR POINTS ON OTHER SERVERS ARE KEPT" : was.empty() ? "" : "THIS SERVER HAS THE OFFICIAL RANKS"; }
