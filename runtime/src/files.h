// What several programs write at the same moment, and a little more JSON (json.h).
#pragma once
#include "json.h"

namespace files_json {
inline Json json_number(int64_t n) { Json j; j.kind = Json::number; j.s = std::to_string(n); return j; }
inline Json json_flag(bool b) { Json j; j.kind = b ? Json::yes : Json::no; return j; }
inline bool json_whole(const Json& j, int64_t& n) { // 0 up to 15 digits
    if (j.kind != Json::number || j.s.size() > 15 || j.s.find_first_not_of("0123456789") != j.s.npos) return false; n = std::stoll(j.s); return true; }
struct FileLock { // <file>.lock, held by one program at a time, also by the server (SVO, HostFiles.cs); the file goes when it is let go
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit FileLock(std::filesystem::path p) { p += L".lock"; std::error_code ec; std::filesystem::create_directories(p.parent_path(), ec);
        for (int i = 0; i < 120 && (h = CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr)) == INVALID_HANDLE_VALUE; i++) Sleep(25); }
    ~FileLock() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    FileLock(const FileLock&) = delete; FileLock& operator=(const FileLock&) = delete;
    explicit operator bool() const { return h != INVALID_HANDLE_VALUE; }
};
}
