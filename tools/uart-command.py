#!/usr/bin/env python3
import argparse
import sys
import time

import serial  # pyserial


def main():
    parser = argparse.ArgumentParser(description="Send a command over UART and optionally watch the output.")
    parser.add_argument("--port", required=True, help="Serial port to use")
    parser.add_argument("--baud", type=int, default=921600, help="Baud rate (default: 921600)")
    parser.add_argument("--watch", type=float, default=0.0, help="Seconds to watch for output after sending the command")
    parser.add_argument("command", nargs="+", help="Command to send")
    args = parser.parse_args()

    with serial.Serial(args.port, baudrate=args.baud, timeout=0.1) as ser:
        ser.write((" ".join(args.command) + "\r\n").encode())
        ser.flush()
        end_time = time.monotonic() + args.watch
        try:
            while time.monotonic() < end_time:
                sys.stdout.buffer.write(ser.read(ser.in_waiting or 1))
                sys.stdout.flush()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
