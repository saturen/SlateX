/*
    SlateX - 2026
*/
#include "JoinScriptLoader.hpp"
#include "SignedCodeFetcher.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include "../AppSettings.h"
#include <iostream>
#include <fstream>
#include <iterator>
#include <cstdlib>

// =============================================
//  defaults
// =============================================
const char* JoinScriptLoader::kHardcodedBaseUrl = "https://localhost";
const char* JoinScriptLoader::kHostEndpoint     = "/GameApi/Generic/Host";
const char* JoinScriptLoader::kJoinEndpoint     = "/GameApi/Generic/Join";

void JoinScriptLoader::ValidateBaseUrl() {
    const auto& cfgBase = AppSettings::Get().BaseUrl;
    if (cfgBase != kHardcodedBaseUrl) {
        // deliberately still a hard stop, NOT routed through
        // SignedCodeFetcher/NetworkService — dis is an anti-tampering
        // check (config points somewhere oder dan da official server),
        // not a recoverable NETWORK error. Everyting else in dis file
        // used to exit(0) da SAME abrupt way for genuinely recoverable
        // failures (HTTP down, bad signature) — dose got fixed, dis
        // one's an intentional "dis build is misconfigured, stop" case
        std::exit(0);
    }
}

// trims "https://"/"http://" required __JoinAddress__
// just host, nothing special
std::string JoinScriptLoader::StripScheme(const std::string& Url) {
    auto pos = Url.find("://");
    return (pos == std::string::npos) ? Url : Url.substr(pos + 3);
}

bool JoinScriptLoader::LoadFromEndpoint(const std::string& Endpoint, const std::string& LogTag, uint16_t Port) {
    ValidateBaseUrl();

    const std::string url     = std::string(kHardcodedBaseUrl) + Endpoint;
    const std::string address = StripScheme(kHardcodedBaseUrl);

    std::cout << "[" << LogTag << "] Fetching: " << url << "\n";

    // used to have da HTTP-fetch + Crypt::VerifySign logic inlined
    // right here, wif a raw std::exit(0) on eider failure — no error
    // message, no chance for anyting to react, da window just vanished.
    // SignedCodeFetcher extracts dat SAME logic widout da crash — dis
    // is still da FIRST script dis process ever runs dough (nothing's
    // listening for NetworkService.ErrorOccured yet, dere's no CoreGui
    // Starter loaded to show anyting), so report a logged `return false`
    // and let da client continue into its empty-scene render loop.
    auto Fetch = SignedCodeFetcher::Fetch(url);
    if (!Fetch.Success) {
        std::cerr << "[" << LogTag << "] " << Fetch.ErrorMessage << "\n";
        return false;
    }
    std::cout << "[" << LogTag << "] Signature OK, " << Fetch.Code.size() << " bytes of code\n";

    KakaScheduler::Get().GetLua()["__JoinPort__"]    = Port;
    KakaScheduler::Get().GetLua()["__JoinAddress__"] = address;

    bool spawned = KakaScheduler::Get().SpawnCode(Fetch.Code, 0.0, LogTag, ScriptLayer::Join);
    if (!spawned) {
        std::cerr << "[" << LogTag << "] Failed to spawn (syntax error?)\n";
        return false;
    }

    std::cout << "[" << LogTag << "] Running on layer 0, tasks now: "
              << KakaScheduler::Get().TaskCount() << "\n";
    return true;
}

bool JoinScriptLoader::LoadScriptFile(const std::string& Path, const std::string& LogTag,
                                      uint16_t Port, const std::string& Address) {
    std::ifstream In(Path, std::ios::binary);
    if (!In) {
        std::cerr << "[" << LogTag << "] cant open script file: " << Path << "\n";
        return false;
    }
    std::string Code((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());

    std::cout << "[" << LogTag << "] " << Code.size() << " bytes from " << Path << "\n";

    KakaScheduler::Get().GetLua()["__JoinPort__"]    = Port;
    KakaScheduler::Get().GetLua()["__JoinAddress__"] = Address;

    bool spawned = KakaScheduler::Get().SpawnCode(Code, 0.0, LogTag, ScriptLayer::Join);
    if (!spawned) {
        std::cerr << "[" << LogTag << "] Failed to spawn (syntax error?)\n";
        return false;
    }
    return true;
}

bool JoinScriptLoader::LoadHost(uint16_t Port, const std::string& Endpoint) {
    return LoadFromEndpoint(Endpoint, "HostScript", Port);
}

bool JoinScriptLoader::LoadJoin(uint16_t Port, const std::string& Endpoint) {
    return LoadFromEndpoint(Endpoint, "JoinScript", Port);
}

bool JoinScriptLoader::LoadHostFile(uint16_t Port, const std::string& Path) {
    return LoadScriptFile(Path, "HostScript", Port, "127.0.0.1");
}

bool JoinScriptLoader::LoadJoinFile(uint16_t Port, const std::string& Path, const std::string& Address) {
    return LoadScriptFile(Path, "JoinScript", Port, Address);
}
