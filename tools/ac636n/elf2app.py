#!/usr/bin/env python3
"""ELF of the flashed ac636n firmware (src/soc/ac636n/link-flash.ld) -> app.bin for tools/ac636n/mkimage.py:
.text + .data + .data_code back to back (adapted from hanlinyue-freex tools/elf2app.py).

    tools/ac636n/elf2app.py firmware-flash.elf app.bin

The link script asserts the layout (_start first, .data and .data_code right after .text, where the
start-up copies them from); this checks that no other section would need loading.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from elf32 import SHF_ALLOC, SHT_NOBITS, Elf  # noqa: E402

LOADED = ['.text', '.data', '.data_code']


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    elf = Elf(sys.argv[1])
    for name, s in elf.sections.items():
        if s.flags & SHF_ALLOC and name not in LOADED and s.type != SHT_NOBITS and s.size != 0:
            sys.exit(f'error: section {name} ({s.size:#x} bytes at {s.addr:#x}) would need loading')
    parts = [elf.sections[name].data if name in elf.sections else b'' for name in LOADED]
    out = b''.join(parts)
    open(sys.argv[2], 'wb').write(out)
    print(f'app.bin: {len(out)} bytes (' + ', '.join(f'{n[1:]} {len(p):#x}' for n, p in zip(LOADED, parts)) + ')')


if __name__ == '__main__':
    main()
