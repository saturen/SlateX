/*
    SlateX - 2026
*/
#include "Humanoid.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Reflection/EnumRegistry.hpp"

SLATE_ENUM("HumanoidStateType", Humanoid::StateType)

// has a native method (Move) beyond what SLATE_CLASS_END's auto-
// generated BindLua can produce — same situation as GuiButton/
// NetworkEvent/PhysicsService, hand-written registration instead
// of da macro. Called EXPLICITLY from LuaVM::Init() — see dis
// function's declaration in Humanoid.hpp for why (no incidental
// linkage anchor to rely on, unlike classes dat have real out-of-line
// methods someone else's .cpp naturally calls into)
void RegisterHumanoidClass() {
    ClassDescriptor Desc;
    Desc.className     = "Humanoid";
    Desc.baseClassName = "Instance";
    Desc.members.push_back(MakeProperty<Humanoid>("WalkSpeed", &Humanoid::GetWalkSpeed, &Humanoid::SetWalkSpeed));
    Desc.members.push_back(MakeProperty<Humanoid>("JumpPower", &Humanoid::GetJumpPower, &Humanoid::SetJumpPower));
    Desc.members.push_back(MakeProperty<Humanoid>("TurnSpeed", &Humanoid::GetTurnSpeed, &Humanoid::SetTurnSpeed));
    // server-only — see RootPart's own doc comment in Humanoid.hpp
    Desc.members.push_back(MakeProperty<Humanoid>("RootPart", &Humanoid::GetRootPart, &Humanoid::SetRootPart,
                                                    /*replicated=*/true, /*serverOnly=*/true));

    Desc.members.push_back(MakeProperty<Humanoid>("Bunnihop", &Humanoid::GetBunnihop, &Humanoid::SetBunnihop,
        /*replicated=*/true, /*serverOnly=*/true));

    // read-only, only da state machine moves it. values are Enum.HumanoidStateType
    Desc.members.push_back(MakeReadOnlyProperty<Humanoid>("State", &Humanoid::GetState));

    // NOT server-only — clients request jumps by setting dis demselves
    Desc.members.push_back(MakeProperty<Humanoid>("Jump", &Humanoid::GetJump, &Humanoid::SetJump));
    Desc.members.push_back(MakeReadOnlyProperty<Humanoid>("MoveDirection", &Humanoid::GetMoveDirection));
    Desc.members.push_back(MakeProperty<Humanoid>("Health", &Humanoid::GetHealth, &Humanoid::SetHealth));
    Desc.members.push_back(MakeProperty<Humanoid>("MaxHealth", &Humanoid::GetMaxHealth, &Humanoid::SetMaxHealth));
    Desc.members.push_back(MakeReadOnlyProperty<Humanoid>("IsDead", &Humanoid::GetIsDead));
    Desc.members.push_back(MakeProperty<Humanoid>("BreakJointsOnDeath", &Humanoid::GetBreakJointsOnDeath, &Humanoid::SetBreakJointsOnDeath));
    ClassRegistry::Get().Register(std::move(Desc));

    ClassRegistry::Get().RegisterFactory("Humanoid",
        [] { return std::make_shared<Humanoid>(); });

    ClassRegistry::Get().RegisterPush("Humanoid",
        [](InstanceRef ref, sol::state_view L) -> sol::object {
            return sol::make_object(L, std::static_pointer_cast<Humanoid>(ref));
        });

    ClassRegistry::Get().RegisterBindLua("Humanoid",
        [](sol::state& Lua) {
            Lua.new_usertype<Humanoid>("Humanoid",
                sol::no_constructor,
                sol::base_classes, sol::bases<Instance>(),

                // sol2 does NOT inherit meta_functions through
                // sol::base_classes — gotta reattach dese on every
                // single derived usertype, no exceptions
                sol::meta_function::index,     InstanceIndex,
                sol::meta_function::new_index, InstanceNewIndex,

                "Move",        &Humanoid::Move,
                "TakeDamage",  &Humanoid::TakeDamage,
                "BreakJoints", &Humanoid::BreakJoints,

                // takes Enum.HumanoidStateType, only queues it, da state
                // machine applies it on da next tick. junk ints are ignored
                "ChangeState", [](Humanoid& self, int Value) {
                    if (auto S = magic_enum::enum_cast<Humanoid::StateType>(Value))
                        self.RequestState(*S);
                },

                // native Signal member — same "cant go through da
                // MakeProperty/SLATE_CLASS_END path" reasoning as
                // GuiButton's Activated/MouseButton1Click, see Died's
                // own doc comment in Humanoid.hpp
                "Died", sol::property([](Humanoid& self) -> Signal& { return self.Died; })
            );
        });
}