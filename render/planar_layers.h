// SPDX-License-Identifier: GPL-2.0-or-later
/* planar_layers.h — the native-planar map's two layers, the static g_pdimmed and the frame's g_ptmp: the full and
 * per-cell rebuilds, the shift, the frame begin/end, the idle restore, the hit flash's save/restore, the frayed
 * border and the dynamic and static cell blits (docs/design/native-planar-st.md). Included at file scope by
 * rdr_st.c and rdr_ecs.c, after planar_cache.h; the includer has blitter_flush, blitter_enqueue, g_has_blitter,
 * g_blit_compose (the ST's BLiTTER queue; the Amiga's are empty) and c2p4_lut_asm (render/c2p_st.s).
 * The Atari rules list only .c/.s files: after editing this, touch render/rdr_st.c. */
/* full rebuild: c2p all 176 rows of the (opaque) dimmed chunky map into g_pdimmed (jump/first frame). */
void rdr_pstatic_rebuild(const uint8_t *dimmed, int cstride)
{
    blitter_flush();                            /* drain any queued static blits before overwriting g_pdimmed */
    const uint8_t *lut = PLANAR_LUT;
    for (int r = 0; r < PMAP_ROWS; r++)
        c2p4_lut_asm(dimmed + (int32_t)r*cstride, lut, g_pdimmed + (int32_t)r*PMAP_STRIDE_W, PMAP_GROUPS);
}
/* c2p one 16x16 cell (vx,vy) of the dimmed chunky map into g_pdimmed (group-aligned) — the only
 * per-frame convert on a walk (dirty cells: revealed edge + light-changed), mirroring dim_cell_into. */
void rdr_pstatic_cell(const uint8_t *dimmed, int cstride, int vx, int vy)
{
    blitter_flush();                            /* drain queued static blits before touching g_pdimmed */
    const uint8_t *lut = PLANAR_LUT;
    for (int r = 0; r < 16; r++)
        c2p4_lut_asm(dimmed + (int32_t)(vy*16+r)*cstride + vx*16, lut,
                     g_pdimmed + (int32_t)(vy*16+r)*PMAP_STRIDE_W + vx*4, 1);
}
/* planar shift g_pdimmed by (dx,dy) CELLS so new[v]=old[v+(dx,dy)] (mirrors shift_static; the lead
 * band is left stale -> refreshed by the dirty-cell rdr_pstatic_cell). Whole-group units = bit-exact. */
void rdr_pstatic_shift(int dx, int dy)
{
    blitter_flush();                            /* drain queued static blits before shifting g_pdimmed */
    int sx = dx*4, sy = dy*16;                                     /* words, rows */
    int x0 = sx>0?0:-sx, ww = PMAP_STRIDE_W-(sx<0?-sx:sx); if (ww<=0) return;
    int hh = PMAP_ROWS-(sy<0?-sy:sy); if (hh<=0) return;
    if (sy>0){ for (int ny=0; ny<hh; ny++)
                 memmove(&g_pdimmed[ny*PMAP_STRIDE_W+x0], &g_pdimmed[(ny+sy)*PMAP_STRIDE_W+x0+sx], (size_t)ww*2); }
    else     { for (int ny=PMAP_ROWS-1; ny>=-sy; ny--)
                 memmove(&g_pdimmed[ny*PMAP_STRIDE_W+x0], &g_pdimmed[(ny+sy)*PMAP_STRIDE_W+x0+sx], (size_t)ww*2); }
}
/* begin the frame's planar composite: g_ptmp = the static layer (mirrors memcpy(tmp,g_dimmed_map)). Any
 * queued STATIC blits (rdr_pstatic_blit -> g_pdimmed) are drained first so the copy sees the final layer. */
void rdr_pframe_begin(void) { blitter_flush(); g_pm_rows = PM_ALL; memcpy(g_ptmp, g_pdimmed, PMAP_BYTES); }
/* IDLE persistent-g_ptmp restore: instead of the whole-buffer copy above, refresh ONLY the cells flagged in
 * `dmask` (an 11x11 == PMAP_GROUPS-square view mask, index cy*11+cx) from the static layer g_pdimmed. Each
 * cell is 16 rows x 4 plane-words (group-aligned). The caller (compose_map, idle path) then redraws the
 * dynamic layer over just these cells (g_pd_dyngate); clean cells keep last frame's composite bytes. Any
 * queued STATIC blits (rdr_pstatic_blit -> g_pdimmed) are drained first so the restore sees the final layer. */
void rdr_ptmp_restore(const uint8_t *dmask)
{
    blitter_flush();
    for (int cy = 0; cy < PMAP_ROWS/16; cy++)
      for (int cx = 0; cx < PMAP_GROUPS; cx++)
        if (dmask[cy*PMAP_GROUPS + cx]) {
            PM_ROW(cy);
            for (int r = 0; r < 16; r++) {
                int32_t off = (int32_t)(cy*16 + r)*PMAP_STRIDE_W + cx*4;
                g_ptmp[off+0] = g_pdimmed[off+0]; g_ptmp[off+1] = g_pdimmed[off+1];
                g_ptmp[off+2] = g_pdimmed[off+2]; g_ptmp[off+3] = g_pdimmed[off+3];
            }
        }
}
/* end the frame's planar composite: drain the queued DYNAMIC blits (rdr_pdyn_cell -> g_ptmp) so g_ptmp is
 * complete before the caller reads it (present / INV2 verify). No-op on the CPU (non-Blitter) path. */
void rdr_pframe_end(void) { blitter_flush(); }
/* the 16x16 view cell (vx,vy) of the planar composite g_ptmp: 16 rows x one group (4 plane words). The
 * hit flash saves it before it is drawn and puts it back to clear (gamedemo.c fx_clear). */
void rdr_pcell_save(int vx, int vy, uint16_t *buf)
{   blitter_flush(); const uint16_t *s = g_ptmp + (int32_t)vy*16*PMAP_STRIDE_W + vx*4;
    for (int r = 0; r < 16; r++, s += PMAP_STRIDE_W, buf += 4){ buf[0]=s[0]; buf[1]=s[1]; buf[2]=s[2]; buf[3]=s[3]; } }
void rdr_pcell_restore(int vx, int vy, const uint16_t *buf)
{   blitter_flush(); PM_ROW(vy); uint16_t *d = g_ptmp + (int32_t)vy*16*PMAP_STRIDE_W + vx*4;
    for (int r = 0; r < 16; r++, d += PMAP_STRIDE_W, buf += 4){ d[0]=buf[0]; d[1]=buf[1]; d[2]=buf[2]; d[3]=buf[3]; } }
#if defined(KEYPROF) || defined(DRVERIFY)
/* prof build: the persistent planar map, so a cheap recompose can be checked against a full one */
const uint8_t *rdr_pdimmed_peek(void){ blitter_flush(); return (const uint8_t*)g_pdimmed; }
const uint8_t *rdr_ptmp_peek(int32_t *bytes){ blitter_flush(); *bytes = PMAP_BYTES; return (const uint8_t*)g_ptmp; }
#endif
/* The window's frayed border over the map (gamedemo draw_border_tiles: tile 432-439 on each outer cell): a masked blit at
 * the cell's own place, on the CPU, after the queued dynamic blits are drained so it lands on top of them. */
void rdr_pfray_tile(int32_t key, const uint8_t *tile, int x, int y)
{
    blitter_flush();
    PM_ROW(y >> 4);
    const planar_tile_t *pt = rdr_planar_get(key, tile, PLANAR_LUT);
    for (int r = 0; r < 16; r++) { uint16_t m = pt->mask[r]; if (!m) continue;
        uint16_t *d = g_ptmp + (int32_t)(y+r)*PMAP_STRIDE_W + (x >> 4)*4, n = (uint16_t)~m; const uint16_t *s = pt->planar + r*4;
        for (int p = 0; p < 4; p++) d[p] = (uint16_t)((d[p]&n)|(s[p]&m)); }
}
/* The whole ring of them at once, for a frame composed in full (rdr_pfray_tile's 40 tiles, 0.7 ms each at 8 MHz): the words of
 * g_ptmp it touches, each with what it keeps and the four planes to put there, listed once per LUT. Ring tile t (432-439: the
 * corners, top, bottom and the sides) has the cache key key|t; its picture comes from src on a miss. */
typedef struct { uint16_t off; uint32_t keep, p01, p23; } fray_word_t;       /* off: in words; keep: the mask's complement, twice */
static fray_word_t g_fring[464];                     /* the shown rows 8-167: 11 groups in the first and last 8, one at each side of the rest */
static int g_fring_n, g_fring_gen;
static const planar_tile_t *fray_tile(int32_t key, const uint8_t *(*src)(int32_t key))
{   const uint8_t *(*was)(int32_t) = g_psrc; g_psrc = src;
    { const planar_tile_t *pt = rdr_planar_get(key, 0, PLANAR_LUT); g_psrc = was; return pt; } }
void rdr_pfray_ring(int32_t key, const uint8_t *(*src)(int32_t key))
{
    blitter_flush();
    if (g_plut_look) planar_lut_check();
    if (g_fring_gen != g_fray_gen) {
        static const uint8_t T[3][3] = { {0,1,2}, {6,8,7}, {3,4,5} };        /* 432 + : [top, middle, bottom][left, middle, right] */
        g_fring_n = 0;
        for (int y = 8; y < 168; y++) {
            int sy = y >> 4, r = y & 15, rw = sy == 0 ? 0 : sy == 10 ? 2 : 1;
            for (int sx = 0; sx <= 10; sx++) {
                int k = T[rw][sx == 0 ? 0 : sx == 10 ? 2 : 1]; if (k == 8) continue;
                const planar_tile_t *pt = fray_tile(key | (432 + k), src);
                uint16_t mk = pt->mask[r]; if (!mk || g_fring_n >= (int)(sizeof g_fring/sizeof g_fring[0])) continue;
                fray_word_t *f = &g_fring[g_fring_n++]; uint32_t n = (uint16_t)~mk; const uint16_t *s = pt->planar + r*4;
                f->off = (uint16_t)(y*PMAP_STRIDE_W + sx*4); f->keep = (n << 16) | n;
                f->p01 = ((uint32_t)(s[0] & mk) << 16) | (s[1] & mk); f->p23 = ((uint32_t)(s[2] & mk) << 16) | (s[3] & mk); } }
        g_fring_gen = g_fray_gen;
    }
    const fray_word_t *f = g_fring;
    for (int i = g_fring_n; i > 0; i--, f++) {
        uint32_t *d = (uint32_t *)(void *)(g_ptmp + f->off), n = f->keep;
        d[0] = (d[0] & n) | f->p01; d[1] = (d[1] & n) | f->p23; }
}
/* blit a dynamic cell (dimmed chunky tile, 255=transparent) into g_ptmp at view cell (vx,vy),
 * group-aligned, via the (tile,level) planar cache — mirrors draw_cell's masked chunky copy. With a
 * Blitter it enqueues the tile (drained by rdr_pframe_end via one Supexec); else it blits on the CPU. */
void rdr_pdyn_cell(int32_t key, const uint8_t *dimmed_tile, int vx, int vy)
{
    const planar_tile_t *pt = rdr_planar_get(key, dimmed_tile, PLANAR_LUT);   /* cache build: user mode */
    PM_ROW(vy);
    if (g_has_blitter && g_blit_compose) blitter_enqueue(g_ptmp, PMAP_STRIDE_W, key, pt, vx*16, vy*16);
    else                                 rdr_blit_planar_masked(g_ptmp, PMAP_STRIDE_W, pt, vx*16, vy*16);
}
/* Phase 4c: blit a pre-dimmed planar tile into the STATIC layer g_pdimmed at cell (vx,vy) — composes the
 * static layer directly from planar dimmed tiles (opaque base + masked objects), replacing the chunky
 * dim + per-cell c2p. Same masked blit; opaque base tiles (no 255) get mask all-1 -> full overwrite.
 * Enqueues to the Blitter (drained by rdr_pframe_begin) when present; else CPU. */
void rdr_pstatic_blit(int32_t key, const uint8_t *dimmed_tile, int vx, int vy)
{
    const planar_tile_t *pt = rdr_planar_get(key, dimmed_tile, PLANAR_LUT);
    if (g_has_blitter && g_blit_compose) blitter_enqueue(g_pdimmed, PMAP_STRIDE_W, key, pt, vx*16, vy*16);
    else                                 rdr_blit_planar_masked(g_pdimmed, PMAP_STRIDE_W, pt, vx*16, vy*16);
}
