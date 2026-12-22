/*
    SlateX - 2026
*/
#include "AssetResolver.hpp"
#include "JoinScriptLoader.hpp"

std::string AssetResolver::ExtractId(const std::string& SlxId) {
    auto SchemePos = SlxId.find("://");
    return SchemePos == std::string::npos ? SlxId : SlxId.substr(SchemePos + 3);
}

SignedFetchResult AssetResolver::Resolve(const std::string& SlxId) {
    std::string Id  = ExtractId(SlxId);
    std::string Url = std::string(JoinScriptLoader::kHardcodedBaseUrl) + "/Assets/Asset";
    std::string Body = "id=" + Id;

    return SignedCodeFetcher::FetchPost(Url, Body, "application/x-www-form-urlencoded");
}