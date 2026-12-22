/*
    SlateX - 2026
*/
#include "App.hpp"
#include "UIPanels.hpp"
#include "../Engine/Reflection/Reflection.hpp"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <utility>

namespace {

constexpr float kLabelCol = 150.f;
constexpr float kRowGap   = 3.f;                      // px of air between rows
constexpr float kDegToRad = 3.14159265f / 180.f;
constexpr float kRadToDeg = 180.f / 3.14159265f;
constexpr ImU32 kPickAccent = IM_COL32(65, 120, 215, 255); // ref-pick accent, same hue Toolbar.cpp uses
constexpr float kClearBtnW  = 18.f;                        // X button trailing the ref field

// walks the class chain (Part -> BasePart -> PVInstance -> Instance),
// collecting each property once, in registration order
std::vector<std::pair<std::string, const PropertyDescriptor*>> CollectProps(Instance* Inst) {
    std::vector<std::pair<std::string, const PropertyDescriptor*>> Out;
    std::unordered_set<std::string> Seen;
    std::string Cls = Inst->GetClassName();
    while (!Cls.empty()) {
        const ClassDescriptor* D = ClassRegistry::Get().Find(Cls);
        if (!D) break;
        for (auto& P : D->members)
            if (Seen.insert(P.name).second) Out.push_back({ Cls, &P });
        Cls = D->baseClassName;
    }
    return Out;
}

// label text a step dimmer than the widgets so values read first,
// section headers a step brighter than plain text so the grouping
// reads at a glance. K = 0 keeps the theme color, K = 1 goes all the
// way to the other end — derived from the live theme, not hardcoded,
// so Theme.cpp can change underneath without breaking the contrast
ImVec4 BlendText(float K, bool TowardWhite) {
    ImVec4 T = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    ImVec4 E = TowardWhite ? ImVec4(1.f, 1.f, 1.f, T.w)
                           : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
    return ImVec4(T.x + (E.x - T.x) * K, T.y + (E.y - T.y) * K,
                  T.z + (E.z - T.z) * K, T.w + (E.w - T.w) * K);
}

// yaw/pitch/roll (degrees) out of the stored rotation matrix. The
// engine composes rotation as RotY(yaw) * RotX(pitch) — yaw around
// world Y, then pitch around the resulting local X (see
// CFrame::FromYawPitch in Engine/Math/CFrame.hpp, its only rotation
// builder). Slotting a roll-around-local-Z term after pitch gives a
// stored matrix with
//   R[5] = -sin(pitch)
//   R[2] = sin(yaw)*cos(pitch)    R[8] = cos(yaw)*cos(pitch)
//   R[3] = cos(pitch)*sin(roll)   R[4] = cos(pitch)*cos(roll)
// which inverts directly. At gimbal lock (pitch = +/-90 deg) yaw and
// roll collapse into one angle; roll gets pinned to 0 and yaw takes
// the remainder, so a round-trip through BuildOrient stays stable
void ExtractOrient(const float R[9], float Deg[3]) {
    float Pitch = std::asin(std::clamp(-R[5], -1.f, 1.f));
    float Yaw, Roll;
    if (std::sqrt(std::max(0.f, 1.f - R[5] * R[5])) > 1e-4f) {
        Yaw  = std::atan2(R[2], R[8]);
        Roll = std::atan2(R[3], R[4]);
    } else {
        Roll = 0.f;
        Yaw  = Pitch > 0.f ? std::atan2(R[1], R[0]) : std::atan2(-R[1], R[0]);
    }
    Deg[0] = Yaw * kRadToDeg;
    Deg[1] = Pitch * kRadToDeg;
    Deg[2] = Roll * kRadToDeg;
}

// rebuild a CFrame from degrees + the current position, composed
// through CFrame's own operator* the same way FromYawPitch composes
// RotY * RotX, plus the roll term. With roll = 0 this reproduces
// FromYawPitch's matrix exactly, so yaw/pitch keep the camera's
// convention — no engine API invented here, just its public ctor
// and operator*
CFrame BuildOrient(const Vector3& Pos, const float Deg[3]) {
    float Y = Deg[0] * kDegToRad;
    float P = Deg[1] * kDegToRad;
    float L = Deg[2] * kDegToRad;
    float Cy = std::cos(Y), Sy = std::sin(Y);
    float Cp = std::cos(P), Sp = std::sin(P);
    float Cr = std::cos(L), Sr = std::sin(L);

    // same matrices FromYawPitch builds, plus the standard local-Z roll
    float RotY[9] = {  Cy, 0, Sy,
                        0, 1,  0,
                      -Sy, 0, Cy };
    float RotX[9] = { 1,  0,   0,
                      0, Cp, -Sp,
                      0, Sp,  Cp };
    float RotZ[9] = { Cr, -Sr, 0,
                      Sr,  Cr, 0,
                       0,   0, 1 };

    CFrame Out = CFrame(Vector3(), RotY) * CFrame(Vector3(), RotX) * CFrame(Vector3(), RotZ);
    Out.Position = Pos;
    return Out;
}

// hardcoded row -> section mapping. Anything not listed falls through
// to Other so nothing silently disappears (NetworkOwner is filtered
// out before this ever runs)
enum PanelSec { SecAppearance, SecData, SecBehavior, SecOther, SecCount };

PanelSec SectionOf(const std::string& Name) {
    if (Name == "Color" || Name == "Transparency" || Name == "Reflectance" ||
        Name == "CastShadow" || Name == "Material")
        return SecAppearance;
    if (Name == "Position" || Name == "CFrame" || Name == "Size" ||
        Name == "Velocity" || Name == "CustomPhysicalProperties")
        return SecData;
    if (Name == "Anchored" || Name == "CanCollide" || Name == "Locked")
        return SecBehavior;
    return SecOther;
}

// Data reads top-down: geometry first, then size/velocity/physics.
// Unlisted rows keep their registration order after the ranked ones
int DataRank(const char* Label) {
    if (std::strcmp(Label, "Position") == 0) return 0;
    if (std::strcmp(Label, "Orientation") == 0) return 1;
    if (std::strcmp(Label, "Size") == 0) return 2;
    if (std::strcmp(Label, "Velocity") == 0) return 3;
    if (std::strcmp(Label, "CustomPhysicalProperties") == 0) return 4;
    return 100;
}

// one row in a section — usually a straight copy of the descriptor,
// except CFrame props, which split into a Position and/or an
// Orientation row driven by the same serialize/deserialize pair
struct PropEntry {
    const PropertyDescriptor* Prop;
    const char*               Label;
    bool                      CfPos; // render the CFrame's position half
    bool                      CfOri; // render the CFrame's orientation half
};

// one property row: dimmed label on the left, editor widget stretched
// across the rest. Values still move through the same
// serialize/deserialize string round-trip PlaceXml and the replicator
// already use — zero new reflection machinery, the widget set just
// keys off PropType. CfPos/CfOri pick which half of a CFrame prop
// this row edits (see the Data bucketing in DrawProperties). InstRef
// mirrors Inst as the caller's shared_ptr — only the reference field
// needs it, BeginRefPick keeps a real ref alive for the session
void PropWidget(Instance* Inst, const PropertyDescriptor* Prop, const char* Label,
                bool CfPos = false, bool CfOri = false, InstanceRef InstRef = nullptr) {
    auto& A = WorkshopApp::Get();
    // a pick session aimed at this exact row tints the label with the
    // accent too, so the whole row reads as the one being aimed at
    const bool Armed = Prop->type == PropType::InstanceRef_ && A.m_refPickActive &&
                       A.m_refPickOwner.get() == Inst && A.m_refPickProp == Prop;
    ImGui::PushStyleColor(ImGuiCol_Text,
                          Armed ? ImGui::ColorConvertU32ToFloat4(kPickAccent)
                                : BlendText(0.45f, false));
    ImGui::TextUnformatted(Label);
    ImGui::PopStyleColor();
    ImGui::SameLine(kLabelCol);
    // keyed by label, not descriptor — the two halves of one CFrame
    // prop share the descriptor but must not share an ID scope
    ImGui::PushID(Label);

    const bool ReadOnly = !Prop->deserialize;
    std::string Blob = Prop->serialize ? Prop->serialize(Inst) : std::string();
    const float Avail = ImGui::GetContentRegionAvail().x;

    switch (Prop->type) {
    case PropType::Bool: {
        bool B = !Blob.empty() && Blob[0] != 0;
        if (ReadOnly) ImGui::TextDisabled("%s", B ? "Yes" : "No");
        else if (ImGui::Checkbox("##b", &B)) {   // column fixed by SameLine above
            Prop->deserialize(Inst, std::string(1, B ? '\1' : '\0'));
            A.MarkDirty();
        }
        break;
    }
    case PropType::Int: {
        int V = 0;
        if (Blob.size() >= sizeof(int)) std::memcpy(&V, Blob.data(), sizeof(int));
        if (ReadOnly) ImGui::TextDisabled("%d", V);
        else {
            ImGui::SetNextItemWidth(Avail);
            if (ImGui::InputInt("##i", &V)) {
                std::string Out(sizeof(int), '\0');
                std::memcpy(Out.data(), &V, sizeof(int));
                Prop->deserialize(Inst, Out);
                A.MarkDirty();
            }
        }
        break;
    }
    case PropType::Float: {
        float V = 0.f;
        if (Blob.size() >= sizeof(float)) std::memcpy(&V, Blob.data(), sizeof(float));
        if (ReadOnly) ImGui::TextDisabled("%.3f", V);
        else {
            ImGui::SetNextItemWidth(Avail);
            if (ImGui::InputFloat("##f", &V, 0.f, 0.f, "%.3f")) {
                std::string Out(sizeof(float), '\0');
                std::memcpy(Out.data(), &V, sizeof(float));
                Prop->deserialize(Inst, Out);
                A.MarkDirty();
            }
        }
        break;
    }
    case PropType::String: {
        char Buf[256] = {};
        std::snprintf(Buf, sizeof(Buf), "%s", Blob.c_str());
        if (ReadOnly) ImGui::TextDisabled("%s", Buf);
        else {
            ImGui::SetNextItemWidth(Avail);
            if (ImGui::InputText("##s", Buf, sizeof(Buf))) {
                Prop->deserialize(Inst, Buf);
                A.MarkDirty();
            }
        }
        break;
    }
    case PropType::Vector3: {
        float F[3] = {};
        if (Blob.size() >= sizeof(float) * 3) std::memcpy(F, Blob.data(), sizeof(float) * 3);
        if (ReadOnly) ImGui::TextDisabled("%.2f, %.2f, %.2f", F[0], F[1], F[2]);
        else {
            ImGui::SetNextItemWidth(Avail);
            if (ImGui::InputFloat3("##v3", F, "%.2f")) {
                std::string Out(sizeof(float) * 3, '\0');
                std::memcpy(Out.data(), F, sizeof(float) * 3);
                Prop->deserialize(Inst, Out);
                A.MarkDirty();
            }
        }
        break;
    }
    case PropType::Color3: {
        float C[3] = {};
        if (Blob.size() >= sizeof(float) * 3) std::memcpy(C, Blob.data(), sizeof(float) * 3);
        if (ReadOnly) ImGui::TextDisabled("%.2f, %.2f, %.2f", C[0], C[1], C[2]);
        else {
            ImGui::SetNextItemWidth(Avail);
            if (ImGui::ColorEdit3("##c", C, ImGuiColorEditFlags_Uint8)) {
                std::string Out(sizeof(float) * 3, '\0');
                std::memcpy(Out.data(), C, sizeof(float) * 3);
                Prop->deserialize(Inst, Out);
                A.MarkDirty();
            }
        }
        break;
    }
    case PropType::Vector2: {
        float F[2] = {};
        if (Blob.size() >= sizeof(float) * 2) std::memcpy(F, Blob.data(), sizeof(float) * 2);
        if (ReadOnly) ImGui::TextDisabled("%.2f, %.2f", F[0], F[1]);
        else {
            ImGui::SetNextItemWidth(Avail);
            if (ImGui::InputFloat2("##v2", F, "%.2f")) {
                std::string Out(sizeof(float) * 2, '\0');
                std::memcpy(Out.data(), F, sizeof(float) * 2);
                Prop->deserialize(Inst, Out);
                A.MarkDirty();
            }
        }
        break;
    }
    case PropType::CFrame: {
        // 12 floats: position + rotation (PropTraits<CFrame> blob)
        float F[12] = {};
        if (Blob.size() >= sizeof(float) * 12) std::memcpy(F, Blob.data(), sizeof(float) * 12);

        if (CfOri) {
            // Orientation — yaw/pitch/roll read out of the rotation part,
            // written back as a rebuilt CFrame (new angles + current
            // position) through this prop's own deserialize, the same
            // 12-float blob the Position half round-trips
            float Deg[3];
            ExtractOrient(F + 3, Deg);
            if (ReadOnly) ImGui::TextDisabled("%.1f, %.1f, %.1f", Deg[0], Deg[1], Deg[2]);
            else {
                float W = (Avail - ImGui::GetStyle().ItemInnerSpacing.x * 2.f) / 3.f;
                const char* Axes[3] = { "##yaw", "##pitch", "##roll" };
                bool Changed = false;
                for (int i = 0; i < 3; i++) {
                    ImGui::SetNextItemWidth(W);
                    Changed |= ImGui::InputFloat(Axes[i], &Deg[i], 0.f, 0.f, "%.1f");
                    if (i < 2) ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
                }
                if (Changed) {
                    CFrame Cf = BuildOrient(Vector3(F[0], F[1], F[2]), Deg);
                    std::string Out(sizeof(float) * 12, '\0');
                    float* Dst = reinterpret_cast<float*>(Out.data());
                    Dst[0] = Cf.Position.X; Dst[1] = Cf.Position.Y; Dst[2] = Cf.Position.Z;
                    for (int i = 0; i < 9; i++) Dst[3 + i] = Cf.R[i];
                    Prop->deserialize(Inst, Out);
                    A.MarkDirty();
                }
            }
        } else {
            // Position half — the raw-CFrame leftover path, kept for
            // classes with no separate Position prop (Camera). Edits the
            // first three floats only, rotation passes through untouched
            if (ReadOnly) ImGui::TextDisabled("%.2f, %.2f, %.2f", F[0], F[1], F[2]);
            else {
                ImGui::SetNextItemWidth(Avail);
                if (ImGui::InputFloat3("##cfpos", F, "%.2f")) {
                    std::string Out(sizeof(float) * 12, '\0');
                    std::memcpy(Out.data(), F, sizeof(float) * 12);
                    Prop->deserialize(Inst, Out);
                    A.MarkDirty();
                }
            }
        }
        break;
    }
    case PropType::InstanceRef_: {
        // blob is a 4-byte NetId (see PropTraits<InstanceRef>::Serialize).
        // Studio-style field: the value itself is a flat button spanning
        // the row — left-click arms a pick session, Explorer and viewport
        // assign on click, Esc cancels (BeginRefPick in App.cpp). Armed
        // state checks owner AND descriptor so only the aimed row wears
        // the accent
        InstanceRef Target;
        if (Blob.size() >= sizeof(uint32_t)) {
            uint32_t Id = 0;
            std::memcpy(&Id, Blob.data(), sizeof(uint32_t));
            if (Id) Target = Instance::FindByNetId(Id);
        }

        const char* Value = Target ? Target->GetName().c_str() : "(nil)";
        if (ReadOnly) {
            ImGui::TextDisabled("%s", Value);
            break;
        }

        const ImVec4 Accent = ImGui::ColorConvertU32ToFloat4(kPickAccent);
        const ImVec4 Flat   = ImVec4(0.f, 0.f, 0.f, 0.f);
        const float  FieldW = Avail - (kClearBtnW + ImGui::GetStyle().ItemInnerSpacing.x);

        ImGui::PushStyleColor(ImGuiCol_Button, Armed ? ImVec4(Accent.x, Accent.y, Accent.z, 0.13f) : Flat);
        if (Armed) {
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(Accent.x, Accent.y, Accent.z, 0.22f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(Accent.x, Accent.y, Accent.z, 0.30f));
            ImGui::PushStyleColor(ImGuiCol_Text,   Accent);
            ImGui::PushStyleColor(ImGuiCol_Border, Accent);
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, Armed ? 1.f : 0.f);
        ImGui::Button(Value, ImVec2(FieldW, 0.f));
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(Armed ? 5 : 1);
        if (ImGui::IsItemClicked() && !Armed)
            A.BeginRefPick(InstRef, Prop);

        // X clears the field to nil. AssignRefPick only acts inside an
        // active session, so aim one at this row first — both calls land
        // in the same frame, the session never spans past this click
        ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::PushStyleColor(ImGuiCol_Text,   ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::PushStyleColor(ImGuiCol_Button, Flat);
        if (ImGui::Button("x##clr", ImVec2(kClearBtnW, 0.f))) {
            A.BeginRefPick(InstRef, Prop);
            A.AssignRefPick(nullptr);
        }
        ImGui::PopStyleColor(2);

        // picking hint rides the field row when it fits, otherwise drops
        // just under the field at the label column
        const char* Hint = "click in Explorer or viewport...";
        if (Armed) {
            if (ImGui::CalcTextSize(Hint).x > ImGui::GetContentRegionAvail().x) {
                ImGui::NewLine();
                ImGui::SetCursorPosX(kLabelCol);
            } else {
                ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
            }
            ImGui::TextDisabled("%s", Hint);
        }
        break;
    }
    default:
        // CustomPhysicalProperties and anything else without a widget yet
        ImGui::TextDisabled("(not editable here)");
        break;
    }

    ImGui::PopID();
    ImGui::Dummy(ImVec2(0.f, kRowGap)); // vertical rhythm between rows
}

} // namespace

void DrawProperties() {
    auto& A = WorkshopApp::Get();
    auto Sel = A.GetSelection();
    if (Sel.empty()) {
        ImGui::TextDisabled("Nothing selected");
        return;
    }

    InstanceRef Inst = Sel.front();
    char NameBuf[256] = {};
    std::snprintf(NameBuf, sizeof(NameBuf), "%s", Inst->GetName().c_str());
    if (ImGui::InputText("##name", NameBuf, sizeof(NameBuf))) {
        Inst->SetName(NameBuf);
        A.MarkDirty();
    }
    ImGui::TextDisabled("(%s)", Inst->GetClassName().c_str());
    ImGui::Separator();

    auto Props = CollectProps(Inst.get());

    // a class that already exposes a separate Position prop (BasePart
    // and friends) gets its CFrame collapsed into a single geometry
    // group: Position from the Position prop, Orientation from the
    // CFrame prop. A class with only a raw CFrame (Camera) also keeps
    // the CFrame's own position editor, labeled Position here
    bool HasPosition = false;
    for (auto& [Cls, P] : Props)
        if (P->name == "Position") HasPosition = true;

    std::vector<PropEntry> Buckets[SecCount];
    for (auto& [Cls, Prop] : Props) {
        // NetworkOwner is server-authoritative plumbing (registered
        // serverOnly on Instance, see Instance.cpp) — not a property
        // the panel shows or hands out widgets for, on any class
        if (Prop->name == "NetworkOwner") continue;
        // LocalTransparencyModifier is script-only client-local state
        // (NOREP, no serializer) — Studio doesn't expose it either
        if (Prop->name == "LocalTransparencyModifier") continue;

        if (Prop->name == "CFrame") {
            if (HasPosition) {
                Buckets[SecData].push_back({ Prop, "Orientation", false, true });
            } else {
                Buckets[SecData].push_back({ Prop, "Position", true, false });
                Buckets[SecData].push_back({ Prop, "Orientation", false, true });
            }
            continue;
        }
        Buckets[SectionOf(Prop->name)].push_back({ Prop, Prop->name.c_str(), false, false });
    }

    std::stable_sort(Buckets[SecData].begin(), Buckets[SecData].end(),
        [](const PropEntry& L, const PropEntry& R) {
            return DataRank(L.Label) < DataRank(R.Label);
        });

    static const char* SecNames[SecCount] = { "Appearance", "Data", "Behavior", "Other" };
    bool AnyRow = false;
    for (int S = 0; S < SecCount; S++) {
        if (Buckets[S].empty()) continue;
        AnyRow = true;
        ImGui::PushStyleColor(ImGuiCol_Text, BlendText(0.25f, true));
        bool Open = ImGui::CollapsingHeader(SecNames[S], ImGuiTreeNodeFlags_DefaultOpen);
        ImGui::PopStyleColor();
        if (!Open) continue;
        for (auto& E : Buckets[S])
            PropWidget(Inst.get(), E.Prop, E.Label, E.CfPos, E.CfOri, Inst);
    }
    if (!AnyRow) ImGui::TextDisabled("(no properties)");
}
