/*
    SlateX - 2026
*/
#include "NetworkService.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include <iostream>

bool NetworkService::Host(uint16_t Port, sol::this_state s) {
    // SECURITY — same reasoning as CoreGuiService::AddCore's own gate:
    // game.NetworkService is reachable via da normal Instance tree from
    // ANY script layer, unlike da old bare HostServer() global (which
    // only ever EXISTED inside Join-layer's own env table in da first
    // place, invisible entirely to oder layers). Da check has to live
    // HERE now, or a Game-layer script could just call
    // game.NetworkService:Host(...) itself and become da server
    if (KakaScheduler::Get().GetCurrentLayer() != ScriptLayer::Join) {
        std::cerr << "[NetworkService] Host() only callable from Join-layer scripts, ignoring\n";
        return false;
    }

    sol::state_view Lua(s);
    sol::function HostFn = Lua["__EngineHostServer__"];
    if (!HostFn.valid()) return false;
    sol::protected_function_result Result = HostFn(Port);
    return Result.valid() && Result.get<bool>();
}

bool NetworkService::Connect(const std::string& Address, uint16_t Port, sol::this_state s) {
    if (KakaScheduler::Get().GetCurrentLayer() != ScriptLayer::Join) {
        std::cerr << "[NetworkService] Connect() only callable from Join-layer scripts, ignoring\n";
        return false;
    }

    sol::state_view Lua(s);
    sol::function ConnectFn = Lua["__EngineConnectServer__"];
    if (!ConnectFn.valid()) return false;
    sol::protected_function_result Result = ConnectFn(Address, Port);
    return Result.valid() && Result.get<bool>();
}

// NetworkService — custom BindLua, same shape as PhysicsService (a
// Signal member + native methods, no room for dose in da SLATE_CLASS_END
// macro's auto-generated BindLua)
void RegisterNetworkServiceClass() {
    ClassDescriptor Desc;
    Desc.className     = "NetworkService";
    Desc.baseClassName = "Instance";
    Desc.luaCreatable = false;   // lua-only restriction, C++ factory stays
    ClassRegistry::Get().Register(std::move(Desc));

    ClassRegistry::Get().RegisterFactory("NetworkService",
        [] { return std::make_shared<NetworkService>(); });

    ClassRegistry::Get().RegisterPush("NetworkService",
        [](InstanceRef ref, sol::state_view L) -> sol::object {
            return sol::make_object(L, std::static_pointer_cast<NetworkService>(ref));
        });

    ClassRegistry::Get().RegisterBindLua("NetworkService",
        [](sol::state& Lua) {
            Lua.new_usertype<NetworkService>("NetworkService",
                sol::no_constructor,
                sol::base_classes, sol::bases<Instance>(),
                sol::meta_function::index,     InstanceIndex,
                sol::meta_function::new_index, InstanceNewIndex,

                "ErrorOccured", sol::property([](NetworkService& self) -> Signal& { return self.ErrorOccured; }),

                "Host",    &NetworkService::Host,
                "Connect", &NetworkService::Connect
            );
        });
}