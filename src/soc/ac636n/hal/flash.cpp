#include <noxx/algorithm.hpp>
#include <noxx/array.hpp>

#include "../hw/dsp.hpp"
#include "../hw/iomap.hpp"
#include "../hw/port-flash.hpp"
#include "../hw/rom.hpp"
#include "../hw/sfc.hpp"
#include "../hw/spi.hpp"
#include "flash.hpp"

// everything here runs from ram (the flash is off the sfc while it runs): no calls into the flash, no
// switch statements (their tables go to .rodata), only ram data
#define RAM [[gnu::section(".ram_code"), gnu::noinline]]

namespace flash {
namespace {
// SPI0 CON
constexpr auto spi_enable  = u32(1 << 0);
constexpr auto spi_dual    = u32(1 << 10);
constexpr auto spi_quad    = u32(1 << 11);
constexpr auto spi_rx      = u32(1 << 12);
constexpr auto spi_clr_pnd = u32(1 << 14);
constexpr auto spi_pnd     = u32(1 << 15);
// SFC CON
constexpr auto sfc_enable = u32(1 << 0);
constexpr auto sfc_busy   = u32(1 << 31);
// DSP CON: the sfc's cache is idle
constexpr auto cache_idle = u32(1 << 5);

// spi flash commands
constexpr auto cmd_write_enable = u8(0x06);
constexpr auto cmd_status       = u8(0x05);
constexpr auto cmd_program      = u8(0x02);
constexpr auto cmd_fast_read    = u8(0x0b);
constexpr auto cmd_erase_4k     = u8(0x20);
constexpr auto cmd_read_uid     = u8(0x4b);
constexpr auto cmd_read_id      = u8(0x9f);
constexpr auto cmd_dual_io_read = u8(0xbb);
constexpr auto cmd_quad_io_read = u8(0xeb);
constexpr auto continuous_mode  = u8(0xa0); // the mode byte after the address that keeps the flash in it

// status polls before giving up on a busy flash (a few us each; a sector erase takes up to ~0.4 s)
constexpr auto busy_polls = u32(1'000'000);

// IOMAP CON0 bit 2: SPI0 on the pins of port b
constexpr auto iomap0_spi0_port_b = u32(1 << 2);
// IOMAP CON1 bit 1: set for one data line (the rom's flash init: with SPI0 CON bit 3 clear), clear for
// dual / quad (the sdk's driver)
constexpr auto iomap1_spi0_single = u32(1 << 1);
// IOMAP CON1 bit 5: the flash on port b (the sdk's spi_get_port(); the rom's entry of that name reads
// IOMAP CON0 bit 2, which the download mode leaves set with the flash on port a)
constexpr auto iomap1_flash_port_b = u32(1 << 5);
// SPI0: data changes at the falling edge (the rom's flash init); the clock divider of the sfc in the
// download mode
constexpr auto spi_con_flash = u32(1 << 5);
constexpr auto spi_baud      = u32(3);

// the flash's pins: 0 = port a (cs PD3, di PD2), 1 = port b (cs PC1, di PC2); both: clk PD0, do PD1,
// hold PC4
auto port = u8(0);

// what suspend() changes, put back by resume()
struct Saved {
    u32 pc_out, pc_dir, pc_pu, pc_pd;
    u32 pd_out, pd_dir, pd_pu, pd_pd;
    u32 spi_con, spi_baud, iomap_con0, iomap_con1;
};
auto saved = Saved();

RAM auto input_pull_up(hw::port_flash::Regs& r, const u32 mask) -> void {
    r.pu  = r.pu | mask;
    r.pd  = r.pd & ~mask;
    r.dir = r.dir | mask;
}

// the sfc's read mode (SFC CON bits 8-11): 2 4 6 8 dual, 3 5 7 9 quad; 6 / 7 keep the flash in the
// continuous read mode (dual / quad io with the mode byte 0xa0)
RAM auto sfc_mode() -> u32 {
    return SFC_REGS.con >> 8 & 0xf;
}

RAM auto data_width() -> u32 {
    const auto mode = 1u << sfc_mode();
    return mode & 0x2a8 ? spi_quad : mode & 0x154 ? spi_dual
                                                  : 0;
}

RAM auto cs_regs() -> hw::port_flash::Regs& {
    return port == 0 ? PORTD_REGS : PORTC_REGS;
}

RAM auto cs_mask() -> u32 {
    return port == 0 ? 1u << 3 : 1u << 1;
}

RAM auto cs(const bool high) -> void {
    auto&      r    = cs_regs();
    const auto mask = cs_mask();
    r.dir           = r.dir & ~mask;
    r.out           = high ? r.out | mask : r.out & ~mask;
}

RAM auto wait_ok() -> void {
    asm volatile("csync");
    while(!(SPI0_REGS.con & spi_pnd)) {
    }
    SPI0_REGS.con = SPI0_REGS.con | spi_clr_pnd;
}

// one byte on one line
RAM auto write_byte(const u8 data) -> void {
    SPI0_REGS.con = SPI0_REGS.con & ~spi_rx;
    SPI0_REGS.buf = data;
    wait_ok();
}

RAM auto read_byte() -> u8 {
    SPI0_REGS.con = SPI0_REGS.con | spi_rx;
    SPI0_REGS.buf = 0xff;
    wait_ok();
    return u8(SPI0_REGS.buf);
}

RAM auto wide(const bool on) -> void {
    IOMAP_REGS.con1 = on ? IOMAP_REGS.con1 & ~iomap1_spi0_single : IOMAP_REGS.con1 | iomap1_spi0_single;
    SPI0_REGS.con   = on ? SPI0_REGS.con | data_width() : SPI0_REGS.con & ~(spi_dual | spi_quad);
}

// bytes on the lines of the sfc's mode
RAM auto write_wide(const u8* const data, const usize size) -> void {
    wide(true);
    for(auto i = usize(0); i < size; i += 1) {
        write_byte(data[i]);
    }
    wide(false);
}

RAM auto read_wide(u8* const buf, const usize size) -> void {
    wide(true);
    for(auto i = usize(0); i < size; i += 1) {
        buf[i] = read_byte();
    }
    wide(false);
}

RAM auto command(const u8 cmd) -> void {
    cs(false);
    write_byte(cmd);
    cs(true);
}

RAM auto send_addr(const u32 addr) -> void {
    write_byte(u8(addr >> 16));
    write_byte(u8(addr >> 8));
    write_byte(u8(addr));
}

// the sdk's enter_spi_code() + sfc_suspend(1): interrupts off, the sfc idle and off, cs driven high,
// then the pins and SPI0 as the rom's flash init sets them (the download mode leaves clk an input)
RAM auto suspend() -> void {
    local_irq_disable_rom();
    asm volatile("csync");
    port  = IOMAP_REGS.con1 & iomap1_flash_port_b ? 1 : 0;
    saved = Saved{
        PORTC_REGS.out, PORTC_REGS.dir, PORTC_REGS.pu, PORTC_REGS.pd,
        PORTD_REGS.out, PORTD_REGS.dir, PORTD_REGS.pu, PORTD_REGS.pd,
        SPI0_REGS.con, SPI0_REGS.baud, IOMAP_REGS.con0, IOMAP_REGS.con1};
    while(!(DSP_REGS.con & cache_idle)) {
    }
    while(SFC_REGS.con & sfc_busy) {
    }
    auto&      r    = cs_regs();
    const auto mask = cs_mask();
    // cs pulled up while the sfc lets go of it
    r.pu         = r.pu | mask;
    r.dir        = r.dir | mask;
    SFC_REGS.con = SFC_REGS.con & ~sfc_enable;
    r.out        = r.out | mask;
    r.dir        = r.dir & ~mask;
    r.pu         = r.pu & ~mask;
    // clk out, do / di / hold in with pull-ups
    auto& d = PORTD_REGS;
    d.pu    = d.pu & ~1u;
    d.pd    = d.pd & ~1u;
    d.dir   = d.dir & ~1u;
    input_pull_up(d, 1 << 1);
    input_pull_up(port == 0 ? PORTD_REGS : PORTC_REGS, 1 << 2);
    input_pull_up(PORTC_REGS, 1 << 4);
    SPI0_REGS.con   = spi_con_flash;
    SPI0_REGS.baud  = spi_baud;
    IOMAP_REGS.con0 = port == 0 ? IOMAP_REGS.con0 & ~iomap0_spi0_port_b : IOMAP_REGS.con0 | iomap0_spi0_port_b;
    IOMAP_REGS.con1 = IOMAP_REGS.con1 | iomap1_spi0_single;
    SPI0_REGS.con   = SPI0_REGS.con | spi_enable;
}

// the rom's sfc_resume(1)
RAM auto resume() -> void {
    SPI0_REGS.con   = SPI0_REGS.con & ~spi_enable;
    SFC_REGS.con    = SFC_REGS.con | sfc_enable;
    SPI0_REGS.con   = saved.spi_con & ~spi_enable;
    SPI0_REGS.baud  = saved.spi_baud;
    IOMAP_REGS.con0 = saved.iomap_con0;
    IOMAP_REGS.con1 = saved.iomap_con1;
    PORTC_REGS.out  = saved.pc_out;
    PORTC_REGS.pu   = saved.pc_pu;
    PORTC_REGS.pd   = saved.pc_pd;
    PORTC_REGS.dir  = saved.pc_dir;
    PORTD_REGS.out  = saved.pd_out;
    PORTD_REGS.pu   = saved.pd_pu;
    PORTD_REGS.pd   = saved.pd_pd;
    PORTD_REGS.dir  = saved.pd_dir;
    local_irq_enable_rom();
}

// the flash out of the continuous read mode the sfc may keep it in (mode bits not 0xa0 with cs low);
// true if it was in it
RAM auto exit_continuous() -> bool {
    const auto mode = sfc_mode();
    if(mode != 6 && mode != 7) {
        return false;
    }
    cs(false);
    for(auto i = 0; i < (mode == 7 ? 4 : 2); i += 1) {
        write_byte(0xff);
    }
    cs(true);
    return true;
}

// a read of the sfc's kind with the mode byte 0xa0: the flash stays in the continuous read mode
RAM auto enter_continuous() -> void {
    const auto quad = sfc_mode() == 7;
    // element by element: an initializer would be copied from .rodata
    u8 addr_mode[4]; // lint: allow (ram code: Array's members may stay in the flash)
    addr_mode[0] = 0;
    addr_mode[1] = 0;
    addr_mode[2] = 0;
    addr_mode[3] = continuous_mode;
    u8 buf[2]; // lint: allow
    cs(false);
    write_byte(quad ? cmd_quad_io_read : cmd_dual_io_read);
    write_wide(addr_mode, 4);
    if(quad) {
        read_wide(buf, 2); // dummy cycles
    }
    read_wide(buf, 1);
    cs(true);
}

RAM auto busy() -> bool {
    cs(false);
    write_byte(cmd_status);
    const auto status = read_byte();
    cs(true);
    return status & 1;
}

RAM auto wait_ready() -> bool {
    for(auto i = u32(0); i < busy_polls; i += 1) {
        if(!busy()) {
            return true;
        }
    }
    return false;
}

RAM auto read_raw(const u32 addr, u8* const buf, const usize size) -> void {
    suspend();
    const auto continuous = exit_continuous();
    cs(false);
    write_byte(cmd_fast_read);
    send_addr(addr);
    read_byte(); // dummy
    for(auto i = usize(0); i < size; i += 1) {
        buf[i] = read_byte();
    }
    cs(true);
    if(continuous) {
        enter_continuous();
    }
    resume();
}

RAM auto erase_raw(const u32 addr) -> bool {
    suspend();
    const auto continuous = exit_continuous();
    command(cmd_write_enable);
    cs(false);
    write_byte(cmd_erase_4k);
    send_addr(addr);
    cs(true);
    const auto ok = wait_ready();
    if(continuous) {
        enter_continuous();
    }
    resume();
    return ok;
}

// within one page
RAM auto program_raw(const u32 addr, const u8* const data, const usize size) -> bool {
    suspend();
    const auto continuous = exit_continuous();
    command(cmd_write_enable);
    cs(false);
    write_byte(cmd_program);
    send_addr(addr);
    for(auto i = usize(0); i < size; i += 1) {
        write_byte(data[i]);
    }
    cs(true);
    const auto ok = wait_ready();
    if(continuous) {
        enter_continuous();
    }
    resume();
    return ok;
}

// command, dummy bytes, then size bytes
RAM auto read_reg(const u8 cmd, const usize dummy, u8* const buf, const usize size) -> void {
    suspend();
    const auto continuous = exit_continuous();
    cs(false);
    write_byte(cmd);
    for(auto i = usize(0); i < dummy; i += 1) {
        write_byte(0);
    }
    for(auto i = usize(0); i < size; i += 1) {
        buf[i] = read_byte();
    }
    cs(true);
    if(continuous) {
        enter_continuous();
    }
    resume();
}
} // namespace

auto read(const u32 addr, u8* const buf, const usize size) -> void {
    read_raw(addr, buf, size);
}

auto erase_sector(const u32 addr) -> bool {
    return erase_raw(addr & ~(sector_size - 1));
}

auto program(u32 addr, const u8* data, usize size) -> bool {
    // through ram: the data may be in the flash (.rodata)
    auto page = noxx::Array<u8, page_size>::uninit();
    while(size > 0) {
        const auto n = noxx::min(usize(page_size - addr % page_size), size);
        memcpy(page.data, data, n);
        if(!program_raw(addr, page.data, n)) {
            return false;
        }
        addr += n;
        data += n;
        size -= n;
    }
    return true;
}

auto read_uid(u8* const uid) -> void {
    read_reg(cmd_read_uid, 4, uid, uid_size);
}

auto read_id() -> u32 {
    auto id = noxx::Array<u8, 3>::uninit();
    read_reg(cmd_read_id, 0, id.data, 3);
    return u32(id[0]) << 16 | u32(id[1]) << 8 | id[2];
}

auto state() -> State {
    return State{
        .sfc_con    = SFC_REGS.con,
        .sfc_baud   = SFC_REGS.baud,
        .sfc_base   = SFC_REGS.base_adr,
        .spi_con    = SPI0_REGS.con,
        .spi_baud   = SPI0_REGS.baud,
        .iomap_con1 = IOMAP_REGS.con1,
        .port       = IOMAP_REGS.con1 & iomap1_flash_port_b ? 1u : 0u,
    };
}
} // namespace flash
