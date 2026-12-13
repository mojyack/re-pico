#!/usr/bin/env python3
# Send a RAM firmware image to the UART bootloader (src/soc/<soc>/boot.cpp), as make send does.
#
# frame format:
#   magic    "RPBL"       (4 bytes)
#   comp_len u32 little-endian
#   orig_len u32 little-endian
#   crc32    u32 little-endian  (CRC-32/zlib of the compressed payload)
#   payload  comp_len bytes     (raw DEFLATE stream, wbits = -15)

import argparse
import zlib

import serial  # pyserial


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("image", help="raw firmware .bin (e.g. build/ekh05/firmware-ram.bin)")
    ap.add_argument("-p", "--port", required=True)
    ap.add_argument("-b", "--baud", type=int, required=True, help="CONFIG_UART_BAUD")
    args = ap.parse_args()

    orig = open(args.image, "rb").read()
    deflate = zlib.compressobj(9, zlib.DEFLATED, -15)
    comp = deflate.compress(orig) + deflate.flush()
    crc = zlib.crc32(comp)
    frame = b"RPBL" + b"".join(n.to_bytes(4, "little") for n in (len(comp), len(orig), crc)) + comp
    print(f"image {len(orig)} bytes -> {len(comp)} compressed ({100 * len(comp) // len(orig)}%), crc {crc:#010x}")

    with serial.Serial(args.port, args.baud) as ser:
        # drain, then send into a silent, listening bootloader
        ser.reset_input_buffer()
        ser.write(frame)
        ser.flush()
    print("done")


if __name__ == "__main__":
    main()
