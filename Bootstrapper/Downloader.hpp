/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <filesystem>
#include <functional>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include <vector>

#ifdef _WIN32
    #include <windows.h>
    #include <winhttp.h>
    #pragma comment(lib, "winhttp.lib")
#else
    #include <curl/curl.h>
#endif

// downloads a URL to a file, reporting (BytesNow, BytesTotal) as it
// goes — BytesTotal may be 0 if da server never sent a Content-Length
class Downloader {
public:
    using ProgressFn = std::function<void(uint64_t, uint64_t)>;

    static bool Download(const std::string& Url, const std::filesystem::path& Dest, const ProgressFn& OnProgress) {
#ifdef _WIN32
        return DownloadWin(Url, Dest, OnProgress);
#else
        return DownloadCurl(Url, Dest, OnProgress);
#endif
    }

private:
#ifndef _WIN32
    struct CurlCtx {
        FILE* File;
        const ProgressFn* Cb;
    };

    static size_t WriteCb(char* Ptr, size_t Size, size_t Nmemb, void* UserData) {
        auto* Ctx = static_cast<CurlCtx*>(UserData);
        return fwrite(Ptr, Size, Nmemb, Ctx->File);
    }

    static int ProgressCb(void* UserData, curl_off_t DlTotal, curl_off_t DlNow, curl_off_t, curl_off_t) {
        auto* Ctx = static_cast<CurlCtx*>(UserData);
        if (Ctx->Cb && *Ctx->Cb) (*Ctx->Cb)(static_cast<uint64_t>(DlNow), static_cast<uint64_t>(DlTotal));
        return 0;
    }

    static bool DownloadCurl(const std::string& Url, const std::filesystem::path& Dest, const ProgressFn& OnProgress) {
        CURL* Curl = curl_easy_init();
        if (!Curl) return false;

        FILE* File = fopen(Dest.string().c_str(), "wb");
        if (!File) {
            curl_easy_cleanup(Curl);
            return false;
        }

        CurlCtx Ctx{ File, &OnProgress };

        curl_easy_setopt(Curl, CURLOPT_URL, Url.c_str());
        curl_easy_setopt(Curl, CURLOPT_WRITEFUNCTION, WriteCb);
        curl_easy_setopt(Curl, CURLOPT_WRITEDATA, &Ctx);
        curl_easy_setopt(Curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(Curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(Curl, CURLOPT_XFERINFOFUNCTION, ProgressCb);
        curl_easy_setopt(Curl, CURLOPT_XFERINFODATA, &Ctx);
        curl_easy_setopt(Curl, CURLOPT_FAILONERROR, 1L);

        CURLcode Res = curl_easy_perform(Curl);

        fclose(File);
        curl_easy_cleanup(Curl);
        return Res == CURLE_OK;
    }
#else
    static std::wstring Widen(const std::string& S) {
        return std::wstring(S.begin(), S.end()); // fine — our own URLs are always plain ascii
    }

    static bool DownloadWin(const std::string& UrlStr, const std::filesystem::path& Dest, const ProgressFn& OnProgress) {
        std::wstring Url = Widen(UrlStr);

        wchar_t HostBuf[256]{}, PathBuf[2048]{};
        URL_COMPONENTS Uc{};
        Uc.dwStructSize = sizeof(Uc);
        Uc.lpszHostName = HostBuf;
        Uc.dwHostNameLength = 256;
        Uc.lpszUrlPath = PathBuf;
        Uc.dwUrlPathLength = 2048;
        if (!WinHttpCrackUrl(Url.c_str(), static_cast<DWORD>(Url.size()), 0, &Uc)) return false;

        HINTERNET hSession = WinHttpOpen(L"SlateXBootstrapper/1.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) return false;

        HINTERNET hConnect = WinHttpConnect(hSession, Uc.lpszHostName, Uc.nPort, 0);
        if (!hConnect) { WinHttpCloseHandle(hSession); return false; }

        DWORD Flags = (Uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", Uc.lpszUrlPath, nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, Flags);
        if (!hRequest) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return false; }

        bool Ok = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
               && WinHttpReceiveResponse(hRequest, nullptr);

        if (Ok) {
            DWORD ContentLen = 0, LenSize = sizeof(ContentLen);
            WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX, &ContentLen, &LenSize, WINHTTP_NO_HEADER_INDEX);

            FILE* File = nullptr;
            _wfopen_s(&File, Dest.wstring().c_str(), L"wb");
            if (!File) Ok = false;

            if (Ok) {
                std::vector<char> Buf(65536);
                uint64_t Downloaded = 0;
                DWORD Avail = 0;

                while (WinHttpQueryDataAvailable(hRequest, &Avail) && Avail > 0) {
                    DWORD ToRead = std::min<DWORD>(Avail, static_cast<DWORD>(Buf.size()));
                    DWORD Read = 0;
                    if (!WinHttpReadData(hRequest, Buf.data(), ToRead, &Read)) { Ok = false; break; }
                    fwrite(Buf.data(), 1, Read, File);
                    Downloaded += Read;
                    if (OnProgress) OnProgress(Downloaded, ContentLen);
                }
                fclose(File);
            }
        }

        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Ok;
    }
#endif
};