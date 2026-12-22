/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <cstdint>
#include <unordered_map>
#include "../../Network/Shared/Signal.hpp"

class Instance;
using InstanceRef  = std::shared_ptr<Instance>;
using InstanceWeak = std::weak_ptr<Instance>;

enum class FilterMode : uint32_t {
    Server = 0,  // server only
    Shared = 1,  // client/server (ownership check)
    Client = 2,  // client only
};

// base class for everything in the datamodel tree
// da fuck you doing, dont instantiate this directly
class Instance : public std::enable_shared_from_this<Instance> {
public:
    explicit Instance(const std::string& ClassName);
    virtual ~Instance();

    // --- properties ---

    const std::string& GetClassName() const { return m_className; }
    const std::string& GetName()      const { return m_name; }
    void                SetName(const std::string& Name);

    // virtual IsA — overridden in every subclass, walks da whole chain
    virtual bool IsA(const std::string& ClassName) const;

    // --- network ---

    uint32_t   GetNetId() const { return m_netId; }
    void       SetNetId(uint32_t id);

    // reverse lookup — needed for deserializing InstanceRef arguments
    // in NetworkEvent (see Network/Shared/LuaArgSerializer)
    static InstanceRef FindByNetId(uint32_t id);
    FilterMode GetFilterMode() const { return m_filterMode; }
    void       SetFilterMode(FilterMode m) { m_filterMode = m; }

    // nullptr = server owns it, otherwise da owning Player (no Player class
    // yet, so for now this just accepts any Instance — restrict to Player
    // once that class exists). this is groundwork only, nothing enforces
    // who's actually allowed to write what based on this yet
    InstanceRef GetNetworkOwner() const { return m_networkOwner; }
    void        SetNetworkOwner(InstanceRef Owner) {
        m_networkOwner = Owner;
        NotifyChanged("NetworkOwner");
    }

    // --- tree traversal ---

    InstanceRef GetParent() const { return m_parent.lock(); }
    void        SetParent(InstanceRef NewParent);

    // returns direct children
    std::vector<InstanceRef> GetChildren() const;

    // returns all descendants recursively
    std::vector<InstanceRef> GetDescendants() const;

    // finds direct child by name, recursive if you ask nicely
    InstanceRef FindFirstChild(const std::string& Name, bool Recursive = false) const;

    // finds first child whose ClassName matches exactly
    InstanceRef FindFirstChildOfClass(const std::string& ClassName) const;

    // finds first child that IsA given class
    InstanceRef FindFirstChildWhichIsA(const std::string& ClassName) const;

    // walks up the tree looking for ancestor by name
    InstanceRef FindFirstAncestor(const std::string& Name) const;
    InstanceRef FindFirstAncestorWhichIsA(const std::string& ClassName) const;

    // full path like "Workspace.Model.Part"
    std::string GetFullName() const;

    // waits until child with given name shows up — actual yield/timeout
    // logic lives Lua-side now (Instance:WaitForChild, see LuaVM.cpp), this
    // is just da C++ bookkeeping bit it calls into for da slow path
    void RegisterChildWaiter(const std::string& Name, uint64_t RequestId) {
        m_childWaiters[Name].push_back(RequestId);
    }

    // --- hierarchy checks ---

    bool IsDescendantOf(const Instance* Ancestor) const;
    bool IsAncestorOf(const Instance* Descendant) const;

    // --- lifecycle ---

    // nukes this instance and all children, sets parent to nil
    // da proper way to delete things
    void Destroy();

    // deep copy of this instance and all archivable descendants
    InstanceRef Clone() const;

    // destroys all children, leaves this instance alive
    void ClearAllChildren();

    bool IsDestroyed() const { return m_destroyed; }
    bool IsDestroying() const { return m_destroying; }

    // --- cant change (see Replicator::CanClientChangeProperty) ---

    bool IsPropertyLocked(const std::string& Prop) const;
    void LockProperty(const std::string& Prop);
    void UnlockProperty(const std::string& Prop);

    // --- children management (internal, not really for scripts) ---

    void AddChild(InstanceRef Child);
    void RemoveChild(Instance* Child);

    void SetWorkspaceLive(bool Live) {
        m_isWorkspaceRoot = Live;
        SetInWorkspace(Live);
    }

    // --- events ---

    // fires when a direct child is added — returns a Signal so scripts
    // can :Connect/:DoOnce/:Wait just like PropertyChanged below
    Signal& ChildAddedSignal();

    // fires when a direct child is removed
    Signal& ChildRemovedSignal();

    // fires when any descendant is added
    std::function<void(InstanceRef)> DescendantAdded;

    // fires when any descendant is about to be removed
    std::function<void(InstanceRef)> DescendantRemoving;

    // fires when parent or any ancestor changes
    std::function<void(InstanceRef, InstanceRef)> AncestryChanged;

    // fires right before Destroy() nukes this instance
    std::function<void()> Destroying;

    // fires when any property changes — gives you the property name
    std::function<void(const std::string&)> Changed;

    // matches real Roblox's Instance:GetPropertyChangedSignal(name),
    // just named PropertyChanged here. Fires wif NO args, same as da
    // real ting — read da property yourself in da handler (`obj.Name`),
    // dont expect da new value handed to ya. Kept it dis way on purpose:
    // NotifyChanged gets called from plain C++ setters all over da
    // engine, nowhere near any sol::this_state, so dere's no lua_State
    // sitting around at dat call site to build a proper sol::object
    // from widout reaching Engine code across into Runtime/LuaVM for
    // da main state (which Engine deliberately doesnt know about, see
    // LuaVM.hpp's own comment on why it lives in Runtime and not here).
    // Lazily creates da Signal on first call — same Signal instance
    // gets returned every time for da same PropName, so multiple
    // :SetConnection() calls all land on da same one
    Signal& PropertyChanged(const std::string& PropName) {
        auto& Ptr = m_propertyChangedSignals[PropName];
        if (!Ptr) Ptr = std::make_shared<Signal>();
        return *Ptr;
    }

    // --- hooks for Replicator (filled in by it, via WatchInstance) ---

    std::function<void(const std::string&)> OnChanged;
    std::function<void(InstanceRef)>        OnChildAdded;
    std::function<void(InstanceRef)>        OnChildRemoved;
    std::function<void(InstanceRef)>        OnDestroyed;

protected:
    std::string m_className;
    std::string m_name;
    uint32_t    m_netId      = 0;
    FilterMode  m_filterMode = FilterMode::Shared;
    bool        m_archivable = true;
    bool        m_destroyed  = false;
    bool        m_destroying = false; // destroyed but not yet nuked

    InstanceWeak              m_parent;
    std::vector<InstanceRef>  m_children;
    std::vector<std::string>  m_lockedProps;
    InstanceRef                m_networkOwner; // nullptr = server

    // name -> pending WaitForChild request ids, resolved in AddChild
    std::unordered_map<std::string, std::vector<uint64_t>> m_childWaiters;

    // lazily populated by PropertyChanged() — shared_ptr, not a plain
    // Signal, so da reference PropertyChanged() hands back stays valid
    // even if da map itself rehashes/reallocates later
    std::unordered_map<std::string, std::shared_ptr<Signal>> m_propertyChangedSignals;

    // lazily populated by ChildAddedSignal()/ChildRemovedSignal()
    std::shared_ptr<Signal> m_childAddedSignal;
    std::shared_ptr<Signal> m_childRemovedSignal;

    // called by subclasses to fire Changed event
    void NotifyChanged(const std::string& PropName);

    // deep copy implementation — subclasses override to copy their own props
    virtual InstanceRef CloneImpl() const;

    bool m_inWorkspace     = false;
    bool m_isWorkspaceRoot = false; 

    virtual void OnWorkspaceEnter() {}
    virtual void OnWorkspaceLeave() {}

private:
    // fires DescendantAdded up the ancestor chain
    void FireDescendantAdded(InstanceRef Descendant);

    // fires DescendantRemoving up the ancestor chain
    void FireDescendantRemoving(InstanceRef Descendant);

    void SetInWorkspace(bool In);
};