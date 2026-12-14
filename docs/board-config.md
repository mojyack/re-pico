# Board configuration and source layout

## Building
```
make -f make/<soc>.mk CONFIG=configs/<board> [target]
```
- `make/<soc>.mk` (stm32u5, rp2040, ac636n) sets the toolchain and holds the soc objects, link rules and flash commands.
  it includes `make/common.mk`.
- outputs go to `build/<board>/` (`build/$(notdir $(CONFIG))`).
- the soc makefile checks the config selects its soc (`$(call require-config,CONFIG_SOC_X)`).

## configs/<board>/config.h
A plain header of `CONFIG_*` macros, the only place where a board differs from another.
- feature flags are 0 or 1 and tested with `#if CONFIG_X` (never `#ifdef`, `-Wundef` is on).
- values (pins, addresses, strings) may be optional and are tested with `#if defined(CONFIG_X)`.
- pins are written with the soc's `GPIO_LINE()` from `src/soc/<soc>/hal/gpio.hpp`:
  `GPIO_LINE(B, 15)` (port, pin) on stm32u5, `GPIO_LINE(25)` on rp2040. it expands to a constexpr `gpio::Line`.
- app specific values use `CONFIG_APP_*` (or an app prefix), the core does not read them.

`src/config-defaults.h` defines the default of every flag and checks the dependencies with `#error`.

Both headers are force-included (`-include`) into every C++ source and every linker script
(`src/soc/<soc>/*.ld` are run through the preprocessor into `build/<board>/soc/<soc>/*.ld`).

For make, the macros are exported to `build/<board>/config.mk` (`clang -E -dM`, surrounding quotes stripped),
which make regenerates and reloads. Objects are selected with
```
OBJS-1 += always.o
OBJS-$(CONFIG_X) += only-with-x.o
```
and the link uses `$(OBJS-1)`.

## Options
| macro | meaning |
| --- | --- |
| `CONFIG_SOC_STM32U5`, `CONFIG_SOC_RP2040`, `CONFIG_SOC_AC636N` | the soc, exactly one |
| `CONFIG_APP` | app directory under `apps/`, as a string |
| `CONFIG_BOOTLOADER` | build the uart bootloader (`flash-boot`) and the ram firmware for it (`send SERIAL=...`), not on ac636n |
| `CONFIG_LED_FAULT`, `CONFIG_LED_ACTIVITY`, `CONFIG_LED_READY` | optional status leds, may share one line |
| `CONFIG_UART_TX`, `CONFIG_UART_RX`, `CONFIG_UART_BAUD` | the console uart's pins and baud rate (required on stm32u5 and rp2040, no uart on ac636n yet), `CONFIG_UART_AF` on stm32u5 |
| `CONFIG_USB` | usb device (rp2040, ac636n; docs/usb.md), with `CONFIG_USB_VID`, `CONFIG_USB_PID`, `CONFIG_USB_MANUFACTURER`, `CONFIG_USB_PRODUCT` |
| `CONFIG_USB_CDC` | cdc-acm function (the console on rp2040) |
| `CONFIG_USB_SERIAL` | serial number string, the soc provides it (ac636n: the flash's unique id) (`usb::serial_number()`, `src/hal/usb.hpp`) |
| `CONFIG_USB_HID` | hid function, the app provides the report descriptor and the report requests (`src/hal/usb.hpp`) |
| `CONFIG_NET` | ip stack |
| `CONFIG_BLE_LOG` | log lines of the ble host (`src/ble`) to the console |
| `CONFIG_AC636N_FLASH` | the flashed firmware (docs/ac636n-flash.md), with `CONFIG_AC636N_PINR_KEY`, `CONFIG_AC636N_BOOT_KEY`, `CONFIG_AC636N_VM_START` (the first byte `make flash` keeps; 2 sectors below it are kept too) |
| `CONFIG_AC636N_OSC_CAP` | the crystal's load capacitors (0..15, default 10) |
| `CONFIG_AC636N_LED_CHAIN` | ws2812-type led chain on SPI1 DO (PC5), with `CONFIG_AC636N_LED_CHAIN_POWER`, `CONFIG_AC636N_LED_CHAIN_COUNT` |
| `CONFIG_HALOW` | mm8108 driver (stm32u5, requires `CONFIG_NET`), with `CONFIG_HALOW_PIN_*`, `CONFIG_HALOW_SPI_AF` (spi2), the firmware store address and the firmware/bcf files |

App options of `apps/keyboard` (`CONFIG_KB_*`): the model id, the key pins and count (`CONFIG_KB_KEYS` 2 or 3),
the slide switch (`CONFIG_KB_SLIDE`), the ble slots (`CONFIG_KB_BLE_SLOTS`, default 3; the slide switch needs 3) and
the store sectors. Boards: `configs/free3` (3 keys, slide switch, 3 slots, 7 leds) and `configs/free2` (2 keys, no
slide switch, 1 slot, 6 leds; the same flash layout as the free3).

## Source layout
- `src/soc/<soc>/`: soc support
  - `startup.cpp`: the firmware's entry, up to `app_main()` (`src/app.hpp`).
  - `system.cpp` (rp2040, stm32u5): `init_system()` (memory init, clocks, leds, the console on the uart) for the
    firmware and the bootloader, and the vector table, whose entries are weak aliases of `default_int_handler`;
    a driver overrides its entry by defining the `extern "C"` handler, so unlinked drivers need no `#if`.
  - `hal/`: implementations of the interfaces in `src/hal/` (gpio, led, uart, time, ...)
  - `cmd.cpp`: soc console commands (`cmd::soc_table`)
  - `boot.cpp`, `link-boot.ld` (rp2040, stm32u5): the bootloader's memory layout and devices around
    `src/bootloader.cpp` (receives the ram firmware on the console, `tools/uart/send-firmware.py`)
  - ac636n has no console yet: `noxx::console_out` appends to the result block (`result.hpp`, symbol
    `ram_result`), which `tools/ac636n/ram.py` reads back. the ram image's `ram_entry` (startup.cpp) is called
    by the mask rom's download mode, runs `app_main()` once and returns (docs/ac636n-ram-run.md); the flashed
    firmware starts in startup-flash.cpp (`CONFIG_AC636N_FLASH`, docs/ac636n-flash.md).
  - `src/soc/ac636n/hw/`: the register blocks were converted once from the jieli sdk's `br25.h` and `csfr.h` by
    `tools/ac636n/generate-hw.py` (layouts checked against the member offsets in the sdk libraries' debug info).
    the headers are edited by hand from then on; bit fields are added as drivers need them, blocks no driver
    uses are not kept. member names are the
    sdk's, lowercased, to keep them searchable in the sdk sources.
- `src/abi.cpp` (rp2040, stm32u5): the runtime functions the compiler calls, and noxx's and coop's platform
  functions (`noxx::console_out` prints on the console).
- `src/hal/`: soc independent driver interfaces. `led-impl.hpp` implements the leds over the gpio hal.
- `src/cmd/`: console command tables (`{name, help, handler}`), one per feature.
- `apps/<app>/`: apps. `app.mk` adds the app objects to `OBJS-1`. `apps/shell` is the console over the uart
  (moved to the usb cdc while configured) with the command tables of the enabled features.
