#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tcmp.py BASE NOW: are two transcripts.json the same? (tools/bot/smoke.sh)

A conversation's text reaches the bot at the end of the engine's status line, whose buffer is 1400 bytes
(render/gamedemo.c g_bot_ln). The fields before it vary in width (cfree, the free pool in KB, has two digits
or three), so a long text can end a character or two sooner or later from one program to another. Two such
texts are the same up to the shorter one; everything else must match exactly. Prints how many texts it let
through that way; exit 0 = the same."""
import json, re, sys

CUT = 600     # a text at least this long may have been cut by the line's end
SLACK = 8     # by at most this many characters

def same(a, b, cut):
    if type(a) is not type(b): return False
    if isinstance(a, dict): return a.keys() == b.keys() and all(same(a[k], b[k], cut) for k in a)
    if isinstance(a, list): return len(a) == len(b) and all(same(x, y, cut) for x, y in zip(a, b))
    if isinstance(a, str) and a != b:
        a, b = (re.sub(r'[ |*]+', ' ', x).strip() for x in (a, b))       # line breaks and waits are layout, not words (2026-12-29)
        if a == b: return True
        s, l = sorted((a, b), key=len)
        if len(s) >= CUT and l.startswith(s) and len(l) - len(s) <= SLACK:
            cut.append(len(s)); return True
        return False
    return a == b

def main():
    base, now = (json.load(open(f)) for f in sys.argv[1:3])
    cut = []
    ok = same(base, now, cut)
    if ok and cut: print('(transcripts: %d long text(s) cut at a different place by the status line)' % len(cut))
    sys.exit(0 if ok else 1)

if __name__ == '__main__': main()
