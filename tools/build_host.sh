#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The game with no window, for a computer (after setup.sh):  sh tools/build_host.sh OUT
# OUT disc.bin --frames 3000 --shots 100 folder --wav sound.wav     (port/headless_psx.cpp has the rest)
set -e
G=work/gen; b=build/host; mkdir -p $b
{ echo '#include "mips.h"'
  for f in $G/apart_*.cpp; do n=$(basename $f .cpp); echo "extern \"C\" const NativePiece k_$n;"; done
  echo 'static const NativePiece *Get(int n, uint32_t) { switch (n) {'
  for f in $G/apart_*.cpp; do n=$(basename $f .cpp); echo "case $(echo ${n#apart_} | sed 's/^0*//'): return &k_$n;"; done
  echo '} return nullptr; } static bool on = (g_fetch = Get, true);'; } > $b/fetch.cpp
{ for f in $G/*.cpp; do n=$(basename $f .cpp); [ $b/$n.o -nt $f ] || case $n in apart_*) echo "-O1 -DkPiece=k_$n -c $f -o $b/$n.o";; *) echo "-O1 -c $f -o $b/$n.o";; esac; done
  for f in machine/psx*.cpp port/headless_psx.cpp port/interp_mips.cpp $b/fetch.cpp; do echo "-O2 -c $f -o $b/$(basename $f .cpp).o"; done
} | xargs -P${JOBS:-4} -L1 ${CXX:-g++} -std=gnu++20 -fno-strict-aliasing -w -Iruntime -Imachine -I$G
${CXX:-g++} $b/*.o -o "$1"
