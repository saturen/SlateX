/*
    SlateX - 2026
*/
#include "PlaceBinary.hpp"
#include "../FemkaDM/DataModel.hpp"
#include "../FemkaDM/BaseScript.hpp"
#include "../FemkaDM/ModuleScript.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include <fstream>
#include <cstring>
#include <vector>
#include <tuple>
#include <unordered_map>
#include <filesystem>
#include <iostream>

namespace {

constexpr char     kMagic[4]  = { 'S', 'L', 'P', 'X' };

// v2 — added referent/LocalId support for InstanceRef properties.
// v1 just blobbed da NetId for dose, which is a RUNTIME-only id
// assigned by ServerReplicator — meaningless across a save/load,
// same bug PlaceXml almost shipped with too before it got caught.
// no backward-compat shim for v1 — nothing real has been saved with
// it yet, this whole format is hours old
constexpr uint16_t kVersion = 2;

// only da actual place CONTENT — Players is runtime-only (current
// connections), never part of a saved place, same reasoning as why
// ClientReplicator never replicates it as place data either
constexpr const char* kServices[] = {
    "Workspace", "ReplicatedStorage", "ServerScriptService", "ServerStorage", "Lighting"
};

void WriteU32(std::ofstream& F, uint32_t V) { F.write(reinterpret_cast<const char*>(&V), sizeof(V)); }
void WriteU16(std::ofstream& F, uint16_t V) { F.write(reinterpret_cast<const char*>(&V), sizeof(V)); }
void WriteByte(std::ofstream& F, uint8_t V) { F.write(reinterpret_cast<const char*>(&V), sizeof(V)); }
void WriteStr(std::ofstream& F, const std::string& S) {
    WriteU32(F, static_cast<uint32_t>(S.size()));
    F.write(S.data(), static_cast<std::streamsize>(S.size()));
}

uint32_t ReadU32(std::ifstream& F) {
    uint32_t V = 0;
    F.read(reinterpret_cast<char*>(&V), sizeof(V));
    return V;
}
uint16_t ReadU16(std::ifstream& F) {
    uint16_t V = 0;
    F.read(reinterpret_cast<char*>(&V), sizeof(V));
    return V;
}
uint8_t ReadByte(std::ifstream& F) {
    uint8_t V = 0;
    F.read(reinterpret_cast<char*>(&V), sizeof(V));
    return V;
}
std::string ReadStr(std::ifstream& F) {
    uint32_t Len = ReadU32(F);
    std::string S(Len, '\0');
    if (Len > 0) F.read(S.data(), static_cast<std::streamsize>(Len));
    return S;
}

// Content never gets a deserialize fn (SLATE_PROP_READONLY, see
// Reflection.hpp/BaseScript.hpp/ModuleScript.hpp — Lua and network both
// cant write it, on purpose). Place-loading is da one legitimate place
// dat writes it directly, same as a Studio-style editor would
void ApplyContentSpecialCase(InstanceRef Inst, const std::string& Blob) {
    if (auto BS = std::dynamic_pointer_cast<BaseScript>(Inst)) { BS->SetContent(Blob); return; }
    if (auto MS = std::dynamic_pointer_cast<ModuleScript>(Inst)) { MS->SetContent(Blob); return; }
}

const PropertyDescriptor* FindProp(Instance* Inst, const std::string& PropName) {
    std::string CN = Inst->GetClassName();
    while (!CN.empty()) {
        const ClassDescriptor* Desc = ClassRegistry::Get().Find(CN);
        if (!Desc) break;
        if (auto* P = Desc->FindProp(PropName)) return P;
        CN = Desc->baseClassName;
    }
    return nullptr;
}

// ---------------------------------------------------------
// writing
// ---------------------------------------------------------

// assigns LocalIds (0 reserved for null) to da WHOLE saved subtree
// before any writing happens — same reason PlaceXml does dis for
// referents, InstanceRef properties need to know da target's id even
// if da target hasnt been visited/written yet (forward references)
void CollectLocalIds(InstanceRef Inst, std::unordered_map<Instance*, uint32_t>& Ids, uint32_t& NextId) {
    Ids[Inst.get()] = NextId++;
    for (auto& Child : Inst->GetChildren())
        CollectLocalIds(Child, Ids, NextId);
}

void WriteNode(std::ofstream& F, InstanceRef Inst, const std::unordered_map<Instance*, uint32_t>& Ids) {
    WriteU32(F, Ids.at(Inst.get()));

    // every prop dat has a serialize fn — covers normal two-way props
    // AND read-only ones like Content (it still has serialize, just no
    // deserialize), same walk CollectReplicatedProps does server-side,
    // just not filtered down to network-relevant ones only
    std::vector<const PropertyDescriptor*> Props;
    std::string ClassName = Inst->GetClassName();
    while (!ClassName.empty()) {
        const ClassDescriptor* Desc = ClassRegistry::Get().Find(ClassName);
        if (!Desc) break;
        for (auto& M : Desc->members)
            if (M.serialize || M.type == PropType::InstanceRef_) Props.push_back(&M);
        ClassName = Desc->baseClassName;
    }

    WriteU32(F, static_cast<uint32_t>(Props.size()));
    for (auto* P : Props) {
        WriteStr(F, P->name);

        if (P->type == PropType::InstanceRef_) {
            // cant use P->serialize for dis one — it blobs da NetId,
            // meaningless across a save/load. go through getLua to get
            // da REAL target and resolve it against da LocalId map instead
            WriteByte(F, 1); // tag: ref
            sol::object Val = P->getLua(Inst.get(), KakaScheduler::Get().GetLua().lua_state());
            // Instance* (pointer), not InstanceRef (shared_ptr<Instance>
            // VALUE) — same unreliable-across-derived-types sol2 quirk
            // fixed everywhere else InstanceRef crosses da Lua boundary
            // (see PropTraits.hpp/LuaArgSerializer.cpp's comments). Ids
            // is keyed by raw Instance*, dont even need a shared_ptr here at all
            Instance* Target = Val.is<Instance*>() ? Val.as<Instance*>() : nullptr;
            uint32_t TargetId = 0;
            if (Target) {
                auto It = Ids.find(Target);
                if (It != Ids.end()) TargetId = It->second;
            }
            WriteU32(F, TargetId);
        } else {
            WriteByte(F, 0); // tag: normal blob
            WriteStr(F, P->serialize(Inst.get()));
        }
    }

    auto Children = Inst->GetChildren();
    WriteU32(F, static_cast<uint32_t>(Children.size()));
    for (auto& Child : Children) {
        WriteStr(F, Child->GetClassName());
        WriteStr(F, Child->GetName());
        WriteNode(F, Child, Ids);
    }
}

// ---------------------------------------------------------
// reading
// ---------------------------------------------------------

struct LoadContext {
    std::unordered_map<uint32_t, InstanceRef> IdMap; // LocalId -> instance
    // owner, prop name, target LocalId — resolved in a second pass,
    // AFTER da whole tree exists, so forward references work fine
    std::vector<std::tuple<InstanceRef, std::string, uint32_t>> PendingRefs;
};

// ExistingMatch — non-null only for da 5 top-level services (merge,
// dont duplicate). Everything underneath always gets freshly created —
// children of a place-loaded service have no reason to already exist
InstanceRef ReadNode(std::ifstream& F, const std::string& ClassName,
                      const std::string& Name, InstanceRef ExistingMatch, LoadContext& Ctx) {
    InstanceRef Inst = ExistingMatch;
    if (!Inst) {
        Inst = ClassRegistry::Get().Create(ClassName);
        if (Inst) {
            Inst->SetName(Name);
        } else {
            std::cerr << "[PlaceBinary] unknown class '" << ClassName
                       << "', skipping (still reading its bytes so da stream stays in sync)\n";
        }
    }

    uint32_t LocalId = ReadU32(F);
    if (Inst) Ctx.IdMap[LocalId] = Inst;

    uint32_t PropCount = ReadU32(F);
    for (uint32_t i = 0; i < PropCount; i++) {
        std::string PropName = ReadStr(F);
        uint8_t     Tag      = ReadByte(F);

        if (Tag == 1) {
            uint32_t TargetId = ReadU32(F);
            if (Inst && TargetId != 0) Ctx.PendingRefs.emplace_back(Inst, PropName, TargetId);
            continue;
        }

        std::string Blob = ReadStr(F);
        if (!Inst) continue; // unknown class above — still consuming bytes, applying nothing

        if (PropName == "Content") {
            ApplyContentSpecialCase(Inst, Blob);
            continue;
        }

        const PropertyDescriptor* Prop = FindProp(Inst.get(), PropName);
        if (Prop && Prop->deserialize) Prop->deserialize(Inst.get(), Blob);
    }

    uint32_t ChildCount = ReadU32(F);
    for (uint32_t i = 0; i < ChildCount; i++) {
        std::string ChildClass = ReadStr(F);
        std::string ChildName  = ReadStr(F);
        auto Child = ReadNode(F, ChildClass, ChildName, nullptr, Ctx);
        if (Child && Inst) Child->SetParent(Inst);
    }

    return Inst;
}

} // namespace

bool PlaceBinary::Save(const std::string& Path) {
    // ofstream wont create missing parent dirs itself — Content/Places/
    // not existing yet is da normal case for a fresh project, not an
    // error worth bailing over
    std::filesystem::path P(Path);
    if (P.has_parent_path()) {
        std::error_code Ec;
        std::filesystem::create_directories(P.parent_path(), Ec);
    }

    std::ofstream F(Path, std::ios::binary);
    if (!F) {
        std::cerr << "[PlaceBinary] cant open '" << Path << "' for writing\n";
        return false;
    }

    F.write(kMagic, 4);
    WriteU16(F, kVersion);

    std::unordered_map<Instance*, uint32_t> Ids;
    uint32_t NextId = 1; // 0 reserved for null
    std::vector<InstanceRef> Services;
    for (auto* SvcName : kServices) {
        auto Svc = DataModel::Get()->FindFirstChild(SvcName);
        if (!Svc) continue; // shouldnt happen, CreateDefaultServices always makes all 5
        Services.push_back(Svc);
        CollectLocalIds(Svc, Ids, NextId);
    }

    WriteU32(F, static_cast<uint32_t>(Services.size()));
    for (auto& Svc : Services) {
        WriteStr(F, Svc->GetClassName());
        WriteStr(F, Svc->GetName());
        WriteNode(F, Svc, Ids);
    }

    std::cout << "[PlaceBinary] Saved to " << Path << "\n";
    return true;
}

bool PlaceBinary::Load(const std::string& Path) {
    std::ifstream F(Path, std::ios::binary);
    if (!F) {
        std::cerr << "[PlaceBinary] cant open '" << Path << "' for reading\n";
        return false;
    }

    char Magic[4];
    F.read(Magic, 4);
    if (std::memcmp(Magic, kMagic, 4) != 0) {
        std::cerr << "[PlaceBinary] bad magic in '" << Path << "', not a .slpx file\n";
        return false;
    }

    uint16_t Version = ReadU16(F);
    if (Version != kVersion) {
        std::cerr << "[PlaceBinary] unsupported version " << Version
                   << " (dis build only knows " << kVersion << ")\n";
        return false;
    }

    LoadContext Ctx;
    uint32_t ServiceCount = ReadU32(F);
    for (uint32_t i = 0; i < ServiceCount; i++) {
        std::string ClassName = ReadStr(F);
        std::string Name      = ReadStr(F);

        // merge into da EXISTING service, dont spawn a second Workspace —
        // same principle ClientReplicator uses for da default services
        auto Existing = DataModel::Get()->FindFirstChild(Name);
        ReadNode(F, ClassName, Name, Existing, Ctx);
    }

    // second pass — every LocalId in da file now exists in Ctx.IdMap,
    // resolve every Ref dat got queued during da first pass
    auto& Lua = KakaScheduler::Get().GetLua();
    for (auto& [Owner, PropName, TargetId] : Ctx.PendingRefs) {
        auto It = Ctx.IdMap.find(TargetId);
        if (It == Ctx.IdMap.end()) {
            std::cerr << "[PlaceBinary] Ref to LocalId " << TargetId << " not found for "
                       << Owner->GetFullName() << "." << PropName << ", leaving unset\n";
            continue;
        }
        const PropertyDescriptor* Prop = FindProp(Owner.get(), PropName);
        if (Prop && Prop->setLua) {
            sol::object Pushed = ClassRegistry::Get().Push(It->second, Lua.lua_state());
            Prop->setLua(Owner.get(), Pushed);
        }
    }

    std::cout << "[PlaceBinary] Loaded from " << Path << "\n";
    return true;
}