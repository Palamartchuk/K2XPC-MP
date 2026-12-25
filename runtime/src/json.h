// Shared by the files that come from other people or are written by hand (invite.cpp, server_list.cpp): strict JSON, text that may be shown, reading and replacing a file.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace files_json {
inline std::string hex(std::string_view s) { std::string o; for (const uint8_t c : s) { o += "0123456789abcdef"[c >> 4]; o += "0123456789abcdef"[c & 15]; } return o; }
inline bool unhex(const std::string& s, size_t bytes, std::string& out) {
    auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    if (s.size() != bytes * 2) return false; out.clear();
    for (size_t i = 0; i < s.size(); i += 2) { const int a = digit(s[i]), b = digit(s[i + 1]); if (a < 0 || b < 0) return false; out += (char)(a << 4 | b); }
    return true;
}

inline std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }

// ---- text: UTF-8 as the standard has it, each character looked at
inline bool utf8_next(std::string_view s, size_t& i, uint32_t& c) {
    const uint8_t b = (uint8_t)s[i++]; if (b < 0x80) { c = b; return true; } const int n = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : 1; if (b < 0xC2 || b > 0xF4 || i + n > s.size()) return false;
    c = b & (0x3F >> n); for (int k = 0; k < n; k++) { const uint8_t d = (uint8_t)s[i++]; if ((d & 0xC0) != 0x80) return false; c = c << 6 | (d & 0x3F); }
    return c >= (n == 1 ? 0x80u : n == 2 ? 0x800u : 0x10000u) && c <= 0x10FFFF && (c < 0xD800 || c > 0xDFFF);
}
inline void utf8_put(std::string& s, uint32_t c) {
    if (c < 0x80) s += (char)c; else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
}
inline bool utf8_valid(std::string_view s) { uint32_t c; for (size_t i = 0; i < s.size();) if (!utf8_next(s, i, c)) return false; return true; }
// A name of a server comes from somebody else and is shown to the player: no line breaks, nothing invisible, nothing that turns the direction of the text around
inline bool shown_name(const std::string& s, size_t most = 40) {
    size_t n = 0; uint32_t c; if (!s.empty() && (s.front() == ' ' || s.back() == ' ')) return false;
    for (size_t i = 0; i < s.size(); n++) {
        if (!utf8_next(s, i, c) || c < 0x20 || (c >= 0x7F && c < 0xA0) || c == 0xAD || c == 0x34F || c == 0x61C || c == 0x115F || c == 0x1160 || c == 0x17B4 || c == 0x17B5 || (c >= 0x180B && c <= 0x180F)
            || (c >= 0x2000 && c <= 0x200F) || (c >= 0x2028 && c <= 0x202F) || (c >= 0x205F && c <= 0x206F) || c == 0x2800 || c == 0x3000 || c == 0x3164 || (c >= 0xE000 && c <= 0xF8FF) || (c >= 0xFE00 && c <= 0xFE0F)
            || c == 0xFEFF || c == 0xFFA0 || (c >= 0xFFF0 && c <= 0xFFFF) || c >= 0xE0000 || (c & 0xFFFE) == 0xFFFE) return false; }
    return n <= most;
}

// ---- JSON: only what the standard allows, no name twice in an object. A number stays as it is written, so that it goes back unchanged
struct Json { enum Kind { null, yes, no, number, text, list, object } kind = null; std::string s; std::vector<Json> l; std::vector<std::pair<std::string, Json>> o;
    const Json* at(std::string_view k) const { for (auto& p : o) if (p.first == k) return &p.second; return nullptr; }
    void set(const char* k, Json v) { for (auto& p : o) if (p.first == k) { p.second = std::move(v); return; } o.emplace_back(k, std::move(v)); } };
inline Json json_text(const std::string& s) { Json j; j.kind = Json::text; j.s = s; return j; }
inline Json json_one() { Json j; j.kind = Json::number; j.s = "1"; return j; }
struct Reader {
    std::string_view t; size_t i = 0; int deep = 0;
    void space() { while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\r' || t[i] == '\n')) i++; }
    bool is(char c) { space(); if (i >= t.size() || t[i] != c) return false; i++; return true; }
    bool word(const char* w) { if (t.substr(i, strlen(w)) != w) return false; i += strlen(w); return true; }
    bool four(uint32_t& v) { v = 0; for (int k = 0; k < 4; k++, i++) { if (i >= t.size()) return false; const char c = t[i]; const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d < 0) return false; v = v << 4 | (uint32_t)d; } return true; }
    bool string(std::string& s) { // after its first quote
        for (;;) {
            if (i >= t.size() || (uint8_t)t[i] < 0x20) return false; const char c = t[i++]; if (c == '"') return true; if (c != '\\') { s += c; continue; }
            if (i >= t.size()) return false; const char e = t[i++]; const char* from = "\"\\/bfnrt", * at = e ? strchr(from, e) : nullptr; if (at) { s += "\"\\/\b\f\n\r\t"[at - from]; continue; }
            uint32_t v, w; if (e != 'u' || !four(v) || (v >= 0xDC00 && v < 0xE000)) return false;
            if (v >= 0xD800 && v < 0xDC00) { if (!word("\\u") || !four(w) || w < 0xDC00 || w > 0xDFFF) return false; v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00); }
            utf8_put(s, v); } }
    bool digits() { const size_t from = i; while (i < t.size() && t[i] >= '0' && t[i] <= '9') i++; return i > from; }
    bool value(Json& j) { if (++deep > 32) return false; const bool ok = inside(j); deep--; return ok; }
    bool inside(Json& j) {
        space(); if (i >= t.size()) return false; const char c = t[i];
        if (c == '"') { i++; j.kind = Json::text; return string(j.s); }
        if (c == '{') { i++; j.kind = Json::object; if (is('}')) return true;
            do { std::string k; Json v; if (!is('"') || !string(k) || j.at(k) || !is(':') || !value(v)) return false; j.o.emplace_back(std::move(k), std::move(v)); } while (is(',')); return is('}'); }
        if (c == '[') { i++; j.kind = Json::list; if (is(']')) return true; do { Json v; if (!value(v)) return false; j.l.push_back(std::move(v)); } while (is(',')); return is(']'); }
        if (word("true")) { j.kind = Json::yes; return true; } if (word("false")) { j.kind = Json::no; return true; } if (word("null")) return true;
        const size_t from = i; j.kind = Json::number; if (t[i] == '-') i++; if (i < t.size() && t[i] == '0') i++; else if (!digits()) return false;
        if (i < t.size() && t[i] == '.') { i++; if (!digits()) return false; } if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) { i++; if (i < t.size() && (t[i] == '+' || t[i] == '-')) i++; if (!digits()) return false; }
        j.s = t.substr(from, i - from); return true; }
};
inline void quote(std::string& o, const std::string& s) { o += '"'; for (const char c : s) if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((uint8_t)c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; } else o += c; o += '"'; }
inline void print(std::string& o, const Json& j, int in = 0) {
    const std::string line = "\n" + std::string((size_t)(in + 1) * 2, ' '), end = "\n" + std::string((size_t)in * 2, ' ');
    switch (j.kind) {
    case Json::null: o += "null"; break; case Json::yes: o += "true"; break; case Json::no: o += "false"; break; case Json::number: o += j.s; break; case Json::text: quote(o, j.s); break;
    case Json::list: o += '['; for (size_t k = 0; k < j.l.size(); k++) { o += k ? "," + line : line; print(o, j.l[k], in + 1); } o += j.l.empty() ? "]" : end + "]"; break;
    case Json::object: o += '{'; for (size_t k = 0; k < j.o.size(); k++) { o += k ? "," + line : line; quote(o, j.o[k].first); o += ": "; print(o, j.o[k].second, in + 1); } o += j.o.empty() ? "}" : end + "}"; break; }
}
inline bool json_read(std::string_view t, Json& j) { if (t.starts_with("\xEF\xBB\xBF")) t.remove_prefix(3); if (!utf8_valid(t)) return false; Reader r{ t }; if (!r.value(j) || j.kind != Json::object) return false; r.space(); return r.i == t.size(); }

// ---- files
enum class Got { missing, no, yes };
inline Got slurp(const std::filesystem::path& p, std::string& s, size_t most) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? Got::missing : Got::no; }
    s.resize(most + 1); DWORD n = 0; const bool ok = ReadFile(f, s.data(), (DWORD)s.size(), &n, nullptr); CloseHandle(f); s.resize(n); return ok && n <= most ? Got::yes : Got::no;
}
inline bool replace(const std::filesystem::path& p, const std::string& s) { // whole or not at all; the server may be reading the old one just now
    std::error_code ec; std::filesystem::create_directories(p.parent_path(), ec); auto t = p; t += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    HANDLE f = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0; bool ok = WriteFile(f, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size() && FlushFileBuffers(f); CloseHandle(f);
    if (ok) for (int i = 0; !(ok = MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) && i < 20; i++) Sleep(25);
    if (!ok) DeleteFileW(t.c_str()); return ok;
}
}
using namespace files_json;
