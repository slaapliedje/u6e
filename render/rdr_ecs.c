// SPDX-License-Identifier: GPL-2.0-or-later
/* rdr_ecs.c — the Amiga OCS/ECS backend (A500/A600/A2000/A3000): 320x200, 16 colours from 4096, 4 bitplanes
 * (docs/design/amiga_port.md, step 5). The counterpart of rdr_st.c: the game draws into the same 8-bit chunky
 * back buffer, and the pack's host-quantised 16-colour data (the ST's: U6WW palette + LUT, U6WX bands, U6WY
 * conversation palettes, U6WZ cycle slots, the U6WS 4-bit companions) picks the colours. At present each row
 * goes through its band's 256->16 LUT and then chunky-to-planar (the user's MIT c2p-68k, 4 planes). Where the
 * ST switches palettes between bands with a Timer-B raster interrupt, the copper does it here, for nothing.
 * In play the game's own 16 and its bands give way to 32 colours in 5 planes when the converter's ECS file
 * is there (U6ECS.PAK, tools/mkworld.c write_ecs32; rdr_ecs32_data): the backend knows the game's palette by
 * its LUT, which only that palette uses. Everything else (front end, conversation palettes) stays 16.
 *
 * Hardware and OS calls (named for verification; Amiga Hardware Reference Manual):
 *   graphics.library LoadView(NULL) (-222) + WaitTOF (-270) x2: park the OS display; COP1LC ($DFF080) +
 *     COPJMP1 ($DFF088): run our copper list (a new COP1LC alone takes effect at the next vertical blank);
 *     DMACON ($DFF096): master + bitplane + copper DMA; on exit LoadView(the old view), COP1LC = copinit.
 *   The copper list: BPLCON0 ($100) = $4200 or $5200 (colour, 4 or 5 planes); BPLCON1/2 ($102/$104); BPL1MOD/2MOD = 0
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
#include "c2p_amiga.h"
#include "amiga_sys.h"

#include <exec/types.h>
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
#define R_BPL1MOD 0x108
#define R_BPL2MOD 0x10A
#define R_DIWSTRT 0x08E
#define R_DIWSTOP 0x090
#define R_DDFSTRT 0x092
#define R_DDFSTOP 0x094
#define R_BPL1PTH 0x0E0
#define R_SPR0PTH 0x120
#define R_COLOR00 0x180
#define COP_WORDS (2 * (9 + 2 * NPL + 16 + NCOL + (MAXB - 1) * (2 + NCOL)) + 2)

static uint8_t  *g_back;                   /* chunky 320x200, the game's (fast RAM when there is some) */
static uint8_t  *g_map;                    /* the same through the rows' LUTs: 0..15, what c2p reads */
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
static const uint8_t *g_row_lut[AH];
static ULONG     g_used[MAXB];             /* the slots each band's LUT can give */
static ULONG     g_moved[MAXB];            /* the slots the running list rewrites at each band */
static ULONG     g_sticky;                 /* slots a band rewrites even when equal (band 0's cycle slots) */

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
    cl = cop_move(cl, R_BPLCON0, (UWORD)((g_npl << 12) | 0x0200));
    cl = cop_move(cl, R_BPLCON1, 0x0000);
    cl = cop_move(cl, R_BPLCON2, 0x0024);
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
    ULONG ns = (ULONG)g_nullspr;
    for (int s = 0; s < 8; s++) {
        cl = cop_move(cl, (UWORD)(R_SPR0PTH + s * 4), (UWORD)(ns >> 16));
        cl = cop_move(cl, (UWORD)(R_SPR0PTH + s * 4 + 2), (UWORD)ns);
    }
    g_cop_col0[n] = cl + 1;
    for (int c = 0; c < NCOL; c++) cl = cop_move(cl, (UWORD)(R_COLOR00 + c * 2), g_band_col[0][c]);
    int wrapped = 0, v0 = vstart();
    for (int b = 1; b < g_nb; b++) {
        /* only the slots that differ from the band above (or that band 0's cycling changes, g_sticky). A MOVE
         * takes 4 colour clocks and the blank from the right edge ($DF) to the next picture ($40 of 227) holds
         * 16; past 16 the moves start earlier on the line above */
        ULONG m = 0; int k = 0;
        for (int c = 0; c < g_ncol; c++)
            if (g_band_col[b][c] != g_band_col[b-1][c] || ((g_sticky >> c) & 1)) { m |= 1UL << c; k++; }
        g_moved[b] = m;
        int hp = 227 + 60 - 4 * k; if (hp > 0xDF) hp = 0xDF; if (hp < 0x41) hp = 0x41;
        int line = v0 + g_band_y0[b] - 1;        /* the line above the band's first row */
        if (line >= 256 && !wrapped) { *cl++ = 0xFFDF; *cl++ = 0xFFFE; wrapped = 1; }
        *cl++ = (UWORD)(((line & 0xFF) << 8) | (hp | 1)); *cl++ = 0xFFFE;
        for (int c = 0; c < g_ncol; c++)
            if ((m >> c) & 1) cl = cop_move(cl, (UWORD)(R_COLOR00 + c * 2), g_band_col[b][c]);
    }
    *cl++ = 0xFFFF; *cl++ = 0xFFFE;              /* wait for a line that never comes */
}

/* a palette or band change: rebuild the list not running and switch to it at the next frame */
static void cop_switch(void)
{
    if (!g_cop[0]) return;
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

static void planes_of(uint8_t *set, unsigned char *pl[NPL])
{
    for (int p = 0; p < NPL; p++) pl[p] = set + (ULONG)p * PLANE_BYTES;
}

static void rdr_at_exit(void);

bool rdr_init(const platform_caps_t *caps)
{
    (void)caps;
    if (!GfxBase) return false;
    g_back = (uint8_t *)plat_alloc_fast(AW * AH);
    if (!g_back) g_back = (uint8_t *)plat_alloc_chip(AW * AH);
    g_map = (uint8_t *)plat_alloc_fast(AW * AH);
    if (!g_map) g_map = (uint8_t *)plat_alloc_chip(AW * AH);
    g_set[0] = (uint8_t *)plat_alloc_chip(SET_BYTES);
    g_set[1] = rdr_low_mem ? NULL : (uint8_t *)plat_alloc_chip(SET_BYTES);
    g_cop[0] = (UWORD *)plat_alloc_chip(COP_WORDS * sizeof(UWORD));
    g_cop[1] = (UWORD *)plat_alloc_chip(COP_WORDS * sizeof(UWORD));
    g_nullspr = (UWORD *)plat_alloc_chip(16);
    if (!g_back || !g_map || !g_set[0] || !g_cop[0] || !g_cop[1] || !g_nullspr) return false;
    memset(g_back, 0, AW * AH);
    memset(g_map, 0, AW * AH);
    memset(g_set[0], 0, SET_BYTES);
    if (g_set[1]) memset(g_set[1], 0, SET_BYTES);
    memset(g_nullspr, 0, 16);
    for (int i = 0; i < 256; i++) g_band_lut[0][i] = (uint8_t)(i & 15);   /* until the game's LUT comes */
    for (int y = 0; y < AH; y++) g_row_lut[y] = g_band_lut[0];
    g_nb = 0; g_vis = 0; g_flip = 0; g_cur = 0;
    cop_build(0); cop_build(1);
    rdr_ui_yoff = 0; rdr_ui_yscale = 1;
    g_oldview = GfxBase->ActiView;
    LoadView(NULL);
    WaitTOF(); WaitTOF();
    CUSTOM->cop1lc = (ULONG)g_cop[0];
    CUSTOM->copjmp1 = 0;
    CUSTOM->dmacon = (UWORD)(DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER);
    g_cop_frame = g_amiga_vbl;
    plat_mouse_hook_init(AW, AH);
    g_shown = 1;
    static int s_reg;
    if (!s_reg) { atexit(rdr_at_exit); s_reg = 1; }   /* any way out gives the display back before the chip pool goes */
    return true;
}

void rdr_shutdown(void)
{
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

static void map_rect(int x0, int x1, int y0, int y1);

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
    if (npl == 5 && g_shown) {
        map_rect(0, AW, 0, AH);
        unsigned char *pl[NPL]; planes_of(g_set[g_vis], pl);
        c2p_amiga_n(g_map, pl, AW, AH, PITCH, (short)g_npl);
    }
}

static void rows_from_bands(void)
{
    int nb = g_nb < 1 ? 1 : g_nb;
    for (int b = 0; b < nb; b++) {
        int r0 = b ? g_band_y0[b] : 0, r1 = (b + 1 < nb) ? g_band_y0[b + 1] : AH;
        if (r1 > AH) r1 = AH;
        for (int y = r0; y < r1; y++) g_row_lut[y] = g_band_lut[b];
        g_used[b] = lut_used(g_band_lut[b]);
    }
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

/* a colour-cycling step: band 0's colours (the map), written straight into both lists. pal16 is the game's 16
 * with its cycle slots (the top ones) turned; with 32 colours those go to the 32's cycle slots. A band below
 * that shows a turned slot without rewriting it gets a move for it (g_sticky) in a rebuilt list. */
void rdr_lowcolor_cycle(const uint8_t *pal16)
{
    if (!pal16) return;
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

void rdr_debug_info(uint32_t out[12])
{
    out[0] = (uint32_t)(uintptr_t)g_set[g_vis];
    out[1] = (uint32_t)(uintptr_t)g_cop[g_cur];
    out[2] = (uint32_t)(uintptr_t)g_back;
    for (int i = 3; i < 12; i++) out[i] = 0;
}

/* g_back -> g_map through the rows' LUTs, columns [x0, x1) of rows [y0, y1) */
static void map_rect(int x0, int x1, int y0, int y1)
{
    for (int y = y0; y < y1; y++) {
        const uint8_t *lut = g_row_lut[y], *s = g_back + (int32_t)y * AW + x0;
        uint8_t *d = g_map + (int32_t)y * AW + x0;
        for (int x = x0; x < x1; x++) *d++ = lut[*s++];
    }
}

static int target_set(void) { return (g_flip && g_set[1]) ? (g_vis ^ 1) : g_vis; }

static void present_rows(int lh)
{
    if (lh < 1) lh = 1;
    if (lh > AH) lh = AH;
    map_rect(0, AW, 0, lh);
    int t = target_set();
    unsigned char *pl[NPL]; planes_of(g_set[t], pl);
    c2p_amiga_n(g_map, pl, AW, (short)lh, PITCH, (short)g_npl);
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
    int x0 = x & ~7, x1 = (x + w + 7) & ~7;
    map_rect(x0, x1, y, y + h);
    unsigned char *pl[NPL]; planes_of(g_set[g_vis], pl);
    c2p_amiga_n_rect(g_map, AW, pl, PITCH, (short)x0, (short)y, (short)(x1 - x0), (short)h, (short)g_npl);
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
        const uint8_t *lut = g_row_lut[y], *s = chunky + (int32_t)y * cw + pan_x + (AW - 16);
        uint8_t *d = g_map + (int32_t)y * AW + (AW - 16);
        for (int i = 0; i < 16; i++) d[i] = lut[s[i]];
    }
    unsigned char *pl[NPL]; planes_of(set, pl);
    c2p_amiga_n_rect(g_map, AW, pl, PITCH, AW - 16, 0, 16, (short)lh, (short)g_npl);
}

void rdr_flip_begin(void) { if (g_set[1]) g_flip = 1; }

void rdr_flip_end(void)
{
    if (!g_flip) return;
    g_flip = 0;
    if (g_vis != 0) { memcpy(g_set[0], g_set[g_vis], SET_BYTES); WaitTOF(); g_vis = 0; cop_point(g_set[0]); }
}

void rdr_test_hscroll(int v) { (void)v; }
bool scroll_begin(const uint8_t *chunky, int cw, int ch) { (void)chunky; (void)cw; (void)ch; return false; }
void scroll_pan(int pan_x) { (void)pan_x; }
void scroll_end(void) { }

RDR_MAKE_VTABLE(ecs);
