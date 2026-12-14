# re-pico

| board | config |
| --- | --- |
| Raspberry Pi Pico | `configs/pico` |
| MM8108-EKH05 | `configs/ekh05` |
| Hanlinyue Free3 | `configs/free3` |
| Hanlinyue Free2 | `configs/free2` |

Outputs go to `build/<board>/`. Options: `docs/board-config.md`.

## Setup
Needs clang, ld.lld, llvm-objcopy, make and python3, plus [submod](https://github.com/mojyack/submod).
```
submod clone
```

## Raspberry Pi Pico
Needs picotool.
```
tools/rp2040/setup.sh
```
Flash the bootloader once (BOOTSEL mode):
```
make -f make/rp2040.mk CONFIG=configs/pico flash-boot
```
Build, reboot into the bootloader and send:
```
make -f make/rp2040.mk CONFIG=configs/pico build/pico/firmware-ram.elf
tools/uart/command.py --port=/dev/serial/by-id/usb-mojyack_re-pico_CDC-if00 reboot
make -f make/rp2040.mk CONFIG=configs/pico SERIAL=/dev/serial/by-id/usb-mojyack_re-pico_CDC-if00 send
```
Without the bootloader (BOOTSEL mode):
```
make -f make/rp2040.mk CONFIG=configs/pico flash
```

## MM8108-EKH05
Needs st-flash and openocd.
```
tools/halow/setup.sh
```
Flash the bootloader and the halow firmware once:
```
make -f make/stm32u5.mk CONFIG=configs/ekh05 flash-boot
```
Build, reset and send:
```
make -f make/stm32u5.mk CONFIG=configs/ekh05 build/ekh05/firmware-ram.elf
openocd -f interface/stlink.cfg -f target/stm32u5x.cfg -c init -c "reset run" -c shutdown
make -f make/stm32u5.mk CONFIG=configs/ekh05 SERIAL=$(echo /dev/serial/by-id/usb-STMicroelectronics_STLINK-V3_*-if02) send
```
Without the bootloader:
```
make -f make/stm32u5.mk CONFIG=configs/ekh05 flash
```

## Hanlinyue Free3 / Free2
Needs doas. Examples are for the Free3. For the Free2, replace `free3` with `free2` and `Free3` with `Free2`.
```
tools/ac636n/setup.sh
```
Build:
```
make -f make/ac636n.mk CONFIG=configs/free3
```
Enter the download mode with one of these:
```
# from re-pico firmware
python3 subprojects/freex/tools/fxctl.py --port $(echo /dev/serial/by-id/usb-re-pico_Free3_*-if00) download
# from stock firmware (/dev/sdX is the stock firmware's disk)
doas var/venv/bin/python3 tools/ac636n/enter.py /dev/sdX
# by hand: hold k3 (Free2: k2), then hold power for 8 s
```
Flash and reset:
```
DEV=$(lsblk -dno NAME,MODEL | awk '$2 == "UBOOT1.00" { print "/dev/" $1 }')
make -f make/ac636n.mk CONFIG=configs/free3 DEVICE=$DEV FLASH_DIR=var/flash/free3-$(date +%Y%m%d-%H%M%S) flash
doas var/venv/bin/python3 var/jlut/jluboottool.py --device $DEV reset
```
`FLASH_DIR` keeps full flash dumps taken before the write. Keep them as backups (`docs/ac636n-flash.md`).
