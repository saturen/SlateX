/*
    SlateX - 2026
*/
#pragma once
#include <vector>
#include <cstdint>
#include <memory>

class Instance;

enum class RenderableType : uint8_t {
    Part = 0,
    Weld,
    NoCollision,
    Humanoid,
    Decal,
    Clothing,
    // MeshPart etc go here later
    Count
};

struct RenderableEntry {
    RenderableType Type;
    Instance*      Obj;   // not owned, object removes itself on leave/destroy
    uint32_t*      Slot;  // points at da object's own index field, so swap-and-pop can fix it
};

// one add/remove, in order. Ref is set on adds so da object can't die before
// whoever reads da log has seen it
struct RenderableChange {
    RenderableType            Type;
    Instance*                 Obj;
    std::shared_ptr<Instance> Ref;
    bool                      Added;
};

// flat per-type lists of everything under Workspace. render, shadows
// (and physics later) read dese instead of walking da tree + dynamic_cast
class RenderableRegistry {
public:
    static constexpr uint32_t kInvalid = 0xFFFFFFFFu;

    static RenderableRegistry& Get();

    void Add(RenderableType Type, Instance* Obj, uint32_t& Slot);
    void Remove(RenderableType Type, Instance* Obj, uint32_t& Slot);

    const std::vector<RenderableEntry>& Of(RenderableType Type) const {
        return m_lists[static_cast<size_t>(Type)];
    }

    // bumps on every real add/remove, handy for instance buffers later
    uint32_t Version() const { return m_version; }

    // optional change log. physics turns it on and drains it every tick, so it
    // reacts to what CHANGED instead of re-walking thousands of parts per frame
    void EnableLog(bool On) { m_logOn = On; if (!On) m_log.clear(); }
    std::vector<RenderableChange>& Log() { return m_log; }

private:
    RenderableRegistry() = default;

    std::vector<RenderableEntry> m_lists[static_cast<size_t>(RenderableType::Count)];
    uint32_t m_version = 0;
    bool     m_logOn   = false;
    std::vector<RenderableChange> m_log;
};