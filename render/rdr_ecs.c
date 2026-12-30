// SPDX-License-Identifier: GPL-2.0-or-later
/* rdr_ecs.c — the Amiga OCS/ECS backend (A500/A600/A2000/A3000): 320x200, 16 colours from 4096, 4 bitplanes
 * (docs/design/amiga_port.md, step 5). The counterpart of rdr_st.c: the game draws into the same 8-bit chunky
 * back buffer, and the pack's host-quantised 16-colour data (the ST's: U6WW palette + LUT, U6WX bands, U6WY
 * conversation palettes, U6WZ cycle slots, the U6WS 4-bit companions) picks the colours. At present each row
 * goes through its band's 256->16 LUT on the way to the bitplanes (c2p_ecs.s: the LUT folded into the ST's plane
 * spread table, so the mapping costs nothing), and a full present converts only the 16-pixel groups that changed
 * since the last one (g_shadow, as the ST's rdr_present_diff: a 68000 pays ~60 cycles a pixel). Where the
 * ST switches palettes between bands with a Timer-B raster interrupt, the copper does it here, for nothing.
 * In play the game's own 16 and its bands give way to 32 colours in 5 planes when the converter's ECS file
 * is there (U6ECS.PAK, tools/mkworld.c write_ecs32; rdr_ecs32_data): the backend knows the game's palette by
 * its LUT, which only that palette uses. Everything else (front end, conversation palettes) stays 16.
 *
 * Hardware and OS calls (named for verification; Amiga Hardware Reference Manual):
 *   graphics.library LoadView(NULL) (-222) + WaitTOF (-270) x2: park the OS display; COP1LC ($DFF080) +
 *     COPJMP1 ($DFF088): run our copper list (a new COP1LC alone takes effect at the next vertical blank);
 *     DMACON ($DFF096): master + bitplane + copper DMA; on exit LoadView(the old view), COP1LC = copinit.
 *   The copper list: BPLCON0 ($100) = $4201 or $5201 (colour, 4 or 5 planes, ECSENA); BPLCON3 ($106) = $0C20
 *     (BRDRBLNK: a black border, where colour 0 is not black in some scenes; an ECS Denise only, the OCS one has no such
 *     register); BPLCON1/2 ($102/$104); BPL1MOD/2MOD = 0
 *     (separate contiguous planes); DIWSTRT/DIWSTOP ($08E/$090) = the 200 lines, centred 28 lines lower on
 *     PAL; DDFSTRT/DDFSTOP ($092/$094) = $38/$D0 (lores 320); BPL1PT..BPL4PT ($0E0..); SPR0PT..SPR7PT ($120..)
 *     to an empty sprite (the game draws its own pointer); band 0's 32 COLORxx ($180..) as 12-bit $0RGB;
 *     then per band a WAIT ($xxDF,$FFFE: the right edge of the line above, so up to 16 moves land in the
 *     horizontal blank) and the band's colours that differ from the band above (a MOVE takes 4 colour clocks;
 *     the converter keeps the 32-colour bands to 16 changes). Lines past 255 need the $FFDF,$FFFE wait first.
 *   Two copper lists: a palette or band change is built into the one not running, then COP1LC points at it;
 *     at most one switch a frame (g_amiga_vbl), so the copper never runs a list being rewritten. */
#include <stdlib.h>
#include <string.h>
#include "render.h"
#include "platmem.h"
#include "platinput.h"
#include "platfile.h"
#include "amiga_sys.h"

#include <exec/types.h>
#include <exec/execbase.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <proto/exec.h>
#include <proto/graphics.h>

#define RDR_BACKEND ecs
#include "render_backend.h"

#define CUSTOM ((volatile struct Custom *)0xDFF000)

#define AW 320
#define AH 200
#define PITCH (AW / 8)
#define PLANE_BYTES (PITCH * AH)
#define NPL 5                              /* bitplanes at most: 32 colours (4 with the ST's 16) */
#define NCOL (1 << NPL)
#define SET_BYTES (PLANE_BYTES * NPL)
#define MAXB 8                             /* bands, as the ST */

#define R_BPLCON0 0x100
#define R_BPLCON1 0x102
#define R_BPLCON2 0x104
#define R_BPLCON3 0x106
#define R_BPL1MOD 0x108
#define R_BPL2MOD 0x10A
#define R_DIWSTRT 0x08E
#define R_DIWSTOP 0x090
#define R_DDFSTRT 0x092
#define R_DDFSTOP 0x094
#define R_BPL1PTH 0x0E0
#define R_SPR0PTH 0x120
#define R_COLOR00 0x180
#define PL_MAXROWS 64                      /* a portrait's rows, as the ST */
#define COP_WORDS (2 * (10 + 2 * NPL + 16 + NCOL + (MAXB - 1) * (2 + NCOL) + PL_MAXROWS * (1 + 4)) + 2)

static uint8_t  *g_back;                   /* chunky 320x200, the game's (fast RAM when there is some) */
static uint8_t  *g_shadow;                 /* chunky copy of what the shown planes hold (the diff present), or NULL */
static int       g_shadow_ok;              /* the copy matches the shown planes */
static uint32_t *g_comb;                   /* (MAXB + 1, the last the portrait's) x 256: each band's LUT folded with the plane spread (c2p_ecs.s) */
static uint8_t  *g_hi;                     /* MAXB x 1024: plane 4's bit at 4*c, for 5 planes */
static uint8_t  *g_set[2];                 /* two plane sets in chip RAM */
static int       g_vis, g_flip;
static UWORD    *g_cop[2], *g_cop_bpl[2], *g_cop_col0[2];
static int       g_cur;                    /* the list COP1LC points at */
static ULONG     g_cop_frame;              /* g_amiga_vbl at the last switch */
static UWORD    *g_nullspr;
static struct View *g_oldview;
static int       g_shown;

static int       g_is_ste;                 /* the palettes come as 4-bit levels (else 3-bit, the ST's) */
static int       g_npl = 4, g_ncol = 16;   /* now: the ST's 16 in 4 planes, or the ECS file's 32 in 5 */

/* the ECS file's 32 colours (rdr_ecs32_data): the game's main palette + LUT, its bands, the fire slots */
static const uint8_t *e32_pal, *e32_lut, *e32_y0, *e32_bpal, *e32_blut;
static const uint8_t *e32_game_lut, *e32_band_lut;   /* the game's 16-colour LUTs these replace */
static int e32_nb, e32_cyc_first, e32_cyc_n;
static int       g_nb;                     /* bands (0 or 1 = one palette for the whole screen) */
static uint8_t   g_band_y0[MAXB];
static UWORD     g_band_col[MAXB][NCOL];   /* 12-bit $0RGB */
static uint8_t   g_band_lut[MAXB][256];
static uint8_t   g_row_b[AH];              /* each row's band */
static ULONG     g_used[MAXB];             /* the slots each band's LUT can give */
static ULONG     g_moved[MAXB];            /* the slots the running list rewrites at each band */
static ULONG     g_sticky;                 /* slots a band rewrites even when equal (band 0's cycle slots) */
/* Portrait line colours (palette_lowcolor.md): the copper gives slots 12-15 four colours of their own on each of the
 * portrait's rows; there its 16-pixel groups g_pl_g0 .. g_pl_g1-1 go through their own LUT (g_comb's last) */
static int       g_pl_n, g_pl_y0, g_pl_g0, g_pl_g1;
static UWORD     g_pl_col[PL_MAXROWS][4];
static int       g_tl_nb;                  /* the game's bands, which come back below the portrait (0 = none given) */
static uint8_t   g_tl_y0[MAXB], g_tl_lut[MAXB][256];
static UWORD     g_tl_col[MAXB][NCOL];
static int       g_tl_32;                  /* they are the ECS file's 32 colours */
static const uint8_t *g_row_lut[AH];       /* each row's 256 -> 16 LUT (its band's): the planar map's tiles take the map's */

/* the planar map (native-planar-st.md), a 68000's path: the ST's compose (planar_*.h) in the ST's layout, which the
 * present spreads to the separate planes. Only with the ST's 16 colours (4 planes); the pointer is then sprites 0-3,
 * two attached pairs side by side (15 colours, registers 17-31), so the planes never carry it */
static int       g_planar_cap;             /* this machine draws the map planar: a 68000 (or ECSPLANAR.REQ, a test) */
#define SPR_H    24                        /* the pointer's rows at most (the ST's PCUR_MAX) */
#define SPR_W    (2 + 2 * SPR_H + 2)       /* words a sprite: POS, CTL, two a row, the end */
static UWORD    *g_spr;                    /* 4 x SPR_W words in chip RAM */
static UWORD     g_spr_col[16];            /* colour registers 16-31 (the sprites') while 4 planes show */
static volatile int g_spr_on, g_spr_auto;  /* the pointer is shown; the VBL moves it to the mouse */
static int       g_spr_x, g_spr_y, g_spr_w, g_spr_h, g_spr_hx, g_spr_hy;
static void planar_mark_dirty(void);       /* (planar_cache.h) a LUT change: the planar caches are stale */

/* ngroups 16-pixel groups of chunky src into plane bytes dst, dst+PLANE_BYTES... (render/c2p_ecs.s) */
extern void c2pe_comb(const uint8_t *src, const uint32_t *comb, uint8_t *dst, long ngroups, const uint8_t *hi);

/* row y's groups [g0, g0+gn) of g_back into the plane set `set`, through the row's band */
static void c2p_part(uint8_t *set, int y, int g0, int gn, int b)
{
    c2pe_comb(g_back + (int32_t)y * AW + g0 * 16, g_comb + b * 256, set + (int32_t)y * PITCH + g0 * 2, gn,
              g_npl == 5 ? g_hi + b * 1024 : NULL);
}
static int g_pm_ox; static uint16_t g_pm_rows;      /* (below) the planar map's place, and the rows of it the planes do not show */
static void c2p_row(uint8_t *set, int y, int g0, int gn)
{
    if (g0 <= 10 && (unsigned)(y - g_pm_ox) < 176u) g_pm_rows |= (uint16_t)(1u << ((unsigned)(y - g_pm_ox) >> 4));
    int b = g_row_b[y], g1 = g0 + gn;
    if (g_pl_n && y >= g_pl_y0 && y < g_pl_y0 + g_pl_n && g0 < g_pl_g1 && g1 > g_pl_g0) {
        int a = g0 > g_pl_g0 ? g0 : g_pl_g0, z = g1 < g_pl_g1 ? g1 : g_pl_g1;
        if (g0 < a) c2p_part(set, y, g0, a - g0, b);
        c2p_part(set, y, a, z - a, MAXB);
        if (z < g1) c2p_part(set, y, z, g1 - z, b);
        return;
    }
    c2p_part(set, y, g0, gn, b);
}

static UWORD col12_4(const uint8_t *rgb) { return (UWORD)(((rgb[0] & 15) << 8) | ((rgb[1] & 15) << 4) | (rgb[2] & 15)); }
static UWORD col12(const uint8_t *rgb)
{
    unsigned r = rgb[0], g = rgb[1], b = rgb[2];
    if (!g_is_ste) { r = (r << 1) | (r >> 2); g = (g << 1) | (g >> 2); b = (b << 1) | (b >> 2); }   /* 0..7 -> 0..15 */
    return (UWORD)(((r & 15) << 8) | ((g & 15) << 4) | (b & 15));
}

static UWORD *cop_move(UWORD *cl, UWORD reg, UWORD val) { *cl++ = reg; *cl++ = val; return cl; }

static int vstart(void) { return (GfxBase && (GfxBase->DisplayFlags & PAL)) ? 0x48 : 0x2C; }

/* build list n from the current plane set, bands and palettes */
static void cop_build(int n)
{
    UWORD *cl = g_cop[n];
    int pal = GfxBase && (GfxBase->DisplayFlags & PAL);
    cl = cop_move(cl, R_BPLCON0, (UWORD)((g_npl << 12) | 0x0201));
    cl = cop_move(cl, R_BPLCON1, 0x0000);
    cl = cop_move(cl, R_BPLCON2, 0x0024);
    cl = cop_move(cl, R_BPLCON3, 0x0C20);
    cl = cop_move(cl, R_BPL1MOD, 0x0000);
    cl = cop_move(cl, R_BPL2MOD, 0x0000);
    cl = cop_move(cl, R_DIWSTRT, pal ? 0x4881 : 0x2C81);
    cl = cop_move(cl, R_DIWSTOP, pal ? 0x10C1 : 0xF4C1);
    cl = cop_move(cl, R_DDFSTRT, 0x0038);
    cl = cop_move(cl, R_DDFSTOP, 0x00D0);
    g_cop_bpl[n] = cl + 1;
    for (int p = 0; p < NPL; p++) {
        ULONG a = (ULONG)(g_set[g_vis] + (ULONG)p * PLANE_BYTES);
        cl = cop_move(cl, (UWORD)(R_BPL1PTH + p * 4), (UWORD)(a >> 16));
        cl = cop_move(cl, (UWORD)(R_BPL1PTH + p * 4 + 2), (UWORD)a);
    }
    for (int s = 0; s < 8; s++) {
        ULONG ns = (ULONG)((g_spr && s < 4) ? g_spr + s * SPR_W : g_nullspr);
        cl = cop_move(cl, (UWORD)(R_SPR0PTH + s * 4), (UWORD)(ns >> 16));
        cl = cop_move(cl, (UWORD)(R_SPR0PTH + s * 4 + 2), (UWORD)ns);
    }
    g_cop_col0[n] = cl + 1;
    for (int c = 0; c < NCOL; c++)
        cl = cop_move(cl, (UWORD)(R_COLOR00 + c * 2), (c >= 16 && g_npl == 4) ? g_spr_col[c - 16] : g_band_col[0][c]);
    int wrapped = 0, v0 = vstart(), plend = g_pl_n ? g_pl_y0 + g_pl_n : AH;
    for (int y = 1, b = 1; y < AH; y++) {
        int pr = (g_pl_n && y >= g_pl_y0 && y < g_pl_y0 + g_pl_n) ? y - g_pl_y0 : -1;   /* the portrait's row */
        int line = v0 + y - 1;                   /* the line above */
        if (line >= 256 && !wrapped && (pr >= 0 || (b < g_nb && g_band_y0[b] == y))) { *cl++ = 0xFFDF; *cl++ = 0xFFFE; wrapped = 1; }
        if (pr >= 0) {                           /* its four colours, in the blank before the row */
            *cl++ = (UWORD)(((line & 0xFF) << 8) | 0xDF); *cl++ = 0xFFFE;
            for (int k = 0; k < 4; k++) cl = cop_move(cl, (UWORD)(R_COLOR00 + (12 + k) * 2), g_pl_col[pr][k]);
        }
        if (b >= g_nb || g_band_y0[b] != y) continue;
        /* only the slots that differ from the band above (or that band 0's cycling changes, g_sticky). A MOVE
         * takes 4 colour clocks and the blank from the right edge ($DF) to the next picture ($40 of 227) holds
         * 16; past 16 the moves start earlier on the line above */
        ULONG m = 0; int k = 0;
        for (int c = 0; c < g_ncol; c++)
            if (g_band_col[b][c] != g_band_col[b-1][c] || ((g_sticky >> c) & 1)
                || (y >= plend && c >= 12 && c < 16)) { m |= 1UL << c; k++; }   /* (the portrait's rows changed 12-15) */
        if (y >= plend) plend = AH;
        g_moved[b] = m;
        int hp = 227 + 60 - 4 * k; if (hp > 0xDF) hp = 0xDF; if (hp < 0x41) hp = 0x41;
        *cl++ = (UWORD)(((line & 0xFF) << 8) | (hp | 1)); *cl++ = 0xFFFE;
        for (int c = 0; c < g_ncol; c++)
            if ((m >> c) & 1) cl = cop_move(cl, (UWORD)(R_COLOR00 + c * 2), g_band_col[b][c]);
        b++;
    }
    *cl++ = 0xFFFF; *cl++ = 0xFFFE;              /* wait for a line that never comes */
}

/* The picture and its colours change together (a talk opens or closes; rdr_st.c has the ST's). rdr_pal_hold: the palette
 * calls from here on only prepare; the running copper list keeps the old colours, plane count and planes. rdr_pal_begin:
 * the presents go to the other plane set, a copy of the shown one. rdr_pal_commit: one new copper list with the new
 * planes and colours, which takes effect at a vertical blank. */
static int g_held, g_begun, g_new5;

/* a palette or band change: rebuild the list not running and switch to it at the next frame */
static void cop_switch(void)
{
    if (!g_cop[0] || g_held) return;
    if (g_shown && g_amiga_vbl == g_cop_frame) WaitTOF();   /* the other list may still be running this frame */
    int n = g_cur ^ 1;
    cop_build(n);
    if (g_shown) CUSTOM->cop1lc = (ULONG)g_cop[n];
    g_cur = n; g_cop_frame = g_amiga_vbl;
}

static void cop_point(uint8_t *set)
{
    for (int n = 0; n < 2; n++)
        for (int p = 0; p < NPL; p++) {
            ULONG a = (ULONG)(set + (ULONG)p * PLANE_BYTES);
            g_cop_bpl[n][p * 4] = (UWORD)(a >> 16);
            g_cop_bpl[n][p * 4 + 2] = (UWORD)a;
        }
}

static void rdr_at_exit(void);
static void rows_from_bands(void);

static void *any_alloc(int32_t n) { void *p = plat_alloc_fast(n); return p ? p : plat_alloc_chip(n); }
static bool planar_alloc(void);
static int target_set(void);

bool rdr_init(const platform_caps_t *caps)
{
    (void)caps;
    if (!GfxBase) return false;
    g_back = (uint8_t *)any_alloc(AW * AH);
    g_shadow = rdr_low_mem ? NULL : (uint8_t *)any_alloc(AW * AH);
    g_comb = (uint32_t *)any_alloc((MAXB + 1) * 256 * sizeof(uint32_t));
    g_hi = (uint8_t *)any_alloc((MAXB + 1) * 1024);
    g_set[0] = (uint8_t *)plat_alloc_dma(SET_BYTES);
    g_set[1] = rdr_low_mem ? NULL : (uint8_t *)plat_alloc_dma(SET_BYTES);
    g_cop[0] = (UWORD *)plat_alloc_dma(COP_WORDS * sizeof(UWORD));
    g_cop[1] = (UWORD *)plat_alloc_dma(COP_WORDS * sizeof(UWORD));
    g_nullspr = (UWORD *)plat_alloc_dma(16);
    if (!g_back || !g_comb || !g_hi || !g_set[0] || !g_cop[0] || !g_cop[1] || !g_nullspr) return false;
    g_planar_cap = !(SysBase->AttnFlags & AFF_68020);
#ifndef U6E_RELEASE
    if (plat_fsize_path("ECSPLANAR.REQ") > 0) g_planar_cap = 1;   /* test: the 68000's path on a faster CPU */
#endif
    if (g_planar_cap) {
        g_spr = (UWORD *)plat_alloc_dma(4 * SPR_W * sizeof(UWORD));
        if (!g_spr || !planar_alloc()) { g_planar_cap = 0; g_spr = NULL; }
        else memset(g_spr, 0, 4 * SPR_W * sizeof(UWORD));
    }
    memset(g_back, 0, AW * AH);
    memset(g_set[0], 0, SET_BYTES);
    if (g_set[1]) memset(g_set[1], 0, SET_BYTES);
    memset(g_nullspr, 0, 16);
    for (int i = 0; i < 256; i++) g_band_lut[0][i] = (uint8_t)(i & 15);   /* until the game's LUT comes */
    g_nb = 0; g_vis = 0; g_flip = 0; g_cur = 0;
    rows_from_bands();
    cop_build(0); cop_build(1);
    rdr_ui_yoff = 0; rdr_ui_yscale = 1;
    g_oldview = GfxBase->ActiView;
    LoadView(NULL);
    WaitTOF(); WaitTOF();
    CUSTOM->cop1lc = (ULONG)g_cop[0];
    CUSTOM->copjmp1 = 0;
    CUSTOM->dmacon = (UWORD)(DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER | (g_spr ? DMAF_SPRITE : 0));
    g_cop_frame = g_amiga_vbl;
    plat_mouse_hook_init(AW, AH);
    g_shown = 1;
    static int s_reg;
    if (!s_reg) { atexit(rdr_at_exit); s_reg = 1; }   /* any way out gives the display back before the chip pool goes */
    return true;
}

static void spr_vbl(void);
void rdr_shutdown(void)
{
    if (g_spr) { amiga_vbl_hook_remove(spr_vbl); g_spr_auto = 0; }
    plat_mouse_hook_shutdown();
    g_shown = 0;
    if (!GfxBase) return;
    LoadView(g_oldview);
    WaitTOF(); WaitTOF();
    CUSTOM->cop1lc = (ULONG)GfxBase->copinit;
    CUSTOM->copjmp1 = 0;
}
static void rdr_at_exit(void) { if (g_shown) rdr_shutdown(); }

/* 16: the game's 16-colour paths (portrait dithering) are the ones that apply, 32 colours or not */
void rdr_get_caps(rdr_caps *o) { o->width = AW; o->height = AH; o->colors = 16; o->indexed = true; }
int  rdr_width(void)  { return AW; }
int  rdr_height(void) { return AH; }
uint8_t *rdr_backbuffer(void) { return g_back; }

/* as on the ST: a 256-colour palette can't be shown; the pack's low-colour data picks the colours */
int  rdr_palette_deferred(void) { return 0; }
void rdr_set_palette(const uint8_t *rgb6, int n) { (void)rgb6; (void)n; }
void rdr_set_ste_mode(int on) { g_is_ste = on ? 1 : 0; }
int  rdr_is_ste(void) { return g_is_ste; }
void rdr_prefer_truecolor(int on) { (void)on; }

static ULONG lut_used(const uint8_t *lut)
{
    ULONG m = 0;
    for (int i = 0; i < 256; i++) m |= 1UL << (lut[i] & (NCOL - 1));
    return m;
}

/* 4 or 5 planes. Going to 5, plane 5 of the shown set is stale: convert the whole screen once through the new
 * LUTs, so the rectangles the game updates next sit in a consistent picture */
static void set_planes(int npl)
{
    if (npl == g_npl) return;
    g_npl = npl; g_ncol = 1 << npl;
    if (npl == 5 && g_held) { g_new5 = 1; return; }     /* (the whole present before the commit does it) */
    if (npl == 5 && g_shown) {
        for (int y = 0; y < AH; y++) c2p_row(g_set[g_vis], y, 0, AW / 16);
        if (g_shadow && !g_flip) { memcpy(g_shadow, g_back, AW * AH); g_shadow_ok = 1; }
    }
}

static void comb_from_lut(int b, const uint8_t *l)               /* the LUT folded into the plane spread */
{
    uint32_t *c = g_comb + b * 256; uint8_t *h = g_hi + b * 1024;
    for (int i = 0; i < 256; i++) {
        unsigned v = l[i];
        c[i] = ((uint32_t)(v & 1) << 24) | ((uint32_t)((v >> 1) & 1) << 16) | ((uint32_t)((v >> 2) & 1) << 8) | ((v >> 3) & 1);
        h[i * 4] = (uint8_t)((v >> 4) & 1);
    }
}
static void rows_from_bands(void)
{
    int nb = g_nb < 1 ? 1 : g_nb;
    for (int b = 0; b < nb; b++) {
        int r0 = b ? g_band_y0[b] : 0, r1 = (b + 1 < nb) ? g_band_y0[b + 1] : AH;
        if (r1 > AH) r1 = AH;
        for (int y = r0; y < r1; y++) { g_row_b[y] = (uint8_t)b; g_row_lut[y] = g_band_lut[b]; }
        g_used[b] = lut_used(g_band_lut[b]);
        comb_from_lut(b, g_band_lut[b]);
    }
    g_shadow_ok = 0;                                             /* the same chunky now gives other planes */
    planar_mark_dirty();
}

/* the ECS file's bands (or its one palette): 32 colours, 4-bit levels */
static void use32(int bands)
{
    int nb = bands ? e32_nb : 1;
    for (int b = 0; b < nb; b++) {
        const uint8_t *pal = bands ? e32_bpal + b * 96 : e32_pal, *lut = bands ? e32_blut + (int32_t)b * 256 : e32_lut;
        g_band_y0[b] = bands ? e32_y0[b] : 0;
        for (int i = 0; i < NCOL; i++) g_band_col[b][i] = col12_4(pal + i * 3);
        memcpy(g_band_lut[b], lut, 256);
    }
    g_nb = bands ? nb : 0;
    g_sticky = 0;
    rows_from_bands();
}

/* the converter's ECS file: [4 "U6EC"][u8 32][32*3 levels][256 lut][u8 nb][nb y0][nb*32*3][nb*256]
 * [u8 ncyc][ncyc x {first, n}]; game_lut / band_lut = the game's 16-colour LUTs it stands in for */
void rdr_ecs32_data(const uint8_t *d, int32_t n, const uint8_t *game_lut, const uint8_t *band_lut)
{
    e32_lut = 0;
    if (g_planar_cap) return;                                   /* the planar map: the ST's 16 */
    if (!d || n < 5 + 96 + 256 + 1 || memcmp(d, "U6EC", 4) || d[4] != NCOL) return;
    const uint8_t *q = d + 5, *end = d + n;
    const uint8_t *pal = q, *lut = q + 96; q += 96 + 256;
    int nb = *q++;
    if (nb < 2 || nb > MAXB || q + nb * (1 + 96 + 256) + 1 > end) return;
    e32_y0 = q; e32_bpal = q + nb; e32_blut = q + nb + nb * 96; q += nb * (1 + 96 + 256);
    int ncyc = *q++;
    e32_cyc_first = e32_cyc_n = 0;
    if (ncyc >= 1 && q + 2 <= end && q[0] + q[1] <= NCOL && q[1] <= 16) { e32_cyc_first = q[0]; e32_cyc_n = q[1]; }
    e32_nb = nb; e32_pal = pal; e32_lut = lut;
    e32_game_lut = game_lut; e32_band_lut = band_lut;
}

/* source colour c as the game's screen shows it on its top rows, 4-bit levels: 1 when that is one of the 32 */
int rdr_ecs32_rgb(int c, uint8_t rgb[3])
{
    if (!e32_lut || c < 0 || c > 255) return 0;
    const uint8_t *p = e32_nb >= 2 ? e32_bpal + e32_blut[c] * 3 : e32_pal + e32_lut[c] * 3;
    for (int k = 0; k < 3; k++) rgb[k] = p[k];
    return 1;
}

/* one palette + LUT for the whole screen (pal16 = 16 x {r,g,b}, 4-bit levels in STE mode, else 3-bit) */
void rdr_set_lowcolor(const uint8_t *pal16, const uint8_t *lut256)
{
    if (e32_lut && lut256 && lut256 == e32_game_lut) {          /* the game's palette: its 32 instead */
        use32(0); set_planes(5); cop_switch(); return;
    }
    if (!lut256 && g_npl == 5) {                                /* a new 16 for the 32-colour LUT: back to the 16's */
        if (!e32_game_lut) return;
        lut256 = e32_game_lut;
    }
    if (lut256) memcpy(g_band_lut[0], lut256, 256);
    if (pal16) for (int i = 0; i < 16; i++) g_band_col[0][i] = col12(pal16 + i * 3);
    g_nb = 0; g_sticky = 0;
    rows_from_bands();
    set_planes(4);
    cop_switch();
}

/* horizontal bands, each with its own 16 colours and LUT (y0[0] = 0, ascending) */
void rdr_set_lowcolor_bands(int nb, const uint8_t *y0, const uint8_t *pal, const uint8_t *lut)
{
    if (nb > MAXB) nb = MAXB;
    if (nb < 2 || !y0 || !pal || !lut) return;   /* nothing to split: keep the single palette */
    if (e32_lut && lut == e32_band_lut) { use32(1); set_planes(5); cop_switch(); return; }
    for (int b = 0; b < nb; b++) {
        g_band_y0[b] = y0[b];
        for (int i = 0; i < 16; i++) g_band_col[b][i] = col12(pal + b * 48 + i * 3);
        memcpy(g_band_lut[b], lut + (int32_t)b * 256, 256);
    }
    g_nb = nb; g_sticky = 0;
    rows_from_bands();
    set_planes(4);
    cop_switch();
}

/* Portrait line colours, as on the ST (rdr_st.c has the calls' contract): rdr_portrait_tail gives the game's bands for the
 * rows below the portrait, rdr_portrait_lines puts its rows' colours up (n > 0) or takes them off. */
void rdr_portrait_tail(int nb, const uint8_t *y0, const uint8_t *pal, const uint8_t *lut)
{
    if (nb > MAXB) nb = MAXB;
    if (nb < 1 || !y0 || !pal || !lut) { g_tl_nb = 0; return; }
    g_tl_32 = e32_lut && (lut == e32_band_lut || lut == e32_game_lut);
    if (g_tl_32) {                                               /* where the game shows its 32, they come back */
        int bands = lut == e32_band_lut;
        g_tl_nb = bands ? e32_nb : 1;
        for (int b = 0; b < g_tl_nb; b++) {
            const uint8_t *p = bands ? e32_bpal + b * 96 : e32_pal;
            g_tl_y0[b] = bands ? e32_y0[b] : 0;
            for (int i = 0; i < NCOL; i++) g_tl_col[b][i] = col12_4(p + i * 3);
            memcpy(g_tl_lut[b], bands ? e32_blut + (int32_t)b * 256 : e32_lut, 256);
        }
        return;
    }
    for (int b = 0; b < nb; b++) {
        g_tl_y0[b] = y0[b];
        for (int i = 0; i < 16; i++) g_tl_col[b][i] = col12(pal + b * 48 + i * 3);
        memcpy(g_tl_lut[b], lut + (int32_t)b * 256, 256);
    }
    g_tl_nb = nb;
}
/* band 0 = the palette up now, down to the portrait's last row; then the game band holding the next row, and the later ones */
static void pl_tail_build(void)
{
    int ys = g_pl_y0 + g_pl_n, nb = 1, b = 0;
    while (b + 1 < g_tl_nb && g_tl_y0[b + 1] <= ys) b++;
    g_band_y0[0] = 0;
    for (; b < g_tl_nb && nb < MAXB; b++, nb++) {
        g_band_y0[nb] = (uint8_t)(nb == 1 ? ys : g_tl_y0[b]);
        memcpy(g_band_col[nb], g_tl_col[b], sizeof g_tl_col[b]);
        memcpy(g_band_lut[nb], g_tl_lut[b], 256);
        if (nb == 1 && g_tl_32)                                  /* the portrait's rows use 0-15 only: the rest is in place before them */
            for (int i = 16; i < NCOL; i++) g_band_col[0][i] = g_tl_col[b][i];
    }
    g_nb = nb; g_sticky = 0;
    rows_from_bands();
    if (g_tl_32) set_planes(5);
}
void rdr_portrait_lines(int x, int y0, int w, int n, const uint8_t *lutp, const uint8_t *lv)
{
    g_pl_n = 0;
    if (n > PL_MAXROWS) n = PL_MAXROWS;
    if (n > 0 && y0 > 0 && y0 + n <= AH && lutp && lv && w > 0) {
        g_pl_y0 = y0; g_pl_g0 = x / 16; g_pl_g1 = (x + w - 1) / 16 + 1;
        comb_from_lut(MAXB, lutp);
        for (int r = 0; r < n; r++) for (int k = 0; k < 4; k++) g_pl_col[r][k] = col12(lv + (r * 4 + k) * 3);
        g_pl_n = n;
        if (g_tl_nb && y0 + n < AH) pl_tail_build();
    } else g_tl_nb = 0;
    g_shadow_ok = 0;                                             /* the portrait's groups present differently now */
    cop_switch();
}

/* a colour-cycling step: band 0's colours (the map), written straight into both lists. pal16 is the game's 16
 * with its cycle slots (the top ones) turned; with 32 colours those go to the 32's cycle slots. A band below
 * that shows a turned slot without rewriting it gets a move for it (g_sticky) in a rebuilt list. */
void rdr_lowcolor_cycle(const uint8_t *pal16)
{
    if (!pal16 || g_held) return;                    /* (held: the next step that shows this palette turns it on) */
    int lo = 0, n = 16, src = 0;
    if (g_npl == 5) { if (!e32_cyc_n) return; lo = e32_cyc_first; n = e32_cyc_n; src = 16 - n; }
    ULONG need = 0;
    for (int k = 0; k < n; k++) {
        int i = lo + k;
        UWORD v = col12(pal16 + (src + k) * 3);
        if (v == g_band_col[0][i]) continue;
        g_band_col[0][i] = v;
        if (g_cop[0]) { g_cop_col0[0][i * 2] = v; g_cop_col0[1][i * 2] = v; }
        for (int b = 1; b < g_nb; b++)
            if (((g_used[b] & ~g_moved[b]) >> i) & 1) need |= 1UL << i;
    }
    if (need) { g_sticky |= need; cop_switch(); }
}

void rdr_pal_hold(void)
{
    if (g_held || !g_shown) return;
    g_held = 1; g_begun = 0; g_new5 = 0;
}
int rdr_pal_begin(void)
{
    if (!g_held) return 0;
    if (g_set[1] && !g_flip) { memcpy(g_set[g_vis ^ 1], g_set[g_vis], SET_BYTES); g_vis ^= 1; }
    g_begun = 1;
    return 1;
}
void rdr_pal_commit(void)
{
    if (!g_held) return;
    g_held = 0;
    if (g_new5 && !g_begun)                                      /* no present came between: plane 5 is stale (set_planes) */
        for (int y = 0; y < AH; y++) c2p_row(g_set[g_vis], y, 0, AW / 16);
    cop_switch();
    if (g_shown) WaitTOF();                                      /* the old set and list are free from here on */
}

void rdr_debug_info(uint32_t out[12])
{
    out[0] = (uint32_t)(uintptr_t)g_set[g_vis];
    out[1] = (uint32_t)(uintptr_t)g_cop[g_cur];
    out[2] = (uint32_t)(uintptr_t)g_back;
    for (int i = 3; i < 12; i++) out[i] = 0;
}

/* ================= the planar map (native-planar-st.md) =================
 * The ST's compose, shared word for word (planar_tile.h, planar_cache.h, planar_layers.h): the map's tiles converted
 * once to 4 planes + mask and cached, the static layer g_pdimmed and the frame's g_ptmp in the ST's layout (16-pixel
 * groups, 4 plane words each), in fast RAM. There is no BLiTTER queue here (the CPU blits, as on a plain ST), and the
 * present below spreads g_ptmp's plane words to the Amiga's separate planes. */
#define g_has_blitter  0
#define g_blit_compose 0
static void blitter_flush(void) { }
#define blitter_enqueue(dst, stride_w, key, pt, x, y) ((void)0)
#define PLANAR_EXTRA_OK (g_planar_cap && g_npl == 4)
/* the ST's c2p4_lut_asm (render/c2p_st.s), in C: only the full rebuild (a bench check) and a cell's convert use it */
static void c2p4_lut_asm(const uint8_t *src, const uint8_t *lut, uint16_t *dst, long ngroups)
{
    for (long g = 0; g < ngroups; g++, src += 16, dst += 4) {
        uint16_t p0 = 0, p1 = 0, p2 = 0, p3 = 0;
        for (int c = 0; c < 16; c++) {
            unsigned n = lut[src[c]] & 15u;
            p0 = (uint16_t)((p0 << 1) | (n & 1)); p1 = (uint16_t)((p1 << 1) | ((n >> 1) & 1));
            p2 = (uint16_t)((p2 << 1) | ((n >> 2) & 1)); p3 = (uint16_t)((p3 << 1) | ((n >> 3) & 1));
        }
        dst[0] = p0; dst[1] = p1; dst[2] = p2; dst[3] = p3;
    }
}
#include "planar_tile.h"
#include "planar_cache.h"
#include "planar_layers.h"
#include "planar_sprite.h"

static bool planar_alloc(void)
{
    g_pcache  = (planar_tile_t *)any_alloc(PLANAR_SLOTS * sizeof(planar_tile_t));
    g_pkey    = (int32_t *)any_alloc(PLANAR_SLOTS * sizeof(int32_t));
    g_pdimmed = (uint16_t *)any_alloc(PMAP_BYTES);
    g_ptmp    = (uint16_t *)any_alloc(PMAP_BYTES);
    if (!g_pcache || !g_pkey || !g_pdimmed || !g_ptmp) return false;
    memset(g_pdimmed, 0, PMAP_BYTES); memset(g_ptmp, 0, PMAP_BYTES);
    return true;
}
int rdr_ecs_planar(void) { return g_planar_cap; }

/* g_ptmp's row r, composite bytes [b0, b1) (8 pixels each), to screen row Y from screen byte c0, each plane: a plane
 * word's two bytes are its two 8-pixel halves, so byte b is the low or high byte of group b/2's word */
static void prow(uint8_t *set, int Y, int r, int b0, int b1, int c0)
{
    const uint16_t *srow = g_ptmp + (int32_t)r * PMAP_STRIDE_W;
    for (int p = 0; p < 4; p++) {
        uint8_t *d = set + (int32_t)p * PLANE_BYTES + (int32_t)Y * PITCH + c0;
        const uint8_t *q = (const uint8_t *)(srow + (b0 >> 1) * 4 + p) + (b0 & 1);
        int b = b0;
        if (b & 1) { *d++ = *q; q += 7; b++; }
        for (; b + 1 < b1; b += 2, q += 8, d += 2) { d[0] = q[0]; d[1] = q[1]; }
        if (b < b1) *d = *q;
    }
}
/* 8 composite pixels from pixel x of row r, plane p (0 outside the composite) */
static uint8_t pbits(int r, int x, int p)
{
    if (r < 0 || r >= PMAP_ROWS) return 0;
    const uint16_t *srow = g_ptmp + (int32_t)r * PMAP_STRIDE_W;
    unsigned v = 0;
    for (int k = 0; k < 2; k++) {                       /* the two groups the 8 pixels can span, as 32 bits */
        int g = (x >> 4) + k;
        v = (v << 16) | ((g >= 0 && g < PMAP_GROUPS) ? srow[g * 4 + p] : 0u);
    }
    return (uint8_t)(v >> (24 - (x & 15)));
}
/* the shown part of the planar map: composite pixel (x+dx, y+dy) at screen (x+ox, y+ox) (rdr_planar_geom). Both
 * layouts (U6 ox 8, SE ox 0) are whole bytes; a moved view (the tremor) takes its bytes a bit at a time */
static void ppresent_at(int dx, int dy)
{
    uint8_t *set = g_set[target_set()];
    const int ox = g_pm_ox, x0 = g_pm_x0, x1 = g_pm_x1;
    static const uint8_t *last;                 /* the plane set the last copy went to: g_pm_rows speaks of that one */
    unsigned rows = (dx || dy || set != last || g_flip) ? PM_ALL : g_pm_rows;
    last = set; g_pm_rows = (dx || dy) ? PM_ALL : 0;
    if (!dx && !dy && !(ox & 7) && !(x0 & 7) && !(x1 & 7)) {
        for (int y = g_pm_y0; y < g_pm_y1; y++) if (rows >> (y >> 4) & 1) prow(set, y + ox, y, x0 >> 3, x1 >> 3, (x0 + ox) >> 3);
    } else {
        for (int y = g_pm_y0; y < g_pm_y1; y++)
            for (int X = (x0 + ox) & ~7; X < x1 + ox; X += 8) {
                int sx = X - ox + dx; uint8_t m = 0xFF;
                if (X < x0 + ox) m = (uint8_t)(0xFFu >> ((x0 + ox) - X));
                if (X + 8 > x1 + ox) m &= (uint8_t)(0xFFu << (X + 8 - (x1 + ox)));
                for (int p = 0; p < 4; p++) {
                    uint8_t *d = set + (int32_t)p * PLANE_BYTES + (int32_t)(y + ox) * PITCH + (X >> 3);
                    *d = (uint8_t)((*d & ~m) | (pbits(y + dy, sx, p) & m));
                }
            }
    }
}
void rdr_ppresent(void) { ppresent_at(0, 0); }
void rdr_ppresent_offset(int dx, int dy) { ppresent_at(dx, dy); }

/* The view changes a pixel at a time, in a fixed shift-register order (moongates.md §6), as on the ST: the old picture
 * shows from the second plane set while the caller presents the new one into the first, and the 160 x 160 square is
 * carried across; to_black: to colour 0 */
int rdr_pdissolve_begin(void)
{
    if (!g_set[1] || g_flip) return 0;
    g_shadow_ok = 0;
    memcpy(g_set[g_vis ^ 1], g_set[g_vis], (size_t)g_npl * PLANE_BYTES);
    WaitTOF(); cop_point(g_set[g_vis ^ 1]);
    return 1;
}
void rdr_pdissolve_end(int to_black)
{
    enum { VX = 8, VY = 8, VS = 160 };
    uint8_t *sv = g_set[g_vis ^ 1]; const uint8_t *sf = g_set[g_vis];
    uint16_t st = 1;
    do {                                                /* 16-bit sums only: a 32-bit divide is a library call on the 68000 */
        uint16_t y = (uint16_t)(st / VS);
        if (y < VS) {
            uint16_t x = (uint16_t)(st - (uint16_t)((y << 7) + (y << 5))), px = (uint16_t)(x + VX);
            uint8_t m = (uint8_t)(0x80u >> (px & 7)), nm = (uint8_t)~m;
            uint16_t off = (uint16_t)((uint16_t)((y + VY) * PITCH) + (px >> 3));
            for (int p = 0; p < g_npl; p++) {
                uint8_t *d = sv + (int32_t)p * PLANE_BYTES + off;
                *d = to_black ? (uint8_t)(*d & nm) : (uint8_t)((*d & nm) | (sf[(int32_t)p * PLANE_BYTES + off] & m));
            }
        }
        st = (st & 1) ? (uint16_t)((st >> 1) ^ 0x6000u) : (uint16_t)(st >> 1);
    } while (st != 1);
    g_pm_rows = PM_ALL;
    if (to_black) memcpy(g_set[g_vis], sv, (size_t)g_npl * PLANE_BYTES);
    else {                                              /* pixel (0,0) comes last */
        int32_t off = (int32_t)VY * PITCH + (VX >> 3); uint8_t m = (uint8_t)(0x80u >> (VX & 7));
        for (int p = 0; p < g_npl; p++) { uint8_t *d = sv + (int32_t)p * PLANE_BYTES + off;
            *d = (uint8_t)((*d & ~m) | (sf[(int32_t)p * PLANE_BYTES + off] & m)); }
    }
    WaitTOF(); cop_point(g_set[g_vis]);
}

/* ---- the pointer, sprites 0-3: pair 0+1 its left 16 pixels, pair 2+3 the next 16, each pair attached (4 bits a
 * pixel: 0 clear, 1-15 colour registers 17-31). Its colours are those of its top row's band; the planes never hold it,
 * so a present never has to take it off. Positions: DIWSTRT's start ($81 across, vstart() down) is screen (0,0). */
static void spr_pos(int x, int y)
{
    int v0 = vstart() + y, v1 = v0 + g_spr_h;
    for (int k = 0; k < 4; k++) {
        int h = 0x80 + x + (k >> 1) * 16;
        UWORD *s = g_spr + k * SPR_W;
        s[0] = (UWORD)(((v0 & 0xFF) << 8) | ((h >> 1) & 0xFF));
        s[1] = (UWORD)(((v1 & 0xFF) << 8) | ((k & 1) << 7) | (((v0 >> 8) & 1) << 2) | (((v1 >> 8) & 1) << 1) | (h & 1));
    }
}
static void spr_off(void) { if (g_spr) for (int k = 0; k < 4; k++) { g_spr[k * SPR_W] = 0; g_spr[k * SPR_W + 1] = 0; } }
static uint8_t g_spr_pix[SPR_H * SPR_H];          /* the shape the sprites hold */
static int g_spr_band = -1;
/* the shape into the sprites' rows; colours: each 16-colour index the shape uses gets a sprite value 1-15 */
static void spr_shape(const uint8_t *curpix, int w, int h, int band)
{
    const uint8_t *lut = g_band_lut[band];
    int8_t val[16]; int nv = 0;
    for (int i = 0; i < 16; i++) val[i] = 0;
    for (int r = 0; r < h; r++) {
        UWORD w4[2][4] = { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
        for (int c = 0; c < w && c < 32; c++) {
            uint8_t v = curpix[r * w + c]; if (v == 255) continue;
            int n = lut[v] & 15;
            if (!val[n]) { if (nv >= 15) continue; val[n] = (int8_t)++nv; g_spr_col[nv] = g_band_col[band][n]; }
            int sv = val[n], bit = 15 - (c & 15), pr = c >> 4;
            for (int b = 0; b < 4; b++) if ((sv >> b) & 1) w4[pr][b] |= (UWORD)(1u << bit);
        }
        for (int pr = 0; pr < 2; pr++) {                /* even sprite: bits 0,1; odd: bits 2,3 */
            UWORD *e = g_spr + (pr * 2) * SPR_W + 2 + r * 2, *o = g_spr + (pr * 2 + 1) * SPR_W + 2 + r * 2;
            e[0] = w4[pr][0]; e[1] = w4[pr][1]; o[0] = w4[pr][2]; o[1] = w4[pr][3];
        }
    }
    for (int k = 0; k < 4; k++) { UWORD *e = g_spr + k * SPR_W + 2 + h * 2; e[0] = 0; e[1] = 0; }
    if (!g_held) for (int n = 0; n < 2; n++) if (g_cop_col0[n])  /* (held: the list the commit builds has them) */
        for (int c = 17; c < 32; c++) g_cop_col0[n][c * 2] = g_spr_col[c - 16];
    if (curpix != g_spr_pix) memcpy(g_spr_pix, curpix, (size_t)w * h);
    g_spr_w = w; g_spr_h = h; g_spr_band = band;
}
static void spr_clamp(int *ox, int *oy)
{
    if (*ox > AW - g_spr_w) *ox = AW - g_spr_w;
    if (*oy > AH - g_spr_h) *oy = AH - g_spr_h;
    if (*ox < 0) *ox = 0;
    if (*oy < 0) *oy = 0;
}
static void spr_vbl(void)
{
    if (!g_spr_auto || !g_spr_on) return;
    int x, y, b; plat_mouse(&x, &y, &b);
    x -= g_spr_hx; y -= g_spr_hy; spr_clamp(&x, &y);
    if (x != g_spr_x || y != g_spr_y) { g_spr_x = x; g_spr_y = y; spr_pos(x, y); }
}
void rdr_pcursor_place(const uint8_t *curpix, int w, int h, int ox, int oy)
{
    if (!g_spr) return;
    if (w > 32) w = 32;
    if (h > SPR_H) h = SPR_H;
    int band = g_row_b[oy < 0 ? 0 : oy >= AH ? AH - 1 : oy];
    if (w != g_spr_w || h != g_spr_h || band != g_spr_band || memcmp(g_spr_pix, curpix, (size_t)w * h)) {
        g_spr_on = 0; spr_off(); spr_shape(curpix, w, h, band); }
    if (g_spr_auto) { int x, y, b; plat_mouse(&x, &y, &b); ox = x - g_spr_hx; oy = y - g_spr_hy; spr_clamp(&ox, &oy); }
    g_spr_x = ox; g_spr_y = oy; spr_pos(ox, oy); g_spr_on = 1;
}
void rdr_pcursor_show(const uint8_t *curpix, int w, int h, int ox, int oy) { rdr_pcursor_place(curpix, w, h, ox, oy); }
void rdr_pcursor_hide(void) { g_spr_on = 0; spr_off(); }
void rdr_pcursor_invalidate(void) { }
void rdr_pcursor_auto(int on, int hx, int hy)
{
    if (!g_spr) return;
    g_spr_hx = hx; g_spr_hy = hy;
    if (on) (void)amiga_vbl_hook_add(spr_vbl);
    g_spr_auto = on ? 1 : 0;
}

static int target_set(void) { return (g_flip && g_set[1]) ? (g_vis ^ 1) : g_vis; }

/* the whole screen, converting only the 16-pixel groups of g_back that differ from the copy (runs of them). hole: not
 * groups h0..h1-1 of rows y0..y1-1, which the planar map is presented over at once (as the ST's present_diff_hole) */
void rdr_present_rect(int x, int y, int w, int h);   /* (defined below) */
static int g_hole_stale;    /* a present left g_back's map area unshown (the planar map covered it) */
/* The map's part begins and ends half way through a group: a present of groups 0 and 10 beside the hole brings g_back's stale
 * pixels there with it, so the map's own go back over them row by row (after the whole present they stood as two strips
 * for a tenth of a second on a 7 MHz Amiga; MiSTer, 2026-12-27). right: group 10's, else group 0's */
static void pm_edge(uint8_t *set, int y, int right)
{
    int a = g_pm_x0 >> 3, b = (g_pm_x1 >> 3) - 1, c = (g_pm_x0 + g_pm_ox) >> 3;
    if (right) prow(set, y, y - g_pm_ox, b, b + 1, c + b - a);
    else prow(set, y, y - g_pm_ox, a, a + 1, c);
}
static void present_diff_hole(int y0, int y1, int h0, int h1)
{
    if (y1 > y0) g_hole_stale = 1;
    else if (g_hole_stale && g_shadow_ok && !g_flip) {      /* a whole-screen diff after the planar map: the planes there show */
        g_hole_stale = 0;                                    /* the planar map, not what the copy says, so show it all */
        int a = (g_pm_ox + g_pm_x0) & ~15, b = (g_pm_ox + g_pm_x1 + 15) & ~15;   /* (whole groups; its edges begin within one) */
        rdr_present_rect(a, g_pm_ox + g_pm_y0, b - a, g_pm_y1 - g_pm_y0);
    }
    uint8_t *set = g_set[g_vis];
    if (!g_shadow || !g_shadow_ok || g_flip) {
        if (y1 > y0) {
            rdr_present_rect(0, 0, AW, y0); rdr_present_rect(0, y1, AW, AH - y1);
            for (int y = y0; y < y1; y++) {
                c2p_row(set, y, 0, h0); pm_edge(set, y, 0);
                c2p_row(set, y, h1, AW / 16 - h1); pm_edge(set, y, 1);
            }
        } else for (int y = 0; y < AH; y++) c2p_row(set, y, 0, AW / 16);
        if (g_shadow && !g_flip) { memcpy(g_shadow, g_back, AW * AH); g_shadow_ok = 1; }
        return;
    }
    for (int y = 0; y < AH; y++) {
        int skip = y >= y0 && y < y1;
        const uint32_t *a = (const uint32_t *)(g_back + (int32_t)y * AW);
        uint32_t *c = (uint32_t *)(g_shadow + (int32_t)y * AW);
        int g = 0;
        while (g < AW / 16) {
            const uint32_t *pa = a + g * 4, *pc = c + g * 4;
            if (skip && g == h0) { g = h1; continue; }
            if (pa[0] == pc[0] && pa[1] == pc[1] && pa[2] == pc[2] && pa[3] == pc[3]) { g++; continue; }
            int g1 = g + 1;
            while (g1 < AW / 16 && !(skip && g1 == h0)) { const uint32_t *qa = a + g1 * 4, *qc = c + g1 * 4;
                if (qa[0] == qc[0] && qa[1] == qc[1] && qa[2] == qc[2] && qa[3] == qc[3]) break; g1++; }
            c2p_row(set, y, g, g1 - g);
            if (skip && g <= h1) pm_edge(set, y, g == h1 ? 1 : 0);
            memcpy(c + g * 4, pa, (size_t)(g1 - g) * 16);
            g = g1;
        }
    }
}
static void present_diff(void) { present_diff_hole(0, 0, 0, 0); }
void rdr_present_diff(void) { present_diff_hole(0, 0, 0, 0); }
/* the same, but not under the planar map (groups 1-9 of its rows): rdr_ppresent draws over it at once */
void rdr_present_diff_pmap(void) { present_diff_hole(g_pm_ox + g_pm_y0, g_pm_ox + g_pm_y1, 1, 10); }

static void present_rows(int lh)
{
    if (lh < 1) lh = 1;
    if (lh > AH) lh = AH;
    if (g_spr_on) rdr_pcursor_hide();       /* a whole screen takes the pointer off, as on the ST (it stayed over the endings) */
    int t = target_set();
    if (t == g_vis && lh == AH && g_shadow && g_shadow_ok) { present_diff(); return; }
    for (int y = 0; y < lh; y++) c2p_row(g_set[t], y, 0, AW / 16);
    if (t == g_vis && g_shadow) { memcpy(g_shadow, g_back, (size_t)lh * AW); if (lh == AH) g_shadow_ok = 1; }
    else g_shadow_ok = 0;                                        /* flipping: the copy follows neither set */
    if (t != g_vis) { WaitTOF(); g_vis = t; cop_point(g_set[t]); }
}

void rdr_present(void) { present_rows(AH); WaitTOF(); }
void rdr_present_doubled(int lh) { present_rows(lh); WaitTOF(); }   /* includes the frame wait, as on the TT */

void rdr_present_rect_doubled(int x, int y, int w, int h, int lh)
{
    if (lh > AH) lh = AH;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > AW) w = AW - x;
    if (y + h > lh) h = lh - y;
    if (w <= 0 || h <= 0) return;
    int g0 = x >> 4, gn = ((x + w + 15) >> 4) - g0;
    for (int yy = y; yy < y + h; yy++) {
        c2p_row(g_set[g_vis], yy, g0, gn);
        if (g_shadow_ok) memcpy(g_shadow + (int32_t)yy * AW + g0 * 16, g_back + (int32_t)yy * AW + g0 * 16, (size_t)gn * 16);
    }
}

void rdr_present_rect(int x, int y, int w, int h) { rdr_present_rect_doubled(x, y, w, h, AH); }

/* shift the shown planes left one 16-pixel group, then convert only the new rightmost group of
 * `chunky` (source x = pan_x + 304) */
void rdr_scroll_left16(const uint8_t *chunky, int cw, int lh, int pan_x)
{
    if (lh > AH) lh = AH;
    if (pan_x < 0) pan_x = 0;
    uint8_t *set = g_set[g_vis];
    for (int p = 0; p < g_npl; p++)
        for (int y = 0; y < lh; y++) {
            uint8_t *row = set + (ULONG)p * PLANE_BYTES + (ULONG)y * PITCH;
            memmove(row, row + 2, PITCH - 2);
        }
    for (int y = 0; y < lh; y++) {
        int b = g_row_b[y];
        c2pe_comb(chunky + (int32_t)y * cw + pan_x + (AW - 16), g_comb + b * 256, set + (int32_t)y * PITCH + (AW - 16) / 8, 1,
                  g_npl == 5 ? g_hi + b * 1024 : NULL);
    }
    g_shadow_ok = 0;                                             /* the planes no longer show g_back */
    g_pm_rows = PM_ALL;
}

/* the stage (planar_sprite.h) on the screen: part x0..x1 (whole groups), y0..y1; all of it while flipping, on the hidden set */
void rdr_ps_show(int x0, int y0, int x1, int y1)
{
    int t = target_set();
    if (t != g_vis) { x0 = y0 = 0; x1 = AW; y1 = AH; }
    int g0 = x0 >> 4, n = ((x1 + 15) >> 4) - g0;
    if (g_spr_on) rdr_pcursor_hide();
    for (int y = y0; y < y1; y++) {
        const uint16_t *s = g_ps + ((int32_t)y * PS_G + g0) * 4;
        for (int p = 0; p < g_npl; p++) {
            uint16_t *d = (uint16_t *)(g_set[t] + (ULONG)p * PLANE_BYTES + (ULONG)y * PITCH) + g0;
            if (p > 3) { memset(d, 0, (size_t)n * 2); continue; }
            const uint16_t *q = s + p; for (int i = n; i > 0; i--, q += 4) *d++ = *q; }
    }
    g_shadow_ok = 0; g_pm_rows = PM_ALL;
    if (t != g_vis) { WaitTOF(); g_vis = t; cop_point(g_set[t]); }
}
void rdr_ps_dots(const uint16_t *pos, int n)
{
    static uint16_t mk[64][4];
    for (int t = 0; t * 64 < AH; t++) {
        ps_dot_masks(mk, pos, n, t * 23);
        for (int r = 0; r < 64 && t * 64 + r < AH; r++)
            for (int p = 0; p < 4; p++) {
                const uint16_t *s = g_ps + (t * 64 + r) * PS_G * 4 + p;
                uint16_t *d = (uint16_t *)(g_set[g_vis] + (ULONG)p * PLANE_BYTES + (ULONG)(t * 64 + r) * PITCH);
                for (int g = 0; g < 4; g++, s += 4, d++) { uint16_t m = mk[r][g]; if (m) for (int k = 0; k < PS_G; k += 4) d[k] ^= (d[k] ^ s[k * 4]) & m; } }
    }
    g_shadow_ok = 0; g_pm_rows = PM_ALL;
}
void rdr_flip_begin(void) { if (g_set[1]) { g_flip = 1; g_shadow_ok = 0; } }

void rdr_flip_end(void)
{
    if (!g_flip) return;
    g_flip = 0;
    if (g_vis != 0) { memcpy(g_set[0], g_set[g_vis], SET_BYTES); WaitTOF(); g_vis = 0; cop_point(g_set[0]); }
    g_shadow_ok = 0;
}

void rdr_test_hscroll(int v) { (void)v; }
bool scroll_begin(const uint8_t *chunky, int cw, int ch) { (void)chunky; (void)cw; (void)ch; return false; }
void scroll_pan(int pan_x) { (void)pan_x; }
void scroll_end(void) { }

RDR_MAKE_VTABLE(ecs);
