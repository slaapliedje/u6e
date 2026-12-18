// SPDX-License-Identifier: GPL-2.0-or-later
/* rdr_aga.c — the Amiga AA-chipset backend (A1200/A4000): 320x200, 256 colours, 8 bitplanes
 * (docs/design/amiga_port.md). The counterpart of rdr_tt.c: the game draws into the same 8-bit
 * chunky back buffer and this backend presents it. The display approach follows the user's OpenUA
 * (platform/amiga/display_aga.c, GPL-2.0-or-later, same author); the chunky-to-planar conversion
 * is the user's MIT c2p-68k (third_party/c2p-68k).
 *
 * Hardware and OS calls (named for verification; Amiga Hardware Reference Manual + AGA notes):
 *   graphics.library LoadView(NULL) (-222) + WaitTOF (-270) x2: park the OS display; COP1LC ($DFF080)
 *     + COPJMP1 ($DFF088): run our copper list; DMACON ($DFF096): master + bitplane + copper DMA;
 *     on exit LoadView(the old view) and COP1LC = GfxBase->copinit.
 *   The copper list sets, every frame: FMODE ($1FC) = 0 (16-bit fetch, the classic DDF timing);
 *     BPLCON0 ($100) = $0210 (colour, 8 planes: BPU3 with BPU2-0 = 0); BPLCON1/2/3/4; BPL1MOD/2MOD = 0
 *     (separate contiguous planes); DIWSTRT/DIWSTOP ($08E/$090) = the 200 lines, centred 28 lines lower
 *     on PAL; DDFSTRT/DDFSTOP ($092/$094) = $38/$D0 (lores 320); BPL1PT..BPL8PT ($0E0..); SPR0PT..SPR7PT
 *     ($120..) to an empty sprite (the game draws its own pointer); then the 256 colours: 8 banks of
 *     32 COLORxx ($180..) writes, high nibbles then low nibbles (BPLCON3 bank bits 15-13, LOCT bit 9).
 *   So rdr_set_palette patches the list, and the change shows from the next frame.
 * The UI is 320x200 and so is this screen: "doubled" presents are 1:1 here (the TT doubles to 480). */
#include <stdlib.h>
#include "render.h"
#include "platmem.h"
#include "platinput.h"
#include "c2p_amiga.h"

#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <string.h>

#define RDR_BACKEND aga
#include "render_backend.h"

extern struct GfxBase *GfxBase;
#define CUSTOM ((volatile struct Custom *)0xDFF000)

#define AW 320
#define AH 200
#define PITCH (AW / 8)
#define PLANE_BYTES (PITCH * AH)
#define SET_BYTES (PLANE_BYTES * 8)

#define R_BPLCON0 0x100
#define R_BPLCON1 0x102
#define R_BPLCON2 0x104
#define R_BPLCON3 0x106
#define R_BPL1MOD 0x108
#define R_BPL2MOD 0x10A
#define R_BPLCON4 0x10C
#define R_DIWSTRT 0x08E
#define R_DIWSTOP 0x090
#define R_DDFSTRT 0x092
#define R_DDFSTOP 0x094
#define R_FMODE   0x1FC
#define R_BPL1PTH 0x0E0
#define R_SPR0PTH 0x120
#define R_COLOR00 0x180
#define COP_WORDS (2 * (12 + 16 + 16 + 8 * (2 + 64)) + 2)

static uint8_t  *g_back;                /* chunky 320x200 (fast RAM when there is some) */
static uint8_t  *g_set[2];              /* two plane sets in chip RAM */
static int       g_vis;                 /* the set on show */
static int       g_flip;                /* tear-free mode: present into the hidden set, then switch */
static UWORD    *g_cop, *g_cop_bpl, *g_cop_hi[256], *g_cop_lo[256];
static UWORD    *g_nullspr;
static struct View *g_oldview;
static int g_shown;                              /* our copper list is the one on screen */

static UWORD *cop_move(UWORD *cl, UWORD reg, UWORD val) { *cl++ = reg; *cl++ = val; return cl; }

static void cop_build(void)
{
    UWORD *cl = g_cop;
    cl = cop_move(cl, R_FMODE, 0x0000);
    cl = cop_move(cl, R_BPLCON0, 0x0210);
    cl = cop_move(cl, R_BPLCON1, 0x0000);
    cl = cop_move(cl, R_BPLCON2, 0x0024);
    cl = cop_move(cl, R_BPLCON3, 0x0000);
    cl = cop_move(cl, R_BPLCON4, 0x0011);
    cl = cop_move(cl, R_BPL1MOD, 0x0000);
    cl = cop_move(cl, R_BPL2MOD, 0x0000);
    int pal = GfxBase && (GfxBase->DisplayFlags & PAL);
    cl = cop_move(cl, R_DIWSTRT, pal ? 0x4881 : 0x2C81);
    cl = cop_move(cl, R_DIWSTOP, pal ? 0x10C1 : 0xF4C1);
    cl = cop_move(cl, R_DDFSTRT, 0x0038);
    cl = cop_move(cl, R_DDFSTOP, 0x00D0);
    g_cop_bpl = cl + 1;
    for (int p = 0; p < 8; p++) {
        cl = cop_move(cl, (UWORD)(R_BPL1PTH + p * 4), 0);
        cl = cop_move(cl, (UWORD)(R_BPL1PTH + p * 4 + 2), 0);
    }
    ULONG ns = (ULONG)g_nullspr;
    for (int s = 0; s < 8; s++) {
        cl = cop_move(cl, (UWORD)(R_SPR0PTH + s * 4), (UWORD)(ns >> 16));
        cl = cop_move(cl, (UWORD)(R_SPR0PTH + s * 4 + 2), (UWORD)ns);
    }
    for (int bank = 0; bank < 8; bank++) {
        cl = cop_move(cl, R_BPLCON3, (UWORD)(bank << 13));
        for (int c = 0; c < 32; c++) { g_cop_hi[bank * 32 + c] = cl + 1; cl = cop_move(cl, (UWORD)(R_COLOR00 + c * 2), 0); }
        cl = cop_move(cl, R_BPLCON3, (UWORD)((bank << 13) | 0x0200));
        for (int c = 0; c < 32; c++) { g_cop_lo[bank * 32 + c] = cl + 1; cl = cop_move(cl, (UWORD)(R_COLOR00 + c * 2), 0); }
    }
    *cl++ = 0xFFFF; *cl++ = 0xFFFE;          /* wait for a line that never comes */
}

static void cop_point(uint8_t *set)
{
    for (int p = 0; p < 8; p++) {
        ULONG a = (ULONG)(set + (ULONG)p * PLANE_BYTES);
        g_cop_bpl[p * 4] = (UWORD)(a >> 16);
        g_cop_bpl[p * 4 + 2] = (UWORD)a;
    }
}

static void planes_of(uint8_t *set, unsigned char *pl[8])
{
    for (int p = 0; p < 8; p++) pl[p] = set + (ULONG)p * PLANE_BYTES;
}

static void rdr_at_exit(void);

bool rdr_init(const platform_caps_t *caps)
{
    (void)caps;
    /* the AA chipset only (detect_amiga.c's test): on OCS/ECS the 8-plane list would show garbage */
    if (!GfxBase || GfxBase->LibNode.lib_Version < 39
        || !(GfxBase->ChipRevBits0 & (GFXF_AA_ALICE | GFXF_AA_LISA | GFXF_AA_MLISA))) return false;
    g_back = (uint8_t *)plat_alloc_fast(AW * AH);
    if (!g_back) g_back = (uint8_t *)plat_alloc_chip(AW * AH);
    g_set[0] = (uint8_t *)plat_alloc_chip(SET_BYTES);
    g_set[1] = rdr_low_mem ? NULL : (uint8_t *)plat_alloc_chip(SET_BYTES);
    g_cop = (UWORD *)plat_alloc_chip(COP_WORDS * sizeof(UWORD));
    g_nullspr = (UWORD *)plat_alloc_chip(16);
    if (!g_back || !g_set[0] || !g_cop || !g_nullspr) return false;
    memset(g_back, 0, AW * AH);
    memset(g_set[0], 0, SET_BYTES);
    if (g_set[1]) memset(g_set[1], 0, SET_BYTES);
    memset(g_nullspr, 0, 16);
    g_vis = 0; g_flip = 0;
    cop_build();
    cop_point(g_set[0]);
    rdr_ui_yoff = 0; rdr_ui_yscale = 1;
    g_oldview = GfxBase->ActiView;
    LoadView(NULL);
    WaitTOF(); WaitTOF();
    CUSTOM->cop1lc = (ULONG)g_cop;
    CUSTOM->copjmp1 = 0;
    CUSTOM->dmacon = (UWORD)(DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER);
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

void rdr_get_caps(rdr_caps *o) { o->width = AW; o->height = AH; o->colors = 256; o->indexed = true; }
int  rdr_width(void)  { return AW; }
int  rdr_height(void) { return AH; }
uint8_t *rdr_backbuffer(void) { return g_back; }

int rdr_palette_deferred(void) { return 0; }
void rdr_set_palette(const uint8_t *rgb6, int n)
{
    if (n > 256) n = 256;
    for (int i = 0; i < n; i++) {
        unsigned r = rgb6[i*3+0] & 63, g = rgb6[i*3+1] & 63, b = rgb6[i*3+2] & 63;
        r = (r << 2) | (r >> 4); g = (g << 2) | (g >> 4); b = (b << 2) | (b >> 4);   /* 6 bits -> 8 */
        *g_cop_hi[i] = (UWORD)(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
        *g_cop_lo[i] = (UWORD)(((r & 15) << 8) | ((g & 15) << 4) | (b & 15));
    }
}

/* the low-colour data is for the 16- and 32-colour screens: AGA shows the 256 */
void rdr_set_lowcolor(const uint8_t *pal16, const uint8_t *lut256) { (void)pal16; (void)lut256; }
void rdr_set_lowcolor_bands(int nb, const uint8_t *y0, const uint8_t *pal, const uint8_t *lut)
{ (void)nb; (void)y0; (void)pal; (void)lut; }
void rdr_lowcolor_cycle(const uint8_t *pal16) { (void)pal16; }
void rdr_set_ste_mode(int on) { (void)on; }
void rdr_prefer_truecolor(int on) { (void)on; }
int  rdr_is_ste(void) { return 0; }

void rdr_debug_info(uint32_t out[12])
{
    out[0] = (uint32_t)(uintptr_t)g_set[g_vis];
    out[1] = (uint32_t)(uintptr_t)g_cop;
    out[2] = (uint32_t)(uintptr_t)g_back;
    for (int i = 3; i < 12; i++) out[i] = 0;
}

/* the set to draw into: the hidden one while flipping, else the one on show */
static int target_set(void) { return (g_flip && g_set[1]) ? (g_vis ^ 1) : g_vis; }

static void present_rows(int lh)
{
    if (lh < 1) lh = 1;
    if (lh > AH) lh = AH;
    int t = target_set();
    unsigned char *pl[8]; planes_of(g_set[t], pl);
    c2p_amiga(g_back, pl, AW, (short)lh, PITCH);
    if (t != g_vis) { WaitTOF(); cop_point(g_set[t]); g_vis = t; }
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
    unsigned char *pl[8]; planes_of(g_set[g_vis], pl);
    c2p_amiga_rect(g_back, AW, pl, PITCH, (short)x0, (short)y, (short)(x1 - x0), (short)h);
}

void rdr_present_rect(int x, int y, int w, int h) { rdr_present_rect_doubled(x, y, w, h, AH); }

/* shift the shown planes left one 16-pixel group, then convert only the new rightmost group of
 * `chunky` (source x = pan_x + 304) */
void rdr_scroll_left16(const uint8_t *chunky, int cw, int lh, int pan_x)
{
    if (lh > AH) lh = AH;
    if (pan_x < 0) pan_x = 0;
    uint8_t *set = g_set[g_vis];
    for (int p = 0; p < 8; p++)
        for (int y = 0; y < lh; y++) {
            uint8_t *row = set + (ULONG)p * PLANE_BYTES + (ULONG)y * PITCH;
            memmove(row, row + 2, PITCH - 2);
        }
    unsigned char *pl[8]; planes_of(set, pl);
    c2p_amiga_rect(chunky + pan_x, (short)cw, pl, PITCH, AW - 16, 0, 16, (short)lh);
}

void rdr_flip_begin(void) { if (g_set[1]) g_flip = 1; }

void rdr_flip_end(void)
{
    if (!g_flip) return;
    g_flip = 0;
    if (g_vis != 0) { memcpy(g_set[0], g_set[g_vis], SET_BYTES); WaitTOF(); cop_point(g_set[0]); g_vis = 0; }
}

void rdr_test_hscroll(int v) { (void)v; }
bool scroll_begin(const uint8_t *chunky, int cw, int ch) { (void)chunky; (void)cw; (void)ch; return false; }
void scroll_pan(int pan_x) { (void)pan_x; }
void scroll_end(void) { }

RDR_MAKE_VTABLE(aga);
