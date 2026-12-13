#pragma once
#include <crypto/p256.hpp>
#include <crypto/rng.hpp>
#include <noxx/span.hpp>

#include "mac-addr.hpp"

#include <noxx/bytes-alias.hpp>

// SAE (Simultaneous Authentication of Equals) for WPA3, group 19 (P-256),
// hash-to-element PWE only (sae_pwe=1). Ref IEEE 802.11-2020 12.4 and
// hostap/src/common/sae.c. The caller (halow) wraps these payloads in 802.11
// authentication frames and drives the commit/confirm exchange.
namespace connect::sae {
bytes_alias(KCK, 32); // Key Confirmation Key
bytes_alias(PMK, 32); // Pairwise Master Key

// 802.11 status codes carried in the SAE authentication frame
constexpr auto status_hash_to_element = u16(126);
constexpr auto status_anti_clogging   = u16(76);

// Password token: PT = SSWU(u1) + SSWU(u2), fixed per (ssid, password) and
// reusable across connections. Derived once, off the connect hot path.
auto derive_pt(noxx::Span<const u8> ssid, noxx::Span<const u8> password) -> crypto::p256::Point;

// One SAE handshake against one peer. start() begins (or restarts) it; the
// other calls must follow in protocol order, each after the previous succeeded.
struct Session {
    crypto::p256::Point pwe;  // val * PT
    crypto::Bn256       rand; // secret
    crypto::Bn256       own_scalar;
    crypto::p256::Point own_element; // -(mask * PWE)
    crypto::Bn256       peer_scalar;
    crypto::p256::Point peer_element;
    KCK                 kck;
    PMK                 pmk;
    u16                 send_confirm;

    // derive PWE from PT and the two MACs, then pick a random commit scalar/element.
    auto start(const crypto::p256::Point& pt, MacAddrRef own_mac, MacAddrRef peer_mac, crypto::Rng& rng) -> bool;

    // write the SAE commit payload: group(le16) | scalar(32) | element(64),
    // followed by an optional anti-clogging token container (H2E). returns the
    // number of bytes written, or 0 on insufficient space.
    auto write_commit(noxx::Span<u8> out, noxx::Span<const u8> token = {}) const -> usize;

    // parse the peer's commit payload (group | scalar | element | ...),
    // validate it, and derive KCK/PMK.
    auto read_commit(noxx::Span<const u8> payload) -> bool;

    // write the SAE confirm payload: send-confirm(le16) | confirm(32).
    // returns bytes written or 0.
    auto write_confirm(noxx::Span<u8> out) -> usize;

    // verify the peer's confirm payload (send-confirm | confirm)
    auto verify_confirm(noxx::Span<const u8> payload) const -> bool;
};
} // namespace connect::sae

#include <noxx/bytes-alias.hpp>
