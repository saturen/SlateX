#pragma once
#include <cstddef>
#include <string>
#include <utility>

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

class ENGINE_API Crypt {
public:
    static std::pair<bool, std::string> VerifySign(const std::string& content);

    static std::string Base64Decode(const std::string& input);

    static bool VerifyRaw(const unsigned char* Msg, size_t Len, const unsigned char* Sig);

private:
    static const unsigned char kPublicKey[32];
};