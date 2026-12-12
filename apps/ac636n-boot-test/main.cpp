// ac636n safety net (src/soc/ac636n/boot.hpp) in the ram run. the config selects the check:
// - default: PINR moved to the power button and back, usb power, the boot key, the kept record
//   (counts the runs, also across resets)
// - AC636N_BOOT_TEST_PINR_STAY: PINR on the power button, not restored (hold it 8 s: reset into the flash)
// - AC636N_BOOT_TEST_DOWNLOAD: enter the download mode again (as the early start-up does), then the
//   rom's loader must work (a read of the flash with jl-uboot-tool)
// - AC636N_BOOT_TEST_RESET: chip reset into the flashed firmware
#include <app.hpp>
#include <noxx/array.hpp>
#include <noxx/format.hpp>
#include <noxx/platform.hpp>

#include "../../src/soc/ac636n/boot.hpp"
#include "../../src/soc/ac636n/hal/p33.hpp"

namespace {
template <noxx::comptime::String str, class... Args>
auto print(const Args&... args) -> void {
    auto s = noxx::format<str>(args...);
    if(s && s->append('\0')) {
        noxx::console_out(s->data());
    }
}

constexpr auto power_key = GPIO_LINE(A, 5);
constexpr auto boot_key  = GPIO_LINE(A, 6);
} // namespace

auto app_main() -> void {
    const auto rom_pinr = boot::get_pinr_raw();
#if defined(AC636N_BOOT_TEST_PINR_STAY)
    boot::set_pinr(power_key);
    print<"pinr: rom {x}, now {x} (not restored)\n">(rom_pinr, boot::get_pinr_raw());
    return;
#elif defined(AC636N_BOOT_TEST_DOWNLOAD)
    boot::enter_download_mode();
#elif defined(AC636N_BOOT_TEST_RESET)
    boot::reset();
#else
    boot::set_pinr(power_key);
    const auto moved = boot::get_pinr_raw();
    boot::set_pinr_raw(rom_pinr);
    print<"pinr: rom {x}, moved {x}, restored {x}\n">(rom_pinr, moved, boot::get_pinr_raw());

    print<"usb power: {} (ldo5v_con {x})\n">(boot::usb_power(), p33::read(0xa1));

    const auto keys = noxx::to_array<gpio::Line>({boot_key, power_key});
    print<"boot key held: {}\n">(boot::keys_held(keys.data, 2));

    if(boot::keep_valid()) {
        const auto k = boot::keep_get();
        print<"keep: valid, unhealthy {} boots {} request {x}\n">(k.unhealthy, k.boots, k.request);
        boot::keep_store(k.unhealthy + 1, k.boots + 1, boot::Request::None);
    } else {
        const auto k = boot::keep_get();
        print<"keep: invalid (magic {x} check {x}), created\n">(k.magic, k.check);
        boot::keep_store(1, 1, boot::Request::None);
    }
#endif
}
