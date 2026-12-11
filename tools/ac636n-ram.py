#!/usr/bin/env python3
"""Run a ram image (build/<board>/firmware-ram.elf) on an AC636N (BR25) in the mask ROM's USB download mode.

The ROM (USB MSD "UBOOT1.00") has SCSI vendor commands to write memory (FB 06), read memory (FD 07) and call
an address (FB 08). Transfers are scrambled with the ROM's CrcDecode cipher. Nothing here writes the flash.

    ac636n-ram.py --device /dev/sdX run build/free3/firmware-ram.elf
    ac636n-ram.py --device /dev/sdX read ADDR LENGTH       # hex dump of ram (never peripheral registers)
    ac636n-ram.py --device /dev/sdX log build/free3/firmware-flash.elf   # the log of the flashed firmware

run: writes the loadable segments, clears the result block (symbol ram_result, src/soc/ac636n/result.hpp),
calls the entry point and prints the log of the result block. The call must return within 5 s, unless the
firmware takes the usb over from the rom (startup::take_over, the call fails then); it may come back to the
download mode later with the log kept, read it with log and the ram elf.
log: prints the result block of the last boot of the flashed firmware (kept in ram across the reset into
the download mode).
Needs kagaimiq/jl-uboot-tool (env JLUT, default /tmp/re-pico/jlut) and its python dependencies.
"""
import argparse, fcntl, os, struct, sys

JLUT = os.environ.get('JLUT', '/tmp/re-pico/jlut')
sys.path.insert(0, JLUT)
from jltech.uboot import JL_UBOOT  # noqa: E402
from scsiio import SCSIDev  # noqa: E402
from jltech.cipher import jl_crc_cipher, cipher_bytes  # noqa: E402

BLOCK = 512
# ram used by the rom in the download mode (stacks, usb buffers, vectors, os state)
ROM_RAM = [(0x10880, 0x11600), (0x31b00, 0x32000)]
RAM = (0x10000, 0x32000)

RESULT_MAGIC = 0x52524352
RESULT_HEADER = 16
LOG_SIZE = 2048
STATES = {0: 'not started', 1: 'started (app_main did not return)', 2: 'returned'}


class Elf:
    def __init__(self, path):
        d = open(path, 'rb').read()
        if d[:4] != b'\x7fELF' or d[4] != 1 or d[5] != 1:
            raise SystemExit(f'{path}: not a 32-bit little endian elf')
        self.entry, phoff, shoff = struct.unpack_from('<III', d, 24)
        phentsize, phnum, shentsize, shnum = struct.unpack_from('<HHHH', d, 42)
        self.segments = []  # (addr, data)
        for i in range(phnum):
            ptype, off, vaddr, paddr, filesz, memsz = struct.unpack_from('<6I', d, phoff + i * phentsize)
            if ptype == 1 and filesz > 0:  # PT_LOAD
                self.segments.append((paddr, d[off:off + filesz]))
        self.symbols = {}
        secs = [struct.unpack_from('<10I', d, shoff + i * shentsize) for i in range(shnum)]
        for s in secs:
            if s[1] != 2:  # SHT_SYMTAB
                continue
            stroff = secs[s[6]][4]
            for k in range(s[5] // 16):
                name, value = struct.unpack_from('<II', d, s[4] + k * 16)
                end = d.index(b'\0', stroff + name)
                self.symbols[d[stroff + name:end].decode()] = value


class Rom:
    def __init__(self, device):
        # one client per device (runs share the result block)
        self.lock = open(f'/tmp/ac636n-ram-{os.path.basename(device)}.lock', 'w')
        try:
            fcntl.flock(self.lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise SystemExit(f'another client is using {device}')
        self.scsi = SCSIDev(device)
        self.ub = JL_UBOOT(self.scsi)
        data = bytearray(36)
        self.scsi.execute(b'\x12\x00\x00\x00\x24\x00', None, data)  # inquiry
        product = data[16:32].decode('ascii', 'replace').strip()
        if not product.startswith('UBOOT'):
            self.scsi.close()
            raise SystemExit(f'{device} is "{product}", not the mask rom download mode (UBOOT1.00)')

    def close(self):
        self.scsi.close()

    def write(self, addr, data):
        for i in range(0, len(data), BLOCK):
            self.ub.mem_write(addr + i, cipher_bytes(jl_crc_cipher, data[i:i + BLOCK]))

    def read(self, addr, n):
        out = b''
        while n > 0:
            k = min(n, BLOCK)
            out += cipher_bytes(jl_crc_cipher, self.ub.mem_read(addr, k))
            addr += k
            n -= k
        return out

    def call(self, addr, arg=0):
        self.ub.mem_jump(addr, arg)


def check_ram(addr, size):
    if addr < RAM[0] or addr + size > RAM[1]:
        raise SystemExit(f'{addr:#x}+{size:#x} is not in ram')
    for lo, hi in ROM_RAM:
        if addr < hi and addr + size > lo:
            raise SystemExit(f'{addr:#x}+{size:#x} overlaps the ram of the rom ({lo:#x}-{hi:#x})')


def cmd_run(rom, a):
    elf = Elf(a.elf)
    if 'ram_result' not in elf.symbols:
        raise SystemExit(f'{a.elf}: no ram_result symbol')
    res = elf.symbols['ram_result']
    check_ram(res, RESULT_HEADER + LOG_SIZE)
    for addr, data in elf.segments:
        check_ram(addr, len(data))
        rom.write(addr, data)
        if rom.read(addr, len(data)) != data:
            raise SystemExit(f'read-back mismatch at {addr:#x}')
    rom.write(res, bytes(RESULT_HEADER))
    try:
        rom.call(elf.entry)
    except Exception as e:
        # the firmware took the usb over from the rom (startup::take_over), the call never answers
        if not any('take_over' in name for name in elf.symbols):
            raise
        print(f'no answer ({e}): the firmware took the usb over.')
        print('back in the download mode, the log: ac636n-ram.py --device DEV log ELF')
        return
    state, heap_used = print_result(rom, res)
    print(f'[{STATES.get(state, hex(state))}, heap chunks in use {heap_used}]')
    if state != 2:
        sys.exit(1)


def print_result(rom, res):
    magic, state, length, heap_used = struct.unpack('<4I', rom.read(res, RESULT_HEADER))
    if magic != RESULT_MAGIC:
        raise SystemExit(f'no result (magic {magic:08x})')
    log = rom.read(res + RESULT_HEADER, min(length, LOG_SIZE)) if length else b''
    sys.stdout.write(log.decode('ascii', 'replace'))
    if length > LOG_SIZE:
        print(f'\n[log truncated, {length - LOG_SIZE} bytes dropped]')
    return state, heap_used


def cmd_log(rom, a):
    elf = Elf(a.elf)
    res = elf.symbols['ram_result']
    check_ram(res, RESULT_HEADER + LOG_SIZE)
    state, _ = print_result(rom, res)
    print(f'[{STATES.get(state, hex(state))}]')


def cmd_read(rom, a):
    addr, n = int(a.addr, 0), int(a.length, 0)
    check_ram(addr, n)
    d = rom.read(addr, n)
    for i in range(0, n, 16):
        print(f'{addr + i:08x}: ' + ' '.join(f'{x:02x}' for x in d[i:i + 16]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--device', required=True, help='block device of the download mode, e.g. /dev/sdb')
    sp = ap.add_subparsers(dest='cmd', required=True)
    s = sp.add_parser('run')
    s.add_argument('elf')
    s.set_defaults(f=cmd_run)
    s = sp.add_parser('log')
    s.add_argument('elf')
    s.set_defaults(f=cmd_log)
    s = sp.add_parser('read')
    s.add_argument('addr')
    s.add_argument('length')
    s.set_defaults(f=cmd_read)
    a = ap.parse_args()
    rom = Rom(a.device)
    try:
        a.f(rom, a)
    finally:
        rom.close()


if __name__ == '__main__':
    main()
