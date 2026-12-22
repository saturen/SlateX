/*
    SlateX - 2026
*/
#include "LuaVM.hpp"
#include "Engine.hpp"
#include "../Engine/HttpUtil/HttpUtil.h"
#include "../Engine/Scripting/LuaSandbox.hpp"
#include "../Engine/Scripting/KakaScheduler.hpp"
#include "../Engine/Math/Vector3.hpp"
#include "../Engine/Math/Vector2.hpp"
#include "../Engine/Math/CFrame.hpp"
#include "../Engine/Math/Color3.hpp"
#include "../Engine/Math/UDim2.hpp"
#include "../Engine/Math/PhysicalProperties.hpp"
#include "../Engine/FemkaDM/Instance.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/BasePart.hpp"
#include "../Engine/FemkaDM/Part.hpp"
#include "../Engine/FemkaDM/BaseScript.hpp"
#include "../Engine/FemkaDM/Script.hpp"
#include "../Engine/FemkaDM/LocalScript.hpp"
#include "../Engine/FemkaDM/ModuleScript.hpp"
#include "../Engine/FemkaDM/Player.hpp"
#include "../Engine/FemkaDM/Humanoid.hpp"
#include "../Engine/FemkaDM/NetworkService.hpp"
#include "../Engine/FemkaDM/CoreGuiService.hpp"
#include "../Engine/FemkaDM/GuiBase2d.hpp"
#include "../Engine/FemkaDM/GuiObject.hpp"
#include "../Engine/FemkaDM/ScreenGui.hpp"
#include "../Engine/FemkaDM/Frame.hpp"
#include "../Engine/FemkaDM/GuiLabel.hpp"
#include "../Engine/FemkaDM/TextLabel.hpp"
#include "../Engine/FemkaDM/GuiButton.hpp"
#include "../Engine/FemkaDM/TextButton.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Engine/FemkaDM/Model.hpp"
#include "../Engine/FemkaDM/WeldConstraint.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/Serialization/PlaceBinary.hpp"
#include "../Engine/Serialization/PlaceXml.hpp"
#include "../Engine/Serialization/ModelXml.hpp"
#include "../Engine/Input/InputService.hpp"
#include "../Engine/Reflection/Reflection.hpp"
#include "../Engine/Reflection/CTypeRegistry.hpp"
#include "../Engine/Reflection/EnumRegistry.hpp"
#include "../Network/Shared/NetworkEvent.hpp"
#include "../Network/Shared/Signal.hpp"
#include "../Network/Shared/Players.hpp"
#include "../Network/Replicator/ServerReplicator.hpp"
#include <iostream>
#include <cstdlib>

LuaVM& LuaVM::Get() {
    static LuaVM instance;
    return instance;
}

void LuaVM::RegisterMath() {
    CTypeRegistry::Get().BindAll(*m_lua);

    std::cout << "[LuaVM] Vector3/Vector2/CFrame/Color3/UDim/UDim2/PhysicalProperties registered\n";

    (*m_lua)["typeof"] = [](sol::object V) -> std::string {
        std::string CTypeName = CTypeRegistry::Get().TypeOf(V);
        if (!CTypeName.empty()) return CTypeName;

        if (V.is<Instance*>()) return "Instance";
        switch (V.get_type()) {
        case sol::type::lua_nil:  return "nil";
        case sol::type::boolean:  return "boolean";
        case sol::type::number:   return "number";
        case sol::type::string:   return "string";
        case sol::type::table:    return "table";
        case sol::type::function: return "function";
        case sol::type::thread:   return "thread";
        default:                  return "userdata";
        }
    };
}

void LuaVM::RebindDataModelGlobals() {
    lua_State* MainL = sol::main_thread(m_lua->lua_state(), m_lua->lua_state());
    sol::object GameObj = ClassRegistry::Get().Push(DataModel::Get(), MainL);
    (*m_lua)["game"] = GameObj;
    (*m_lua)["Game"] = GameObj;
}

void LuaVM::RegisterEngineBindings() {
    (*m_lua)["__EngineHostServer__"] = [](uint16_t Port) -> bool {
        return Engine::Get().HostServer(Port);
    };

    (*m_lua)["__EngineConnectServer__"] = [](const std::string& Address, uint16_t Port) -> bool {
        return Engine::Get().ConnectToServer(Address, Port);
    };

    (*m_lua)["__game_Shutdown__"] = []() {
        Engine::Get().Shutdown();
        std::exit(0);
    };

    (*m_lua)["__EnginePlaceSave__"] = [](const std::string& Path) -> bool {
        return PlaceBinary::Save(Path);
    };
    (*m_lua)["__EnginePlaceLoad__"] = [](const std::string& Path) -> bool {
        return PlaceBinary::Load(Path);
    };
    (*m_lua)["__EnginePlaceSaveXml__"] = [](const std::string& Path) -> bool {
        return PlaceXml::Save(Path);
    };
    (*m_lua)["__EnginePlaceLoadXml__"] = [](const std::string& Path) -> bool {
        return PlaceXml::Load(Path);
    };

    (*m_lua)["SaveModel"] = [](Instance* Root, const std::string& Path) -> bool {
        if (!Root) {
            std::cerr << "[LuaVM] SaveModel: instance is nil\n";
            return false;
        }
        return ModelXml::Save(Root->shared_from_this(), Path);
    };
    (*m_lua)["LoadModel"] = [](const std::string& Path, sol::optional<Instance*> ParentTo, sol::this_state s) -> sol::object {
        InstanceRef Parent = ParentTo ? (*ParentTo)->shared_from_this() : nullptr;
        InstanceRef Result = ModelXml::Load(Path, Parent);
        if (!Result) return sol::make_object(s.lua_state(), sol::lua_nil);
        return PushInstance(Result, s.lua_state());
    };

    sol::table RunService = m_lua->create_table();
    RunService.set_function("IsStudio",  [] { return BaseScript::IsEdit(); });
    RunService.set_function("IsServer",  [] { return BaseScript::IsEdit() || BaseScript::IsProcessServer(); });
    RunService.set_function("IsClient",  [] { return BaseScript::IsEdit() || !BaseScript::IsProcessServer(); });
    RunService.set_function("IsRunning", [] { return !BaseScript::IsEdit(); });
    (*m_lua)["RunService"] = RunService;

    std::cout << "[LuaVM] Engine bindings registered\n";
}

void LuaVM::RegisterHttpBindings() {
    (*m_lua)["__HttpGet__"] = [this](const std::string& Url) -> sol::table {
        auto resp = HttpUtil::Get().Get(Url);
        sol::table t = m_lua->create_table();
        t["status"] = resp.status;
        t["body"]   = resp.body;
        t["error"]  = resp.error;
        t["ok"]     = resp.ok();
        return t;
    };

    (*m_lua)["__HttpPost__"] = [this](const std::string& Url, const std::string& Body) -> sol::table {
        auto resp = HttpUtil::Get().Post(Url, Body);
        sol::table t = m_lua->create_table();
        t["status"] = resp.status;
        t["body"]   = resp.body;
        t["error"]  = resp.error;
        t["ok"]     = resp.ok();
        return t;
    };

    std::cout << "[LuaVM] Http bindings registered\n";
}

void LuaVM::RegisterInstanceBindings() {
    m_lua->new_usertype<Instance>("Instance",
        sol::no_constructor,
        "Name",      sol::property(&Instance::GetName, &Instance::SetName),
        "ClassName", sol::property(&Instance::GetClassName),
        "Parent",    sol::property(
            [](Instance& self, sol::this_state s) -> sol::object {
                return PushInstance(self.GetParent(), s.lua_state());
            },

            [](Instance& self, Instance* p) {
                self.SetParent(p ? p->shared_from_this() : nullptr);
            }
        ),
        "GetChildren", [](Instance& self, sol::this_state s) {
            std::vector<sol::object> out;
            for (auto& c : self.GetChildren())
                out.push_back(PushInstance(c, s.lua_state()));
            return out;
        },
        "GetDescendants", [](Instance& self, sol::this_state s) {
            std::vector<sol::object> out;
            for (auto& c : self.GetDescendants())
                out.push_back(PushInstance(c, s.lua_state()));
            return out;
        },
        "FindFirstChild", [](Instance& self, const std::string& n, sol::this_state s) {
            return PushInstance(self.FindFirstChild(n), s.lua_state());
        },
        "FindFirstChildOfClass", [](Instance& self, const std::string& cn, sol::this_state s) {
            return PushInstance(self.FindFirstChildOfClass(cn), s.lua_state());
        },
        "FindFirstChildWhichIsA", [](Instance& self, const std::string& cn, sol::this_state s) {
            return PushInstance(self.FindFirstChildWhichIsA(cn), s.lua_state());
        },
        "FindFirstAncestor", [](Instance& self, const std::string& n, sol::this_state s) {
            return PushInstance(self.FindFirstAncestor(n), s.lua_state());
        },
        "Destroy", &Instance::Destroy,
        "Clone", [](Instance& self, sol::this_state s) {
            return PushInstance(self.Clone(), s.lua_state());
        },
        "IsA",                    &Instance::IsA,
        "GetFullName",            &Instance::GetFullName,
        "IsDescendantOf",         [](Instance& self, Instance* anc) { return self.IsDescendantOf(anc); },
        "IsAncestorOf",           [](Instance& self, Instance* desc) { return self.IsAncestorOf(desc); },

        "PropertyChanged", &Instance::PropertyChanged,

        "ChildAdded",   sol::property(&Instance::ChildAddedSignal),
        "ChildRemoved", sol::property(&Instance::ChildRemovedSignal),

        "SetNetworkOwner", [](Instance& self, Instance* OwnerInst) {
            if (!BaseScript::IsProcessServer()) {
                std::cerr << "[LuaVM] SetNetworkOwner: only da server can assign network ownership, ignoring client-side call\n";
                return;
            }
            InstanceRef NewOwner;
            if (OwnerInst) {
                NewOwner = std::dynamic_pointer_cast<Player>(OwnerInst->shared_from_this());
                if (!NewOwner) {
                    std::cerr << "[LuaVM] SetNetworkOwner: argument must be a Player or nil\n";
                    return;
                }
            }
            InstanceRef OldOwner = self.GetNetworkOwner();
            self.SetNetworkOwner(NewOwner);
            if (auto* SR = ServerReplicator::GetActive())
                SR->NotifyOwnerChanged(self.shared_from_this(), OldOwner, NewOwner);
        },
        "GetNetworkOwner", [](Instance& self, sol::this_state s) -> sol::object {
            return PushInstance(self.GetNetworkOwner(), s.lua_state());
        },

        sol::meta_function::index,     InstanceIndex,
        sol::meta_function::new_index, InstanceNewIndex
    );

    sol::table InstanceTable = (*m_lua)["Instance"];
    InstanceTable.set_function("new", [](const std::string& ClassName, sol::this_state s) -> sol::object {
        auto* Desc = ClassRegistry::Get().Find(ClassName);
        if (Desc && !Desc->luaCreatable) {
            std::cerr << "[LuaVM] Instance.new: '" << ClassName << "' is not creatable from Lua\n";
            return sol::lua_nil;
        }
        auto inst = ClassRegistry::Get().Create(ClassName);
        if (!inst) {
            std::cerr << "[LuaVM] Instance.new: unknown class '" << ClassName << "'\n";
            return sol::lua_nil;
        }

        lua_State* MainL = sol::main_thread(s.lua_state(), s.lua_state());
        return ClassRegistry::Get().Push(inst, MainL);
    });

    {
        lua_State* MainL = sol::main_thread(m_lua->lua_state(), m_lua->lua_state());
        sol::object GameObj = ClassRegistry::Get().Push(DataModel::Get(), MainL);
        (*m_lua)["game"] = GameObj;
        (*m_lua)["Game"] = GameObj;
    }

    sol::table InstanceTable2 = (*m_lua)["Instance"];
    InstanceTable2.set_function("__WaitForChildYield", sol::yielding(
        [](Instance& self, const std::string& Name, double TimeoutSec) {
            uint64_t Id = KakaScheduler::Get().SuspendCurrentTask();
            self.RegisterChildWaiter(Name, Id);

            if (TimeoutSec > 0.0) {
                KakaScheduler::Get().CallLater(TimeoutSec, [Id]() {
                    KakaScheduler::Get().FulfillRequest(Id, {});
                });
            }
        }
    ));

    m_lua->script(R"LUACODE(
        function Instance:WaitForChild(name, timeout)
            local existing = self:FindFirstChild(name)
            if existing then return existing end
            return self:__WaitForChildYield(name, timeout or 0)
        end
    )LUACODE");

    (*m_lua)["require"] = [](Instance* Inst, sol::this_state s) -> sol::object {
        auto Mod = Inst ? std::dynamic_pointer_cast<ModuleScript>(Inst->shared_from_this()) : nullptr;
        if (!Mod) {
            std::cerr << "[LuaVM] require() called on something dat aint a ModuleScript\n";
            return sol::make_object(s.lua_state(), sol::lua_nil);
        }
        return Mod->Require(s.lua_state());
    };

    EnumRegistry::Get().BindAll(*m_lua);

    std::cout << "[LuaVM] Instance/DataModel registered\n";
}

void LuaVM::RegisterSignalBindings() {
    m_lua->new_usertype<Signal>("Signal",
        sol::no_constructor,
        "SetConnection",    &Signal::SetConnection,
        "DoOnce",            &Signal::DoOnce,
        "RemoveConnection",  &Signal::RemoveConnection,
        "Wait",               sol::yielding(&Signal::Wait),
        "Fire", [](Signal& self, sol::variadic_args va) {
            self.Fire(std::vector<sol::object>(va.begin(), va.end()));
        }
    );

    std::cout << "[LuaVM] Signal registered\n";
}

void LuaVM::RegisterPlayerBindings() {
    sol::table PlayerTable = (*m_lua)["Player"];
    PlayerTable[sol::meta_function::to_string] = [](Player& self) {
        return "Player(\"" + self.GetName() + "\")";
    };

    std::cout << "[LuaVM] Player to_string registered\n";
}

void LuaVM::Init() {
    if (m_initialized) return;
    m_initialized = true;

    m_lua = std::make_unique<sol::state>();
    m_lua->open_libraries(
        sol::lib::base, sol::lib::math, sol::lib::string,
        sol::lib::table, sol::lib::coroutine, sol::lib::os
    );

    (*m_lua)["print"] = [](sol::this_state S) {
        lua_State* L = S.lua_state();
        int N = lua_gettop(L);

        std::string Line;
        for (int i = 1; i <= N; ++i) {
            if (i > 1) Line += "  ";
            size_t Len = 0;
            if (const char* Str = lua_tolstring(L, i, &Len)) {
                Line.append(Str, Len);  
                continue;
            }

            if (const char* T = luaL_tolstring(L, i, nullptr)) Line += T;
            lua_pop(L, 1);
        }

        std::string Where, ChunkSrc;
        lua_Debug Ar{};
        if (lua_getstack(L, 1, &Ar) && lua_getinfo(L, "Sl", &Ar)) {
            if (Ar.currentline > 0) Where = "line " + std::to_string(Ar.currentline);
            ChunkSrc = Ar.short_src;
        }

        std::cout << (Where.empty() ? Line : "(" + Where + ") " + Line) << "\n";
        if (LuaVM::Get().OnPrint)
            LuaVM::Get().OnPrint(std::move(Line), std::move(Where), std::move(ChunkSrc));
    };

    SetMainLuaState(m_lua->lua_state());

    KakaScheduler::Get().Init(*m_lua);

    Players::RegisterClass();
    RegisterHumanoidClass(); 
    RegisterNetworkServiceClass();
    RegisterCoreGuiServiceClass();
    RegisterDataModelClass();

    RegisterMath();
    RegisterInstanceBindings();
    RegisterSignalBindings();

    ClassRegistry::Get().BindAllToLua(*m_lua);
    RegisterPlayerBindings();

    {
        lua_State* MainL = sol::main_thread(m_lua->lua_state(), m_lua->lua_state());
        if (auto Ws = DataModel::GetWorkspace())
            (*m_lua)["workspace"] = ClassRegistry::Get().Push(Ws, MainL);
    }

    RegisterEngineBindings();
    RegisterHttpBindings();
    InputService::RegisterLua(*m_lua);

    LuaSandbox::Apply(*m_lua, ScriptLayer::Join);

    std::cout << "[LuaVM] Initialized\n";
}