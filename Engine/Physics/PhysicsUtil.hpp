/*
    SlateX - 2026
*/
#pragma once
#include "PhysicsTypes.hpp"
#include <chrono>

namespace PhysicsUtil {

inline btVector3 ToBt(const Vector3& v) { return btVector3(v.X, v.Y, v.Z); }
inline Vector3   FromBt(const btVector3& v) { return Vector3(v.x(), v.y(), v.z()); }

inline btTransform ToBt(const CFrame& Cf) {
    btTransform T;
    T.setOrigin(ToBt(Cf.Position));
    T.setBasis(btMatrix3x3(
        Cf.R[0], Cf.R[1], Cf.R[2],
        Cf.R[3], Cf.R[4], Cf.R[5],
        Cf.R[6], Cf.R[7], Cf.R[8]
    ));
    return T;
}

inline CFrame FromBt(const btTransform& T) {
    const btMatrix3x3& M = T.getBasis();
    float R[9] = {
        M[0].x(), M[0].y(), M[0].z(),
        M[1].x(), M[1].y(), M[1].z(),
        M[2].x(), M[2].y(), M[2].z(),
    };
    return CFrame(FromBt(T.getOrigin()), R);
}

inline CFrame LerpCFrame(const CFrame& A, const CFrame& B, float T) {
    T = T < 0.f ? 0.f : (T > 1.f ? 1.f : T);
    Vector3 Pos = A.Position + (B.Position - A.Position) * T;

    btMatrix3x3 MatA(A.R[0], A.R[1], A.R[2], A.R[3], A.R[4], A.R[5], A.R[6], A.R[7], A.R[8]);
    btMatrix3x3 MatB(B.R[0], B.R[1], B.R[2], B.R[3], B.R[4], B.R[5], B.R[6], B.R[7], B.R[8]);
    btQuaternion QA, QB;
    MatA.getRotation(QA);
    MatB.getRotation(QB);
    btMatrix3x3 MatOut(QA.slerp(QB, T));

    float R[9] = {
        MatOut[0].x(), MatOut[0].y(), MatOut[0].z(),
        MatOut[1].x(), MatOut[1].y(), MatOut[1].z(),
        MatOut[2].x(), MatOut[2].y(), MatOut[2].z(),
    };
    return CFrame(Pos, R);
}

inline double NowSec() {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// free fall hits ~75 studs/s, dat's 1.26 studs per 1/60 step - enough to skip
// through a 1 stud baseplate. CCD arms once per-step motion passes da threshold
inline void EnableBodyCcd(btRigidBody* Rb) {
    Rb->setCcdMotionThreshold(0.4f);
    Rb->setCcdSweptSphereRadius(0.25f);
}

// motion state first (dat's what bullet syncs after a step), raw transform as fallback
inline CFrame BodyPose(const PhysicsBody& B) {
    btTransform T;
    if (B.rigidBody->getMotionState())
        B.rigidBody->getMotionState()->getWorldTransform(T);
    else
        T = B.rigidBody->getWorldTransform();
    return FromBt(T);
}

inline void SetBodyPose(btRigidBody* Rb, const CFrame& Cf) {
    btTransform T = ToBt(Cf);
    Rb->setWorldTransform(T);
    if (Rb->getMotionState())
        Rb->getMotionState()->setWorldTransform(T);
}

class IgnoreBodyRayCallback : public btCollisionWorld::ClosestRayResultCallback {
public:
    IgnoreBodyRayCallback(const btVector3& From, const btVector3& To, const btCollisionObject* Ignore)
        : btCollisionWorld::ClosestRayResultCallback(From, To), m_ignore(Ignore) {}

    bool needsCollision(btBroadphaseProxy* Proxy0) const override {
        if (Proxy0->m_clientObject == m_ignore) return false;
        return btCollisionWorld::ClosestRayResultCallback::needsCollision(Proxy0);
    }

private:
    const btCollisionObject* m_ignore;
};

} // namespace PhysicsUtil
