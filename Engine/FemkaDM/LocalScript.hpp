/*
    SlateX - 2026
*/
#pragma once
#include "Script.hpp"
#include "../Reflection/Reflection.hpp"
#include <vector>

// LocalScript — same Run() as Script (inherited as-is), but da TRIGGER
// is different: a Script fires da instant it's parented, a LocalScript
// waits until da whole game has finished loading first. Without dis,
// every LocalScript dat's part of da initial Snapshot would start
// firing mid-snapshot-application, before half da tree even exists yet
// client-side — WaitForChild calls dat shouldnt even need to wait,
// scripts reaching for siblings dat havent replicated in, general chaos.
//
// no need to override AncestryChanged again here — Script's ctor
// already wired it to call da virtual TryRun(), and virtual dispatch
// means OUR override below is what actually runs, even doh da lambda
// itself was captured during Script's (base) constructor.
//
// "game has finished loading" == client got SnapshotFinished — see
// ClientReplicator's handling of dat packet, it calls NotifyGameLoaded()
// right dere. Network depending on dis (an Engine/FemkaDM class) is
// fine, it's da other direction (Engine depending on Network) dats not
// allowed — same reason NetworkEvent/Players live in Network/Shared
// instead of here.
class LocalScript : public Script {
public:
    LocalScript() : Script("LocalScript") {}

    // called once, from ClientReplicator when SnapshotFinished arrives.
    // runs every LocalScript dat was waiting, den flips da flag (now
    // living on BaseScript, see its own doc comment — moved dere so
    // ANY script type/DataModel::IsLoaded() can read it too) so
    // anything parented AFTER dis point just runs immediately too —
    // matches real Roblox, game.Loaded only ever fires once
    static void NotifyGameLoaded() {
        if (BaseScript::IsGameLoaded()) return; // only ever once
        BaseScript::MarkGameLoaded();

        auto Pending = std::move(s_pending);
        s_pending.clear();
        for (auto& L : Pending)
            if (L) L->Run();
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "LocalScript") return true;
        return Script::IsA(ClassName);
    }

protected:
    // RunContextType::Legacy resolves to "client" for dis class —
    // BaseScript's default (true/"server") is what Script keeps,
    // dis is da only bit dat actually needs overriding for dat to flip
    bool LegacyRunsOnServer() const override { return false; }

    void TryRun() override {
        if (!GetEnabled()) return;
        if (BaseScript::IsGameLoaded()) {
            Run();
        } else {
            s_pending.push_back(std::static_pointer_cast<LocalScript>(shared_from_this()));
        }
    }

private:
    static std::vector<std::shared_ptr<LocalScript>> s_pending;
};

inline std::vector<std::shared_ptr<LocalScript>> LocalScript::s_pending;

SLATE_CLASS_BEGIN(LocalScript, Script)
SLATE_CLASS_END(LocalScript, Script, BaseScript, Instance)