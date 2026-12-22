/*
    SlateX - 2026
*/
#pragma once
#include "../FemkaDM/Instance.hpp"
#include <string>

// ModelXml — .slpmlx, a SINGLE Instance subtree (typically a Model,
// but works for any Instance — a Part, a whole rig, whatever). Same
// underlying XML machinery as PlaceXml (see XmlInstanceIO.hpp), just
// scoped to ONE root instead of da 5 top-level services, and Load()
// always creates a FRESH instance (never merges into someting
// existing by name) — same semantics as Instance:Clone(), just
// to/from disk instead of in-memory. Dis is what lets da SAME saved
// rig get spawned multiple times (once per player joining), unlike
// PlaceXml's Workspace/Lighting/etc which only ever exist once.
class ModelXml {
public:
    // Root — da instance (and its WHOLE subtree) to save. Doesnt have
    // to be a Model specifically, any Instance works
    static bool Save(InstanceRef Root, const std::string& Path);

    // ParentTo — where da freshly-loaded instance gets parented
    // (pass nullptr to load it detached, parent it yourself later).
    // Returns da new root instance, or nullptr on failure (bad file,
    // unknown class, etc — see stderr for da specific reason)
    static InstanceRef Load(const std::string& Path, InstanceRef ParentTo);
};