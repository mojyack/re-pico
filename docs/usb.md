# USB device

`CONFIG_USB` (docs/board-config.md): a full-speed device with a cdc-acm function (`CONFIG_USB_CDC`) and a hid
function (`CONFIG_USB_HID`). The api for the app is `src/hal/usb.hpp`.

## Layers
- `src/usb/device.cpp` (soc independent): descriptors, standard requests, the cdc and hid class requests, the
  cdc ring buffers (rx 512, tx 512 bytes) and the hid report sending. Configuration descriptor:
  - device class ef/02/01 (interface association), bcdUSB 1.1, ep0 64 bytes, bus powered 100 mA, a serial string
    from the soc with `CONFIG_USB_SERIAL`.
  - cdc: IAD, interface 0 (acm, notification ep 0x81 interrupt 8 bytes, unused), interface 1 (data, ep 0x02 /
    0x82 bulk 64). Line coding is stored and reported only. A transfer that ends with a full packet gets a zero
    length packet (the host's cdc-acm reads larger urbs and would hold the last packet back).
  - hid: interface 2 (cdc enabled) or 0, no boot subclass, ep 0x83 interrupt 64 bytes, 1 ms. The app defines
    `usb::hid::report_descriptor()` and `get_report()` (called in the usb interrupt); set_report's data is
    acknowledged and dropped.
  - endpoints are opened at SET_CONFIGURATION (data toggles reset there), not at bus reset.
  - cdc rx flow control: a received packet stays in the controller (the host is naked) while the ring has less
    than 64 bytes free; `usb::read()` takes it later.
- `src/usb/port.hpp`: the boundary. The soc driver implements `usb::port::*` (controller on/off, ep0 answers,
  endpoint open from its descriptor / write / read, interrupt masking) and calls
  `usb::core::*` from its interrupt (bus reset, setup packet, ep0 out data, packet sent, packet received). Every
  setup packet gets exactly one ep0 answer (`ep0_reply`, `ep0_receive`, `ep0_ack`, `ep0_stall`).
- drivers: `src/soc/rp2040/hal/usb.cpp`, `src/soc/ac636n/hal/usb.cpp`.

## AC636N controller
A Mentor MUSB core behind an indirect register port, with a dma buffer per endpoint instead of fifos. Read from
the sdk's `cpu.a` (usb.c, usb_phy.c, usb_setup.c, gpio.c; llvm ir) and the register header `asm/usb.h`.
- `USB_CON0` (0x1e1800): bit 0 phy on, 2 core reset release (the core registers only work with it), 3 tm1, 4 cid,
  5 vbus, 11 core interrupt enable, 14 sie pending, 16 / 17 dm / dp line state, 19 + n endpoint n disabled.
- `USB_CON1`: the core registers. Write: `addr << 8 | data`; read: `addr << 8 | 0x4000`; then `csync` and wait for
  bit 15, the data is in bits 0-7.
- `EPn_CNT` (0x1e1808 + 4n): length of the next in packet. `EP0_ADR`: ep0 buffer (64 bytes, in and out).
  `EPn_TADR` / `EPn_RADR` (n = 1..4, 0x1e1820 / 0x1e1824 + 8 (n - 1)): in / out buffers.
- `USB_IO_CON0` (0x1e5100): the dp / dm pads (out, input enable, pull-ups and downs, digital input, io mode).
  The dp pull-up is set at init next to the core's soft connect.
- usb clock: `CLK_CON1` bits 0-1 = 0 (pll 48 MHz). irq 9 (`USB_CTRL`).
- core registers (index: endpoint of 16-27): 0 faddr, 1 power (0x40 soft connect), 2/3 intr tx, 4/5 intr rx,
  6 intr usb (1 suspend, 2 resume, 4 reset), 7-11 their enables, 12/13 frame, 14 index, 16 tx maxp,
  17/18 csr0 / tx csr, 19 rx maxp, 20/21 rx csr, 22/23 count0 / rx count. Interrupt flags clear on read.
- init (the sdk's usb_g_sie_init + usb_slave_init + usb_device_init): pads (digital input on, io mode off, sr),
  con0 phy on then reset release | tm1 | cid | vbus, dp pull-up, power = soft connect, con0 core interrupt
  enable, ep0 buffer (also the out buffer of ep1-4 until opened), interrupt enables: usb reset, tx ep0.
- ep0 (csr0): setup = rx pkt rdy, 8 bytes in the ep0 buffer. Then 0x40 (serviced rx pkt rdy) and in packets
  with 0x02 (tx pkt rdy) or 0x0a (+ data end) for the last; 0x48 for a request without data or after the out
  data stage; 0x60 stall. A new address is written to faddr at the next ep0 interrupt (after the status stage).
- endpoints: tx maxp / rx maxp 0xff (as the sdk), tx csr 0x48 / rx csr 0x90 (clear toggle, flush) at open.
  in: copy to the buffer, `EPn_CNT`, tx csr | 1, an interrupt when sent. out: an interrupt with rx pkt rdy,
  rx count, copy, then rx csr = `(csr & ~0x175) | 0x10` releases the buffer. Single buffered (the sdk double
  buffers bulk endpoints in software: rx buffers at +0 / +68, tx at +0 / +64).
- measured on the free3: configured 0.4 s after the start (ram run and flashed); cdc echo of 512-byte freex
  protocol frames 111-117 KiB/s both ways; hid keyboard reports, unplug / replug re-enumerates.
