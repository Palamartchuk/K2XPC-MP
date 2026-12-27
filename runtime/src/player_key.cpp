#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "p256.h"
#include "player_key.h"
#include "net_settings.h"
#include "files.h"
#include <algorithm>

namespace fs = std::filesystem;
using namespace files_json;
std::string player_key_make() {
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_KEY_HANDLE k = nullptr; uint8_t blob[8 + 96]; ULONG n = 0; std::string key;
    if (!BCryptOpenAlgorithmProvider(&a, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) && !BCryptGenerateKeyPair(a, &k, 256, 0) && !BCryptFinalizeKeyPair(k, 0)
        && !BCryptExportKey(k, nullptr, BCRYPT_ECCPRIVATE_BLOB, blob, sizeof blob, &n, 0) && n == sizeof blob) key.assign((char*)blob + 8, 96);
    SecureZeroMemory(blob, sizeof blob); if (k) BCryptDestroyKey(k); if (a) BCryptCloseAlgorithmProvider(a, 0); return key;
}
bool player_key_valid(const std::string& key) { // Windows does not compare the halves: what one signs the other must accept
    if (key.size() != 96) return false; const P256 whole(key), open(std::string_view(key).substr(0, 64)); if (!whole.k || !open.k) return false;
    uint8_t h[20] = { 1 }, sig[64]; ULONG n; return !BCryptSignHash(whole.k, nullptr, h, 20, sig, 64, &n, 0) && !BCryptVerifySignature(open.k, nullptr, h, 20, sig, 64, 0);
}
std::string player_key_public(const std::string& key) { return key.size() == 96 ? hex(std::string_view(key).substr(0, 64)) : std::string(); }
std::string player_key_mark(const std::string& key) {
    std::string open; uint8_t h[32]; if (key.size() == 96) open = key.substr(0, 64); else if (!unhex(key, 64, open)) return {};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)open.data(), 64, h, 32)) return {};
    std::string d = hex(std::string_view((char*)h, 4)); for (char& c : d) c = (char)toupper(c); return d.substr(0, 4) + "-" + d.substr(4);
}
std::string player_key_sign(const std::string& key, const std::string& text) {
    const P256 k(key); uint8_t h[32], sig[64]; ULONG n; if (key.size() != 96 || !k.k || BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)text.data(), (ULONG)text.size(), h, 32)) return {};
    return BCryptSignHash(k.k, nullptr, h, 32, sig, 64, &n, 0) || n != 64 ? std::string() : hex(std::string_view((char*)sig, 64));
}

// ---- player.cfg: "name = ", "key = "
static const char kUnread[] = "This player's key (player.cfg) cannot be read on this PC: it belongs to another Windows user or PC, or is damaged.";
std::string player_save(const fs::path& folder, const Player& p) {
    if (!player_key_valid(p.key) || (!p.name.empty() && !net_name_problem(p.name).empty())) return "This player cannot be saved."; const std::string sealed = rpcn_seal(p.key); if (sealed.empty()) return "Windows could not encrypt the player's key.";
    return replace(folder / "player.cfg", "# The player's own key: written by K2XPC, for this Windows user only. Whoever loses it loses the names it has at servers.\n" + (p.name.empty() ? "" : "name = " + p.name + "\n") + (p.saved > 0 ? "saved = " + std::to_string(p.saved) + "\n" : "") + "key = " + sealed + "\n") ? "" : "The player's key cannot be saved in K2XPC's userdata folder.";
}
std::string player_load(const fs::path& folder, Player& p, bool make) {
    p = {}; std::string s; const Got g = slurp(folder / "player.cfg", s, 16384); if (g == Got::no) return kUnread;
    if (g == Got::missing) { if (!make) return "This player has no key yet."; const FileLock one(folder / "player.cfg"); if (std::error_code ec; fs::exists(folder / "player.cfg", ec)) return player_load(folder, p, false); // another K2XPC made it just now
        p.key = player_key_make(); if (p.key.empty()) return "Windows could not make a key for this player."; if (std::string w = player_save(folder, p); !w.empty()) { p = {}; return w; } p.mark = player_key_mark(p.key); return {}; }
    for (size_t i = 0; i < s.size();) {
        size_t e = s.find('\n', i); if (e == s.npos) e = s.size(); std::string l = s.substr(i, e - i); i = e + 1; if (l.ends_with('\r')) l.pop_back();
        if (l.starts_with("name = ")) { if (net_name_problem(l.substr(7)).empty()) p.name = l.substr(7); } else if (l.starts_with("saved = ")) p.saved = std::max(0ll, strtoll(l.c_str() + 8, nullptr, 10)); else if (l.starts_with("key = ")) p.key = rpcn_unseal(l.substr(6)); }
    if (!player_key_valid(p.key)) { p = {}; return kUnread; } p.mark = player_key_mark(p.key); return {};
}
std::string player_aside(const fs::path& folder) {
    std::error_code ec; const fs::path f = folder / "player.cfg"; if (fs::exists(f, ec)) { fs::path old = folder / "player.old.cfg"; for (int n = 2; fs::exists(old, ec); n++) old = folder / ("player.old" + std::to_string(n) + ".cfg"); fs::rename(f, old, ec); if (ec) return "The old key cannot be put aside: another program uses it."; }
    return {};
}
