#include <crypto/hmac-sha256.hpp>
#include <crypto/kdf.hpp>
#include <noxx/buf-writer.hpp>

#include "sae.hpp"

#include <noxx/assert.hpp>

namespace connect::sae {
namespace {
constexpr auto error_value = false;

constexpr auto group_id    = u16(19);
constexpr auto scalar_len  = usize(32);
constexpr auto element_len = usize(64); // x || y

auto span(const char* const s) -> noxx::Span<const u8> {
    return {(const u8*)s, noxx::strlen(s)};
}

// u = (HKDF-Expand(seed, info, 48) mod p), then SSWU(u)
auto sswu_from_seed(const crypto::Sha256::DigestRef seed, const char* const info) -> crypto::p256::Point {
    auto pwd_value = noxx::Array<u8, 48>(); // prime_len + ceil(prime_len/2)
    crypto::hkdf_expand(seed, span(info), pwd_value);
    return crypto::p256::sswu(crypto::bn_mod_bytes(pwd_value, crypto::p256::prime));
}

auto commit_to_bin(const crypto::Bn256& scalar, const crypto::p256::Point& element, u8* const out) -> void {
    scalar.to_be_bytes(out);
    element.x.to_be_bytes(out + scalar_len);
    element.y.to_be_bytes(out + scalar_len + 32);
}

// confirm = HMAC(KCK, sc | scalar1 | element1 | scalar2 | element2)
auto confirm_hash(const KCKRef kck, const u8* const sc,
                  const crypto::Bn256& scalar1, const crypto::p256::Point& element1,
                  const crypto::Bn256& scalar2, const crypto::p256::Point& element2, crypto::Sha256::DigestMutRef out) -> void {
    auto mac = crypto::HmacSha256(kck);
    auto buf = noxx::Array<u8, scalar_len + element_len>();
    mac.update({sc, 2});
    commit_to_bin(scalar1, element1, buf.data);
    mac.update(buf);
    commit_to_bin(scalar2, element2, buf.data);
    mac.update(buf);
    mac.finish(out);
}
} // namespace

auto derive_pt(const noxx::Span<const u8> ssid, const noxx::Span<const u8> password) -> crypto::p256::Point {
    // pwd-seed = HKDF-Extract(salt = ssid, ikm = password) = HMAC-SHA256(ssid, password)
    auto seed = crypto::Sha256::Digest();
    crypto::hmac_sha256(ssid, password, seed);
    const auto p1 = sswu_from_seed(seed, "SAE Hash to Element u1 P1");
    const auto p2 = sswu_from_seed(seed, "SAE Hash to Element u2 P2");
    return crypto::p256::add(p1, p2);
}

auto Session::start(const crypto::p256::Point& pt, const MacAddrRef own_mac, const MacAddrRef peer_mac, crypto::Rng& rng) -> bool {
    // PWE = val * PT, val = H(0^32, MAX(macs) || MIN(macs)) mod (q-1) + 1
    const auto own_max = noxx::memcmp(own_mac.data, peer_mac.data, MacAddr::size()) >= 0;
    auto       addrs   = noxx::Array<u8, 2 * MacAddr::size()>();
    noxx::memcpy(addrs.data, (own_max ? own_mac : peer_mac).data, MacAddr::size());
    noxx::memcpy(addrs.data + MacAddr::size(), (own_max ? peer_mac : own_mac).data, MacAddr::size());
    auto zero     = crypto::Sha256::Digest();
    auto val_hash = crypto::Sha256::Digest();
    crypto::hmac_sha256(zero, addrs, val_hash);

    auto order_minus_1 = crypto::Bn256();
    crypto::bn_sub(order_minus_1, crypto::p256::order, crypto::Bn256::from_u32(1));
    auto val = crypto::bn_mod_bytes(val_hash, order_minus_1);
    crypto::bn_add(val, val, crypto::Bn256::from_u32(1)); // 1 <= val <= q-1, no overflow
    pwe = crypto::p256::mul(pt, val);
    ensure(!pwe.inf && crypto::p256::is_on_curve(pwe), "degenerate PWE");

    // pick commit scalar/element: 1 < rand,mask < q with (rand+mask) mod q > 1,
    // by rejection sampling
    for(auto tries = 0; tries < 64; tries += 1) {
        auto buf = noxx::Array<u8, 32>();
        ensure(rng(buf));
        rand = crypto::Bn256::from_be_bytes(buf.data);
        ensure(rng(buf));
        const auto mask = crypto::Bn256::from_be_bytes(buf.data);
        if(!crypto::p256::scalar_valid(rand) || !crypto::p256::scalar_valid(mask)) {
            continue;
        }
        own_scalar = crypto::p256::scalar_add(rand, mask);
        if(!crypto::p256::scalar_valid(own_scalar)) {
            continue;
        }
        own_element  = crypto::p256::negate(crypto::p256::mul(pwe, mask));
        send_confirm = 0;
        return true;
    }
    ensure(false, "could not generate commit scalar");
}

auto Session::write_commit(const noxx::Span<u8> out, const noxx::Span<const u8> token) const -> usize {
    constexpr auto error_value = usize(0);
    // group | scalar | element, plus optional H2E anti-clogging token container
    auto w = noxx::SpanWriter(out);
    ensure(w.append_obj(noxx::Array<u8, 2>{u8(group_id), u8(group_id >> 8)}));
    unwrap(commit, w.alloc(scalar_len + element_len));
    commit_to_bin(own_scalar, own_element, &commit);
    if(token.size() != 0) {
        ensure(token.size() < 255);
        ensure(w.append_obj(noxx::Array<u8, 3>{
            255,                  // WLAN_EID_EXTENSION
            u8(1 + token.size()), // length
            93,                   // WLAN_EID_EXT_ANTI_CLOGGING_TOKEN
        }));
        ensure(w.append_span(token));
    }
    return w.buf.data - out.data;
}

auto Session::read_commit(const noxx::Span<const u8> payload) -> bool {
    ensure(payload.size() >= 2 + scalar_len + element_len, "short commit");
    const auto group = u16(payload.data[0]) | u16(payload.data[1]) << 8;
    ensure(group == group_id, "unexpected sae group");

    peer_scalar  = crypto::Bn256::from_be_bytes(payload.data + 2);
    peer_element = crypto::p256::Point{
        crypto::Bn256::from_be_bytes(payload.data + 2 + scalar_len),
        crypto::Bn256::from_be_bytes(payload.data + 2 + scalar_len + 32),
    };
    // validate peer contribution: 1 < scalar < q, element a valid non-identity
    // curve point, and not a reflection of our own commit
    ensure(crypto::p256::scalar_valid(peer_scalar), "peer scalar out of range");
    ensure(!peer_element.inf && crypto::p256::is_on_curve(peer_element), "peer element off curve");
    ensure(!(peer_scalar == own_scalar && peer_element == own_element), "sae reflection attack");

    // K = rand * (peer_scalar * PWE + peer_element); reject identity; k = K.x
    const auto k_point = crypto::p256::mul(crypto::p256::add(crypto::p256::mul(pwe, peer_scalar), peer_element), rand);
    ensure(!k_point.inf, "degenerate K");
    auto k = noxx::Array<u8, 32>();
    k_point.x.to_be_bytes(k.data);

    // keyseed = HMAC-SHA256(0^32, k)
    auto zero    = crypto::Sha256::Digest();
    auto keyseed = crypto::Sha256::Digest();
    crypto::hmac_sha256(zero, k, keyseed);

    // context = (own_scalar + peer_scalar) mod order, 32-byte BE
    auto context = noxx::Array<u8, 32>();
    crypto::p256::scalar_add(own_scalar, peer_scalar).to_be_bytes(context.data);

    // KCK || PMK = KDF-Hash-Length(keyseed, "SAE KCK and PMK", context)
    auto out = noxx::Array<u8, KCK::size() + PMK::size()>();
    crypto::sha256_prf(keyseed, span("SAE KCK and PMK"), context, out);
    noxx::memcpy(kck.data, out.data, KCK::size());
    noxx::memcpy(pmk.data, out.data + KCK::size(), PMK::size());
    return true;
}

auto Session::write_confirm(noxx::Span<u8> out) -> usize {
    constexpr auto error_value = usize(0);
    ensure(out.size() >= 2 + crypto::Sha256::Digest::size());
    send_confirm += 1;
    out[0] = u8(send_confirm);
    out[1] = u8(send_confirm >> 8);
    confirm_hash(kck, out.data, own_scalar, own_element, peer_scalar, peer_element, {out.data + 2});
    return 2 + crypto::Sha256::Digest::size();
}

auto Session::verify_confirm(const noxx::Span<const u8> payload) const -> bool {
    ensure(payload.size() >= 2 + crypto::Sha256::Digest::size(), "short confirm");
    auto verifier = crypto::Sha256::Digest();
    confirm_hash(kck, payload.data, peer_scalar, peer_element, own_scalar, own_element, verifier);
    auto diff = u8(0);
    for(auto i = usize(0); i < verifier.size(); i += 1) {
        diff |= verifier[i] ^ payload.data[2 + i];
    }
    ensure(diff == 0, "sae confirm mismatch");
    return true;
}
} // namespace connect::sae
