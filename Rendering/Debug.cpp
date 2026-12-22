/*
    SlateX - 2026
*/
#include "Debug.hpp"
#include "../Engine/FemkaDM/RenderableRegistry.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/Physics/PhysicsService.hpp"
#include "../Engine/Input/InputService.hpp"
#include <GLES3/gl3.h>
#include <imgui.h>
#include <algorithm>

namespace {
    // raw SDL scancodes, same convention as CameraController
    constexpr int kScanF2     = 59;
    constexpr int kScanLShift = 225;
    constexpr int kScanRShift = 229;

    constexpr double kWindowMs = 500.0;

    const char* kPassNames[] = { "Engine tick", "Shadow pass", "Sky", "Parts", "ImGui submit" };
}

Debug& Debug::Get() {
    static Debug Instance;
    return Instance;
}

void Debug::Update() {
    auto Now = Clock::now();
    if (m_hasLast) {
        double Dt = std::chrono::duration<double, std::milli>(Now - m_last).count();
        m_history[m_histPos] = static_cast<float>(Dt);
        m_histPos = (m_histPos + 1) % kHistory;

        m_winMs += Dt;
        m_winFrames++;
        m_winMax = std::max(m_winMax, Dt);
    }
    m_last = Now;
    m_hasLast = true;

    auto& Input = InputService::Get();
    bool Shift = Input.IsKeyDown(kScanLShift) || Input.IsKeyDown(kScanRShift);
    bool Combo = Shift && Input.IsKeyDown(kScanF2);
    if (Combo && !m_comboWas) m_visible = !m_visible;
    m_comboWas = Combo;

    if (m_winMs >= kWindowMs && m_winFrames > 0) {
        m_fps   = m_winFrames * 1000.0 / m_winMs;
        m_avgMs = m_winMs / m_winFrames;
        m_maxMs = m_winMax;
        for (size_t i = 0; i < kPasses; i++) {
            m_shown[i] = m_acc[i] / m_winFrames;
            m_acc[i] = 0.0;
        }
        m_winMs = 0.0;
        m_winFrames = 0;
        m_winMax = 0.0;
    }
}

void Debug::Draw() {
    if (!m_visible) return;

    static const char* GpuName = nullptr;
    if (!GpuName) {
        const GLubyte* R = glGetString(GL_RENDERER);
        GpuName = R ? reinterpret_cast<const char*>(R) : "?";
    }

    auto& Reg = RenderableRegistry::Get();

    ImGui::SetNextWindowPos(ImVec2(8.f, 8.f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.65f);
    ImGuiWindowFlags Flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;

    if (ImGui::Begin("##SlateXDebug", nullptr, Flags)) {
        ImGui::Text("FPS: %.0f", m_fps);
        ImGui::Text("Frame: %.2f ms avg, %.2f ms worst", m_avgMs, m_maxMs);
        ImGui::PlotLines("##frametimes", m_history, kHistory, m_histPos,
                         nullptr, 0.f, FLT_MAX, ImVec2(240.f, 40.f));

        ImGui::Separator();
        uint32_t PartsTotal = static_cast<uint32_t>(Reg.Of(RenderableType::Part).size());
        ImGui::Text("Parts in workspace: %u", PartsTotal);
        ImGui::Text("Drawn (main): %u", m_partDraws);
        ImGui::Text("Drawn (shadow): %u", m_shadowDraws);
        ImGui::Text("Draw calls: %u", m_partDraws + m_shadowDraws);
        ImGui::Text("Welds: %zu  Humanoids: %zu",
                    Reg.Of(RenderableType::Weld).size(),
                    Reg.Of(RenderableType::Humanoid).size());

        ImGui::Separator();
        for (size_t i = 0; i < kPasses; i++)
            ImGui::Text("%-13s %.2f ms", kPassNames[i], m_shown[i]);

        // physics breakdown, smoothed so da numbers are readable. Engine tick
        // minus Physics total = network poll + lua + everyting else
        if (auto Phys = DataModel::GetPhysicsService()) {
            static PhysicsTimings S;
            const PhysicsTimings& T = Phys->GetTimings();
            auto Ema = [](double& Dst, double V) { Dst += (V - Dst) * 0.1; };
            Ema(S.CollectMs, T.CollectMs);   Ema(S.AssemblyMs, T.AssemblyMs);
            Ema(S.SyncMs, T.SyncMs);         Ema(S.StepMs, T.StepMs);
            Ema(S.FlushMs, T.FlushMs);       Ema(S.EventsMs, T.EventsMs);
            Ema(S.PresentMs, T.PresentMs);   Ema(S.TotalMs, T.TotalMs);

            ImGui::Separator();
            ImGui::Text("Physics %.2f ms (%d steps)", S.TotalMs, T.Steps);
            ImGui::Text("  collect %.2f  assembly %.2f  sync %.2f", S.CollectMs, S.AssemblyMs, S.SyncMs);
            ImGui::Text("  step %.2f  flush %.2f  events %.2f  present %.2f",
                        S.StepMs, S.FlushMs, S.EventsMs, S.PresentMs);
        }

        ImGui::Separator();
        ImGui::TextUnformatted(GpuName);
        ImGui::Text("Viewport: %.0fx%.0f", ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y);
        ImGui::TextDisabled("Shift+F2 to hide");
    }
    ImGui::End();
}