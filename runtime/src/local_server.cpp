// The game server on this PC (local_server.h). Both programs are in one job object with a name made from the install's folder. Every
// K2XPC that uses the server has that job open, and Windows ends the programs in it when the last of them lets go, however it ended.
#include "local_server.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <algorithm>
#include <atomic>
#include <cwctype>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "runtime.h"
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
namespace fs = std::filesystem;

namespace {
struct Handle { HANDLE h = nullptr; Handle(HANDLE x = nullptr) : h(x == INVALID_HANDLE_VALUE ? nullptr : x) {} ~Handle() { if (h) CloseHandle(h); } Handle(const Handle&) = delete; Handle& operator=(const Handle&) = delete; explicit operator bool() const { return h != nullptr; } };
struct Job : Handle { static inline std::atomic<int> held{ 0 }; Job(HANDLE x) : Handle(x) { held++; } ~Job() { if (h) CloseHandle(h); h = nullptr; held--; } }; // held: a worker that was told to stop still has its own for a moment
struct Lock { HANDLE h; bool got; Lock(HANDLE m, DWORD ms) : h(m) { const DWORD r = WaitForSingleObject(m, ms); got = r == WAIT_OBJECT_0 || r == WAIT_ABANDONED; } ~Lock() { if (got) ReleaseMutex(h); } };
struct Program { const wchar_t* name; const wchar_t* log; std::vector<int> ports; }; // the ports that have to be free
const Program kPrograms[2] = { { L"Horizon", L"server_horizon.log", { 10071, 10073, 10075, 10078 } }, { L"SVO", L"server_svo.log", { 10060, 10061 } } };
const int kAnswer[] = { 10071, 10075, 10078, 10061 }; // the ones the game needs from the start
constexpr ULONGLONG kStartLimit = 60000;

std::mutex state_lock; std::shared_ptr<Handle> job; fs::path used_root; std::string reason; // with state_lock held
std::atomic<ServerState> state{ ServerState::off }; std::atomic<unsigned> serial{ 0 };         // a worker whose number is not the current one stops

int port_shift() { static const int n = [] { const char* e = getenv("KZ_SERVER_PORT_SHIFT"); return e ? atoi(e) : 0; }(); return n; } // tests: their stand-ins listen elsewhere
fs::path exe(const fs::path& root, const Program& p) { return root / "server" / p.name / (std::wstring(p.name) + L".exe"); }
std::wstring lower(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
std::wstring object_name(const fs::path& root, const wchar_t* what) {
    unsigned long long h = 0xCBF29CE484222325; std::error_code ec; fs::path p = fs::weakly_canonical(root, ec); if (ec) p = fs::absolute(root, ec);
    std::wstring s = lower(p.make_preferred().wstring()); while (!s.empty() && s.back() == L'\\') s.pop_back();
    for (wchar_t c : s) h = (h ^ c) * 0x100000001B3; wchar_t b[80]; swprintf(b, 80, L"Local\\K2XPC-server-%016llx-%ls", h, what); return b;
}
std::wstring image(DWORD pid) { Handle p(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)); wchar_t b[1024]; DWORD n = 1024, code; return p && GetExitCodeProcess(p.h, &code) && code == STILL_ACTIVE && QueryFullProcessImageNameW(p.h, 0, b, &n) ? std::wstring(b, n) : L""; }
std::vector<DWORD> job_pids(HANDLE j) {
    alignas(JOBOBJECT_BASIC_PROCESS_ID_LIST) char b[sizeof(JOBOBJECT_BASIC_PROCESS_ID_LIST) + 64 * sizeof(ULONG_PTR)]; auto* l = reinterpret_cast<JOBOBJECT_BASIC_PROCESS_ID_LIST*>(b); std::vector<DWORD> r;
    if (QueryInformationJobObject(j, JobObjectBasicProcessIdList, b, sizeof b, nullptr)) for (DWORD i = 0; i < l->NumberOfProcessIdsInList; i++) r.push_back((DWORD)l->ProcessIdList[i]);
    return r;
}
bool running(HANDLE j, const fs::path& root, const Program& p) { const std::wstring want = lower(exe(root, p).filename().wstring()); for (DWORD id : job_pids(j)) if (lower(fs::path(image(id)).filename().wstring()) == want) return true; return false; }

// Who listens on a port of this PC where a server at 127.0.0.1 would, 0: nobody; the other loopback addresses do not matter. The system's table answers at once, where a connection to a closed port takes two seconds.
bool elsewhere(const MIB_TCPROW_OWNER_PID& r) { const DWORD a = ntohl(r.dwLocalAddr); return a >> 24 == 127 && a != INADDR_LOOPBACK; }
bool elsewhere(const MIB_TCP6ROW_OWNER_PID& r) { return IN6_IS_ADDR_LOOPBACK((const IN6_ADDR*)r.ucLocalAddr); }
DWORD listener(int port) {
    auto look = [&](ULONG family, auto* row0) -> DWORD {
        using Row = std::remove_pointer_t<decltype(row0)>; ULONG n = 0; std::vector<char> b;
        for (int i = 0; i < 5; i++) { const DWORD r = GetExtendedTcpTable(b.empty() ? nullptr : b.data(), &n, FALSE, family, TCP_TABLE_OWNER_PID_LISTENER, 0); if (r == NO_ERROR && !b.empty()) break; if (r != ERROR_INSUFFICIENT_BUFFER) return 0; n += 1024; b.assign(n, 0); if (i == 4) return 0; }
        const DWORD count = *reinterpret_cast<DWORD*>(b.data()); const Row* rows = reinterpret_cast<const Row*>(b.data() + (family == AF_INET ? offsetof(MIB_TCPTABLE_OWNER_PID, table) : offsetof(MIB_TCP6TABLE_OWNER_PID, table)));
        for (DWORD i = 0; i < count; i++) if (ntohs((u_short)rows[i].dwLocalPort) == port && !elsewhere(rows[i])) return rows[i].dwOwningPid ? rows[i].dwOwningPid : 4;
        return 0; };
    const DWORD a = look(AF_INET, (MIB_TCPROW_OWNER_PID*)nullptr); return a ? a : look(AF_INET6, (MIB_TCP6ROW_OWNER_PID*)nullptr);
}
bool answers(int port) {
    const SOCKET s = socket(AF_INET, SOCK_STREAM, 0); if (s == INVALID_SOCKET) return false; u_long on = 1; ioctlsocket(s, FIONBIO, &on);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); bool ok = connect(s, (sockaddr*)&a, sizeof a) == 0;
    if (!ok && WSAGetLastError() == WSAEWOULDBLOCK) { fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(s, &w); FD_SET(s, &e); timeval t{ 1, 0 }; ok = select(0, nullptr, &w, &e, &t) > 0 && FD_ISSET(s, &w); }
    closesocket(s); return ok;
}
bool all_answer(HANDLE j) { // and it is this server that does
    const auto ours = job_pids(j); for (int p : kAnswer) { const DWORD id = listener(p + port_shift()); if (!id || std::find(ours.begin(), ours.end(), id) == ours.end()) return false; }
    for (int p : kAnswer) if (!answers(p + port_shift())) return false; return true;
}

std::vector<wchar_t> environment() { // the server's own way to run without a console: with one it waits for keys. And .NET newer than the one it was made for will do
    std::vector<std::wstring> v; wchar_t* all = GetEnvironmentStringsW(); for (const wchar_t* e = all; e && *e; e += wcslen(e) + 1) v.push_back(e); if (all) FreeEnvironmentStringsW(all);
    auto set = [&](const std::wstring& k, const wchar_t* value) { std::erase_if(v, [&](const std::wstring& e) { return e.size() > k.size() && e[k.size()] == L'=' && !_wcsnicmp(e.c_str(), k.c_str(), k.size()); }); v.push_back(k + L"=" + value); };
    set(L"DOTNET_RUNNING_IN_CONTAINER", L"true"); set(L"DOTNET_ROLL_FORWARD", L"Major");
    std::sort(v.begin(), v.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; }); std::vector<wchar_t> r; for (auto& e : v) { r.insert(r.end(), e.begin(), e.end()); r.push_back(0); } r.push_back(0); return r;
}
DWORD spawn(HANDLE j, const fs::path& root, const Program& p) { // 0, or Windows' error. Born inside the job, and given nothing of ours but the two files
    std::error_code ec; fs::create_directories(root / "userdata", ec); SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, TRUE };
    Handle none(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr)), log(CreateFileW((root / "userdata" / p.log).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!log) log.h = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    SIZE_T n = 0; InitializeProcThreadAttributeList(nullptr, 2, 0, &n); std::vector<char> b(n); STARTUPINFOEXW si{}; si.StartupInfo.cb = sizeof si; si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(b.data());
    if (!InitializeProcThreadAttributeList(si.lpAttributeList, 2, 0, &n)) return GetLastError();
    HANDLE give[2] = { none.h, log.h }; DWORD err = 0; PROCESS_INFORMATION pi{}; auto env = environment(); const fs::path program = exe(root, p); std::wstring line = L"\"" + program.wstring() + L"\"";
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES; si.StartupInfo.hStdInput = none.h; si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = log.h;
    if (!UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, sizeof give, nullptr, nullptr) || !UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &j, sizeof j, nullptr, nullptr)
        || !CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT, env.data(), program.parent_path().c_str(), &si.StartupInfo, &pi)) err = GetLastError();
    DeleteProcThreadAttributeList(si.lpAttributeList); if (!err) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } return err;
}
std::string narrow(const std::wstring& w) { const auto u = fs::path(w).u8string(); return { reinterpret_cast<const char*>(u.data()), u.size() }; }

std::string bring_up(HANDLE j, const fs::path& root) { // with the start mutex held. Empty: both programs run
    if (running(j, root, kPrograms[0]) && running(j, root, kPrograms[1])) { kz_log("server: another K2XPC has it running"); return {}; }
    if (!job_pids(j).empty()) { TerminateJobObject(j, 1); for (int i = 0; i < 50 && !job_pids(j).empty(); i++) Sleep(100); } // half of it is left
    for (const Program& p : kPrograms) for (int port : p.ports) {
        DWORD who = 0; for (int i = 0; i < 30 && (who = listener(port + port_shift())); i++) Sleep(100); // one that is just ending gets three seconds
        if (who) { const std::wstring w = fs::path(image(who)).filename().wstring(); return "Port " + std::to_string(port + port_shift()) + " is in use by " + (w.empty() ? "another program" : narrow(w)) + ". Close it, then start the server again."; }
    }
    for (const Program& p : kPrograms) if (const DWORD e = spawn(j, root, p)) return narrow(p.name) + ".exe could not be started (Windows error " + std::to_string(e) + ").";
    return {};
}
void work(fs::path root, unsigned me) {
    auto current = [&] { return serial == me; };
    auto finish = [&](ServerState s, const std::string& why) { // the job goes with a failure, and with it what is left of the server
        std::shared_ptr<Handle> old; { std::lock_guard g(state_lock); if (!current()) return; reason = why; state = s; if (s == ServerState::failed) old.swap(job); } kz_log("server: %s", s == ServerState::on ? "ready" : why.c_str()); };
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa); Handle gate(CreateMutexW(nullptr, FALSE, object_name(root, L"start").c_str()));
    for (int i = 0; i < 80 && current() && Job::held; i++) Sleep(100); if (!current()) return; // stopped and started again: the old server ends first, or this would find it and keep it
    auto j = std::make_shared<Job>(CreateJobObjectW(nullptr, object_name(root, L"job").c_str()));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!gate || !*j || !SetInformationJobObject(j->h, JobObjectExtendedLimitInformation, &li, sizeof li)) return finish(ServerState::failed, "The server could not be started (Windows error " + std::to_string(GetLastError()) + ").");
    { std::lock_guard g(state_lock); if (!current()) return; job = j; }
    std::string why; { Lock l(gate.h, 60000); if (!current()) return; why = l.got ? bring_up(j->h, root) : "Another K2XPC is busy with the server. Try again."; }
    if (!why.empty()) { j.reset(); return finish(ServerState::failed, why); }
    const ULONGLONG t0 = GetTickCount64(); bool on = false;
    while (current()) {
        const Program* gone = nullptr; for (const Program& p : kPrograms) if (!gone && !running(j->h, root, p)) gone = &p;
        if (gone) { // unless another K2XPC is starting it anew right now
            { Lock l(gate.h, 10000); gone = nullptr; for (const Program& p : kPrograms) if (!gone && !running(j->h, root, p)) gone = &p; }
            if (gone) { j.reset(); return finish(ServerState::failed, std::string(on ? "The server has stopped" : "The server stopped while starting") + " (" + narrow(gone->name) + "). userdata\\" + narrow(gone->log) + " has the details."); }
        }
        if (!on && all_answer(j->h)) { on = true; finish(ServerState::on, ""); }
        if (!on && GetTickCount64() - t0 > kStartLimit) { j.reset(); return finish(ServerState::failed, "The server does not answer after a minute. userdata\\server_horizon.log and server_svo.log have the details."); }
        for (int i = on ? 10 : 2; i-- && current();) Sleep(100);
    }
}
}

bool local_server_installed(const fs::path& root) { std::error_code ec; return fs::is_regular_file(exe(root, kPrograms[0]), ec) && fs::is_regular_file(exe(root, kPrograms[1]), ec); }
fs::path local_server_certificate(const fs::path& root) { return root / "server/SVO/static/SSL/MultiServer_rootca.pem"; }
bool local_server_elsewhere(const fs::path& root) {
    if (Job::held) return false; Handle j(OpenJobObjectW(JOB_OBJECT_QUERY, FALSE, object_name(root, L"job").c_str()));
    return j && running(j.h, root, kPrograms[0]) && running(j.h, root, kPrograms[1]);
}
bool local_server_older(const fs::path& root, const fs::path& file) {
    WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &a)) return false;
    Handle j(OpenJobObjectW(JOB_OBJECT_QUERY, FALSE, object_name(root, L"job").c_str())); if (!j) return false;
    for (DWORD id : job_pids(j.h)) { Handle p(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id)); FILETIME born, x, y, z; if (p && GetProcessTimes(p.h, &born, &x, &y, &z) && CompareFileTime(&born, &a.ftLastWriteTime) < 0) return true; }
    return false;
}
ServerState local_server_state(std::string* why) { const ServerState s = state; if (why) { std::lock_guard g(state_lock); *why = s == ServerState::failed ? reason : ""; } return s; }
void local_server_start(const fs::path& given) {
    std::error_code ec; const fs::path root = fs::absolute(given, ec).make_preferred(); std::shared_ptr<Handle> old; std::lock_guard g(state_lock);
    const ServerState s = state; if ((s == ServerState::starting || s == ServerState::on) && used_root == root) return;
    old.swap(job); used_root = root; reason.clear(); const unsigned me = ++serial; if (!local_server_installed(root)) { state = ServerState::missing; return; }
    state = ServerState::starting; std::thread(work, root, me).detach();
}
void local_server_stop() { std::shared_ptr<Handle> old; std::lock_guard g(state_lock); serial++; old.swap(job); reason.clear(); state = ServerState::off; }
