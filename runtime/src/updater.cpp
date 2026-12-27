// See updater.h. On Linux linux/include/updater.inc has the parts that differ (the download, putting it in place). Everything comes from one place, https://github.com/dodoflump/K2XPC: the list of releases from GitHub's public API, the zip from the release itself. Nothing about the
// player or the PC is sent. The zip is installed only when its size and its SHA-256 are the ones GitHub lists for it. The player's own things are never written: userdata (saves, settings),
// the built game, k2xpc.cfg and the data folder. Files are first unpacked beside the install (update.tmp/new), then each one that differs is swapped in and the one before is kept
// (update.tmp/old) until the new version has started; when one cannot be swapped, all go back. A running program can be renamed, not overwritten: that is why this works on K2XPC.exe itself.
#include "updater.h"
#include "inflate.h"
#include "runtime.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <winver.h>
#endif
#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <map>
#include <thread>
#include <vector>
#ifdef _WIN32
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "winhttp.lib")
#endif
namespace fs = std::filesystem;

namespace {
constexpr const char* kFrom = "https://github.com/dodoflump/K2XPC/releases/download/";
#ifdef _WIN32
constexpr const wchar_t* kList = L"https://api.github.com/repos/dodoflump/K2XPC/releases?per_page=30";
std::wstring wide(const std::string& s) { if (s.empty()) return {}; const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }

// ---- https. Windows checks the server's certificate, follows GitHub's redirect to its file server and never leaves https on the way.
bool fetch(const std::wstring& url, const std::function<bool(const u8*, size_t)>& take, std::string& why, uint64_t* length = nullptr) {
    struct H { HINTERNET h; ~H() { if (h) WinHttpCloseHandle(h); } operator HINTERNET() const { return h; } }; auto no = [&](const char* w) { why = std::string(w) + " (" + std::to_string(GetLastError()) + ")"; return false; };
    URL_COMPONENTS u{ sizeof u }; wchar_t host[256], path[4096]; u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 4096; if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) { why = "not an https address"; return false; }
    H s{ WinHttpOpen(L"K2XPC", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0) }; if (!s) return no("no network"); WinHttpSetTimeouts(s, 8000, 8000, 15000, 30000);
    H c{ WinHttpConnect(s, host, u.nPort, 0) }; if (!c) return no("no connection"); H r{ WinHttpOpenRequest(c, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) }; if (!r) return no("no request");
    if (!WinHttpSendRequest(r, L"Accept: application/vnd.github+json, application/octet-stream\r\n", (DWORD)-1, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r, nullptr)) return no("GitHub could not be reached");
    DWORD code = 0, n = sizeof code; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr); if (code != 200) { why = "GitHub answered " + std::to_string(code); return false; }
    if (length) { wchar_t t[32]; n = sizeof t; *length = WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH, nullptr, t, &n, nullptr) ? _wcstoui64(t, nullptr, 10) : 0; }
    std::vector<u8> b(1 << 18); for (;;) { DWORD got = 0; if (!WinHttpReadData(r, b.data(), (DWORD)b.size(), &got)) return no("the connection broke off"); if (!got) return true; if (!take(b.data(), got)) { why = "stopped"; return false; } }
}

std::string asset_name(const std::string& version) { return "K2XPC-" + version + ".zip"; }
#else
constexpr const char* kList = "https://api.github.com/repos/dodoflump/K2XPC/releases?per_page=30"; std::string asset_name(const std::string&) { return "K2XPC-x86_64.AppImage"; }
}
#include "updater.inc"
namespace {
#endif

// ---- JSON, as much of it as GitHub's answer needs
struct Json { enum { null, boolean, number, text, list, object } kind = null; bool on = false; double n = 0; std::string s; std::vector<Json> l; std::vector<std::pair<std::string, Json>> o;
    Json(); ~Json(); Json(const Json&); Json(Json&&) noexcept; Json& operator=(Json&&) noexcept; const Json& operator[](const char* k) const; }; // out of the class: a pair with a Json in it has to be whole first
Json::Json() = default; Json::~Json() = default; Json::Json(const Json&) = default; Json::Json(Json&&) noexcept = default; Json& Json::operator=(Json&&) noexcept = default;
const Json& Json::operator[](const char* k) const { static const Json none; for (auto& p : o) if (p.first == k) return p.second; return none; }
struct JsonReader { const char* p, * e; int deep = 0; bool bad = false;
    void space() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    bool is(char c) { space(); if (p < e && *p == c) { p++; return true; } return false; }
    static void utf8(std::string& s, u32 c) { if (c < 0x80) s += (char)c; else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); } else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); } else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); } }
    u32 hex4() { u32 v = 0; for (int i = 0; i < 4; i++) { if (p >= e) { bad = true; return 0; } const char c = *p++; const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d < 0) { bad = true; return 0; } v = v << 4 | (u32)d; } return v; }
    std::string str() { std::string s; while (p < e && *p != '"') { if (*p != '\\') { s += *p++; continue; } if (++p >= e) break; const char c = *p++; switch (c) { case 'n': s += '\n'; break; case 'r': s += '\r'; break; case 't': s += '\t'; break; case 'b': case 'f': break;
        case 'u': { u32 v = hex4(); if (v >= 0xD800 && v < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; const u32 w = hex4(); v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00); } utf8(s, v); break; } default: s += c; } } if (p >= e) bad = true; else p++; return s; }
    Json value() { Json j; space(); if (bad || p >= e || ++deep > 60) { bad = true; return j; }
        if (*p == '"') { p++; j.kind = Json::text; j.s = str(); } else if (*p == '{') { p++; j.kind = Json::object; if (!is('}')) do { if (!is('"')) { bad = true; break; } std::string k = str(); if (!is(':')) { bad = true; break; } j.o.emplace_back(std::move(k), value()); } while (!bad && is(',')); if (!bad && !j.o.empty() && !is('}')) bad = true; }
        else if (*p == '[') { p++; j.kind = Json::list; if (!is(']')) { do j.l.push_back(value()); while (!bad && is(',')); if (!bad && !is(']')) bad = true; } }
        else if (e - p >= 4 && !strncmp(p, "true", 4)) { p += 4; j.kind = Json::boolean; j.on = true; } else if (e - p >= 5 && !strncmp(p, "false", 5)) { p += 5; j.kind = Json::boolean; } else if (e - p >= 4 && !strncmp(p, "null", 4)) p += 4;
        else { std::string t; while (p < e && strchr("+-.eE0123456789", *p)) t += *p++; if (t.empty()) bad = true; j.kind = Json::number; j.n = atof(t.c_str()); }
        deep--; return j; }
};

// ---- versions: "v1.0.3", "1.0"
std::vector<int> parts(const std::string& v) { std::vector<int> r; size_t i = !v.empty() && (v[0] == 'v' || v[0] == 'V'); while (i < v.size() && isdigit((u8)v[i])) { r.push_back(0); while (i < v.size() && isdigit((u8)v[i])) r.back() = std::min(r.back() * 10 + (v[i++] - '0'), 99999); if (i < v.size() && v[i] == '.') i++; else break; } while (!r.empty() && !r.back()) r.pop_back(); return r; }
bool newer(const std::string& a, const std::string& b) { return parts(a) > parts(b); }

// Release notes as plain text: GitHub writes them in Markdown. What each file of the release is for ("Files") is of no use once it is installed.
std::string plain(const std::string& md) {
    std::string out; bool skip = false; size_t i = md.starts_with("\xEF\xBB\xBF") ? 3 : 0;
    while (i <= md.size()) {
        size_t j = md.find('\n', i); if (j == md.npos) j = md.size(); std::string l = md.substr(i, j - i), r; i = j + 1; while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        const bool head = l.starts_with("#") || (l.starts_with("**") && l.ends_with("**") && l.size() > 4); if (head) { skip = l.find("Files") != l.npos && l.size() < 20; while (!l.empty() && (l[0] == '#' || l[0] == ' ')) l.erase(0, 1); } if (skip) continue;
        for (size_t k = 0; k < l.size(); k++) {
            if (l[k] == '*' || l[k] == '`') { if (l[k] == '*' && k + 1 < l.size() && l[k + 1] == ' ' && r.find_first_not_of(' ') == r.npos) r += '-'; continue; }
            if (l[k] == '[') { const size_t a = l.find("](", k), b = a == l.npos ? a : l.find(')', a); if (b != l.npos) { const std::string name = l.substr(k + 1, a - k - 1), to = l.substr(a + 2, b - a - 2); r += name == to || name.starts_with("#") ? name : name + " (" + to + ")"; k = b; continue; } }
            r += l[k]; }
        out += r + "\n";
    }
    std::string t; int blank = 0; for (size_t k = 0; k < out.size(); k++) { if (out[k] == '\n') { if (++blank > 2) continue; } else blank = 0; t += out[k]; } while (!t.empty() && t.back() == '\n') t.pop_back(); while (!t.empty() && t.front() == '\n') t.erase(0, 1); return t;
}

#ifdef _WIN32
struct Sha256 { BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr; Sha256() { if (!BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0); } ~Sha256() { if (h) BCryptDestroyHash(h); if (a) BCryptCloseAlgorithmProvider(a, 0); }
    void add(const u8* p, size_t n) { if (h) BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0); } std::string hex() { u8 d[32]{}; if (!h || BCryptFinishHash(h, d, 32, 0)) return ""; std::string s; char b[3]; for (u8 c : d) { snprintf(b, 3, "%02x", c); s += b; } return s; } };
u32 crc32(const u8* p, size_t n) { static const auto t = [] { std::array<std::array<u32, 256>, 8> t{}; for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[0][i] = c; } for (u32 i = 0; i < 256; i++) for (int k = 1; k < 8; k++) t[k][i] = t[0][t[k - 1][i] & 255] ^ t[k - 1][i] >> 8; return t; }();
    u32 c = ~0u; for (; n >= 8; p += 8, n -= 8) { u32 a, b; memcpy(&a, p, 4); memcpy(&b, p + 4, 4); a ^= c; c = t[7][a & 255] ^ t[6][a >> 8 & 255] ^ t[5][a >> 16 & 255] ^ t[4][a >> 24] ^ t[3][b & 255] ^ t[2][b >> 8 & 255] ^ t[1][b >> 16 & 255] ^ t[0][b >> 24]; } while (n--) c = t[0][(c ^ *p++) & 255] ^ c >> 8; return ~c; }

// ---- the zip: every entry has to lie in its folder K2XPC/, with a plain relative name
struct ZipFile { fs::path to; u32 method, crc, packed, size, at; };
u32 le(const u8* p, int n) { u32 v = 0; for (int i = n; i--;) v = v << 8 | p[i]; return v; }
bool zip_list(const std::vector<u8>& z, std::vector<ZipFile>& out, std::string& why) {
    constexpr size_t none = ~(size_t)0; size_t end = none; for (size_t i = z.size() >= 22 ? z.size() - 22 : 0, k = 0; z.size() >= 22 && k < 65557; i--, k++) { if (le(&z[i], 4) == 0x06054B50) { end = i; break; } if (!i) break; } if (end == none) { why = "the download is not a zip file"; return false; }
    const u32 n = le(&z[end + 10], 2); size_t at = le(&z[end + 16], 4); why = "the zip file cannot be read";
    for (u32 i = 0; i < n; i++) {
        if (at + 46 > z.size() || le(&z[at], 4) != 0x02014B50) return false; const u8* h = &z[at]; const u32 flags = le(h + 8, 2), ln = le(h + 28, 2); ZipFile f{ {}, le(h + 10, 2), le(h + 16, 4), le(h + 20, 4), le(h + 24, 4), 0 }; const size_t local = le(h + 42, 4);
        if (at + 46 + ln > z.size()) return false; std::string name((const char*)h + 46, ln); at += 46 + ln + le(h + 30, 2) + le(h + 32, 2); if (!name.empty() && name.back() == '/') continue;
        if (!name.starts_with("K2XPC/") || name.find_first_of("\\:*?\"<>|") != name.npos || name.find('\0') != name.npos) { why = "the zip file holds something unexpected: " + name.substr(0, 80); return false; } name.erase(0, 6);
        f.to = fs::u8path(name); for (auto& p : f.to) if (p.empty() || p == "." || p == "..") { why = "the zip file holds something unexpected: " + name.substr(0, 80); return false; } if (name.empty() || f.to.is_absolute() || f.to.has_root_path()) return false;
        if (flags & 1 || (f.method && f.method != 8) || local + 30 > z.size() || le(&z[local], 4) != 0x04034B50) return false; const size_t data = local + 30 + le(&z[local + 26], 2) + le(&z[local + 28], 2); if (data + f.packed > z.size() || data > ~0u) return false; f.at = (u32)data; out.push_back(std::move(f));
    }
    why.clear(); return !out.empty();
}
// The player's own things and what is made on this PC: no update writes there
bool players(const fs::path& p) { std::wstring f = p.begin()->wstring(); for (auto& c : f) c = (wchar_t)towlower(c); return f == L"userdata" || f == L"game" || f == L"k2xpc.cfg" || f == L"update and game data here" || f == L"update.tmp"; }
bool read_all(const fs::path& p, std::vector<u8>& out) { FILE* f = _wfopen(p.c_str(), L"rb"); if (!f) return false; _fseeki64(f, 0, SEEK_END); out.resize((size_t)_ftelli64(f)); rewind(f); const bool ok = fread(out.data(), 1, out.size(), f) == out.size(); fclose(f); return ok; }
std::string utf8(const fs::path& p) { const auto u = p.u8string(); return { (const char*)u.data(), u.size() }; } // never the local code page: a folder may have any name
bool write_all(const fs::path& p, const void* d, size_t n) { FILE* f = _wfopen(p.c_str(), L"wb"); if (!f) return false; bool ok = fwrite(d, 1, n, f) == n; ok = !fclose(f) && ok; return ok; }
bool move_file(const fs::path& a, const fs::path& b) { for (int i = 0; i < 20; i++) { if (MoveFileExW(a.c_str(), b.c_str(), 0)) return true; const DWORD e = GetLastError(); if (e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_LOCK_VIOLATION) return false; Sleep(100); } return false; } // a virus scanner may hold a new file for a moment
#endif
}

#ifdef _WIN32
bool https_text(const std::wstring& url, std::string& text, size_t most) { text.clear(); std::string why; return fetch(url, [&](const u8* d, size_t n) { text.append((const char*)d, n); return text.size() <= most; }, why) || (text.clear(), false); }

std::string updater_own_version() {
    if (const char* e = getenv("KZ_UPDATE_AS")) return e; // tests: as if this were that version
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr, self, MAX_PATH); DWORD z = 0; std::vector<u8> d(GetFileVersionInfoSizeW(self, &z)); VS_FIXEDFILEINFO* v = nullptr; UINT n = 0;
    if (d.empty() || !GetFileVersionInfoW(self, 0, (DWORD)d.size(), d.data()) || !VerQueryValueW(d.data(), L"\\", (void**)&v, &n) || !v) return ""; const DWORD a = v->dwFileVersionMS, b = v->dwFileVersionLS;
    std::string s = std::to_string(HIWORD(a)) + "." + std::to_string(LOWORD(a)); s += "." + std::to_string(HIWORD(b)); if (LOWORD(b)) s += "." + std::to_string(LOWORD(b)); return s;
}
#endif
bool Updater::fail(const std::string& w) { { std::lock_guard g(lock); why = w; } kz_log("update: %s", w.c_str()); state = UpdateState::failed; return false; }

void Updater::look(const fs::path&) { if (kFork) { state = UpdateState::idle; return; }
    state = UpdateState::checking; own = updater_own_version(); std::string text, w; if (own.empty()) { state = UpdateState::unknown; return; }
#ifdef _WIN32
    const wchar_t* from = _wgetenv(L"KZ_UPDATE_LIST");
#else
    const char* from = getenv("KZ_UPDATE_LIST");
#endif
    /* tests: another list, https as well; the zip still has to be the project's own */ if (!fetch(from && *from ? from : kList, [&](const u8* p, size_t n) { text.append((const char*)p, n); return text.size() < (8u << 20) && !cancel; }, w)) { kz_log("update: not looked up: %s", w.c_str()); state = UpdateState::unknown; return; }
    JsonReader r{ text.data(), text.data() + text.size() }; const Json all = r.value(); if (r.bad || all.kind != Json::list) { kz_log("update: GitHub's answer cannot be read"); state = UpdateState::unknown; return; }
    std::vector<const Json*> rel; auto mine = [](const Json& j) { // on Linux a release for Windows alone is none
#ifndef _WIN32
        return std::any_of(j["assets"].l.begin(), j["assets"].l.end(), [](const Json& a) { return a["name"].s == asset_name(""); });
#else
        return true;
#endif
    };
    for (auto& j : all.l) if (!j["draft"].on && !j["prerelease"].on && !parts(j["tag_name"].s).empty() && mine(j)) rel.push_back(&j); std::sort(rel.begin(), rel.end(), [](auto a, auto b) { return newer((*a)["tag_name"].s, (*b)["tag_name"].s); });
    if (rel.empty() || !newer((*rel[0])["tag_name"].s, own)) { kz_log("update: %s is the newest version", own.c_str()); state = UpdateState::newest; return; }
    const std::string tag = (*rel[0])["tag_name"].s, v = tag.substr(tag[0] == 'v' || tag[0] == 'V'); const Json* zip = nullptr; for (auto& a : (*rel[0])["assets"].l) if (a["name"].s == asset_name(v)) zip = &a;
    if (!zip || !(*zip)["browser_download_url"].s.starts_with(kFrom) || !(*zip)["digest"].s.starts_with("sha256:")) { kz_log("update: version %s has no file this launcher can install", v.c_str()); state = UpdateState::unknown; return; }
    std::string n; for (auto* j : rel) if (newer((*j)["tag_name"].s, own)) { const std::string name = (*j)["name"].s.empty() ? "K2XPC " + (*j)["tag_name"].s : (*j)["name"].s, day = (*j)["published_at"].s.substr(0, 10), line = name + (day.empty() ? "" : "   (" + day + ")"); n += line + "\n" + std::string(line.size(), '=') + "\n\n" + plain((*j)["body"].s) + "\n\n\n"; }
    { std::lock_guard g(lock); version = v; url = (*zip)["browser_download_url"].s; digest = (*zip)["digest"].s.substr(7); notes = n; } size = (uint64_t)(*zip)["size"].n; kz_log("update: version %s is there, this is %s", v.c_str(), own.c_str()); state = UpdateState::available;
}

#ifdef _WIN32
bool Updater::install(const fs::path& root) { if (kFork) return false;
    cancel = false; got = 0; state = UpdateState::downloading; std::error_code ec; const fs::path tmp = root / "update.tmp", fresh = tmp / "new", before = tmp / "old"; std::string w; std::vector<u8> z;
    fs::remove_all(tmp, ec); if (fs::exists(tmp, ec)) return fail("the folder " + utf8(tmp) + " is in use: close other K2XPC windows and try again"); ec.clear(); fs::create_directories(fresh, ec); if (ec || !write_all(tmp / "test", "x", 1)) return fail("this folder cannot be written to: " + utf8(root));
    if (const auto sp = fs::space(root, ec); !ec && sp.available < 500ull << 20) return fail("less than 500 MB are free on this drive");
    Sha256 sum; z.reserve((size_t)size.load()); const uint64_t want = size;
    if (!fetch(wide(url), [&](const u8* p, size_t n) { if (cancel || z.size() + n > want) return false; z.insert(z.end(), p, p + n); sum.add(p, n); got = z.size(); return true; }, w)) { fs::remove_all(tmp, ec); if (cancel) { state = UpdateState::available; return false; } return fail("the download failed: " + w); }
    state = UpdateState::checking_file; if (z.size() != want || sum.hex() != digest) { fs::remove_all(tmp, ec); return fail("the download is damaged (its checksum is not the one GitHub lists). Try again"); }
    std::vector<ZipFile> files; if (!zip_list(z, files, w)) { fs::remove_all(tmp, ec); return fail(w); } std::erase_if(files, [](const ZipFile& f) { return players(f.to); }); if (std::none_of(files.begin(), files.end(), [](const ZipFile& f) { return f.to == "K2XPC.exe"; })) { fs::remove_all(tmp, ec); return fail("the zip file has no K2XPC.exe"); }
    // Unpacked on a few threads; files that are the same as the installed ones are left alone
    state = UpdateState::unpacking; got = 0; size = files.size(); std::atomic<size_t> next{ 0 }; std::atomic<bool> bad{ false }; std::vector<char> differs(files.size()); std::vector<std::thread> t; for (auto& f : files) fs::create_directories((fresh / f.to).parent_path(), ec);
    for (int k = 0; k < 4; k++) t.emplace_back([&] { for (size_t i; (i = next++) < files.size() && !bad;) { const ZipFile& f = files[i]; std::vector<u8> d; d.reserve(f.size); const u8* p = &z[f.at];
        if (!f.method) d.assign(p, p + f.packed); else if (!Inflate{ p, p + f.packed, 0, 0, false, d }.blocks()) { bad = true; break; } if (d.size() != f.size || crc32(d.data(), d.size()) != f.crc) { bad = true; break; }
        std::vector<u8> had; std::error_code e2; if (fs::file_size(root / f.to, e2) == d.size() && !e2 && read_all(root / f.to, had) && had == d) { got++; continue; } differs[i] = 1; if (!write_all(fresh / f.to, d.data(), d.size())) bad = true; got++; } });
    for (auto& x : t) x.join(); if (bad) { fs::remove_all(tmp, ec); return fail("the files could not be unpacked: is the drive full?"); }
    state = UpdateState::installing; size_t done = 0, count = 0; std::vector<size_t> todo; for (size_t i = 0; i < files.size(); i++) if (differs[i]) todo.push_back(i); std::vector<std::pair<fs::path, bool>> moved; got = 0; size = todo.size(); bool ok = true;
    std::stable_sort(todo.begin(), todo.end(), [&](size_t a, size_t b) { return (files[a].to == "K2XPC.exe") < (files[b].to == "K2XPC.exe"); }); // the program last: until then the old one is whole
    for (size_t i : todo) { const fs::path& f = files[i].to, now = root / f; fs::create_directories((before / f).parent_path(), ec); fs::create_directories(now.parent_path(), ec); const bool had = fs::exists(now, ec);
        if (const char* e = getenv("KZ_UPDATE_FAIL_AT"); e && *e && (size_t)atoi(e) == count) ok = false; count++; // tests: this file cannot be put in place
        if (!ok || (had && !move_file(now, before / f))) { w = utf8(f); ok = false; break; } moved.push_back({ f, had }); if (!move_file(fresh / f, now)) { w = utf8(f); ok = false; break; } got = ++done; }
    if (!ok) { bool whole = true; for (auto m = moved.rbegin(); m != moved.rend(); ++m) { fs::remove(root / m->first, ec); if (m->second && !move_file(before / m->first, root / m->first)) { whole = false; kz_log("update: %ls could not go back: it is in %ls", m->first.c_str(), before.c_str()); } } if (whole) fs::remove_all(tmp, ec); return fail("a file could not be replaced, and everything was put back as it was: " + w); }
    std::string say = "\xEF\xBB\xBF" "What changed: K2XPC " + own + " -> " + version + "\n\n\n" + notes; std::string crlf; for (char c : say) { if (c == '\r') continue; if (c == '\n') crlf += '\r'; crlf += c; } write_all(root / "what changed.txt", crlf.data(), crlf.size());
    fs::remove_all(fresh, ec); kz_log("update: %zu of %zu files were new; version %s is in place", todo.size(), files.size(), version.c_str()); state = UpdateState::done; return true;
}
void Updater::tidy(const fs::path& root) {
    std::error_code ec; const fs::path tmp = root / "update.tmp", old = tmp / "old"; if (!fs::exists(tmp, ec)) return;
    if (fs::exists(old, ec)) for (fs::recursive_directory_iterator i(old, ec), end; !ec && i != end; i.increment(ec)) { std::error_code e; if (!i->is_regular_file(e)) continue; const fs::path f = i->path().lexically_relative(old); // an update cut short (the power went): what it took away and did not replace goes back
        if (!fs::exists(root / f, e)) { fs::create_directories((root / f).parent_path(), e); if (move_file(i->path(), root / f)) kz_log("update: %ls was missing and is back", f.c_str()); else return; } }
    std::thread([tmp] { for (int i = 0; i < 30; i++) { std::error_code e; fs::remove_all(tmp, e); if (!fs::exists(tmp, e)) return; Sleep(1000); } }).detach(); // the version before may take a moment to end
}
#endif
