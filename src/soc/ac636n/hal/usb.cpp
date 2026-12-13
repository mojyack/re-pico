// usb device controller (mentor musb behind USB_CON1, endpoint dma buffers), under the core of
// src/usb/device.cpp. the sequences follow the sdk's cpu.a (usb.c, usb_phy.c, usb_setup.c).
#include <hal/usb.hpp>
#include <noxx/array.hpp>
#include <noxx/math.hpp>
#include <noxx/platform.hpp>
#include <usb/port.hpp>

#include "../hw/clock.hpp"
#include "../hw/usb-io.hpp"
#include "../hw/usb.hpp"
#include "../irq.hpp"
#include "flash.hpp"
#include "time.hpp"

namespace usb::port {
namespace {
namespace musb = hw::usb::musb;

constexpr auto max_packet = usize(64);
constexpr auto max_ep     = 4;
constexpr auto priority   = u8(1);

alignas(4) auto ep0_dma = noxx::Array<u8, max_packet>();
alignas(4) auto tx_dma  = noxx::Array<noxx::Array<u8, max_packet>, max_ep>();
// the sdk keeps 68 bytes per rx buffer
alignas(4) auto rx_dma = noxx::Array<noxx::Array<u8, max_packet + 8>, max_ep>();

enum class Ep0State : u8 {
    Idle,
    TxData,
    RxData,
};

auto ep0_state      = Ep0State::Idle;
auto ep0_in_buf     = noxx::Span<const u8>();
auto ep0_in_zlp     = false;
auto ep0_out_buf    = noxx::Span<u8>();
auto ep0_out_len    = usize(0);
auto pending_addr   = i16(-1);
auto intr_tx_enable = u16(0);
auto intr_rx_enable = u16(0);

auto csync() -> void {
    asm volatile("csync" ::: "memory");
}

// core registers: interrupts masked or in the interrupt
auto core_write(const u8 addr, const u8 data) -> void {
    if(!(USB_REGS.con0 & hw::usb::con0::usb_nrst)) {
        return;
    }
    USB_REGS.con1 = u32(addr) << 8 | data;
    csync();
    for(auto n = 20000; n > 0 && !(USB_REGS.con1 & hw::usb::con1::ack); n -= 1) {
    }
}

auto core_read(const u8 addr) -> u8 {
    if(!(USB_REGS.con0 & hw::usb::con0::usb_nrst)) {
        return 0;
    }
    USB_REGS.con1 = u32(addr) << 8 | hw::usb::con1::read;
    csync();
    for(auto n = 20000; n > 0 && !(USB_REGS.con1 & hw::usb::con1::ack); n -= 1) {
    }
    return u8(USB_REGS.con1);
}

auto write_csr0(const u8 value) -> void {
    core_write(musb::index, 0);
    core_write(musb::csr0, value);
}

auto read_csr0() -> u8 {
    core_write(musb::index, 0);
    return core_read(musb::csr0);
}

auto write_intr_enables() -> void {
    core_write(musb::intr_tx1e, u8(intr_tx_enable));
    core_write(musb::intr_tx2e, u8(intr_tx_enable >> 8));
    core_write(musb::intr_rx1e, u8(intr_rx_enable));
    core_write(musb::intr_rx2e, u8(intr_rx_enable >> 8));
}

auto ep_cnt(const u32 n) -> v32& {
    return (&USB_REGS.ep0_cnt)[n];
}

auto ep_tadr(const u32 n) -> v32& {
    return (&USB_REGS.ep1_tadr)[(n - 1) * 2];
}

auto ep_radr(const u32 n) -> v32& {
    return (&USB_REGS.ep1_radr)[(n - 1) * 2];
}

auto ep0_tx_next() -> void {
    namespace bits = musb::csr0_bits;
    const auto len = noxx::min(ep0_in_buf.size(), max_packet);
    noxx::memcpy(ep0_dma.data, ep0_in_buf.data, len);
    ep_cnt(0)  = len;
    ep0_in_buf = ep0_in_buf.subspan(len);
    // a full last packet is followed by a zero length one when the host asked for more
    const auto last = ep0_in_buf.size() == 0 && !(ep0_in_zlp && len == max_packet);
    if(last) {
        ep0_state = Ep0State::Idle;
    }
    write_csr0(last ? bits::tx_pkt_rdy | bits::data_end : bits::tx_pkt_rdy);
}

auto ep0_isr() -> void {
    namespace bits = musb::csr0_bits;
    // the status stage of set_address is done
    if(pending_addr >= 0) {
        core_write(musb::faddr, u8(pending_addr));
        pending_addr = -1;
    }
    const auto csr = read_csr0();
    if(csr & bits::sent_stall) {
        write_csr0(0);
        ep0_state = Ep0State::Idle;
        return;
    }
    if(csr & bits::setup_end) {
        write_csr0(bits::serviced_setup_end);
        ep0_state = Ep0State::Idle;
    }
    switch(ep0_state) {
    case Ep0State::Idle:
        if(csr & bits::rx_pkt_rdy) {
            auto packet = SetupPacket();
            noxx::memcpy(&packet, ep0_dma.data, sizeof(packet));
            core::setup(packet);
        }
        break;
    case Ep0State::TxData:
        if(!(csr & bits::tx_pkt_rdy)) {
            ep0_tx_next();
        }
        break;
    case Ep0State::RxData:
        if(csr & bits::rx_pkt_rdy) {
            const auto len = noxx::min<usize>(core_read(musb::count0), ep0_out_buf.size() - ep0_out_len);
            noxx::memcpy(ep0_out_buf.data + ep0_out_len, ep0_dma.data, len);
            ep0_out_len += len;
            if(ep0_out_len == ep0_out_buf.size() || len < max_packet) {
                core::ep0_received(ep0_out_len);
            } else {
                write_csr0(bits::serviced_rx_pkt_rdy);
            }
        }
        break;
    }
}

[[gnu::interrupt]] auto usb_isr() -> void {
    time::wake(); // the events below wake tasks
    // clear on read
    const auto intr_usb = core_read(musb::intr_usb);
    const auto intr_tx  = u16(core_read(musb::intr_tx1) | core_read(musb::intr_tx2) << 8) & intr_tx_enable;
    const auto intr_rx  = u16(core_read(musb::intr_rx1) | core_read(musb::intr_rx2) << 8) & intr_rx_enable;
    if(intr_usb & musb::intr_usb_bits::reset) {
        ep0_state      = Ep0State::Idle;
        pending_addr   = -1;
        intr_tx_enable = 1; // ep0
        intr_rx_enable = 0;
        write_intr_enables();
        core_write(musb::faddr, 0);
        core::bus_reset();
        return;
    }
    if(intr_tx & 1) {
        ep0_isr();
    }
    for(auto n = 1u; n <= max_ep; n += 1) {
        if(intr_tx & (1u << n)) {
            core::tx_done(u8(0x80 | n));
        }
        if(intr_rx & (1u << n)) {
            core::rx_ready(u8(n));
        }
    }
}

// usb_sie_close
auto sie_close() -> void {
    USB_REGS.con0    = 0;
    USB_REGS.con1    = 0;
    USB_IO_REGS.con0 = 0x0c;
}
} // namespace

auto init() -> void {
    namespace con0 = hw::usb::con0;
    namespace io   = hw::usb_io::con0;

    irq::uninstall(irq::index::usb_ctrl);
    // usb clock: pll 48 MHz (CLK_CON1 bits 0-1, as the sdk's clock_init)
    CLOCK_REGS.clk_con1 = CLOCK_REGS.clk_con1 & ~u32(3);
    // detached for a while: the host sees a previous device (the rom's) go
    sie_close();
    time::delay(50'000);

    // usb_g_sie_init
    USB_IO_REGS.con0 = USB_IO_REGS.con0 | io::dp_die | io::dm_die;
    USB_IO_REGS.con0 = USB_IO_REGS.con0 & ~io::io_mode;
    USB_IO_REGS.con0 = USB_IO_REGS.con0 | io::sr;
    USB_REGS.con0    = USB_REGS.con0 & ~(con0::phy_on | con0::usb_nrst | con0::cid | con0::vbus | con0::sie_pnd);
    USB_REGS.con1    = 0;
    USB_REGS.con0    = USB_REGS.con0 | con0::phy_on;
    USB_IO_REGS.con0 = USB_IO_REGS.con0 & ~(io::dp_pd | io::dm_pd | io::dp_pu | io::dm_pu);
    USB_IO_REGS.con0 = USB_IO_REGS.con0 | io::dp_pu;
    USB_REGS.con0    = USB_REGS.con0 | con0::usb_nrst | con0::tm1 | con0::cid | con0::vbus;

    // usb_slave_init
    core_write(musb::power, musb::power_bits::soft_conn);
    core_write(musb::intr_usbe, 0);
    intr_tx_enable = 0;
    intr_rx_enable = 0;
    write_intr_enables();
    USB_REGS.con0 = USB_REGS.con0 | con0::sieie;

    // usb_device_init: the rx buffers of the endpoints point to ep0's until they are opened
    USB_REGS.ep0_adr = u32(ep0_dma.data);
    for(auto n = 1u; n <= max_ep; n += 1) {
        ep_radr(n) = u32(ep0_dma.data);
    }
    ep0_state    = Ep0State::Idle;
    pending_addr = -1;
    core_write(musb::intr_usbe, musb::intr_usb_bits::reset);
    intr_tx_enable = 1;
    write_intr_enables();
    irq::install(irq::index::usb_ctrl, priority, usb_isr);
}

auto deinit() -> void {
    irq::uninstall(irq::index::usb_ctrl);
    sie_close();
}

auto lock() -> void {
    irq::disable();
}

auto unlock() -> void {
    irq::enable();
}

auto ep0_reply(const noxx::Span<const u8> data, const bool zlp) -> void {
    write_csr0(musb::csr0_bits::serviced_rx_pkt_rdy);
    ep0_state  = Ep0State::TxData;
    ep0_in_buf = data;
    ep0_in_zlp = zlp;
    ep0_tx_next();
}

auto ep0_receive(const noxx::Span<u8> buf) -> void {
    ep0_state   = Ep0State::RxData;
    ep0_out_buf = buf;
    ep0_out_len = 0;
    write_csr0(musb::csr0_bits::serviced_rx_pkt_rdy);
}

auto ep0_ack() -> void {
    ep0_state = Ep0State::Idle;
    write_csr0(musb::csr0_bits::serviced_rx_pkt_rdy | musb::csr0_bits::data_end);
}

auto ep0_stall() -> void {
    ep0_state = Ep0State::Idle;
    write_csr0(musb::csr0_bits::serviced_rx_pkt_rdy | musb::csr0_bits::send_stall);
}

auto set_address(const u8 address) -> void {
    pending_addr = address;
}

// usb_g_ep_config (single buffered) + usb_enable_ep
auto ep_open(const EndpointDescriptor& desc) -> void {
    const auto n = u32(desc.bEndpointAddress & 0x0f);
    if(n == 0 || n > max_ep) {
        return;
    }
    core_write(musb::index, u8(n));
    if(desc.bEndpointAddress & 0x80) {
        ep_tadr(n) = u32(tx_dma[n - 1].data);
        core_write(musb::tx_maxp, 0xff); // as the sdk (1023 truncated)
        core_write(musb::csr0, u8(musb::tx_csr_bits::clr_data_tog | musb::tx_csr_bits::flush_fifo));
        core_write(musb::tx_csr2, 0);
        intr_tx_enable |= u16(1 << n);
    } else {
        ep_radr(n) = u32(rx_dma[n - 1].data);
        core_write(musb::rx_maxp, 0xff);
        core_write(musb::rx_csr1, u8(musb::rx_csr_bits::clr_data_tog | musb::rx_csr_bits::flush_fifo));
        core_write(musb::rx_csr2, 0);
        intr_rx_enable |= u16(1 << n);
    }
    write_intr_enables();
    USB_REGS.con0 = USB_REGS.con0 & ~hw::usb::con0::ep_disable(n);
}

auto ep_write(const u8 address, const noxx::Span<const u8> data) -> void {
    const auto n   = u32(address & 0x0f);
    const auto len = noxx::min(data.size(), max_packet);
    noxx::memcpy(tx_dma[n - 1].data, data.data, len);
    ep_cnt(n) = len;
    core_write(musb::index, u8(n));
    const auto csr = u16(core_read(musb::csr0) | core_read(musb::tx_csr2) << 8);
    core_write(musb::csr0, u8(csr | musb::tx_csr_bits::tx_pkt_rdy));
    core_write(musb::tx_csr2, u8(csr >> 8));
}

auto ep_read(const u8 address, const noxx::Span<u8> buf) -> usize {
    const auto n = u32(address & 0x0f);
    core_write(musb::index, u8(n));
    const auto csr = u16(core_read(musb::rx_csr1) | core_read(musb::rx_csr2) << 8);
    if(!(csr & musb::rx_csr_bits::rx_pkt_rdy)) {
        return 0;
    }
    const auto count = usize(core_read(musb::count0) | core_read(musb::rx_count2) << 8);
    const auto len   = noxx::min(noxx::min(count, buf.size()), max_packet);
    noxx::memcpy(buf.data, rx_dma[n - 1].data, len);
    // release the buffer as the sdk's usb_g_ep_read
    const auto next = u16((csr & ~u16(0x175)) | musb::rx_csr_bits::flush_fifo);
    core_write(musb::rx_csr1, u8(next));
    core_write(musb::rx_csr2, u8(next >> 8));
    return len;
}
} // namespace usb::port

namespace usb {
auto disconnect() -> void {
    const auto lock = irq::Lock();
    port::core_write(port::musb::power, 0);
    USB_IO_REGS.con0 = USB_IO_REGS.con0 & ~hw::usb_io::con0::dp_pu;
}
} // namespace usb

#if CONFIG_USB_SERIAL
namespace usb {
namespace {
// the first 8 bytes of the flash's unique id in hex (as the jieli sdk), read once
auto serial = noxx::Array<char, 1 + 8 * 2>();
} // namespace

auto serial_number() -> const char* {
    if(serial[0] == '\0') {
        auto uid = noxx::Array<u8, flash::uid_size>();
        flash::read_uid(uid.data);
        constexpr auto hex = "0123456789ABCDEF";
        for(auto i = 0; i < 8; i += 1) {
            serial[i * 2]     = hex[uid[i] >> 4];
            serial[i * 2 + 1] = hex[uid[i] & 0xf];
        }
        serial[16] = '\0';
    }
    return serial.data;
}
} // namespace usb
#endif
