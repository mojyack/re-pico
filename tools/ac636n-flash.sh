#!/bin/sh
# write the flashed firmware of an ac636n in the mask rom's download mode (adapted from hanlinyue-freex
# sessions/001/tools/fxflash.sh): 2 backups -> compare -> image from the backup -> plan -> write, erase,
# read back -> compare. the chip stays in the download mode (reset: jluboottool.py reset).
#   ac636n-flash.sh DEVICE APP.bin VM_START OUTDIR
# needs root for the device; JLUT, PYTHON as in make/ac636n.mk.
set -e
[ $# = 4 ] || { echo "usage: $0 DEVICE APP.bin VM_START OUTDIR"; exit 1; }
DEV=$1; APP=$2; VM=$3; OUT=$(realpath -m "$4")
JLUT=${JLUT:-/tmp/re-pico/jlut}; PYTHON=${PYTHON:-/tmp/re-pico/venv/bin/python3}
TOOLS=$(dirname "$(realpath "$0")")
model=$(cat /sys/block/$(basename "$DEV")/device/model 2>/dev/null | tr -d ' ')
[ "$model" = UBOOT1.00 ] || { echo "$DEV is \"$model\", not UBOOT1.00"; exit 1; }
mkdir -p "$OUT"
jlut() {
    doas env PYTHONDONTWRITEBYTECODE=1 "$PYTHON" "$JLUT/jluboottool.py" --device "$DEV" "$@" >"$OUT/jlut.log" 2>&1 ||
        { cat "$OUT/jlut.log"; exit 1; }
}
echo "backup: $OUT/pre1.bin, pre2.bin"
jlut "read 0 0x80000 $OUT/pre1.bin"
jlut "read 0 0x80000 $OUT/pre2.bin"
cmp "$OUT/pre1.bin" "$OUT/pre2.bin"
python3 "$TOOLS/ac636n-mkimage.py" --dump "$OUT/pre1.bin" --app "$APP" -o "$OUT/image"
python3 "$TOOLS/ac636n-flashplan.py" "$OUT/pre1.bin" "$OUT/image/bank1.bin" "$VM" "$OUT/plan" | tee "$OUT/plan.txt"
B1=$OUT/image/bank1.bin
END=$(python3 -c "print(hex(0x1000 + $(stat -c %s "$B1")))")
KEEP=$(python3 -c "print(hex($VM - 0x2000))")
LEN=$(python3 -c "print(hex($KEEP - $END))")
echo "write 0x1000 bank1.bin, erase $END +$LEN, read back"
jlut "write 0x1000 $B1" "erase $END $LEN" "read 0 0x80000 $OUT/plan/after.bin"
cmp "$OUT/plan/after.bin" "$OUT/plan/expected.bin"
echo "read back == expected"
