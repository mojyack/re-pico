// the RAND block's random word (the sdk's get_random_number: RAND64L, 4 bytes at a time, a short delay
// between the reads)
#include <hal/rng.hpp>

#include "../hw/rand.hpp"
#include "time.hpp"

namespace rng {
auto init() -> void {
}

auto fill(const noxx::Span<u8> out) -> bool {
    for(auto i = usize(0); i < out.size(); i += 4) {
        const auto v = u32(RAND_REGS.r64l);
        for(auto j = usize(0); j < 4 && i + j < out.size(); j += 1) {
            out[i + j] = u8(v >> (j * 8));
        }
        time::delay(2);
    }
    return true;
}
} // namespace rng
