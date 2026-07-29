#pragma once
#include <noxx/macros/field.hpp>
#include <noxx/macros/join.hpp>

// morse rate codes (ref morse_driver/morse_rate_code.h)
namespace halow {
// bandwidth index (enum dot11_bandwidth)
struct RateBw {
    enum : u32 {
        Bw1Mhz  = 0,
        Bw2Mhz  = 1,
        Bw4Mhz  = 2,
        Bw8Mhz  = 3,
        Bw16Mhz = 4,
    };
};

// preamble (enum morse_rate_preamble); the 11b/g preambles are omitted
struct RatePreamble {
    enum : u32 {
        S1gLong  = 0,
        S1gShort = 1,
        S1g1Mhz  = 2,
    };
};

// rate code fields (MORSE_RATECODE_*)
struct RateCode {
    constexpr static auto Preamble         = FIELD(0x0000'000f); // RatePreamble
    constexpr static auto McsIndex         = FIELD(0x0000'00f0);
    constexpr static auto NssIndex         = FIELD(0x0000'0700);
    constexpr static auto BwIndex          = FIELD(0x0000'3800); // RateBw
    constexpr static auto LdpcFlag         = FIELD(0x0000'4000);
    constexpr static auto StbcFlag         = FIELD(0x0000'8000);
    constexpr static auto RtsFlag          = FIELD(0x0001'0000);
    constexpr static auto Cts2SelfFlag     = FIELD(0x0002'0000);
    constexpr static auto ShortGiFlag      = FIELD(0x0004'0000);
    constexpr static auto TravPilotsFlag   = FIELD(0x0008'0000);
    constexpr static auto CtrlResp1MhzFlag = FIELD(0x0010'0000);
    constexpr static auto DupFormatFlag    = FIELD(0x0020'0000);
    constexpr static auto DupBwIndex       = FIELD(0x01c0'0000); // RateBw
};

// ref morse_ratecode_init
constexpr auto make_rate_code(const u32 bw_index, const u32 nss_index, const u32 mcs_index, const u32 preamble) -> u32 {
    return COMBINE(RateCode, ::BwIndex(bw_index), ::NssIndex(nss_index), ::McsIndex(mcs_index), ::Preamble(preamble));
}

// s1g rate with the mandatory preamble for the bandwidth
// (ref morse_ratecode_update_s1g_bw_preamble)
constexpr auto make_s1g_rate_code(const u32 bw_index, const u32 nss_index, const u32 mcs_index) -> u32 {
    const auto preamble = bw_index == RateBw::Bw1Mhz ? RatePreamble::S1g1Mhz : RatePreamble::S1gShort;
    return make_rate_code(bw_index, nss_index, mcs_index, preamble);
}
static_assert(make_s1g_rate_code(RateBw::Bw1Mhz, 0, 0) == 2);
static_assert(make_s1g_rate_code(RateBw::Bw2Mhz, 0, 0) == (1 << 11 | 1));
} // namespace halow
