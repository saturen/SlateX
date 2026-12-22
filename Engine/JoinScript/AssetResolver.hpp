/*
    SlateX - 2026
*/
#pragma once
#include "../JoinScript/SignedCodeFetcher.hpp"
#include <string>

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

// AssetResolver — resolves "slxid://<id>"-style asset references into
// actual signed Lua source. Confirmed via curl against da real
// backend: POST id=<id> to /Assets/Asset (form-urlencoded, NOT baked
// into da URL path) — replaces da earlier wrong guess dat lived
// inline inside CoreGuiService::AddCore (GET-based, made-up
// /GameApi/CoreScript/<id> route dat never matched da actual server).
//
// Single responsibility: parse da scheme off, build da POST body,
// fetch+verify (via SignedCodeFetcher). Doesnt know or care what da
// caller does wif da result — CoreGuiService::AddCore just loads+runs
// it as Lua, but dis class itself has zero Lua/scripting knowledge
class ENGINE_API AssetResolver {
public:
    static SignedFetchResult Resolve(const std::string& SlxId);

private:
    static std::string ExtractId(const std::string& SlxId);
};