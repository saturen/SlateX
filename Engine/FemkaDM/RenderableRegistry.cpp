/*
    SlateX - 2026
*/
#include "RenderableRegistry.hpp"
#include "Instance.hpp"

RenderableRegistry& RenderableRegistry::Get() {
    // leaked on purpose — parts can die during static teardown, after
    // a normal static would already be gone
    static RenderableRegistry* Instance = new RenderableRegistry();
    return *Instance;
}

void RenderableRegistry::Add(RenderableType Type, Instance* Obj, uint32_t& Slot) {
    if (Slot != kInvalid) return; // already in

    auto& List = m_lists[static_cast<size_t>(Type)];
    Slot = static_cast<uint32_t>(List.size());
    List.push_back({ Type, Obj, &Slot });
    m_version++;
    if (m_logOn) m_log.push_back({ Type, Obj, Obj->weak_from_this().lock(), true });
}

void RenderableRegistry::Remove(RenderableType Type, Instance* Obj, uint32_t& Slot) {
    if (Slot == kInvalid) return;

    auto& List = m_lists[static_cast<size_t>(Type)];
    if (Slot >= List.size() || List[Slot].Obj != Obj) {
        Slot = kInvalid; // stale slot, nothing to pop
        return;
    }

    // swap-and-pop, then fix da moved entry's own index
    uint32_t Last = static_cast<uint32_t>(List.size() - 1);
    if (Slot != Last) {
        List[Slot] = List[Last];
        *List[Slot].Slot = Slot;
    }
    List.pop_back();
    Slot = kInvalid;
    m_version++;
    if (m_logOn) m_log.push_back({ Type, Obj, nullptr, false });
}