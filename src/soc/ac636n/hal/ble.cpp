#include <noxx/array.hpp>
#include <noxx/optional.hpp>

#include "../../../ble/sec.hpp"
#include "../hw/bt.hpp"
#include "../irq.hpp"
#include "ble.hpp"
#include "bt-rf.hpp"
#include "time.hpp"

namespace ble {
// LL_CONNECTION_UPDATE_IND and LL_CHANNEL_MAP_IND, applied from the rx interrupt (below): a task held up
// (a p-256 multiplication, a flash erase) must not let an instant pass. false: the instant has passed (the
// connection is lost)
auto conn_update(const ConnParams& params, u16 instant) -> bool;
auto channel_map_update(const u8 (&channels)[5], u16 instant) -> bool;

namespace {
using hw::bt::ble;
using hw::bt::mdm;
namespace br = hw::bt::ble_reg;

using vu16 = volatile u16;
using vu8  = volatile u8;

// the descriptor read by the hardware (struct ble_param of the sdk, 0x144 bytes)
struct BleParam {
    vu16 anchor, bitoff, advidx, format, optcntl, bdaddr0, bdaddr1, txtog, rxtog; // 0x00
    vu16 txptr[2], txahdr[2], txdhdr[2], rxptr[2];                                // 0x12
    vu16 wincntl0, wincntl1, rxahdr[2], rxdhdr[2];                                // 0x22
    vu16 chmap0, chmap1, chmap2, lastchmap, rxmaxbuf, rxstat[2];                  // 0x2e
    vu16 filtercntl, whitelist0l, whitelist0m, whitelist0u, crcword0, crcword1;   // 0x3c
    vu16 widen0, widen1, targetadrl, targetadrm, targetadru;                      // 0x48
    vu16 localadrl, localadrm, localadru, evtcount, rxbit, ifscnt;                // 0x52
    vu16 rfpriostat, rfpriocntl, intframe;                                        // 0x5e
    vu8  txbufcntl[2], rxbufcntl[2];                                              // 0x64
    vu8  frq_idx0[40], frq_idx1[40], frq_tbl0[40], frq_tbl1[40];                  // 0x68
    vu16 extphydrf0, extphydrf1, extifsdrf0, extifsdrf1, extpktdrf, wincntl2;     // 0x108
    vu16 extctl0, extctl1, extadi, undef[3];                                      // 0x114
    v32  tx_pwer, rx_gain0, tx_set, rx_set, pll_comp, mdm_set;                    // 0x120
    vu16 rssi0, rssi1, rssi2, rssi3;                                              // 0x138
    v32  anl_out;                                                                 // 0x140
};
static_assert(sizeof(BleParam) == 0x144);
static_assert(__builtin_offsetof(BleParam, rxahdr) == 0x26);
static_assert(__builtin_offsetof(BleParam, rxstat) == 0x38);
static_assert(__builtin_offsetof(BleParam, intframe) == 0x62);
static_assert(__builtin_offsetof(BleParam, wincntl2) == 0x112);
static_assert(__builtin_offsetof(BleParam, tx_pwer) == 0x120);

// the exchange memory: the hardware addresses it by 16 bit offsets from mdm 0x84.
// +0: the entity table (u16 per hw id: offset | 0x8000), +0x40: the descriptor of hw 0, then the buffers.
// the data of a buffer is preceded by 20 bytes (the sdk's ble_rx / ble_tx headers; ble_rx.head[4] just
// before the data may be written by the hardware), 4-byte aligned.
constexpr auto hw_id     = u32(0);
constexpr auto fp_off    = u32(0x40);
constexpr auto rx_off    = u32(0x190);
constexpr auto rx_stride = u32(20 + 256);
constexpr auto tx_off    = rx_off + 2 * rx_stride;
constexpr auto tx_stride = u32(20 + 44);
constexpr auto xmem_size = tx_off + 2 * tx_stride;
alignas(4) auto xmem     = noxx::Array<u8, xmem_size>();

auto fp() -> BleParam& {
    return *reinterpret_cast<BleParam*>(xmem.data + fp_off);
}

auto off(const void* const p) -> u16 {
    return u16(static_cast<const u8*>(p) - xmem.data);
}

auto rx_data(const u32 slot) -> u8* {
    return xmem.data + rx_off + slot * rx_stride + 20;
}

auto tx_data(const u32 slot) -> u8* {
    return xmem.data + tx_off + slot * tx_stride + 20;
}

auto csync() -> void {
    asm volatile("csync" ::: "memory");
}

// the anchor registers, through 0x1c / 0x20 / 0x24, the accesses separated by csync as the sdk's
// __set_ble_anchor_con / __get_ble_anchor_con (without it a read returns the previous read's value)
auto anchor_set(const u32 idx, const u32 value) -> void {
    auto lock = irq::Lock();
    csync();
    ble(br::anchor_wr) = value;
    csync();
    ble(br::anchor_cmd) = idx << 10 | hw_id << 4 | 5;
}

auto anchor_get(const u32 idx) -> u32 {
    auto lock = irq::Lock();
    csync();
    ble(br::anchor_cmd) = idx << 10 | hw_id << 4 | 2;
    csync();
    return ble(br::anchor_rd);
}

// __set_hw_irq
auto set_hw_irq(const bool en) -> void {
    auto       lock = irq::Lock();
    const auto e    = en ? 1u : 0u;
    if(en) {
        ble(br::irq_clr) = (ble(br::irq_clr) & ~(1u << hw_id)) | e << hw_id;
        ble(br::irq_clr) = (ble(br::irq_clr) & ~(0x100u << hw_id)) | e << (hw_id + 8);
        ble(br::irq_en2) = (ble(br::irq_en2) & ~(0x100u << hw_id)) | e << (hw_id + 8);
    }
    ble(br::irq_en)  = (ble(br::irq_en) & ~(1u << hw_id)) | e << hw_id;
    ble(br::irq_en)  = (ble(br::irq_en) & ~(0x100u << hw_id)) | e << (hw_id + 8);
    ble(br::irq_en2) = (ble(br::irq_en2) & ~(1u << hw_id)) | e << hw_id;
}

// ble_hw_enable(hw, 1) after the state is set: the interrupts, the anchor counter from 0
auto hw_enable() -> void {
    set_hw_irq(true);
    anchor_set(7, 0);
    anchor_set(0, 0);
    anchor_set(14, 0);
    anchor_set(0, 0);
    anchor_set(14, 0x8000);
}

// ble_hw_disable: the anchor counter off, wait for the baseband to finish
auto hw_disable() -> void {
    anchor_set(14, 0);
    for(auto i = 0; i < 100000 && (ble(br::status) & 2); i += 1) {
    }
    set_hw_irq(false);
}

auto set_prio(const u16 prio) -> void {
    fp().rfpriocntl = prio;
    fp().rfpriostat = prio;
}

// __set_channel_map: [0] all channels (data 0-36 and the advertising ones), [1] the used ones packed
// (the remapping table of the channel selection algorithm #1)
auto set_channel_map(const u8* const map) -> void {
    auto& f   = fp();
    auto  num = 0u;
    for(auto i = 0u; i < 37; i += 1) {
        const auto mhz = u8(2 * (i + 1) + (i >= 11 ? 2 : 0)); // from 2402
        f.frq_idx0[i]  = u8(i);
        f.frq_tbl0[i]  = mhz;
        if(map[i >> 3] & 1u << (i & 7)) {
            f.frq_idx1[num] = u8(i);
            f.frq_tbl1[num] = mhz;
            num += 1;
        }
    }
    constexpr auto adv_mhz = noxx::Array<u8, 3>{{0, 24, 78}};
    for(auto i = 0u; i < 3; i += 1) {
        f.frq_idx0[37 + i] = u8(37 + i);
        f.frq_tbl0[37 + i] = adv_mhz[i];
        f.frq_idx1[37 + i] = u8(37 + i);
        f.frq_tbl1[37 + i] = adv_mhz[i];
    }
    f.chmap0 = u16(map[1] << 8 | map[0]);
    f.chmap1 = u16(map[3] << 8 | map[2]);
    f.chmap2 = u16(num << 5 | (map[4] & 0x1f));
}

constexpr auto all_channels = noxx::Array<u8, 5>{{0xff, 0xff, 0xff, 0xff, 0x1f}};

// __set_winsize: WINCNTL0/1 the receive window of the first packet after an anchor jump (us),
// WINCNTL2 the normal one (us?)
auto set_winsize(const u32 winsize, const u32 nwinsize) -> void {
    fp().wincntl0 = u16(nwinsize);
    fp().wincntl1 = u16(nwinsize >> 16);
    fp().wincntl2 = u16(winsize);
}

// __set_widen (us)
auto set_widen(const u32 widen) -> void {
    fp().widen0 = u16(widen / 625);
    fp().widen1 = u16(widen % 625 | 0x5000);
}

// __set_interval (us)
auto set_interval(const u32 interval_us) -> void {
    const auto slots = interval_us / 625;
    anchor_set(1, slots & 0xffff);
    anchor_set(15, 1u << 15 | slots >> 16);
}

// __set_hw_state: 2 advertising, 7 slave (6 master, 1 scanning, 3 initiating)
auto set_hw_state(const u32 hw_state, const u32 latency_en, const u32 latency) -> void {
    anchor_set(2, hw_state << 12 | latency_en << 11 | latency);
}

// __set_winoffset (625 us slots, 0 = none)
auto set_winoffset(const u32 slots) -> void {
    anchor_set(4, slots != 0 ? slots | 0x8000 : 0);
}

// __set_latency_enable / __set_latency_disable: the hardware may skip events (up to the latency) or not
auto set_latency_skip(const bool skip) -> void {
    const auto a2 = anchor_get(2) & ~0x800u;
    if(!skip) {
        anchor_set(2, a2);
        return;
    }
    set_prio(30);
    anchor_set(2, a2 | 0x800);
    anchor_set(9, anchor_get(9) | 0x40);
}

// __hw_set_widen_drift: the next anchor earlier by widen us (anchor 16: whole slots, anchor 7: the bit
// offset), and the window of its first packet. false: not set
auto set_widen_drift(const u32 widen, const u32 win) -> bool {
    const auto div   = i32(widen / 625);
    const auto rem   = i32(widen % 625);
    const auto clkn  = (anchor_get(0) & 0xffff) | (anchor_get(14) << 16 & 0xff'0000);
    const auto phase = i32(625 - (ble(0x0c) & 0x3ff) - (ble(0x14) & 0xff)) & 0xffff;
    auto       a7    = anchor_get(7);
    if(i16(a7) & 0x800) {
        a7 |= 0xf800;
    }
    const auto bitoff = i32(i16(a7));
    const auto sum    = bitoff + phase;
    auto       slots  = div;
    auto       off    = bitoff - rem;
    if((sum > 624 && sum - rem < 625) || u32(sum) < u32(rem)) {
        slots = div + 1;
    } else if(sum < 0 && sum - rem < -625) {
        slots = div + 1;
        off   = 625 - rem + bitoff;
    }
    if(u32(slots & 0xffff) >= clkn) {
        return false;
    }
    anchor_set(16, u32(slots & 0xffff));
    anchor_set(7, u32(u16(i16(off)) | 0x8000));
    fp().wincntl0 = u16(win);
    fp().wincntl1 = u16(win >> 16);
    return true;
}

// le_hw_open's __set_hw_frame_init_4_2 and the local address (__set_local_addr)
auto local_addr   = noxx::Array<u8, 6>();
auto local_random = true;

auto frame_init() -> void {
    __builtin_memset(xmem.data, 0, xmem.size());
    reinterpret_cast<u16*>(xmem.data)[hw_id] = u16(fp_off | 0x8000);
    auto& f                                  = fp();
    f.advidx                                 = 0xd388;
    f.widen1                                 = 0x51e7;
    f.bdaddr0                                = 0xbed6;
    f.bdaddr1                                = 0x8e89;
    f.crcword0                               = 0x5555;
    f.crcword1                               = 0x55;
    f.optcntl                                = 40 | 0x200;
    f.txptr[0]                               = 1;
    f.txptr[1]                               = 1;
    f.intframe                               = 6;
    f.tx_pwer                                = bt_rf::tx_power(6);
    f.tx_set                                 = bt_rf::tx_set(6);
    f.pll_comp                               = 0; // no crystal offset
    f.rfpriocntl                             = 0x101;
    f.rfpriostat                             = 1;
    f.txdhdr[0]                              = 1;
    f.txdhdr[1]                              = 1;
    f.rxmaxbuf                               = 255;
    f.ifscnt                                 = 0x8295;
    set_channel_map(all_channels.data);
    f.format    = f.format | 8;
    f.localadrl = u16(local_addr[1] << 8 | local_addr[0]);
    f.localadrm = u16(local_addr[3] << 8 | local_addr[2]);
    f.localadru = u16(local_addr[5] << 8 | local_addr[4]);
}

// fixed size queues, one producer and one consumer
template <class T, usize n>
struct Queue {
    T            items[n];
    volatile u32 head; // written by the producer
    volatile u32 tail; // written by the consumer

    auto size() const -> usize {
        return head - tail;
    }
    auto clear() -> void {
        tail = head;
    }
    auto back() -> T* {
        return size() < n ? &items[head % n] : nullptr;
    }
    auto push() -> void {
        head = head + 1;
    }
    auto front() -> T* {
        return size() != 0 ? &items[tail % n] : nullptr;
    }
    auto pop() -> void {
        tail = tail + 1;
    }
};

auto rx_queue = Queue<Pdu, 16>();
// a queued pdu, encrypted when queued (the mic appended)
struct TxPdu {
    u8 llid;
    u8 len;
    u8 data[max_payload + 4];
};

constexpr auto tx_queue_size = usize(16);
auto           tx_queue      = Queue<TxPdu, tx_queue_size>();

// link layer encryption: the session key's schedule, the iv, the directions on and their packet counters
auto          enc_aes    = noxx::Optional<crypto::Aes128>();
auto          enc_iv     = noxx::Array<u8, 8>();
volatile auto enc_rx     = false;
auto          enc_tx     = false;
auto          rx_counter = u64(0);
auto          tx_counter = u64(0); // the task's

// advertising pdus (type, header and payload), copied to the tx slots by the event interrupt
struct AdvPdu {
    u8 type;
    u8 len;
    u8 data[37];
};
auto adv_pdu = noxx::Array<AdvPdu, 2>();

volatile auto state_         = State::idle;
volatile auto lost_          = Lost::none;
auto          stats_         = Stats();
auto          conn           = ConnParams();
auto          peer_addr      = noxx::Array<u8, 6>();
auto          peer_type      = u8(0);
volatile auto evt_count      = u16(0);
auto          tx_busy        = noxx::Array<bool, 2>();
auto          widening       = u32(0); // us
auto          timeout_us     = u32(0);
auto          last_rx_us     = u64(0);
auto          got_rx         = false; // since the connection started
auto          rx_in_event    = false; // any pdu, good or bad, in the current event
auto          acked_in_event = false; // a good pdu that acknowledged ours
// slave latency (anchor 2 bit 11, the sdk's latency_en / latency_substate / hold_cnt): the events the
// hardware must not skip from the next one on
auto latency_on = false;
auto hold_cnt   = u16(0);
// the receive window after missed events (ble_window_autozoom): the normal window, the widening added
auto window           = u32(0);
auto widen_auto       = u32(0);
auto evts_since_start = u32(0);

// a pending connection update or channel map update, applied by the event interrupt before its instant
struct Pending {
    bool       update;
    u16        update_instant;
    ConnParams params;
    u32        widening_offset;
    bool       chmap;
    u16        chmap_instant;
    u8         channels[5];
};
auto pending = Pending();

constexpr auto widen_step = u32(100); // us (config_vendor_le_bb 0)
constexpr auto widen_max  = u32(2000);

// the receive window is reset to the normal one (2 widenings) by the first good pdu after the
// connection start or an update (link_layer.c __set_conn_winsize)
auto reset_window = false;

// __set_latency_hold_cnt(0, ...): the next n events at least are listened to
auto hold_latency(const u16 n) -> void {
    if(hold_cnt < n) {
        hold_cnt = n;
    }
}

// ble_latency_manualhold: no skipping from now on
auto latency_manual_hold() -> void {
    if(latency_on) {
        set_latency_skip(false);
    }
}

auto trace_buf = noxx::Array<Trace, trace_size>();
auto trace_n   = u32(0);

auto trace(const char kind, const u16 a, const u16 b, const u8 ch = 0) -> void {
    if(trace_n < trace_size) {
        trace_buf[trace_n] = {u32(time::now()), kind, ch, a, b};
        trace_n += 1;
    }
}

auto set_adv_tx(const AdvPdu& pdu, const u32 slot) -> void {
    auto& f = fp();
    auto  d = tx_data(&pdu == &adv_pdu[0] ? 0 : 1);
    __builtin_memcpy(d, pdu.data, pdu.len);
    f.txptr[slot]  = off(d);
    f.txahdr[slot] = u16(pdu.type | (local_random ? 1 << 4 : 0)); // TxAdd
    f.txdhdr[slot] = u16(pdu.len << 8 | (f.txdhdr[slot] & 4));
}

// ll_slave_cal_widening: the master's sca and 500 ppm of ours over interval * (latency + 1), in us
auto cal_widening(const ConnParams& p) -> u32 {
    constexpr auto master_sca = noxx::Array<u16, 8>{{500, 250, 150, 100, 75, 50, 30, 20}};
    const auto     sca        = u32(master_sca[p.hop_sca >> 5]) + 500;
    return 2 * (u32(p.interval) * 1250 * sca * (u32(p.latency) + 1) / 1'000'000) + 2;
}

auto end_connection(const Lost reason) -> void {
    hw_disable();
    state_ = State::idle;
    lost_  = reason;
    tx_queue.clear();
    time::wake();
}

// le_hw_ioctrl(6) for the slave, from the rx interrupt of the CONNECT_IND
auto connect_start(const u8* const data, const u8 txadd) -> void {
    __builtin_memcpy(peer_addr.data, data, 6);
    peer_type = txadd;
    __builtin_memcpy(&conn, data + 12, sizeof(conn));
    widening = cal_widening(conn);

    auto& f = fp();
    set_prio(28);
    f.anchor       = 0x8000;
    f.txtog        = f.txtog & ~2;
    f.rxtog        = 0;
    f.bdaddr0      = u16(conn.aa[1] << 8 | conn.aa[0]);
    f.bdaddr1      = u16(conn.aa[3] << 8 | conn.aa[2]);
    f.crcword0     = u16(conn.crc_init[1] << 8 | conn.crc_init[0]);
    f.crcword1     = conn.crc_init[2];
    f.optcntl      = f.optcntl | 4;
    f.optcntl      = f.optcntl & ~0x200;
    f.optcntl      = f.optcntl | 0xc00;
    f.optcntl      = f.optcntl | 0x1000;
    f.intframe     = (f.intframe & ~0x30) | 0x10;
    f.txbufcntl[0] = f.txbufcntl[0] | 1;
    f.txbufcntl[1] = f.txbufcntl[1] | 1;
    f.anchor       = (f.anchor & 0x8000) | 4; // __set_conn_dead_times, 1M phy
    anchor_set(5, 0);                         // no instant
    set_winoffset(conn.win_offset != 0 ? conn.win_offset * 2 - 1 : 0);
    latency_on = conn.latency != 0;
    hold_cnt   = 0;
    set_hw_state(7, latency_on ? 1 : 0, conn.latency);
    set_widen(widening);
    anchor_set(8, 0); // no advertising delay
    anchor_set(3, 0);
    f.evtcount = 0;
    set_winsize(50, u32(conn.win_size) * 1250 + 1250);
    set_interval(u32(conn.interval) * 1250);
    timeout_us = u32(conn.timeout) * 10'000;
    set_channel_map(conn.channels);
    anchor_set(6, (conn.hop_sca & 0x1f) << 8 | (conn.hop_sca & 0x1f) | 0x8000);
    anchor_set(10, anchor_get(10) & ~0x40u); // channel selection algorithm #1
    // both tx slots empty: llid 1, the sn of the current one 0
    const auto sn = u16((f.txtog << 2) & 4);
    f.txahdr[0]   = 0;
    f.txdhdr[0]   = sn | 1;
    f.txahdr[1]   = 0;
    f.txdhdr[1]   = sn ^ 5;
    tx_busy[0]    = false;
    tx_busy[1]    = false;

    pending      = {};
    evt_count    = 0xffff;
    reset_window = true;
    trace('c', conn.win_offset, conn.interval);
    got_rx           = false;
    rx_in_event      = false;
    acked_in_event   = false;
    widen_auto       = 0;
    window           = 0;
    evts_since_start = 0;
    last_rx_us       = time::now();
    rx_queue.clear();
    tx_queue.clear();
    enc_rx = false;
    enc_tx = false;
    stats_.connects += 1;
    state_ = State::connected;
}

// __hw_tx_process: a free slot (TXBUFnCNTL bit 0, set by the hardware when the central acknowledged it)
// takes the next pdu, the current one (TXTOG) first. the slots keep their sn, the hardware alternates them.
auto tx_process() -> void {
    auto& f    = fp();
    auto  tog  = u32(0);
    auto  cntl = noxx::Array<u8, 2>::uninit();
    while(true) {
        tog     = f.txtog & 1;
        cntl[0] = f.txbufcntl[0] & 1;
        cntl[1] = f.txbufcntl[1] & 1;
        if((f.txtog & 1) == tog && (f.txbufcntl[0] & 1) == cntl[0] && (f.txbufcntl[1] & 1) == cntl[1]) {
            break;
        }
    }
    for(auto i = 0u; i < 2; i += 1) {
        const auto slot = tog ^ i;
        if(cntl[slot] == 0) {
            continue;
        }
        if(tx_busy[slot]) {
            tx_busy[slot] = false;
            stats_.tx += 1;
        }
        const auto pdu = tx_queue.front();
        if(pdu == nullptr) {
            continue;
        }
        const auto d = tx_data(slot);
        __builtin_memcpy(d, pdu->data, pdu->len);
        f.txptr[slot]     = off(d);
        f.txahdr[slot]    = 0;
        f.txdhdr[slot]    = u16(pdu->len << 8 | (f.txdhdr[slot] & 4) | (pdu->llid & 3));
        f.intframe        = f.intframe & ~0x40; // md 0
        f.txbufcntl[slot] = f.txbufcntl[slot] & ~1;
        tx_busy[slot]     = true;
        tx_queue.pop();
    }
}

// one received pdu of a connection (__hw_rx_buf_process): RXSTAT bits 0-3 1 = good, bit 8 = it acknowledged
// ours. RXDHDR: llid bits 0-1, nesn 2, sn 3, md 4, length 8-15
auto conn_rx(const u32 slot) -> void {
    auto&      f    = fp();
    const auto stat = u32(f.rxstat[slot]);
    const auto dhdr = u32(f.rxdhdr[slot]);
    const auto ch   = u8(f.lastchmap);
    rx_in_event     = true;
    if((stat & 0xf) != 1) {
        stats_.rx_bad += 1;
        if(ch < 40) {
            stats_.bad_ch[ch] += 1;
        }
        trace('b', f.evtcount, u16(stat), ch);
        return;
    }
    stats_.rx += 1;
    if(ch < 40) {
        stats_.rx_ch[ch] += 1;
    }
    got_rx     = true;
    last_rx_us = time::now();
    if(stat & 0x100) {
        acked_in_event = true;
    }
    trace('r', f.evtcount, u16(dhdr), ch);
    if(reset_window) {
        reset_window = false;
        window       = 2 * widening + 50;
        set_winsize(50, window);
    }
    const auto llid = u8(dhdr & 3);
    auto       len  = u8(dhdr >> 8);
    if(llid == 1 && len == 0) {
        return;
    }
    auto buf  = noxx::Array<u8, max_payload + 4>::uninit();
    auto data = rx_data(slot);
    if(enc_rx && len != 0) {
        if(len < 4 || len > buf.size()) {
            end_connection(Lost::mic);
            return;
        }
        __builtin_memcpy(buf.data, data, len);
        auto nonce = noxx::Array<u8, 13>::uninit();
        sec::nonce(rx_counter, true, enc_iv.data, nonce.data);
        if(!sec::ccm_decrypt(*enc_aes, nonce.data, llid, buf.data, len)) {
            trace('x', f.evtcount, u16(rx_counter));
            end_connection(Lost::mic);
            return;
        }
        rx_counter += 1;
        len  = u8(len - 4);
        data = buf.data;
    }
    if(llid == 3 && len == 12 && data[0] == 0x00) {
        auto       p     = conn;
        const auto get16 = [data](const usize i) { return u16(data[i] | data[i + 1] << 8); };
        p.win_size       = data[1];
        p.win_offset     = get16(2);
        p.interval       = get16(4);
        p.latency        = get16(6);
        p.timeout        = get16(8);
        if(!conn_update(p, get16(10))) {
            return;
        }
    } else if(llid == 3 && len == 8 && data[0] == 0x01) {
        auto map = noxx::Array<u8, 5>::uninit();
        __builtin_memcpy(map.data, data + 1, 5);
        if(!channel_map_update(map.data, u16(data[6] | data[7] << 8))) {
            return;
        }
    }
    // (the two above are queued for the host's log)
    const auto pdu = rx_queue.back();
    if(pdu == nullptr || len > max_payload) {
        stats_.rx_drop += 1;
        return;
    }
    pdu->llid = llid;
    pdu->len  = len;
    __builtin_memcpy(pdu->data, data, len);
    rx_queue.push();
    if(llid != 3) {
        hold_latency(3); // an answer may follow
    }
    time::wake();
}

[[gnu::interrupt]] auto rx_isr() -> void {
    const auto pnd = ble(br::irq_en) & ble(br::irq_pnd);
    if(!(pnd & 0x100u << hw_id)) {
        return;
    }
    ble(br::irq_clr) = ble(br::irq_clr) | 0x100u << hw_id;
    auto& f          = fp();
    if(state_ == State::advertising) {
        // the pdu is in the slot before RXTOG, the pointer stays
        const auto slot = u32(f.rxtog & 1) ^ 1;
        const auto ahdr = u32(f.rxahdr[slot]);
        const auto dhdr = u32(f.rxdhdr[slot]);
        if((f.rxstat[slot] & 0xf) != 1) {
            stats_.rx_bad += 1;
            return;
        }
        const auto type = ahdr & 0xf;
        const auto len  = dhdr >> 8;
        const auto data = rx_data(slot);
        if(type == 3) {
            stats_.scan_req += 1;
        } else if(type == 5 && len == 34 && __builtin_memcmp(data + 6, local_addr.data, 6) == 0) {
            connect_start(data, u8((ahdr >> 6) & 1));
            time::wake();
        }
        return;
    }
    if(state_ != State::connected) {
        return;
    }
    // both slots may be full, the one at RXTOG is the older then
    auto tog  = u32(0);
    auto cntl = noxx::Array<u8, 2>::uninit();
    while(true) {
        tog     = f.rxtog & 1;
        cntl[0] = f.rxbufcntl[tog] & 1;
        cntl[1] = f.rxbufcntl[tog ^ 1] & 1;
        if((f.rxtog & 1) == tog) {
            break;
        }
    }
    for(auto i = 0u; i < 2; i += 1) {
        if(cntl[i]) {
            const auto slot = tog ^ i;
            conn_rx(slot);
            f.rxbufcntl[slot] = f.rxbufcntl[slot] & ~1;
        }
    }
    tx_process();
}

// the instant is the next event or later
auto before_instant(const u16 evt, const u16 instant) -> bool {
    return u16(instant - evt - 1) < 0x7fff;
}

// le_hw_ioctrl(7) for the slave at the event before the instant
auto apply_update() -> void {
    const auto& p = pending.params;
    set_winsize(50, u32(p.win_size) * 1250 + 625 + pending.widening_offset);
    latency_on = p.latency != 0;
    set_hw_state(7, latency_on ? 1 : 0, p.latency);
    widening = cal_widening(p);
    if(widening > 500) {
        widening = 500; // config_btctler_le_slave_conn_update_winden
    }
    set_widen(widening);
    set_winoffset(p.win_offset != 0 ? p.win_offset * 2 - 1 : 0);
    set_interval(u32(p.interval) * 1250);
    set_prio(30);
    conn.win_size   = p.win_size;
    conn.win_offset = p.win_offset;
    conn.interval   = p.interval;
    conn.latency    = p.latency;
    conn.timeout    = p.timeout;
    timeout_us      = u32(p.timeout) * 10'000;
    reset_window    = true;
    widen_auto      = 0;
}

[[gnu::interrupt]] auto event_isr() -> void {
    const auto pnd = ble(br::irq_en) & ble(br::irq_pnd);
    if(!(pnd & 1u << hw_id)) {
        return;
    }
    ble(br::irq_clr) = ble(br::irq_clr) | 1u << hw_id;
    stats_.events += 1;
    if(state_ == State::advertising) {
        // refill both tx slots, the current one (TXTOG) with the advertisement
        const auto tog = u32(fp().txtog & 1);
        set_adv_tx(adv_pdu[0], tog);
        set_adv_tx(adv_pdu[1], tog ^ 1);
        set_prio(26);
        return;
    }
    if(state_ != State::connected) {
        return;
    }
    // the counter of the event that just ended: anchor 3 is the next one (__get_conn_event_count)
    const auto evt = u16(anchor_get(3) - 1);
    evt_count      = evt;
    trace('e', evt, fp().evtcount);
    evts_since_start += 1;
    const auto rx_any = rx_in_event;
    const auto acked  = acked_in_event;
    if(!rx_any) {
        stats_.missed += 1;
    }
    rx_in_event    = false;
    acked_in_event = false;
    if(pending.update && !before_instant(evt, u16(pending.update_instant - 1))) {
        pending.update = false;
        apply_update();
        trace('u', evt, pending.update_instant);
    }
    if(pending.chmap && !before_instant(evt, u16(pending.chmap_instant - 1))) {
        trace('m', evt, pending.chmap_instant);
        pending.chmap = false;
        __builtin_memcpy(conn.channels, pending.channels, 5);
        set_channel_map(pending.channels);
    }
    if(latency_on) {
        // every event while something is to be sent, after one without an acknowledgement, and before
        // an instant (the event before it applies the change)
        if(tx_busy[0] || tx_busy[1] || tx_queue.size() != 0 || !acked || pending.update || pending.chmap) {
            hold_latency(1);
        }
        if(hold_cnt != 0) {
            hold_cnt -= 1;
            set_latency_skip(false);
        } else {
            set_latency_skip(true);
        }
        trace('l', hold_cnt, u16(anchor_get(9)));
    }
    // ble_window_autozoom: each event without a pdu moves the next anchor 100 us earlier and widens its
    // window by 200 us (up to 2 ms of widening), the next pdu restores the normal window
    if(!reset_window) {
        if(rx_any) {
            if(widen_auto != 0) {
                widen_auto    = 0;
                fp().wincntl0 = u16(window);
                fp().wincntl1 = u16(window >> 16);
            }
        } else if(widening + widen_step + widen_auto < widen_max &&
                  set_widen_drift(widen_step, window + 2 * (widen_auto + widen_step))) {
            widen_auto += widen_step;
            trace('w', evt, u16(widen_auto));
        }
    }
    // ll_conn_fast_supervision_timer_handler (6 events) and the supervision timeout
    if(!got_rx ? evts_since_start >= 6 : time::now() - last_rx_us > timeout_us) {
        end_connection(Lost::supervision);
    }
}
} // namespace

auto init(const u8 (&addr)[6], const bool random) -> void {
    set_address(addr, random);
    // le_hw_init
    mdm(0x80)     = mdm(0x80) | 1;
    ble(br::con0) = 1;
    ble(0x34)     = 0xb01;
    __builtin_memset(xmem.data, 0, xmem.size());
    mdm(hw::bt::mdm_reg::ble_base) = u32(reinterpret_cast<usize>(xmem.data));
    mdm(hw::bt::mdm_reg::ble_end)  = u32(reinterpret_cast<usize>(xmem.data + xmem.size()));
    ble(br::con0)                  = ble(br::con0) | 0x2000;
    ble(br::con0)                  = ble(br::con0) | 0x4000;
    ble(br::con0)                  = ble(br::con0) & ~0x10u;
    ble(0x08)                      = (ble(0x08) & ~0x3ffu) | 70;
    ble(0x08)                      = ble(0x08) | 0xf000;
    ble(0x0c)                      = (ble(0x0c) & ~0x3ffu) | 70;
    ble(0x10)                      = (ble(0x10) & ~0xffu) | 62;
    ble(0x10)                      = (ble(0x10) & ~0xff00u) | 0x3e00;
    ble(0x14)                      = (ble(0x14) & ~0xffu) | 30;
    ble(0x18)                      = (ble(0x18) & ~0xffu) | 20;
    ble(0x18)                      = (ble(0x18) & ~0xff00u) | 0x1400;
    // le_hw_open: ble_hw_alloc (clear the anchors), the entity, __set_hw_frame_init_4_2
    for(auto i = 0u; i < 17; i += 1) {
        anchor_set(i, 0);
    }
    frame_init();
    hw_disable();
    state_ = State::idle;
    irq::install(39, 2, event_isr);
    irq::install(38, 2, rx_isr);
}

auto set_address(const u8 (&addr)[6], const bool random) -> void {
    __builtin_memcpy(local_addr.data, addr, 6);
    local_random = random;
}

auto deinit() -> void {
    stop();
    irq::uninstall(38);
    irq::uninstall(39);
}

auto adv_start(const u32 interval_slots, const u8* const adv, const usize adv_len, const u8* const scan_rsp,
               const usize scan_rsp_len) -> void {
    stop();
    for(auto i = 0u; i < 17; i += 1) {
        anchor_set(i, 0);
    }
    frame_init();
    lost_ = Lost::none;

    // ADV_IND (0) and SCAN_RSP (4): AdvA + data
    const auto al = adv_len > 31 ? 31 : adv_len;
    const auto sl = scan_rsp_len > 31 ? 31 : scan_rsp_len;
    adv_pdu[0]    = {.type = 0, .len = u8(6 + al), .data = {}};
    __builtin_memcpy(adv_pdu[0].data, local_addr.data, 6);
    __builtin_memcpy(adv_pdu[0].data + 6, adv, al);
    adv_pdu[1] = {.type = 4, .len = u8(6 + sl), .data = {}};
    __builtin_memcpy(adv_pdu[1].data, local_addr.data, 6);
    __builtin_memcpy(adv_pdu[1].data + 6, scan_rsp, sl);

    // le_hw_advertising
    auto& f = fp();
    set_prio(26);
    f.crcword0 = 0x5555;
    f.crcword1 = 0x55;
    f.bdaddr0  = 0xbed6;
    f.bdaddr1  = 0x8e89;
    set_winsize(50, 50);
    set_interval(interval_slots * 625);
    f.filtercntl = f.filtercntl & ~0x18;   // filter policy 0
    f.advidx     = u16(3 << 14 | 2 * 625); // 3 channels, 1.25 ms apart (ADV_IND)
    if(interval_slots > 10) {
        anchor_set(8, 0xc000); // the random advertising delay
    }
    // __set_adv_channel_index(7): first 37, hop 1, max 39, min 37
    anchor_set(6, 0x4000 | 1 << 8 | 1 << 7 | 37);
    f.rxptr[0] = off(rx_data(0));
    f.rxptr[1] = off(rx_data(1));
    set_adv_tx(adv_pdu[0], 0);
    set_adv_tx(adv_pdu[1], 1);
    f.optcntl = f.optcntl & ~0x10; // match the local address
    set_hw_state(2, 0, 0);
    state_ = State::advertising;
    hw_enable();
    f.format = f.format | 4;
}

auto stop() -> void {
    auto lock = irq::Lock();
    if(state_ != State::idle) {
        hw_disable();
        state_ = State::idle;
    }
}

auto state() -> State {
    return state_;
}

auto connected() -> bool {
    return state_ == State::connected;
}

auto lost() -> Lost {
    return lost_;
}

auto stats() -> Stats {
    auto lock = irq::Lock();
    return stats_;
}

auto conn_params() -> ConnParams {
    auto lock = irq::Lock();
    return conn;
}

auto peer(u8 (&addr)[6]) -> u8 {
    auto lock = irq::Lock();
    __builtin_memcpy(addr, peer_addr.data, 6);
    return peer_type;
}

auto local(u8 (&addr)[6]) -> u8 {
    __builtin_memcpy(addr, local_addr.data, 6);
    return local_random ? 1 : 0;
}

auto event_counter() -> u16 {
    return evt_count;
}

auto recv(Pdu& pdu) -> bool {
    const auto p = rx_queue.front();
    if(p == nullptr) {
        return false;
    }
    pdu = *p;
    rx_queue.pop();
    return true;
}

auto send(const Pdu& pdu) -> bool {
    // the queue has one producer (the task): the slot is filled and encrypted before the lock
    if(state_ != State::connected || pdu.len > max_payload) {
        return false;
    }
    const auto p = tx_queue.back();
    if(p == nullptr) {
        return false;
    }
    p->llid = pdu.llid;
    p->len  = pdu.len;
    __builtin_memcpy(p->data, pdu.data, pdu.len);
    if(enc_tx && pdu.len != 0) {
        auto nonce = noxx::Array<u8, 13>::uninit();
        sec::nonce(tx_counter, false, enc_iv.data, nonce.data);
        sec::ccm_encrypt(*enc_aes, nonce.data, pdu.llid, p->data, pdu.len);
        tx_counter += 1;
        p->len = u8(pdu.len + 4);
    }
    auto lock = irq::Lock();
    if(state_ != State::connected) {
        return false;
    }
    tx_queue.push();
    tx_process();
    hold_latency(2);
    latency_manual_hold();
    return true;
}

auto rx_pending() -> bool {
    return rx_queue.size() != 0;
}

auto tx_free() -> usize {
    return tx_queue_size - tx_queue.size();
}

auto tx_pending() -> usize {
    auto lock = irq::Lock();
    return tx_queue.size() + (tx_busy[0] ? 1 : 0) + (tx_busy[1] ? 1 : 0);
}

auto conn_update(const ConnParams& params, const u16 instant) -> bool {
    auto lock = irq::Lock();
    if(state_ != State::connected) {
        return false;
    }
    if(!before_instant(evt_count, instant)) {
        end_connection(Lost::instant);
        return false;
    }
    // the receive window of the first event: the drift over the old interval and the window offset
    constexpr auto master_sca = noxx::Array<u16, 8>{{500, 250, 150, 100, 75, 50, 30, 20}};
    const auto     sca        = u32(master_sca[conn.hop_sca >> 5]) + 500;
    const auto     drift      = 2 * (sca * 1250 * (u32(conn.interval) + params.win_offset) / 1'000'000) + 2;
    pending.params            = params;
    pending.widening_offset   = widening > drift ? widening + drift : 0;
    pending.update_instant    = instant;
    pending.update            = true;
    anchor_set(5, instant);
    set_prio(30);
    if(!before_instant(evt_count, u16(instant - 1))) {
        // the instant is the next event
        pending.update = false;
        apply_update();
    }
    return true;
}

auto channel_map_update(const u8 (&channels)[5], const u16 instant) -> bool {
    auto lock = irq::Lock();
    if(state_ != State::connected) {
        return false;
    }
    if(!before_instant(evt_count, instant)) {
        end_connection(Lost::instant);
        return false;
    }
    __builtin_memcpy(pending.channels, channels, 5);
    pending.chmap_instant = instant;
    pending.chmap         = true;
    anchor_set(5, instant);
    set_prio(30);
    if(!before_instant(evt_count, u16(instant - 1))) {
        pending.chmap = false;
        __builtin_memcpy(conn.channels, channels, 5);
        set_channel_map(channels);
    }
    return true;
}

auto set_session_key(const u8 (&sk)[16], const u8 (&iv)[8]) -> void {
    auto key = sec::Block();
    __builtin_memcpy(key.data, sk, 16);
    auto aes  = crypto::Aes128(key);
    auto lock = irq::Lock();
    enc_aes.emplace(aes);
    __builtin_memcpy(enc_iv.data, iv, 8);
}

auto set_rx_encryption(const bool on) -> void {
    auto lock  = irq::Lock();
    rx_counter = 0;
    enc_rx     = on && bool(enc_aes);
}

auto set_tx_encryption(const bool on) -> void {
    tx_counter = 0;
    enc_tx     = on && bool(enc_aes);
}

auto trace_get(const Trace*& entries) -> u32 {
    entries = trace_buf.data;
    return trace_n;
}

auto disconnect() -> void {
    auto lock = irq::Lock();
    if(state_ == State::connected) {
        end_connection(Lost::local);
    }
}
} // namespace ble
