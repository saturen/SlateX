/*
    SlateX - 2026
*/
#include "PlaySolo.hpp"
#include "App.hpp"
#include "../Runtime/Engine.hpp"
#include "../Runtime/LuaVM.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/BaseScript.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Engine/FemkaDM/Player.hpp"
#include "../Engine/Physics/PhysicsService.hpp"
#include "../Engine/Scripting/KakaScheduler.hpp"
#include "../Engine/Serialization/PlaceBinary.hpp"
#include "../Engine/JoinScript/JoinScriptLoader.hpp"
#include "../Network/Shared/Players.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <windows.h>

PlaySolo& PlaySolo::Get() {
    static PlaySolo P;
    return P;
}

// da solo server child — trimmed engine build, ships NEXT TO da Workshop
// exe (Workshop's POST_BUILD copies it dere); dev fallback digs in da
// build tree while da tree layout stays multi-dir
static std::string FindServerExe() {
    char ExePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, ExePath, MAX_PATH);
    std::filesystem::path Dir = std::filesystem::path(ExePath).parent_path();
    const char* Candidates[] = {
        "SXServer.exe",
        "../SXServer/Debug/SXServer.exe",
        "../../SXServer/Debug/SXServer.exe",
        "../SXServer/Release/SXServer.exe",
        "../../SXServer/Release/SXServer.exe",
    };
    for (auto* C : Candidates) {
        std::filesystem::path P = Dir / C;
        std::error_code Ec;
        if (std::filesystem::exists(P, Ec)) return P.string();
    }
    return "";
}

// Workshop ships standalone — its own Content carries da solo templates
// and da rig. The server child needs none of dem: it just gets handed paths
static std::string FindWorkshopContent() {
    char ExePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, ExePath, MAX_PATH);
    std::filesystem::path Dir = std::filesystem::path(ExePath).parent_path() / "Content";
    std::error_code Ec;
    if (std::filesystem::exists(Dir, Ec)) return Dir.string();
    return "";
}

static std::string ReplaceAll(std::string S, const std::string& From, const std::string& To) {
    size_t Pos = 0;
    while ((Pos = S.find(From, Pos)) != std::string::npos) {
        S.replace(Pos, From.size(), To);
        Pos += To.size();
    }
    return S;
}

static bool ReadFileText(const std::string& Path, std::string& Out) {
    std::ifstream In(Path, std::ios::binary);
    if (!In) return false;
    Out.assign((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
    return true;
}

// ================== da one-DM cleanup crew ==================

// every descendant of da root drops its NetId — editor ref ids AND
// server-minted ones. Da global registry ends up EMPTY, so a session's
// snapshot (server child mints ids from 1 too) can't "match" anyting
// dat's still sitting in da tree and yank it somewhere — dat was da
// two-Workspaces mess back when da editor DM got stashed wif ids intact.
// Gotta run BEFORE nuking content: Destroy() dont unregister ids, and
// GetDescendants only sees live tree members
static void StripNetIdsUnderRoot() {
    auto Root = DataModel::Get();
    if (!Root) return;
    for (auto& D : Root->GetDescendants())
        D->SetNetId(0);
}

// session/editor content goes UNDER DA ROOT: full nuke on every service
// dat ever holds content, EXCEPT CoreGui — its "Main" ScreenGui is
// auto-created once per process by da CoreGuiService ctor hook and a
// destroyed one never comes back (m_main guard). So dere only children
// carrying a session NetId die. Editor-made stuff always sits at NetId 0
// — ids get stripped before a session and re-minted only after restore
static void NukeContentUnderRoot() {
    auto Root = DataModel::Get();
    if (!Root) return;

    // camera ref FIRST: ClearAllChildren below destroys da Camera, and
    // Destroy() never nulls Workspace.CurrentCamera back — a zombie ref
    // would make EnsureCamera() (session prep AND Stop restore) believe
    // a camera still exists and silently skip creating a live one,
    // leaving da whole session (and da join script's very first line)
    // staring at a dead instance
    if (auto Ws = DataModel::GetWorkspace())
        Ws->SetCurrentCamera(nullptr);

    for (const char* Name : {"Workspace", "ReplicatedStorage",
                             "ServerScriptService", "ServerStorage",
                             "Lighting", "Players", "StarterGui"}) {
        auto Svc = Root->FindFirstChild(Name);
        if (Svc) Svc->ClearAllChildren();
    }

    if (auto Gui = Root->FindFirstChild("CoreGui"))
        for (auto& Child : Gui->GetChildren())
            if (Child->GetNetId() != 0) Child->Destroy();
}

// LocalPlayer lives on da Players service and mirrors into Player's
// static — point bof back at nil or da editor session keeps seeing a
// zombie Player after da tree got nuked
static void ClearLocalPlayer() {
    if (auto PlayersSvc = std::dynamic_pointer_cast<Players>(DataModel::Get()->FindFirstChild("Players")))
        PlayersSvc->SetLocalPlayer(nullptr);
    else
        Player::SetLocalPlayerMirror(nullptr);
}

// panels hold InstanceRefs too — selection, ref-pick session, rename
// target, insert-picker parent. A cleaned tree makes all of dem zombies
static void ClearEditorUiRefs() {
    auto& App = WorkshopApp::Get();
    App.Select(nullptr);
    App.CancelRefPick();
    App.m_renameTarget = nullptr;
    App.m_pickerParent = nullptr;
}

static void DeleteTempFiles(const std::string& TempDir) {
    if (TempDir.empty()) return;
    DeleteFileA((TempDir + "place.slpx").c_str());
    DeleteFileA((TempDir + "solo_host.lua").c_str());
    RemoveDirectoryA(TempDir.c_str());
}

// ============================================================

bool PlaySolo::Start() {
    if (m_playing) return true;
    auto& App = WorkshopApp::Get();

    char TempRoot[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, TempRoot);
    m_tempDir = std::string(TempRoot) + "SlateXSolo\\";
    CreateDirectoryA(m_tempDir.c_str(), nullptr);

    std::string PlacePath = m_tempDir + "place.slpx";
    if (!PlaceBinary::Save(PlacePath)) {
        App.Log("Solo: failed to serialize da place for da server");
        DeleteTempFiles(m_tempDir);
        m_tempDir.clear();
        return false;
    }
    // dat same file is also da editor's way back — PrepForSession wipes
    // da tree right after dis, Stop reloads from here. No stash, no
    // second DM — da file IS da backup

    std::string PlaceLua = std::filesystem::path(PlacePath).generic_string();

    // host/join scripts + da rig live in da WORKSHOP's own Content —
    // da Workshop is self-contained, da server is just a headless engine child
    // dat gets handed paths. Host gets materialized into temp wif da
    // place + rig paths substituted; join runs straight from Content
    std::string ContentDir = FindWorkshopContent();
    if (ContentDir.empty()) {
        App.Log("Solo: Workshop Content dir not found next to SlateXWorkshop.exe");
        DeleteTempFiles(m_tempDir);
        m_tempDir.clear();
        return false;
    }
    std::string HostTpl;
    if (!ReadFileText(ContentDir + "\\SoloHost.lua", HostTpl)) {
        App.Log("Solo: cant read " + ContentDir + "\\SoloHost.lua");
        DeleteTempFiles(m_tempDir);
        m_tempDir.clear();
        return false;
    }
    if (!std::filesystem::exists(ContentDir + "\\SoloJoin.lua")) {
        App.Log("Solo: cant find " + ContentDir + "\\SoloJoin.lua");
        DeleteTempFiles(m_tempDir);
        m_tempDir.clear();
        return false;
    }
    if (!std::filesystem::exists(ContentDir + "\\Rig.slpmlx")) {
        App.Log("Solo: cant find " + ContentDir + "\\Rig.slpmlx");
        DeleteTempFiles(m_tempDir);
        m_tempDir.clear();
        return false;
    }
    std::string RigLua = std::filesystem::path(ContentDir + "\\Rig.slpmlx").generic_string();
    {
        std::ofstream Out(m_tempDir + "solo_host.lua", std::ios::binary);
        Out << ReplaceAll(ReplaceAll(HostTpl, "__SOLO_PLACE__", PlaceLua),
                          "__SOLO_RIG__", RigLua);
    }

    std::mt19937 Rng(static_cast<unsigned>(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    m_port = static_cast<uint16_t>(20000 + Rng() % 20000);

    if (!SpawnServer()) {
        App.Log("Solo: SXServer.exe not found near da Workshop — check FindServerExe candidates");
        DeleteTempFiles(m_tempDir);
        m_tempDir.clear();
        return false;
    }
    m_playing = true;   // from here on Stop() owns da rollback

    Sleep(400);

    PrepForSession();

    if (!JoinScriptLoader::LoadJoinFile(m_port,
        FindWorkshopContent() + "\\SoloJoin.lua", "127.0.0.1")) {
        App.Log("Solo: client join failed, rolling back");
        Stop();
        return false;
    }

    App.Log("Play Solo: joined headless server on port " + std::to_string(m_port));
    return true;
}

void PlaySolo::Stop() {
    if (!m_playing) return;
    m_playing = false;
    auto& App = WorkshopApp::Get();

    // graceful first: scripts cleanup wif da connection still alive
    if (auto DM = std::dynamic_pointer_cast<DataModel>(DataModel::Get()))
        DM->FireShuttingDown();

    // kill every Lua task da session spawned — da join script's watcher
    // loops forever and would keep touching da camera after its tree died
    // (dat was da "place wont open after stop" bug)
    KakaScheduler::Get().Clear();

    // den disconnect, den kill da child
    Engine::Get().Disconnect();

    if (m_child) {
        TerminateProcess(m_child, 0);
        WaitForSingleObject(m_child, 2000);
        CloseHandle(m_child);
        m_child = nullptr;
    }

    // child death closes da pipe's write end, so da reader hits EOF
    // and exits on its own
    if (m_reader.joinable()) m_reader.join();
    if (m_pipeRead) { CloseHandle(m_pipeRead); m_pipeRead = nullptr; }
    FlushServerLog();

    // teardown, in place, nuked RIGHT TO DA ROOT:
    // 1. ids off everyting while da whole tree is still reachable
    // 2. LocalPlayer off da dying session instances
    // 3. session content nuked out of da services
    // 4. editor place back — from da very file da server booted from
    StripNetIdsUnderRoot();
    ClearLocalPlayer();
    NukeContentUnderRoot();

    // join script called Run() — da editor dont simulate, and unlike da
    // old DM-swap flow dere's no fresh PhysicsService coming in to reset it
    if (auto Physics = DataModel::GetPhysicsService())
        Physics->Pause();

    if (!PlaceBinary::Load(m_tempDir + "place.slpx"))
        App.Log("Solo: restoring da editor place failed — " + m_tempDir + "place.slpx");

    if (auto Ws = DataModel::GetWorkspace())
        if (!Ws->GetCamera())
            for (auto& Child : Ws->GetChildren())
                if (auto Cam = std::dynamic_pointer_cast<Camera>(Child)) {
                    Ws->SetCurrentCamera(Cam);
                    break;
                }

    App.EnsureCamera();   // backfill if da saved place carried no camera

    // da session drove whatever camera it found (subject on a torso,
    // Custom type) — restored camera wakes up as da editor FreeCam
    if (auto Ws = DataModel::GetWorkspace())
        if (auto Cam = Ws->GetCamera()) {
            Cam->SetCameraSubject(nullptr);
            Cam->SetCameraType(0);   // FreeCam — da editor cam
        }

    // re-mint editor ref ids over da restored tree — same walk OpenPlace
    // does after a load; da session's server ids died wif da strip above
    if (auto Root = DataModel::Get())
        for (auto& D : Root->GetDescendants())
            App.EnsureRefNetId(D);

    ClearEditorUiRefs();
    BaseScript::SetIsEdit(true);
    LuaVM::Get().RebindDataModelGlobals();

    App.Log("Play Solo: session ended, editor restored");

    DeleteTempFiles(m_tempDir);
    m_tempDir.clear();
}

void PlaySolo::FlushServerLog() {
    std::deque<std::string> Local;
    {
        std::lock_guard<std::mutex> L(m_linesMutex);
        Local.swap(m_lines);
    }
    // raw server stdout — script prints already carry da "(line N)"
    // prefix (LuaVM's print puts it on stdout, da pipe delivers it here),
    // so every line just needs da Studio-style Server tag wrapped on
    for (auto& Line : Local)
        WorkshopApp::Get().LogFrom(OutputSource::Server, Line);
}

bool PlaySolo::SpawnServer() {
    std::string Server = FindServerExe();
    if (Server.empty()) return false;

    SECURITY_ATTRIBUTES Sa{ sizeof(Sa), nullptr, TRUE };
    HANDLE ReadEnd = nullptr, WriteEnd = nullptr;
    if (!CreatePipe(&ReadEnd, &WriteEnd, &Sa, 0)) return false;

    // child inherits ONLY da write end — read end stays ours
    SetHandleInformation(ReadEnd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA Si{};
    Si.cb = sizeof(Si);
    Si.dwFlags = STARTF_USESTDHANDLES;
    Si.hStdInput  = nullptr;
    Si.hStdOutput = WriteEnd;
    Si.hStdError  = WriteEnd;
    PROCESS_INFORMATION Pi{};

    std::string Cmd = "\"" + Server + "\" -p " + std::to_string(m_port)
                    + " -hf \"" + m_tempDir + "solo_host.lua\"";

    std::filesystem::path ServerDir = std::filesystem::path(Server).parent_path();
    BOOL Ok = CreateProcessA(nullptr, Cmd.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW, nullptr,
                             ServerDir.string().c_str(), &Si, &Pi);

    // parent drops its write handle immediately — oderwise da pipe
    // never EOFs even after da child dies and da reader hangs forever
    CloseHandle(WriteEnd);
    if (!Ok) {
        CloseHandle(ReadEnd);
        std::cerr << "[PlaySolo] CreateProcess failed for " << Server << "\n";
        return false;
    }
    CloseHandle(Pi.hThread);
    m_child    = Pi.hProcess;
    m_pipeRead = ReadEnd;

    m_reader = std::thread([this] { ReaderLoop(); });
    return true;
}

void PlaySolo::ReaderLoop() {
    char Buf[4096];
    DWORD N = 0;
    std::string Pending;
    for (;;) {
        if (!ReadFile(m_pipeRead, Buf, sizeof(Buf), &N, nullptr) || N == 0) break;
        Pending.append(Buf, N);
        size_t Pos;
        while ((Pos = Pending.find('\n')) != std::string::npos) {
            std::string Line = Pending.substr(0, Pos);
            Pending.erase(0, Pos + 1);
            if (!Line.empty() && Line.back() == '\r') Line.pop_back();
            if (!Line.empty()) {
                std::lock_guard<std::mutex> L(m_linesMutex);
                m_lines.push_back(std::move(Line));
            }
        }
    }
}

// da singleton stays — dis WIPES it in place instead of swapping in a
// fresh second DM. Content gone, ids gone, LocalPlayer gone, edit gate
// off; da join snapshot den lands straight into da same tree
void PlaySolo::PrepForSession() {
    StripNetIdsUnderRoot();
    NukeContentUnderRoot();
    ClearLocalPlayer();
    ClearEditorUiRefs();

    WorkshopApp::Get().EnsureCamera();   // join script expects CurrentCamera to exist

    BaseScript::SetIsEdit(false);
    LuaVM::Get().RebindDataModelGlobals();
}