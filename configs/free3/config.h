// hanlinyue free3 keyboard: ac636n (br25)
// no console or uart yet: the output goes to the result block in ram (src/soc/ac636n/result.hpp),
// read back in the mask rom's download mode (docs/ac636n-ram-run.md, docs/ac636n-flash.md)
#define CONFIG_SOC_AC636N 1

// the flashed firmware (make image / flash) and its safety net (src/soc/ac636n/boot.hpp):
// the rom's long-press reset moves to the power button, the boot key is k3 (PA6) + power
#define CONFIG_AC636N_FLASH    1
#define CONFIG_AC636N_PINR_KEY GPIO_LINE(A, 5)
#define CONFIG_AC636N_BOOT_KEY GPIO_LINE(A, 6)
// start of the vm area (the stock layout), left alone by make flash
#define CONFIG_AC636N_VM_START 0x77000

// mode leds m4-m1 and keycap lights k3-k1 in chain order, power on PB2
#define CONFIG_AC636N_LED_CHAIN       1
#define CONFIG_AC636N_LED_CHAIN_POWER GPIO_LINE(B, 2)
#define CONFIG_AC636N_LED_CHAIN_COUNT 7

// usb device: cdc-acm (the freex protocol) and hid, the vid:pid of hanlinyue-freex (fxctl.py finds it)
#define CONFIG_USB              1
#define CONFIG_USB_CDC          1
#define CONFIG_USB_HID          1
#define CONFIG_USB_VID          0x4c4a
#define CONFIG_USB_PID          0x4658
#define CONFIG_USB_MANUFACTURER "re-pico"
#define CONFIG_USB_PRODUCT      "Free3"
#define CONFIG_USB_SERIAL       1 // the flash's unique id

// the keyboard (apps/keyboard): keys active low with pull-ups, k1..k3 from the strap loop end
#define CONFIG_KB_MODEL_ID        1 // info: 1 free3, 2 free2
#define CONFIG_KB_PIN_POWER       GPIO_LINE(A, 5)
#define CONFIG_KB_PIN_K1          GPIO_LINE(B, 3)
#define CONFIG_KB_PIN_K2          GPIO_LINE(B, 1)
#define CONFIG_KB_PIN_K3          GPIO_LINE(A, 6)
#define CONFIG_KB_KEYS            3
// the slide switch p / m / r (the ble slot): PB7 = adc channel 9 on a divider fed by PB6
#define CONFIG_KB_SLIDE              1
#define CONFIG_KB_PIN_SLIDE          GPIO_LINE(B, 7)
#define CONFIG_KB_SLIDE_ADC          9
#define CONFIG_KB_PIN_SLIDE_SUPPLY   GPIO_LINE(B, 6)
// the config store: two 4 KiB sectors right below the vm area
#define CONFIG_KB_CONFIG_SECTOR_A 0x75000
#define CONFIG_KB_CONFIG_SECTOR_B 0x76000
// the small state (profiles per host, brightness, body colour): the first two sectors of the vm area
#define CONFIG_KB_STATE_SECTOR_A 0x77000
#define CONFIG_KB_STATE_SECTOR_B 0x78000
// the ble data (radio trims, bonds): the next two sectors of the vm area
#define CONFIG_KB_BLE_SECTOR_A 0x79000
#define CONFIG_KB_BLE_SECTOR_B 0x7a000
// btif (the bt address, written at the factory): the last sector, never written
#define CONFIG_KB_BTIF 0x7f000

#define CONFIG_APP "keyboard"
