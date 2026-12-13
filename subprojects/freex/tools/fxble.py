"""BLE transport of the configuration protocol (src/freex/proto.hpp) through BlueZ's D-Bus API.

The GATT side is apps/keyboard/bt.cpp of re-pico (the freex service, the HID reports).

The device must be paired (bonded) and connected: the firmware only accepts protocol writes on an
encrypted link. Needs python dbus + gi (GLib). Used by fxctl.py --ble ADDRESS.
"""
import time

import dbus
import dbus.mainloop.glib
from gi.repository import GLib

VENDOR_SERVICE = 'f7ee0001-6b2e-4c1a-9d5e-1f0a3c7b2d40'
VENDOR_RX = 'f7ee0002-6b2e-4c1a-9d5e-1f0a3c7b2d40'
VENDOR_TX = 'f7ee0003-6b2e-4c1a-9d5e-1f0a3c7b2d40'
HID_REPORT = '00002a4d-0000-1000-8000-00805f9b34fb'
REPORT_REFERENCE = '00002908-0000-1000-8000-00805f9b34fb'


def device_path(bus, address):
    om = dbus.Interface(bus.get_object('org.bluez', '/'), 'org.freedesktop.DBus.ObjectManager')
    objs = om.GetManagedObjects()
    suffix = '/dev_' + address.upper().replace(':', '_')
    for path in objs:
        if path.endswith(suffix):
            return path, objs
    raise SystemExit(f'{address}: not known to BlueZ (pair it first)')


class BleLink:
    def __init__(self, address, timeout=10.0):
        dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
        self.bus = dbus.SystemBus()
        self.loop = GLib.MainLoop()
        path, objs = device_path(self.bus, address)
        dev = self.bus.get_object('org.bluez', path)
        props = dbus.Interface(dev, 'org.freedesktop.DBus.Properties')
        if not props.Get('org.bluez.Device1', 'Connected'):
            dbus.Interface(dev, 'org.bluez.Device1').Connect(timeout=timeout)
        end = time.monotonic() + timeout
        while not props.Get('org.bluez.Device1', 'ServicesResolved'):
            if time.monotonic() > end:
                raise SystemExit(f'{address}: services not resolved')
            self.spin(0.1)
        om = dbus.Interface(self.bus.get_object('org.bluez', '/'), 'org.freedesktop.DBus.ObjectManager')
        self.objs = om.GetManagedObjects()
        self.path = path
        self.chars = {}  # uuid -> [char path]
        for p, ifs in self.objs.items():
            c = ifs.get('org.bluez.GattCharacteristic1')
            if c and p.startswith(path + '/'):
                self.chars.setdefault(str(c['UUID']), []).append(p)

    def spin(self, seconds):
        ctx = self.loop.get_context()
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            ctx.iteration(False)
            time.sleep(0.002)

    def char(self, path):
        return dbus.Interface(self.bus.get_object('org.bluez', path), 'org.bluez.GattCharacteristic1')

    def subscribe(self, path, callback):
        def changed(iface, changed, invalidated, path=path):
            if 'Value' in changed:
                callback(path, bytes(changed['Value']))
        self.bus.add_signal_receiver(changed, 'PropertiesChanged', 'org.freedesktop.DBus.Properties',
                                     'org.bluez', path)
        self.char(path).StartNotify()

    def hid_inputs(self):
        """{char path: report id} of the HID input reports"""
        out = {}
        for p in self.chars.get(HID_REPORT, []):
            for dp, ifs in self.objs.items():
                d = ifs.get('org.bluez.GattDescriptor1')
                if d and dp.startswith(p + '/') and str(d['UUID']) == REPORT_REFERENCE:
                    ref = bytes(dbus.Interface(self.bus.get_object('org.bluez', dp),
                                               'org.bluez.GattDescriptor1').ReadValue({}))
                    if ref[1] == 1:
                        out[p] = ref[0]
        return out


class BlePort:
    """A transport of fxctl.Link (write(data), read_exact(n, timeout)): the freex service's rx / tx"""

    def __init__(self, address):
        self.link = BleLink(address)
        self.rx = bytearray()
        tx = self.link.chars.get(VENDOR_TX)
        rx = self.link.chars.get(VENDOR_RX)
        if not tx or not rx:
            raise SystemExit('no freex configuration service (not our firmware?)')
        self.write_char = self.link.char(rx[0])
        self.link.subscribe(tx[0], lambda p, v: self.rx.extend(v))
        self.link.spin(0.3)

    def write(self, data):
        self.rx.clear()
        mtu = 180  # under the negotiated ATT MTU (247) - 3
        for off in range(0, len(data), mtu):
            self.write_char.WriteValue(dbus.Array(data[off:off + mtu], signature='y'), {'type': 'request'})

    def read_exact(self, n, timeout):
        end = time.monotonic() + timeout
        while len(self.rx) < n:
            if time.monotonic() > end:
                raise TimeoutError(f'timeout ({len(self.rx)} of {n} bytes)')
            self.link.spin(0.01)
        data = bytes(self.rx[:n])
        del self.rx[:n]
        return data
