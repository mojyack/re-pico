#!/usr/bin/env python3
# embed the CRC-32/MPEG-2 of the first 252 bytes of boot2 into bytes 252..255.
# the input must carry the "crcp" placeholder there.
import sys


def crc32_mpeg2(data: bytes) -> int:
    crc = 0xffffffff
    for b in data:
        crc ^= b << 24
        for _ in range(8):
            crc = ((crc << 1) ^ 0x04c11db7 if crc & 0x80000000 else crc << 1) & 0xffffffff
    return crc


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: tools/rp2040/boot2-crc.py INPUT_FILE OUTPUT_FILE", file=sys.stderr)
        return 1
    with open(sys.argv[1], "rb") as f:
        bin = bytearray(f.read())
    if len(bin) < 256:
        bin += bytes(256 - len(bin))
    if bin[252:256] != b"crcp":
        print("crc placeholder not found", file=sys.stderr)
        return 1
    bin[252:256] = crc32_mpeg2(bin[:252]).to_bytes(4, "little")
    with open(sys.argv[2], "wb") as f:
        f.write(bin)
    return 0


if __name__ == "__main__":
    sys.exit(main())
