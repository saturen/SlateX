/*
    SlateX - 2026
*/
#pragma once
#include "../FemkaDM/Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include <string>
#include <vector>
#include <unordered_map>
#include <tuple>
#include <ostream>

// XmlInstanceIO — shared XML-tree read/write primitives for bof
// PlaceXml (multiple top-level services under one document) and
// ModelXml (a single Instance subtree, .slpmlx — see ModelXml.hpp).
// Used to all live duplicated inside PlaceXml.cpp's anonymous
// namespace; factored out here so ModelXml doesnt need its own copy
// of a ~300-line hand-rolled XML parser.

// deliberately NOT a full-conformance XML engine, just enough to read
// whatever WriteItemXml itself writes (or a hand-edited file dat stays
// within da same shape: elements are EITHER pure-children OR pure-
// text/CDATA, never bof mixed, no nested CDATA-in-CDATA, attributes
// are always name="value" wif no escaped quotes inside attribute names)
struct XmlNode {
    std::string Tag;
    std::unordered_map<std::string, std::string> Attrs;
    std::string Text; // CDATA + plain text runs, concatenated
    std::vector<XmlNode> Children;
};

class XmlParser {
public:
    explicit XmlParser(const std::string& Src) : S(Src) {}
    XmlNode ParseDocument();

private:
    const std::string& S;
    size_t Pos = 0;

    void SkipWs();
    void SkipPrologAndWs();
    std::string ReadName();
    std::string ReadQuoted();
    XmlNode ParseElement();
};

std::string XmlTrim(const std::string& S);
std::string XmlEscape(const std::string& S);
std::string XmlUnescape(const std::string& In);
std::string XmlInd(int Depth);

// writes ONE <Item class="..." referent="...">...</Item> block,
// recursively including every child — used bof for each of PlaceXml's
// top-level services AND for ModelXml's single root
void WriteItemXml(std::ostream& Out, int Depth, InstanceRef Inst,
                   const std::unordered_map<Instance*, std::string>& Refs);

// assigns referents ("R0", "R1", ...) to Inst and its WHOLE subtree,
// needed BEFORE any writing happens so InstanceRef properties can
// resolve deir target's referent even if da target hasnt been visited
// yet (forward references)
void CollectReferents(InstanceRef Inst, std::unordered_map<Instance*, std::string>& Refs, uint32_t& NextId);

// resolved in a second pass, AFTER da whole tree exists, so forward
// references (an InstanceRef property pointing at someting defined
// LATER in da file) work fine
struct XmlLoadContext {
    std::unordered_map<std::string, InstanceRef> RefMap; // referent -> instance
    std::vector<std::tuple<InstanceRef, std::string, std::string>> PendingRefs; // owner, prop name, target referent
};

// builds ONE <Item> subtree (recursively, including children) — used
// by bof PlaceXml (ExistingMatch non-null only for da 5 default
// services, merge-not-duplicate) and ModelXml (ExistingMatch always
// nullptr, models always instantiate fresh, same as Instance:Clone())
InstanceRef BuildInstanceFromNode(const XmlNode& ItemNode, InstanceRef ExistingMatch, XmlLoadContext& Ctx);

// call once, AFTER da whole tree (or subtree) has been built via
// BuildInstanceFromNode, to resolve every InstanceRef property dat got
// queued along da way
void ResolveXmlPendingRefs(XmlLoadContext& Ctx);

// reads da "Name" property straight out of an <Item>'s <Properties>
// block widout needing a full BuildInstanceFromNode pass — used by
// PlaceXml to find da matching existing default service by name before
// deciding whether to merge or create fresh
std::string FindNamePropertyXml(const XmlNode& ItemNode);