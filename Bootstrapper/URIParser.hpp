/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <string_view>
#include <optional>
#include <cstdint>
#include <cstring>
#include <array>
#include <vector>
#include <chrono>

// binary ticket layout (all multi-byte fields big-endian, so dis
// doesnt silently break if we ever run on someting oder dan x86):
//
//   [1]  Version
//   [8]  UserId
//   [4]  ServerId  — client resolves IP/Port from dis itself (API
//        lookup), no need to carry dem in da ticket at all
//   [4]  ExpiresAt (unix timestamp)
//   [64] Signature — Ed25519 over "slatex-join-ticket-v1" || da 17
//        bytes above. Bootstrapper does NOT check it (dumb pipe),
//        Client and Server do (see Engine/JoinTicket)
struct JoinTicket {
    uint8_t     Version = 1;
    uint64_t    UserId = 0;
    uint32_t    ServerId = 0;
    uint32_t    ExpiresAt = 0;
    std::string Signature; // 64 raw bytes

    // real enforcement always happens Client/Server-side, dis is just
    // so da bootstrapper can log a clear message
    bool IsExpired() const {
        auto Now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        return static_cast<uint64_t>(Now) >= ExpiresAt;
    }
};

class URIParser {
public:
    // pulls "t=..." out of "slatex://join?t=<base64url>" (or any oder
    // query string shape) — returns da raw base64url substring, unparsed.
    // matches da EXACT param name "t" (not "bt=") and refuses anyting
    // dat isnt plain base64url, so nuffin weird reaches da Client cmdline
    static std::optional<std::string> ExtractTicketParam(const std::string& Uri) {
        size_t QueryPos = Uri.find('?');
        if (QueryPos == std::string::npos) return std::nullopt;

        std::string Query = "&" + Uri.substr(QueryPos + 1);
        size_t Start = Query.find("&t=");
        if (Start == std::string::npos) return std::nullopt;
        Start += 3;

        size_t End = Query.find('&', Start);
        std::string Value = Query.substr(Start, End == std::string::npos ? std::string::npos : End - Start);

        if (Value.empty() || Value.size() > 512) return std::nullopt;
        for (char C : Value) {
            bool Ok = (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') ||
                      (C >= '0' && C <= '9') || C == '-' || C == '_';
            if (!Ok) return std::nullopt;
        }
        return Value;
    }

    // decodes da base64url blob into a JoinTicket. never throws/crashes
    // on garbage input (dis is untrusted, comes straight from
    // whatever a user pasted into deir browser/terminal) — returns
    // std::nullopt on ANY malformed/truncated data. Dis does NOT
    // verify da signature, it just reads da fields (for logging)
    static std::optional<JoinTicket> Parse(const std::string& Base64Url) {
        auto Bytes = Base64Decode(Base64Url);
        if (!Bytes) return std::nullopt;

        Reader R(*Bytes);
        JoinTicket Ticket;

        if (!R.ReadU8(Ticket.Version)) return std::nullopt;

        if (!R.ReadU64(Ticket.UserId)) return std::nullopt;
        if (!R.ReadU32(Ticket.ServerId)) return std::nullopt;
        if (!R.ReadU32(Ticket.ExpiresAt)) return std::nullopt;
        if (!R.ReadBytes(Ticket.Signature, 64)) return std::nullopt;

        return Ticket;
    }

private:
    // tiny bounds-checked cursor over da decoded byte buffer — every
    // Read* returns false instead of crashing if dere arent enough
    // bytes left, so a truncated/corrupt ticket just fails to parse
    // instead of reading out of bounds
    struct Reader {
        const std::vector<uint8_t>& Data;
        size_t Pos = 0;
        explicit Reader(const std::vector<uint8_t>& D) : Data(D) {}

        bool ReadU8(uint8_t& Out) {
            if (Pos + 1 > Data.size()) return false;
            Out = Data[Pos];
            Pos += 1;
            return true;
        }
        bool ReadU16(uint16_t& Out) {
            if (Pos + 2 > Data.size()) return false;
            Out = (static_cast<uint16_t>(Data[Pos]) << 8) | Data[Pos + 1];
            Pos += 2;
            return true;
        }
        bool ReadU32(uint32_t& Out) {
            if (Pos + 4 > Data.size()) return false;
            Out = (static_cast<uint32_t>(Data[Pos]) << 24) | (static_cast<uint32_t>(Data[Pos + 1]) << 16)
                | (static_cast<uint32_t>(Data[Pos + 2]) << 8) | Data[Pos + 3];
            Pos += 4;
            return true;
        }
        bool ReadU64(uint64_t& Out) {
            if (Pos + 8 > Data.size()) return false;
            Out = 0;
            for (int i = 0; i < 8; i++) Out = (Out << 8) | Data[Pos + i];
            Pos += 8;
            return true;
        }
        bool ReadString(std::string& Out) {
            uint16_t Len;
            if (!ReadU16(Len)) return false;
            if (Pos + Len > Data.size()) return false;
            Out.assign(reinterpret_cast<const char*>(&Data[Pos]), Len);
            Pos += Len;
            return true;
        }
        bool ReadBytes(std::string& Out, size_t Len) {
            if (Pos + Len > Data.size()) return false;
            Out.assign(reinterpret_cast<const char*>(&Data[Pos]), Len);
            Pos += Len;
            return true;
        }
    };

    static std::optional<std::vector<uint8_t>> Base64Decode(const std::string& In) {
        // base64URL alphabet (RFC 4648 §5) — '-'/'_' instead of '+'/
        // '/', no padding. Chosen specifically so a ticket embedded in
        // a slatex://...?t=<dis> URI never contains a character dat
        // needs percent-encoding
        static constexpr std::array<int8_t, 256> Table = [] {
            std::array<int8_t, 256> T{};
            for (auto& V : T) V = -1;
            const char* Chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
            for (int i = 0; i < 64; i++) T[static_cast<uint8_t>(Chars[i])] = static_cast<int8_t>(i);
            return T;
        }();

        std::vector<uint8_t> Out;
        Out.reserve(In.size() / 4 * 3);

        int Bits = 0, Accum = 0;
        for (char C : In) {
            int8_t Val = Table[static_cast<uint8_t>(C)];
            if (Val < 0) return std::nullopt; // was "continue" — silently skipping junk is how stuff slips into da cmdline

            Accum = ((Accum << 6) | Val) & 0xFFFF; // only da low bits matter, keeps it from overflowing int
            Bits += 6;
            if (Bits >= 8) {
                Bits -= 8;
                Out.push_back(static_cast<uint8_t>((Accum >> Bits) & 0xFF));
            }
        }

        if (Out.empty()) return std::nullopt;
        return Out;
    }
};