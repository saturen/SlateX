/*
    SlateX - 2026
*/
#pragma once
#include <string>

// PlaceBinary — .slpx, da binary place format. Saves Workspace/
// ReplicatedStorage/ServerScriptService/ServerStorage/Lighting (NOT
// Players — dat's runtime-only, current connections aint "place content").
//
// Reuses da EXACT same per-property serialize/deserialize functions
// dat network replication already has (PropertyDescriptor::serialize/
// deserialize, see Reflection.hpp/PropTraits.hpp) — same blob format,
// just written to a file instead of a packet. Content (BaseScript/
// ModuleScript) is da one special case, same reason it's special
// everywhere else: SLATE_PROP_READONLY never gives it a deserialize
// fn (Lua/network cant write it), so da loader calls SetContent()
// directly instead, same as a Studio-style editor would.
//
// Load() MERGES into da existing DataModel, same principle
// ClientReplicator uses for da 6 default services — finds Workspace
// by name and adds children INTO it, never spawns a second Workspace.
class PlaceBinary {
public:
    static bool Save(const std::string& Path);
    static bool Load(const std::string& Path);
};