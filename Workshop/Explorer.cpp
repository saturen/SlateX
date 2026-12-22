/*
    SlateX - 2026
*/
#include "App.hpp"
#include "UIPanels.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include <imgui.h>
#include <cstdio>
#include <string>

namespace {

ImU32 ClassColor(const std::string& Cls) {
    if (Cls == "Part" || Cls == "BasePart" || Cls == "WedgePart") return IM_COL32(158, 167, 180, 255);
    if (Cls == "Model")                          return IM_COL32(230, 159,  74, 255);
    if (Cls == "Camera")                         return IM_COL32( 96, 190, 255, 255);
    if (Cls == "Lighting")                       return IM_COL32(235, 214, 110, 255);
    if (Cls == "Workspace")                      return IM_COL32(120, 200, 130, 255);
    if (Cls.find("Script") != std::string::npos) return IM_COL32(190, 130, 235, 255);
    return IM_COL32(130, 140, 155, 255);
}

void DrawInstanceNode(const InstanceRef& Node, const std::string& Filter, int Depth, bool IsRootChild) {
    auto& A = WorkshopApp::Get();
    const std::string& Name = Node->GetName();
    bool Visible = Filter.empty() ||
        Name.find(Filter) != std::string::npos ||
        Node->GetClassName().find(Filter) != std::string::npos;
    auto Kids = Node->GetChildren();

    // the filter prunes leaves; parents stay visible so their matches keep context
    if (!Visible && Kids.empty()) return;

    ImGui::PushID(Node.get());
    bool Selected = A.IsSelected(Node);

    // manual rows — ImGui's own tree arrow is tiny and dim, so each line is laid out by hand
    float RowH = ImGui::GetTextLineHeight() + ImGui::GetStyle().FramePadding.y * 2.f;
    if (RowH < 22.f) RowH = 22.f;
    const ImVec2 RowMin = ImGui::GetCursorScreenPos();
    const float RowW = ImGui::GetContentRegionAvail().x;   // full row width; depth indent is applied per item below
    const ImVec2 RowMax(RowMin.x + RowW, RowMin.y + RowH);

    // hover/selection backing goes down first so the triangle, dot and text draw on top of it
    ImDrawList* DL = ImGui::GetWindowDrawList();
    const bool Hovered = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(RowMin, RowMax);
    if (Selected) DL->AddRectFilled(RowMin, RowMax, ImGui::GetColorU32(ImGuiCol_Header));
    if (Hovered)  DL->AddRectFilled(RowMin, RowMax, ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.35f));

    // one arrow-width per depth level, so children sit exactly one zone over
    const float Zone = 14.f;
    const ImVec2 ArrowMin(RowMin.x + Depth * Zone, RowMin.y);
    ImGui::SetCursorScreenPos(ArrowMin);

    // expand state rides the child window's state storage, keyed per instance
    ImGuiStorage* St = ImGui::GetStateStorage();
    ImGuiID OpenId = ImGui::GetID("##open");
    bool Open = St->GetInt(OpenId, 0) != 0;

    // leaves leave the arrow zone empty; every position below is explicit so rows still align
    if (!Kids.empty()) {
        ImGui::InvisibleButton("##arr", ImVec2(Zone, RowH));
        const bool Hot = Hovered || ImGui::IsItemHovered();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            Open = !Open;
            St->SetInt(OpenId, Open);
        }
        // filled triangle in the hit zone — points right when closed, down when open
        const ImVec2 C(ArrowMin.x + Zone * 0.5f, RowMin.y + RowH * 0.5f);
        const ImU32 Tint = ImGui::GetColorU32(ImGuiCol_Text, Hot ? 0.9f : 0.45f);
        if (Open) DL->AddTriangleFilled(ImVec2(C.x - 4, C.y - 3), ImVec2(C.x + 4, C.y - 3), ImVec2(C.x, C.y + 4), Tint);
        else      DL->AddTriangleFilled(ImVec2(C.x - 3, C.y - 4), ImVec2(C.x - 3, C.y + 4), ImVec2(C.x + 4, C.y), Tint);
    }

    // class-color dot between arrow and label — font-independent, unlike icon glyphs
    const float Cy = RowMin.y + RowH * 0.5f;
    DL->AddCircleFilled(ImVec2(ArrowMin.x + Zone + 8.f, Cy), 4.f, ClassColor(Node->GetClassName()));

    // the selectable's own highlight is silenced — the full-row tint above is the only one
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.f, 0.5f));   // center the label in the row
    if (Selected) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.75f, 1.f, 1.f));

    ImGui::SetCursorScreenPos(ImVec2(ArrowMin.x + Zone + 18.f, RowMin.y));
    ImGui::Selectable(Name.c_str(), Selected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(ImGui::GetContentRegionAvail().x, RowH));

    if (Selected) ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        // during a ref-pick session a row click assigns da pick, no select
        if (A.m_refPickActive)           A.AssignRefPick(Node);
        else if (ImGui::GetIO().KeyCtrl) A.ToggleSelection(Node);
        else                             A.Select(Node);
    }
    // double-click on the label folds/unfolds too
    if (!Kids.empty() && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        Open = !Open;
        St->SetInt(OpenId, Open);
    }

    // little '+' insert affordance after the name — draw-list only, no ImGui item, so the
    // row selectable stays "last item" and the right-click menu below keeps binding to it
    if (Hovered) {
        const float AddSize = 12.f;
        const ImVec2 AddMin(ArrowMin.x + Zone + 18.f + ImGui::CalcTextSize(Name.c_str()).x + 6.f,
                            RowMin.y + (RowH - AddSize) * 0.5f);
        const ImVec2 AddMax(AddMin.x + AddSize, AddMin.y + AddSize);
        const bool AddHot = ImGui::IsMouseHoveringRect(AddMin, AddMax);
        if (AddHot) DL->AddRectFilled(AddMin, AddMax, ImGui::GetColorU32(ImGuiCol_Text, 0.12f), 4.f);
        const ImU32 AddTint = ImGui::GetColorU32(ImGuiCol_Text, AddHot ? 1.f : 150.f / 255.f);
        const ImVec2 C(AddMin.x + AddSize * 0.5f, AddMin.y + AddSize * 0.5f);
        DL->AddLine(ImVec2(C.x - 3.5f, C.y), ImVec2(C.x + 3.5f, C.y), AddTint, 1.5f);
        DL->AddLine(ImVec2(C.x, C.y - 3.5f), ImVec2(C.x, C.y + 3.5f), AddTint, 1.5f);
        if (AddHot && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            A.RequestInsertPicker(Node);
    }

    if (ImGui::BeginPopupContextItem("ctx")) {
        if (!A.IsSelected(Node)) A.Select(Node);
        // Studio's menu order: clipboard ops, edit ops, grouping, then the
        // insert cluster and the file op. Shortcut hints in the right column,
        // greying follows what each op actually needs
        bool HasSel = !A.GetSelection().empty();
        bool CanEdit = !IsRootChild;
        if (ImGui::MenuItem("Cut", "Ctrl+X", false, CanEdit && HasSel)) A.CutSelection();
        if (ImGui::MenuItem("Copy", "Ctrl+C", false, HasSel)) A.CopySelection();
        if (ImGui::MenuItem("Paste", "Ctrl+V", false, !A.m_clipboard.empty())) A.PasteClipboard();
        if (ImGui::MenuItem("Paste Into", "Ctrl+Shift+V", false, HasSel)) A.PasteIntoSelection();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, CanEdit && HasSel)) A.DuplicateSelection();
        // root children are the default services — deleting those breaks the process
        if (ImGui::MenuItem("Delete", "Del", false, CanEdit && HasSel)) A.DeleteSelection();
        if (ImGui::MenuItem("Rename", "F2", false, CanEdit && HasSel)) A.BeginRename();
        ImGui::Separator();
        if (ImGui::MenuItem("Group", "Ctrl+G", false, CanEdit && HasSel)) A.GroupAsModel(Node);
        if (ImGui::MenuItem("Ungroup", "Ctrl+U", false, HasSel)) A.UngroupSelection();
        if (ImGui::MenuItem("Select Children")) A.SelectChildren(Node);
        if (ImGui::MenuItem("Zoom to", "F")) A.ZoomTo();
        ImGui::Separator();
        if (ImGui::MenuItem("Insert Part")) A.InsertPart(Node);
        if (ImGui::MenuItem("Insert Object...")) A.RequestInsertPicker(Node);
        ImGui::Separator();
        if (ImGui::MenuItem("Save to Model File")) A.SaveModelFile(Node);
        ImGui::EndPopup();
    }

    if (!Kids.empty() && Open)
        for (auto& K : Kids)
            DrawInstanceNode(K, Filter, Depth + 1, false);
    ImGui::PopID();
}

} // namespace

void DrawExplorer() {
    static char s_filter[128] = {};
    ImGui::InputTextWithHint("##filter", "Search objects", s_filter, sizeof(s_filter));
    ImGui::Separator();
    ImGui::BeginChild("##tree", ImVec2(0, 0), ImGuiChildFlags_None);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.f));   // rows pack tight, studio-style
    std::string Filter(s_filter);
    for (auto& Root : DataModel::Get()->GetChildren()) {
        if (Root->GetName() == "WorkshopStuff") continue;   // hidden editor service
        DrawInstanceNode(Root, Filter, 0, true);
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

// small modeless rename popup — F2 or the context menu (BeginRename) open
// it, Enter commits, the X just closes. Prefills from the target each time
// the target changes
void DrawRename() {
    auto& A = WorkshopApp::Get();
    static char s_buf[128] = {};
    static InstanceRef s_target;
    if (!A.m_renameOpen || !A.m_renameTarget || A.m_renameTarget->IsDestroyed()) {
        s_target.reset();
        return;
    }
    bool Fresh = (s_target != A.m_renameTarget);
    s_target = A.m_renameTarget;
    if (Fresh)
        std::snprintf(s_buf, sizeof(s_buf), "%s", A.m_renameTarget->GetName().c_str());

    ImGui::SetNextWindowSize(ImVec2(280, 74), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Rename", &A.m_renameOpen)) {
        ImGui::End();
        return;
    }
    if (Fresh) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1.f);
    bool Commit = ImGui::InputText("##renametxt", s_buf, sizeof(s_buf),
        ImGuiInputTextFlags_EnterReturnsTrue);
    if (Commit) {
        if (s_buf[0] != '\0') {
            A.m_renameTarget->SetName(s_buf);
            A.MarkDirty();
            A.Log("Renamed to " + std::string(s_buf));
            A.m_statusText = "Renamed";
        }
        A.m_renameOpen = false;
    }
    ImGui::End();
}
