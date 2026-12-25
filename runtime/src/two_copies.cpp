// Two players on this PC, each with a K2XPC: a controller belongs to the one whose window is in front. Alone, K2XPC reads controllers whatever is in front, as always.
// Each copy holds a mutex with a number of its own, from the launcher on; Windows lets go of it with the program.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <string>
void pad_rumble_stop(); // input.cpp

static std::atomic<int> copy_no{ -1 };
static std::wstring copy_name(int n) { return L"Local\\K2XPC-copy-" + std::to_wstring(n); }
void pad_two_copies() { for (int n = 0; n < 8 && copy_no < 0; n++) if (HANDLE h = CreateMutexW(nullptr, FALSE, copy_name(n).c_str()); h && GetLastError() != ERROR_ALREADY_EXISTS) copy_no = n; else if (h) CloseHandle(h); }
bool pad_mine() {
    static std::atomic<uint64_t> next; static std::atomic<bool> other, mine{ true }; const int own = copy_no; if (own < 0) return true;
    if (const uint64_t t = GetTickCount64(); t >= next) { next = t + 1000; bool o = false; for (int n = 0; n < 8 && !o; n++) if (n != own) if (HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, copy_name(n).c_str())) { o = true; CloseHandle(h); } other = o; }
    DWORD pid = 0; if (other) GetWindowThreadProcessId(GetForegroundWindow(), &pid); const bool m = !other || pid == GetCurrentProcessId();
    if (mine.exchange(m) && !m) pad_rumble_stop(); return m;
}
