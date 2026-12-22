/*
    SlateX - 2026
*/
#include "PhysicsWorld.hpp"
#include "PhysicsUtil.hpp"
#include "../FemkaDM/BasePart.hpp"
#include "../FemkaDM/WeldConstraint.hpp"
#include <algorithm>
#include <iostream>

using namespace PhysicsUtil;

uint32_t PhysicsWorld::ResolveRoot(uint32_t PartId, const std::unordered_map<uint32_t, uint32_t>& ParentOf) const {
    constexpr int kMaxChainDepth = 64;
    uint32_t Current = PartId;
    for (int i = 0; i < kMaxChainDepth; i++) {
        auto It = ParentOf.find(Current);
        if (It == ParentOf.end()) return Current;
        Current = It->second;
    }
    return Current;
}

// groups parts into weld clusters, one body per cluster. only clusters whose
// membership (or character status) changed get rebuilt - rebuilding recreates
// da body, so doing it every step used to look like fake teleports
void PhysicsWorld::SyncWeldedAssemblies(const std::unordered_map<uint32_t, BasePart*>& TrackedParts,
                                        const std::unordered_map<uint32_t, WeldConstraint*>& TrackedWelds,
                                        const std::unordered_set<uint32_t>& CharacterRootIds,
                                        const std::unordered_set<uint32_t>& RemoteIds,
                                        const std::vector<uint32_t>* OnlyIds) {
    if (!m_initialized) return;

    std::unordered_map<uint32_t, uint32_t> ParentOf;
    for (auto& [WeldId, Weld] : TrackedWelds) {
        if (!Weld->GetEnabled()) continue;
        auto Part0 = std::dynamic_pointer_cast<BasePart>(Weld->GetPart0());
        auto Part1 = std::dynamic_pointer_cast<BasePart>(Weld->GetPart1());
        if (!Part0 || !Part1) continue;
        ParentOf[Part1->GetPhysId()] = Part0->GetPhysId();
    }

    // true when dis cluster already has exactly da body it should have
    auto IsSettled = [&](uint32_t RootId, const std::vector<uint32_t>& Signature, bool IsCharacter) {
        auto SigIt  = m_clusterSignatures.find(RootId);
        auto CharIt = m_clusterWasCharacter.find(RootId);
        return SigIt != m_clusterSignatures.end() && SigIt->second == Signature
            && CharIt != m_clusterWasCharacter.end() && CharIt->second == IsCharacter;
    };

    // (re)builds da body of one cluster. Signature must be sorted
    auto BuildCluster = [&](uint32_t RootId, const std::vector<uint32_t>& Signature, bool IsCharacterNow) {
        auto RootIt = TrackedParts.find(RootId);
        if (RootIt == TrackedParts.end()) return;
        BasePart* RootPart = RootIt->second;

        // every member used to keep its own solo body alive next to da compound
        // dat ALSO contains its shape = invisible twin colliding wif everyting.
        // kill dem all, and wipe records dat pointed at some other (dead) root
        std::vector<BasePart*> AbsorbedParts;
        for (uint32_t MemberId : Signature) {
            if (MemberId == RootId) continue;

            auto MemberBody = m_bodies.find(MemberId);
            if (MemberBody != m_bodies.end()) {
                DestroyBody(&MemberBody->second);
                m_bodies.erase(MemberBody);
            }
            m_clusterSignatures.erase(MemberId);
            m_clusterWasCharacter.erase(MemberId);
            m_absorbed.erase(MemberId);
            m_netTracks.erase(MemberId);

            auto MIt = TrackedParts.find(MemberId);
            if (MIt != TrackedParts.end()) AbsorbedParts.push_back(MIt->second);
        }

        // carry motion + remote flag over from da body being replaced
        BodySeed Seed;
        Seed.Remote = RemoteIds.find(RootId) != RemoteIds.end();

        auto OldIt = m_bodies.find(RootId);
        if (OldIt != m_bodies.end()) {
            PhysicsBody& Old = OldIt->second;
            Seed.Remote = Old.remote;
            if (Old.rigidBody) {
                Seed.HasOld    = true;
                Seed.Transform = Old.rigidBody->getWorldTransform();
                Seed.LinVel    = Old.rigidBody->getLinearVelocity();
                Seed.AngVel    = Old.rigidBody->getAngularVelocity();
            }
            DestroyBody(&Old);
            m_bodies.erase(OldIt);
        }

        for (auto AIt = m_absorbed.begin(); AIt != m_absorbed.end();) {
            if (AIt->second.rootNetId == RootId) AIt = m_absorbed.erase(AIt);
            else ++AIt;
        }
        m_absorbed.erase(RootId);

        m_bodies[RootId] = BuildBody(RootPart, AbsorbedParts, IsCharacterNow, Seed);
        m_clusterSignatures[RootId]   = Signature;
        m_clusterWasCharacter[RootId] = IsCharacterNow;

        // standalone parts stay silent: a fountain spawning 4 parts a tick
        // used to write 4 console lines a tick, and a console write can stall
        if (IsCharacterNow || !AbsorbedParts.empty())
            std::cout << "[PhysicsWorld] built root Id=" << RootId
                      << (IsCharacterNow ? " (CHARACTER, " : " (compound, ")
                      << AbsorbedParts.size() << " children) remote=" << m_bodies[RootId].remote << "\n";
    };

    // NO WELDS and no leftover compounds: every part is its own cluster, so skip
    // da cluster map entirely (it allocated a vector per part per tick, on
    // 1600 parts dat was da whole assembly cost). only unsettled parts get built
    if (ParentOf.empty() && m_absorbed.empty()) {
        auto CheckOne = [&](uint32_t Id) {
            if (TrackedParts.find(Id) == TrackedParts.end()) return;
            bool IsCharacterNow = CharacterRootIds.find(Id) != CharacterRootIds.end();

            auto SigIt  = m_clusterSignatures.find(Id);
            auto CharIt = m_clusterWasCharacter.find(Id);
            if (SigIt != m_clusterSignatures.end() && SigIt->second.size() == 1 && SigIt->second[0] == Id
                && CharIt != m_clusterWasCharacter.end() && CharIt->second == IsCharacterNow)
                return;

            BuildCluster(Id, std::vector<uint32_t>{ Id }, IsCharacterNow);
        };

        // da service knows exactly which parts are new, so it hands us only
        // dose instead of making us scan thousands of settled ones
        if (OnlyIds) { for (uint32_t Id : *OnlyIds) CheckOne(Id); }
        else         { for (auto& [Id, Part] : TrackedParts) CheckOne(Id); }
        return;
    }

    std::unordered_map<uint32_t, std::vector<uint32_t>> Clusters;
    for (auto& [Id, Part] : TrackedParts)
        Clusters[ResolveRoot(Id, ParentOf)].push_back(Id);

    for (auto& [RootId, Members] : Clusters) {
        bool IsCharacterNow = CharacterRootIds.find(RootId) != CharacterRootIds.end();

        // lone part dat already has its body: skip da vector copy + sort
        if (Members.size() == 1 && IsSettled(RootId, Members, IsCharacterNow)) continue;

        std::vector<uint32_t> Signature = Members;
        std::sort(Signature.begin(), Signature.end());
        if (IsSettled(RootId, Signature, IsCharacterNow)) continue;

        BuildCluster(RootId, Signature, IsCharacterNow);
    }
}
