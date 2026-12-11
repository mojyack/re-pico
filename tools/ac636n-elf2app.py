#!/usr/bin/env python3
"""ELF of the flashed ac636n firmware (src/soc/ac636n/link-flash.ld) -> app.bin for ac636n-mkimage.py:
.text + .data + .data_code back to back (adapted from hanlinyue-freex tools/elf2app.py).

    ac636n-elf2app.py firmware-flash.elf app.bin

The start-up (src/soc/ac636n/startup-flash.cpp) copies .data from data_load and .data_code from
ram_code_load, flash addresses right after the previous section. This checks that the ELF agrees and
that no other section would need loading.
"""
import struct
import sys

LOADED = ['.text', '.data', '.data_code']
SHT_NOBITS = 8
SHF_ALLOC = 2
ENTRY = 0x1e00120


def read_elf(path):
    data = open(path, 'rb').read()
    assert data[:4] == b'\x7fELF' and data[4] == 1 and data[5] == 1, 'need ELF32 little endian'
    shoff, = struct.unpack_from('<I', data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x2e)
    secs = []
    for i in range(shnum):
        name, typ, flags, addr, off, size, link, info, align, entsize = struct.unpack_from('<IIIIIIIIII', data, shoff + i * shentsize)
        secs.append(dict(name=name, type=typ, flags=flags, addr=addr, off=off, size=size, link=link))
    strtab = secs[shstrndx]

    def cstr(tab, off):
        start = tab['off'] + off
        return data[start:data.index(b'\0', start)].decode()
    for s in secs:
        s['name'] = cstr(strtab, s['name'])
    syms = {}
    for s in secs:
        if s['type'] == 2:  # SHT_SYMTAB
            strs = secs[s['link']]
            for j in range(s['size'] // 16):
                nm, value, size, info, other, shndx = struct.unpack_from('<IIIBBH', data, s['off'] + j * 16)
                if nm:
                    syms[cstr(strs, nm)] = value
    return data, secs, syms


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    data, secs, syms = read_elf(sys.argv[1])
    by_name = {s['name']: s for s in secs}
    out = b''
    for name in LOADED:
        s = by_name.get(name)
        size = s['size'] if s else 0
        assert size % 4 == 0, f'{name}: size {size:#x} not a multiple of 4'
        if s and s['type'] != SHT_NOBITS:
            out += data[s['off']:s['off'] + size]
    for s in secs:
        if s['flags'] & SHF_ALLOC and s['name'] not in LOADED and s['type'] != SHT_NOBITS and s['size'] != 0:
            sys.exit(f'error: section {s["name"]} ({s["size"]:#x} bytes at {s["addr"]:#x}) would need loading')
    text = by_name['.text']
    assert text['addr'] == ENTRY, f'.text at {text["addr"]:#x}, expected {ENTRY:#x}'
    assert syms['_start'] == ENTRY, '_start is not the first thing in .text'
    data_size = by_name['.data']['size'] if '.data' in by_name else 0
    code_size = by_name['.data_code']['size'] if '.data_code' in by_name else 0
    assert syms['data_load'] == text['addr'] + text['size'], 'data_load is not the end of .text'
    assert syms['ram_code_load'] == syms['data_load'] + data_size, 'ram_code_load is not the end of .data'
    assert syms['data_end'] - syms['data_start'] == data_size
    assert syms['ram_code_end'] - syms['ram_code_start'] == code_size
    assert len(out) == text['size'] + data_size + code_size
    open(sys.argv[2], 'wb').write(out)
    print(f'app.bin: {len(out)} bytes (text {text["size"]:#x}, data {data_size:#x}, data_code {code_size:#x})')


if __name__ == '__main__':
    main()
