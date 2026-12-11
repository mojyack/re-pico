#!/usr/bin/env python3
import argparse
import serial
import time
import sys


def main():
    parser = argparse.ArgumentParser(
        description="Send a command over UART and optionally watch the output."
    )
    parser.add_argument(
        "--port",
        default="/dev/ttyUSB0",
        help="Serial port to use (default: /dev/ttyUSB0)",
    )
    parser.add_argument(
        "--baud", type=int, default=921600, help="Baud rate (default: 921600)"
    )
    parser.add_argument(
        "--watch",
        type=float,
        help="Seconds to watch for output after sending the command",
        default=0.0,
    )
    parser.add_argument("command", nargs="+", help="Command to send")

    args = parser.parse_args()

    command_str = " ".join(args.command) + "\r\n"

    try:
        ser = serial.Serial(args.port, baudrate=args.baud, timeout=0.1)
    except Exception as e:
        print(f"Error opening serial port {args.port}: {e}")
        sys.exit(1)

    try:
        ser.write(command_str.encode("utf-8"))
        ser.flush()

        if args.watch > 0:
            end_time = time.time() + args.watch
            while time.time() < end_time:
                if ser.in_waiting > 0:
                    data = ser.read(ser.in_waiting)
                    sys.stdout.buffer.write(data)
                    sys.stdout.flush()
                else:
                    time.sleep(0.01)
    except KeyboardInterrupt:
        pass
    finally:
        ser.close()


if __name__ == "__main__":
    main()
