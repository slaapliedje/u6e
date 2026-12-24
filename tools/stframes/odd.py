#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""odd.py still|talk AVI OUT.png: judge a recording of the ST's screen (run.sh).

still: nothing moves but the flames, the crosshair cursor and the pointer, so the panel's upper part, the command
       bar and the map's left frame must be the same in every frame (a few late pixels in one row are let pass).
talk:  a talk opens and closes: the screen may change as a whole twice (the talk's picture, then the game's), each time from
       one frame to the next. More changes are half-drawn pictures or wrong colours.
OUT.png: up to six of the offending frames.
"""
import collections, subprocess, sys
import numpy as np
from PIL import Image

W, H, X0, Y0 = 832, 552, 96, 56            # Hatari's recording of ST low with borders; the 640 x 400 screen in it

def frames(path):
    p = subprocess.Popen(['ffmpeg', '-v', 'quiet', '-i', path, '-fps_mode', 'passthrough', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'],
                         stdout=subprocess.PIPE)
    while True:
        b = p.stdout.read(W * H * 3)
        if len(b) < W * H * 3: return
        yield np.frombuffer(b, np.uint8).reshape(H, W, 3)[Y0:Y0+400:2, X0:X0+640:2]     # 200 x 320

def sheet(out, bad):
    if not bad: return
    im = Image.new('RGB', (324 * min(3, len(bad)), 204 * ((len(bad) + 2) // 3)), 'red')
    for i, f in enumerate(bad): im.paste(Image.fromarray(f), (2 + 324 * (i % 3), 2 + 204 * (i // 3)))
    im.save(out)

PARTS = ((slice(2, 104), slice(172, 317)), (slice(183, 200), slice(5, 167)), (slice(8, 176), slice(0, 8)))   # rows, columns that stand still

def small(f, good):      # one row, a few pixels: its colours came a moment after its left edge (an interrupt held up within the row)
    rows, px = set(), 0
    for r, c in PARTS:
        d = (f[r, c] != good[r, c]).any(2); rows |= {r.start + int(y) for y in np.nonzero(d.any(1))[0]}; px += int(d.sum())
    return len(rows) == 1 and px <= 40

def still(path, out):
    seen, first, n = collections.Counter(), {}, 0
    for f in frames(path):
        k = b''.join(f[r, c].tobytes() for r, c in PARTS)
        seen[k] += 1; first.setdefault(k, f.copy()); n += 1
    if n < 500: print(f'{path}: only {n} frames recorded'); return 1
    good = seen.most_common(1)[0][0]; tiny = {k for k in seen if k != good and small(first[k], first[good])}
    bad = [k for k in seen if k != good and k not in tiny]; odd = sum(seen[k] for k in bad)
    print(f'{path}: {n} frames, {odd} not whole' + (f' ({sum(seen[k] for k in tiny)} with a few pixels of one row late, let pass)' if tiny else ''))
    sheet(out, [first[k] for k in bad[:6]])
    return 1 if odd else 0

def talk(path, out):
    prev, changes, pics, n = None, [], [], 0
    for f in frames(path):
        a = f.astype(np.int16)
        if prev is not None:
            rows = np.nonzero((np.abs(a - prev).sum(2) > 0).mean(1) > 0.5)[0]
            if len(rows): changes.append(n); pics.append(f.copy())
        prev = a; n += 1
    ok = len(changes) == 2 and changes[1] - changes[0] > 50
    print(f'{path}: {n} frames, the picture changes at {changes[:12]}{"" if ok else " (want: once when the talk opens, once when it closes)"}')
    if not ok: sheet(out, pics[:6])
    return 0 if ok else 1

sys.exit({'still': still, 'talk': talk}[sys.argv[1]](sys.argv[2], sys.argv[3]))
