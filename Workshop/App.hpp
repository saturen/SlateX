/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <vector>
#include "../Engine/FemkaDM/Instance.hpp"
#include "../Engine/FemkaDM/Selection.hpp"
#include "../Engine/FemkaDM/SelectionBox.hpp"
#include "../Engine/FemkaDM/Handles.hpp"

enum class WorkshopScreen { Home, Editor };
enum class WorkshopTool  { Select, Move, Scale, Rotate };

// where a line in da Output panel came from — Studio shows da context on
// every record and so do we: editor/engine output is Workshop, script
// prints in da editor process are Workshop while editing and Client
// during a solo session, and da solo server child's stdout is Server
enum class OutputSource { Workshop, Server, Client };

struct PropertyDescriptor;   // Reflection.hpp — pointer-only here

// WorkshopApp — all editor state that outlives a single frame: current
// screen, open place path, tool/snap flags, output log, and the hidden
// WorkshopStuff service (Selection + adornments) this executable
// creates once at startup. The UI files (Homepage/EditorUI/GizmoDraw)
// read and drive it; Main.cpp only owns the loop.
class WorkshopApp {
public:
    static WorkshopApp& Get();

    void Init();      // after LuaVM::Init — WorkshopStuff + camera + recents
    void Shutdown();

    // (re)creates da Workspace camera when missing — PlaySolo wipes da
    // whole Workspace content, so session prep AND restore both call it
    void EnsureCamera();

    void DrawUI();    // inside an open ImGui frame, before the scene renders

    // --- place actions (menus, homepage buttons, recents, hotkeys) ---
    void NewPlace();
    void OpenPlaceDialog();
    void OpenPlace(const std::string& Path);
    void SavePlace();          // falls back to SavePlaceDialog when untitled
    void SavePlaceDialog();
    void ExitApp() { m_exitRequested = true; }
    bool ExitRequested() const { return m_exitRequested; }

    // --- selection surface (Explorer + viewport picking + hotkeys) ---
    void Select(InstanceRef Inst);              // empty ref clears
    const std::vector<InstanceRef>& GetSelection() const;
    bool IsSelected(const InstanceRef& Inst) const;
    void DeleteSelection();
    void InsertPart(InstanceRef Parent = nullptr);
    void InsertClass(const std::string& Cls, InstanceRef Parent = nullptr);
    void GroupAsModel(InstanceRef Inst);
    void SaveModelFile(InstanceRef Root);
    void RequestInsertPicker(InstanceRef Parent = nullptr);

    // --- Studio-style clipboard + selection extras ---
    void GroupSelection();
    void CopySelection();
    void CutSelection();
    void PasteClipboard(InstanceRef Parent = nullptr);   // Workspace default
    void PasteIntoSelection();
    void DuplicateSelection();
    void UngroupSelection();
    void SelectChildren(InstanceRef Inst);
    void ToggleSelection(InstanceRef Inst);              // ctrl-click in Explorer
    void SetSelectionMulti(const std::vector<InstanceRef>& Sel);
    void ZoomTo();                                       // F: jump the camera to the selection
    void BeginRename();                                  // F2: opens the rename popup
    void ToggleAnchorSelection();

    // --- reference-pick session (Properties object fields, Studio flow):
    // click the field, then click a row in the Explorer or a part in the
    // viewport; Esc cancels. The descriptor is the property being aimed
    void BeginRefPick(InstanceRef Owner, const PropertyDescriptor* Prop);
    void AssignRefPick(InstanceRef Target);              // nullptr clears the field
    void CancelRefPick();
    // mints editor NetIds on demand — ref fields read/write NetId blobs
    void EnsureRefNetId(InstanceRef Inst);
    uint32_t m_nextRefNetId = 1;
    bool m_refPickActive = false;
    InstanceRef m_refPickOwner;                          // instance whose field is aimed
    const PropertyDescriptor* m_refPickProp = nullptr;   // which property

    void MarkDirty() { m_dirty = true; }
    void Log(const std::string& Line);   // Workshop-source shorthand
    // full form — preformats "[hh:mm:ss] Output - <source> [(line N)] <text>"
    // into m_output, Studio-style one-record-per-line
    void LogFrom(OutputSource Src, const std::string& Text) { LogFrom(Src, "", Text); }
    void LogFrom(OutputSource Src, const std::string& Where, const std::string& Text);

    // --- per-frame state, reset/written by the UI each frame ---
    WorkshopScreen m_screen = WorkshopScreen::Home;
    WorkshopTool   m_tool   = WorkshopTool::Move;
    bool           m_snapLinear  = true;   // move/scale snapping (toolbar row 1)
    bool           m_snapAngleOn = true;   // rotate snapping (toolbar row 2)
    float          m_snapStep  = 1.0f;
    float          m_snapAngle = 90.0f;
    bool           m_settingsOpen = false;

    // Insert Object class picker (modeless window drawn by ClassPicker.cpp)
    bool        m_pickerOpen   = false;
    InstanceRef m_pickerParent;         // parent the picker inserts into

    // rename popup (DrawRename in Explorer.cpp)
    bool        m_renameOpen   = false;
    InstanceRef m_renameTarget;

    // clipboard holds DETACHED deep clones — Instance::Clone copies the
    // whole reflection property chain and every archivable child, the
    // parent stays null, so a snapshot pastes back exactly as it was
    // copied. Paste re-clones from it, meaning every paste is a fresh
    // subtree and the clipboard survives even when the pasted copies
    // get deleted
    std::vector<InstanceRef> m_clipboard;

    // dock window toggles — the Window menu and the topbar's right
    // cluster flip the same flags
    bool m_explorerOpen = true;
    bool m_propsOpen    = true;

    // viewport dock-window rect in screen px — gizmo input + clipping
    bool  m_viewportHovered = false;
    bool  m_viewportValid   = false;
    float m_viewportMinX = 0, m_viewportMinY = 0;
    float m_viewportMaxX = 0, m_viewportMaxY = 0;

    std::string m_placePath;                    // empty == Untitled
    bool m_dirty = false;
    std::string m_statusText = "Ready";

    // Output panel. m_output holds preformatted records, oldest first;
    // m_outputText is da flat '\n'-joined view da read-only textbox
    // renders (rebuilt only when m_outputDirty fires — a growing buffer
    // rebuilt every frame would be wasted work)
    std::vector<std::string> m_output;
    std::string m_outputText;
    bool m_outputDirty = true;

    // editor runtime instances — children of the hidden WorkshopStuff
    std::shared_ptr<Selection>    m_selection;
    std::shared_ptr<SelectionBox> m_selBox;
    std::shared_ptr<Handles>      m_handles;

private:
    WorkshopApp() = default;
    void ClearUserContent();
    void SyncGizmoAdornees();
    void SaveTo(const std::string& Path);
    bool m_exitRequested = false;
};

// implemented in Homepage.cpp / EditorUI.cpp / GizmoDraw.cpp
void DrawHomepage();
void DrawEditor();
void DrawGizmos();   // selection box + move handles + viewport pick/drag input
