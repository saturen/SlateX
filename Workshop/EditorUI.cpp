/*
    SlateX - 2026
*/
#include "App.hpp"
#include "UIPanels.hpp"
#include "PlaySolo.hpp"
#include <imgui.h>
#include <imgui_internal.h>   // DockBuilder* — default dock layout; FindWindowByID/ClearActiveID — Output textbox internals
#include "../Runtime/LuaVM.hpp"
#include "../Engine/Scripting/KakaScheduler.hpp"
#include "../Engine/Scripting/LuaSandbox.hpp"
#include "../Engine/Input/InputService.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Rendering/Renderer.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>

namespace {

bool s_outputOpen = true;

// command bar exec — same shape as KakaScheduler::SpawnCode but loads
// here so compile errors land in da Output panel with TRUE user line
// numbers (pass 1 validates da raw chunk). Runtime errors would die on
// cerr where da GUI cant see dem, so pass 2 wraps da chunk in a pcall
// whose single prologue line shifts reported lines by exactly +1 — da
// OnPrint hook in Main.cpp compensates via da "CommandBar" chunk marker
bool ExecCommandBar(const std::string& Code) {
    if (Code.find_first_not_of(" \t\r\n") == std::string::npos) return false;
    auto& App = WorkshopApp::Get();
    auto& Lua = LuaVM::Get().Lua();

    auto Check = Lua.load(Code, "=CommandBar");
    if (!Check.valid()) {
        sol::error Err = Check;
        App.Log("CommandBar compile error: " + std::string(Err.what()));
        return false;
    }

    std::string Wrapped =
        "local __ok,__err=pcall(function()\n" + Code +
        "\nend)if not __ok then print(__err) end";
    auto FnRes = Lua.load(Wrapped, "=CommandBar");
    if (!FnRes.valid()) return false;

    sol::function Fn = FnRes;
    sol::environment Env(Lua, sol::create, Lua.globals());
    sol::table Sandbox = LuaSandbox::CreateEnv(Lua, ScriptLayer::Game);
    for (auto& kv : Sandbox)
        Env.set(kv.first, kv.second);

    // da Game whitelist misses da everyday editor surface — Studio's
    // command bar sees everything, ours gets at least da usual globals
    for (const char* Extra : {"workspace", "Enum", "typeof", "Vector2",
                              "UDim", "UDim2", "PhysicalProperties"}) {
        if (sol::object V = Lua[Extra]; V.valid())
            Env[Extra] = V;
    }

    Env["_G"] = Env;
    Env.set_on(Fn);

    KakaScheduler::Get().Spawn(Fn, 0.0, "CommandBar", ScriptLayer::Game);
    return true;
}

void RightAlignedText(const char* Txt) {
    float RW = ImGui::CalcTextSize(Txt).x;
    float X = ImGui::GetWindowWidth() - RW - ImGui::GetStyle().WindowPadding.x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX() + 8.f, X));
    ImGui::TextUnformatted(Txt);
}

// used only when no saved dock ini exists — whatever the user arranged
// last run always wins over this
void BuildDefaultLayout(ImGuiID DockID, ImVec2 Size) {
    ImGui::DockBuilderRemoveNode(DockID);
    // DockSpace-flag variant is the documented way to make the node a
    // real dockspace (see imgui_internal.h's DockBuilder note). Safe
    // here because DockSpace() for this id has already been submitted
    // earlier in the same frame, so the KeepAliveOnly lookup inside
    // DockBuilderAddNode finds the node instead of returning NULL.
    ImGui::DockBuilderAddNode(DockID, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(DockID, Size);

    ImGuiID RightID = 0, CenterID = 0;
    ImGui::DockBuilderSplitNode(DockID, ImGuiDir_Right, 0.28f, &RightID, &CenterID);
    ImGuiID PropsID = 0, ExplorerID = 0;
    ImGui::DockBuilderSplitNode(RightID, ImGuiDir_Down, 0.45f, &PropsID, &ExplorerID);
    ImGuiID OutputID = 0, ViewportID = 0;
    ImGui::DockBuilderSplitNode(CenterID, ImGuiDir_Down, 0.16f, &OutputID, &ViewportID);

    ImGui::DockBuilderDockWindow("Viewport", ViewportID);
    ImGui::DockBuilderDockWindow("Explorer", ExplorerID);
    ImGui::DockBuilderDockWindow("Properties", PropsID);
    ImGui::DockBuilderDockWindow("Output", OutputID);
    ImGui::DockBuilderFinish(DockID);
}

} // namespace

void DrawEditor() {
    auto& A = WorkshopApp::Get();
    const bool Playing = PlaySolo::Get().IsPlaying();

    // --- hotkeys (raw scancodes, same table CameraController reads) ---
    static bool s_prevCtrlS = false, s_prevCtrlO = false, s_prevDel = false;
    static bool s_prevSel = false, s_prevMove = false, s_prevScale = false, s_prevRotate = false;
    static bool s_prevCtrlX = false, s_prevCtrlC = false, s_prevCtrlV = false, s_prevSfV = false;
    static bool s_prevCtrlD = false, s_prevCtrlG = false, s_prevCtrlU = false;
    static bool s_prevF2 = false, s_prevF = false;
    static bool s_prevEsc = false;   // Esc cancels reference picking
    auto& Input = InputService::Get();
    bool Ctrl    = Input.IsKeyDown(224);  // LCtrl
    bool Shift   = Input.IsKeyDown(225);  // LShift
    bool CtrlS   = Ctrl && Input.IsKeyDown(22);   // S
    bool CtrlO   = Ctrl && Input.IsKeyDown(18);   // O
    bool DelDown = Input.IsKeyDown(76);           // Delete
    bool SelDown    = Input.IsKeyDown(30);        // 1
    bool MoveDown   = Input.IsKeyDown(31);        // 2
    bool ScaleDown  = Input.IsKeyDown(32);        // 3
    bool RotateDown = Input.IsKeyDown(33);        // 4
    bool CtrlX  = Ctrl && Input.IsKeyDown(27);    // X — cut
    bool CtrlC  = Ctrl && Input.IsKeyDown(6);     // C — copy
    bool SfV    = Ctrl && Shift && Input.IsKeyDown(25);   // Ctrl+Shift+V — paste into
    bool CtrlV  = Ctrl && !Shift && Input.IsKeyDown(25);  // V — paste
    bool CtrlD  = Ctrl && Input.IsKeyDown(7);     // D — duplicate
    bool CtrlG  = Ctrl && Input.IsKeyDown(10);    // G — group
    bool CtrlU  = Ctrl && Input.IsKeyDown(24);    // U — ungroup
    bool F2Down = Input.IsKeyDown(59);            // F2 — rename
    bool FDown  = Input.IsKeyDown(9);             // F — zoom to
    bool EscDown = Input.IsKeyDown(41);           // Esc — cancels reference picking

    // RMB = camera look, camera owns da keyboard while its down; during a
    // solo session every editor bind goes dead — gameplay owns the keys
    bool BindsOk = !Playing && !ImGui::GetIO().WantTextInput && !Input.IsMouseButtonDown(2);
    if (CtrlS && !s_prevCtrlS && BindsOk) A.SavePlace();
    if (CtrlO && !s_prevCtrlO && BindsOk) A.OpenPlaceDialog();
    if (DelDown && !s_prevDel && BindsOk) A.DeleteSelection();
    if (SelDown && !s_prevSel && BindsOk) A.m_tool = WorkshopTool::Select;
    if (MoveDown && !s_prevMove && BindsOk) A.m_tool = WorkshopTool::Move;
    if (ScaleDown && !s_prevScale && BindsOk) A.m_tool = WorkshopTool::Scale;
    if (RotateDown && !s_prevRotate && BindsOk) A.m_tool = WorkshopTool::Rotate;
    if (CtrlX && !s_prevCtrlX && BindsOk) A.CutSelection();
    if (CtrlC && !s_prevCtrlC && BindsOk) A.CopySelection();
    if (SfV && !s_prevSfV && BindsOk) A.PasteIntoSelection();
    if (CtrlV && !s_prevCtrlV && BindsOk) A.PasteClipboard();
    if (CtrlD && !s_prevCtrlD && BindsOk) A.DuplicateSelection();
    if (CtrlG && !s_prevCtrlG && BindsOk) A.GroupSelection();
    if (CtrlU && !s_prevCtrlU && BindsOk) A.UngroupSelection();
    if (F2Down && !s_prevF2 && BindsOk) A.BeginRename();
    if (FDown && !s_prevF && BindsOk) A.ZoomTo();
    if (EscDown && !s_prevEsc && BindsOk) A.CancelRefPick();
    s_prevCtrlS = CtrlS;
    s_prevCtrlO = CtrlO;
    s_prevDel   = DelDown;
    s_prevSel    = SelDown;
    s_prevMove   = MoveDown;
    s_prevScale  = ScaleDown;
    s_prevRotate = RotateDown;
    s_prevCtrlX = CtrlX;
    s_prevCtrlC = CtrlC;
    s_prevSfV   = SfV;
    s_prevCtrlV = CtrlV;
    s_prevCtrlD = CtrlD;
    s_prevCtrlG = CtrlG;
    s_prevCtrlU = CtrlU;
    s_prevF2    = F2Down;
    s_prevF     = FDown;
    s_prevEsc   = EscDown;

    // --- menubar (hidden while playing — Stop on the toolbar is the way back) ---
    if (!Playing && ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New"))              A.NewPlace();
            if (ImGui::MenuItem("Open...", "Ctrl+O")) A.OpenPlaceDialog();
            ImGui::Separator();
            if (ImGui::MenuItem("Save", "Ctrl+S"))    A.SavePlace();
            if (ImGui::MenuItem("Save As..."))        A.SavePlaceDialog();
            ImGui::Separator();
            if (ImGui::MenuItem("Exit"))              A.ExitApp();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Window")) {
            ImGui::MenuItem("Explorer",  nullptr, &A.m_explorerOpen);
            ImGui::MenuItem("Properties", nullptr, &A.m_propsOpen);
            ImGui::MenuItem("Output",    nullptr, &s_outputOpen);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            ImGui::TextDisabled("SlateX Workshop 0.0.1");
            ImGui::EndMenu();
        }
        std::string Title = A.m_placePath.empty()
            ? std::string("Untitled")
            : std::filesystem::path(A.m_placePath).filename().string();
        RightAlignedText(Title.c_str());
        ImGui::EndMainMenuBar();
    }

    // --- full-window host: opaque now, panels own every pixel; the 3D
    // scene lives exclusively inside the Viewport's FBO texture ---
    ImGuiViewport* VP = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(VP->WorkPos);
    ImGui::SetNextWindowSize(VP->WorkSize);
    ImGui::SetNextWindowViewport(VP->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::Begin("##EditorHost", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);

    // --- toolbar ---
    DrawToolbar();

    // --- dock area (status bar reserved below) ---
    ImGuiID DockID = ImGui::GetID("WorkshopDock");
    ImVec2 DockSize = ImGui::GetContentRegionAvail();
    DockSize.y -= ImGui::GetFrameHeightWithSpacing();
    // a short window shrinks the dock, it never scrolls the host — the
    // ribbon keeps its 92px and whatever no longer fits clips off
    DockSize.y = std::max(DockSize.y, 1.f);

    // DockSpace FIRST — it creates the node on the first frame, which the
    // DockSpace-flag path of DockBuilderAddNode requires to find. Same
    // order the imgui demo's "Default layout" button relies on.
    ImGui::DockSpace(DockID, DockSize, ImGuiDockNodeFlags_None);

    static bool s_layoutChecked = false;
    if (!s_layoutChecked) {
        s_layoutChecked = true;
        const char* Ini = ImGui::GetIO().IniFilename;
        std::error_code Ec;
        bool HasSaved = Ini && std::filesystem::exists(Ini, Ec);
        if (!HasSaved) BuildDefaultLayout(DockID, DockSize);
    }

    // --- Explorer: the real DataModel tree, minus the hidden editor service ---
    // during play these four panels are the whole UI — forced open, flags ignored
    if (Playing || A.m_explorerOpen) {
        ImGui::Begin("Explorer", Playing ? nullptr : &A.m_explorerOpen);
        DrawExplorer();
        ImGui::End();
    }

    // Insert Object class picker — modeless window over the dockspace;
    // Explorer rows (hover '+' and RMB) call RequestInsertPicker to open it
    // picker + rename popup are editor-only — dead during a solo session
    if (!Playing) {
        DrawClassPicker();
        DrawRename();
    }

    // --- Properties: rendered straight off the Reflection descriptors ---
    if (Playing || A.m_propsOpen) {
        ImGui::Begin("Properties", Playing ? nullptr : &A.m_propsOpen);
        DrawProperties();
        ImGui::End();
    }

    // --- Output: Studio-style read-only log + command bar ---
    if (Playing || s_outputOpen) {
        ImGui::Begin("Output", Playing ? nullptr : &s_outputOpen);
        if (ImGui::Button("Clear")) {
            A.m_output.clear();
            A.m_outputDirty = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%d lines", (int)A.m_output.size());

        // vertical split: log on top, command bar below. Da bar starts
        // one line tall and grows for every newline typed, eating da
        // log's space up to a hard 1/3 of da panel — past dat it stops
        // growing and scrolls internally instead
        float TotalH = ImGui::GetContentRegionAvail().y;
        float LineH  = ImGui::GetTextLineHeightWithSpacing();
        float CmdPad = ImGui::GetStyle().FramePadding.y * 2.0f;
        float SepH   = ImGui::GetStyle().ItemSpacing.y * 2.0f + 4.0f;   // spacing+rule+spacing + slack

        static char s_cmdBuf[8192] = {};
        int CmdLines = 1;
        for (const char* P = s_cmdBuf; *P; ++P)
            if (*P == '\n') ++CmdLines;

        float CmdMax = std::max(TotalH / 3.0f, LineH + CmdPad);
        float CmdH   = std::max(std::min(CmdLines * LineH + CmdPad, CmdMax), LineH + CmdPad);
        float OutH   = std::max(TotalH - CmdH - SepH, LineH * 2.0f);

        // flat '\n'-joined view for da textbox, rebuilt only on change
        if (A.m_outputDirty) {
            std::string Joined;
            for (auto& L : A.m_output) { Joined += L; Joined += '\n'; }
            if (!Joined.empty()) Joined.pop_back();   // no trailing blank line
            Joined.reserve(Joined.size() + 1);        // NUL slot for imgui
            A.m_outputText = std::move(Joined);
            A.m_outputDirty = false;
        }

        // autoscroll. Da read-only InputTextMultiline hosts an internal
        // child window keyed by da widget's id — reach it and pin its
        // scroll to da bottom while da user hasnt scrolled away. Scroll/
        // ScrollMax read BEFORE da draw are last frame's consistent pair,
        // so "sitting at da bottom" is an exact check, and any manual
        // up-drag shows up as scroll below what we assigned last frame
        static bool  s_stick      = true;
        static float s_prevScroll = -1.0f;
        ImGuiID OutId = ImGui::GetID("##output_text");
        if (ImGuiWindow* W = ImGui::FindWindowByID(OutId); W && W->WasActive) {
            bool AtBottom = W->ScrollMax.y <= 0.0f ||
                            W->Scroll.y >= W->ScrollMax.y - 2.0f;
            if (AtBottom) s_stick = true;
            else if (s_prevScroll >= 0.0f && W->Scroll.y < s_prevScroll - 1.0f)
                s_stick = false;   // user scrolled up — stop chasing da bottom
            s_prevScroll = W->Scroll.y;
        } else {
            s_prevScroll = -1.0f;
        }

        ImGui::InputTextMultiline("##output_text",
            A.m_outputText.data(), A.m_outputText.capacity(),
            ImVec2(-1.0f, OutH),
            ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_AllowTabInput);
        if (s_stick)
            if (ImGuiWindow* W = ImGui::FindWindowByID(OutId))
                W->Scroll.y = W->ScrollMax.y;   // fresh max from da render dat just finished

        ImGui::Separator();

        // command bar — Enter drops a newline (multiline default),
        // Ctrl+Enter runs. ImGui inserts da newline on Ctrl+Enter too,
        // but da buffer gets wiped on exec so it never shows. Clearing
        // while da widget is active needs ClearActiveID — imgui edits
        // its own internal copy and would otherwise resurrect da old
        // text on top of our emptied buffer; refocus lands next frame
        static bool s_refocus = false;
        if (s_refocus) {
            ImGui::SetKeyboardFocusHere();
            s_refocus = false;
        }
        ImGui::InputTextMultiline("##cmdbar", s_cmdBuf, sizeof(s_cmdBuf), ImVec2(-1.0f, CmdH));
        bool CtrlEnter = ImGui::GetIO().KeyCtrl &&
            (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
        if (CtrlEnter) {
            std::string Code(s_cmdBuf);
            s_cmdBuf[0] = '\0';
            ImGui::ClearActiveID();
            s_refocus = true;
            ExecCommandBar(Code);
        }
        if (s_cmdBuf[0] == '\0') {
            ImVec2 P = ImGui::GetItemRectMin();
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(P.x + ImGui::GetStyle().FramePadding.x,
                       P.y + ImGui::GetStyle().FramePadding.y),
                ImGui::GetColorU32(ImGuiCol_TextDisabled),
                "Command bar - Enter: new line, Ctrl+Enter: run");
        }
        ImGui::End();
    }

    // --- Viewport: a real dockable window. The scene renders into an
    // FBO sized to the window's content area (Renderer::GetViewportFrame)
    // and ImGui::Image displays it. Gizmos draw on the foreground draw
    // list clipped to this image rect (DrawGizmos, end of function). ---
    ImGui::Begin("Viewport", nullptr,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImVec2 VAvail = ImGui::GetContentRegionAvail();
    GLuint Tex = Renderer::Get().GetViewportFrame((int)VAvail.x, (int)VAvail.y);
    if (Tex != 0) {
        // GL renders FBOs bottom-up, ImGui samples top-down — flip V so
        // the scene lands right side up. With this flip, the top-origin
        // projection used by picking/gizmos matches the displayed image.
        ImGui::Image((ImTextureID)(intptr_t)Tex, VAvail, ImVec2(0, 1), ImVec2(1, 0));
        if (ImGui::IsItemHovered()) A.m_viewportHovered = true;
        ImVec2 Mn = ImGui::GetItemRectMin();
        ImVec2 Mx = ImGui::GetItemRectMax();
        A.m_viewportValid = (Mx.x - Mn.x) > 4.f && (Mx.y - Mn.y) > 4.f;
        A.m_viewportMinX = Mn.x;
        A.m_viewportMinY = Mn.y;
        A.m_viewportMaxX = Mx.x;
        A.m_viewportMaxY = Mx.y;

        // chips straight onto the image
        ImDrawList* DL = ImGui::GetWindowDrawList();
        DL->AddText(ImVec2(Mn.x + 10.f, Mx.y - 26.f), IM_COL32(205, 210, 220, 200), "Shaded");
        auto Sel = A.GetSelection();
        if (!Sel.empty()) {
            std::string Txt = "Selected: " + Sel.front()->GetName();
            ImVec2 TS = ImGui::CalcTextSize(Txt.c_str());
            DL->AddText(ImVec2(Mx.x - TS.x - 12.f, Mx.y - 26.f), IM_COL32(205, 210, 220, 200), Txt.c_str());
        }
    } else {
        A.m_viewportValid = false;
        ImGui::TextDisabled("(viewport too small)");
    }
    ImGui::End();

    // --- status bar ---
    ImGui::Separator();
    ImGui::TextUnformatted(A.m_statusText.c_str());
    char Right[160];
    // snap chip mirrors the two toolbar rows (studs + angle, each own toggle)
    char Snap[48];
    if (A.m_snapLinear && A.m_snapAngleOn)
        std::snprintf(Snap, sizeof(Snap), "Snap %.4g stud, %.4g deg", A.m_snapStep, A.m_snapAngle);
    else if (A.m_snapLinear)
        std::snprintf(Snap, sizeof(Snap), "Snap %.4g stud", A.m_snapStep);
    else if (A.m_snapAngleOn)
        std::snprintf(Snap, sizeof(Snap), "Snap %.4g deg", A.m_snapAngle);
    else
        std::snprintf(Snap, sizeof(Snap), "Snap off");
    // camera readout — a dead freecam shows as "no camera" here instantly
    char CamTxt[48];
    auto Ws = DataModel::GetWorkspace();
    auto Cam = Ws ? Ws->GetCamera() : nullptr;
    if (Cam) {
        const char* Type = Cam->GetCameraType() == 0 ? "FreeCam"
                         : Cam->GetCameraType() == 1 ? "Custom" : "Fixed";
        auto P = Cam->GetCFrame().Position;
        std::snprintf(CamTxt, sizeof(CamTxt), "%s %.0f, %.0f, %.0f", Type, P.X, P.Y, P.Z);
    } else {
        std::snprintf(CamTxt, sizeof(CamTxt), "no camera");
    }
    std::snprintf(Right, sizeof(Right), "%d selected | %s | %s | %s",
        (int)A.GetSelection().size(), Snap, CamTxt, Playing ? "Play mode" : "Edit mode");
    RightAlignedText(Right);

    ImGui::End();          // ##EditorHost
    ImGui::PopStyleVar();  // WindowRounding pushed before Begin — must pair

    // gizmos are editor-only — pick/drag would fight gameplay input
    if (!Playing) DrawGizmos();
}
