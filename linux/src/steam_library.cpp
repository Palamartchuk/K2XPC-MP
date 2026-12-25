// K2XPC as a game in the player's Steam library. Steam adds it itself, asked the way SteamOS's own "Add to Steam" does (steam://addnonsteamgame): its list of added games is only read here, never written, since Steam
// keeps it in memory and writes it back whenever it likes.
#include "steam_library.h"
#include "deck_clock.h"
#include "../../runtime/src/game_build.h"
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <unistd.h>
namespace fs = std::filesystem;

namespace steam {
static std::string all_of(const fs::path& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static fs::path home() { const char* h = getenv("HOME"); return h ? h : "/"; }
static fs::path place() { std::error_code ec; for (const char* p : { ".steam/steam", ".local/share/Steam" }) if (fs::is_directory(home() / p / "userdata", ec)) return home() / p; return {}; } // Flatpak's and Snap's Steam cannot start programs of the system as they are, and are left out
static bool command() { const char* p = getenv("PATH"); for (std::string l = p ? p : "/usr/bin:/bin"; !l.empty();) { const size_t e = l.find(':'); if (!access((l.substr(0, e) + "/steam").c_str(), X_OK)) return true; l = e == l.npos ? "" : l.substr(e + 1); } return false; }
std::string program() { const char* a = getenv("APPIMAGE"); std::error_code ec; if (!a || !*a) return {}; const fs::path p = fs::canonical(a, ec); return ec ? "" : p.string(); }

// A shortcuts.vdf is a tree: {0 name \0 .. 8} a branch, {1 name \0 text \0}, {2 name \0 four bytes}
std::string shortcut(const std::string& d, const std::string& program) {
    size_t p = 0; int deep = 0; std::string name, exe, options; auto word = [&](std::string& s) { const size_t e = d.find('\0', p); if (e == d.npos) return false; s = d.substr(p, e - p); p = e + 1; return true; };
    while (p < d.size()) {
        const char kind = d[p++]; std::string key, value;
        if (kind == 8) { if (deep-- == 2 && (exe.find(program) != exe.npos || options.find(program) != options.npos)) return name.empty() ? program : name; if (deep < 0) return {}; continue; }
        if (!word(key)) return {}; if (kind == 0) { if (++deep == 2) name = exe = options = ""; continue; } if (kind == 2) { p += 4; continue; } if (kind != 1 || !word(value)) return {};
        if (deep == 2) { for (char& c : key) c = (char)tolower((unsigned char)c); if (key == "appname") name = value; if (key == "exe") exe = value; if (key == "launchoptions") options = value; }
    }
    return {};
}
bool in_library() { const std::string p = program(); if (p.empty()) return false; if (const char* t = getenv("KZ_STEAM_LIST")) return !shortcut(all_of(t), p).empty(); /* tests: this list instead */ std::error_code ec; for (auto& u : fs::directory_iterator(place() / "userdata", ec)) if (!shortcut(all_of(u.path() / "config/shortcuts.vdf"), p).empty()) return true; return false; }
bool can_add() { return !program().empty() && !place().empty() && command() && !in_library(); }
bool add() {
    // Through a .desktop file the entry gets a name and a picture instead of the AppImage's file name. Steam takes over what is in it and does not need it afterwards, but the picture stays where it is
    const std::string p = program(); if (p.empty()) return false; const fs::path to = game_install_root() / "userdata"; std::error_code ec; fs::create_directories(to, ec); const char* const mounted = getenv("APPDIR"); const fs::path icon = to / "k2xpc.png", file = to / "K2XPC.desktop";
    if (mounted) fs::copy_file(fs::path(mounted) / "k2xpc.png", icon, fs::copy_options::overwrite_existing, ec);
    std::string exec = "\""; for (char c : p) { if (strchr("\"`$\\", c)) exec += "\\\\"; if (c == '%') exec += '%'; exec += c; } exec += "\"";
    { std::ofstream f(file, std::ios::trunc); f << "[Desktop Entry]\nType=Application\nName=Killzone 2 (K2XPC)\nComment=Plays your own copy of Killzone 2\nExec=" << exec << "\nIcon=" << icon.string() << "\nCategories=Game;\nTerminal=false\n"; if (!f.flush()) return false; }
    fs::permissions(file, fs::perms::owner_exec, fs::perm_options::add, ec);
    std::string url = "steam://addnonsteamgame/"; for (unsigned char c : file.string()) { char b[4]; if (isalnum(c) || strchr("-_.~", c)) url += (char)c; else { snprintf(b, 4, "%%%02X", c); url += b; } }
    return run_outside(("touch /tmp/addnonsteamgamefile; exec steam '" + url + "'").c_str()); // the file is what Steam looks for before it believes such a request
}
}
