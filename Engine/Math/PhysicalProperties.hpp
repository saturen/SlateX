/*
    SlateX - 2026
*/
#pragma once
#include <algorithm>
#include <string>
#include <sol/sol.hpp>
#include "../Reflection/CTypeRegistry.hpp"

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

// PhysicalProperties — value-type (like Vector3/CFrame/Color3), NOT an
// Instance. Assigned wholesale to BasePart.CustomPhysicalProperties —
// setting dat property is what actually opts a part OUT of whatever
// its Material would otherwise default to (we only have one material
// for v1, so dat distinction doesnt matter much yet, but da shape of
// da API matches real Roblox's for when it does).
//
// Real Roblox clamps Density to [0.0001, 100.0] — matching dat exactly,
// zero/negative density would make Bullet's mass calculation either
// divide-by-zero or produce a body dat cant be simulated at all.
struct ENGINE_API PhysicalProperties {
    float Density         = 0.7f;  // matches real Roblox's "Plastic" default material
    float Friction         = 0.3f;
    float Elasticity       = 0.5f;
    float FrictionWeight   = 1.f;
    float ElasticityWeight = 1.f;

    PhysicalProperties() = default;
    PhysicalProperties(float density, float friction, float elasticity)
        : Density(ClampDensity(density)), Friction(friction), Elasticity(elasticity) {}
    PhysicalProperties(float density, float friction, float elasticity,
                        float frictionWeight, float elasticityWeight)
        : Density(ClampDensity(density)), Friction(friction), Elasticity(elasticity),
          FrictionWeight(frictionWeight), ElasticityWeight(elasticityWeight) {}

    bool operator==(const PhysicalProperties& o) const {
        return Density == o.Density && Friction == o.Friction && Elasticity == o.Elasticity &&
               FrictionWeight == o.FrictionWeight && ElasticityWeight == o.ElasticityWeight;
    }

    std::string ToString() const {
        return "PhysicalProperties(" + std::to_string(Density) + ", "
                                      + std::to_string(Friction) + ", "
                                      + std::to_string(Elasticity) + ", "
                                      + std::to_string(FrictionWeight) + ", "
                                      + std::to_string(ElasticityWeight) + ")";
    }

    // pairwise weighted average — exact formula from real Roblox's docs:
    // (A.Friction*A.FrictionWeight + B.Friction*B.FrictionWeight) / (A.FrictionWeight+B.FrictionWeight).
    // Used by PhysicsWorld when two bodies with different
    // PhysicalProperties actually touch — Bullet itself just wants ONE
    // number per contact, not two, dis is how dat number gets decided
    static float CombineFriction(const PhysicalProperties& A, const PhysicalProperties& B) {
        float TotalWeight = A.FrictionWeight + B.FrictionWeight;
        if (TotalWeight < 1e-6f) return 0.f; // both weights zero — no sane average, dont divide by zero
        return (A.Friction * A.FrictionWeight + B.Friction * B.FrictionWeight) / TotalWeight;
    }
    static float CombineElasticity(const PhysicalProperties& A, const PhysicalProperties& B) {
        float TotalWeight = A.ElasticityWeight + B.ElasticityWeight;
        if (TotalWeight < 1e-6f) return 0.f;
        return (A.Elasticity * A.ElasticityWeight + B.Elasticity * B.ElasticityWeight) / TotalWeight;
    }

private:
    static float ClampDensity(float v) { return std::clamp(v, 0.0001f, 100.f); }
};

// PhysicalProperties.new(density, friction, elasticity) or
// PhysicalProperties.new(density, friction, elasticity, frictionWeight,
// elasticityWeight) — bof real Roblox overloads, sol::constructors
// picks based on arg count same as UDim2's own two-shape ctor
SLATE_CTYPE_BEGIN(PhysicalProperties, "PhysicalProperties")
    Lua.new_usertype<PhysicalProperties>("PhysicalProperties",
        sol::constructors<
            PhysicalProperties(),
            PhysicalProperties(float, float, float),
            PhysicalProperties(float, float, float, float, float)
        >(),
        "Density",         &PhysicalProperties::Density,
        "Friction",         &PhysicalProperties::Friction,
        "Elasticity",       &PhysicalProperties::Elasticity,
        "FrictionWeight",   &PhysicalProperties::FrictionWeight,
        "ElasticityWeight", &PhysicalProperties::ElasticityWeight,
        sol::meta_function::equal_to,  &PhysicalProperties::operator==,
        sol::meta_function::to_string, &PhysicalProperties::ToString
    );
SLATE_CTYPE_END()