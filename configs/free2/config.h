// hanlinyue free2 keyboard: ac636n (br25), 512 KiB flash. as configs/free3 with two keys, no slide switch
// (one ble slot) and 6 leds (hanlinyue-freex board/free2/board.h, DESIGN.md §2)
#define CONFIG_SOC_AC636N 1

// the flashed firmware (make image / flash) and its safety net (src/soc/ac636n/boot.hpp):
// the rom's long-press reset (PB1 = k1) moves to the power button, the boot key is k2 (PA6) + power
#define CONFIG_AC636N_FLASH    1
#define CONFIG_AC636N_PINR_KEY GPIO_LINE(B, 3)
#define CONFIG_AC636N_BOOT_KEY GPIO_LINE(A, 6)
// first byte left alone by make flash (the config store of the hanlinyue-freex firmware right below it is
// kept too). the stock vm is at 0x7d000 on free2, but the stores are laid out as on free3
// (0x75000-0x7b000) so that the flash keeps them; the stock vm (0x7d000-0x7f000) and the freex config store
// (0x7b000-0x7d000) stay above and are not used
#define CONFIG_AC636N_VM_START 0x77000

// mode leds m4-m1 and keycap lights k2-k1 in chain order, power on PB2
#define CONFIG_AC636N_LED_CHAIN       1
#define CONFIG_AC636N_LED_CHAIN_POWER GPIO_LINE(B, 2)
#define CONFIG_AC636N_LED_CHAIN_COUNT 6

// usb device: cdc-acm (the freex protocol) and hid, the vid:pid of hanlinyue-freex (fxctl.py finds it)
#define CONFIG_USB              1
#define CONFIG_USB_CDC          1
#define CONFIG_USB_HID          1
#define CONFIG_USB_VID          0x4c4a
#define CONFIG_USB_PID          0x4658
#define CONFIG_USB_MANUFACTURER "re-pico"
#define CONFIG_USB_PRODUCT      "Free2"
#define CONFIG_USB_SERIAL       1 // the flash's unique id

// the keyboard (apps/keyboard): keys active low with pull-ups, k1..k2 from the strap loop end
#define CONFIG_KB_MODEL_ID  2 // info: 1 free3, 2 free2
#define CONFIG_KB_PIN_POWER GPIO_LINE(B, 3)
#define CONFIG_KB_PIN_K1    GPIO_LINE(B, 1)
#define CONFIG_KB_PIN_K2    GPIO_LINE(A, 6)
#define CONFIG_KB_KEYS      2
// no slide switch: one ble slot
#define CONFIG_KB_SLIDE     0
#define CONFIG_KB_BLE_SLOTS 1
// the config store: two 4 KiB sectors
#define CONFIG_KB_CONFIG_SECTOR_A 0x75000
#define CONFIG_KB_CONFIG_SECTOR_B 0x76000
// the small state (profiles per host, brightness, body colour)
#define CONFIG_KB_STATE_SECTOR_A 0x77000
#define CONFIG_KB_STATE_SECTOR_B 0x78000
// the ble data (radio trims, bonds)
#define CONFIG_KB_BLE_SECTOR_A 0x79000
#define CONFIG_KB_BLE_SECTOR_B 0x7a000
// btif (the bt address, written at the factory): the last sector, never written
#define CONFIG_KB_BTIF 0x7f000

#define CONFIG_APP "keyboard"
