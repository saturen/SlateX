/*
    SlateX - 2026
*/
#include "App.hpp"
#include "Recents.hpp"
#include "../Engine/AppSettings.h"
#include <imgui.h>
#include <filesystem>

// Homepage — fullscreen launcher: actions on the left, recent places on
// the right (same arrangement as the concept sketch, dressed up).
void DrawHomepage() {
    auto& A = WorkshopApp::Get();
    ImGuiViewport* VP = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(VP->Pos);
    ImGui::SetNextWindowSize(VP->Size);
    ImGui::SetNextWindowViewport(VP->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.085f, 0.090f, 0.105f, 1.f));
    ImGui::Begin("##Homepage", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleColor();

    ImVec2 Size = ImGui::GetWindowSize();

    {
        ImGui::SetWindowFontScale(1.6f);
        ImVec2 TS = ImGui::CalcTextSize("SlateX Workshop");
        ImGui::SetCursorPos(ImVec2(Size.x * 0.5f - TS.x * 0.5f, 42.f));
        ImGui::TextUnformatted("SlateX Workshop");
        ImGui::SetWindowFontScale(1.0f);
        const char* Sub = "welcome to the workshop - pick something to get started";
        ImVec2 SS = ImGui::CalcTextSize(Sub);
        ImGui::SetCursorPos(ImVec2(Size.x * 0.5f - SS.x * 0.5f, 98.f));
        ImGui::TextDisabled("%s", Sub);
    }

    float TopPad = 150.f;
    float ColW = Size.x * 0.42f;

    // left: the four actions
    ImGui::SetCursorPos(ImVec2(48.f, TopPad));
    ImGui::BeginChild("##Menu", ImVec2(ColW - 70.f, Size.y - TopPad - 32.f), ImGuiChildFlags_None);
    auto BigButton = [&](const char* Label) {
        float W = ImGui::GetContentRegionAvail().x;
        bool Pressed = ImGui::Button(Label, ImVec2(W, 44.f));
        ImGui::Spacing();
        return Pressed;
    };
    if (BigButton("new"))      A.NewPlace();
    if (BigButton("open"))     A.OpenPlaceDialog();
    if (BigButton("settings")) A.m_settingsOpen = true;
    if (BigButton("exit"))     A.ExitApp();
    ImGui::EndChild();

    // right: recent places, one small card each
    ImGui::SetCursorPos(ImVec2(ColW + 24.f, TopPad));
    ImGui::BeginChild("##Recents", ImVec2(Size.x - ColW - 72.f, Size.y - TopPad - 32.f),
        ImGuiChildFlags_Borders);
    ImGui::TextDisabled("recent places");
    ImGui::Separator();
    auto& R = Recents::Get();
    if (R.empty())
        ImGui::TextDisabled("nothing here yet - open a place to get started");
    for (size_t i = 0; i < R.size(); i++) {
        ImGui::PushID((int)i);
        ImVec2 CardMin = ImGui::GetCursorScreenPos();
        float CardW = ImGui::GetContentRegionAvail().x;
        ImGui::InvisibleButton("##card", ImVec2(CardW, 56.f));
        bool Hovered = ImGui::IsItemHovered();
        ImU32 ThumbCol = Hovered ? IM_COL32(72, 120, 205, 255) : IM_COL32(50, 58, 72, 255);
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(CardMin.x + 8.f, CardMin.y + 8.f),
            ImVec2(CardMin.x + 48.f, CardMin.y + 48.f), ThumbCol, 4.f);
        if (Hovered)
            ImGui::GetWindowDrawList()->AddRect(
                ImVec2(CardMin.x + 1.f, CardMin.y + 1.f),
                ImVec2(CardMin.x + CardW - 1.f, CardMin.y + 55.f),
                IM_COL32(95, 145, 225, 190), 4.f);
        std::filesystem::path P(R[i]);
        ImGui::SetCursorScreenPos(ImVec2(CardMin.x + 60.f, CardMin.y + 9.f));
        ImGui::TextUnformatted(P.stem().string().c_str());
        ImGui::SetCursorScreenPos(ImVec2(CardMin.x + 60.f, CardMin.y + 30.f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.57f, 0.62f, 1.f));
        ImGui::TextUnformatted(R[i].c_str());
        ImGui::PopStyleColor();
        if (Hovered && ImGui::IsMouseClicked(0)) A.OpenPlace(R[i]);
        ImGui::PopID();
    }
    ImGui::EndChild();

    ImGui::End();
    ImGui::PopStyleVar();

    // settings — read-only for now; the workshop keeps its own config file later
    if (A.m_settingsOpen) {
        ImGui::SetNextWindowSize(ImVec2(430, 230), ImGuiCond_Appearing);
        if (ImGui::Begin("Workshop settings", &A.m_settingsOpen)) {
            auto& S = AppSettings::Get();
            ImGui::TextDisabled("read-only for now - the workshop keeps its own config later");
            ImGui::Separator();
            ImGui::Text("Graphics ANGLE backend: %s", S.AngleBackend.c_str());
            ImGui::Text("Content folder: %s", S.ContentFolder.c_str());
            ImGui::Text("Base URL: %s", S.BaseUrl.c_str());
            ImGui::Spacing();
            ImGui::TextDisabled("(the graphics backend applies on next launch)");
        }
        ImGui::End();
    }
}
