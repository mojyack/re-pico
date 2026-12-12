// raw flash access (src/soc/ac636n/hal/flash.hpp) in the ram run: the sfc / spi state, the ids, raw
// reads (compare with a dump of the device), optionally an erase / program / read back of one sector
#include <app.hpp>
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/hal/flash.hpp"
#include "../../src/soc/ac636n/hal/time.hpp"
#include "../../src/soc/ac636n/hw/iomap.hpp"
#include "../../src/soc/ac636n/hw/port-flash.hpp"
#include "../../src/soc/ac636n/print.hpp"

namespace {
auto print_hex(const char* const label, const u32 addr, const u8* const data, const usize size) -> void {
    print<"{} {06x}:">(label, addr);
    for(auto i = usize(0); i < size; i += 1) {
        print<" {02x}">(data[i]);
    }
    print<"\n">();
}

auto sum(const u8* const data, const usize size) -> u32 {
    auto s = u32(0);
    for(auto i = usize(0); i < size; i += 1) {
        s = s * 31 + data[i];
    }
    return s;
}

auto saved = noxx::Array<u8, flash::sector_size>();
auto buf   = noxx::Array<u8, flash::sector_size>();

#ifdef SFC_TEST_SECTOR
auto all(const u8* const data, const usize size, const u8 value) -> bool {
    for(auto i = usize(0); i < size; i += 1) {
        if(data[i] != value) {
            return false;
        }
    }
    return true;
}

auto check_write(const u32 sector) -> void {
    flash::read(sector, saved.data, saved.size());
    print<"write: sector {06x} sum {08x}\n">(sector, sum(saved.data, saved.size()));
    auto t  = time::now();
    auto ok = flash::erase_sector(sector);
    print<"write: erase {} in {} us\n">(ok, u32(time::now() - t));
    flash::read(sector, buf.data, buf.size());
    print<"write: erased {}\n">(all(buf.data, buf.size(), 0xff));
    // 300 bytes across a page boundary
    constexpr auto off = u32(0xf0);
    constexpr auto len = usize(300);
    for(auto i = usize(0); i < len; i += 1) {
        buf[i] = u8(i * 7 + 3);
    }
    t  = time::now();
    ok = flash::program(sector + off, buf.data, len);
    print<"write: program {} in {} us\n">(ok, u32(time::now() - t));
    auto back = noxx::Array<u8, len>();
    flash::read(sector + off, back.data, len);
    auto same = true;
    for(auto i = usize(0); i < len; i += 1) {
        same = same && back[i] == u8(i * 7 + 3);
    }
    flash::read(sector, buf.data, buf.size());
    print<"write: read back {}, outside ff {} {}\n">(same, all(buf.data, off, 0xff), all(buf.data + off + len, buf.size() - off - len, 0xff));
    // the old contents back
    t  = time::now();
    ok = flash::erase_sector(sector);
    print<"write: erase {} in {} us\n">(ok, u32(time::now() - t));
    ok = ok && flash::program(sector, saved.data, saved.size());
    flash::read(sector, buf.data, buf.size());
    print<"write: restored {} sum {08x}\n">(ok, sum(buf.data, buf.size()));
}
#endif
} // namespace

auto app_main() -> void {
    const auto s = flash::state();
    print<"sfc: con {08x} baud {08x} base {08x}\n">(s.sfc_con, s.sfc_baud, s.sfc_base);
    print<"spi0: con {08x} baud {08x} iomap_con1 {08x} port {}\n">(s.spi_con, s.spi_baud, s.iomap_con1, s.port);
    const auto ports = noxx::to_array<hw::port_flash::Regs*>({&PORTC_REGS, &PORTD_REGS});
    for(const auto* r : ports.data) {
        print<"port{}: out {04x} in {04x} dir {04x} die {04x} pu {04x} pd {04x} hd {04x}\n">(r == &PORTC_REGS ? 'c' : 'd', r->out, r->in, r->dir, r->die, r->pu, r->pd, r->hd);
    }
    print<"iomap: {08x} {08x} {08x} {08x} {08x} {08x}\n">(IOMAP_REGS.con0, IOMAP_REGS.con1, IOMAP_REGS.con2, IOMAP_REGS.con3, IOMAP_REGS.con4, IOMAP_REGS.con5);
    print<"id: {06x}\n">(flash::read_id());
    auto uid = noxx::Array<u8, flash::uid_size>();
    flash::read_uid(uid.data);
    print_hex("uid", 0, uid.data, uid.size());
    constexpr auto addrs = noxx::to_array<u32>({0, 0x1000, 0x75000, 0x76000, 0x77000, 0x7f000});
    for(const auto addr : addrs.data) {
        flash::read(addr, buf.data, 16);
        print_hex("read", addr, buf.data, 16);
    }
    const auto t = time::now();
    flash::read(0x75000, buf.data, buf.size());
    print<"read: 4 KiB in {} us, sum {08x}\n">(u32(time::now() - t), sum(buf.data, buf.size()));
    print<"state after: sfc con {08x} spi0 con {08x}\n">(flash::state().sfc_con, flash::state().spi_con);
#ifdef SFC_TEST_SECTOR
    check_write(SFC_TEST_SECTOR);
#endif
}
