#pragma once
// The first-run file chooser: when the cartridge image or the console firmware is not beside the program, the player is
// asked for it in the system's own "Open" window instead of being shown an error. Only Windows has the window
// (`GetOpenFileNameW`); elsewhere `choose_file` says no and the program reports the missing file as before.
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// (windows.h must come first)
#include <commdlg.h>
#endif

namespace pm::app {

// Asks for one file. True and `path` set when one was chosen; false when the window was cancelled or there is none.
inline bool choose_file(const std::wstring &title, const wchar_t *filter, std::string &path) {
#ifdef _WIN32
    wchar_t name[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof ofn;
    ofn.lpstrFilter = filter; // pairs of text, each ended by a zero; the list ended by two zeros
    ofn.lpstrFile = name;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = title.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&ofn)) {
        return false;
    }
    char utf8[4 * MAX_PATH] = {};
    if (WideCharToMultiByte(CP_UTF8, 0, name, -1, utf8, static_cast<int>(sizeof utf8), nullptr, nullptr) <= 0) {
        return false;
    }
    path = utf8;
    return true;
#else
    (void)title;
    (void)filter;
    (void)path;
    return false;
#endif
}

} // namespace pm::app
