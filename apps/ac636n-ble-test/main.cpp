// ble bring-up in the ram run (make send): radio init, connectable advertising, the peripheral side of a
// connection with the ll control procedures and a small gatt server (gap, battery). the run takes the
// rom's usb over (no 5 s limit) and ends in the download mode again after run_ms, the log stays in ram.
#include <app.hpp>

#include <freex/store.hpp>

#include "../../src/soc/ac636n/hal/ble.hpp"
#include "../../src/soc/ac636n/hal/bt-rf.hpp"
#include "../../src/soc/ac636n/hal/flash.hpp"
#include "../../src/soc/ac636n/hal/time.hpp"
#include "../../src/soc/ac636n/hal/wdt.hpp"
#include "../../src/soc/ac636n/print.hpp"
#include "../../src/soc/ac636n/startup.hpp"
#include "../keyboard/ble-store.hpp"

namespace {
constexpr auto run_ms       = u32(60'000);
constexpr auto terminate_ms = u32(35'000); // after the start, the connection is ended from here
#ifndef BLE_TEST_LATENCY
#define BLE_TEST_LATENCY 0 // the slave latency asked for in the connection parameter update request
#endif
#ifndef BLE_TEST_VBG_TRIM
#define BLE_TEST_VBG_TRIM -1 // the ram run has no band gap trim (the Free3's: 5), the trims are not stored
#endif

constexpr u8 address[6] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xc0}; // static random (top bits 11), lsb first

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

// ll control (core 6.B 2.4.2)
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

bool version_sent;

auto send(const u8* const data, const usize len) -> void {
    auto pdu = ble::Pdu{.llid = 3, .len = u8(len), .data = {}};
    __builtin_memcpy(pdu.data, data, len);
    if(!ble::send(pdu)) {
        print<"{} ll: tx full\n">(now_ms());
    }
}

auto handle(const ble::Pdu& pdu) -> void {
    if(pdu.len == 0) {
        return;
    }
    const auto op = pdu.data[0];
    const auto d  = pdu.data + 1;
    print<"{} ll: rx op {02x} len {}\n">(now_ms(), op, pdu.len);
    switch(op) {
    case conn_update_ind: {
        auto p             = ble::conn_params();
        p.win_size         = d[0];
        p.win_offset       = get16(d + 1);
        p.interval         = get16(d + 3);
        p.latency          = get16(d + 5);
        p.timeout          = get16(d + 7);
        const auto instant = get16(d + 9);
        print<"  update: win {} +{} interval {} latency {} timeout {} instant {} (now {})\n">(
            p.win_size, p.win_offset, p.interval, p.latency, p.timeout, instant, ble::event_counter());
        ble::conn_update(p, instant);
    } break;
    case channel_map_ind: {
        u8 map[5];
        __builtin_memcpy(map, d, 5);
        const auto instant = get16(d + 5);
        print<"  chmap {02x}{02x}{02x}{02x}{02x} instant {} (now {})\n">(map[4], map[3], map[2], map[1], map[0],
                                                                         instant, ble::event_counter());
        ble::channel_map_update(map, instant);
    } break;
    case terminate_ind:
        print<"  terminate: {02x}\n">(d[0]);
        ble::disconnect();
        break;
    case enc_req: {
        const u8 rsp[] = {reject_ind, 0x1a}; // unsupported remote feature
        send(rsp, sizeof(rsp));
    } break;
    case feature_req: {
        const u8 rsp[] = {feature_rsp, 0, 0, 0, 0, 0, 0, 0, 0};
        send(rsp, sizeof(rsp));
    } break;
    case version_ind:
        print<"  version {} company {04x} sub {04x}\n">(d[0], get16(d + 1), get16(d + 3));
        if(!version_sent) {
            version_sent   = true;
            const u8 rsp[] = {version_ind, 0x08, 0xff, 0xff, 0x00, 0x00}; // 4.2, no company
            send(rsp, sizeof(rsp));
        }
        break;
    case ping_req: {
        const u8 rsp[] = {ping_rsp};
        send(rsp, sizeof(rsp));
    } break;
    case length_req: {
        const u8 rsp[] = {length_rsp, 27, 0, 0x48, 0x01, 27, 0, 0x48, 0x01};
        send(rsp, sizeof(rsp));
    } break;
    case unknown_rsp:
    case reject_ind:
        break;
    default: {
        const u8 rsp[] = {unknown_rsp, op};
        send(rsp, sizeof(rsp));
    } break;
    }
}
} // namespace llc

// l2cap basic frames, no fragmentation on tx (att mtu 23)
namespace l2cap {
constexpr auto cid_att    = u16(4);
constexpr auto cid_signal = u16(5);
constexpr auto cid_smp    = u16(6);

auto send(const u16 cid, const u8* const data, const usize len) -> void {
    auto pdu = ble::Pdu{.llid = 2, .len = u8(len + 4), .data = {}};
    put16(pdu.data, u16(len));
    put16(pdu.data + 2, cid);
    __builtin_memcpy(pdu.data + 4, data, len);
    if(!ble::send(pdu)) {
        print<"{} l2cap: tx full\n">(now_ms());
    }
}

u8    sdu[64];
usize sdu_len;
usize sdu_expect;

auto handle_frame(u16 cid, const u8* data, usize len) -> void;

// llid 2: start, llid 1: continuation
auto handle(const ble::Pdu& pdu) -> void {
    if(pdu.llid == 2) {
        sdu_len    = 0;
        sdu_expect = 0;
        if(pdu.len < 4) {
            return;
        }
        sdu_expect = get16(pdu.data) + 4;
    }
    if(sdu_expect == 0 || sdu_len + pdu.len > sizeof(sdu)) {
        sdu_expect = 0;
        return;
    }
    __builtin_memcpy(sdu + sdu_len, pdu.data, pdu.len);
    sdu_len += pdu.len;
    if(sdu_len >= sdu_expect) {
        handle_frame(get16(sdu + 2), sdu + 4, sdu_expect - 4);
        sdu_expect = 0;
    }
}
} // namespace l2cap

// a gatt server with 16 bit uuids
namespace att {
constexpr auto mtu = usize(23);

struct Attr {
    u16       type;
    const u8* value;
    u8        len;
};

constexpr u8 gap_service[]  = {0x00, 0x18};
constexpr u8 name_decl[]    = {0x02, 0x03, 0x00, 0x00, 0x2a};
constexpr u8 name[]         = {'r', 'e', '-', 'p', 'i', 'c', 'o'};
constexpr u8 appear_decl[]  = {0x02, 0x05, 0x00, 0x01, 0x2a};
constexpr u8 appear[]       = {0xc1, 0x03}; // keyboard
constexpr u8 gatt_service[] = {0x01, 0x18};
constexpr u8 bas_service[]  = {0x0f, 0x18};
constexpr u8 level_decl[]   = {0x12, 0x09, 0x00, 0x19, 0x2a};
u8           level[]        = {77};
u8           level_cccd[]   = {0, 0};

// handle = index + 1
const Attr attrs[] = {
    {0x2800, gap_service, 2},  // 1
    {0x2803, name_decl, 5},    // 2
    {0x2a00, name, 7},         // 3
    {0x2803, appear_decl, 5},  // 4
    {0x2a01, appear, 2},       // 5
    {0x2800, gatt_service, 2}, // 6
    {0x2800, bas_service, 2},  // 7
    {0x2803, level_decl, 5},   // 8
    {0x2a19, level, 1},        // 9
    {0x2902, level_cccd, 2},   // 10
};
constexpr auto num_attrs = u16(sizeof(attrs) / sizeof(attrs[0]));

auto send(const u8* const data, const usize len) -> void {
    l2cap::send(l2cap::cid_att, data, len);
}

auto error(const u8 op, const u16 handle, const u8 code) -> void {
    u8 rsp[5] = {0x01, op, 0, 0, code};
    put16(rsp + 2, handle);
    send(rsp, sizeof(rsp));
}

// the last handle of the service at handle h
auto group_end(const u16 h) -> u16 {
    for(auto i = h; i < num_attrs; i += 1) {
        if(attrs[i].type == 0x2800) {
            return i;
        }
    }
    return 0xffff;
}

auto handle(const u8* const req, const usize len) -> void {
    if(len == 0) {
        return;
    }
    const auto op = req[0];
    print<"{} att: op {02x} len {}\n">(now_ms(), op, len);
    u8   rsp[mtu];
    auto n = usize(0);
    switch(op) {
    case 0x02: { // exchange mtu
        rsp[0] = 0x03;
        put16(rsp + 1, mtu);
        send(rsp, 3);
    } break;
    case 0x04: { // find information
        const auto start = get16(req + 1);
        const auto end   = get16(req + 3);
        rsp[0]           = 0x05;
        rsp[1]           = 1;
        n                = 2;
        for(auto h = start; h <= end && h <= num_attrs && h != 0 && n + 4 <= mtu; h += 1) {
            put16(rsp + n, h);
            put16(rsp + n + 2, attrs[h - 1].type);
            n += 4;
        }
        if(n == 2) {
            error(op, start, 0x0a);
        } else {
            send(rsp, n);
        }
    } break;
    case 0x06: { // find by type value
        const auto start = get16(req + 1);
        const auto end   = get16(req + 3);
        const auto type  = get16(req + 5);
        rsp[0]           = 0x07;
        n                = 1;
        for(auto h = start; h <= end && h <= num_attrs && h != 0 && n + 4 <= mtu; h += 1) {
            const auto& a = attrs[h - 1];
            if(a.type == type && a.len == len - 7 && __builtin_memcmp(a.value, req + 7, a.len) == 0) {
                put16(rsp + n, h);
                put16(rsp + n + 2, type == 0x2800 ? group_end(h) : h);
                n += 4;
            }
        }
        if(n == 1) {
            error(op, start, 0x0a);
        } else {
            send(rsp, n);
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
        for(auto h = start; h <= end && h <= num_attrs && h != 0; h += 1) {
            const auto& a = attrs[h - 1];
            if(a.type != type) {
                continue;
            }
            if(n == 2) {
                rsp[1] = u8(2 + a.len);
            } else if(rsp[1] != 2 + a.len) {
                break;
            }
            if(n + 2 + a.len > mtu) {
                break;
            }
            put16(rsp + n, h);
            __builtin_memcpy(rsp + n + 2, a.value, a.len);
            n += 2 + a.len;
        }
        if(n == 2) {
            error(op, start, 0x0a);
        } else {
            send(rsp, n);
        }
    } break;
    case 0x0a:   // read
    case 0x0c: { // read blob
        const auto h      = get16(req + 1);
        const auto offset = op == 0x0c ? get16(req + 3) : 0;
        if(h == 0 || h > num_attrs) {
            error(op, h, 0x01);
            break;
        }
        const auto& a = attrs[h - 1];
        if(offset > a.len) {
            error(op, h, 0x07);
            break;
        }
        rsp[0]       = u8(op + 1);
        const auto l = a.len - offset > mtu - 1 ? mtu - 1 : a.len - offset;
        __builtin_memcpy(rsp + 1, a.value + offset, l);
        send(rsp, 1 + l);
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
        for(auto h = start; h <= end && h <= num_attrs && h != 0 && n + 6 <= mtu; h += 1) {
            const auto& a = attrs[h - 1];
            if(a.type == 0x2800) {
                put16(rsp + n, h);
                put16(rsp + n + 2, group_end(h));
                __builtin_memcpy(rsp + n + 4, a.value, 2);
                n += 6;
            }
        }
        if(n == 2) {
            error(op, start, 0x0a);
        } else {
            send(rsp, n);
        }
    } break;
    case 0x12:   // write request
    case 0x52: { // write command
        const auto h = get16(req + 1);
        if(h == 10 && len == 5) {
            __builtin_memcpy(level_cccd, req + 3, 2);
            print<"  cccd {}\n">(level_cccd[0]);
        } else if(op == 0x12) {
            error(op, h, 0x03); // write not permitted
            break;
        }
        if(op == 0x12) {
            rsp[0] = 0x13;
            send(rsp, 1);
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
        print<"{} smp: op {02x}\n">(now_ms(), len != 0 ? data[0] : 0);
        if(len != 0 && data[0] == 0x01) {
            const u8 rsp[] = {0x05, 0x05}; // pairing failed: pairing not supported
            send(cid_smp, rsp, sizeof(rsp));
        }
        break;
    case cid_signal:
        print<"{} sig: code {02x} {}\n">(now_ms(), len != 0 ? data[0] : 0, len >= 6 ? get16(data + 4) : 0);
        if(len >= 2 && (data[0] == 0x13 || data[0] == 0x01)) {
            break; // our request's response or reject
        }
        if(len >= 2 && data[0] != 0x01 && !(data[0] & 1)) {
            // a request: command reject, not understood
            const u8 rsp[] = {0x01, data[1], 2, 0, 0, 0};
            send(cid_signal, rsp, sizeof(rsp));
        }
        break;
    default:
        print<"{} l2cap: cid {04x} len {}\n">(now_ms(), cid, len);
        break;
    }
}

constexpr u8 adv_data[]  = {2, 0x01, 0x06, 3, 0x03, 0x0f, 0x18, 3, 0x19, 0xc1, 0x03};
constexpr u8 scan_data[] = {8, 0x09, 'r', 'e', '-', 'p', 'i', 'c', 'o'};

auto start_adv() -> void {
    llc::version_sent = false;
    ble::adv_start(160, adv_data, sizeof(adv_data), scan_data, sizeof(scan_data)); // 100 ms
}

auto print_stats() -> void {
    const auto s = ble::stats();
    print<"{} stats: events {} rx {} bad {} missed {} drop {} tx {} scan_req {} connects {}\n">(
        now_ms(), s.events, s.rx, s.rx_bad, s.missed, s.rx_drop, s.tx, s.scan_req, s.connects);
}

auto print_channels() -> void {
    const auto s = ble::stats();
    for(auto i = 0; i < 40; i += 1) {
        if(s.rx_ch[i] != 0 || s.bad_ch[i] != 0) {
            print<"  ch {} rx {} bad {}\n">(i, s.rx_ch[i], s.bad_ch[i]);
        }
    }
}

auto run() -> void {
    {
        static u8 buf[freex::store_max_data];
        kb::ble_store::init(buf);
    }
    // the band gap trim for the ldo trims: uboot's
    const auto  boot = startup::boot_info();
    const auto  t0   = time::now();
    const auto& t    = kb::ble_store::rf_init(boot.uboot ? int(boot.trim >> 4 & 0x3f) : BLE_TEST_VBG_TRIM);
    print<"rf init {} us\n">(u32(time::now() - t0));
    print<"trim: tx dc {} {} iq {} {} {} rx dc {} {} iq {} {}\n">(t.tx_dc_i, t.tx_dc_q, t.tx_puk1, t.tx_puk2,
                                                                  t.tx_psk3, t.rx_dc_i, t.rx_dc_q, t.rx_puk2,
                                                                  t.rx_psk3);
    print<"trim: ldo {} {} {} {} {} {} {} {} en {02x}\n">(t.ldo[0], t.ldo[1], t.ldo[2], t.ldo[3], t.ldo[4],
                                                          t.ldo[5], t.ldo[6], t.ldo[7], t.ldo_en);
    ble::init(address);
    start_adv();
    const auto start           = time::now();
    auto       last_stats      = start;
    auto       prev            = ble::State::advertising;
    auto       connected_at    = u64(0);
    auto       param_requested = false;
    auto       last_notify     = u64(0);
    auto       terminated      = false;
    auto       terminate_at    = u64(0);
    while(time::now() - start < u64(run_ms) * 1000) {
        const auto now = time::now();
        startup::service(now);
        const auto st = ble::state();
        if(st != prev) {
            if(st == ble::State::connected) {
                connected_at       = now;
                param_requested    = false;
                att::level_cccd[0] = 0;
                const auto p       = ble::conn_params();
                u8         peer[6];
                const auto pt = ble::peer(peer);
                print<"{} connected: peer {02x}:{02x}:{02x}:{02x}:{02x}:{02x}/{} win {} +{} interval {} latency {} "
                      "timeout {} hop {} sca {} map {02x}{02x}{02x}{02x}{02x}\n">(
                    now_ms(), peer[5], peer[4], peer[3], peer[2], peer[1], peer[0], pt, p.win_size, p.win_offset,
                    p.interval, p.latency, p.timeout, p.hop_sca & 0x1f, p.hop_sca >> 5, p.channels[4], p.channels[3],
                    p.channels[2], p.channels[1], p.channels[0]);
            } else if(st == ble::State::idle) {
                print<"{} disconnected: {}\n">(now_ms(), u32(ble::lost()));

                print_stats();
                print_channels();
                start_adv();
            }
            prev = ble::state();
        }
        auto pdu = ble::Pdu();
        while(ble::recv(pdu)) {
            if(pdu.llid == 3) {
                llc::handle(pdu);
            } else {
                l2cap::handle(pdu);
            }
        }
        if(st == ble::State::connected && !terminated && now - start > u64(terminate_ms) * 1000) {
            // LL_TERMINATE_IND (remote user terminated), the connection ends when it is acknowledged
            terminated     = true;
            const u8 ind[] = {llc::terminate_ind, 0x13};
            llc::send(ind, sizeof(ind));
            terminate_at = now;
            print<"{} ll: terminate\n">(now_ms());
        }
        if(terminate_at != 0 && st == ble::State::connected &&
           (ble::tx_pending() == 0 || now - terminate_at > 1'000'000)) {
            print<"{} ll: terminate acked {}\n">(now_ms(), ble::tx_pending() == 0);
            terminate_at = 0;
            ble::disconnect();
        }
        if(st == ble::State::connected) {
            if(!param_requested && now - connected_at > 5'000'000) {
                // connection parameter update request: 7.5-15 ms, the latency, timeout 2 s
                param_requested = true;
                const u8 req[]  = {0x12, 1, 8, 0, 6, 0, 12, 0, BLE_TEST_LATENCY, 0, 200, 0};
                l2cap::send(l2cap::cid_signal, req, sizeof(req));
                print<"{} sig: param request\n">(now_ms());
            }
            if(att::level_cccd[0] & 1 && now - last_notify > 1'000'000) {
                last_notify    = now;
                att::level[0]  = u8(att::level[0] == 0 ? 100 : att::level[0] - 1);
                const u8 ntf[] = {0x1b, 9, 0, att::level[0]};
                l2cap::send(l2cap::cid_att, ntf, sizeof(ntf));
            }
        }
        if(now - last_stats > 10'000'000) {
            last_stats = now;
            print_stats();
        }
        time::sleep_until(now + 2'000);
    }
    ble::deinit();
    print_stats();
    const ble::Trace* tr;
    const auto        n = ble::trace_get(tr);
    print<"trace {} entries at {08x}\n">(n, u32(usize(tr)));
}
} // namespace

namespace freex::platform {
// only the ble store's sectors
auto flash_allowed(const u32 addr, const usize size) -> bool {
    constexpr u32 sectors[] = {CONFIG_KB_BLE_SECTOR_A, CONFIG_KB_BLE_SECTOR_B};
    for(const auto s : sectors) {
        if(addr >= s && size <= freex::store_sector && addr - s <= freex::store_sector - size) {
            return true;
        }
    }
    return false;
}

auto flash_read(const u32 addr, const noxx::Span<u8> buf) -> bool {
    if(!flash_allowed(addr, buf.size())) {
        return false;
    }
    flash::read(addr, buf.data, buf.size());
    return true;
}

auto flash_erase(const u32 addr) -> bool {
    return flash_allowed(addr, freex::store_sector) && addr % freex::store_sector == 0 && flash::erase_sector(addr);
}

auto flash_write(const u32 addr, const noxx::Span<const u8> data) -> bool {
    return flash_allowed(addr, data.size()) && flash::program(addr, data.data, data.size());
}
} // namespace freex::platform

auto app_main() -> void {
    if(!startup::from_flash) {
        startup::take_over(run);
    }
    run();
}
