#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""mkicon.py — Workbench icons (.info) for the Amiga release (docs/design/amiga_port.md, step 6).

    mkicon.py tool    OUT.info [STACK]     the game or converter: a WBTOOL icon
    mkicon.py drawer  OUT.info             a game folder: a WBDRAWER icon
    mkicon.py convert OUT.info [STACK]     the converter's own picture, else as tool

The images are our own 4-colour pictures in the Workbench 2/3 palette (0 grey, 1 black, 2 white,
3 blue); nothing comes from the games. Format: the OS 2/3 DiskObject (workbench/workbench.h), big-endian:
  DiskObject (78 bytes: magic 0xE310, version 1, a Gadget whose GadgetRender/SelectRender are non-zero
  when an Image follows, UserData = 1 for an OS 2 icon, do_Type, stack size, positions NO_ICON_POSITION)
  [DrawerData: a NewWindow (48) + CurrentX/Y (8), drawers only]
  Image header (20: left, top, width, height, depth, ImageData != 0, PlanePick, PlaneOnOff, NextImage)
  + the planes, each row padded to 16 bits; the same again for the selected image
  [DrawerData2: flags (4) + view modes (2), drawers only, after everything else].
"""
import struct, sys

NO_POS = 0x80000000

def ankh(w=44, h=29):
    """the game's picture: an ankh, from shapes (a ring, a crossbar, a flared stem), white with a blue
    shade on its lower-right edges and a black outline, as a picture string like the others"""
    cx, cy, ro, ri = w / 2 - 0.5, 9.0, 6.3, 3.9
    def solid(x, y):
        dx, dy = (x - cx) / 0.9, (y - cy) / 1.25
        d = (dx * dx + dy * dy) ** 0.5
        if ri <= d <= ro and y <= 16: return True                      # the ring
        if 15 <= y <= 18 and 6 <= x <= w - 7: return True              # the crossbar
        if 15 <= y <= 26:                                              # the stem, wider at the foot
            half = 2.0 + (y - 15) * 0.3
            if abs(x - cx) <= half: return True
        return False
    f = [[solid(x, y) for x in range(w)] for y in range(h)]
    rows = []
    for y in range(h):
        r = ""
        for x in range(w):
            if f[y][x]:
                edge = (x + 1 >= w or not f[y][x + 1]) or (y + 1 >= h or not f[y + 1][x])
                r += "3" if edge else "2"
            elif any(0 <= y + dy < h and 0 <= x + dx < w and f[y + dy][x + dx]
                     for dy in (-1, 0, 1) for dx in (-1, 0, 1)):
                r += "1"
            else:
                r += "."
        rows.append(r)
    return "\n".join(rows)


GAME = ankh()

CONVERT = """
................................................
..1111111111111111111...........................
..1333333333333333331...........................
..1332222222222222331...........................
..1332222222222222331...........................
..1333333333333333331..............11...........
..1333333333333333331..............121..........
..1331111111111113331..............1221.........
..1331222222222213331..11111111111112221.......
..1331222111122213331..1222222222222222221......
..1331222111122213331..12222222222222222221.....
..1331222111122213331..1222222222222222221......
..1331222222222213331..11111111111112221.......
..1111111111111111111..............1221.........
...................................121..........
...................................11...........
................................................
.......................1111111111111111111......
.......................1333333333333333331......
.......................1322222222222222231......
.......................1323332333233323231......
.......................1322222222222222231......
.......................1323323332333223231......
.......................1322222222222222231......
.......................1111111111111111111......
"""

DRAWER = """
................................................
......11111111111111111111111111111111111.......
.....1333333333333333333333333333333333331......
....133222222222222222222222222222222222331.....
....132222222222222222222222222222222222231.....
....132222222222222222222222222222222222231.....
....133333333333333333333333333333333333331.....
....132222222222222222222222222222222222231.....
....132222222222222211111111222222222222231.....
....132222222222222213333331222222222222231.....
....132222222222222211111111222222222222231.....
....132222222222222222222222222222222222231.....
....133333333333333333333333333333333333331.....
....132222222222222222222222222222222222231.....
....132222222222222211111111222222222222231.....
....132222222222222213333331222222222222231.....
....132222222222222211111111222222222222231.....
....132222222222222222222222222222222222231.....
....111111111111111111111111111111111111111.....
.....11.............................11..........
"""


def grid(pic):
    rows = [r for r in pic.strip("\n").split("\n")]
    w = max(len(r) for r in rows)
    return [[0 if c in ". " else int(c) for c in r.ljust(w, ".")] for r in rows], w, len(rows)


def image(px, w, h, invert=False):
    """Image header + 2 bitplanes. invert: the selected image swaps grey and blue, black and white."""
    swap = {0: 3, 3: 0, 1: 2, 2: 1}
    bpr = ((w + 15) // 16) * 2
    planes = b""
    for p in range(2):
        for y in range(h):
            row = bytearray(bpr)
            for x in range(w):
                c = px[y][x]
                if invert:
                    c = swap[c]
                if (c >> p) & 1:
                    row[x // 8] |= 0x80 >> (x % 8)
            planes += bytes(row)
    hdr = struct.pack(">hhhhhIBBI", 0, 0, w, h, 2, 1, 3, 0, 0)
    return hdr + planes


def diskobject(kind, pic, stack):
    px, w, h = grid(pic)
    wb_type = {"tool": 3, "drawer": 2}[kind]
    gadget = struct.pack(">IhhhhHHHIIIiIHI",
                         0, 0, 0, w, h + 1,
                         0x0006,              # GFLG_GADGIMAGE | GFLG_GADGHIMAGE: a picture, and a second one when selected
                         0x0003,              # GACT_RELVERIFY | GACT_IMMEDIATE
                         0x0001,              # GTYP_BOOLGADGET
                         1, 1, 0, 0, 0, 0,
                         1)                   # UserData: WB_DISKREVISION (an OS 2 icon)
    drawer = kind == "drawer"
    do = struct.pack(">HH", 0xE310, 1) + gadget + struct.pack(">BBIIIIIIi",
                         wb_type, 0, 0, 0, NO_POS, NO_POS, 1 if drawer else 0, 0, stack)
    assert len(do) == 78, len(do)
    out = do
    if drawer:
        # NewWindow: 50,30 400x150, pens -1, no IDCMP/flags of our own; Workbench fills the rest in
        nw = struct.pack(">hhhhBBIIIIIIIhhHHH", 50, 30, 400, 150, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0,
                         90, 40, 0xFFFF, 0xFFFF, 1)
        assert len(nw) == 48, len(nw)
        out += nw + struct.pack(">ii", 0, 0)
    out += image(px, w, h) + image(px, w, h, invert=True)
    if drawer:
        out += struct.pack(">IH", 0, 0)       # DrawerData2: show icons, the default view
    return out


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    kind, path = sys.argv[1], sys.argv[2]
    stack = int(sys.argv[3]) if len(sys.argv) > 3 else 16384
    if kind == "tool":
        data = diskobject("tool", GAME, stack)
    elif kind == "convert":
        data = diskobject("tool", CONVERT, stack)
    elif kind == "drawer":
        data = diskobject("drawer", DRAWER, 0)
    else:
        sys.exit(__doc__)
    with open(path, "wb") as f:
        f.write(data)


if __name__ == "__main__":
    main()
