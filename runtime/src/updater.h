// UPDATE in the launcher: asks GitHub for K2XPC's newest release, downloads its zip, checks it, puts its files in place and writes "what changed.txt" (docs/K2XPC.md, "Updating").
#pragma once
#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>

constexpr bool kFork = true; // K2XPC-MP: the releases looked for are the original's, without online play, so this version neither looks for them nor installs them
enum class UpdateState { idle, checking, newest, available, unknown, downloading, checking_file, unpacking, installing, done, failed };
struct Updater {
    std::atomic<UpdateState> state{ UpdateState::idle }; std::atomic<uint64_t> got{ 0 }, size{ 0 }; std::atomic<bool> cancel{ false };
    std::string own, version;                                          // the running one, the newest one: "1.0.3"
    std::string error() { std::lock_guard g(lock); return why; }
    bool busy() const { const auto s = state.load(); return s == UpdateState::downloading || s == UpdateState::checking_file || s == UpdateState::unpacking || s == UpdateState::installing; }
    void look(const std::filesystem::path& root);                      // on a thread of the caller's: what is the newest release? Says nothing when there is no answer (offline)
    bool install(const std::filesystem::path& root);                   // on a thread of the caller's: all the rest. False: `error`, and every file as it was
    static void tidy(const std::filesystem::path& root);               // when the launcher starts: the files of the version before, which could not go while it ran
private:
    std::mutex lock; std::string why, url, digest, notes; bool fail(const std::string& w);
};
bool https_text(const std::wstring& url, std::string& text, size_t most); // a small file from the web, https only; waits for it. False: no answer, or longer than that
std::string updater_own_version();                                     // from the program's own version details
