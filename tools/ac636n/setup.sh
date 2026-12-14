#!/bin/bash
# set up the ac636n build environment and flash tools in var/:
#   var/pi32v2-llvm-23.1.7-2  the toolchain (github.com/jvitkauskas/pi32v2-llvm)
#   var/jlut                  kagaimiq/jl-uboot-tool (the mask rom's download mode, docs/ac636n-ram-run.md)
#   var/venv                  python with jl-uboot-tool's dependencies
# parts already present are kept; delete them to set them up again.

set -e

cd "$(dirname "$0")/../.."
mkdir -p var

PI32V2_VERSION=23.1.7-2
PI32V2_DIR=var/pi32v2-llvm-$PI32V2_VERSION
JLUT_COMMIT=adb3f18

if [[ ! -e $PI32V2_DIR ]]; then
    case $(uname -m) in
    x86_64)
        arch=x64
        sum=cf889baf870ab959609343ba42bb5141dca731ed4fde96a24d8e8a97258a4257
        ;;
    aarch64)
        arch=arm64
        sum=fcb0fe5ba06aaaeac3f9734c5813030b7dc975a9447a853f98fa374521f83e86
        ;;
    *)
        echo "no pi32v2-llvm release for $(uname -m)"
        exit 1
        ;;
    esac
    name=pi32v2-llvm-$PI32V2_VERSION-linux-$arch
    tmp=$(mktemp -d var/pi32v2-XXXXXX)
    trap 'rm -rf "$tmp"' EXIT
    curl -fL -o "$tmp/$name.tar.xz" \
        "https://github.com/jvitkauskas/pi32v2-llvm/releases/download/pi32v2-$PI32V2_VERSION/$name.tar.xz"
    echo "$sum  $tmp/$name.tar.xz" | sha256sum -c -
    tar xJf "$tmp/$name.tar.xz" -C "$tmp"
    mv "$tmp/$name" "$PI32V2_DIR"
    rm -rf "$tmp"
    trap - EXIT
fi

if [[ ! -e var/jlut ]]; then
    git clone https://github.com/kagaimiq/jl-uboot-tool var/jlut.tmp
    git -C var/jlut.tmp checkout -q $JLUT_COMMIT
    # linux port fix: open the scsi device non-blocking
    sed -i 's/self.fd = os.open(path, os.O_RDWR)$/self.fd = os.open(path, os.O_RDWR | os.O_NONBLOCK)/' \
        var/jlut.tmp/scsiio/linuxport.py
    grep -q 'os.O_RDWR | os.O_NONBLOCK' var/jlut.tmp/scsiio/linuxport.py
    mv var/jlut.tmp var/jlut
fi

if [[ ! -e var/venv ]]; then
    python3 -m venv var/venv
    var/venv/bin/pip install -q -r var/jlut/requirements.txt || { rm -rf var/venv; exit 1; }
fi
