// SPDX-License-Identifier: GPL-2.0-or-later
/* planar_sprite.h — the front end's pictures drawn in planes (docs/design/native-planar-st.md, "The front end").
 * A picture is converted once, with the scene's 256 -> 16 table (rdr_ps_lut), to groups of 16 pixels: [plane 0..3] a word each, or
 * [mask][plane 0..3] where it has transparent pixels (255). Scenes are put together from those in a "stage", a screen
 * in the ST's layout that the caller gives, and the part composed is copied to the screen: no pixel is converted
 * twice, and a transparent one costs nothing. Included at file scope by rdr_st.c and rdr_ecs.c, as planar_layers.h is. */
#define PS_G 20                                             /* groups a row */
static uint16_t *g_ps;                                      /* the stage: 200 rows of PS_G groups of 4 plane words */
static uint8_t g_ps_lut[256];
void    rdr_ps_stage(uint16_t *mem) { g_ps = mem; }
void    rdr_ps_lut(const uint8_t *lut) { memcpy(g_ps_lut, lut, 256); }
int32_t rdr_ps_size(int w, int h, int opaque) { return (int32_t)((w + 15) >> 4) * h * (opaque ? 8 : 10); }

void rdr_ps_make(uint16_t *out, const uint8_t *pix, int stride, int w, int h, int opaque)
{
    uint8_t lut[256], ml[256], t[16]; uint16_t m4[4];
    int n = w >> 4, r = w & 15;
    memcpy(lut, g_ps_lut, 256);
    if (!opaque) { lut[255] = 0; memset(ml, 1, 256); ml[255] = 0; }
    for (int y = 0; y < h; y++, pix += stride) {
        if (opaque) {
            if (n) c2p4_lut_asm(pix, lut, out, n);
            out += n * 4;
            if (r) { memcpy(t, pix + n * 16, (size_t)r); memset(t + r, t[r - 1], (size_t)(16 - r)); c2p4_lut_asm(t, lut, out, 1); out += 4; }
            continue; }
        for (int g = 0; g < n + (r != 0); g++, out += 5) {
            const uint8_t *s = pix + g * 16;
            if (g == n) { memset(t, 255, 16); memcpy(t, s, (size_t)r); s = t; }
            const uint8_t *q = s; int e = 16;               /* (nothing in it: the most common one) */
            while (e && *q == 255) { q++; e--; }
            if (!e) { memset(out, 0, 10); continue; }
            c2p4_lut_asm(s, ml, m4, 1); out[0] = m4[0];
            c2p4_lut_asm(s, lut, out + 1, 1);
        }
    }
}

/* The three rows below are the whole cost of a scene on a 68000 (8 MHz: 32+2n cycles a word shifted, n <= 8). d = the first group in
 * the stage, n > 0 groups. The shifted ones take the picture from the group BEFORE the first one's own on; it begins sh (1..15) pixels
 * into a group. Shifts over 8 go the other way round, by 16 - sh, and swap. */
#define PS_W(op, r, fix, out) "swap " r "\n\tmove.w (%0)+," r "\n\tmove.l " r ",%%d7\n\t" op " %%d6,%%d7\n\t" fix out
static void ps_shift(uint16_t *d, const uint16_t *s, int sh, int n)
{
    int k = sh > 8 ? 16 - sh : sh; const uint16_t *e = d + n * 4;
    register int k6 __asm__("d6") = k;
    #define PS_O(op, fix) __asm__ volatile("move.w (%0)+,%%d0\n\tmove.w (%0)+,%%d1\n\tmove.w (%0)+,%%d2\n\tmove.w (%0)+,%%d3\n1:\t" \
        PS_W(op, "%%d0", fix, "move.w %%d7,(%1)+\n\t") PS_W(op, "%%d1", fix, "move.w %%d7,(%1)+\n\t") \
        PS_W(op, "%%d2", fix, "move.w %%d7,(%1)+\n\t") PS_W(op, "%%d3", fix, "move.w %%d7,(%1)+\n\t") "cmp.l %2,%1\n\tbne.s 1b" \
        : "+a"(s), "+a"(d) : "a"(e), "d"(k6) : "d0", "d1", "d2", "d3", "d7", "cc", "memory")
    if (sh > 8) PS_O("lsl.l", "swap %%d7\n\t"); else PS_O("lsr.l", "");
    #undef PS_O
}
/* the same for a picture with holes: [mask][planes] a group, the planes 0 where the mask is */
static void ps_mshift(uint16_t *d, const uint16_t *s, int sh, int n)
{
    int k = sh > 8 ? 16 - sh : sh; const uint16_t *e = d + n * 4;
    register int k6 __asm__("d6") = k;
    #define PS_P "and.w %%d5,(%1)\n\tor.w %%d7,(%1)+\n\t"
    #define PS_M(op, fixm, fix) __asm__ volatile("move.w (%0)+,%%d0\n\tmove.w (%0)+,%%d1\n\tmove.w (%0)+,%%d2\n\tmove.w (%0)+,%%d3\n\tmove.w (%0)+,%%d4\n1:\t" \
        "swap %%d0\n\tmove.w (%0)+,%%d0\n\tmove.l %%d0,%%d5\n\tbeq.s 3f\n\t" op " %%d6,%%d5\n\t" fixm "not.w %%d5\n\t" \
        PS_W(op, "%%d1", fix, PS_P) PS_W(op, "%%d2", fix, PS_P) PS_W(op, "%%d3", fix, PS_P) PS_W(op, "%%d4", fix, PS_P) \
        "cmp.l %2,%1\n\tbne.s 1b\n\tbra.s 4f\n3:\taddq.l #8,%0\n\taddq.l #8,%1\n\tmoveq #0,%%d1\n\tmoveq #0,%%d2\n\tmoveq #0,%%d3\n\tmoveq #0,%%d4\n\tcmp.l %2,%1\n\tbne.s 1b\n4:" \
        : "+a"(s), "+a"(d) : "a"(e), "d"(k6) : "d0", "d1", "d2", "d3", "d4", "d5", "d7", "cc", "memory")
    if (sh > 8) PS_M("lsl.l", "swap %%d5\n\t", "swap %%d7\n\t"); else PS_M("lsr.l", "", "");
    #undef PS_M
    #undef PS_P
}
/* and for one that stands on a group's edge: s = its first group */
static void ps_mrow(uint16_t *d, const uint16_t *s, int n)
{
    const uint16_t *e = d + n * 4;
    #define PS_P "move.w (%0)+,%%d1\n\tand.w %%d0,(%1)\n\tor.w %%d1,(%1)+\n\t"
    __asm__ volatile("1:\tmove.w (%0)+,%%d0\n\tbeq.s 3f\n\tnot.w %%d0\n\tbeq.s 2f\n\t" PS_P PS_P PS_P PS_P "cmp.l %2,%1\n\tbne.s 1b\n\tbra.s 4f\n"
        "2:\tmove.l (%0)+,(%1)+\n\tmove.l (%0)+,(%1)+\n\tcmp.l %2,%1\n\tbne.s 1b\n\tbra.s 4f\n"
        "3:\taddq.l #8,%0\n\taddq.l #8,%1\n\tcmp.l %2,%1\n\tbne.s 1b\n4:" : "+a"(s), "+a"(d) : "a"(e) : "d0", "d1", "cc", "memory");
    #undef PS_P
}
/* a picture without holes that covers the part wanted from side to side */
void rdr_ps_opaque(const uint16_t *p, int w, int h, int x, int y, int cx0, int cy0, int cx1, int cy1)
{
    int g0 = cx0 >> 4, n = ((cx1 + 15) >> 4) - g0, sg = (w + 15) >> 4, gx = x >> 4, sh = x & 15;
    if (cy0 < y) cy0 = y;
    if (cy1 > y + h) cy1 = y + h;
    if (n <= 0) return;
    for (int r = cy0; r < cy1; r++) {
        const uint16_t *s = p + ((int32_t)(r - y) * sg + (g0 - gx)) * 4; uint16_t *d = g_ps + ((int32_t)r * PS_G + g0) * 4;
        if (!sh) memcpy(d, s, (size_t)n * 8); else ps_shift(d, s - 4, sh, n);
    }
}
/* one group of a row, at its edge or cut by the part wanted: a, c = the picture's two groups it spans, em = the pixels wanted */
static void ps_group(uint16_t *d, const uint16_t *a, const uint16_t *c, int sh, uint16_t em)
{
    uint16_t m = (uint16_t)(((((uint32_t)a[0] << 16) | c[0]) >> sh) & em), nm = (uint16_t)~m;
    if (m) for (int k = 0; k < 4; k++) d[k] = (uint16_t)((d[k] & nm) | ((((uint32_t)a[k + 1] << 16 | c[k + 1]) >> sh) & m));
}
void rdr_ps_draw(const uint16_t *p, int w, int h, int x, int y, int cx0, int cy0, int cx1, int cy1)
{
    static const uint16_t Z[5];
    int x0 = x > cx0 ? x : cx0, x1 = x + w < cx1 ? x + w : cx1, y0 = y > cy0 ? y : cy0, y1 = y + h < cy1 ? y + h : cy1;
    if (x0 >= x1 || y0 >= y1) return;
    int g0 = x0 >> 4, g1 = (x1 - 1) >> 4, sg = (w + 15) >> 4, gx = x >> 4, sh = x & 15;
    uint16_t lm = (uint16_t)(0xFFFFu >> (x0 & 15)), rm = (uint16_t)(0xFFFFu << (15 - ((x1 - 1) & 15)));
    /* the first and the last group by themselves where the part cuts them, or where the picture has only one of the two groups they span */
    int l = lm != 0xFFFFu || (sh && g0 <= gx), r = g1 > g0 && (rm != 0xFFFFu || (sh && g1 >= gx + sg)), n = g1 - g0 + 1 - l - r;
    if (g1 == g0 && !l) { l = rm != 0xFFFFu || (sh && g1 >= gx + sg); n = 1 - l; }
    if (g1 == g0) lm &= rm;
    const uint16_t *row = p + (int32_t)(y0 - y) * sg * 5; uint16_t *d = g_ps + ((int32_t)y0 * PS_G + g0) * 4;
    for (int yy = y0; yy < y1; yy++, row += sg * 5, d += PS_G * 4) {
        if (l) ps_group(d, sh && g0 > gx ? row + (g0 - gx - 1) * 5 : Z, g0 - gx < sg ? row + (g0 - gx) * 5 : Z, sh, lm);
        if (n > 0) { const uint16_t *s = row + (g0 + l - gx) * 5; if (sh) ps_mshift(d + l * 4, s - 5, sh, n); else ps_mrow(d + l * 4, s, n); }
        if (r) ps_group(d + (g1 - g0) * 4, sh ? row + (g1 - gx - 1) * 5 : Z, g1 - gx < sg ? row + (g1 - gx) * 5 : Z, sh, rm);
    }
}
void rdr_ps_small(const uint16_t *p, int h, int x, int y, int cx0, int cy0, int cx1, int cy1)
{
    if (y < cy0) { p += (cy0 - y) * 5; h -= cy0 - y; y = cy0; }
    if (y + h > cy1) h = cy1 - y;
    if (h <= 0) return;
    int g = x >> 4, l = 16 - (x & 15), a = g >= (cx0 >> 4) && g < (cx1 >> 4), b = l < 16 && g + 1 >= (cx0 >> 4) && g + 1 < (cx1 >> 4);
    if (!a && !b) return;
    uint16_t *d = g_ps + (y * PS_G + g) * 4;
    for (; h > 0; h--, d += PS_G * 4 - 4) {
        uint32_t m = (uint32_t)*p++ << l; uint16_t mh = (uint16_t)~(m >> 16), ml = (uint16_t)~m;
        for (int k = 0; k < 4; k++, d++) {
            uint32_t v = (uint32_t)*p++ << l;
            if (a) *d = (uint16_t)((*d & mh) | (uint16_t)(v >> 16));
            if (b) d[4] = (uint16_t)((d[4] & ml) | (uint16_t)v);
        }
    }
}
void rdr_ps_fill(int x0, int y0, int x1, int y1, int col)
{
    if (x0 >= x1 || y0 >= y1) return;
    int c = g_ps_lut[col & 255], g0 = x0 >> 4, g1 = (x1 - 1) >> 4;
    uint16_t lm = (uint16_t)(0xFFFFu >> (x0 & 15)), rm = (uint16_t)(0xFFFFu << (15 - ((x1 - 1) & 15)));
    for (int r = y0; r < y1; r++) {
        uint16_t *d = g_ps + ((int32_t)r * PS_G + g0) * 4;
        for (int g = g0; g <= g1; g++, d += 4) {
            uint16_t m = 0xFFFFu;
            if (g == g0) m &= lm;
            if (g == g1) m &= rm;
            for (int k = 0; k < 4; k++) d[k] = (c >> k) & 1 ? (uint16_t)(d[k] | m) : (uint16_t)(d[k] & ~m);
        }
    }
}
/* rdr_ps_dots: the places as masks, a row of the 64x64 tile in 4 words; the tile stands `left` pixels further left */
static void ps_dot_masks(uint16_t mk[64][4], const uint16_t *pos, int n, int left)
{
    memset(mk, 0, 64 * 4 * sizeof(uint16_t));
    for (; n > 0; n--, pos++) { int x = ((*pos & 63) - left) & 63; mk[*pos >> 6][x >> 4] |= (uint16_t)(0x8000u >> (x & 15)); }
}
