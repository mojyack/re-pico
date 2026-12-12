// ble bring-up in the ram run (make send): radio init, connectable advertising, the peripheral side of a
// connection with the ll control procedures and a small gatt server (gap, battery). the run takes the
// rom's usb over (no 5 s limit) and ends in the download mode again after run_ms, the log stays in ram.
#include <app.hpp>
#include <hal/rng.hpp>
#include <noxx/array.hpp>

#include <freex/store.hpp>

#include "../../src/ble/host.hpp"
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
#ifndef BLE_TEST_SECURE
#define BLE_TEST_SECURE 0 // the battery level needs an encrypted link
#endif
#ifndef BLE_TEST_VBG_TRIM
#define BLE_TEST_VBG_TRIM -1 // the ram run has no band gap trim (the Free3's: 5), the trims are not stored
#endif

constexpr auto address = noxx::Array<u8, 6>{{0x01, 0x23, 0x45, 0x67, 0x89, 0xc0}}; // static random (top bits 11), lsb first

auto now_ms() -> u32 {
    return u32(time::now() / 1000);
}

// the gatt database: gap (name, appearance), gatt, battery (level with notifications)
namespace gatt {
auto gap_service  = noxx::to_array<u8>({0x00, 0x18});
auto name_decl    = noxx::to_array<u8>({0x02, 0x03, 0x00, 0x00, 0x2a});
auto name         = noxx::to_array<u8>({'r', 'e', '-', 'p', 'i', 'c', 'o'});
auto appear_decl  = noxx::to_array<u8>({0x02, 0x05, 0x00, 0x01, 0x2a});
auto appear       = noxx::to_array<u8>({0xc1, 0x03}); // keyboard
auto gatt_service = noxx::to_array<u8>({0x01, 0x18});
auto bas_service  = noxx::to_array<u8>({0x0f, 0x18});
auto level_decl   = noxx::to_array<u8>({0x12, 0x09, 0x00, 0x19, 0x2a});
auto level        = noxx::to_array<u8>({77});
auto level_cccd   = noxx::to_array<u8>({0, 0});

constexpr auto level_handle = u16(9);
constexpr auto cccd_handle  = u16(10);

using A = ble::host::Attr;

constexpr auto secure = u8(BLE_TEST_SECURE ? A::Secure : 0);

const auto attrs = noxx::to_array<A>({
    {0x2800, gap_service.data, 2, 0},                    // 1
    {0x2803, name_decl.data, 5, 0},                      // 2
    {0x2a00, name.data, 7, 0},                           // 3
    {0x2803, appear_decl.data, 5, 0},                    // 4
    {0x2a01, appear.data, 2, 0},                         // 5
    {0x2800, gatt_service.data, 2, 0},                   // 6
    {0x2800, bas_service.data, 2, 0},                    // 7
    {0x2803, level_decl.data, 5, 0},                     // 8
    {0x2a19, level.data, 1, secure},                     // 9
    {0x2902, level_cccd.data, 2, u8(A::Write | secure)}, // 10
});

constexpr auto slot = u8(0); // the bond's slot in the ble store

auto get_ltk(const u64 rand, const u16 ediv, u8 (&ltk)[16]) -> bool {
    const auto b = kb::ble_store::bond(slot);
    if(rand != 0 || ediv != 0 || b == nullptr) {
        return false;
    }
    __builtin_memcpy(ltk, b->ltk, 16);
    return true;
}

auto on_bond(const ble::host::Bond& bond) -> void {
    print<"bond: {02x}:{02x}:{02x}:{02x}:{02x}:{02x}/{} irk {02x}{02x}.. stored {}\n">(
        bond.addr[5], bond.addr[4], bond.addr[3], bond.addr[2], bond.addr[1], bond.addr[0], bond.addr_type, bond.irk[0],
        bond.irk[1], kb::ble_store::save_bond(slot, bond));
}

auto on_write(const u16 handle) -> void {
    if(handle == cccd_handle) {
        print<"  cccd {}\n">(level_cccd[0]);
    }
}
} // namespace gatt

constexpr auto adv_data  = noxx::to_array<u8>({2, 0x01, 0x06, 3, 0x03, 0x0f, 0x18, 3, 0x19, 0xc1, 0x03});
constexpr auto scan_data = noxx::to_array<u8>({8, 0x09, 'r', 'e', '-', 'p', 'i', 'c', 'o'});

auto start_adv() -> void {
    ble::adv_start(160, adv_data.data, adv_data.size(), scan_data.data, scan_data.size()); // 100 ms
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
        static auto buf = noxx::Array<u8, freex::store_max_data>();
        kb::ble_store::init(buf.data);
    }
    print<"bond in slot {}: {}\n">(gatt::slot, kb::ble_store::bond(gatt::slot) != nullptr);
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
    const auto t1 = time::now();
    rng::init();
    print<"rng init {} us\n">(u32(time::now() - t1));
    ble::init(address.data, true);
    ble::host::init({
        .attrs    = gatt::attrs,
        .on_write = gatt::on_write,
        .get_ltk  = gatt::get_ltk,
        .on_bond  = gatt::on_bond,
    });
    start_adv();
    const auto start           = time::now();
    auto       last_stats      = start;
    auto       prev            = ble::State::advertising;
    auto       connected_at    = u64(0);
    auto       param_requested = false;
    auto       last_notify     = u64(0);
    auto       terminated      = false;
    while(time::now() - start < u64(run_ms) * 1000) {
        const auto now = time::now();
        startup::service(now);
        const auto st = ble::state();
        if(st != prev) {
            if(st == ble::State::connected) {
                connected_at        = now;
                param_requested     = false;
                gatt::level_cccd[0] = 0;
                const auto p        = ble::conn_params();
                auto       peer     = noxx::Array<u8, 6>::uninit();
                const auto pt       = ble::peer(peer.data);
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
        ble::host::poll();
        if(st == ble::State::connected && !terminated && now - start > u64(terminate_ms) * 1000) {
            terminated = true;
            ble::host::terminate(0x13); // remote user terminated
        }
        if(st == ble::State::connected) {
            if(!param_requested && now - connected_at > 5'000'000) {
                // 7.5-15 ms, the latency, timeout 2 s
                param_requested = true;
                ble::host::request_conn_params(6, 12, BLE_TEST_LATENCY, 200);
                print<"{} sig: param request\n">(now_ms());
            }
            if(gatt::level_cccd[0] & 1 && now - last_notify > 1'000'000) {
                last_notify    = now;
                gatt::level[0] = u8(gatt::level[0] == 0 ? 100 : gatt::level[0] - 1);
                ble::host::notify(gatt::level_handle);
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
    auto       tr = (const ble::Trace*)(nullptr);
    const auto n  = ble::trace_get(tr);
    print<"trace {} entries at {08x}\n">(n, u32(usize(tr)));
}
} // namespace

namespace freex::platform {
// only the ble store's sectors
auto flash_allowed(const u32 addr, const usize size) -> bool {
    constexpr auto sectors = noxx::to_array<u32>({CONFIG_KB_BLE_SECTOR_A, CONFIG_KB_BLE_SECTOR_B});
    for(const auto s : sectors.data) {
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
