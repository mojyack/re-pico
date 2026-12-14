#!/bin/bash
# fetch the morse micro sources the halow build reads into var/:
#   var/mm-iot-cmsis    MorseMicro/mm-iot-cmsis 1.11.0 (the regulatory database mmregdb, morselib)
#   var/morse-firmware  MorseMicro/morse-firmware mm8108-2.2.3 (the chip firmware and the bcf)
# parts already present are kept; delete them to fetch them again.

set -e

cd "$(dirname "$0")/../.."
mkdir -p var

# clone REPO TAG COMMIT DIR
clone() {
    [[ -e $4 ]] && return
    git -c advice.detachedHead=false clone -q --depth 1 --branch "$2" "https://github.com/MorseMicro/$1.git" "$4.tmp"
    [[ $(git -C "$4.tmp" rev-parse HEAD) == "$3" ]] || { echo "$1 $2 is not $3"; rm -rf "$4.tmp"; exit 1; }
    mv "$4.tmp" "$4"
}

clone mm-iot-cmsis 1.11.0 4a5c8f61f0c8980aa9734fcd196ce7a06799a07a var/mm-iot-cmsis
clone morse-firmware mm8108-2.2.3 db4b69fd212990c59c5f1712e23060cbb94276ec var/morse-firmware
