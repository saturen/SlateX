/*
    SlateX - 2026
*/
#pragma once
#include <sol/sol.hpp>
#include <list>
#include <string>
#include <vector>
#include <cstdint>
#include <functional>
#include "LuaSandbox.hpp"

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

struct ENGINE_API KakaTask {
    sol::thread    thread;
    sol::coroutine co;
    double         resumeAt;
    std::string    name;
    ScriptLayer    layer;

    bool                      killed            = false; // exec guard tripped, never resume again
    bool                      waitingForRequest = false;
    bool                      responseReady     = false;
    uint64_t                  requestId         = 0;
    std::vector<sol::object>  pendingResponseArgs;

    std::function<void(std::vector<sol::object>)> onComplete;

    int debugResumeCount = 0;
};

class ENGINE_API KakaScheduler {
public:
    static KakaScheduler& Get();

    void Init(sol::state& lua);
    void Tick(double now);

    void Spawn(sol::function fn,
               double delay            = 0.0,
               const std::string& name = "",
               ScriptLayer layer       = ScriptLayer::Game);

    void SpawnWithArgs(sol::function fn,
                        std::vector<sol::object> initialArgs,
                        const std::string& name = "",
                        ScriptLayer layer       = ScriptLayer::Game);

    void SpawnWithCallback(sol::function fn,
                            std::vector<sol::object> initialArgs,
                            std::function<void(std::vector<sol::object>)> onComplete,
                            const std::string& name = "",
                            ScriptLayer layer       = ScriptLayer::Game);

    bool SpawnScript(const std::string& path,
                     double delay      = 0.0,
                     ScriptLayer layer = ScriptLayer::Game);

    bool SpawnCode(const std::string& code,
               double delay            = 0.0,
               const std::string& name = "",
               ScriptLayer layer       = ScriptLayer::Game);

    void Clear();

    int    TaskCount() const { return static_cast<int>(m_tasks.size()); }
    double Now()       const { return m_now; }

    sol::state& GetLua() const { return *m_lua; }
    uint64_t SuspendCurrentTask();
    ScriptLayer GetCurrentLayer() const { return m_currentTask ? m_currentTask->layer : ScriptLayer::Game; }
    bool FulfillRequest(uint64_t requestId, std::vector<sol::object> args);
    void CallLater(double DelaySec, std::function<void()> Fn);

private:
    KakaScheduler() = default;
    void FlushPending();

    sol::state*           m_lua            = nullptr;
    double                m_now            = 0.0;
    std::list<KakaTask>   m_tasks;
    std::list<KakaTask>   m_pending;
    bool                  m_ticking        = false;
    KakaTask*             m_currentTask    = nullptr;
    uint64_t              m_nextRequestId  = 1;

    std::vector<std::pair<double, std::function<void()>>> m_timers;
};