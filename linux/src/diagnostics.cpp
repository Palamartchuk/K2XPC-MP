// What on Windows are profile.cpp and sampler.cpp, which stop threads and read their registers: here the system's own perf does that. main_loop_start belongs to the runtime.
#include "../../runtime/src/runtime.h"
#include <atomic>
#include <cstdlib>
std::atomic<u64> main_loop_start{ 0 };
void profile_start() { for (const char* e : { "KZ_PROFILE", "KZ_SAMPLE", "KZ_MAIN_STACKS" }) if (getenv(e)) kz_log("%s is for Windows; on Linux use perf", e); }
#ifdef KZ_PGO_RT_GEN // the build that counts how often each path runs (linux/ninja.py), as sampler.cpp has it: KZ_PGO_OUT=FILE; counting starts anew when FILE.start appears, and the counts are written when FILE.stop does
#include <string>
#include <thread>
#include <unistd.h>
extern "C" { void __llvm_profile_set_filename(const char*); int __llvm_profile_write_file(); void __llvm_profile_reset_counters(); }
static const int pgo_started = [] {
    const char* e = getenv("KZ_PGO_OUT"); if (!e) return 0;
    std::thread([file = std::string(e)] {
        while (access((file + ".start").c_str(), F_OK)) usleep(100000); __llvm_profile_reset_counters(); kz_log("pgo: counting");
        while (access((file + ".stop").c_str(), F_OK)) usleep(100000); __llvm_profile_set_filename(file.c_str()); const int r = __llvm_profile_write_file(); kz_log("pgo: written, result %d", r);
    }).detach(); return 1;
}();
#endif
