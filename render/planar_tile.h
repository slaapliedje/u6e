// SPDX-License-Identifier: GPL-2.0-or-later
/* planar_tile.h — the native-planar map's tiles (docs/design/native-planar-st.md): the 16x16 planar tile + mask,
 * the convert from a chunky tile, and the masked blit. Part of the planar compose shared by the ST's backend
 * (rdr_st.c) and the Amiga OCS/ECS one (rdr_ecs.c, a plain 68000 Amiga): each includes it at file scope, so the
 * code is that backend's own (static). The tiles and the composite are the ST's layout (4 planes interleaved a
 * word at a time, 16-pixel groups); the Amiga's present spreads them to its separate planes.
 * The Atari rules list only .c/.s files: after editing this, touch render/rdr_st.c. */
/* ================= Native-planar compose (docs/design/native-planar-st.md) =================
 * Composite the map in ST-low planar and present with NO per-frame c2p. Two layers of primitive:
 *  - per-cell (Phase 1): chunky->planar+mask convert, the masked planar blit, a (tile,level) cache.
 *  - per-frame (Phase 2): an incrementally-maintained planar STATIC layer (g_pdimmed, the planar
 *    mirror of gamedemo's g_dimmed_map) + a per-frame planar composite (g_ptmp) presented as ONE
 *    shifted planar block-copy (the 8-px MAP_INSET). PREDIM-only.
 * The renderer owns the planar buffers + the 256->16 LUT; gamedemo drives WHICH cells change (the
 * shared compose logic stays chunky). Proven byte-identical to c2p by rdr_planar_selftest (Phase 1)
 * and rdr_pverify (Phase 2, BENCH: g_ptmp == c2p(the chunky composite)). */

#define PLANAR_TRANSPARENT 255          /* == gamedemo TILE_TRANSPARENT (not visible from here) */
typedef struct { uint16_t planar[64]; uint16_t mask[16]; uint16_t opaque; } planar_tile_t;
/* opaque = every mask word is 0xFFFF (no transparent pixel) -> the masked blit degenerates to a plain
 * copy. The Blitter path uses it to do a 1-pass copy for base terrain instead of the 2-pass cookie-cut. */

/* Convert a 256-byte chunky 16x16 tile (index; 255 = transparent) to planar (128 B) + 1bpp mask
 * (32 B), remapping opaque indices through the 256->16 lut EXACTLY as c2p4_lut (pixel 0 -> bit 15);
 * transparent pixels set mask bit 0. Feed it the already-dimmed chunky tile for a planar dim variant. */
static void rdr_chunky_tile_to_planar(const uint8_t *chunky, const uint8_t *lut, planar_tile_t *out)
{
    uint16_t allm = 0xFFFF;                                  /* AND of every mask word */
    for (int r = 0; r < 16; r++) {
        uint16_t p0=0,p1=0,p2=0,p3=0,m=0;
        const uint8_t *s = chunky + r*16;
        for (int c = 0; c < 16; c++) {
            uint8_t v = s[c]; int op = (v != PLANAR_TRANSPARENT);
            unsigned n = op ? (unsigned)(lut[v] & 0x0F) : 0u;
            p0=(uint16_t)((p0<<1)|(n&1));      p1=(uint16_t)((p1<<1)|((n>>1)&1));
            p2=(uint16_t)((p2<<1)|((n>>2)&1)); p3=(uint16_t)((p3<<1)|((n>>3)&1));
            m =(uint16_t)((m<<1)|(unsigned)op);
        }
        out->planar[r*4]=p0; out->planar[r*4+1]=p1; out->planar[r*4+2]=p2; out->planar[r*4+3]=p3;
        out->mask[r]=m; allm=(uint16_t)(allm & m);
    }
    out->opaque = (uint16_t)(allm == 0xFFFF);               /* fully opaque -> Blitter can 1-pass copy */
}

/* The one hot primitive: place a 16x16 planar tile into the 4-plane destination at pixel (x,y).
 * dstride_w = destination row stride in WORDS. Per row+plane d=(d&~m)|(s&m) so transparent pixels
 * leave dst untouched. sh==0 = fast group-aligned path (the compose case); (x&15)!=0 spans two
 * groups gx,gx+1 via a 32-bit shift window (the 8-px MAP_INSET). Byte-exact vs c2p over the same bg. */
static void rdr_blit_planar_masked(uint16_t *dst, int dstride_w, const planar_tile_t *pt, int x, int y)
{
    int gx = x >> 4, sh = x & 15;
    const uint16_t *tp = pt->planar, *tm = pt->mask;
    if (sh == 0) {
        for (int r = 0; r < 16; r++) {
            uint16_t m = tm[r];
            uint16_t *d = dst + (int32_t)(y+r)*dstride_w + gx*4;
            const uint16_t *s = tp + r*4;
            d[0]=(uint16_t)((d[0]&~m)|(s[0]&m)); d[1]=(uint16_t)((d[1]&~m)|(s[1]&m));
            d[2]=(uint16_t)((d[2]&~m)|(s[2]&m)); d[3]=(uint16_t)((d[3]&~m)|(s[3]&m));
        }
        return;
    }
    int rsh = 16 - sh;
    for (int r = 0; r < 16; r++) {
        uint32_t mm = (uint32_t)tm[r] << rsh;
        uint16_t mhi=(uint16_t)(mm>>16), mlo=(uint16_t)mm;
        uint16_t *d = dst + (int32_t)(y+r)*dstride_w + gx*4;
        const uint16_t *s = tp + r*4;
        for (int p = 0; p < 4; p++) {
            uint32_t ss = (uint32_t)s[p] << rsh;
            uint16_t shi=(uint16_t)(ss>>16), slo=(uint16_t)ss;
            d[p]  =(uint16_t)((d[p]  &~mhi)|(shi&mhi));
            d[p+4]=(uint16_t)((d[p+4]&~mlo)|(slo&mlo));
        }
    }
}
