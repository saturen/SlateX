/*
    SlateX - 2026
*/
#include "SignedCodeFetcher.hpp"
#include "../HttpUtil/HttpUtil.h"
#include "../Crypt/Crypt.h"

SignedFetchResult SignedCodeFetcher::VerifyResponse(const HttpResponse& Resp) {
    SignedFetchResult Result;

    if (!Resp.ok()) {
        Result.ErrorMessage = "HTTP failed (status " + std::to_string(Resp.status) + "): " + Resp.error;
        return Result;
    }

    auto [Valid, Code] = Crypt::VerifySign(Resp.body);
    if (!Valid) {
        Result.ErrorMessage = "signature verification failed";
        return Result;
    }

    Result.Success = true;
    Result.Code    = Code;
    return Result;
}

SignedFetchResult SignedCodeFetcher::Fetch(const std::string& Url) {
    return VerifyResponse(HttpUtil::Get().Get(Url));
}

SignedFetchResult SignedCodeFetcher::FetchPost(const std::string& Url, const std::string& Body, const std::string& ContentType) {
    return VerifyResponse(HttpUtil::Get().Post(Url, Body, ContentType));
}