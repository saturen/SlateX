/*
    SlateX - 2026
*/
#include "PlaceXml.hpp"
#include "XmlInstanceIO.hpp"
#include "../FemkaDM/DataModel.hpp"
#include <fstream>
#include <iomanip>
#include <filesystem>
#include <iostream>

// PlaceXml is now a THIN wrapper around da shared XmlInstanceIO
// primitives (XmlNode/XmlParser/WriteItemXml/BuildInstanceFromNode/
// ResolveXmlPendingRefs) — used to have its own private copy of all
// dat (~300 lines), factored out to XmlInstanceIO.cpp so ModelXml
// could reuse it widout duplicating a hand-rolled XML parser. All da
// PLACE-SPECIFIC logic (5 top-level services, merge-into-existing-
// service semantics) stays right here.

namespace {
constexpr uint16_t kVersion = 1;
constexpr const char* kServices[] = {
    "Workspace", "ReplicatedStorage", "ServerScriptService", "ServerStorage", "Lighting"
};
}

bool PlaceXml::Save(const std::string& Path) {
    std::filesystem::path P(Path);
    if (P.has_parent_path()) {
        std::error_code Ec;
        std::filesystem::create_directories(P.parent_path(), Ec);
    }

    std::ofstream F(Path);
    if (!F) {
        std::cerr << "[PlaceXml] cant open '" << Path << "' for writing\n";
        return false;
    }
    F << std::setprecision(9); // enough to round-trip a float32 cleanly

    std::unordered_map<Instance*, std::string> Refs;
    uint32_t NextId = 0;
    std::vector<InstanceRef> Services;
    for (auto* Name : kServices) {
        auto Svc = DataModel::Get()->FindFirstChild(Name);
        if (!Svc) continue; // shouldnt happen, CreateDefaultServices always makes all 5
        Services.push_back(Svc);
        CollectReferents(Svc, Refs, NextId);
    }

    F << "<SlateXPlace version=\"" << kVersion << "\">\n";
    for (auto& Svc : Services) WriteItemXml(F, 1, Svc, Refs);
    F << "</SlateXPlace>\n";

    std::cout << "[PlaceXml] Saved to " << Path << "\n";
    return true;
}

bool PlaceXml::Load(const std::string& Path) {
    std::ifstream F(Path);
    if (!F) {
        std::cerr << "[PlaceXml] cant open '" << Path << "' for reading\n";
        return false;
    }
    std::string Source((std::istreambuf_iterator<char>(F)), std::istreambuf_iterator<char>());

    XmlNode Root = XmlParser(Source).ParseDocument();
    if (Root.Tag != "SlateXPlace") {
        std::cerr << "[PlaceXml] not a SlateXPlace document (root was '" << Root.Tag << "')\n";
        return false;
    }
    auto VIt = Root.Attrs.find("version");
    if (VIt != Root.Attrs.end() && VIt->second != std::to_string(kVersion)) {
        std::cerr << "[PlaceXml] unsupported version " << VIt->second
                   << " (dis build only knows " << kVersion << ")\n";
        return false;
    }

    XmlLoadContext Ctx;
    for (auto& ItemNode : Root.Children) {
        if (ItemNode.Tag != "Item") continue;
        // merge into da EXISTING service, dont spawn a second Workspace —
        // same principle ClientReplicator uses for da default services.
        // Dis MERGE behavior is da one ting dat's genuinely PLACE-
        // specific (vs ModelXml, which always instantiates fresh)
        auto Existing = DataModel::Get()->FindFirstChild(FindNamePropertyXml(ItemNode));
        BuildInstanceFromNode(ItemNode, Existing, Ctx);
    }

    ResolveXmlPendingRefs(Ctx);

    std::cout << "[PlaceXml] Loaded from " << Path << "\n";
    return true;
}