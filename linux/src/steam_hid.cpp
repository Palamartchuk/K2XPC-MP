// The Steam Deck's own controls and the Steam Controller of 2026, read beside Steam (runtime/src/steam_pad.h). They report 250 times a second on hidraw devices a player may read. These are only opened while Steam already
// has them: without Steam the kernel makes a gamepad of its own out of them, and takes it away from everyone as soon as somebody opens that device. A controller SDL drives itself, without Steam, comes through pads.cpp.
#include "deck_clock.h"
#include <windows.h>
#include "pads.h"
#include "../../runtime/src/port_settings.h"
#include "../../runtime/src/runtime.h"
#include "../../runtime/src/steam_pad.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
namespace fs = std::filesystem;

static double seconds() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }
static std::atomic<double> last_heard{ -10 }; bool steam_hid_live() { return seconds() - last_heard < 1; }
static std::string line_of(const fs::path& p) { std::ifstream f(p); std::string s; std::getline(f, s); return s; }
static bool kernel_drives(const char* name) { std::error_code ec; for (auto& e : fs::directory_iterator("/sys/class/input", ec)) if (!e.path().filename().string().compare(0, 5, "event") && !line_of(e.path() / "device/name").compare(0, strlen(name), name)) return true; return false; } // "Steam Deck", "Steam Deck Motion Sensors"
static int kind_of(const fs::path& hid) { // 1 the Deck's, 2 the controller by cable, Bluetooth or its puck, 0 something else
    std::ifstream f(hid / "device/uevent"); std::string l; while (std::getline(f, l)) if (const size_t p = l.find("000028DE:0000"); p != l.npos) { const std::string id = l.substr(p + 13, 4); return id == "1205" ? 1 : id >= "1302" && id <= "1305" ? 2 : 0; } return 0;
}
struct Node { int fd = -1; bool heard = false, told = false; SteamSense sense; };
static void steam_main() {
    std::map<std::string, Node> nodes; const char* const file = getenv("KZ_HIDRAW"); double looked = -10; bool asked = false; // what is known of a device stays when it is closed: the sums must not leap back
    auto shut = [&](Node& n) { if (n.fd >= 0) close(n.fd); n.fd = -1; n.heard = false; };
    for (;;) {
        if (!gfx_now(GFX_GYRO) || (!file && !steam_deck_pad())) { for (auto& [k, n] : nodes) shut(n); looked = -10; usleep(200000); continue; } // Steam was closed, or nobody needs them: the kernel gets its device back
        const double now = seconds();
        if (now - looked > 2) { looked = now; std::error_code ec; auto take = [&](const std::string& p) { Node& n = nodes[p]; if (n.fd < 0) n.fd = open(p.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC); };
            if (file) take(file); else { const bool deck = !kernel_drives("Steam Deck"), other = !kernel_drives("Steam Controller"); for (auto& e : fs::directory_iterator("/sys/class/hidraw", ec)) if (const int k = kind_of(e.path()); (k == 1 && deck) || (k == 2 && other)) take("/dev/" + e.path().filename().string()); } }
        std::vector<pollfd> all; std::vector<Node*> of; for (auto& [k, n] : nodes) if (n.fd >= 0) { all.push_back({ n.fd, POLLIN, 0 }); of.push_back(&n); } if (all.empty()) { usleep(500000); continue; }
        poll(all.data(), all.size(), 100); const double t = seconds();
        for (size_t i = 0; i < all.size(); i++) { Node& n = *of[i]; bool gone = all[i].revents & (POLLERR | POLLHUP | POLLNVAL) && !(all[i].revents & POLLIN), deck = false; uint8_t b[128];
            if (all[i].revents & POLLIN) for (;;) { const ssize_t k = read(n.fd, b, sizeof b); if (k < 0 && errno != EAGAIN) gone = true; if (k <= 0) break; if (!n.sense.feed(b, (size_t)k, t, deck)) continue; n.heard = true; last_heard = t;
                if (!n.told) { n.told = true; kz_log("steam pad: the %s is read beside Steam", deck ? "Steam Deck" : "Steam Controller"); }
                if (n.sense.asleep(t)) { uint8_t w[65]; steam_wake(w, sizeof w, deck); if (!file) ioctl(n.fd, HIDIOCSFEATURE(sizeof w), w); if (!asked) { asked = true; kz_log("steam pad: the motion sensors were off; asked for them"); } } }
            if (n.heard && t - n.sense.heard > 5) gone = true; if (gone) shut(n); }
    }
}
void steam_hid_start() { std::thread(steam_main).detach(); }
