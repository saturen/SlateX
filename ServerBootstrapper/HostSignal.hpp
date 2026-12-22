/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <vector>
#include <array>
#include <optional>
#include <cstdint>
#include <openssl/hmac.h>
#include <openssl/crypto.h>

// binary signal layout (all multi-byte fields big-endian):
//
//   [1]   Version
//   [4]   PlaceId
//   [2]   Port
//   [2+N] TokenLen, Token bytes — da servers.token itself, dis process
//         never inspects/verifies it, just carries it through to -t
//   [32]  HMAC-SHA256 over everyting above, keyed by da shared secret
//         from dis bootstrapper's own config — dis IS da actual proof
//         "da signal really came from our own site", not da token
struct HostSignal {
    uint8_t     Version = 1;
    uint32_t    PlaceId = 0;
    uint16_t    Port = 0;
    std::string Token;
};

class HostSignalParser {
public:
    // Raw is da FULL message, MAC included, already de-framed from da
    // TCP length-prefix by da caller. Verifies da trailing HMAC first
    // (constant-time compare — a naive memcmp here would leak timing
    // info about how much of da MAC matched, exactly da kind of
    // mistake dat turns "we have a secret" into "we might as well not"),
    // den parses fields ONLY if dat passed. Never crashes/throws on
    // garbage — dis listens on a raw socket, anyting could show up
    static std::optional<HostSignal> ParseAndVerify(const std::vector<uint8_t>& Raw, const std::string& SharedSecret) {
        if (Raw.size() < 32) return std::nullopt; // not even room for da trailing MAC

        size_t PayloadLen = Raw.size() - 32;
        auto Computed = ComputeHmac(Raw.data(), PayloadLen, SharedSecret);

        if (CRYPTO_memcmp(Computed.data(), Raw.data() + PayloadLen, 32) != 0)
            return std::nullopt;

        Reader R(Raw, PayloadLen);
        HostSignal Signal;

        if (!R.ReadU8(Signal.Version)) return std::nullopt;
        if (Signal.Version != 1) return std::nullopt; // unknown format, dont guess

        if (!R.ReadU32(Signal.PlaceId)) return std::nullopt;
        if (!R.ReadU16(Signal.Port)) return std::nullopt;
        if (!R.ReadString(Signal.Token)) return std::nullopt;

        return Signal;
    }

private:
    static std::array<uint8_t, 32> ComputeHmac(const uint8_t* Data, size_t Len, const std::string& Key) {
        std::array<uint8_t, 32> Out{};
        unsigned int OutLen = 0;
        HMAC(EVP_sha256(), Key.data(), static_cast<int>(Key.size()), Data, Len, Out.data(), &OutLen);
        return Out;
    }

    // bounds-checked cursor, capped at Limit (da payload length, NOT
    // da full buffer — never reads into da trailing MAC as if it were
    // a data field, even if a field's stated length would otherwise
    // reach dat far)
    struct Reader {
        const std::vector<uint8_t>& Data;
        size_t Limit;
        size_t Pos = 0;
        Reader(const std::vector<uint8_t>& D, size_t L) : Data(D), Limit(L) {}

        bool ReadU8(uint8_t& Out) {
            if (Pos + 1 > Limit) return false;
            Out = Data[Pos];
            Pos += 1;
            return true;
        }
        bool ReadU16(uint16_t& Out) {
            if (Pos + 2 > Limit) return false;
            Out = (static_cast<uint16_t>(Data[Pos]) << 8) | Data[Pos + 1];
            Pos += 2;
            return true;
        }
        bool ReadU32(uint32_t& Out) {
            if (Pos + 4 > Limit) return false;
            Out = (static_cast<uint32_t>(Data[Pos]) << 24) | (static_cast<uint32_t>(Data[Pos + 1]) << 16)
                | (static_cast<uint32_t>(Data[Pos + 2]) << 8) | Data[Pos + 3];
            Pos += 4;
            return true;
        }
        bool ReadString(std::string& Out) {
            uint16_t Len;
            if (!ReadU16(Len)) return false;
            if (Pos + Len > Limit) return false;
            Out.assign(reinterpret_cast<const char*>(&Data[Pos]), Len);
            Pos += Len;
            return true;
        }
    };
};