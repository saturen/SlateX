/*
    SlateX - 2026
*/
#pragma once
#include <string>

// PlaceXml — .slpxlx, da human-readable place format. Mirrors Roblox's
// .rbxlx conventions where it makes sense (CoordinateFrame tag name,
// X/Y/Z nested elements, Ref+referent for instance references, token-
// style typed tags) but diverges where dey're genuinely worse for
// readability — Color3 stored as 3 nested floats here instead of
// Roblox's packed single-int encoding, no <External> legacy ballast,
// no decorative unused xsi/xmime namespace junk on da root tag.
//
// Same save/load semantics as PlaceBinary — saves Workspace/
// ReplicatedStorage/ServerScriptService/ServerStorage/Lighting (NOT
// Players), Load() MERGES into da existing DataModel instead of
// duplicating da default services.
//
// InstanceRef properties (Workspace.CurrentCamera right now, more
// later) go through a referent map instead of da generic blob
// serialize/deserialize — NetId (what dat blob actually contains)
// is a RUNTIME-only id assigned by ServerReplicator, meaningless
// across a save/load. referent resolution happens in a second pass
// AFTER da whole tree is built, so forward references work fine.
class PlaceXml {
public:
    static bool Save(const std::string& Path);
    static bool Load(const std::string& Path);
};