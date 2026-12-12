// random bytes from HMAC_DRBG seeded with the adc's noise. the RAND block is no random source: RAND64L is
// a 32-bit galois lfsr (the crc-32 polynomial) stepping on every read and at ~284 kHz, RAND64H the bits
// shifted out of it (sessions/016). single conversions of the band gap and vbat (through the pmu mux)
// vary by 2-3 codes with a min-entropy of 0.4-0.8 bits each and no correlation with the previous one:
// 1024 of them (~0.3 s) hashed with sha-256 make the entropy input.
#include <hal/rng.hpp>

#include "../../../crypto/hmac-drbg.hpp"
#include "../hw/rand.hpp"
#include "adc.hpp"
#include "time.hpp"

namespace rng {
namespace {
constexpr auto samples_per_source = 512;
constexpr auto sources            = noxx::to_array({adc::Pmu::Vbg, adc::Pmu::Vbat});

auto drbg   = crypto::HmacDrbg();
auto seeded = false;
} // namespace

auto init() -> void {
    if(seeded) {
        return;
    }
    auto hash  = crypto::Sha256();
    auto chunk = noxx::Array<u16, 64>::uninit();
    for(const auto source : sources.data) {
        for(auto i = 0; i < samples_per_source; i += int(chunk.size())) {
            adc::samples(source, chunk);
            hash.update({(const u8*)chunk.data, sizeof(chunk.data)});
        }
    }
    // the entropy input, then a nonce (the time and the lfsr, not secret)
    auto seed = noxx::Array<u8, 32 + 16>::uninit();
    hash.finish(noxx::Span<u8, 32>{seed.data});
    const auto now  = time::now();
    const auto rand = u64(RAND_REGS.r64h) << 32 | RAND_REGS.r64l;
    __builtin_memcpy(seed.data + 32, &now, 8);
    __builtin_memcpy(seed.data + 40, &rand, 8);
    drbg.instantiate(seed);
    seeded = true;
}

auto fill(const noxx::Span<u8> out) -> bool {
    init();
    drbg.generate(out);
    return true;
}
} // namespace rng
