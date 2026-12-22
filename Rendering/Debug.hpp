/*
    SlateX - 2026
*/
#pragma once
#include <cstdint>
#include <chrono>

enum class DebugPass : uint8_t {
    Engine,   // Poll + scheduler tick (network, physics, lua)
    Shadow,
    Sky,
    Parts,
    Gui,      // ImGui submit
    Count
};

// Shift+F2 toggles a small stats overlay. Times are CPU-side: GL is
// async, so dese measure how long SUBMITTING da work takes, which is
// exactly what hurts when a scene is draw-call-bound
class Debug {
public:
    static Debug& Get();

    // once per frame, AFTER SDLWindow::PollEvents (needs fresh key state)
    void Update();

    // once per frame, inside da open ImGui frame
    void Draw();

    bool IsVisible() const { return m_visible; }

    void AddTime(DebugPass Pass, double Ms) { m_acc[static_cast<size_t>(Pass)] += Ms; }
    void SetPartDraws(uint32_t N)   { m_partDraws = N; }
    void SetShadowDraws(uint32_t N) { m_shadowDraws = N; }

private:
    Debug() = default;

    static constexpr int kHistory = 120;
    static constexpr size_t kPasses = static_cast<size_t>(DebugPass::Count);

    bool m_visible  = false;
    bool m_comboWas = false;

    using Clock = std::chrono::steady_clock;
    Clock::time_point m_last;
    bool m_hasLast = false;

    float m_history[kHistory] = {};
    int   m_histPos = 0;

    // half-second window, display values only refresh when it rolls over
    double   m_winMs     = 0.0;
    uint32_t m_winFrames = 0;
    double   m_winMax    = 0.0;
    double   m_acc[kPasses]   = {};
    double   m_shown[kPasses] = {};
    double   m_fps = 0.0, m_avgMs = 0.0, m_maxMs = 0.0;

    uint32_t m_partDraws   = 0;
    uint32_t m_shadowDraws = 0;
};

// RAII timer, skips da clock reads entirely while da overlay is hidden
class DebugScope {
public:
    explicit DebugScope(DebugPass Pass)
        : m_pass(Pass), m_active(Debug::Get().IsVisible()) {
        if (m_active) m_t0 = std::chrono::steady_clock::now();
    }
    ~DebugScope() {
        if (!m_active) return;
        double Ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - m_t0).count();
        Debug::Get().AddTime(m_pass, Ms);
    }
    DebugScope(const DebugScope&) = delete;
    DebugScope& operator=(const DebugScope&) = delete;

private:
    DebugPass m_pass;
    bool      m_active;
    std::chrono::steady_clock::time_point m_t0;
};