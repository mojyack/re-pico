#!/usr/bin/env python3
"""Talk to our firmware over its CDC-ACM port (protocol of src/freex/proto.hpp).

    fxctl.py [--port /dev/ttyACMx] info
    fxctl.py echo TEXT
    fxctl.py reboot
    fxctl.py download        # enter the mask ROM download mode (then use jl-uboot-tool)
    fxctl.py download direct|cleanup   # diagnostic ways in, the ROM loader may fail
    fxctl.py poweroff        # soft-off, also with USB (wakes on a key, the power button or unplugging)
    fxctl.py hid ID HEX      # test (fw 0x0003): send a raw input report, e.g. "hid 1 0000040000000000"
    fxctl.py key USAGE       # test: keyboard usage (hex) down, then up (report 1)
    fxctl.py abs X Y [BUTTONS]   # test: absolute pointer to X, Y (0..32767), click BUTTONS (report 4)
    fxctl.py touch X Y [MS]      # test: touch contact at X, Y for MS ms (default 100) (report 5)
    fxctl.py swipe X0 Y0 X1 Y1 [MS]  # test: touch swipe in 20 steps
    fxctl.py config show             # the config in use, one line per key (fw 0x0005)
    fxctl.py config get [FILE]       # as JSON (fxconfig.py), or the raw blob if FILE ends in .bin
    fxctl.py config set FILE         # JSON or .bin: write, validate, store, apply at once
    fxctl.py config reset            # erase the stored config, back to the built-in one
    fxctl.py ble [status]            # BLE state (fw 0x0006)
    fxctl.py ble output auto|ble     # test: reports to BLE even while USB is configured
    fxctl.py ble pair                # forget the current slot's host, advertise for a new one
    fxctl.py ble slot N              # switch the host slot (0 = A)
    fxctl.py power [status]          # powerdown statistics (fw 0x000f)
    fxctl.py power idle-scan MS      # test: key scan period while idle, until reboot (0 = default)
    fxctl.py power rest              # test: enter the USB rest now (USB power only)
    fxctl.py led [status]            # LED state (fw 0x0007)
    fxctl.py led auto                # the firmware drives the LEDs (status display)
    fxctl.py led RRGGBB,RRGGBB,...   # test: every LED in chain order (m4 m3 m2 m1 [k3] k2 k1, fw 0x0011), '-' = off,
                                     # kept until "led auto"; "led off" = all dark
    fxctl.py led shot NAME           # test (fw 0x0008): one-shot pattern: connected paired poweroff refused
                                     # battery empty config-ok config-bad (poweroff / empty do not power off)
    fxctl.py profile [N]             # profile per host slot; N (1-4): set the current host slot's profile
    fxctl.py body [COLOUR]           # body colour stored on the device (fw 0x0011): green white blue pink
                                     # purple yellow orange, - = not set

    fxctl.py hidmon                  # with --ble: print the HID input reports the device notifies

Without --port the first ttyACM with VID:PID 4c4a:4658 is used. No dependencies (termios).
--ble ADDRESS talks over BLE instead (BlueZ D-Bus, fxble.py; the device must be paired).
"""
import argparse
import glob
import json
import os
import select
import struct
import sys
import termios
import time

import fxconfig

VID, PID = 0x4c4a, 0x4658
CMD_INFO, CMD_REBOOT, CMD_DOWNLOAD, CMD_ECHO, CMD_POWEROFF, CMD_HID = 1, 2, 3, 4, 5, 6
CMD_CONFIG_READ, CMD_CONFIG_WRITE, CMD_CONFIG_COMMIT, CMD_CONFIG_RESET = 7, 8, 9, 10
CMD_BLE, CMD_LED, CMD_PROFILE, CMD_POWER, CMD_BODY = 11, 12, 13, 14, 15
HOSTS = ['USB', 'A', 'B', 'C']
STATUS_BAD_CONFIG = 5
CONFIG_SOURCE = {0: 'built-in default', 1: 'stored'}
STATUS = {0: 'ok', 1: 'bad frame', 2: 'bad crc', 3: 'unknown command', 4: 'bad parameter',
          5: 'bad config', 6: 'busy', 7: 'storage error', 8: 'unsupported'}
MODELS = {1: 'Free3', 2: 'Free2'}
CHARGE = {0: 'not charging', 1: 'charging', 2: 'full'}
KEYS = ['power', 'k1', 'k2', 'k3']
# body colours of the retail versions (ids stored by the device, fw 0x0011; tools/webui draws them)
BODY_COLOURS = ['-', 'green', 'white', 'blue', 'pink', 'purple', 'yellow', 'orange']
DOWNLOAD_METHODS = {'default': 0, 'direct': 1, 'cleanup': 2}


def crc16(data, crc=0xffff):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = (crc << 1 ^ 0x1021) & 0xffff if crc & 0x8000 else (crc << 1) & 0xffff
    return crc


def find_port():
    for tty in sorted(glob.glob('/sys/class/tty/ttyACM*')):
        dev = os.path.realpath(os.path.join(tty, 'device'))
        # interface dir -> device dir holds idVendor / idProduct
        usbdev = os.path.dirname(dev)
        try:
            vid = int(open(os.path.join(usbdev, 'idVendor')).read(), 16)
            pid = int(open(os.path.join(usbdev, 'idProduct')).read(), 16)
        except OSError:
            continue
        if (vid, pid) == (VID, PID):
            return '/dev/' + os.path.basename(tty)
    sys.exit(f'no ttyACM with {VID:04x}:{PID:04x} found')


class Port:
    def __init__(self, path):
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
        attr = termios.tcgetattr(self.fd)
        attr[0] = attr[1] = attr[3] = 0                      # iflag, oflag, lflag: raw
        attr[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attr[6][termios.VMIN] = 0
        attr[6][termios.VTIME] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, attr)
        termios.tcflush(self.fd, termios.TCIOFLUSH)

    def write(self, data):
        os.write(self.fd, data)

    def read_exact(self, n, timeout):
        buf = b''
        end = time.monotonic() + timeout
        while len(buf) < n:
            left = end - time.monotonic()
            if left <= 0:
                raise TimeoutError(f'timeout ({len(buf)} of {n} bytes)')
            r, _, _ = select.select([self.fd], [], [], left)
            if r:
                buf += os.read(self.fd, n - len(buf))
        return buf


class Link:
    """The protocol over a transport: Port or fxble.BlePort (write(data), read_exact(n, timeout))."""

    def __init__(self, transport):
        self.transport = transport
        self.seq = 0

    def request(self, command, payload=b'', timeout=4.0):
        self.seq = (self.seq + 1) & 0xff or 1
        body = struct.pack('<HBB', 2 + len(payload), command, self.seq) + payload
        self.transport.write(body + struct.pack('<H', crc16(body)))
        head = self.transport.read_exact(2, timeout)
        length, = struct.unpack('<H', head)
        frame = head + self.transport.read_exact(length + 2, timeout)
        if crc16(frame[:-2]) != struct.unpack('<H', frame[-2:])[0]:
            raise ValueError('response CRC mismatch')
        cmd, seq, status = frame[2], frame[3], frame[4]
        if seq != self.seq or cmd != command:
            raise ValueError(f'response for command {cmd} seq {seq}, expected {command} seq {self.seq}')
        return status, frame[5:-2]


def show_info(data):
    head = '<BBHIIIBBHIII'
    (ver, model, fw, uptime, boots, unhealthy, flags, reset_src, vbat, ok, bad, dropped) = \
        struct.unpack_from(head, data)
    rest = data[struct.calcsize(head):]
    if ver >= 2:
        charge, power, keys, _res = struct.unpack_from('<BBBB', rest)
        rest = rest[4:]
    if ver >= 3:
        profile, source, blob_ver, blob_max, seq = struct.unpack_from('<BBHHI', rest)
        rest = rest[10:]
    if ver >= 4:
        sleeps, sleep_ms, fast_ms = struct.unpack_from('<III', rest)
        rest = rest[12:]
    build = rest.split(b'\0')[0].decode(errors='replace')
    print(f'model      {MODELS.get(model, model)}')
    print(f'firmware   {fw:#06x} ({build}), info version {ver}')
    print(f'uptime     {uptime / 1000:.1f} s')
    print(f'boots      {boots} (record {"kept" if flags & 1 else "new"} at this boot)')
    print(f'unhealthy  {unhealthy} at boot')
    print(f'at boot    usb={bool(flags & 2)} k1={bool(flags & 4)} download request={bool(flags & 16)}')
    print(f'usb        configured={bool(flags & 8)}')
    print(f'reset src  {reset_src:#04x}')
    # dropped: the stock firmware counts cdc rx bytes, re-pico the responses that did not fit its tx ring
    print(f'frames     ok {ok}, bad {bad}, dropped {dropped}')
    if ver >= 2:
        held = [n for i, n in enumerate(KEYS) if keys & (1 << i)]
        print(f'battery    {vbat} mV, {CHARGE.get(charge, charge)} '
              f'(usb power={bool(power & 1)}, charger full flag={bool(power & 2)}, charger on={bool(power & 4)})' + (', USB rest' if power & 8 else ''))
        print(f'keys       {" ".join(held) or "-"}')
    if ver >= 3:
        stored = f', store sequence {seq}' if source == 1 else ''
        print(f'profile    {profile + 1}')
        print(f'config     {CONFIG_SOURCE.get(source, source)}{stored} (format {blob_ver}, max {blob_max} bytes)')
    if ver >= 4:
        awake = max(uptime - sleep_ms, 0)
        print(f'sleep      {sleeps} powerdowns, {sleep_ms / 1000:.1f} s asleep, '
              f'awake {awake / 1000:.1f} s ({100 * awake / max(uptime, 1):.1f} %), fast scan {fast_ms / 1000:.1f} s')


def hid(port, report_id, data):
    status, _ = port.request(CMD_HID, bytes([report_id]) + data)
    check(status)


def touch_report(tip, x, y):
    return struct.pack('<BBHHB', 1 if tip else 0, 0, x, y, 1)


def hid_test(port, command, args):
    n = [int(v, 0) for v in args] if command not in ('hid', 'key') else []
    if command == 'hid':
        hid(port, int(args[0], 0), bytes.fromhex(''.join(args[1:])))
    elif command == 'key':
        usage = int(args[0], 16)
        hid(port, 1, bytes([0, 0, usage, 0, 0, 0, 0, 0]))
        hid(port, 1, bytes(8))
    elif command == 'abs':
        x, y, buttons = n[0], n[1], (n[2] if len(n) > 2 else 0)
        hid(port, 4, struct.pack('<BHH', 0, x, y))
        if buttons:
            hid(port, 4, struct.pack('<BHH', buttons, x, y))
            hid(port, 4, struct.pack('<BHH', 0, x, y))
    elif command == 'touch':
        x, y, ms = n[0], n[1], (n[2] if len(n) > 2 else 100)
        hid(port, 5, touch_report(True, x, y))
        time.sleep(ms / 1000)
        hid(port, 5, touch_report(False, x, y))
    elif command == 'swipe':
        x0, y0, x1, y1, ms = n[0], n[1], n[2], n[3], (n[4] if len(n) > 4 else 300)
        steps = 20
        for i in range(steps + 1):
            x, y = x0 + (x1 - x0) * i // steps, y0 + (y1 - y0) * i // steps
            hid(port, 5, touch_report(True, x, y))
            time.sleep(ms / 1000 / steps)
        hid(port, 5, touch_report(False, x1, y1))
    print('ok')


def check(status):
    if status != 0:
        sys.exit(f'error: {STATUS.get(status, status)}')


def config_read(port):
    blob = b''
    total = None
    while total is None or len(blob) < total:
        status, data = port.request(CMD_CONFIG_READ, struct.pack('<HH', len(blob), 256))
        check(status)
        total, = struct.unpack_from('<H', data)
        if len(data) == 2:
            break
        blob += data[2:]
    if len(blob) != total:
        sys.exit(f'error: read {len(blob)} of {total} bytes')
    return blob


def config_write(port, blob, enc=None):
    for off in range(0, len(blob), 256):
        status, _ = port.request(CMD_CONFIG_WRITE, struct.pack('<H', off) + blob[off:off + 256])
        check(status)
    # validation and the flash write (two sector erases at most) take a while
    status, data = port.request(CMD_CONFIG_COMMIT, struct.pack('<H', len(blob)), timeout=5.0)
    if status == STATUS_BAD_CONFIG and len(data) == 3:
        err, off = struct.unpack('<BH', data)
        name = fxconfig.ERRORS[err] if err < len(fxconfig.ERRORS) else err
        where = enc.where(off) if enc else f'offset {off}'
        sys.exit(f'error: config rejected: {name} at {where}')
    check(status)
    seq, = struct.unpack('<I', data)
    print(f'ok: stored (sequence {seq}) and applied')


def config(port, args):
    sub = args[0] if args else 'show'
    if sub == 'show' and len(args) <= 1:
        cfg = fxconfig.decode(config_read(port))
        status, info = port.request(CMD_INFO)
        check(status)
        fxconfig.show(cfg, keys=2 if info[1] == 2 else 3)
    elif sub == 'get' and len(args) <= 2:
        blob = config_read(port)
        if len(args) == 2 and args[1].endswith('.bin'):
            open(args[1], 'wb').write(blob)
            return
        text = json.dumps(fxconfig.decode(blob), indent=1)
        if len(args) == 2:
            open(args[1], 'w').write(text + '\n')
        else:
            print(text)
    elif sub == 'set' and len(args) == 2:
        if args[1].endswith('.bin'):
            config_write(port, open(args[1], 'rb').read())
        else:
            try:
                blob, enc = fxconfig.encode(json.load(open(args[1])))
            except fxconfig.ConfigError as e:
                sys.exit(f'error: {e}')
            config_write(port, blob, enc)
    elif sub == 'reset' and len(args) == 1:
        status, _ = port.request(CMD_CONFIG_RESET, timeout=5.0)
        check(status)
        print('ok: built-in config')
    else:
        sys.exit('config show | get [FILE] | set FILE | reset')


def hidmon(link):
    inputs = link.hid_inputs()
    t0 = time.monotonic()

    def show(path, value):
        print(f'{time.monotonic() - t0:8.3f} report {inputs[path]}: {value.hex(" ")}', flush=True)
    for p in inputs:
        link.subscribe(p, show)
    print(f'listening to reports {sorted(inputs.values())} (ctrl-c ends)', flush=True)
    try:
        link.loop.run()
    except KeyboardInterrupt:
        pass


BLE_STATES = {0: 'stack not up', 1: 'off', 2: 'advertising', 3: 'connected', 4: 'connected, encrypted'}


def ble(port, args):
    sub = args[0] if args else 'status'
    if sub == 'status' and len(args) <= 1:
        payload = b'\0'
    elif sub == 'output' and len(args) == 2 and args[1] in ('auto', 'ble'):
        payload = bytes([1, args[1] == 'ble'])
    elif sub == 'pair' and len(args) == 1:
        payload = b'\2'
    elif sub == 'slot' and len(args) == 2:
        payload = bytes([3, int(args[1], 0)])
    else:
        sys.exit('ble [status] | output auto|ble | pair | slot N')
    status, d = port.request(CMD_BLE, payload)
    check(status)
    state, slot, slots, flags = d[0:4]
    addr = ':'.join(f'{b:02x}' for b in reversed(d[4:10]))
    ptype, peer = d[10], ':'.join(f'{b:02x}' for b in reversed(d[11:17]))
    mtu, battery = struct.unpack_from('<HB', d, 17)
    print(f'state      {BLE_STATES.get(state, state)}')
    print(f'slot       {"ABC"[slot] if slot < 3 else slot} of {slots}, address {addr}')
    print(f'bonded     {bool(flags & 1)}' + (', pairing mode' if flags & 2 else ''))
    print(f'peer       {peer} ({"random" if ptype else "public"})' if any(d[11:17]) else 'peer       -')
    print(f'output     {"BLE" if flags & 4 else "USB"}' + (' (forced)' if flags & 8 else ''))
    print(f'mtu        {mtu}')
    print(f'battery    {battery} %')
    if slots > 1 and len(d) >= 22:
        print(f'slide adc  {struct.unpack_from("<H", d, 20)[0]}')
    if len(d) >= 28:
        interval, latency, timeout = struct.unpack_from('<HHH', d, 22)
        if interval:
            print(f'connection interval {interval * 1.25:g} ms, latency {latency}, timeout {timeout * 10} ms')


def power(port, args):
    if not args or args == ['status']:
        payload = b'\0'
    elif args[0] == 'idle-scan' and len(args) == 2:
        payload = b'\1' + struct.pack('<H', int(args[1], 0))
    elif args == ['rest']:
        payload = b'\2'
    else:
        sys.exit('power [status] | idle-scan MS (test, 0 = default) | rest (test: USB rest now)')
    status, d = port.request(CMD_POWER, payload)
    check(status)
    idle_ms, slow, uptime, sleeps, sleep_ms, fast_ms = struct.unpack_from('<HBIIII', d)
    awake = max(uptime - sleep_ms, 0)
    print(f'idle scan  every {idle_ms} ms (now {"idle" if slow else "fast"})')
    print(f'uptime     {uptime / 1000:.1f} s')
    print(f'sleep      {sleeps} powerdowns, {sleep_ms / 1000:.1f} s asleep, awake {awake / 1000:.1f} s '
          f'({100 * awake / max(uptime, 1):.1f} %), fast scan {fast_ms / 1000:.1f} s')
    if len(d) >= 20:
        print(f'usb detect {"suspended" if d[19] else "running"}')
    if len(d) >= 20 + 15 * 4:
        hist = struct.unpack_from('<15I', d, 20)
        bounds = ['<2', '<5', '<10', '<20', '<30', '<40', '<50', '<75', '<100', '<150', '<200', '<300', '<500',
                  '<1000', '>=1000']
        print('powerdowns ' + ' '.join(f'{b}:{n}' for b, n in zip(bounds, hist) if n) + ' (ms)')
        print(f'hist       {" ".join(map(str, hist))}')
    if len(d) >= 82:
        print(f'otg timer  id {struct.unpack_from("<H", d, 80)[0]} (0: not found)')
    if len(d) >= 83:
        n, off, t = d[82], 83, []
        for _ in range(n):
            name = d[off + 1:off + 17].split(b'\0')[0].decode(errors='replace')
            t.append(f'{name}={"idle" if d[off] else "BUSY"}')
            off += 17
        print(f'lp targets {" ".join(t)}')
    print(f'raw        {uptime} {sleeps} {sleep_ms} {fast_ms}')


LED_SHOTS = ['connected', 'paired', 'poweroff', 'refused', 'battery', 'empty', 'config-ok', 'config-bad']


def led(port, args):
    sub = args[0] if args else 'status'
    shot = None
    if sub == 'shot' and len(args) == 2 and args[1] in LED_SHOTS:
        shot = LED_SHOTS.index(args[1]) + 1
        args = args[:1]
    if len(args) > 1 or (sub == 'shot' and shot is None):
        sys.exit('led [status] | auto | off | RRGGBB,RRGGBB,... | shot ' + '|'.join(LED_SHOTS))
    if sub == 'shot':
        payload = bytes([3, shot])
    elif sub == 'status':
        payload = b'\0'
    elif sub == 'auto':
        payload = b'\1'
    else:
        status, d = port.request(CMD_LED, b'\0')
        check(status)
        count = d[2]
        cols = [] if sub == 'off' else sub.split(',')
        if len(cols) > count:
            sys.exit(f'{count} LEDs')
        cols += ['-'] * (count - len(cols))
        payload = b'\2' + b''.join(bytes(3) if c == '-' else bytes.fromhex(c) for c in cols)
        if len(payload) != 1 + 3 * count:
            sys.exit('colours: RRGGBB (hex) or -')
    status, d = port.request(CMD_LED, payload)
    check(status)
    mode, power, count, clk = struct.unpack_from('<BBBI', d)
    print(f'mode       {"raw (test)" if mode else "auto"}')
    print(f'power      {"on" if power else "off"}')
    print(f'leds       {count}')
    print(f'spi clock  {clk / 1e6:g} MHz')
    if len(d) > 7:
        print(f'brightness {d[7]} (0x{d[7]:02x}) mode LEDs')
    if len(d) > 8:
        print(f'           {d[8]} (0x{d[8]:02x}) keycap lights (fw 0x000c)')


def profile(port, args):
    if len(args) > 1 or (args and not args[0].isdigit()) or (args and not 1 <= int(args[0]) <= 4):
        sys.exit('profile [1-4]')
    status, d = port.request(CMD_PROFILE, bytes([int(args[0]) - 1]) if args else b'')
    check(status)
    host, prof, n = d[0:3]
    cur, saved = d[3:3 + n], d[3 + n:3 + 2 * n]
    print(f'host       {HOSTS[host] if host < n else "-"}')
    print(f'profile    {prof + 1}')
    for i in range(n):
        print(f'  {HOSTS[i]:<4} {cur[i] + 1}' + ('' if cur[i] == saved[i] else f' (stored: {saved[i] + 1})'))


def body(port, args):
    if len(args) > 1 or (args and args[0] not in BODY_COLOURS):
        sys.exit('body [' + '|'.join(BODY_COLOURS) + ']')
    status, d = port.request(CMD_BODY, bytes([BODY_COLOURS.index(args[0])]) if args else b'')
    check(status)
    print(BODY_COLOURS[d[0]] if d[0] < len(BODY_COLOURS) else d[0])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port')
    ap.add_argument('--ble', metavar='ADDRESS')
    ap.add_argument('command', choices=['info', 'echo', 'reboot', 'download', 'poweroff', 'hid', 'key', 'abs',
                                        'touch', 'swipe', 'config', 'ble', 'hidmon', 'led', 'profile', 'power', 'body'])
    ap.add_argument('args', nargs='*')
    a = ap.parse_args()
    if a.ble:
        import fxble
        if a.command == 'hidmon':
            hidmon(fxble.BleLink(a.ble))
            return
        port = Link(fxble.BlePort(a.ble))
    else:
        port = Link(Port(a.port or find_port()))
    handlers = {'config': config, 'power': power, 'ble': ble, 'led': led, 'profile': profile, 'body': body}
    if a.command in handlers:
        handlers[a.command](port, a.args)
        return
    if a.command in ('hid', 'key', 'abs', 'touch', 'swipe'):
        hid_test(port, a.command, a.args)
        return
    cmd = {'info': CMD_INFO, 'echo': CMD_ECHO, 'reboot': CMD_REBOOT, 'download': CMD_DOWNLOAD,
           'poweroff': CMD_POWEROFF}[a.command]
    payload = b''
    if a.command == 'echo':
        payload = ' '.join(a.args).encode()
    elif a.command == 'download' and a.args:
        if len(a.args) != 1 or a.args[0] not in DOWNLOAD_METHODS:
            sys.exit(f'download method: one of {", ".join(DOWNLOAD_METHODS)}')
        payload = bytes([DOWNLOAD_METHODS[a.args[0]]])
    status, data = port.request(cmd, payload)
    check(status)
    if a.command == 'info':
        show_info(data)
    elif a.command == 'echo':
        print(data.decode(errors='replace'))
    else:
        print('ok')


if __name__ == '__main__':
    main()
