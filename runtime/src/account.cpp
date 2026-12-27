// See account.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "account.h"
#include "files.h"
#include "net_settings.h"
#include <windows.h>
#include <shlobj_core.h>
#include <algorithm>
#include <ctime>

namespace fs = std::filesystem;
using namespace files_json;
static fs::path stands_for() { const wchar_t* e = _wgetenv(L"KZ_ACCOUNT_HOME"); return e ? e : L""; }
static bool no_places() { return stands_for().empty() && getenv("KZ_LAUNCHER_SHOTS"); }
static fs::path place(const KNOWNFOLDERID& id, const wchar_t* name) {
    if (const fs::path t = stands_for(); !t.empty()) return t / name; if (no_places()) return {}; wchar_t* p = nullptr; fs::path r; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) r = p; CoTaskMemFree(p); return r;
}
static fs::path kept_in() { const fs::path l = place(FOLDERID_LocalAppData, L"local"); return l.empty() ? l : l / "K2XPC-MP"; }
static int64_t changed(const fs::path& f) { WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d)) return 0; return (int64_t)(((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime) / 10000000 - 11644473600ull); }

// ---- the file
bool account_is(const fs::path& f) { return !_wcsicmp(f.extension().c_str(), L".k2account"); }
std::string account_write(const fs::path& f, const Player& p) {
    if (!player_key_valid(p.key) || !net_name_problem(p.name).empty()) return "This player cannot be saved."; Json j; j.kind = Json::object; std::string s;
    j.set("read this first", json_text("This is a player's account for Killzone 2 on K2XPC-MP servers, as secret as a password. Whoever has this file plays as that player. Never send it to anybody, no matter who asks for it."));
    j.set("k2account", json_one()); j.set("name", json_text(p.name)); j.set("code", json_text(player_key_mark(p.key))); j.set("saved", json_number(time(nullptr))); j.set("key", json_text(hex(p.key))); print(s, j);
    const bool ok = replace(f, s + "\n"); SecureZeroMemory(s.data(), s.size()); return ok ? "" : "The account cannot be saved there. Choose another place.";
}
static bool read(const fs::path& f, Player& p, int64_t& time, bool& newer) {
    p = {}; time = 0; newer = false; std::string s; Json j; int64_t version; if (slurp(f, s, 16384) != Got::yes || !json_read(s, j)) return false; const Json* v = j.at("k2account"), * n = j.at("name"), * k = j.at("key"), * t = j.at("saved");
    if (!v || !json_whole(*v, version)) return false; if (version != 1) { newer = true; return false; } if (!n || n->kind != Json::text || !net_name_problem(n->s).empty() || !k || k->kind != Json::text || !unhex(k->s, 96, p.key) || !player_key_valid(p.key)) { p = {}; return false; }
    p.name = n->s; p.mark = player_key_mark(p.key); if (!t || !json_whole(*t, time) || !time) time = changed(f); p.saved = time; return true;
}
std::string account_read(const fs::path& f, Player& p) {
    int64_t time; bool newer; if (read(f, p, time, newer)) return {}; const std::u8string name = f.filename().u8string(); return newer ? "This account was saved by a newer K2XPC-MP. Get the newer K2XPC-MP to use it." : "The account " + std::string(name.begin(), name.end()) + " cannot be opened: the file is damaged, or is none.";
}
std::wstring account_name(const Player& p) { return L"K2XPC-MP account " + std::wstring(p.name.begin(), p.name.end()) + L" (keep private)"; }
fs::path account_file(const Player& p) {
    const fs::path in = place(FOLDERID_Documents, L"Documents"); if (in.empty()) return {}; const std::wstring name = account_name(p); std::error_code ec;
    for (int n = 1;; n++) { const fs::path f = in / (name + (n > 1 ? L" " + std::to_wstring(n) : L"") + L".k2account"); Player other; if (!fs::exists(f, ec) || (account_read(f, other).empty() && other.key == p.key)) return f; }
}

// ---- what this PC keeps
void account_keep(const Player& p) {
    const fs::path in = kept_in(); if (in.empty() || p.key.empty() || p.name.empty()) return; const fs::path own = in / p.mark; Player was; std::error_code ec;
    if (!player_load(own, was, false).empty() || was.name != p.name || was.saved != p.saved) player_save(own, p); else fs::last_write_time(own / "player.cfg", fs::file_time_type::clock::now(), ec);
}
void account_forget(const Player& p) { const fs::path in = kept_in(); std::error_code ec; if (in.empty() || p.mark.empty()) return; fs::remove(in / p.mark / "player.cfg", ec); fs::remove(in / p.mark, ec); fs::remove(in, ec); }

static void sort(std::vector<Account>& v) { std::stable_sort(v.begin(), v.end(), [](const Account& a, const Account& b) { return a.time > b.time; }); if (v.size() > 20) v.resize(20); }
std::vector<Account> accounts_kept() {
    std::vector<Account> r; const fs::path in = kept_in(); std::error_code ec; if (in.empty()) return r;
    for (fs::directory_iterator i(in, ec), end; !ec && i != end; i.increment(ec)) if (Account a; player_load(i->path(), a.p, false).empty() && !a.p.name.empty()) { a.time = changed(i->path() / "player.cfg"); r.push_back(std::move(a)); } sort(r); return r;
}
std::vector<Account> accounts_saved() {
    std::vector<fs::path> in; for (auto& [id, name] : { std::pair{ FOLDERID_Documents, L"Documents" }, std::pair{ FOLDERID_Desktop, L"Desktop" }, std::pair{ FOLDERID_Downloads, L"Downloads" } }) if (const fs::path p = place(id, name); !p.empty()) in.push_back(p);
    if (const fs::path t = stands_for(); !t.empty()) in.push_back(t / "USB"); else if (!no_places()) { DWORD was; SetThreadErrorMode(SEM_FAILCRITICALERRORS, &was); // no question about a drive without a disc
        const DWORD all = GetLogicalDrives(); for (wchar_t d[] = L"A:\\"; d[0] <= L'Z'; d[0]++) if (all >> (d[0] - L'A') & 1 && GetDriveTypeW(d) == DRIVE_REMOVABLE && GetVolumeInformationW(d, nullptr, 0, nullptr, nullptr, nullptr, nullptr, 0)) in.push_back(d); SetThreadErrorMode(was, nullptr); }
    std::vector<Account> r; for (const fs::path& p : in) { std::error_code ec; for (fs::directory_iterator i(p, ec), end; !ec && i != end; i.increment(ec)) if (Account a; account_is(i->path())) { bool newer; if (read(i->path(), a.p, a.time, newer)) { a.file = i->path(); r.push_back(std::move(a)); } } } sort(r); return r;
}
