#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Translates the game's program from your own disc. Run once:  sh setup.sh "/path/to/the disc.bin"
set -e
[ $# = 1 ] || { echo 'usage: sh setup.sh "/path/to/the disc.bin"'; exit 1; }
[ -f "$1" ] || { echo "not there: $1"; exit 1; }
D="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
cd "$(dirname "$0")"
mkdir -p work
echo "Translating the game's program (a minute or so)"
python3 tools/setup.py "$D" work > work/setup.log || { tail -5 work/setup.log; exit 1; }
echo "Ready. Now run: make -j4"
