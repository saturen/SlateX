/*
    SlateX - 2026
*/
#pragma once
#include <string>

struct AppSettings {
    std::string BaseUrl;
    std::string ContentFolder;
    int         Fun = 0;

    // [Graphics] AngleBackend: d3d11 | warp | gl | vulkan | gles (lowercased on load)
    std::string AngleBackend = "d3d11";

    static AppSettings& Get();
    bool Load(const std::string& path = "AppSettings.ini");
};