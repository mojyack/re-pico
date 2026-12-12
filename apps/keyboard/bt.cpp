// ble (hanlinyue-freex DESIGN.md §5, §7, §8.1, platform/jl/ble.c): hid over gatt with the usb report map,
// battery, device information and the configuration protocol on the vendor service, on src/ble and the
// ac636n link layer. the radio comes up the first time the output moves to ble.
// - slots: free3 a / b / c by the slide switch. the address of a slot: the sdk's lib_make_ble_address() of
//   the bt address in btif, its top byte xor (slot + 1) << 4 (public), the name CONFIG_USB_PRODUCT-A..C;
//   one bond per slot (ble store). a pairing is accepted while the slot has no bond or in the pairing mode
//   (power + k1, Command::Ble pair).
// - after connecting the security request; a link not encrypted after 30 s is ended. a reconnection with
//   the bond gets its notifications on again (the host does not write the cccds again).
// - advertising: 30 ms for 30 s after the start / a disconnection, then 152.5 ms.
#include <coop/ext-event.hpp>
#include <coop/promise.hpp>
#include <coop/timer.hpp>
#include <hal/rng.hpp>
#include <hal/usb.hpp>
#include <noxx/array.hpp>

#include "../../src/ble/host.hpp"
#include "../../src/soc/ac636n/hal/ble.hpp"
#include "../../src/soc/ac636n/hal/flash.hpp"
#include "../../src/soc/ac636n/hal/time.hpp"
#include "../../src/soc/ac636n/print.hpp"
#include "../../src/soc/ac636n/startup.hpp"
#include "ble-store.hpp"
#include "keyboard.hpp"

namespace kb::bt {
namespace {
using ble::host::Attr;

constexpr auto adv_fast_slots    = u32(48);  // 30 ms
constexpr auto adv_slow_slots    = u32(244); // 152.5 ms
constexpr auto adv_fast_ms       = u32(30'000);
constexpr auto unencrypted_ms    = u32(30'000);
constexpr auto battery_notify_ms = u32(60'000);

// ---- the gatt table ----

namespace h {
enum : u16 {
    GapService = 1,
    NameDecl,
    Name,
    AppearanceDecl,
    Appearance,
    PpcpDecl,
    Ppcp,
    GattService,
    ChangedDecl,
    Changed,
    ChangedCcc,
    DisService,
    ManufacturerDecl,
    Manufacturer,
    ModelDecl,
    Model,
    FirmwareDecl,
    Firmware,
    PnpDecl,
    Pnp,
    BasService,
    LevelDecl,
    Level,
    LevelCcc,
    HidService,
    InfoDecl,
    Info,
    MapDecl,
    Map,
    ControlDecl,
    Control,
    Input1Decl, // + 4 * (report id - 1): decl, value, cccd, report reference
    Output1Decl = Input1Decl + 4 * 5,
    Output1,
    Output1Ref,
    Feature5Decl,
    Feature5,
    Feature5Ref,
    FxService,
    FxRxDecl,
    FxRx,
    FxTxDecl,
    FxTx,
    FxTxCcc,
    Count,
};
constexpr auto input(const u8 id) -> u16 {
    return u16(Input1Decl + 4 * (id - 1) + 1);
}
} // namespace h

struct Prop {
    enum : u8 {
        Read     = 0x02,
        WriteCmd = 0x04,
        Write    = 0x08,
        Notify   = 0x10,
        Indicate = 0x20,
    };
};

constexpr auto decl(const u8 props, const u16 handle, const u16 uuid) -> noxx::Array<u8, 5> {
    return {{props, u8(handle), u8(handle >> 8), u8(uuid), u8(uuid >> 8)}};
}

constexpr auto uuid16(const u16 uuid) -> noxx::Array<u8, 2> {
    return {{u8(uuid), u8(uuid >> 8)}};
}

// f7ee000n-6b2e-4c1a-9d5e-1f0a3c7b2d40, lsb first
constexpr auto vendor_uuid(const u8 n) -> noxx::Array<u8, 16> {
    return {{0x40, 0x2d, 0x7b, 0x3c, 0x0a, 0x1f, 0x5e, 0x9d, 0x1a, 0x4c, 0x2e, 0x6b, n, 0x00, 0xee, 0xf7}};
}

constexpr auto decl128(const u8 props, const u16 handle, const u8 n) -> noxx::Array<u8, 19> {
    auto       d = noxx::Array<u8, 19>();
    const auto u = vendor_uuid(n);
    d[0]         = props;
    d[1]         = u8(handle);
    d[2]         = u8(handle >> 8);
    for(auto i = 0; i < 16; i += 1) {
        d[3 + i] = u[i];
    }
    return d;
}

constexpr auto fx_service_uuid = vendor_uuid(1);
constexpr auto fx_rx_uuid      = vendor_uuid(2);
constexpr auto fx_tx_uuid      = vendor_uuid(3);
constexpr auto manufacturer    = noxx::to_array(CONFIG_USB_MANUFACTURER);
constexpr auto model           = noxx::to_array(CONFIG_USB_PRODUCT);
constexpr auto firmware        = noxx::to_array("re-pico");

// read-only values (the table takes u8*)
struct Values {
    noxx::Array<u8, 2>                 gap         = uuid16(0x1800);
    noxx::Array<u8, 5>                 name_d      = decl(Prop::Read, h::Name, 0x2a00);
    noxx::Array<u8, 5>                 appear_d    = decl(Prop::Read, h::Appearance, 0x2a01);
    noxx::Array<u8, 2>                 appear      = uuid16(0x03c1); // keyboard
    noxx::Array<u8, 5>                 ppcp_d      = decl(Prop::Read, h::Ppcp, 0x2a04);
    noxx::Array<u8, 8>                 ppcp        = {{6, 0, 12, 0, 30, 0, 0x58, 0x02}}; // 7.5-15 ms, latency 30, 6 s
    noxx::Array<u8, 2>                 gatt        = uuid16(0x1801);
    noxx::Array<u8, 5>                 changed_d   = decl(Prop::Indicate, h::Changed, 0x2a05);
    noxx::Array<u8, 4>                 changed     = {{1, 0, 0xff, 0xff}};
    noxx::Array<u8, 2>                 dis         = uuid16(0x180a);
    noxx::Array<u8, 5>                 manuf_d     = decl(Prop::Read, h::Manufacturer, 0x2a29);
    noxx::Array<u8, 5>                 model_d     = decl(Prop::Read, h::Model, 0x2a24);
    noxx::Array<u8, 5>                 fw_d        = decl(Prop::Read, h::Firmware, 0x2a26);
    noxx::Array<u8, 5>                 pnp_d       = decl(Prop::Read, h::Pnp, 0x2a50);
    noxx::Array<u8, 7>                 pnp         = {{2, u8(CONFIG_USB_VID), u8(CONFIG_USB_VID >> 8), u8(CONFIG_USB_PID), u8(CONFIG_USB_PID >> 8),
                                                       u8(fw_version), u8(fw_version >> 8)}}; // usb ids
    noxx::Array<u8, 2>                 bas         = uuid16(0x180f);
    noxx::Array<u8, 5>                 level_d     = decl(Prop::Read | Prop::Notify, h::Level, 0x2a19);
    noxx::Array<u8, 2>                 hid         = uuid16(0x1812);
    noxx::Array<u8, 5>                 info_d      = decl(Prop::Read, h::Info, 0x2a4a);
    noxx::Array<u8, 4>                 info        = {{0x11, 0x01, 0x00, 0x02}}; // hid 1.11, normally connectable
    noxx::Array<u8, 5>                 map_d       = decl(Prop::Read, h::Map, 0x2a4b);
    noxx::Array<u8, 5>                 control_d   = decl(Prop::WriteCmd, h::Control, 0x2a4c);
    noxx::Array<noxx::Array<u8, 5>, 5> input_d     = {{
        decl(Prop::Read | Prop::Notify, h::input(1), 0x2a4d),
        decl(Prop::Read | Prop::Notify, h::input(2), 0x2a4d),
        decl(Prop::Read | Prop::Notify, h::input(3), 0x2a4d),
        decl(Prop::Read | Prop::Notify, h::input(4), 0x2a4d),
        decl(Prop::Read | Prop::Notify, h::input(5), 0x2a4d),
    }};
    noxx::Array<noxx::Array<u8, 2>, 5> input_ref   = {{{{1, 1}}, {{2, 1}}, {{3, 1}}, {{4, 1}}, {{5, 1}}}};
    noxx::Array<u8, 5>                 output_d    = decl(Prop::Read | Prop::Write | Prop::WriteCmd, h::Output1, 0x2a4d);
    noxx::Array<u8, 2>                 output_ref  = {{1, 2}};
    noxx::Array<u8, 5>                 feature_d   = decl(Prop::Read | Prop::Write, h::Feature5, 0x2a4d);
    noxx::Array<u8, 2>                 feature_ref = {{5, 3}};
    noxx::Array<u8, 16>                fx          = fx_service_uuid;
    noxx::Array<u8, 19>                fx_rx_d     = decl128(Prop::Write | Prop::WriteCmd, h::FxRx, 2);
    noxx::Array<u8, 19>                fx_tx_d     = decl128(Prop::Notify, h::FxTx, 3);
    noxx::Array<u8, 8>                 zeros       = {};
};
auto values = Values();

// writable / changing values
auto name        = noxx::Array<u8, 20>();
auto level       = noxx::Array<u8, 1>();
auto changed_ccc = noxx::Array<u8, 2>();
auto level_ccc   = noxx::Array<u8, 2>();
auto input_ccc   = noxx::Array<noxx::Array<u8, 2>, 5>();
auto control     = noxx::Array<u8, 1>();
auto output      = noxx::Array<u8, 1>();
auto feature     = noxx::Array<u8, 1>{{1}}; // contact count maximum
auto fx_tx_ccc   = noxx::Array<u8, 2>();

constexpr auto report_sizes = noxx::to_array<u8>({0, freex::hid_keyboard_size, freex::hid_consumer_size,
                                                  freex::hid_mouse_size, freex::hid_absolute_size, freex::hid_touch_size});

constexpr auto secure = u8(Attr::Secure);
constexpr auto ccc    = u8(Attr::Write | Attr::Secure);

auto make_attrs() -> noxx::Array<Attr, h::Count - 1> {
    auto& v   = values;
    auto  map = usb::hid::report_descriptor();
    auto  a   = noxx::Array<Attr, h::Count - 1>();
    auto  set = [&a](const u16 handle, const Attr attr) { a[handle - 1] = attr; };
    set(h::GapService, {0x2800, v.gap.data, 2, 0});
    set(h::NameDecl, {0x2803, v.name_d.data, 5, 0});
    set(h::Name, {0x2a00, name.data, 0, 0});
    set(h::AppearanceDecl, {0x2803, v.appear_d.data, 5, 0});
    set(h::Appearance, {0x2a01, v.appear.data, 2, 0});
    set(h::PpcpDecl, {0x2803, v.ppcp_d.data, 5, 0});
    set(h::Ppcp, {0x2a04, v.ppcp.data, 8, 0});
    set(h::GattService, {0x2800, v.gatt.data, 2, 0});
    set(h::ChangedDecl, {0x2803, v.changed_d.data, 5, 0});
    set(h::Changed, {0x2a05, v.changed.data, 4, 0});
    set(h::ChangedCcc, {0x2902, changed_ccc.data, 2, Attr::Write});
    set(h::DisService, {0x2800, v.dis.data, 2, 0});
    set(h::ManufacturerDecl, {0x2803, v.manuf_d.data, 5, 0});
    set(h::Manufacturer, {0x2a29, (u8*)manufacturer.data, u16(manufacturer.size() - 1), 0});
    set(h::ModelDecl, {0x2803, v.model_d.data, 5, 0});
    set(h::Model, {0x2a24, (u8*)model.data, u16(model.size() - 1), 0});
    set(h::FirmwareDecl, {0x2803, v.fw_d.data, 5, 0});
    set(h::Firmware, {0x2a26, (u8*)firmware.data, u16(firmware.size() - 1), 0});
    set(h::PnpDecl, {0x2803, v.pnp_d.data, 5, 0});
    set(h::Pnp, {0x2a50, v.pnp.data, 7, secure}); // read on a plain link: the host pairs
    set(h::BasService, {0x2800, v.bas.data, 2, 0});
    set(h::LevelDecl, {0x2803, v.level_d.data, 5, 0});
    set(h::Level, {0x2a19, level.data, 1, 0});
    set(h::LevelCcc, {0x2902, level_ccc.data, 2, Attr::Write});
    set(h::HidService, {0x2800, v.hid.data, 2, 0});
    set(h::InfoDecl, {0x2803, v.info_d.data, 5, 0});
    set(h::Info, {0x2a4a, v.info.data, 4, secure});
    set(h::MapDecl, {0x2803, v.map_d.data, 5, 0});
    set(h::Map, {0x2a4b, (u8*)map.data, u16(map.size()), secure});
    set(h::ControlDecl, {0x2803, v.control_d.data, 5, 0});
    set(h::Control, {0x2a4c, control.data, 1, ccc});
    for(auto id = u8(1); id <= 5; id += 1) {
        const auto d = u16(h::Input1Decl + 4 * (id - 1));
        set(d, {0x2803, v.input_d[id - 1].data, 5, 0});
        set(d + 1, {0x2a4d, v.zeros.data, report_sizes[id], secure});
        set(d + 2, {0x2902, input_ccc[id - 1].data, 2, ccc});
        set(d + 3, {0x2908, v.input_ref[id - 1].data, 2, secure});
    }
    set(h::Output1Decl, {0x2803, v.output_d.data, 5, 0});
    set(h::Output1, {0x2a4d, output.data, 1, ccc});
    set(h::Output1Ref, {0x2908, v.output_ref.data, 2, secure});
    set(h::Feature5Decl, {0x2803, v.feature_d.data, 5, 0});
    set(h::Feature5, {0x2a4d, feature.data, 1, ccc});
    set(h::Feature5Ref, {0x2908, v.feature_ref.data, 2, secure});
    set(h::FxService, {0x2800, v.fx.data, 16, 0});
    set(h::FxRxDecl, {0x2803, v.fx_rx_d.data, 19, 0});
    set(h::FxRx, {0, nullptr, ble::host::max_mtu - 3, Attr::Stream | Attr::Secure, fx_rx_uuid.data});
    set(h::FxTxDecl, {0x2803, v.fx_tx_d.data, 19, 0});
    set(h::FxTx, {0, nullptr, 0, 0, fx_tx_uuid.data});
    set(h::FxTxCcc, {0x2902, fx_tx_ccc.data, 2, ccc});
    return a;
}

auto attrs = noxx::Array<Attr, h::Count - 1>();

// ---- state ----

auto running          = false; // the radio is up
auto enabled          = false; // advertising / a connection wanted
auto slot             = u8(0);
auto pairing          = false;
auto base_addr        = noxx::Array<u8, 6>(); // lib_make_ble_address() of the bt address
auto addr             = noxx::Array<u8, 6>(); // the current slot's (lsb first)
auto adv_fast         = true;
auto adv_since        = u32(0);
auto seen             = ble::State::idle; // the link's state the task has handled
auto conn_at          = u32(0);
auto params_requested = false;
auto shot             = u8(freex::LightsShot::None);
auto battery_at       = u32(0);
auto battery_sent     = u8(0xff);
auto tx_dropped       = u32(0);
auto rx_dropped       = u32(0);
auto peer_type        = u8(0);
auto peer_addr        = noxx::Array<u8, 6>();

// the protocol's responses for the vendor service, sent by the task as notifications
constexpr auto tx_size = usize(1024);
auto           tx_ring = noxx::Array<u8, tx_size>();
auto           tx_head = usize(0);
auto           tx_tail = usize(0);

auto proto_ble = freex::Proto();

auto ccc_on(const noxx::Array<u8, 2>& c) -> bool {
    return c[0] & 1;
}

// the sdk's cal_crc16_private / CRC16: crc-16/ccitt (0x1021), msb first
auto crc16(const u8* const data, const usize len, u16 crc) -> u16 {
    for(auto i = usize(0); i < len; i += 1) {
        crc = u16(crc ^ data[i] << 8);
        for(auto b = 0; b < 8; b += 1) {
            crc = crc & 0x8000 ? u16(crc << 1 ^ 0x1021) : u16(crc << 1);
        }
    }
    return crc;
}

// btif item 0 (the bt address): u32 header (bits 20+: length, bits 0-7: crc16 of the data's low byte), data
auto make_base_address() -> void {
    auto item = noxx::Array<u8, 10>();
    flash::read(CONFIG_KB_BTIF, item.data, item.size());
    const auto head = u32(item[0] | item[1] << 8 | item[2] << 16 | item[3] << 24);
    auto       edr  = noxx::Array<u8, 6>();
    if(head != 0xffff'ffff && head >> 20 == 6 && (crc16(item.data + 4, 6, 0) & 0xff) == (head & 0xff)) {
        __builtin_memcpy(edr.data, item.data + 4, 6);
    } else {
        // none: from the flash's unique id
        auto uid = noxx::Array<u8, flash::uid_size>();
        flash::read_uid(uid.data);
        for(auto i = usize(0); i < uid.size(); i += 1) {
            edr[i % 6] ^= uid[i];
        }
        print<"bt: no btif address\n">();
    }
    // lib_make_ble_address
    const auto crc = crc16(edr.data, 6, 0);
    base_addr[0]   = u8(crc);
    base_addr[1]   = u8(crc >> 8);
    const auto le  = noxx::to_array<u8>({u8(crc), u8(crc >> 8)});
    base_addr[2]   = u8(crc16(le.data, 2, crc) + edr[2]);
    base_addr[3]   = edr[3];
    base_addr[4]   = edr[4];
    base_addr[5]   = edr[5];
}

auto slot_apply() -> void {
    addr = base_addr;
    addr[5] ^= u8((slot + 1) << 4);
    ble::set_address(addr.data, false);
    auto n = usize(0);
    for(auto c : model.data) {
        if(c == '\0' || n + 2 >= name.size()) {
            break;
        }
        name[n] = u8(c);
        n += 1;
    }
    if(ble_store::slots > 1) {
        name[n]     = '-';
        name[n + 1] = u8('A' + slot);
        n += 2;
    }
    attrs[h::Name - 1].len = u16(n);
}

auto adv_start(const u32 now) -> void {
    auto       adv    = noxx::Array<u8, 31>();
    auto       n      = usize(0);
    const auto append = [&adv, &n](const u8 type, const u8* const data, const usize len) {
        if(n + 2 + len > adv.size()) {
            return;
        }
        adv[n]     = u8(len + 1);
        adv[n + 1] = type;
        __builtin_memcpy(adv.data + n + 2, data, len);
        n += 2 + len;
    };
    const auto flags = u8(0x06); // le general discoverable, no br/edr
    append(0x01, &flags, 1);
    append(0x03, values.hid.data, 2);
    append(0x19, values.appear.data, 2);
    append(0x09, name.data, attrs[h::Name - 1].len);
    if(adv_since == 0 || now - adv_since > adv_fast_ms) {
        adv_fast = false;
    }
    ble::adv_start(adv_fast ? adv_fast_slots : adv_slow_slots, adv.data, n, nullptr, 0);
}

auto adv_fast_again(const u32 now) -> void {
    adv_fast  = true;
    adv_since = now != 0 ? now : 1;
}

// the link to what is wanted: advertising with the slot's address, or nothing
auto apply(const u32 now) -> void {
    if(!running) {
        return;
    }
    switch(ble::state()) {
    case ble::State::idle:
        if(enabled) {
            adv_start(now);
        }
        break;
    case ble::State::advertising:
        ble::stop();
        if(enabled) {
            adv_start(now);
        }
        break;
    case ble::State::connected:
        if(!enabled) {
            ble::host::terminate(0x13); // remote user terminated; then idle
        }
        break;
    }
}

// ---- host callbacks ----

auto get_ltk(const u64 rand, const u16 ediv, u8 (&ltk)[16]) -> bool {
    const auto b = ble_store::bond(slot);
    if(rand != 0 || ediv != 0 || b == nullptr) {
        return false;
    }
    __builtin_memcpy(ltk, b->ltk, 16);
    return true;
}

auto on_bond(const ble::host::Bond& bond) -> void {
    print<"bt: bonded in slot {}: {}\n">(slot, ble_store::save_bond(slot, bond));
    pairing = false;
}

auto allow_pairing() -> bool {
    return pairing || ble_store::bond(slot) == nullptr;
}

auto on_encrypted(const bool paired) -> void {
    print<"bt: encrypted at {} ms{}\n">(now_ms(), paired ? ", paired" : "");
    if(!paired) {
        // the bond's host: its notifications on again
        level_ccc[0] = 1;
        for(auto& c : input_ccc.data) {
            c[0] = 1;
        }
    } else {
        pairing = false;
    }
    shot = paired ? freex::LightsShot::Paired : freex::LightsShot::Connected;
    if(!params_requested && ble::conn_params().latency == 0) {
        params_requested = true;
        ble::host::request_conn_params(6, 12, 30, 600); // 7.5-15 ms, latency 30, 6 s
    }
    scan_wake_up();
}

auto on_data(const u16 handle, const u8* const data, const usize len) -> void {
    if(handle != h::FxRx) {
        return;
    }
    proto_from_ble(proto_ble, {data, len});
}

auto on_write(u16 /*handle*/) -> void {
}

// ---- the task ----

auto tx_used() -> usize {
    return (tx_head + tx_size - tx_tail) % tx_size;
}

auto drain_tx() -> void {
    while(tx_used() != 0 && ready() && ccc_on(fx_tx_ccc)) {
        const auto chunk = ble::host::mtu() - 3;
        const auto used  = tx_used();
        const auto n     = used < chunk ? used : chunk;
        if(!ble::host::notify_space(n)) {
            return;
        }
        auto buf = noxx::Array<u8, ble::host::max_mtu>::uninit();
        for(auto i = usize(0); i < n; i += 1) {
            buf[i] = tx_ring[(tx_tail + i) % tx_size];
        }
        if(!ble::host::notify(h::FxTx, buf.data, n)) {
            return;
        }
        tx_tail = (tx_tail + n) % tx_size;
    }
    if(!ready()) {
        tx_tail = tx_head;
    }
}

auto on_state(const ble::State st, const u32 now) -> void {
    if(st == ble::State::connected) {
        conn_at          = now;
        params_requested = false;
        changed_ccc[0]   = 0;
        level_ccc[0]     = 0;
        fx_tx_ccc[0]     = 0;
        for(auto& c : input_ccc.data) {
            c[0] = 0;
        }
        peer_type = ble::peer(peer_addr.data);
        print<"bt: connected at {} ms, peer {02x}:{02x}:{02x}:{02x}:{02x}:{02x}\n">(now, peer_addr[5], peer_addr[4], peer_addr[3],
                                                                                    peer_addr[2], peer_addr[1], peer_addr[0]);
        ble::host::security_request();
    } else if(st == ble::State::idle && seen == ble::State::connected) {
        print<"bt: disconnected at {} ms: {}\n">(now, u32(ble::lost()));
        adv_fast_again(now);
        apply(now);
    }
    scan_wake_up();
}

auto timers(const u32 now) -> void {
    const auto st = ble::state();
    if(st == ble::State::connected && !ble::host::encrypted() && now - conn_at > unencrypted_ms) {
        conn_at = now; // once a period
        print<"bt: not encrypted, ending the link\n">();
        ble::host::terminate(0x13);
    }
    if(st == ble::State::advertising && adv_fast && now - adv_since > adv_fast_ms) {
        apply(now); // slow from now on
    }
    level[0] = power::battery_pct();
    if(ready() && ccc_on(level_ccc) && level[0] != battery_sent && now - battery_at >= battery_notify_ms) {
        battery_at = now;
        if(ble::host::notify(h::Level)) {
            battery_sent = level[0];
        }
    }
}

template <class Test>
struct Event : coop::ExtEvent {
    Test test;

    constexpr Event(Test test)
        : test(test) {}

    auto available() const -> bool override {
        return test();
    }
};

auto event = Event([] {
    return running && (ble::rx_pending() || ble::state() != seen ||
                       (tx_used() != 0 && ble::host::notify_space(tx_used())));
});
} // namespace

auto init_radio() -> void {
    if(running) {
        return;
    }
    const auto t0 = time::now();
    {
        static auto buf = noxx::Array<u8, freex::store_max_data>();
        ble_store::init(buf.data);
    }
    const auto boot = startup::boot_info();
    ble_store::rf_init(boot.uboot ? int(boot.trim >> 4 & 0x3f) : -1);
    rng::init();
    make_base_address();
    attrs = make_attrs();
    ble::init(base_addr.data, false);
    slot_apply();
    ble::host::init({
        .attrs         = attrs,
        .on_write      = on_write,
        .get_ltk       = get_ltk,
        .on_bond       = on_bond,
        .on_data       = on_data,
        .allow_pairing = allow_pairing,
        .on_encrypted  = on_encrypted,
    });
    running = true;
    print<"bt: up in {} ms, address {02x}:{02x}:{02x}:{02x}:{02x}:{02x}\n">(u32((time::now() - t0) / 1000), addr[5], addr[4],
                                                                            addr[3], addr[2], addr[1], addr[0]);
}

auto task() -> coop::Async<void> {
    while(true) {
        // soon again while our pdus wait for their acknowledgement (the end of a terminate)
        const auto waiting = running && ble::state() == ble::State::connected && ble::tx_pending() != 0;
        if(running && ble::host::busy()) {
            co_await coop::yield(); // the p-256 work of a pairing, in slices
        } else {
            co_await coop::wait_for_event(event, waiting ? 100'000 : 1'000'000);
        }
        if(!running) {
            continue;
        }
        const auto now = now_ms();
        ble::host::poll();
        const auto st = ble::state();
        if(st != seen) {
            on_state(st, now);
            seen = st;
        }
        drain_tx();
        timers(now);
    }
}

auto set_enabled(const bool on) -> void {
    if(on == enabled) {
        return;
    }
    enabled = on;
    if(on) {
        init_radio();
    }
    const auto now = now_ms();
    adv_fast_again(now);
    apply(now);
}

auto set_slot(const u8 s) -> void {
    if(s == slot || s >= ble_store::slots) {
        return;
    }
    slot    = s;
    pairing = false;
    if(!running) {
        return;
    }
    slot_apply();
    const auto now = now_ms();
    adv_fast_again(now);
    if(ble::state() == ble::State::connected) {
        ble::host::terminate(0x13); // advertising with the new address once it is down
    } else {
        apply(now);
    }
}

auto pair() -> void {
    pairing = true;
    if(!running) {
        init_radio();
    }
    ble_store::forget_bond(slot);
    const auto now = now_ms();
    adv_fast_again(now);
    if(ble::state() == ble::State::connected) {
        ble::host::terminate(0x13);
    } else {
        apply(now);
    }
}

auto ready() -> bool {
    return running && ble::state() == ble::State::connected && ble::host::encrypted();
}

auto pairing_wait() -> bool {
    return running && enabled && ble::state() == ble::State::advertising &&
           (pairing || ble_store::bond(slot) == nullptr);
}

auto take_shot() -> u8 {
    const auto s = shot;
    shot         = freex::LightsShot::None;
    return s;
}

auto hid_send(const noxx::Span<const u8> report) -> bool {
    const auto id = report.size() != 0 ? report[0] : 0;
    if(id == 0 || id > 5 || report.size() != 1u + report_sizes[id]) {
        return true; // not for ble: dropped
    }
    if(!ready()) {
        return false;
    }
    if(!ccc_on(input_ccc[id - 1])) {
        return true;
    }
    if(!ble::host::notify_space(report.size() - 1)) {
        return false;
    }
    return ble::host::notify(h::input(id), report.data + 1, report.size() - 1);
}

auto proto_send(const noxx::Span<const u8> frame) -> void {
    if(!ready() || frame.size() > tx_size - 1 - tx_used()) {
        tx_dropped += 1;
        return;
    }
    for(auto i = usize(0); i < frame.size(); i += 1) {
        tx_ring[tx_head] = frame[i];
        tx_head          = (tx_head + 1) % tx_size;
    }
}

auto status(noxx::SpanWriter& out, const bool output_ble, const bool forced) -> bool {
    const auto st    = ble::state();
    const auto state = u8(!running ? (enabled ? 0 : 1) : !enabled && st == ble::State::idle ? 1
                                                     : st != ble::State::connected          ? 2
                                                     : !ble::host::encrypted()              ? 3
                                                                                            : 4);
    const auto flags = u8((ble_store::bond(slot) != nullptr ? 1 : 0) | (pairing ? 2 : 0) | (output_ble ? 4 : 0) | (forced ? 8 : 0));
    const auto conn  = st == ble::State::connected;
    const auto p     = ble::conn_params();
    auto       a     = slot_address(slot);
    const auto b     = ble_store::bond(slot);
    auto       pt    = u8(0);
    auto       pa    = noxx::Array<u8, 6>();
    if(conn) {
        pt = peer_type;
        pa = peer_addr;
    } else if(b != nullptr) {
        pt = b->addr_type;
        __builtin_memcpy(pa.data, b->addr, 6);
    }
    return out.append_obj<u8>(state) &&
           out.append_obj<u8>(slot) &&
           out.append_obj<u8>(ble_store::slots) &&
           out.append_obj<u8>(flags) &&
           out.append_span(a) &&
           out.append_obj<u8>(pt) &&
           out.append_span(pa) &&
           out.append_obj<u16>(u16(conn ? ble::host::mtu() : 0)) &&
           out.append_obj<u8>(power::battery_pct()) &&
           out.append_obj<u16>(power::slide_raw()) &&
           out.append_obj<u16>(conn ? p.interval : 0) &&
           out.append_obj<u16>(conn ? p.latency : 0) &&
           out.append_obj<u16>(conn ? p.timeout : 0);
}

auto slot_address(const u8 s) -> noxx::Array<u8, 6> {
    if(!running) {
        make_base_address();
    }
    auto a = base_addr;
    a[5] ^= u8((s + 1) << 4);
    return a;
}

auto current_slot() -> u8 {
    return slot;
}
} // namespace kb::bt
