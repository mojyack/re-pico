#include <app.hpp>
#include <console.hpp>
#include <hal/led.hpp>
#include <hal/rng.hpp>
#include <noxx/malloc.hpp>
#if CONFIG_HALOW
#include <net/packet.hpp>
#endif

#include "system.hpp"

// from link.ld, link-ram.ld
extern u32 heap_start;
extern u32 stack_top;

auto entry() -> void {
    init_system();
    led::set(led::Id::Activity, true);
    const auto heap_end = (usize)&stack_top - 8 * 1024; // 8KB for stack
    noxx::set_heap(&heap_start, heap_end - (usize)&heap_start);
    rng::init();
#if CONFIG_HALOW
    net::packet_pool_init();
#endif
    con.print_blocking("ready\n");
    while(true) {
        app_main();
    }
}
