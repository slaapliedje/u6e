// SPDX-License-Identifier: GPL-2.0-or-later
/* portlinestest.c: pl_map_face (the 68000's fast face mapping, render/portlines.h) against pl_row_colours + pl_map_row, the
 * definition: made-up faces and palettes, coarse ones too so that distances tie, both level ranges, slots left out, colours kept.
 * Built and run by `make portlinestest`; needs no game data. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../render/portlines.h"

static unsigned rnd(unsigned n) { static uint32_t s = 12345; s = s*1103515245u + 12345u; return (s >> 16) % n; }

int main(void)
{
    static uint8_t face[PL_W*PL_ROWS], rgb[768], lvl[48], words[PL_LINES], out[PL_W*PL_ROWS], ref[PL_W*PL_ROWS], same[256];
    static pl_work_t work; long bad = 0, ties = 0; int cases = 4000;
    for (int t = 0; t < cases; t++) {
        int maxlvl = t & 1 ? 15 : 7, coarse = t % 3 == 0, ncol = 1 + (int)rnd(t % 5 ? 60 : 256); unsigned avail = t % 7 ? 0xfff : rnd(4096);
        uint8_t code[16]; for (int i = 0; i < 16; i++) code[i] = (uint8_t)(17*i + 1);
        for (int i = 0; i < 768; i++) rgb[i] = (uint8_t)(coarse ? rnd(3)*21 : rnd(64));
        for (int i = 0; i < 48; i++) lvl[i] = (uint8_t)(coarse ? rnd(3)*(unsigned)(maxlvl/3) : rnd((unsigned)maxlvl + 1));
        for (int i = 0; i < PL_LINES; i += 2) { words[i] = (uint8_t)rnd(16); words[i+1] = (uint8_t)rnd(256); }
        for (int i = 0; i < PL_W*PL_ROWS; i++) face[i] = (uint8_t)(rnd(40) ? (rnd((unsigned)ncol)*37) & 255 : 255);
        for (int i = 0; i < 256; i++) same[i] = (uint8_t)(rnd(30) == 0);
        int use = t % 4 != 0;
        for (int y = 0; y < PL_ROWS; y++) {
            int16_t c[16][3]; uint8_t sl[PL_W];
            pl_row_colours(lvl, maxlvl, words + y*8, c); pl_map_row(face + y*PL_W, PL_W, rgb, c, avail, sl);
            for (int x = 0; x < PL_W; x++) { int v = sl[x], f = face[y*PL_W+x];
                ref[y*PL_W+x] = v == 255 ? 255 : use && same[f] ? 200 : code[v]; if (v != 255) ties += v < PL_FIXED; } }
        pl_map_face(face, PL_W, PL_ROWS, rgb, lvl, maxlvl, words, avail, code, use ? same : 0, 200, out, &work);
        for (int i = 0; i < PL_W*PL_ROWS; i++) bad += out[i] != ref[i];
    }
    printf("portlinestest: %d faces, %ld pixels on fixed colours, %ld differ: %s\n", cases, ties, bad, bad ? "FAIL" : "ALL PASS");
    return bad != 0;
}
