/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include "../HttpUtil/HttpUtil.h"

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

struct SignedFetchResult {
    bool        Success = false;
    std::string Code;         // valid signed Lua source, if Success
    std::string ErrorMessage; // human-readable reason, if !Success
};

// SignedCodeFetcher — extracted from JoinScriptLoader (which used to
// have dis SAME fetch+verify logic inlined, wif TWO literal
// std::exit(0) calls buried inside on failure: one on HTTP failure,
// one on a bad Crypt signature — no error message, no chance for ANY
// script to react, da whole process just vanished). Dis version NEVER
// crashes/exits — always returns, error message included, da caller
// decides what to do (JoinScriptLoader still bails da whole process
// on failure since dere's nothing running yet to show an error IN, but
// CoreGuiService::AddCore/AssetResolver — which run WHILE da game is
// live — report failures via NetworkService.ErrorOccured instead and
// keep going)
class ENGINE_API SignedCodeFetcher {
public:
    // Url — full URL, already resolved (BaseUrl + endpoint/path). GET
    // request. Still used by Host/Join's own fixed endpoints
    static SignedFetchResult Fetch(const std::string& Url);

    // same verify contract, POST request wif a body — used by
    // AssetResolver (real backend route sends da asset id as a POSTed
    // form field, not baked into da URL path)
    static SignedFetchResult FetchPost(const std::string& Url, const std::string& Body,
                                         const std::string& ContentType = "application/x-www-form-urlencoded");

private:
    // shared verify step (Crypt::VerifySign) for bof GET and POST paths
    static SignedFetchResult VerifyResponse(const HttpResponse& Resp);
};