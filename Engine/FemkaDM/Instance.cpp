/*
    SlateX - 2026
*/
#include "Instance.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include <algorithm>
#include <sstream>

Instance::Instance(const std::string& ClassName)
    : m_className(ClassName)
    , m_name(ClassName) {
}

Instance::~Instance() {
    // с owning m_children (shared_ptr) деструктор и так не вызовется,
    // пока родитель нас держит — отдельная отвязка тут не нужна
}

// --- NetworkOwner reflection registration ---
// registered straight here, not through SLATE_CLASS_BEGIN/END — Instance
// itself never gets a factory (nothing ever does Instance.new("Instance")),
// just needs da one property visible to da chain-walk in LuaVM's
// InstanceIndex/InstanceNewIndex. baseClassName empty on purpose, dis is
// where da chain stops.
static bool __slate_register_Instance_props = [] {
    ClassDescriptor Desc;
    Desc.className     = "Instance";
    Desc.baseClassName = "";
    Desc.members.push_back(MakeProperty<Instance>(
        "NetworkOwner", &Instance::GetNetworkOwner, &Instance::SetNetworkOwner,
        /*replicated=*/true, /*serverOnly=*/true));
    ClassRegistry::Get().Register(std::move(Desc));
    return true;
}();

// --- NetId registry ---
// статика на файл, не на класс — чтобы не тащить unordered_map в каждый .o,
// который инклюдит Instance.hpp

static std::unordered_map<uint32_t, InstanceWeak> g_netIdRegistry;

void Instance::SetNetId(uint32_t id) {
    // снимаем себя со старого id, если был
    if (m_netId != 0) {
        auto it = g_netIdRegistry.find(m_netId);
        if (it != g_netIdRegistry.end())
            g_netIdRegistry.erase(it);
    }

    m_netId = id;

    if (id != 0)
        g_netIdRegistry[id] = weak_from_this();
}

InstanceRef Instance::FindByNetId(uint32_t id) {
    auto it = g_netIdRegistry.find(id);
    if (it == g_netIdRegistry.end()) return nullptr;
    return it->second.lock();
}

// --- SetName ---

void Instance::SetName(const std::string& Name) {
    m_name = Name;
    NotifyChanged("Name");
}

// --- SetParent ---

void Instance::SetParent(InstanceRef Parent) {
    if (m_destroyed) return;

    auto OldParent = m_parent.lock();

    // detach from old parent
    if (OldParent)
        OldParent->RemoveChild(this);

    m_parent = Parent ? Parent : InstanceWeak{};

    SetInWorkspace(m_isWorkspaceRoot || (Parent && Parent->m_inWorkspace));

    // attach to new parent
    if (Parent)
        Parent->AddChild(shared_from_this());

    NotifyChanged("Parent");

    // fire ancestry changed on self and all descendants
    auto Self = shared_from_this();
    if (AncestryChanged) AncestryChanged(Self, Parent);
}

// --- AddChild / RemoveChild ---

void Instance::AddChild(InstanceRef Child) {
    m_children.push_back(Child);

    if (OnChildAdded) OnChildAdded(Child); // Replicator: InstanceAdded over da network
    FireDescendantAdded(Child);

    auto& Lua = KakaScheduler::Get().GetLua();
    sol::object ChildObj = ClassRegistry::Get().Push(Child, Lua.lua_state());
    ChildAddedSignal().Fire({ChildObj});

    auto It = m_childWaiters.find(Child->GetName());
    if (It != m_childWaiters.end()) {
        sol::object Pushed = ClassRegistry::Get().Push(Child, Lua.lua_state());
        for (uint64_t Id : It->second)
            KakaScheduler::Get().FulfillRequest(Id, { Pushed });
        m_childWaiters.erase(It);
    }
}

void Instance::RemoveChild(Instance* Child) {
    InstanceRef Removed;

    m_children.erase(
        std::remove_if(m_children.begin(), m_children.end(),
            [&](const InstanceRef& C) {
                if (C.get() == Child) {
                    Removed = C;
                    return true;
                }
                return false;
            }),
        m_children.end()
    );

    if (Removed) {
        FireDescendantRemoving(Removed);
        if (OnChildRemoved) OnChildRemoved(Removed); // Replicator: InstanceRemoved по сети

        auto& Lua = KakaScheduler::Get().GetLua();
        sol::object RemovedObj = ClassRegistry::Get().Push(Removed, Lua.lua_state());
        ChildRemovedSignal().Fire({RemovedObj});
    }
}

// --- GetChildren ---

std::vector<InstanceRef> Instance::GetChildren() const {
    return m_children;
}

// --- GetDescendants ---

std::vector<InstanceRef> Instance::GetDescendants() const {
    std::vector<InstanceRef> Out;
    for (const auto& Child : m_children) {
        Out.push_back(Child);
        auto Sub = Child->GetDescendants();
        Out.insert(Out.end(), Sub.begin(), Sub.end());
    }
    return Out;
}

// --- FindFirstChild ---

InstanceRef Instance::FindFirstChild(const std::string& Name, bool Recursive) const {
    for (const auto& Child : m_children) {
        if (Child->m_name == Name) return Child;
        if (Recursive) {
            auto Found = Child->FindFirstChild(Name, true);
            if (Found) return Found;
        }
    }
    return nullptr;
}

// --- FindFirstChildOfClass ---

InstanceRef Instance::FindFirstChildOfClass(const std::string& ClassName) const {
    for (const auto& Child : m_children) {
        if (Child->m_className == ClassName) return Child;
    }
    return nullptr;
}

// --- FindFirstChildWhichIsA ---

InstanceRef Instance::FindFirstChildWhichIsA(const std::string& ClassName) const {
    for (const auto& Child : m_children) {
        if (Child->IsA(ClassName)) return Child;
    }
    return nullptr;
}

// --- FindFirstAncestor ---

InstanceRef Instance::FindFirstAncestor(const std::string& Name) const {
    auto Current = m_parent.lock();
    while (Current) {
        if (Current->m_name == Name) return Current;
        Current = Current->m_parent.lock();
    }
    return nullptr;
}

// --- FindFirstAncestorWhichIsA ---

InstanceRef Instance::FindFirstAncestorWhichIsA(const std::string& ClassName) const {
    auto Current = m_parent.lock();
    while (Current) {
        if (Current->IsA(ClassName)) return Current;
        Current = Current->m_parent.lock();
    }
    return nullptr;
}

// --- GetFullName ---

std::string Instance::GetFullName() const {
    auto Parent = m_parent.lock();
    if (!Parent) return m_name;
    return Parent->GetFullName() + "." + m_name;
}

// --- WaitForChild --- see RegisterChildWaiter (Instance.hpp) and
// Instance:WaitForChild (LuaVM.cpp) for da actual yield/timeout logic

// --- IsDescendantOf / IsAncestorOf ---

bool Instance::IsDescendantOf(const Instance* Ancestor) const {
    auto Current = m_parent.lock();
    while (Current) {
        if (Current.get() == Ancestor) return true;
        Current = Current->m_parent.lock();
    }
    return false;
}

bool Instance::IsAncestorOf(const Instance* Descendant) const {
    return Descendant->IsDescendantOf(this);
}

// --- IsA ---

bool Instance::IsA(const std::string& ClassName) const {
    // base implementation — only checks own class
    // subclasses override this to include their parents
    return m_className == ClassName || ClassName == "Instance";
}

// --- IsPropertyLocked / LockProperty / UnlockProperty ---
// см. Replicator::CanClientChangeProperty — залоченные свойства
// клиент не может менять напрямую, только сервер

bool Instance::IsPropertyLocked(const std::string& Prop) const {
    return std::find(m_lockedProps.begin(), m_lockedProps.end(), Prop) != m_lockedProps.end();
}

void Instance::LockProperty(const std::string& Prop) {
    if (!IsPropertyLocked(Prop))
        m_lockedProps.push_back(Prop);
}

void Instance::UnlockProperty(const std::string& Prop) {
    m_lockedProps.erase(
        std::remove(m_lockedProps.begin(), m_lockedProps.end(), Prop),
        m_lockedProps.end()
    );
}

// --- Destroy ---

void Instance::Destroy() {
    if (m_destroying) return;
    m_destroying = true;

    auto self = shared_from_this();

    if (Destroying) Destroying();

    if (m_inWorkspace && !m_isWorkspaceRoot)
        SetInWorkspace(false);

    if (OnDestroyed) OnDestroyed(self);

    auto Children = GetChildren();
    for (auto& Child : Children) {
        if (Child) Child->Destroy();
    }

    auto Parent = m_parent.lock();
    if (Parent) {
        Parent->RemoveChild(this);
    }
    m_parent.reset();
    DescendantAdded    = nullptr;
    DescendantRemoving = nullptr;
    AncestryChanged    = nullptr;
    Destroying         = nullptr;
    Changed            = nullptr;
    OnChanged          = nullptr;
    OnChildAdded       = nullptr;
    OnChildRemoved     = nullptr;
    OnDestroyed        = nullptr;

    m_childAddedSignal.reset();
    m_childRemovedSignal.reset();

    m_networkOwner     = nullptr;
    m_destroyed        = true;
}

// --- Clone ---

// naive getLua->setLua prop copy leaves InstanceRef props aimed at da ORIGINAL
// (a cloned rig's welds would weld da template, not da clone) — remap refs
static void CloneRemapRefs(InstanceRef Copy,
                           const std::unordered_map<Instance*, InstanceRef>& OrigToCopy) {
    auto& Lua = KakaScheduler::Get().GetLua();
    std::string ClassName = Copy->GetClassName();
    while (!ClassName.empty()) {
        const ClassDescriptor* Desc = ClassRegistry::Get().Find(ClassName);
        if (!Desc) break;
        for (auto& M : Desc->members) {
            if (M.type != PropType::InstanceRef_ || !M.getLua || !M.setLua) continue;
            sol::object Val = M.getLua(Copy.get(), Lua.lua_state());
            if (!Val.is<Instance*>()) continue;
            auto It = OrigToCopy.find(Val.as<Instance*>());
            if (It == OrigToCopy.end()) continue;
            M.setLua(Copy.get(), ClassRegistry::Get().Push(It->second, Lua.lua_state()));
        }
        ClassName = Desc->baseClassName;
    }
}

InstanceRef Instance::Clone() const {
    if (!m_archivable) return nullptr;
    return CloneImpl();
}

InstanceRef Instance::CloneImpl() const {
    std::unordered_map<Instance*, InstanceRef> OrigToCopy;

    std::function<InstanceRef(const Instance&)> CloneTree;
    CloneTree = [&](const Instance& Src) -> InstanceRef {
        auto Copy = ClassRegistry::Get().Create(Src.m_className);
        if (!Copy) Copy = std::make_shared<Instance>(Src.m_className);
        Copy->m_name       = Src.m_name;
        Copy->m_archivable = Src.m_archivable;
        Copy->m_filterMode = Src.m_filterMode;
        Copy->m_lockedProps = Src.m_lockedProps;
        OrigToCopy[const_cast<Instance*>(&Src)] = Copy;

        auto& Lua = KakaScheduler::Get().GetLua();
        std::string ClassName = Src.m_className;
        while (!ClassName.empty()) {
            const ClassDescriptor* Desc = ClassRegistry::Get().Find(ClassName);
            if (!Desc) break;
            for (auto& M : Desc->members) {
                if (!M.getLua || !M.setLua) continue;
                sol::object Val = M.getLua(const_cast<Instance*>(&Src), Lua.lua_state());
                M.setLua(Copy.get(), Val);
            }
            ClassName = Desc->baseClassName;
        }

        for (const auto& Child : Src.m_children) {
            if (!Child->m_archivable) continue;
            auto ChildCopy = CloneTree(*Child);
            if (ChildCopy) ChildCopy->SetParent(Copy);
        }
        return Copy;
    };

    InstanceRef Root = CloneTree(*this);
    if (!Root) return nullptr;

    for (auto& [OrigPtr, CopyRef] : OrigToCopy)
        CloneRemapRefs(CopyRef, OrigToCopy);
    return Root;
}

// --- ClearAllChildren ---

void Instance::ClearAllChildren() {
    auto Children = GetChildren();
    for (auto& Child : Children)
        Child->Destroy();
}

// --- NotifyChanged ---

void Instance::NotifyChanged(const std::string& PropName) {
    if (Changed)   Changed(PropName);
    if (OnChanged) OnChanged(PropName); // Replicator: InstanceChanged по сети

    // only fire if somebody actually called PropertyChanged(PropName)
    // at some point — no reason to touch da map otherwise (dis runs
    // on EVERY single property write, engine-wide)
    auto It = m_propertyChangedSignals.find(PropName);
    if (It != m_propertyChangedSignals.end())
        It->second->Fire({});
}

// --- ChildAddedSignal / ChildRemovedSignal ---

Signal& Instance::ChildAddedSignal() {
    if (!m_childAddedSignal)
        m_childAddedSignal = std::make_shared<Signal>();
    return *m_childAddedSignal;
}

Signal& Instance::ChildRemovedSignal() {
    if (!m_childRemovedSignal)
        m_childRemovedSignal = std::make_shared<Signal>();
    return *m_childRemovedSignal;
}

// --- FireDescendantAdded / FireDescendantRemoving ---

void Instance::FireDescendantAdded(InstanceRef Descendant) {
    if (DescendantAdded) DescendantAdded(Descendant);

    // propagate up the tree
    auto Parent = m_parent.lock();
    if (Parent) Parent->FireDescendantAdded(Descendant);
}

void Instance::FireDescendantRemoving(InstanceRef Descendant) {
    if (DescendantRemoving) DescendantRemoving(Descendant);

    auto Parent = m_parent.lock();
    if (Parent) Parent->FireDescendantRemoving(Descendant);
}

void Instance::SetInWorkspace(bool In) {
    if (m_inWorkspace == In) return; // subtree is already consistent
    m_inWorkspace = In;
    if (In) OnWorkspaceEnter(); else OnWorkspaceLeave();
    for (auto& C : m_children) C->SetInWorkspace(In);
}