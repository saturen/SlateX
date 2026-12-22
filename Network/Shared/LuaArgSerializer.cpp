/*
    SlateX - 2026
*/
#include "LuaArgSerializer.hpp"
#include "../../Engine/FemkaDM/Instance.hpp"
#include "../../Engine/Math/Vector3.hpp"
#include "../../Engine/Math/Vector2.hpp"
#include "../../Engine/Math/CFrame.hpp"
#include "../../Engine/Math/UDim2.hpp"
#include "../../Engine/Reflection/Reflection.hpp"
#include <iostream>

void LuaArgSerializer::SerializeArg(Serializer& S, const sol::object& Val) {
    if (!Val.valid() || Val.get_type() == sol::type::nil) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::Nil));
        return;
    }

    if (Val.is<bool>() && Val.get_type() == sol::type::boolean) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::Bool));
        S.WriteBool(Val.as<bool>());
        return;
    }

    // Val.is<InstanceRef>()/.as<InstanceRef>() — shared_ptr<Instance>
    // VALUE conversion — is da SAME unreliable-across-derived-types sol2
    // quirk already fixed in PropTraits<InstanceRef>::FromLua (see its
    // comment). DIFFERENT function, SAME underlying bug: a Player
    // (or ANY Instance-derived) value pushed via ClassRegistry::Push
    // arrives here typed as shared_ptr<Player> (its REAL dynamic type),
    // not shared_ptr<Instance> — .is<InstanceRef>() fails, control falls
    // through every oder check below, and da value silently gets sent
    // as Nil via da generic fallback at da bottom. Dis is EXACTLY why
    // Torso.NetworkOwner showed up as `nil` client-side despite being
    // correctly set server-side and correctly registered as a
    // replicated Reflection property — da property WAS being walked
    // and serialized, just always as a broken/empty value.
    //
    // fix: extract Instance* (pointer conversion IS reliable) and
    // recover da NetId from dat instead of trusting da shared_ptr cast
    if (Val.is<Instance*>()) {
        Instance* Raw = Val.as<Instance*>();
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::InstanceRef));
        S.WriteUInt32(Raw ? Raw->GetNetId() : 0);
        return;
    }

    if (Val.is<Vector3>()) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::Vector3));
        auto v = Val.as<Vector3>();
        S.WriteFloat(v.X); S.WriteFloat(v.Y); S.WriteFloat(v.Z);
        return;
    }

    if (Val.is<CFrame>()) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::CFrame));
        auto c = Val.as<CFrame>();
        S.WriteFloat(c.Position.X); S.WriteFloat(c.Position.Y); S.WriteFloat(c.Position.Z);
        for (int i = 0; i < 9; i++) S.WriteFloat(c.R[i]);
        return;
    }

    if (Val.is<Color3>()) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::Color3));
        auto c = Val.as<Color3>();
        S.WriteFloat(c.R); S.WriteFloat(c.G); S.WriteFloat(c.B);
        return;
    }

    if (Val.is<Vector2>()) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::Vector2));
        auto v = Val.as<Vector2>();
        S.WriteFloat(v.X); S.WriteFloat(v.Y);
        return;
    }

    // check UDim2 before UDim — sol2's .is<> can give false positives
    // between similarly-shaped usertypes otherwise, same reason
    // typeof() in LuaVM.cpp checks dem in dis order too
    if (Val.is<UDim2>()) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::UDim2));
        auto u = Val.as<UDim2>();
        S.WriteFloat(u.X.Scale); S.WriteFloat(u.X.Offset);
        S.WriteFloat(u.Y.Scale); S.WriteFloat(u.Y.Offset);
        return;
    }

    if (Val.is<UDim>()) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::UDim));
        auto u = Val.as<UDim>();
        S.WriteFloat(u.Scale); S.WriteFloat(u.Offset);
        return;
    }

    // added after CustomPhysicalProperties started replicating on every
    // single BasePart — before dis fix, EVERY property broadcast for
    // EVERY part hit "Cannot serialize value of type 7, sending nil"
    // for dis one property, same class of oversight as Color3 missing
    // here at first
    if (Val.is<PhysicalProperties>()) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::PhysicalProperties_));
        auto p = Val.as<PhysicalProperties>();
        S.WriteFloat(p.Density);         S.WriteFloat(p.Friction);
        S.WriteFloat(p.Elasticity);      S.WriteFloat(p.FrictionWeight);
        S.WriteFloat(p.ElasticityWeight);
        return;
    }

    if (Val.get_type() == sol::type::number) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::Number));
        S.WriteDouble(Val.as<double>());
        return;
    }

    if (Val.get_type() == sol::type::string) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::String));
        S.WriteString(Val.as<std::string>());
        return;
    }

    if (Val.get_type() == sol::type::table) {
        S.WriteByte(static_cast<uint8_t>(LuaArgTag::Table));
        sol::table t = Val.as<sol::table>();

        uint32_t count = 0;
        for (auto& kv : t) (void)kv, count++;
        S.WriteUInt32(count);

        for (auto& kv : t) {
            SerializeArg(S, kv.first);
            SerializeArg(S, kv.second);
        }
        return;
    }

    // functions/unknown userdata types — not serializable, send nil
    std::cerr << "[LuaArgSerializer] Cannot serialize value of type "
              << static_cast<int>(Val.get_type()) << ", sending nil\n";
    S.WriteByte(static_cast<uint8_t>(LuaArgTag::Nil));
}

sol::object LuaArgSerializer::DeserializeArg(Deserializer& D, sol::state_view Lua) {
    auto tag = static_cast<LuaArgTag>(D.ReadByte());

    switch (tag) {
        case LuaArgTag::Nil:
            return sol::make_object(Lua, sol::lua_nil);

        case LuaArgTag::Bool:
            return sol::make_object(Lua, D.ReadBool());

        case LuaArgTag::Number:
            return sol::make_object(Lua, D.ReadDouble());

        case LuaArgTag::String:
            return sol::make_object(Lua, D.ReadString());

        case LuaArgTag::Vector3: {
            float x = D.ReadFloat(), y = D.ReadFloat(), z = D.ReadFloat();
            return sol::make_object(Lua, Vector3(x, y, z));
        }

        case LuaArgTag::CFrame: {
            float pos[3];
            for (int i = 0; i < 3; i++) pos[i] = D.ReadFloat();
            float rot[9];
            for (int i = 0; i < 9; i++) rot[i] = D.ReadFloat();
            return sol::make_object(Lua, CFrame(Vector3(pos[0], pos[1], pos[2]), rot));
        }

        case LuaArgTag::Color3: {
            float r = D.ReadFloat(), g = D.ReadFloat(), b = D.ReadFloat();
            return sol::make_object(Lua, Color3(r, g, b));
        }

        case LuaArgTag::Vector2: {
            float x = D.ReadFloat(), y = D.ReadFloat();
            return sol::make_object(Lua, Vector2(x, y));
        }

        case LuaArgTag::UDim: {
            float scale = D.ReadFloat(), offset = D.ReadFloat();
            return sol::make_object(Lua, UDim(scale, offset));
        }

        case LuaArgTag::UDim2: {
            float xs = D.ReadFloat(), xo = D.ReadFloat();
            float ys = D.ReadFloat(), yo = D.ReadFloat();
            return sol::make_object(Lua, UDim2(xs, xo, ys, yo));
        }

        case LuaArgTag::PhysicalProperties_: {
            float density  = D.ReadFloat(), friction        = D.ReadFloat();
            float elastic   = D.ReadFloat(), frictionWeight  = D.ReadFloat();
            float elasticWeight = D.ReadFloat();
            return sol::make_object(Lua, PhysicalProperties(density, friction, elastic, frictionWeight, elasticWeight));
        }

        case LuaArgTag::InstanceRef: {
            uint32_t netId = D.ReadUInt32();
            auto inst = Instance::FindByNetId(netId);
            if (!inst) return sol::make_object(Lua, sol::lua_nil);
            // see ClassRegistry::Push in Reflection.hpp — without it
            // any Instance passed as a NetworkEvent argument would
            // always arrive on da other side typed as a plain
            // Instance, regardless of whether it was a NetworkEvent,
            // a Part, or anything else with its own native sol2 members
            return ClassRegistry::Get().Push(inst, Lua);
        }

        case LuaArgTag::Table: {
            sol::table t = Lua.create_table();
            uint32_t count = D.ReadUInt32();
            for (uint32_t i = 0; i < count; i++) {
                sol::object key = DeserializeArg(D, Lua);
                sol::object val = DeserializeArg(D, Lua);
                t.set(key, val);
            }
            return t;
        }
    }

    return sol::make_object(Lua, sol::lua_nil);
}

void LuaArgSerializer::SerializeArgs(Serializer& S, const std::vector<sol::object>& Args) {
    S.WriteUInt32(static_cast<uint32_t>(Args.size()));
    for (auto& a : Args)
        SerializeArg(S, a);
}

std::vector<sol::object> LuaArgSerializer::DeserializeArgs(Deserializer& D, sol::state_view Lua) {
    std::vector<sol::object> out;
    uint32_t count = D.ReadUInt32();
    out.reserve(count);
    for (uint32_t i = 0; i < count; i++)
        out.push_back(DeserializeArg(D, Lua));
    return out;
}