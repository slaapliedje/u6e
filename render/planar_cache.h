// SPDX-License-Identifier: GPL-2.0-or-later
/* planar_cache.h — the native-planar map's (tile, level) cache, its invalidation, where the map shows, and its
 * two layers' sizes (docs/design/native-planar-st.md). Included at file scope by rdr_st.c and rdr_ecs.c, after
 * planar_tile.h; the includer has g_row_lut (each row's LUT) and g_shadow_ok (its diff present's copy is valid).
 * The Atari rules list only .c/.s files: after editing this, touch render/rdr_st.c. */
/* Planar tile/mask cache — the planar analogue of gamedemo's g_dimcache: a (tile,level) key maps to
 * a cached planar_tile_t, built once from the (already-dimmed) chunky source, reused every frame.
 * Direct-mapped, same Knuth hash. 512x162 B = 81 KB. */
#define PLANAR_SLOTS 512
static planar_tile_t *g_pcache;                     /* PLANAR_SLOTS */
static int32_t       *g_pkey;                       /* PLANAR_SLOTS */
static int           g_pcache_ready;
#ifdef BENCH
uint32_t g_pcache_calls, g_pcache_miss;   /* planar-cache instrumentation */
#endif
static const uint8_t *(*g_psrc)(int32_t key);       /* supplies a NULL chunky on a miss (rdr_planar_set_src) */
void rdr_planar_set_src(const uint8_t *(*fn)(int32_t key)){ g_psrc = fn; }
static int g_plut_look;                              /* (below) the LUTs were written: is the cache's still the map's? */
static void planar_lut_check(void);
static const planar_tile_t *rdr_planar_get(int32_t key, const uint8_t *chunky, const uint8_t *lut)
{
    if (g_plut_look) planar_lut_check();
    if (!g_pcache_ready){ for (int i=0;i<PLANAR_SLOTS;i++) g_pkey[i]=-1; g_pcache_ready=1; }
    int slot = (int)(((uint32_t)key * 2654435761u) >> 23) & (PLANAR_SLOTS-1);
#ifdef BENCH
    g_pcache_calls++;
#endif
    if (g_pkey[slot] != key){
#ifdef BENCH
        g_pcache_miss++;
#endif
        if (!chunky) chunky = g_psrc(key);
        rdr_chunky_tile_to_planar(chunky, lut, &g_pcache[slot]); g_pkey[slot]=key; }
    return &g_pcache[slot];
}

/* LUT change (new scene palette) invalidates the post-LUT planar caches. The dynamic (tile,level)
 * cache is cleared here; the STATIC layer's staleness is signalled to gamedemo via rdr_planar_take_dirty
 * (it drives the rebuild through g_pd_valid). Whether the map's LUT is another one is asked at the first use after
 * the LUTs were written: a conversation puts its portrait's up and then the game's back, and between the two nothing planar
 * is drawn, so the tiles converted before it still serve (converting them anew cost an 8 MHz ST half a second). Colour CYCLING (rdr_lowcolor_cycle) rotates only the
 * hardware registers, not g_lut, so the index-based planar bits stay valid — no invalidation there. */
static int g_planar_dirty = 0;
static int g_fray_gen = 1;                           /* bumped with every new LUT: the pre-shifted fray tiles go stale */
static uint8_t g_plut[256];                          /* the LUT the cached tiles were converted through */
static void planar_forget(void){ g_pcache_ready = 0; g_planar_dirty = 1; g_fray_gen++; }    /* a new LUT: the same chunky gives other planes */
static void planar_mark_dirty(void){ g_plut_look = 1; }      /* (the caller sees to its diff present's copy) */
int  rdr_planar_take_dirty(void){ if (g_plut_look) planar_lut_check(); int d = g_planar_dirty; g_planar_dirty = 0; return d; }

/* The map content is presented at screen rows PMAP_TOP..PMAP_TOP+159 (== gamedemo MAP_INSET). Native
 * planar builds tiles with THAT region's 256->16 LUT (g_row_lut[PMAP_TOP]) so it matches the chunky
 * present exactly — even under a band raster, where the map sits in band 0 (a single LUT) and the OTHER
 * bands only swap hardware palette REGISTERS per row (Timer-B), which is orthogonal to the framebuffer
 * indices the planar path writes. Native planar is OK iff the whole map region uses one LUT. */
/* Where the planar map shows (rdr_planar_geom, the engine's g_mo / g_mx0.. g_my1): composite pixel (x,y) at
 * screen (x+ox, y+ox), its part [x0,x1) x [y0,y1). U6: ox 8, 160 x 158 from the corner, down to the date line (the +8 shifted
 * present below). SE: ox 0, x 8..167, y 16..159 (rules/se_screen.md §2): group-aligned, a plain copy. */
static int g_pm_ox = 8, g_pm_x0 = 0, g_pm_x1 = 160, g_pm_y0 = 0, g_pm_y1 = 160;
#define PMAP_TOP (g_pm_ox + g_pm_y0)
#define PLANAR_LUT (g_row_lut[PMAP_TOP])
static void planar_lut_check(void)
{   g_plut_look = 0;
    if (g_pcache_ready && !memcmp(g_plut, PLANAR_LUT, 256)) return;
    memcpy(g_plut, PLANAR_LUT, 256); planar_forget(); }
void rdr_planar_geom(int ox, int x0, int x1, int y0, int y1)
{   if (ox != 0) ox = 8;                                   /* the two the present has: +8 shifted, or aligned */
    if (ox == g_pm_ox && x0 == g_pm_x0 && x1 == g_pm_x1 && y0 == g_pm_y0 && y1 == g_pm_y1) return;
    g_pm_ox = ox; g_pm_x0 = x0; g_pm_x1 = x1; g_pm_y0 = y0; g_pm_y1 = y1;
    planar_mark_dirty(); planar_forget(); g_shadow_ok = 0; g_pm_rows = 0xFFFF; }     /* the tiles take the LUT of the map's first row */
int  rdr_native_planar_ok(void){
#ifdef PLANAR_EXTRA_OK
    if (!(PLANAR_EXTRA_OK)) return 0;                      /* the includer's own condition (rdr_ecs.c: 16 colours) */
#endif
    const uint8_t *l = g_row_lut[PMAP_TOP];
    for (int y = PMAP_TOP+1; y < g_pm_ox+g_pm_y1; y++) if (g_row_lut[y] != l) return 0;  /* map must be one band */
    return 1;
}

/* --- Phase 2: planar map buffers + incremental static maintenance + present --- */
#define PMAP_GROUPS   11                       /* 176 px = 11 groups (== gamedemo TMP_T) */
#define PMAP_ROWS     176
#define PMAP_STRIDE_W (PMAP_GROUPS*4)          /* 44 words / row */
static uint16_t *g_pdimmed;                          /* incremental planar dimmed STATIC layer */
static uint16_t *g_ptmp;                             /* per-frame planar composite (mirrors chunky tmp) */
#define PMAP_BYTES ((size_t)PMAP_ROWS*PMAP_STRIDE_W*2)
/* Which of its 11 rows of cells the screen does not show as g_ptmp has them (bit r: rows 16r..16r+15): whatever writes to
 * g_ptmp or, in the ST's backend, to the map's part of the screen notes it here, and the present copies only those. */
#define PM_ALL 0x7FFu
static uint16_t g_pm_rows = PM_ALL;
#ifdef BENCH
void rdr_ppresent_touch(void) { g_pm_rows = PM_ALL; }   /* (the bench times whole copies) */
#endif
#define PM_ROW(r) (g_pm_rows |= (uint16_t)(1u << (r)))
