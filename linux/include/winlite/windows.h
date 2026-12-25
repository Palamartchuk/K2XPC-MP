// The part of the Windows API that the runtime uses, on Linux (winlite.cpp). It lets runtime/src stay one source for both systems: memory, threads, files, clocks, waits, fibers and
// faults mean the same here. What draws, plays sound or reads controllers is not here; those parts have Linux versions of their own (linux/src, or #ifdef _WIN32 in place).
// wchar_t has 4 bytes here and holds a whole character. Paths may be given as wchar_t (as on Windows) or char (what std::filesystem::path::c_str() gives here).
#pragma once
#ifdef _WIN32
#error "this is the Linux stand-in"
#endif
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <cstring>
#include <strings.h>
#include <sys/types.h>
#include <x86intrin.h>
#include <cpuid.h>

#include "../keywords.h"
#define CALLBACK
#define WINAPI
#define APIENTRY
#define __unaligned

typedef int BOOL; typedef unsigned char BYTE, UCHAR; typedef BYTE* PBYTE; typedef uint16_t WORD, USHORT; typedef int16_t SHORT; typedef uint32_t DWORD, UINT, ULONG, UINT32; typedef int32_t LONG, INT, INT32; typedef int64_t LONGLONG, INT64, LONG_PTR, INT_PTR, SSIZE_T; typedef uint64_t ULONGLONG, UINT64, DWORD64, ULONG64, ULONG_PTR, UINT_PTR, DWORD_PTR, SIZE_T;
typedef void* HANDLE; typedef void* LPVOID; typedef void* PVOID; typedef const void* LPCVOID; typedef HANDLE HMODULE, HINSTANCE; typedef DWORD* LPDWORD; typedef LONG* PLONG; typedef wchar_t WCHAR; typedef const wchar_t* LPCWSTR; typedef wchar_t* LPWSTR; typedef const char* LPCSTR; typedef char* LPSTR; typedef intptr_t (*FARPROC)();
#define TRUE 1
#define FALSE 0
#define MAX_PATH 4096
#define INFINITE 0xFFFFFFFFu
#define INVALID_HANDLE_VALUE ((HANDLE)(LONG_PTR)-1)
#define LOWORD(l) ((WORD)((DWORD_PTR)(l) & 0xFFFF))
#define HIWORD(l) ((WORD)((DWORD_PTR)(l) >> 16 & 0xFFFF))
union LARGE_INTEGER { struct { DWORD LowPart; LONG HighPart; }; LONGLONG QuadPart; };
union ULARGE_INTEGER { struct { DWORD LowPart, HighPart; }; ULONGLONG QuadPart; };
struct FILETIME { DWORD dwLowDateTime, dwHighDateTime; };
struct SYSTEMTIME { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; };

// ---- errors
enum : DWORD { ERROR_SUCCESS = 0, NO_ERROR_ = 0, ERROR_FILE_NOT_FOUND = 2, ERROR_PATH_NOT_FOUND = 3, ERROR_ACCESS_DENIED = 5, ERROR_INVALID_HANDLE = 6, ERROR_NOT_ENOUGH_MEMORY = 8, ERROR_SHARING_VIOLATION = 32, ERROR_HANDLE_EOF = 38, ERROR_FILE_EXISTS = 80, ERROR_INVALID_PARAMETER = 87, ERROR_DISK_FULL = 112,
    ERROR_INVALID_NAME = 123, ERROR_DIR_NOT_EMPTY = 145, ERROR_ALREADY_EXISTS = 183, ERROR_NOACCESS = 998, ERROR_IO_DEVICE = 1117, ERROR_TIMEOUT = 1460 };
DWORD GetLastError(); void SetLastError(DWORD e);

// ---- clocks. The counter is CLOCK_MONOTONIC in units of 100 ns, as Windows' is on today's PCs.
BOOL QueryPerformanceCounter(LARGE_INTEGER* t); BOOL QueryPerformanceFrequency(LARGE_INTEGER* f); ULONGLONG GetTickCount64(); DWORD GetTickCount();
void Sleep(DWORD ms); BOOL SwitchToThread(); inline DWORD timeBeginPeriod(UINT) { return 0; } // timers are precise here (PR_SET_TIMERSLACK, see winlite.cpp)
void GetSystemTimePreciseAsFileTime(FILETIME* t); void GetSystemTimeAsFileTime(FILETIME* t); BOOL GetProcessTimes(HANDLE h, FILETIME* made, FILETIME* ended, FILETIME* kernel, FILETIME* user); BOOL GetThreadTimes(HANDLE h, FILETIME* made, FILETIME* ended, FILETIME* kernel, FILETIME* user); void GetLocalTime(SYSTEMTIME* t); void GetSystemTime(SYSTEMTIME* t); BOOL FileTimeToSystemTime(const FILETIME* f, SYSTEMTIME* s); BOOL SystemTimeToFileTime(const SYSTEMTIME* s, FILETIME* f);
struct TIME_ZONE_INFORMATION { LONG Bias; WCHAR StandardName[32]; SYSTEMTIME StandardDate; LONG StandardBias; WCHAR DaylightName[32]; SYSTEMTIME DaylightDate; LONG DaylightBias; };
enum : DWORD { TIME_ZONE_ID_UNKNOWN = 0, TIME_ZONE_ID_STANDARD = 1, TIME_ZONE_ID_DAYLIGHT = 2 };
DWORD GetTimeZoneInformation(TIME_ZONE_INFORMATION* z); BOOL SystemTimeToTzSpecificLocalTime(const TIME_ZONE_INFORMATION* z, const SYSTEMTIME* utc, SYSTEMTIME* local);

// ---- handles: events, timers, threads, files, shared memory
enum : DWORD { WAIT_OBJECT_0 = 0, WAIT_TIMEOUT = 258, WAIT_FAILED = 0xFFFFFFFF };
BOOL CloseHandle(HANDLE h); DWORD WaitForSingleObject(HANDLE h, DWORD ms);
HANDLE CreateEventW(void*, BOOL manual, BOOL set, LPCWSTR); BOOL SetEvent(HANDLE h); BOOL ResetEvent(HANDLE h);
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#define TIMER_ALL_ACCESS 0x1F0003
HANDLE CreateWaitableTimerExW(void*, LPCWSTR, DWORD, DWORD); inline HANDLE CreateWaitableTimerW(void*, BOOL, LPCWSTR) { return CreateWaitableTimerExW(nullptr, nullptr, 0, 0); }
BOOL SetWaitableTimer(HANDLE h, const LARGE_INTEGER* due, LONG period, void*, void*, BOOL);

// ---- threads
#define STACK_SIZE_PARAM_IS_A_RESERVATION 0x10000
uintptr_t _beginthreadex(void*, unsigned stack, unsigned (*fn)(void*), void* arg, unsigned flags, unsigned* id); [[noreturn]] void _endthreadex(unsigned code);
inline HANDLE GetCurrentThread() { return (HANDLE)(LONG_PTR)-2; } inline HANDLE GetCurrentProcess() { return (HANDLE)(LONG_PTR)-1; } DWORD GetCurrentThreadId(); DWORD GetCurrentProcessId(); DWORD GetCurrentProcessorNumber();
enum : int { THREAD_PRIORITY_IDLE = -15, THREAD_PRIORITY_LOWEST = -2, THREAD_PRIORITY_BELOW_NORMAL = -1, THREAD_PRIORITY_NORMAL = 0, THREAD_PRIORITY_ABOVE_NORMAL = 1, THREAD_PRIORITY_HIGHEST = 2, THREAD_PRIORITY_TIME_CRITICAL = 15 };
BOOL SetThreadPriority(HANDLE h, int p); LONG SetThreadDescription(HANDLE h, LPCWSTR name); BOOL SetThreadStackGuarantee(ULONG* n); [[noreturn]] BOOL TerminateProcess(HANDLE, UINT code);
struct THREAD_POWER_THROTTLING_STATE { ULONG Version, ControlMask, StateMask; }; enum { ThreadPowerThrottling = 3, THREAD_POWER_THROTTLING_CURRENT_VERSION = 1, THREAD_POWER_THROTTLING_EXECUTION_SPEED = 1 };
inline BOOL SetThreadInformation(HANDLE, int, void*, DWORD) { return TRUE; } // Windows' power saving per thread; the Linux scheduler has no such setting to turn off
BOOL GetProcessAffinityMask(HANDLE, DWORD_PTR* p, DWORD_PTR* s); BOOL SetProcessAffinityMask(HANDLE, DWORD_PTR m);

// ---- waiting for memory to change (futex), and making all processors finish their stores (membarrier)
BOOL WaitOnAddress(volatile void* a, void* unlike, SIZE_T n, DWORD ms); void WakeByAddressSingle(void* a); void WakeByAddressAll(void* a); void FlushProcessWriteBuffers();
struct SRWLOCK { int word = 0; }; struct CONDITION_VARIABLE { int word = 0; };
#define SRWLOCK_INIT {}
#define CONDITION_VARIABLE_INIT {}
void AcquireSRWLockExclusive(SRWLOCK* l); void ReleaseSRWLockExclusive(SRWLOCK* l); BOOL SleepConditionVariableSRW(CONDITION_VARIABLE* c, SRWLOCK* l, DWORD ms, ULONG); void WakeAllConditionVariable(CONDITION_VARIABLE* c);

// ---- fibers
#define FIBER_FLAG_FLOAT_SWITCH 1
void* ConvertThreadToFiberEx(void* data, DWORD); BOOL ConvertFiberToThread(); BOOL IsThreadAFiber(); void* GetCurrentFiber(); void* CreateFiberEx(SIZE_T commit, SIZE_T reserve, DWORD, void (*fn)(void*), void* arg); void DeleteFiber(void* f); void SwitchToFiber(void* f);

// ---- memory
enum : DWORD { MEM_COMMIT = 0x1000, MEM_RESERVE = 0x2000, MEM_DECOMMIT = 0x4000, MEM_RELEASE = 0x8000, MEM_FREE = 0x10000 };
enum : DWORD { PAGE_NOACCESS = 1, PAGE_READONLY = 2, PAGE_READWRITE = 4, PAGE_EXECUTE_READ = 0x20, PAGE_EXECUTE_READWRITE = 0x40, PAGE_GUARD = 0x100 };
struct MEMORY_BASIC_INFORMATION { PVOID BaseAddress, AllocationBase; DWORD AllocationProtect; SIZE_T RegionSize; DWORD State, Protect, Type; };
void* VirtualAlloc(void* a, SIZE_T n, DWORD how, DWORD prot); BOOL VirtualFree(void* a, SIZE_T n, DWORD how); BOOL VirtualProtect(void* a, SIZE_T n, DWORD prot, DWORD* old); SIZE_T VirtualQuery(const void* a, MEMORY_BASIC_INFORMATION* m, SIZE_T n);
void winlite_watch_pages(void* base, SIZE_T n); void winlite_pages_are(void* a, SIZE_T n, DWORD prot); // guest memory: its protection is kept in a table, which VirtualQuery reads without asking the system. prot 0: not there

// ---- faults (signals)
enum : DWORD { EXCEPTION_ACCESS_VIOLATION = 0xC0000005, EXCEPTION_ILLEGAL_INSTRUCTION = 0xC000001D, EXCEPTION_INT_DIVIDE_BY_ZERO = 0xC0000094, EXCEPTION_STACK_OVERFLOW = 0xC00000FD, EXCEPTION_BREAKPOINT = 0x80000003 };
enum : LONG { EXCEPTION_CONTINUE_SEARCH = 0, EXCEPTION_CONTINUE_EXECUTION = -1 };
struct EXCEPTION_RECORD { DWORD ExceptionCode, ExceptionFlags; EXCEPTION_RECORD* ExceptionRecord; PVOID ExceptionAddress; DWORD NumberParameters; ULONG_PTR ExceptionInformation[15]; }; struct CONTEXT; struct EXCEPTION_POINTERS { EXCEPTION_RECORD* ExceptionRecord; CONTEXT* ContextRecord; };
typedef LONG (*PVECTORED_EXCEPTION_HANDLER)(EXCEPTION_POINTERS*); void* AddVectoredExceptionHandler(ULONG first, PVECTORED_EXCEPTION_HANDLER h);
void winlite_fault_stack(); // gives the calling thread a stack of its own for faults, so that a stack overflow can still be reported. _beginthreadex does it by itself

// ---- files
enum : DWORD { GENERIC_READ = 0x80000000, GENERIC_WRITE = 0x40000000, FILE_SHARE_READ = 1, FILE_SHARE_WRITE = 2, FILE_SHARE_DELETE = 4, CREATE_NEW = 1, CREATE_ALWAYS = 2, OPEN_EXISTING = 3, OPEN_ALWAYS = 4, TRUNCATE_EXISTING = 5, FILE_BEGIN = 0, FILE_CURRENT = 1, FILE_END = 2,
    FILE_ATTRIBUTE_READONLY = 1, FILE_ATTRIBUTE_HIDDEN = 2, FILE_ATTRIBUTE_DIRECTORY = 0x10, FILE_ATTRIBUTE_ARCHIVE = 0x20, FILE_ATTRIBUTE_NORMAL = 0x80, INVALID_FILE_ATTRIBUTES = 0xFFFFFFFF, FILE_FLAG_BACKUP_SEMANTICS = 0x2000000, FILE_FLAG_SEQUENTIAL_SCAN = 0x8000000, FILE_FLAG_WRITE_THROUGH = 0x80000000, FILE_WRITE_ATTRIBUTES = 0x100,
    MOVEFILE_REPLACE_EXISTING = 1, MOVEFILE_WRITE_THROUGH = 8 };
struct WIN32_FILE_ATTRIBUTE_DATA { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; }; enum GET_FILEEX_INFO_LEVELS { GetFileExInfoStandard };
struct BY_HANDLE_FILE_INFORMATION { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD dwVolumeSerialNumber, nFileSizeHigh, nFileSizeLow, nNumberOfLinks, nFileIndexHigh, nFileIndexLow; };
#define WL_PATHS(ret, name, ...) ret name(const char* p __VA_ARGS__); ret name(const wchar_t* p __VA_ARGS__);
#define WL_C ,
WL_PATHS(HANDLE, CreateFileW, WL_C DWORD access WL_C DWORD share WL_C void* WL_C DWORD how WL_C DWORD flags WL_C HANDLE)
WL_PATHS(BOOL, DeleteFileW) WL_PATHS(BOOL, CreateDirectoryW, WL_C void*) WL_PATHS(BOOL, RemoveDirectoryW) WL_PATHS(DWORD, GetFileAttributesW) WL_PATHS(BOOL, GetFileAttributesExW, WL_C GET_FILEEX_INFO_LEVELS WL_C void* d) WL_PATHS(BOOL, GetDiskFreeSpaceExW, WL_C ULARGE_INTEGER* mine WL_C ULARGE_INTEGER* all WL_C ULARGE_INTEGER* free)
BOOL MoveFileExW(const char* a, const char* b, DWORD); BOOL MoveFileExW(const wchar_t* a, const wchar_t* b, DWORD); inline BOOL MoveFileExA(const char* a, const char* b, DWORD f) { return MoveFileExW(a, b, f); } BOOL CopyFileW(const char* a, const char* b, BOOL keep); BOOL CopyFileW(const wchar_t* a, const wchar_t* b, BOOL keep);
inline DWORD GetFileAttributesA(const char* p) { return GetFileAttributesW(p); }
BOOL ReadFile(HANDLE h, void* b, DWORD n, DWORD* done, void*); BOOL WriteFile(HANDLE h, const void* b, DWORD n, DWORD* done, void*); BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER d, LARGE_INTEGER* at, DWORD from); BOOL SetEndOfFile(HANDLE h); BOOL FlushFileBuffers(HANDLE h); BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER* n);
BOOL SetFileTime(HANDLE h, const FILETIME* made, const FILETIME* read, const FILETIME* written); BOOL GetFileInformationByHandle(HANDLE h, BY_HANDLE_FILE_INFORMATION* i);

// ---- text
enum : UINT { CP_ACP = 0, CP_UTF8 = 65001 }; int MultiByteToWideChar(UINT, DWORD, const char* s, int n, wchar_t* o, int room); int WideCharToMultiByte(UINT, DWORD, const wchar_t* s, int n, char* o, int room, const char*, BOOL*);

// ---- the C library's Microsoft names
#define _fseeki64 fseeko
#define _ftelli64 ftello
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _snprintf snprintf
#define _strdup strdup
#define sscanf_s sscanf
std::string narrow(const wchar_t* s, size_t n = (size_t)-1); int _putenv_s(const char* k, const char* v); const wchar_t* _wgetenv(const wchar_t* k); FILE* _wfopen(const wchar_t* p, const wchar_t* m); FILE* _wfopen(const char* p, const wchar_t* m);
#define _byteswap_ushort __builtin_bswap16
#define _byteswap_ulong __builtin_bswap32
#define _byteswap_uint64 __builtin_bswap64
#define __popcnt __builtin_popcount
#define __popcnt64 __builtin_popcountll
static inline uint64_t kz_umul128(uint64_t a, uint64_t b, unsigned long long* hi) { unsigned __int128 r = (unsigned __int128)a * b; *hi = (unsigned long long)(r >> 64); return (uint64_t)r; }
#define _umul128 kz_umul128
static inline unsigned char kz_cmpxchg128(volatile long long* p, long long hi, long long lo, long long* want) { unsigned char ok; __asm__ __volatile__("lock cmpxchg16b %1" : "=@ccz"(ok), "+m"(*(volatile __int128*)p), "+a"(want[0]), "+d"(want[1]) : "b"(lo), "c"(hi) : "memory"); return ok; }
#define _InterlockedCompareExchange128 kz_cmpxchg128
static inline unsigned char kz_bsf(DWORD* i, uint32_t v) { if (!v) return 0; *i = (DWORD)__builtin_ctz(v); return 1; }
#define _countof(a) (sizeof(a) / sizeof *(a))
#define ZeroMemory(p, n) memset(p, 0, n)
template <size_t N> inline int strcpy_s(char (&d)[N], const char* s) { snprintf(d, N, "%s", s); return 0; }
template <size_t N> inline int strncpy_s(char (&d)[N], const char* s, size_t n) { snprintf(d, N, "%.*s", (int)n, s); return 0; }
#define _TRUNCATE ((size_t)4096)
typedef int errno_t;

struct MEMORYSTATUSEX { DWORD dwLength, dwMemoryLoad; unsigned long long ullTotalPhys, ullAvailPhys, ullTotalPageFile, ullAvailPageFile, ullTotalVirtual, ullAvailVirtual, ullAvailExtendedVirtual; };
BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX* m);                 // the two of physical memory
typedef BOOL (*PHANDLER_ROUTINE)(DWORD); BOOL SetConsoleCtrlHandler(PHANDLER_ROUTINE f, BOOL add); // SIGINT, SIGTERM and SIGHUP; without a handler that says yes the process ends
