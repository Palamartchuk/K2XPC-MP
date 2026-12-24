// kz2 <path to decrypted EBOOT.elf>: loads the original data segments and runs the recompiled entry point.
#include "cpus.h"
#include "runtime.h"
#include "game_build.h"
#include "launcher.h"
#include "hle.h"
#include "ps3pad.h"
#include "kbm.h"
#include "port_menu.h"
#include "port_settings.h"
#include "services.h"
void pad_two_copies(); // input.cpp
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <io.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

// --build-game EBOOT.elf [folder] [--threads N] [--shaders-only]: builds the game module as the launcher does on first launch, with progress on the console
static int build_game(int argc, char** argv) {
    static GameBuild b; b.root = game_install_root(); b.eboot = argv[2]; b.out = argc > 3 ? std::filesystem::path(argv[3]) : b.root / "game";
    if (const char* e = getenv("KZ_BUILD_JOBS")) b.jobs = (unsigned)atoi(e);
    for (int i = 2; i + 1 < argc; i++) if (!strcmp(argv[i], "--threads")) b.jobs = (unsigned)atoi(argv[i + 1]); // as the launcher's THREADS; 0 or none: AUTO
    for (int i = 3; i < argc; i++) if (!strcmp(argv[i], "--shaders-only")) { b.shaders_only = true; if (i == 3) b.out = b.root / "game"; } // as the launcher's PREPARE SHADERS
    for (int n = 1; n <= 9; n++) if (const char* e = getenv(("KZ_DLC_" + std::to_string(n)).c_str())) b.dlc[n] = e; // map packs, as for a run without the launcher
    std::filesystem::create_directories(b.out); const ULONGLONG t0 = GetTickCount64();
    std::thread t([] { game_build_run(b); });
    static const char* names[] = { "idle", "checking the EBOOT", "recompiling the PPU code", "recompiling the SPU programs", "compiling", "linking", "collecting the shaders", "preparing the shaders", "done", "failed", "cancelled" };
    for (BuildStage last = BuildStage::idle;;) {
        const BuildStage s = b.stage; if (s != last || s == BuildStage::compile || s == BuildStage::pipelines) { printf("\r%-30s %u/%u  %5.1f s   ", names[(int)s], b.done.load(), b.total.load(), (GetTickCount64() - t0) / 1000.0); fflush(stdout); last = s; }
        if (s == BuildStage::done || s == BuildStage::failed || s == BuildStage::cancelled) break; Sleep(250);
    }
    t.join(); printf("\n"); if (b.stage != BuildStage::done) { printf("%s\n", b.message().c_str()); return 1; } return 0;
}

// --prepare-shaders GPU_DIR PROGRAMS.bin [THREADS]: compiles every pipeline listed in GPU_DIR/pipelines.bin into the driver's cache (game_build.cpp runs it)
namespace rsx { extern bool programs_incomplete; int prepare_pipelines(const char* cache_dir, const char* programs, uint32_t threads, void (*progress)(uint32_t done, uint32_t total)); }
static int prepare_shaders(char** argv) {
    const int n = rsx::prepare_pipelines(argv[2], argv[3], argv[4] ? (uint32_t)std::max(0, atoi(argv[4])) : 0, [](uint32_t d, uint32_t t) { static uint32_t last = ~0u; if (d != last) { printf("prepared %u of %u\n", d, t); fflush(stdout); last = d; } });
    printf("done: %d pipelines\n", n); return 0;
}

#ifdef K2XPC_GUI
// The logs of the last five runs: k2xpc.log is the newest, k2xpc.1.log the one before it, up to k2xpc.4.log. A player who starts K2XPC again after a crash still has the log that says why.
// A run that logged nothing (the launcher opened and closed) takes no place. While another K2XPC still writes to k2xpc.log it cannot be moved, and all of them stay as they are.
static void keep_logs(const std::filesystem::path& dir) {
    namespace fs = std::filesystem; std::error_code ec; const fs::path now = dir / "k2xpc.log", aside = dir / "k2xpc.old"; auto nth = [&](int n) { return dir / ("k2xpc." + std::to_string(n) + ".log"); };
    const auto size = fs::file_size(now, ec); if (ec || !size) return;
    fs::rename(now, aside, ec); if (ec) return;
    for (int n = 4; n > 1; n--) if (fs::exists(nth(n - 1), ec)) fs::rename(nth(n - 1), nth(n), ec);
    fs::rename(aside, nth(1), ec);
}
#endif
// --player 2: a second player on this PC. The built game, the update and the player's files are shared; settings, saves, log and the driver's cache are in
// userdata/player2, which starts with the first player's settings, in a window. The launcher writes its online settings.
static std::filesystem::path player_folder() { const auto u = game_install_root() / "userdata"; return launcher_player == 2 ? u / "player2" : u; }
static void second_player_setup() {
    namespace fs = std::filesystem; const fs::path from = game_install_root() / "userdata", to = player_folder(); std::error_code ec; fs::create_directories(to, ec);
    auto once = [&](const char* name) { std::error_code e; if (!fs::exists(to / name, e)) fs::copy_file(from / name, to / name, e); };
    once("controls.txt");
    if (!fs::exists(to / "port_settings.txt", ec)) {
        std::ifstream in(from / "port_settings.txt"); std::ofstream out(to / "port_settings.txt"); out << "display 0\n"; for (std::string l; std::getline(in, l);) if (l.rfind("display ", 0)) out << l << "\n";
    }
    if (!fs::exists(to / "gpu/driver_cache.bin", ec)) { // the shaders prepared for the first player
        fs::create_directories(to / "gpu", ec); for (fs::directory_iterator i(from / "gpu", ec), end; !ec && i != end; i.increment(ec)) { std::error_code e; if (i->is_regular_file(e)) fs::copy_file(i->path(), to / "gpu" / i->path().filename(), fs::copy_options::overwrite_existing, e); }
    }
}
int main(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--player")) { if (!strcmp(argv[i + 1], "2")) launcher_player = 2; for (int k = i; k + 2 <= argc; k++) argv[k] = argv[k + 2]; argc -= 2; break; }
    if (argc == 2 && (!strcmp(argv[1], "--ps3-setup") || !strcmp(argv[1], "--ps3-undo"))) { // started by the launcher as administrator, for the PS3 controller's driver and nothing else
        const auto log = game_install_root() / "userdata" / "ps3_controller.log"; std::error_code ec; std::filesystem::create_directories(log.parent_path(), ec); return argv[1][6] == 's' ? ps3_setup(log.c_str()) : ps3_undo(log.c_str());
    }
#ifdef K2XPC_GUI
    // K2XPC.exe is a windowed program: started from Explorer it has nowhere to print, so its log goes to <install>/userdata/k2xpc.log (the second player's to userdata/player2).
    // Given somewhere (a redirected file, or the pipe of the launcher's own --prepare-shaders), it keeps it; --build-game from a
    // terminal prints there.
    if (HANDLE e = GetStdHandle(STD_ERROR_HANDLE); !e || e == INVALID_HANDLE_VALUE) {
        if (argc >= 3 && !strcmp(argv[1], "--build-game") && AttachConsole(ATTACH_PARENT_PROCESS)) { FILE* x; freopen_s(&x, "CONOUT$", "w", stdout); freopen_s(&x, "CONOUT$", "w", stderr); }
        else {
            const auto dir = player_folder(); std::error_code ec; std::filesystem::create_directories(dir, ec); keep_logs(dir);
            FILE* x; if (!_wfreopen_s(&x, (dir / "k2xpc.log").c_str(), L"w", stderr)) { setvbuf(stderr, nullptr, _IONBF, 0); _dup2(_fileno(stderr), _fileno(stdout)); }
        }
    }
#endif
    if (argc >= 3 && !strcmp(argv[1], "--build-game")) return build_game(argc, argv);
    if (argc >= 4 && !strcmp(argv[1], "--prepare-shaders")) return prepare_shaders(argv);
    cpu_count(); // sets the affinity asked for by tests, before there are threads
    // Without arguments: the launcher (the player's copy, the first build, Play); with them: kz2 <EBOOT.elf> [user folder]
    std::string eboot_path, user_path; const bool direct = argc == 2 && !strcmp(argv[1], "--play"); // the skip-launcher exe
    if (argc < 2 || direct) {
        DWORD ids[2]; if (GetConsoleProcessList(ids, 2) == 1) ShowWindow(GetConsoleWindow(), SW_HIDE); // started from Explorer: nobody reads this console
        if (launcher_player == 2) second_player_setup(); pad_two_copies();
        const LaunchChoice c = launcher_run(direct); if (!c.play) return 0;
        eboot_path = c.eboot.string(); user_path = player_folder().string();
        for (int n = 1; n <= 9; n++) fs_set_dlc(n, c.dlc[n]);
        const auto root = game_install_root(); // the player's shaders (game_build.cpp), unless named otherwise
        if (!getenv("KZ_DISC") && !c.disc.empty()) _putenv_s("KZ_DISC", c.disc.string().c_str()); // the disc the update goes with (fs.cpp)
        if (!getenv("KZ_NET") && !c.online.empty()) _wputenv_s(L"KZ_NET", c.online.c_str()); // online play (net.cpp)
        if (!getenv("KZ_PROGRAMS")) _putenv_s("KZ_PROGRAMS", (root / "game/shaders/programs.bin").string().c_str());
        if (!getenv("KZ_BUGS")) _putenv_s("KZ_BUGS", (player_folder() / "bug_reports").string().c_str()); // F9: a picture and a recording of two frames (rsx_main.cpp)
        if (!getenv("KZ_GPU_CACHE")) _putenv_s("KZ_GPU_CACHE", (player_folder() / "gpu").string().c_str());
    } else { eboot_path = argv[1]; user_path = argc > 2 ? argv[2] : "userdata"; }
    FILE* f = fopen(eboot_path.c_str(), "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", eboot_path.c_str()); return 1; }
    _fseeki64(f, 0, SEEK_END); std::vector<u8> elf((size_t)_ftelli64(f)); rewind(f);
    if (fread(elf.data(), 1, elf.size(), f) != elf.size()) { fprintf(stderr, "short read\n"); return 1; }
    fclose(f);
    if (elf.size() < 64 || ld32(elf.data()) != 0x7F454C46) { fprintf(stderr, "not an ELF file\n"); return 1; }

    mem_init();
    u64 entry = ld64(&elf[24]), ph = ld64(&elf[32]); u32 tls[3] = {}, malloc_page = 0x100000;
    for (u32 i = 0, n = ld16(&elf[56]); i < n; i++) {
        u8* p = &elf[ph + i * 56];
        u32 type = ld32(p), va = (u32)ld64(p + 16), fsz = (u32)ld64(p + 32), msz = (u32)ld64(p + 40); u64 off = ld64(p + 8);
        if (off + fsz > elf.size()) { fprintf(stderr, "segment outside file\n"); return 1; }
        if (type == 1 && msz) { mem_commit(va, msz); memcpy(g_mem + va, &elf[off], fsz); }
        if (type == 7) { tls[0] = va; tls[1] = fsz; tls[2] = msz; }
    }

    // The executable must be the one the code was generated from, otherwise addresses do not line up.
    // The game module: built from the player's EBOOT by the launcher (game\\), or next to the exe by CMake; KZ_GAME_MODULE names another one
    std::wstring module; if (const wchar_t* e = _wgetenv(L"KZ_GAME_MODULE")) module = e; else { const auto root = game_install_root(); module = (std::filesystem::exists(root / "game/k2xpc_game.dll") ? root / "game/k2xpc_game.dll" : root / "k2xpc_game.dll").wstring(); } // built by the launcher, or by CMake next to the exe
    if (const char* e = kz_game_attach(module.c_str())) { fprintf(stderr, "%s: %ls\n", e, module.c_str()); return 1; }
    u32 code = ld32(g_mem + (u32)entry);
    if (code < kz_text_begin || code >= kz_text_end || !kz_func_table[(code - kz_text_begin) / 4]) { fprintf(stderr, "this EBOOT does not match the recompiled code\n"); return 1; }
    u32 named = 0, done = 0;
    for (u32 i = 0; i < kz_import_count; i++) if (const char* n = import_name(kz_imports[i].nid)) { named++; done += import_lookup(n) != nullptr; }
    kz_log("loaded: entry %08X, %u functions, %u imports (%u named, %u implemented)", code, kz_func_count, kz_import_count, named, done);

    fs_init(eboot_path.c_str(), user_path.c_str());
    if (const std::string why = archive_problem(fs_disc_root() / "PS3_GAME/USRDIR/data_ps3.psarc"); !why.empty()) kz_fatal(nullptr, "%s", why.c_str()); // started past the launcher
    if (const char* e = getenv("KZ_PROGRAMS"); !packs_prepared(e ? e : "gamedata/shaders/programs.bin", fs_packs())) { rsx::programs_incomplete = true; kz_log("map packs: their shaders are not prepared, so they are translated while playing"); }
    port_settings_load(); port_menu_init(); kbm_init(); movie_pause_start();

    // process arguments, laid out on the main stack
    GuestThread* t = thread_new((u32)entry, 0, 1001, 0x100000, "main", false);
    PPUContext& c = t->ctx;
    u32 args = (u32)c.r[1] - 0x100; c.r[1] = args - 0x100;
    const char* path = "/dev_bdvd/PS3_GAME/USRDIR/EBOOT.BIN";
    strcpy((char*)g_mem + args + 0x20, path);
    st64(g_mem + args, args + 0x20); st64(g_mem + args + 8, 0); st64(g_mem + args + 16, 0);
    c.r[3] = 1; c.r[4] = args; c.r[5] = args + 16; c.r[6] = 0;
    c.r[7] = t->id; c.r[8] = tls[0]; c.r[9] = tls[1]; c.r[10] = tls[2]; c.r[11] = entry; c.r[12] = malloc_page;
    profile_start(); thread_start(t);
    WaitForSingleObject(t->handle, INFINITE);
    kz_log("main thread returned");
    return 0;
}
