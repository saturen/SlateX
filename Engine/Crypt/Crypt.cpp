/*
    SlateX - 2026
*/

#include "Crypt.h"
#include "ed25519.h"
#include <iostream>
#include <sstream>
#include <vector>

const unsigned char Crypt::kPublicKey[32] = { 0x62, 0xfa, 0x5c, 0x04, 0xca, 0x62, 0xba, 0xe5, 0xb4, 0x05, 0xcb, 0xcc, 0xc5, 0x9a, 0x14, 0x31, 0x6a, 0x9c, 0x00, 0x4d, 0x1a, 0x3a, 0xcb, 0x7e, 0x45, 0x5a, 0xb4, 0x77, 0x21, 0x36, 0x11, 0x34 };

//  decode base
static const std::string kBase64Chars =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Crypt::Base64Decode(const std::string& input) {
    std::string out;
    std::vector<int> T(256, -1);
    for (int i = 0; i < 64; i++)
        T[(unsigned char)kBase64Chars[i]] = i;

    int val = 0, bits = -8;
    for (unsigned char c : input) {
        if (T[c] == -1) break;
        val = (val << 6) + T[c];
        bits += 6;
        if (bits >= 0) {
            out += (char)((val >> bits) & 0xFF);
            bits -= 8;
        }
    }
    return out;
}

bool Crypt::VerifyRaw(const unsigned char* Msg, size_t Len, const unsigned char* Sig) {
    return ed25519_verify(Sig, Msg, Len, kPublicKey) != 0;
}

std::pair<bool, std::string> Crypt::VerifySign(const std::string& content) {
    const std::string prefix = "--|pslx|sign|";

    if (content.size() < prefix.size() || content.compare(0, prefix.size(), prefix) != 0) {
        std::cerr << "[Crypt] Invalid format: missing prefix\n";
        return { false, "" };
    }

    size_t sigStart = prefix.size();
    size_t sigEnd = content.find('|', sigStart);
    if (sigEnd == std::string::npos) {
        std::cerr << "[Crypt] Invalid format: missing second pipe\n";
        return { false, "" };
    }

    std::string sigBase64 = content.substr(sigStart, sigEnd - sigStart);

    size_t codeStart = sigEnd + 1;
    if (codeStart < content.size() && content[codeStart] == '\r') codeStart++;
    if (codeStart < content.size() && content[codeStart] == '\n') codeStart++;
    std::string code = content.substr(codeStart);


    std::string sigRaw = Base64Decode(sigBase64);
    if (sigRaw.size() != 64) {
        std::cerr << "[Crypt] Invalid signature length: "
            << sigRaw.size() << " (expected 64)\n";
        return { false, "" };
    }

    int ok = ed25519_verify(
        reinterpret_cast<const unsigned char*>(sigRaw.data()),
        reinterpret_cast<const unsigned char*>(code.data()),
        code.size(),
        kPublicKey
    );

    if (!ok) {
        std::cerr << "[Crypt] Signature verification FAILED\n";
        return { false, "" };
    }

    std::cout << "[Crypt] Signature OK\n";
    return { true, code };
}