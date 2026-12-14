#!/usr/bin/env python3
"""(from hanlinyue-freex tools/flashplan.py) Plan the flash write of an image (tools/ac636n/mkimage.py output)
with jl-uboot-tool.

  tools/ac636n/flashplan.py [--erase-config] DUMP.bin BANK1.bin END OUTDIR

DUMP   a fresh full backup of the device (0x80000 bytes)
BANK1  mkimage.py's bank1.bin (written at 0x1000)
END    first byte that must survive: CONFIG_AC636N_VM_START (re-pico: 0x77000 on both; freex Free2 0x7D000)

Writes OUTDIR/expected.bin (the whole flash as it must read back) and OUTDIR/erase (the erase range,
"start length", for tools/ac636n/flash.sh) and prints the jl-uboot-tool commands: write bank 1, erase everything after it up to the config store (old app, bank 2), read back.
Left alone: the header area 0x0-0x1000, the config store of the hanlinyue-freex firmware (two sectors
right below END, its DESIGN.md §9; kept for going back to it; --erase-config erases it too), everything at
and above END (VM, BTIF).
"""
import os
import sys

APP_START = 0x1000
FLASH_SIZE = 0x80000
SECTOR = 0x1000
CONFIG_SIZE = 2 * SECTOR  # freex's config store A/B right below the VM (its board.h BOARD_CONFIG_SECTOR_A/B)


def main():
    erase_config = '--erase-config' in sys.argv
    if erase_config:
        sys.argv.remove('--erase-config')
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    dump = open(sys.argv[1], 'rb').read()
    bank1 = open(sys.argv[2], 'rb').read()
    end = int(sys.argv[3], 0)
    out = sys.argv[4]
    if len(dump) != FLASH_SIZE:
        sys.exit(f'dump is {len(dump):#x} bytes, expected {FLASH_SIZE:#x}')
    if end not in (0x77000, 0x7D000):
        sys.exit('END must be the VM start: 0x77000 (Free3) or 0x7D000 (Free2)')
    if len(bank1) % SECTOR:
        sys.exit('bank1.bin is not a multiple of 4 KiB')
    bank1_end = APP_START + len(bank1)
    keep = end if erase_config else end - CONFIG_SIZE
    if bank1_end > end - CONFIG_SIZE:
        sys.exit(f'image ends at {bank1_end:#x}, above the config store {end - CONFIG_SIZE:#x}')
    expected = dump[:APP_START] + bank1 + b'\xff' * (keep - bank1_end) + dump[keep:]
    assert len(expected) == FLASH_SIZE
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, 'expected.bin'), 'wb').write(expected)
    open(os.path.join(out, 'erase'), 'w').write(f'{bank1_end:#x} {keep - bank1_end:#x}\n')
    b1 = os.path.abspath(sys.argv[2])
    after = os.path.abspath(os.path.join(out, 'after.bin'))
    print(f'bank 1: {APP_START:#x}-{bank1_end:#x}; erase {bank1_end:#x}-{keep:#x}; keep {keep:#x}-'
          f'{" (config store kept)" if not erase_config else ""}')
    print('jl-uboot-tool commands (one invocation):')
    print(f'  "write {APP_START:#x} {b1}" "erase {bank1_end:#x} {keep - bank1_end:#x}" '
          f'"read 0 {FLASH_SIZE:#x} {after}"')
    print(f'then: cmp {after} {os.path.abspath(os.path.join(out, "expected.bin"))}')


if __name__ == '__main__':
    main()
