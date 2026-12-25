// See launcher_online.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "launcher_online.h"
#include "dialogs.h"
#include "game_build.h"
#include "invite.h"
#include "local_server.h"
#include "net_settings.h"
#include "runtime.h"
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <shlobj_core.h>
#include <shobjidl.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <thread>
namespace fs = std::filesystem;
void pad_two_copies(); // input.cpp

static int launcher_player = 1; // whose settings and saves: 1, or 2 for the second player
static fs::path invite_file; // K2XPC.exe <player>.k2invite, also by dropping it there
static bool is_invite(const wchar_t* f) { return !_wcsicmp(fs::path(f).extension().c_str(), L".k2invite"); }
void launcher_args(int& argc, char** argv) {
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--player")) { if (!strcmp(argv[i + 1], "2")) launcher_player = 2; for (int k = i; k + 2 <= argc; k++) argv[k] = argv[k + 2]; argc -= 2; break; }
    if (argc != 2 || launcher_player != 1) return; int n = 0; LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n); // Windows' own words: argv loses letters outside the code page
    if (w && n == 2 && is_invite(w[1])) { std::error_code ec; invite_file = fs::absolute(w[1], ec); argc = 1; argv[1] = nullptr; } if (w) LocalFree(w);
}
fs::path launcher_user_folder() { const fs::path u = game_install_root() / "userdata"; return launcher_player == 2 ? u / "player2" : u; }

namespace {
fs::path root;
std::wstring wide(const std::string& s) { std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
bool there(const fs::path& p) { std::error_code ec; return fs::exists(p, ec); }

// The second player: the built game, the update and the player's files are shared; settings, saves, log and the driver's cache are in userdata/player2, which starts with the first player's settings, in a window.
void second_player_setup() {
    const fs::path from = root / "userdata", to = launcher_user_folder(); std::error_code ec; fs::create_directories(to, ec);
    auto once = [&](const char* name) { std::error_code e; if (!fs::exists(to / name, e)) fs::copy_file(from / name, to / name, e); };
    once("controls.txt");
    if (!fs::exists(to / "port_settings.txt", ec)) {
        std::ifstream in(from / "port_settings.txt"); std::ofstream out(to / "port_settings.txt"); out << "display 0\n"; for (std::string l; std::getline(in, l);) if (l.rfind("display ", 0)) out << l << "\n";
    }
    if (!fs::exists(to / "gpu/driver_cache.bin", ec)) { // the shaders prepared for the first player
        fs::create_directories(to / "gpu", ec); for (fs::directory_iterator i(from / "gpu", ec), end; !ec && i != end; i.increment(ec)) { std::error_code e; if (i->is_regular_file(e)) fs::copy_file(i->path(), to / "gpu" / i->path().filename(), fs::copy_options::overwrite_existing, e); }
    }
}

// ONLINE: the server for online play, for net.cpp (docs/ONLINE.md). The entries are in userdata/online.cfg, next to a copy of the server's certificate; whether it is on is in k2xpc.cfg.
// The player chooses the server: one that somebody else runs (by invitation or by its address), or one that K2XPC runs on this PC (local_server.h; offered only when it is installed). That is never
// started unless it was chosen here. Each has a file of its own, so that changing between them loses nothing.
bool online_on = false; NetSettings cfg; std::string online_problem;
bool can_host = false, server_here = false; std::string server_choice; // k2xpc.cfg: online_server host or address; empty: not chosen yet
fs::path user_folder(int player) { return player == 2 ? root / "userdata/player2" : root / "userdata"; }
fs::path online_file(int player = launcher_player) { return user_folder(player) / (server_here ? "online_here.cfg" : "online.cfg"); }
bool invited() { return !server_here && (!cfg.player_key.empty() || !cfg.kept_key.empty()); }
// The files of the server on this PC (invite.h): who may come in, and where it is reached
std::vector<HostPlayer> players; HostSettings reach; std::string host_wrong;
fs::path players_file() { return root / "server/Horizon/static/players.json"; }
fs::path reach_file() { return root / "server/host.json"; }
bool for_others() { return reach.listen != "127.0.0.1"; }
void host_load() { host_wrong = host_players_read(players_file(), players); if (const std::string w = host_settings_read(reach_file(), reach); host_wrong.empty()) host_wrong = w; }
bool same_name(const std::string& a, const std::string& b) { return !_stricmp(a.c_str(), b.c_str()); }

void online_load() { // the second player's settings are the first one's with another name (online_prepare writes them)
    cfg = {}; const bool is = there(online_file(1)); online_problem = is ? net_settings_read(online_file(1), cfg) : "Nothing is chosen yet.";
    if (server_here) { // nothing to choose but the name; until there is one, that of the other server's settings
        if (NetSettings o; !is && there(root / "userdata/online.cfg")) { net_settings_read(root / "userdata/online.cfg", o); if (o.rpcn.host.empty()) cfg.name = o.name; }
        net_server_set(cfg, "127.0.0.1"); cfg.rpcn = {}; host_load(); cfg.told = for_others() ? reach.address : ""; if (!cfg.unread) online_problem = host_wrong;
        if (launcher_player == 2) { NetSettings own; if (there(online_file())) net_settings_read(online_file(), own); cfg.player_key = own.player_key; cfg.kept_key.clear(); }
    } else if (online_problem.empty() && cfg.ca.empty()) online_problem = "The server's certificate is not chosen.";
    if (launcher_player == 2) { if (!cfg.rpcn.host.empty()) online_problem = "The second player cannot use the first one's account."; if (invited()) online_problem = "An invitation is for one player only."; cfg.name = cfg.name.substr(0, 14) + "-2"; }
}
// Who plays on this PC is in the server's list as well, with a key made here. Empty: done
std::string enter_own_name() {
    if (cfg.player_key.empty()) { cfg.player_key = player_key_make(); cfg.kept_key.clear(); if (cfg.player_key.empty()) return "Windows could not make a key for this player."; if (!net_settings_write(online_file(), cfg)) return "The online settings cannot be saved in K2XPC's userdata folder."; }
    if (!host_wrong.empty()) return host_wrong; const std::string own = player_key_public(cfg.player_key); auto list = players; HostPlayer* me = nullptr;
    for (auto& p : list) if (p.key == own) me = &p; else if (same_name(p.name, cfg.name)) return "\"" + cfg.name + "\" is already in the list of players. Choose another name (YOUR NAME), or remove that player (PLAYERS).";
    if (me && me->name == cfg.name && me->enabled) return {}; if (me) { me->name = cfg.name; me->enabled = true; } else list.push_back({ cfg.name, own });
    const std::string w = host_players_write(players_file(), list); if (w.empty()) players = list; return w;
}
// Before the game starts: the file it reads, written when it does not say this already. Empty: done
std::string online_prepare() {
    if (server_here) { if (std::string w = enter_own_name(); !w.empty()) return w; cfg.ca_file = local_server_certificate(root); if (std::string w = net_root_read(cfg.ca_file, cfg.ca); !w.empty()) return w; } else if (launcher_player == 1) return {};
    NetSettings f; if (there(online_file()) && net_settings_read(online_file(), f).empty() && net_server_text(f) == net_server_text(cfg) && f.name == cfg.name && f.ca_file == cfg.ca_file && f.key_file == cfg.key_file && f.player_key == cfg.player_key && f.told == cfg.told && f.rpcn.host.empty()) return {};
    return net_settings_write(online_file(), cfg) ? "" : "The online settings cannot be saved in K2XPC's userdata folder.";
}
// An address set up before there was a choice stays what it is, this PC's included: nothing turns into hosting by itself
void choose_server() { can_host = local_server_installed(root); if (server_choice.empty() && (!can_host || there(root / "userdata/online.cfg"))) server_choice = "address"; server_here = can_host && server_choice == "host"; }

// The certificate comes as a file of the server's (docs/ONLINE.md, "The certificate"). It is checked and copied, so that the settings do not depend on where it was.
bool pick_certificate(HWND owner) { // true: another one
    bool ok = false; IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return false;
    const COMDLG_FILTERSPEC kinds[] = { { L"Certificates", L"*.pem;*.der;*.crt;*.cer" }, { L"All files", L"*.*" } }; d->SetFileTypes(2, kinds); d->SetTitle(L"Choose the server's root certificate"); IShellItem* r = nullptr; wchar_t* p = nullptr;
    if (SUCCEEDED(d->Show(owner)) && SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
        std::string der, wrong = net_root_read(p, der); const fs::path to = root / "userdata/online_root.der";
        if (wrong.empty()) { std::error_code ec; fs::create_directories(to.parent_path(), ec); std::ofstream f(to, std::ios::binary | std::ios::trunc); f << der; if (!f.flush()) wrong = "The certificate cannot be saved in K2XPC's userdata folder."; }
        if (wrong.empty()) { cfg.ca_file = to; cfg.ca = der; ok = true; } else MessageBoxW(owner, wide(wrong).c_str(), L"K2XPC - Online", MB_OK | MB_ICONWARNING); }
    if (p) CoTaskMemFree(p); if (r) r->Release(); d->Release(); return ok;
}
std::string narrow(const std::wstring& t) { std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, t.data(), (int)t.size(), s.data(), (int)s.size(), nullptr, nullptr); return s; }
// SIGN-IN: the account of the RPCN server is tried at once, away from the window; what comes out is told and, when it is good, kept (tell_sign_in)
std::thread sign_thread; std::atomic<int> sign_state{ 0 }; RpcnAccount sign_account; std::string sign_wrong; bool sign_first = false; // 1: under way, 2: over; first: only the server's certificate was asked for, nothing of the account was sent
void start_sign_in() { sign_state = 1; sign_first = sign_account.pin.empty(); sign_thread = std::thread([] { if (sign_first) { sign_wrong = rpcn_look(sign_account.host, sign_account.seen); sign_state = 2; return; } std::string ticket; sign_wrong = rpcn_ticket(sign_account, "EP9000-BCES00081_00", "", ticket); sign_state = 2; }); }
bool sign_in(HWND w) { // true: the sign-in was removed
    if (sign_state) return false; RpcnAccount a = cfg.rpcn; std::wstring t = wide(a.host); auto say = [&](const std::string& s) { MessageBoxW(w, wide(s).c_str(), L"K2XPC - Online", MB_OK | MB_ICONWARNING); };
    auto next = [&](const wchar_t* prompt, size_t limit, bool secret = false) { return dialog_text(prompt, t, limit, w, secret) == TextResult::ok; }; auto plain = [&] { std::string s; for (wchar_t c : t) if (c > 32) s += c < 127 ? (char)c : '?'; return s; };
    if (!next(L"RPCN server (its name; empty: no sign-in, for a server of your own)", 128)) return false; const std::string host = plain(); if (host.empty()) { const bool was = !a.host.empty(); cfg.rpcn = {}; return was; }
    if (host != a.host) a.pin.clear(); a.host = host; // the same server must show the same certificate
    for (t = wide(a.user);;) { if (!next(L"Name of your account there", 16)) return false; a.user = plain(); if (const std::string wrong = net_name_problem(a.user); wrong.empty()) break; else say(wrong); }
    for (t.clear();;) { if (!next(L"Password of your account there", 128, true)) return false; if (!t.empty()) break; say("The password is missing."); } std::string password = narrow(t); SecureZeroMemory(t.data(), t.size() * 2);
    t = wide(a.token); if (!next(L"Token from the server's mail (empty if it sent none)", 64)) return false; a.token = plain();
    a.secret = rpcn_secret(password); SecureZeroMemory(password.data(), password.size()); a.seen.clear(); sign_account = a; start_sign_in(); return false;
}
bool keep_sign_in() { online_load(); if (cfg.unread) return false; cfg.rpcn = sign_account; cfg.name = sign_account.user; return net_settings_write(online_file(), cfg); }
bool tell_sign_in(HWND w) { // true: something has changed
    if (sign_state != 2) return false; sign_thread.join(); sign_state = 0; const RpcnAccount& a = sign_account;
    if (sign_first && sign_wrong.empty()) {
        const std::string q = "This is the first sign-in at \"" + a.host + "\". Its certificate has this fingerprint:\n\n" + rpcn_pin_text(a.seen) + "\n\nCompare it with what the people who run the server say. If it is another one, somebody may be posing as the server to get your account. Sign in there?";
        if (MessageBoxW(w, wide(q).c_str(), L"K2XPC - Online", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES) { sign_account.pin = a.seen; start_sign_in(); } return true; }
    if (!sign_wrong.empty() && !a.pin.empty() && !a.seen.empty() && a.seen != a.pin) { // nothing of the account was sent yet
        const std::string q = "The sign-in server \"" + a.host + "\" shows another certificate than before. Somebody may be posing as it to get your account.\n\nBefore: " + rpcn_pin_text(a.pin) + "\nNow: " + rpcn_pin_text(a.seen) + "\n\nContinue only if its owner has announced a new certificate. Sign in with the new one?";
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

// The invitation's file: to open one, and to save one for a friend. Empty: cancelled
fs::path pick_invite(HWND owner, const std::wstring& save_as = L"") {
    const bool save = !save_as.empty(); IFileDialog* d = nullptr; if (FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return {};
    const COMDLG_FILTERSPEC kinds[] = { { L"K2XPC invitations", L"*.k2invite" } }; d->SetFileTypes(1, kinds); d->SetDefaultExtension(L"k2invite"); d->SetTitle(save ? L"Save the invitation" : L"Open an invitation"); if (save) d->SetFileName(save_as.c_str());
    if (IShellItem* desk = nullptr; save && SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Desktop, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&desk)))) { d->SetFolder(desk); desk->Release(); } // not the folder used last, which may be the server's own
    fs::path f; IShellItem* r = nullptr; wchar_t* p = nullptr; if (SUCCEEDED(d->Show(owner)) && SUCCEEDED(d->GetResult(&r)) && SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) f = p;
    if (p) CoTaskMemFree(p); if (r) r->Release(); d->Release(); return f;
}
std::string own_address() { // this PC's on its network: the one Windows would send from. Nothing is sent
    WSADATA w; std::string r; if (WSAStartup(MAKEWORD(2, 2), &w)) return r; const SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(9); a.sin_addr.s_addr = htonl(0xC0000201); int n = sizeof a; // 192.0.2.1, nobody's
    if (s != INVALID_SOCKET && !connect(s, (sockaddr*)&a, sizeof a) && !getsockname(s, (sockaddr*)&a, &n)) r = net_ip_text(ntohl(a.sin_addr.s_addr)); if (s != INVALID_SOCKET) closesocket(s); WSACleanup(); return r;
}

// ---- the pages
enum class Page { none, home, invitation, here, players, address }; Page page = Page::none; // none: the game's own
online::Host host; std::wstring message; bool message_good = false; // message: what came of the last button, until the next one
Invitation invitation; size_t player_at = 0; bool sure = false;   // sure: REMOVE was pressed once
bool starting = false, offline_now = false; std::string server_wrong; // PLAY waits for the server on this PC; PLAY OFFLINE; why the server did not start
bool preparing = false, prepared_on = false; // INVITE A PLAYER waits for the server's first run, which makes the certificate; it ran already
bool runs_elsewhere = false; // the server on this PC, for another K2XPC
bool reach_late = false; // WHO CAN JOIN was changed, but another K2XPC keeps the server running as it was
ULONGLONG second_at = 0; // when SECOND PLAYER was pressed: the page says for a while that it is coming
void tell(const std::string& t, bool good = false) { message = wide(t); message_good = good; }
void go(Page p, const wchar_t* choose = L"") { page = p; sure = false; if (p != Page::none) online_load(); host.refresh(choose); }

void start_game(bool with_online) {
    starting = false; if (with_online) if (server_wrong = online_prepare(); !server_wrong.empty()) { host.refresh(L""); return; }
    offline_now = !with_online; host.start();
}
bool server_up() { const ServerState s = local_server_state(); return s == ServerState::on || s == ServerState::starting; }
std::wstring server_words(uint32_t& c) { // the server on this PC, for the player
    std::string why; const ServerState st = local_server_state(&why); c = 0xF4F0EB; if (!server_wrong.empty() || st == ServerState::failed) { c = 0xFF9484; return wide(!server_wrong.empty() ? server_wrong : why.empty() ? "The server on this PC did not start." : why); }
    if (preparing) { c = 0xFFD56A; return L"Preparing the server\x2026"; }
    if (starting || st == ServerState::starting) { c = 0xFFD56A; return L"Starting the server\x2026"; } if (st == ServerState::on) { c = 0x8FE6A4; return L"\x2713  The server is running."; } if (runs_elsewhere) { c = 0x8FE6A4; return L"\x2713  The server is running, for another K2XPC."; } return L"The server is not running. PLAY starts it.";
}
bool second_possible() { return launcher_player == 1 && online_on && online_problem.empty() && cfg.rpcn.host.empty() && !invited() && host.ready(); } // an account or an invitation is one player's
bool second_coming() { return second_at && GetTickCount64() - second_at < 15000; }
void second_player() { // the game once more on this PC, with a name, settings and saves of its own
    wchar_t exe[1024] = L""; GetModuleFileNameW(nullptr, exe, 1024); std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --player 2 --play"; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
    if (CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); second_at = GetTickCount64(); } else tell("The game for the second player could not be started.");
}
void choose(const char* where, bool on = true) { // host or address, and online play on: that is what it was pressed for
    if (server_here && strcmp(where, "host")) local_server_stop(); server_choice = where; server_here = can_host && server_choice == "host"; online_on = on; server_wrong.clear(); host.save();
}
void open_invite(const fs::path& f) {
    if (f.empty()) return; if (const std::string w = invite_read(f, invitation); !w.empty()) { tell(w); go(Page::home); } else go(Page::invitation);
}
void accept_invite() {
    const fs::path f = root / "userdata/online.cfg"; NetSettings n; if (there(f)) net_settings_read(f, n); if (const std::string w = invite_accept(invitation, f, n); !w.empty()) { tell(w); go(Page::home); return; }
    invitation = {}; choose("address"); online_load(); page = Page::none; if (host.ready()) online::play(); else host.refresh(L""); // the game's page says what is still to do
}
void save_entry() { if (!net_settings_write(online_file(), cfg)) tell("The online settings cannot be saved in K2XPC's userdata folder."); online_load(); }
void change_reach() { // WHO CAN JOIN
    HostSettings h; if (!for_others()) {
        const std::string mine = own_address(); std::string v = mine; const std::wstring prompt = L"Address the others use. At home: " + (mine.empty() ? L"this PC's" : wide(mine)) + L". Over the internet: your public one.";
        if (!ask((HWND)host.window, prompt.c_str(), v, 253, [](const std::string& s) { uint32_t ip; return net_ip(s, ip) && ip >> 24 == 127 ? std::string("That address is only for this PC itself.") : net_server_problem(s); })) return; h.listen = "0.0.0.0"; h.address = v; }
    if (const std::string w = host_settings_write(reach_file(), h); !w.empty()) { tell(w); return; }
    if (server_up()) { local_server_stop(); local_server_start(root); } // it reads the file when it starts
}
void invite_player() {
    if (!host_wrong.empty()) { tell(host_wrong); return; } if (!for_others()) { change_reach(); host_load(); if (!for_others()) return; } // asks for the address, then goes on
    Invitation i; i.server = reach.address; i.server_name = cfg.name + "'s server"; if (const std::string w = enter_own_name(); !w.empty()) { tell(w); return; } save_entry(); // so that nobody else gets the host's name
    if (const fs::path c = local_server_certificate(root); !there(c)) { preparing = true; prepared_on = server_up(); server_wrong.clear(); local_server_start(root); return; } // follow() goes on when it is there
    else if (const std::string w = net_root_read(c, i.root); !w.empty()) { tell(w); return; }
    if (!ask((HWND)host.window, L"The player's name online: 3 to 16 letters, digits, - or _", i.player, 16, [](const std::string& s) { for (auto& p : players) if (same_name(p.name, s)) return "\"" + p.name + "\" is already in the list."; return net_name_problem(s); })) return;
    const fs::path f = pick_invite((HWND)host.window, wide(i.player) + L".k2invite"); if (f.empty()) return; i.key = player_key_make(); if (i.key.empty()) { tell("Windows could not make a key for this player."); return; }
    const auto before = players; players.push_back({ i.player, player_key_public(i.key) }); std::string w = host_players_write(players_file(), players); if (w.empty()) if (w = invite_write(f, i); !w.empty()) host_players_write(players_file(), before);
    if (!w.empty()) tell(w); else tell("Saved. Send " + i.player + " the file " + i.player + ".k2invite in a private message: whoever has it can play as " + i.player + ".", true);
}
std::string second_key; void second_look() { NetSettings s; if (there(online_file(2))) net_settings_read(online_file(2), s); second_key = s.player_key.empty() ? "" : player_key_public(s.player_key); }
bool here_too(const HostPlayer& p) { // the host and the second player
    return (!cfg.player_key.empty() && p.key == player_key_public(cfg.player_key)) || (!second_key.empty() && p.key == second_key);
}
}

namespace online {
bool key(const std::string& k, const std::string& v) { if (k == "online") online_on = v == "1"; else if (k == "online_server") server_choice = v; else return false; return true; }
void keys(std::ostream& f) { if (online_on) f << "online 1\n"; if (can_host && !server_choice.empty()) f << "online_server " << server_choice << "\n"; }
void load() {
    root = game_install_root(); if (launcher_player == 2) second_player_setup(); pad_two_copies(); choose_server(); online_load();
    if (!invite_file.empty()) { if (const std::string w = invite_read(invite_file, invitation); w.empty()) page = Page::invitation; else { tell(w); page = Page::home; } }
}
bool direct() {
    if (!online_on) return true; if (!online_problem.empty()) { if (launcher_player == 1) page = Page::home; return false; }
    if (server_here && (server_wrong = enter_own_name()).empty()) { local_server_start(root); ServerState st; while ((st = local_server_state(&server_wrong)) == ServerState::starting || st == ServerState::off) Sleep(20); if (st == ServerState::on) server_wrong.clear(); else if (server_wrong.empty()) server_wrong = "The server on this PC did not start."; }
    if (server_wrong.empty()) server_wrong = online_prepare(); return server_wrong.empty();
}
LaunchChoice finish(LaunchChoice c) { c.user = launcher_user_folder(); if (c.play && online_on && !offline_now && !getenv("KZ_NET")) _wputenv_s(L"KZ_NET", online_file().c_str()); return c; }

void attach(Host h) { host = std::move(h); if (launcher_player == 2) SetWindowTextW((HWND)host.window, L"K2XPC - second player"); }
void detach() { if (sign_thread.joinable()) { ShowWindow((HWND)host.window, SW_HIDE); sign_thread.join(); if (sign_wrong.empty() && !sign_first) keep_sign_in(); } sign_state = 0; }
bool open() { return page != Page::none; }
void play() {
    if (sign_state || (online_on && !online_problem.empty())) { if (launcher_player == 1) go(Page::home); return; }
    server_wrong.clear(); if (online_on && server_here) { if (server_wrong = enter_own_name(); !server_wrong.empty()) { host.refresh(L""); return; } local_server_start(root); starting = true; host.refresh(L""); } else start_game(online_on);
}
void main_buttons(const Add& add) { if (!server_wrong.empty()) add(L"PLAY OFFLINE", [] { start_game(false); }); if (launcher_player == 1) add(L"ONLINE", [] { message.clear(); go(Page::home); }); }
int buttons(const Add& add, const std::wstring& keep) {
    if (page == Page::none && !starting) return -1; const HWND w = (HWND)host.window; int n = 0, focus = -1;
    static int pressed = 0; static Page of = Page::none; if (page != of) pressed = 0; of = page; // a button that changed its label keeps the focus by its place
    auto put = [&](const std::wstring& l, std::function<void()> f) { if (l == keep) focus = n; add(l, [f = std::move(f), at = n] { pressed = at; message.clear(); f(); }); n++; };
    auto again = [&](const std::wstring& l, std::function<void()> f) { put(l, [f = std::move(f)] { f(); go(page); }); }; // stays on its page
    auto entry = [&](const std::wstring& l, std::function<bool()> f) { put(l, [f = std::move(f)] { // f: true when it changed something; only then the file is written
        online_load(); if (cfg.unread) tell("The online settings (userdata\\online.cfg) cannot be opened: another program uses them. Try again in a moment."); else if (f()) save_entry(); go(page); }); };
    auto name = [&] { entry(L"YOUR NAME", [w] { return ask(w, L"Your name online: 3 to 16 letters, digits, - or _", cfg.name, 16, net_name_problem); }); }; auto leave = [&] { put(L"BACK", [] { back(); }); };
    if (starting || preparing) { put(L"CANCEL", [] { back(); }); return 0; }
    switch (page) {
    case Page::invitation: put(host.ready() ? L"PLAY" : L"ACCEPT", [] { accept_invite(); }); put(L"NOT NOW", [] { back(); }); break;
    case Page::home:
        put(L"OPEN INVITATION", [w] { open_invite(pick_invite(w)); }); if (can_host) put(L"HOST ON THIS PC", [] { go(Page::here); }); put(L"ENTER AN ADDRESS", [] { go(Page::address); });
        if (server_here || net_server_text(cfg).size()) put(online_on ? L"ONLINE PLAY: ON" : L"ONLINE PLAY: OFF", [] { online_on = !online_on; if (!online_on) local_server_stop(); server_wrong.clear(); host.save(); go(page, online_on ? L"ONLINE PLAY: ON" : L"ONLINE PLAY: OFF"); });
        if (second_possible()) again(L"SECOND PLAYER", [] { second_player(); }); leave(); break;
    case Page::here: {
        if (!server_here || !online_on) { put(L"HOST HERE", [] { choose("host"); go(page); }); leave(); break; }
        const bool up = server_up(); if (!runs_elsewhere) again(up ? L"STOP SERVER" : L"START SERVER", [up] { server_wrong.clear(); if (up) local_server_stop(); else local_server_start(root); });
        again(for_others() ? L"WHO CAN JOIN: OTHER PEOPLE" : L"WHO CAN JOIN: ONLY THIS PC", [] { change_reach(); }); again(L"INVITE A PLAYER", [] { invite_player(); });
        if (!players.empty()) put(L"PLAYERS", [] { player_at = 0; second_look(); go(Page::players); }); name(); leave(); break; }
    case Page::players: {
        if (player_at >= players.size()) player_at = players.empty() ? 0 : players.size() - 1;
        if (players.size() > 1) { again(L"PREVIOUS", [] { player_at = (player_at + players.size() - 1) % players.size(); }); again(L"NEXT", [] { player_at = (player_at + 1) % players.size(); }); }
        if (!players.empty() && !here_too(players[player_at])) { const std::string who = players[player_at].name; put((sure ? L"YES, REMOVE " : L"REMOVE ") + wide(who), [who] {
            if (!sure) { go(page); sure = true; host.refresh((L"YES, REMOVE " + wide(who)).c_str()); return; }
            host_load(); std::erase_if(players, [&](const HostPlayer& p) { return same_name(p.name, who); }); const std::string w = !host_wrong.empty() ? host_wrong : host_players_write(players_file(), players); if (w.empty()) tell(who + " was removed: the invitation no longer works.", true); else tell(w); go(page); }); }
        leave(); break; }
    case Page::address:
        if (server_here || invited() || server_choice.empty()) { put(L"USE AN ADDRESS", [] { choose("address", false); online_load(); if (invited()) { NetSettings f; f.name = cfg.name; f.region = cfg.region; f.log = cfg.log; cfg = f; save_entry(); } if (!net_server_text(cfg).empty()) choose("address"); go(page); }); leave(); break; } // on only once there is an address
        entry(L"ADDRESS", [w] { std::string v = net_server_text(cfg); if (!ask(w, L"The server's address, like 192.168.0.10 or game.example.com", v, 253, net_server_problem)) return false; net_server_set(cfg, v); if (!online_on) choose("address"); return true; });
        entry(L"CERTIFICATE", [w] { return pick_certificate(w); }); entry(sign_state ? L"SIGNING IN\x2026" : L"SIGN-IN", [w] { return sign_in(w); }); if (cfg.rpcn.host.empty()) name(); leave(); break;
    default: break;
    }
    return focus >= 0 ? focus : std::min(pressed, n - 1);
}
bool back() {
    if (preparing) { preparing = false; if (!prepared_on) local_server_stop(); go(page, L"INVITE A PLAYER"); return true; }
    if (starting) { starting = false; local_server_stop(); host.refresh(L""); return true; } // CANCEL while the server starts
    message.clear(); switch (page) { case Page::none: return false; case Page::home: go(Page::none, L"ONLINE"); break; case Page::players: go(Page::here, L"PLAYERS"); break; default: { const Page was = page; invitation = {}; go(Page::home, was == Page::here ? L"HOST ON THIS PC" : was == Page::address ? L"ENTER AN ADDRESS" : L"OPEN INVITATION"); } } return true;
}
const wchar_t* back_word() { return starting || preparing ? L"cancel" : open() ? L"back" : L"quit"; }
void follow() {
    std::string why; const ServerState st = local_server_state(&why); static ServerState shown_as = ServerState::off; if (st != shown_as) { shown_as = st; if (open()) host.refresh(L""); } // START and STOP SERVER
    if (starting && st == ServerState::on) start_game(true);
    else if (starting && (st == ServerState::failed || st == ServerState::missing)) { starting = false; server_wrong = why.empty() ? "The server on this PC did not start." : why; kz_log("launcher: the server on this PC: %s", server_wrong.c_str()); host.refresh(L""); }
    if (preparing && st != ServerState::starting) { // the server is not kept running for this
        const bool made = st == ServerState::on && there(local_server_certificate(root)); preparing = false; if (!prepared_on || !made) local_server_stop();
        if (made) invite_player(); else tell(why.empty() ? "The server did not make its certificate." : why); go(page, L"INVITE A PLAYER"); }
    if (static ULONGLONG next = 0; GetTickCount64() >= next) { next = GetTickCount64() + 500;
        const bool other = online_on && server_here && local_server_elsewhere(root); reach_late = online_on && server_here && st != ServerState::starting && local_server_older(root, reach_file());
        if (other != runs_elsewhere) { runs_elsewhere = other; if (open()) host.refresh(L""); } }
    static int signing = 0; if (const bool told = tell_sign_in((HWND)host.window); told || signing != sign_state) { signing = sign_state; if (open()) host.refresh(L""); }
}
std::wstring key_of_page() {
    uint32_t c; std::wstring k = message + wide(server_choice + '|' + cfg.name + '|' + cfg.rpcn.host + '|' + online_problem + '|' + net_server_text(cfg) + '|' + reach.address) + L'|';
    for (int v : { (int)page, (int)online_on, (int)server_here, (int)starting, (int)preparing, (int)reach_late, (int)second_coming(), sign_state.load(), (int)players.size(), (int)player_at, (int)sure }) k += std::to_wstring(v) + L' ';
    return online_on && server_here ? k + server_words(c) + L'|' : k;
}
static std::wstring where() { return server_here ? L"a server on this PC" : invited() && !cfg.server_name.empty() ? wide(cfg.server_name) + L"   (" + wide(net_server_text(cfg)) + L")" : wide(net_server_text(cfg)); }
void texts(const Row& row, const Say& say, float& y) {
    constexpr uint32_t WHITE = 0xF4F0EB, WARN = 0xFFD56A, GOOD = 0x8FE6A4, BAD = 0xFF9484, SOFT = 0xDDD5CD; auto note = [&] { if (!message.empty()) row(message_good ? L"DONE" : L"NOTE", message, message_good ? GOOD : BAD); };
    auto status = [&] { uint32_t c = WHITE; std::wstring t;
        if (sign_state) t = L"Signing in\x2026"; else if (!online_problem.empty()) { t = wide(online_problem); c = WARN; } else if (!online_on) t = L"Online play is off: the game plays offline, as always."; else if (server_here) t = server_words(c); else { t = L"Ready. PLAY starts the game with this server."; c = GOOD; } row(L"STATUS", t, c); };
    switch (page) {
    case Page::invitation: {
        NetSettings old; const fs::path f = root / "userdata/online.cfg"; if (there(f)) net_settings_read(f, old); const std::string was = net_server_text(old);
        row(L"INVITATION", invitation.server_name.empty() ? L"to a server" : wide(invitation.server_name), WHITE); row(L"ADDRESS", wide(invitation.server), WHITE); row(L"YOUR NAME", wide(invitation.player), WHITE); y += 6;
        row(L"QUESTION", L"Play on this server?", WARN); if (!was.empty()) say(L"It takes the place of the server you have now: " + wide((old.server_name.empty() ? "" : old.server_name + ", ") + was) + L".", WARN);
        say(L"Accept it only from somebody you know. Keep the file to yourself: whoever has it can play under your name.", SOFT); break; }
    case Page::home:
        note(); if (server_here || !net_server_text(cfg).empty()) { row(L"PLAY ON", where(), WHITE); row(L"YOUR NAME", wide(cfg.name), WHITE); status(); } else row(L"STATUS", L"Nothing is chosen yet: the game plays offline, as always.", WHITE); y += 4;
        say(L"OPEN INVITATION: you got a file (.k2invite) from somebody who runs a server. That is all you need.", SOFT);
        if (can_host) say(L"HOST ON THIS PC: K2XPC runs the server here, for you and for those you invite.", SOFT);
        say(L"ENTER AN ADDRESS: for a server whose details you have. In the game, choose WARZONE.", SOFT);
        if (second_possible()) say(second_coming() ? L"The game opens again for the second player\x2026" : L"SECOND PLAYER: the game a second time on this PC, as " + wide(cfg.name.substr(0, 14)) + L"-2, with saves of its own.", second_coming() ? GOOD : SOFT);
        break;
    case Page::here:
        note(); if (!server_here || !online_on) { row(L"HOST", L"K2XPC runs a server program on this PC. It starts when you press PLAY or START SERVER, and ends when K2XPC closes.", WHITE); y += 4;
            say(L"Only this PC can join until you choose otherwise. Nothing is installed in Windows.", SOFT); if (invited() || !net_server_text(cfg).empty()) say(L"The server you use now is kept: ENTER AN ADDRESS" + std::wstring(invited() ? L" or the invitation" : L"") + L" brings it back.", SOFT); break; }
        row(L"YOUR NAME", wide(cfg.name), WHITE); row(L"WHO CAN JOIN", for_others() ? L"those you invite, at " + wide(reach.address) : L"only this PC", WHITE); row(L"PLAYERS", players.empty() ? L"nobody yet; you are added when you play" : std::to_wstring(players.size()) + (players.size() == 1 ? L" can join" : L" can join, you included"), WHITE); status(); y += 4;
        if (reach_late) say(L"The change to WHO CAN JOIN applies when all K2XPC windows are closed: another one keeps the server running as it was.", WARN);
        if (for_others()) say(L"Windows may ask whether Horizon and SVO may use the network: without that nobody else gets in. For friends over the internet your router has to pass the server's ports on to this PC. K2XPC changes neither: HOSTING.txt, beside K2XPC.exe, has the ports.", WARN);
        say(for_others() ? L"INVITE A PLAYER makes a file for one friend. If your address changes, the invitations have to be made again." : L"To play with others, press INVITE A PLAYER. It asks for the address they use to reach this PC.", SOFT); break;
    case Page::players: {
        note(); if (!host_wrong.empty()) row(L"NOTE", wide(host_wrong), BAD); const size_t from = player_at < 5 ? 0 : player_at - 4;
        for (size_t k = from; k < players.size() && k < from + 9; k++) row(k == from ? L"PLAYERS" : L"", (k == player_at ? L"\x25B8  " : L"     ") + wide(players[k].name) + (here_too(players[k]) ? L"   (this PC)" : players[k].enabled ? L"" : L"   (switched off)"), k == player_at ? 0xFFB98A : WHITE);
        say(sure ? L"The invitation stops working at once. To let this player in again, make a new one." : L"A removed player's invitation stops working.", sure ? WARN : SOFT); say(L"You can remove somebody while you play: open K2XPC again and come back to this page.", SOFT); break; }
    case Page::address:
        note(); if (server_here || invited() || server_choice.empty()) { row(L"ADDRESS", L"For a server whose address and certificate you were given, or one of your own on your network.", WHITE); y += 4; if (invited()) say(L"This takes the place of your invitation to " + where() + L". Keep its file if you want to go back.", WARN); break; }
        row(L"ADDRESS", net_server_text(cfg).empty() ? L"\x2717  not set" : where(), net_server_text(cfg).empty() ? WARN : WHITE); row(L"CERTIFICATE", !cfg.ca.empty() ? L"\x2713  chosen" : L"\x2717  not chosen", !cfg.ca.empty() ? WHITE : WARN); row(L"SIGN-IN", cfg.rpcn.host.empty() ? L"none" : L"\x2713  " + wide(cfg.rpcn.host), WHITE); row(L"YOUR NAME", wide(cfg.name), WHITE); status(); y += 4;
        say(L"A server on your own network needs no sign-in, if it takes players without one. Any other needs an account at its sign-in server (RPCN), and the consent of the people who run it.", SOFT);
        say(L"The certificate is a file of that server. For MultiServer3: MultiServer_rootca.pem, in its static\\SSL folder.", SOFT); break;
    default: break;
    }
}
void main_texts(const Row& row) {
    if (!online_on) return; if (!online_problem.empty()) { row(L"ONLINE", wide(online_problem), 0xFFD56A); return; }
    row(L"ONLINE", where() + L", as " + wide(cfg.name), 0xF4F0EB); if (server_here) { uint32_t c; const std::wstring w = server_words(c); row(L"SERVER", w, c); }
}
}
