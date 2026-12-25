// The game server on this PC: started and stopped by the launcher, without a window (docs/ONLINE.md, "The server on this PC").
// It is not part of K2XPC: it is there when <install>/server holds it (server/Horizon/Horizon.exe and server/SVO/SVO.exe).
// Every K2XPC that uses it holds it open; it ends with the last of them, also after a crash.
#pragma once
#include <filesystem>
#include <string>

enum class ServerState { missing, off, starting, on, failed };
bool local_server_installed(const std::filesystem::path& root);
void local_server_start(const std::filesystem::path& root);            // returns at once; one that runs already is used
void local_server_stop();                                              // lets go of it; another K2XPC may still hold it
bool local_server_elsewhere(const std::filesystem::path& root);        // it runs, but only other K2XPCs hold it
bool local_server_older(const std::filesystem::path& root, const std::filesystem::path& file); // it runs, for this K2XPC or another, since before the file was written: it does not know what is in it
ServerState local_server_state(std::string* why = nullptr);            // why: for the player, when it failed
std::filesystem::path local_server_certificate(const std::filesystem::path& root); // its root certificate, for the online settings
