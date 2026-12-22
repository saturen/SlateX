/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <vector>

// Recents — the small side file the homepage list reads from: one
// absolute path per line, most recent first, capped. Lives next to the
// exe (SDL_GetBasePath), same place AppSettings.ini does.
class Recents {
public:
    static std::vector<std::string>& Get() {
        static std::vector<std::string> R;
        return R;
    }

    static void Load();
    static void Add(const std::string& Path);   // dedupe + bump to front + persist
    static std::string FilePath();
};
