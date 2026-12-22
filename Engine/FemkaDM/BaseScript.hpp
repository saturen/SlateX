/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Reflection/EnumRegistry.hpp"

// BaseScript — common base for Script/LocalScript. Holds da source code
// (Content, C++-only write, see SLATE_PROP_READONLY), plus Enabled and
// RunContext — both gate whether/where Run() actually fires.
//
// ModuleScript does NOT inherit from dis — real Roblox keeps it
// separate too, since it never auto-runs and has its own
// require()-driven lifecycle, none of Enabled/RunContext apply to it.
class BaseScript : public Instance {
public:
    // matches real Roblox's Enum.RunContext. Legacy means "defer to
    // whichever class dis actually is" (Script -> server, LocalScript
    // -> client) — Server/Client FORCE a side regardless of class,
    // dats how a "Script" can be made to run client-side and vice
    // versa, same as real Roblox post-RunContext. Plugin is just here
    // for parity, we got no plugin host so it never actually runs.
    enum class RunContextType : int {
        Legacy = 0,
        Server = 1,
        Client = 2,
        Plugin = 3,
    };

    explicit BaseScript(const std::string& ClassName) : Instance(ClassName) {}

    const std::string& GetContent() const { return m_content; }

    // C++-only — no SLATE_PROP setter exposes dis to Lua, see
    // SLATE_PROP_READONLY below. Place-loader/Studio-tooling calls dis
    // directly, scripts demselves never get a write path to it
    void SetContent(const std::string& v) {
        m_content = v;
        NotifyChanged("Content");
    }

    bool GetEnabled() const { return m_enabled; }
    void SetEnabled(bool v) {
        bool WasEnabled = m_enabled;
        m_enabled = v;
        NotifyChanged("Enabled");
        // flipping false -> true on something already parented dat
        // never got to run yet kicks it off NOW, same as real Roblox —
        // Enabled isnt just checked once at parent-time and forgotten
        if (!WasEnabled && v) TryRun();
    }

    // exposed as plain int (matches Enum.NetType/Enum.KeyCode elsewhere —
    // PropTraits doesnt know about C++ enum classes, just primitives)
    int GetRunContext() const { return static_cast<int>(m_runContext); }
    void SetRunContext(int v) {
        m_runContext = static_cast<RunContextType>(v);
        NotifyChanged("RunContext");
        TryRun(); // context change might newly qualify dis to run here
    }

    // process-wide, set ONCE by Runtime::Engine::HostServer/
    // ConnectToServer. Engine/FemkaDM cant depend on Runtime (wrong
    // dependency direction), so dis just sits here as a plain static
    // dat Runtime writes into instead of FemkaDM reaching up to ask it
    static void SetProcessIsServer(bool v) { s_isServer = v; }
    static bool IsProcessServer() { return s_isServer; }

    // process-wide, once — flipped true by ClientReplicator when da
    // initial Snapshot finishes applying (see its own SnapshotFinished
    // handling — dat still calls LocalScript::NotifyGameLoaded(), which
    // ALSO runs any LocalScripts dat were waiting on dis flag; dis one
    // just tracks da flag itself). Used to live ONLY on LocalScript
    // (dat class's own static, since it was da only ting dat needed to
    // know "has da game finished loading yet") — moved up here so ANY
    // script type, AND DataModel::IsLoaded() (game:IsLoaded(), see
    // DataModel.cpp), can read da SAME state widout reaching into
    // LocalScript specifically
    static void MarkGameLoaded() { s_gameLoaded = true; }
    static bool IsGameLoaded() { return s_gameLoaded; }

    // process-wide, set ONCE by the Workshop editor at startup. Edit
    // mode never autoruns place scripts: ShouldRunOnThisProcess()
    // short-circuits to false, so NO script type (Script/LocalScript/
    // anything inherited later) starts from a place load. Command-bar
    // and playtest code is unaffected — it goes through
    // KakaScheduler::SpawnCode directly, bypassing this gate entirely.
    // IsProcessServer stays truthful about the PROCESS; RunService
    // bindings layer IsStudio on top of this flag (see LuaVM.cpp)
    static void SetIsEdit(bool v) { s_isEdit = v; }
    static bool IsEdit() { return s_isEdit; }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "BaseScript") return true;
        return Instance::IsA(ClassName);
    }

protected:
    // called whenever something MIGHT want dis script to start
    // (parented, Enabled flipped true, RunContext changed) — Script
    // overrides dis to actually call Run(), LocalScript overrides it
    // again on top for da game-loaded wait. BaseScript itself does
    // nothing, dis class never runs anything on its own
    virtual void TryRun() {}

    // what RunContextType::Legacy resolves to — Script says true
    // (server), LocalScript overrides to false (client)
    virtual bool LegacyRunsOnServer() const { return true; }

    bool ShouldRunOnThisProcess() const {
        // editor never autoruns place scripts — checked BEFORE the
        // RunContext switch so RunContext=Client can't sneak past in
        // the Workshop process. One gate here covers every script type
        // that inherits this class
        if (s_isEdit) return false;
        switch (m_runContext) {
        case RunContextType::Server: return IsProcessServer();
        case RunContextType::Client: return !IsProcessServer();
        case RunContextType::Plugin: return false;
        default:                     return LegacyRunsOnServer() == IsProcessServer();
        }
    }

    std::string    m_content;
    bool           m_enabled    = true;
    RunContextType m_runContext = RunContextType::Legacy;

private:
    static bool s_isServer;
    static bool s_gameLoaded;
    static bool s_isEdit;
};

inline bool BaseScript::s_isServer = false;
inline bool BaseScript::s_gameLoaded = false;
inline bool BaseScript::s_isEdit = false;

SLATE_CLASS_BEGIN(BaseScript, Instance)
    SLATE_PROP(BaseScript,          "Content",     GetContent,    SetContent)
    SLATE_PROP(BaseScript,          "Enabled",     GetEnabled,    SetEnabled)
    SLATE_PROP(BaseScript,          "RunContext",  GetRunContext, SetRunContext)
SLATE_ABSTRACT_CLASS_END(BaseScript, Instance)

SLATE_ENUM("RunContext", BaseScript::RunContextType)