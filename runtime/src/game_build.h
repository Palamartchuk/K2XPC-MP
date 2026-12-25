// Builds the game module (k2xpc_game.dll) on the player's PC from the player's own decrypted EBOOT: the recompilers translate it,
// the bundled clang compiles the result and lld links it against the exe. Nothing of the game is in what K2XPC ships.
// The install folder holds what it needs (docs/K2XPC.md):
//   sdk/include/kz/*.h  sdk/game/*.cpp, k2xpc_game.def  sdk/lib/kz2.lib    the runtime's side
//   tools/ppurecomp.exe  tools/hooks.txt  tools/spurecomp/*.py               the recompilers
//   toolchain/llvm/bin/clang-cl.exe, lld-link.exe, lib/clang/*/include      the compiler
//   toolchain/python/python.exe                                             for the SPU recompiler and the shaders (KZ_PYTHON names another)
//   sdk/shaders/pipelines.k2x  tools/shaders/*.py  tools/psarc/psarc.py     the shaders: render states and program hashes, no code
#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>

// The copy K2XPC is made for: the disc with update 1.29 installed, whose decrypted EBOOT is the one built (its loaded segments' SHA-256)
struct GameRequired { const char* title_id; const char* app_ver; const char* segments_sha256; };
constexpr GameRequired kGameRequired{ "BCES00081", "01.29", "7aace058102049e51af6bdaa2b185e4e57a50ac07f2a9552c756d144f4012a49" };
// The copies that are this game. The USA disc and its update 1.29 are the European ones byte for byte except for the title ID in PARAM.SFO
// (checked 16 December 2026: the update's EBOOT.elf, the disc's data_ps3.psarc, EBOOT and movies), so one build serves both. tested: played through
// on the European copy; the USA one was only started and checked as far as the menus and a mission.
// The Asian disc's update 1.29 has the same EBOOT too, and players have played it (GitHub issues 6 and 52), but its data was never compared with ours: alike false, its updates
// are not mixed with the others'. A disc that is not listed runs as well when its own update holds this EBOOT: the EBOOT decides, not the title ID (1.0.4 got that wrong).
struct GameVersion { const char* title_id; const wchar_t* region; bool tested, alike; };
constexpr GameVersion kGameVersions[] = { { "BCES00081", L"European", true, true }, { "BCUS98116", L"USA", false, true }, { "BCAS20066", L"Asian", false, false } };
// Update 1.29's package holds the new EBOOT only. Its code needs the data that update 1.28 installed into the same folder (USRDIR/added_data_ps3.psarc
// and USRDIR/patch_data_ps3/*.pspatch): without it the game stops before its first screen (checked 16 December 2026). A console installs every update
// into one folder; a copy of the 1.29 package alone lacks it.
inline bool update_has_data(const std::filesystem::path& update) {
    std::error_code ec; if (!std::filesystem::exists(update / "USRDIR/added_data_ps3.psarc", ec)) return false;
    for (auto& f : std::filesystem::directory_iterator(update / "USRDIR/patch_data_ps3", ec)) if (f.path().extension() == ".pspatch") return true; return false;
}
inline const GameVersion* game_version(const std::string& id) { for (auto& v : kGameVersions) if (id == v.title_id) return &v; return nullptr; }

enum class EbootState { missing, encrypted, not_elf, other_copy, ok };
EbootState eboot_check(const std::filesystem::path& eboot, std::string* segments_sha256 = nullptr);

enum class BuildStage { idle, check, ppu, spu, compile, link, shaders, pipelines, done, failed, cancelled };
struct GameBuild {
    std::filesystem::path root;            // the install folder
    std::filesystem::path eboot;           // the player's EBOOT.elf: the update's (<update>/USRDIR/EBOOT.elf)
    std::filesystem::path disc;            // the folder holding the disc's PS3_GAME (data_ps3.psarc is there; the update patches it)
    std::filesystem::path out;             // where k2xpc_game.dll goes (and shaders/programs.bin); out/build while building
    std::filesystem::path gpu;             // the renderer's cache folder (<user>/gpu): the pipelines prepared for this PC
    std::filesystem::path dlc[10];         // map packs 1 to 9, where there are any: their shaders are prepared too
    unsigned jobs = 0;                     // threads the build may use (compilers at once, SPU recompiler and shader workers); 0: AUTO, compilers from processors and free memory
    bool shaders_only = false;             // the game code is there: only the shaders again
    // read by the launcher's window while the build runs
    std::atomic<BuildStage> stage{ BuildStage::idle };
    std::atomic<uint32_t> done{ 0 }, total{ 0 };
    std::atomic<bool> cancel{ false };
    std::mutex lock; std::string error;    // under lock
    std::string message() { std::lock_guard g(lock); return error; }
};
bool game_build_run(GameBuild& b);         // blocks; false: b.error says why
bool game_build_current(const std::filesystem::path& root, const std::filesystem::path& eboot, const std::filesystem::path& out); // the module is there and was built from this EBOOT by this K2XPC
// The program pack, the pipeline list and the driver cache are there
constexpr int kShaderTranslator = 3; // raise when the shader translator writes other code for the same programs: the driver's cache is of no use then, and the launcher has the shaders prepared again (2: constants rounded to half precision here, 18 December 2026; 3: polygon stipple, 22 December 2026)
// A map pack (dlc_N_data_ps3.psarc): whole (a decrypted PSARC archive with all its data there), still encrypted, or damaged. The game starts with any of them, but takes
// a file that is cut off for a good one until a map wants the missing part, so only whole ones reach it.
// data_ps3.psarc: what is wrong with it, in words for the player (missing, encrypted, damaged, or another archive under its name); empty when it is the game's
std::string archive_problem(const std::filesystem::path& file);
enum class PackState { whole, encrypted, damaged };
PackState pack_check(const std::filesystem::path& file);
// The packs in use, as "1:150611248 2:176158970" (number and size), from files[1] to files[9]; and whether the program pack was made with all of them (packs.txt beside it, prepare.py).
// tried: one that could not be read counts as well, or the launcher would ask for the shaders for ever
std::string packs_id(const std::filesystem::path* files);
bool packs_prepared(const std::filesystem::path& programs, const std::string& id, bool tried = false);
bool game_shaders_ready(const std::filesystem::path& out, const std::filesystem::path& gpu, const std::string& packs);
// CLEAR SHADER CACHE: they are deleted; PREPARE SHADERS makes them again
void game_shaders_clear(const std::filesystem::path& out, const std::filesystem::path& gpu);
std::filesystem::path game_install_root(); // the exe's folder; KZ_SDK_ROOT names another
std::filesystem::path game_tools_root();   // the folder of sdk, tools and toolchain: the same on Windows; on Linux the AppImage, while game_install_root is the player's ~/K2XPC
unsigned game_build_threads();             // this PC's processor threads
unsigned game_build_auto_jobs();           // what AUTO takes for the compilers: the threads, as far as the free memory allows (about 1.5 GB each)
