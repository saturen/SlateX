/*
    SlateX - 2026
*/
#pragma once
#include <sol/sol.hpp>
#include <vector>
#include "../Transport/Serializer.hpp"
#include "../../Engine/Math/Color3.hpp"
#include "../../Engine/Math/Vector2.hpp"
#include "../../Engine/Math/UDim2.hpp"
#include "../../Engine/Math/PhysicalProperties.hpp"

// LuaArgSerializer — recursive serialization of Lua values into bytes,
// for NetworkEvent (FireServer/FireClient/InvokeServer/InvokeClient)
// AND for replicated Reflection properties (CollectReplicatedProps
// server-side) — same format used in both places.
//
// Format of each value: [1 byte tag][payload]
// Table is serialized as a list of (key,value) pairs, both elements of
// da pair are also recursive LuaArg values (one format covers both
// arrays and dict-style tables dat way).

enum class LuaArgTag : uint8_t {
    Nil         = 0,
    Bool        = 1,
    Number      = 2,
    String      = 3,
    Vector3     = 4,
    CFrame      = 5,
    InstanceRef = 6,
    Table       = 7,
    Color3      = 8,
    Vector2     = 9,
    UDim        = 10,
    UDim2       = 11,
    PhysicalProperties_ = 12,
};

class LuaArgSerializer {
public:
    static void       SerializeArg(Serializer& S, const sol::object& Val);
    static sol::object DeserializeArg(Deserializer& D, sol::state_view Lua);

    // a whole arg list for one call (FireServer(a, b, c) etc)
    static void SerializeArgs(Serializer& S, const std::vector<sol::object>& Args);
    static std::vector<sol::object> DeserializeArgs(Deserializer& D, sol::state_view Lua);
};