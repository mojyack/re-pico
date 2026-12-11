re-pico is baremetal firmware for RP2040/STM32U5 written in modern C++

# files
- build/: object outputs
- ref/: references
- tools/: misc scripts for generating blobs
- docs/: hardware information and software design (durable documents only)
- make/: makefiles
- src/: C++ sources, containing symlinks to /submodules
- submodules/: modules that can be built independently (vendored directly into top repo)

# per-project rules
- put temporary files in /tmp/re-pico/
- put temporary documents (roadmaps, plans, investigation notes) in var/, not in docs/

# build and deploy (rp2040)
```
# build firmware
make -f make/rp2040.mk build/rp2040/firmware-ram.elf
# reboot to bootloader
tools/uart-command.py --port=/dev/ttyUSB0 reboot
# send firmware
make -f make/rp2040.mk SERIAL=/dev/ttyUSB0 send
```

# build and deploy (ekh05)
```
# build firmware
make -f make/ekh05.mk build/ekh05/firmware-ram.elf
# reboot to bootloader
openocd -f interface/stlink.cfg -f target/stm32u5x.cfg -c init -c "reset run" -c shutdown
# send firmware
make -f make/ekh05.mk send
```
