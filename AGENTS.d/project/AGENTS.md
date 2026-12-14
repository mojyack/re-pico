re-pico is baremetal firmware for RP2040/STM32U5/AC636N written in modern C++

# files
- build/: object outputs
- ref/: references
- tools/: host scripts (generating blobs, flashing, talking to the boards), grouped by soc or interface in tools/<category>/
- docs/: hardware information and software design (durable documents only)
- configs/: board configurations
- make/: makefiles
- apps/: apps (selected with CONFIG_APP), the soc startup code calls app_main()
- src/: C++ sources, containing symlinks to /subprojects and /submodules
  - src/soc/<soc>/: soc support (startup, drivers, bootloader)
  - src/cmd/: console command tables
- subprojects/: modules that can be built independently (vendored directly into top repo)
- submodules/: external repositories listed in submodules.txt, managed by ~/build/submod (not tracked, run `~/build/submod/submod clone`)

# per-project rules
- put temporary files in /tmp/re-pico/
- put temporary documents (roadmaps, plans, investigation notes) in var/, not in docs/
- check c++ changes with `tools/lint-cxx.py` (changed files; `--all` for the whole repository) before committing
- tracked files (other than AGENTS.md and .gitignore) must not refer to ref/: when they need a file from ref/, move it to var/ and keep a way to recreate it (a tools/<category>/setup.sh that fetches it), and refer to the var/ path

# documents for humans (README.md etc.)
- mostly copy-pasteable commands, minimal prose: one short line of context per block at most
- commands must run as written: use real values (/dev/serial/by-id/... paths with globs, `$(lsblk ...)` to find a disk, `$(date ...)` for unique dirs) instead of placeholders like /dev/ttyACMx; keep a placeholder only where it cannot be derived
- one section per board, in run order: requirements → one-time setup → build → flash; similar boards share a section with a note on what to replace
- link to docs/ for details instead of repeating them
- warn only about what can lose data (e.g. keep the flash backups)

# board configuration
- each board has configs/<board>/config.h (CONFIG_* macros), src/config-defaults.h gives defaults and checks
- build with `make -f make/<soc>.mk CONFIG=configs/<board> ...`, outputs go to build/<board>/
- serial port numbers change, check /dev/serial/by-id and always pass SERIAL=

# build and deploy (rp2040, configs/pico)
```
# fetch the uf2 tools into var/ (once)
tools/rp2040/setup.sh
# build firmware
make -f make/rp2040.mk CONFIG=configs/pico build/pico/firmware-ram.elf
# reboot to bootloader (console and bootloader are on uart and usb cdc "re-pico CDC")
tools/uart/command.py --port=/dev/ttyACM1 reboot
# send firmware
make -f make/rp2040.mk CONFIG=configs/pico SERIAL=/dev/ttyACM1 send
```

# build and deploy (ekh05, configs/ekh05)
```
# fetch the halow firmware and regulatory database into var/ (once)
tools/halow/setup.sh
# build firmware
make -f make/stm32u5.mk CONFIG=configs/ekh05 build/ekh05/firmware-ram.elf
# reboot to bootloader
openocd -f interface/stlink.cfg -f target/stm32u5x.cfg -c init -c "reset run" -c shutdown
# send firmware (uart is the STLINK-V3 virtual com port)
make -f make/stm32u5.mk CONFIG=configs/ekh05 SERIAL=/dev/ttyACM2 send
```

# build and run (ac636n, configs/free3, ram only)
set up the toolchain and the flash tools in var/ once with `tools/ac636n/setup.sh`.
see docs/ac636n-ram-run.md (entering the download mode, send, reset)
```
make -f make/ac636n.mk CONFIG=configs/free3 DEVICE=/dev/sdX send
```
