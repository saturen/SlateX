/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <optional>
#include <cstring>
#include <sol/sol.hpp>
#include "../FemkaDM/Instance.hpp"
#include "../Math/Vector3.hpp"
#include "../Math/Vector2.hpp"
#include "../Math/CFrame.hpp"
#include "../Math/Color3.hpp"
#include "../Math/UDim2.hpp"
#include "../Math/PhysicalProperties.hpp"
#include "Reflection.hpp"

// PropTraits<T>.
// Reflection.hpp::MakeProperty<> uses those 4 properties
// to avoid repeating getLua/setLua/serialize/deserialize every time
//
//   kType      — PropType for networking
//   ToLua       — C++ -> sol::object
//   FromLua     — sol::object -> std::optional<T> (nullopt if something wrong)
//   Serialize   — T -> raw bytes (std::string as container)
//   Deserialize — raw bytes -> T

template<typename T>
struct PropTraits;

// --- bool ---
template<>
struct PropTraits<bool> {
    static constexpr PropType kType = PropType::Bool;

    static sol::object ToLua(bool v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<bool> FromLua(sol::object v) {
        if (!v.is<bool>()) return std::nullopt;
        return v.as<bool>();
    }
    static std::string Serialize(bool v) {
        return std::string(1, static_cast<char>(v ? 1 : 0));
    }
    static bool Deserialize(const std::string& data) {
        return !data.empty() && data[0] != 0;
    }
};

// --- int ---
template<>
struct PropTraits<int> {
    static constexpr PropType kType = PropType::Int;

    static sol::object ToLua(int v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<int> FromLua(sol::object v) {
        if (!v.is<int>()) return std::nullopt;
        return v.as<int>();
    }
    static std::string Serialize(int v) {
        std::string out(sizeof(int), '\0');
        std::memcpy(out.data(), &v, sizeof(int));
        return out;
    }
    static int Deserialize(const std::string& data) {
        int v = 0;
        if (data.size() >= sizeof(int))
            std::memcpy(&v, data.data(), sizeof(int));
        return v;
    }
};

// --- float ---
template<>
struct PropTraits<float> {
    static constexpr PropType kType = PropType::Float;

    static sol::object ToLua(float v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<float> FromLua(sol::object v) {
        if (!v.is<float>()) return std::nullopt;
        return v.as<float>();
    }
    static std::string Serialize(float v) {
        std::string out(sizeof(float), '\0');
        std::memcpy(out.data(), &v, sizeof(float));
        return out;
    }
    static float Deserialize(const std::string& data) {
        float v = 0.f;
        if (data.size() >= sizeof(float))
            std::memcpy(&v, data.data(), sizeof(float));
        return v;
    }
};

// --- Vector3 ---
template<>
struct PropTraits<Vector3> {
    static constexpr PropType kType = PropType::Vector3;

    static sol::object ToLua(Vector3 v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<Vector3> FromLua(sol::object v) {
        if (!v.is<Vector3>()) return std::nullopt;
        return v.as<Vector3>();
    }
    static std::string Serialize(Vector3 v) {
        std::string out(sizeof(float) * 3, '\0');
        std::memcpy(&out[0],              &v.X, sizeof(float));
        std::memcpy(&out[sizeof(float)],  &v.Y, sizeof(float));
        std::memcpy(&out[sizeof(float)*2],&v.Z, sizeof(float));
        return out;
    }
    static Vector3 Deserialize(const std::string& data) {
        Vector3 v;
        if (data.size() < sizeof(float) * 3) return v;
        std::memcpy(&v.X, &data[0],               sizeof(float));
        std::memcpy(&v.Y, &data[sizeof(float)],   sizeof(float));
        std::memcpy(&v.Z, &data[sizeof(float)*2], sizeof(float));
        return v;
    }
};

// --- CFrame ---
template<>
struct PropTraits<CFrame> {
    static constexpr PropType kType = PropType::CFrame;

    static sol::object ToLua(CFrame v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<CFrame> FromLua(sol::object v) {
        if (!v.is<CFrame>()) return std::nullopt;
        return v.as<CFrame>();
    }
    // позиция (3 float) + 9 float матрицы поворота = 48 байт
    static std::string Serialize(CFrame v) {
        std::string out(sizeof(float) * 12, '\0');
        float* dst = reinterpret_cast<float*>(out.data());
        dst[0] = v.Position.X; dst[1] = v.Position.Y; dst[2] = v.Position.Z;
        for (int i = 0; i < 9; i++) dst[3 + i] = v.R[i];
        return out;
    }
    static CFrame Deserialize(const std::string& data) {
        CFrame v;
        if (data.size() < sizeof(float) * 12) return v;
        const float* src = reinterpret_cast<const float*>(data.data());
        v.Position = Vector3(src[0], src[1], src[2]);
        for (int i = 0; i < 9; i++) v.R[i] = src[3 + i];
        return v;
    }
};

// --- Color3 ---
template<>
struct PropTraits<Color3> {
    static constexpr PropType kType = PropType::Color3;

    static sol::object ToLua(Color3 v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<Color3> FromLua(sol::object v) {
        if (!v.is<Color3>()) return std::nullopt;
        return v.as<Color3>();
    }
    static std::string Serialize(Color3 v) {
        std::string out(sizeof(float) * 3, '\0');
        std::memcpy(&out[0],               &v.R, sizeof(float));
        std::memcpy(&out[sizeof(float)],   &v.G, sizeof(float));
        std::memcpy(&out[sizeof(float)*2], &v.B, sizeof(float));
        return out;
    }
    static Color3 Deserialize(const std::string& data) {
        Color3 v;
        if (data.size() < sizeof(float) * 3) return v;
        std::memcpy(&v.R, &data[0],               sizeof(float));
        std::memcpy(&v.G, &data[sizeof(float)],   sizeof(float));
        std::memcpy(&v.B, &data[sizeof(float)*2], sizeof(float));
        return v;
    }
};

// --- Vector2 ---
template<>
struct PropTraits<Vector2> {
    static constexpr PropType kType = PropType::Vector2;

    static sol::object ToLua(Vector2 v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<Vector2> FromLua(sol::object v) {
        if (!v.is<Vector2>()) return std::nullopt;
        return v.as<Vector2>();
    }
    static std::string Serialize(Vector2 v) {
        std::string out(sizeof(float) * 2, '\0');
        std::memcpy(&out[0],             &v.X, sizeof(float));
        std::memcpy(&out[sizeof(float)], &v.Y, sizeof(float));
        return out;
    }
    static Vector2 Deserialize(const std::string& data) {
        Vector2 v;
        if (data.size() < sizeof(float) * 2) return v;
        std::memcpy(&v.X, &data[0],             sizeof(float));
        std::memcpy(&v.Y, &data[sizeof(float)], sizeof(float));
        return v;
    }
};

// --- UDim ---
template<>
struct PropTraits<UDim> {
    static constexpr PropType kType = PropType::UDim;

    static sol::object ToLua(UDim v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<UDim> FromLua(sol::object v) {
        if (!v.is<UDim>()) return std::nullopt;
        return v.as<UDim>();
    }
    static std::string Serialize(UDim v) {
        std::string out(sizeof(float) * 2, '\0');
        std::memcpy(&out[0],             &v.Scale,  sizeof(float));
        std::memcpy(&out[sizeof(float)], &v.Offset, sizeof(float));
        return out;
    }
    static UDim Deserialize(const std::string& data) {
        UDim v;
        if (data.size() < sizeof(float) * 2) return v;
        std::memcpy(&v.Scale,  &data[0],             sizeof(float));
        std::memcpy(&v.Offset, &data[sizeof(float)], sizeof(float));
        return v;
    }
};

// --- UDim2 ---
template<>
struct PropTraits<UDim2> {
    static constexpr PropType kType = PropType::UDim2;

    static sol::object ToLua(UDim2 v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<UDim2> FromLua(sol::object v) {
        if (!v.is<UDim2>()) return std::nullopt;
        return v.as<UDim2>();
    }
    static std::string Serialize(UDim2 v) {
        std::string out(sizeof(float) * 4, '\0');
        std::memcpy(&out[0],               &v.X.Scale,  sizeof(float));
        std::memcpy(&out[sizeof(float)],   &v.X.Offset, sizeof(float));
        std::memcpy(&out[sizeof(float)*2], &v.Y.Scale,  sizeof(float));
        std::memcpy(&out[sizeof(float)*3], &v.Y.Offset, sizeof(float));
        return out;
    }
    static UDim2 Deserialize(const std::string& data) {
        UDim2 v;
        if (data.size() < sizeof(float) * 4) return v;
        std::memcpy(&v.X.Scale,  &data[0],               sizeof(float));
        std::memcpy(&v.X.Offset, &data[sizeof(float)],   sizeof(float));
        std::memcpy(&v.Y.Scale,  &data[sizeof(float)*2], sizeof(float));
        std::memcpy(&v.Y.Offset, &data[sizeof(float)*3], sizeof(float));
        return v;
    }
};

// --- PhysicalProperties ---
template<>
struct PropTraits<PhysicalProperties> {
    static constexpr PropType kType = PropType::PhysicalProperties_;

    static sol::object ToLua(PhysicalProperties v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<PhysicalProperties> FromLua(sol::object v) {
        if (!v.is<PhysicalProperties>()) return std::nullopt;
        return v.as<PhysicalProperties>();
    }
    static std::string Serialize(PhysicalProperties v) {
        std::string out(sizeof(float) * 5, '\0');
        std::memcpy(&out[0],               &v.Density,         sizeof(float));
        std::memcpy(&out[sizeof(float)],   &v.Friction,        sizeof(float));
        std::memcpy(&out[sizeof(float)*2], &v.Elasticity,      sizeof(float));
        std::memcpy(&out[sizeof(float)*3], &v.FrictionWeight,  sizeof(float));
        std::memcpy(&out[sizeof(float)*4], &v.ElasticityWeight,sizeof(float));
        return out;
    }
    static PhysicalProperties Deserialize(const std::string& data) {
        PhysicalProperties v;
        if (data.size() < sizeof(float) * 5) return v;
        std::memcpy(&v.Density,         &data[0],               sizeof(float));
        std::memcpy(&v.Friction,        &data[sizeof(float)],   sizeof(float));
        std::memcpy(&v.Elasticity,      &data[sizeof(float)*2], sizeof(float));
        std::memcpy(&v.FrictionWeight,  &data[sizeof(float)*3], sizeof(float));
        std::memcpy(&v.ElasticityWeight,&data[sizeof(float)*4], sizeof(float));
        return v;
    }
};

// --- std::string ---
template<>
struct PropTraits<std::string> {
    static constexpr PropType kType = PropType::String;

    static sol::object ToLua(const std::string& v, lua_State* L) {
        return sol::make_object(L, v);
    }
    static std::optional<std::string> FromLua(sol::object v) {
        if (!v.is<std::string>()) return std::nullopt;
        return v.as<std::string>();
    }
    static std::string Serialize(const std::string& v) { return v; }
    static std::string Deserialize(const std::string& data) { return data; }
};

// --- InstanceRef (nilable — used for NetworkOwner and any other prop that
// points at another Instance instead of holding a plain value) ---
template<>
struct PropTraits<InstanceRef> {
    static constexpr PropType kType = PropType::InstanceRef_;

    static sol::object ToLua(InstanceRef v, lua_State* L) {
        if (!v) return sol::make_object(L, sol::lua_nil);
        // gotta go through ClassRegistry::Push, not a raw sol::make_object —
        // same polymorphism gotcha as everywhere else InstanceRef crosses
        // into Lua (see PushFn comment in Reflection.hpp), otherwise da
        // owner always shows up typed as plain Instance no matter what it
        // actually is
        return ClassRegistry::Get().Push(v, L);
    }
    static std::optional<InstanceRef> FromLua(sol::object v) {
        // nil is a VALID value here (clears da owner back to server-owned),
        // gotta return an optional CONTAINING nullptr, not nullopt —
        // nullopt means "reject this, dont change anything"
        if (v.get_type() == sol::type::nil) return InstanceRef(nullptr);

        // v.is<InstanceRef>()/v.as<InstanceRef>() — shared_ptr<Instance>
        // VALUE conversion — is UNRELIABLE across multi-hop inheritance
        // chains in sol2, same exact quirk already documented at EVERY
        // oder InstanceRef-crossing-into-C++ site in dis codebase
        // (Parent setter, SetNetworkOwner, require() — all explicitly
        // avoid it). Every SLATE_PROP dat holds an InstanceRef (Camera.
        // CameraSubject, WeldConstraint.Part0/Part1, Model.PrimaryPart)
        // goes through DIS FromLua, meaning ALL of dem were silently
        // no-op'ing whenever assigned a deep-derived value like a Part
        // (Part -> BasePart -> PVInstance -> Instance, three hops) —
        // found via CameraSubject never actually taking effect, but
        // dis wouldve bitten every one of dem eventually.
        //
        // Instance* (pointer) conversion IS reliable dough (confirmed
        // by dose same working sites) — extract dat, den recover a
        // proper shared_ptr via shared_from_this() instead of trusting
        // da shared_ptr value-cast at all
        if (!v.is<Instance*>()) return std::nullopt;
        Instance* Raw = v.as<Instance*>();
        if (!Raw) return std::nullopt;
        return Raw->shared_from_this();
    }
    static std::string Serialize(InstanceRef v) {
        uint32_t NetId = v ? v->GetNetId() : 0;
        std::string out(sizeof(uint32_t), '\0');
        std::memcpy(out.data(), &NetId, sizeof(uint32_t));
        return out;
    }
    static InstanceRef Deserialize(const std::string& data) {
        uint32_t NetId = 0;
        if (data.size() >= sizeof(uint32_t))
            std::memcpy(&NetId, data.data(), sizeof(uint32_t));
        return Instance::FindByNetId(NetId);
    }
};