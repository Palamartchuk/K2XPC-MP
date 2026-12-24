// See launcher_online.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "launcher_online.h"
#include "dialogs.h"
#include "game_build.h"
#include "local_server.h"
#include "net_settings.h"
#include "runtime.h"
#include <windows.h>
#include <shobjidl.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <thread>
namespace fs = std::filesystem;
void pad_two_copies(); // input.cpp

static int launcher_player = 1; // whose settings and saves: 1, or 2 for the second player
void launcher_args(int& argc, char** argv) {
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--player")) { if (!strcmp(argv[i + 1], "2")) launcher_player = 2; for (int k = i; k + 2 <= argc; k++) argv[k] = argv[k + 2]; argc -= 2; break; }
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
// The player chooses the server: another address, or one that K2XPC runs on this PC (local_server.h; offered only when it is installed). It is never started unless that was chosen here. Each has a file of its own, so that changing between them loses nothing.
bool online_on = false; NetSettings cfg; std::string online_problem;
bool can_host = false, server_here = false; std::string server_choice; // k2xpc.cfg: online_server host or address; empty: not chosen yet
fs::path user_folder(int player) { return player == 2 ? root / "userdata/player2" : root / "userdata"; }
fs::path online_file(int player = launcher_player) { return user_folder(player) / (server_here ? "online_here.cfg" : "online.cfg"); }
void online_load() { // the second player's settings are the first one's with another name (online_prepare writes them)
    cfg = {}; const bool is = there(online_file(1)); online_problem = is ? net_settings_read(online_file(1), cfg) : can_host && server_choice.empty() ? "Choose a server first (SERVER)." : "No server is set.";
    if (server_here) { // nothing to choose but the name; until there is one, that of the other server's settings
        if (NetSettings o; !is && there(root / "userdata/online.cfg")) { net_settings_read(root / "userdata/online.cfg", o); if (o.rpcn.host.empty()) cfg.name = o.name; }
        cfg.server = 0x7F000001; cfg.rpcn = {}; if (!cfg.unread) online_problem.clear();
    } else if (online_problem.empty() && cfg.ca.empty()) online_problem = "The server's certificate is not chosen.";
    if (launcher_player == 2) { if (!cfg.rpcn.host.empty()) online_problem = "The second player cannot use the first one's account."; cfg.name = cfg.name.substr(0, 14) + "-2"; }
}
// Before the game starts: the file it reads, written when it does not say this already. Empty: done
std::string online_prepare() {
    if (server_here) { cfg.ca_file = local_server_certificate(root); if (std::string w = net_root_read(cfg.ca_file, cfg.ca); !w.empty()) return w; } else if (launcher_player == 1) return {};
    NetSettings f; if (there(online_file()) && net_settings_read(online_file(), f).empty() && f.server == cfg.server && f.name == cfg.name && f.ca_file == cfg.ca_file && f.key_file == cfg.key_file && f.rpcn.host.empty()) return {};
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
std::thread sign_thread; std::atomic<int> sign_state{ 0 }; RpcnAccount sign_account; std::string sign_wrong; // 1: under way, 2: over
void start_sign_in() { sign_state = 1; sign_thread = std::thread([] { std::string ticket; sign_wrong = rpcn_ticket(sign_account, "EP9000-BCES00081_00", "", ticket); sign_state = 2; }); }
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

// ---- the pages
online::Host host; bool shown = false, picking = false; // ONLINE was pressed; and there SERVER
bool starting = false, offline_now = false; std::string server_wrong; // PLAY waits for the server on this PC; PLAY OFFLINE; why the server did not start
ULONGLONG second_at = 0; // when SECOND PLAYER was pressed: the page says for a while that it is coming
void tell(const wchar_t* t, UINT icon = MB_ICONWARNING) { MessageBoxW((HWND)host.window, t, L"K2XPC - Online", MB_OK | icon); }

void start_game(bool with_online) {
    starting = false; if (with_online) if (server_wrong = online_prepare(); !server_wrong.empty()) { host.refresh(L""); return; }
    offline_now = !with_online; host.start();
}
std::wstring server_words(uint32_t& c) { // the server on this PC, for the player
    std::string why; const ServerState st = local_server_state(&why); c = 0xF4F0EB; if (!server_wrong.empty() || st == ServerState::failed) { c = 0xFF9484; return wide(!server_wrong.empty() ? server_wrong : why.empty() ? "The server on this PC did not start." : why); }
    if (starting || st == ServerState::starting) { c = 0xFFD56A; return L"Starting the server\x2026"; } if (st == ServerState::on) { c = 0x8FE6A4; return L"\x2713  The server is running."; } return L"Not running. PLAY starts it.";
}
bool second_possible() { return launcher_player == 1 && online_on && online_problem.empty() && cfg.rpcn.host.empty() && host.ready(); } // an account can be signed in once only
bool second_coming() { return second_at && GetTickCount64() - second_at < 15000; }
void second_player() { // the game once more on this PC, with a name, settings and saves of its own
    wchar_t exe[1024] = L""; GetModuleFileNameW(nullptr, exe, 1024); std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --player 2 --play"; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
    if (CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); second_at = GetTickCount64(); } else tell(L"The game for the second player could not be started.");
}
const wchar_t* server_label() { return server_here ? L"SERVER: HOST ON THIS PC" : server_choice.empty() ? L"SERVER: NOT CHOSEN" : L"SERVER: ANOTHER ADDRESS"; }
void open_online() { shown = true; host.refresh(L""); }
}

namespace online {
bool key(const std::string& k, const std::string& v) { if (k == "online") online_on = v == "1"; else if (k == "online_server") server_choice = v; else return false; return true; }
void keys(std::ostream& f) { if (online_on) f << "online 1\n"; if (can_host && !server_choice.empty()) f << "online_server " << server_choice << "\n"; }
void load() { root = game_install_root(); if (launcher_player == 2) second_player_setup(); pad_two_copies(); choose_server(); online_load(); }
bool direct() {
    if (!online_on) return true; if (!online_problem.empty()) { shown = launcher_player == 1; return false; }
    if (server_here) { local_server_start(root); ServerState st; while ((st = local_server_state(&server_wrong)) == ServerState::starting || st == ServerState::off) Sleep(20); if (st == ServerState::on) server_wrong.clear(); else if (server_wrong.empty()) server_wrong = "The server on this PC did not start."; }
    if (server_wrong.empty()) server_wrong = online_prepare(); return server_wrong.empty();
}
LaunchChoice finish(LaunchChoice c) { c.user = launcher_user_folder(); if (c.play && online_on && !offline_now && !getenv("KZ_NET")) _wputenv_s(L"KZ_NET", online_file().c_str()); return c; }

void attach(Host h) { host = std::move(h); if (launcher_player == 2) SetWindowTextW((HWND)host.window, L"K2XPC - second player"); }
void detach() { if (sign_thread.joinable()) { ShowWindow((HWND)host.window, SW_HIDE); sign_thread.join(); if (sign_wrong.empty()) keep_sign_in(); } sign_state = 0; }
bool open() { return shown; }
void play() {
    if (sign_state || (online_on && !online_problem.empty())) { if (launcher_player == 1) open_online(); return; }
    server_wrong.clear(); if (online_on && server_here) { local_server_start(root); starting = true; host.refresh(L""); } else start_game(online_on);
}
void main_buttons(const Add& add) { if (!server_wrong.empty()) add(L"PLAY OFFLINE", [] { start_game(false); }); if (launcher_player == 1) add(L"ONLINE", [] { open_online(); }); }
int buttons(const Add& add, const std::wstring& keep) {
    if (!shown && !starting) return -1; int n = 0, focus = 0; auto put = [&](const std::wstring& l, std::function<void()> f) { if (l == keep) focus = n; add(l, std::move(f)); n++; };
    if (starting) { put(L"CANCEL", [] { back(); }); return 0; }
    if (picking) { // SERVER: each choice is explained on the page before it is made
        auto pick = [&](const wchar_t* l, const char* c) { put(l, [c] { picking = false; if (server_choice != c) { server_choice = c; if (server_here) local_server_stop(); server_here = server_choice == "host"; server_wrong.clear(); host.save(); online_load(); } host.refresh(server_label()); }); };
        pick(L"ANOTHER ADDRESS", "address"); pick(L"HOST ON THIS PC", "host"); put(L"BACK", [] { back(); }); return focus; }
    auto entry = [&](const std::wstring& l, std::function<bool()> f) { put(l, [f = std::move(f)] { // f: true when it changed something; only then the file is written
        online_load(); if (cfg.unread) { tell(L"The online settings (userdata\\online.cfg) cannot be opened: another program uses them. Try again in a moment."); return; }
        if (!f()) return; if (!net_settings_write(online_file(), cfg)) tell(L"The online settings cannot be saved in K2XPC's userdata folder.", MB_ICONERROR); online_load(); host.refresh(L""); }); };
    const HWND w = (HWND)host.window;
    put(online_on ? L"ONLINE PLAY: ON" : L"ONLINE PLAY: OFF", [] { online_on = !online_on; if (!online_on) local_server_stop(); server_wrong.clear(); host.save(); host.refresh(L""); });
    if (can_host) put(server_label(), [] { if (!sign_state) { picking = true; host.refresh(L""); } });
    if (server_here && online_on) { const bool up = local_server_state() == ServerState::on || local_server_state() == ServerState::starting; put(up ? L"STOP SERVER" : L"START SERVER", [up] { server_wrong.clear(); if (up) local_server_stop(); else local_server_start(root); host.refresh(L""); }); }
    if (!server_here && !server_choice.empty()) {
        entry(can_host ? L"ADDRESS" : L"SERVER", [w] { std::string v = cfg.server ? net_ip_text(cfg.server) : ""; return ask(w, L"The server's address on your network, like 192.168.0.10 (127.0.0.1: this PC)", v, 15, net_server_problem) && net_ip(v, cfg.server); });
        entry(sign_state ? L"SIGNING IN\x2026" : L"SIGN-IN", [w] { return sign_in(w); }); }
    if (cfg.rpcn.host.empty()) entry(L"ONLINE NAME", [w] { return ask(w, L"Your name online: 3 to 16 letters, digits, - or _", cfg.name, 16, net_name_problem); });
    if (!server_here && !server_choice.empty()) entry(L"CERTIFICATE", [w] { return pick_certificate(w); });
    if (second_possible()) put(L"SECOND PLAYER", [] { second_player(); });
    put(L"BACK", [] { back(); }); return focus;
}
bool back() {
    if (starting) { starting = false; local_server_stop(); host.refresh(L""); return true; } // CANCEL while the server starts
    if (picking) { picking = false; host.refresh(server_label()); return true; }
    if (!shown) return false; shown = false; host.refresh(L"ONLINE"); return true;
}
const wchar_t* back_word() { return starting ? L"cancel" : shown ? L"back" : L"quit"; }
void follow() {
    std::string why; const ServerState st = local_server_state(&why); static ServerState shown_as = ServerState::off; if (st != shown_as) { shown_as = st; if (shown) host.refresh(L""); } // START and STOP SERVER
    if (starting && st == ServerState::on) start_game(true);
    else if (starting && (st == ServerState::failed || st == ServerState::missing)) { starting = false; server_wrong = why.empty() ? "The server on this PC did not start." : why; kz_log("launcher: the server on this PC: %s", server_wrong.c_str()); host.refresh(L""); }
    static int signing = 0; if (const bool told = tell_sign_in((HWND)host.window); told || signing != sign_state) { signing = sign_state; if (shown) host.refresh(L""); }
}
std::wstring key_of_page() {
    uint32_t c; std::wstring k = wide(server_choice + '|' + cfg.name + '|' + cfg.rpcn.host + '|' + online_problem + '|' + net_ip_text(cfg.server)) + L'|'; for (int v : { (int)shown, (int)online_on, (int)server_here, (int)starting, (int)picking, (int)second_coming(), sign_state.load() }) k += std::to_wstring(v) + L' ';
    return online_on && server_here ? k + server_words(c) + L'|' : k;
}
void texts(const Row& row, const Say& say, float& y) {
    constexpr uint32_t WHITE = 0xF4F0EB, WARN = 0xFFD56A, GOOD = 0x8FE6A4, SOFT = 0xDDD5CD; const wchar_t* const on = online_on ? L"on (experimental)" : L"off";
    if (picking) {
        row(L"SERVER", L"Where do you want to play?", WHITE); y += 4;
        row(L"JOIN", L"ANOTHER ADDRESS: a server that somebody else runs, or one on your network. You need its address and its certificate.", WHITE); y += 4;
        row(L"HOST", L"HOST ON THIS PC: K2XPC runs a server program on this computer. It starts when you press PLAY or START SERVER, and ends when K2XPC closes. Nothing is installed in Windows.", WHITE);
    } else if (server_choice.empty()) {
        row(L"ONLINE PLAY", on, WHITE); row(L"SERVER", L"\x2717  not chosen", WARN); row(L"ONLINE NAME", wide(cfg.name), WHITE); row(L"STATUS", L"Press SERVER to choose where to play.", WARN);
    } else if (server_here) {
        row(L"ONLINE PLAY", on, WHITE); row(L"SERVER", L"hosted on this PC by K2XPC", WHITE); row(L"ONLINE NAME", wide(cfg.name), WHITE);
        if (online_problem.empty() && online_on) { uint32_t c; const std::wstring w = server_words(c); row(L"STATUS", w, c); } else row(L"STATUS", !online_problem.empty() ? wide(online_problem) : L"Off: the game plays offline, as always. Press ONLINE PLAY to switch it on.", !online_problem.empty() ? WARN : WHITE); y += 4;
        say(L"To play: BACK, PLAY, then WARZONE in the game's menu. One player chooses CREATE GAME, the others JOIN GAME.", SOFT);
        if (online_on) say(second_coming() ? L"The game opens again for the second player\x2026" : L"SECOND PLAYER opens the game a second time on this PC, as " + wide(cfg.name.substr(0, 14)) + L"-2, with saves of its own.", second_coming() ? GOOD : SOFT);
    } else {
        row(L"ONLINE PLAY", on, WHITE); row(L"SERVER", cfg.server ? wide(net_ip_text(cfg.server)) : L"\x2717  not set", cfg.server ? WHITE : WARN); row(L"SIGN-IN", sign_state ? L"signing in\x2026" : cfg.rpcn.host.empty() ? L"none: only for a server of your own" : L"\x2713  " + wide(cfg.rpcn.host), WHITE); row(L"ONLINE NAME", wide(cfg.name), WHITE);
        row(L"CERTIFICATE", !cfg.ca.empty() ? L"\x2713  chosen" : L"\x2717  not chosen", !cfg.ca.empty() ? WHITE : WARN);
        row(L"STATUS", !online_problem.empty() ? wide(online_problem) : online_on ? L"Ready. PLAY starts the game with this server; choose WARZONE in its menu." : L"Complete, but off: the game plays offline, as always.", !online_problem.empty() ? WARN : online_on ? GOOD : WHITE); y += 4;
        say(L"A server on this PC or your local network works without a sign-in. Any other needs an account at an RPCN server, and the consent of the people who run it.", SOFT);
        say(L"The certificate is a file of that server. For MultiServer3: MultiServer_rootca.pem, in its static\\SSL folder.", SOFT);
    }
}
void main_texts(const Row& row) {
    if (!online_on) return; if (online_problem.empty() && server_here) { uint32_t c; const std::wstring w = server_words(c); row(L"ONLINE", L"hosted on this PC, as " + wide(cfg.name), 0xF4F0EB); row(L"SERVER", w, c); }
    else row(L"ONLINE", !online_problem.empty() ? wide(online_problem) : L"on, server " + wide(net_ip_text(cfg.server)) + L", as " + wide(cfg.name), online_problem.empty() ? 0xF4F0EB : 0xFFD56A);
}
}
