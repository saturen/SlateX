/*
    SlateX - 2026
*/
#include "App.hpp"
#include "UIPanels.hpp"
#include "../Engine/Reflection/Reflection.hpp"
#include <imgui.h>
#include <cctype>
#include <string>

// modeless 'Insert Object' picker — EditorUI calls it per frame; App owns the
// open state so both the Explorer's Insert Object... and any hotkey can ask for it
void DrawClassPicker() {
    auto& A = WorkshopApp::Get();
    static bool s_wasOpen = false;
    if (!A.m_pickerOpen) {
        s_wasOpen = false;
        return;
    }
    const bool Fresh = !s_wasOpen;
    s_wasOpen = true;

    ImGui::SetNextWindowSize(ImVec2(440, 330), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Insert Object", &A.m_pickerOpen)) {
        ImGui::End();
        return;
    }

    static char s_search[128] = {};
    if (Fresh) ImGui::SetKeyboardFocusHere();   // search box grabs focus once per open
    ImGui::InputTextWithHint("##picksearch", "Search object", s_search, sizeof(s_search));
    ImGui::Separator();
    ImGui::BeginChild("##picklist", ImVec2(0, 0), ImGuiChildFlags_None);

    if (!A.m_pickerParent || A.m_pickerParent->IsDestroyed()) {
        ImGui::TextDisabled("(no parent)");
    } else {
        // case-insensitive substring filter, tolower'd on both sides
        std::string Q(s_search);
        for (auto& C : Q) C = (char)std::tolower((unsigned char)C);

        auto Names = ClassRegistry::Get().CreatableClassNames();   // already sorted
        const float CellW = ImGui::GetContentRegionAvail().x / 3.f - ImGui::GetStyle().ItemSpacing.x;
        int Col = 0;
        bool Any = false;
        for (const auto& Cls : Names) {
            std::string Low(Cls);
            for (auto& C : Low) C = (char)std::tolower((unsigned char)C);
            if (!Q.empty() && Low.find(Q) == std::string::npos) continue;
            Any = true;
            if (Col > 0) ImGui::SameLine();
            if (ImGui::Selectable(Cls.c_str(), false, ImGuiSelectableFlags_None, ImVec2(CellW, 0))) {
                A.InsertClass(Cls, A.m_pickerParent);
                A.m_pickerOpen = false;
            }
            Col = (Col + 1) % 3;   // three cells per row, flowing across
        }
        if (!Any) ImGui::TextDisabled("(no matching classes)");
    }

    ImGui::EndChild();
    ImGui::End();
}
