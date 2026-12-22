/*
    SlateX - 2026
*/
#include "XmlInstanceIO.hpp"
#include "../FemkaDM/BaseScript.hpp"
#include "../FemkaDM/ModuleScript.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include <iostream>
#include <cctype>

// =============================================
//  small text helpers
// =============================================
std::string XmlTrim(const std::string& S) {
    size_t Start = S.find_first_not_of(" \t\r\n");
    if (Start == std::string::npos) return "";
    size_t End = S.find_last_not_of(" \t\r\n");
    return S.substr(Start, End - Start + 1);
}

std::string XmlEscape(const std::string& S) {
    std::string Out;
    Out.reserve(S.size());
    for (char C : S) {
        switch (C) {
        case '&':  Out += "&amp;";  break;
        case '<':  Out += "&lt;";   break;
        case '>':  Out += "&gt;";   break;
        case '"':  Out += "&quot;"; break;
        default:   Out += C;
        }
    }
    return Out;
}

std::string XmlUnescape(const std::string& In) {
    std::string Out;
    Out.reserve(In.size());
    for (size_t i = 0; i < In.size(); i++) {
        if (In[i] == '&') {
            if      (In.compare(i, 5, "&amp;")  == 0) { Out += '&';  i += 4; }
            else if (In.compare(i, 4, "&lt;")   == 0) { Out += '<';  i += 3; }
            else if (In.compare(i, 4, "&gt;")   == 0) { Out += '>';  i += 3; }
            else if (In.compare(i, 6, "&quot;") == 0) { Out += '"';  i += 5; }
            else if (In.compare(i, 6, "&apos;") == 0) { Out += '\''; i += 5; }
            else Out += In[i];
        } else {
            Out += In[i];
        }
    }
    return Out;
}

std::string XmlInd(int Depth) { return std::string(static_cast<size_t>(Depth) * 2, ' '); }

// =============================================
//  XmlParser
// =============================================
XmlNode XmlParser::ParseDocument() {
    SkipPrologAndWs();
    if (Pos < S.size() && S[Pos] == '<') return ParseElement();
    return XmlNode{};
}

void XmlParser::SkipWs() { while (Pos < S.size() && std::isspace(static_cast<unsigned char>(S[Pos]))) Pos++; }

void XmlParser::SkipPrologAndWs() {
    for (;;) {
        SkipWs();
        if (S.compare(Pos, 2, "<?") == 0) {
            size_t End = S.find("?>", Pos);
            Pos = (End == std::string::npos) ? S.size() : End + 2;
            continue;
        }
        if (S.compare(Pos, 4, "<!--") == 0) {
            size_t End = S.find("-->", Pos);
            Pos = (End == std::string::npos) ? S.size() : End + 3;
            continue;
        }
        break;
    }
}

std::string XmlParser::ReadName() {
    size_t Start = Pos;
    while (Pos < S.size() &&
           (std::isalnum(static_cast<unsigned char>(S[Pos])) ||
            S[Pos] == '_' || S[Pos] == '-' || S[Pos] == ':' || S[Pos] == '.'))
        Pos++;
    return S.substr(Start, Pos - Start);
}

std::string XmlParser::ReadQuoted() {
    if (Pos >= S.size()) return "";
    char Quote = S[Pos++];
    size_t Start = Pos;
    while (Pos < S.size() && S[Pos] != Quote) Pos++;
    std::string Val = S.substr(Start, Pos - Start);
    if (Pos < S.size()) Pos++; // closing quote
    return XmlUnescape(Val);
}

XmlNode XmlParser::ParseElement() {
    XmlNode Node;
    Pos++; // skip '<'
    Node.Tag = ReadName();

    for (;;) {
        SkipWs();
        if (S.compare(Pos, 2, "/>") == 0) { Pos += 2; return Node; } // self-closed, no content
        if (Pos < S.size() && S[Pos] == '>') { Pos++; break; }       // end of open tag
        if (Pos >= S.size()) return Node;                            // malformed, bail

        std::string AttrName = ReadName();
        if (AttrName.empty()) { Pos++; continue; } // skip junk char, dont infinite-loop
        SkipWs();
        if (Pos < S.size() && S[Pos] == '=') {
            Pos++;
            SkipWs();
            Node.Attrs[AttrName] = ReadQuoted();
        }
    }

    for (;;) {
        if (Pos >= S.size()) break;

        if (S[Pos] != '<') {
            size_t Start = Pos;
            while (Pos < S.size() && S[Pos] != '<') Pos++;
            Node.Text += XmlUnescape(S.substr(Start, Pos - Start));
            continue;
        }

        if (S.compare(Pos, 9, "<![CDATA[") == 0) {
            size_t End = S.find("]]>", Pos + 9);
            if (End == std::string::npos) { Pos = S.size(); break; }
            Node.Text += S.substr(Pos + 9, End - (Pos + 9)); // raw, no unescape — CDATA is verbatim
            Pos = End + 3;
            continue;
        }
        if (S.compare(Pos, 4, "<!--") == 0) {
            size_t End = S.find("-->", Pos);
            Pos = (End == std::string::npos) ? S.size() : End + 3;
            continue;
        }
        if (S.compare(Pos, 2, "</") == 0) {
            Pos += 2;
            ReadName(); // closing tag name — trust it matches, dont bother validating
            SkipWs();
            if (Pos < S.size() && S[Pos] == '>') Pos++;
            break;
        }

        Node.Children.push_back(ParseElement());
    }

    return Node;
}

// =============================================
//  writing
// =============================================
namespace {

void WritePropertyXml(std::ostream& Out, int Depth, const PropertyDescriptor& Prop,
                       Instance* Inst, const std::unordered_map<Instance*, std::string>& Refs) {
    if (Prop.type == PropType::InstanceRef_) {
        sol::object Val = Prop.getLua(Inst, KakaScheduler::Get().GetLua().lua_state());
        // Instance* (pointer), not InstanceRef (shared_ptr<Instance>
        // VALUE) — same unreliable-across-derived-types sol2 quirk
        // fixed everywhere else InstanceRef crosses da Lua boundary
        Instance* Target = Val.is<Instance*>() ? Val.as<Instance*>() : nullptr;
        auto It = Target ? Refs.find(Target) : Refs.end();
        Out << XmlInd(Depth) << "<Ref name=\"" << Prop.name << "\">"
            << (It != Refs.end() ? It->second : "null") << "</Ref>\n";
        return;
    }

    if (!Prop.serialize) return;
    std::string Blob = Prop.serialize(Inst);

    switch (Prop.type) {
    case PropType::Bool:
        Out << XmlInd(Depth) << "<bool name=\"" << Prop.name << "\">"
            << (PropTraits<bool>::Deserialize(Blob) ? "true" : "false") << "</bool>\n";
        break;

    case PropType::Int:
        Out << XmlInd(Depth) << "<int name=\"" << Prop.name << "\">"
            << PropTraits<int>::Deserialize(Blob) << "</int>\n";
        break;

    case PropType::Float:
        Out << XmlInd(Depth) << "<float name=\"" << Prop.name << "\">"
            << PropTraits<float>::Deserialize(Blob) << "</float>\n";
        break;

    case PropType::String:
        Out << XmlInd(Depth) << "<string name=\"" << Prop.name << "\"><![CDATA["
            << PropTraits<std::string>::Deserialize(Blob) << "]]></string>\n";
        break;

    case PropType::Vector3: {
        Vector3 V = PropTraits<Vector3>::Deserialize(Blob);
        Out << XmlInd(Depth) << "<Vector3 name=\"" << Prop.name << "\">"
            << "<X>" << V.X << "</X><Y>" << V.Y << "</Y><Z>" << V.Z << "</Z>"
            << "</Vector3>\n";
        break;
    }

    case PropType::CFrame: {
        CFrame V = PropTraits<CFrame>::Deserialize(Blob);
        static const char* RNames[9] = { "R00","R01","R02","R10","R11","R12","R20","R21","R22" };
        Out << XmlInd(Depth) << "<CoordinateFrame name=\"" << Prop.name << "\">"
            << "<X>" << V.Position.X << "</X><Y>" << V.Position.Y << "</Y><Z>" << V.Position.Z << "</Z>";
        for (int i = 0; i < 9; i++) Out << "<" << RNames[i] << ">" << V.R[i] << "</" << RNames[i] << ">";
        Out << "</CoordinateFrame>\n";
        break;
    }

    case PropType::Color3: {
        Color3 V = PropTraits<Color3>::Deserialize(Blob);
        Out << XmlInd(Depth) << "<Color3 name=\"" << Prop.name << "\">"
            << "<R>" << V.R << "</R><G>" << V.G << "</G><B>" << V.B << "</B>"
            << "</Color3>\n";
        break;
    }

    // Vector2/UDim/UDim2/PhysicalProperties — added later dan da rest
    // of dis switch, same "forgot to teach da new type to every
    // serialization path" pattern dis codebase has hit repeatedly
    // (Color3/PhysicalProperties both had da SAME oversight in
    // LuaArgSerializer earlier). AngularFactor(Vector3)/
    // CustomPhysicalProperties are exactly da kind of property a
    // saved character rig model needs dis for.
    case PropType::Vector2: {
        Vector2 V = PropTraits<Vector2>::Deserialize(Blob);
        Out << XmlInd(Depth) << "<Vector2 name=\"" << Prop.name << "\">"
            << "<X>" << V.X << "</X><Y>" << V.Y << "</Y>"
            << "</Vector2>\n";
        break;
    }

    case PropType::UDim: {
        UDim V = PropTraits<UDim>::Deserialize(Blob);
        Out << XmlInd(Depth) << "<UDim name=\"" << Prop.name << "\">"
            << "<Scale>" << V.Scale << "</Scale><Offset>" << V.Offset << "</Offset>"
            << "</UDim>\n";
        break;
    }

    case PropType::UDim2: {
        UDim2 V = PropTraits<UDim2>::Deserialize(Blob);
        Out << XmlInd(Depth) << "<UDim2 name=\"" << Prop.name << "\">"
            << "<XScale>" << V.X.Scale << "</XScale><XOffset>" << V.X.Offset << "</XOffset>"
            << "<YScale>" << V.Y.Scale << "</YScale><YOffset>" << V.Y.Offset << "</YOffset>"
            << "</UDim2>\n";
        break;
    }

    case PropType::PhysicalProperties_: {
        PhysicalProperties V = PropTraits<PhysicalProperties>::Deserialize(Blob);
        Out << XmlInd(Depth) << "<PhysicalProperties name=\"" << Prop.name << "\">"
            << "<Density>" << V.Density << "</Density>"
            << "<Friction>" << V.Friction << "</Friction>"
            << "<Elasticity>" << V.Elasticity << "</Elasticity>"
            << "<FrictionWeight>" << V.FrictionWeight << "</FrictionWeight>"
            << "<ElasticityWeight>" << V.ElasticityWeight << "</ElasticityWeight>"
            << "</PhysicalProperties>\n";
        break;
    }

    default:
        break; // Double — PropType has it, nothing registered uses it yet
    }
}

} // namespace

void CollectReferents(InstanceRef Inst, std::unordered_map<Instance*, std::string>& Refs, uint32_t& NextId) {
    Refs[Inst.get()] = "R" + std::to_string(NextId++);
    for (auto& Child : Inst->GetChildren())
        CollectReferents(Child, Refs, NextId);
}

void WriteItemXml(std::ostream& Out, int Depth, InstanceRef Inst,
                   const std::unordered_map<Instance*, std::string>& Refs) {
    Out << XmlInd(Depth) << "<Item class=\"" << Inst->GetClassName()
        << "\" referent=\"" << Refs.at(Inst.get()) << "\">\n";
    Out << XmlInd(Depth + 1) << "<Properties>\n";

    Out << XmlInd(Depth + 2) << "<string name=\"Name\"><![CDATA["
        << XmlEscape(Inst->GetName()) << "]]></string>\n";

    std::vector<const PropertyDescriptor*> Props;
    std::string ClassName = Inst->GetClassName();
    while (!ClassName.empty()) {
        const ClassDescriptor* Desc = ClassRegistry::Get().Find(ClassName);
        if (!Desc) break;
        for (auto& M : Desc->members) Props.push_back(&M);
        ClassName = Desc->baseClassName;
    }
    for (auto* P : Props) WritePropertyXml(Out, Depth + 2, *P, Inst.get(), Refs);

    Out << XmlInd(Depth + 1) << "</Properties>\n";

    for (auto& Child : Inst->GetChildren())
        WriteItemXml(Out, Depth + 1, Child, Refs);

    Out << XmlInd(Depth) << "</Item>\n";
}

// =============================================
//  reading
// =============================================
namespace {

void ApplyContentSpecialCase(InstanceRef Inst, const std::string& Raw) {
    if (auto BS = std::dynamic_pointer_cast<BaseScript>(Inst)) { BS->SetContent(Raw); return; }
    if (auto MS = std::dynamic_pointer_cast<ModuleScript>(Inst)) { MS->SetContent(Raw); return; }
}

float ChildFloat(const XmlNode& N, const char* Tag) {
    for (auto& C : N.Children)
        if (C.Tag == Tag) return std::stof(XmlTrim(C.Text));
    return 0.f;
}

Vector3 ReadVector3Node(const XmlNode& N) {
    return Vector3(ChildFloat(N, "X"), ChildFloat(N, "Y"), ChildFloat(N, "Z"));
}

CFrame ReadCFrameNode(const XmlNode& N) {
    static const char* RNames[9] = { "R00","R01","R02","R10","R11","R12","R20","R21","R22" };
    float R[9];
    for (int i = 0; i < 9; i++) R[i] = ChildFloat(N, RNames[i]);
    return CFrame(Vector3(ChildFloat(N, "X"), ChildFloat(N, "Y"), ChildFloat(N, "Z")), R);
}

Color3 ReadColor3Node(const XmlNode& N) {
    return Color3(ChildFloat(N, "R"), ChildFloat(N, "G"), ChildFloat(N, "B"));
}

Vector2 ReadVector2Node(const XmlNode& N) {
    return Vector2(ChildFloat(N, "X"), ChildFloat(N, "Y"));
}

UDim ReadUDimNode(const XmlNode& N) {
    return UDim(ChildFloat(N, "Scale"), ChildFloat(N, "Offset"));
}

UDim2 ReadUDim2Node(const XmlNode& N) {
    return UDim2(ChildFloat(N, "XScale"), ChildFloat(N, "XOffset"),
                 ChildFloat(N, "YScale"), ChildFloat(N, "YOffset"));
}

PhysicalProperties ReadPhysicalPropertiesNode(const XmlNode& N) {
    return PhysicalProperties(
        ChildFloat(N, "Density"), ChildFloat(N, "Friction"), ChildFloat(N, "Elasticity"),
        ChildFloat(N, "FrictionWeight"), ChildFloat(N, "ElasticityWeight")
    );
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

} // namespace

InstanceRef BuildInstanceFromNode(const XmlNode& ItemNode, InstanceRef ExistingMatch, XmlLoadContext& Ctx) {
    auto ClassIt = ItemNode.Attrs.find("class");
    std::string ClassName = ClassIt != ItemNode.Attrs.end() ? ClassIt->second : "";

    InstanceRef Inst = ExistingMatch;
    if (!Inst) {
        Inst = ClassRegistry::Get().Create(ClassName);
        if (!Inst) {
            std::cerr << "[XmlInstanceIO] unknown class '" << ClassName << "', skipping subtree\n";
            return nullptr;
        }
    }

    auto RefIt = ItemNode.Attrs.find("referent");
    if (RefIt != ItemNode.Attrs.end()) Ctx.RefMap[RefIt->second] = Inst;

    const XmlNode* PropsNode = nullptr;
    for (auto& C : ItemNode.Children)
        if (C.Tag == "Properties") { PropsNode = &C; break; }

    if (PropsNode) {
        for (auto& P : PropsNode->Children) {
            auto NameIt = P.Attrs.find("name");
            if (NameIt == P.Attrs.end()) continue;
            const std::string& PropName = NameIt->second;

            if (PropName == "Name") { Inst->SetName(XmlTrim(P.Text)); continue; }
            if (PropName == "Content") { ApplyContentSpecialCase(Inst, P.Text); continue; }

            if (P.Tag == "Ref") {
                std::string Target = XmlTrim(P.Text);
                if (!Target.empty() && Target != "null")
                    Ctx.PendingRefs.emplace_back(Inst, PropName, Target);
                continue;
            }

            const PropertyDescriptor* Prop = FindProp(Inst.get(), PropName);
            if (!Prop || !Prop->deserialize) continue;

            std::string Blob;
            if      (P.Tag == "bool")           Blob = PropTraits<bool>::Serialize(XmlTrim(P.Text) == "true");
            else if (P.Tag == "int")            Blob = PropTraits<int>::Serialize(std::stoi(XmlTrim(P.Text)));
            else if (P.Tag == "float")          Blob = PropTraits<float>::Serialize(std::stof(XmlTrim(P.Text)));
            else if (P.Tag == "string")         Blob = PropTraits<std::string>::Serialize(P.Text);
            else if (P.Tag == "Vector3")        Blob = PropTraits<Vector3>::Serialize(ReadVector3Node(P));
            else if (P.Tag == "CoordinateFrame") Blob = PropTraits<CFrame>::Serialize(ReadCFrameNode(P));
            else if (P.Tag == "Color3")         Blob = PropTraits<Color3>::Serialize(ReadColor3Node(P));
            else if (P.Tag == "Vector2")        Blob = PropTraits<Vector2>::Serialize(ReadVector2Node(P));
            else if (P.Tag == "UDim")           Blob = PropTraits<UDim>::Serialize(ReadUDimNode(P));
            else if (P.Tag == "UDim2")          Blob = PropTraits<UDim2>::Serialize(ReadUDim2Node(P));
            else if (P.Tag == "PhysicalProperties") Blob = PropTraits<PhysicalProperties>::Serialize(ReadPhysicalPropertiesNode(P));
            else continue; // unknown tag, ignore rather than guess

            Prop->deserialize(Inst.get(), Blob);
        }
    }

    for (auto& C : ItemNode.Children) {
        if (C.Tag != "Item") continue;
        auto Child = BuildInstanceFromNode(C, nullptr, Ctx);
        if (Child) Child->SetParent(Inst);
    }

    return Inst;
}

void ResolveXmlPendingRefs(XmlLoadContext& Ctx) {
    auto& Lua = KakaScheduler::Get().GetLua();
    for (auto& [Owner, PropName, TargetRef] : Ctx.PendingRefs) {
        auto It = Ctx.RefMap.find(TargetRef);
        if (It == Ctx.RefMap.end()) {
            std::cerr << "[XmlInstanceIO] Ref '" << TargetRef << "' not found for "
                       << Owner->GetFullName() << "." << PropName << ", leaving unset\n";
            continue;
        }
        const PropertyDescriptor* Prop = FindProp(Owner.get(), PropName);
        if (Prop && Prop->setLua) {
            sol::object Pushed = ClassRegistry::Get().Push(It->second, Lua.lua_state());
            Prop->setLua(Owner.get(), Pushed);
        }
    }
}

std::string FindNamePropertyXml(const XmlNode& ItemNode) {
    for (auto& C : ItemNode.Children) {
        if (C.Tag != "Properties") continue;
        for (auto& P : C.Children) {
            auto It = P.Attrs.find("name");
            if (It != P.Attrs.end() && It->second == "Name") return XmlTrim(P.Text);
        }
    }
    return "";
}