// ADD TO STEAM on the setup screen (linux/src/steam_library.cpp)
#pragma once
#include <string>
namespace steam {
std::string program();           // the AppImage this is; empty when it runs from a folder, which cannot be added
bool can_add();                  // there is a Steam to add it to, and it is not in its library yet
bool in_library();               // looked up anew
bool add();                      // asks Steam to add it; it shows in the library a moment later. false: Steam cannot be asked
std::string shortcut(const std::string& list, const std::string& program); // the name of that program's entry in a shortcuts.vdf, empty when it has none or the list cannot be read
}
