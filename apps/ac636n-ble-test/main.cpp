// ble bring-up: the radio (hal/bt-rf) and the le baseband's advertising (RF_ble.c le_hw_init /
// le_hw_open / le_hw_advertising of the sdk, var/BLE-NOTES.md), non-connectable, for a few seconds
#include <app.hpp>
#include <hal/time.hpp>
#include <noxx/format.hpp>
#include <noxx/platform.hpp>

#include "../../src/soc/ac636n/hal/bt-rf.hpp"
#include "../../src/soc/ac636n/hal/wdt.hpp"
#include "../../src/soc/ac636n/hw/ana.hpp"
#include "../../src/soc/ac636n/hw/bt.hpp"
#include "../../src/soc/ac636n/irq.hpp"

namespace {
template <noxx::comptime::String str, class... Args>
auto print(const Args&... args) -> void {
    auto s = noxx::format<str>(args...);
    if(s && s->append('\0')) {
        noxx::console_out(s->data());
    }
}

using hw::bt::ble;
using hw::bt::mdm;
namespace br = hw::bt::ble_reg;

using vu16 = volatile u16;
using vu8  = volatile u8;

// the le descriptor read by the hardware (struct ble_param of the sdk, 0x144 bytes)
struct BleParam {
    vu16 anchor, bitoff, advidx, format, optcntl, bdaddr0, bdaddr1, txtog, rxtog; // 0x00
    vu16 txptr0, txptr1, txahdr0, txahdr1, txdhdr0, txdhdr1, rxptr0, rxptr1;      // 0x12
    vu16 wincntl0, wincntl1, rxahdr0, rxahdr1, rxdhdr0, rxdhdr1;                  // 0x22
    vu16 chmap0, chmap1, chmap2, lastchmap, rxmaxbuf, rxstat0, rxstat1;           // 0x2e
    vu16 filtercntl, whitelist0l, whitelist0m, whitelist0u, crcword0, crcword1;   // 0x3c
    vu16 widen0, widen1, targetadrl, targetadrm, targetadru;                      // 0x48
    vu16 localadrl, localadrm, localadru, evtcount, rxbit, ifscnt;                // 0x52
    vu16 rfpriostat, rfpriocntl, intframe;                                        // 0x5e
    vu8  txbuf0cntl, txbuf1cntl, rxbuf0cntl, rxbuf1cntl;                          // 0x64
    vu8  frq_idx0[40], frq_idx1[40], frq_tbl0[40], frq_tbl1[40];                  // 0x68
    vu16 extphydrf0, extphydrf1, extifsdrf0, extifsdrf1, extpktdrf, wincntl2;     // 0x108
    vu16 extctl0, extctl1, extadi, undef[3];                                      // 0x114
    v32  tx_pwer, rx_gain0, tx_set, rx_set, pll_comp, mdm_set;                    // 0x120
    vu16 rssi0, rssi1, rssi2, rssi3;                                              // 0x138
    v32  anl_out;                                                                 // 0x140
};
static_assert(sizeof(BleParam) == 0x144);
static_assert(__builtin_offsetof(BleParam, intframe) == 0x62);
static_assert(__builtin_offsetof(BleParam, tx_pwer) == 0x120);
static_assert(__builtin_offsetof(BleParam, wincntl2) == 0x112);

// the exchange memory: the hardware addresses it by 16 bit offsets from mdm 0x84.
// +0: the entity table (u16 per hw id: offset | 0x8000), +0x40: the descriptor of hw 0, then buffers.
// tx / rx data are preceded by 20 bytes of the sdk's headers (kept for the layout, unused here).
alignas(4) u8 xmem[0x800];
constexpr auto hw_id     = u32(0);
constexpr auto fp_off    = u32(0x40);
constexpr auto rx_off    = u32(0x300); // 2 * (20 + 256)
constexpr auto tx_off    = u32(0x540); // 2 * (20 + 40)
constexpr auto rx_stride = u32(276);
constexpr auto tx_stride = u32(64);

auto fp() -> BleParam& {
    return *reinterpret_cast<BleParam*>(xmem + fp_off);
}

auto off(const void* const p) -> u16 {
    return u16(static_cast<const u8*>(p) - xmem);
}

auto anchor_set(const u32 idx, const u32 value) -> void {
    auto lock           = irq::Lock();
    ble(br::anchor_wr)  = value;
    ble(br::anchor_cmd) = idx << 10 | hw_id << 4 | 5;
}

auto anchor_get(const u32 idx) -> u32 {
    auto lock           = irq::Lock();
    ble(br::anchor_cmd) = idx << 10 | hw_id << 4 | 2;
    return ble(br::anchor_rd);
}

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

volatile u32 event_count;
volatile u32 rx_count;
volatile u32 last_tog;

// pdu: header (type, txadd, rxadd, length) + payload
struct Pdu {
    u8 type;
    u8 txadd;
    u8 len;
    u8 data[37];
};
Pdu tx_pdu[2];

auto tx_data(const u32 slot) -> u8* {
    return xmem + tx_off + slot * tx_stride + 20;
}

auto set_tx(const Pdu& pdu, const u32 slot) -> void {
    auto& f = fp();
    auto  d = tx_data(&pdu == &tx_pdu[0] ? 0 : 1);
    __builtin_memcpy(d, pdu.data, pdu.len);
    const auto ahdr = u16(pdu.type | pdu.txadd << 4);
    if(slot == 0) {
        f.txptr0  = off(d);
        f.txahdr0 = ahdr;
        f.txdhdr0 = u16(pdu.len << 8 | (f.txdhdr0 & 4));
    } else {
        f.txptr1  = off(d);
        f.txahdr1 = ahdr;
        f.txdhdr1 = u16(pdu.len << 8 | (f.txdhdr1 & 4));
    }
}

[[gnu::interrupt]] auto event_isr() -> void {
    const auto pnd = ble(br::irq_en) & ble(br::irq_pnd);
    if(pnd & 1u << hw_id) {
        ble(br::irq_clr) = ble(br::irq_clr) | 1u << hw_id;
        event_count      = event_count + 1;
        // advertising: refill both tx slots, the current one from TXTOG
        const auto tog = u32(fp().txtog & 1);
        last_tog       = tog;
        set_tx(tx_pdu[0], tog);
        set_tx(tx_pdu[1], tog ^ 1);
        fp().rfpriocntl = 26;
        fp().rfpriostat = 26;
    }
}

[[gnu::interrupt]] auto rx_isr() -> void {
    const auto pnd = ble(br::irq_en) & ble(br::irq_pnd);
    if(pnd & 0x100u << hw_id) {
        ble(br::irq_clr) = ble(br::irq_clr) | 0x100u << hw_id;
        rx_count         = rx_count + 1;
    }
}

constexpr u8 address[6] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xc0}; // static random (top bits 11), lsb first

auto le_init() -> void {
    // le_hw_init
    mdm(0x80)     = mdm(0x80) | 1;
    ble(br::con0) = 1;
    ble(0x34)     = 0xb01;
    __builtin_memset(xmem, 0, sizeof(xmem));
    mdm(hw::bt::mdm_reg::ble_base) = u32(reinterpret_cast<usize>(xmem));
    mdm(hw::bt::mdm_reg::ble_end)  = u32(reinterpret_cast<usize>(xmem + sizeof(xmem)));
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

    // le_hw_open: ble_hw_alloc (clear the anchors), the entity, ble_hw_inst_set, __set_hw_frame_init_4_2
    for(auto i = 0u; i < 17; i += 1) {
        anchor_set(i, 0);
    }
    reinterpret_cast<u16*>(xmem)[hw_id] = u16(fp_off | 0x8000);
    auto& f                             = fp();
    f.anchor                            = 0;
    f.bitoff                            = 0;
    f.advidx                            = 0xd388;
    f.widen0                            = 0;
    f.widen1                            = 0x51e7;
    f.bdaddr0                           = 0xbed6;
    f.bdaddr1                           = 0x8e89;
    f.crcword0                          = 0x5555;
    f.crcword1                          = 0x55;
    f.optcntl                           = 40;
    f.txptr0                            = 1;
    f.txptr1                            = 1;
    f.optcntl                           = f.optcntl | 0x200;
    f.intframe                          = f.intframe | 2;
    f.intframe                          = f.intframe | 4;
    f.rxbuf0cntl                        = f.rxbuf0cntl & ~1;
    f.rxbuf1cntl                        = f.rxbuf1cntl & ~1;
    f.tx_pwer                           = bt_rf::tx_power(6);
    f.tx_set                            = bt_rf::tx_set(6);
    f.pll_comp                          = 0; // no crystal offset
    f.rfpriocntl                        = 0x101;
    f.rfpriostat                        = 1;
    f.txtog                             = 0;
    f.rxtog                             = 0;
    f.txahdr0                           = 0;
    f.txdhdr0                           = 1;
    f.txahdr1                           = 0;
    f.txdhdr1                           = 1;
    f.rxmaxbuf                          = 255;
    f.ifscnt                            = 0x8295;
    f.filtercntl                        = 0;
    f.targetadrl                        = 0;
    f.targetadrm                        = 0;
    f.targetadru                        = 0;
    // __set_channel_map, all channels
    for(auto i = 0u; i < 37; i += 1) {
        const auto mhz = u8(2 * (i + 1) + (i >= 11 ? 2 : 0));
        f.frq_idx0[i]  = u8(i);
        f.frq_tbl0[i]  = mhz;
        f.frq_idx1[i]  = u8(i);
        f.frq_tbl1[i]  = mhz;
    }
    constexpr u8 adv_mhz[3] = {0, 24, 78};
    for(auto i = 0u; i < 3; i += 1) {
        f.frq_idx0[37 + i] = u8(37 + i);
        f.frq_tbl0[37 + i] = adv_mhz[i];
        f.frq_idx1[37 + i] = u8(37 + i);
        f.frq_tbl1[37 + i] = adv_mhz[i];
    }
    f.chmap0 = 0xffff;
    f.chmap1 = 0xffff;
    f.chmap2 = u16(37 << 5 | 0x1f);
    // le_hw_standby: ble_hw_disable
    anchor_set(14, 0);
    for(auto i = 0; i < 100000 && (ble(br::status) & 2); i += 1) {
    }
    set_hw_irq(false);
}

auto adv_start(const u32 interval_slots) -> void {
    auto& f = fp();
    // pdus: ADV_NONCONN_IND (2) and SCAN_RSP (4): AdvA + data
    constexpr u8 adv_data[] = {2, 0x01, 0x06, 8, 0x09, 'r', 'e', '-', 'p', 'i', 'c', 'o'};
    tx_pdu[0]               = {.type = 2, .txadd = 1, .len = 6 + sizeof(adv_data), .data = {}};
    __builtin_memcpy(tx_pdu[0].data, address, 6);
    __builtin_memcpy(tx_pdu[0].data + 6, adv_data, sizeof(adv_data));
    tx_pdu[1] = {.type = 4, .txadd = 1, .len = 6, .data = {}};
    __builtin_memcpy(tx_pdu[1].data, address, 6);

    // le_hw_advertising
    f.rfpriocntl = 26;
    f.rfpriostat = 26;
    f.crcword0   = 0x5555;
    f.crcword1   = 0x55;
    f.bdaddr0    = 0xbed6;
    f.bdaddr1    = 0x8e89;
    f.wincntl0   = 50;
    f.wincntl1   = 0;
    f.wincntl2   = 50;
    anchor_set(1, interval_slots & 0xffff);
    anchor_set(15, 1u << 15 | interval_slots >> 16);
    f.filtercntl = f.filtercntl & ~0x18;
    f.advidx     = u16(3 << 14 | 1 * 625); // 3 packets, pdu interval 1 * 625 us (non-connectable)
    // __set_adv_channel_index(7): first 37, hop 1, max 39, min 37
    anchor_set(6, 0x4000 | 1 << 8 | 1 << 7 | 37);
    for(auto i = 0u; i < 2; i += 1) {
        const auto data                = xmem + rx_off + i * rx_stride + 20;
        (i == 0 ? f.rxptr0 : f.rxptr1) = off(data);
    }
    set_tx(tx_pdu[0], 0);
    set_tx(tx_pdu[1], 1);
    f.optcntl = f.optcntl & ~0x10;
    anchor_set(2, 2 << 12); // state 2: advertising
    // ble_hw_enable(hw, 1)
    set_hw_irq(true);
    anchor_set(7, 0);
    anchor_set(0, 0);
    anchor_set(14, 0);
    anchor_set(0, 0);
    anchor_set(14, 0x8000);
    f.format = f.format | 4;
}

auto dump_regs() -> void {
    print<"ble:">();
    for(auto o = 0u; o <= 0x54; o += 4) {
        print<" {08x}">(u32(ble(o)));
    }
    print<"\nana8 {08x} ana11 {08x} ana12 {08x} ana13 {08x} ana30 {08x}\n">(
        u32(ANA_REGS.wla_con8), u32(ANA_REGS.wla_con11), u32(ANA_REGS.wla_con12), u32(ANA_REGS.wla_con13),
        u32(ANA_REGS.wla_con30));
}
} // namespace

auto app_main() -> void {
    const auto t0 = time::now();
    bt_rf::init();
    const auto t1 = time::now();
    print<"rf init {} us, bank(2402) {} bank(2480) {}\n">(u32(t1 - t0), bt_rf::pll_bank(u8(2402 + 24)),
                                                          bt_rf::pll_bank(u8(2480 + 24)));
    le_init();
    irq::install(39, 2, event_isr);
    irq::install(38, 2, rx_isr);
    dump_regs();
    adv_start(160); // 100 ms
    const auto start = time::now();
    auto       last  = start;
    while(time::now() - start < 3'500'000) {
        wdt::clear();
        if(time::now() - last > 500'000) {
            last = time::now();
            print<"t {} events {} rx {} tog {} anchor0 {08x}\n">(u32((last - start) / 1000), u32(event_count),
                                                                 u32(rx_count), u32(last_tog), anchor_get(0));
        }
    }
    // stop
    anchor_set(14, 0);
    for(auto i = 0; i < 100000 && (ble(br::status) & 2); i += 1) {
    }
    set_hw_irq(false);
    irq::uninstall(38);
    irq::uninstall(39);
    dump_regs();
    print<"done: events {} rx {}\n">(u32(event_count), u32(rx_count));
}
