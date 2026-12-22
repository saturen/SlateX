/*
    SlateX - 2026
*/
#include "App.hpp"
#include "UIPanels.hpp"
#include "PlaySolo.hpp"
#include "TextureCache.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

namespace {

// Theme.cpp accent trio as one color — paintable straight onto a draw list
const ImU32 kAccent = IM_COL32(65, 120, 215, 255);

const char* kIconFiles[] = {
    "cursor.png",
    "arrow_out.png",
    "shape_handles.png",
    "arrow_rotate_clockwise.png",
    "box.png",
    "shape_group.png",
    "anchor.png",
    "sitemap.png",
    "text_list_bullets.png",
    "table.png",
    "shape_rotate_clockwise.png",
    "control_play.png",
    "control_stop.png",
};

void DrawGlyph(ImDrawList* DL, int Id, ImVec2 C, ImU32 Col) {
    GLuint Tex = TextureCache::Get().Get(std::string("slxcontent://Icons/") + kIconFiles[Id]);
    if (!Tex) return;
    const ImU32 Tint = IM_COL32(255, 255, 255, (Col >> IM_COL32_A_SHIFT) & 0xFF);
    DL->AddImage((ImTextureID)(intptr_t)Tex, ImVec2(C.x - 8, C.y - 8), ImVec2(C.x + 8, C.y + 8),
        ImVec2(0, 0), ImVec2(1, 1), Tint);
}

} // namespace

// The topbar is laid out ABSOLUTELY — every element gets an explicit
// SetCursorScreenPos + fixed pixel size, exactly like Studio's ribbon.
// No auto-flow anywhere, so nothing can wrap, resize or spawn a scrollbar
// no matter how the window is sized.
void DrawToolbar() {
    auto& A = WorkshopApp::Get();
    ImDrawList* DL = ImGui::GetWindowDrawList();
    const bool Playing = PlaySolo::Get().IsPlaying();

    const float Row1H = 26.f, Row2H = 58.f, Gap = 4.f;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    // WindowPadding zeroed too — O must be the child's true top-left or
    // the theme's padding shifts every absolute position down, content
    // pokes past the fixed height and the bar wheel-scrolls when the
    // window runs short
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##Toolbar", ImVec2(0, Row1H + Gap + Row2H + 4.f),
        ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const float W = ImGui::GetWindowWidth();
    const ImVec2 O = ImGui::GetWindowPos();
    const ImU32 ColText  = ImGui::GetColorU32(ImGuiCol_Text);
    const ImU32 ColDim   = ImGui::GetColorU32(ImGuiCol_Text, 0.45f);
    const ImU32 ColMid   = ImGui::GetColorU32(ImGuiCol_Text, 0.62f);
    const ImU32 ColSep   = ImGui::GetColorU32(ImGuiCol_Separator);
    const ImU32 ColHover = IM_COL32(255, 255, 255, 16);
    const ImU32 ColChip  = ImGui::GetColorU32(ImGuiCol_FrameBg);

    auto Centered = [](float BoxW, float BoxH, const char* Txt) {
        ImVec2 TS = ImGui::CalcTextSize(Txt);
        return ImVec2(BoxW * 0.5f - TS.x * 0.5f, BoxH * 0.5f - TS.y * 0.5f);
    };

    // ================= row 1: place chip | play controls | tabs | chip =================
    const float Y1 = O.y + 3.f;

    // place chip — Studio's "Test v" slot; click does nothing yet
    {
        std::string Place = A.m_placePath.empty()
            ? std::string("Untitled")
            : std::filesystem::path(A.m_placePath).filename().string();
        ImGui::SetCursorScreenPos(ImVec2(O.x + 8, Y1));
        ImGui::InvisibleButton("##place", ImVec2(80, 20));
        bool Hot = ImGui::IsItemHovered();
        ImVec2 Mn = ImGui::GetItemRectMin(), Mx = ImGui::GetItemRectMax();
        DL->AddRectFilled(Mn, Mx, Hot ? ColHover : ColChip, 3.f);
        ImVec2 Off = Centered(80, 20, Place.c_str());
        DL->AddText(ImVec2(Mn.x + Off.x, Mn.y + Off.y), ColText, Place.c_str());
        if (Hot && !A.m_placePath.empty())
            ImGui::SetTooltip("%s", A.m_placePath.c_str());
    }

    // play/stop transport wired to PlaySolo — glyph lit only when clickable
    {
        float X = O.x + 96;
        for (int G = 11; G <= 12; ++G) {
            bool Lit = (G == 12) ? Playing : !Playing;
            ImGui::SetCursorScreenPos(ImVec2(X, Y1));
            bool Clicked = ImGui::InvisibleButton(G == 11 ? "##play" : "##stop", ImVec2(26, 20));
            bool Hot = ImGui::IsItemHovered() && Lit;
            ImVec2 Mn = ImGui::GetItemRectMin();
            if (G == 12 && Playing)
                DL->AddRectFilled(Mn, ImVec2(Mn.x + 26, Mn.y + 20), IM_COL32(215, 65, 65, 45), 3.f);
            else if (Hot)
                DL->AddRectFilled(Mn, ImVec2(Mn.x + 26, Mn.y + 20), ColHover, 3.f);
            DrawGlyph(DL, G, ImVec2(Mn.x + 13, Mn.y + 10),
                Lit ? ColText : ImGui::GetColorU32(ImGuiCol_Text, 0.4f));
            if (Hot) ImGui::SetTooltip(G == 11
                ? "Play test - headless server, Studio joins as client"
                : "Stop test - restores the editor");
            if (Lit && Clicked) {
                if (G == 11) { A.CancelRefPick(); PlaySolo::Get().Start(); }
                else           PlaySolo::Get().Stop();
            }
            X += 28;
        }
    }

    // tab strip, centered across the window like Studio's
    {
        const char* Tabs[] = { "Home", "Model", "Avatar", "UI", "Script", "Plugins" };
        const int N = 6;
        float TabW[N];
        float TabsW = 0;
        for (int i = 0; i < N; ++i) { TabW[i] = ImGui::CalcTextSize(Tabs[i]).x + 26.f; TabsW += TabW[i]; }
        float TX = (W - TabsW) * 0.5f;
        for (int i = 0; i < N; ++i) {
            bool Active = (i == 0);   // Home is the only page that exists today
            ImGui::SetCursorScreenPos(ImVec2(O.x + TX, Y1 - 2));
            char Id[16];
            std::snprintf(Id, sizeof(Id), "##tab%d", i);
            ImGui::InvisibleButton(Id, ImVec2(TabW[i], 22));
            bool Hot = ImGui::IsItemHovered();
            ImVec2 Mn = ImGui::GetItemRectMin(), Mx = ImGui::GetItemRectMax();
            if (Active)      DL->AddRectFilled(Mn, Mx, kAccent, 3.f);
            else if (Hot)    DL->AddRectFilled(Mn, Mx, ColHover, 3.f);
            ImU32 Col = Active ? IM_COL32(255, 255, 255, 255) : (Hot ? ColMid : ColDim);
            ImVec2 Off = Centered(TabW[i], 22, Tabs[i]);
            DL->AddText(ImVec2(Mn.x + Off.x, Mn.y + Off.y), Col, Tabs[i]);
            if (!Active && Hot) ImGui::SetTooltip("Later - nothing behind this tab yet");
            TX += TabW[i];
        }
    }

    // save chip, right-aligned on row 1
    {
        const char* Txt = A.m_dirty ? "* unsaved changes" : "saved locally";
        ImVec2 TS = ImGui::CalcTextSize(Txt);
        DL->AddText(ImVec2(O.x + W - TS.x - 12.f, Y1 + (20 - TS.y) * 0.5f),
            ImGui::GetColorU32(ImGuiCol_Text, 0.6f), Txt);
    }

    // ================= row 2: tools | snapping | insert cluster | windows =================
    const float RY = O.y + Row1H + Gap;
    const float BH = Row2H - 2.f;   // 2px inset so hover fills don't kiss the neighbors

    // ribbon button width follows its label like Studio's, with a floor so
    // short labels still read as buttons. Fixed height, never resizes at runtime
    auto RibbonW = [&](const char* Label) {
        return std::max(50.f, ImGui::CalcTextSize(Label).x + 16.f);
    };
    auto Ribbon = [&](float Bx, int Glyph, const char* Label, bool Active) -> bool {
        float BW = RibbonW(Label);
        ImGui::SetCursorScreenPos(ImVec2(Bx, RY + 1));
        char Id[32];
        std::snprintf(Id, sizeof(Id), "##rb_%s", Label);
        ImGui::InvisibleButton(Id, ImVec2(BW, BH));
        bool Clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        bool Hot = ImGui::IsItemHovered();
        ImVec2 Mn = ImGui::GetItemRectMin(), Mx = ImGui::GetItemRectMax();
        if (Active)   DL->AddRectFilled(Mn, Mx, kAccent, 4.f);
        else if (Hot) DL->AddRectFilled(Mn, Mx, ColHover, 4.f);
        ImU32 Col = Active ? IM_COL32(255, 255, 255, 255) : ColText;
        DrawGlyph(DL, Glyph, ImVec2((Mn.x + Mx.x) * 0.5f, Mn.y + 17.f), Col);
        DL->AddText(ImVec2((Mn.x + Mx.x - ImGui::CalcTextSize(Label).x) * 0.5f,
            Mx.y - ImGui::CalcTextSize(Label).y - 3.f), Col, Label);
        return Clicked;
    };
    auto VDiv = [&](float Dx) {
        DL->AddRectFilled(ImVec2(Dx, RY + 6), ImVec2(Dx + 1, RY + Row2H - 6), ColSep);
    };

    // row 2 is editor-only — while a solo session runs only Stop gets you back
    if (!Playing) {
    float X2 = O.x + 8;
    if (Ribbon(X2, 0, "Select", A.m_tool == WorkshopTool::Select)) A.m_tool = WorkshopTool::Select;
    X2 += RibbonW("Select") + 2;
    if (Ribbon(X2, 1, "Move", A.m_tool == WorkshopTool::Move)) A.m_tool = WorkshopTool::Move;
    X2 += RibbonW("Move") + 2;
    if (Ribbon(X2, 2, "Scale", A.m_tool == WorkshopTool::Scale)) A.m_tool = WorkshopTool::Scale;
    X2 += RibbonW("Scale") + 2;
    if (Ribbon(X2, 3, "Rotate", A.m_tool == WorkshopTool::Rotate)) A.m_tool = WorkshopTool::Rotate;
    X2 += RibbonW("Rotate") + 8;

    // snapping — the two mini rows sit in their own slot right after the
    // tools, matching Studio's geometry cluster position
    VDiv(X2);
    X2 += 12;
    {
        float SX = X2, SY = RY + 4;
        auto SnapRow = [&](float Sy, const char* CbId, bool& On, const char* InId,
                           float& Value, float Step, float MinV, float MaxV,
                           int Glyph, const char* Unit) -> float {
            // checkbox — 17px square at zero frame padding, centered in the row
            ImGui::SetCursorScreenPos(ImVec2(SX, Sy + 1));
            ImGui::Checkbox(CbId, &On);
            ImU32 Col = ImGui::GetColorU32(ImGuiCol_Text, On ? 1.f : 0.4f);
            DrawGlyph(DL, Glyph, ImVec2(SX + 26, Sy + 9), Col);
            // numeric entry — type anything: 0.2, 0.4, 0.65, ...
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 2));
            ImGui::SetCursorScreenPos(ImVec2(SX + 36, Sy));
            ImGui::PushItemWidth(52.f);
            ImGui::InputFloat(InId, &Value, 0.f, 0.f, "%.4g");
            ImGui::PopItemWidth();
            // stacked step arrows on the right of the entry
            float Ax = SX + 36 + 52 + 2;
            ImGui::PushID(InId);
            ImGui::SetCursorScreenPos(ImVec2(Ax, Sy));
            ImGui::InvisibleButton("##up", ImVec2(10, 9));
            bool Up = ImGui::IsItemClicked();
            ImGui::SetCursorScreenPos(ImVec2(Ax, Sy + 11));
            ImGui::InvisibleButton("##dn", ImVec2(10, 9));
            bool Dn = ImGui::IsItemClicked();
            ImGui::PopID();
            ImGui::PopStyleVar();
            if (Up) Value = std::min(Value + Step, MaxV);
            if (Dn) Value = std::max(Value - Step, MinV);
            ImU32 AC = ImGui::GetColorU32(ImGuiCol_Text);
            DL->AddTriangleFilled(ImVec2(Ax + 1.5f, Sy + 7), ImVec2(Ax + 8.5f, Sy + 7), ImVec2(Ax + 5, Sy + 1.5f), AC);
            DL->AddTriangleFilled(ImVec2(Ax + 1.5f, Sy + 12.5f), ImVec2(Ax + 8.5f, Sy + 12.5f), ImVec2(Ax + 5, Sy + 18), AC);
            // unit label
            ImVec2 TS = ImGui::CalcTextSize(Unit);
            DL->AddText(ImVec2(Ax + 13, Sy + (19 - TS.y) * 0.5f), ColDim, Unit);
            return Ax + 13 + TS.x;   // measured right edge — the divider follows it
        };
        float SnapEnd = SnapRow(SY, "##snapstuds", A.m_snapLinear, "##snapstep",
            A.m_snapStep, 0.2f, 0.05f, 64.f, 9, "studs");
        SnapEnd = std::max(SnapEnd, SnapRow(SY + 22, "##snapangle", A.m_snapAngleOn,
            "##snapanglev", A.m_snapAngle, 5.f, 1.f, 180.f, 10, "deg"));
        X2 = SnapEnd + 8;
    }

    // insert + grouping cluster
    VDiv(X2);
    X2 += 12;
    if (Ribbon(X2, 4, "Part", false)) A.InsertPart();
    X2 += RibbonW("Part") + 2;
    if (Ribbon(X2, 5, "Group", false)) A.GroupSelection();
    X2 += RibbonW("Group") + 2;
    if (Ribbon(X2, 6, "Anchor", false)) A.ToggleAnchorSelection();
    X2 += RibbonW("Anchor") + 8;

    // window toggles pinned to the right edge — Explorer/Properties,
    // lit while the dock window is open (same flags the Window menu flips)
    {
        float WX = O.x + W - (RibbonW("Properties") + RibbonW("Explorer") + 14.f);
        if (Ribbon(WX, 7, "Explorer", A.m_explorerOpen)) A.m_explorerOpen = !A.m_explorerOpen;
        if (Ribbon(WX + RibbonW("Explorer") + 2, 8, "Properties", A.m_propsOpen)) A.m_propsOpen = !A.m_propsOpen;
    }
    }  // !Playing — row 2 is editor-only

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
}