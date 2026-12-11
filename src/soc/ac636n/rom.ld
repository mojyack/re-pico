/* mask rom functions (jump stubs of the rom's entry list, the jieli sdk's cpu/br25/maskrom_stubs.ld) */
memcpy = ABSOLUTE(0x117f74);
memmove = ABSOLUTE(0x117f78);
memcmp = ABSOLUTE(0x117f7c);
memset = ABSOLUTE(0x117f80);
strlen = ABSOLUTE(0x117f8c);
p33_and_1byte = ABSOLUTE(0x117d50);
p33_or_1byte = ABSOLUTE(0x117d54);
p33_tx_1byte = ABSOLUTE(0x117d58);
p33_rx_1byte = ABSOLUTE(0x117d5c);
P33_CON_SET = ABSOLUTE(0x117d60);
local_irq_enable_rom = ABSOLUTE(0x117d40);
local_irq_disable_rom = ABSOLUTE(0x117d44);
wdt_clr = ABSOLUTE(0x117fc4);
musb_read_usb = ABSOLUTE(0x1151e6);
nvram_set_boot_state = ABSOLUTE(0x117fc8);
chip_reset = ABSOLUTE(0x117fcc);
