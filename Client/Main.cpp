/*
    SlateX - 2026
*/
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <csignal>
#include <cstring>
#include "../Runtime/Engine.hpp"
#include "../Runtime/LuaVM.hpp"
#include "../Engine/AppSettings.h"
#include "../Engine/HttpUtil/HttpUtil.h"
#include "../Engine/Scripting/KakaScheduler.hpp"
#include "../Engine/JoinScript/JoinScriptLoader.hpp"
#include "../Engine/JoinScript/JoinTicket.hpp"
#include "../Engine/Input/InputService.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/NetworkService.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Network/Replicator/ServerReplicator.hpp"
#include "../Network/Replicator/ClientReplicator.hpp"
#include "../Rendering/Window/SDLWindow.hpp"
#include "../Rendering/Renderer.hpp"
#include "../Rendering/Debug.hpp"
#include "../Rendering/CameraController.hpp"
#include "../Rendering/HumanoidController.hpp"
#include "../Rendering/Gui/ImGuiLayer.hpp"
#include "../Rendering/Gui/GuiRenderer.hpp"

static std::atomic<bool> g_running { true };

static void SignalHandler(int) {
    g_running = false;
}

static std::string ParseStringArg(int argc, char** argv, const char* Flag, const std::string& Default) {
    for (int i = 1; i < argc - 1; i++)
        if (std::strcmp(argv[i], Flag) == 0) return argv[i + 1];
    return Default;
}

static uint16_t ParsePortArg(int argc, char** argv, uint16_t Default) {
    for (int i = 1; i < argc - 1; i++)
        if (std::strcmp(argv[i], "-p") == 0) return static_cast<uint16_t>(std::atoi(argv[i + 1]));
    return Default;
}

int main(int argc, char** argv) {
    std::signal(SIGINT,  SignalHandler);
    std::signal(SIGTERM, SignalHandler);

    std::cout << "[Client] SlateX Client\n";

    // -j <path to da join endpoint>   -p <port>
    std::string JoinEndpoint = ParseStringArg(argc, argv, "-j", JoinScriptLoader::kJoinEndpoint);
    uint16_t    Port         = ParsePortArg(argc, argv, 1818);

    std::cout << "[Client] -j " << JoinEndpoint << "  -p " << Port << "\n";

    // -t <join ticket>   verified OFFLINE (signature + expiry), no web
    // request. Dis is just da early, friendly fail — da server checks
    // da same ticket again and its verdict is da one dat counts.
    // No -t at all = dev launch, goes through (flip dat to a hard
    // error once tickets are mandatory)
    std::string TicketArg = ParseStringArg(argc, argv, "-t", "");
    if (!TicketArg.empty()) {
        TicketResult T = JoinTicketCodec::Verify(TicketArg);
        if (!T.Ok()) {
            std::cerr << "[Client] bad join ticket: " << JoinTicketCodec::StatusToString(T.Status) << "\n";
            return 1;
        }
        std::cout << "[Client] ticket OK: UserId=" << T.Ticket.UserId
                  << " ServerId=" << T.Ticket.ServerId << "\n";
    } else {
        std::cout << "[Client] no ticket (dev launch)\n";
    }

    AppSettings::Get().Load();
    HttpUtil::Get().Init();
    LuaVM::Get().Init();

    // default CurrentCamera — created right HERE instead of inside
    // Workspace's own constructor (see Workspace.hpp's comment on why
    // dat raced and lost on da server). Dis code only ever runs in da
    // Client executable, period — no IsProcessServer() check needed at
    // all, no race possible, since SXS doesnt even link dis file
    {
        auto Ws = DataModel::GetWorkspace();
        if (Ws && !Ws->GetCamera()) {
            auto Cam = std::make_shared<Camera>();
            Cam->SetName("Camera");
            Cam->SetParent(Ws);
            Ws->SetCurrentCamera(Cam);
        }
    }

    // window+GLES3 context has to come up BEFORE Renderer::Init —
    // otherwise glXxx calls in Renderer/PartRenderer would hit an
    // uninitialized context
    if (!SDLWindow::Get().Init("SlateX", 1280, 720)) {
        std::cerr << "[Client] Failed to create window — exiting\n";
        return 1;
    }
    Renderer::Get().Init(SDLWindow::Get().GetWidth(), SDLWindow::Get().GetHeight());

    auto& Engine_ = Engine::Get();

    Engine_.OnClientReplicatorAwake = [](ClientReplicator& Replicator) {
        Replicator.OnConnectedToServer = []() {
            std::cout << "[Client] Connected to server!\n";
        };
        Replicator.OnDisconnectedFromServer = [](const std::string& Reason) {
            std::cout << "[Client] Disconnected: " << Reason << "\n";

            // used to just set g_running=false right here — da WHOLE
            // app closed instantly on ANY disconnect (timeout, server
            // shutting down, whatever), before da player ever got a
            // chance to see anyting. We built da entire NetworkService.
            // ErrorOccured -> CoreGui Starter error-screen pipeline
            // specifically for dis case — just never actually WIRED
            // disconnect into it. Fire da signal instead, and DONT
            // touch g_running at all — da render loop keeps going
            // (CoreGui.Main renders regardless of connection state,
            // see GuiRenderer::Render), so da error screen actually
            // stays up long enough to READ. Da player closes da window
            // (or Ctrl+C's) demselves whenever dey're done looking at it
            auto NetSvc = DataModel::GetNetworkService();
            if (NetSvc) {
                lua_State* L = KakaScheduler::Get().GetLua().lua_state();
                NetSvc->ErrorOccured.Fire({ sol::make_object(L, Reason) });
            }
        };
    };

    // da lazeyka in action — if da join script secretly called
    // HostServer() instead of ConnectServer(), dis callback fires
    // INSTEAD of OnClientReplicatorAwake
    Engine_.OnServerReplicatorAwake = [](ServerReplicator& Replicator) {
        std::cout << "[Client] (psst) join script secretly hosted instead\n";
    };

    // -j/-p only set da endpoint and port, da join script decides what to do with dem
    if (!JoinScriptLoader::LoadJoin(Port, JoinEndpoint)) {
        std::cerr << "[Client] Failed to load join script — showing the empty scene\n";
    }

    std::cout << "[Client] Running. Ctrl+C to stop.\n";

    auto Start = std::chrono::steady_clock::now();
    double PrevNow = 0.0;
    while (g_running && SDLWindow::Get().IsRunning()) {
        double Now = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
        float Dt = static_cast<float>(Now - PrevNow);
        PrevNow = Now;

        {
            DebugScope Scope(DebugPass::Engine);
            Engine_.Poll();
            KakaScheduler::Get().Tick(Now);
        }

        InputService::Get().BeginFrame();
        SDLWindow::Get().PollEvents();

        // needs dis frame's fresh key state, so right after PollEvents.
        // also da frame-time clock tick for da overlay
        Debug::Get().Update();

        // BEFORE Renderer::RenderScene() reads da camera's CFrame to
        // build view/proj — has to run after PollEvents (needs dis
        // frame's fresh mouse deltas/scroll/key state) but before da
        // scene actually gets drawn with whatever CFrame results
        CameraController::Get().Update(Dt);

        // AFTER CameraController — needs DIS frame's already-updated
        // Camera CFrame for its own camera-relative movement math.
        // Movement/jump control used to live entirely in Join.php's
        // own WASD loop — now a genuine engine-level system, same as
        // camera control already was, auto-discovering LocalPlayer.
        // Character.Humanoid on its own every frame
        HumanoidController::Get().Update();

        // cheap to call every frame (just int compares + glViewport,
        // no allocation) — simpler dan threading a "did da window
        // actually resize dis frame" flag through SDLWindow just to
        // skip a near-free GL call most frames wouldnt even trigger
        Renderer::Get().Resize(SDLWindow::Get().GetWidth(), SDLWindow::Get().GetHeight());

        // ImGui frame has to be open BEFORE GuiRenderer touches
        // GetForegroundDrawList()/CalcTextSize — bof need an active
        // frame to work. Recorded here, submitted to GL further down
        // (AFTER da 3D scene draws, see ImGuiLayer::Render's comment),
        // so da GUI overlays on top regardless of call order here
        ImGuiLayer::Get().NewFrame();
        GuiRenderer::Get().Render(SDLWindow::Get().GetWidth(), SDLWindow::Get().GetHeight());
        Debug::Get().Draw(); // Shift+F2 overlay, has to be inside da open ImGui frame

        Renderer::Get().BeginFrame();
        Renderer::Get().RenderScene();
        Renderer::Get().EndFrame();

        {
            DebugScope Scope(DebugPass::Gui);
            ImGuiLayer::Get().Render();
        }
        SDLWindow::Get().SwapBuffers();

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::cout << "[Client] Shutting down\n";
    Renderer::Get().Shutdown();
    SDLWindow::Get().Shutdown();
    Engine_.Shutdown();
    return 0;
}