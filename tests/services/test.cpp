// Tests of the native system services. Library functions are called the way the engine calls them: through guest memory, with callbacks that
// read and write structures at the offsets found in the engine's own code. Expected movie data come from a recording of a real PS3.
// usage: services_tests <EBOOT.elf> <empty folder for user data> [test]
#include "../../runtime/src/ac3.h"
#include "../../runtime/src/audio_out.h"
#include "../../runtime/src/gcm.h"
#include "../../runtime/src/h264.h"
#include "../../runtime/src/local_server.h"
#include "../../runtime/src/net_settings.h"
#include "../../runtime/src/port_settings.h"
#include "../../runtime/src/port_text.h"
#include "../../runtime/src/save_store.h"
#include "../../runtime/src/services.h"
#include "../../runtime/src/sysutil.h"
#include "../../runtime/src/trophy_store.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <fstream>
#include <sstream>
#include <iterator>
#include <winsock2.h>
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <random>
#include <set>
#include <thread>
namespace fs = std::filesystem;
void ac3_dct4_256(const float* X, float* out);

static std::atomic<int> checks{ 0 }, failures{ 0 };
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL line %d: %s  ", __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); } } while (0)
static double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ---- guest side
static PPUContext& self() { return thread_self()->ctx; }
static u32 galloc(u32 n) { return svc_alloc(n, 128); }
static u32 gstr(const char* s) { u32 a = galloc((u32)strlen(s) + 1); strcpy((char*)P(a), s); return a; }
template <class... T> static u32 lib(const char* name, T... a) {
    ImportFn f = import_lookup(name); if (!f) kz_fatal(nullptr, "%s is not implemented", name);
    PPUContext& c = self(); u64 keep = c.r[1], v[] = { (u64)a..., 0 }; c.r[1] -= 0x200;
    for (u32 i = 0; i < sizeof...(a); i++) if (i < 8) c.r[3 + i] = v[i]; else st64(P(c.r[1] + 0x70 + (i - 8) * 8), v[i]);
    f(c, g_mem); c.r[1] = keep; return (u32)c.r[3];
}
template <class... T> static u32 sys(u32 num, T... a) {
    PPUContext& c = self(); u64 v[] = { (u64)a..., 0 }; for (u32 i = 0; i < sizeof...(a); i++) c.r[3 + i] = v[i];
    if (!syscall_dispatch(c, g_mem, num)) kz_fatal(nullptr, "syscall %u", num); return (u32)c.r[3];
}
using Fn = std::function<u64(PPUContext&)>; static Fn slots[8];
template <int N> static PPU_FUNC(tramp) { ctx.r[3] = slots[N](ctx); }
template <int N> static u32 callback(Fn f) { static u32 d = native_descriptor(tramp<N>); slots[N] = std::move(f); return d; } // descriptor a guest structure can hold
#define ARG(n) ((u32)ctx.r[3 + (n)])

// ---- save data on disk
static std::vector<u8> bytes(const fs::path& p) { std::vector<u8> d; read_file(p, d); return d; }
static int countdown; struct PowerCut {}; static void cut(const char*) { if (countdown && !--countdown) throw PowerCut{}; }
static int version(const fs::path& root) { // 1 or 2 when the save is exactly that version, 0 when it is missing, -1 when it is anything else
    fs::path d = root / "GAME"; if (!fs::exists(d)) return 0; SaveStore s(root); SaveInfo i; if (!s.info("GAME", i)) return -1;
    size_t n = std::distance(fs::directory_iterator(d), fs::directory_iterator());
    std::vector<u8> a(40000, 1), a2(40000, 1), b(100, 7), c(3000, 9); std::fill(a2.begin() + 1000, a2.begin() + 2000, (u8)2);
    if (i.title == "one" && n == 3 && bytes(d / "A.DAT") == a && bytes(d / "B.DAT") == b) return 1;
    if (i.title == "two" && n == 3 && bytes(d / "A.DAT") == a2 && bytes(d / "C.DAT") == c) return 2; return -1;
}
static bool make_one(SaveStore& s) {
    std::vector<u8> a(40000, 1), b(100, 7); SaveInfo i; i.title = "one";
    return s.begin("GAME", false) && s.set_info(i) && s.write("A.DAT", a.data(), a.size(), 0, true) && s.write("B.DAT", b.data(), b.size(), 0, true) && s.commit();
}
static bool make_two(SaveStore& s) {
    std::vector<u8> a(1000, 2), c(3000, 9); SaveInfo i; i.title = "two";
    return s.begin("GAME", true) && s.set_info(i) && s.write("A.DAT", a.data(), a.size(), 1000, false) && s.erase("B.DAT") && s.write("C.DAT", c.data(), c.size(), 0, true) && s.commit();
}
static void test_store() {
    fs::path root = fs_user_root() / "store";
    CHECK(!SaveStore::valid_dir("..")); CHECK(!SaveStore::valid_dir("a/b")); CHECK(SaveStore::valid_dir("BCES00081-KILLZONE2"));
    CHECK(!SaveStore::valid_file("PARAM.SFO")); CHECK(!SaveStore::valid_file("..\\X")); CHECK(SaveStore::valid_file("CHECKPNT.DAT")); CHECK(!SaveStore::valid_file("TOOLONGNAME.DAT"));
    int cuts = 0, kept_old = 0, kept_new = 0; bool through = false;
    for (int n = 1; !through && n < 200; n++) for (int m = 0; m < 12; m++) { // cut the power at step n of the change, then at step m of the repair
        std::error_code ec; fs::remove_all(root, ec); fs::create_directories(root); SaveStore::step = nullptr; { SaveStore s(root); CHECK(make_one(s)); }
        auto* dying = new SaveStore(root); bool said_ok = false; SaveStore::step = cut; countdown = n; // never destroyed: a process that loses power cleans nothing up
        try { said_ok = make_two(*dying); through = countdown > 0; } catch (PowerCut&) { cuts++; }
        if (m) { countdown = m; try { SaveStore(root).recover("GAME"); } catch (PowerCut&) {} }
        countdown = 0; SaveStore::step = nullptr; SaveStore(root).recover("GAME");
        int v = version(root); kept_old += v == 1; kept_new += v == 2; CHECK(v == 1 || v == 2, "cut %d/%d left version %d", n, m, v); if (said_ok) CHECK(v == 2);
        CHECK(std::distance(fs::directory_iterator(root), fs::directory_iterator()) == 1, "leftovers after cut %d/%d", n, m);
        if (through) break;
    }
    printf("  %d power cuts, %d kept the old save, %d the new one\n", cuts, kept_old, kept_new); CHECK(through); CHECK(kept_old > 20 && kept_new > 5);
    { SaveStore s(root); CHECK(s.begin("GAME", true)); u8 x = 5; s.write("A.DAT", &x, 1, 0, true); s.abort(); CHECK(version(root) == 2, "an abandoned change left traces"); }
    HANDLE h = CreateFileW((root / "GAME/A.DAT").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    std::thread t([&] { Sleep(300); CloseHandle(h); }); SaveStore s(root); CHECK(make_one(s)); t.join(); s.recover("GAME"); CHECK(version(root) == 1, "a file held open by another program for 0.3 s");
}
static void test_savedata() { // the engine's protocol: offsets as in 0x2F4360, 0x2F4E78, 0x2F5210, 0x2F5410
    u32 dir = gstr("BCES00081-KILLZONE2"), sb = galloc(0x28), list = galloc(448), data = galloc(0x10000), name = gstr("PROFILE.DAT"), back = galloc(0x10000);
    st32(P(sb + 4), 8); st32(P(sb + 0x20), 448); st32(P(sb + 0x24), list); for (u32 i = 0; i < 50000; i++) st8(P(data + i), (u8)(i * 7 + (i >> 8)));
    int step = 0, mode = 0; u32 seen_new = 9, files = 0; std::string title; u64 size = 0; u32 user = 0xABCD1234; // mode 0 load, 1 save, 2 a save the game gives up
    u32 stat = callback<0>([&](PPUContext& ctx) -> u64 {
        u32 r = ARG(0), g = ARG(1), s = ARG(2); CHECK(ld32(P(r + 16)) == user); seen_new = ld32(P(g + 4)); files = ld32(P(g + 0x660)); CHECK(files == ld32(P(g + 0x65C)));
        CHECK((s32)ld32(P(g)) > 0); CHECK(!strcmp((char*)P(g + 0x20), "BCES00081-KILLZONE2")); title = (char*)P(g + 0x40);
        if (mode == 0) {
            if (seen_new) { st32(P(r), (u32)-4); return 0; } size = 0;
            for (u32 i = 0; i < files; i++) { u32 e = ld32(P(g + 0x664)) + i * 56; if (!strcmp((char*)P(e + 0x28), "PROFILE.DAT")) size = ld64(P(e + 8)); }
            st32(P(s + 4), 1); return 0;
        }
        u32 p = g + 0x40; strcpy((char*)P(p), "Killzone 2"); strcpy((char*)P(p + 0x80), "Chapter"); strcpy((char*)P(p + 0x100), "Detail text"); strcpy((char*)P(p + 0x508), "CONFIG"); st32(P(p + 0x500), 1); st32(P(s), p); return 0; });
    u32 file = callback<1>([&](PPUContext& ctx) -> u64 {
        u32 r = ARG(0), s = ARG(2); int k = step++; if (mode == 2 && k == 1) { st32(P(r), (u32)-2); return 0; }
        if (k == (mode ? 2 : 1)) { CHECK(ld32(P(ARG(1))) == (mode ? 10u : 50000u)); st32(P(r), 1); return 0; }
        st32(P(s), mode ? 1 : 0); st32(P(s + 8), k ? 2 : 0); if (!k) st32(P(s + 0x1C), name); st32(P(s + 0x24), k ? 10 : 50000); st32(P(s + 0x28), 50000); st32(P(s + 0x2C), mode ? data + (mode == 2 ? 100 : 0) : back); return 0; });
    auto run = [&](const char* f, int m) { mode = m; step = 0; return lib(f, 0, 0, dir, 0, sb, stat, file, 0xFFFFFFFFu, user); };
    CHECK(run("cellSaveDataUserAutoLoad", 0) == 0x8002B401); CHECK(seen_new == 1); // nothing saved yet
    CHECK(run("cellSaveDataUserAutoSave", 1) == 0); CHECK(step == 3); fs::path d = fs_user_root() / "dev_hdd0/home/00000001/savedata/BCES00081-KILLZONE2";
    CHECK(fs::file_size(d / "PROFILE.DAT") == 50000); CHECK(fs::file_size(d / "ICON0.PNG") == 10);
    CHECK(run("cellSaveDataUserAutoLoad", 0) == 0); CHECK(!seen_new && files == 2 && size == 50000 && title == "Killzone 2", "new %u files %u size %llu title %s", seen_new, files, size, title.c_str()); CHECK(!memcmp(P(back), P(data), 50000));
    CHECK(run("cellSaveDataUserAutoSave", 2) == 0x8002B401); memset(P(back), 0, 50000); CHECK(run("cellSaveDataUserAutoLoad", 0) == 0); CHECK(!memcmp(P(back), P(data), 50000), "a save the game gave up changed the old one");
    std::vector<u8> sfo = bytes(d / "PARAM.SFO"); replace_file(d / "PARAM.SFO", sfo.data(), 10); CHECK(run("cellSaveDataUserAutoLoad", 0) == 0x8002B406); // damaged, then saved anew
    CHECK(run("cellSaveDataUserAutoSave", 1) == 0); CHECK(seen_new == 1); CHECK(run("cellSaveDataUserAutoLoad", 0) == 0);
}

// ---- audio
static void test_mix() {
    const float k = 0.70710678f; float in[8] = { 0.1f, 0.2f, 0.3f, 0.4f, 0.05f, 0.06f, 0.07f, 0.08f }, o[8]; auto eq = [](float a, float b) { return std::fabs(a - b) < 1e-6f; };
    mix_down(in, 2, Downmix::none, 2, o, 1); CHECK(eq(o[0], 0.1f + k * (0.3f + 0.05f + 0.07f)) && eq(o[1], 0.2f + k * (0.3f + 0.06f + 0.08f)), "stereo"); // LFE is left out
    mix_down(in, 8, Downmix::none, 8, o, 1); CHECK(!memcmp(in, o, 16) && o[4] == in[6] && o[5] == in[7] && o[6] == in[4] && o[7] == in[5], "7.1: Windows has the back speakers before the sides");
    mix_down(in, 6, Downmix::none, 6, o, 1); CHECK(!memcmp(in, o, 24));
    mix_down(in, 6, Downmix::none, 8, o, 1); CHECK(o[4] == 0 && o[6] == in[4] && o[7] == in[5], "5.1 surrounds go to the sides of 7.1");
    mix_down(in, 8, Downmix::none, 6, o, 1); CHECK(eq(o[4], 0.05f + k * 0.07f) && eq(o[5], 0.06f + k * 0.08f));
    mix_down(in, 6, Downmix::none, 2, o, 1); CHECK(eq(o[0], 0.1f + k * (0.3f + 0.05f)), "headphones while the game mixes 5.1");
    mix_down(in, 2, Downmix::none, 8, o, 1); CHECK(o[2] == 0 && o[4] == 0, "stereo stays in front"); CHECK(audio_device_channels() >= 2);
    std::vector<float> s(256 * 2); Limiter l;
    for (int b = 0; b < 8; b++) { for (int i = 0; i < 512; i++) s[i] = 0.9f * std::sin(0.05f * (b * 256 + i / 2)); auto c = s; l.run(s.data(), 256, 2); CHECK(s == c, "quiet sound must pass unchanged"); }
    float last = s[510], jump = 0;
    for (int b = 8; b < 40; b++) { for (int i = 0; i < 512; i++) s[i] = 2.5f * std::sin(0.05f * (b * 256 + i / 2)); l.run(s.data(), 256, 2); for (int i = 0; i < 512; i += 2) { CHECK(std::fabs(s[i]) <= 1.0f); if (b > 8) jump = std::max(jump, std::fabs(s[i] - last)); last = s[i]; } }
    CHECK(jump < 0.15f, "step %.3f", jump); s[0] = NAN; s[1] = INFINITY; l.run(s.data(), 256, 2); CHECK(s[0] == 0 && s[1] == 0);
}
static void test_clock() { // ten minutes against a simulated sound card that runs off speed and reads in steps of 10 ms, with a late scheduler
    for (double ppm : { -300.0, 0.0, 80.0, 300.0 }) {
        std::mt19937 r(1); BlockClock c; c.start(0); double target = 480 * 1.5 + 128 + 192, buf = target + 480, dev = 0, low = 1e9, sum = 0, late = 0; int under = 0, n = 0;
        while (c.next < 600) {
            late = std::max(0.0, late * 0.5 + (r() % 100 < 2 ? (r() % 30) / 10000.0 : 0)); double pos = (c.next + late) * 48000 * (1 + ppm * 1e-6);
            while (dev + 480 <= pos) { dev += 480; if (buf < 480) under++; buf = std::max(0.0, buf - 480); }
            if (c.next > 30) { low = std::min(low, buf); sum += buf + 256; n++; }
            c.advance(buf + 256, target); buf += 256;
        }
        printf("  %+4.0f ppm: %d underruns, buffer never below %.0f, average %.0f of %.0f frames\n", ppm, under, low, sum / n, target); CHECK(!under); CHECK(std::fabs(sum / n - target) < 60, "the buffer drifts");
    }
}
static void test_ring() {
    u32 par = galloc(32), port = galloc(8), cfg = galloc(32), id = galloc(8), at = galloc(16), o = galloc(8); st64(P(par), 8); st64(P(par + 8), 8);
    CHECK(lib("cellAudioPortOpen", par, port) == 0x80310703, "not started yet"); CHECK(!lib("cellAudioInit")); CHECK(lib("cellAudioInit") == 0x80310701); CHECK(!lib("cellAudioPortOpen", par, port));
    st64(P(par), 3); CHECK(lib("cellAudioPortOpen", par, o) == 0x80310704); st64(P(par), 8);
    st64(P(par), 2); st64(P(par + 16), 1); CHECK(!lib("cellAudioPortOpen", par, o), "the headset's port"); // what the voice chat of an online match does
    for (double v : { 0.0, 1.0, 3.5 }) { self().f[1].d = v; CHECK(!lib("cellAudioSetPortLevel", ld32(P(o))), "level %g", v); }
    for (double v : { -1.0, 64.0, (double)NAN }) { self().f[1].d = v; CHECK(lib("cellAudioSetPortLevel", ld32(P(o))) == 0x80310704, "level %g", v); }
    CHECK(!lib("cellAudioPortClose", ld32(P(o)))); st64(P(par + 16), 0); st64(P(par), 8);
    u32 p = ld32(P(port)); CHECK(!lib("cellAudioGetPortConfig", p, cfg)); u32 idx = ld32(P(cfg)), data = ld32(P(cfg + 28)); CHECK(ld64(P(cfg + 8)) == 8 && ld64(P(cfg + 16)) == 8 && ld32(P(cfg + 24)) == 65536 && data && idx && ld32(P(cfg + 4)) == 1);
    u64 key = 0x8000CAFE02460300ull; CHECK(lib("cellAudioSetNotifyEventQueue", key) == 0x8031070D, "no such queue"); CHECK(!sys(128, id, at, key, 32)); CHECK(sys(128, o, at, key, 32) == 0x80010014, "key used twice"); CHECK(!lib("cellAudioSetNotifyEventQueue", key));
    std::atomic<bool> stop{ false }; std::vector<std::thread> load; // a busy PC
    for (unsigned i = 0; i < std::thread::hardware_concurrency(); i++) load.emplace_back([&] { volatile double x = 1; while (!stop) for (int k = 0; k < 10000; k++) x = x * 1.0000001; });
    CHECK(!lib("cellAudioPortStart", p)); CHECK(lib("cellAudioPortStart", p) == 0x80310706); AudioOutStats s0 = audio_out_stats(); double t0 = 0; int n = 0, wrong = 0; u64 last = 99;
    for (; n < 940; n++) {
        if (sys(130, ld32(P(id)), at, 500000)) { CHECK(false, "no event for 0.5 s"); break; }
        u64 now = ld64(P(idx)); if (n == 50) { t0 = seconds(); s0 = audio_out_stats(); } if (last != 99 && now != (last + 1) % 8) wrong++; last = now;
    }
    double rate = (n - 50) / (seconds() - t0); stop = true; for (auto& t : load) t.join(); AudioOutStats s1 = audio_out_stats();
    printf("  %.2f blocks/s (187.50 expected), %d index jumps, %s, underruns %llu, buffer %.0f of %.0f frames\n", rate, wrong, s1.device ? "device open" : "no audio device", s1.underruns - s0.underruns, s1.level, s1.target);
    CHECK(std::fabs(rate - 187.5) < 1.0); CHECK(wrong <= 5, "%d", wrong); CHECK(s1.underruns == s0.underruns, "ran dry on a busy PC");
    u32 tag = galloc(8), st = galloc(8); u64 cur = ld64(P(idx)); CHECK(!lib("cellAudioGetPortBlockTag", p, (cur + 2) % 8, tag)); u64 T = ld64(P(tag)); CHECK(lib("cellAudioGetPortTimestamp", p, T + 8, st) == 0x8031070F, "a time for a block that was not played"); Sleep(100);
    CHECK(!lib("cellAudioGetPortTimestamp", p, T, st)); u64 a = ld64(P(st)); CHECK(!lib("cellAudioGetPortTimestamp", p, T + 6, st)); s64 d = (s64)(ld64(P(st)) - a); CHECK(std::llabs(d - 32000) < 11000, "6 blocks take %lld us", d); CHECK(T % 8 == (cur + 2) % 8);
    CHECK(!lib("cellAudioRemoveNotifyEventQueue", key)); CHECK(!lib("cellAudioPortStop", p)); CHECK(!lib("cellAudioPortClose", p)); CHECK(lib("cellAudioPortStart", p) == 0x80310707); CHECK(!sys(129, ld32(P(id)))); CHECK(!lib("cellAudioQuit"));
    int ch = (int)lib("cellAudioOutGetSoundAvailability", 0, 0, 4, 0); CHECK(ch == audio_device_channels()); CHECK(lib("cellAudioOutGetSoundAvailability", 0, 1, 4, 0) == 0); CHECK(lib("cellAudioOutGetNumberOfDevice", 1) == 0);
}

// ---- movies
static fs::path movie(const char* n) { return fs_disc_root() / "PS3_GAME/USRDIR/MOVIES" / n; }
static void chunks(const fs::path& p, const char* id, const std::function<bool(std::vector<u8>&)>& f) { // AVI chunks in file order
    FILE* h = _wfopen(p.c_str(), L"rb"); if (!h) { CHECK(false, "cannot open a movie"); return; } u8 b[12]; fread(b, 1, 12, h); std::vector<u8> d;
    while (fread(b, 1, 8, h) == 8) {
        u32 n; memcpy(&n, b + 4, 4); if (!memcmp(b, "LIST", 4) || !memcmp(b, "RIFF", 4)) { u8 t[4]; fread(t, 1, 4, h); if (memcmp(t, "movi", 4)) _fseeki64(h, n - 4, SEEK_CUR); continue; }
        if (!memcmp(b, id, 4)) { d.resize(n); fread(d.data(), 1, n, h); if (n & 1) fgetc(h); if (!f(d)) break; } else _fseeki64(h, n + (n & 1), SEEK_CUR);
    }
    fclose(h);
}
static void test_ac3() {
    float X[256], y[256]; for (int i = 0; i < 256; i++) X[i] = (float)(i * 7919 % 101 - 50) / 50; ac3_dct4_256(X, y); double err = 0;
    for (int n = 0; n < 256; n++) { double s = 0; for (int k = 0; k < 256; k++) s += X[k] * std::cos(3.14159265358979 / 256 * (n + .5) * (k + .5)); err = std::max(err, std::fabs(s - y[n])); } CHECK(err < 1e-5, "transform %g", err);
    // Every frame must decode: a wrong entry in any allocation table makes the reader lose its place and meet impossible values.
    for (const char* m : { "GameIntro_PS3.avi", "Credits_TM_PS3.avi", "Dummy_PS3.avi" }) {
        Ac3Decoder d; std::vector<float> o(1536 * 6); int n = 0, bad = 0; chunks(movie(m), "01wb", [&](std::vector<u8>& c) { n++; bad += d.decode(c.data(), c.size(), 6, o.data()) != nullptr; return true; });
        printf("  %s: %d frames, %d bad\n", m, n, bad); CHECK(n > 400 && !bad);
    }
    // Loudness of movie seconds 60 to 66 in steps of 0.25 s, left and right, as recorded from a PS3 in stereo.
    static const float ps3[2][24] = {
        { .0211f, .0215f, .0188f, .0441f, .0460f, .0477f, .0435f, .0455f, .0447f, .0341f, .0198f, .0182f, .0189f, .0188f, .0184f, .0716f, .0354f, .0181f, .0110f, .0175f, .0251f, .0203f, .0222f, .0190f },
        { .0185f, .0191f, .0183f, .0454f, .0470f, .0502f, .0454f, .0466f, .0448f, .0358f, .0227f, .0364f, .0323f, .0205f, .0234f, .0728f, .0405f, .0317f, .0266f, .0304f, .0339f, .0291f, .0323f, .0275f } };
    std::vector<float> all; Ac3Decoder d; chunks(movie("GameIntro_PS3.avi"), "01wb", [&](std::vector<u8>& c) { size_t a = all.size(); all.resize(a + 3072); d.decode(c.data(), c.size(), 2, &all[a]); return all.size() < 48000 * 2 * 67; });
    float worst = 0; const double player = 0.66562 + 0.70710678 * 1.0114; // what the movie player's own mixer, followed by the fold-down, does to a stereo stream
    for (int c = 0; c < 2; c++) for (int k = 0; k < 24; k++) { double s = 0; size_t at = 48000 * 60 + k * 12000; for (int i = 0; i < 12000; i++) { double v = all[(at + i) * 2 + c] * player; s += v * v; } worst = std::max(worst, std::fabs((float)std::sqrt(s / 12000) / ps3[c][k] - 1)); }
    printf("  largest difference in loudness from the PS3 recording: %.1f %%\n", worst * 100); CHECK(worst < 0.04f);
    std::vector<u8> f; chunks(movie("GameIntro_PS3.avi"), "01wb", [&](std::vector<u8>& c) { f = c; return false; }); std::vector<float> o(1536 * 6); Ac3Frame h;
    CHECK(ac3_header(f.data(), f.size(), h) && h.acmod == 7 && h.lfe && h.bytes == 1792 && h.rate == 48000); CHECK(Ac3Decoder().decode(f.data(), 1000, 6, o.data()) != nullptr, "cut-off frame");
    std::mt19937 r(5); Ac3Decoder z; int refused = 0; bool wild = false;
    for (int i = 0; i < 3000 && !wild; i++) { auto g = f; for (int k = 0; k < 20; k++) g[8 + r() % (g.size() - 8)] ^= (u8)(1 << r() % 8); refused += z.decode(g.data(), g.size(), i & 1 ? 2 : 6, o.data()) != nullptr; for (float v : o) wild |= !(std::fabs(v) < 1e4f); }
    CHECK(!wild, "damaged data gave absurd samples"); CHECK(refused > 100);
}
static const int ps3_luma[9][16] = { // picture 1800 of GameIntro as a PS3 showed it: mean brightness of 16 x 9 blocks, from the recording
    { 44, 49, 50, 51, 54, 66, 98, 131, 176, 192, 189, 173, 77, 24, 37, 28 }, { 139, 81, 71, 71, 69, 65, 62, 81, 135, 165, 115, 81, 61, 28, 26, 3 }, { 119, 92, 87, 67, 79, 83, 92, 58, 57, 76, 78, 77, 48, 37, 37, 1 },
    { 137, 113, 123, 88, 116, 118, 92, 151, 95, 82, 77, 77, 77, 29, 27, 1 }, { 98, 74, 109, 82, 94, 115, 91, 94, 46, 44, 73, 76, 64, 26, 15, 1 }, { 44, 61, 65, 69, 78, 80, 46, 50, 49, 76, 43, 42, 63, 39, 8, 1 },
    { 49, 66, 33, 54, 66, 47, 71, 52, 49, 58, 72, 49, 43, 30, 27, 1 }, { 93, 118, 44, 57, 70, 47, 85, 65, 30, 31, 38, 21, 42, 21, 10, 4 }, { 80, 104, 41, 48, 44, 40, 82, 25, 37, 25, 50, 41, 49, 10, 7, 4 } };
static void test_video() { // through cellVdec, as the movie player does it
    u32 type = galloc(12), attr = galloc(16), res = galloc(0x40), cb = galloc(8), h = galloc(4), fmt = galloc(12), item = galloc(4), au = galloc(0x28), buf = galloc(2 << 20), pic = galloc(1280 * 720 * 4);
    st32(P(type), 1); st32(P(fmt), 1); st32(P(fmt + 4), 1); st8(P(fmt + 8), 255); std::atomic<int> pics{ 0 }, done{ 0 }, seq{ 0 }, err{ 0 }; std::atomic<bool> got{ false };
    st32(P(cb), callback<2>([&](PPUContext& ctx) -> u64 {
        u32 hd = ARG(0), msg = ARG(1); CHECK(ARG(3) == 77); if (msg == 0) done++; if (msg == 2) seq++; if (msg == 3) err++; if (msg != 1) return 0;
        auto call = [&](const char* n, u32 a, u32 b, u32 c) { ctx.r[3] = a; ctx.r[4] = b; ctx.r[5] = c; import_lookup(n)(ctx, g_mem); return (u32)ctx.r[3]; };
        CHECK(!call("cellVdecGetPicItem", hd, item, 0)); u32 it = ld32(P(item)); CHECK(ld32(P(it + 0x44)) != 1); bool want = ld32(P(it + 0x14)) == 1800;
        CHECK(!call("cellVdecGetPicture", hd, fmt, want ? pic : 0)); if (want) got = true; pics++; return 0; }));
    st32(P(cb + 4), 77); CHECK(!lib("cellVdecQueryAttrEx", type, attr)); CHECK(ld32(P(attr)) > 0); CHECK(!lib("cellVdecOpenEx", type, res, cb, h)); u32 hd = ld32(P(h));
    CHECK(lib("cellVdecDecodeAu", hd, 0, au) == 0x80610102, "no sequence"); CHECK(!lib("cellVdecStartSeq", hd)); int fed = 0; double t0 = seconds();
    chunks(movie("GameIntro_PS3.avi"), "00dc", [&](std::vector<u8>& c) {
        memcpy(P(buf), c.data(), c.size()); st32(P(au), buf); st32(P(au + 4), (u32)c.size()); st32(P(au + 12), (u32)fed);
        while (u32 e = lib("cellVdecDecodeAu", hd, 0, au)) { if (e != 0x80610103) { CHECK(false, "%08X", e); return false; } Sleep(1); }
        memset(P(buf), 0xEE, c.size()); return ++fed < 1900; }); // the buffer is overwritten at once: the decoder must have taken its copy
    while (u32 e = lib("cellVdecEndSeq", hd)) { if (e != 0x80610103) { CHECK(false, "%08X", e); break; } Sleep(1); }
    for (int i = 0; i < 300 && !seq; i++) Sleep(10);
    double t = seconds() - t0; printf("  %d access units, %d pictures, %.0f pictures/s\n", fed, pics.load(), fed / t); CHECK(pics == fed && done == fed && seq == 1 && !err, "%d %d %d %d", pics.load(), done.load(), seq.load(), err.load()); CHECK(fed / t > 120, "four times the speed of the movie"); CHECK(got);
    double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0, worst = 0;
    for (int r = 0; r < 9; r++) for (int c = 0; c < 16; c++) {
        double s = 0; for (int y = 0; y < 80; y++) for (int x = 0; x < 80; x++) { const u8* q = P(pic + ((r * 80 + y) * 1280 + c * 80 + x) * 4); s += .2126 * q[0] + .7152 * q[1] + .0722 * q[2]; }
        s /= 6400; double p = ps3_luma[r][c]; worst = std::max(worst, std::fabs(s - p)); sx += s; sy += p; sxx += s * s; syy += p * p; sxy += s * p;
    }
    double n = 144, cor = (n * sxy - sx * sy) / std::sqrt((n * sxx - sx * sx) * (n * syy - sy * sy)); printf("  picture 1800 against the PS3 recording: correlation %.5f, largest difference %.1f of 255\n", cor, worst); CHECK(cor > 0.999 && worst < 8); CHECK(P(pic)[3] == 255);
    CHECK(!lib("cellVdecStartSeq", hd), "a second sequence"); CHECK(!lib("cellVdecClose", hd)); CHECK(lib("cellVdecClose", hd) == 0x80610101);
    Picture q; q.width = 2; q.height = 2; q.y = { 235, 16, 81, 126 }; q.uv = { 128, 128 }; u8 o[16]; picture_convert(q, PicFormat::rgba, true, 9, o); CHECK(o[0] == 255 && o[1] == 255 && o[2] == 255 && o[3] == 9 && o[4] == 0);
    q.y = { 63, 63, 63, 63 }; q.uv = { 102, 240 }; picture_convert(q, PicFormat::argb, true, 1, o); CHECK(o[0] == 1 && o[1] > 252 && o[2] < 3 && o[3] < 3, "BT.709 red gives %d %d %d", o[1], o[2], o[3]); CHECK(picture_bytes(q, PicFormat::yuv420) == 6);
}

// ---- the rest
static void test_trophies() {
    fs::path trp = fs_disc_root() / "PS3_GAME/TROPDIR/NPWR00153_00/TROPHY.TRP", pr = fs_user_root() / "trophies/test.txt"; int plat; TrophyStore s; CHECK(s.load(trp, pr));
    CHECK(s.all().size() == 52 && s.all().at(1).name == "Corinth Ribbon" && s.all().at(0).grade == 'P' && s.all().at(42).grade == 'G' && s.all().at(19).hidden); CHECK(s.icon(1).size() == 24331);
    CHECK(s.unlock(0, 1, plat) == TrophyStore::Unlock::is_platinum); CHECK(s.unlock(99, 1, plat) == TrophyStore::Unlock::unknown); CHECK(s.unlock(3, 1000, plat) == TrophyStore::Unlock::ok && plat == -1); CHECK(s.unlock(3, 2000, plat) == TrophyStore::Unlock::already);
    TrophyStore t; CHECK(t.load(trp, pr)); CHECK(t.all().at(3).when == 1000 && !t.all().at(4).when, "progress survives a restart"); int got = 0;
    for (auto& [id, x] : s.all()) if (id && id != 3) { CHECK(t.unlock(id, 5, plat) == TrophyStore::Unlock::ok); got += plat == 0; CHECK((plat == 0) == (id == 51)); } CHECK(got == 1); CHECK(t.all().at(0).when == 5);
    u32 c = galloc(4), h = galloc(4), id = galloc(12), fl = galloc(16), n = galloc(4), pt = galloc(4); memcpy(P(id), "NPWR00153", 9);
    CHECK(lib("sceNpTrophyCreateContext", c, id, id, 0) == 0x80022902); CHECK(!lib("sceNpTrophyInit", 0, 0, 0xFFFFFFFF, 0)); CHECK(!lib("sceNpTrophyCreateContext", c, id, id, 0)); CHECK(!lib("sceNpTrophyCreateHandle", h));
    CHECK(lib("sceNpTrophyUnlockTrophy", ld32(P(c)), ld32(P(h)), 5, pt) == 0x80022904, "not registered yet"); int calls = 0;
    CHECK(!lib("sceNpTrophyRegisterContext", ld32(P(c)), ld32(P(h)), callback<3>([&](PPUContext&) -> u64 { calls++; return 0; }), 0, 0)); CHECK(calls == 1);
    CHECK(!lib("sceNpTrophyUnlockTrophy", ld32(P(c)), ld32(P(h)), 37, pt)); CHECK(ld32(P(pt)) == ~0u); CHECK(!lib("sceNpTrophyGetTrophyUnlockState", ld32(P(c)), ld32(P(h)), fl, n));
    const u32 all = fs_updated() ? 84 : 52; /* the update brings a set of its own, with the map packs' trophies */ CHECK(ld32(P(n)) == all && ld32(P(fl)) == 0 && ld32(P(fl + 4)) == 1u << 5); TrophyNotice no; CHECK(trophy_wait_notice(no, 5000) && no.id == 37 && !no.png.empty()); CHECK(!trophy_take_notice(no)); // written and announced by a thread of its own
    fs::path own = fs_user_root() / "dev_hdd0/home/00000001/trophy/NPWR00153_00.txt"; std::vector<u8> d; CHECK(read_file(own, d) && std::string(d.begin(), d.end()).starts_with("37 "), "progress is on the disk before the pop-up");
    CHECK(trophy_count() == (int)all && trophy_done() == 1 && trophy_complete(37) && !trophy_complete(5)); TrophyLine l; CHECK(trophy_line(1, l, LANG_EN) && l.name == "Corinth Ribbon" && l.grade == 'B' && !l.when); CHECK(trophy_line(37, l) && l.when); CHECK(!trophy_line(all, l));
    std::set<std::string> said; for (int i = 0; i < LANG_COUNT; i++) { CHECK(trophy_line(19, l, i) && !l.name.empty() && !l.detail.empty()); said.insert(l.detail); } CHECK(said.size() == 15, "15 languages, and English for Polish: %zu", said.size());
    gfx_step(GFX_TROPHIES, 1); CHECK(!port_settings().trophies); CHECK(!lib("sceNpTrophyUnlockTrophy", ld32(P(c)), ld32(P(h)), 5, pt)); CHECK(ld32(P(pt)) == ~0u); CHECK(!trophy_wait_notice(no, 300) && !trophy_complete(5) && trophy_done() == 1, "TROPHIES off: nothing is completed or shown");
    gfx_step(GFX_TROPHIES, 1); CHECK(port_settings().trophies); CHECK(!lib("sceNpTrophyUnlockTrophy", ld32(P(c)), ld32(P(h)), 5, pt)); CHECK(trophy_wait_notice(no, 5000) && no.id == 5 && trophy_done() == 2, "and on again it can still be earned");
}
static void test_system() {
    std::vector<u64> ev; u32 fn = callback<4>([&](PPUContext& ctx) -> u64 { ev.push_back(ctx.r[3]); CHECK(ARG(2) == 0x55); return 0; });
    CHECK(!lib("cellSysutilRegisterCallback", 0, fn, 0x55)); CHECK(!lib("cellSysutilCheckCallback")); CHECK(ev.empty()); CHECK(sysutil_request_exit()); CHECK(!sysutil_request_exit()); CHECK(ev.empty(), "events wait for the game");
    lib("cellSysutilCheckCallback"); CHECK(ev.size() == 1 && ev[0] == 0x101);
    u32 r = galloc(8); CHECK(!lib("cellNetCtlNetStartDialogLoadAsync", r)); lib("cellSysutilCheckCallback"); CHECK(ev.size() == 3 && ev[1] == 0x801 && ev[2] == 0x802);
    CHECK(!lib("cellNetCtlNetStartDialogUnloadAsync", r)); CHECK(ld32(P(r + 4)) == 0x80130190, "going online must not succeed"); lib("cellSysutilUnregisterCallback", 0); lib("cellSysutilCheckCallback"); CHECK(ev.size() == 3);
    CHECK(!lib("cellNetCtlInit")); CHECK(!lib("cellNetCtlGetState", r)); CHECK(ld32(P(r)) == 0); CHECK(lib("cellNetCtlGetInfo", 16, r) == 0x80130108); u32 s = lib("socket", 2, 1, 6); CHECK((s32)s > 0); CHECK(lib("connect", s, r, 16) == ~0u);
    u32 e = lib("_sys_net_errno_loc"); CHECK(ld32(P(e)) == 51); CHECK(!lib("socketclose", s)); CHECK(lib("inet_addr", gstr("10.1.2.3")) == 0x0A010203); CHECK(lib("inet_addr", gstr("host")) == ~0u); CHECK(lib("sceNpManagerGetNpId", r) == 0x8002AA0C); CHECK(lib("cellMicIsAttached", 0) == 0);

    u32 m = galloc(24); CHECK(lib("sys_lwmutex_lock", m, 0) == 0x80010005, "a mutex that was never created must not block"); u32 at = galloc(24); st32(P(at), 2); st32(P(at + 4), 0x20); CHECK(!lib("sys_lwmutex_create", m, at)); CHECK(!lib("sys_lwmutex_lock", m, 0)); CHECK(!lib("sys_lwmutex_unlock", m));
    u32 hp = lib("_sys_heap_create_heap", gstr("test"), 0x10000, 0, 0); std::vector<u32> b; std::mt19937 g(3);
    for (int i = 0; i < 4000; i++) {
        if (b.size() > 60 || (g() % 3 == 0 && !b.empty())) { size_t k = g() % b.size(); u32 a = b[k], n = ld32(P(a)); CHECK(ld32(P(a + n - 4)) == a, "heap blocks overlap"); lib("_sys_heap_free", hp, a); b.erase(b.begin() + k); }
        else { u32 n = 16 + g() % 5000 / 4 * 4, al = 16u << g() % 5, a = lib("_sys_heap_memalign", hp, al, n); CHECK(a && !(a & (al - 1))); st32(P(a), n); st32(P(a + n - 4), a); b.push_back(a); }
    }
    for (u32 a : b) lib("_sys_heap_free", hp, a); u32 t0, f0, f1; mem_info(t0, f0); CHECK(!lib("_sys_heap_delete_heap", hp)); mem_info(t0, f1); CHECK(f1 > f0, "memory comes back");
    u32 q = galloc(4); mem_info(t0, f0); CHECK(!sys(341, q, 0x400000)); mem_info(t0, f1); CHECK(f0 - f1 == 0x400000); CHECK(!sys(342, ld32(P(q)))); mem_info(t0, f1); CHECK(f0 == f1); u32 d = galloc(32); CHECK(!sys(872, d) && !sys(872, d + 16)); CHECK(!memcmp(P(d), P(d + 16), 16) && ld64(P(d)));
    u32 tk = galloc(16); CHECK(lib("cellRtcGetDayOfWeek", 2009, 2, 27) == 5); CHECK(!lib("cellRtcGetCurrentTick", tk)); CHECK(ld64(P(tk)) / 86400000000ull > 739000 && ld64(P(tk)) / 86400000000ull < 760000);
    u32 tx = galloc(32), ft = galloc(8); FILETIME now; GetSystemTimeAsFileTime(&now); CHECK(!lib("cellRtcGetWin32FileTime", tk, ft)); CHECK(std::llabs((s64)(ld64(P(ft)) - ((u64)now.dwHighDateTime << 32 | now.dwLowDateTime))) < 10000000); SYSTEMTIME lt; GetLocalTime(&lt);
    CHECK(!lib("cellRtcFormatRfc2822LocalTime", tx, tk)); char want[16]; snprintf(want, sizeof want, ", %02d ", lt.wDay); CHECK(strstr((char*)P(tx), want) && strlen((char*)P(tx)) == 31, "%s", (char*)P(tx));
}

// The engine's cooperative threads (fiber.cpp), driven through its own routines: 0x72BD8 sets up the stacks, 0x72FB0 runs a list of work functions
// on five of them, 0x73178 waits until a word is not zero and lets others run meanwhile, 0x732D8 ends a work function.
template <class... T> static u64 guest(u32 code, T... a) { PPUContext& ctx = self(); u8* base = g_mem; u64 v[] = { (u64)a..., 0 }; for (u32 i = 0; i < sizeof...(a); i++) ctx.r[3 + i] = v[i]; ctx.r[2] = 0xEC3038; KZ_CALL_INDIRECT(0, code); return ctx.r[3]; }
static void paint(PPUContext& c, u64 k) { for (int i = 14; i < 32; i++) { c.r[i] = k * 1000 + i; c.f[i].d = (double)(k * 100 + i); } for (int i = 20; i < 32; i++) c.v[i].q[0] = c.v[i].q[1] = k * 77 + i; }
static int damage(PPUContext& c, u64 k) { int n = 0; for (int i = 14; i < 32; i++) n += c.r[i] != k * 1000 + i || c.f[i].d != (double)(k * 100 + i); for (int i = 20; i < 32; i++) n += c.v[i].q[0] != k * 77 + i || c.v[i].q[1] != k * 77 + i; return n; }
static u32 fib_flags; static int fib_begun, fib_done, fib_bad, fib_switched, fib_last;
static void test_fibers() {
    const u32 items = 12; u32 mgr = galloc(16), base = galloc(0x1000), list = galloc(16), it = galloc(items * 8); fib_flags = galloc(items * 16); st32(P(mgr + 8), base); self().r[1] -= 0x400; guest(0x72BD8, base);
    u32 fn = callback<5>([](PPUContext& ctx) -> u64 {
        u32 i = ARG(0), m = ARG(1); u64 sp = ctx.r[1]; fib_begun++;
        for (u32 r = 0; r < 4; r++) { paint(ctx, i * 10 + r); fib_last = (int)i; ctx.r[1] = sp - 0x100; st64(P(ctx.r[1]), sp); ctx.lr = 0x12345670 + i; guest(0x73178, m, fib_flags + i * 16 + r * 4); ctx.r[1] = sp; fib_switched += fib_last != (int)i; fib_bad += damage(ctx, i * 10 + r); }
        fib_done++; guest(0x732D8, m); fib_bad += 1000; return 0; }); // the last call does not come back
    for (u32 i = 0; i < items; i++) { st32(P(it + i * 8), fn); st32(P(it + i * 8 + 4), i); } st32(P(list), items); st32(P(list + 4), it);
    for (int round = 0; round < 100; round++) {
        memset(P(fib_flags), 0, items * 16); fib_begun = fib_done = 0; std::thread other([&] { std::mt19937 g(round); std::vector<u32> w; for (u32 i = 0; i < items * 4; i++) w.push_back(i); std::shuffle(w.begin(), w.end(), g); for (u32 k : w) { for (int n = g() % 400; n > 0; n--) _mm_pause(); st32(P(fib_flags + k * 4), 1); } });
        PPUContext& c = self(); paint(c, 5000); u64 sp = c.r[1]; guest(0x72FB0, mgr, list); other.join(); CHECK(fib_begun == items && fib_done == items, "%d of %d", fib_done, fib_begun); CHECK(damage(c, 5000) == 0); CHECK(c.r[1] == sp);
    }
    printf("  1200 work functions, %d switches in the middle, %d registers damaged\n", fib_switched, fib_bad); CHECK(!fib_bad); CHECK(fib_switched > 100); self().r[1] += 0x400;
}

static const char* only;
// Online play against sockets of this process; only with "net" as the test's name, because the runtime decides once whether it is offline
static u32 guest_to(u32 ip, u16 port) { u32 a = galloc(16); st8(P(a), 16); st8(P(a + 1), 2); st16(P(a + 2), port); st32(P(a + 4), ip); return a; }
PPU_FUNC(sub_004B1118); // game_fixes.cpp
static void test_net() {
    const u32 v = galloc(4), a = galloc(16), al = galloc(4), buf = galloc(4096), rd = galloc(128), wr = galloc(128), tv = galloc(16);
    auto err = [] { return ld32(P(lib("_sys_net_errno_loc"))); };
    auto opt = [&](u32 s, u32 l, u32 o, u32 x) { st32(P(v), x); return lib("setsockopt", s, l, o, v, 4); };
    auto wait = [&](u32 s, bool write, u32 ms) {
        memset(P(rd), 0, 128); memset(P(wr), 0, 128); st32(P((write ? wr : rd) + (s >> 5) * 4), 1u << (s & 31));
        st64(P(tv), ms / 1000); st64(P(tv + 8), ms % 1000 * 1000); return lib("socketselect", s + 1, rd, wr, 0, tv);
    };
    CHECK(!lib("cellNetCtlInit")); CHECK(!lib("cellNetCtlGetState", v) && ld32(P(v)) == 3); CHECK(!lib("cellNetCtlGetInfo", 19, buf));
    const u32 dns = lib("inet_addr", buf); CHECK(dns == 0xC0000235, "%s", (char*)P(buf));
    // TCP: listen, a connection that does not block, data both ways, the end of it
    const u32 l = lib("socket", 2, 1, 0); CHECK((s32)l > 0); CHECK(!lib("bind", l, guest_to(0, 0), 16)); CHECK(!lib("listen", l, 4));
    CHECK(!lib("getsockname", l, a, al)); const u16 port = ld16(P(a + 2));
    CHECK(port && ld8(P(a)) == 16 && ld8(P(a + 1)) == 2 && ld32(P(al)) == 16);
    const u32 c = lib("socket", 2, 1, 0); CHECK(!opt(c, 0xFFFF, 0x1100, 1)); CHECK(!opt(c, 6, 1, 1));
    CHECK(lib("recv", c, buf, 10, 0) == ~0u && err() == 57, "not connected: %u", err());
    CHECK(lib("connect", c, guest_to(0x7F000001, port), 16) == ~0u && err() == 36, "in progress: %u", err());
    CHECK(wait(c, true, 2000) == 1); const u32 d = lib("accept", l, a, al); CHECK((s32)d > 0 && ld32(P(a + 4)) == 0x7F000001);
    CHECK(lib("recv", c, buf, 10, 0) == ~0u && err() == 35, "nothing yet: %u", err()); CHECK(wait(c, false, 30) == 0 && !ld32(P(rd)));
    strcpy((char*)P(buf), "killzone"); CHECK(lib("send", d, buf, 9, 0) == 9);
    CHECK(wait(c, false, 2000) == 1 && ld32(P(rd + (c >> 5) * 4)) == 1u << (c & 31)); memset(P(buf), 0, 16);
    CHECK(lib("recv", c, buf, 4096, 0) == 9 && !strcmp((char*)P(buf), "killzone"));
    { // memory the renderer has protected: the first access by the program lifts it (gpu/watch.cpp), one by Windows would not
        const u32 page = mem_alloc(4096, 4096); static u8* at; at = P(page); strcpy((char*)at, "helghast"); DWORD was;
        void* lift = AddVectoredExceptionHandler(1, [](EXCEPTION_POINTERS* e) -> LONG { const auto& x = *e->ExceptionRecord; DWORD w; return x.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && (u8*)x.ExceptionInformation[1] >= at && (u8*)x.ExceptionInformation[1] < at + 4096 && VirtualProtect(at, 4096, PAGE_READWRITE, &w) ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH; });
        VirtualProtect(at, 4096, PAGE_NOACCESS, &was); CHECK(lib("send", d, page, 9, 0) == 9, "sent from protected memory: %u", err()); CHECK(wait(c, false, 2000) == 1); memset(at, 0, 16);
        VirtualProtect(at, 4096, PAGE_READONLY, &was); CHECK(lib("recv", c, page, 4096, 0) == 9 && !strcmp((char*)at, "helghast"), "received into protected memory: %u", err());
        CHECK(lib("send", d, buf, 9, 0) == 9 && wait(c, false, 2000) == 1 && lib("recv", c, page, 16, 0) == 9, "the connection still works"); RemoveVectoredExceptionHandler(lift); }
    CHECK(!lib("socketclose", d));
    CHECK(wait(c, false, 2000) == 1); CHECK(lib("recv", c, buf, 10, 0) == 0, "the other side closed"); CHECK(!lib("socketclose", c));
    CHECK(!lib("socketclose", l)); CHECK(lib("socketclose", l) == ~0u && err() == 9);
    { // closed without an answer: an error, not the end of the data
        const u32 l2 = lib("socket", 2, 1, 0), c2 = lib("socket", 2, 1, 0); lib("bind", l2, guest_to(0, 0), 16); lib("listen", l2, 4); lib("getsockname", l2, a, al); CHECK(!lib("connect", c2, guest_to(0x7F000001, ld16(P(a + 2))), 16));
        const u32 d2 = lib("accept", l2, a, al); CHECK(lib("send", c2, buf, 5, 0) == 5 && lib("recv", d2, buf, 5, 0) == 5); lib("socketclose", d2); CHECK(lib("recv", c2, buf, 10, 0) == ~0u && err() == 54, "%u", err()); lib("socketclose", c2); lib("socketclose", l2); }
    // nobody listens there any more: BSD shows a failed connection as writable
    const u32 r = lib("socket", 2, 1, 0); opt(r, 0xFFFF, 0x1100, 1); lib("connect", r, guest_to(0x7F000001, port), 16);
    CHECK(wait(r, true, 5000) == 1); CHECK(lib("send", r, buf, 1, 0) == ~0u); lib("socketclose", r);
    // UDP, and a name asked of the console's DNS server the way the Medius library does it
    const u32 u = lib("socket", 2, 2, 0), w = lib("socket", 2, 2, 0); CHECK(!lib("bind", u, guest_to(0, 0), 16));
    lib("getsockname", u, a, al); const u32 to = guest_to(0x7F000001, ld16(P(a + 2))); CHECK(lib("sendto", w, buf, 100, 0, to, 16) == 100);
    CHECK(wait(u, false, 2000) == 1); st32(P(al), 16);
    CHECK(lib("recvfrom", u, buf, 40, 0, a, al) == 40, "a datagram is cut to the buffer");
    auto ask = [&](const char* host) { // the address, 0 for "no such name"
        u8* q = P(buf); memset(q, 0, 512); q[0] = 0x12; q[1] = 0x34; q[2] = 1; q[5] = 1; u32 n = 12;
        for (const char* s = host; *s;) {
            const char* e = strchr(s, '.'); if (!e) e = s + strlen(s);
            q[n++] = (u8)(e - s); memcpy(q + n, s, e - s); n += (u32)(e - s); s = *e ? e + 1 : e;
        }
        n++; q[n + 1] = 1; q[n + 3] = 1; n += 4;
        CHECK(lib("sendto", w, buf, n, 0, guest_to(dns, 53), 16) == n); CHECK(wait(w, false, 2000) == 1);
        const u32 g = lib("recvfrom", w, buf, 512, 0, a, al);
        CHECK(ld32(P(a + 4)) == dns && ld16(P(a + 2)) == 53 && q[0] == 0x12 && q[1] == 0x34, "the answer comes from who was asked");
        return q[7] ? ld32(q + g - 4) : (q[3] & 15) == 3 ? 0u : ~0u;
    };
    CHECK(ask("killzoneps3.online.scee.com") == 0x7F000001); CHECK(ask("example.com") == 0, "other names are not looked up"); CHECK(ask("notscee.com") == 0);
    CHECK(lib("sendto", w, buf, 4, 0, guest_to(0x08080808, 53), 16) == ~0u && err() == 51, "nothing leaves the local network");
    const u32 t = lib("socket", 2, 1, 0); CHECK(lib("connect", t, guest_to(0x01010101, 80), 16) == ~0u && err() == 51);
    lib("socketclose", t); lib("socketclose", u); lib("socketclose", w);
    const u32 h = lib("gethostbyname", gstr("killzoneps3.online.scee.com"));
    CHECK(h && ld32(P(h + 12)) == 4 && ld32(P(ld32(P(ld32(P(h + 16)))))) == 0x7F000001); CHECK(!lib("gethostbyname", gstr("example.com")));
    // signing in: the ticket arrives as event 255 on the game's thread
    u32 size = 0;
    CHECK(!lib("sceNpManagerRegisterCallback", callback<5>([&](PPUContext& ctx) -> u64 { CHECK(ARG(0) == 255 && ARG(2) == 0x77); size = ARG(1); return 0; }), 0x77));
    st16(P(v), 2); st16(P(v + 2), 1);
    CHECK(!lib("sceNpManagerRequestTicket2", 0, v, gstr("EP9000-BCES00081_00"), 0, 0, 0, 0)); CHECK(!size); lib("cellSysutilCheckCallback");
    CHECK(size > 0); st32(P(al), 0); CHECK(!lib("sceNpManagerGetTicket", 0, al) && ld32(P(al)) == size);
    CHECK(!lib("sceNpManagerGetTicket", buf, al)); CHECK(size == 8u + ld16(P(buf + 6)), "the length in its header");
    CHECK(ld16(P(buf)) == 0x2101, "%04X", ld16(P(buf))); CHECK(ld16(P(buf + 8)) == 0x3000);
    { PPUContext c{}; memset(P(buf), 0, 64); st32(P(buf + 8), buf + 16); c.r[3] = buf; sub_004B1118(c, g_mem); CHECK(c.r[3] == buf, "no party left: nobody is joined, and address 0 is not read"); }
    st32(P(al), 7); CHECK(!lib("sceNpBasicAddPlayersHistoryAsync", a, 1, 0, al) && !ld32(P(al)), "no request left open: the game would wait for its end");
    CHECK(!lib("sceNpManagerGetNpId", a) && !strcmp((char*)P(a), "Tester_1"));
}
// The online settings as the launcher writes them and net.cpp reads them
static void test_net_settings() {
    const fs::path d = fs_user_root() / fs::u8path("online \xC3\xA1rea"), f = d / "online.cfg"; NetSettings a, b; fs::remove_all(d); fs::create_directories(d);
    auto put = [&](const fs::path& p, const std::string& s) { FILE* o = _wfopen(p.c_str(), L"wb"); if (o) { fwrite(s.data(), 1, s.size(), o); fclose(o); } };
    auto problem = [&](const std::string& s) { put(f, s); NetSettings n; return net_settings_read(f, n); };
    CHECK(!net_settings_read(d / "missing.cfg", b).empty());
    a.server = 0xC0A8000A; a.name = "Tester_1"; a.region = "br"; a.log = true; CHECK(net_settings_write(f, a)); CHECK(net_settings_read(f, b).empty());
    CHECK(b.server == a.server && b.name == a.name && b.region == a.region && b.log && b.ca.empty() && b.key.empty());
    CHECK(problem("server = 127.0.0.1\r\n# a comment\r\n\r\nname=abc\r\n").empty()); CHECK(!problem("name = abc\n").empty(), "no server"); CHECK(!problem("server = 127.0.0.1\nother = 1\n").empty(), "unknown entry");
    for (const char* ip : { "8.8.8.8", "172.32.0.1", "192.169.0.1" }) CHECK(!problem(std::string("server = ") + ip + "\n").empty(), "%s without a sign-in", ip);
    { NetSettings n; n.server = 0x08080808; n.rpcn = { "rpcn.test:31313", "Tester_2", rpcn_secret("test"), "0123ABCD", std::string(64, 'a') }; CHECK(n.rpcn.secret == "3FDD0D3D9F6FFD430AFFCACF79936AD76B02E6E0B81CBA0F14F878BAC1E046B2"); // Python's hashlib says the same
      std::string lots; for (int i = 0; i < 150; i++) lots += (char)('A' + i % 26); CHECK(rpcn_secret(lots) == "4F5679F4087A18BB8F54DD621633590362E449357DDAB181924F77D58B9CED5B");
      CHECK(net_settings_write(f, n)); NetSettings r; CHECK(net_settings_read(f, r).empty() && r.name == "Tester_2" && r.rpcn.host == n.rpcn.host && r.rpcn.secret == n.rpcn.secret && r.rpcn.token == n.rpcn.token && r.rpcn.pin == n.rpcn.pin);
      std::ifstream in(f); const std::string all((std::istreambuf_iterator<char>(in)), {}); CHECK(all.find(n.rpcn.secret) == all.npos && all.find(n.rpcn.token) == all.npos, "readable on disk"); in.close();
      CHECK(!problem("server = 127.0.0.1\nrpcn = a.test\nrpcn_user = Tester_2\nrpcn_secret = 00112233\n").empty(), "somebody else's secret");
      // what this PC cannot read is written back as it was, and gives way to a new sign-in
      const std::string other = "server = 127.0.0.1\nrpcn = a.test\nrpcn_user = Tester_2\nrpcn_secret = 00112233\nrpcn_token = 44556677\nrpcn_cert = " + std::string(64, 'B') + "\n"; auto text = [&] { std::ifstream i(f); return std::string((std::istreambuf_iterator<char>(i)), {}); };
      CHECK(!problem(other).empty()); net_settings_read(f, r); r.server = 0x7F000002; CHECK(net_settings_write(f, r)); CHECK(text().find("rpcn_secret = 00112233\nrpcn_token = 44556677\n") != std::string::npos && text().find("127.0.0.2") != std::string::npos);
      net_settings_read(f, r); r.rpcn.secret = n.rpcn.secret; CHECK(net_settings_write(f, r) && text().find("00112233") == std::string::npos && text().find("44556677") == std::string::npos); CHECK(net_settings_read(f, r).empty() && r.rpcn.pin == std::string(64, 'b'), "a certificate in capitals");
      const std::string sealed = "server = 127.0.0.1\nrpcn = a.test\nrpcn_secret = " + rpcn_seal("x") + "\n", pin = "rpcn_cert = " + std::string(64, 'a') + "\n", user = "rpcn_user = Tester_2\n"; CHECK(problem(sealed + user + pin).empty()); CHECK(!problem(sealed + user).empty(), "no certificate"); CHECK(!problem(sealed + pin).empty(), "no name"); }
    CHECK(problem("\xEF\xBB\xBF# from an editor\nserver = 127.0.0.1\n").empty(), "a byte order mark");
    { const fs::path c = d / "C# x"; fs::create_directories(c); put(c / "k.bin", std::string(96, 'k')); put(f, "server = 127.0.0.1\nkey = C# x/k.bin\n"); NetSettings n; CHECK(net_settings_read(f, n).empty() && n.key.size() == 96, "# in a folder's name");
      put(f, "ca = C:\\\xE1rea\\root.pem\nserver = 127.0.0.1\nname = After\n"); CHECK(!net_settings_read(f, n).empty() && n.name == "After" && n.server == 0x7F000001, "the lines after a bad one");
      HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr); CHECK(!net_settings_read(f, n).empty() && n.unread, "used by another program"); CloseHandle(h); net_settings_read(d / "missing.cfg", n); CHECK(!n.unread); }
    for (const char* ip : { "127.0.0.1", "10.1.2.3", "172.16.0.1", "172.31.9.9", "192.168.1.2", "169.254.1.1", "8.8.8.8" }) CHECK(net_server_problem(ip).empty(), "%s", ip);
    for (const char* ip : { "", "0.0.0.0", "224.0.0.1", "255.255.255.255", "1.2.3", "server", "192.168.0.10 ", "::1" }) CHECK(!net_server_problem(ip).empty(), "\"%s\"", ip);
    for (const char* n : { "abc", "Tester-1_x", "0123456789abcdef" }) CHECK(net_name_problem(n).empty(), "%s", n);
    for (const char* n : { "", "ab", "0123456789abcdefg", "with space", "caf\xC3\xA9" }) CHECK(!net_name_problem(n).empty(), "\"%s\"", n);
    // certificates: made for this test, RSA 1024 (their keys were thrown away): a root as .pem and .der, one signed with SHA-256, one that is not a root, and one that is too large
    static const char pem[] = "-----BEGIN CERTIFICATE-----\n"
        "MIICCDCCAXGgAwIBAgIUHsRqWA9BUYnFCSk07EL1UkzJU74wDQYJKoZIhvcNAQEF\n"
        "BQAwFTETMBEGA1UEAwwKSzJYUEMgdGVzdDAgFw0yNjEyMjQwMzI0MDJaGA8yMTI2\n"
        "MTEzMDAzMjQwMlowFTETMBEGA1UEAwwKSzJYUEMgdGVzdDCBnzANBgkqhkiG9w0B\n"
        "AQEFAAOBjQAwgYkCgYEA1mWkSVOQP76Fv5Ktpj+MVHk2s8uCJ80InvRcODte7+hI\n"
        "KJAWS2bHAIfP92TSy3FTqTGMva8nVHpBNlHL3u+h2hhduA2M/BC/aFzQhwNHjcqc\n"
        "oOxDl6jTeW3Id3wZi6NwMOX4858a4C0fga4EX7EIrGv0Vt+4QZWIsGjAba9zymEC\n"
        "AwEAAaNTMFEwHQYDVR0OBBYEFF0zPDtoGKsSNauGiz4/JqWJ/j8xMB8GA1UdIwQY\n"
        "MBaAFF0zPDtoGKsSNauGiz4/JqWJ/j8xMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZI\n"
        "hvcNAQEFBQADgYEAdNjIRguyL+V0nsBmNG6WOh7Ny3Tszbh7u4mCUta5Q0bthcLl\n"
        "gMgiU1b5xAP299PNEq2wQHVKPLyLvX9RGIr8dUZYgi+/I4KIPM3lDuU3/APz9V1Z\n"
        "kERdP0irn2BlJ7TiOc+7p3el+p9YSN9CLI4Ma1Fza1L45w9UcBKS561JUQU=\n"
        "-----END CERTIFICATE-----\n";
    static const char sha256[] = "-----BEGIN CERTIFICATE-----\n"
        "MIICCDCCAXGgAwIBAgIUR/87M6Fysn5S2/UX/P2LQv8FbkIwDQYJKoZIhvcNAQEL\n"
        "BQAwFTETMBEGA1UEAwwKSzJYUEMgdGVzdDAgFw0yNjEyMjQwMzI0MDJaGA8yMTI2\n"
        "MTEzMDAzMjQwMlowFTETMBEGA1UEAwwKSzJYUEMgdGVzdDCBnzANBgkqhkiG9w0B\n"
        "AQEFAAOBjQAwgYkCgYEA3sRVx95GTV+wMAzVgvATf9D/15UpLDF4jzliKaBKHVNY\n"
        "7x+kfZR2VfDw8TzpvLMhXxP9j777BxivdLqtNIA1Nu1f8CO4YRomtLtHM2/jqNqa\n"
        "noiPBY3ckBnmn6okZAwFFaOUwvAtXbCJtu3mWZ1Avq7Olj9sLslNa05Bn7HBnD0C\n"
        "AwEAAaNTMFEwHQYDVR0OBBYEFIuWBuhHGAZVqV+QxRHiNmLEAirRMB8GA1UdIwQY\n"
        "MBaAFIuWBuhHGAZVqV+QxRHiNmLEAirRMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZI\n"
        "hvcNAQELBQADgYEAnYSwH6xpdxJFIWMU18TEKfcohvU9u9uLnFfykqEQsm/WrB5Q\n"
        "oDMTJDmezZ8V5AAKokkEuzFqcjEgaBRZ5TMfJVt8nWimQFIMV9nxPD1c8y5UyQp7\n"
        "xrxaKkKh876hYKSBpC/5WC1izEyHOy8LogrzMi9L6IFjtLqFXM2V/BomdYk=\n"
        "-----END CERTIFICATE-----\n";
    static const char leaf[] = "-----BEGIN CERTIFICATE-----\n"
        "MIIB8zCCAVygAwIBAgIUUCevyFHm5/j+/2eAUOtA3mGA78QwDQYJKoZIhvcNAQEF\n"
        "BQAwFTETMBEGA1UEAwwKSzJYUEMgdGVzdDAgFw0yNjEyMjQxNDU2MjFaGA8yMTI2\n"
        "MTEzMDE0NTYyMVowETEPMA0GA1UEAwwGc2VydmVyMIGfMA0GCSqGSIb3DQEBAQUA\n"
        "A4GNADCBiQKBgQD2ypFPQL4yILXRyovr4FyMsIxV3cNBv4gZ4c2JWvyv+6AXM43h\n"
        "q7A9+9ivQ8RAt48aiLnt6i1v4jZUubEX/9LspHl3Iyp+UJOcg/MrN9sAjgMfCRqJ\n"
        "ttOP0U8NMGzQ5SFgmObuzMbMzGwt/mnqeznQT1XnsukaR2yDDb0y4DRv1QIDAQAB\n"
        "o0IwQDAdBgNVHQ4EFgQU24esMt9Uc9u3Yw9faQxYKvfFoRswHwYDVR0jBBgwFoAU\n"
        "pKiETRye7v+5X3OKWz+cWbth/cMwDQYJKoZIhvcNAQEFBQADgYEASCTeEEjTFCQ3\n"
        "/r9AeEnZZuPDouOyCm8YlbJxiCYirdm86Q8sWQwbGms/mlia5Y+qWub7MjK81Kgf\n"
        "22X3VLQHyQUrI7MADyYGtO37XmGKyslNtVHU5cMgWEt/WLSjirLVLfXif12PmW48\n"
        "p0O3N8KysQcKzVSNCG5dyPsPI47Q4cY=\n"
        "-----END CERTIFICATE-----\n";
    static const char big[] = "-----BEGIN CERTIFICATE-----\n"
        "MIIDfzCCAiegAwIBAgIUCkn3x5bhKpEEFSIxgJdUzj1NsbgwDQYJKoZIhvcNAQEL\n"
        "BQAwDjEMMAoGA1UEAwwDYmlnMCAXDTI2MTIyNDE0NTYyMVoYDzIxMjYxMTMwMTQ1\n"
        "NjIxWjAOMQwwCgYDVQQDDANiaWcwggFiMA0GCSqGSIb3DQEBAQUAA4IBTwAwggFK\n"
        "AoIBQQCpFuwEQ7aVcWHKpYr+oScYgkcAnzAWuM9APBUPUO06eK2nUveOBhEZIlZO\n"
        "IFX/iYPys52Nx/baqPFDkzeFJjcsozTiIhVMVOAJUufcpKNeSr/5vFU8oeeRulz/\n"
        "uK/Bx8NLLa3S87tTlV6RPNskhEcv6AVpAt8Lm6f9tcODhRYyyQWfDCg7ayqTRz+C\n"
        "tTqANEO3yNZVvnjAHT2qpu3cLsFndPUGnFQjhM+mtOQdDhpIagFGTx986zgFYqU8\n"
        "lXmFL+X1Zo7phuinSozV4kHuy6DKhix1rvTUEZCdtDER6EuLNcXOT3g59Yy5tK1H\n"
        "Tw2i+pG7C2lU+8brYNTy3/vZ00rw7QnfGiHNeTQjs4YLBumHgk5SWr/ydVVVNUot\n"
        "9IfJEUm+LWAXbNV69nqekRWt+6J3ZO2+/+eUxb0J3VffKo7hPQIDAQABo1MwUTAd\n"
        "BgNVHQ4EFgQUfYrAjvpRKvqZW4KeFjHb7JaomnEwHwYDVR0jBBgwFoAUfYrAjvpR\n"
        "KvqZW4KeFjHb7JaomnEwDwYDVR0TAQH/BAUwAwEB/zANBgkqhkiG9w0BAQsFAAOC\n"
        "AUEADoqvHMXMczO4XrBVtbnsSpGF1+apGEDaVy3DKePGFVUef3TQXPZ8OmO1JdW2\n"
        "eyh62Y8Pbj0mhX0u6tSajGwb0j/H/BGH8rXqUtgX4b6fjXOWrM/PKZM1OMHtdbCJ\n"
        "VNJvf+TJMs6m5e/q3QqxIpj+vE6Ayet1gDb4J2MWYmrF5bHBr1nAHc813NGU/zLq\n"
        "xiy6mfO7goQYFjIjQha9eK/UF0jVMc6YIIIfKZb3gwmFncqtOaasrxJx8JtbShWl\n"
        "nC8I9ecs5P9lvJsgjCjw0rT7h0jH/CgI2LgaqjGe1K2ojfdCLXpun0jlsM9uq3v0\n"
        "e1U2szEcFNwzReB2kCS8rJuDwORw6eAhxG2cuy68hxZhdWTZlL2IxKqt4kXNLAQq\n"
        "1f48AQLX7wmfSzNEWyvfCCaPO0XXosUgzz/1XXXxtQXfwMQ=\n"
        "-----END CERTIFICATE-----\n";
    std::string der, again; put(d / "root.pem", pem); CHECK(net_root_read(d / "root.pem", der).empty() && der.size() > 300 && (u8)der[0] == 0x30); put(d / "root.der", der); CHECK(net_root_read(d / "root.der", again).empty() && again == der);
    put(d / "new.pem", sha256); CHECK(net_root_read(d / "new.pem", again).empty(), "SHA-256"); put(d / "leaf.pem", leaf); CHECK(!net_root_read(d / "leaf.pem", again).empty(), "not a root"); put(d / "big.pem", big); CHECK(!net_root_read(d / "big.pem", again).empty(), "2560 bits"); put(d / "text.pem", "hello"); CHECK(!net_root_read(d / "text.pem", again).empty()); put(d / "cut.der", der.substr(0, 200)); CHECK(!net_root_read(d / "cut.der", again).empty()); CHECK(!net_root_read(d / "none.pem", again).empty());
    a.ca_file = d / "root.der"; CHECK(net_settings_write(f, a)); CHECK(net_settings_read(f, b).empty() && b.ca == der); // named without its folder: both can be moved
    const fs::path moved = fs_user_root() / "moved"; fs::remove_all(moved); fs::rename(d, moved); CHECK(net_settings_read(moved / "online.cfg", b).empty() && b.ca == der); fs::remove(moved / "root.der"); CHECK(!net_settings_read(moved / "online.cfg", b).empty(), "its certificate is gone");
}
// The sign-in, against an RPCN server for tests: KZ_TEST_RPCN="host user password". Runs only by name
static void test_rpcn() {
    const char* e = getenv("KZ_TEST_RPCN"); CHECK(e != nullptr, "KZ_TEST_RPCN is not set"); if (!e) return; std::istringstream in(e); RpcnAccount a; std::string password, t; in >> a.host >> a.user >> password; a.secret = rpcn_secret(password);
    std::string pin; CHECK(rpcn_look(a.host, pin).empty() && pin.size() == 64 && rpcn_pin_text(pin).size() == 79); CHECK(!rpcn_look("127.0.0.1:9", pin).empty() && pin.empty()); rpcn_look(a.host, pin);
    const std::string service = "EP9000-BCES00081_00", cookie("\1\0\2", 3); std::string w = rpcn_ticket(a, service, cookie, t); CHECK(w.empty(), "%s", w.c_str()); CHECK(a.pin.size() == 64 && a.pin == pin); CHECK(t.size() > 200 && t.find(service) != t.npos && t.find(a.user) != t.npos && t.find("RPCN") != t.npos && t.find(cookie) != t.npos);
    w = rpcn_ticket(a, service, "", t); CHECK(w.empty(), "a second time at once: %s", w.c_str());
    auto refused = [&](const char* what, void (*change)(RpcnAccount&)) { RpcnAccount b = a; change(b); std::string none; const std::string r = rpcn_ticket(b, service, "", none); printf("  %s: %s\n", what, r.c_str()); CHECK(!r.empty() && none.empty(), "%s", what); };
    refused("password", [](RpcnAccount& b) { b.secret[0] ^= 1; }); refused("account", [](RpcnAccount& b) { b.user = "Nobody_77"; }); refused("certificate", [](RpcnAccount& b) { b.pin[0] = b.pin[0] == '0' ? '1' : '0'; });
    refused("no server", [](RpcnAccount& b) { b.host = "127.0.0.1:9"; }); refused("no name", [](RpcnAccount& b) { b.host = "nowhere.invalid"; });
}
// The server on this PC (local_server.cpp), with copies of this program in place of its two, on other ports, and of other K2XPCs that use it
static HANDLE other_program(const std::wstring& exe, const std::wstring& args) {
    std::wstring line = L"\"" + exe + L"\" " + args; STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{}; if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return nullptr;
    CloseHandle(pi.hThread); return pi.hProcess;
}
static int server_stand_in(int argc, char** argv) { // -1: this is the test itself
    if (argc == 3 && !strcmp(argv[1], "--use-server")) { // another K2XPC
        local_server_start(fs::path(argv[2])); while (local_server_state() == ServerState::starting) Sleep(20); if (local_server_state() != ServerState::on) return 3;
        HANDLE e = OpenEventA(EVENT_MODIFY_STATE, FALSE, "Local\\K2XPC-test-user-ready"); if (e) SetEvent(e); Sleep(INFINITE); }
    const std::string n = fs::path(argv[0]).stem().string(); if (argc != 1 || (n != "Horizon" && n != "SVO")) return -1;
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); { std::ofstream f("runs.txt", std::ios::app); f << "x"; } printf("%s here, %s\n", n.c_str(), getenv("DOTNET_RUNNING_IN_CONTAINER")); fflush(stdout); Sleep(300); if (getc(stdin) != EOF) return 4;
    std::error_code ec; if (fs::exists("refuse", ec)) return 5; const int shift = atoi(getenv("KZ_SERVER_PORT_SHIFT"));
    for (int port : n == "SVO" ? std::vector<int>{ 10060, 10061 } : std::vector<int>{ 10071, 10073, 10075, 10078 }) { SOCKET s = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)(port + shift)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (bind(s, (sockaddr*)&a, sizeof a) || listen(s, 5)) return 6; }
    while (!fs::exists("die", ec)) Sleep(50); return 7;
}
static void test_local_server() {
    const fs::path root = fs_user_root() / "server test"; std::error_code ec; fs::remove_all(root, ec); _putenv_s("KZ_SERVER_PORT_SHIFT", "20000"); wchar_t me[1024]; GetModuleFileNameW(nullptr, me, 1024); std::string why;
    CHECK(!local_server_installed(root)); CHECK(local_server_state() == ServerState::off); local_server_start(root); CHECK(local_server_state() == ServerState::missing);
    const fs::path dir[2] = { root / "server/Horizon", root / "server/SVO" }; for (int i = 0; i < 2; i++) { fs::create_directories(dir[i]); fs::copy_file(me, dir[i] / (i ? "SVO.exe" : "Horizon.exe")); } CHECK(local_server_installed(root));
    auto runs = [&](int i) { return fs::exists(dir[i] / "runs.txt", ec) ? (int)fs::file_size(dir[i] / "runs.txt", ec) : 0; };
    // Installed and asked about, it stays off: only local_server_start starts it
    local_server_stop(); for (int i = 0; i < 20; i++) { local_server_installed(root); local_server_certificate(root); CHECK(local_server_state(&why) == ServerState::off && why.empty()); Sleep(50); } CHECK(runs(0) == 0 && runs(1) == 0 && !fs::exists(root / "userdata", ec), "nothing was started");
    auto wait = [&](ServerState s) { for (int i = 0; i < 1000 && local_server_state() == ServerState::starting; i++) Sleep(20); const bool ok = local_server_state(&why) == s; if (!ok) printf("  state %d %s\n", (int)local_server_state(), why.c_str()); return ok; };
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); auto open = [&](int port) { SOCKET s = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)(port + 20000)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); const bool r = !bind(s, (sockaddr*)&a, sizeof a) && !listen(s, 1); if (r) return s; closesocket(s); return (SOCKET)INVALID_SOCKET; };
    auto gone = [&] { for (int i = 0; i < 100; i++) { SOCKET a = open(10071), b = open(10061); const bool r = a != INVALID_SOCKET && b != INVALID_SOCKET; if (a != INVALID_SOCKET) closesocket(a); if (b != INVALID_SOCKET) closesocket(b); if (r) return true; Sleep(50); } return false; };
    double t = seconds(); local_server_start(root); CHECK(seconds() - t < 0.1, "returns at once"); CHECK(local_server_state() == ServerState::starting); local_server_start(root); CHECK(wait(ServerState::on)); CHECK(runs(0) == 1 && runs(1) == 1);
    t = seconds(); for (int i = 0; i < 100000; i++) local_server_state(); CHECK(seconds() - t < 0.1, "cheap for every frame"); { std::ifstream f(root / "userdata/server_svo.log"); std::string l; std::getline(f, l); CHECK(l.starts_with("SVO here, true"), "%s", l.c_str()); }
    // Two more at once use the same one; it outlives this one's stop and the crash of one of them, and ends with the last
    HANDLE ready = CreateEventA(nullptr, FALSE, FALSE, "Local\\K2XPC-test-user-ready"), user[2]; const std::wstring arg = L"--use-server \"" + root.wstring() + L"\""; for (auto& u : user) { u = other_program(me, arg); CHECK(u != nullptr); } for (int i = 0; i < 2; i++) CHECK(!WaitForSingleObject(ready, 15000));
    CHECK(runs(0) == 1 && runs(1) == 1, "still one server"); local_server_stop(); CHECK(local_server_state() == ServerState::off); Sleep(300); CHECK(open(10071) == INVALID_SOCKET); TerminateProcess(user[0], 1); Sleep(300); CHECK(open(10071) == INVALID_SOCKET, "the other one still has it");
    TerminateProcess(user[1], 1); CHECK(gone(), "ends with the last");
    // Two started at the same moment start it once
    for (auto& u : user) { CloseHandle(u); u = other_program(me, arg); } for (int i = 0; i < 2; i++) CHECK(!WaitForSingleObject(ready, 15000)); CHECK(runs(0) == 2 && runs(1) == 2, "%d %d", runs(0), runs(1)); for (auto& u : user) { TerminateProcess(u, 1); CloseHandle(u); } CHECK(gone()); CloseHandle(ready);
    // Half of it dies: said, the other half ends too, and it can be started again
    local_server_start(root); CHECK(wait(ServerState::on)); std::ofstream(dir[1] / "die") << 1; for (int i = 0; i < 100 && local_server_state() == ServerState::on; i++) Sleep(50); CHECK(wait(ServerState::failed)); CHECK(why.find("server_svo.log") != why.npos, "%s", why.c_str()); CHECK(gone()); fs::remove(dir[1] / "die"); local_server_start(root); CHECK(wait(ServerState::on)); local_server_stop(); CHECK(gone());
    std::ofstream(dir[0] / "refuse") << 1; local_server_start(root); CHECK(wait(ServerState::failed)); CHECK(why.find("server_horizon.log") != why.npos, "%s", why.c_str()); fs::remove(dir[0] / "refuse"); CHECK(gone());
    // A port of another program (this one), then free
    SOCKET s = open(10075); CHECK(s != INVALID_SOCKET); local_server_start(root); CHECK(wait(ServerState::failed)); printf("  %s\n", why.c_str()); CHECK(why.find("30075") != why.npos && why.find("services_tests") != why.npos); closesocket(s); local_server_start(root); CHECK(wait(ServerState::on));
    local_server_stop(); local_server_start(root); CHECK(wait(ServerState::on), "stopped and started at once"); local_server_start(root); local_server_stop(); CHECK(gone()); local_server_start(root); local_server_stop(); Sleep(1000); CHECK(gone() && local_server_state() == ServerState::off, "stopped while starting"); fs::remove_all(root, ec);
}
void test_invite(std::atomic<int>&, std::atomic<int>&, const fs::path&); void test_strangers(std::atomic<int>&, std::atomic<int>&, const fs::path&); // test_invite.cpp
static PPU_FUNC(everything) {
    struct { const char* name; void (*fn)(); } tests[] = { { "net", test_net }, { "rpcn", test_rpcn }, { "net_settings", test_net_settings }, { "local_server", test_local_server }, { "invite", [] { test_invite(checks, failures, fs_user_root()); } }, { "strangers", [] { test_strangers(checks, failures, fs_user_root()); } }, { "store", test_store }, { "savedata", test_savedata }, { "mix", test_mix }, { "clock", test_clock }, { "ring", test_ring }, { "ac3", test_ac3 }, { "video", test_video }, { "trophies", test_trophies }, { "system", test_system }, { "fibers", test_fibers } };
    for (auto& t : tests) { if (only ? strcmp(only, t.name) != 0 : t.fn == test_net || t.fn == test_rpcn || !strcmp(t.name, "strangers")) continue; int before = failures; double a = seconds(); printf("%s\n", t.name); t.fn(); printf("  %s, %.1f s\n", failures == before ? "ok" : "FAILED", seconds() - a); }
    printf("%d checks, %d failed\n", checks.load(), failures.load()); fflush(stdout); TerminateProcess(GetCurrentProcess(), failures ? 1 : 0); ctx.r[3] = 0;
}
int main(int argc, char** argv) {
    if (getenv("KZ_SERVER_PORT_SHIFT")) if (const int r = server_stand_in(argc, argv); r >= 0) return r;
    if (argc < 3) return 2; setvbuf(stdout, nullptr, _IONBF, 0); only = argc > 3 ? argv[3] : nullptr;
    if (only && !strcmp(only, "net")) {
        fs::create_directories(argv[2]); const std::string c = std::string(argv[2]) + "/net.cfg"; FILE* f = fopen(c.c_str(), "w"); if (!f) return 2;
        fputs("# test\nserver = 127.0.0.1\nname = Tester_1\n", f); fclose(f); _putenv_s("KZ_NET", c.c_str());
    } else _putenv_s("KZ_NET", "");
    mem_init(); fs::create_directories(argv[2]); fs_init(argv[1], argv[2]); mem_commit(0xE0000000, 0x40000);
    std::vector<u8> elf; if (!read_file(argv[1], elf)) return 2; u64 ph = ld64(&elf[32]); // the engine's data, for the tests that run its code
    for (u32 i = 0, n = ld16(&elf[56]); i < n; i++) { u8* p = &elf[ph + i * 56]; u32 va = (u32)ld64(p + 16), msz = (u32)ld64(p + 40); if (ld32(p) == 1 && msz) { mem_commit(va, msz); memcpy(P(va), &elf[ld64(p + 8)], (u32)ld64(p + 32)); } }
    if (const char* e = kz_game_attach(nullptr)) { printf("%s\n", e); return 2; } // the game code is linked in
    thread_start(thread_new(native_descriptor(everything), 0, 1000, 0x40000, "tests", false)); Sleep(INFINITE);
}
