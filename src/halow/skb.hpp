#pragma once
#include <noxx/macros/field.hpp>

// morse skb header, prepended to every host<->firmware frame
// (ref morse_driver/skb_header.h)
namespace halow {
constexpr auto skb_sync            = u8(0xAA); // MORSE_SKB_HEADER_SYNC
constexpr auto skb_chip_owned_sync = u8(0xBB); // MORSE_SKB_HEADER_CHIP_OWNED_SYNC

// skb channels (enum morse_skb_channel)
struct SkbChan {
    enum : u8 {
        Data               = 0x00,
        NdpFrames          = 0x01,
        DataNoAck          = 0x02,
        Beacon             = 0x03,
        Mgmt               = 0x04,
        Wiphy              = 0x05,
        InternalCritBeacon = 0x80,
        Loopback           = 0xEE,
        Command            = 0xFE,
        TxStatus           = 0xFF,
    };
};

// tx_info / tx_status flags (enum morse_tx_status_and_conf_flags);
// multi-bit fields go through Field
struct TxFlag {
    constexpr static auto NoAck             = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto NoReport          = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto CtlAmpdu          = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto HwEncrypt         = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto VifId             = FIELD(0b0000'0000'0000'0000'0000'1111'1111'0000);
    constexpr static auto KeyIdx            = FIELD(0b0000'0000'0000'0000'0111'0000'0000'0000);
    constexpr static auto PsFiltered        = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
    constexpr static auto IgnoreTwt         = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto PageInvalid       = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto NoPsBuffer        = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000);
    constexpr static auto DutyCycleCantSend = FIELD(0b0000'0000'0000'1000'0000'0000'0000'0000);
    constexpr static auto HasPv1BpnInBody   = FIELD(0b0000'0000'0010'0000'0000'0000'0000'0000);
    constexpr static auto SendAfterDtim     = FIELD(0b0000'0000'0100'0000'0000'0000'0000'0000);
    constexpr static auto WasAggregated     = FIELD(0b0000'0000'1000'0000'0000'0000'0000'0000);
    constexpr static auto FullmacReport     = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto ImmediateReport   = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

// rx_status flags (enum morse_rx_status_flags)
struct RxFlag {
    constexpr static auto Error       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto Decrypted   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto FcsIncluded = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto Eof         = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto Ampdu       = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto Ndp         = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto Uplink      = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto Ri          = FIELD(0b0000'0000'0000'0000'0000'0110'0000'0000);
    constexpr static auto NdpType     = FIELD(0b0000'0000'0000'0000'0011'1000'0000'0000);
    constexpr static auto CrcError    = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
    constexpr static auto VifId       = FIELD(0b0000'0000'0000'0001'1111'1110'0000'0000);
};

// tx_info tid_params bits (TX_INFO_TID_PARAMS_*)
struct TidParams {
    constexpr static auto MaxReorderBuf  = FIELD(0b0001'1111);
    constexpr static auto AmpduEnabled   = FIELD(0b0010'0000);
    constexpr static auto AmsduSupported = FIELD(0b0100'0000);
    constexpr static auto UseLegacyBa    = FIELD(0b1000'0000);
};

// tx_info mmss_params fields (TX_INFO_MMSS_PARAMS_*)
struct MmssParams {
    constexpr static auto Mmss       = FIELD(0b0000'1111);
    constexpr static auto MmssOffset = FIELD(0b1111'0000);
};

// tx_status ampdu_info fields (MORSE_TXSTS_AMPDU_INFO_*)
struct AmpduInfo {
    constexpr static auto Success = FIELD(0b0000'0000'0001'1111);
    constexpr static auto Len     = FIELD(0b0000'0011'1110'0000);
    constexpr static auto Tag     = FIELD(0b1111'1100'0000'0000);
};

constexpr auto skb_max_rates = usize(4); // MORSE_SKB_MAX_RATES

// ref struct morse_buff_skb_header
struct SkbHeader {
    struct RateInfo { // struct morse_skb_rate_info
        u32 rate_code;
        u8  count;
    } __attribute__((packed));

    struct TxInfo {     // struct morse_skb_tx_info
        u32      flags; // TxFlag
        u32      pkt_id;
        u8       tid;
        u8       tid_params;  // TidParams
        u8       mmss_params; // MmssParams
        u8       padding[1];
        RateInfo rates[skb_max_rates];
    } __attribute__((packed));

    struct TxStatus {   // struct morse_skb_tx_status
        u32      flags; // TxFlag
        u32      pkt_id;
        u8       tid;
        u8       channel;
        u16      ampdu_info; // AmpduInfo
        RateInfo rates[skb_max_rates];
    } __attribute__((packed));

    struct RxStatus { // struct morse_skb_rx_status
        u32 flags;    // RxFlag
        u32 rate_code;
        u16 rssi;
        u16 freq_100khz;
        u8  bss_color;
        i8  noise_dbm;
        u8  padding[2];
        u64 rx_timestamp_us;
    } __attribute__((packed));

    u8  sync; // skb_sync
    u8  channel;
    u16 len;
    u8  offset;
    u8  checksum_lower;
    u16 checksum_upper;

    union {
        TxInfo   tx_info;
        TxStatus tx_status;
        RxStatus rx_status;
    };
} __attribute__((packed));
static_assert(sizeof(SkbHeader) == 40);
} // namespace halow
