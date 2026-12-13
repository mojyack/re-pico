// start-up of the flashed firmware. the mask rom loads uboot from the flash, uboot jumps to _start
// (0x1e00120, the flash through the sfc) with its boot info in r0, the way the jieli sdk's startup.S
// is entered.
// order (hanlinyue-freex DESIGN.md §4.1, the sdk's startup.S and maskrom_init()):
// 1. stack, the boot info, ram (bss, data, ram code), interrupts off (icfg bits 8-9), the rom's
//    interrupt nesting counter (its p33 functions use it)
// 2. early boot (before anything else touches the hardware): PINR to the power button, the crash
//    counter, the ways into the rom's download mode, the watchdog
// 3. clock, leds, app_main(). the boot is healthy once usb is configured or after healthy_us, in the
//    idle loop.
#include <app.hpp>
#include <hal/led.hpp>
#include <noxx/array.hpp>
#if CONFIG_USB
#include <hal/usb.hpp>
#endif
#include <noxx/malloc.hpp>

#include "boot.hpp"
#include "hal/clock.hpp"
#include "hal/time.hpp"
#include "hal/wdt.hpp"
#include "hw/clock.hpp"
#include "hw/debug.hpp"
#include "hw/q32dsp.hpp"
#include "irq.hpp"
#include "print.hpp"
#include "result.hpp"
#include "startup.hpp"

// from the linker script
extern u32 bss_start[];
extern u32 bss_end[];
extern u32 data_start[];
extern u32 data_end[];
extern u32 data_load[];
extern u32 ram_code_start[];
extern u32 ram_code_end[];
extern u32 ram_code_load[];
extern u32 heap_start[];
extern u32 heap_end[];

// the log of the last boot, kept across resets (not cleared before the early boot decided to stay):
// read it from the download mode with tools/ac636n-ram.py log
[[gnu::section(".ram_result")]] volatile auto ram_result = result::Result();

namespace startup {
auto from_flash = true;

namespace {
// boots in a row that did not become healthy, the next one enters the download mode (with usb power)
constexpr auto crash_limit = u32(3);
constexpr auto healthy_us  = u64(10'000'000);
// the rom's cli / sti nesting counter (mask_init() clears it with the rest of its os state)
constexpr auto rom_irq_nesting = 0x31c84;

struct Boot {
    BootInfo   info;
    u32        uboot[6]; // uboot's boot info (r0), the sdk's struct boot_info: flash head, sfc, chip id, trim, mac
    u32        uboot_addr;
    boot::Keep keep_at_boot;
    bool       hung;
};

auto boot_state     = Boot();
auto healthy        = false;
auto last_wdt_clear = u64(0);

auto copy_words(u32* dest, const u32* src, const u32* src_end) -> void {
    while(src < src_end) {
        *dest = *src;
        dest += 1;
        src += 1;
    }
}

auto early_boot() -> void {
    // 1. PINR on the power button
    boot::set_pinr(CONFIG_AC636N_PINR_KEY);

    // 2. crash counter and the request of the previous boot (taken once)
    auto& b      = boot_state;
    auto& i      = b.info;
    i.keep_valid = boot::keep_valid();
    if(i.keep_valid) {
        b.keep_at_boot = boot::keep_get();
    }
    const auto& prev = b.keep_at_boot; // all 0 without a record
    i.unhealthy      = prev.unhealthy + 1;
    i.boots          = prev.boots + 1;
    boot::keep_store(i.unhealthy, i.boots, boot::Request::None);

    // 3. into the rom's download mode, only with usb power (the rom needs the host)
    constexpr auto keys = noxx::to_array<gpio::Line>({CONFIG_AC636N_BOOT_KEY, CONFIG_AC636N_PINR_KEY});
    i.usb               = boot::usb_power();
    i.key               = boot::keys_held(keys.data, 2);
    i.requested         = boot::Request(prev.request) == boot::Request::Download;
    b.hung              = i.unhealthy > crash_limit;
    if(i.usb && (i.key || b.hung || i.requested)) {
        boot::keep_store(0, i.boots, boot::Request::None);
        boot::enter_download_mode();
    }

    // 4. a hang from here on resets the chip and counts as a crash
    wdt::enable(wdt::Timeout::S8);
}
} // namespace

auto boot_info() -> BootInfo {
    return boot_state.info;
}

auto service(const u64 now) -> void {
    if(now - last_wdt_clear >= 1'000'000) {
        last_wdt_clear = now;
        wdt::clear();
    }
    // healthy: usb configured, or alive for a while
#if CONFIG_USB
    const auto usb_ok = usb::current_config() != 0;
#else
    const auto usb_ok = false;
#endif
    if(!healthy && (usb_ok || now >= healthy_us)) {
        mark_healthy();
    }
}

auto mark_healthy() -> void {
    healthy      = true;
    const auto k = boot::keep_get();
    boot::keep_store(0, k.boots, boot::Request(k.request));
}

auto boot_state_log() -> void {
    const auto& b = boot_state;
    print<"boot: uboot info at {x}: {x} {x} {x} {x} {x} {x}\n">(b.uboot_addr, b.uboot[0], b.uboot[1], b.uboot[2], b.uboot[3],
                                                                b.uboot[4], b.uboot[5]);
    const auto& k = b.keep_at_boot;
    const auto& i = b.info;
    print<"boot: record {} (unhealthy {} boots {} request {x}), usb {} key {} hung {} requested {}\n">(
        i.keep_valid ? "valid" : "new", k.unhealthy, k.boots, k.request, i.usb, i.key, b.hung, i.requested);
    print<"boot: pinr {x} wdt {x}\n">(boot::get_pinr_raw(), wdt::get_config());
    auto sp  = u32();
    auto usp = u32();
    auto ssp = u32();
    asm volatile("%0 = sp" : "=r"(sp));
    asm volatile("%0 = usp" : "=r"(usp));
    asm volatile("%0 = ssp" : "=r"(ssp));
    print<"boot: sp {x} usp {x} ssp {x}\n">(sp, usp, ssp);
    const auto& c = CLOCK_REGS;
    print<"clock: pwr_con {x} sys_div {x} clk_con0 {x} clk_con1 {x} clk_con2 {x} pll_con {x}\n">(
        u32(c.pwr_con), u32(c.sys_div), u32(c.clk_con0), u32(c.clk_con1), u32(c.clk_con2), u32(c.pll_con));
    print<"clock: lsb {} Hz\n">(clock::lsb_hz());
}
} // namespace startup

namespace {
// cpu exceptions (irq 0 emulator, 1 exception, 2 syscall; the sdk's debug.c exception_analyze()):
// the registers to a record kept across resets, then a hang until the watchdog resets.
// the next boot prints and clears it.
struct Crash {
    u32 magic;
    u32 reti;
    u32 rets;
    u32 psr;
    u32 sp;
    u32 debug_msg;
    u32 prp_mmu_msg;
    u32 lsb_mmu_msg_ch;
    u32 prp_wr_limit_msg;
    u32 lsb_wr_limit_ch;
    u32 prp_wr_limh;
    u32 prp_wr_liml;
    u32 emu_msg;
};
constexpr auto crash_magic = u32(0x48535243); // "CRSH"

[[gnu::section(".crash_record")]] volatile auto crash_record = Crash();

[[gnu::interrupt]] auto exception_isr() -> void {
    auto reti = u32();
    auto rets = u32();
    auto psr  = u32();
    auto sp   = u32();
    asm volatile("%0 = reti" : "=r"(reti));
    asm volatile("%0 = rets" : "=r"(rets));
    asm volatile("%0 = psr" : "=r"(psr));
    asm volatile("%0 = sp" : "=r"(sp));
    auto&       c      = crash_record;
    const auto& d      = DEBUG_REGS;
    c.reti             = reti;
    c.rets             = rets;
    c.psr              = psr;
    c.sp               = sp;
    c.debug_msg        = d.msg;
    c.prp_mmu_msg      = d.prp_mmu_msg;
    c.lsb_mmu_msg_ch   = d.lsb_mmu_msg_ch;
    c.prp_wr_limit_msg = d.prp_wr_limit_msg;
    c.lsb_wr_limit_ch  = d.lsb_wr_limit_ch;
    c.prp_wr_limh      = d.prp_wr_limh;
    c.prp_wr_liml      = d.prp_wr_liml;
    c.emu_msg          = Q32DSP_REGS.emu_msg;
    c.magic            = crash_magic;
    while(true) {
    }
}

auto crash_log() -> void {
    auto& c = crash_record;
    if(c.magic != crash_magic) {
        return;
    }
    print<"crash: reti {x} rets {x} psr {x} sp {x}\n">(u32(c.reti), u32(c.rets), u32(c.psr), u32(c.sp));
    print<"crash: debug msg {x} prp mmu {x} lsb mmu ch {x} prp wr limit {x} lsb wr limit ch {x}\n">(
        u32(c.debug_msg), u32(c.prp_mmu_msg), u32(c.lsb_mmu_msg_ch), u32(c.prp_wr_limit_msg), u32(c.lsb_wr_limit_ch));
    print<"crash: prp wr lim {x}-{x} emu msg {x}\n">(u32(c.prp_wr_liml), u32(c.prp_wr_limh), u32(c.emu_msg));
    c.magic = 0;
}

} // namespace

// the entry point (uboot jumps here): the stack, then C with uboot's r0
extern "C" [[gnu::naked, gnu::section(".text.start")]] auto _start() -> void {
    asm volatile("sp = stack_top\n"
                 "ssp = irq_stack_top\n"
                 "goto flash_start\n");
}

extern "C" [[gnu::used, noreturn]] auto flash_start(const u32* const info) -> void {
    // uboot's boot info, before the ram is cleared
    auto       info_copy = noxx::Array<u32, 6>();
    const auto uboot     = u32(info) >= 0x10000 && u32(info) <= 0x32000 - sizeof(info_copy);
    if(uboot) {
        for(auto i = 0; i < 6; i += 1) {
            info_copy[i] = info[i];
        }
    }

    // ram. plain loops, nothing here may use data or bss
    for(auto p = bss_start; p < bss_end; p += 1) {
        *p = 0;
    }
    startup::copy_words(data_start, data_load, data_load + (data_end - data_start));
    startup::copy_words(ram_code_start, ram_code_load, ram_code_load + (ram_code_end - ram_code_start));
    auto& b = startup::boot_state;
    for(auto i = 0; i < 6; i += 1) {
        b.uboot[i] = info_copy[i];
    }
    b.uboot_addr   = u32(info);
    b.info.uboot   = uboot;
    b.info.chip_id = u16(info_copy[3]);
    b.info.trim    = u16(info_copy[3] >> 16);

    // interrupts off as the sdk's startup.S (icfg bit 9: cli / sti, bit 8: a second gate)
    {
        auto icfg = u32();
        asm volatile("%0 = icfg" : "=r"(icfg));
        icfg &= ~u32(0x300);
        asm volatile("icfg = %0" ::"r"(icfg));
    }
    *(volatile u32*)startup::rom_irq_nesting = 0;

    startup::early_boot();

    // the log of this boot
    ram_result.magic      = result::magic;
    ram_result.state      = u32(result::State::Started);
    ram_result.log_length = 0;
    ram_result.heap_used  = 0;

    noxx::set_heap(heap_start, usize(heap_end) - usize(heap_start));
    // interrupts on: bit 8 here, bit 9 through the rom's counter (0 -> sti)
    {
        auto icfg = u32();
        asm volatile("%0 = icfg" : "=r"(icfg));
        asm volatile("icfg = %0" ::"r"(icfg | 0x100));
        asm volatile("sti");
    }
    for(auto i = u8(0); i < 3; i += 1) {
        irq::install(i, 7, exception_isr);
    }
    time::init();
    led::init();
    startup::boot_state_log();
    crash_log();
    app_main();
    ram_result.state = u32(result::State::Returned);
    // nothing left to do: keep the watchdog and the health check going
    while(true) {
        startup::service(time::now());
    }
}
