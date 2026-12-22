/*
    SlateX - 2026
    SXServer — trimmed headless server built from da same engine sources
    as SXS, stripped of every production-only path (no HTTP host/join
    endpoints, no game client boot). Ships WITH da Workshop: da Studio's
    solo test spawns dis as its server child and feeds it a host script
    from a file. Everything else (place, rig, scripts) lives in da
    Workshop's own Content.
*/
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <iostream>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

#include "../Runtime/Engine.hpp"
#include "../Runtime/LuaVM.hpp"
#include "../Engine/AppSettings.h"
#include "../Engine/HttpUtil/HttpUtil.h"
#include "../Engine/Scripting/KakaScheduler.hpp"
#include "../Engine/JoinScript/JoinScriptLoader.hpp"

static std::atomic<bool> g_running { true };

static void SignalHandler(int) {
    g_running = false;
}

#ifdef _WIN32
static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* E) {
    HMODULE Mod = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCSTR>(E->ExceptionRecord->ExceptionAddress), &Mod);
    char Name[MAX_PATH] = {};
    if (Mod) GetModuleFileNameA(Mod, Name, MAX_PATH);
    std::cerr << "[SXServer] CRASH code=0x" << std::hex << E->ExceptionRecord->ExceptionCode
              << " addr=" << E->ExceptionRecord->ExceptionAddress
              << " module=" << Name
              << " offset=0x" << (reinterpret_cast<uintptr_t>(E->ExceptionRecord->ExceptionAddress) - reinterpret_cast<uintptr_t>(Mod))
              << std::dec << std::endl;
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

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
#ifdef _WIN32
    SetUnhandledExceptionFilter(CrashFilter);
#endif
    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);

    std::cout << std::unitbuf;
    std::cout << "[SXServer] headless SlateX server\n";

    // -p <port>  -hf <path host-script> — file-loaded only, no web involved
    uint16_t Port = ParsePortArg(argc, argv, 1818);
    std::string HostFile = ParseStringArg(argc, argv, "-hf", "");

    AppSettings::Get().Load();
    HttpUtil::Get().Init();
    LuaVM::Get().Init();

    if (HostFile.empty()) {
        std::cerr << "[SXServer] no -hf host script given, nothing to host\n";
        return 1;
    }
    if (!JoinScriptLoader::LoadHostFile(Port, HostFile)) {
        std::cerr << "[SXServer] failed to load host file\n";
        return 1;
    }

    std::cout << "[SXServer] hosting on port " << Port << "\n";

    auto Start = std::chrono::steady_clock::now();
    while (g_running) {
        double Now = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
        Engine::Get().Poll();
        KakaScheduler::Get().Tick(Now);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::cout << "[SXServer] shutting down\n";
    Engine::Get().Shutdown();
    return 0;
}