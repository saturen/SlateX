/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "BaseScript.hpp"
#include "../../Network/Shared/Signal.hpp"

class Lighting;
class Workspace;
class ShaderService;
class PhysicsService;
class NetworkService;
class CoreGuiService;

class DataModel : public Instance {
public:
    static InstanceRef Get();

    // solo/playtest swap: pass nullptr to get a fresh DM (wif default
    // services) installed and da old one back for stashing; pass da
    // stash back later to restore. Lua game/Game globals must be
    // re-pushed after every swap (see LuaVM::RebindDataModelGlobals)
    static InstanceRef Exchange(InstanceRef NewRoot);

    // fires ShuttingDown and pumps da scheduler a bounded amount so
    // connected cleanup scripts actually get to run (Fire only SPAWNS
    // da handler tasks — dey need Tick to execute)
    void FireShuttingDown();

    static std::shared_ptr<PhysicsService> GetPhysicsService();
    static std::shared_ptr<NetworkService> GetNetworkService();
    static std::shared_ptr<ShaderService> GetShaderService();
    static std::shared_ptr<CoreGuiService> GetCoreGui();
    static std::shared_ptr<Workspace> GetWorkspace();
    static std::shared_ptr<Lighting> GetLighting();

    // game.ShuttingDown — connectable from Lua, fires on session teardown
    Signal ShuttingDown;

    bool IsLoaded() const {
        return BaseScript::IsProcessServer() || BaseScript::IsGameLoaded();
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "DataModel") return true;
        return Instance::IsA(ClassName);
    }

    InstanceRef GetService(const std::string& Name);

private:
    DataModel() : Instance("DataModel") { SetName("game"); }
    static InstanceRef& RootRef();   // lazy root holder — member so da private ctor stays reachable
};

void RegisterDataModelClass();
