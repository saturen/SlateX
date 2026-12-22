/*
    SlateX - 2026
*/
#pragma once
#include <cstdint>
#include <string>
#include "../Crypt/Crypt.h" // ENGINE_API

struct JoinTicket {
    uint8_t  Version   = 1;
    uint64_t UserId    = 0;
    uint32_t ServerId  = 0;
    uint32_t ExpiresAt = 0;
};

enum class TicketStatus {
    Ok,
    BadEncoding,
    BadLength,
    BadSignature,
    BadVersion,
    Expired,
};

struct TicketResult {
    TicketStatus Status = TicketStatus::BadEncoding;
    JoinTicket   Ticket; // only meaningful when Status == Ok
    bool Ok() const { return Status == TicketStatus::Ok; }
};

class ENGINE_API JoinTicketCodec {
public:
    static constexpr size_t kPayloadSize = 17;
    static constexpr size_t kSigSize     = 64;

    // Now == 0 means "use system clock". ServerId matching is da caller's
    // job (server compares against its own id)
    static TicketResult Verify(const std::string& Base64Url, uint32_t Now = 0);

    // same, but wif an explicit public key (32 bytes) — for tests
    static TicketResult VerifyWithKey(const std::string& Base64Url, const unsigned char* PubKey32, uint32_t Now = 0);

    static const char* StatusToString(TicketStatus S);
};