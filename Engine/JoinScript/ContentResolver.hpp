/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <vector>
#include <optional>
#include <iostream>
#include <fstream>
#include <filesystem>
#include "AssetResolver.hpp"
#include "../Crypt/Crypt.h"

// resolves an asset reference into raw bytes, ready to hand to
// whatever loader (image/mesh) needs dem. Two schemes:
//
//   slxid://<id>       — network, goes through AssetResolver/
//                         SignedCodeFetcher, signature-verified. Used
//                         for EVERYTING scripts touch, and for any
//                         texture/mesh dat needs to be a real,
//                         verified network asset
//   slxcontent://<path> — LOCAL only, resolves to Content/<path> on
//                         disk, no network, no signature check at
//                         all. Textures/meshes ONLY — never scripts,
//                         dis is specifically an escape hatch for
//                         locally-shipped art assets dat dont need
//                         (and shouldnt get) da full network+sign
//                         round-trip just to load a built-in skybox
class ContentResolver {
public:
    static std::optional<std::vector<uint8_t>> Resolve(const std::string& Ref) {
        if (Ref.rfind("slxcontent://", 0) == 0)
            return ResolveLocal(Ref.substr(13));

        if (Ref.rfind("slxid://", 0) == 0)
            return ResolveNetwork(Ref);

        return std::nullopt; // unrecognized scheme
    }

private:
    static std::optional<std::vector<uint8_t>> ResolveLocal(const std::string& RelPath) {
        std::filesystem::path Full = std::filesystem::path("Content") / RelPath;

        std::ifstream In(Full, std::ios::binary);
        if (!In) return std::nullopt;

        In.seekg(0, std::ios::end);
        auto Size = In.tellg();
        if (Size < 0) return std::nullopt;

        std::vector<uint8_t> Out(static_cast<size_t>(Size));
        In.seekg(0);
        In.read(reinterpret_cast<char*>(Out.data()), Size);
        return Out;
    }

    // slxid:// textures/meshes go through da EXACT same signed
    // wire-format as scripts (--|pslx|sign|<sig>|<payload>, verified
    // by Crypt::VerifySign inside AssetResolver/SignedCodeFetcher
    // already) — da only difference is <payload> is base64-of-raw-
    // bytes instead of Lua source text for a non-script asset, so all
    // we add on top here is decoding dat base64 back into real bytes
    static std::optional<std::vector<uint8_t>> ResolveNetwork(const std::string& Ref) {
        auto Fetch = AssetResolver::Resolve(Ref);
        if (!Fetch.Success) {
            std::cerr << "[ContentResolver] " << Ref << ": " << Fetch.ErrorMessage << "\n";
            return std::nullopt;
        }

        std::string Decoded = Crypt::Base64Decode(Fetch.Code);
        if (Decoded.empty()) {
            std::cerr << "[ContentResolver] " << Ref << ": payload is not base64 (" << Fetch.Code.size() << " bytes) - endpoint must send base64(file bytes)\n";
            return std::nullopt;
        }

        return std::vector<uint8_t>(Decoded.begin(), Decoded.end());
    }
};
