/*
    SlateX - 2026
*/
#include "GuiRenderer.hpp"
#include <imgui.h>
#include <iostream> 
#include <algorithm>
#include "../../Engine/FemkaDM/DataModel.hpp"
#include "../../Engine/FemkaDM/Player.hpp"
#include "../../Engine/FemkaDM/PlayerGui.hpp"
#include "../../Engine/FemkaDM/ScreenGui.hpp"
#include "../../Engine/FemkaDM/GuiObject.hpp"
#include "../../Engine/FemkaDM/GuiButton.hpp"
#include "../../Engine/FemkaDM/UIListLayout.hpp"
#include "../../Engine/FemkaDM/TextLabel.hpp"
#include "../../Engine/FemkaDM/TextButton.hpp"
#include "../../Engine/Input/InputService.hpp"
#include "../../Network/Shared/Players.hpp"

namespace {

ImU32 ToImColor(Color3 C, float Alpha) {
    auto Clamp01 = [](float V) { return V < 0.f ? 0.f : (V > 1.f ? 1.f : V); };
    return IM_COL32(
        static_cast<int>(Clamp01(C.R) * 255.f),
        static_cast<int>(Clamp01(C.G) * 255.f),
        static_cast<int>(Clamp01(C.B) * 255.f),
        static_cast<int>(Clamp01(Alpha) * 255.f)
    );
}

void DrawAlignedText(ImDrawList* DrawList, const std::string& Text,
                      ImVec2 RectMin, ImVec2 RectMax,
                      TextXAlignment XAlign, TextYAlignment YAlign, ImU32 Color) {
    if (Text.empty()) return;
    ImVec2 TextSize = ImGui::CalcTextSize(Text.c_str());

    float X;
    switch (static_cast<int>(XAlign)) {
        case 0:  X = RectMin.x; break;                                         // Left
        case 2:  X = RectMax.x - TextSize.x; break;                            // Right
        default: X = RectMin.x + (RectMax.x - RectMin.x - TextSize.x) * 0.5f;   // Center
    }

    float Y;
    switch (static_cast<int>(YAlign)) {
        case 0:  Y = RectMin.y; break;                                         // Top
        case 2:  Y = RectMax.y - TextSize.y; break;                            // Bottom
        default: Y = RectMin.y + (RectMax.y - RectMin.y - TextSize.y) * 0.5f;   // Center
    }

    DrawList->AddText(ImVec2(X, Y), Color, Text.c_str());
}

// Отрисовка границ с учетом BorderMode
void DrawBorder(ImDrawList* DrawList, ImVec2 RectMin, ImVec2 RectMax, BorderMode Mode, int Thickness, Color3 Color) {
    if (Thickness <= 0) return;

    float HalfThick = static_cast<float>(Thickness) * 0.5f;
    ImVec2 BorderMin = RectMin;
    ImVec2 BorderMax = RectMax;

    switch (Mode) {
        case BorderMode::Outline:
            BorderMin.x -= HalfThick;
            BorderMin.y -= HalfThick;
            BorderMax.x += HalfThick;
            BorderMax.y += HalfThick;
            break;
        case BorderMode::Inset:
            BorderMin.x += HalfThick;
            BorderMin.y += HalfThick;
            BorderMax.x -= HalfThick;
            BorderMax.y -= HalfThick;
            break;
        case BorderMode::Middle:
        default:
            break;
    }

    DrawList->AddRect(BorderMin, BorderMax, ToImColor(Color, 1.f), 0.f, 0, static_cast<float>(Thickness));
}

} // namespace

GuiRenderer& GuiRenderer::Get() {
    static GuiRenderer Instance;
    return Instance;
}

void GuiRenderer::Render(int ScreenWidth, int ScreenHeight) {
    ImDrawList* DrawList = ImGui::GetForegroundDrawList();
    Vector2 ScreenSize(static_cast<float>(ScreenWidth), static_cast<float>(ScreenHeight));

    bool LmbDownNow = InputService::Get().IsMouseButtonDown(1);
    Vector2 MousePos(static_cast<float>(InputService::Get().GetMouseX()),
                      static_cast<float>(InputService::Get().GetMouseY()));

    auto PlayersService = std::dynamic_pointer_cast<Players>(DataModel::Get()->FindFirstChild("Players"));
    auto LocalPlayer = PlayersService ? std::dynamic_pointer_cast<Player>(PlayersService->GetLocalPlayer()) : nullptr;

    if (LocalPlayer) {
        auto Gui = std::dynamic_pointer_cast<PlayerGui>(LocalPlayer->FindFirstChild("PlayerGui"));
        if (Gui) {
            for (auto& Child : Gui->GetChildren()) {
                auto Screen = std::dynamic_pointer_cast<ScreenGui>(Child);
                if (!Screen || !Screen->GetEnabled()) continue;
                RenderScreenGuiChildren(Screen, ScreenSize, DrawList, MousePos, LmbDownNow);
            }
        }
    }

    auto CoreGui = DataModel::Get()->FindFirstChild("CoreGui");
    if (CoreGui) {
        auto Main = std::dynamic_pointer_cast<ScreenGui>(CoreGui->FindFirstChild("Main"));
        if (Main && Main->GetEnabled())
            RenderScreenGuiChildren(Main, ScreenSize, DrawList, MousePos, LmbDownNow);
    }

    m_lmbWasDownLastFrame = LmbDownNow;
}

void GuiRenderer::RenderScreenGuiChildren(InstanceRef Screen, Vector2 ScreenSize,
                                            void* DrawListPtr, Vector2 MousePos, bool LmbDownNow) {

    
    std::vector<InstanceRef> Children = Screen->GetChildren();
    
    std::stable_sort(Children.begin(), Children.end(), [](const InstanceRef& A, const InstanceRef& B) {
        auto OA = std::dynamic_pointer_cast<GuiObject>(A);
        auto OB = std::dynamic_pointer_cast<GuiObject>(B);
        return (OA ? OA->GetZIndex() : 0) < (OB ? OB->GetZIndex() : 0);
    });

    auto LayoutPositions = ComputeListLayout(Screen, ScreenSize);

    for (auto& GuiChild : Children) {
        auto Obj = std::dynamic_pointer_cast<GuiObject>(GuiChild);
        if (!Obj) continue;
        const Vector2* Override = nullptr;
        auto It = LayoutPositions.find(GuiChild.get());
        if (It != LayoutPositions.end()) Override = &It->second;
        RenderGuiObject(Obj, Vector2(0, 0), ScreenSize, DrawListPtr, MousePos, LmbDownNow, Override);
    }
}

void GuiRenderer::RenderGuiObject(InstanceRef Inst, Vector2 ParentAbsPos, Vector2 ParentAbsSize,
                                   void* DrawListPtr, Vector2 MousePos, bool LmbDownNow,
                                   const Vector2* PositionOverride) {
    auto* DrawList = static_cast<ImDrawList*>(DrawListPtr);
    auto Obj = std::dynamic_pointer_cast<GuiObject>(Inst);
    if (!Obj) return;
    if (!Obj->GetVisible()) return;

    Vector2 ResolvedPos  = PositionOverride ? *PositionOverride : Obj->GetPosition().Resolve(ParentAbsSize);
    Vector2 ResolvedSize = Obj->GetSize().Resolve(ParentAbsSize);
    Vector2 Anchor       = PositionOverride ? Vector2(0.f, 0.f) : Obj->GetAnchorPoint();
    Vector2 AbsPos = ParentAbsPos + ResolvedPos - Vector2(Anchor.X * ResolvedSize.X, Anchor.Y * ResolvedSize.Y);
    Vector2 AbsSize = ResolvedSize;

    Obj->SetAbsolutePosition(AbsPos);
    Obj->SetAbsoluteSize(AbsSize);

    ImVec2 RectMin(AbsPos.X, AbsPos.Y);
    ImVec2 RectMax(AbsPos.X + AbsSize.X, AbsPos.Y + AbsSize.Y);

    bool MouseOver = MousePos.X >= AbsPos.X && MousePos.X <= RectMax.x &&
                      MousePos.Y >= AbsPos.Y && MousePos.Y <= RectMax.y;

    auto Button = std::dynamic_pointer_cast<GuiButton>(Obj);

    if (Obj->GetBackgroundTransparency() < 1.f) {
        Color3 Bg = Obj->GetBackgroundColor3();
        if (Button && Button->GetAutoButtonColor() && MouseOver) {
            Bg = Color3(Bg.R * 0.8f, Bg.G * 0.8f, Bg.B * 0.8f);
        }
        DrawList->AddRectFilled(RectMin, RectMax, ToImColor(Bg, 1.f - Obj->GetBackgroundTransparency()));
    }

    if (Obj->GetBorderSizePixel() > 0) {
        DrawBorder(DrawList, RectMin, RectMax, Obj->GetBorderMode(), Obj->GetBorderSizePixel(), Obj->GetBorderColor3());
    }

    

    if (auto Label = std::dynamic_pointer_cast<TextLabel>(Obj)) {
        if (Label->GetTextTransparency() < 1.f) {
            DrawAlignedText(DrawList, Label->GetText(), RectMin, RectMax,
                             Label->GetTextXAlignment(), Label->GetTextYAlignment(),
                             ToImColor(Label->GetTextColor3(), 1.f - Label->GetTextTransparency()));
        }
    } else if (auto TxtBtn = std::dynamic_pointer_cast<TextButton>(Obj)) {
        if (TxtBtn->GetTextTransparency() < 1.f) {
            DrawAlignedText(DrawList, TxtBtn->GetText(), RectMin, RectMax,
                             TxtBtn->GetTextXAlignment(), TxtBtn->GetTextYAlignment(),
                             ToImColor(TxtBtn->GetTextColor3(), 1.f - TxtBtn->GetTextTransparency()));
        }
    }

    if (Button && MouseOver) {
        bool WasDown = m_buttonWasDown[Button.get()];
        if (WasDown && !LmbDownNow) {
            Button->Activated.Fire({});
            Button->MouseButton1Click.Fire({});
        }
        m_buttonWasDown[Button.get()] = LmbDownNow;
    } else if (Button) {
        m_buttonWasDown[Button.get()] = false;
    }

    if (Obj->GetClipsDescendants()) DrawList->PushClipRect(RectMin, RectMax, true);

    std::vector<InstanceRef> Children = Inst->GetChildren();
    std::stable_sort(Children.begin(), Children.end(), [](const InstanceRef& A, const InstanceRef& B) {
        auto OA = std::dynamic_pointer_cast<GuiObject>(A);
        auto OB = std::dynamic_pointer_cast<GuiObject>(B);
        return (OA ? OA->GetZIndex() : 0) < (OB ? OB->GetZIndex() : 0);
    });

    auto LayoutPositions = ComputeListLayout(Inst, AbsSize);

    for (auto& Child : Children) {
        const Vector2* Override = nullptr;
        auto It = LayoutPositions.find(Child.get());
        if (It != LayoutPositions.end()) Override = &It->second;
        RenderGuiObject(Child, AbsPos, AbsSize, DrawListPtr, MousePos, LmbDownNow, Override);
    }

    if (Obj->GetClipsDescendants()) DrawList->PopClipRect();
}

std::unordered_map<Instance*, Vector2> GuiRenderer::ComputeListLayout(InstanceRef Inst, Vector2 ParentAbsSize) {
    std::unordered_map<Instance*, Vector2> Result;

    std::shared_ptr<UIListLayout> Layout;
    std::vector<std::shared_ptr<GuiObject>> Members;
    for (auto& Child : Inst->GetChildren()) {
        if (auto L = std::dynamic_pointer_cast<UIListLayout>(Child)) {
            Layout = L;
            continue;
        }
        if (auto Obj = std::dynamic_pointer_cast<GuiObject>(Child)) {
            if (Obj->GetVisible()) Members.push_back(Obj);
        }
    }
    if (!Layout || Members.empty()) return Result;

    bool Horizontal = Layout->GetFillDirection() == 0;
    int SortOrder = Layout->GetSortOrder();
    std::stable_sort(Members.begin(), Members.end(), [&](const std::shared_ptr<GuiObject>& A, const std::shared_ptr<GuiObject>& B) {
        if (SortOrder == 1) return A->GetName() < B->GetName();
        return A->GetLayoutOrder() < B->GetLayoutOrder();
    });

    float MainParentLen  = Horizontal ? ParentAbsSize.X : ParentAbsSize.Y;
    float CrossParentLen = Horizontal ? ParentAbsSize.Y : ParentAbsSize.X;
    UDim PaddingUDim = Layout->GetPadding();
    float PaddingPx = PaddingUDim.Scale * MainParentLen + PaddingUDim.Offset;

    std::vector<Vector2> Sizes;
    Sizes.reserve(Members.size());
    float TotalMain = 0.f;
    for (size_t i = 0; i < Members.size(); i++) {
        Vector2 Sz = Members[i]->GetSize().Resolve(ParentAbsSize);
        Sizes.push_back(Sz);
        TotalMain += Horizontal ? Sz.X : Sz.Y;
        if (i + 1 < Members.size()) TotalMain += PaddingPx;
    }

    int MainAlign = Horizontal ? Layout->GetHorizontalAlignment() : Layout->GetVerticalAlignment();
    float MainStart;
    switch (MainAlign) {
        case 0:  MainStart = 0.f; break;
        case 2:  MainStart = MainParentLen - TotalMain; break;
        default: MainStart = (MainParentLen - TotalMain) * 0.5f;
    }

    int CrossAlign = Horizontal ? Layout->GetVerticalAlignment() : Layout->GetHorizontalAlignment();

    float Cursor = MainStart;
    for (size_t i = 0; i < Members.size(); i++) {
        Vector2 Sz = Sizes[i];
        float CrossLen = Horizontal ? Sz.Y : Sz.X;
        float CrossPos;
        switch (CrossAlign) {
            case 0:  CrossPos = 0.f; break;
            case 2:  CrossPos = CrossParentLen - CrossLen; break;
            default: CrossPos = (CrossParentLen - CrossLen) * 0.5f;
        }

        Result[Members[i].get()] = Horizontal ? Vector2(Cursor, CrossPos) : Vector2(CrossPos, Cursor);
        Cursor += (Horizontal ? Sz.X : Sz.Y) + PaddingPx;
    }

    return Result;
}