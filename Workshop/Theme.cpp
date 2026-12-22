/*
    SlateX - 2026
*/
#include "Theme.hpp"
#include <imgui.h>
#include <SDL.h>
#include <filesystem>
#include <iostream>

void WorkshopTheme::Apply() {
    ImGuiIO& IO = ImGui::GetIO();

    // dock layout persists across runs. ImGuiLayer::Init had set nullptr
    // because the game GUI has nothing to save — the workshop does
    IO.IniFilename = "workshop_layout.ini";

    // THE workshop dock flag. Without it every ImGui::DockSpace() call
    // early-outs before creating any node (imgui.cpp: DockSpace checks
    // ConfigFlags first) — which is exactly what produced the floating
    // panels + the DockBuilderAddNode NULL crash. Client runs with this
    // off; the workshop's whole UI model is docking.
    IO.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    namespace fs = std::filesystem;
    char* Base = SDL_GetBasePath();
    fs::path FontPath = fs::path(Base ? Base : ".") / "DMSans-Regular.ttf";
    SDL_free(Base);
    if (fs::exists(FontPath)) {
        // cyrillic ranges include basic latin — the chrome is english
        // today, but content loaded from places may not be
        IO.Fonts->AddFontFromFileTTF(FontPath.string().c_str(), 17.0f,
            nullptr, IO.Fonts->GetGlyphRangesCyrillic());
    } else {
        std::cerr << "[Theme] DMSans-Regular.ttf not found next to the exe, using default font\n";
    }

    ImGuiStyle& S = ImGui::GetStyle();
    ImVec4 Bg(0.115f, 0.120f, 0.140f, 1.f);
    ImVec4 BgHigher(0.150f, 0.155f, 0.180f, 1.f);
    ImVec4 Frame(0.180f, 0.190f, 0.220f, 1.f);
    ImVec4 FrameHover(0.230f, 0.245f, 0.290f, 1.f);
    ImVec4 Accent(0.255f, 0.470f, 0.845f, 1.f);
    ImVec4 AccentDark(0.185f, 0.340f, 0.640f, 1.f);
    ImVec4 Border(0.240f, 0.250f, 0.290f, 1.f);

    S.WindowPadding      = ImVec2(8, 8);
    S.FramePadding       = ImVec2(7, 4);
    S.ItemSpacing        = ImVec2(7, 6);
    S.WindowRounding     = 4.f;
    S.FrameRounding      = 4.f;
    S.TabRounding        = 4.f;
    S.GrabRounding       = 3.f;
    S.ScrollbarSize      = 12.f;
    S.WindowBorderSize   = 1.f;
    S.TabBarBorderSize   = 1.f;
    S.WindowTitleAlign   = ImVec2(0.5f, 0.5f);

    S.Colors[ImGuiCol_WindowBg]         = Bg;
    S.Colors[ImGuiCol_ChildBg]          = Bg;
    S.Colors[ImGuiCol_PopupBg]          = ImVec4(0.130f, 0.135f, 0.160f, 0.98f);
    S.Colors[ImGuiCol_MenuBarBg]        = BgHigher;
    S.Colors[ImGuiCol_FrameBg]          = Frame;
    S.Colors[ImGuiCol_FrameBgHovered]   = FrameHover;
    S.Colors[ImGuiCol_FrameBgActive]    = FrameHover;
    S.Colors[ImGuiCol_TitleBg]          = BgHigher;
    S.Colors[ImGuiCol_TitleBgActive]    = BgHigher;
    S.Colors[ImGuiCol_TitleBgCollapsed] = BgHigher;
    S.Colors[ImGuiCol_Border]           = Border;
    S.Colors[ImGuiCol_Text]             = ImVec4(0.920f, 0.925f, 0.940f, 1.f);
    S.Colors[ImGuiCol_TextDisabled]     = ImVec4(0.500f, 0.520f, 0.570f, 1.f);
    S.Colors[ImGuiCol_Button]           = ImVec4(0.195f, 0.205f, 0.240f, 1.f);
    S.Colors[ImGuiCol_ButtonHovered]    = ImVec4(0.260f, 0.275f, 0.320f, 1.f);
    S.Colors[ImGuiCol_ButtonActive]     = AccentDark;
    S.Colors[ImGuiCol_Header]           = AccentDark;
    S.Colors[ImGuiCol_HeaderHovered]    = Accent;
    S.Colors[ImGuiCol_HeaderActive]     = Accent;
    S.Colors[ImGuiCol_CheckMark]        = Accent;
    S.Colors[ImGuiCol_SliderGrab]       = Accent;
    S.Colors[ImGuiCol_SliderGrabActive] = Accent;
    S.Colors[ImGuiCol_Separator]        = Border;
    S.Colors[ImGuiCol_Tab]              = ImVec4(0.145f, 0.150f, 0.180f, 1.f);
    S.Colors[ImGuiCol_TabHovered]       = AccentDark;
    S.Colors[ImGuiCol_TabSelected]      = AccentDark;
    S.Colors[ImGuiCol_DockingPreview]   = ImVec4(Accent.x, Accent.y, Accent.z, 0.55f);
    S.Colors[ImGuiCol_DockingEmptyBg]   = ImVec4(0.080f, 0.085f, 0.100f, 1.f);
    S.Colors[ImGuiCol_ScrollbarBg]      = Bg;
    S.Colors[ImGuiCol_ScrollbarGrab]    = Frame;
    S.Colors[ImGuiCol_ScrollbarGrabHovered] = FrameHover;
    S.Colors[ImGuiCol_ResizeGrip]       = ImVec4(0, 0, 0, 0);
    S.Colors[ImGuiCol_ResizeGripHovered]    = ImVec4(Accent.x, Accent.y, Accent.z, 0.35f);
    S.Colors[ImGuiCol_ResizeGripActive]     = ImVec4(Accent.x, Accent.y, Accent.z, 0.65f);
}
