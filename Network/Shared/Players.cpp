/*
    SlateX - 2026
*/
#include "Players.hpp"
#include "../../Engine/Reflection/Reflection.hpp"

void Players::RegisterClass() {
    ClassDescriptor Desc;
    Desc.className     = "Players";
    Desc.baseClassName = "Instance";
    Desc.luaCreatable = false;   // service: lua-noncreatable, C++ factory stays
    ClassRegistry::Get().Register(std::move(Desc));
    ClassRegistry::Get().RegisterFactory("Players",
        [] { return std::make_shared<Players>(); });

    // without dis, Instance.new("Players") (or anything pushing a Players
    // InstanceRef into Lua) shows up typed as plain Instance —
    // PlayerAdded/PlayerRemoving/LocalPlayer invisible, see da PushFn
    // comment in Reflection.hpp
    ClassRegistry::Get().RegisterPush("Players",
        [](InstanceRef Ref, sol::state_view L) -> sol::object {
            return sol::make_object(L,
                std::static_pointer_cast<Players>(Ref));
        });

    // Players has native sol2 members of its own (Signal references,
    // GetPlayers method) — cant use da macro's auto-generated BindLua
    // (dat one's only for plain Reflection-property classes), gotta write
    // it by hand, same as NetworkEvent does in its own .cpp.
    //
    // THIS USERTYPE NEVER EXISTED until now, by da way — Players was
    // riding on sol2's empty auto-fallback registration same as Player
    // was before its fix, meaning game.Players.PlayerAdded was ALSO
    // silently broken dis whole time, nobody happened to test it yet.
    ClassRegistry::Get().RegisterBindLua("Players",
        [](sol::state& Lua) {
            Lua.new_usertype<Players>("Players",
                sol::no_constructor,
                sol::base_classes, sol::bases<Instance>(),

                // sol2 doesnt inherit meta_functions through base_classes —
                // same reattachment every single derived usertype needs
                sol::meta_function::index,     InstanceIndex,
                sol::meta_function::new_index, InstanceNewIndex,

                "PlayerAdded",   sol::property([](Players& self) -> Signal& { return self.PlayerAdded; }),
                "PlayerRemoving", sol::property([](Players& self) -> Signal& { return self.PlayerRemoving; }),

                // ANCHOR to main_thread, not whatever coroutine called us —
                // same exact bug class Signal::SetConnection/DoOnce already
                // fixed (see Signal.cpp's comment), just showing up here
                // too since dis got missed at da time. A script reading
                // .LocalPlayer or calling :GetPlayers() from inside a
                // Signal-fired handler (PlayerAdded, Heartbeat, anything)
                // runs as its own KakaScheduler-SPAWNED COROUTINE — s.lua_state()
                // inside a bound function reflects DAT coroutine's own
                // lua_State*, not da main one. Once dat short-lived
                // coroutine's task gets cleaned up (next Tick(), see
                // KakaScheduler::Tick's remove_if), da underlying Lua
                // thread becomes GC-eligible — but da sol::object(s) WE
                // returned are still alive, sitting in Lua's own GC heap
                // (a single value for LocalPlayer, a userdata-wrapped
                // vector for GetPlayers), each one still holding dat now-
                // DANGLING lua_State* internally. Whenever Lua's GC
                // eventually collects dose returned values, deir
                // destructor calls luaL_unref on da dead pointer ->
                // SIGSEGV. Exact same fix as Signal: rebuild da object
                // using main_thread's L instead of da calling thread's.
                "LocalPlayer", sol::property(
                    [](Players& self, sol::this_state s) -> sol::object {
                        lua_State* MainL = sol::main_thread(s.lua_state(), s.lua_state());
                        return PushInstance(self.GetLocalPlayer(), MainL);
                    },
                    [](Players& self, InstanceRef P) { self.SetLocalPlayer(P); }
                ),

                "GetPlayers", [](Players& self, sol::this_state s) {
                    lua_State* MainL = sol::main_thread(s.lua_state(), s.lua_state());
                    std::vector<sol::object> Out;
                    for (auto& P : self.GetPlayers())
                        Out.push_back(PushInstance(P, MainL));
                    return Out;
                }
            );
        });
}