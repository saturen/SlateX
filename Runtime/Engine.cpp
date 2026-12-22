/*
    SlateX - 2026
*/
#include "Engine.hpp"
#include "../Network/Transport/GNSTransport.hpp"
#include "../Network/Replicator/ServerReplicator.hpp"
#include "../Network/Replicator/ClientReplicator.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/BaseScript.hpp"
#include "../Engine/Physics/PhysicsService.hpp"
#include "../Engine/slDBG/slDBG.hpp"
#include <iostream>


Engine& Engine::Get() {
    static Engine instance;
    return instance;
}

void Engine::InitDataModel() {
    // creats datamodel
    DataModel::Get();
}

bool Engine::StartServerInternal(uint16_t Port) {
    auto transport = std::make_unique<GNSTransport>();
    m_server = std::make_unique<ServerReplicator>(std::move(transport));

    if (!m_server->Start(Port)) {
        std::cerr << "[Engine] Failed to start server on port " << Port << "\n";
        m_server.reset();
        return false;
    }

    if (OnServerReplicatorAwake) OnServerReplicatorAwake(*m_server);
    return true;
}

bool Engine::HostServer(uint16_t Port) {
    BaseScript::SetProcessIsServer(true);
    InitDataModel();
    return StartServerInternal(Port);
}

bool Engine::ConnectToServer(const std::string& Address, uint16_t Port,
                              bool SecretlyHostToo, uint16_t SecretHostPort) {
    // primary identity here is "client", even for da SecretlyHostToo
    // easter egg below — scripts dat replicate down to dis process
    // should still run as client-side ones
    BaseScript::SetProcessIsServer(false);
    InitDataModel();

    auto transport = std::make_unique<GNSTransport>();
    m_client = std::make_unique<ClientReplicator>(std::move(transport));

    if (!m_client->Connect(Address, Port)) {
        std::cerr << "[Engine] Failed to connect to " << Address << ":" << Port << "\n";
        m_client.reset();
        return false;
    }

    if (OnClientReplicatorAwake) OnClientReplicatorAwake(*m_client);

    // .......im not gonna comment that
    if (SecretlyHostToo) {
        uint16_t hostPort = SecretHostPort != 0 ? SecretHostPort : static_cast<uint16_t>(Port + 1);
        std::cout << "hostin " << hostPort << "\n";
        StartServerInternal(hostPort);
    }

    return true;
}

void Engine::Disconnect() {
    if (m_client) { m_client->Shutdown(); m_client.reset(); }
}

void Engine::Poll() {
    if (m_server) m_server->Poll();
    if (m_client) m_client->Poll();

    // self-contained dt — see m_lastPollTime's comment in Engine.hpp
    // for why dis doesnt reuse Main.cpp's own timing. First call ever
    // just seeds da clock and skips ticking physics dis one frame
    // (a dt of "however long process startup took" would be a nasty
    // first physics step otherwise)
    auto Now = std::chrono::steady_clock::now();
    if (m_hasPolledOnce) {
        float RealDt = std::chrono::duration<float>(Now - m_lastPollTime).count();
        if (auto Physics = DataModel::GetPhysicsService()) Physics->Tick(RealDt);
    }
    m_lastPollTime  = Now;
    m_hasPolledOnce = true;
}

void Engine::Shutdown() {
    // give connected cleanup scripts one bounded chance to run before
    // da replicators die under dem
    if (auto DM = std::dynamic_pointer_cast<DataModel>(DataModel::Get()))
        DM->FireShuttingDown();

    if (m_server) { m_server->Shutdown(); m_server.reset(); }
    if (m_client) { m_client->Shutdown(); m_client.reset(); }
}
