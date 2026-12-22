/*
    SlateX - 2026
*/
#pragma once
#include <algorithm>
#include "PVInstance.hpp"
#include "../Math/Color3.hpp"
#include "RenderableRegistry.hpp"
#include "../Math/PhysicalProperties.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../../Network/Shared/Signal.hpp"   // free robux no scam here

// BasePart — simplest physical object (box/sphere/wedge). Compare to
// gen2 NetworkEvent.cpp: dere every property took ~15 lines of hand-
// written lambdas. Here it's one line each, via MakeProperty<>.
class BasePart : public PVInstance {
public:
    // ClassName defaults to "BasePart" for direct use, but subclasses
    // (Part, WedgePart, etc) pass their own real class name down
    explicit BasePart(const std::string& ClassName = "BasePart") : PVInstance(ClassName) {}

    CFrame GetCFrame() const { return m_cframe; }
    void   SetCFrame(CFrame v) { m_cframe = v; NotifyChanged("CFrame"); }

    // silent variant — does NOT fire NotifyChanged, meaning it does
    // NOT trigger network replication (neider da owner-push hook NOR
    // da normal BroadcastInstanceChanged) at all. Used EXCLUSIVELY by
    // PhysicsWorld::FlushToDataModel for a part dats currently ABSORBED
    // into someone else's compound assembly (see PhysicsWorld.hpp's
    // big comment on da compound rework) — an absorbed part's CFrame
    // is 100% DERIVED (root's already-replicated CFrame * an already-
    // replicated weld offset), so broadcasting it AGAIN is pure
    // redundant traffic dat every process computes independently and
    // identically anyway. Found da hard way: giving absorbed parts
    // deir OWN NetworkOwner (old pre-compound Host.php habit) meant
    // deir kinematic CFrame writes were ALSO firing OwnerCFrameUpdate
    // packets 60x/sec each, which den fought da SERVER's own
    // independent kinematic computation for da SAME field — dat fight
    // was da actual source of bof visible limb jitter AND, likely,
    // network congestion severe enough to disrupt RootPart's own
    // authoritative sync (da "slowly rises into da sky" bug).
    // ROOT parts still use da normal SetCFrame above — dey genuinely
    // ARE da authoritative source, deir CFrame HAS to replicate
    void SetCFrameSilent(CFrame v) { m_cframe = v; }

    // sugar over CFrame.Position — same as real Roblox, Position is just
    // da translation part of da CFrame, rotation stays untouched when you set it
    Vector3 GetPosition() const { return m_cframe.Position; }
    void    SetPosition(Vector3 v) { m_cframe.Position = v; NotifyChanged("Position"); }

    Vector3 GetSize() const { return m_size; }
    void    SetSize(Vector3 v) { m_size = v; NotifyChanged("Size"); }

    bool GetAnchored() const { return m_anchored; }
    void SetAnchored(bool v) { m_anchored = v; NotifyChanged("Anchored"); }

    Color3 GetColor() const { return m_color; }
    void   SetColor(Color3 v) { m_color = v; NotifyChanged("Color"); }

    // 0 = fully opaque, 1 = fully invisible — same range as real Roblox
    float GetTransparency() const { return m_transparency; }
    void  SetTransparency(float v) {
        m_transparency = std::clamp(v, 0.f, 1.f);
        NotifyChanged("Transparency");
    }

    // client-local fade multiplier (Roblox parity — LocalTransparencyModifier
    // is never replicated). Renderer consumes it as (1-T)*(1-LTM); a positive
    // LTM also pushes da part into da transparent batch so opaque parts can
    // fade at all. Deliberately no NotifyChanged — local visual state only
    float GetLocalTransparencyModifier() const { return m_localTransparency; }
    void  SetLocalTransparencyModifier(float v) { m_localTransparency = std::clamp(v, 0.f, 1.f); }

    bool GetCastShadow() const { return m_castShadow; }
    void SetCastShadow(bool v) { m_castShadow = v; NotifyChanged("CastShadow"); }

    // --- physics ---

    // whether dis part participates in collision response at all —
    // PhysicsWorld still SIMULATES a CanCollide=false part (gravity,
    // velocity integration all still apply), it just wont push/be
    // pushed by anything it touches. Matches real Roblox exactly —
    // CanCollide is about COLLISION RESPONSE, not existence in da
    // physics world (dat's Anchored's job)
    bool GetCanCollide() const { return m_canCollide; }
    void SetCanCollide(bool v) { m_canCollide = v; NotifyChanged("CanCollide"); }

    PhysicalProperties GetCustomPhysicalProperties() const { return m_physProps; }
    void SetCustomPhysicalProperties(PhysicalProperties v) {
        m_physProps = v;
        NotifyChanged("CustomPhysicalProperties");
    }

    Signal Touched; // WHO IS THIS GUY????

    // world-space linear/angular velocity, studs/sec and rad/sec —
    // read/write same as real Roblox: a script CAN set dese directly
    // to shove a part, PhysicsWorld reads dem back out after every
    // step to keep da Part's own copy in sync with whatever Bullet
    // actually computed (bounces, drag, whatever else touched it)
    Vector3 GetVelocity() const { return m_velocity; }
    void    SetVelocity(Vector3 v) { m_velocity = v; NotifyChanged("Velocity"); }

    Vector3 GetRotVelocity() const { return m_rotVelocity; }
    void    SetRotVelocity(Vector3 v) { m_rotVelocity = v; NotifyChanged("RotVelocity"); }

    // per-axis multiplier on how much torque/collisions can affect
    // angular velocity — (1,1,1) is normal free rotation (default,
    // matches every oder physics object), (0,0,0) completely locks
    // rotation (gravity/collisions/anyting else can NEVER tip da part
    // over, regardless of how hard it gets hit). Dis is da standard
    // way physics engines keep a character controller's root part
    // upright — Roblox's own Humanoid does someting conceptually
    // identical under da hood. (0,1,0) locks pitch/roll but still lets
    // da part spin freely around da vertical (Y) axis, if a script
    // wants "stays upright but can still turn to face movement
    // direction" instead of a fully rigid lock
    Vector3 GetAngularFactor() const { return m_angularFactor; }
    void    SetAngularFactor(Vector3 v) { m_angularFactor = v; NotifyChanged("AngularFactor"); }

    // Mass is DERIVED (Density * Volume), not stored — for a box dats
    // Size.X*Size.Y*Size.Z*Density. Real Roblox does da same ting for
    // simple shapes (its GetMass() has never been a settable property
    // eider, only Density is). No mesh-shape volume calc yet since
    // MeshGpuCache only has Box for now anyway — dis'll need updating
    // whenever non-box collision shapes show up
    float GetMass() const {
        return m_size.X * m_size.Y * m_size.Z * m_physProps.Density;
    }

    // id da physics world keys everyting by. replicated parts use their NetId,
    // client-only parts (NetId 0) get a local id from da top half of da range
    // so dey dont all collide on one key
    uint32_t GetPhysId() const {
        if (GetNetId() != 0) return GetNetId();
        if (m_localPhysId == 0) {
            static uint32_t NextLocalId = 0x80000000u;
            m_localPhysId = NextLocalId++;
        }
        return m_localPhysId;
    }

    // --- PVInstance ---
    CFrame GetPivot() const override { return m_cframe; }
    void   PivotTo(const CFrame& v) override { SetCFrame(v); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "BasePart") return true;
        return PVInstance::IsA(ClassName);
    }

    ~BasePart() override {
        if (m_regIndex != RenderableRegistry::kInvalid)
            RenderableRegistry::Get().Remove(m_renderType, this, m_regIndex);
    }
    
protected:
    void OnWorkspaceEnter() override { RenderableRegistry::Get().Add(m_renderType, this, m_regIndex); }
    void OnWorkspaceLeave() override { RenderableRegistry::Get().Remove(m_renderType, this, m_regIndex); }

    RenderableType m_renderType = RenderableType::Part;
    uint32_t       m_regIndex   = RenderableRegistry::kInvalid;

private:
    CFrame  m_cframe       = CFrame::Identity();
    Vector3 m_size         = Vector3(1, 1, 1);
    bool    m_anchored     = false;
    // same light-blue dat PartRenderer used to hardcode as a uniform —
    // now it's an actual per-part property instead of a constant
    Color3  m_color        = Color3(0.639, 0.635, 0.647);
    float   m_transparency = 0.f;
    float   m_localTransparency = 0.f;
    bool    m_castShadow = true;

    mutable uint32_t    m_localPhysId = 0;

    bool                m_canCollide = true;
    PhysicalProperties  m_physProps;
    Vector3             m_velocity;
    Vector3             m_rotVelocity;
    Vector3             m_angularFactor = Vector3(1, 1, 1);
};

// --- property registration: compact, no hand-written lambdas ---
SLATE_CLASS_BEGIN(BasePart, PVInstance)
    SLATE_PROP(BasePart, "CFrame",                     GetCFrame,                    SetCFrame)
    SLATE_PROP(BasePart, "Position",                   GetPosition,                  SetPosition)
    SLATE_PROP(BasePart, "Size",                       GetSize,                      SetSize)
    SLATE_PROP(BasePart, "Anchored",                   GetAnchored,                  SetAnchored)
    SLATE_PROP(BasePart, "Color",                      GetColor,                     SetColor)
    SLATE_PROP(BasePart, "Transparency",               GetTransparency,              SetTransparency)
    SLATE_PROP_NOREP(BasePart, "LocalTransparencyModifier", GetLocalTransparencyModifier, SetLocalTransparencyModifier)
    SLATE_PROP(BasePart, "CastShadow",                 GetCastShadow,                SetCastShadow)
    SLATE_PROP(BasePart, "CanCollide",                 GetCanCollide,                SetCanCollide)
    SLATE_PROP(BasePart, "CustomPhysicalProperties",   GetCustomPhysicalProperties,  SetCustomPhysicalProperties)
    SLATE_PROP(BasePart, "Velocity",                   GetVelocity,                  SetVelocity)
    SLATE_PROP(BasePart, "RotVelocity",                GetRotVelocity,               SetRotVelocity)
    SLATE_PROP(BasePart, "AngularFactor",              GetAngularFactor,             SetAngularFactor)
    SLATE_PROP_READONLY(BasePart, "Mass",              GetMass)
SLATE_NON_CREATABLE(BasePart, PVInstance, Instance)

namespace {
    bool __slate_register_BasePart_touched = [] {
        ClassRegistry::Get().RegisterBindLua("BasePart",
            [](sol::state& Lua) {
                Lua.new_usertype<BasePart>("BasePart",
                    sol::no_constructor,
                    sol::base_classes, sol::bases<PVInstance, Instance>(),

                    sol::meta_function::index,     InstanceIndex,
                    sol::meta_function::new_index, InstanceNewIndex,

                    "Touched", sol::property([](BasePart& self) -> Signal& { return self.Touched; })
                );
            });
        return true;
    }();
}