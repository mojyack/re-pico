#pragma once
#include <noxx/macros/field.hpp>

// morse skb header, prepended to every host<->firmware frame
// (ref morse_driver/skb_header.h)
namespace halow {
constexpr auto skb_sync = u8(0xAA); // MORSE_SKB_HEADER_SYNC

// skb channels (enum morse_skb_channel)
struct SkbChan {
    enum : u8 {
        Data      = 0x00,
        DataNoAck = 0x02,
        Beacon    = 0x03,
        Mgmt      = 0x04,
        Loopback  = 0xEE,
        Command   = 0xFE,
        TxStatus  = 0xFF,
    };
};

// tx_info / tx_status flags (enum morse_tx_status_and_conf_flags);
// multi-bit fields go through Field
struct TxFlag {
    constexpr static auto NoAck           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto HwEncrypt       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto VifId           = FIELD(0b0000'0000'0000'0000'0000'1111'1111'0000);
    constexpr static auto KeyIdx          = FIELD(0b0000'0000'0000'0000'0111'0000'0000'0000);
    constexpr static auto ImmediateReport = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

// rx_status flags (enum morse_rx_status_flags)
struct RxFlag {
    constexpr static auto Decrypted   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto FcsIncluded = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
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
        u8       tid_params;
        u8       mmss_params;
        u8       padding[1];
        RateInfo rates[skb_max_rates];
    } __attribute__((packed));

    struct TxStatus {   // struct morse_skb_tx_status
        u32      flags; // TxFlag
        u32      pkt_id;
        u8       tid;
        u8       channel;
        u16      ampdu_info;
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
