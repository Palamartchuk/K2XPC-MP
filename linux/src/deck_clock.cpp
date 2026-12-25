// STEADY GRAPHICS CLOCK, on a Steam Deck. Left to itself its graphics chip runs at about 500 of its 1600 MHz in a battle, because the processor asks for most of the 15 W; now and then that is too little, and a frame comes after 45 to
// 55 ms. Held at 1000 MHz those frames go, for the same power: at 30 frames a second on the bridge of the first mission 28.6 fps before, 23 % of the frames over 40 ms; with it 30.0 and 1 % (800, 1200 and 1500 MHz are worse; docs/STEAMDECK.md). The idea is FafnirTheGreedy's (issue 103).
// SteamOS's own service sets it, as its quick menu does (com.steampowered.SteamOSManager1, no password), and only while a mission is played. A clock or a limit of power that the player chose is left alone. The system has its own
// choice back in menus, at the end, and also when the game ends in a crash: a shell waits for this program's end.
#include "deck_clock.h"
#include "../../runtime/src/gcm.h"
#include "../../runtime/src/kbm.h"
#include "../../runtime/src/game_build.h"
#include "../../runtime/src/runtime.h"
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char** environ;
static constexpr int MHZ = 1000; static constexpr double LEAST_WATTS = 14; // with a lower limit the processor needs all of it
static std::string first_line(const std::string& p) { std::ifstream f(p); std::string s; std::getline(f, s); return s; }
bool deck_clock_possible() { static const bool deck = first_line("/sys/class/dmi/id/sys_vendor") == "Valve" && (first_line("/sys/class/dmi/id/product_name") == "Jupiter" || first_line("/sys/class/dmi/id/product_name") == "Galileo"); return deck; }

// ---- the player's choice, from the setup screen: ~/K2XPC/deck.cfg
static std::filesystem::path config() { return game_install_root() / "deck.cfg"; }
bool deck_clock_on() { std::ifstream f(config()); std::string k; int v; while (f >> k >> v) if (k == "steady_clock") return v != 0; return true; }
void deck_clock_set(bool on) { std::ofstream(config()) << "steady_clock " << on << "\n"; }

// ---- the chip, as the kernel shows it: which of the cards knows this setting, and its limit of power
static const std::string& card() {
    static const std::string c = [] { std::string r; if (DIR* d = opendir("/sys/class/drm")) { while (dirent* e = readdir(d)) if (!strncmp(e->d_name, "card", 4) && !strchr(e->d_name, '-')) if (std::string p = std::string("/sys/class/drm/") + e->d_name + "/device/"; !access((p + "power_dpm_force_performance_level").c_str(), R_OK)) r = p; closedir(d); } return r; }();
    return c;
}
static std::string level() { return first_line(card() + "power_dpm_force_performance_level"); }
static double watts() { double w = 0; std::error_code ec; for (auto& e : std::filesystem::directory_iterator(card() + "hwmon", ec)) if (const std::string s = first_line(e.path() / "power1_cap"); !s.empty()) w = atof(s.c_str()) / 1e6; return w; }
static int held_mhz() { std::ifstream f(card() + "pp_od_clk_voltage"); std::string s; while (std::getline(f, s)) if (!s.compare(0, 2, "0:")) return atoi(s.c_str() + 2); return 0; } // both ends of the range are the same while one is held

// ---- SteamOS's service, through systemd's busctl. Steam's overlay and libraries are for the game, not for these programs
#define PROPERTY "busctl --user set-property com.steampowered.SteamOSManager1 /com/steampowered/SteamOSManager1 com.steampowered.SteamOSManager1.GpuPerformanceLevel1 "
static pid_t shell(const char* script, int input) {
    posix_spawn_file_actions_t f; posix_spawn_file_actions_init(&f); if (input >= 0) posix_spawn_file_actions_adddup2(&f, input, 0); else posix_spawn_file_actions_addopen(&f, 0, "/dev/null", O_RDONLY, 0); posix_spawn_file_actions_addopen(&f, 1, "/dev/null", O_WRONLY, 0); posix_spawn_file_actions_adddup2(&f, 1, 2);
    posix_spawnattr_t a; posix_spawnattr_init(&a); posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK); sigset_t none; sigemptyset(&none); posix_spawnattr_setsigmask(&a, &none);
    std::vector<char*> env; for (char** e = environ; *e; e++) if (strncmp(*e, "LD_", 3)) env.push_back(*e); env.push_back(nullptr); char sh[] = "sh", c[] = "-c"; char* argv[] = { sh, c, const_cast<char*>(script), nullptr }; pid_t p = -1; const int r = posix_spawn(&p, "/bin/sh", &f, &a, argv, env.data());
    posix_spawn_file_actions_destroy(&f); posix_spawnattr_destroy(&a); return r ? -1 : p;
}
bool run_outside(const char* script) { const pid_t p = shell(script, -1); if (p < 0) return false; std::thread([p] { int st; while (waitpid(p, &st, 0) < 0 && errno == EINTR) {} }).detach(); return true; }
static bool ask(const std::string& script) { const pid_t p = shell(script.c_str(), -1); int st = 1; if (p < 0) return false; while (waitpid(p, &st, 0) < 0 && errno == EINTR) {} return WIFEXITED(st) && !WEXITSTATUS(st); }
static bool give_back() { return ask(PROPERTY "GpuPerformanceLevel s auto"); }

static int guard = -1; static bool holds; // guard: the end of a pipe that closes with this program, however it ends
static bool hold() {
    if (guard < 0) { int p[2]; if (pipe2(p, O_CLOEXEC)) return false; const pid_t w = shell("trap '' INT TERM HUP; read x; [ \"$x\" = done ] || " PROPERTY "GpuPerformanceLevel s auto", p[0]); close(p[0]); if (w < 0) { close(p[1]); return false; } guard = p[1]; }
    return ask(PROPERTY "GpuPerformanceLevel s manual && " PROPERTY "ManualGpuClock u " + std::to_string(MHZ));
}
static void let_go(bool ours) { if (ours && !give_back()) { close(guard); guard = -1; return; } (void)!write(guard, "done\n", 5); close(guard); guard = -1; } // when it could not be given back, the waiting shell tries once more

static void clock_main() {
    pthread_setname_np(pthread_self(), "steady clock"); int idle = 0, wait = 0; bool told = false; u64 flips = gcm_flips(); double busy = 0; const std::string percent = card() + "gpu_busy_percent";
    for (int n = 1;; n++) {
        usleep(100000); if (holds) busy += (atoi(first_line(percent).c_str()) - busy) / 50; if (n % 5) continue; // busy: over about the last five seconds
        const u64 f = gcm_flips(); const bool play = f - flips >= 4 && kbm_in_play(); flips = f; idle = play ? 0 : idle + 1; if (wait) wait--;
        if (!holds && play && !wait) {
            if (const double w = watts(); level() != "auto" || (w > 0 && w < LEAST_WATTS)) { if (!told) kz_log("graphics clock: left as the player set it (%s, %.0f W)", level().c_str(), w); told = true; continue; }
            if (!(holds = hold())) { kz_log("graphics clock: SteamOS does not let it be held"); let_go(true); return; } busy = 50; if (!told) kz_log("graphics clock: %d MHz while playing", MHZ); told = true;
        } else if (holds && idle > 10) { holds = false; let_go(true); } // five seconds of menus, loading or a film
        else if (holds && busy > 92) { holds = false; let_go(true); wait = 240; kz_log("graphics clock: the chip has no time left at %d MHz (a large picture?), so the system chooses for two minutes", MHZ); } // it may go up to 1600
        else if (static int again = 0; holds && n % 50 == 0 && level() == "auto" && again < 5) { again++; holds = false; let_go(false); } // back to the system's choice, as after sleep: held again at the next look
        else if (holds && n % 50 == 0 && (level() != "manual" || held_mhz() != MHZ)) { holds = false; let_go(false); kz_log("graphics clock: changed by something else (%s, %d MHz), so it is left alone from now on", level().c_str(), held_mhz()); return; }
    }
}
void deck_clock_start() { if (!deck_clock_possible() || card().empty()) return; if (const char* e = getenv("KZ_STEADY_CLOCK"); e ? *e == '0' : !deck_clock_on()) { kz_log("graphics clock: STEADY GRAPHICS CLOCK is off"); return; } std::thread(clock_main).detach(); }
