// The Linux half of runtime/src/updater.cpp. K2XPC is one file here, the AppImage: the new one is downloaded beside it, checked, and takes its place and name in one step (rename), so
// that an entry in Steam stays right and there is never half a file. The running one keeps its own until it ends. The system's curl does the https; it is asked for https only, also on
// the way of GitHub's redirect, without the player's .curlrc, and without the libraries Steam puts in the way of the system's programs.
#include "hashes.h"
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
namespace {
std::string app_image() { const char* e = getenv("APPIMAGE"); return e ? e : ""; }
bool fetch(const std::string& url, const std::function<bool(const u8*, size_t)>& take, std::string& why) { // `take` is also asked with nothing, five times a second: false stops it
    if (!url.starts_with("https://")) { why = "not an https address"; return false; } int p[2]; if (pipe2(p, O_CLOEXEC)) { why = "no pipe"; return false; }
    const char* a[] = { "curl", "-q", "-fsSL", "--proto", "=https", "--proto-redir", "=https", "--connect-timeout", "8", "--speed-limit", "1024", "--speed-time", "30", "-A", "K2XPC", "-H", "Accept: application/vnd.github+json, application/octet-stream", "--", url.c_str(), nullptr };
    std::vector<char*> env; for (char** e = environ; *e; e++) if (strncmp(*e, "LD_LIBRARY_PATH=", 16) && strncmp(*e, "LD_PRELOAD=", 11)) env.push_back(*e); env.push_back(nullptr);
    posix_spawn_file_actions_t f; posix_spawn_file_actions_init(&f); posix_spawn_file_actions_adddup2(&f, p[1], 1); posix_spawn_file_actions_addopen(&f, 0, "/dev/null", O_RDONLY, 0); posix_spawn_file_actions_addopen(&f, 2, "/dev/null", O_WRONLY, 0);
    pid_t c = 0; const int e = posix_spawnp(&c, "curl", &f, nullptr, (char**)a, env.data()); posix_spawn_file_actions_destroy(&f); close(p[1]); if (e) { close(p[0]); why = e == ENOENT ? "curl is not installed" : "curl does not start"; return false; }
    bool stopped = false; std::vector<u8> b(1 << 18); for (;;) { pollfd q{ p[0], POLLIN, 0 }; const int r = poll(&q, 1, 200); if (r < 0 && errno == EINTR) continue; ssize_t n = 0; if (r > 0) { n = read(p[0], b.data(), b.size()); if (n < 0 && errno == EINTR) continue; if (n <= 0) break; } if (!take(b.data(), (size_t)n)) { stopped = true; kill(c, SIGTERM); break; } }
    close(p[0]); int st = 0; while (waitpid(c, &st, 0) < 0 && errno == EINTR) {} if (stopped) { why = "stopped"; return false; } const int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1; if (!code) return true;
    why = code == 5 || code == 6 || code == 7 ? "GitHub could not be reached" : code == 22 ? "GitHub did not give the file" : code == 28 ? "the connection is too slow or broke off" : code == 35 || code == 60 ? "GitHub's certificate could not be checked: is the clock right?" : "curl ended with " + std::to_string(code); return false;
}
std::string utf8(const fs::path& p) { return p.string(); }
fs::path coming(const fs::path& image) { return image.parent_path() / ("." + image.filename().string() + ".update"); }
}
std::string updater_own_version() { const char* e = getenv("KZ_UPDATE_AS"); return e ? e : K2XPC_VERSION; } // KZ_UPDATE_AS, tests: as if this were that version

bool Updater::install(const fs::path& root) {
    cancel = false; got = 0; state = UpdateState::downloading; std::error_code ec; const fs::path image = app_image(); if (image.empty() || !fs::is_regular_file(image, ec)) return fail("K2XPC does not run from its AppImage"); const fs::path tmp = coming(image); const uint64_t want = size; std::string w;
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0755); if (fd < 0) return fail("this folder cannot be written to: " + utf8(image.parent_path()));
    auto no = [&](const std::string& s) { close(fd); unlink(tmp.c_str()); return fail(s); }; if (const auto sp = fs::space(image.parent_path(), ec); !ec && sp.available < want + (50ull << 20)) return no("there is not enough room on this drive");
    Sha256 sum; bool full = false; u8 head[16]{}; if (!fetch(url, [&](const u8* p, size_t n) { if (cancel || got + n > want) return false; for (size_t i = 0; i < n && got + i < sizeof head; i++) head[got + i] = p[i]; for (size_t k = 0; k < n;) { const ssize_t r = write(fd, p + k, n - k); if (r < 0 && errno == EINTR) continue; if (r <= 0) { full = true; return false; } k += (size_t)r; } sum.add(p, n); got += n; return true; }, w)) { if (cancel) { close(fd); unlink(tmp.c_str()); state = UpdateState::available; return false; } return no(full ? "the file could not be written: is the drive full?" : "the download failed: " + w); }
    state = UpdateState::checking_file; if (got != want || sum.hex() != digest) return no("the download is damaged (its checksum is not the one GitHub lists). Try again"); if (memcmp(head, "\x7F" "ELF", 4) || memcmp(head + 8, "AI\x02", 3)) return no("the download is not an AppImage");
    state = UpdateState::installing; struct stat was{}; stat(image.c_str(), &was); fchmod(fd, (was.st_mode & 0777) | 0700); if (fsync(fd)) return no("the file could not be written: is the drive full?"); if (rename(tmp.c_str(), image.c_str())) return no("the AppImage could not be replaced"); close(fd);
    const std::string say = "What changed: K2XPC " + own + " -> " + version + "\n\n\n" + notes; if (FILE* f = fopen((root / "what changed.txt").c_str(), "wb")) { fwrite(say.data(), 1, say.size(), f); fclose(f); }
    kz_log("update: version %s is in place", version.c_str()); state = UpdateState::done; return true;
}
void Updater::tidy(const fs::path&) { if (const std::string i = app_image(); !i.empty()) { std::error_code ec; fs::remove(coming(i), ec); } } // of a download the power cut short
