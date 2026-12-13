# Running from ram on the AC636N (mask rom download mode)

The ac636n firmware (`make -f make/ac636n.mk CONFIG=configs/free3`) is not written to the flash yet. It is run
from ram by the mask rom's usb download mode (usb msd "UBOOT1.00"), whose scsi vendor commands write memory
(`FB 06`), read memory (`FD 07`) and call an address (`FB 08`). Transfers are scrambled with the rom's
CrcDecode cipher. `tools/ac636n-ram.py` uses only these three commands; it never writes or erases the flash.

## Host setup (disposable, in /tmp/re-pico)
`tools/ac636n-ram.py` imports kagaimiq/jl-uboot-tool (scsi access, the rom protocol and the cipher).
It is not kept in this repository; set it up again when /tmp is cleared:
```
mkdir -p /tmp/re-pico && cd /tmp/re-pico
git clone https://github.com/kagaimiq/jl-uboot-tool jlut
git -C jlut checkout adb3f18
# linux port fix: open the scsi device non-blocking
sed -i 's/self.fd = os.open(path, os.O_RDWR)$/self.fd = os.open(path, os.O_RDWR | os.O_NONBLOCK)/' jlut/scsiio/linuxport.py
python3 -m venv venv
venv/bin/pip install -r jlut/requirements.txt
```
`make/ac636n.mk` uses `JLUT=/tmp/re-pico/jlut` and `PYTHON=/tmp/re-pico/venv/bin/python3` by default
(override on the make command line). The device needs root (`doas`).

## Run
```
# enter the download mode from our firmware (it enters at the next boot's early stage; entering it directly
# from the running firmware leaves the rom loader broken), or from the stock firmware: tools/ac636n-enter.py
python3 subprojects/freex/tools/fxctl.py --port /dev/serial/by-id/usb-re-pico_Free3_*-if00 download
lsblk -o NAME,MODEL      # the device with model UBOOT1.00
make -f make/ac636n.mk CONFIG=configs/free3 DEVICE=/dev/sdX send
# back to the firmware in the flash ("Transfer failed" is expected, the chip resets before answering)
doas /tmp/re-pico/venv/bin/python3 /tmp/re-pico/jlut/jluboottool.py --device /dev/sdX reset
```
Holding the button on PB1 for 8 s also resets the chip (the rom's PINR).
Only use the commands above; the flash commands of jl-uboot-tool are not needed.

## How a run works
- `send` runs `tools/ac636n-ram.py run build/<board>/firmware-ram.elf`: it writes the loadable segments
  (refusing ranges used by the rom: `0x10880-0x115ff`, `0x31b00-0x31fff`), reads them back, clears the result
  block (symbol `ram_result`, `src/soc/ac636n/result.hpp`), calls the elf entry (`ram_entry`) and prints the log.
- `ram_entry` clears bss, sets the heap (end of bss to `0x30000`), starts the clock (TIMER0), runs `app_main()`
  once and returns to the rom. It runs on the rom's stack (~1 KiB) and must return within 5 s (host timeout;
  the rom watchdog is 4 s, `wdt::clear()` or the rom's `wdt_clr`).
- the rom's interrupts stay on: its usb (irq 9) runs the download protocol. the firmware may use its own
  interrupts through `irq::install()` (src/soc/ac636n/irq.hpp), but not irq 7 / 9; `ram_entry` stops TIMER0,
  puts the changed vector / ICFG entries back (`irq::restore()`) and restores the watchdog setting.
  Critical sections use the rom's nesting cli / sti (`irq::Lock`), as the rom's p33 functions do.
- the rom's state in this mode (vectors, ICFG, clocks, P33): docs/ac636n-rom-state.md.
- there is no console: `noxx::console_out` appends to the 2 KiB log of the result block.
- `ac636n-ram.py read ADDR LENGTH` dumps ram. Never read peripheral registers with it: the rom deciphers the
  memory in place for `FD 07` and ciphers it back, which writes the registers. Copy them to ram in code instead.
- one client per device at a time (lock file in /tmp).

## Taking the usb over
A ram run that needs the usb controller (the usb device driver) cannot return to the rom: the rom's download
protocol runs on it. `startup::take_over(fn)` (src/soc/ac636n/startup.hpp) leaves the rom for good: it switches
to a 4 KiB stack of its own and runs `fn`; `startup::service()` (the coop idle loop) clears the rom's watchdog
(4 s) from then on. `usb::init()` detaches the rom's device for 50 ms and attaches ours.
- `send` gets no answer to its `FB 08` (the host sees the device go); `tools/ac636n-ram.py` accepts that when
  the elf has the take-over code.
- the way back: `boot::enter_download_mode()` (nvram boot state + soft reset) brings the rom's download mode
  back with the ram kept, so the log is read afterwards:
  `doas ... tools/ac636n-ram.py --device /dev/sdX log build/free3/firmware-ram.elf`.
  A reset (or the watchdog after a hang) boots the flash instead.
- `apps/ac636n-usb-test` does this (it also gives up after 20 s without being configured).
- the ram image has 112 KiB (0x14000-0x30000) for code, data, bss and the heap (at least 2 KiB, link-ram.ld).
  The keyboard is built for the flash only (`AC636N_FLASH_ONLY` in apps/keyboard/app.mk: `make` builds app.bin,
  `send` refuses; it outgrew the ram image and has no ram run path).
