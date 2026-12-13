#pragma once
#include <noxx/int.hpp>
#include <noxx/macros/field.hpp>
namespace connect::dot1x {
struct Header {
    struct Type {
        enum : u8 {
            Key = 3,
        };
    };

    u8  version;
    u8  type;
    u16 length;
} __attribute__((packed));

// ref struct wpa_eapol_key
struct KeyPacket {
    // ref EAPOL_KEY_TYPE_*
    struct Type {
        enum : u8 {
            RSN = 2,
        };
    };

    // ref WPA_KEY_INFO_*
    struct Info {
        constexpr static auto Type        = FIELD(0b0000'0000'0000'0111, AKMDefined, 0, );
        constexpr static auto KeyType     = FIELD(0b0000'0000'0000'1000, Pairwise, 1, );
        constexpr static auto Install     = FIELD(0b0000'0000'0100'0000);
        constexpr static auto Ack         = FIELD(0b0000'0000'1000'0000);
        constexpr static auto Mic         = FIELD(0b0000'0001'0000'0000);
        constexpr static auto Secure      = FIELD(0b0000'0010'0000'0000);
        constexpr static auto EncrKeyData = FIELD(0b0001'0000'0000'0000);
    };

    u8  type; // Type
    u16 info; // Info
    u16 keysize;
    u64 replay;
    u8  nonce[32];
    u8  iv[16];
    u8  rsc[8];
    u8  _reserved[8];
    u8  mic[16];
    u16 datalen;
} __attribute__((packed));
} // namespace connect::dot1x
