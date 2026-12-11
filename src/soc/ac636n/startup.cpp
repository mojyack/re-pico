#include <app.hpp>
#include <hal/led.hpp>
#include <noxx/malloc.hpp>

#include "hal/time.hpp"
#include "hal/wdt.hpp"
#include "irq.hpp"
#include "result.hpp"
#include "startup.hpp"

// from linker script
extern u32 heap_start;
extern u32 heap_end;
extern u32 bss_start;
extern u32 bss_end;

volatile result::Result ram_result;

namespace startup {
bool from_flash = false;

auto service(const u64 /*now*/) -> void {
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
