// See launcher.h. Drawn with Direct2D and DirectWrite, in a design of K2XPC's own: a dark field with slowly drifting ribbons of
// warm light, the player's own game art (ICON0 and PIC1 from their PS3_GAME folder, read at run time, never shipped) and a row of
// actions for keyboard, mouse or controller. Everything is laid out on a 1280x720 page and scaled to the window.
#include "launcher.h"
#include "local_server.h"
#include "dialogs.h"
#include "game_build.h"
#include "net_settings.h"
#include "ps3pad.h"
#include "runtime.h"
#include "updater.h"
#include "iso.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "xinput.lib")

namespace fs = std::filesystem;

int launcher_player = 1;
namespace {
template <class T> struct Com { T* p = nullptr; Com() = default; Com(const Com&) = delete; Com(Com&& o) noexcept : p(o.p) { o.p = nullptr; }
    Com& operator=(Com&& o) noexcept { if (this != &o) { if (p) p->Release(); p = o.p; o.p = nullptr; } return *this; } ~Com() { if (p) p->Release(); } T* operator->() const { return p; } T** put() { if (p) { p->Release(); p = nullptr; } return &p; } operator T*() const { return p; } };

std::wstring wide(const std::string& s) { if (s.empty()) return {}; int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }

// ---- the game folder
// A chosen folder may be any folder on the PC (CHOOSE FOLDER): what cannot be read is passed over, never thrown. The range-for of a
// directory_iterator throws when a step fails, even with an error_code given to the constructor, so the steps are taken here.
bool there(const fs::path& p) { std::error_code ec; return fs::exists(p, ec); }
std::vector<fs::path> subdirs(const fs::path& d) {
    std::vector<fs::path> out; std::error_code ec; fs::directory_iterator it(d, fs::directory_options::skip_permission_denied, ec);
    for (int n = 0; !ec && it != fs::directory_iterator() && n < 100000; it.increment(ec), n++) { std::error_code e2; if (it->is_directory(e2)) out.push_back(it->path()); }
    std::sort(out.begin(), out.end()); return out;
}
struct Sfo { std::string title, title_id, app_ver, version; };
bool parse_sfo(const std::string& d, Sfo& o) {
    if (d.size() < 20 || d.compare(0, 4, "\0PSF", 4)) return false;
    auto u32 = [&](size_t a) { return a + 4 <= d.size() ? (uint32_t)(uint8_t)d[a] | (uint8_t)d[a + 1] << 8 | (uint8_t)d[a + 2] << 16 | (uint32_t)(uint8_t)d[a + 3] << 24 : 0u; };
    const uint32_t keys = u32(8), data = u32(12), n = u32(16);
    for (uint32_t i = 0; i < n && 20 + i * 16 + 16 <= d.size(); i++) {
        const size_t e = 20 + i * 16; const uint32_t ko = (uint8_t)d[e] | (uint8_t)d[e + 1] << 8, fmt = (uint8_t)d[e + 2] | (uint8_t)d[e + 3] << 8, len = u32(e + 4), dof = u32(e + 12);
        if (keys + ko >= d.size() || data + dof + len > d.size() || fmt == 0x0404) continue;
        const std::string k = d.c_str() + keys + ko; std::string v = d.substr(data + dof, len); v = v.substr(0, v.find('\0'));
        for (char& c : v) if (c == '\n' || c == '\r') c = ' ';
        if (k == "TITLE") o.title = v; else if (k == "TITLE_ID") o.title_id = v; else if (k == "APP_VER") o.app_ver = v; else if (k == "VERSION") o.version = v;
    }
    return !o.title_id.empty();
}
bool read_sfo(const fs::path& p, Sfo& o) { std::ifstream f(p, std::ios::binary); return parse_sfo(std::string((std::istreambuf_iterator<char>(f)), {}), o); }
// The disc's PS3_GAME folder for whatever the player picked: the game's folder, PS3_GAME itself or its USRDIR
fs::path find_ps3_game(const fs::path& picked) {
    for (const fs::path& c : { picked / "PS3_GAME", picked, picked.parent_path() }) if (c.filename() == "PS3_GAME" && there(c / "PARAM.SFO") && there(c / "USRDIR")) return c;
    return {};
}
// A folder that may be an update of the game: a USRDIR (not a disc's) with an EBOOT or the updates' data. What it is, is told by what is in it (look_at): its PARAM.SFO, which has version and region in
// writing, is missing or another update's when players extract one package over the other, and an update for the other region has the same files (GitHub issues 28 and 31).
bool may_be_update(const fs::path& f) { const fs::path u = f / "USRDIR"; return !f.empty() && f.filename() != "PS3_GAME" && there(u) && !there(u / "data_ps3.psarc") && (there(u / "EBOOT.elf") || there(u / "EBOOT.BIN") || there(u / "added_data_ps3.psarc") || there(u / "patch_data_ps3")); }
struct Update { fs::path folder, elf; Sfo sfo; EbootState eboot = EbootState::missing; bool data = false; }; // elf: the decrypted EBOOT; sfo: empty without a PARAM.SFO; data: 1.28's, of this game
Update look_at(const fs::path& f, const std::string& disc_id) {
    Update u; u.folder = f; read_sfo(f / "PARAM.SFO", u.sfo); const fs::path d = f / "USRDIR"; std::error_code ec; const bool ours = u.sfo.title_id.empty() || u.sfo.title_id == disc_id || game_version(u.sfo.title_id);
    u.data = update_has_data(f) && (ours && !u.sfo.title_id.empty() ? true : there(d / "patch_data_ps3/4BED44A9CA1A7BE25E6EBA1AC9FF5928.pspatch")); // without a title: one of this game's patches
    for (const char* n : { "EBOOT.elf", "EBOOT.BIN" }) { const fs::path e = d / n; const auto size = fs::file_size(e, ec); if (ec || (!ours && (size < 15u << 20 || size > 18u << 20))) { ec.clear(); continue; } // another game's EBOOT is not read
        const EbootState st = eboot_check(e); if (st == EbootState::ok) { u.eboot = st; u.elf = e; return u; } if (u.eboot == EbootState::missing || (u.eboot == EbootState::encrypted && st != EbootState::encrypted)) { u.eboot = st; u.elf = e; } } // EBOOT.BIN too: decrypted, but not renamed
    return u;
}
fs::path chosen_data; // k2xpc.cfg: data_folder
unsigned build_threads = 0; // k2xpc.cfg: build_threads; THREADS in the launcher, 0 = AUTO
std::wstring threads_label() { const std::wstring n = std::to_wstring(game_build_threads()); return build_threads ? L"THREADS: " + std::to_wstring(build_threads) + L" OF " + n : L"THREADS: AUTO (" + std::to_wstring(game_build_auto_jobs()) + L" OF " + n + L")"; }
void next_threads() { unsigned& v = build_threads; const unsigned n = game_build_threads(); v = v == 0 ? n : v == 1 ? 0 : v == 2 ? 1 : v % 2 ? v - 1 : v - 2; } // AUTO, all, then fewer down to 1
// 1.29 and 1.28 put together where the game can use them, without changing the player's folders: <install>/userdata/update/<TITLE_ID> holds 1.29's PARAM.SFO and the
// rest of its top level, 1.29's USRDIR (EBOOT.elf and anything else) and 1.28's data under it. Files are hard links where the drive allows (no space, no time), else copies.
// combined.txt records the sources; it is made again when they change. With `sfo` the PARAM.SFO there is written anew, as update 1.29 of the disc's region: the player's says something else, or there is none.
std::string utf8(const fs::path& p) { const auto u = p.u8string(); return std::string(reinterpret_cast<const char*>(u.data()), u.size()); }
std::string update_sfo_for(const std::string& title_id) { // PARAM.SFO: header, index, sorted keys, values
    const std::pair<const char*, std::string> v[] = { { "APP_VER", kGameRequired.app_ver }, { "CATEGORY", "GD" }, { "TITLE", "Killzone\xC2\xAE" "2" }, { "TITLE_ID", title_id }, { "VERSION", "01.00" } }; const size_t n = std::size(v); std::string index, keys, data; auto le = [](std::string& o, uint32_t x, int b) { while (b--) { o += (char)x; x >>= 8; } };
    for (auto& [k, x] : v) { le(index, (uint32_t)keys.size(), 2); le(index, 0x0204, 2); le(index, (uint32_t)x.size() + 1, 4); const uint32_t room = (uint32_t)(x.size() + 4) & ~3u; le(index, room, 4); le(index, (uint32_t)data.size(), 4); keys += k; keys += '\0'; data += x; data.append(room - x.size(), '\0'); } while (keys.size() % 4) keys += '\0';
    std::string f("\0PSF\1\1\0\0", 8); le(f, (uint32_t)(20 + n * 16), 4); le(f, (uint32_t)(20 + n * 16 + keys.size()), 4); le(f, (uint32_t)n, 4); return f + index + keys + data; }
bool combine(const fs::path& upd, const fs::path& elf, const fs::path& data, const fs::path& out, const std::string& sfo, std::string& why) {
    std::error_code ec; std::string sig; auto note = [&](const fs::path& f) { sig += utf8(f) + " " + std::to_string(fs::file_size(f, ec)) + " " + std::to_string(fs::last_write_time(f, ec).time_since_epoch().count()) + "\n"; };
    std::vector<std::pair<fs::path, fs::path>> files; // from, to: 1.28's data first, so that 1.29's own files of the same name win
    if (data != upd) for (auto& f : fs::recursive_directory_iterator(data / "USRDIR", ec)) if (f.is_regular_file(ec)) { const fs::path rel = fs::relative(f.path(), data / "USRDIR", ec); const std::string top = rel.begin()->string(); if (top == "added_data_ps3.psarc" || top == "patch_data_ps3") files.push_back({ f.path(), out / "USRDIR" / rel }); }
    for (auto& f : fs::recursive_directory_iterator(upd, ec)) if (f.is_regular_file(ec)) { const fs::path rel = fs::relative(f.path(), upd, ec); if (rel.filename() != "EBOOT.BIN" && rel != "USRDIR/EBOOT.elf" && !(rel == "PARAM.SFO" && !sfo.empty())) files.push_back({ f.path(), out / rel }); } files.push_back({ elf, out / "USRDIR/EBOOT.elf" });
    for (auto& [a, b] : files) note(a); if (!sfo.empty()) sig += "PARAM.SFO written for " + out.filename().string() + "\n"; const fs::path mark = out / "combined.txt";
    { std::ifstream m(mark, std::ios::binary); std::string old((std::istreambuf_iterator<char>(m)), {}); if (old == sig && update_has_data(out) && fs::exists(out / "USRDIR/EBOOT.elf")) return true; }
    fs::remove_all(out, ec); if (ec) { why = "cannot clear " + utf8(out); return false; } // K2XPC's own folder
    for (auto& [a, b] : files) { fs::create_directories(b.parent_path(), ec); fs::remove(b, ec); ec.clear(); fs::create_hard_link(a, b, ec); if (ec) { ec.clear(); fs::copy_file(a, b, fs::copy_options::overwrite_existing, ec); if (ec) { why = "cannot copy " + utf8(a) + ": " + ec.message(); return false; } } }
    if (!sfo.empty()) { fs::remove(out / "PARAM.SFO", ec); std::ofstream f(out / "PARAM.SFO", std::ios::binary); f << sfo; if (!f.flush()) { why = "cannot write " + utf8(out / "PARAM.SFO"); return false; } } // a new file, never through a link into the player's folder
    std::ofstream(mark, std::ios::binary) << sig; return true;
}

// ---- the folder the player puts everything in: <install>/UPDATE AND GAME DATA HERE
// The disc (a folder holding PS3_GAME), update 1.29 (PARAM.SFO and USRDIR with the decrypted EBOOT.elf) and update 1.28's data are looked for anywhere in it,
// four folders deep, whatever the folders are called: a PS3_GAME or an update folder is not looked into, nor is any USRDIR. Links to folders elsewhere count.
const wchar_t* const kDataFolderName = L"UPDATE AND GAME DATA HERE";
struct Scan { std::vector<fs::path> discs, updates, isos; };
void scan(const fs::path& d, int depth, Scan& out) {
    { std::error_code ec; std::vector<fs::path> l; fs::directory_iterator it(d, fs::directory_options::skip_permission_denied, ec); for (int n = 0; !ec && it != fs::directory_iterator() && n < 100000; it.increment(ec), n++) { std::error_code e2; if (!_wcsicmp(it->path().extension().c_str(), L".iso") && it->is_regular_file(e2)) l.push_back(it->path()); } std::sort(l.begin(), l.end()); out.isos.insert(out.isos.end(), l.begin(), l.end()); }
    for (const fs::path& x : subdirs(d)) {
        const std::wstring n = x.filename().wstring();
        if (n == L"PS3_GAME") { if (there(x / "PARAM.SFO") && there(x / "USRDIR")) out.discs.push_back(d); continue; }
        if (n == L"USRDIR") continue;
        if (may_be_update(x)) { out.updates.push_back(x); continue; }
        if (depth < 4) scan(x, depth + 1, out);
    }
}
struct Found { fs::path disc; Sfo sfo; std::vector<fs::path> updates, isos; };
Found find_in(const fs::path& folder) {
    Scan sc; if (may_be_update(folder)) sc.updates.push_back(folder); scan(folder, 1, sc); Found f; f.updates = sc.updates; f.isos = sc.isos;
    for (const fs::path& d : sc.discs) { Sfo s; if (!read_sfo(d / "PS3_GAME/PARAM.SFO", s)) continue; if (f.disc.empty() || (game_version(s.title_id) && !game_version(f.sfo.title_id))) { f.disc = d; f.sfo = s; } } // a disc K2XPC knows first
    return f;
}
// The disc as an .iso, for players who have it that way: looked for in the same places, and used when there is no game folder there. Decrypted ones only; about any other, `problem` says what is wrong.
struct Iso { fs::path file; Sfo sfo; std::string problem; };
Iso find_iso(const std::vector<fs::path>& isos) {
    Iso best; int most = 0; for (const fs::path& f : isos) {
        const IsoLook l = iso_look(f); Iso i; i.file = f; const bool titled = parse_sfo(l.sfo, i.sfo), known = titled && game_version(i.sfo.title_id); const std::string name = "\"" + utf8(f.filename()) + "\"";
        kz_log("launcher: iso %s: %s, %s", utf8(f).c_str(), titled ? i.sfo.title_id.c_str() : "no PS3 game", l.state == IsoState::game ? "decrypted" : l.state == IsoState::encrypted ? "still encrypted" : l.state == IsoState::incomplete ? "incomplete" : "not used");
        if (l.state == IsoState::encrypted) i.problem = name + " is still encrypted, and K2XPC does not decrypt anything. Decrypt it with your own tools, or put the game here as a folder, then SCAN AGAIN.";
        else if (l.state == IsoState::incomplete) i.problem = name + " is incomplete or damaged: files in it are cut off. Copy it again, then SCAN AGAIN.";
        else if (l.state == IsoState::other) i.problem = name + " is not a Killzone 2 disc. Put the game (a folder or a decrypted .iso) in the DATA FOLDER, then SCAN AGAIN.";
        const int n = l.state == IsoState::game ? (known ? 6 : 4) : l.state == IsoState::other ? 1 : known ? 5 : 2; if (n > most) { most = n; best = i; } }
    return best;
}
// The map packs (DLC): dlc_1_data_ps3.psarc to dlc_9, in any folder, also in the update's or the game's USRDIR. Optional: without them everything else works the same. The game needs them decrypted, and
// the packs are the same files for every region, so any region's will do. What a file is, is told by what is in it (pack_check), not by its name (a decrypted one may still be called .psarc.edat).
struct Dlc { fs::path file[10], locked[10]; bool odd[10] = {}; }; // file: usable; locked: still encrypted; odd: there, but neither (damaged)
void find_dlc(const fs::path& d, int depth, Dlc& out) {
    std::error_code ec; for (fs::directory_iterator it(d, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::wstring n = it->path().filename().wstring(); for (wchar_t& c : n) c = (wchar_t)towlower(c); if (n.size() < 20 || n.compare(0, 4, L"dlc_") || n[4] < L'1' || n[4] > L'9' || n.compare(5, 15, L"_data_ps3.psarc") || (n.size() > 20 && n[20] != L'.')) continue;
        std::error_code e; if (!it->is_regular_file(e)) continue; const int k = n[4] - L'0'; if (!out.file[k].empty()) continue; const PackState st = pack_check(it->path());
        if (st == PackState::whole) { out.file[k] = it->path(); } else if (st == PackState::encrypted) { if (out.locked[k].empty()) out.locked[k] = it->path(); } else out.odd[k] = true; }
    for (const fs::path& x : subdirs(d)) { const std::wstring n = x.filename().wstring(); if (n == L"PS3_GAME") { if (there(x / "USRDIR")) find_dlc(x / "USRDIR", 0, out); } else if (n == L"USRDIR") find_dlc(x, 0, out); else if (depth > 0) find_dlc(x, depth - 1, out); }
}
std::string dlc_list(const Dlc& d, int what) { std::string s; for (int n = 1; n <= 9; n++) if (what == 0 ? !d.file[n].empty() : d.file[n].empty() && (what == 1 ? !d.locked[n].empty() : d.locked[n].empty() && d.odd[n])) s += (s.empty() ? "" : ", ") + std::to_string(n); return s; } // 0 usable, 1 encrypted, 2 damaged
fs::path chosen_update; // update_folder: the update, when it is not next to the game
// For a game chosen with an earlier launcher: the folders chosen for its updates (themselves, or up to two levels in), and those beside the disc
std::vector<fs::path> updates_near(const fs::path& disc) {
    std::vector<fs::path> r; auto add = [&](const fs::path& f) { if (may_be_update(f) && std::find(r.begin(), r.end(), f) == r.end()) { r.push_back(f); return true; } return false; };
    for (const fs::path& c : { chosen_update, chosen_data }) if (!c.empty() && !add(c)) for (const fs::path& a : subdirs(c)) if (!add(a)) for (const fs::path& b : subdirs(a)) add(b);
    for (const fs::path& d : subdirs(disc.parent_path())) if (d != disc) add(d); return r;
}
// Which of the folders is 1.29, which has 1.28's data, and when something does not fit, what
struct Picked { Update update, data; bool found = false; };
Picked pick(const std::vector<fs::path>& folders, const std::string& disc_id) {
    std::vector<Update> all; for (const fs::path& f : folders) all.push_back(look_at(f, disc_id)); Picked p; auto best = [&](auto&& points) { const Update* b = nullptr; int most = 0; for (auto& u : all) if (const int n = points(u); n > most) { most = n; b = &u; } return b; };
    auto own = [&](const Update& u) { return u.sfo.title_id == disc_id; }; auto ours = [&](const Update& u) { return own(u) || game_version(u.sfo.title_id) || (u.sfo.title_id.empty() && u.eboot != EbootState::missing); }; auto is129 = [&](const Update& u) { return u.sfo.app_ver == kGameRequired.app_ver; };
    // the right EBOOT decides; without one, the folder that comes closest is what the messages are about
    const Update* u = best([&](const Update& u) { return !ours(u) && u.eboot != EbootState::ok ? 0 : (u.eboot == EbootState::ok ? 100 : 0) + (is129(u) ? 40 : 0) + (own(u) ? 8 : 0) + (u.data ? 4 : 0) + (u.eboot != EbootState::missing ? 2 : 0) + 1; }); if (!u) return p; p.found = true; p.update = *u;
    if (u->data) p.data = *u; else if (const Update* d = best([&](const Update& u) { return !u.data ? 0 : (own(u) ? 4 : 0) + (u.sfo.app_ver == "01.28" ? 2 : 0) + 1; })) p.data = *d; return p;
}
const char* const kDataFolderNote =
    "Put your own copy of Killzone 2 in this folder, in folders of any name:\r\n"
    "\r\n"
    "  1. The game: the disc copied to your PC, the folder that holds PS3_GAME (BCES00081 from Europe, BCUS98116 from the USA or BCAS20066 from Asia).\r\n"
    "     A decrypted .iso of the disc works too. Leave it as it is, K2XPC reads the game from it.\r\n"
    "  2. Update 1.29, extracted (a folder with PARAM.SFO and USRDIR), with its EBOOT decrypted and saved as USRDIR\\EBOOT.elf.\r\n"
    "     K2XPC does not decrypt anything.\r\n"
    "  3. Update 1.28's data, extracted (a folder with PARAM.SFO and USRDIR holding added_data_ps3.psarc and patch_data_ps3).\r\n"
    "     If 1.28 and 1.29 are already in one folder, as a PS3 leaves them, that one folder is enough.\r\n"
    "\r\n"
    "For example:\r\n"
    "  UPDATE AND GAME DATA HERE\\Killzone 2\\PS3_GAME\r\n"
    "  UPDATE AND GAME DATA HERE\\Update 1.29\\USRDIR\\EBOOT.elf\r\n"
    "  UPDATE AND GAME DATA HERE\\Update 1.28\\USRDIR\\added_data_ps3.psarc\r\n"
    "\r\n"
    "Optional: the map packs (DLC), dlc_1_data_ps3.psarc, dlc_2_data_ps3.psarc and dlc_3_data_ps3.psarc, decrypted, in any folder in here.\r\n"
    "They are the same for every region. Everything else works without them. Their maps appear in Skirmish's map list.\r\n"
    "\r\n"
    "Then press SCAN AGAIN in K2XPC (or start it again). K2XPC only reads these files: it never changes them.\r\n";
void make_data_folder(const fs::path& f) {
    std::error_code ec; fs::create_directories(f, ec); const fs::path note = f / "READ ME - WHAT GOES HERE.txt";
    if (!fs::exists(note, ec)) std::ofstream(note, std::ios::binary) << kDataFolderNote;
}

// ---- what the launcher knows about the copy
enum class Status { checking, combining, no_folder, no_game, iso_problem, other_disc, bad_archive, no_update, no_update_data, no_eboot, encrypted, not_elf, other_copy, needs_build, needs_shaders, building, build_failed, ready };
struct Info {
    bool from_data_folder = false; // found in UPDATE AND GAME DATA HERE (else in the folders k2xpc.cfg names, from before)
    Status status = Status::checking; fs::path folder, iso, ps3_game, update, eboot, data, combined; Sfo sfo, update_sfo; std::string detail; bool have_update = false; Dlc dlc; std::string note; // have_update: 1.29 is there, by its EBOOT or by its papers; note: what is odd about it, though it works. folder: the disc's (holding PS3_GAME); iso: the file it was opened from, if it is one; update: update 1.29's; data: 1.28's, when the update lacks it; combined: both together, what the game runs
};
std::mutex info_lock; Info info; std::atomic<int> check_serial{ 0 };
std::unique_ptr<GameBuild> build; std::thread build_thread; ULONGLONG build_started = 0;
fs::path root, config_file, data_folder; // data_folder: where the launcher looks, root / kDataFolderName unless the player chose another (k2xpc.cfg: scan_folder)
fs::path chosen_scan; // k2xpc.cfg: scan_folder; empty: the default one
fs::path default_data_folder() { return root / kDataFolderName; }

// ONLINE: the server for online play, for net.cpp (docs/ONLINE.md). The entries are in userdata/online.cfg, next to a copy of the server's certificate; whether it is on is in k2xpc.cfg.
// The player chooses the server: another address, or one that K2XPC runs on this PC (local_server.h; offered only when it is installed). It is never started unless that was chosen here. Each has a file of its own, so that changing between them loses nothing.
bool online_on = false; NetSettings online; std::string online_problem;
bool can_host = false, server_here = false; std::string server_choice; // k2xpc.cfg: online_server host or address; empty: not chosen yet
fs::path user_folder(int player = launcher_player) { return player == 2 ? root / "userdata/player2" : root / "userdata"; }
fs::path online_file(int player = launcher_player) { return user_folder(player) / (server_here ? "online_here.cfg" : "online.cfg"); }
void online_load() { // the second player's settings are the first one's with another name (online_prepare writes them)
    online = {}; const bool is = there(online_file(1)); online_problem = is ? net_settings_read(online_file(1), online) : can_host && server_choice.empty() ? "Choose a server first (SERVER)." : "No server is set.";
    if (server_here) { // nothing to choose but the name; until there is one, that of the other server's settings
        if (NetSettings o; !is && there(root / "userdata/online.cfg")) { net_settings_read(root / "userdata/online.cfg", o); if (o.rpcn.host.empty()) online.name = o.name; }
        online.server = 0x7F000001; online.rpcn = {}; if (!online.unread) online_problem.clear();
    } else if (online_problem.empty() && online.ca.empty()) online_problem = "The server's certificate is not chosen.";
    if (launcher_player == 2) { if (!online.rpcn.host.empty()) online_problem = "The second player cannot use the first one's account."; online.name = online.name.substr(0, 14) + "-2"; }
}
// Before the game starts: the file it reads, written when it does not say this already. Empty: done
std::string online_prepare() {
    if (server_here) { online.ca_file = local_server_certificate(root); if (std::string w = net_root_read(online.ca_file, online.ca); !w.empty()) return w; } else if (launcher_player == 1) return {};
    NetSettings f; if (there(online_file()) && net_settings_read(online_file(), f).empty() && f.server == online.server && f.name == online.name && f.ca_file == online.ca_file && f.key_file == online.key_file && f.rpcn.host.empty()) return {};
    return net_settings_write(online_file(), online) ? "" : "The online settings cannot be saved in K2XPC's userdata folder.";
}
// An address set up before there was a choice stays what it is, this PC's included: nothing turns into hosting by itself
void choose_server() { can_host = local_server_installed(root); if (server_choice.empty() && (!can_host || there(root / "userdata/online.cfg"))) server_choice = "address"; server_here = can_host && server_choice == "host"; }
LaunchChoice ready_choice() { LaunchChoice c{ true, info.eboot, user_folder(), info.folder }; std::copy(std::begin(info.dlc.file), std::end(info.dlc.file), c.dlc); if (online_on) c.online = online_file(); return c; } // with info_lock held
// The note goes only into K2XPC's own folder: a folder the player chose is theirs, and K2XPC only reads it.
void ensure_data_folder() { if (data_folder == default_data_folder()) make_data_folder(data_folder); }

// Folders chosen with launchers before the data folder (k2xpc.cfg): used when the data folder holds no game, so that an existing install keeps working.
fs::path chosen_game;   // game_folder
bool look_up = true;    // update_check 0 in k2xpc.cfg: the launcher does not ask GitHub for a newer version
fs::path load_folder() { std::ifstream f(config_file); std::string k, v; fs::path game; while (f >> k && std::getline(f >> std::ws, v)) { if (k == "game_folder") chosen_game = game = fs::u8path(v); else if (k == "update_folder") chosen_update = fs::u8path(v); else if (k == "data_folder") chosen_data = fs::u8path(v); else if (k == "scan_folder") chosen_scan = fs::u8path(v); else if (k == "online_server") server_choice = v; else if (k == "update_check") look_up = v != "0"; else if (k == "online") online_on = v == "1"; else if (k == "build_threads") build_threads = std::min((unsigned)atoi(v.c_str()), game_build_threads()); } data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan; return game; }
void save_folder(const fs::path& p = chosen_game) {
    std::ofstream f(config_file, std::ios::trunc); auto put = [&](const char* k, const fs::path& v) { const auto u = v.u8string(); if (!u.empty()) f << k << " " << std::string(reinterpret_cast<const char*>(u.data()), u.size()) << "\n"; };
    put("game_folder", p); put("update_folder", chosen_update); put("data_folder", chosen_data); put("scan_folder", chosen_scan); if (build_threads) f << "build_threads " << build_threads << "\n"; if (!look_up) f << "update_check 0\n"; if (online_on) f << "online 1\n"; if (can_host && !server_choice.empty()) f << "online_server " << server_choice << "\n";
}

void check() {
    const int serial = ++check_serial; { std::lock_guard g(info_lock); info = {}; info.status = Status::checking; }
    std::thread([serial] { try {
        Info r; ensure_data_folder(); const Found f = find_in(data_folder); std::vector<fs::path> folders;
        if (!f.disc.empty()) { r.folder = f.disc; r.ps3_game = f.disc / "PS3_GAME"; r.sfo = f.sfo; folders = f.updates; r.from_data_folder = true; }
        else if (!chosen_game.empty() && !find_ps3_game(chosen_game).empty()) { r.ps3_game = find_ps3_game(chosen_game); r.folder = r.ps3_game.parent_path(); read_sfo(r.ps3_game / "PARAM.SFO", r.sfo); folders = updates_near(r.folder); }
        if (r.ps3_game.empty() || (r.from_data_folder && !game_version(r.sfo.title_id))) if (const Iso i = find_iso(f.isos); !i.file.empty() && (r.ps3_game.empty() || (i.problem.empty() && game_version(i.sfo.title_id)))) {
            std::string why = i.problem; fs::path at; if (why.empty()) if (at = iso_open(i.file, why); at.empty()) why = "Windows could not open \"" + utf8(i.file.filename()) + "\" (" + why + "). Unpack it into a folder in the DATA FOLDER, then SCAN AGAIN.";
            r.iso = i.file; folders = f.updates; if (at.empty()) { r.status = Status::iso_problem; r.detail = why; kz_log("launcher: %s", why.c_str()); if (game_version(i.sfo.title_id)) r.sfo = i.sfo; } else { r.folder = at; r.ps3_game = at / "PS3_GAME"; r.sfo = i.sfo; r.from_data_folder = true; } }
        if (r.iso.empty() || r.ps3_game.empty()) iso_close(); // not needed, or not any more
        find_dlc(data_folder, 4, r.dlc); if (!r.from_data_folder && !r.folder.empty()) find_dlc(r.folder.parent_path(), 2, r.dlc); // beside a game chosen with an earlier launcher too, as with its updates
        for (int n = 1; n <= 9; n++) if (!r.dlc.file[n].empty() || !r.dlc.locked[n].empty() || r.dlc.odd[n]) kz_log("launcher: map pack %d: %s", n, !r.dlc.file[n].empty() ? utf8(r.dlc.file[n]).c_str() : !r.dlc.locked[n].empty() ? ("still encrypted, not used: " + utf8(r.dlc.locked[n])).c_str() : "damaged, not used");
        const GameVersion* gv = game_version(r.sfo.title_id); std::vector<fs::path> fit = folders; // a disc whose data was not compared with the European one's: only updates of its own, or without papers
        if (!gv || !gv->alike) std::erase_if(fit, [&](const fs::path& x) { Sfo s; read_sfo(x / "PARAM.SFO", s); return !s.title_id.empty() && s.title_id != r.sfo.title_id; });
        const Picked p = pick(fit, r.sfo.title_id); const Update& u = p.update;
        r.update = u.folder; r.update_sfo = u.sfo; r.have_update = p.found && (u.eboot == EbootState::ok || u.sfo.app_ver == kGameRequired.app_ver); if (p.found && p.data.folder != u.folder) r.data = p.data.folder;
        for (const fs::path& x : folders) { Sfo s; read_sfo(x / "PARAM.SFO", s); kz_log("launcher: update folder %s: %s %s%s", utf8(x).c_str(), s.title_id.empty() ? "no PARAM.SFO" : s.title_id.c_str(), s.app_ver.c_str(), x == u.folder ? u.eboot == EbootState::ok ? ", its EBOOT is 1.29's" : u.eboot == EbootState::encrypted ? ", its EBOOT is encrypted" : u.eboot == EbootState::missing ? ", no EBOOT" : ", its EBOOT is another one" : ""); }
        const bool papers = u.sfo.title_id == r.sfo.title_id && u.sfo.app_ver == kGameRequired.app_ver; const std::string called = u.sfo.title_id.empty() ? "has no PARAM.SFO" : "says it is version " + (u.sfo.app_ver.empty() ? std::string("?") : u.sfo.app_ver) + (u.sfo.title_id != r.sfo.title_id ? " of " + u.sfo.title_id : ""), name = "\"" + utf8(u.folder.filename()) + "\"";
        if (r.status == Status::iso_problem) {} // said already
        else if (r.ps3_game.empty() || r.sfo.title_id.empty()) r.status = Status::no_game;
        else if (!gv && u.eboot != EbootState::ok) { r.status = Status::other_disc; r.detail = u.eboot == EbootState::other_copy ? "other" : ""; } // a disc K2XPC does not know: its update's EBOOT tells whether it is the same game
        else if (std::string why = archive_problem(r.ps3_game / "USRDIR/data_ps3.psarc"); !why.empty()) { r.status = Status::bad_archive; r.detail = why + (why.ends_with('.') ? " Then SCAN AGAIN." : ""); kz_log("launcher: %s: %s", utf8(r.folder).c_str(), why.c_str()); }
        else if (!p.found) r.status = Status::no_update;
        else if (u.eboot != EbootState::ok && !r.have_update) { r.status = Status::no_update; r.detail = name + " " + called + ", and " + (u.eboot == EbootState::missing ? "it has no EBOOT" : u.eboot == EbootState::encrypted ? "its EBOOT is still encrypted" : "its EBOOT is not update 1.29's"); }
        else if (u.eboot == EbootState::missing) r.status = Status::no_eboot;
        else if (u.eboot == EbootState::encrypted) r.status = Status::encrypted;
        else if (u.eboot == EbootState::other_copy) r.status = Status::other_copy;
        else if (u.eboot != EbootState::ok) r.status = Status::not_elf;
        else if (p.data.folder.empty()) r.status = Status::no_update_data;
        else {
            if (!papers) r.note = name + " " + called + ", but its EBOOT is update 1.29's, so K2XPC uses it.";
            r.eboot = u.elf; bool ok = true; // the update's EBOOT is the game; the disc keeps the data the update patches
            if (!r.data.empty() || !papers || _wcsicmp(u.elf.filename().c_str(), L"EBOOT.elf")) { // 1.28's data from another folder, other papers or another name: put together as the game wants it
                { std::lock_guard g(info_lock); if (serial == check_serial) { info = r; info.status = Status::combining; } }
                r.combined = root / "userdata/update" / r.sfo.title_id; const ULONGLONG t0 = GetTickCount64(); ok = combine(u.folder, u.elf, p.data.folder, r.combined, papers ? "" : update_sfo_for(r.sfo.title_id), r.detail); kz_log("launcher: combined in %.1f s%s%s", (GetTickCount64() - t0) / 1000.0, ok ? "" : ": ", ok ? "" : r.detail.c_str()); if (!ok) r.status = Status::no_update_data; r.eboot = r.combined / "USRDIR/EBOOT.elf"; }
            if (ok) r.status = !game_build_current(root, r.eboot, root / "game") ? Status::needs_build : game_shaders_ready(root / "game", root / "userdata/gpu", packs_id(r.dlc.file)) ? Status::ready : Status::needs_shaders;
        }
        std::lock_guard g(info_lock); if (serial == check_serial) info = r;
    } catch (const std::exception& e) { kz_log("launcher: looking through %ls failed: %s", data_folder.c_str(), e.what()); Info r; r.status = Status::no_game; std::lock_guard g(info_lock); if (serial == check_serial) info = r; } }).detach();
}

// CHOOSE FOLDER: another folder to look in for the game and the updates, kept in k2xpc.cfg. Choosing K2XPC's own folder goes back to it.
bool pick_data_folder(HWND owner) {
    IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return false;
    DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST); d->SetTitle(L"Choose the folder with the game, update 1.29 and update 1.28's data");
    IShellItem* start = nullptr; std::error_code ec; if (fs::is_directory(data_folder, ec) && SUCCEEDED(SHCreateItemFromParsingName(data_folder.c_str(), nullptr, IID_PPV_ARGS(&start)))) { d->SetFolder(start); start->Release(); }
    bool ok = false; IShellItem* r = nullptr; wchar_t* p = nullptr;
    if (SUCCEEDED(d->Show(owner)) && SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
        const fs::path f = fs::path(p).lexically_normal(); chosen_scan = fs::equivalent(f, default_data_folder(), ec) ? fs::path() : f; data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan; save_folder(); ok = true; }
    if (p) CoTaskMemFree(p); if (r) r->Release(); d->Release(); return ok;
}

// The certificate comes as a file of the server's (docs/ONLINE.md, "The certificate"). It is checked and copied, so that the settings do not depend on where it was.
bool pick_certificate(HWND owner) { // true: another one
    bool ok = false; IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return false;
    const COMDLG_FILTERSPEC kinds[] = { { L"Certificates", L"*.pem;*.der;*.crt;*.cer" }, { L"All files", L"*.*" } }; d->SetFileTypes(2, kinds); d->SetTitle(L"Choose the server's root certificate"); IShellItem* r = nullptr; wchar_t* p = nullptr;
    if (SUCCEEDED(d->Show(owner)) && SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
        std::string der, wrong = net_root_read(p, der); const fs::path to = root / "userdata/online_root.der";
        if (wrong.empty()) { std::error_code ec; fs::create_directories(to.parent_path(), ec); std::ofstream f(to, std::ios::binary | std::ios::trunc); f << der; if (!f.flush()) wrong = "The certificate cannot be saved in K2XPC's userdata folder."; }
        if (wrong.empty()) { online.ca_file = to; online.ca = der; ok = true; } else MessageBoxW(owner, wide(wrong).c_str(), L"K2XPC - Online", MB_OK | MB_ICONWARNING); }
    if (p) CoTaskMemFree(p); if (r) r->Release(); d->Release(); return ok;
}
static std::string narrow(const std::wstring& t) { std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), s.data(), (int)s.size(), nullptr, nullptr); return s; }
// SIGN-IN: the account of the RPCN server is tried at once, away from the window; what comes out is told and, when it is good, kept (tell_sign_in)
std::thread sign_thread; std::atomic<int> sign_state{ 0 }; RpcnAccount sign_account; std::string sign_wrong; // 1: under way, 2: over
void start_sign_in() { sign_state = 1; sign_thread = std::thread([] { std::string ticket; sign_wrong = rpcn_ticket(sign_account, "EP9000-BCES00081_00", "", ticket); sign_state = 2; }); }
bool sign_in(HWND w) { // true: the sign-in was removed
    if (sign_state) return false; RpcnAccount a = online.rpcn; std::wstring t = wide(a.host); auto say = [&](const std::string& s) { MessageBoxW(w, wide(s).c_str(), L"K2XPC - Online", MB_OK | MB_ICONWARNING); };
    auto next = [&](const wchar_t* prompt, size_t limit, bool secret = false) { return dialog_text(prompt, t, limit, w, secret) == TextResult::ok; }; auto plain = [&] { std::string s; for (wchar_t c : t) if (c > 32) s += c < 127 ? (char)c : '?'; return s; };
    if (!next(L"RPCN server (its name; empty: no sign-in, for a server of your own)", 128)) return false; const std::string host = plain(); if (host.empty()) { const bool was = !a.host.empty(); online.rpcn = {}; return was; }
    if (host != a.host) a.pin.clear(); a.host = host; // the same server must show the same certificate
    for (t = wide(a.user);;) { if (!next(L"Name of your account there", 16)) return false; a.user = plain(); if (const std::string wrong = net_name_problem(a.user); wrong.empty()) break; else say(wrong); }
    for (t.clear();;) { if (!next(L"Password of your account there", 128, true)) return false; if (!t.empty()) break; say("The password is missing."); } std::string password = narrow(t); SecureZeroMemory(t.data(), t.size() * 2);
    t = wide(a.token); if (!next(L"Token from the server's mail (empty if it sent none)", 64)) return false; a.token = plain();
    a.secret = rpcn_secret(password); SecureZeroMemory(password.data(), password.size()); a.seen.clear(); sign_account = a; start_sign_in(); return false;
}
bool keep_sign_in() { online_load(); if (online.unread) return false; online.rpcn = sign_account; online.name = sign_account.user; return net_settings_write(online_file(), online); }
bool tell_sign_in(HWND w) { // true: something has changed
    if (sign_state != 2) return false; sign_thread.join(); sign_state = 0; const RpcnAccount& a = sign_account;
    if (!sign_wrong.empty() && !a.pin.empty() && !a.seen.empty() && a.seen != a.pin) { // nothing of the account was sent yet
        const std::string q = "The sign-in server \"" + a.host + "\" shows another certificate than before. Somebody may be posing as it to get your account.\n\nBefore: " + a.pin.substr(0, 32) + "\nNow: " + a.seen.substr(0, 32) + "\n\nContinue only if its owner has announced a new certificate. Sign in with the new one?";
        if (MessageBoxW(w, wide(q).c_str(), L"K2XPC - Online", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES) { sign_account.pin = a.seen; start_sign_in(); } return true; }
    if (!sign_wrong.empty()) { MessageBoxW(w, wide(sign_wrong).c_str(), L"K2XPC - Online", MB_OK | MB_ICONWARNING); return true; }
    if (!keep_sign_in()) MessageBoxW(w, L"The online settings cannot be saved in K2XPC's userdata folder.", L"K2XPC - Online", MB_OK | MB_ICONERROR); online_load(); return true;
}
// Asks until the entry is right or the player cancels
bool ask(HWND owner, const wchar_t* prompt, std::string& value, size_t limit, std::string (*problem)(const std::string&)) {
    for (std::wstring t = wide(value);;) {
        if (dialog_text(prompt, t, limit, owner) != TextResult::ok) return false;
        t.erase(0, t.find_first_not_of(L" \t")); t.erase(t.find_last_not_of(L" \t") + 1); std::string s; for (wchar_t c : t) s += c < 128 ? (char)c : '?'; // both kinds of entry are plain ASCII: anything else is told as wrong
        if (const std::string w = problem(s); w.empty()) { value = s; return true; } else MessageBoxW(owner, wide(w).c_str(), L"K2XPC - Online", MB_OK | MB_ICONWARNING); }
}

// ---- the page
constexpr float W = 1280, H = 720;
struct Button { std::wstring label; std::function<void()> act; D2D1_RECT_F r{}; bool top = false, ps3 = false; }; // top: UPDATE, beside the clock, and left of it SET UP PS3 CONTROLLER

// UPDATE (updater.h). The launcher looks up the newest release when it opens and when CHECK FOR UPDATES is pressed; downloading and installing it is the player's decision.
Updater updater; std::thread update_thread;
// SET UP PS3 CONTROLLER: there while one is plugged in that Windows cannot read yet (ps3pad.cpp). Looked for every two seconds, away from the window.
std::atomic<int> ps3_left{ 0 }, ps3_result{ -1 }; std::atomic<bool> ps3_busy{ false }, ps3_watch{ false }; std::thread ps3_thread, ps3_setup_thread;
void ps3_look() { ps3_watch = true; ps3_thread = std::thread([] { while (ps3_watch) { const char* e = getenv("KZ_PS3_WAITING"); /* tests */ if (!ps3_busy) ps3_left = e ? atoi(e) : ps3_waiting(); for (int i = 0; i < 20 && ps3_watch; i++) Sleep(100); } }); }
void ps3_start_setup(HWND w) {
    if (ps3_busy || MessageBoxW(w, L"Windows cannot read a PS3 controller by itself. K2XPC can set it up with WinUSB, a driver that is already part of Windows. Nothing is downloaded.\n\nWindows will ask for administrator rights once.\n\n"
        L"- Use the controller with its USB cable. Bluetooth does not work.\n- The setup counts for this USB port. In another port, do it again.\n- Other programs cannot use the controller after this. To undo it, open Device Manager, uninstall \"PLAYSTATION(R)3 Controller\" and plug it in again.\n\nSet it up now?", L"K2XPC - PS3 controller", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return;
    ps3_busy = true; if (ps3_setup_thread.joinable()) ps3_setup_thread.join();
    ps3_setup_thread = std::thread([] { // the same program as administrator, for this and nothing else
        wchar_t exe[1024] = L""; GetModuleFileNameW(nullptr, exe, 1024); SHELLEXECUTEINFOW x{ sizeof x }; x.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC; x.lpVerb = L"runas"; x.lpFile = exe; x.lpParameters = L"--ps3-setup"; x.nShow = SW_HIDE; DWORD r = PS3_FAILED;
        if (!ShellExecuteExW(&x) || !x.hProcess) r = GetLastError() == ERROR_CANCELLED ? (DWORD)-1 : PS3_FAILED; else { WaitForSingleObject(x.hProcess, INFINITE); GetExitCodeProcess(x.hProcess, &r); CloseHandle(x.hProcess); }
        kz_log("PS3 controller: setup ended with %d (userdata/ps3_controller.log)", (int)r); ps3_left = ps3_waiting(); ps3_result = (int)r; ps3_busy = false; });
}
void ps3_tell(HWND w) { // what came of it, once
    const int r = ps3_result.exchange(-1); if (r < 0) return;
    if (r == PS3_READY) MessageBoxW(w, L"The PS3 controller is ready. It works in the game; the launcher itself takes keyboard, mouse and Xbox controllers.", L"K2XPC - PS3 controller", MB_OK | MB_ICONINFORMATION);
    else if (r == PS3_REPLUG) MessageBoxW(w, L"Almost done: unplug the PS3 controller and plug it in again, in the same USB port.", L"K2XPC - PS3 controller", MB_OK | MB_ICONINFORMATION);
    else if (r == PS3_NONE) MessageBoxW(w, L"No PS3 controller was found. Plug it in with its USB cable and try again.", L"K2XPC - PS3 controller", MB_OK | MB_ICONWARNING);
    else MessageBoxW(w, L"The PS3 controller could not be set up. userdata\\ps3_controller.log says why.", L"K2XPC - PS3 controller", MB_OK | MB_ICONERROR);
}
constexpr bool kFork = true; // K2XPC-MP: the releases the updater looks for are the original's, without online play, so this version neither looks for them nor offers them
void look_for_update(bool asked = false) { if (kFork) return; if (const char* e = getenv("KZ_NO_UPDATE"); !asked && ((e && *e == '1') || !look_up)) return; updater.state = UpdateState::checking; if (update_thread.joinable()) update_thread.join(); update_thread = std::thread([] { updater.look(root); }); }
void start_update() { if (updater.busy()) return; if (update_thread.joinable()) update_thread.join(); updater.state = UpdateState::downloading; update_thread = std::thread([] { updater.install(root); }); }

struct Ui {
    HWND hwnd = nullptr; Com<ID2D1Factory> d2d; Com<ID2D1RenderTarget> rt; Com<ID2D1HwndRenderTarget> hrt; Com<IWICBitmap> offscreen; Com<IDWriteFactory> dw; Com<IWICImagingFactory> wic; // offscreen: KZ_LAUNCHER_SHOTS, for tests
    Com<IDWriteTextFormat> f_brand, f_sub, f_title, f_label, f_value, f_button, f_small, f_clock;
    Com<ID2D1Bitmap> icon, pic; fs::path art_from;
    std::vector<Button> buttons; int focus = 0; float scale = 1, ox = 0, oy = 0; double t0 = 0; bool quit = false, updated = false, asked = false; LaunchChoice choice; bool online_page = false; // ONLINE was pressed: its entries stand where the game's do
    // What costs is drawn once and kept: the field, and the page with its texts, on layers of the window's size. A frame is then the field, the ribbons (one small picture), the chosen button's light and
    // the page. The page is drawn again when what it says changes (page_key), and once a second. Before (1.0.4) everything was drawn at every refresh of the monitor: 24 shapes and each text four times (GitHub issues 51 and 53).
    Com<ID2D1BitmapRenderTarget> field, page_layer; Com<ID2D1Bitmap> ribbon_picture; std::wstring drawn_key; double drawn_at = -9, painted = -9; bool active = true, shown = true;
    float ends = 536; double cost = 0, cost_ribbons = 0, cost_wait = 0; int cost_n = 0, page_n = 0; // KZ_LAUNCHER_COST
    static double now() { static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return (double)q.QuadPart; }(); LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart / f; }
    void drop_layers() { field = {}; page_layer = {}; ribbon_picture = {}; drawn_key.clear(); }
    WORD pad_last = 0; float stick_last = 0; double pad_look[4]{}; std::wstring own_version = wide(updater_own_version());

    void font(Com<IDWriteTextFormat>& f, const wchar_t* family, float size, DWRITE_FONT_WEIGHT w, DWRITE_TEXT_ALIGNMENT a = DWRITE_TEXT_ALIGNMENT_LEADING) {
        dw->CreateTextFormat(family, nullptr, w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put()); f->SetTextAlignment(a); f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }
    void init_fonts() {
        font(f_brand, L"Bahnschrift", 36, DWRITE_FONT_WEIGHT_BOLD); font(f_sub, L"Bahnschrift", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_title, L"Bahnschrift", 32, DWRITE_FONT_WEIGHT_SEMI_BOLD); font(f_label, L"Bahnschrift", 14.5f, DWRITE_FONT_WEIGHT_BOLD);
        font(f_value, L"Segoe UI", 17, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_button, L"Bahnschrift", 17.5f, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER); font(f_small, L"Segoe UI", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        font(f_clock, L"Bahnschrift", 26, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    Com<ID2D1Bitmap> image(const fs::path& p) {
        Com<ID2D1Bitmap> out; Com<IWICBitmapDecoder> dec; Com<IWICBitmapFrameDecode> fr; Com<IWICFormatConverter> cv;
        if (FAILED(wic->CreateDecoderFromFilename(p.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, dec.put())) || FAILED(dec->GetFrame(0, fr.put())) || FAILED(wic->CreateFormatConverter(cv.put()))) return out;
        if (FAILED(cv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return out;
        rt->CreateBitmapFromWicBitmap(cv, nullptr, out.put()); return out;
    }
    D2D1_COLOR_F rgb(uint32_t c, float a = 1) { return D2D1::ColorF(((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, a); }
    // Every text stands on its own dark shadow, so that nothing that moves behind it can swallow it
    void text(const std::wstring& s, IDWriteTextFormat* f, D2D1_RECT_F r, uint32_t c, float a = 1) {
        Com<ID2D1SolidColorBrush> b, d; rt->CreateSolidColorBrush(rgb(c, a), b.put()); rt->CreateSolidColorBrush(rgb(0x000000, 0.55f * a), d.put());
        for (const auto [dx, dy] : { std::pair{ 0.f, 1.5f }, std::pair{ 1.2f, 1.2f }, std::pair{ -1.f, .8f } }) rt->DrawText(s.c_str(), (UINT32)s.size(), f, { r.left + dx, r.top + dy, r.right + dx, r.bottom + dy }, d, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        rt->DrawText(s.c_str(), (UINT32)s.size(), f, r, b, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    D2D1_SIZE_F measure(const std::wstring& s, IDWriteTextFormat* f, float width) { Com<IDWriteTextLayout> l; DWRITE_TEXT_METRICS m{}; if (SUCCEEDED(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, width, 1000, l.put()))) l->GetMetrics(&m); return { m.widthIncludingTrailingWhitespace, m.height }; }
    std::wstring fit(const std::wstring& s, IDWriteTextFormat* f, float width) { // one line: a long path loses its middle, its beginning and its end say more
        if (measure(s, f, 5000).width <= width) return s; for (size_t cut = 1; cut + 8 < s.size(); cut++) { const size_t keep = s.size() - cut, head = keep * 2 / 5; const std::wstring t = s.substr(0, head) + L"\x2026" + s.substr(s.size() - (keep - head)); if (measure(t, f, 5000).width <= width) return t; } return s;
    }
    void panel(D2D1_RECT_F r) { fill(r, 0x090B10, 0.88f, 10); Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(rgb(0xFFFFFF, 0.13f), b.put()); rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 10, 10), b, 1); }
    void fill(D2D1_RECT_F r, uint32_t c, float a, float radius = 0) { Com<ID2D1SolidColorBrush> b; rt->CreateSolidColorBrush(rgb(c, a), b.put()); if (radius > 0) rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), b); else rt->FillRectangle(r, b); }
    void line(D2D1_POINT_2F a, D2D1_POINT_2F b, uint32_t c, float al, float w = 1) { Com<ID2D1SolidColorBrush> br; rt->CreateSolidColorBrush(rgb(c, al), br.put()); rt->DrawLine(a, b, br, w); }

    // Ribbons of light: bands between two moving curves with soft edges, in a warm colour that fades at both ends. They are worked out here, column by column, into a picture of a quarter of the page's
    // resolution, which the graphics card stretches (that softens them further): a fraction of a millisecond, whatever the graphics card or its driver. The transparency is in the picture, not in a gradient brush:
    // on a player's PC (issue 25) that of gradients did nothing, and the ribbons were solid orange over the texts.
    void ribbons(double t) {
        struct R { float y, amp, k, speed, phase, thick; uint32_t c; float a; };
        static const R rs[] = { { 462, 58, 0.0035f, 0.06f, 3.1f, 64, 0xC2361E, 0.20f }, { 488, 46, 0.0046f, 0.11f, 0.0f, 38, 0xFF6A2B, 0.26f }, { 520, 34, 0.0061f, -0.08f, 1.7f, 22, 0xFF9A4A, 0.24f }, { 545, 22, 0.0080f, 0.14f, 4.4f, 10, 0xFFD2A0, 0.24f } };
        constexpr int PW = 320, PH = 88; constexpr float TOP = 352, STEP = 4, SOFT = 24; static float px[PH][PW][4]; static uint32_t out[PH][PW]; memset(px, 0, sizeof px); // rows 352 to 704 of the page, premultiplied
        const D2D1_COLOR_F f = rgb(0x120D10); constexpr int FINE = 64; static float cover[PW][FINE + 1]; // how much a ribbon covers, by the column and by how far inside its edge: the same in every frame
        static const bool ready = [] { for (int x = 0; x < PW; x++) for (int k = 0; k <= FINE; k++) cover[x][k] = 1 - powf(1 - 0.8f * (1 - std::abs((x + .5f) * STEP / W * 2 - 1)), 6.f * k / FINE); return true; }(); (void)ready;
        for (const R& r : rs) { const D2D1_COLOR_F q = rgb(r.c); for (int x = 0; x < PW; x++) {
            const float X = (x + .5f) * STEP, top = r.y + r.amp * sinf(r.k * X + (float)(t * r.speed * 6.283) + r.phase) + 10 * sinf(0.013f * X - (float)t * 0.3f + r.phase), bot = top + r.thick * (0.55f + 0.45f * sinf(0.004f * X + (float)t * 0.21f + r.phase * 2));
            const int y0 = std::max(0, (int)((top - SOFT - TOP) / STEP)), y1 = std::min(PH - 1, (int)((bot + SOFT - TOP) / STEP) + 1);
            for (int y = y0; y <= y1; y++) { const float Y = TOP + (y + .5f) * STEP, in = std::min(Y - top, bot - Y), e = std::clamp(1 + in / SOFT, 0.f, 1.f); if (e <= 0) continue; // 1 inside the band, down to 0 at 24 lines outside it
                const float m = r.a * e, a = cover[x][(int)(e * FINE + .5f)], b = 1 - a; float* d = px[y][x];
                d[0] = (f.b + (q.b - f.b) * m) * a + d[0] * b; d[1] = (f.g + (q.g - f.g) * m) * a + d[1] * b; d[2] = (f.r + (q.r - f.r) * m) * a + d[2] * b; d[3] = a + d[3] * b; } } }
        for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) { const float* d = px[y][x]; out[y][x] = (uint32_t)(int)(d[0] * 255 + .5f) | (uint32_t)(int)(d[1] * 255 + .5f) << 8 | (uint32_t)(int)(d[2] * 255 + .5f) << 16 | (uint32_t)(int)(d[3] * 255 + .5f) << 24; }
        if (!ribbon_picture || FAILED(ribbon_picture->CopyFromMemory(nullptr, out, PW * 4))) { ribbon_picture = {}; rt->CreateBitmap(D2D1::SizeU(PW, PH), out, PW * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), ribbon_picture.put()); }
        if (ribbon_picture) rt->DrawBitmap(ribbon_picture, { 0, TOP, W, TOP + PH * STEP }, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    std::wstring status_line(const Info& i, uint32_t& color) {
        color = 0xFFD56A;
        switch (i.status) {
        case Status::checking: return L"Checking\x2026";
        case Status::combining: return L"Putting update 1.29 and 1.28's data together\x2026";
        case Status::no_folder: case Status::no_game: return L"Put the game (a folder or a decrypted .iso), update 1.29 (with its decrypted EBOOT.elf) and update 1.28's data in the DATA FOLDER above, then SCAN AGAIN.";
        case Status::iso_problem: case Status::bad_archive: color = 0xFF9484; return wide(i.detail);
        case Status::other_disc: color = 0xFF9484; return L"This disc is " + wide(i.sfo.title_id) + (i.detail == "other" ? L", and its update holds other game code than K2XPC is made for. Use the European (BCES00081), USA (BCUS98116) or Asian disc (BCAS20066)."
            : L", which K2XPC does not know. It works if the disc's own update 1.29 is the same game code: put that update with its decrypted EBOOT.elf, and update 1.28's data, in the DATA FOLDER, then SCAN AGAIN.");
        case Status::no_update: return !i.detail.empty() ? L"The game is there, but not update 1.29: " + wide(i.detail) + L". Extract update 1.29 again into an empty folder of its own, with its decrypted EBOOT.elf in USRDIR, then SCAN AGAIN." : L"The game is there. Update 1.29 is missing: put it (a folder with USRDIR and its decrypted EBOOT.elf) in the DATA FOLDER, then SCAN AGAIN.";
        case Status::no_eboot: return L"Update 1.29 is there, but its USRDIR\\EBOOT.elf is missing: decrypt its EBOOT.BIN with your own tools and save it as USRDIR\\EBOOT.elf.";
        case Status::no_update_data: color = 0xFF9484; return !i.detail.empty() ? L"Putting 1.29 and 1.28 together failed: " + wide(i.detail) : L"The game and update 1.29 are there. Update 1.28's data is missing: put the extracted 1.28 update" + ([&] { const GameVersion* v = game_version(i.sfo.title_id); return v && v->alike; }() ? L"" : L" of " + wide(i.sfo.title_id)) + L" in the DATA FOLDER, then SCAN AGAIN.";
        case Status::encrypted: color = 0xFF9484; return L"The update's EBOOT is still encrypted. Decrypt it with your own tools and save it as USRDIR\\EBOOT.elf.";
        case Status::not_elf: color = 0xFF9484; return L"EBOOT.elf is not a PS3 executable.";
        case Status::other_copy: color = 0xFF9484; return L"This EBOOT is not the one K2XPC is made for: it needs the decrypted EBOOT of update 1.29 (Europe, USA or Asia).";
        case Status::needs_build: return L"Decrypted and matching \x2713   The game code is built from it on this PC, once.";
        case Status::building: return L"Decrypted and matching \x2713";
        case Status::build_failed: color = 0xFF9484; return L"Decrypted and matching \x2713   Building the game code failed.";
        case Status::needs_shaders: return L"Decrypted and matching \x2713   Game code built \x2713   The shaders are to be prepared again.";
        case Status::ready: color = 0x8FE6A4; return L"Decrypted and matching \x2713   Game code built \x2713   Shaders ready \x2713";
        }
        return {};
    }

    void rebuild_buttons(Status s) {
        if (updater.busy()) { buttons.clear(); if (updater.state == UpdateState::downloading) buttons.push_back({ L"CANCEL", [] { updater.cancel = true; } }); focus = 0; return; } // nothing else while files are being replaced
        if (starting) { buttons.clear(); buttons.push_back({ L"CANCEL", [this] { back(); } }); focus = 0; return; }
        if (online_page && picking) { // SERVER: each choice is explained on the page before it is made
            buttons.clear(); auto pick = [&](const wchar_t* l, const char* c) { buttons.push_back({ l, [this, c] { picking = false; if (server_choice != c) { server_choice = c; if (server_here) local_server_stop(); server_here = server_choice == "host"; server_wrong.clear(); save_folder(); online_load(); } focus = 1; rebuild_buttons(Status::ready); } }); };
            pick(L"ANOTHER ADDRESS", "address"); pick(L"HOST ON THIS PC", "host"); buttons.push_back({ L"BACK", [this] { back(); } }); focus = std::clamp(focus, 0, 2); return; }
        if (online_page) { // the focus stays on its button, wherever that is now; ONLINE PLAY and SIGN-IN change their labels, not their places
            const std::wstring on = focus >= 0 && focus < (int)buttons.size() ? buttons[focus].label : L""; buttons.clear();
            auto entry = [&](const std::wstring& l, std::function<bool()> f) { buttons.push_back({ l, [this, f = std::move(f)] { // f: true when it changed something; only then the file is written
                online_load(); if (online.unread) { MessageBoxW(hwnd, L"The online settings (userdata\\online.cfg) cannot be opened: another program uses them. Try again in a moment.", L"K2XPC - Online", MB_OK | MB_ICONWARNING); return; }
                if (!f()) return; if (!net_settings_write(online_file(), online)) MessageBoxW(hwnd, L"The online settings cannot be saved in K2XPC's userdata folder.", L"K2XPC - Online", MB_OK | MB_ICONERROR); online_load(); rebuild_buttons(Status::ready); } }); };
            buttons.push_back({ online_on ? L"ONLINE PLAY: ON" : L"ONLINE PLAY: OFF", [this] { online_on = !online_on; if (!online_on) local_server_stop(); server_wrong.clear(); save_folder(); rebuild_buttons(Status::ready); } });
            if (can_host) buttons.push_back({ server_here ? L"SERVER: HOST ON THIS PC" : server_choice.empty() ? L"SERVER: NOT CHOSEN" : L"SERVER: ANOTHER ADDRESS", [this] { if (!sign_state) { picking = true; focus = 0; rebuild_buttons(Status::ready); } } });
            if (server_here && online_on) { const bool up = local_server_state() == ServerState::on || local_server_state() == ServerState::starting; buttons.push_back({ up ? L"STOP SERVER" : L"START SERVER", [this, up] { server_wrong.clear(); if (up) local_server_stop(); else local_server_start(root); rebuild_buttons(Status::ready); } }); }
            if (!server_here && !server_choice.empty()) {
                entry(can_host ? L"ADDRESS" : L"SERVER", [this] { std::string v = online.server ? net_ip_text(online.server) : ""; return ask(hwnd, L"The server's address on your network, like 192.168.0.10 (127.0.0.1: this PC)", v, 15, net_server_problem) && net_ip(v, online.server); });
                entry(sign_state ? L"SIGNING IN\x2026" : L"SIGN-IN", [this] { return sign_in(hwnd); }); }
            if (online.rpcn.host.empty()) entry(L"ONLINE NAME", [this] { return ask(hwnd, L"Your name online: 3 to 16 letters, digits, - or _", online.name, 16, net_name_problem); });
            if (!server_here && !server_choice.empty()) entry(L"CERTIFICATE", [this] { return pick_certificate(hwnd); });
            if (second_possible()) buttons.push_back({ L"SECOND PLAYER", [this] { second_player(); } });
            buttons.push_back({ L"BACK", [this] { back(); } });
            for (size_t k = 0; k < buttons.size(); k++) if (buttons[k].label == on) focus = (int)k; focus = std::clamp(focus, 0, (int)buttons.size() - 1); return; }
        const std::wstring keep = focus >= 0 && focus < (int)buttons.size() ? buttons[focus].label : L""; buttons.clear();
        auto add = [&](const std::wstring& l, std::function<void()> f) { buttons.push_back({ l, std::move(f) }); };
        auto threads = [&] { const size_t at = buttons.size(); add(threads_label(), [this, at] { next_threads(); save_folder(); if (at < buttons.size()) buttons[at].label = threads_label(); }); };
        auto bye = [this] { quit = true; }; auto open_data = [] { ensure_data_folder(); ShellExecuteW(nullptr, L"open", data_folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL); };
        auto rescan = [] { check(); }; auto choose = [&] { add(L"CHOOSE FOLDER", [this] { if (pick_data_folder(hwnd)) check(); }); }; auto data_buttons = [&] { add(L"OPEN DATA FOLDER", open_data); choose(); add(L"SCAN AGAIN", rescan); };
        switch (s) {
        case Status::ready: add(L"PLAY", [this] { play(); }); if (!server_wrong.empty()) add(L"PLAY OFFLINE", [this] { start_game(false); }); if (launcher_player == 1) add(L"ONLINE", [this] { open_online(); }); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"SAVES", [] { fs::create_directories(root / "userdata"); ShellExecuteW(nullptr, L"open", (root / "userdata").c_str(), nullptr, nullptr, SW_SHOWNORMAL); }); add(L"REBUILD", [this] { start_build(); }); add(L"CLEAR SHADER CACHE", [this] { game_shaders_clear(root / "game", root / "userdata/gpu"); std::lock_guard g(info_lock); info.status = Status::needs_shaders; }); add(L"QUIT", bye); break;
        case Status::needs_build: add(L"BUILD GAME CODE", [this] { start_build(); }); threads(); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"QUIT", bye); break;
        case Status::needs_shaders: add(L"PREPARE SHADERS", [this] { start_build(true); }); threads(); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"QUIT", bye); break;
        case Status::build_failed: add(L"TRY AGAIN", [this] { start_build(); }); threads(); add(L"OPEN DATA FOLDER", open_data); choose(); add(L"QUIT", bye); break;
        case Status::building: add(L"CANCEL", [] { if (build) build->cancel = true; }); break;
        case Status::checking: case Status::combining: add(L"QUIT", bye); break;
        default: data_buttons(); add(L"QUIT", bye); break;
        }
        if (const UpdateState u = updater.state; s != Status::building) { if (!kFork) { // beside the clock: UPDATE TO .. when there is one, else CHECK FOR UPDATES
            if (u == UpdateState::available || u == UpdateState::failed) buttons.push_back({ u == UpdateState::failed ? L"TRY THE UPDATE AGAIN" : L"UPDATE TO " + wide(updater.version), [] { start_update(); } });
            else buttons.push_back({ u == UpdateState::checking ? L"CHECKING\x2026" : L"CHECK FOR UPDATES", [this] { if (updater.state != UpdateState::checking) { asked = true; look_for_update(true); } } });
            buttons.back().top = true; }
            if (ps3_left > 0) { buttons.push_back({ ps3_busy ? L"SETTING UP\x2026" : L"SET UP PS3 CONTROLLER", [this] { ps3_start_setup(hwnd); } }); buttons.back().top = buttons.back().ps3 = true; } }
        focus = 0; (void)keep;                                       // a new state: its main action first
    }
    // PLAY. With the server on this PC the game waits until it runs (follow); when it does not start, the page says why and offers PLAY OFFLINE.
    bool starting = false, picking = false; std::string server_wrong;
    void play() {
        if (sign_state || (online_on && !online_problem.empty())) { if (launcher_player == 1) open_online(); return; }
        server_wrong.clear(); if (online_on && server_here) { local_server_start(root); starting = true; rebuild_buttons(Status::ready); } else start_game(online_on);
    }
    void start_game(bool with_online) {
        starting = false; if (with_online) if (server_wrong = online_prepare(); !server_wrong.empty()) { rebuild_buttons(Status::ready); return; }
        std::lock_guard g(info_lock); choice = ready_choice(); if (!with_online) choice.online.clear(); quit = true;
    }
    void server_follow() {
        std::string why; const ServerState st = local_server_state(&why); static ServerState shown_as = ServerState::off; if (st != shown_as) { shown_as = st; if (online_page) rebuild_buttons(Status::ready); } // START and STOP SERVER
        if (!starting) return; if (st == ServerState::on) start_game(true);
        else if (st == ServerState::failed || st == ServerState::missing) { starting = false; server_wrong = why.empty() ? "The server on this PC did not start." : why; kz_log("launcher: the server on this PC: %s", server_wrong.c_str()); rebuild_buttons(Status::ready); }
    }
    std::wstring server_words(uint32_t& c) { // the server on this PC, for the player
        std::string why; const ServerState st = local_server_state(&why); c = 0xF4F0EB; if (!server_wrong.empty() || st == ServerState::failed) { c = 0xFF9484; return wide(!server_wrong.empty() ? server_wrong : why.empty() ? "The server on this PC did not start." : why); }
        if (starting || st == ServerState::starting) { c = 0xFFD56A; return L"Starting the server\x2026"; } if (st == ServerState::on) { c = 0x8FE6A4; return L"\x2713  The server is running."; } return L"Not running. PLAY starts it.";
    }
    // SECOND PLAYER: the game once more on this PC, with a name, settings and saves of its own (main.cpp, --player 2)
    bool second_possible() { std::lock_guard g(info_lock); return launcher_player == 1 && online_on && online_problem.empty() && online.rpcn.host.empty() && info.status == Status::ready; } // an account can be signed in once only
    void second_player() {
        wchar_t exe[1024] = L""; GetModuleFileNameW(nullptr, exe, 1024); std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --player 2 --play"; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); second_at = GetTickCount64(); } else MessageBoxW(hwnd, L"The game for the second player could not be started.", L"K2XPC - Online", MB_OK | MB_ICONWARNING);
    }
    ULONGLONG second_at = 0; // when it was pressed: the page says for a while that it is coming
    bool second_coming() { return second_at && GetTickCount64() - second_at < 15000; }
    void open_online() { online_page = true; focus = 0; rebuild_buttons(Status::ready); }
    void back() { // Esc and B: from ONLINE to the main page, from there out
        if (starting) { starting = false; local_server_stop(); rebuild_buttons(Status::ready); return; } // CANCEL while the server starts
        if (picking) { picking = false; focus = 1; rebuild_buttons(Status::ready); return; }
        if (!online_page) { quit = true; return; } online_page = false; Status s; { std::lock_guard g(info_lock); s = info.status; } rebuild_buttons(s); for (size_t k = 0; k < buttons.size(); k++) if (buttons[k].label == L"ONLINE") focus = (int)k; }
    void start_build(bool shaders_only = false) {
        Info i; { std::lock_guard g(info_lock); i = info; } if (i.eboot.empty() || (build && build->stage != BuildStage::done && build->stage != BuildStage::failed && build->stage != BuildStage::cancelled && build->stage != BuildStage::idle)) return;
        if (build_thread.joinable()) build_thread.join();
        build = std::make_unique<GameBuild>(); build->root = root; build->eboot = i.eboot; build->disc = i.folder; build->out = root / "game"; build->gpu = root / "userdata/gpu"; build->shaders_only = shaders_only; build->jobs = build_threads; std::copy(std::begin(i.dlc.file), std::end(i.dlc.file), build->dlc); std::error_code ec; fs::create_directories(build->out, ec);
        build_started = GetTickCount64(); { std::lock_guard g(info_lock); info.status = Status::building; }
        build_thread = std::thread([b = build.get()] {
            const bool ok = game_build_run(*b); std::lock_guard g(info_lock);
            if (ok) info.status = Status::ready; else { info.status = b->stage == BuildStage::cancelled ? (b->shaders_only ? Status::needs_shaders : Status::needs_build) : Status::build_failed; info.detail = b->stage == BuildStage::cancelled ? "" : b->message(); }
        });
    }
    // Every tick, drawn or not (the window may be minimised): new states and their buttons, and the end of an update
    void follow() {
        Status bs; { std::lock_guard g(info_lock); bs = info.status; }
        static Status last = (Status)-1; static UpdateState ulast = UpdateState::idle; static int plast = 0; const int ps = ps3_busy ? -1 : ps3_left > 0; const UpdateState us = updater.state; if (bs != last || us != ulast || ps != plast) { const int at = focus; const bool same = bs == last && !updater.busy() && ulast < UpdateState::downloading; rebuild_buttons(bs); if (same && !online_page && at < (int)buttons.size()) focus = at; last = bs; ulast = us; plast = ps; }
        if (offscreen == nullptr) ps3_tell(hwnd); server_follow();
        static int signing = 0; if (const bool told = tell_sign_in(hwnd); told || signing != sign_state) { signing = sign_state; if (online_page) rebuild_buttons(bs); }
        if (us == UpdateState::done) { updated = true; quit = true; }
    }
    // Everything the page shows that can change: another key, another page
    std::wstring page_key() {
        std::wstring k; auto add = [&](auto v) { k += std::to_wstring((long long)v); k += L' '; }; RECT cr; GetClientRect(hwnd, &cr); SYSTEMTIME st; GetLocalTime(&st);
        add(cr.right); add(cr.bottom); add(st.wMinute); add(focus); add(online_page); add(online_on); add(server_here); add(starting); add(picking); k += wide(server_choice); add(second_coming()); { uint32_t c; if (online_on && server_here) k += server_words(c) + L'|'; } add(online.server); k += wide(online.name + '|' + online.rpcn.host + '|' + online_problem) + L'|'; add(sign_state.load()); add((int)updater.state.load()); add(asked); if (updater.busy()) add((uint64_t)updater.got / 500000); if (build) { add((int)build->stage.load()); add(build->done.load()); add(build->total.load()); }
        for (auto& b : buttons) k += b.label + L'|'; std::lock_guard g(info_lock); add((int)info.status); if (info.status == Status::building) add((GetTickCount64() - build_started) / 1000); k += info.folder.wstring() + L'|' + info.iso.wstring() + L'|' + info.update.wstring() + L'|' + info.data.wstring() + L'|' + data_folder.wstring() + L'|' + wide(info.detail) + wide(info.note); return k;
    }
    bool changed() { return page_key() != drawn_key; }
    Com<ID2D1BitmapRenderTarget> layer() { Com<ID2D1BitmapRenderTarget> l; rt->CreateCompatibleRenderTarget(l.put()); if (l) l->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); return l; }
    // Draws with everything this struct has into a layer instead of the window
    template <class F> void into(Com<ID2D1BitmapRenderTarget>& l, F&& f) { Com<ID2D1RenderTarget> window = std::move(rt); rt = {}; l->QueryInterface(rt.put()); rt->BeginDraw(); rt->SetTransform(D2D1::Matrix3x2F::Identity()); f(); rt->SetTransform(D2D1::Matrix3x2F::Identity()); rt->EndDraw(); rt = std::move(window); }
    void stamp(Com<ID2D1BitmapRenderTarget>& l) { Com<ID2D1Bitmap> b; l->GetBitmap(b.put()); if (!b) return; const D2D1_SIZE_F z = b->GetSize(); rt->DrawBitmap(b, { 0, 0, z.width, z.height }, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); }
    void draw() {
        const double from = now(), t = GetTickCount64() / 1000.0 - t0; Info i; { std::lock_guard g(info_lock); i = info; }
        if (i.ps3_game != art_from) { drop_layers(); art_from = i.ps3_game; icon = {}; pic = {}; if (!i.ps3_game.empty()) { icon = image(i.ps3_game / "ICON0.PNG"); pic = image(i.ps3_game / "PIC1.PNG"); } }
        RECT cr; GetClientRect(hwnd, &cr); const D2D1_SIZE_F sz = rt->GetSize(); scale = std::min(sz.width / W, sz.height / H); ox = (sz.width - W * scale) / 2; oy = (sz.height - H * scale) / 2;
        const D2D1_MATRIX_3X2_F at = D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(ox, oy);
        if (!field) { field = layer(); if (field) into(field, [&] { // the player's background art, very dim, over a dark gradient
            rt->Clear(rgb(0x07080B)); rt->SetTransform(at); D2D1_GRADIENT_STOP st[2] = { { 0, rgb(0x0A0C11) }, { 1, rgb(0x1A0E0F) } }; Com<ID2D1GradientStopCollection> sc; rt->CreateGradientStopCollection(st, 2, sc.put()); Com<ID2D1LinearGradientBrush> b;
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, 0 }, { 0, H }), sc, b.put()); rt->FillRectangle({ 0, 0, W, H }, b);
            if (pic) rt->DrawBitmap(pic, { 0, 0, W, H }, 0.12f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR); }); }
        if (std::wstring key = page_key(); key != drawn_key || !page_layer || now() - drawn_at > 1) { if (!page_layer) page_layer = layer(); for (int again = 0; page_layer && again < 2; again++) { const float before = ends; into(page_layer, [&] { rt->Clear(D2D1::ColorF(0, 0.f)); rt->SetTransform(at); page_texts(i); }); if (ends == before) break; } drawn_key = std::move(key); drawn_at = now(); page_n++; }
        rt->BeginDraw(); rt->SetTransform(D2D1::Matrix3x2F::Identity()); rt->Clear(rgb(0x07080B)); if (field) stamp(field);
        rt->SetTransform(at); { const double r = now(); ribbons(t); cost_ribbons += now() - r; }
        if (focus >= 0 && focus < (int)buttons.size()) { const D2D1_RECT_F& r = buttons[focus].r; fill(r, 0x12151C, 0.94f, 7); fill(r, 0xFF6A2B, 0.42f + 0.10f * (0.5f + 0.5f * sinf((float)t * 3.2f)), 7); } // the chosen button's light moves; its frame and label are on the page
        rt->SetTransform(D2D1::Matrix3x2F::Identity()); if (page_layer) stamp(page_layer);
        const double e = now(); const HRESULT ended = rt->EndDraw(); cost_wait += now() - e;
        if (ended == D2DERR_RECREATE_TARGET) { drop_layers(); icon = {}; pic = {}; art_from.clear(); if (!make_target()) quit = true; }
        painted = now(); cost += painted - from; cost_n++;
    }
    void page_texts(const Info& i) {
        const UpdateState us = updater.state;
        // the brand and the clock
        text(L"K2XPC", f_brand, { 64, 28, 400, 76 }, 0xFFFFFF); text(L"RUNS YOUR OWN COPY ON THIS PC", f_sub, { 66, 76, 600, 98 }, 0xD9D0C7);
        if (!own_version.empty()) { uint32_t vc = 0xD9D0C7; std::wstring v = L"version " + own_version; if (us == UpdateState::newest) { v += L"  \x2713 up to date"; vc = 0x8FE6A4; } else if (us == UpdateState::unknown && asked) { v += L"  \x00B7  GitHub could not be reached"; vc = 0xFFD56A; } if (kFork) v += L"  \x00B7  K2XPC-MP, the version with online play"; text(v, f_sub, { 186, 45, 900, 68 }, vc); }
        SYSTEMTIME st; GetLocalTime(&st); wchar_t clk[16]; swprintf(clk, 16, L"%02d:%02d", st.wHour, st.wMinute); text(clk, f_clock, { W - 200, 44, W - 64, 84 }, 0xFFFFFF);
        line({ 64, 112 }, { W - 64, 112 }, 0xFFFFFF, 0.22f);
        // the game: art and name, from the player's files
        const D2D1_RECT_F art{ 64, 134, 64 + 432, 134 + 238 };
        panel({ art.left - 1, art.top - 1, art.right + 1, i.sfo.title_id.empty() ? 454.f : 482.f });
        if (icon) rt->DrawBitmap(icon, art, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR); else { fill(art, 0x000000, 0.35f, 6); text(L"Your game's art appears here", f_small, { art.left + 20, art.top + 106, art.right, art.bottom }, 0xD0C9C2); }
        const std::wstring title = i.sfo.title.empty() ? L"No game found" : wide(i.sfo.title); text(title, f_title, { art.left + 20, 392, art.right - 10, 440 }, 0xFFFFFF);
        if (!i.sfo.title_id.empty()) text(wide(i.sfo.title_id) + L"   \x00B7   version " + wide(i.have_update ? std::string(kGameRequired.app_ver) : !i.update_sfo.app_ver.empty() ? i.update_sfo.app_ver : i.sfo.app_ver.empty() ? i.sfo.version : i.sfo.app_ver), f_sub, { art.left + 21, 442, art.right - 10, 466 }, 0xE3DAD1);
        // what was found and what is still required, on a panel of its own
        const D2D1_RECT_F box{ 520, 133, W - 64, 536 }; panel({ box.left, box.top, box.right, std::min(ends, box.bottom) }); // as high as its texts need (found by drawing them: when it was another height, draw() has the page drawn once more)
        float y = box.top + 18; const float lx = box.left + 24, vx = lx + 134, rx = box.right - 22;
        auto row = [&](const wchar_t* label, const std::wstring& v, uint32_t c = 0xF4F0EB, bool one_line = false) { const std::wstring t = one_line ? fit(v, f_value, rx - vx) : v; const float h = std::max(measure(t, f_value, rx - vx).height, 22.f); text(label, f_label, { lx, y + 3, vx - 8, y + 24 }, 0xFFB98A); text(t, f_value, { vx, y, rx, y + h + 2 }, c); y += h + 11; };
        auto say = [&](const std::wstring& t, uint32_t c = 0xDDD5CD) { const float h = measure(t, f_small, rx - lx).height; text(t, f_small, { lx, y, rx, y + h + 2 }, c); y += h + 7; };
        if (online_page) {
            if (picking) {
                row(L"SERVER", L"Where do you want to play?"); y += 4;
                row(L"JOIN", L"ANOTHER ADDRESS: a server that somebody else runs, or one on your network. You need its address and its certificate."); y += 4;
                row(L"HOST", L"HOST ON THIS PC: K2XPC runs a server program on this computer. It starts when you press PLAY or START SERVER, and ends when K2XPC closes. Nothing is installed in Windows.");
            } else if (server_choice.empty()) {
                row(L"ONLINE PLAY", online_on ? L"on (experimental)" : L"off"); row(L"SERVER", L"\x2717  not chosen", 0xFFD56A); row(L"ONLINE NAME", wide(online.name)); row(L"STATUS", L"Press SERVER to choose where to play.", 0xFFD56A);
            } else if (server_here) { uint32_t c;
                row(L"ONLINE PLAY", online_on ? L"on (experimental)" : L"off"); row(L"SERVER", L"hosted on this PC by K2XPC"); row(L"ONLINE NAME", wide(online.name));
                if (online_problem.empty() && online_on) { const std::wstring w = server_words(c); row(L"STATUS", w, c); } else row(L"STATUS", !online_problem.empty() ? wide(online_problem) : L"Off: the game plays offline, as always. Press ONLINE PLAY to switch it on.", !online_problem.empty() ? 0xFFD56A : 0xF4F0EB); y += 4;
                say(L"To play: BACK, PLAY, then WARZONE in the game's menu. One player chooses CREATE GAME, the others JOIN GAME.");
                if (online_on) say(second_coming() ? L"The game opens again for the second player\x2026" : L"SECOND PLAYER opens the game a second time on this PC, as " + wide(online.name.substr(0, 14)) + L"-2, with saves of its own.", second_coming() ? 0x8FE6A4 : 0xDDD5CD);
            } else {
            row(L"ONLINE PLAY", online_on ? L"on (experimental)" : L"off"); row(L"SERVER", online.server ? wide(net_ip_text(online.server)) : L"\x2717  not set", online.server ? 0xF4F0EB : 0xFFD56A); row(L"SIGN-IN", sign_state ? L"signing in\x2026" : online.rpcn.host.empty() ? L"none: only for a server of your own" : L"\x2713  " + wide(online.rpcn.host)); row(L"ONLINE NAME", wide(online.name));
            row(L"CERTIFICATE", !online.ca.empty() ? L"\x2713  chosen" : L"\x2717  not chosen", !online.ca.empty() ? 0xF4F0EB : 0xFFD56A);
            row(L"STATUS", !online_problem.empty() ? wide(online_problem) : online_on ? L"Ready. PLAY starts the game with this server; choose WARZONE in its menu." : L"Complete, but off: the game plays offline, as always.", !online_problem.empty() ? 0xFFD56A : online_on ? 0x8FE6A4 : 0xF4F0EB); y += 4;
            say(L"A server on this PC or your local network works without a sign-in. Any other needs an account at an RPCN server, and the consent of the people who run it.");
            say(L"The certificate is a file of that server. For MultiServer3: MultiServer_rootca.pem, in its static\\SSL folder.");
            }
        } else {
        auto where = [&](const fs::path& p) { if (p.empty()) return std::wstring(L"\x2717  not found"); const fs::path r = p.lexically_relative(data_folder); fs::path s = !r.empty() && *r.begin() != L".." ? r : p; if (s == L".") return std::wstring(L"\x2713  right in the DATA FOLDER"); return L"\x2713  " + s.make_preferred().wstring(); };
        const bool have_data = !i.data.empty() || (!i.update.empty() && update_has_data(i.update)), have_update = i.have_update; constexpr uint32_t WHITE = 0xF4F0EB, WARN = 0xFFD56A;
        row(L"DATA FOLDER", fs::path(data_folder).make_preferred().wstring() + (chosen_scan.empty() ? L"" : L"   (chosen)"), WHITE, true);
        const GameVersion* gv = game_version(i.sfo.title_id);
        if (i.status != Status::checking) { row(L"GAME", i.status == Status::iso_problem ? L"\x2717  " + i.iso.filename().wstring() : i.status == Status::bad_archive ? L"\x2717" + where(i.iso.empty() ? i.folder : i.iso).substr(1) : where(i.ps3_game.empty() ? fs::path() : i.iso.empty() ? i.folder : i.iso), i.ps3_game.empty() || i.status == Status::bad_archive ? WARN : WHITE, true); if (i.status != Status::other_disc) { row(L"UPDATE 1.29", where(have_update ? i.update : fs::path()), have_update ? WHITE : WARN, true); row(L"1.28 DATA", have_data ? where(!i.data.empty() ? i.data : i.update) : where({}), have_data ? WHITE : WARN, true); }
            if (i.status != Status::other_disc && (!have_update || !have_data)) row(L"REQUIRED", L"BCES00081, BCUS98116 or BCAS20066 disc, update " + wide(kGameRequired.app_ver) + L" with a decrypted EBOOT, update 1.28's data", WARN); } // once all of it is there, STATUS says so
        if (i.status != Status::checking) { const std::string have = dlc_list(i.dlc, 0), locked = dlc_list(i.dlc, 1), odd = dlc_list(i.dlc, 2); std::wstring t; auto add = [&](const std::string& l, const wchar_t* mark, const wchar_t* tail) { if (!l.empty()) t += (t.empty() ? L"" : L"\n") + std::wstring(mark) + (l.size() > 1 ? L"  map packs " : L"  map pack ") + wide(l) + tail; };
            add(have, L"\x2713", L""); add(locked, L"\x2717", L" still encrypted, not used (K2XPC does not decrypt)"); add(odd, L"\x2717", L" damaged, not used"); row(L"DLC", t.empty() ? L"none (optional)" : t, locked.empty() && odd.empty() ? WHITE : WARN); }
        if (!i.note.empty()) row(L"NOTE", wide(i.note), WHITE);
        if (!gv && !i.eboot.empty()) row(L"NOTE", L"K2XPC was not tested with " + wide(i.sfo.title_id) + L", but its update 1.29 is the same game code. Please report anything that looks wrong.", WARN);
        if (gv && !gv->tested) row(L"NOTE", std::wstring(L"The ") + gv->region + L" version is the same game, but less tested than the European one. Please report anything that looks wrong.", WARN); // the European copy is what K2XPC was played through on
        uint32_t sc; const std::wstring sl = status_line(i, sc); row(L"STATUS", sl, sc);
        if (online_on && online_problem.empty() && server_here) { uint32_t c; const std::wstring w = server_words(c); row(L"ONLINE", L"hosted on this PC, as " + wide(online.name)); row(L"SERVER", w, c); }
        else if (online_on) row(L"ONLINE", !online_problem.empty() ? wide(online_problem) : L"on, server " + wide(net_ip_text(online.server)) + L", as " + wide(online.name), online_problem.empty() ? WHITE : WARN);
        auto bar = [&](float part) { const D2D1_RECT_F b{ lx, y + 3, rx, y + 15 }; fill(b, 0xFFFFFF, 0.16f, 6); if (part > .01f) fill({ b.left, b.top, b.left + (b.right - b.left) * std::min(part, 1.f), b.bottom }, 0xFF7A35, 1, 6); y += 24; };
        // an update, the build while it runs, or its error when it failed
        if (updater.busy() || (us == UpdateState::failed && i.status != Status::building)) {
            const double g = (double)updater.got, n = (double)std::max<uint64_t>(updater.size, 1), f = std::min(g / n, 1.0); wchar_t b[200];
            if (us == UpdateState::failed) say(L"The update was not installed: " + wide(updater.error()) + L". K2XPC still works as it is.", 0xFFB3A6);
            else { bar((float)(us == UpdateState::downloading ? .8 * f : us == UpdateState::checking_file ? .8 : us == UpdateState::unpacking ? .8 + .15 * f : .95 + .05 * f));
                if (us == UpdateState::downloading) swprintf(b, 200, L"Downloading K2XPC %ls from GitHub   %.0f of %.0f MB", wide(updater.version).c_str(), g / 1e6, n / 1e6); else swprintf(b, 200, L"%ls", us == UpdateState::checking_file ? L"Checking the download" : us == UpdateState::unpacking ? L"Unpacking" : L"Installing");
                say(b, 0xFFFFFF); say(L"Your saves, settings and game files stay as they are. K2XPC restarts by itself and shows what changed."); }
        } else if (i.status == Status::building && build) {
            static const wchar_t* names[] = { L"", L"Checking the EBOOT", L"Translating the PPU code", L"Translating the SPU programs", L"Compiling", L"Linking", L"Collecting the shaders from your copy", L"Preparing the shaders", L"Done", L"Failed", L"Cancelled" };
            const BuildStage s = build->stage; const uint32_t d = build->done, n = build->total; const double el = (GetTickCount64() - build_started) / 1000.0;
            bar(s == BuildStage::compile && n ? 0.10f + 0.70f * d / n : s == BuildStage::link ? 0.81f : s == BuildStage::shaders ? 0.84f : s == BuildStage::pipelines ? 0.90f + (n ? 0.10f * d / n : 0) : s == BuildStage::spu ? 0.06f : s == BuildStage::ppu ? 0.03f : 0.01f);
            wchar_t b[160]; swprintf(b, 160, L"%ls%ls   %.0f s", names[(int)s], s == BuildStage::compile ? (L"  " + std::to_wstring(d) + L" of " + std::to_wstring(n) + L" files").c_str() : s == BuildStage::pipelines && n ? (L"  " + std::to_wstring(d) + L" of " + std::to_wstring(n)).c_str() : L"", el);
            say(b, 0xFFFFFF); say(L"This happens once: the game's code and shaders are made from your copy and compiled on this PC.");
        } else if (i.status == Status::build_failed) {
            text(wide(i.detail), f_small, { lx, y, rx, box.bottom - 12 }, 0xFFB3A6); y = box.bottom;
        } else if (i.status == Status::needs_shaders) {
            say(L"The shader cache was cleared, a map pack was added or K2XPC was updated. PREPARE SHADERS makes the shaders from your copy: about ten seconds, then nothing waits for them while you play.");
        } else if (i.status == Status::needs_build) {
            say(L"First launch: about a minute on a fast PC, a few on a slower one. The build downloads nothing, and nothing of the game leaves this PC.");
            if (y < box.bottom - 54) say(L"THREADS: more is faster. Each compiler can use up to 1.5 GB of memory; AUTO uses as many as the free memory allows.");
        }
        }
        ends = y + 8;
        // the actions
        float bx = 64; const float by = 560, bh = 56; float pad = 26, gap = 14, least = 120; // narrower buttons when there are many
        auto wide_as = [&](const Button& b) { return std::max(least, measure(b.label, f_button, 2000).width + 2 * pad); };
        for (int pass = 0; pass < 3; pass++) { float sum = 0; for (auto& b : buttons) if (!b.top) sum += wide_as(b) + gap; if (64 + sum - gap <= W - 64) break; least = pass ? 0 : 90; pad = pass ? 12.f : 18.f; gap = 10; }
        float top_right = W - 164; for (size_t k = 0; k < buttons.size(); k++) {
            Button& b = buttons[k]; if (b.top) { const float bw = measure(b.label, f_button, 2000).width + 44; b.r = { top_right - bw, 38, top_right, 38 + 48 }; top_right -= bw + 12; } else { const float bw = wide_as(b); b.r = { bx, by, bx + bw, by + bh }; bx += bw + gap; }
            const bool on = (int)k == focus, news = b.ps3 || (b.top && (us == UpdateState::available || us == UpdateState::failed));
            if (!on) { fill(b.r, 0x12151C, 0.94f, 7); fill(b.r, news ? 0xFF6A2B : 0xFFFFFF, news ? 0.30f : 0.07f, 7); } // the chosen one's is drawn every frame
            { Com<ID2D1SolidColorBrush> e; rt->CreateSolidColorBrush(on ? rgb(0xFFA36B, 0.95f) : news ? rgb(0xFF8A45, 0.8f) : rgb(0xFFFFFF, 0.26f), e.put()); rt->DrawRoundedRectangle(D2D1::RoundedRect(b.r, 7, 7), e, on ? 2.f : 1.f); }
            text(b.label, f_button, { b.r.left, (b.r.top + b.r.bottom) / 2 - 12, b.r.right, b.r.bottom }, 0xFFFFFF);
        }
        text(starting ? L"ENTER / \x24B6  or  ESC / \x24B7  cancel" : online_page ? L"\x2190 \x2192  choose     ENTER / \x24B6  select     ESC / \x24B7  back" : L"\x2190 \x2192  choose     ENTER / \x24B6  select     ESC / \x24B7  quit", f_small, { 64, H - 58, 640, H - 34 }, 0xD9D0C7);
        { const std::wstring own = L"K2XPC needs your own copy of the game. It ships nothing of it."; text(own, f_small, { W - 64 - measure(own, f_small, 2000).width - 2, H - 58, W - 60, H - 34 }, 0xC4BBB2); }
    }
    bool make_target() {
        drop_layers(); rt = {}; hrt = {};
        if (offscreen) { d2d->CreateWicBitmapRenderTarget(offscreen, D2D1::RenderTargetProperties(), rt.put()); return rt != nullptr; }
        RECT r; GetClientRect(hwnd, &r); const D2D1_SIZE_U px = D2D1::SizeU(std::max<LONG>(1, r.right), std::max<LONG>(1, r.bottom));
        HRESULT h = d2d->CreateHwndRenderTarget(D2D1::RenderTargetProperties(), D2D1::HwndRenderTargetProperties(hwnd, px), hrt.put());
        if (FAILED(h)) { // the graphics driver would not: Direct2D's own software renderer then
            kz_log("launcher: no hardware render target (%08lX), drawing in software", (unsigned long)h);
            h = d2d->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE), D2D1::HwndRenderTargetProperties(hwnd, px), hrt.put());
        }
        if (FAILED(h) || !hrt) { kz_log("launcher: cannot draw its window (%08lX)", (unsigned long)h); return false; }
        const UINT dpi = GetDpiForWindow(hwnd); hrt->SetDpi((float)dpi, (float)dpi); hrt->QueryInterface(rt.put()); return rt != nullptr;
    }
    void save_shot(const fs::path& p) { // the offscreen page as PNG
        Com<IWICStream> st; Com<IWICBitmapEncoder> e; Com<IWICBitmapFrameEncode> fr;
        if (FAILED(wic->CreateStream(st.put())) || FAILED(st->InitializeFromFilename(p.c_str(), GENERIC_WRITE)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, e.put()))) return;
        e->Initialize(st, WICBitmapEncoderNoCache); e->CreateNewFrame(fr.put(), nullptr); fr->Initialize(nullptr); fr->WriteSource(offscreen, nullptr); fr->Commit(); e->Commit();
    }
    std::wstring pressed; // the button the mouse went down on
    void activate() { if (focus >= 0 && focus < (int)buttons.size()) { auto f = buttons[focus].act; f(); } }
    void move(int d) { if (!buttons.empty()) focus = (focus + d + (int)buttons.size()) % (int)buttons.size(); }
    D2D1_POINT_2F page(LPARAM lp) { const float dpi = (float)GetDpiForWindow(hwnd) / 96.f; return { (GET_X_LPARAM(lp) / dpi - ox) / scale, (GET_Y_LPARAM(lp) / dpi - oy) / scale }; }
    int hit(D2D1_POINT_2F p) { for (size_t k = 0; k < buttons.size(); k++) { auto& r = buttons[k].r; if (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom) return (int)k; } return -1; }
    void pad() {
        XINPUT_STATE s; WORD held = 0; float sx = 0; const double now_s = now();
        for (DWORD u = 0; u < 4; u++) if (now_s < pad_look[u]) continue; else if (XInputGetState(u, &s) != ERROR_SUCCESS) pad_look[u] = now_s + 1.5; else { held |= s.Gamepad.wButtons; if (std::abs(s.Gamepad.sThumbLX) > std::abs(sx)) sx = s.Gamepad.sThumbLX; } // asking for a controller that is not there is slow: every 1.5 s
        const WORD down = held & ~pad_last; pad_last = held;
        if (down & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_UP)) move(-1); if (down & (XINPUT_GAMEPAD_DPAD_RIGHT | XINPUT_GAMEPAD_DPAD_DOWN)) move(1);
        const float st = sx > 16000 ? 1.f : sx < -16000 ? -1.f : 0.f; if (st != stick_last && st) move((int)st); stick_last = st;
        if (down & XINPUT_GAMEPAD_A) activate(); if (down & XINPUT_GAMEPAD_B) back();
    }
};
Ui* ui;

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: if (ui) { ui->shown = w != SIZE_MINIMIZED; if (ui->hrt && ui->shown) { ui->hrt->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l))); ui->drop_layers(); } } return 0;
    case WM_PAINT: ValidateRect(h, nullptr); if (ui) ui->drawn_key.clear(); return 0;
    case WM_DPICHANGED: { const RECT* r = (const RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); if (ui && ui->hrt) { ui->hrt->SetDpi((float)HIWORD(w), (float)HIWORD(w)); ui->drop_layers(); } return 0; }
    case WM_MOUSEMOVE: if (ui) { const int k = ui->hit(ui->page(l)); if (k >= 0) ui->focus = k; } return 0;
    case WM_LBUTTONDOWN: if (ui) { const int k = ui->hit(ui->page(l)); ui->pressed = k >= 0 ? ui->buttons[k].label : L""; } return 0;
    case WM_LBUTTONUP: if (ui) { const int k = ui->hit(ui->page(l)); const std::wstring on = std::move(ui->pressed); ui->pressed.clear(); if (k >= 0 && ui->buttons[k].label == on) { ui->focus = k; ui->activate(); } } return 0; // only a click that began on it, not the end of one that closed a dialog
    case WM_KEYDOWN:
        if (!ui) break;
        if (w == VK_LEFT || w == VK_UP || (w == VK_TAB && GetKeyState(VK_SHIFT) < 0)) ui->move(-1); else if (w == VK_RIGHT || w == VK_DOWN || w == VK_TAB) ui->move(1);
        else if (w == VK_RETURN || w == VK_SPACE) ui->activate(); else if (w == VK_ESCAPE) ui->back();
        return 0;
    case WM_CLOSE: if (ui) ui->quit = true; return 0;
    case WM_ACTIVATE: if (ui) ui->active = LOWORD(w) != WA_INACTIVE; if (ui && LOWORD(w) != WA_INACTIVE) { Status st; { std::lock_guard g(info_lock); st = info.status; } // back from Explorer: look at the data folder again
        if (st == Status::no_folder || st == Status::no_game || st == Status::other_disc || st == Status::bad_archive || st == Status::no_update || st == Status::no_update_data || st == Status::no_eboot || st == Status::encrypted || st == Status::other_copy || st == Status::not_elf) check(); } break;
    }
    return DefWindowProcW(h, m, w, l);
}
}

// The new version starts in a process of its own, with the notes beside it
static void restart_updated() {
    const fs::path exe = root / "K2XPC.exe", notes = root / "what changed.txt"; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{}; std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    if (!getenv("KZ_LAUNCHER_SHOTS")) ShellExecuteW(nullptr, L"open", notes.c_str(), nullptr, root.c_str(), SW_SHOWNORMAL);
    SetEnvironmentVariableW(L"KZ_UPDATE_AS", nullptr); kz_log("update: starting the new version"); FILE* x; _wfreopen_s(&x, L"NUL", L"w", stderr); _wfreopen_s(&x, L"NUL", L"w", stdout); // lets go of k2xpc.log, which the new one keeps as the log before
    if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } else MessageBoxW(nullptr, L"The update is installed. Start K2XPC.exe again.", L"K2XPC", MB_OK | MB_ICONINFORMATION);
}
static LaunchChoice run_page(bool checked = false, bool online_first = false, const std::string& server_wrong = "") {
    Ui u; ui = &u; u.online_page = online_first; u.server_wrong = server_wrong; u.t0 = GetTickCount64() / 1000.0;
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, u.d2d.put());
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(u.dw.put()));
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(u.wic.put()));
    u.init_fonts();
    WNDCLASSEXW c{ sizeof c }; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"k2xpc_launcher";
    c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));   /* the arrow */
    c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));        /* K2XPC's (runtime/res/k2xpc.rc) */
    if (!RegisterClassExW(&c)) kz_log("launcher: RegisterClassExW failed (%lu)", GetLastError());
    const UINT dpi = GetDpiForSystem(); RECT work{ 0, 0, 1920, 1080 }; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0); const int ww = work.right - work.left, wh = work.bottom - work.top;
    // The page grows with its window: on a large screen the window takes 72 % of its height, so that the texts are not tiny on 1440 or 2160 lines without Windows' scaling
    const int ph = std::min({ std::max(MulDiv(720, dpi, 96), wh * 72 / 100), wh * 92 / 100, ww * 92 / 100 * 9 / 16 }), pw = ph * 16 / 9; RECT r{ 0, 0, pw, ph }; AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    u.hwnd = CreateWindowExW(0, c.lpszClassName, launcher_player == 2 ? L"K2XPC - second player" : L"K2XPC", WS_OVERLAPPEDWINDOW, work.left + (ww - (r.right - r.left)) / 2, work.top + std::max(0L, (wh - (r.bottom - r.top)) / 2), r.right - r.left, r.bottom - r.top, nullptr, nullptr, c.hInstance, nullptr);
    if (!u.hwnd) kz_log("launcher: CreateWindowExW failed (%lu)", GetLastError());
    // Tests: KZ_LAUNCHER_SHOTS=folder draws off screen (no window shown) and saves the page every 2 s; KZ_LAUNCHER_KEYS="2:right,3:enter" presses keys
    fs::path shots; if (const wchar_t* e = _wgetenv(L"KZ_LAUNCHER_SHOTS")) { shots = e; fs::create_directories(shots); u.wic->CreateBitmap(1280, 720, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, u.offscreen.put()); }
    struct Key { double at; WPARAM vk; }; std::vector<Key> keys;
    if (const char* e = getenv("KZ_LAUNCHER_KEYS")) for (std::string k : [&] { std::vector<std::string> v; std::string x = e; size_t a = 0; for (size_t b; (b = x.find(',', a)) != std::string::npos; a = b + 1) v.push_back(x.substr(a, b - a)); v.push_back(x.substr(a)); return v; }()) {
        const size_t c = k.find(':'); if (c == std::string::npos) continue; const std::string n = k.substr(c + 1);
        keys.push_back({ atof(k.c_str()), (WPARAM)(n == "left" ? VK_LEFT : n == "right" ? VK_RIGHT : n == "enter" ? VK_RETURN : n == "esc" ? VK_ESCAPE : 0) });
    }
    if (!u.make_target()) {
        MessageBoxW(nullptr, L"K2XPC cannot draw its window on this PC (Direct2D). Updating the graphics driver may help; userdata\\k2xpc.log has the details.", L"K2XPC", MB_OK | MB_ICONERROR);
        DestroyWindow(u.hwnd); UnregisterClassW(c.lpszClassName, c.hInstance); ui = nullptr; return {};
    }
    if (shots.empty()) ShowWindow(u.hwnd, SW_SHOWNORMAL);
    double next_shot = 1.0; int shot_n = 0;
    ps3_look(); Updater::tidy(root); look_for_update(); ensure_data_folder(); if (!checked) check(); // checked: the skip-launcher start already looked, and found something to show
    while (!u.quit) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (u.quit || !u.rt) break;
        // In front: 30 frames a second, and at once when something changes. Behind another window: the ribbons stand still, and it is drawn only when it says something new. Minimised: nothing is drawn.
        const bool front = u.active || !shots.empty(); if (front) u.pad(); u.follow(); if (u.shown && (front ? Ui::now() - u.painted > 0.031 || u.changed() : u.changed())) u.draw(); if (u.quit) break;
        if (shots.empty()) MsgWaitForMultipleObjectsEx(0, nullptr, front && u.shown ? 10 : 200, QS_ALLINPUT, MWMO_INPUTAVAILABLE); // sleeps until then or until the mouse, a key or Windows has something
        { const double t = GetTickCount64() / 1000.0 - u.t0; for (auto& k : keys) if (k.vk && t >= k.at) { proc(u.hwnd, WM_KEYDOWN, k.vk, 0); k.vk = 0; } }
        if (!shots.empty()) {
            const double t = GetTickCount64() / 1000.0 - u.t0; Sleep(16);
            if (t >= next_shot) { wchar_t n[32]; swprintf(n, 32, L"launcher_%03d.png", shot_n++); u.save_shot(shots / n); next_shot += 2; }
            if (shot_n > 120) u.quit = true;
        }
    }
    if (getenv("KZ_LAUNCHER_COST")) kz_log("launcher: cost %.3f ms a frame, of it the ribbons %.3f, handing it over and waiting for the monitor %.3f; %d frames, the page %d times", 1000 * u.cost / std::max(u.cost_n, 1), 1000 * u.cost_ribbons / std::max(u.cost_n, 1), 1000 * u.cost_wait / std::max(u.cost_n, 1), u.cost_n, u.page_n);
    if (sign_thread.joinable()) { ShowWindow(u.hwnd, SW_HIDE); sign_thread.join(); if (sign_wrong.empty()) keep_sign_in(); } sign_state = 0; ps3_watch = false; if (ps3_thread.joinable()) ps3_thread.join(); if (ps3_setup_thread.joinable()) ps3_setup_thread.join();
    if (build) build->cancel = true; if (build_thread.joinable()) build_thread.join(); updater.cancel = true; if (update_thread.joinable()) update_thread.join();
    if (u.updated) { u.choice = {}; restart_updated(); }
    DestroyWindow(u.hwnd); UnregisterClassW(c.lpszClassName, c.hInstance); ui = nullptr;
    return u.choice;                                                // u and its COM objects go here, before CoUninitialize
}

LaunchChoice launcher_run(bool direct) {
    root = game_install_root(); config_file = root / "k2xpc.cfg"; load_folder(); choose_server(); online_load(); bool fix_online = false; std::string wrong;
    if (direct) { // the skip-launcher exe: the same checks without a window; when all is ready the game starts at once, else the launcher shows what is missing
        ensure_data_folder(); check();
        for (;;) { { std::lock_guard g(info_lock); if (info.status != Status::checking && info.status != Status::combining) { break; } } Sleep(10); }
        bool ready; { std::lock_guard g(info_lock); ready = info.status == Status::ready && !(fix_online = online_on && !online_problem.empty()); }
        if (ready && online_on && server_here) { local_server_start(root); ServerState st; while ((st = local_server_state(&wrong)) == ServerState::starting || st == ServerState::off) Sleep(20); if (st == ServerState::on) wrong.clear(); else if (wrong.empty()) wrong = "The server on this PC did not start."; }
        if (ready && wrong.empty() && online_on) wrong = online_prepare(); if (ready && wrong.empty()) { std::lock_guard g(info_lock); return ready_choice(); }
        kz_log("launcher: skip-launcher start, but not ready: the launcher shows why");
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    LaunchChoice out = run_page(direct, fix_online && launcher_player == 1, wrong);
    CoUninitialize(); return out;
}
