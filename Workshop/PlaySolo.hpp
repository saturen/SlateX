/*
    SlateX - 2026
*/
#pragma once
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include "../Engine/FemkaDM/Instance.hpp"

// PlaySolo — Studio's play session. A headless SXServer.exe child
// (trimmed engine build, ships with da Workshop) owns da SERVER context
// (IsProcessServer=true, real ServerReplicator); Studio joins it as da
// CLIENT through da real join pipeline — generated solo scripts run at
// Layer::Join, snapshot replicates down, LocalPlayer packet lands,
// HumanoidController finds LocalPlayer and walks him.
//
// ONE DataModel, no juggling: da editor place gets saved to a temp file,
// den da singleton gets wiped IN PLACE (content nuked under da root,
// NetIds stripped, LocalPlayer cleared, edit gate off) and da SAME tree
// joins as da client — da snapshot lands right into it. Stop reverses it
// da same way: ids stripped, session instances nuked, physics paused,
// saved place reloaded into da same DM, editor ref ids re-minted. Da
// singleton never swaps, so Lua globals, panel refs and da id registry
// stay honest da whole time.
class PlaySolo {
public:
    static PlaySolo& Get();

    bool IsPlaying() const { return m_playing; }

    bool Start();
    void Stop();

    // main thread only — moves piped server stdout into da Output panel
    void FlushServerLog();

private:
    PlaySolo() = default;

    bool SpawnServer();
    void PrepForSession();
    void ReaderLoop();

    bool m_playing = false;

    void* m_child    = nullptr;
    void* m_pipeRead = nullptr;
    std::thread m_reader;

    std::mutex m_linesMutex;
    std::deque<std::string> m_lines;

    // holds place.slpx — da server child's boot input AND da editor's
    // way back at Stop. One file, two jobs
    std::string m_tempDir;
    uint16_t m_port = 0;
};
