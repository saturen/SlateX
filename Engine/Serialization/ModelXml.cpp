/*
    SlateX - 2026
*/
#include "ModelXml.hpp"
#include "XmlInstanceIO.hpp"
#include <fstream>
#include <iomanip>
#include <filesystem>
#include <iostream>

namespace {
constexpr uint16_t kVersion = 1;
}

bool ModelXml::Save(InstanceRef Root, const std::string& Path) {
    if (!Root) {
        std::cerr << "[ModelXml] cant save a null Instance\n";
        return false;
    }

    std::filesystem::path P(Path);
    if (P.has_parent_path()) {
        std::error_code Ec;
        std::filesystem::create_directories(P.parent_path(), Ec);
    }

    std::ofstream F(Path);
    if (!F) {
        std::cerr << "[ModelXml] cant open '" << Path << "' for writing\n";
        return false;
    }
    F << std::setprecision(9); // enough to round-trip a float32 cleanly

    // referents cover Root's WHOLE subtree — InstanceRef properties
    // (WeldConstraint.Part0/Part1, Model.PrimaryPart) pointing at
    // SIBLINGS within da same model need to resolve correctly
    std::unordered_map<Instance*, std::string> Refs;
    uint32_t NextId = 0;
    CollectReferents(Root, Refs, NextId);

    F << "<SlateXModel version=\"" << kVersion << "\">\n";
    WriteItemXml(F, 1, Root, Refs);
    F << "</SlateXModel>\n";

    std::cout << "[ModelXml] Saved " << Root->GetFullName() << " to " << Path << "\n";
    return true;
}

InstanceRef ModelXml::Load(const std::string& Path, InstanceRef ParentTo) {
    std::ifstream F(Path);
    if (!F) {
        std::cerr << "[ModelXml] cant open '" << Path << "' for reading\n";
        return nullptr;
    }
    std::string Source((std::istreambuf_iterator<char>(F)), std::istreambuf_iterator<char>());

    XmlNode Root = XmlParser(Source).ParseDocument();
    if (Root.Tag != "SlateXModel") {
        std::cerr << "[ModelXml] not a SlateXModel document (root was '" << Root.Tag << "')\n";
        return nullptr;
    }
    auto VIt = Root.Attrs.find("version");
    if (VIt != Root.Attrs.end() && VIt->second != std::to_string(kVersion)) {
        std::cerr << "[ModelXml] unsupported version " << VIt->second
                   << " (dis build only knows " << kVersion << ")\n";
        return nullptr;
    }

    // find da single <Item> child (should be exactly one — Save()
    // never writes more dan one, but a hand-edited file could have
    // junk siblings, just take da first real Item and ignore da rest)
    const XmlNode* ItemNode = nullptr;
    for (auto& C : Root.Children) {
        if (C.Tag == "Item") { ItemNode = &C; break; }
    }
    if (!ItemNode) {
        std::cerr << "[ModelXml] no <Item> found in '" << Path << "'\n";
        return nullptr;
    }

    XmlLoadContext Ctx;
    // ExistingMatch always nullptr — unlike PlaceXml's services, a
    // loaded model ALWAYS instantiates fresh, same as Instance:Clone()
    InstanceRef Result = BuildInstanceFromNode(*ItemNode, nullptr, Ctx);
    if (!Result) {
        std::cerr << "[ModelXml] failed to build instance from '" << Path << "'\n";
        return nullptr;
    }

    ResolveXmlPendingRefs(Ctx);

    if (ParentTo) Result->SetParent(ParentTo);

    std::cout << "[ModelXml] Loaded '" << Result->GetName() << "' from " << Path << "\n";
    return Result;
}