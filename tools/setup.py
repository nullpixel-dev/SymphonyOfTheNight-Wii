#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Symphony of the Night's program (PlayStation, US, SLUS-00067, or SOTN Ultimate made from it), from the player's own disc, translated to C++:
setup.py DISC.bin OUT      (OUT/gen: the code; nothing of it is for a repository)
The game is a small program, a large one it loads at once (DRA.BIN) and nearly two hundred pieces: the heroes, the areas and bosses, the familiars
and the weapons. Where each goes was learnt from the sotn-decomp project. The areas are built each apart (Makefile) and loaded as the game loads them."""
import hashlib, json, os, re, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
def main(disc, out):
    os.makedirs(os.path.join(out, 'gen'), exist_ok=True)
    f = open(disc, 'rb')
    def sector(l): f.seek(l * 2352 + 24); return f.read(2048)
    def walk(l, n, p, to):
        d = b''.join(sector(l + i) for i in range((n + 2047) // 2048)); o = 0
        while o < len(d):
            if not d[o]: o = (o // 2048 + 1) * 2048; continue
            a, z = struct.unpack_from('<I', d, o + 2)[0], struct.unpack_from('<I', d, o + 10)[0]; name = d[o + 33:o + 33 + d[o + 32]]
            if name not in (b'\0', b'\1'):
                q = p + '/' + name.decode('latin1').split(';')[0]
                if d[o + 25] & 2: walk(a, z, q, to)
                else: to[q] = (a, z)
            o += d[o]
    r = sector(16); F = {}
    if r[1:6] != b'CD001': sys.exit('That is not a disc as a .bin of 2352 bytes a sector.')
    walk(struct.unpack_from('<I', r, 158)[0], struct.unpack_from('<I', r, 166)[0], '', F)
    if '/SLUS_000.67' not in F or '/DRA.BIN' not in F: sys.exit('That is not Symphony of the Night\'s US disc (SLUS-00067), nor SOTN Ultimate.')
    def get(q): a, z = F[q]; return b''.join(sector(a + i) for i in range((z + 2047) // 2048))[:z]
    P = [('DRA', 0x800A0000, get('/DRA.BIN'))]
    for n in ('RIC', 'RIC2', 'MARIA', 'MARIA2'):
        if '/BIN/%s.BIN' % n in F: P.append((n, 0x8013C000, get('/BIN/%s.BIN' % n)))
    for q in F:
        p = q.split('/')
        if p[1] in ('ST', 'BOSS') and p[-1] == p[2] + '.BIN': P.append((p[2], 0x80180000, get(q)))
        if p[1] == 'SERVANT' and p[-1].startswith('TT_'): P.append((p[-1][:-4], 0x80170000, get(q)))
    for n in ('BO6RIC2', 'SELRIC2'): # (the mod's)
        if '/BIN/%s.BIN' % n in F: P.append((n, 0x80180000, get('/BIN/%s.BIN' % n)))
    for w in '012': # (each weapon: its picture, then its code)
        q = '/BIN/WEAPON%s.BIN' % w
        if q not in F: continue
        b = get(q)
        for i in range(len(b) // 0x7000):
            x = b[i * 0x7000 + 0x4000:(i + 1) * 0x7000]; first = struct.unpack_from('<I', x)[0]
            if 0x8017A000 <= first < 0x80180000: P.append(('W%s_%02d' % (w, i), 0x8017A000 if first < 0x8017D000 else 0x8017D000, x))
    live = {}
    if '/BIN/CENP.BIN' in F: P.append(('CENP', 0x80180000, get('/BIN/CENP.BIN')[:0x60000]))
    if '/BIN/ULTIMATE.BIN' in F: # (SOTN Ultimate from 1.6 on: its own code, always there, in two parts, and what it reads when it is opened)
        u = get('/BIN/ULTIMATE.BIN'); a = get('/BIN/ARC_F2.BIN')
        def part(n, at, b, magic):
            if struct.unpack_from('<I', b)[0] != magic: sys.exit('SOTN Ultimate\'s %s is not where it was in 1.6: is this a newer version?' % n)
            P.append((n, at, b))
        for q in sorted(F): # (the areas for Screen: Full: other pictures, and in one of them other numbers in the code)
            m = re.fullmatch(r'.*/(FS_\w+)\.BIN', q)
            if m: P.append((m[1], 0x80180000, get(q)))
        part('ULT', 0x80099000, u[:0x7000], 0x31534552); part('ULT2', 0x801F7800, u[0x7000:0xC800], 0x32534552)
        part('OPTIONS', 0x8016DBF0, a[0x31BF0:0x34000], 0x80170000); part('HEROMENU', 0x80080FE4, a[0x34000:0x3A000], 0x554E4D43)
        part('ROLL', 0x801E8000, a[0x3A000:0x3C000], 0x31524443); part('BESTIARY', 0x801E8000, a[0x3C000:0x40000], 0x54534542)
        # the Japanese dub's banners: one code, the pictures and the area's number apart
        for o in range(0x40000, len(a), 0x2000):
            if struct.unpack_from('<I', a, o)[0] == 0x3142504A: P.append(('BANNER%d' % ((o - 0x40000) // 0x2000), 0x801E8000, a[o:o + 0x2000]))
        # Screen: Full changes numbers in the code as it runs: from its own table (fullscreen.c), eight bytes each
        high = [0x3402, 0x3403, 0x3404, 0x3405, 0x3406, 0x3408, 0x340B, 0x340C, 0x340E, 0x3411, 0x3412, 0x2446, 0x24C6, 0x2522, 0x2666]
        o = u.find(struct.pack('<15H', *high)); E = []
        if o < 0: sys.exit('SOTN Ultimate\'s table for Screen: Full was not found: is this a newer version?')
        o += 32
        while o + 8 <= len(u):
            w, classic, full = struct.unpack_from('<IHH', u, o); at = 0x80000000 | (w & 0x7FFFF) << 2
            if (w >> 19 & 31) >= 15 or classic == full or not 0x800A0000 <= at < 0x80200000: break
            E.append((at, high[w >> 19 & 31], classic, full)); o += 8
        if len(E) < 50: sys.exit('SOTN Ultimate\'s table for Screen: Full was not understood.')
        for i, (n, base, b) in enumerate(P):
            at = {x for x, h, c, g in E if base <= x < base + len(b) - 3 and struct.unpack_from('<I', b, x - base)[0] >> 16 == h and struct.unpack_from('<I', b, x - base)[0] & 0xFFFF in (c, g)}
            if n == 'DRA': at |= {base + k for k in range(0, len(b) - 3, 4) if struct.unpack_from('<I', b, k)[0] in (0x3404000A, 0x34040080)} # (Save music: which way a track is stopped)
            if at: live[str(i)] = ['0x%X' % x for x in sorted(at)]
        print('SOTN Ultimate 1.6: %d numbers the game changes in its code' % len(E))
    subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'disc_exe.py'), disc, os.path.join(out, 'exe.bin'), 'SLUS_000.67'])
    exe = open(os.path.join(out, 'exe.bin'), 'rb').read(); body = exe[2048:]; words = struct.unpack('<%dI' % (len(body) // 4), body[:len(body) & ~3])
    ends = [i for i, x in enumerate(words) if x == 0x03E00008 and i < 0x20000 // 4]
    # the two places it waits for the blank: in VSync, by what the library's instructions are
    want = [((0x8C620000, 0, 0x02021026, 0x00441024, 0x1040FFFB), 0), ((0x8FA20010, 0, 0x2442FFFF, 0xAFA20010, 0x8FA20010, 0, 0x1443000C), 0)]
    waits = []
    for pat, o in want:
        k = [i for i in range(len(words) - len(pat)) if words[i:i + len(pat)] == pat]
        if len(k) != 1: sys.exit('The program\'s wait for the TV was not found (%d places): is this another version?' % len(k))
        waits.append('0x%X' % (0x80010000 + 4 * (k[0] + o)))
    table, data, o = [], [], 2
    for n, a, x in P: k = (len(x) + 2047) // 2048; table += [o, len(x)]; data.append(x.ljust(k * 2048, b'\0')); o += k
    if len(P) * 8 > 4096: sys.exit('Too many pieces.')
    open(os.path.join(out, 'ovl.bin'), 'wb').write(struct.pack('<%dI' % len(table), *table).ljust(4096, b'\0') + b''.join(data))
    apart = [i for i, p in enumerate(P) if p[1] == 0x80180000]
    # what the others call in SOTN Ultimate's own pieces (nothing in those pieces themselves need call it)
    calls = {0x80000000 | (w & 0x3FFFFFF) << 2 for n, a, x in P for w in struct.unpack('<%dI' % (len(x) // 4), x[:len(x) & ~3]) if w >> 26 == 3} | {0x80000000 | (w & 0x3FFFFFF) << 2 for w in words if w >> 26 == 3}
    kept = {w for n, a, x in P for w in struct.unpack('<%dI' % (len(x) // 4), x[:len(x) & ~3]) if 0x80080000 <= w < 0x80200000 and not w & 3}
    called = {}
    for i, (n, a, x) in enumerate(P):
        if n == 'DRA': # (what it keeps for those: a few routines among its pictures)
            called[str(i)] = ['0x%X' % t for t in sorted({0x80000000 | (w & 0x3FFFFFF) << 2 for m, b, y in P if m.startswith('ULT') for w in struct.unpack('<%dI' % (len(y) // 4), y[:len(y) & ~3]) if w >> 26 == 3}) if a + 4 <= t < a + len(x)]
        if n.rstrip('0123456789') not in ('ULT', 'OPTIONS', 'HEROMENU', 'ROLL', 'BESTIARY', 'BANNER'): continue
        ws = struct.unpack('<%dI' % (len(x) // 4), x[:len(x) & ~3]); t = {t for t in calls if a + 4 <= t < a + len(x)}
        for k in kept: # (and where one keeps the place of a routine: it starts as routines do)
            j = (k - a) // 4
            if a + 8 <= k < a + len(x) and (ws[j] >> 16 == 0x27BD and ws[j] & 0x8000 or ws[j] and ws[j - 2] == 0x03E00008 and 0x03E00008 in ws[j:j + 64]): t.add(k)
        called[str(i)] = ['0x%X' % v for v in sorted(t)]
    code = {'program': 'exe.bin', 'base': '0x80010000', 'entry': '0x%X' % struct.unpack_from('<I', exe, 16)[0], 'code': ['0x80010800', '0x%X' % (0x80010000 + 4 * (ends[-1] + 2))], 'waits': waits, 'also': [], 'held': True, 'live': live,
            'overlays': {'file': 'ovl.bin', 'count': len(P), 'at': ['0x%X' % p[1] for p in P], 'apart': apart, 'also': called}}
    json.dump(code, open(os.path.join(out, 'code.json'), 'w'), indent=1); json.dump([p[0] for p in P], open(os.path.join(out, 'names.json'), 'w'))
    gen = os.path.join(out, 'gen'); ours = {'overlay_%02d.cpp' % i for i in range(len(P)) if i not in apart} | {'apart_%03d.cpp' % i for i in apart}
    for n in os.listdir(gen):
        if (n.startswith('overlay_') or n.startswith('apart_')) and n not in ours: os.remove(os.path.join(gen, n)) # (another disc's)
    subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'recomp_mips.py'), os.path.join(out, 'code.json'), gen])
    h = hashlib.sha256()
    for n in sorted(os.listdir(gen)):
        if n.endswith(('.cpp', '.h')) and n != 'native_id.cpp': h.update(open(os.path.join(gen, n), 'rb').read())
    for n in ('runtime/mips.h', 'wii/piece.ld'): h.update(open(os.path.join(ROOT, n), 'rb').read())
    t = '#include <cstdint>\nextern const uint32_t kPackId;\nconst uint32_t kPackId = 0x%su; // (the program and the areas\' code are of one make)\n' % h.hexdigest()[:8]; q = os.path.join(gen, 'native_id.cpp')
    if not os.path.exists(q) or open(q).read() != t: open(q, 'w').write(t)
main(*sys.argv[1:3])
