/*
    SlateX - 2026
*/
#include "App.hpp"
#include "Recents.hpp"
#include "Dialogs.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Engine/FemkaDM/BasePart.hpp"
#include "../Engine/FemkaDM/Model.hpp"
#include "../Engine/FemkaDM/PVInstance.hpp"
#include "../Engine/Math/CFrame.hpp"
#include "../Engine/Reflection/Reflection.hpp"
#include "../Engine/Serialization/PlaceXml.hpp"
#include "../Engine/Serialization/PlaceBinary.hpp"
#include "../Engine/Serialization/ModelXml.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

WorkshopApp& WorkshopApp::Get() {
    static WorkshopApp App;
    return App;
}

static std::string LowerExt(const std::string& Path) {
    std::string Ext = std::filesystem::path(Path).extension().string();
    for (auto& C : Ext) C = (char)std::tolower((unsigned char)C);
    return Ext;
}

static std::string Timestamp() {
    auto Now = std::chrono::system_clock::now();
    std::time_t T = std::chrono::system_clock::to_time_t(Now);
    std::tm Local{};
#ifdef _WIN32
    localtime_s(&Local, &T);
#else
    localtime_r(&T, &Local);
#endif
    char Buf[16];
    std::snprintf(Buf, sizeof(Buf), "%02d:%02d:%02d", Local.tm_hour, Local.tm_min, Local.tm_sec);
    return Buf;
}

static const char* OutputSourceName(OutputSource Src) {
    switch (Src) {
    case OutputSource::Server: return "Server";
    case OutputSource::Client: return "Client";
    default:                   return "Workshop";
    }
}

void WorkshopApp::Log(const std::string& Line) {
    LogFrom(OutputSource::Workshop, "", Line);
}

// Studio-style record: "[hh:mm:ss] Output - Server/Client/Workshop
// [(line N)] text". Where carries da caller position for script prints
// ("line N" from LuaVM, empty for plain editor messages). Kept
// preformatted — da Output textbox just joins dem with '\n'
void WorkshopApp::LogFrom(OutputSource Src, const std::string& Where, const std::string& Text) {
    std::string Line = "[" + Timestamp() + "] Output - " + OutputSourceName(Src);
    if (!Where.empty()) Line += " (" + Where + ")";
    Line += " " + Text;
    m_output.push_back(std::move(Line));
    if (m_output.size() > 500) m_output.erase(m_output.begin());
    m_outputDirty = true;
}

void WorkshopApp::Init() {
    Recents::Load();

    auto Root = DataModel::Get();
    auto Stuff = Root->FindFirstChild("WorkshopStuff");
    if (!Stuff) {
        Stuff = std::make_shared<Instance>("WorkshopStuff");
        Stuff->SetName("WorkshopStuff");
        Stuff->SetParent(Root);
    }

    // editor runtime classes, live as real DataModel instances under the
    // hidden WorkshopStuff service — Explorer hides it, the place savers
    // never touch it (they only serialize the 5 top-level services)
    auto EnsureChild = [&](const std::string& Class) -> InstanceRef {
        auto Existing = Stuff->FindFirstChildOfClass(Class);
        if (Existing) return Existing;
        // direct construction, not ClassRegistry::Create — the adornment
        // classes are going non-creatable (editor internals; Roblox keeps
        // Selection out of Instance.new too), so no factory to lean on
        InstanceRef Made;
        if      (Class == "Selection")    Made = std::make_shared<Selection>();
        else if (Class == "SelectionBox") Made = std::make_shared<SelectionBox>();
        else if (Class == "Handles")      Made = std::make_shared<Handles>();
        else                              Made = ClassRegistry::Get().Create(Class);
        if (!Made) Made = std::make_shared<Instance>(Class);
        Made->SetName(Class);
        Made->SetParent(Stuff);
        return Made;
    };
    m_selection = std::dynamic_pointer_cast<Selection>(EnsureChild("Selection"));
    m_selBox    = std::dynamic_pointer_cast<SelectionBox>(EnsureChild("SelectionBox"));
    m_handles   = std::dynamic_pointer_cast<Handles>(EnsureChild("Handles"));

    EnsureCamera();
    Log("Workshop initialized");
}

void WorkshopApp::Shutdown() {
    // nothing to tear down beyond what SDLWindow/Renderer already do —
    // the WorkshopStuff subtree dies with the DataModel process static
}

void WorkshopApp::DrawUI() {
    m_viewportHovered = false;
    m_viewportValid   = false;
    if (m_screen == WorkshopScreen::Home) DrawHomepage();
    else                                  DrawEditor();
}

void WorkshopApp::EnsureCamera() {
    auto Ws = DataModel::GetWorkspace();
    if (!Ws) return;

    // a DESTROYED camera still counts as "got one" on a naive non-null
    // check — shared_ptr outlives Destroy(), and Destroy() never nulls
    // Workspace.CurrentCamera back. Dat exact hole made every wipe
    // (NewPlace/OpenPlace, solo session prep AND restore) leave
    // CurrentCamera pointing at a corpse: no live Camera in da tree,
    // EnsureCamera silently skipping recreation forever, and every
    // script reading Workspace.CurrentCamera mutating a dead instance.
    // Destroyed == missing here. Da old pose carries over so da
    // replacement starts where da editor was actually looking, not at
    // da default spawn corner
    CFrame Pose = CFrame::FromYawPitch(0.7854f, -0.5236f, Vector3(24, 20, 24));
    if (auto Old = Ws->GetCamera()) {
        if (!Old->IsDestroyed()) return;
        Pose = Old->GetCFrame();
    }

    auto Cam = std::make_shared<Camera>();
    Cam->SetName("Camera");
    Cam->SetParent(Ws);
    Ws->SetCurrentCamera(Cam);
    // the editor camera IS the engine FreeCam — driven by the existing
    // Rendering/CameraController exactly like the client drives it
    Cam->SetCameraType(0);
    Cam->SetCFrame(Pose);
}

void WorkshopApp::ClearUserContent() {
    m_clipboard.clear();   // a copied part must not survive into a new place
    auto Root = DataModel::Get();

    // CurrentCamera is a raw InstanceRef — Destroy() dont null it back,
    // so wiping Workspace children wifout clearing da ref first leaves
    // CurrentCamera on a corpse and EnsureCamera (called right after by
    // NewPlace/OpenPlace) sees "got one" and never recreates
    if (auto Ws = DataModel::GetWorkspace())
        Ws->SetCurrentCamera(nullptr);

    for (const char* Name : {"Workspace", "ReplicatedStorage",
                             "ServerScriptService", "ServerStorage", "Lighting"}) {
        auto Svc = Root->FindFirstChild(Name);
        if (!Svc) continue;
        for (auto& Child : Svc->GetChildren()) Child->Destroy();
    }
}

void WorkshopApp::NewPlace() {
    ClearUserContent();
    EnsureCamera();
    m_placePath.clear();
    m_dirty = false;
    Select(nullptr);
    m_screen = WorkshopScreen::Editor;
    Log("New place created");
    m_statusText = "Ready";
}

void WorkshopApp::OpenPlace(const std::string& Path) {
    if (Path.empty()) return;

    ClearUserContent();
    std::string Ext = LowerExt(Path);
    bool Ok = (Ext == ".slpx") ? PlaceBinary::Load(Path) : PlaceXml::Load(Path);
    EnsureCamera();  // saved places carry their own camera; this only backfills

    if (!Ok) {
        Log("Failed to open " + Path);
        m_statusText = "Open failed";
        return;
    }
    m_placePath = Path;
    m_dirty = false;
    Select(nullptr);
    Recents::Add(Path);
    m_screen = WorkshopScreen::Editor;

    if (auto Root = DataModel::Get())
        for (auto& D : Root->GetDescendants()) EnsureRefNetId(D);   // loaded tree needs ids for ref fields

    auto Ws = DataModel::GetWorkspace();
    size_t N = Ws ? Ws->GetDescendants().size() : 0;
    std::filesystem::path P(Path);
    Log("Opened scene: " + P.stem().string() + " (" + std::to_string(N) + " objects)");
    m_statusText = "Opened " + P.filename().string();
}

void WorkshopApp::OpenPlaceDialog() {
    std::string Path = WorkshopOpenDialog(
        "SlateX places (*.slpxlx;*.slpx)\0*.slpxlx;*.slpx\0All files (*.*)\0*.*\0");
    if (!Path.empty()) OpenPlace(Path);
}

void WorkshopApp::SaveTo(const std::string& Path) {
    bool Ok = (LowerExt(Path) == ".slpx") ? PlaceBinary::Save(Path) : PlaceXml::Save(Path);
    if (!Ok) {
        Log("Save failed: " + Path);
        m_statusText = "Save failed";
        return;
    }
    m_placePath = Path;
    m_dirty = false;
    Recents::Add(Path);
    Log("Project saved locally: " + Path);
    m_statusText = "Saved " + std::filesystem::path(Path).filename().string();
}

void WorkshopApp::SavePlace() {
    if (m_placePath.empty()) { SavePlaceDialog(); return; }
    SaveTo(m_placePath);
}

void WorkshopApp::SavePlaceDialog() {
    std::string Path = WorkshopSaveDialog(
        "SlateX XML place (*.slpxlx)\0*.slpxlx\0SlateX binary place (*.slpx)\0*.slpx\0",
        "slpxlx");
    if (!Path.empty()) SaveTo(Path);
}

void WorkshopApp::Select(InstanceRef Inst) {
    if (Inst && Inst->IsDestroyed()) Inst = nullptr;
    std::vector<InstanceRef> Sel;
    if (Inst) Sel.push_back(Inst);
    m_selection->SetSelection(std::move(Sel));
    SyncGizmoAdornees();
}

const std::vector<InstanceRef>& WorkshopApp::GetSelection() const {
    static const std::vector<InstanceRef> Empty;
    return m_selection ? m_selection->GetSelection() : Empty;
}

bool WorkshopApp::IsSelected(const InstanceRef& Inst) const {
    for (auto& S : GetSelection())
        if (S == Inst) return true;
    return false;
}

void WorkshopApp::SyncGizmoAdornees() {
    InstanceRef Primary =
        (m_selection && !m_selection->GetSelection().empty())
            ? m_selection->GetSelection().front() : nullptr;
    if (m_selBox)  m_selBox->SetAdornee(Primary);
    if (m_handles) m_handles->SetAdornee(Primary);
}

void WorkshopApp::DeleteSelection() {
    auto Sel = m_selection->GetSelection();  // copy — Destroy mutates parents, not this list
    size_t N = Sel.size();
    for (auto& S : Sel)
        if (S) S->Destroy();
    m_selection->SetSelection({});
    SyncGizmoAdornees();
    if (N) {
        MarkDirty();
        Log("Deleted " + std::to_string(N) + " object(s)");
        m_statusText = "Deleted " + std::to_string(N) + " object(s)";
    }
}

void WorkshopApp::InsertPart(InstanceRef Parent) {
    auto NewPart = ClassRegistry::Get().Create("Part");
    auto Part = std::dynamic_pointer_cast<BasePart>(NewPart);
    if (!Part) { Log("Insert failed: Part factory not registered"); return; }

    if (!Parent) Parent = DataModel::GetWorkspace();
    if (!Parent) { Log("Insert failed: no Workspace"); return; }

    Part->SetName("Part");
    Part->SetSize(Vector3(4, 1, 2));

    // drop it in front of wherever the editor camera is looking
    auto Ws = DataModel::GetWorkspace();
    if (auto Cam = Ws ? Ws->GetCamera() : nullptr) {
        CFrame Cf = Cam->GetCFrame();
        Vector3 Pos = Cf.Position + Cf.LookVector() * 15.f;
        if (m_snapLinear)
            Pos = Vector3(std::floor(Pos.X + 0.5f), std::floor(Pos.Y + 0.5f), std::floor(Pos.Z + 0.5f));
        Part->SetPosition(Pos);
    }

    Part->SetParent(Parent);
    Select(NewPart);
    MarkDirty();
    Log("Inserted Part into " + Parent->GetName());
    m_statusText = "Inserted Part";
}

void WorkshopApp::InsertClass(const std::string& Cls, InstanceRef Parent) {
    auto NewInst = ClassRegistry::Get().Create(Cls);
    if (!NewInst) { Log("Insert failed: no factory for " + Cls); return; }

    if (!Parent || Parent->IsDestroyed()) Parent = DataModel::GetWorkspace();
    if (!Parent) { Log("Insert failed: no Workspace"); return; }

    NewInst->SetName(Cls);
    NewInst->SetParent(Parent);
    Select(NewInst);
    MarkDirty();
    Log("Inserted " + Cls + " into " + Parent->GetName());
    m_statusText = "Inserted " + Cls;
}

void WorkshopApp::RequestInsertPicker(InstanceRef Parent) {
    if (!Parent || Parent->IsDestroyed()) Parent = DataModel::GetWorkspace();
    if (!Parent) { Log("Insert Object: no parent (no Workspace)"); return; }
    m_pickerParent = Parent;
    m_pickerOpen = true;
    m_statusText = "Insert Object";
}

void WorkshopApp::GroupAsModel(InstanceRef Inst) {
    // right-clicked node inside the selection -> group the whole selection,
    // otherwise just that node (Studio behaves the same way)
    std::vector<InstanceRef> Targets;
    if (Inst && IsSelected(Inst)) Targets = GetSelection();
    else if (Inst) Targets.push_back(Inst);

    for (size_t I = 0; I < Targets.size(); ) {
        if (!Targets[I] || Targets[I]->IsDestroyed()) Targets.erase(Targets.begin() + I);
        else ++I;
    }
    if (Targets.empty()) { Log("Group: nothing to group"); return; }

    // Studio groups one parent level at a time — all items must share it
    InstanceRef Parent = Targets.front()->GetParent();
    for (auto& T : Targets)
        if (T->GetParent() != Parent) { Log("Group failed: items have different parents"); return; }
    if (!Parent) { Log("Group failed: unparented items"); return; }

    auto NewModel = ClassRegistry::Get().Create("Model");
    if (!NewModel) { Log("Group failed: Model factory not registered"); return; }
    NewModel->SetName("Model");
    NewModel->SetParent(Parent);
    for (auto& T : Targets)
        T->SetParent(NewModel);   // detaches from the old parent, attaches under the Model

    Select(NewModel);
    MarkDirty();
    Log("Grouped " + std::to_string(Targets.size()) + " object(s) as Model");
    m_statusText = "Grouped as Model";
}

void WorkshopApp::SaveModelFile(InstanceRef Root) {
    if (!Root || Root->IsDestroyed()) { Log("Save to Model File: nothing to save"); return; }
    std::string Path = WorkshopSaveDialog(
        "SlateX model (*.slpmlx)\0*.slpmlx\0All files (*.*)\0*.*\0",
        "slpmlx");
    if (Path.empty()) return;
    if (ModelXml::Save(Root, Path)) {
        Log("Saved model file " + Path);
        m_statusText = "Saved model";
    } else {
        Log("Save failed: could not write " + Path);
    }
}

// direct children of the DataModel are the services — copying/duping/
// renaming those would break the process, so every clipboard op gates on it
static bool IsRootService(const InstanceRef& Inst) {
    if (!Inst) return false;
    auto Parent = Inst->GetParent();
    return Parent && Parent == DataModel::Get();
}

// --- Studio-style clipboard (batch 4) ---
// deep clones with the parent left null: Instance::Clone copies the whole
// reflection property chain plus every archivable child recursively, so a
// detached snapshot is a complete copy of the subtree

void WorkshopApp::SetSelectionMulti(const std::vector<InstanceRef>& Sel) {
    if (m_selection) m_selection->SetSelection(Sel);
    SyncGizmoAdornees();
}

void WorkshopApp::ToggleSelection(InstanceRef Inst) {
    if (!Inst || Inst->IsDestroyed()) return;
    auto Sel = GetSelection();
    std::vector<InstanceRef> Out;
    bool Had = false;
    for (auto& S : Sel) {
        if (S == Inst) { Had = true; continue; }   // toggle off
        if (S) Out.push_back(S);
    }
    if (!Had) Out.push_back(Inst);
    SetSelectionMulti(Out);
}

void WorkshopApp::SelectChildren(InstanceRef Inst) {
    if (!Inst || Inst->IsDestroyed()) { Log("Select Children: nothing selected"); return; }
    auto Kids = Inst->GetChildren();
    if (Kids.empty()) { Log("Select Children: " + Inst->GetName() + " has no children"); return; }
    SetSelectionMulti(Kids);
    m_statusText = "Selected " + std::to_string(Kids.size()) + " child(ren)";
}

void WorkshopApp::CopySelection() {
    auto Sel = GetSelection();
    std::vector<InstanceRef> Snap;
    for (auto& S : Sel)
        if (S && !S->IsDestroyed())
            if (auto C = S->Clone()) Snap.push_back(C);
    m_clipboard = std::move(Snap);
    m_statusText = m_clipboard.empty()
        ? "Nothing to copy"
        : "Copied " + std::to_string(m_clipboard.size()) + " object(s)";
    Log(m_statusText);
}

void WorkshopApp::CutSelection() {
    CopySelection();
    if (m_clipboard.empty()) return;
    DeleteSelection();
    m_statusText = "Cut " + std::to_string(m_clipboard.size()) + " object(s)";
}

void WorkshopApp::PasteClipboard(InstanceRef Parent) {
    if (m_clipboard.empty()) { Log("Paste: clipboard is empty"); return; }
    if (!Parent || Parent->IsDestroyed()) Parent = DataModel::GetWorkspace();
    if (!Parent) { Log("Paste failed: no Workspace"); return; }

    std::vector<InstanceRef> NewSel;
    for (auto& Snap : m_clipboard) {
        if (!Snap || Snap->IsDestroyed()) continue;
        auto Fresh = Snap->Clone();   // re-clone: every paste is a fresh subtree
        if (!Fresh) continue;
        Fresh->SetParent(Parent);
        NewSel.push_back(Fresh);
    }
    if (NewSel.empty()) { Log("Paste failed: snapshots could not be cloned"); return; }
    SetSelectionMulti(NewSel);
    MarkDirty();
    Log("Pasted " + std::to_string(NewSel.size()) + " object(s) into " + Parent->GetName());
    m_statusText = "Pasted into " + Parent->GetName();
}

void WorkshopApp::PasteIntoSelection() {
    auto Sel = GetSelection();
    InstanceRef Target = (!Sel.empty() && Sel.front() && !Sel.front()->IsDestroyed()) ? Sel.front() : nullptr;
    if (!Target) { Log("Paste Into needs a selected instance"); return; }
    PasteClipboard(Target);
}

void WorkshopApp::DuplicateSelection() {
    auto Sel = GetSelection();
    std::vector<InstanceRef> NewSel;
    for (auto& S : Sel) {
        if (!S || S->IsDestroyed()) continue;
        if (IsRootService(S)) continue;   // never duplicate the services themselves
        auto Parent = S->GetParent();
        auto Copy = S->Clone();
        if (!Copy) continue;
        if (Parent) Copy->SetParent(Parent);
        NewSel.push_back(Copy);
    }
    if (NewSel.empty()) { Log("Duplicate: nothing to duplicate"); return; }
    SetSelectionMulti(NewSel);
    MarkDirty();
    Log("Duplicated " + std::to_string(NewSel.size()) + " object(s)");
    m_statusText = "Duplicated selection";
}

void WorkshopApp::GroupSelection() {
    auto Sel = GetSelection();
    if (Sel.empty()) { Log("Group: nothing selected"); return; }
    GroupAsModel(Sel.front());   // groups the whole selection when the node is part of it
}

void WorkshopApp::UngroupSelection() {
    auto Sel = GetSelection();
    std::vector<InstanceRef> Freed;
    for (auto& S : Sel) {
        auto M = S ? std::dynamic_pointer_cast<Model>(S) : nullptr;
        if (!M || M->IsDestroyed() || IsRootService(M)) continue;
        auto Parent = M->GetParent();
        auto Kids = M->GetChildren();   // capture before destroy
        for (auto& K : Kids)
            if (K && !K->IsDestroyed()) { K->SetParent(Parent); Freed.push_back(K); }
        M->Destroy();
    }
    if (Freed.empty()) { Log("Ungroup: no Models in selection"); return; }
    SetSelectionMulti(Freed);
    MarkDirty();
    Log("Ungrouped " + std::to_string(Freed.size()) + " object(s)");
    m_statusText = "Ungrouped";
}

void WorkshopApp::BeginRename() {
    auto Sel = GetSelection();
    if (Sel.empty() || !Sel.front() || Sel.front()->IsDestroyed()) { Log("Rename: nothing selected"); return; }
    if (IsRootService(Sel.front())) { Log("Rename: services keep their names"); return; }
    m_renameTarget = Sel.front();
    m_renameOpen = true;
}

void WorkshopApp::ToggleAnchorSelection() {
    auto Sel = GetSelection();
    bool NewVal = false;
    bool Have = false;
    for (auto& S : Sel) {
        auto Part = std::dynamic_pointer_cast<BasePart>(S);
        if (!Part || Part->IsDestroyed()) continue;
        NewVal = !Part->GetAnchored();   // the first part decides the target state
        Have = true;
        break;
    }
    if (!Have) { Log("Anchor: select Parts first"); return; }
    int N = 0;
    for (auto& S : Sel) {
        auto Part = std::dynamic_pointer_cast<BasePart>(S);
        if (!Part || Part->IsDestroyed()) continue;
        Part->SetAnchored(NewVal);
        ++N;
    }
    MarkDirty();
    Log(std::string(NewVal ? "Anchored " : "Unanchored ") + std::to_string(N) + " part(s)");
    m_statusText = NewVal ? "Anchored" : "Unanchored";
}

// --- reference-pick session --------------------------------------------------
// the blob written here follows PropTraits<InstanceRef>::Serialize: a 4-byte
// little-endian NetId, 0 = nil (Reflection/PropTraits.hpp). Going through the
// property's own deserialize keeps this identical to every other widget
void WorkshopApp::BeginRefPick(InstanceRef Owner, const PropertyDescriptor* Prop) {
    if (!Owner || Owner->IsDestroyed() || !Prop) return;
    m_refPickOwner  = Owner;
    m_refPickProp   = Prop;
    m_refPickActive = true;
    m_statusText = "Picking reference - click in Explorer or viewport, Esc cancels";
    Log("Reference pick started");
}

void WorkshopApp::EnsureRefNetId(InstanceRef Inst) {
    if (!Inst || Inst->IsDestroyed() || Inst->GetNetId() != 0) return;
    Inst->SetNetId(m_nextRefNetId++);
}

void WorkshopApp::AssignRefPick(InstanceRef Target) {
    if (!m_refPickActive) return;
    auto Owner = m_refPickOwner;
    const PropertyDescriptor* Prop = m_refPickProp;
    CancelRefPick();
    if (!Owner || Owner->IsDestroyed() || !Prop) return;
    if (Target && Target->IsDestroyed()) return;

    EnsureRefNetId(Target);   // blob is a NetId — first pick mints da target one
    uint32_t NetId = Target ? Target->GetNetId() : 0;
    std::string Blob(sizeof(uint32_t), '\0');
    std::memcpy(Blob.data(), &NetId, sizeof(uint32_t));
    Prop->deserialize(Owner.get(), Blob);
    MarkDirty();
    Log(std::string("Assigned ") + (Target ? Target->GetName() : std::string("nil")));
    m_statusText = "Reference assigned";
}

void WorkshopApp::CancelRefPick() {
    m_refPickActive = false;
    m_refPickOwner  = nullptr;
    m_refPickProp   = nullptr;
}

void WorkshopApp::ZoomTo() {
    auto Sel = GetSelection();
    auto PV = (!Sel.empty() && Sel.front() && !Sel.front()->IsDestroyed())
        ? std::dynamic_pointer_cast<PVInstance>(Sel.front()) : nullptr;
    if (!PV) { Log("Zoom To: select a Part or Model first"); return; }
    auto Ws = DataModel::GetWorkspace();
    auto Cam = Ws ? Ws->GetCamera() : nullptr;
    if (!Cam) { Log("Zoom To: no camera"); return; }

    CFrame Cf = Cam->GetCFrame();
    Vector3 Focus = PV->GetPivot().Position;
    Vector3 Away = Cf.Position - Focus;
    float Dist = Away.Magnitude();
    if (Dist < 1e-3f) Away = Vector3(0, 0, -1);   // parked exactly on it — pull back along -Z
    float Want = std::clamp(Dist, 8.f, 30.f);      // keep the approach distance, in a sane band
    Cam->SetCFrame(CFrame(Focus + Away.Normalized() * Want, Cf.R));
}
