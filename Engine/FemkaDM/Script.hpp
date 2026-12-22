/*
    SlateX - 2026
*/
#pragma once
#include "BaseScript.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include "../Reflection/Reflection.hpp"

// Script — runs as soon as it shows up anywhere in da live tree
// (TryRun() gets called from AncestryChanged below), provided Enabled
// is true and ShouldRunOnThisProcess() agrees (see BaseScript —
// RunContextType::Legacy means "server", since dis IS da server class).
//
// dis ALSO means a Script dat got replicated down to a CLIENT (it's a
// normal Instance, nothing stops it from showing up dere same as
// anything else) wont try to re-run its Content client-side — without
// da RunContext check it absolutely would, replication has zero idea
// "Script" is supposed to be server-only, dat's purely a convention
// dis class enforces itself.
//
// always ScriptLayer::Game — never gets Join/Core's elevated access,
// regardless of where in da tree it's parented
class Script : public BaseScript {
public:
    // ClassName defaults to "Script", LocalScript passes its own down
    explicit Script(const std::string& ClassName = "Script") : BaseScript(ClassName) {
        AncestryChanged = [this](InstanceRef Self, InstanceRef NewParent) {
            if (NewParent) TryRun();
        };
    }

    // idempotent — calling dis twice (reparented again later, Enabled
    // toggled off and back on, whatever) never spawns a second copy
    void Run() {
        if (m_hasRun) return;
        if (!GetEnabled()) return;
        if (!GetParent()) return; // not actually in da tree yet — SetEnabled/SetRunContext can call TryRun() before SetParent ever happens
        if (!ShouldRunOnThisProcess()) return;
        m_hasRun = true;
        KakaScheduler::Get().SpawnCode(m_content, 0.0, GetName(), ScriptLayer::Game);
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Script") return true;
        return BaseScript::IsA(ClassName);
    }

protected:
    void TryRun() override { Run(); }

    bool m_hasRun = false;
};

SLATE_CLASS_BEGIN(Script, BaseScript)
SLATE_CLASS_END(Script, BaseScript, Instance)