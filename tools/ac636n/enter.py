#!/usr/bin/env python3
"""Switch an AC636N running the vendor's stock firmware into the mask ROM's USB download mode.

    doas tools/ac636n/enter.py /dev/sdX     # the stock firmware's disk (SCSI "BR25 UDISK", no medium)

The stock firmware (JieLi sdk) jumps to the mask ROM on any SCSI vendor command 0xFB / 0xFC / 0xFD to its
UDISK (msd_upgrade.c, private_scsi_cmd); the command itself fails. The device comes back as "UBOOT1.00",
whose disk is printed for `make ... DEVICE=/dev/sdY flash` (docs/ac636n-flash.md).
Our firmware has no UDISK: `subprojects/freex/tools/fxctl.py download` instead.
Needs kagaimiq/jl-uboot-tool (env JLUT, default var/jlut, tools/ac636n/setup.sh) for its SCSI access.
"""
import glob, os, sys, time

JLUT = os.environ.get('JLUT', os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../var/jlut'))
sys.path.insert(0, JLUT)
from scsiio import SCSIDev  # noqa: E402
from scsiio.common import SCSIException  # noqa: E402


def model(disk):
    try:
        return open(f'/sys/block/{os.path.basename(disk)}/device/model').read().strip()
    except OSError:
        return ''


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    disk = sys.argv[1]
    if model(disk) != 'UDISK':
        sys.exit(f'{disk} is "{model(disk)}", not the stock firmware\'s UDISK')
    before = {d for d in glob.glob('/dev/sd?') if model(d) == 'UBOOT1.00'}
    dev = SCSIDev(disk)
    try:
        dev.execute(bytes([0xfc, 0x09]) + bytes(14), None, bytearray(16))
    except (SCSIException, OSError):
        pass  # expected: the firmware leaves for the rom without answering
    dev.close()
    end = time.monotonic() + 15
    while time.monotonic() < end:
        new = sorted({d for d in glob.glob('/dev/sd?') if model(d) == 'UBOOT1.00'} - before)
        if new:
            print(new[0])
            return
        time.sleep(0.5)
    sys.exit('no UBOOT1.00 disk appeared (connect the device to a root port, not behind a shared hub)')


main()
