/*
    SlateX - 2026
*/
#include "PhysicsWorld.hpp"
#include "PhysicsUtil.hpp"
#include "../FemkaDM/BasePart.hpp"
#include "../FemkaDM/WeldConstraint.hpp"
#include "../FemkaDM/NoCollisionConstraint.hpp"
#include <iostream>
#include <unordered_set>

using namespace PhysicsUtil;

PhysicsWorld::PhysicsWorld() = default;
PhysicsWorld::~PhysicsWorld() { Shutdown(); }

void PhysicsWorld::Init(float gravity) {
    if (m_initialized) return;
    m_gravity = gravity;

    m_collisionConfig = std::make_unique<btDefaultCollisionConfiguration>();
    m_dispatcher      = std::make_unique<btCollisionDispatcher>(m_collisionConfig.get());
    m_broadphase      = std::make_unique<btDbvtBroadphase>();
    m_solver          = std::make_unique<btSequentialImpulseConstraintSolver>();
    m_world           = std::make_unique<btDiscreteDynamicsWorld>(
        m_dispatcher.get(), m_broadphase.get(), m_solver.get(), m_collisionConfig.get());

    m_world->setGravity(btVector3(0.f, m_gravity, 0.f));
    m_world->getSolverInfo().m_numIterations = kSolverIterations;

    m_pairFilter = std::make_unique<PairFilter>();
    m_pairFilter->owner = this;
    m_broadphase->getOverlappingPairCache()->setOverlapFilterCallback(m_pairFilter.get());

    m_initialized = true;
    std::cout << "[PhysicsWorld] Initialized, gravity=" << m_gravity << "\n";
}

void PhysicsWorld::Shutdown() {
    if (!m_initialized) return;

    for (auto& [Id, Body] : m_bodies) DestroyBody(&Body);
    m_bodies.clear();
    FlushRetiredBodies();

    m_absorbed.clear();
    m_netTracks.clear();
    m_remoteBodies.clear();
    m_activeTracks.clear();
    m_clusterSignatures.clear();
    m_clusterWasCharacter.clear();
    m_excludedPairs.clear();
    m_compoundChildMap.clear();

    m_world.reset();
    m_solver.reset();
    m_broadphase.reset();
    m_dispatcher.reset();
    m_collisionConfig.reset();
    m_pairFilter.reset();

    m_initialized = false;
    std::cout << "[PhysicsWorld] Shutdown\n";
}

void PhysicsWorld::SetGravity(float g) {
    m_gravity = g;
    if (m_world) m_world->setGravity(btVector3(0.f, g, 0.f));
}

bool PhysicsWorld::Step(float dt) {
    if (!m_initialized) return false;
    m_world->stepSimulation(dt, 1, dt);

    // manifolds were just rebuilt for da current world, so nothing references da
    // parked bodies anymore. deleting any earlier = freed shapes under live
    // manifolds (da old SXS dynamic_cast crash)
    FlushRetiredBodies();
    return true;
}

PhysicsWorld::Stats PhysicsWorld::GetStats() const {
    Stats S;
    for (auto& [Id, Body] : m_bodies) {
        if (!Body.rigidBody) continue;
        S.Total++;
        if (Body.anchored) S.Anchored++;
        else if (Body.remote) S.Remote++;
        else if (Body.rigidBody->isActive()) S.Active++;
    }
    return S;
}

void PhysicsWorld::DestroyBody(PhysicsBody* Body) {
    if (!Body->rigidBody) return;

    // sleeping neighbours dont wake up when da thing dey rest on vanishes,
    // dey just stay frozen in da air. wake everyting touching us first
    int NumManifolds = m_dispatcher->getNumManifolds();
    for (int i = 0; i < NumManifolds; i++) {
        btPersistentManifold* M = m_dispatcher->getManifoldByIndexInternal(i);
        if (M->getNumContacts() == 0) continue;
        auto* B0 = const_cast<btCollisionObject*>(static_cast<const btCollisionObject*>(M->getBody0()));
        auto* B1 = const_cast<btCollisionObject*>(static_cast<const btCollisionObject*>(M->getBody1()));
        if (B0 == Body->rigidBody) B1->activate(true);
        else if (B1 == Body->rigidBody) B0->activate(true);
    }

    // out of da world now, actual delete one step later - see Step()
    m_world->removeRigidBody(Body->rigidBody);

    RetiredBody R;
    R.Rb    = Body->rigidBody;
    R.Ms    = static_cast<btDefaultMotionState*>(Body->rigidBody->getMotionState());
    R.Shape = Body->shape;
    m_retired.push_back(R);

    m_compoundChildMap.erase(Body->netId);
    m_remoteBodies.erase(Body->netId);
    m_activeTracks.erase(Body->netId);

    Body->rigidBody = nullptr;
    Body->shape     = nullptr;
}

void PhysicsWorld::FlushRetiredBodies() {
    for (auto& R : m_retired) {
        // children first, den compound, den body
        if (R.Shape && R.Shape->getShapeType() == COMPOUND_SHAPE_PROXYTYPE) {
            auto* Compound = static_cast<btCompoundShape*>(R.Shape);
            for (int i = 0; i < Compound->getNumChildShapes(); i++)
                delete Compound->getChildShape(i);
        }
        delete R.Shape;
        delete R.Ms;
        delete R.Rb;
    }
    m_retired.clear();
}

float PhysicsWorld::RaycastDown(const Vector3& Origin, float MaxDistance, uint32_t IgnoreId) const {
    if (!m_initialized || MaxDistance <= 0.f) return -1.f;

    btVector3 From = ToBt(Origin);
    btVector3 To   = From + btVector3(0.f, -MaxDistance, 0.f);

    const btCollisionObject* IgnoreObj = nullptr;
    auto It = m_bodies.find(IgnoreId);
    if (It != m_bodies.end()) IgnoreObj = It->second.rigidBody;

    IgnoreBodyRayCallback Callback(From, To, IgnoreObj);
    m_world->rayTest(From, To, Callback);

    if (!Callback.hasHit()) return -1.f;
    return Origin.Distance(FromBt(Callback.m_hitPointWorld));
}

void PhysicsWorld::GetTouchingPairs(std::vector<std::pair<uint32_t, uint32_t>>& Out) const {
    Out.clear();
    if (!m_initialized || !m_dispatcher) return;

    int NumManifolds = m_dispatcher->getNumManifolds();
    for (int i = 0; i < NumManifolds; i++) {
        btPersistentManifold* Manifold = m_dispatcher->getManifoldByIndexInternal(i);
        if (!Manifold || Manifold->getNumContacts() == 0) continue;

        const btCollisionObject* ObjA = static_cast<const btCollisionObject*>(Manifold->getBody0());
        const btCollisionObject* ObjB = static_cast<const btCollisionObject*>(Manifold->getBody1());
        if (!ObjA || !ObjB) continue;

        uint32_t IdA = static_cast<uint32_t>(ObjA->getUserIndex());
        uint32_t IdB = static_cast<uint32_t>(ObjB->getUserIndex());
        if (IdA == 0 || IdB == 0) continue;

        const btCollisionShape* ShapeA = ObjA->getCollisionShape();
        const btCollisionShape* ShapeB = ObjB->getCollisionShape();
        if (!ShapeA || !ShapeB) continue;

        // type tags, NOT dynamic_cast - rtti on a retired shape killed SXS once
        bool CompoundA = ShapeA->getShapeType() == COMPOUND_SHAPE_PROXYTYPE;
        bool CompoundB = ShapeB->getShapeType() == COMPOUND_SHAPE_PROXYTYPE;

        if (!CompoundA && !CompoundB) {
            Out.emplace_back(IdA, IdB);
            continue;
        }

        std::unordered_set<uint64_t> SeenThisManifold;
        for (int j = 0; j < Manifold->getNumContacts(); j++) {
            const btManifoldPoint& Pt = Manifold->getContactPoint(j);

            uint32_t ResA = IdA;
            if (CompoundA) {
                auto RI = m_compoundChildMap.find(IdA);
                if (RI != m_compoundChildMap.end()) {
                    auto CI = RI->second.find(Pt.m_partId0);
                    if (CI != RI->second.end()) ResA = CI->second;
                }
            }

            uint32_t ResB = IdB;
            if (CompoundB) {
                auto RI = m_compoundChildMap.find(IdB);
                if (RI != m_compoundChildMap.end()) {
                    auto CI = RI->second.find(Pt.m_partId1);
                    if (CI != RI->second.end()) ResB = CI->second;
                }
            }

            if (SeenThisManifold.insert(MakePairKey(ResA, ResB)).second)
                Out.emplace_back(ResA, ResB);
        }
    }
}

bool PhysicsWorld::PairFilter::needBroadphaseCollision(btBroadphaseProxy* proxy0, btBroadphaseProxy* proxy1) const {
    bool DefaultCollides = (proxy0->m_collisionFilterGroup & proxy1->m_collisionFilterMask) != 0
                         && (proxy1->m_collisionFilterGroup & proxy0->m_collisionFilterMask) != 0;
    if (!DefaultCollides) return false;
    if (!owner) return true;

    auto* Obj0 = static_cast<btCollisionObject*>(proxy0->m_clientObject);
    auto* Obj1 = static_cast<btCollisionObject*>(proxy1->m_clientObject);
    if (!Obj0 || !Obj1) return true;

    uint32_t Id0 = static_cast<uint32_t>(Obj0->getUserIndex());
    uint32_t Id1 = static_cast<uint32_t>(Obj1->getUserIndex());
    if (Id0 == 0 || Id1 == 0) return true;

    return owner->m_excludedPairs.find(MakePairKey(Id0, Id1)) == owner->m_excludedPairs.end();
}

void PhysicsWorld::SyncNoCollisions(const std::unordered_map<uint32_t, WeldConstraint*>& TrackedWelds,
                                    const std::unordered_map<uint32_t, NoCollisionConstraint*>& TrackedNoCollisions) {
    if (!m_initialized) return;

    std::unordered_set<uint64_t> Desired;

    // welded parts never collide with each other, nocollision constraints same deal
    auto AddPair = [&Desired](const InstanceRef& A, const InstanceRef& B) {
        auto Part0 = std::dynamic_pointer_cast<BasePart>(A);
        auto Part1 = std::dynamic_pointer_cast<BasePart>(B);
        if (!Part0 || !Part1) return;
        Desired.insert(MakePairKey(Part0->GetPhysId(), Part1->GetPhysId()));
    };

    for (auto& [Id, Weld] : TrackedWelds)
        if (Weld->GetEnabled()) AddPair(Weld->GetPart0(), Weld->GetPart1());

    for (auto& [Id, Nc] : TrackedNoCollisions)
        if (Nc->GetEnabled()) AddPair(Nc->GetPart0(), Nc->GetPart1());

    m_excludedPairs = std::move(Desired);
}
