# AC636N power: ADC, USB power, charger, soft-off

`src/soc/ac636n/hal/adc.{hpp,cpp}` and `hal/power.{hpp,cpp}`, used by `apps/keyboard/power.cpp`.
Sources: the sdk's `cpu/br25/adc_api.c` and `charge.c`, the ir of `cpu.a` (`power_hw.c`, `power_wakeup.c`,
`p33.c`, `efuse.c`, `power_port.c`, `gpio.c`), and hanlinyue-freex (DESIGN.md §2, §11) for the board.
Register names are the sdk's `P3_*` (`hal/p33.hpp`). Checked on the Free3 (session 009) from ram.

## ADC
- `ADC CON`: bits 0-2 clock divider (`0b110` = /96), bit 4 enable, bit 5 interrupt enable, bit 6 start
  (also clears the pending bit), bit 7 pending, bits 8-11 channel, bits 12-15 start-up delay (x 8 clocks).
  `ADC RES`: 10 bits. Polled, no interrupt.
- channels 0-14 are pins (`AD_CH_PA0` ... `AD_CH_DM`; 9 = PB7), 15 is the mux. Pins: input, DIE off, no pulls.
- PMU mux: `P3_ANA_CON4` bit 0 on, bits 1-3: 0 VBG, 1 VDC13, 2 SYSVDD, 3 VTEMP, 4 PROGF, 5 VBAT/4, 6 LDO5V/4,
  7 WVDD. **`P3_ANA_CON2` bit 1 must be set first** (`adc_pmu_detect_en()`), else VBG reads 1.
- Timing at /96 in the rom's clocks: ~800 us for the first result after enabling (start-up delay), then
  ~330 us per sample.
- Volts: `raw * vbg_mv / raw_vbg`, `vbg_mv = 1168 +- 3.2 * steps` (trim bits 0-4 steps, bit 5 sign = below).
- Free3, USB power, charger off: VBG 356, VBAT 312 (4092 mV untrimmed), LDO5V 380 (4984 mV), WVDD 336.
  freex at the same time: 4148 mV, so the band gap trim is about +5 steps.

## Trims
uboot passes `struct boot_info` in r0 (`startup-flash.cpp` copies 24 bytes); offset 12 u16 chip id,
offset 14 u16 trim: bits 0-3 the charger step that gives 4.202 V (0xf: untrimmed), bits 4-9 the VBG trim.
The Free3: chip id 0x284c, trim 0x58 (step 8, VBG +5 steps = 1184 mV; then VBAT 4148 mV as freex).
The ram run has no boot info: untrimmed. The efuse (`p33_rd_page()`: `P3_EFUSE_CON0` = page << 6,
`P3_EFUSE_CON1` = byte << 2 | 0x82, 50 us, `P3_EFUSE_RDAT`) of the Free3: pages 0 / 2 `7f858dc6`,
pages 1 / 3 `adff284c` (0x284c = the chip key); where uboot takes the trim from is not known yet.

## USB power (LDO5V)
- `P3_LDO5V_CON` / `P3_LVCMP_CON`: bit 0 enable, bit 1 edge (1 = falling), bit 3 edge wake-up enable,
  bit 4 (LVCMP) comparator against VBAT, bit 5 level, bit 6 clear pending. LDO5V level = above the plug-out
  level (~0.6 V); LVCMP level = `bit 5 ^ bit 1` = LDO5V above VBAT.
- `charge_init()`: no 100k load (`P3_L5V_CON0` bit 0), both enabled with rising edges and edge wake-up.
- The sdk's `ldo5v_detect()` (polled here): LVCMP 100 ms = in, LDO5V low 240 ms = out, else 100 ms = keep.

## Charger
- `P3_CHG_CON0` bit 0 on, bit 1 band gap; `P3_CHG_CON1` bits 0-3 full voltage step (8 = 4.202 V nominal;
  `full_table` 3869 ... 4567 mV), bits 4-7 current (20 mA steps from 20, 14 = 300 mA); `P3_CHG_CON2` bits
  4-6 end-of-charge current (7 = 30 mA); `P3_CHG_READ` bit 0 full flag; `P3_CHG_WKUP` the full flag as a
  wake-up source (bits 0/1 level / edge detect, 2-3 source, 4 enable, 5 edge, 6 clear).
- The rom's download mode leaves `CHG_CON0` = 3 (charging) after a freex boot.
- "Full" (the sdk's `charge_full_detect()`): flag, LVCMP, LDO5V > 4.5 V, VBAT >= full - 100 mV.
- The chip runs from VBAT only; freex's top-up (VBAT < 4050 mV for 60 s after "full") is kept.

## Soft-off
`power::soft_off()` is the sdk's `power_set_soft_poweroff()` with freex's settings (LDO15 mode, no timed
wake-up, no virtual rtc), in this order:
1. charger off and its wake-up disarmed (**its level wakes the chip at once while the flag is high**)
2. `P3_ANA_CON0 |= 4` (`power_set_mode(PWR_LDO15)`), every pin an input without pulls / DIE / DIEH except
   the flash (PD0, PD1, PD4; port a PD2, PD3; port b PC1, PC2), the wake-up pins and kept outputs; usb
   dp / dm the same (`USB_IO CON0`: io mode, dir bits 2-3, pulls 4-7, die 9-10, dieh 13-14)
3. RTC `0xa5` = 0; port wake-ups (below); `P33 RTC_CON |= 0x10`; LDO5V / LVCMP edges = the current level
   inverted (plug-out wakes while plugged in, plug-in otherwise), pending cleared
4. the p33 sequence of `__hw_enter_soft_poweroff()` (see `power.cpp`), wake-up pending cleared; if the
   LDO5V edge does not fit its level, reset (`P3_PR_PWR |= 0x10`)
5. from ram: `close_all_analog()`, `close_flash()` (sfc off, flash pins released, PD4 low for ~100 us),
   peripheral controls cleared, `P3_ANA_LAT` = 0xff, `P3_WKUP_CPND` = 0xff, `P33 PMU_CON |= 0x10`,
   `CLOCK PWR_CON |= 4`; repeated, after 100 tries reset.

Port wake-up n (0-7): the pin as input with pull-up and DIEH, `P3_WKUP_EDGE` bit n (falling),
`P3_WKUP_CPND`, `P3_WKUP_EN`, `P3_WKUP_FLEN` bit n, `P3_PORT_SEL1n` bits 0-5 = port * 16 + pin (sel10 is
also the PINR pin: keep wake-up 0 on the PINR pin), `P3_PORT_FLT` bits 0-2 = 7 (2 ms).
At boot, `P3_WKUP_SRC` / `P3_WKUP_PND` / `P3_WKUP_SUB` tell the source (src bit 1 port, bit 3 sub: LDO5V /
LVCMP); `power::init()` keeps them and turns the port wake-ups off.

While running, the same port wake-ups (and the LDO5V / LVCMP edges of `init()`) are an interrupt
(`power::wake_irq_enable()`, the sdk's `power_wakeup_init()` / `wakeup_irq_handler()`): irq 10, enabled by
`P33 RTC_CON` bit 4; bit 0 = a p33 wake-up pending. The handler clears every source of `P3_WKUP_SRC`:
port (`P3_WKUP_CPND` = `P3_WKUP_PND`), sub (`P3_WKUP_SUB` bit 0 LVCMP, 1 LDO5V, 2 L5DEM: their pending clear
bit 6), charger (src bit 6: `P3_CHG_WKUP` pending clear, level / edge detection off, as the sdk), and
`RTC_CON` bits 5-7 by bits 13-15. The keyboard uses it to leave its slow idle scan (checked flashed: every
key press after 2-4 s idle reached the host, plugging in woke it).

A wake-up boot does not reset the p33 domain: **`P3_ANA_LAT` stays 0xff and the adc reads 0 on every
channel** until it is cleared (the sdk's `power_wakeup_init()` writes 0). `power::init()` clears it and
ANA_CON1 bits 3-5 (as `power_init()`). Other p33 registers the soft-off changed (ANA_CON0 bit 7,
PMU_CON0/1/4, LP_PRP / STB) stay as they are; nothing was seen to depend on them.

Checked on the Free3 (ram run and flashed): off by the power button and by the idle time without USB, woken
by a key and by plugging in; off by the protocol with USB, stays off until unplugged. A wake-up boots the
flash.
