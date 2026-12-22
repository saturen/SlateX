/*
    SlateX - 2026
*/
#pragma once
#include "../Math/Vector3.hpp"
#include "../Math/CFrame.hpp"
#include <cstdint>
#include <deque>

#include <btBulletDynamicsCommon.h>

// remote interpolation tuning
// 20Hz net = 50ms between samples, so 120ms keeps ~2 samples in da buffer
inline constexpr double kInterpDelaySec  = 0.120;
inline constexpr double kSampleMaxAgeSec = 0.500;
inline constexpr size_t kSampleMaxCount  = 64;
inline constexpr float  kRemoteSnapDist  = 25.f; // gap bigger dan dis = teleport, cut dont glide

// stuff dat gets written back to da part only when it really changed
inline constexpr float kPoseEpsilon = 0.0001f;
inline constexpr float kVelEpsilon  = 0.01f;

// flush-only: a pile jitters by ~1e-4 every step and each write marks da part
// dirty for replication. 0.002 studs is far below a pixel, nobody sees it
inline constexpr float kFlushEpsilon = 0.002f;

// bullet default is 10. 20 doubled da solver cost for a pile of cubes, bump
// it back up if stacks/characters feel mushy
inline constexpr int kSolverIterations = 10;

struct PhysicsBody {
    btRigidBody*      rigidBody = nullptr;
    btCollisionShape* shape     = nullptr;
    uint32_t          netId     = 0;     // dis is da PHYS id (NetId, or local id for client-only parts)
    bool              anchored  = false;
    bool              remote    = false; // someone else simulates it, we just follow (kinematic, mass 0)
    bool              isCharacter = false;
    float             capsuleHalfHeight = 0.f;

    // real mass/inertia, kept around because remote bodies run at mass 0
    float     mass = 0.f;
    btVector3 inertia = btVector3(0, 0, 0);

    Vector3 size = Vector3(1, 1, 1);
    float   friction    = 0.5f;
    float   restitution = 0.f;
    bool    canCollide  = true;

    // last pose/vel dat part and body AGREED on. part still matching = physics owns it
    CFrame  syncedCf;
    Vector3 syncedVel;
    Vector3 syncedRotVel;
    bool    hasSyncedCf = false;
    float feetOffset = 0.f; // root origin -> lowest absorbed limb, 0 = no limbs
};

// network pose history for one remote part. lives next to da bodies (not inside)
// so a body rebuild doesnt nuke it
struct NetSample {
    double Time;
    CFrame Cf;
};

struct NetTrack {
    std::deque<NetSample> Samples;
};

// what a freshly built body inherits from da one it replaces
struct BodySeed {
    bool        HasOld = false;
    btTransform Transform;
    btVector3   LinVel = btVector3(0, 0, 0);
    btVector3   AngVel = btVector3(0, 0, 0);
    bool        Remote = false;
};

struct AbsorbedInfo {
    uint32_t rootNetId;
    CFrame   localOffset;
};

// result of da downward ray under a character
struct FloorInfo {
    bool               hasFloor  = false;
    btCollisionObject* floorObj  = nullptr;
    Vector3            hitPoint  = Vector3::Zero();
    Vector3            hitNormal = Vector3::YAxis();
    float              distance  = 0.f;
    float              friction  = 0.5f;
    Vector3            floorVel  = Vector3::Zero();
    uint32_t           floorNetId = 0;
};
