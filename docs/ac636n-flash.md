# The flashed firmware on the AC636N

`make -f make/ac636n.mk CONFIG=configs/free3 ...` with `CONFIG_AC636N_FLASH` builds, besides the ram image,
`build/<board>/firmware-flash.elf` and `app.bin`. Based on hanlinyue-freex (its DESIGN.md §3.5, §4.1).

## Boot
The mask rom loads uboot from the flash, uboot jumps to `_start` at 0x1e00120 (the flash through the sfc, the app
area's entry) with its boot info in r0. `src/soc/ac636n/startup-flash.cpp`:
1. stacks (outside bss): the main stack (4 KiB, `sp`) and the interrupt stack (2 KiB, `ssp`, interrupts switch
   to it; one stack for both let interrupts overwrite the main stack's outer frames, session 006), the boot info copied, bss cleared, `.data` and `.data_code` (ram code,
   `gnu::section(".ram_code")` + `noinline`) copied, icfg bits 8-9 cleared (interrupts off as the sdk's
   startup.S), the rom's cli / sti nesting counter (0x31c84) zeroed (the sdk's `maskrom_init()` does that; the rom's
   p33 functions use it).
2. early boot (`src/soc/ac636n/boot.hpp`), before anything else:
   - PINR (the rom's 8 s long-press reset) from PB1 (k2) to the power button (`CONFIG_AC636N_PINR_KEY`)
   - the kept record `boot::Keep` at 0x31ac0 (survives resets): boots in a row that did not become healthy,
     and a request of the previous boot
   - with usb power: the boot key (`CONFIG_AC636N_BOOT_KEY` + power, both low twice), more than 3 unhealthy
     boots, or a download request → the rom's usb download mode (`boot::enter_download_mode()`, ram code:
     nvram boot state "usb soft key", soft reset)
   - watchdog 8 s
3. interrupts on (icfg bit 8, then sti), TIMER0, `app_main()`. `coop::idle` clears the watchdog (every 1 s),
   marks the boot healthy after 10 s and sleeps with the idle instruction until the next
   timer (TIMER1, at most 1 s). an interrupt that wakes a task calls `time::wake()`: set just before the idle
   instruction it skips it, during the sleep it ends TIMER1's period at once (the race of an interrupt after
   the runner looked at its events; the cap was 10 ms before for this).

The download mode is always entered from the next boot's early start-up: entered from the running firmware,
the rom's usb loader failed in freex (sessions 6-7). `boot::reset_to_download_mode()` stores the request and resets.

## Ways back into the download mode (usb connected)
- boot key: hold k3 (PA6), then hold the power button 8 s (PINR reset; both still held at the early boot)
- crash counter: the 4th boot after 3 that did not reach 10 s
- the firmware's request (`boot::reset_to_download_mode()`; apps/ac636n-flash-test: k1 + k2 held 2 s)

## Log
A cpu exception (irq 0-2) stores its registers (reti, rets, psr, sp, the debug unit's messages) in a record
after the result block (0x31810) and hangs until the watchdog resets; the next boot prints it to the log.

No console yet: the result block (`result.hpp`) is at 0x31000 in the flashed firmware and kept across resets.
From the download mode, before anything else (jl-uboot-tool's loader may use the ram):
```
make -f make/ac636n.mk CONFIG=... DEVICE=/dev/sdX log
```

## Writing
Only in the download mode, with `doas`. Into it from our firmware with `subprojects/freex/tools/fxctl.py download`
(or the ways above); from the vendor's stock firmware (4c4a:4155, a SCSI "UDISK" without medium) with
`tools/ac636n-enter.py`, which prints the download mode's disk:
```
DEV=$(doas /tmp/re-pico/venv/bin/python3 tools/ac636n-enter.py /dev/sdX)   # stock firmware only
make -f make/ac636n.mk CONFIG=... DEVICE=$DEV FLASH_DIR=var/flash/<name> flash
doas /tmp/re-pico/venv/bin/python3 /tmp/re-pico/jlut/jluboottool.py --device $DEV reset
```
`tools/ac636n-flash.sh`: two full dumps (compared), the image from the dump (`tools/ac636n-mkimage.py`: header
0-0x1000, chip key, cfg_tool.bin, reserved entries and resources from the dump; sfc encryption), the plan
(`tools/ac636n-flashplan.py`), write 0x1000-, erase up to freex's config store (2 sectors below
`CONFIG_AC636N_VM_START`), read back and compare. The header, the config store and the vm are not written.
The backups stay in `FLASH_DIR` (git ignored under var/). Going back: write the sectors that differ from a full
dump (`write ADDR FILE` of jl-uboot-tool erases first), or the freex firmware (its `fxctl download` then works
again). From the stock firmware (tested with the free3's V0.31) the bank 2 is erased; on the free3 our stores
(0x75000-) are in the stock vm, so the stock settings and pairings are lost once our firmware writes them.

Free3 backup before the first write: `var/dumps/free3-20261211-pre-p3/` (freex fw 0x0011, JieLi build).
Free2 backup before the first write: `var/dumps/free2-20261213-pre-p7/` (freex fw 0x0011, LLVM build).

Flash layout (both boards, `CONFIG_AC636N_VM_START` 0x77000): app 0x1000-, keyboard config A/B 0x75000 / 0x76000,
state A/B 0x77000 / 0x78000, ble A/B 0x79000 / 0x7a000, btif 0x7f000. On the free3 this is the stock vm area
(0x77000-0x7f000). On the free2 the stock vm is 0x7d000-0x7f000 and freex's config store 0x7b000 / 0x7c000;
both are above the keyboard's sectors and left alone. Its header (isd_config) still says vm 0x7d000; nothing
of ours reads it (raw flash access, no mapped reads of the stores).

## Raw flash access (`src/soc/ac636n/hal/flash.hpp`)
Reads, 4 KiB sector erases and page programs of the spi nor flash from the running firmware, after the jieli
sdk's `vm.c` (cpu.a bitcode) and the mask rom's own flash code (disassembled from a copy of the rom in ram):
- the sfc is stopped (wait for the cache, DSP CON bit 5, and SFC CON bit 31; SFC CON bit 0 off) and SPI0 talks to
  the flash on the same pins; then SPI0 off, SFC CON bit 0 on (what the rom's `sfc_resume(1)` does).
  Interrupts stay off and the code runs from ram for the whole operation (the handlers are in the flash).
- pins: clk PD0, do PD1, hold PC4, cs / di PD3 / PD2 (port a) or PC1 / PC2 (port b). The Free3 is port a.
  The sdk's `spi_get_port()` (IOMAP CON1 bit 5) tells the port; the rom's entry of that name reads IOMAP CON0
  bit 2 (SPI0's port), which the download mode leaves at port b. During the access: IOMAP CON0 bit 2 = the
  port, IOMAP CON1 bit 1 set (one data line; the rom pairs it with SPI0 CON bit 3 clear), cs an output, clk an
  output (the download mode leaves it an input), do / di / hold inputs with pull-ups. All of it is put back.
- SPI0: CON bit 5 (as the rom's flash init), BAUD 3; one byte: CON bit 12 = direction (1 in), write BUF, wait
  for bit 15, clear with bit 14.
- commands: 0x0b fast read, 0x06 + 0x20 sector erase, 0x06 + 0x02 page program, 0x05 status (busy bit 0),
  0x9f jedec id, 0x4b unique id (4 dummy bytes, 16 bytes). With the sfc in a continuous read mode (SFC CON
  bits 8-11 = 6 or 7: dual / quad io with the mode byte 0xa0) the flash is taken out of it first (0xff bytes)
  and put back after (one read with 0xa0), as the sdk does; not seen on the Free3 yet.
- the reads are raw (no sfc decryption). The sfc cache is not dropped, written ranges are not read mapped.

Measured on the Free3 (download mode, `apps/ac636n-sfc-test`): jedec id 0xcd7013 (512 KiB), unique id
`43 31 32 30 37 30 36 2e ...` (the first 8 bytes in hex are the usb serial number, as the sdk), SFC CON
0x01580034 (mode 0, the sfc off until the rom resumes it), SPI0 BAUD 0, IOMAP CON0 0x0200000f. A 4 KiB
read takes 8.6 ms, a sector erase 3 ms, 300 bytes of page program 2.6 ms; reads match a dump from the rom.
Booted from the flash (uboot's setting): SFC CON 0x802802b5 (mode 2, dual output, not continuous).

## Tools (from hanlinyue-freex)
- `tools/ac636n-lldlink.py`: ld.lld with the calls between the flash, ram and rom that reach through the 32 MiB
  wrap accepted (the 4-byte call reaches ±4 MiB)
- `tools/ac636n-elf2app.py`: `.text` + `.data` + `.data_code`, checks the entry point and that no other section needs loading
- `tools/ac636n-mkimage.py`, `tools/ac636n-flashplan.py`

## Measured on the Free3 (session 005, apps/ac636n-flash-test)
- uboot's r0: 0x31f08 (in the vector table area), words `0x31f20 0x1020 0x1e00000 0x58284c ...`
  (flash head, app area offset, sfc base, chip key 0x284c).
- clocks as uboot leaves them = the rom's download mode: pll 192 MHz / 4, sys = hsb = lsb = 48 MHz
  (clk_con0 0x1c3, clk_con2 0xce0, pll_con 0x3440002b). not changed by the firmware.
- PINR 0x0531 after the early boot (PA5), watchdog 0x1d (8 s).
- idle: 99 % of 15 s asleep with the 10 ms cap (~105 wake-ups / s).
- the result block (0x31000) and the record (0x31ac0) survive chip_reset, the PINR reset and the way into
  the download mode; jl-uboot-tool's loader works after each way in (crash counter, request, boot key).
