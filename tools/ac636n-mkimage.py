#!/usr/bin/env python3
"""(from hanlinyue-freex tools/mkimage.py) Build the bank-1 flash image (JLFS app area, CRCs, SFC encryption) for the BR25 (AC636N).

  ac636n-mkimage.py --dump DUMP --app APP.bin [--cfg CFG.bin] [--end END] -o OUT

DUMP     a flash dump of the device (at least the first 0x1000 bytes plus the app area); the header
         area (0x0000-0x1000), the 32 bytes at 0x1000, the reserved entries of the app area (VM, PRCT,
         BTIF), the chip key, cfg_tool.bin (unless --cfg) and the "tone" resource directory are taken
         from it. Nothing of the header area is changed: the image is written at 0x1000.
APP.bin  text + data + data_code of the application (linked for 0x1e00120).
END      the image must end below this flash offset (default: the bank-2 start in the header).

Writes OUT/flash.bin (full image from offset 0, padded with 0xFF to the end of the written area)
and OUT/bank1.bin (= flash.bin[0x1000:], to write at 0x1000 with jl-uboot-tool).

Self-test: `ac636n-mkimage.py --dump DUMP --selftest` rebuilds the stock app area of DUMP from its own parts
and compares it byte for byte.
"""
import argparse, os, struct, sys

AREA = 0x1020           # flash offset of app_area_head = address 0x1e00000 (from the header)
ENTRY_OFF = 0x120       # app.bin offset in the app area: the SDK links code at 0x1e00120
ALIGN = 4               # files follow each other directly (stock images: no padding, 4-byte sizes)

def crc16(d, c=0):
    for x in d:
        c ^= x << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xffff if c & 0x8000 else (c << 1) & 0xffff
    return c

def enc(buf, off, size, key):
    for i in range(size):
        buf[off + i] ^= key & 0xff
        key = ((key << 1) ^ (0x1021 if key & 0x8000 else 0)) & 0xffff

def sfc(buf, off, size, base, key):
    """JieLi SFC cipher (its own inverse). off, size: flash range; base: start of the area"""
    assert (off - base) % 32 == 0
    for i in range(0, size, 32):
        enc(buf, off + i, min(32, size - i), key ^ ((off + i - base) >> 2))

def align(x, a=ALIGN):
    return (x + a - 1) // a * a

class Entry:
    FMT = '<HIIBBH16s'
    def __init__(self, raw):
        assert len(raw) == 32
        self.raw = bytes(raw)
        (self.hcrc,) = struct.unpack_from('<H', raw, 0)
        self.dcrc, self.offset, self.size, self.attr, self.res, self.index, self.name = \
            struct.unpack_from(self.FMT, raw, 2)
        self.name = self.name.split(b'\0')[0]
    def ok(self):
        return crc16(self.raw[2:]) == self.hcrc

def entry(dcrc, offset, size, attr, res, index, name):
    n = name + b'\0' + b'\xff' * (15 - len(name))
    body = struct.pack(Entry.FMT, dcrc, offset, size, attr, res, index, n)
    return struct.pack('<H', crc16(body)) + body

def top_entries(f):
    """the top-level JLFS list at 0x20 (not encrypted with the chip key: ENC 0xFFFF per entry)"""
    out = []
    for off in range(0x20, 0x1000, 0x20):
        raw = bytearray(f[off:off + 32]); enc(raw, 0, 32, 0xffff)
        e = Entry(raw)
        if not e.ok(): break
        out.append(e)
        if e.name == b'key_mac' or e.index: break
    return out

class Stock:
    """the app area of a flash dump, decrypted: directory entries, files, resource directories"""
    def __init__(self, f, key):
        head = bytearray(f[AREA:AREA + 32]); sfc(head, 0, 32, 0, key)
        h = Entry(head)
        if not h.ok() or h.name != b'app_area_head': sys.exit('no app_area_head at 0x1020 (wrong key?)')
        if h.offset != 0x1e00000 + ENTRY_OFF: sys.exit(f'entry point {h.offset:#x}, expected 0x1e00120')
        end = AREA + h.size                     # the resource chain follows the app area
        plain = bytearray(f)
        sfc(plain, AREA, align(end - AREA, 32), AREA, key)
        self.entries = []
        off = AREA + 0x20
        while True:
            e = Entry(plain[off:off + 32])
            if not e.ok(): sys.exit(f'bad app directory entry at {off:#x}')
            self.entries.append(e)
            off += 32
            if e.index: break
        # resources: a chain of entries, each "size" bytes long including its header; same keystream
        self.res = []
        r = end
        while True:
            lo = AREA + (r - AREA) // 32 * 32
            pl = bytearray(f); sfc(pl, lo, align(r + 32, 32) - lo, AREA, key)
            e = Entry(pl[r:r + 32])
            if not e.ok(): break
            pl = bytearray(f); sfc(pl, lo, align(r + e.size, 32) - lo, AREA, key)
            self.res.append(bytes(pl[r:r + e.size]))
            r += e.size
            if e.index: break
        self.plain = plain
        self.res_end = r

    def file(self, name):
        e = next(e for e in self.entries if e.name == name)
        return bytes(self.plain[AREA + e.offset:AREA + e.offset + e.size])

def build(app, cfg, res, reserved):
    """returns the plain (decrypted) app area + resources as placed at AREA"""
    files = [(b'app.bin', app), (b'cfg_tool.bin', cfg)]
    ndir = 1 + len(files) + len(reserved)
    if 32 * ndir > ENTRY_OFF: sys.exit('directory too large')
    area = bytearray(b'\xff' * ENTRY_OFF)
    off = ENTRY_OFF
    data = bytearray()
    ents = []
    for name, d in files:
        ents.append(entry(crc16(d), off, len(d), 0x82, 0xff, 0, name))
        data += d
        pad = align(off + len(d)) - (off + len(d))
        data += b'\xff' * pad
        off += len(d) + pad
    for e in reserved:
        ents.append(e.raw)
    # mark the last directory entry (index = 1)
    raw = bytearray(ents[-1])
    if struct.unpack_from('<H', raw, 14)[0] == 0:
        struct.pack_into('<H', raw, 14, 1); struct.pack_into('<H', raw, 0, crc16(raw[2:]))
    ents[-1] = bytes(raw)
    area[32:32 + 32 * len(ents)] = b''.join(ents)
    area += data
    size = len(area)
    area[0:32] = entry(crc16(area[32:]), 0x1e00000 + ENTRY_OFF, size, 0x83, 0xff, 0, b'app_area_head')
    return area + b''.join(res)

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--dump', required=True)
    ap.add_argument('--app')
    ap.add_argument('--cfg')
    ap.add_argument('--end', type=lambda x: int(x, 0))
    ap.add_argument('--key', type=lambda x: int(x, 0), default=0x284C)
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('-o', '--out')
    a = ap.parse_args()
    f = open(a.dump, 'rb').read()
    top = top_entries(f)
    names = [e.name for e in top]
    if b'app_dir_head' not in names: sys.exit(f'no app_dir_head in the header: {names}')
    adh = next(e for e in top if e.name == b'app_dir_head')
    if adh.offset != AREA: sys.exit(f'app_dir_head at {adh.offset:#x}, expected {AREA:#x}')
    end = a.end
    if end is None:
        b2 = [e for e in top if e.name == b'app_dir_head2']
        end = b2[0].offset - 0x20 if b2 else 0x3c000
    st = Stock(f, a.key)
    reserved = [e for e in st.entries if e.attr & 0x10]
    if a.selftest:
        app, cfg = st.file(b'app.bin'), st.file(b'cfg_tool.bin')
    else:
        if not a.app or not a.out: sys.exit('--app and -o are needed')
        app = open(a.app, 'rb').read()
        cfg = open(a.cfg, 'rb').read() if a.cfg else st.file(b'cfg_tool.bin')
    plain = build(app, cfg, st.res, reserved)
    img = bytearray(f[:AREA]) + plain
    img += b'\xff' * (-len(img) % 0x1000)
    if len(img) > end: sys.exit(f'image ends at {len(img):#x}, limit {end:#x}')
    enc_img = bytearray(img)
    sfc(enc_img, AREA, AREA + len(plain) - AREA, AREA, a.key)
    # check: decrypt again
    chk = bytearray(enc_img); sfc(chk, AREA, len(plain), AREA, a.key)
    assert chk == img
    if a.selftest:
        n = len(enc_img) - 16              # the last 16 bytes: a trailer of the vendor tools (below)
        same = enc_img[:n] == f[:n]
        print(f'app area {AREA:#x}-{AREA + len(plain):#x}: rebuilt image ' + ('matches' if same else 'DIFFERS'))
        if not same:
            d = next(i for i in range(n) if enc_img[i] != f[i])
            print(f'first difference at {d:#x}')
            sys.exit(1)
        return
    os.makedirs(a.out, exist_ok=True)
    open(os.path.join(a.out, 'flash.bin'), 'wb').write(enc_img)
    open(os.path.join(a.out, 'bank1.bin'), 'wb').write(enc_img[0x1000:])
    print(f'app.bin {len(app)} bytes, cfg_tool.bin {len(cfg)} bytes; app area {AREA:#x}-{AREA + len(plain):#x}; '
          f'image end {len(enc_img):#x} (limit {end:#x})')

main()
