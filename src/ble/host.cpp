#include <hal/rng.hpp>
#include <hal/time.hpp>
#include <noxx/array.hpp>

#include "internal.hpp"
#include "sec.hpp"
#include "smp.hpp"

namespace ble::host {
namespace detail {
auto config = Config();

auto now_ms() -> u32 {
    return u32(time::now() / 1000);
}
} // namespace detail

namespace {
using namespace detail;

auto get16(const u8* const p) -> u16 {
    return u16(p[0] | p[1] << 8);
}

auto put16(u8* const p, const u16 v) -> void {
    p[0] = u8(v);
    p[1] = u8(v >> 8);
}

// per connection
auto was_connected = false;
auto version_sent  = false;
auto encrypted_    = false;
auto enc_busy      = false;  // from LL_ENC_REQ (or LL_PAUSE_ENC_REQ) to the end of the start: no l2cap data
auto terminate_at  = u64(0); // us, 0: none
auto mtu_          = default_mtu;
auto signal_id     = u8(0);

// ll control
namespace llc {
constexpr auto conn_update_ind = u8(0x00);
constexpr auto channel_map_ind = u8(0x01);
constexpr auto terminate_ind   = u8(0x02);
constexpr auto enc_req         = u8(0x03);
constexpr auto enc_rsp         = u8(0x04);
constexpr auto start_enc_req   = u8(0x05);
constexpr auto start_enc_rsp   = u8(0x06);
constexpr auto pause_enc_req   = u8(0x0a);
constexpr auto pause_enc_rsp   = u8(0x0b);
constexpr auto unknown_rsp     = u8(0x07);
constexpr auto feature_req     = u8(0x08);
constexpr auto feature_rsp     = u8(0x09);
constexpr auto version_ind     = u8(0x0c);
constexpr auto reject_ind      = u8(0x0d);
constexpr auto ping_req        = u8(0x12);
constexpr auto ping_rsp        = u8(0x13);
constexpr auto length_req      = u8(0x14);
constexpr auto length_rsp      = u8(0x15);

auto send(const u8* const data, const usize len) -> bool {
    auto pdu = Pdu{.llid = 3, .len = u8(len), .data = {}};
    __builtin_memcpy(pdu.data, data, len);
    if(!ble::send(pdu)) {
        log<"{} ll: tx full\n">(now_ms());
        return false;
    }
    return true;
}

// LL_ENC_REQ: rand (8), ediv (2), skdm (8), ivm (4). the response with skds and ivs, then with the long
// term key LL_START_ENC_REQ (and the central's next pdus come encrypted), without it a reject
auto on_enc_req(const u8* const d) -> void {
    enc_busy = true;
    auto rsp = noxx::Array<u8, 13>::uninit();
    rsp[0]   = enc_rsp;
    rng::fill({rsp.data + 1, 12});
    send(rsp.data, rsp.size());
    auto rand = u64(0);
    for(auto i = 0; i < 8; i += 1) {
        rand |= u64(d[i]) << (i * 8);
    }
    const auto ediv = get16(d + 8);
    auto       ltk  = noxx::Array<u8, 16>::uninit();
    const auto have = (rand == 0 && ediv == 0 && smp::pairing_ltk(ltk.data)) ||
                      (config.get_ltk != nullptr && config.get_ltk(rand, ediv, ltk.data));
    if(!have) {
        log<"{} ll: no ltk\n">(now_ms());
        const auto rej = noxx::to_array<u8>({reject_ind, 0x06}); // pin or key missing
        send(rej.data, rej.size());
        enc_busy = false;
        return;
    }
    // skd = skdm | skds << 64, iv = ivm | ivs << 32
    auto key = sec::Block();
    auto skd = sec::Block();
    __builtin_memcpy(key.data, ltk.data, 16);
    for(auto i = 0; i < 8; i += 1) {
        skd[i]     = rsp[1 + 7 - i];
        skd[8 + i] = d[10 + 7 - i];
    }
    const auto sk = sec::e(key, skd);
    auto       iv = noxx::Array<u8, 8>::uninit();
    __builtin_memcpy(iv.data, d + 18, 4);
    __builtin_memcpy(iv.data + 4, rsp.data + 9, 4);
    set_session_key(sk.data, iv.data);
    const auto start = noxx::to_array<u8>({start_enc_req});
    send(start.data, start.size());
    set_rx_encryption(true);
}

auto handle(const Pdu& pdu) -> void {
    if(pdu.len == 0) {
        return;
    }
    const auto op = pdu.data[0];
    const auto d  = pdu.data + 1;
    log<"{} ll: rx op {02x} len {}\n">(now_ms(), op, pdu.len);
    switch(op) {
    case conn_update_ind: {
        auto p             = conn_params();
        p.win_size         = d[0];
        p.win_offset       = get16(d + 1);
        p.interval         = get16(d + 3);
        p.latency          = get16(d + 5);
        p.timeout          = get16(d + 7);
        const auto instant = get16(d + 9);
        log<"  update: win {} +{} interval {} latency {} timeout {} instant {} (now {})\n">(
            p.win_size, p.win_offset, p.interval, p.latency, p.timeout, instant, event_counter());
        conn_update(p, instant);
    } break;
    case channel_map_ind: {
        auto map = noxx::Array<u8, 5>::uninit();
        __builtin_memcpy(map.data, d, 5);
        const auto instant = get16(d + 5);
        log<"  chmap {02x}{02x}{02x}{02x}{02x} instant {} (now {})\n">(map[4], map[3], map[2], map[1], map[0], instant,
                                                                       event_counter());
        channel_map_update(map.data, instant);
    } break;
    case terminate_ind:
        log<"  terminate: {02x}\n">(d[0]);
        disconnect();
        break;
    case enc_req:
        if(pdu.len == 23) {
            on_enc_req(d);
        }
        break;
    case start_enc_rsp:
        // received encrypted: ours goes encrypted too
        set_tx_encryption(true);
        {
            const auto rsp = noxx::to_array<u8>({start_enc_rsp});
            send(rsp.data, rsp.size());
        }
        encrypted_ = true;
        enc_busy   = false;
        log<"{} ll: encrypted\n">(now_ms());
        {
            const auto paired = smp::encrypted();
            if(config.on_encrypted != nullptr) {
                config.on_encrypted(paired);
            }
        }
        break;
    case pause_enc_req: {
        // ours still encrypted, then the central's response comes unencrypted
        enc_busy       = true;
        const auto rsp = noxx::to_array<u8>({pause_enc_rsp});
        send(rsp.data, rsp.size());
        set_rx_encryption(false);
    } break;
    case pause_enc_rsp:
        set_tx_encryption(false);
        encrypted_ = false;
        break;
    case feature_req: {
        const auto rsp = noxx::to_array<u8>({feature_rsp, 0x01, 0, 0, 0, 0, 0, 0, 0}); // le encryption
        send(rsp.data, rsp.size());
    } break;
    case version_ind:
        log<"  version {} company {04x} sub {04x}\n">(d[0], get16(d + 1), get16(d + 3));
        if(!version_sent) {
            version_sent   = true;
            const auto rsp = noxx::to_array<u8>({version_ind, 0x08, 0xff, 0xff, 0x00, 0x00}); // 4.2, no company
            send(rsp.data, rsp.size());
        }
        break;
    case ping_req: {
        const auto rsp = noxx::to_array<u8>({ping_rsp});
        send(rsp.data, rsp.size());
    } break;
    case length_req: {
        const auto rsp = noxx::to_array<u8>({length_rsp, 27, 0, 0x48, 0x01, 27, 0, 0x48, 0x01});
        send(rsp.data, rsp.size());
    } break;
    case unknown_rsp:
    case reject_ind:
        break;
    default: {
        const auto rsp = noxx::to_array<u8>({unknown_rsp, op});
        send(rsp.data, rsp.size());
    } break;
    }
}
} // namespace llc

// l2cap basic frames (att up to max_mtu, smp up to 65 bytes)
namespace l2cap {
constexpr auto cid_att    = u16(4);
constexpr auto cid_signal = u16(5);
constexpr auto cid_smp    = u16(6);
constexpr auto max_sdu    = max_mtu;

// the frame in pdus of up to 27 bytes: llid 2 for the first, 1 for the continuations
auto send(const u16 cid, const u8* const data, const usize len) -> bool {
    if(enc_busy) {
        log<"{} l2cap: tx held (encryption)\n">(now_ms());
        return false;
    }
    const auto pdus = (len + 4 + max_payload - 1) / max_payload;
    if(len > max_sdu || tx_free() < pdus) {
        log<"{} l2cap: tx full\n">(now_ms());
        return false;
    }
    auto frame = noxx::Array<u8, 4 + max_sdu>::uninit();
    put16(frame.data, u16(len));
    put16(frame.data + 2, cid);
    __builtin_memcpy(frame.data + 4, data, len);
    const auto total = len + 4;
    for(auto off = usize(0); off < total; off += max_payload) {
        const auto n   = total - off < max_payload ? total - off : max_payload;
        auto       pdu = Pdu{.llid = u8(off == 0 ? 2 : 1), .len = u8(n), .data = {}};
        __builtin_memcpy(pdu.data, frame.data + off, n);
        if(!ble::send(pdu)) {
            log<"{} l2cap: tx full\n">(now_ms());
            return false;
        }
    }
    return true;
}

auto sdu        = noxx::Array<u8, 4 + max_sdu>();
auto sdu_len    = usize(0);
auto sdu_expect = usize(0);

auto handle_frame(u16 cid, const u8* data, usize len) -> void;

// llid 2: start, llid 1: continuation
auto handle(const Pdu& pdu) -> void {
    if(pdu.llid == 2) {
        sdu_len    = 0;
        sdu_expect = 0;
        if(pdu.len < 4) {
            return;
        }
        sdu_expect = get16(pdu.data) + 4;
    }
    if(sdu_expect == 0 || sdu_len + pdu.len > sdu.size()) {
        sdu_expect = 0;
        return;
    }
    __builtin_memcpy(sdu.data + sdu_len, pdu.data, pdu.len);
    sdu_len += pdu.len;
    if(sdu_len >= sdu_expect) {
        handle_frame(get16(sdu.data + 2), sdu.data + 4, sdu_expect - 4);
        sdu_expect = 0;
    }
}
} // namespace l2cap

// the gatt server
namespace att {
auto attr_count() -> u16 {
    return u16(config.attrs.size());
}

auto attr(const u16 handle) -> const Attr& {
    return config.attrs[handle - 1];
}

auto send(const u8* const data, const usize len) -> bool {
    return l2cap::send(l2cap::cid_att, data, len);
}

auto error(const u8 op, const u16 handle, const u8 code) -> void {
    auto rsp = noxx::to_array<u8>({0x01, op, 0, 0, code});
    put16(rsp.data + 2, handle);
    send(rsp.data, rsp.size());
}

// the attribute's type is the uuid of the request (2 or 16 bytes, lsb first)
auto type_is(const Attr& a, const u8* const uuid, const usize len) -> bool {
    if(len == 2) {
        return a.uuid128 == nullptr && a.type == get16(uuid);
    }
    return len == 16 && a.uuid128 != nullptr && __builtin_memcmp(a.uuid128, uuid, 16) == 0;
}

// the readable part of the value
auto value_len(const Attr& a) -> usize {
    return a.flags & Attr::Stream ? 0 : a.len;
}

// an attribute that needs encryption on a plain link
auto locked(const Attr& a) -> bool {
    return a.flags & Attr::Secure && !encrypted_;
}

constexpr auto insufficient_authentication = u8(0x05);

// the last handle of the service at handle h
auto group_end(const u16 h) -> u16 {
    for(auto i = h; i < attr_count(); i += 1) {
        if(config.attrs[i].type == 0x2800) {
            return i;
        }
    }
    return 0xffff;
}

auto handle(const u8* const req, const usize len) -> void {
    if(len == 0) {
        return;
    }
    const auto op  = req[0];
    const auto num = attr_count();
    log<"{} att: op {02x} len {}\n">(now_ms(), op, len);
    auto       rsp = noxx::Array<u8, max_mtu>::uninit();
    const auto mtu = mtu_;
    auto       n   = usize(0);
    switch(op) {
    case 0x02: { // exchange mtu (the central's, ours: the smaller one counts)
        if(len == 3) {
            const auto client = usize(get16(req + 1));
            mtu_              = client < default_mtu ? default_mtu : client > max_mtu ? max_mtu
                                                                                      : client;
            log<"  mtu {}\n">(mtu_);
        }
        rsp[0] = 0x03;
        put16(rsp.data + 1, max_mtu);
        send(rsp.data, 3);
    } break;
    case 0x04: { // find information
        const auto start = get16(req + 1);
        const auto end   = get16(req + 3);
        rsp[0]           = 0x05;
        n                = 2;
        // format 1: 16-bit uuids, 2: 128-bit ones; the first attribute decides
        for(auto h = start; h <= end && h <= num && h != 0; h += 1) {
            const auto& a    = attr(h);
            const auto  wide = a.uuid128 != nullptr;
            if(n == 2) {
                rsp[1] = wide ? 2 : 1;
            } else if((rsp[1] == 2) != wide) {
                break;
            }
            if(n + (wide ? 18 : 4) > mtu) {
                break;
            }
            put16(rsp.data + n, h);
            if(wide) {
                __builtin_memcpy(rsp.data + n + 2, a.uuid128, 16);
                n += 18;
            } else {
                put16(rsp.data + n + 2, a.type);
                n += 4;
            }
        }
        if(n == 2) {
            error(op, start, 0x0a);
        } else {
            send(rsp.data, n);
        }
    } break;
    case 0x06: { // find by type value
        const auto start = get16(req + 1);
        const auto end   = get16(req + 3);
        const auto type  = get16(req + 5);
        rsp[0]           = 0x07;
        n                = 1;
        for(auto h = start; h <= end && h <= num && h != 0 && n + 4 <= mtu; h += 1) {
            const auto& a = attr(h);
            if(a.uuid128 == nullptr && a.type == type && value_len(a) == len - 7 &&
               __builtin_memcmp(a.value, req + 7, a.len) == 0) {
                put16(rsp.data + n, h);
                put16(rsp.data + n + 2, type == 0x2800 ? group_end(h) : h);
                n += 4;
            }
        }
        if(n == 1) {
            error(op, start, 0x0a);
        } else {
            send(rsp.data, n);
        }
    } break;
    case 0x08: { // read by type
        const auto start = get16(req + 1);
        const auto end   = get16(req + 3);
        if(len != 7 && len != 21) {
            error(op, start, 0x0a);
            break;
        }
        rsp[0] = 0x09;
        n      = 2;
        for(auto h = start; h <= end && h <= num && h != 0; h += 1) {
            const auto& a = attr(h);
            if(!type_is(a, req + 5, len - 5)) {
                continue;
            }
            if(locked(a)) {
                if(n == 2) {
                    error(op, h, insufficient_authentication);
                    n = 0;
                }
                break;
            }
            // the first value cut to fit (and to the length field), the others of the same length only
            auto l = value_len(a);
            if(n == 2) {
                l      = l > mtu - 4 ? mtu - 4 : l > 253 ? 253
                                                         : l;
                rsp[1] = u8(2 + l);
            } else if(rsp[1] != 2 + l || n + 2 + l > mtu) {
                break;
            }
            put16(rsp.data + n, h);
            __builtin_memcpy(rsp.data + n + 2, a.value, l);
            n += 2 + l;
        }
        if(n == 2) {
            error(op, start, 0x0a);
        } else if(n != 0) {
            send(rsp.data, n);
        }
    } break;
    case 0x0a:   // read
    case 0x0c: { // read blob
        const auto h      = get16(req + 1);
        const auto offset = usize(op == 0x0c ? get16(req + 3) : 0);
        if(h == 0 || h > num) {
            error(op, h, 0x01);
            break;
        }
        const auto& a = attr(h);
        if(locked(a)) {
            error(op, h, insufficient_authentication);
            break;
        }
        const auto vl = value_len(a);
        if(offset > vl) {
            error(op, h, 0x07);
            break;
        }
        rsp[0]       = u8(op + 1);
        const auto l = vl - offset > mtu - 1 ? mtu - 1 : vl - offset;
        __builtin_memcpy(rsp.data + 1, a.value + offset, l);
        send(rsp.data, 1 + l);
    } break;
    case 0x10: { // read by group type
        const auto start = get16(req + 1);
        const auto end   = get16(req + 3);
        if(len != 7 || get16(req + 5) != 0x2800) {
            error(op, start, 0x10); // unsupported group type
            break;
        }
        rsp[0] = 0x11;
        n      = 2;
        // the services with uuids of the first one's size
        for(auto h = start; h <= end && h <= num && h != 0; h += 1) {
            const auto& a = attr(h);
            if(a.uuid128 != nullptr || a.type != 0x2800) {
                continue;
            }
            if(n == 2) {
                rsp[1] = u8(4 + a.len);
            } else if(rsp[1] != 4 + a.len) {
                break;
            }
            if(n + 4 + a.len > mtu) {
                break;
            }
            put16(rsp.data + n, h);
            put16(rsp.data + n + 2, group_end(h));
            __builtin_memcpy(rsp.data + n + 4, a.value, a.len);
            n += 4 + a.len;
        }
        if(n == 2) {
            error(op, start, 0x0a);
        } else {
            send(rsp.data, n);
        }
    } break;
    case 0x12:   // write request
    case 0x52: { // write command
        const auto h      = len >= 3 ? get16(req + 1) : u16(0);
        const auto stream = h != 0 && h <= num && attr(h).flags & Attr::Stream;
        const auto ok     = h != 0 && h <= num &&
                            ((attr(h).flags & Attr::Write && attr(h).len == len - 3) ||
                             (stream && len > 3 && len - 3 <= attr(h).len));
        if(!ok) {
            if(op == 0x12) {
                error(op, h, h == 0 || h > num ? 0x01 : 0x03); // invalid handle, write not permitted
            }
            break;
        }
        if(locked(attr(h))) {
            if(op == 0x12) {
                error(op, h, insufficient_authentication);
            }
            break;
        }
        if(!stream) {
            __builtin_memcpy(attr(h).value, req + 3, len - 3);
        }
        if(op == 0x12) {
            rsp[0] = 0x13;
            send(rsp.data, 1);
        }
        if(stream) {
            if(config.on_data != nullptr) {
                config.on_data(h, req + 3, len - 3);
            }
        } else if(config.on_write != nullptr) {
            config.on_write(h);
        }
    } break;
    case 0x1e: // confirmation
        break;
    default:
        if(!(op & 0x40)) {
            error(op, 0, 0x06); // request not supported
        }
        break;
    }
}
} // namespace att

auto l2cap::handle_frame(const u16 cid, const u8* const data, const usize len) -> void {
    switch(cid) {
    case cid_att:
        att::handle(data, len);
        break;
    case cid_smp:
        smp::handle(data, len);
        break;
    case cid_signal:
        log<"{} sig: code {02x} {}\n">(now_ms(), len != 0 ? data[0] : 0, len >= 6 ? get16(data + 4) : 0);
        if(len >= 2 && (data[0] == 0x13 || data[0] == 0x01)) {
            break; // our request's response or reject
        }
        if(len >= 2 && !(data[0] & 1)) {
            // a request: command reject, not understood
            const auto rsp = noxx::to_array<u8>({0x01, data[1], 2, 0, 0, 0});
            send(cid_signal, rsp.data, rsp.size());
        }
        break;
    default:
        log<"{} l2cap: cid {04x} len {}\n">(now_ms(), cid, len);
        break;
    }
}
} // namespace

auto detail::l2cap_send(const u16 cid, const u8* const data, const usize len) -> bool {
    return l2cap::send(cid, data, len);
}

auto encrypted() -> bool {
    return encrypted_;
}

auto mtu() -> usize {
    return mtu_;
}

auto init(const Config& c) -> void {
    config        = c;
    was_connected = false;
}

auto poll() -> void {
    const auto conn = connected();
    if(conn && !was_connected) {
        version_sent = false;
        encrypted_   = false;
        enc_busy     = false;
        terminate_at = 0;
        mtu_         = default_mtu;
        smp::reset();
        l2cap::sdu_expect = 0;
    }
    was_connected = conn;
    if(!conn) {
        return;
    }
    auto pdu = Pdu();
    while(recv(pdu)) {
        if(pdu.llid == 3) {
            llc::handle(pdu);
        } else {
            l2cap::handle(pdu);
        }
    }
    if(terminate_at != 0 && (tx_pending() == 0 || time::now() - terminate_at > 1'000'000)) {
        log<"{} ll: terminate acked {}\n">(now_ms(), tx_pending() == 0);
        terminate_at = 0;
        disconnect();
    }
}

auto notify(const u16 handle, const u8* const data, const usize len) -> bool {
    if(!connected() || handle == 0 || handle > att::attr_count()) {
        return false;
    }
    auto       ntf = noxx::Array<u8, max_mtu>::uninit();
    const auto l   = len > mtu_ - 3 ? mtu_ - 3 : len;
    ntf[0]         = 0x1b;
    put16(ntf.data + 1, handle);
    __builtin_memcpy(ntf.data + 3, data, l);
    return att::send(ntf.data, 3 + l);
}

auto notify(const u16 handle) -> bool {
    if(handle == 0 || handle > att::attr_count()) {
        return false;
    }
    const auto& a = att::attr(handle);
    return notify(handle, a.value, a.len);
}

auto notify_space(const usize len) -> bool {
    const auto l = len > mtu_ - 3 ? mtu_ - 3 : len;
    return connected() && !enc_busy && tx_free() >= (l + 3 + 4 + max_payload - 1) / max_payload;
}

auto security_request() -> bool {
    return smp::security_request();
}

auto request_conn_params(const u16 interval_min, const u16 interval_max, const u16 latency, const u16 timeout)
    -> bool {
    signal_id = u8(signal_id == 0xff ? 1 : signal_id + 1);
    auto req  = noxx::Array<u8, 12>::uninit();
    req[0]    = 0x12;
    req[1]    = signal_id;
    put16(req.data + 2, 8);
    put16(req.data + 4, interval_min);
    put16(req.data + 6, interval_max);
    put16(req.data + 8, latency);
    put16(req.data + 10, timeout);
    return l2cap::send(l2cap::cid_signal, req.data, req.size());
}

auto terminate(const u8 reason) -> void {
    const auto ind = noxx::to_array<u8>({llc::terminate_ind, reason});
    if(llc::send(ind.data, ind.size())) {
        terminate_at = time::now();
        if(terminate_at == 0) {
            terminate_at = 1;
        }
        log<"{} ll: terminate\n">(now_ms());
    }
}
} // namespace ble::host
