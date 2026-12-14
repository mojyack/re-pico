#!/usr/bin/env python3
# Extract the chip-loadable segments from the Morse Micro firmware and BCF ELF
# images (MorseMicro/morse-firmware, var/morse-firmware) into a self-describing store image (header +
# segment table + blob; layout in src/halow/fw-store.hpp) that is flashed at a
# fixed rom address alongside the bootloader and read in place by the EKH05
# firmware downloader (halow::load_firmware).
#
# The blob is stored raw-DEFLATE compressed to keep the rom image small;
# load_firmware inflates each segment (its own stream) into RAM (src/inflate.hpp) before writing it.
# The segment offsets index into the compressed blob.
#
# The firmware ELF's PT_LOAD program headers map 1:1 onto the mbin FW_SEGMENT
# records the morselib loader would produce (p_paddr -> chip address). The BCF
# ELF keeps the board config and every regulatory domain in named sections; all
# regdoms share one load address, so we pick exactly one country.

import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from elf32 import Elf  # noqa: E402

STORE_MAGIC = 0x53574648  # "HFWS"


def main():
    fw_elf, bcf_elf, country, out_bin = sys.argv[1:5]
    bcf = Elf(bcf_elf).sections
    segments = Elf(fw_elf).segments + [(bcf[name].addr, bcf[name].data) for name in (".board_config", f".regdom_{country}")]

    # rows of the segment table: chip address, blob offset, compressed size, size (padded to 4 bytes)
    blob = bytearray()
    table = []
    for addr, payload in segments:
        payload += b"\0" * (-len(payload) % 4)
        deflate = zlib.compressobj(9, zlib.DEFLATED, -15)
        compressed = deflate.compress(payload) + deflate.flush()
        table.append((addr, len(blob), len(compressed), len(payload)))
        blob += compressed

    # struct FwStore (src/halow/fw-store.hpp) + segment table + blob
    with open(out_bin, "wb") as f:
        f.write(struct.pack("<IIII4s", STORE_MAGIC, len(table) - 2, 2, 20 + 16 * len(table), country.encode()))
        for row in table:
            f.write(struct.pack("<IIII", *row))
        f.write(blob)

    total = sum(row[3] for row in table)
    print(
        f"fw: {len(table) - 2} segments; bcf: 2 segments; {total} bytes -> {len(blob)} compressed "
        f"({100 * len(blob) // total}%); largest segment {max(row[3] for row in table)} bytes (peak decompress RAM)"
    )


if __name__ == "__main__":
    main()
