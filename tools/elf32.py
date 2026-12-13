"""A 32-bit little endian ELF for the tools: the entry point, the loadable segments, the sections and the symbols."""
import struct

SHT_SYMTAB = 2
SHT_NOBITS = 8
SHF_ALLOC = 2


class Section:
    def __init__(self, d, typ, flags, addr, off, size):
        self.type, self.flags, self.addr, self.size = typ, flags, addr, size
        self.data = d[off:off + size] if typ != SHT_NOBITS else b''


class Elf:
    def __init__(self, path):
        d = open(path, 'rb').read()
        if d[:4] != b'\x7fELF' or d[4] != 1 or d[5] != 1:
            raise SystemExit(f'{path}: not a 32-bit little endian elf')
        self.entry, phoff, shoff = struct.unpack_from('<III', d, 24)
        phentsize, phnum, shentsize, shnum, shstrndx = struct.unpack_from('<5H', d, 42)
        self.segments = []  # (load address, data) of the PT_LOAD segments with data
        for i in range(phnum):
            ptype, off, vaddr, paddr, filesz = struct.unpack_from('<5I', d, phoff + i * phentsize)
            if ptype == 1 and filesz > 0:
                self.segments.append((paddr, d[off:off + filesz]))
        secs = [struct.unpack_from('<10I', d, shoff + i * shentsize) for i in range(shnum)]

        def string(table, off):
            start = secs[table][4] + off
            return d[start:d.index(b'\0', start)].decode()
        self.sections = {string(shstrndx, s[0]): Section(d, *s[1:6]) for s in secs}
        self.symbols = {}
        for s in secs:
            if s[1] == SHT_SYMTAB:
                for k in range(s[5] // 16):
                    name, value = struct.unpack_from('<II', d, s[4] + k * 16)
                    if name:
                        self.symbols[string(s[6], name)] = value
