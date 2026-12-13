#!/usr/bin/env python3
"""ELF of the flashed ac636n firmware (src/soc/ac636n/link-flash.ld) -> app.bin for ac636n-mkimage.py:
.text + .data + .data_code back to back (adapted from hanlinyue-freex tools/elf2app.py).

    ac636n-elf2app.py firmware-flash.elf app.bin

The start-up (src/soc/ac636n/startup-flash.cpp) copies .data and .data_code from the flash right after
.text (asserted by the link script). This checks that _start is where uboot jumps and that no other section
would need loading.
"""
import sys

from elf32 import SHF_ALLOC, SHT_NOBITS, Elf

LOADED = ['.text', '.data', '.data_code']
ENTRY = 0x1e00120


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    elf = Elf(sys.argv[1])
    for name, s in elf.sections.items():
        if s.flags & SHF_ALLOC and name not in LOADED and s.type != SHT_NOBITS and s.size != 0:
            sys.exit(f'error: section {name} ({s.size:#x} bytes at {s.addr:#x}) would need loading')
    text = elf.sections['.text']
    assert text.addr == ENTRY, f'.text at {text.addr:#x}, expected {ENTRY:#x}'
    assert elf.symbols['_start'] == ENTRY, '_start is not the first thing in .text'
    parts = [elf.sections[name].data if name in elf.sections else b'' for name in LOADED]
    out = b''.join(parts)
    open(sys.argv[2], 'wb').write(out)
    print(f'app.bin: {len(out)} bytes (' + ', '.join(f'{n[1:]} {len(p):#x}' for n, p in zip(LOADED, parts)) + ')')


if __name__ == '__main__':
    main()
