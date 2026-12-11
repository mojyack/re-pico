#include <hal/time.hpp>
#include <noxx/array.hpp>
#include <noxx/format.hpp>
#include <noxx/platform.hpp>

#include "host.hpp"

namespace ble::host {
namespace {
template <noxx::comptime::String str, class... Args>
auto log(const Args&... args) -> void {
    if constexpr(CONFIG_BLE_LOG) {
        auto s = noxx::format<str>(args...);
        if(s && s->append('\0')) {
            noxx::console_out(s->data());
        }
    }
}

auto now_ms() -> u32 {
    return u32(time::now() / 1000);
}

auto get16(const u8* const p) -> u16 {
    return u16(p[0] | p[1] << 8);
}

auto put16(u8* const p, const u16 v) -> void {
    p[0] = u8(v);
    p[1] = u8(v >> 8);
}

auto config = Config();

// per connection
auto was_connected = false;
auto version_sent  = false;
auto terminate_at  = u64(0); // us, 0: none
auto signal_id     = u8(0);

// ll control
namespace llc {
constexpr auto conn_update_ind = u8(0x00);
constexpr auto channel_map_ind = u8(0x01);
constexpr auto terminate_ind   = u8(0x02);
constexpr auto enc_req         = u8(0x03);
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
    case enc_req: {
        const auto rsp = noxx::to_array<u8>({reject_ind, 0x1a}); // unsupported remote feature
        send(rsp.data, rsp.size());
    } break;
    case feature_req: {
        const auto rsp = noxx::to_array<u8>({feature_rsp, 0, 0, 0, 0, 0, 0, 0, 0});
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

// l2cap basic frames, no fragmentation on tx (att mtu 23)
namespace l2cap {
constexpr auto cid_att    = u16(4);
constexpr auto cid_signal = u16(5);
constexpr auto cid_smp    = u16(6);

auto send(const u16 cid, const u8* const data, const usize len) -> bool {
    auto pdu = Pdu{.llid = 2, .len = u8(len + 4), .data = {}};
    put16(pdu.data, u16(len));
    put16(pdu.data + 2, cid);
    __builtin_memcpy(pdu.data + 4, data, len);
    if(!ble::send(pdu)) {
        log<"{} l2cap: tx full\n">(now_ms());
        return false;
    }
    return true;
}

auto sdu        = noxx::Array<u8, 64>();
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
    auto rsp = noxx::Array<u8, att_mtu>::uninit();
    auto n   = usize(0);
    switch(op) {
    case 0x02: { // exchange mtu
        rsp[0] = 0x03;
        put16(rsp.data + 1, att_mtu);
        send(rsp.data, 3);
    } break;
    case 0x04: { // find information
        const auto start = get16(req + 1);
        const auto end   = get16(req + 3);
        rsp[0]           = 0x05;
        rsp[1]           = 1;
        n                = 2;
        for(auto h = start; h <= end && h <= num && h != 0 && n + 4 <= att_mtu; h += 1) {
            put16(rsp.data + n, h);
            put16(rsp.data + n + 2, attr(h).type);
            n += 4;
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
        for(auto h = start; h <= end && h <= num && h != 0 && n + 4 <= att_mtu; h += 1) {
            const auto& a = attr(h);
            if(a.type == type && a.len == len - 7 && __builtin_memcmp(a.value, req + 7, a.len) == 0) {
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
        if(len != 7) {
            error(op, start, 0x0a);
            break;
        }
        const auto type = get16(req + 5);
        rsp[0]          = 0x09;
        n               = 2;
        for(auto h = start; h <= end && h <= num && h != 0; h += 1) {
            const auto& a = attr(h);
            if(a.type != type) {
                continue;
            }
            if(n == 2) {
                rsp[1] = u8(2 + a.len);
            } else if(rsp[1] != 2 + a.len) {
                break;
            }
            if(n + 2 + a.len > att_mtu) {
                break;
            }
            put16(rsp.data + n, h);
            __builtin_memcpy(rsp.data + n + 2, a.value, a.len);
            n += 2 + a.len;
        }
        if(n == 2) {
            error(op, start, 0x0a);
        } else {
            send(rsp.data, n);
        }
    } break;
    case 0x0a:   // read
    case 0x0c: { // read blob
        const auto h      = get16(req + 1);
        const auto offset = op == 0x0c ? get16(req + 3) : 0;
        if(h == 0 || h > num) {
            error(op, h, 0x01);
            break;
        }
        const auto& a = attr(h);
        if(offset > a.len) {
            error(op, h, 0x07);
            break;
        }
        rsp[0]       = u8(op + 1);
        const auto l = a.len - offset > att_mtu - 1 ? att_mtu - 1 : a.len - offset;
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
        rsp[1] = 6;
        n      = 2;
        for(auto h = start; h <= end && h <= num && h != 0 && n + 6 <= att_mtu; h += 1) {
            const auto& a = attr(h);
            if(a.type == 0x2800) {
                put16(rsp.data + n, h);
                put16(rsp.data + n + 2, group_end(h));
                __builtin_memcpy(rsp.data + n + 4, a.value, 2);
                n += 6;
            }
        }
        if(n == 2) {
            error(op, start, 0x0a);
        } else {
            send(rsp.data, n);
        }
    } break;
    case 0x12:   // write request
    case 0x52: { // write command
        const auto h  = len >= 3 ? get16(req + 1) : u16(0);
        const auto ok = h != 0 && h <= num && attr(h).flags & Attr::Write && attr(h).len == len - 3;
        if(!ok) {
            if(op == 0x12) {
                error(op, h, h == 0 || h > num ? 0x01 : 0x03); // invalid handle, write not permitted
            }
            break;
        }
        __builtin_memcpy(attr(h).value, req + 3, len - 3);
        if(op == 0x12) {
            rsp[0] = 0x13;
            send(rsp.data, 1);
        }
        if(config.on_write != nullptr) {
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
        log<"{} smp: op {02x}\n">(now_ms(), len != 0 ? data[0] : 0);
        if(len != 0 && data[0] == 0x01) {
            const auto rsp = noxx::to_array<u8>({0x05, 0x05}); // pairing failed: pairing not supported
            send(cid_smp, rsp.data, rsp.size());
        }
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

auto init(const Config& c) -> void {
    config        = c;
    was_connected = false;
}

auto poll() -> void {
    const auto conn = connected();
    if(conn && !was_connected) {
        version_sent      = false;
        terminate_at      = 0;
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

auto notify(const u16 handle) -> bool {
    if(!connected() || handle == 0 || handle > att::attr_count()) {
        return false;
    }
    const auto& a   = att::attr(handle);
    auto        ntf = noxx::Array<u8, att_mtu>::uninit();
    const auto  l   = a.len > att_mtu - 3 ? att_mtu - 3 : a.len;
    ntf[0]          = 0x1b;
    put16(ntf.data + 1, handle);
    __builtin_memcpy(ntf.data + 3, a.value, l);
    return att::send(ntf.data, 3 + l);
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
