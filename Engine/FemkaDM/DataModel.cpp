/*
    SlateX - 2026
*/
#include "DataModel.hpp"
#include "Workspace.hpp"
#include "Lighting.hpp"
#include "StarterGui.hpp"
#include "../Physics/PhysicsService.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include "NetworkService.hpp"
#include "CoreGuiService.hpp"
#include "ShaderService.hpp"
#include "../Reflection/Reflection.hpp"
#include <iostream>

// services that gotta exist under "game" right away, before host/join
// script touches anything
static void CreateDefaultServices(InstanceRef root) {
    const char* services[] = {
        "Workspace",
        "Players",
        "ReplicatedStorage",
        "ServerScriptService",
        "ServerStorage",
        "StarterGui",
        "Lighting",
        "PhysicsService",
        "NetworkService",
        "CoreGui",
        "ShaderService",
    };

    for (auto* svcName : services) {
        std::string name = svcName;

        // services hand-constructed here, typed — da factories exist but are
        // flagged lua-noncreatable (Instance.new -> nil, picker hides dem).
        // Players + da storage services have no typed class yet, stay bare
        std::shared_ptr<Instance> svc;
        if      (name == "Workspace")         svc = std::make_shared<Workspace>();
        else if (name == "Lighting")          svc = std::make_shared<Lighting>();
        else if (name == "StarterGui")        svc = std::make_shared<StarterGui>();
        else if (name == "CoreGui")           svc = std::make_shared<CoreGuiService>();
        else if (name == "NetworkService")    svc = std::make_shared<NetworkService>();
        else if (name == "ShaderService")     svc = std::make_shared<ShaderService>();
        else if (name == "PhysicsService")    svc = std::make_shared<PhysicsService>();
        // factory-backed names (Players etc) come up typed via dere registered
        // factory; da rest stay bare — Instance's ctor arg is da CLASS name,
        // so a bare Instance forged wif a service name would claim dat class
        else                                  svc = ClassRegistry::Get().Create(name);
        if (!svc)                             svc = std::make_shared<Instance>(svcName);

        svc->SetName(svcName);
        svc->SetParent(root);

        // server-only, never leaves the server — da whole point of FilterMode::Server
        if (name == "ServerScriptService" || name == "ServerStorage")
            svc->SetFilterMode(FilterMode::Server);
    }

    std::cout << "[DataModel] Default services created\n";
}

InstanceRef& DataModel::RootRef() {
    static InstanceRef root = [] {
        InstanceRef r = std::shared_ptr<DataModel>(new DataModel());
        CreateDefaultServices(r);
        return r;
    }();
    return root;
}

InstanceRef DataModel::Get() {
    return RootRef();
}

InstanceRef DataModel::Exchange(InstanceRef NewRoot) {
    InstanceRef& root = RootRef();
    InstanceRef Old = root;

    if (NewRoot && !std::dynamic_pointer_cast<DataModel>(NewRoot)) {
        std::cerr << "[DataModel] Exchange: new root isnt a DataModel, ignoring\n";
        return Old;
    }

    if (auto Ws = Old->FindFirstChild("Workspace"))
        Ws->SetWorkspaceLive(false);

    if (NewRoot) {
        root = NewRoot;
        if (auto Ws = root->FindFirstChild("Workspace"))
            Ws->SetWorkspaceLive(true);
    } else {
        root = std::shared_ptr<DataModel>(new DataModel());
        CreateDefaultServices(root);
    }
    return Old;
}

void DataModel::FireShuttingDown() {
    if (!ShuttingDown.HasListeners()) return;
    ShuttingDown.Fire({});
    for (int i = 0; i < 100 && KakaScheduler::Get().TaskCount() > 0; ++i)
        KakaScheduler::Get().Tick(0.016);
}

std::shared_ptr<Workspace> DataModel::GetWorkspace() {
    return std::dynamic_pointer_cast<Workspace>(Get()->FindFirstChild("Workspace"));
}

std::shared_ptr<PhysicsService> DataModel::GetPhysicsService() {
    return std::dynamic_pointer_cast<PhysicsService>(Get()->FindFirstChild("PhysicsService"));
}

std::shared_ptr<NetworkService> DataModel::GetNetworkService() {
    return std::dynamic_pointer_cast<NetworkService>(Get()->FindFirstChild("NetworkService"));
}

std::shared_ptr<CoreGuiService> DataModel::GetCoreGui() {
    return std::dynamic_pointer_cast<CoreGuiService>(Get()->FindFirstChild("CoreGui"));
}

std::shared_ptr<Lighting> DataModel::GetLighting() {
    return std::dynamic_pointer_cast<Lighting>(Get()->FindFirstChild("Lighting"));
}

std::shared_ptr<ShaderService> DataModel::GetShaderService() {
    return std::dynamic_pointer_cast<ShaderService>(Get()->FindFirstChild("ShaderService"));
}

InstanceRef DataModel::GetService(const std::string& Name) {
    // services are direct children of the root (see CreateDefaultServices)
    return FindFirstChild(Name);
}

// =============================================
//  Lua registration
// =============================================
void RegisterDataModelClass() {
    ClassDescriptor Desc;
    Desc.className     = "DataModel";
    Desc.baseClassName = "Instance";
    ClassRegistry::Get().Register(std::move(Desc));

    // no RegisterFactory — DataModel is a singleton, only ever
    // constructed via its own private constructor + Get()'s static
    // local, nothing ever calls ClassRegistry::Create("DataModel")
    ClassRegistry::Get().RegisterPush("DataModel",
        [](InstanceRef ref, sol::state_view L) -> sol::object {
            return sol::make_object(L, std::static_pointer_cast<DataModel>(ref));
        });

    ClassRegistry::Get().RegisterBindLua("DataModel",
        [](sol::state& Lua) {
            Lua.new_usertype<DataModel>("DataModel",
                sol::no_constructor,
                sol::base_classes, sol::bases<Instance>(),
                sol::meta_function::index, InstanceIndex,
                sol::meta_function::new_index, InstanceNewIndex,

                "IsLoaded", &DataModel::IsLoaded,

                "ShuttingDown", sol::property([](DataModel& Self) -> Signal& { return Self.ShuttingDown; }),

                "GetService", [](DataModel& Self, const std::string& Name, sol::this_state S) -> sol::object {
                    InstanceRef Svc = Self.GetService(Name);
                    if (!Svc)
                        throw sol::error("'" + Name + "' is not a valid Service name");
                    lua_State* MainL = sol::main_thread(S.L, S.L);
                    return ClassRegistry::Get().Push(Svc, MainL);
                },

                "FindService", [](DataModel& Self, const std::string& Name, sol::this_state S) -> sol::object {
                    InstanceRef Svc = Self.GetService(Name);
                    lua_State* MainL = sol::main_thread(S.L, S.L);
                    if (!Svc) return sol::make_object(MainL, sol::lua_nil);
                    return ClassRegistry::Get().Push(Svc, MainL);
                }
            );
        });
}
