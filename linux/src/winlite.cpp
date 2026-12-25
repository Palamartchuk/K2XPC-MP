// See windows.h in linux/include/winlite.
#include "windows.h"
#include <atomic>
#include <cerrno>
#include <climits>
#include <condition_variable>
#include <csignal>
#include <fcntl.h>
#include <linux/futex.h>
#include <linux/membarrier.h>
#include <map>
#include <mutex>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/ucontext.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

static thread_local DWORD last_error; DWORD GetLastError() { return last_error; } void SetLastError(DWORD e) { last_error = e; }
static BOOL from_errno() {
    switch (errno) { case 0: last_error = 0; break; case ENOENT: last_error = ERROR_FILE_NOT_FOUND; break; case ENOTDIR: last_error = ERROR_PATH_NOT_FOUND; break; case EACCES: case EPERM: case EROFS: case EISDIR: last_error = ERROR_ACCESS_DENIED; break; case EEXIST: last_error = ERROR_ALREADY_EXISTS; break; case ENOTEMPTY: last_error = ERROR_DIR_NOT_EMPTY; break;
        case ENOSPC: case EDQUOT: last_error = ERROR_DISK_FULL; break; case EFAULT: last_error = ERROR_NOACCESS; break; case ENOMEM: last_error = ERROR_NOT_ENOUGH_MEMORY; break; case EINVAL: last_error = ERROR_INVALID_PARAMETER; break; case ENAMETOOLONG: last_error = ERROR_INVALID_NAME; break; case EBADF: last_error = ERROR_INVALID_HANDLE; break; default: last_error = ERROR_IO_DEVICE; }
    return FALSE;
}

// ---- text
static void put_utf8(std::string& o, uint32_t c) {
    if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); } else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    else { o += (char)(0xF0 | (c >> 18 & 7)); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
}
std::string narrow(const wchar_t* s, size_t n) { std::string o; for (size_t i = 0; i < n && (n != (size_t)-1 || s[i]); i++) put_utf8(o, (uint32_t)s[i]); return o; }
static std::wstring widen_utf8(const char* s, size_t n) {
    std::wstring o; for (size_t i = 0; i < n;) { const unsigned char c = (unsigned char)s[i]; int k = c < 0x80 ? 0 : c >> 5 == 6 ? 1 : c >> 4 == 14 ? 2 : c >> 3 == 30 ? 3 : -1; if (k < 0 || i + k >= n + (k == 0)) { o += (wchar_t)0xFFFD; i++; continue; }
        uint32_t v = k == 0 ? c : c & (0x3F >> k); bool ok = true; for (int j = 1; j <= k; j++) { const unsigned char d = (unsigned char)s[i + j]; ok &= (d & 0xC0) == 0x80; v = v << 6 | (d & 63); } if (!ok) { o += (wchar_t)0xFFFD; i++; continue; } o += (wchar_t)v; i += k + 1; }
    return o;
}
int MultiByteToWideChar(UINT, DWORD, const char* s, int n, wchar_t* o, int room) { const std::wstring w = widen_utf8(s, n < 0 ? strlen(s) + 1 : (size_t)n); if (!room) return (int)w.size(); if ((int)w.size() > room) { last_error = 122; return 0; } memcpy(o, w.data(), w.size() * sizeof(wchar_t)); return (int)w.size(); }
int WideCharToMultiByte(UINT, DWORD, const wchar_t* s, int n, char* o, int room, const char*, BOOL*) { const std::string t = narrow(s, n < 0 ? wcslen(s) + 1 : (size_t)n); if (!room) return (int)t.size(); if ((int)t.size() > room) { last_error = 122; return 0; } memcpy(o, t.data(), t.size()); return (int)t.size(); }
int _putenv_s(const char* k, const char* v) { return *v ? setenv(k, v, 1) : unsetenv(k); } // an empty value removes it, as Microsoft's does
const wchar_t* _wgetenv(const wchar_t* k) { static std::mutex m; static std::map<std::string, std::wstring> kept; const std::string n = narrow(k); const char* v = getenv(n.c_str()); if (!v) return nullptr; std::lock_guard g(m); auto& w = kept[n]; const std::wstring now = widen_utf8(v, strlen(v)); if (w != now) w = now; return w.c_str(); }
FILE* _wfopen(const char* p, const wchar_t* m) { return fopen(p, narrow(m).c_str()); } FILE* _wfopen(const wchar_t* p, const wchar_t* m) { return fopen(narrow(p).c_str(), narrow(m).c_str()); }

// ---- clocks
static uint64_t mono_ns() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }
BOOL QueryPerformanceCounter(LARGE_INTEGER* t) { t->QuadPart = (LONGLONG)(mono_ns() / 100); return TRUE; } BOOL QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; return TRUE; }
ULONGLONG GetTickCount64() { return mono_ns() / 1000000; } DWORD GetTickCount() { return (DWORD)GetTickCount64(); }
static void sharp_timers() { static thread_local bool done; if (!done) { done = true; prctl(PR_SET_TIMERSLACK, 1ul); } } // without it a sleep ends up to 50 us late
static void sleep_until(uint64_t ns) { sharp_timers(); timespec t{ (time_t)(ns / 1000000000ull), (long)(ns % 1000000000ull) }; while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr) == EINTR) {} }
void Sleep(DWORD ms) { if (!ms) { sched_yield(); return; } if (ms == INFINITE) for (;;) pause(); sleep_until(mono_ns() + ms * 1000000ull); }
BOOL SwitchToThread() { sched_yield(); return TRUE; }
static constexpr int64_t EPOCH = 116444736000000000ll; // 1601 to 1970, in 100 ns
static FILETIME ft(int64_t s, long ns) { const uint64_t v = (uint64_t)(s * 10000000 + ns / 100 + EPOCH); return { (DWORD)v, (DWORD)(v >> 32) }; } static int64_t ft_100ns(const FILETIME& f) { return (int64_t)((uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime) - EPOCH; }
void GetSystemTimePreciseAsFileTime(FILETIME* t) { timespec s; clock_gettime(CLOCK_REALTIME, &s); *t = ft(s.tv_sec, s.tv_nsec); }
static void put(SYSTEMTIME* o, const tm& t, int ms) { *o = { (WORD)(t.tm_year + 1900), (WORD)(t.tm_mon + 1), (WORD)t.tm_wday, (WORD)t.tm_mday, (WORD)t.tm_hour, (WORD)t.tm_min, (WORD)t.tm_sec, (WORD)ms }; }
void GetLocalTime(SYSTEMTIME* t) { timespec s; clock_gettime(CLOCK_REALTIME, &s); tm l; localtime_r(&s.tv_sec, &l); put(t, l, (int)(s.tv_nsec / 1000000)); } void GetSystemTime(SYSTEMTIME* t) { timespec s; clock_gettime(CLOCK_REALTIME, &s); tm l; gmtime_r(&s.tv_sec, &l); put(t, l, (int)(s.tv_nsec / 1000000)); }
BOOL FileTimeToSystemTime(const FILETIME* f, SYSTEMTIME* o) { const int64_t v = ft_100ns(*f); const time_t s = (time_t)(v >= 0 ? v / 10000000 : -((-v + 9999999) / 10000000)); tm t; if (!gmtime_r(&s, &t)) return FALSE; put(o, t, (int)((v - (int64_t)s * 10000000) / 10000)); return TRUE; }
static time_t utc_of(const SYSTEMTIME& s) { tm t{}; t.tm_year = s.wYear - 1900; t.tm_mon = s.wMonth - 1; t.tm_mday = s.wDay; t.tm_hour = s.wHour; t.tm_min = s.wMinute; t.tm_sec = s.wSecond; return timegm(&t); }
BOOL SystemTimeToFileTime(const SYSTEMTIME* s, FILETIME* f) { if (s->wMonth < 1 || s->wMonth > 12 || s->wDay < 1 || s->wDay > 31 || s->wHour > 23 || s->wMinute > 59 || s->wSecond > 59) { last_error = ERROR_INVALID_PARAMETER; return FALSE; } *f = ft(utc_of(*s), s->wMilliseconds * 1000000l); return TRUE; }
DWORD GetTimeZoneInformation(TIME_ZONE_INFORMATION* z) { // Bias: minutes to add to local time to get UTC, without summer time
    memset(z, 0, sizeof *z); const time_t now = time(nullptr); tm l; localtime_r(&now, &l); const long off = l.tm_gmtoff / 60; z->Bias = (LONG)-(off - (l.tm_isdst > 0 ? 60 : 0)); z->DaylightBias = -60; return l.tm_isdst > 0 ? TIME_ZONE_ID_DAYLIGHT : TIME_ZONE_ID_STANDARD;
}
BOOL SystemTimeToTzSpecificLocalTime(const TIME_ZONE_INFORMATION*, const SYSTEMTIME* u, SYSTEMTIME* o) { const time_t s = utc_of(*u); tm l; if (!localtime_r(&s, &l)) return FALSE; put(o, l, u->wMilliseconds); return TRUE; }

// ---- futex
static long futex(volatile void* a, int op, uint32_t v, const timespec* t = nullptr) { return syscall(SYS_futex, a, op | FUTEX_PRIVATE_FLAG, v, t, nullptr, 0); }
BOOL WaitOnAddress(volatile void* a, void* unlike, SIZE_T n, DWORD ms) { // may also return early, as Windows' does: callers look again
    if (n != 4) { fprintf(stderr, "WaitOnAddress: %zu bytes are not supported\n", (size_t)n); abort(); }
    sharp_timers(); timespec t{ (time_t)(ms / 1000), (long)(ms % 1000) * 1000000l }; if (futex(a, FUTEX_WAIT, *(uint32_t*)unlike, ms == INFINITE ? nullptr : &t) == -1 && errno == ETIMEDOUT) { last_error = ERROR_TIMEOUT; return FALSE; } return TRUE;
}
void WakeByAddressSingle(void* a) { futex(a, FUTEX_WAKE, 1); } void WakeByAddressAll(void* a) { futex(a, FUTEX_WAKE, INT_MAX); }
void FlushProcessWriteBuffers() { static const bool ok = syscall(SYS_membarrier, MEMBARRIER_CMD_REGISTER_PRIVATE_EXPEDITED, 0, 0) == 0; if (!ok || syscall(SYS_membarrier, MEMBARRIER_CMD_PRIVATE_EXPEDITED, 0, 0)) { fprintf(stderr, "membarrier is not available on this Linux: version 4.14 or newer is needed\n"); abort(); } }
// A lock of one word: 0 free, 1 held, 2 held and somebody waits. Usable inside a fault handler, which a pthread mutex is not promised to be.
void AcquireSRWLockExclusive(SRWLOCK* l) { int c = 0; if (__atomic_compare_exchange_n(&l->word, &c, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return; for (int i = 0; i < 100; i++) { _mm_pause(); c = 0; if (!__atomic_load_n(&l->word, __ATOMIC_RELAXED) && __atomic_compare_exchange_n(&l->word, &c, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return; } while (__atomic_exchange_n(&l->word, 2, __ATOMIC_ACQUIRE)) futex(&l->word, FUTEX_WAIT, 2); }
void ReleaseSRWLockExclusive(SRWLOCK* l) { if (__atomic_exchange_n(&l->word, 0, __ATOMIC_RELEASE) == 2) futex(&l->word, FUTEX_WAKE, 1); }
BOOL SleepConditionVariableSRW(CONDITION_VARIABLE* c, SRWLOCK* l, DWORD ms, ULONG) { const int seen = __atomic_load_n(&c->word, __ATOMIC_ACQUIRE); ReleaseSRWLockExclusive(l); timespec t{ (time_t)(ms / 1000), (long)(ms % 1000) * 1000000l }; const bool late = futex(&c->word, FUTEX_WAIT, (uint32_t)seen, ms == INFINITE ? nullptr : &t) == -1 && errno == ETIMEDOUT; AcquireSRWLockExclusive(l); if (late) last_error = ERROR_TIMEOUT; return !late; }
void WakeAllConditionVariable(CONDITION_VARIABLE* c) { __atomic_fetch_add(&c->word, 1, __ATOMIC_RELEASE); futex(&c->word, FUTEX_WAKE, INT_MAX); }

// ---- handles
namespace {
struct Object { virtual ~Object() = default; virtual DWORD wait(DWORD) { last_error = ERROR_INVALID_HANDLE; return WAIT_FAILED; } };
struct Event final : Object { std::mutex m; std::condition_variable cv; bool set, manual; DWORD wait(DWORD ms) override { std::unique_lock l(m); auto on = [&] { return set; }; if (ms == INFINITE) cv.wait(l, on); else if (!cv.wait_for(l, std::chrono::milliseconds(ms), on)) return WAIT_TIMEOUT; if (!manual) set = false; return WAIT_OBJECT_0; } };
struct Timer final : Object { std::atomic<uint64_t> due{ 0 }; DWORD wait(DWORD ms) override { const uint64_t d = due, end = ms == INFINITE ? ~0ull : mono_ns() + ms * 1000000ull; if (d > end) { sleep_until(end); return WAIT_TIMEOUT; } if (d > mono_ns()) sleep_until(d); return WAIT_OBJECT_0; } }; // one waiter, after it was set: all the runtime needs
struct File final : Object { int fd; explicit File(int f) : fd(f) {} ~File() override { close(fd); } };
struct Shared { std::atomic<uint32_t> ended{ 0 }; std::atomic<int> refs{ 2 }; void drop() { if (!--refs) delete this; } };
struct Thread final : Object { Shared* s; explicit Thread(Shared* x) : s(x) {} ~Thread() override { s->drop(); } DWORD wait(DWORD ms) override { const uint64_t end = ms == INFINITE ? ~0ull : mono_ns() + ms * 1000000ull; for (;;) { if (s->ended) return WAIT_OBJECT_0; const uint64_t now = mono_ns(); if (now >= end) return WAIT_TIMEOUT; uint32_t no = 0; WaitOnAddress(&s->ended, &no, 4, ms == INFINITE ? INFINITE : (DWORD)((end - now) / 1000000 + 1)); } } };
struct Start { unsigned (*fn)(void*); void* arg; Shared* s; };
}
static thread_local Shared* tl_thread;
static bool real(HANDLE h) { return h && (LONG_PTR)h != -1 && (LONG_PTR)h != -2; }
BOOL CloseHandle(HANDLE h) { if (!real(h)) return FALSE; delete (Object*)h; return TRUE; } DWORD WaitForSingleObject(HANDLE h, DWORD ms) { if (!real(h)) { last_error = ERROR_INVALID_HANDLE; return WAIT_FAILED; } return ((Object*)h)->wait(ms); }
HANDLE CreateEventW(void*, BOOL manual, BOOL set, LPCWSTR) { auto* e = new Event; e->set = set; e->manual = manual; return (HANDLE)(Object*)e; } BOOL SetEvent(HANDLE h) { auto& e = *static_cast<Event*>((Object*)h); { std::lock_guard g(e.m); e.set = true; } if (e.manual) e.cv.notify_all(); else e.cv.notify_one(); return TRUE; } BOOL ResetEvent(HANDLE h) { auto& e = *static_cast<Event*>((Object*)h); std::lock_guard g(e.m); e.set = false; return TRUE; }
HANDLE CreateWaitableTimerExW(void*, LPCWSTR, DWORD, DWORD) { return (HANDLE)(Object*)new Timer; } BOOL SetWaitableTimer(HANDLE h, const LARGE_INTEGER* d, LONG, void*, void*, BOOL) { if (d->QuadPart > 0) { last_error = ERROR_INVALID_PARAMETER; return FALSE; } static_cast<Timer*>((Object*)h)->due = mono_ns() + (uint64_t)-d->QuadPart * 100; return TRUE; }

// ---- threads
void winlite_fault_stack() { static thread_local bool done; if (done) return; done = true; constexpr size_t N = 256 << 10; void* p = mmap(nullptr, N, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) return; stack_t s{}; s.ss_sp = p; s.ss_size = N; sigaltstack(&s, nullptr); }
static void ended() { if (Shared* s = tl_thread) { tl_thread = nullptr; s->ended = 1; WakeByAddressAll(&s->ended); s->drop(); } }
static void* thread_begin(void* p) { const Start st = *(Start*)p; delete (Start*)p; tl_thread = st.s; winlite_fault_stack(); st.fn(st.arg); ended(); return nullptr; }
uintptr_t _beginthreadex(void*, unsigned stack, unsigned (*fn)(void*), void* arg, unsigned, unsigned*) {
    auto* s = new Shared; pthread_attr_t a; pthread_attr_init(&a); if (stack) pthread_attr_setstacksize(&a, stack); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); pthread_t t; auto* st = new Start{ fn, arg, s }; const int e = pthread_create(&t, &a, thread_begin, st); pthread_attr_destroy(&a);
    if (e) { errno = e; from_errno(); delete st; delete s; return 0; } return (uintptr_t)(Object*)new Thread(s);
}
void _endthreadex(unsigned) { ended(); for (;;) syscall(SYS_exit, 0); } // without unwinding the guest's frames, as on Windows. The stack of a thread that ends this way stays mapped; the engine ends a handful
DWORD GetCurrentThreadId() { static thread_local const DWORD id = (DWORD)syscall(SYS_gettid); return id; } DWORD GetCurrentProcessId() { return (DWORD)getpid(); } DWORD GetCurrentProcessorNumber() { return (DWORD)sched_getcpu(); }
// Raising a thread above the others needs rights a player does not have (RLIMIT_NICE), and one that was lowered cannot come back. So only what is meant to stay in the background is lowered.
BOOL SetThreadPriority(HANDLE h, int p) { if (h != GetCurrentThread() || p >= 0) return TRUE; return !setpriority(PRIO_PROCESS, (id_t)GetCurrentThreadId(), p <= THREAD_PRIORITY_LOWEST ? 10 : 5); }
LONG SetThreadDescription(HANDLE h, LPCWSTR n) { if (h == GetCurrentThread()) { std::string s = narrow(n); s.resize(std::min<size_t>(s.size(), 15)); prctl(PR_SET_NAME, s.c_str()); } return 0; }
BOOL SetThreadStackGuarantee(ULONG*) { winlite_fault_stack(); return TRUE; }
BOOL TerminateProcess(HANDLE, UINT c) { fflush(nullptr); _exit((int)c); }
BOOL GetProcessAffinityMask(HANDLE, DWORD_PTR* p, DWORD_PTR* s) { cpu_set_t c; CPU_ZERO(&c); sched_getaffinity(0, sizeof c, &c); DWORD_PTR m = 0; for (int i = 0; i < 64; i++) if (CPU_ISSET(i, &c)) m |= 1ull << i; *p = *s = m; return TRUE; }
BOOL SetProcessAffinityMask(HANDLE, DWORD_PTR m) { cpu_set_t c; CPU_ZERO(&c); for (int i = 0; i < 64; i++) if (m >> i & 1) CPU_SET(i, &c); return !sched_setaffinity(0, sizeof c, &c); } // the calling thread and those it starts later: called before there are any

// ---- fibers: a switch keeps what the x86-64 calling convention calls the caller's own, and both floating point control words
struct Fiber { void* sp = nullptr; void* map = nullptr; size_t size = 0; void (*fn)(void*) = nullptr; void* arg = nullptr; };
static thread_local Fiber* tl_fiber;
extern "C" void winlite_switch(void** from, void* to);
__asm__(R"(
    .text
    .globl winlite_switch
    .hidden winlite_switch
    .type winlite_switch, @function
winlite_switch:
    .cfi_startproc
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $8, %rsp
    stmxcsr (%rsp)
    fnstcw 4(%rsp)
    movq %rsp, (%rdi)
    movq %rsi, %rsp
    ldmxcsr (%rsp)
    fldcw 4(%rsp)
    addq $8, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
    .cfi_endproc
    .size winlite_switch, . - winlite_switch
)");
__attribute__((noinline)) static Fiber*& cur_fiber() { __asm__ volatile(""); return tl_fiber; } // a fiber may go on on another thread: the thread's own place is looked up each time
static void fiber_begin() { Fiber* f = cur_fiber(); f->fn(f->arg); fprintf(stderr, "a fiber returned from its function\n"); abort(); }
void* ConvertThreadToFiberEx(void*, DWORD) { if (cur_fiber()) return cur_fiber(); return cur_fiber() = new Fiber; } BOOL ConvertFiberToThread() { Fiber*& f = cur_fiber(); if (!f) return FALSE; delete f; f = nullptr; return TRUE; } BOOL IsThreadAFiber() { return cur_fiber() != nullptr; } void* GetCurrentFiber() { return cur_fiber(); }
void* CreateFiberEx(SIZE_T, SIZE_T reserve, DWORD, void (*fn)(void*), void* arg) {
    auto* f = new Fiber; f->size = (reserve + 4095) & ~(size_t)4095; f->map = mmap(nullptr, f->size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_STACK, -1, 0); if (f->map == MAP_FAILED) { from_errno(); delete f; return nullptr; } mprotect(f->map, 4096, PROT_NONE); madvise(f->map, f->size, MADV_NOHUGEPAGE); f->fn = fn; f->arg = arg;
    void** sp = (void**)((char*)f->map + f->size); *--sp = nullptr; /* the return address of a function entered by a jump: the stack is 8 off 16 there */ *--sp = (void*)fiber_begin; for (int i = 0; i < 6; i++) *--sp = nullptr; --sp; ((uint32_t*)sp)[0] = 0x1F80; ((uint32_t*)sp)[1] = 0x37F; f->sp = sp; return f;
}
void DeleteFiber(void* p) { auto* f = (Fiber*)p; if (f->map) munmap(f->map, f->size); delete f; }
void SwitchToFiber(void* p) { Fiber* from = cur_fiber(), * to = (Fiber*)p; if (from == to) return; cur_fiber() = to; winlite_switch(&from->sp, to->sp); }

// ---- memory
static int prot_of(DWORD p) { switch (p & 0xFF) { case PAGE_READONLY: return PROT_READ; case PAGE_READWRITE: return PROT_READ | PROT_WRITE; case PAGE_EXECUTE_READ: return PROT_READ | PROT_EXEC; case PAGE_EXECUTE_READWRITE: return PROT_READ | PROT_WRITE | PROT_EXEC; default: return PROT_NONE; } }
static char* seen_base; static size_t seen_pages; static std::atomic<uint8_t>* seen; static std::mutex sizes_lock; static std::map<void*, size_t> sizes;
void winlite_watch_pages(void* base, SIZE_T n) { seen_pages = n >> 12; seen = (std::atomic<uint8_t>*)mmap(nullptr, seen_pages, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); seen_base = (char*)base; }
static bool ours(const void* a) { return seen && (const char*)a >= seen_base && (size_t)((const char*)a - seen_base) >> 12 < seen_pages; }
void winlite_pages_are(void* a, SIZE_T n, DWORD prot) { const size_t p = (size_t)((char*)a - seen_base) >> 12; memset((void*)(seen + p), (int)prot, (n + 4095) >> 12); }
void* VirtualAlloc(void* a, SIZE_T n, DWORD how, DWORD prot) {
    n = (n + 4095) & ~(SIZE_T)4095; if (a && how & MEM_COMMIT) { if (mprotect(a, n, prot_of(prot))) { from_errno(); return nullptr; } if (ours(a)) winlite_pages_are(a, n, prot); return a; }
    void* p = mmap(a, n, how & MEM_COMMIT ? prot_of(prot) : PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) { from_errno(); return nullptr; } std::lock_guard g(sizes_lock); sizes[p] = n; return p;
}
BOOL VirtualFree(void* a, SIZE_T n, DWORD how) {
    if (how & MEM_DECOMMIT) { n = (n + 4095) & ~(SIZE_T)4095; if (mmap(a, n, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) == MAP_FAILED) return from_errno(); if (ours(a)) winlite_pages_are(a, n, 0); return TRUE; } // fresh pages: they come back zeroed
    std::lock_guard g(sizes_lock); auto i = sizes.find(a); if (i == sizes.end()) { last_error = ERROR_INVALID_PARAMETER; return FALSE; } munmap(a, i->second); sizes.erase(i); return TRUE;
}
BOOL VirtualProtect(void* a, SIZE_T n, DWORD prot, DWORD* old) {
    if (!ours(a)) { if (old) *old = PAGE_READWRITE; return mprotect(a, n, prot_of(prot)) ? from_errno() : TRUE; }
    const size_t p = (size_t)((char*)a - seen_base) >> 12, e = p + ((n + 4095) >> 12); if (old) *old = seen[p]; for (size_t i = p; i < e; i++) if (!seen[i]) { last_error = 487; return FALSE; } // not committed
    if (mprotect(a, n, prot_of(prot))) return from_errno(); winlite_pages_are(a, n, prot); return TRUE;
}
SIZE_T VirtualQuery(const void* a, MEMORY_BASIC_INFORMATION* m, SIZE_T) {
    memset(m, 0, sizeof *m);
    if (ours(a)) { const size_t p = (size_t)((const char*)a - seen_base) >> 12; const uint8_t v = seen[p]; size_t e = p + 1; while (e < seen_pages && e - p < 65536 && seen[e] == v) e++; m->BaseAddress = seen_base + (p << 12); m->AllocationBase = seen_base; m->RegionSize = (e - p) << 12; m->State = v ? MEM_COMMIT : MEM_RESERVE; m->Protect = v; return sizeof *m; }
    FILE* f = fopen("/proc/self/maps", "r"); if (!f) return 0; char l[4400]; uintptr_t last = 0; const uintptr_t x = (uintptr_t)a; m->State = MEM_FREE; m->BaseAddress = (void*)(x & ~(uintptr_t)4095); m->RegionSize = 4096;
    while (fgets(l, sizeof l, f)) { unsigned long lo, hi; char r, w, xx; if (sscanf(l, "%lx-%lx %c%c%c", &lo, &hi, &r, &w, &xx) != 5) continue; if (x < lo) { m->RegionSize = lo - (uintptr_t)m->BaseAddress; break; } if (x < hi) { m->BaseAddress = m->AllocationBase = (void*)lo; m->RegionSize = hi - lo; m->State = r == '-' ? MEM_RESERVE : MEM_COMMIT; m->Protect = r == '-' ? PAGE_NOACCESS : xx == 'x' ? (w == 'w' ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ) : w == 'w' ? PAGE_READWRITE : PAGE_READONLY; break; } last = hi; }
    (void)last; fclose(f); return sizeof *m;
}

// ---- faults
static PVECTORED_EXCEPTION_HANDLER handlers[16]; static std::atomic<int> handler_n{ 0 }; static std::mutex handler_lock;
static void on_signal(int sig, siginfo_t* si, void* uc) {
    const int e = errno; auto& g = ((ucontext_t*)uc)->uc_mcontext.gregs; EXCEPTION_RECORD r{}; r.ExceptionAddress = (void*)g[REG_RIP]; EXCEPTION_POINTERS p{ &r, (CONTEXT*)uc };
    if (sig == SIGSEGV || sig == SIGBUS) {
        r.ExceptionCode = EXCEPTION_ACCESS_VIOLATION; r.NumberParameters = 2; r.ExceptionInformation[0] = g[REG_ERR] & 16 ? 8 : g[REG_ERR] & 2 ? 1 : 0; r.ExceptionInformation[1] = (ULONG_PTR)si->si_addr;
        const uintptr_t sp = (uintptr_t)g[REG_RSP], at = (uintptr_t)si->si_addr; if (!ours(si->si_addr) && at + 65536 > sp && at < sp + 65536 && g[REG_ERR] & 2) r.ExceptionCode = EXCEPTION_STACK_OVERFLOW; // next to the stack pointer, on a page that is not there
    } else r.ExceptionCode = sig == SIGFPE ? EXCEPTION_INT_DIVIDE_BY_ZERO : sig == SIGTRAP ? EXCEPTION_BREAKPOINT : EXCEPTION_ILLEGAL_INSTRUCTION;
    for (int i = 0, n = handler_n; i < n; i++) if (handlers[i](&p) == EXCEPTION_CONTINUE_EXECUTION) { errno = e; return; }
    fprintf(stderr, "\nFATAL: signal %d (%s) at %p, address %p\n", sig, strsignal(sig), r.ExceptionAddress, si->si_addr); fflush(nullptr); signal(sig, SIG_DFL); // it happens again, and the system deals with it
}
void* AddVectoredExceptionHandler(ULONG first, PVECTORED_EXCEPTION_HANDLER h) {
    std::lock_guard g(handler_lock); int n = handler_n; if (n == 16) return nullptr; if (first) { for (int i = n; i; i--) handlers[i] = handlers[i - 1]; handlers[0] = h; } else handlers[n] = h; handler_n = n + 1; winlite_fault_stack();
    if (!n) { struct sigaction a{}; a.sa_sigaction = on_signal; a.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER; sigemptyset(&a.sa_mask); for (int s : { SIGSEGV, SIGBUS, SIGILL, SIGFPE }) sigaction(s, &a, nullptr); } return (void*)h;
}

// ---- files
static int fd_of(HANDLE h) { return real(h) ? static_cast<File*>((Object*)h)->fd : -1; }
HANDLE CreateFileW(const char* p, DWORD access, DWORD, void*, DWORD how, DWORD, HANDLE) {
    int f = O_CLOEXEC | (access & GENERIC_WRITE ? (access & GENERIC_READ ? O_RDWR : O_WRONLY) : O_RDONLY); switch (how) { case CREATE_NEW: f |= O_CREAT | O_EXCL; break; case CREATE_ALWAYS: f |= O_CREAT | O_TRUNC; break; case OPEN_ALWAYS: f |= O_CREAT; break; case TRUNCATE_EXISTING: f |= O_TRUNC; break; default: break; }
    const int fd = open(p, f, 0644); if (fd < 0) { from_errno(); return INVALID_HANDLE_VALUE; } struct stat s; if (!fstat(fd, &s) && S_ISDIR(s.st_mode)) { close(fd); last_error = ERROR_ACCESS_DENIED; return INVALID_HANDLE_VALUE; } last_error = 0; return (HANDLE)(Object*)new File(fd);
}
static DWORD attributes(const struct stat& s) { return S_ISDIR(s.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL | (s.st_mode & S_IWUSR ? 0 : FILE_ATTRIBUTE_READONLY); }
BOOL DeleteFileW(const char* p) { return unlink(p) ? from_errno() : TRUE; } BOOL CreateDirectoryW(const char* p, void*) { return mkdir(p, 0755) ? from_errno() : TRUE; } BOOL RemoveDirectoryW(const char* p) { return rmdir(p) ? from_errno() : TRUE; }
DWORD GetFileAttributesW(const char* p) { struct stat s; if (stat(p, &s)) { from_errno(); return INVALID_FILE_ATTRIBUTES; } return attributes(s); }
template <class T> static void times(T& o, const struct stat& s) { o.dwFileAttributes = attributes(s); o.ftCreationTime = ft(std::min(s.st_mtim.tv_sec, s.st_ctim.tv_sec), 0); o.ftLastAccessTime = ft(s.st_atim.tv_sec, s.st_atim.tv_nsec); o.ftLastWriteTime = ft(s.st_mtim.tv_sec, s.st_mtim.tv_nsec); o.nFileSizeHigh = (DWORD)((uint64_t)s.st_size >> 32); o.nFileSizeLow = (DWORD)s.st_size; }
BOOL GetFileAttributesExW(const char* p, GET_FILEEX_INFO_LEVELS, void* d) { struct stat s; if (stat(p, &s)) return from_errno(); times(*(WIN32_FILE_ATTRIBUTE_DATA*)d, s); return TRUE; }
BOOL GetFileInformationByHandle(HANDLE h, BY_HANDLE_FILE_INFORMATION* i) { struct stat s; if (fstat(fd_of(h), &s)) return from_errno(); memset(i, 0, sizeof *i); times(*i, s); i->nNumberOfLinks = (DWORD)s.st_nlink; i->nFileIndexHigh = (DWORD)(s.st_ino >> 32); i->nFileIndexLow = (DWORD)s.st_ino; return TRUE; }
BOOL GetDiskFreeSpaceExW(const char* p, ULARGE_INTEGER* mine, ULARGE_INTEGER* all, ULARGE_INTEGER* fr) { struct statvfs s; if (statvfs(p, &s)) return from_errno(); if (mine) mine->QuadPart = (uint64_t)s.f_bavail * s.f_frsize; if (all) all->QuadPart = (uint64_t)s.f_blocks * s.f_frsize; if (fr) fr->QuadPart = (uint64_t)s.f_bfree * s.f_frsize; return TRUE; }
BOOL MoveFileExW(const char* a, const char* b, DWORD f) { if (!(f & MOVEFILE_REPLACE_EXISTING) && !access(b, F_OK)) { last_error = ERROR_ALREADY_EXISTS; return FALSE; } if (rename(a, b)) return from_errno(); if (f & MOVEFILE_WRITE_THROUGH) { std::string d = b; const size_t s = d.rfind('/'); d = s == d.npos ? "." : d.substr(0, s + 1); if (const int fd = open(d.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); fd >= 0) { fsync(fd); close(fd); } } return TRUE; }
BOOL CopyFileW(const char* a, const char* b, BOOL keep) {
    const int i = open(a, O_RDONLY | O_CLOEXEC); if (i < 0) return from_errno(); const int o = open(b, O_WRONLY | O_CREAT | O_CLOEXEC | (keep ? O_EXCL : O_TRUNC), 0644); if (o < 0) { from_errno(); close(i); return FALSE; }
    static thread_local char buf[1 << 16]; bool ok = true; for (;;) { const ssize_t n = read(i, buf, sizeof buf); if (n < 0 && errno == EINTR) continue; if (n < 0) { from_errno(); ok = false; } if (n <= 0) break; for (ssize_t k = 0; ok && k < n;) { const ssize_t w = write(o, buf + k, (size_t)(n - k)); if (w < 0 && errno == EINTR) continue; if (w <= 0) { from_errno(); ok = false; } else k += w; } if (!ok) break; }
    struct stat s; if (ok && !fstat(i, &s)) { const timespec t[2] = { s.st_atim, s.st_mtim }; futimens(o, t); } close(i); if (close(o)) { from_errno(); ok = false; } if (!ok) unlink(b); return ok;
}
#define WIDE(ret, name, sig, args) ret name sig { return name args; }
HANDLE CreateFileW(const wchar_t* p, DWORD a, DWORD s, void* x, DWORD h, DWORD f, HANDLE t) { return CreateFileW(narrow(p).c_str(), a, s, x, h, f, t); } BOOL DeleteFileW(const wchar_t* p) { return DeleteFileW(narrow(p).c_str()); } BOOL CreateDirectoryW(const wchar_t* p, void* x) { return CreateDirectoryW(narrow(p).c_str(), x); } BOOL RemoveDirectoryW(const wchar_t* p) { return RemoveDirectoryW(narrow(p).c_str()); }
DWORD GetFileAttributesW(const wchar_t* p) { return GetFileAttributesW(narrow(p).c_str()); } BOOL GetFileAttributesExW(const wchar_t* p, GET_FILEEX_INFO_LEVELS l, void* d) { return GetFileAttributesExW(narrow(p).c_str(), l, d); } BOOL GetDiskFreeSpaceExW(const wchar_t* p, ULARGE_INTEGER* a, ULARGE_INTEGER* b, ULARGE_INTEGER* c) { return GetDiskFreeSpaceExW(narrow(p).c_str(), a, b, c); }
BOOL MoveFileExW(const wchar_t* a, const wchar_t* b, DWORD f) { return MoveFileExW(narrow(a).c_str(), narrow(b).c_str(), f); } BOOL CopyFileW(const wchar_t* a, const wchar_t* b, BOOL k) { return CopyFileW(narrow(a).c_str(), narrow(b).c_str(), k); }
// All or nothing, as on Windows: read() fills the pages it may write to and stops at the first one that is protected; then the whole call fails here, and the caller begins it again (fs.cpp).
BOOL ReadFile(HANDLE h, void* b, DWORD n, DWORD* done, void*) { DWORD k = 0; if (done) *done = 0; while (k < n) { const ssize_t r = read(fd_of(h), (char*)b + k, n - k); if (r < 0) { if (errno == EINTR) continue; return from_errno(); } if (!r) break; k += (DWORD)r; } if (done) *done = k; return TRUE; }
BOOL WriteFile(HANDLE h, const void* b, DWORD n, DWORD* done, void*) { DWORD k = 0; if (done) *done = 0; while (k < n) { const ssize_t r = write(fd_of(h), (const char*)b + k, n - k); if (r < 0) { if (errno == EINTR) continue; return from_errno(); } k += (DWORD)r; } if (done) *done = k; return TRUE; }
BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER d, LARGE_INTEGER* at, DWORD from) { const off_t r = lseek(fd_of(h), d.QuadPart, from == FILE_BEGIN ? SEEK_SET : from == FILE_CURRENT ? SEEK_CUR : SEEK_END); if (r < 0) return from_errno(); if (at) at->QuadPart = r; return TRUE; }
BOOL SetEndOfFile(HANDLE h) { const int f = fd_of(h); const off_t at = lseek(f, 0, SEEK_CUR); return at < 0 || ftruncate(f, at) ? from_errno() : TRUE; } BOOL FlushFileBuffers(HANDLE h) { return fsync(fd_of(h)) ? from_errno() : TRUE; } BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER* n) { struct stat s; if (fstat(fd_of(h), &s)) return from_errno(); n->QuadPart = s.st_size; return TRUE; }
BOOL SetFileTime(HANDLE h, const FILETIME*, const FILETIME* r, const FILETIME* w) { auto one = [](const FILETIME* f) { timespec t{ 0, UTIME_OMIT }; if (f) { const int64_t v = ft_100ns(*f); t.tv_sec = v / 10000000; t.tv_nsec = v % 10000000 * 100; } return t; }; const timespec t[2] = { one(r), one(w) }; return futimens(fd_of(h), t) ? from_errno() : TRUE; }

// ---- the machine's memory, and being asked to stop
BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX* m) { FILE* f = fopen("/proc/meminfo", "r"); if (!f) return FALSE; char l[200]; unsigned long long v; m->ullTotalPhys = m->ullAvailPhys = 0; while (fgets(l, sizeof l, f)) { if (sscanf(l, "MemTotal: %llu", &v) == 1) m->ullTotalPhys = v << 10; if (sscanf(l, "MemAvailable: %llu", &v) == 1) m->ullAvailPhys = v << 10; } fclose(f); return m->ullTotalPhys != 0; }
BOOL SetConsoleCtrlHandler(PHANDLER_ROUTINE f, BOOL) { // a thread of its own waits for the signals, so that the handler may do anything
    static int ends[2]; static PHANDLER_ROUTINE ask; ask = f; static const bool once = [] { if (pipe2(ends, O_CLOEXEC)) return false; std::thread([] { char c; while (read(ends[0], &c, 1) == 1) if (!ask || !ask(c)) _exit(0); }).detach();
        struct sigaction a{}; a.sa_handler = [](int s) { const char c = (char)s; const int e = errno; if (write(ends[1], &c, 1)) {} errno = e; }; a.sa_flags = SA_RESTART; for (int s : { SIGINT, SIGTERM, SIGHUP }) sigaction(s, &a, nullptr); return true; }(); return once;
}

// ---- processor time used
#include <sys/times.h>
#include <time.h>
static void hundreds(FILETIME* o, uint64_t ns) { const uint64_t v = ns / 100; if (o) *o = { (DWORD)v, (DWORD)(v >> 32) }; }
static BOOL used(clockid_t c, FILETIME* made, FILETIME* ended, FILETIME* kernel, FILETIME* user) { timespec t; if (clock_gettime(c, &t)) return FALSE; hundreds(made, 0); hundreds(ended, 0); hundreds(kernel, 0); hundreds(user, t.tv_sec * 1000000000ull + t.tv_nsec); return TRUE; } // kernel and user together
void GetSystemTimeAsFileTime(FILETIME* t) { GetSystemTimePreciseAsFileTime(t); }
BOOL GetProcessTimes(HANDLE, FILETIME* made, FILETIME* ended, FILETIME* kernel, FILETIME* user) { return used(CLOCK_PROCESS_CPUTIME_ID, made, ended, kernel, user); }
BOOL GetThreadTimes(HANDLE h, FILETIME* made, FILETIME* ended, FILETIME* kernel, FILETIME* user) { return h == GetCurrentThread() && used(CLOCK_THREAD_CPUTIME_ID, made, ended, kernel, user); }

// Libraries that end the program (Xlib when the display goes away) call this one: at once, without destroying what other threads still use. See main().
extern "C" __attribute__((visibility("default"))) void exit(int c) noexcept { fflush(nullptr); _exit(c); }

#include <sys/prctl.h>
static const bool debugger_welcome = [] { const char* e = getenv("KZ_PTRACE"); return e && *e == '1' && !prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0); }(); // tests: a debugger may attach (SteamOS allows it to parents alone)
#include <atomic>
std::atomic<int> kz_ab{ 0 }; static const bool ab = [] { const char* e = getenv("KZ_AB"); if (e) { kz_ab = atoi(e); signal(SIGUSR2, [](int) { kz_ab = !kz_ab; }); } return e != nullptr; }(); // tests
