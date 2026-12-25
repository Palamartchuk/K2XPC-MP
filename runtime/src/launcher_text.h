// The ONLINE pages in Brazilian Portuguese. They are written in English; launcher.cpp hands each text to launcher_say as it draws it. What is not in the table stays English.
// Everything that compares texts (which button is chosen) works with the English ones.
#pragma once
#include <string>
std::wstring launcher_say(const std::wstring& english);
std::wstring launcher_say(const std::wstring& english, bool portuguese); // tests
bool launcher_portuguese();   // Windows speaks Portuguese; KZ_LAUNCHER_LANG=pt or en says otherwise
int launcher_text_check();    // tests: the number of faults in the table
