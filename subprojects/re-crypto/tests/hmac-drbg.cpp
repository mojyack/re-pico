#include "crypto/hmac-drbg.hpp"
#include "util.hpp"

#include <noxx/assert.hpp>

// nist cavp HMAC_DRBG.rsp, [SHA-256] no prediction resistance, no reseed, no personalization string,
// no additional input, count 0: two generate calls, the second one's 1024 bits returned
auto main() -> int {
    constexpr auto error_value = 1;

    auto seed = noxx::Array<u8, 48>();
    ensure(test::from_hex("ca851911349384bffe89de1cbdc46e6831e44d34a4fb935ee285dd14b71a7488"
                          "659ba96c601dc69fc902940805ec0ca8",
                          seed) == int(seed.size()));
    auto drbg = crypto::HmacDrbg();
    drbg.instantiate(seed);
    auto out = noxx::Array<u8, 128>();
    drbg.generate(out);
    drbg.generate(out);
    ensure(test::matches(out, "e528e9abf2dece54d47c7e75e5fe302149f817ea9fb4bee6f4199697d04d5b89"
                              "d54fbb978a15b5c443c9ec21036d2460b6f73ebad0dc2aba6e624abf07745bc1"
                              "07694bb7547bb0995f70de25d6b29e2d3011bb19d27676c07162c8b5ccde0668"
                              "961df86803482cb37ed6d5c0bb8d50cf1f50d476aa0458bdaba806f48be9dcb8"));
    // output not a multiple of the digest size
    auto odd = noxx::Array<u8, 40>();
    drbg.generate(odd);
    return 0;
}
