/*
    SlateX - 2026
*/
#include "JoinTicket.hpp"
#include "../Crypt/ed25519.h"
#include <array>
#include <chrono>
#include <cstring>
#include <vector>

static const char kDomain[] = "opa-opa-sroslas-pizda-i-zhopa"; // domain separation: a signed script can never double as a ticket

// strict base64url — ANY char outside da alphabet fails, no padding allowed
static bool DecodeStrict(const std::string& In, std::vector<uint8_t>& Out) {
    static const std::array<int8_t, 256> T = [] {
        std::array<int8_t, 256> A{};
        for (auto& V : A) V = -1;
        const char* C = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        for (int i = 0; i < 64; i++) A[(uint8_t)C[i]] = (int8_t)i;
        return A;
    }();

    if (In.empty() || In.size() > 512 || In.size() % 4 == 1) return false;

    uint32_t Accum = 0;
    int Bits = 0;
    for (char Ch : In) {
        int8_t V = T[(uint8_t)Ch];
        if (V < 0) return false;
        Accum = (Accum << 6) | (uint32_t)V;
        Bits += 6;
        if (Bits >= 8) {
            Bits -= 8;
            Out.push_back((uint8_t)((Accum >> Bits) & 0xFF));
        }
    }
    return true;
}

static uint64_t ReadBE(const uint8_t* P, int N) {
    uint64_t V = 0;
    for (int i = 0; i < N; i++) V = (V << 8) | P[i];
    return V;
}

static TicketResult VerifyImpl(const std::string& In, uint32_t Now, const unsigned char* Key) {
    TicketResult R;

    std::vector<uint8_t> Raw;
    if (!DecodeStrict(In, Raw)) { R.Status = TicketStatus::BadEncoding; return R; }
    if (Raw.size() != JoinTicketCodec::kPayloadSize + JoinTicketCodec::kSigSize) {
        R.Status = TicketStatus::BadLength;
        return R;
    }

    const uint8_t* Payload = Raw.data();
    const uint8_t* Sig     = Raw.data() + JoinTicketCodec::kPayloadSize;

    std::vector<uint8_t> Msg(sizeof(kDomain) - 1 + JoinTicketCodec::kPayloadSize);
    std::memcpy(Msg.data(), kDomain, sizeof(kDomain) - 1);
    std::memcpy(Msg.data() + sizeof(kDomain) - 1, Payload, JoinTicketCodec::kPayloadSize);

    int Ok;
    if (Key) {
        Ok = ed25519_verify(Sig, Msg.data(), Msg.size(), Key);
    } else {
        Ok = Crypt::VerifyRaw(Msg.data(), Msg.size(), Sig) ? 1 : 0;
    }
    if (!Ok) { R.Status = TicketStatus::BadSignature; return R; }

    // signature is good — only NOW da fields can be trusted
    R.Ticket.Version   = Payload[0];
    R.Ticket.UserId    = ReadBE(Payload + 1, 8);
    R.Ticket.ServerId  = (uint32_t)ReadBE(Payload + 9, 4);
    R.Ticket.ExpiresAt = (uint32_t)ReadBE(Payload + 13, 4);

    if (R.Ticket.Version != 1) { R.Status = TicketStatus::BadVersion; return R; }

    if (Now == 0)
        Now = (uint32_t)std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    if (Now >= R.Ticket.ExpiresAt) { R.Status = TicketStatus::Expired; return R; }

    R.Status = TicketStatus::Ok;
    return R;
}

TicketResult JoinTicketCodec::Verify(const std::string& Base64Url, uint32_t Now) {
    return VerifyImpl(Base64Url, Now, nullptr);
}

TicketResult JoinTicketCodec::VerifyWithKey(const std::string& Base64Url, const unsigned char* PubKey32, uint32_t Now) {
    return VerifyImpl(Base64Url, Now, PubKey32);
}

const char* JoinTicketCodec::StatusToString(TicketStatus S) {
    switch (S) {
        case TicketStatus::Ok:           return "ok";
        case TicketStatus::BadEncoding:  return "ticket is not valid base64url";
        case TicketStatus::BadLength:    return "ticket has wrong length";
        case TicketStatus::BadSignature: return "ticket signature is invalid";
        case TicketStatus::BadVersion:   return "unsupported ticket version";
        case TicketStatus::Expired:      return "ticket expired";
    }
    return "?";
}