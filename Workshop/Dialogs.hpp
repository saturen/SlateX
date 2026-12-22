/*
    SlateX - 2026
*/
#pragma once
#include <string>

// Tiny win32 common-dialog wrappers (comdlg32). The workshop is
// windows-first (ANGLE/GLES3 stack, same as the rest of SlateX), so no
// cross-platform dialog layer — other platforms return empty for now.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>

inline std::string WorkshopOpenDialog(const char* Filter) {
    char Buf[MAX_PATH] = {};
    OPENFILENAMEA Ofn{};
    Ofn.lStructSize = sizeof(Ofn);
    Ofn.lpstrFilter = Filter;
    Ofn.lpstrFile   = Buf;
    Ofn.nMaxFile    = MAX_PATH;
    Ofn.Flags       = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&Ofn)) return Buf;
    return {};
}

inline std::string WorkshopSaveDialog(const char* Filter, const char* DefExt) {
    char Buf[MAX_PATH] = {};
    OPENFILENAMEA Ofn{};
    Ofn.lStructSize = sizeof(Ofn);
    Ofn.lpstrFilter = Filter;
    Ofn.lpstrFile   = Buf;
    Ofn.nMaxFile    = MAX_PATH;
    Ofn.lpstrDefExt = DefExt;
    Ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (GetSaveFileNameA(&Ofn)) return Buf;
    return {};
}
#else
inline std::string WorkshopOpenDialog(const char*) { return {}; }
inline std::string WorkshopSaveDialog(const char*, const char*) { return {}; }
#endif
