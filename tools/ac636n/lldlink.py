#!/usr/bin/env python3
"""(from hanlinyue-freex tools/lldlink.py) Run ld.lld for the BR25 and allow the calls that reach their target only through the 32 MiB wrap.

    tools/ac636n/lldlink.py LD.LLD ARGS...

The SDK's code calls between flash (0x1e00000-), RAM (0x10000-) and the mask ROM (0x117d..) with the 4-byte
call, whose reach is +-4 MiB (R_PI32V2_LONG_JUMP_23M2: a 22-bit count of halfwords). The CPU's addresses
wrap at 32 MiB, so a call reaches its target when the distance modulo 32 MiB is within +-4 MiB; the field is
the distance's low 22 bits either way. JieLi's ld writes it without a check (--dont-complain-call-overflow);
ld.lld reports it as out of range, and with --noinhibit-exec writes the same low bits.

This runs ld.lld with --noinhibit-exec --error-limit=0, drops the range reports of R_PI32V2_LONG_JUMP_23M2
whose distance fits after the wrap, prints how many there were, and fails on any other diagnostic (which
--noinhibit-exec would have let through) and on a call that does not fit even with the wrap.
"""
import os
import re
import subprocess
import sys

RANGE = re.compile(r"^ld\.lld: (?:warning|error): .*: relocation R_PI32V2_LONG_JUMP_23M2 out of range: (-?\d+) "
                   r"is not in \[-2097152, 2097151\]")
# diagnostics that are not problems of the program
HARMLESS = [
    # an explicit address in the script; GNU ld aligns inside the section from it too
    re.compile(r"^ld\.lld: warning: address \(0x[0-9a-f]+\) of section \S+ is not a multiple of alignment"),
]


def wraps_ok(v):
    """v: the distance in halfwords; the CPU wraps at 32 MiB = 2^24 halfwords"""
    w = (v + (1 << 23)) % (1 << 24) - (1 << 23)
    return -(1 << 21) <= w < (1 << 21)


def main():
    cmd = [sys.argv[1], "--noinhibit-exec", "--error-limit=0"] + sys.argv[2:]
    p = subprocess.run(cmd, stderr=subprocess.PIPE, text=True)
    wrapped, bad, report = 0, False, []
    skipping = False
    for line in p.stderr.splitlines():
        if line.startswith(">>>") or not line.strip():
            if not skipping:
                report.append(line)
            continue
        m = RANGE.match(line)
        if m and wraps_ok(int(m.group(1))):
            wrapped += 1
            skipping = True
            continue
        skipping = False
        report.append(line)
        if not any(h.match(line) for h in HARMLESS):
            bad = True
    if report:
        print("\n".join(report), file=sys.stderr)
    if p.returncode != 0 or bad:
        if "-o" in sys.argv:
            try:
                os.remove(sys.argv[sys.argv.index("-o") + 1])
            except OSError:
                pass
        sys.exit("lldlink: link failed (the output is removed)")
    print(f"lldlink: {wrapped} calls reach their target through the 32 MiB wrap", file=sys.stderr)


if __name__ == "__main__":
    main()
