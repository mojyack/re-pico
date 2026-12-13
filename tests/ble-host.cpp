// src/ble/host.cpp over a fake link: att mtu exchange, discovery with 16 and 128-bit uuids, long reads,
// stream writes in fragmented l2cap frames, notifications, the pairing gate, a pairing (smp.cpp) against a
// central made of the same security functions
#include <stdio.h>
#include <string.h>

#include <hal/rng.hpp>
#include <hal/time.hpp>

#include "../src/ble/host.hpp"
#include "../src/ble/sec.hpp"
#include "../src/crypto/p256.hpp"
#include "util.hpp"

// the fake link: pdus from the "central" in rx, ours collected in tx
namespace {
auto rx      = noxx::Array<ble::Pdu, 64>();
auto rx_n    = usize(0);
auto rx_pos  = usize(0);
auto tx      = noxx::Array<ble::Pdu, 64>();
auto tx_n    = usize(0);
auto tx_room = usize(16);
} // namespace

namespace ble {
auto connected() -> bool {
    return true;
}
auto recv(Pdu& pdu) -> bool {
    if(rx_pos == rx_n) {
        return false;
    }
    pdu = rx[rx_pos];
    rx_pos += 1;
    return true;
}
auto peer(u8 (&addr)[6]) -> u8 {
    memset(addr, 0x11, 6);
    return 0;
}
auto local(u8 (&addr)[6]) -> u8 {
    memset(addr, 0x22, 6);
    return 0;
}
auto event_counter() -> u16 {
    return 0;
}
auto send(const Pdu& pdu) -> bool {
    if(tx_n == tx.size()) {
        return false;
    }
    tx[tx_n] = pdu;
    tx_n += 1;
    return true;
}
auto tx_pending() -> usize {
    return 0;
}
auto tx_free() -> usize {
    return tx_room;
}
auto set_session_key(const u8 (&)[16], const u8 (&)[8]) -> void {}
auto set_rx_encryption(bool) -> void {}
auto set_tx_encryption(bool) -> void {}
auto disconnect() -> void {}
} // namespace ble

namespace rng {
auto init() -> void {}
auto fill(const noxx::Span<u8> out) -> bool {
    memset(out.data, 0x5a, out.size());
    return true;
}
} // namespace rng

namespace time {
auto now() -> u64 {
    return 0;
}
} // namespace time

namespace {
using ble::host::Attr;

// a central's l2cap frame (att channel unless given) in pdus of 27 bytes
auto central(const noxx::Span<const u8> sdu, const u8 cid = 4) -> void {
    auto frame = noxx::Array<u8, 300>();
    frame[0]   = u8(sdu.size());
    frame[1]   = u8(sdu.size() >> 8);
    frame[2]   = cid;
    memcpy(frame.data + 4, sdu.data, sdu.size());
    const auto total = sdu.size() + 4;
    for(auto off = usize(0); off < total; off += 27) {
        const auto n = total - off < 27 ? total - off : 27;
        rx[rx_n]     = {.llid = u8(off == 0 ? 2 : 1), .len = u8(n), .data = {}};
        memcpy(rx[rx_n].data, frame.data + off, n);
        rx_n += 1;
    }
}

// our att frames reassembled; the response of a request
auto responses = noxx::Array<noxx::Array<u8, 300>, 16>();
auto lens      = noxx::Array<usize, 16>();
auto count     = usize(0);

auto collect() -> void {
    count    = 0;
    auto len = usize(0);
    auto exp = usize(0);
    for(auto i = usize(0); i < tx_n; i += 1) {
        const auto& p = tx[i];
        if(p.llid == 3) {
            continue;
        }
        if(p.llid == 2) {
            len = 0;
            exp = usize(p.data[0] | p.data[1] << 8) + 4;
        }
        memcpy(responses[count].data + len, p.data, p.len);
        len += p.len;
        if(len == exp) {
            memmove(responses[count].data, responses[count].data + 4, len - 4);
            lens[count] = len - 4;
            count += 1;
        }
    }
    tx_n = 0;
}

auto request(const noxx::Span<const u8> req, const u8 cid = 4) -> noxx::Span<const u8> {
    central(req, cid);
    ble::host::poll();
    collect();
    return count == 0 ? noxx::Span<const u8>{nullptr, 0} : noxx::Span<const u8>{responses[count - 1].data, lens[count - 1]};
}

template <usize n>
auto req(const char* const hex) -> noxx::Span<const u8> {
    static auto b = noxx::Array<u8, n>();
    test::from_hex(hex, b);
    return request(b);
}

auto check(const char* const name, const bool ok) -> bool {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    return ok;
}

// the gatt table: gap name, a 128-bit service with a stream and a notify characteristic, a long value
constexpr auto vendor_service = noxx::to_array<u8>({0x40, 0x2d, 0x7b, 0x3c, 0x0a, 0x1f, 0x5e, 0x9d, 0x1a, 0x4c, 0x2e, 0x6b, 0x01, 0x00, 0xee, 0xf7});
constexpr auto vendor_rx      = noxx::to_array<u8>({0x40, 0x2d, 0x7b, 0x3c, 0x0a, 0x1f, 0x5e, 0x9d, 0x1a, 0x4c, 0x2e, 0x6b, 0x02, 0x00, 0xee, 0xf7});

auto gap_service  = noxx::to_array<u8>({0x00, 0x18});
auto name_decl    = noxx::to_array<u8>({0x02, 0x03, 0x00, 0x00, 0x2a});
auto name         = noxx::to_array<u8>({'F', 'r', 'e', 'e', '3', '-', 'A'});
auto service_uuid = vendor_service;
auto rx_decl      = noxx::to_array<u8>({0x0c, 0x06, 0x00, 0x40, 0x2d, 0x7b, 0x3c, 0x0a, 0x1f, 0x5e, 0x9d, 0x1a, 0x4c, 0x2e, 0x6b, 0x02, 0x00, 0xee, 0xf7});
auto map_decl     = noxx::to_array<u8>({0x02, 0x08, 0x00, 0x4b, 0x2a});
auto long_value   = noxx::Array<u8, 300>();

const auto attrs = noxx::to_array<Attr>({
    {0x2800, gap_service.data, 2, 0},                               // 1
    {0x2803, name_decl.data, 5, 0},                                 // 2
    {0x2a00, name.data, 7, 0},                                      // 3
    {0x2800, service_uuid.data, 16, 0},                             // 4
    {0x2803, rx_decl.data, 19, 0},                                  // 5
    {0, nullptr, 244, Attr::Stream | Attr::Secure, vendor_rx.data}, // 6
    {0x2803, map_decl.data, 5, 0},                                  // 7
    {0x2a4b, long_value.data, 300, 0},                              // 8
});

auto bonds            = 0;
auto bonded           = ble::host::Bond();
auto stream_bytes     = usize(0);
auto encrypted_paired = -1;
auto stream_ok        = true;
auto allow            = false;

auto on_data(const u16 handle, const u8* const data, const usize len) -> void {
    for(auto i = usize(0); i < len; i += 1) {
        stream_ok &= handle == 6 && data[i] == u8(stream_bytes + i);
    }
    stream_bytes += len;
}
} // namespace

// a just works pairing as the central (keys msb first as in sec.hpp, pdus lsb first), then the encryption
// with its ltk and the central's identity
auto reversed(const u8* const src, u8* const dst, const usize n) -> void {
    for(auto i = usize(0); i < n; i += 1) {
        dst[i] = src[n - 1 - i];
    }
}

auto smp(const noxx::Span<const u8> pdu) -> noxx::Span<const u8> {
    return request(pdu, 6);
}

auto pairing() -> bool {
    using ble::sec::Block;
    allow            = true;
    auto       ok    = check("pairing response", test::matches(smp(noxx::to_array<u8>({0x01, 0x03, 0x00, 0x09, 0x10, 0x02, 0x00})),
                                                               "02 03 00 09 10 02 00"));
    const auto a     = crypto::Bn256::from_be_bytes(noxx::Array<u8, 32>{{1, 2, 3, 4, 5, 6, 7, 8}}.data);
    const auto pa    = crypto::p256::mul(crypto::p256::generator, a);
    auto       pka_x = noxx::Array<u8, 32>();
    auto       pka_y = noxx::Array<u8, 32>();
    pa.x.to_be_bytes(pka_x.data);
    pa.y.to_be_bytes(pka_y.data);
    auto pdu = noxx::Array<u8, 65>();
    pdu[0]   = 0x0c;
    reversed(pka_x.data, pdu.data + 1, 32);
    reversed(pka_y.data, pdu.data + 33, 32);
    smp(pdu);
    // our public key, then our confirm
    ok &= check("public key and confirm", count == 2 && lens[0] == 65 && responses[0][0] == 0x0c && lens[1] == 17 &&
                                              responses[1][0] == 0x03);
    auto pkb_x = noxx::Array<u8, 32>();
    auto pkb_y = noxx::Array<u8, 32>();
    auto cb    = Block();
    reversed(responses[0].data + 1, pkb_x.data, 32);
    reversed(responses[0].data + 33, pkb_y.data, 32);
    reversed(responses[1].data + 1, cb.data, 16);
    const auto dh    = crypto::p256::mul({crypto::Bn256::from_be_bytes(pkb_x.data), crypto::Bn256::from_be_bytes(pkb_y.data)}, a);
    auto       dhkey = noxx::Array<u8, 32>();
    dh.x.to_be_bytes(dhkey.data);
    // the nonces
    const auto na = Block{{0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf}};
    auto       nb = Block();
    pdu[0]        = 0x04;
    reversed(na.data, pdu.data + 1, 16);
    const auto r = smp({pdu.data, 17});
    ok &= check("random", r.size() == 17 && r[0] == 0x04);
    reversed(r.data + 1, nb.data, 16);
    ok &= check("  confirm matches", ble::sec::f4(pkb_x.data, pka_x.data, nb, 0) == cb);
    // the checks
    const auto a1      = noxx::to_array<u8>({0, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11});
    const auto a2      = noxx::to_array<u8>({0, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22});
    const auto iocap   = noxx::to_array<u8>({0x09, 0x00, 0x03});
    auto       mac_key = Block();
    auto       ltk     = Block();
    ble::sec::f5(dhkey.data, na, nb, a1.data, a2.data, mac_key, ltk);
    const auto ea     = ble::sec::f6(mac_key, na, nb, Block(), iocap.data, a1.data, a2.data);
    const auto eb     = ble::sec::f6(mac_key, nb, na, Block(), iocap.data, a2.data, a1.data);
    auto       eb_got = Block();
    pdu[0]            = 0x0d;
    reversed(ea.data, pdu.data + 1, 16);
    const auto c = smp({pdu.data, 17});
    ok &= check("dhkey check", c.size() == 17 && c[0] == 0x0d);
    reversed(c.data + 1, eb_got.data, 16);
    ok &= check("  matches", eb_got == eb);
    // LL_ENC_REQ without rand and ediv takes the pairing's ltk, LL_START_ENC_RSP
    encrypted_paired = -1;
    rx[rx_n]         = {.llid = 3, .len = 23, .data = {0x03}};
    rx[rx_n + 1]     = {.llid = 3, .len = 1, .data = {0x06}};
    rx_n += 2;
    ble::host::poll();
    tx_n = 0;
    ok &= check("encrypted with the pairing's key", encrypted_paired == 1 && bonds == 0);
    // the central's identity
    auto irk = noxx::Array<u8, 17>();
    irk[0]   = 0x08;
    for(auto i = 1; i < 17; i += 1) {
        irk[i] = u8(i);
    }
    smp(irk);
    smp(noxx::to_array<u8>({0x09, 0x01, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6}));
    ok &= check("bonded", bonds == 1 && memcmp(bonded.ltk, ltk.data, 16) == 0 && bonded.irk[0] == 16 &&
                              bonded.irk[15] == 1 && bonded.addr_type == 1 && bonded.addr[0] == 0xc1);
    return ok;
}

auto main() -> int {
    for(auto i = usize(0); i < long_value.size(); i += 1) {
        long_value[i] = u8(i);
    }
    ble::host::init({
        .attrs         = attrs,
        .on_write      = nullptr,
        .get_ltk       = [](u64, u16, u8(&ltk)[16]) {
            memset(ltk, 0x33, 16);
            return true; },
        .on_bond       = [](const ble::host::Bond& b) { bonds += 1; bonded = b; },
        .on_data       = on_data,
        .allow_pairing = [] { return allow; },
        .on_encrypted  = [](const bool paired) { encrypted_paired = paired ? 1 : 0; },
    });
    ble::host::poll(); // the connection starts
    auto ok = true;
    auto r  = req<3>("02f700");
    ok &= check("mtu exchange", test::matches(r, "03f700") && ble::host::mtu() == 247);
    r = req<7>("1001000600 0028");
    ok &= check("read by group: 16-bit services first", test::matches(r, "1106 0100 0300 0018"));
    r = req<7>("1004000600 0028");
    ok &= check("read by group: 128-bit", test::matches(r, "1114 0400 ffff 402d7b3c0a1f5e9d1a4c2e6b0100eef7"));
    r = req<7>("0801000600 0328");
    ok &= check("read by type: declarations of one length", test::matches(r, "0907 0200 02 0300 002a"));
    r = req<5>("0405000800");
    ok &= check("find information: 16-bit until the 128-bit one", test::matches(r, "0501 0500 0328"));
    r = req<5>("0406000800");
    ok &= check("find information: 128-bit", test::matches(r, "0502 0600 402d7b3c0a1f5e9d1a4c2e6b0200eef7"));
    r = req<21>("0801000800 402d7b3c0a1f5e9d1a4c2e6b0200eef7");
    ok &= check("read by type 128-bit: locked", test::matches(r, "0108 0600 05"));
    r = req<3>("0a0800");
    ok &= check("long read", r.size() == 247 && r[0] == 0x0b && r[1] == 0 && r[246] == 245);
    r = req<5>("0c0800f500");
    ok &= check("read blob", r.size() == 56 && r[0] == 0x0d && r[1] == 245 && r[55] == 43);
    // pairing refused while not allowed
    {
        auto frame = noxx::to_array<u8>({7, 0, 6, 0, 0x01, 0x03, 0x00, 0x09, 0x10, 0x02, 0x02});
        rx[rx_n]   = {.llid = 2, .len = 11, .data = {}};
        memcpy(rx[rx_n].data, frame.data, 11);
        rx_n += 1;
        ble::host::poll();
        auto refused = false;
        for(auto i = usize(0); i < tx_n; i += 1) {
            refused |= tx[i].llid == 2 && tx[i].data[2] == 6 && tx[i].data[4] == 0x05 && tx[i].data[5] == 0x05;
        }
        tx_n = 0;
        ok &= check("pairing refused", refused);
    }
    // notifications: cut to mtu - 3, and the queue's room
    ok &= check("notify", ble::host::notify(8));
    collect();
    ok &= check("  cut", count == 1 && lens[0] == 247 && responses[0][0] == 0x1b && responses[0][1] == 8);
    tx_room = 3;
    ok &= check("  no room", !ble::host::notify_space(100) && ble::host::notify_space(70) && !ble::host::notify(8));
    tx_room = 16;
    // stream writes: refused on the plain link, then encrypted with the bond's key
    auto write = noxx::Array<u8, 3 + 244>();
    write[0]   = 0x52;
    write[1]   = 6;
    for(auto i = usize(0); i < 244; i += 1) {
        write[3 + i] = u8(i);
    }
    request(write);
    ok &= check("stream ignored before encryption", stream_bytes == 0);
    rx[rx_n] = {.llid = 3, .len = 23, .data = {0x03}};
    rx_n += 1;
    ble::host::poll();
    auto started = false;
    for(auto i = usize(0); i < tx_n; i += 1) {
        started |= tx[i].llid == 3 && tx[i].data[0] == 0x05;
    }
    tx_n     = 0;
    rx[rx_n] = {.llid = 3, .len = 1, .data = {0x06}};
    rx_n += 1;
    ble::host::poll();
    tx_n = 0;
    ok &= check("encryption with the stored key", started && ble::host::encrypted() && encrypted_paired == 0);
    request(write);
    write[1] = 6;
    for(auto i = usize(0); i < 100; i += 1) {
        write[3 + i] = u8(244 + i);
    }
    request({write.data, 103});
    ok &= check("stream writes in fragments", stream_ok && stream_bytes == 344);
    ok &= pairing();
    return ok ? 0 : 1;
}
