#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""fatcheck.py IMAGE [START_SECTOR] [--ls] [--get DIR]: an independent, read-only FAT16 checker for Atari partitions
(any sector size). Prints problems; exit 1 if there are any. Written apart from installer/fatimg.c, to judge it."""
import sys, struct, os
def die(m): print('PROBLEM', m); sys.exit(1)
class Vol:
    def __init__(s, path, start):
        s.f = open(path, 'rb'); s.base = start * 512; s.f.seek(s.base); b = s.f.read(512)
        s.bps, s.spc, s.res, s.nf, s.root, tot, s.med, s.spf = struct.unpack_from('<HBHBHHBH', b, 11); s.n = tot or struct.unpack_from('<I', b, 32)[0]
        s.rs = s.res + s.nf * s.spf; s.rl = (s.root * 32 + s.bps - 1) // s.bps; s.ds = s.rs + s.rl; s.ncl = (s.n - s.ds) // s.spc; s.cb = s.bps * s.spc
        s.fats = [s.sec(s.res + i * s.spf, s.spf) for i in range(s.nf)]; s.fat = struct.unpack('<%dH' % (len(s.fats[0]) // 2), s.fats[0]); s.bad = []; s.used = {}; s.files = {}; s.dirs = 0
    def sec(s, n, c): s.f.seek(s.base + n * s.bps); return s.f.read(c * s.bps)
    def clu(s, c): return s.sec(s.ds + (c - 2) * s.spc, s.spc)
    def chain(s, c, who):
        r = []
        while True:
            if not 2 <= c < s.ncl + 2: s.bad.append('%s: cluster %d out of range' % (who, c)); return r
            if c in s.used: s.bad.append('%s: cluster %d also belongs to %s' % (who, c, s.used[c])); return r
            s.used[c] = who; r.append(c); c = s.fat[c]
            if c >= 0xFFF8: return r
            if c == 0: s.bad.append('%s: chain runs into a free cluster' % who); return r
    def walk(s, data, path, me, up):
        seen = set(); end = False
        for o in range(0, len(data), 32):
            e = data[o:o + 32]
            if e[0] == 0:
                end = True; continue
            if end and any(e): s.bad.append('%s: entry after the end mark at %d' % (path or '/', o)); break
            if end or e[0] == 0xE5 or e[11] == 0x0F: continue
            nm = e[:8].decode('latin1').rstrip() + ('.' + e[8:11].decode('latin1').rstrip() if e[8:11].strip() else ''); at = e[11]; c, z = struct.unpack_from('<HI', e, 26)
            if at & 8: s.label = nm; continue
            if nm in ('.', '..'):
                if c != (me if nm == '.' else up): s.bad.append('%s/%s points to %d, not %d' % (path, nm, c, me if nm == '.' else up))
                continue
            if nm in seen: s.bad.append('%s/%s is there twice' % (path, nm))
            seen.add(nm); full = path + '/' + nm
            if at & 0x10:
                s.dirs += 1; ch = s.chain(c, full); s.walk(b''.join(map(s.clu, ch)), full, c, me)
            else:
                ch = s.chain(c, full) if c else []
                if len(ch) != (z + s.cb - 1) // s.cb: s.bad.append('%s: %d bytes in %d clusters of %d' % (full, z, len(ch), s.cb))
                s.files[full] = (z, ch)
    def run(s):
        s.label = ''
        if any(x != s.fats[0] for x in s.fats): s.bad.append('the FAT copies differ in %d bytes' % sum(a != b for a, b in zip(*s.fats[:2])))
        s.walk(s.sec(s.rs, s.rl), '', 0, 0); lost = [c for c in range(2, s.ncl + 2) if 0 < s.fat[c] != 0xFFF7 and c not in s.used]
        if lost: s.bad.append('%d lost clusters' % len(lost))
        s.free = sum(1 for c in range(2, s.ncl + 2) if s.fat[c] == 0)
if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if not x.startswith('--')]; get = None
    if '--get' in sys.argv: get = a.pop()
    v = Vol(a[0], int(a[1]) if len(a) > 1 else 0); v.run()
    print('%s @%s: sectors of %d, %d clusters of %d, %d files, %d folders, %d KB free, label %r, FAT starts %s' % (os.path.basename(a[0]), a[1] if len(a) > 1 else 0, v.bps, v.ncl, v.cb, len(v.files), v.dirs, v.free * v.cb // 1024, v.label, v.fats[0][:6].hex()))
    if '--ls' in sys.argv:
        for k, (z, c) in sorted(v.files.items()): print('  %9d %s' % (z, k))
    if get:
        for k, (z, c) in v.files.items():
            p = get + k; os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(b''.join(map(v.clu, c))[:z])
    for b in v.bad[:12]: print('  PROBLEM', b)
    sys.exit(1 if v.bad else 0)
