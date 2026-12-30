#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The areas' code put into one file: pack.py OUT GEN ROOM(hex) MOST piece.bin ... (each named by its number)"""
import os, re, struct, sys
out, gen, room, most = sys.argv[1], sys.argv[2], int(sys.argv[3], 16), int(sys.argv[4]); P = sys.argv[5:]
ident = int(re.search(r'0x([0-9a-f]+)u', open(os.path.join(gen, 'native_id.cpp')).read()).group(1), 16)
head, data, at = [], b'', (16 + 12 * len(P) + 31) & ~31
for p in sorted(P):
    b = open(p, 'rb').read(); n = int(os.path.basename(p)[:3])
    if len(b) > most: sys.exit('area %d is %d bytes: more than its room, %d' % (n, len(b), most))
    if struct.unpack_from('>II', b) != (0x50495843, n): sys.exit('area %d does not start as it should' % n)
    b = b.ljust((len(b) + 31) & ~31, b'\0'); head += [n, at + len(data), len(b)]; data += b
open(out, 'wb').write(struct.pack('>4I', 0x534F544E, len(P), ident, room).ljust(16) + struct.pack('>%dI' % len(head), *head).ljust(at - 16, b'\0') + data)
print('%s: %d areas, %d KB, the largest %d KB' % (out, len(P), (at + len(data)) >> 10, max(head[2::3]) >> 10))
