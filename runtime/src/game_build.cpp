// See game_build.h. The compile and link commands are those of CMakeLists.txt for kz_ppu, kz_spu and k2xpc_game (Release): the
// module built here is the one built for development, so it runs the same and as fast.
#include "game_build.h"
#include "runtime.h"
#include "kz/game_link.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <sstream>
#include <windows.h>
#ifdef _WIN32
#include <bcrypt.h>
#else
#include "hashes.h"
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>
#pragma comment(lib, "bcrypt.lib")

namespace fs = std::filesystem;

namespace {
#ifdef _WIN32
constexpr char CLANG[] = "toolchain/llvm/bin/clang-cl.exe", LINKER[] = "toolchain/llvm/bin/lld-link.exe", PYTHON[] = "toolchain/python/python.exe", RECOMPILER[] = "tools/ppurecomp.exe", MODULE[] = "k2xpc_game.dll";
#else
constexpr char CLANG[] = "toolchain/llvm/bin/clang", LINKER[] = "toolchain/llvm/bin/ld.lld", PYTHON[] = "toolchain/python/bin/python3", RECOMPILER[] = "tools/ppurecomp", MODULE[] = "k2xpc_game.so";
#endif
#ifdef _WIN32
// SHA-256 with the system's provider
struct Sha256 {
    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
    Sha256() { BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0); BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0); }
    ~Sha256() { if (h) BCryptDestroyHash(h); if (alg) BCryptCloseAlgorithmProvider(alg, 0); }
    void add(const void* p, size_t n) { BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0); }
    std::string hex() { unsigned char d[32]; BCryptFinishHash(h, d, 32, 0); std::string s; char b[3]; for (unsigned char c : d) { snprintf(b, 3, "%02x", c); s += b; } return s; }
};
#endif
bool read_all(const fs::path& p, std::vector<uint8_t>& d) { std::ifstream f(p, std::ios::binary); if (!f) return false; d.assign(std::istreambuf_iterator<char>(f), {}); return true; }
uint64_t be(const uint8_t* p, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | p[i]; return v; }

// What was built from what: the EBOOT's segments, this K2XPC's game link and the bytes of everything the build uses
std::string stamp_of(const fs::path& root, const std::string& segments) {
    Sha256 s; s.add(segments.data(), segments.size()); s.add(&kGameLinkVersion, sizeof kGameLinkVersion);
    std::vector<fs::path> files;
    for (const char* d : { "sdk", "tools" }) for (auto& e : fs::recursive_directory_iterator(root / d, fs::directory_options::skip_permission_denied)) if (e.is_regular_file() && e.path().parent_path().filename() != "__pycache__") files.push_back(e.path()); // Python leaves those there as it runs
    for (const char* t : { CLANG, LINKER }) files.push_back(root / t);
    std::sort(files.begin(), files.end());
    for (auto& f : files) { std::vector<uint8_t> d; if (!read_all(f, d)) continue; auto n = fs::relative(f, root).generic_string(); s.add(n.data(), n.size()); s.add(d.data(), d.size()); }
    return s.hex();
}

#ifdef _WIN32
// Runs a program, its output into a file; the exit code, or -1 when it cannot start
int run(const std::wstring& cmd, const fs::path& log, const fs::path& dir = {}) {
    SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, TRUE };
    HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW si{ sizeof si }; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = out; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{}; std::wstring c = cmd;
    const BOOL ok = CreateProcessW(nullptr, c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, dir.empty() ? nullptr : dir.c_str(), &si, &pi);
    CloseHandle(out); if (!ok) return -1;
    WaitForSingleObject(pi.hProcess, INFINITE); DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return (int)code;
}
#else
int run(const std::wstring& cmd, const fs::path& log, const fs::path& dir = {}) { // the same command lines as on Windows: words apart by spaces, "quoted" where they hold some
    std::vector<std::string> w; bool in = false, quoted = false; std::string t; for (const char c : narrow(cmd.c_str())) { if (c == '"') { quoted = !quoted; in = true; } else if (c == ' ' && !quoted) { if (in) w.push_back(std::move(t)); t.clear(); in = false; } else { t += c; in = true; } } if (in) w.push_back(std::move(t));
    std::vector<char*> a; for (auto& x : w) a.push_back(x.data()); a.push_back(nullptr); int gone[2]; if (pipe2(gone, O_CLOEXEC)) return -1; const std::string to = log.string(), at = dir.string();
    const pid_t p = fork(); if (p < 0) { close(gone[0]); close(gone[1]); return -1; }
    if (!p) { const int o = open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644), n = open("/dev/null", O_RDONLY); dup2(n, 0); dup2(o, 1); dup2(o, 2); nice(10); if (at.empty() || !chdir(at.c_str())) execv(a[0], a.data()); const char bad = 1; if (write(gone[1], &bad, 1)) {} _exit(127); }
    close(gone[1]); char bad = 0; const bool failed = read(gone[0], &bad, 1) == 1; close(gone[0]); int st = 0; while (waitpid(p, &st, 0) < 0 && errno == EINTR) {} return failed ? -1 : WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}
#endif
// The same, reading the last "prepared N of M" of its output meanwhile
int run_counting(const std::wstring& cmd, const fs::path& log, GameBuild& b) {
    std::atomic<int> code{ INT_MIN }; std::thread t([&] { code = run(cmd, log); });
    while (code == INT_MIN) {
        Sleep(200); std::ifstream f(log); std::string l, last; while (std::getline(f, l)) if (!l.compare(0, 9, "prepared ")) last = l;
        unsigned d, n; if (sscanf(last.c_str(), "prepared %u of %u", &d, &n) == 2) { b.done = d; b.total = n; }
    }
    t.join(); return code;
}
std::wstring q(const fs::path& p) { return L"\"" + p.wstring() + L"\""; }
std::string utf8(const fs::path& p) { const auto u = p.u8string(); return std::string(u.begin(), u.end()); } // what the launcher shows, and what the linker reads: string() has only this Windows' own letters, and throws for others
std::string tail(const fs::path& log) { std::ifstream f(log); std::string s((std::istreambuf_iterator<char>(f)), {}); if (s.size() > 1500) s = "..." + s.substr(s.size() - 1500); return s; }

unsigned jobs_for_this_pc() {
    const unsigned cpus = std::max(1u, std::thread::hardware_concurrency());
    MEMORYSTATUSEX m{ sizeof m }; GlobalMemoryStatusEx(&m);
    const uint64_t free_mb = m.ullAvailPhys >> 20; const unsigned by_memory = (unsigned)std::max<uint64_t>(1, (free_mb > 2048 ? free_mb - 2048 : 0) / 1536); // about 1.5 GB per compiler for the largest files
    return std::max(1u, std::min(cpus, by_memory));
}
}

unsigned game_build_threads() { return std::max(1u, std::thread::hardware_concurrency()); }
unsigned game_build_auto_jobs() { return jobs_for_this_pc(); }
fs::path game_install_root() {
    if (const wchar_t* e = _wgetenv(L"KZ_SDK_ROOT")) return e;
#ifndef _WIN32 // the program is in an AppImage, which nothing can be written to: what is the player's has a folder of its own
    const char* h = getenv("HOME"); return fs::path(h && *h ? h : "/tmp") / "K2XPC";
#else
    wchar_t b[MAX_PATH]; GetModuleFileNameW(nullptr, b, MAX_PATH); return fs::path(b).parent_path();
#endif
}
fs::path game_tools_root() { // sdk, tools, toolchain
#ifndef _WIN32
    if (const char* e = getenv("KZ_TOOLS_ROOT")) return e; std::error_code ec; return fs::read_symlink("/proc/self/exe", ec).parent_path();
#else
    return game_install_root();
#endif
}

EbootState eboot_check(const fs::path& eboot, std::string* segments) {
    std::vector<uint8_t> d; if (!read_all(eboot, d)) return EbootState::missing;
    if (d.size() >= 4 && !memcmp(d.data(), "SCE\0", 4)) return EbootState::encrypted;   // a SELF: still as on the disc
    if (d.size() < 64 || be(d.data(), 4) != 0x7F454C46 || d[4] != 2) return EbootState::not_elf;
    Sha256 s; s.add(&d[24], 8);                                                         // entry, then every loaded segment
    const uint64_t ph = be(&d[32], 8); const unsigned n = (unsigned)be(&d[56], 2);
    for (unsigned i = 0; i < n; i++) {
        if (ph + (i + 1) * 56ull > d.size()) return EbootState::not_elf;
        const uint8_t* p = &d[ph + i * 56]; const uint64_t off = be(p + 8, 8), fsz = be(p + 32, 8);
        if (be(p, 4) != 1) continue; if (off + fsz > d.size()) return EbootState::not_elf;
        uint8_t h[24]; memcpy(h, p + 16, 8); memcpy(h + 8, p + 32, 8); memcpy(h + 16, p + 40, 8); s.add(h, 24); s.add(&d[off], fsz);
    }
    const std::string got = s.hex(); if (segments) *segments = got;
    return got == kGameRequired.segments_sha256 ? EbootState::ok : EbootState::other_copy;
}

// gpu/translator.txt: the translator the driver's cache was filled with (kShaderTranslator)
static bool translator_current(const fs::path& gpu) { std::ifstream f(gpu / "translator.txt"); int v = 0; return f >> v && v == kShaderTranslator; }
std::string packs_id(const fs::path* files) { std::string s; std::error_code ec; for (int n = 1; n <= 9; n++) if (!files[n].empty()) if (const auto z = fs::file_size(files[n], ec); !ec) s += (s.empty() ? "" : " ") + std::to_string(n) + ":" + std::to_string(z); return s; }
bool packs_prepared(const fs::path& programs, const std::string& id, bool tried) {
    if (id.empty()) return true; std::vector<std::string> have; { std::ifstream f(programs.parent_path() / "packs.txt"); for (std::string s; f >> s;) have.push_back(s); }
    std::istringstream want(id); for (std::string s; want >> s;) if (std::find(have.begin(), have.end(), s) == have.end() && !(tried && std::find(have.begin(), have.end(), s + "!") != have.end())) return false; return true;
}
bool game_shaders_ready(const fs::path& out, const fs::path& gpu, const std::string& packs) {
    std::error_code ec; const auto size = fs::file_size(out / "shaders/programs.bin", ec); if (ec || size < 1000000) return false; // about 4 MB; much less was collected from a wrong data_ps3.psarc
    return packs_prepared(out / "shaders/programs.bin", packs, true) && fs::exists(gpu / "pipelines.bin") && fs::exists(gpu / "driver_cache.bin") && translator_current(gpu);
}
void game_shaders_clear(const fs::path& out, const fs::path& gpu) {
    std::error_code ec; for (const fs::path& p : { out / "shaders/programs.bin", out / "shaders/packs.txt", gpu / "pipelines.bin", gpu / "driver_cache.bin" }) fs::remove(p, ec);
    kz_log("game build: shader cache cleared");
}
bool game_build_current(const fs::path& root, const fs::path& eboot, const fs::path& out) {
    std::string seg; if (eboot_check(eboot, &seg) != EbootState::ok || !fs::exists(out / MODULE)) return false;
    std::ifstream f(out / "k2xpc_game.stamp"); std::string s; f >> s; return s == stamp_of(game_tools_root(), seg);
}

PackState pack_check(const fs::path& file) {
    std::error_code ec; const uint64_t size = fs::file_size(file, ec); if (ec || size < 32) return PackState::damaged; std::ifstream f(file, std::ios::binary); std::vector<uint8_t> h(32); if (!f.read((char*)h.data(), 32)) return PackState::damaged;
    if (!memcmp(h.data(), "NPD", 4) || !memcmp(h.data(), "SCE", 4)) return PackState::encrypted; if (memcmp(h.data(), "PSAR", 4)) return PackState::damaged;
    auto be = [&](size_t at, int n) { uint64_t v = 0; while (n--) v = v << 8 | h[at++]; return v; }; const uint64_t toc = be(12, 4), each = be(16, 4), count = be(20, 4), block = be(24, 4);
    if (each != 30 || !count || !block || toc > size || toc > (64u << 20) || 32 + count * each > toc) return PackState::damaged;
    h.resize((size_t)toc); if (!f.read((char*)h.data() + 32, (std::streamsize)toc - 32)) return PackState::damaged;
    const int w = block <= 0x10000 ? 2 : block <= 0x1000000 ? 3 : 4; const size_t sizes = 32 + (size_t)(count * each), blocks = (h.size() - sizes) / w; // after the entries: the packed size of every block, 0 for a full one
    for (uint64_t i = 0; i < count; i++) { const size_t e = 32 + (size_t)(i * each); uint64_t b = be(e + 16, 4), left = be(e + 20, 5), at = be(e + 25, 5);
        for (; left; b++) { if (b >= blocks) return PackState::damaged; const uint64_t n = be(sizes + (size_t)b * w, w), want = std::min(left, block); at += n ? n : block; if (at > size) return PackState::damaged; left -= want; } }
    return PackState::whole;
}
// Which archive it is, by its table: the MD5 of every file's name in capitals, as the engine looks them up. system.core is the first one the game cannot do without
enum class Archive { game, update, pack, other };
static Archive archive_kind(std::ifstream& f) {
    unsigned char h[32]; f.clear(); f.seekg(0); if (!f.read((char*)h, 32)) return Archive::other; auto be = [](const unsigned char* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; };
    const uint32_t toc = be(h + 12), each = be(h + 16), count = be(h + 20); if (each != 30 || toc > (64u << 20) || 32 + (uint64_t)count * each > toc) return Archive::other;
    std::vector<unsigned char> t((size_t)count * each); if (!f.read((char*)t.data(), (std::streamsize)t.size())) return Archive::other;
    static const struct { unsigned char name[17]; Archive is; } known[] = {
        { "\x18\x4c\x40\xbf\x8f\xd4\x85\x7e\xdb\x1c\x13\xd4\xe5\x49\x9b\x9f", Archive::game },   // LocalCachePS3/lumps/system.core
        { "\xac\xc6\x3a\x32\x10\x75\x55\xc3\x6c\x7b\xc7\x71\x25\x94\x8c\xd1", Archive::update }, // interface/svo/../online/creategame/optionsmissions.jsp
        { "\x8b\x18\xfb\x0e\x47\xcc\x56\x73\xb0\x3d\x2d\xc6\x5a\x25\xf8\x63", Archive::pack }, { "\x3e\x67\xba\x12\x78\x73\x41\x18\xf7\x71\xe1\x5b\x5a\xca\x81\x4e", Archive::pack },
        { "\xb6\x20\x03\x06\x2c\x50\xf6\xa7\x86\x0d\x48\xda\x96\xf7\xf1\x16", Archive::pack } }; // each pack's first level
    Archive is = Archive::other; for (uint32_t i = 0; i < count; i++) for (auto& k : known) if (!memcmp(&t[(size_t)i * each], k.name, 16)) { if (k.is == Archive::game) return k.is; is = k.is; } return is;
}
// What is wrong with the game's data_ps3.psarc, in words for the player; empty when it is the game's
std::string archive_problem(const fs::path& a) {
    const auto u8 = a.u8string(); const std::string path(u8.begin(), u8.end()); // the launcher shows it as UTF-8
    std::error_code ec; const auto size = fs::file_size(a, ec);
    if (ec) return "The game's data_ps3.psarc is missing. Copy it from PS3_GAME\\USRDIR on your Killzone 2 disc (about 6.5 GB) to " + path;
    if (size == 0) return "data_ps3.psarc is empty (0 bytes): " + path + "\nCopy it again from your game.";
    std::ifstream f(a, std::ios::binary); unsigned char h[4096]{}; f.read((char*)h, sizeof h); const size_t n = (size_t)f.gcount();
    if (n >= 4 && !memcmp(h, "PSAR", 4)) { // GitHub issue 81: the update's small archive under this name was built from and started, and the game closed without a word
        const Archive is = archive_kind(f); if (is == Archive::game) return {}; char mb[32]; snprintf(mb, sizeof mb, "%.0f MB", std::max(1., size / 1048576.)); // as Explorer counts
        return std::string("The game's data_ps3.psarc is the wrong file: ") + (is == Archive::update ? "the update's added_data_ps3.psarc under another name" : is == Archive::pack ? "a map pack under another name" : "another archive") + " (" + mb + "; the real one is about 6.5 GB). Replace it with the data_ps3.psarc from PS3_GAME\\USRDIR on your Killzone 2 disc.";
    }
    char first[64]; snprintf(first, sizeof first, "%02X %02X %02X %02X", h[0], h[1], h[2], h[3]);
    const std::string where = path + " (" + std::to_string(size) + " bytes, it starts with " + first + ")";
    if (n >= 4 && (!memcmp(h, "NPD", 4) || !memcmp(h, "SCE", 4))) return "data_ps3.psarc is still encrypted: " + where + "\nK2XPC never decrypts game files. Decrypt it with your own tools first, as with the EBOOT.";
    if (std::all_of(h, h + n, [](unsigned char c) { return c == 0; })) return "data_ps3.psarc starts with zeros, so the copy is incomplete or damaged: " + where + "\nCopy it again from your game.";
    return "data_ps3.psarc is not a PSARC archive, so it is damaged or not this game's: " + where + "\nCopy it again from your game.";
}

bool game_build_run(GameBuild& b) {
    auto fail = [&](std::string why) { { std::lock_guard g(b.lock); b.error = std::move(why); } b.stage = b.cancel ? BuildStage::cancelled : BuildStage::failed; kz_log("game build: %s", b.message().c_str()); return false; };
    const fs::path& R = b.root; const fs::path T = game_tools_root(), work = b.out / "build";
    b.stage = BuildStage::check; b.done = 0; b.total = 0;
    std::string seg;
    switch (eboot_check(b.eboot, &seg)) {
    case EbootState::missing: return fail("EBOOT.elf cannot be read: " + utf8(b.eboot));
    case EbootState::encrypted: return fail("EBOOT is still encrypted (as on the disc). Decrypt it with your own tools to EBOOT.elf first.");
    case EbootState::not_elf: return fail("EBOOT.elf is not a PS3 executable");
    case EbootState::other_copy: return fail("this EBOOT is not the one K2XPC is made for (BCES00081, BCUS98116 or BCAS20066 with update " + std::string(kGameRequired.app_ver) + " installed)");
    case EbootState::ok: break;
    }
#ifdef _WIN32
    wchar_t self_path[MAX_PATH]; GetModuleFileNameW(nullptr, self_path, MAX_PATH); const fs::path implib = T / "sdk/lib" / (fs::path(self_path).stem().wstring() + L".lib"); // the exe's own: the module imports from it by name
#else
    const fs::path self = fs::read_symlink("/proc/self/exe"), implib = T / "sdk/game/exports.cpp";
#endif
    for (const fs::path& p : { T / RECOMPILER, T / "tools/hooks.txt", T / "tools/spurecomp/spurecomp.py", T / CLANG, T / LINKER, implib, T / "sdk/game/k2xpc_game.def" })
        if (!fs::exists(p)) return fail("this K2XPC is incomplete: " + utf8(p) + " is missing");
    fs::path python = T / PYTHON; if (const wchar_t* e = _wgetenv(L"KZ_PYTHON")) python = e;
    std::error_code ec; fs::remove_all(work, ec); fs::create_directories(work / "ppu"); fs::create_directories(work / "spu"); fs::create_directories(work / "obj");
    const fs::path ppu = work / "ppu", spu = work / "spu", obj = work / "obj";
    // The game's archive, checked before the long build: the shaders are collected from it at the end
    if (b.disc.empty() && b.eboot.parent_path().parent_path().filename() != "PS3_GAME") { // the update's EBOOT: its disc is KZ_DISC, or the folder next to the update that holds PS3_GAME, as the game finds it (fs.cpp)
        if (const wchar_t* e = _wgetenv(L"KZ_DISC")) b.disc = e;
        else for (auto& d : fs::directory_iterator(fs::absolute(b.eboot).parent_path().parent_path().parent_path(), ec)) if (fs::exists(d.path() / "PS3_GAME/USRDIR/data_ps3.psarc")) { b.disc = d.path(); break; }
    }
    const fs::path archive = b.disc.empty() ? b.eboot.parent_path() / "data_ps3.psarc" : b.disc / "PS3_GAME/USRDIR/data_ps3.psarc";
    if (std::string why = archive_problem(archive); !why.empty()) return fail(why);

    const unsigned workers = b.jobs ? b.jobs : game_build_threads(); // for what needs little memory per worker: all but the compilers
    if (!b.shaders_only) { // the game code; a shaders-only run (after CLEAR SHADER CACHE) goes straight to the shaders
    b.stage = BuildStage::ppu;
    if (int r = run(q(T / RECOMPILER) + L" " + q(b.eboot) + L" " + q(ppu) + L" " + q(T / "tools/hooks.txt") + L" --jobs " + std::to_wstring(workers), work / "ppurecomp.log"); r) return fail("the PPU recompiler failed (" + std::to_string(r) + "):\n" + tail(work / "ppurecomp.log"));
    if (b.cancel) return fail("cancelled");
    b.stage = BuildStage::spu;
    if (int r = run(q(python) + L" -E -s " + q(T / "tools/spurecomp/spurecomp.py") + L" " + q(b.eboot) + L" " + q(spu) + L" --jobs " + std::to_wstring(workers), work / "spurecomp.log"); r) return fail(r < 0 ? "Python cannot be started: " + utf8(python) : "the SPU recompiler failed (" + std::to_string(r) + "):\n" + tail(work / "spurecomp.log"));
    if (b.cancel) return fail("cancelled");

    // Compile: the flags of CMakeLists.txt (Release), PPU and SPU each with their own
#ifdef _WIN32
    const std::wstring common = L" /nologo -TP /DWIN32 /D_WINDOWS /EHsc /O2 /Ob2 /DNDEBUG -std:c++20 -MT -march=x86-64-v3 -clang:-ffp-contract=off -fno-strict-aliasing";
    const std::wstring game = L" /X -D__MM_MALLOC_H /clang:-fno-math-errno -Zl -I" + q(T / "sdk/include");
    const std::wstring ppu_flags = common + L" -DKZ_GAME_DLL -O2 -GS- -EHs-c- -Wno-unused-label -Wno-unused-variable /clang:-fno-slp-vectorize" + game;
    const std::wstring spu_flags = common + L" -DKZ_GAME_DLL /O2 /arch:AVX2 /EHs-c- /GR- /GS- -Wno-unused-label /clang:-frounding-math /clang:-fdenormal-fp-math=preserve-sign /clang:-ffp-contract=off" + game;
    // Every file of the PPU part begins with the same 50,000 declarations: read once here, they save each of them a quarter of its time. The code that comes out is the same.
    const fs::path pch = work / "ppu_funcs.pch"; { std::ofstream(work / "ppu_pch.cpp") << "#include \"ppu_funcs.h\"\n"; }
    const std::wstring ppu_pch_flags = ppu_flags + L" -Yuppu_funcs.h -Fp" + q(pch) + L" -I" + q(ppu);
    if (int r = run(q(T / CLANG) + ppu_flags + L" -Ycppu_funcs.h -Fp" + q(pch) + L" -I" + q(ppu) + L" -c " + q(work / "ppu_pch.cpp") + L" /Fo" + q(work / "ppu_pch.obj"), work / "ppu_pch.log"); r)
        return fail("compiling ppu_funcs.h failed (" + std::to_string(r) + "):\n" + tail(work / "ppu_pch.log"));
#else
    const std::wstring common = L" -std=c++20 -O2 -DNDEBUG -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing -fno-math-errno -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti -fno-stack-protector -DKZ_GAME_DLL -D__MM_MALLOC_H -Wno-unused-label -Wno-unused-variable -nostdlibinc -I" + q(T / "sdk/game") + L" -I" + q(T / "sdk/include") + L" -include " + q(T / "sdk/game/prefix.h");
    const std::wstring ppu_flags = common + L" -fno-slp-vectorize", spu_flags = common + L" -frounding-math -fdenormal-fp-math=preserve-sign";
    const fs::path pch = work / "ppu_funcs.pch"; { std::ofstream(work / "ppu_pch.h") << "#include \"ppu_funcs.h\"\n"; }
    const std::wstring ppu_pch_flags = ppu_flags + L" -include-pch " + q(pch) + L" -I" + q(ppu);
    if (int r = run(q(T / CLANG) + ppu_flags + L" -I" + q(ppu) + L" -x c++-header " + q(work / "ppu_pch.h") + L" -o " + q(pch), work / "ppu_pch.log"); r)
        return fail("compiling ppu_funcs.h failed (" + std::to_string(r) + "):\n" + tail(work / "ppu_pch.log"));
#endif
#ifdef _WIN32
    const std::wstring OBJ_TO = L" /Fo";
#else
    const std::wstring OBJ_TO = L" -o ";
#endif
    struct Unit { fs::path src; const std::wstring* flags; uintmax_t size; fs::path o; };
    std::vector<Unit> units;
    for (auto& e : fs::directory_iterator(ppu)) if (e.path().extension() == ".cpp") units.push_back({ e.path(), &ppu_pch_flags, e.file_size(), obj / (L"ppu_" + e.path().stem().wstring() + L".obj") });
    for (auto& e : fs::directory_iterator(spu)) if (e.path().extension() == ".cpp") units.push_back({ e.path(), &spu_flags, e.file_size(), obj / (L"spu_" + e.path().stem().wstring() + L".obj") });
    units.push_back({ T / "sdk/game/game_module.cpp", &ppu_flags, 0, obj / "game_module.obj" });
#ifdef _WIN32
    units.push_back({ T / "sdk/game/fltused.cpp", &ppu_flags, 0, obj / "fltused.obj" });
#else
    units.push_back({ T / "sdk/game/exports.cpp", &ppu_flags, 0, obj / "exports.obj" });
#endif
    if (units.size() < 100) return fail("the recompilers wrote too little (" + std::to_string(units.size()) + " files)");
    std::sort(units.begin(), units.end(), [](const Unit& x, const Unit& y) { return x.size > y.size; }); // the largest first, so that none is left alone at the end
    b.stage = BuildStage::compile; b.total = (uint32_t)units.size();
    const unsigned jobs = b.jobs ? b.jobs : jobs_for_this_pc(); kz_log("game build: %zu files, %u at once", units.size(), jobs);
    std::atomic<size_t> next{ 0 }; std::atomic<bool> bad{ false }; std::string first_error; std::mutex em;
    std::vector<std::thread> pool;
    for (unsigned j = 0; j < jobs; j++) pool.emplace_back([&] {
        for (size_t i; !bad && !b.cancel && (i = next++) < units.size();) {
            const Unit& u = units[i]; const fs::path log = u.o.wstring() + L".log";
            if (int r = run(q(T / CLANG) + *u.flags + L" -c " + q(u.src) + OBJ_TO + q(u.o), log); r) {
                std::lock_guard g(em); if (!bad.exchange(true)) first_error = "compiling " + u.src.filename().string() + " failed (" + std::to_string(r) + "):\n" + tail(log);
            } else b.done++;
        }
    });
    for (auto& t : pool) t.join();
    if (b.cancel) return fail("cancelled");
    if (bad) return fail(first_error);

    // Link against the exe only: no C library, no entry point
    b.stage = BuildStage::link;
    const fs::path dll = work / MODULE;
#ifdef _WIN32
    { std::ofstream rsp(work / "link.rsp"); for (auto& u : units) rsp << "\"" << utf8(u.o) << "\"\n"; rsp << "\"" << utf8(implib) << "\"\n"; } // in UTF-8, as lld reads it: a folder can have any letters
    if (int r = run(q(T / LINKER) + L" /nologo /dll /machine:x64 /INCREMENTAL:NO /NODEFAULTLIB /NOENTRY /OPT:REF /OPT:ICF /DEF:" + q(T / "sdk/game/k2xpc_game.def") +
                    L" /implib:" + q(work / "k2xpc_game.lib") + L" /out:" + q(dll) + L" @" + q(work / "link.rsp"), work / "link.log"); r)
        return fail("linking failed (" + std::to_string(r) + "):\n" + tail(work / "link.log"));
#else
    { std::ofstream rsp(work / "link.rsp"); for (auto& u : units) rsp << "\"" << u.o.string() << "\"\n"; }
    if (int r = run(q(T / LINKER) + L" -shared -O1 --gc-sections --icf=safe -z now -z relro -z noexecstack --hash-style=gnu -soname k2xpc_game.so -o " + q(dll) + L" @" + q(work / "link.rsp"), work / "link.log"); r)
        return fail("linking failed (" + std::to_string(r) + "):\n" + tail(work / "link.log"));
#endif
    fs::rename(dll, b.out / MODULE, ec); if (ec) { fs::copy_file(dll, b.out / MODULE, fs::copy_options::overwrite_existing, ec); if (ec) return fail("cannot write " + utf8(b.out / MODULE)); }
    if (!_wgetenv(L"KZ_KEEP_BUILD")) fs::remove_all(work / "ppu", ec), fs::remove_all(work / "spu", ec), fs::remove_all(work / "obj", ec), fs::remove(pch, ec); // 300 MB of sources and objects
    }

    // The shaders: the programs of the player's copy, and the pipelines K2XPC lists filled in with them and compiled for this PC
    b.stage = BuildStage::shaders; b.done = 0; b.total = 0;
    const fs::path patches = b.eboot.parent_path() / "patch_data_ps3", programs = b.out / "shaders/programs.bin", gpu = b.gpu.empty() ? R / "userdata/gpu" : b.gpu;
    fs::create_directories(programs.parent_path(), ec); fs::create_directories(gpu, ec);
    std::wstring packs; for (int n = 1; n <= 9; n++) if (!b.dlc[n].empty()) packs += L" --pack " + std::to_wstring(n) + L" " + q(b.dlc[n]);
    if (int r = run(q(python) + L" -E -s " + q(T / "tools/shaders/prepare.py") + L" " + q(archive) + L" " + q(b.eboot) + L" " + q(T / "sdk/shaders/pipelines.k2x") + L" " + q(programs) + L" " + q(gpu) + L" --jobs " + std::to_wstring(b.jobs ? b.jobs : std::max(1u, game_build_threads() - 1)) + (fs::is_directory(patches) ? L" --patches " + q(patches) : L"") + packs, work / "shaders.log"); r)
        return fail(r < 0 ? "Python cannot be started: " + utf8(python) : "collecting the shaders failed (" + std::to_string(r) + "):\n" + tail(work / "shaders.log"));
    if (b.cancel) return fail("cancelled");
    b.stage = BuildStage::pipelines;
    if (!translator_current(gpu)) { fs::remove(gpu / "driver_cache.bin", ec); fs::remove(gpu / "translator.txt", ec); } // made with other shader code: nothing of it would be used again
#ifdef _WIN32
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr, self, MAX_PATH);
#endif
    if (int r = run_counting(q(self) + L" --prepare-shaders " + q(gpu) + L" " + q(programs) + L" " + std::to_wstring(workers), work / "pipelines.log", b); r)
        return fail("preparing the shaders failed (" + std::to_string(r) + "):\n" + tail(work / "pipelines.log"));
    { std::ofstream s(gpu / "translator.txt"); s << kShaderTranslator << "\n"; }

    { std::ofstream s(b.out / "k2xpc_game.stamp"); s << stamp_of(T, seg) << "\n"; }
    if (!_wgetenv(L"KZ_KEEP_BUILD")) fs::remove_all(work, ec);
    b.stage = BuildStage::done; kz_log("game build: done");
    return true;
}
