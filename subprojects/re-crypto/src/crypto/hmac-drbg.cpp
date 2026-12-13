#include <noxx/algorithm.hpp>
#include <noxx/platform.hpp>

#include "hmac-drbg.hpp"

namespace crypto {
auto HmacDrbg::update(const noxx::Span<const u8> data) -> void {
    for(auto round = u8(0); round < 2; round += 1) {
        auto mac = HmacSha256(key);
        mac.update(value);
        mac.update({&round, 1});
        mac.update(data);
        mac.finish(key);
        hmac_sha256(key, value, value);
        if(data.size() == 0) {
            break;
        }
    }
}

auto HmacDrbg::instantiate(const noxx::Span<const u8> seed) -> void {
    noxx::memset(key.data, 0x00, key.size());
    noxx::memset(value.data, 0x01, value.size());
    update(seed);
}

auto HmacDrbg::generate(const noxx::Span<u8> out) -> void {
    for(auto i = usize(0); i < out.size(); i += value.size()) {
        hmac_sha256(key, value, value);
        noxx::memcpy(out.data + i, value.data, noxx::min(out.size() - i, value.size()));
    }
    update({});
}
} // namespace crypto
