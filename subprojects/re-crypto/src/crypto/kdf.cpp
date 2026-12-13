#include <noxx/algorithm.hpp>
#include <noxx/array.hpp>
#include <noxx/platform.hpp>

#include "hmac-sha256.hpp"
#include "kdf.hpp"

namespace crypto {
namespace {
constexpr auto digest_size = Sha256::Digest::size();
} // namespace

auto hmac_sha256_vector(const noxx::Span<const u8> key, const noxx::Span<const noxx::Span<const u8>> pieces, const Sha256::DigestMutRef mac) -> void {
    auto ctx = HmacSha256(key);
    for(auto i = usize(0); i < pieces.size(); i += 1) {
        ctx.update(pieces[i]);
    }
    ctx.finish(mac);
}

auto sha256_prf(const noxx::Span<const u8> key, const noxx::Span<const u8> label, const noxx::Span<const u8> context, const noxx::Span<u8> out) -> void {
    const auto bits    = u16(out.size() * 8);
    const auto len_le  = noxx::Array<u8, 2>{u8(bits), u8(bits >> 8)};
    auto       counter = u16(1);
    for(auto pos = usize(0); pos < out.size(); pos += digest_size, counter += 1) {
        const auto ctr_le = noxx::Array<u8, 2>{u8(counter), u8(counter >> 8)};
        const auto pieces = noxx::to_array<noxx::Span<const u8>>({ctr_le, label, context, len_le});
        auto       hash   = Sha256::Digest();
        hmac_sha256_vector(key, pieces, hash);
        noxx::memcpy(out.data + pos, hash.data, noxx::min(out.size() - pos, digest_size));
    }
}

auto hkdf_expand(const noxx::Span<const u8> prk, const noxx::Span<const u8> info, const noxx::Span<u8> out) -> void {
    // RFC 5869: T(0) empty; T(i) = HMAC(prk, T(i-1) | info | i)
    auto prev = noxx::Span<const u8>();
    auto iter = u8(1);
    for(auto pos = usize(0); pos < out.size(); pos += digest_size, iter += 1) {
        const auto pieces = noxx::to_array<noxx::Span<const u8>>({prev, info, {&iter, 1}});
        auto       hash   = Sha256::Digest();
        hmac_sha256_vector(prk, pieces, hash);
        noxx::memcpy(out.data + pos, hash.data, noxx::min(out.size() - pos, digest_size));
        prev = {out.data + pos, digest_size}; // a full block unless it was the last
    }
}
} // namespace crypto
