// The player's disc as an .iso. Windows itself opens it (virtdisk.dll, part of Windows since 8; no administrator rights): the game and the tools then see an ordinary read-only folder. The disc is attached
// to a handle of this process, so Windows takes it away when the process ends, a crash included. It gets no drive letter: nothing appears in Explorer. Checked on 22 December 2026 with a decrypted disc
// image (USA) against the game folder, byte by byte: the same 41 files, also data_ps3.psarc, which lies in it in seven pieces, both with the UDF listing PS3 discs have and with the ISO 9660 one alone.
#include "iso.h"
#include "runtime.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#ifdef _WIN32
#include <initguid.h>
#include <virtdisk.h>
#endif
#include <algorithm>
#include <cstdio>
#include <memory>
#include <mutex>
#include <vector>
namespace fs = std::filesystem;

// ---- looking into the file: ISO 9660, enough of it to find files by name
namespace {
struct Image {
    FILE* f = nullptr; uint64_t size = 0; ~Image() { if (f) fclose(f); }
    bool read(uint64_t at, void* to, size_t n) { return at + n <= size && !_fseeki64(f, (long long)at, SEEK_SET) && fread(to, 1, n, f) == n; }
};
struct Entry { std::string name; bool dir = false; uint64_t at = 0, size = 0, end = 0; }; // at: of its first piece; end: of its last one (a file over 4 GB is stored in several)
uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
bool list(Image& i, const Entry& d, std::vector<Entry>& out) {
    if (d.size > (16u << 20)) return false; std::vector<uint8_t> b((size_t)d.size); if (!i.read(d.at, b.data(), b.size())) return false; bool more = false;
    for (size_t o = 0; o + 34 <= b.size();) {
        const size_t len = b[o]; if (!len) { o = (o / 2048 + 1) * 2048; continue; } if (len < 34 || o + len > b.size() || 33u + b[o + 32] > len) return false;
        const uint8_t* r = &b[o]; o += len; Entry e; e.name.assign((const char*)r + 33, r[32]); if (e.name.size() == 1 && (uint8_t)e.name[0] < 2) continue; // the folder itself and the one above
        e.name = e.name.substr(0, e.name.find(';')); for (char& c : e.name) c = (char)toupper((unsigned char)c); if (!e.name.empty() && e.name.back() == '.') e.name.pop_back();
        e.dir = r[25] & 2; e.at = le32(r + 2) * 2048ull; e.size = le32(r + 10); e.end = e.at + e.size;
        if (more && !out.empty() && out.back().name == e.name) { out.back().size += e.size; out.back().end = std::max(out.back().end, e.end); } else out.push_back(e); more = r[25] & 0x80;
    }
    return true;
}
bool find(const std::vector<Entry>& l, const char* name, bool dir, Entry& e) { for (auto& x : l) if (x.dir == dir && x.name == name) { e = x; return true; } return false; }
bool whole(Image& i, const Entry& d, int depth) { std::vector<Entry> l; if (!list(i, d, l)) return false; for (auto& e : l) if (e.dir ? depth < 8 && !whole(i, e, depth + 1) : e.end > i.size) return false; return true; }
}
IsoLook iso_look(const fs::path& iso) {
    IsoLook r; Image i; std::error_code ec; i.size = fs::file_size(iso, ec); if (ec) return r; i.f = _wfopen(iso.c_str(), L"rb"); if (!i.f) return r;
    uint8_t v[2048]; if (!i.read(16 * 2048, v, sizeof v) || v[0] != 1 || memcmp(v + 1, "CD001", 5)) return r;
    Entry root, game, usr, sfo, data; root.at = le32(v + 158) * 2048ull; root.size = le32(v + 166); std::vector<Entry> a, b, c;
    if (!list(i, root, a) || !find(a, "PS3_GAME", true, game) || !list(i, game, b) || !find(b, "PARAM.SFO", false, sfo) || !find(b, "USRDIR", true, usr)) return r;
    if (sfo.size > (1u << 20)) return r; r.sfo.resize((size_t)sfo.size); if (!i.read(sfo.at, r.sfo.data(), r.sfo.size())) { r.state = IsoState::incomplete; return r; }
    if (!list(i, usr, c) || !find(c, "DATA_PS3.PSARC", false, data)) return r;
    uint8_t h[16]; if (!i.read(data.at, h, sizeof h) || !whole(i, root, 0)) { r.state = IsoState::incomplete; return r; }
    r.state = !memcmp(h, "PSAR", 4) ? IsoState::game : std::all_of(h, h + sizeof h, [](uint8_t x) { return x == 0; }) ? IsoState::incomplete : IsoState::encrypted; return r;
}

#ifdef _WIN32
// ---- opening it. virtdisk.dll is asked for by name, so that K2XPC also starts where it is missing
static std::mutex lock; static HANDLE disk; static fs::path opened, opened_root;
static std::string reason(DWORD e) { char b[300] = ""; FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), b, sizeof b, nullptr); std::string s = b; while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == '.' || s.back() == ' ')) s.pop_back(); return s.empty() ? "error " + std::to_string(e) : s + ", " + std::to_string(e); }
static void close_disk() { if (disk) CloseHandle(disk); disk = nullptr; opened.clear(); opened_root.clear(); } // the last handle of a disc attached this way takes it away
void iso_close() { std::lock_guard g(lock); close_disk(); }
static std::wstring volume_of(const std::wstring& device) { // from "Device CdRom1" to the root path of its volume
    wchar_t v[MAX_PATH], t[MAX_PATH]; std::wstring found; HANDLE h = FindFirstVolumeW(v, MAX_PATH); if (h == INVALID_HANDLE_VALUE) return found;
    do { std::wstring n = v; if (n.size() < 6) continue; n = n.substr(4, n.size() - 5); if (QueryDosDeviceW(n.c_str(), t, MAX_PATH) && !_wcsicmp(t, device.c_str())) { found = v; break; } } while (FindNextVolumeW(h, v, MAX_PATH));
    FindVolumeClose(h); return found;
}
fs::path iso_open(const fs::path& iso, std::string& why) {
    std::lock_guard g(lock); std::error_code ec; if (disk && opened == iso && fs::exists(opened_root / "PS3_GAME", ec)) return opened_root; close_disk();
    static const HMODULE dll = LoadLibraryExW(L"virtdisk.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); auto fn = [](auto& f, const char* n) { f = dll ? reinterpret_cast<std::remove_reference_t<decltype(f)>>(GetProcAddress(dll, n)) : nullptr; return f != nullptr; };
    decltype(&OpenVirtualDisk) open; decltype(&AttachVirtualDisk) attach; decltype(&GetVirtualDiskPhysicalPath) where;
    if (!fn(open, "OpenVirtualDisk") || !fn(attach, "AttachVirtualDisk") || !fn(where, "GetVirtualDiskPhysicalPath")) { why = "this Windows cannot open disc images"; return {}; }
    VIRTUAL_STORAGE_TYPE type{ VIRTUAL_STORAGE_TYPE_DEVICE_ISO, VIRTUAL_STORAGE_TYPE_VENDOR_MICROSOFT }; HANDLE h = nullptr; wchar_t p[MAX_PATH] = L""; ULONG n = sizeof p; DWORD e = 0; bool ours = false;
    for (int tries = 0; tries < 15; tries++, Sleep(200)) { // a K2XPC that has just ended may still hold it for a moment
        e = open(&type, iso.c_str(), VIRTUAL_DISK_ACCESS_READ, OPEN_VIRTUAL_DISK_FLAG_NONE, nullptr, &h); if (e == ERROR_SHARING_VIOLATION) continue; if (e) break;
        e = attach(h, nullptr, static_cast<ATTACH_VIRTUAL_DISK_FLAG>(ATTACH_VIRTUAL_DISK_FLAG_READ_ONLY | ATTACH_VIRTUAL_DISK_FLAG_NO_DRIVE_LETTER), 0, nullptr, nullptr); ours = !e; n = sizeof p;
        if (const DWORD w = where(h, &n, p); !w) { e = 0; break; } else if (!e) e = w; // attached already, by the player in Explorer: that one serves as well, and stays when K2XPC ends
        CloseHandle(h); h = nullptr; if (e != ERROR_SHARING_VIOLATION && e != ERROR_NOT_READY && e != ERROR_DEV_NOT_EXIST) break;
    }
    if (!h || e) { if (h) CloseHandle(h); why = reason(e); return {}; }
    wchar_t device[MAX_PATH] = L""; const std::wstring name = !wcsncmp(p, L"\\\\.\\", 4) ? p + 4 : p; disk = h; opened = iso;
    for (int tries = 0; tries < 50; tries++, Sleep(100)) { // its volume appears a moment later
        if (!QueryDosDeviceW(name.c_str(), device, MAX_PATH)) continue; std::wstring v = volume_of(device); if (v.size() > 4) v[2] = L'.'; /* \\.\Volume{..}\ and not \\?\Volume{..}\: only there does Windows take a / for a \ */ if (v.empty() || !fs::exists(fs::path(v) / "PS3_GAME", ec)) continue;
        opened_root = v; kz_log("iso: %s opened%s", (const char*)iso.u8string().c_str(), ours ? "" : " (Windows had it open already)"); return opened_root; }
    close_disk(); why = "its files cannot be seen"; return {};
}
#else
fs::path iso_open(const fs::path&, std::string& why) { why = "disc images cannot be opened on Linux yet: copy the files out of the .iso"; return {}; }
void iso_close() {}
#endif
