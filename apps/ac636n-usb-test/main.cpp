// the usb device on the free3 (P4), see app.mk.
// fxctl.py (hanlinyue-freex tools/) talks to it: info, echo, reboot, download, hid / key.
#include <app.hpp>
#include <coop/ext-event.hpp>
#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/timer.hpp>
#include <hal/usb.hpp>
#include <noxx/array.hpp>
#include <noxx/endian.hpp>
#include <noxx/platform.hpp>

#include <freex/crc.hpp>
#include <freex/proto.hpp>

#include "../../src/soc/ac636n/boot.hpp"
#include "../../src/soc/ac636n/hal/gpio.hpp"
#include "../../src/soc/ac636n/hal/time.hpp"
#include "../../src/soc/ac636n/print.hpp"
#include "../../src/soc/ac636n/startup.hpp"

namespace {
constexpr auto key1 = GPIO_LINE(B, 3);

// the end of a test: back to the download mode (the ram run keeps the log in ram this way)
[[noreturn]] auto finish() -> void {
    print<"finish at {} ms\n">(u32(time::now() / 1000));
    usb::deinit();
    if(startup::from_flash) {
        boot::reset_to_download_mode();
    }
    boot::enter_download_mode();
}

[[noreturn]] auto reboot() -> void {
    usb::deinit();
    boot::reset();
}

// a subset of the freex protocol (the framing of freex/proto.hpp)
namespace proto {
using freex::Command;
using freex::Status;
auto rx         = noxx::Array<u8, 2 + 2 + freex::proto_max_payload + 2>();
auto rx_len     = usize(0);
auto tx         = noxx::Array<u8, 2 + 2 + 1 + freex::proto_max_payload + 2>();
auto frames_ok  = u32(0);
auto frames_bad = u32(0);

auto write_all(const u8* data, usize len) -> coop::Async<bool> {
    while(len > 0) {
        if(usb::current_config() == 0) {
            co_return false;
        }
        const auto n = usb::write({data, len});
        data += n;
        len -= n;
        if(len > 0) {
            co_await coop::wait_for_event(usb::write_event, 100'000);
        }
    }
    co_return true;
}

auto respond(const u8 command, const u8 seq, const u8 status, const u8* data = nullptr, const usize len = 0) -> coop::Async<bool> {
    const auto length = u16(2 + 1 + len);
    noxx::store_le(tx.data, length);
    tx[2] = command;
    tx[3] = seq;
    tx[4] = status;
    if(len > 0) {
        noxx::memcpy(tx.data + 5, data, len);
    }
    noxx::store_le(tx.data + 2 + length, freex::crc16(freex::crc16_init, {tx.data, 2 + length}));
    co_return co_await write_all(tx.data, 4 + length);
}

auto handle(const u8 command, const u8 seq, const u8* payload, const usize len) -> coop::Async<void> {
    switch(command) {
    case Command::Info: {
        // version 1 (fxctl.py show_info): ver, model, fw, uptime, boots, unhealthy, flags, reset src, vbat,
        // frames ok, bad, rx dropped, build string
        auto       info = noxx::Array<u8, 32 + 32>();
        const auto keep = boot::keep_get();
        info[0]         = 1;
        info[1]         = 1; // free3
        noxx::store_le(info.data + 4, u32(time::now() / 1000));
        noxx::store_le(info.data + 8, keep.boots);
        noxx::store_le(info.data + 12, keep.unhealthy);
        info[16] = u8((boot::keep_valid() ? 1 : 0) | (usb::current_config() != 0 ? 8 : 0));
        noxx::store_le(info.data + 20, frames_ok);
        noxx::store_le(info.data + 24, frames_bad);
        constexpr auto build = noxx::to_array("re-pico ac636n-usb-test");
        noxx::memcpy(info.data + 32, build.data, build.size());
        co_await respond(command, seq, Status::Ok, info.data, 32 + build.size());
    } break;
    case Command::Echo:
        co_await respond(command, seq, Status::Ok, payload, len);
        break;
    case Command::Reboot:
        co_await respond(command, seq, Status::Ok);
        co_await coop::sleep_us(100'000);
        reboot();
    case Command::EnterDownloadMode:
        co_await respond(command, seq, Status::Ok);
        co_await coop::sleep_us(100'000);
        finish();
    case Command::HidReport: {
        if(len < 1 || len > 64) {
            co_await respond(command, seq, Status::BadParameter);
            break;
        }
        if(usb::current_config() == 0) {
            co_await respond(command, seq, Status::Unsupported);
            break;
        }
        const auto ok = usb::hid::send({payload, len});
        co_await respond(command, seq, ok ? Status::Ok : Status::Busy);
    } break;
    default:
        co_await respond(command, seq, Status::UnknownCommand);
        break;
    }
}

// consumes rx as frames complete
auto process() -> coop::Async<void> {
    while(rx_len >= 2) {
        const auto length = usize(noxx::load_le<u16>(rx.data));
        if(length < 2 || length > 2 + freex::proto_max_payload) {
            frames_bad += 1;
            rx_len = 0;
            co_await respond(0, 0, Status::BadFrame);
            co_return;
        }
        const auto total = 2 + length + 2;
        if(rx_len < total) {
            co_return;
        }
        if(noxx::load_le<u16>(rx.data + 2 + length) != freex::crc16(freex::crc16_init, {rx.data, 2 + length})) {
            frames_bad += 1;
            co_await respond(rx[2], rx[3], Status::BadCrc);
        } else {
            frames_ok += 1;
            co_await handle(rx[2], rx[3], rx.data + 4, length - 2);
        }
        for(auto i = total; i < rx_len; i += 1) {
            rx[i - total] = rx[i];
        }
        rx_len -= total;
    }
}

auto task() -> coop::Async<void> {
    while(true) {
        const auto result = co_await coop::wait_for_event(usb::read_event, 100'000);
        if(result == coop::EventResult::TimedOut) {
            // 100 ms of silence: drop a partial frame
            rx_len = 0;
            continue;
        }
        rx_len += usb::read({rx.data + rx_len, rx.size() - rx_len});
        co_await process(); // leaves less than a frame (rx's size)
    }
}
} // namespace proto

auto control() -> coop::Async<void> {
    auto ever_configured = false;
    while(true) {
        const auto result = co_await coop::wait_for_event(usb::control_event, ever_configured ? coop::time_infinite : 20'000'000);
        if(result == coop::EventResult::TimedOut) {
            print<"usb: not configured in 20 s\n">();
            finish();
        }
        const auto e = usb::pop_event();
        if(e == usb::Event::Configured) {
            ever_configured = true;
            print<"usb: configured at {} ms\n">(u32(time::now() / 1000));
        } else if(e == usb::Event::Deconfigured) {
            print<"usb: deconfigured at {} ms\n">(u32(time::now() / 1000));
        }
    }
}

// k1 types "a" (keyboard report 1)
auto keys() -> coop::Async<void> {
    gpio::configure(key1, gpio::Pull::Up);
    gpio::configure(key1, gpio::Mode::Input);
    auto down = false;
    while(true) {
        co_await coop::sleep_us(10'000);
        const auto now_down = !gpio::get(key1);
        if(now_down == down || usb::current_config() == 0) {
            continue;
        }
        const auto report = noxx::to_array<u8>({1, 0, 0, u8(now_down ? 0x04 : 0), 0, 0, 0, 0, 0});
        if(usb::hid::send({report.data, report.size()})) {
            down = now_down;
            print<"key: k1 {}\n">(down ? "down" : "up");
        }
    }
}

auto run() -> void {
    print<"usb: init at {} ms\n">(u32(time::now() / 1000));
    usb::init();
    auto runner = coop::Runner();
    runner.push_task(control());
    runner.push_task(proto::task());
    runner.push_task(keys());
    runner.run();
}
} // namespace

auto app_main() -> void {
    if(!startup::from_flash) {
        print<"take over the usb from the rom\n">();
        startup::take_over(run);
    }
    if(boot::usb_power()) {
        run();
    }
}
