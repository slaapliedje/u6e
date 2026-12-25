#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""talk_frames.py MKV: a recording of a talk opening and closing (talk_frames.sh). The picture must change as a whole twice, each time from one
frame to the next: more changes are half-drawn pictures or wrong colours."""
import subprocess, sys
import numpy as np
W, H = 720, 540
p = subprocess.Popen(['ffmpeg', '-v', 'quiet', '-i', sys.argv[1], '-fps_mode', 'passthrough', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
prev, n, ev = None, 0, []
while True:
    b = p.stdout.read(W * H * 3)
    if len(b) < W * H * 3: break
    f = np.frombuffer(b, np.uint8).reshape(H, W, 3)
    if prev is not None:
        d = (f != prev).any(2).mean()
        if d > 0.10: ev.append((n, round(100 * d)))
    prev = f; n += 1
ok = n > 1000 and len(ev) == 2
print(f"{sys.argv[1].split('/')[-2]}: {n} frames, whole-picture changes at (frame, %) {ev}: {'ok' if ok else 'WRONG'}")
sys.exit(0 if ok else 1)
