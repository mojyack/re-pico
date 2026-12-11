# AC636N: the mask rom's state in the download mode

Read inside `ram_entry` (during the rom's `FB 08` call) by `apps/ac636n-rom-state` (session 004), and measured
by `apps/ac636n-hal-test`. Both apps need a config with their `CONFIG_APP`.

## Core
- `icfg` = `0x01090700`: bit 9 (interrupt enable) is set, the firmware is called with interrupts on.
  The sdk's startup clears bits 8-9.
- `sp` 0x11038, `ssp` 0x10ca0, `usp` 0x11070, `psr` 2. The call does not come from an interrupt handler.
- The rom's cli / sti nesting counter is at 0x31c84 (`local_irq_disable` 0x112a20 / `local_irq_enable`
  0x112a2e, entry list stubs 0x117d44 / 0x117d40). Its p33 functions use them.

## Interrupts
- Vector table at 0x31f00 (the sdk's `IRQ_MEM_ADDR`), 64 words, written by the rom's `HWI_Install` (0x115fb0).
- ICFG0..7 (0x10f100 + 4 * (irq / 8)): 4 bits per irq, bit 0 enable, bits 1-3 priority.
- The rom installs two:
  - irq 7 (TIMER3): `tmr3_isr` 0x117350, priority 0. `check_usb_sof` (clock calibration against the usb sof).
    TIMER3 is stopped (CON = 0) but the enable bit stays set.
  - irq 9 (USB_CTRL): `usb_device_isr` 0x115a50, priority 1. **The rom's usb (the download protocol) runs on it.**
- The other entries (except 0-2) are uninitialized. ICFG0 = 0x10000000, ICFG1 = 0x30, the rest 0.
- TIMER0/1/2/4/5 are unused (CON = 0). A TIMER1 interrupt (priority 0) works next to the rom's usb.

## Timers
- TIMERx CON bits 0-1: mode (1 = count up to PRD). bits 2-3: source, 0 = lsb (48 MHz = sys in this mode),
  1 = io input, 2 = osc 24 MHz, 3 = 18 MHz. bits 4-7: divider as the sdk's irflt.c table
  (0 /1, 1 /4, 2 /16, 3 /64, 4 /2, 5 /8, 6 /32, 7 /128, +8 for * 256). bit 14 clears bit 15 (pending).
- CNT and PRD are 32 bits. At PRD the counter goes back to 0 and sets pending.
- osc / 8 against 3000 usb frames: +33 ppm.
- The usb frame number: the rom's `musb_read_usb` (0x1151e6) with index 0x0c (low byte) and 0x0d (high 3 bits).
  The high byte is not latched with the low one, count the low byte only.

## Clocks (CLOCK_BASE 0x1e0000, fields of the sdk's asm/clock_hw.h)
- clk_con0 0x1c3: rc on, rch on, osc in = bt osc, main clock = pll.
- clk_con2 0xce0: pll_sys_sel = pll 192M, pll_sys_div = 8 (/1 x4) → sys 48 MHz. alnk on.
- sys_div 0: hsb and lsb = sys = 48 MHz (TIMER source 0 measures 48 MHz).
- clk_con1 0x80000000: usb and uart clocks from pll 48M.
- pll_con 0x3440002b: enabled, out of reset, divn 10, reference bt osc. pll_con1 0x3f8030ee, pll_con2 4.
- Not changed by the firmware yet: the rom's usb runs on the pll.

## P33
- WDT_CON (0x80) = 0x1c: enabled (bit 4), timeout 0xc = 4 s. bit 6 clears, bit 5 selects the interrupt instead of
  the reset (the sdk's wdt.c). Setting 1 s and clearing every 200 ms for 2.4 s works, the setting is restored.
- PINR_CON (0x94) = 0x31 (PB1 held for 8 s resets).
- Other values (named registers of the sdk's p33.h):
```
00: 77 00 98 00 00 46 0b 00 00 19 00 00 00 00 00 00
10: 00 0d 40 00 00 04 00 20 80 04 03 08 00 00 00 00
30: 80 80 00 00 00 00 00 00 00 00 00 00 00 00 00 00
70: 00 bf 00 00 00 07 00 00 00 00 00 00 00 00 00 00
90: 00 00 00 ff 31 00 80 dd 00 00 00 00 00 00 00 00
a0: 08 31 20 00 00 00 00 00 00 00 00 00 03 00 00 00
b0: 00 8c ff 00 00 00 00 00 00 00 00 00 00 00 00 00
c0: 11 13 11 06 13 21 20 1b 00 00 00 00 00 00 00 00
```

## Ports
- In this mode ports A and B are inputs with the digital input on (DIR = DIE = 0xffff), pull-ups only on PB1
  (PINR). OUT is 0.
- DIR bit = 1 is input. IN follows the pulls on an input. An output reads 0 in IN even when it drives high
  (PB2, the led power; the stock firmware and freex light the leds with it).
- Free3 keys (PA5, PB3, PB1, PA6) read 1 with the pull-up when released.
