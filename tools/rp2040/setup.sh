#!/bin/bash

set -e

cd "$(dirname "$0")/../.."

if [[ ! -e var/uf2 ]]; then
    mkdir -p var
    git clone https://github.com/microsoft/uf2 var/uf2
fi
