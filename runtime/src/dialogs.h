// Small native dialogs for what the console's system software used to ask. All are modal to the calling host thread only.
#pragma once
#include <filesystem>
#include <string>
#include <vector>
std::wstring widen(const std::string& utf8);
int dialog_pick(const wchar_t* title, const wchar_t* text, const std::vector<std::wstring>& rows, const wchar_t* ok, const wchar_t* cancel); // row, or -1
enum class TextResult { ok, cancelled, aborted };
TextResult dialog_text(const wchar_t* prompt, std::wstring& text, size_t limit, void* owner = nullptr, bool secret = false); // secret: shown as dots; owner: the launcher's window (HWND), blocked meanwhile; none: the game's
void dialog_text_abort();                              // closes an open dialog_text with "aborted"
bool recycle(const std::filesystem::path& p);          // moves a file or folder to the recycle bin
