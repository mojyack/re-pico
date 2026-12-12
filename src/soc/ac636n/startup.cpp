#include <app.hpp>
#include <hal/led.hpp>
#include <noxx/array.hpp>
#include <noxx/malloc.hpp>

#include "boot.hpp"
#include "hal/time.hpp"
#include "hal/wdt.hpp"
#include "irq.hpp"
#include "print.hpp"
#include "result.hpp"
#include "startup.hpp"

// from linker script
extern u32 heap_start;
extern u32 heap_end;
extern u32 bss_start;
extern u32 bss_end;

volatile auto ram_result = result::Result();

namespace {
auto taken_over     = false;
auto last_wdt_clear = u64(0);

alignas(8) auto take_over_stack = noxx::Array<u8, 0x1000>();

[[noreturn]] auto take_over_main(void (*fn)()) -> void {
    fn();
    print<"app returned after the take-over\n">();
    ram_result.state = u32(result::State::Returned);
    boot::enter_download_mode();
}
} // namespace

namespace startup {
auto from_flash = false;

auto boot_info() -> BootInfo {
    return {};
}

auto mark_healthy() -> void {
}

auto service(const u64 now) -> void {
    if(taken_over && now - last_wdt_clear >= 500'000) {
        wdt::clear();
        last_wdt_clear = now;
    }
}

auto take_over(void (*const fn)()) -> void {
    taken_over     = true;
    last_wdt_clear = time::now();
    wdt::clear();
    // r0: the first argument
    asm volatile("r0 = %0\n"
                 "sp = %1\n"
                 "goto %2\n" ::"r"(fn),
                 "r"(take_over_stack.data + take_over_stack.size()), "r"(take_over_main)
                 : "r0");
    __builtin_unreachable();
}
} // namespace startup

namespace {
// clang may turn the loop into a memset call, which is fine here (the rom's)
auto init_memory() -> void {
    for(auto p = &bss_start; p < &bss_end; p += 1) {
        *p = 0;
    }
}
} // namespace

// called by the mask rom (scsi FB 08) with its argument list, returns to the rom.
// runs on the rom's stack (~1 KiB) and must return within the host timeout (5 s) and the rom watchdog (4 s).
// the rom's interrupts (usb) stay enabled. what the firmware changes in the rom's state (interrupt
// entries, the watchdog) is put back before returning.
extern "C" [[gnu::section(".text.entry")]] auto ram_entry(void* /*args*/) -> int {
    init_memory();
    ram_result.magic = result::magic;
    ram_result.state = u32(result::State::Started);
    noxx::set_heap(&heap_start, usize(&heap_end) - usize(&heap_start));
    const auto rom_wdt = wdt::get_config();
    time::init();
    led::init();
    app_main();
    time::deinit();
    irq::restore();
    wdt::set_config(rom_wdt);
    ram_result.heap_used = noxx::heap_stats().used_chunks;
    ram_result.state     = u32(result::State::Returned);
    return 0;
}
