// the freex keyboard (subprojects/freex) on the free3: usb (cdc: the configuration protocol, hid: the
// reports), the keys, the leds. the ram run takes the usb over from the rom and ends in the download
// mode again (the log stays in ram).
#include <app.hpp>
#include <coop/ext-event.hpp>
#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/timer.hpp>
#include <hal/usb.hpp>
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/boot.hpp"
#include "../../src/soc/ac636n/hal/flash.hpp"
#include "../../src/soc/ac636n/hal/power.hpp"
#include "../../src/soc/ac636n/hal/time.hpp"
#include "../../src/soc/ac636n/print.hpp"
#include "../../src/soc/ac636n/startup.hpp"
#include "keyboard.hpp"

namespace kb {
namespace {
// cdc transmit ring: the protocol's responses, sent by tx_task
constexpr auto tx_size = usize(2048);

auto tx_ring    = noxx::Array<u8, tx_size>();
auto tx_head    = usize(0); // next write
auto tx_tail    = usize(0); // next read
auto tx_dropped = u32(0);

// hid reports (id + report) queued for the interrupt endpoint, sent by hid_task
constexpr auto hid_queue_size = usize(16);

struct QueuedReport {
    u8                                       size;
    bool                                     ble; // the output when it was queued
    noxx::Array<u8, 1 + freex::hid_max_size> data;
};

auto hid_queue = noxx::Array<QueuedReport, hid_queue_size>();
auto hid_head  = usize(0);
auto hid_tail  = usize(0);

// wakes a task waiting for it when the test is true
template <class Test>
struct Event : coop::ExtEvent {
    Test test;

    constexpr Event(Test test)
        : test(test) {}

    auto available() const -> bool override {
        return test();
    }
};

auto tx_event  = Event([] { return tx_head != tx_tail; });
auto hid_event = Event([] { return hid_head != hid_tail; });

// the hid output (hanlinyue-freex main.c): usb while it is configured, else ble. a change lasts
// output_settle_ms first (at once when usb power goes); everything is released on the old output first
constexpr auto output_settle_ms = u32(2000);
constexpr auto output_boot_ms   = u32(500); // usb power is known by then

auto output_ble = false;
auto force_ble  = false; // Command::Ble output 1 (test): ble even with usb configured
auto want_last  = false;
auto want_since = u32(0);
auto from_ble   = false; // the protocol request being handled came over ble

auto output_update(const u32 now) -> void {
    if(now < output_boot_ms) {
        return;
    }
    const auto want = force_ble || !usb_configured();
    if(want != want_last) {
        want_last  = want;
        want_since = now;
    }
    if(want == output_ble || (now - want_since < output_settle_ms && !force_ble && power::usb_power())) {
        return;
    }
    engine.release_all(); // the old output's host sees everything released
    output_ble = want;
    print<"output: {} at {} ms\n">(output_ble ? "ble" : "usb", now);
}

// the host slot of the output: its profile. at boot the slide switch is read first (at most 1 s)
auto host_update(const u32 now) -> void {
    if(output_ble && !power::slide_known() && now < 1000) {
        return;
    }
    const auto h = output_ble ? u8(1 + bt::current_slot()) : host_usb;
    if(h == host) {
        return;
    }
    host = h;
    engine.set_profile(host_profiles[host]); // everything released
    lights.show_profile(engine.profile, now);
}

// the scan rate (keyboard.hpp): scan_woken is set by a key edge (interrupt) or protocol data
volatile auto scan_woken   = false;
auto          scan_event   = Event([] { return scan_woken; });
auto          scan_slow    = false;
auto          scan_idle_ms = idle_scan_ms; // Command::Power (test)
auto          scan_busy_at = u32(0);       // the last scan that needed the fast rate
auto          scan_mode_at = u32(0);       // the current rate since
auto          scan_fast_ms = u32(0);       // time in the fast rate (statistics)

auto scan_rate(const bool slow, const u32 now) -> void {
    if(slow == scan_slow) {
        return;
    }
    if(!slow) {
        scan_busy_at = now;
    } else {
        scan_fast_ms += now - scan_mode_at;
    }
    scan_mode_at = now;
    scan_slow    = slow;
}

auto scan_fast_total(const u32 now) -> u32 {
    return scan_fast_ms + (scan_slow ? 0 : now - scan_mode_at);
}

// from interrupts too
auto scan_wake() -> void {
    scan_woken = true;
    scan_event.notify();
}

// an action of the protocol, run after its response is out
auto pending_action = freex::PlatformAction::None;
auto pending_at     = u32(0);

// usb serial number: the first 8 bytes of the flash's unique id in hex (as the jieli sdk)
auto serial = noxx::Array<char, 17>();

auto make_serial() -> void {
    auto uid = noxx::Array<u8, flash::uid_size>();
    flash::read_uid(uid.data);
    constexpr auto hex = "0123456789ABCDEF";
    for(auto i = 0; i < 8; i += 1) {
        serial[i * 2]     = hex[uid[i] >> 4];
        serial[i * 2 + 1] = hex[uid[i] & 0xf];
    }
    serial[16] = '\0';
}

// the sectors of the stores
auto flash_allowed(const u32 addr, const usize size) -> bool {
    constexpr auto sectors = noxx::to_array<u32>({CONFIG_KB_CONFIG_SECTOR_A, CONFIG_KB_CONFIG_SECTOR_B, CONFIG_KB_STATE_SECTOR_A, CONFIG_KB_STATE_SECTOR_B,
                                                  CONFIG_KB_BLE_SECTOR_A, CONFIG_KB_BLE_SECTOR_B});
    for(const auto s : sectors.data) {
        if(addr >= s && size <= freex::store_sector && addr - s <= freex::store_sector - size) {
            return true;
        }
    }
    return false;
}

[[noreturn]] auto enter_download_mode() -> void {
    const auto now   = now_ms();
    const auto sleep = time::sleep_stats();
    print<"download mode at {} ms: fast scan {} ms, wake irqs {}, sleeps {} ({} ms)\n">(now, scan_fast_total(now), ::power::wake_irq_count(),
                                                                                        sleep.sleeps, u32(sleep.slept_us / 1000));
    persist::flush();
    leds::off();
    usb::deinit();
    if(startup::from_flash) {
        boot::reset_to_download_mode();
    }
    boot::enter_download_mode();
}

[[noreturn]] auto reboot() -> void {
    persist::flush();
    leds::off();
    usb::deinit();
    boot::reset();
}

auto run_pending_action(const u32 now) -> void {
    if(pending_action == freex::PlatformAction::None || i32(now - pending_at) < 0) {
        return;
    }
    switch(pending_action) {
    case freex::PlatformAction::Reboot:
        reboot();
    case freex::PlatformAction::EnterDownloadMode:
        enter_download_mode();
    case freex::PlatformAction::PowerOff:
        power::off_now();
    default:
        pending_action = freex::PlatformAction::None;
        break;
    }
}

auto tx_task() -> coop::Async<void> {
    while(true) {
        if(tx_head == tx_tail) {
            co_await coop::wait_for_event(tx_event);
            continue;
        }
        if(!usb_configured()) {
            tx_tail = tx_head;
            continue;
        }
        const auto end = tx_head > tx_tail ? tx_head : tx_size;
        const auto n   = usb::write({tx_ring.data + tx_tail, end - tx_tail});
        tx_tail        = (tx_tail + n) % tx_size;
        if(n == 0) {
            co_await coop::wait_for_event(usb::write_event, 100'000);
        }
    }
}

auto rx_task() -> coop::Async<void> {
    auto buf = noxx::Array<u8, 64>();
    while(true) {
        co_await coop::wait_for_event(usb::read_event, 1'000'000);
        while(true) {
            const auto n = usb::read(buf);
            if(n == 0) {
                break;
            }
            proto.feed({buf.data, n}, now_ms());
            scan_wake(); // led requests, actions: the scan runs them
        }
    }
}

auto hid_task() -> coop::Async<void> {
    while(true) {
        if(hid_head == hid_tail) {
            co_await coop::wait_for_event(hid_event);
            continue;
        }
        const auto& r = hid_queue[hid_tail];
        if(r.ble ? !bt::ready() : !usb_configured()) {
            hid_tail = (hid_tail + 1) % hid_queue_size; // that host is gone
            continue;
        }
        if(r.ble ? bt::hid_send({r.data.data, r.size}) : usb::hid::send({r.data.data, r.size})) {
            hid_tail = (hid_tail + 1) % hid_queue_size;
        } else if(r.ble) {
            co_await coop::sleep_us(5'000);
        } else {
            co_await coop::wait_for_event(usb::hid::send_event, 100'000);
        }
    }
}

auto control_task() -> coop::Async<void> {
    while(true) {
        co_await coop::wait_for_event(usb::control_event);
        const auto e = usb::pop_event();
        if(e == usb::Event::Configured) {
            print<"usb: configured at {} ms\n">(now_ms());
        } else if(e == usb::Event::Deconfigured) {
            print<"usb: deconfigured at {} ms\n">(now_ms());
            engine.release_all();
        }
    }
}

auto scan_task() -> coop::Async<void> {
    auto next = now_ms();
    while(true) {
        // an edge from here on ends the idle wait below at once (a key pressed after its sample)
        scan_woken     = false;
        const auto now = now_ms();
        keys_scan(now);
        output_update(now);
        bt::set_slot(ble_slot);
        host_update(now);
        bt::set_enabled(output_ble && !power::rest());
        lights.pairing_wait = output_ble && bt::pairing_wait();
        if(const auto shot = bt::take_shot(); shot != freex::LightsShot::None) {
            leds::shot(shot, now);
        }
        engine.tick(now);
        // a report lost (or sent while the output was not ready): send the state again
        if(hid.pending != 0 && output_ready()) {
            hid.flush();
        }
        power::tick(now);
        leds::tick(now);
        persist::tick(now);
        run_pending_action(now);
        const auto busy = keys_busy() || engine.busy() || (hid.pending != 0 && output_ready()) || hid_head != hid_tail ||
                          leds::powered() || power::busy() || pending_action != freex::PlatformAction::None;
        if(busy) {
            scan_busy_at = now;
            scan_rate(false, now);
        } else if(now - scan_busy_at >= scan_idle_after_ms) {
            scan_rate(true, now);
        }
        if(scan_slow) {
            co_await coop::wait_for_event(scan_event, u64(scan_idle_ms) * 1000);
            next = now_ms();
            if(scan_woken) {
                scan_rate(false, next);
            }
            continue;
        }
        next += scan_ms;
        if(i32(next - now_ms()) < 0) {
            next = now_ms();
        }
        co_await coop::sleep_us(u64(next - now_ms()) * 1000);
    }
}

auto run() -> void {
    print<"keyboard: start at {} ms\n">(now_ms());
    const auto s = flash::state();
    print<"flash: id {06x}, sfc con {08x}\n">(flash::read_id(), s.sfc_con);
    make_serial();
    config.init(CONFIG_KB_CONFIG_SECTOR_A, CONFIG_KB_CONFIG_SECTOR_B);
    leds::init();
    persist::init(); // after leds::init(): b and k into the lights
    power::init(now_ms());
    engine.init(hid, config.keymap);
    engine.set_profile(host_profiles[host]);
    keys_init();
    power::wake_init(scan_wake);
    lights.show_profile(engine.profile, now_ms());
    print<"config: {}, {} bytes\n">(config.source == freex::ConfigSource::Stored ? "stored" : "default", config.size);
    auto runner = coop::Runner();
    runner.push_task(control_task());
    runner.push_task(rx_task());
    runner.push_task(tx_task());
    runner.push_task(hid_task());
    runner.push_task(scan_task());
    runner.push_task(bt::task());
    runner.run();
}
} // namespace

auto now_ms() -> u32 {
    return u32(time::now() / 1000);
}

auto usb_power() -> bool {
    return power::usb_power();
}

auto usb_configured() -> bool {
    return usb::current_config() != 0;
}

auto output_ready() -> bool {
    return output_ble ? bt::ready() : usb_configured();
}

auto host_connected() -> bool {
    return usb_configured() || bt::ready();
}

auto scan_wake_up() -> void {
    scan_wake();
}

auto proto_from_ble(freex::Proto& p, const noxx::Span<const u8> data) -> void {
    from_ble = true;
    p.feed(data, now_ms());
    from_ble = false;
    scan_wake();
}

auto host_profile_note() -> void {
    if(host < host_count && host_profiles[host] != engine.base_profile) {
        host_profiles[host] = engine.base_profile;
        persist::changed(now_ms());
    }
}
} // namespace kb

auto usb::serial_number() -> const char* {
    return kb::serial.data;
}

namespace freex::platform {
using namespace kb;

auto send(const noxx::Span<const u8> frame) -> void {
    if(from_ble) {
        bt::proto_send(frame);
        return;
    }
    const auto used = (tx_head + tx_size - tx_tail) % tx_size;
    if(frame.size() > tx_size - 1 - used) {
        tx_dropped += 1;
        return;
    }
    for(auto i = usize(0); i < frame.size(); i += 1) {
        tx_ring[tx_head] = frame[i];
        tx_head          = (tx_head + 1) % tx_size;
    }
    tx_event.notify();
}

auto info(noxx::SpanWriter& out) -> bool {
    const auto     boot  = startup::boot_info();
    const auto     sleep = time::sleep_stats();
    const auto     flags = u8((boot.keep_valid ? 1 : 0) | (boot.usb ? 2 : 0) | (boot.key ? 4 : 0) |
                              (usb_configured() ? 8 : 0) | (boot.requested ? 16 : 0));
    constexpr auto build = noxx::to_array("freex on re-pico");
    return out.append_obj<u8>(info_version) &&
           out.append_obj<u8>(CONFIG_KB_MODEL_ID) &&
           out.append_obj<u16>(fw_version) &&
           out.append_obj<u32>(now_ms()) &&
           out.append_obj<u32>(boot.boots) &&
           out.append_obj<u32>(boot.unhealthy) &&
           out.append_obj<u8>(flags) &&
           out.append_obj<u8>(::power::wake_reason().rst) &&
           out.append_obj<u16>(kb::power::battery_mv()) &&
           out.append_obj<u32>(proto.frames_ok) &&
           out.append_obj<u32>(proto.frames_bad) &&
           out.append_obj<u32>(tx_dropped) &&
           out.append_obj<u8>(kb::power::charge_state()) &&
           out.append_obj<u8>(kb::power::flags()) &&
           out.append_obj<u8>(keys_state()) &&
           out.append_obj<u8>(0) &&
           out.append_obj<u8>(engine.profile) &&
           out.append_obj<u8>(u8(kb::config.source)) &&
           out.append_obj<u16>(freex::blob_version) &&
           out.append_obj<u16>(freex::blob_max_size) &&
           out.append_obj<u32>(kb::config.source == freex::ConfigSource::Stored ? kb::config.store.sequence : 0) &&
           out.append_obj<u32>(sleep.sleeps) &&
           out.append_obj<u32>(u32(sleep.slept_us / 1000)) &&
           out.append_obj<u32>(scan_fast_total(now_ms())) &&
           out.append_span({(const u8*)build.data, build.size()});
}

auto action_allowed(const PlatformAction action) -> bool {
    return action == PlatformAction::Reboot || (action == PlatformAction::EnterDownloadMode && !from_ble) ||
           action == PlatformAction::PowerOff;
}

auto action(const PlatformAction action, u8 /*arg*/) -> void {
    // let the response leave the device first; the download mode is shown a little before (purple)
    pending_action = action;
    pending_at     = now_ms() + (action == PlatformAction::EnterDownloadMode ? 400 : 100);
    if(action == PlatformAction::EnterDownloadMode) {
        leds::download(LightsDownload::Requested);
    }
}

auto hid_send(const u8 report_id, const noxx::Span<const u8> report) -> bool {
    const auto next = (hid_head + 1) % hid_queue_size;
    if(!output_ready() || next == hid_tail || report.size() > hid_max_size) {
        return false;
    }
    auto& r   = hid_queue[hid_head];
    r.ble     = output_ble;
    r.size    = u8(1 + report.size());
    r.data[0] = report_id;
    for(auto i = usize(0); i < report.size(); i += 1) {
        r.data[1 + i] = report[i];
    }
    hid_head = next;
    hid_event.notify();
    return true;
}

auto hid_report(const u8 report_id, const noxx::Span<const u8> report) -> u8 {
    constexpr auto sizes = noxx::Array<u8, HidReport::Count>{{0, hid_keyboard_size, hid_consumer_size, hid_mouse_size, hid_absolute_size, hid_touch_size}};
    if(report_id == 0 || report_id >= HidReport::Count || report.size() != sizes[report_id]) {
        return Status::BadParameter;
    }
    if(!output_ready()) {
        return Status::Unsupported;
    }
    return hid_send(report_id, report) ? Status::Ok : Status::Busy;
}

auto ble(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    const auto size = payload.buf.size;
    const auto data = payload.buf.data;
    if(size < 1 || data[0] >= BleOp::Count) {
        return Status::BadParameter;
    }
    const auto args = usize(data[0] == BleOp::Output || data[0] == BleOp::Slot ? 1 : 0);
    if(size != 1 + args) {
        return Status::BadParameter;
    }
    switch(data[0]) {
    case BleOp::Output:
        force_ble = data[1] != 0;
        break;
    case BleOp::Pair:
        bt::pair();
        break;
    case BleOp::Slot:
        if(data[1] >= ble_slots) {
            return Status::BadParameter;
        }
        if(ble_slot != data[1]) {
            ble_slot = data[1];
            persist::changed(now_ms());
        }
        bt::set_slot(ble_slot);
        break;
    default:
        break;
    }
    return bt::status(out, output_ble, force_ble) ? Status::Ok : Status::BadParameter;
}

auto led(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    return leds::request(payload, out);
}

auto profile(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    const auto size = payload.buf.size;
    if(size > 1 || (size == 1 && payload.buf.data[0] >= engine_profiles)) {
        return Status::BadParameter;
    }
    if(size == 1) {
        engine.set_profile(payload.buf.data[0]);
        profile_changed(engine.profile);
    }
    return out.append_obj<u8>(host) &&
                   out.append_obj<u8>(engine.profile) &&
                   out.append_obj<u8>(host_count) &&
                   out.append_span(host_profiles) &&
                   out.append_span(persist::stored_profiles())
               ? Status::Ok
               : Status::BadParameter;
}

auto power(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    const auto size = payload.buf.size;
    const auto data = payload.buf.data;
    if(size < 1 || data[0] >= PowerOp::Count) {
        return Status::BadParameter;
    }
    if(data[0] == PowerOp::IdleScan) {
        if(size != 3) {
            return Status::BadParameter;
        }
        const auto ms = u32(data[1] | data[2] << 8);
        if(ms != 0 && (ms < scan_ms || ms > 10000)) {
            return Status::BadParameter;
        }
        scan_idle_ms = ms != 0 ? ms : idle_scan_ms;
        scan_wake(); // the wait in progress ends, the new period from the next one
    } else if(size != 1) {
        return Status::BadParameter;
    } else if(data[0] == PowerOp::Rest) {
        if(!kb::power::usb_power()) {
            return Status::Busy;
        }
        kb::power::rest_enter();
    }
    const auto now   = now_ms();
    const auto sleep = time::sleep_stats();
    return out.append_obj<u16>(u16(scan_idle_ms)) &&
                   out.append_obj<u8>(scan_slow ? 1 : 0) &&
                   out.append_obj<u32>(now) &&
                   out.append_obj<u32>(sleep.sleeps) &&
                   out.append_obj<u32>(u32(sleep.slept_us / 1000)) &&
                   out.append_obj<u32>(scan_fast_total(now))
               ? Status::Ok
               : Status::BadParameter;
}

auto body(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    if(payload.buf.size > 1) {
        return Status::BadParameter;
    }
    if(payload.buf.size == 1 && payload.buf.data[0] != kb::body) {
        kb::body = payload.buf.data[0];
        if(!persist::save_now()) {
            return Status::StorageError;
        }
    }
    return out.append_obj<u8>(kb::body) ? Status::Ok : Status::BadParameter;
}

auto config(const u8 command, noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    const auto status = kb::config.command(command, payload, out);
    if(command == Command::ConfigCommit) {
        leds::shot(status == Status::Ok ? LightsShot::ConfigOk : LightsShot::ConfigBad, now_ms());
    }
    return status;
}

auto config_changing() -> void {
    // back to the profile the keys were in before any momentary one; everything released
    engine.set_profile(engine.base_profile);
}

// the stores (config, state, ble): only their sectors
auto flash_read(const u32 addr, const noxx::Span<u8> buf) -> bool {
    if(!kb::flash_allowed(addr, buf.size())) {
        return false;
    }
    flash::read(addr, buf.data, buf.size());
    return true;
}

auto flash_erase(const u32 addr) -> bool {
    return kb::flash_allowed(addr, freex::store_sector) && addr % freex::store_sector == 0 && flash::erase_sector(addr);
}

auto flash_write(const u32 addr, const noxx::Span<const u8> data) -> bool {
    return kb::flash_allowed(addr, data.size()) && flash::program(addr, data.data, data.size());
}
} // namespace freex::platform

auto app_main() -> void {
    if(!startup::from_flash) {
        print<"take over the usb from the rom\n">();
        startup::take_over(kb::run);
    }
    kb::run();
}
