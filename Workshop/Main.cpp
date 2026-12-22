/*
    SlateX - 2026
*/
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <thread>

#include "../Runtime/LuaVM.hpp"
#include "../Runtime/Engine.hpp"
#include "../Engine/AppSettings.h"
#include "../Engine/HttpUtil/HttpUtil.h"
#include "../Engine/Scripting/KakaScheduler.hpp"
#include "../Engine/Input/InputService.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/BaseScript.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Engine/FemkaDM/Part.hpp"
#include "../Engine/FemkaDM/Model.hpp"

#include "../Rendering/Window/SDLWindow.hpp"
#include "../Rendering/Renderer.hpp"
#include "../Rendering/CameraController.hpp"
#include "../Rendering/HumanoidController.hpp"
#include "../Rendering/Debug.hpp"
#include "../Rendering/Gui/ImGuiLayer.hpp"
#include "../Rendering/Gui/GuiRenderer.hpp"

#include <imgui.h>

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "App.hpp"
#include "PlaySolo.hpp"
#include "Theme.hpp"

static std::atomic<bool> g_running{true};
static void SignalHandler(int) { g_running = false; }

int main() {
    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);

    AppSettings::Get().Load();
    HttpUtil::Get().Init();
    LuaVM::Get().Init();

    LuaVM::Get().OnPrint = [](std::string Line, std::string Where, std::string Src) {
        OutputSource Tag = PlaySolo::Get().IsPlaying() ? OutputSource::Client : OutputSource::Workshop;
        std::string WhereFixed = std::move(Where);
        if (Src == "CommandBar" && WhereFixed.rfind("line ", 0) == 0) {
            int N = std::atoi(WhereFixed.c_str() + 5);
            WhereFixed = (N > 1) ? ("line " + std::to_string(N - 1)) : "";
        }
        WorkshopApp::Get().LogFrom(Tag, WhereFixed, Line);
    };

    BaseScript::SetIsEdit(true);

    WorkshopApp::Get().Init();

    InputService::Get().SetMouseWrap(true);

    SDL_SetMainReady();

    if (!SDLWindow::Get().Init("SlateX Workshop", 1280, 720)) {
        std::cerr << "[Workshop] Failed to create window — exiting\n";
        return 1;
    }
    Renderer::Get().Init(SDLWindow::Get().GetWidth(), SDLWindow::Get().GetHeight());
    WorkshopTheme::Apply();

    auto Start = std::chrono::steady_clock::now();
    double PrevNow = 0.0;
    while (g_running && !WorkshopApp::Get().ExitRequested() && SDLWindow::Get().IsRunning()) {
        double Now = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
        float Dt = static_cast<float>(Now - PrevNow);
        PrevNow = Now;

        KakaScheduler::Get().Tick(Now);

        bool Playing = PlaySolo::Get().IsPlaying();
        if (Playing) {
            Engine::Get().Poll();
            PlaySolo::Get().FlushServerLog();
        }

        InputService::Get().BeginFrame();
        SDLWindow::Get().PollEvents();
        Debug::Get().Update();

        bool RmbDown = InputService::Get().IsMouseButtonDown(2);
        auto& WApp = WorkshopApp::Get();

        bool InViewport = WApp.m_viewportValid &&
            ImGui::GetIO().MousePos.x >= WApp.m_viewportMinX &&
            ImGui::GetIO().MousePos.x <= WApp.m_viewportMaxX &&
            ImGui::GetIO().MousePos.y >= WApp.m_viewportMinY &&
            ImGui::GetIO().MousePos.y <= WApp.m_viewportMaxY;
        if (Playing) {
            CameraController::Get().Update(Dt);
            HumanoidController::Get().Update();
        } else if (WApp.m_screen == WorkshopScreen::Editor &&
            (InViewport || RmbDown) &&
            !ImGui::GetIO().WantTextInput)
            CameraController::Get().Update(Dt);

        if (!Playing && InputService::Get().IsMouseCaptureRequested())
            InputService::Get().SetMouseCapture(false);

        Renderer::Get().Resize(SDLWindow::Get().GetWidth(), SDLWindow::Get().GetHeight());

        ImGuiLayer::Get().NewFrame();
        WorkshopApp::Get().DrawUI();
        Debug::Get().Draw();

        ImGuiLayer::Get().Render();
        SDLWindow::Get().SwapBuffers();

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::cout << "[Workshop] Shutting down\n";
    if (PlaySolo::Get().IsPlaying()) PlaySolo::Get().Stop();
    WorkshopApp::Get().Shutdown();
    Renderer::Get().Shutdown();
    SDLWindow::Get().Shutdown();
    return 0;
}
