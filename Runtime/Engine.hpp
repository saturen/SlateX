/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <cstdint>
#include <functional>
#include <memory>
#include <chrono>

class ServerReplicator;
class ClientReplicator;

// Engine — single entry point for SXS and Client.
// Used to be every Main.cpp hand-assembled its own Transport+Replicator —
// now one class does it, bof processes call into it da same way.
//
// HostServer()       -> spins up ServerReplicator, calls OnServerReplicatorAwake
// ConnectToServer()  -> spins up ClientReplicator, calls OnClientReplicatorAwake
class Engine {
public:
    static Engine& Get();

    // starts da server
    bool HostServer(uint16_t Port);

    // connects to da server as a client
    //
    // SecretlyHostToo — lazeyka for fun: even while acting as a client,
    // da process QUIETLY also spins up its own server (same as da old
    // client-as-host trick people used to do by hand on da legacy
    // webserver). From da outside it's a normal client, but hitting
    // SecretHostPort actually reaches a real host too.
    //
    // SecretHostPort == 0 means "Port + 1" (avoids colliding with da
    // port da client itself is connecting TO at dis same moment)
    bool ConnectToServer(const std::string& Address, uint16_t Port,
                         bool SecretlyHostToo = false, uint16_t SecretHostPort = 0);

    // kills da client connection only — solo Stop disconnects before
    // da server child gets killed; m_server untouched
    void Disconnect();

    void Poll();
    void Shutdown();

    // fires exactly once — right after successful start/connect
    std::function<void(ServerReplicator&)> OnServerReplicatorAwake;
    std::function<void(ClientReplicator&)> OnClientReplicatorAwake;

private:
    Engine() = default;

    void InitDataModel();
    bool StartServerInternal(uint16_t Port);

    std::unique_ptr<ServerReplicator> m_server;
    std::unique_ptr<ClientReplicator> m_client;

    // self-contained wall-clock tracking for PhysicsService::Tick's
    // RealDt — deliberately NOT reusing whatever timing Main.cpp
    // itself tracks (Client has its own for CameraController, SXS has
    // none at all). Keeping Poll() responsible for its own dt means
    // neider Main.cpp needs touching to wire physics in, and bof
    // processes get identical timing behavior for free
    std::chrono::steady_clock::time_point m_lastPollTime;
    bool                                   m_hasPolledOnce = false;
};
