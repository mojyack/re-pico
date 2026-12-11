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
   marks the boot healthy after 10 s and sleeps with the idle instruction (TIMER1 wakes it after at most 10 ms).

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
Only in the download mode, with `doas`:
```
make -f make/ac636n.mk CONFIG=... DEVICE=/dev/sdX FLASH_DIR=var/flash/<name> flash
doas /tmp/re-pico/venv/bin/python3 /tmp/re-pico/jlut/jluboottool.py --device /dev/sdX reset
```
`tools/ac636n-flash.sh`: two full dumps (compared), the image from the dump (`tools/ac636n-mkimage.py`: header
0-0x1000, chip key, cfg_tool.bin, reserved entries and resources from the dump; sfc encryption), the plan
(`tools/ac636n-flashplan.py`), write 0x1000-, erase up to freex's config store (2 sectors below
`CONFIG_AC636N_VM_START`), read back and compare. The header, the config store and the vm are not written.
The backups stay in `FLASH_DIR` (git ignored under var/). Going back: write a full dump, or the freex
firmware (its `fxctl download` then works again).

Free3 backup before the first write: `var/dumps/free3-20261211-pre-p3/` (freex fw 0x0011, JieLi build).

## Tools (from hanlinyue-freex)
- `tools/ac636n-lldlink.py`: ld.lld with the calls between the flash, ram and rom that reach through the 32 MiB
  wrap accepted (the 4-byte call reaches ±4 MiB)
- `tools/ac636n-elf2app.py`: `.text` + `.data` + `.data_code`, checks the load addresses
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
