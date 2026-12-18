// SPDX-License-Identifier: GPL-2.0-or-later
/* rdr_rtg.c — the Amiga graphics-card backend (Picasso96 / CyberGraphX): an 8-bit screen on the card, 256
 * colours, the counterpart of the Atari's rdr_vcard.c (docs/design/amiga_port.md). The game draws into the same
 * 8-bit chunky back buffer and presents push its rows to the card; no bitplanes, no chunky-to-planar. Chosen by
 * platform_detect (detect_amiga.c): an OCS/ECS Amiga with a card, or an AGA one with RTG.REQ. The approach follows
 * the user's OpenUA (platform/amiga/display_rtg.c, GPL-2.0-or-later, same author): stock graphics/intuition calls
 * only, so no Picasso96 or CyberGraphX headers and nothing to link.
 *
 * OS calls (named for verification; AmigaOS 3.x autodocs, LVOs negative):
 *   intuition.library v39: OpenScreenTagList (-612) an 8-bit CUSTOMSCREEN, quiet, no title bar, not draggable,
 *     exclusive; OpenWindowTagList (-606) a borderless backdrop window over it, active, right button trapped,
 *     whose SetPointer (-270) is an empty sprite (the game draws its own pointer); CloseWindow (-72),
 *     CloseScreen (-66).
 *   graphics.library v40: GetDisplayInfoData (-756, DTAG_DIMS) the mode's nominal size; the game's 320x200 sits
 *     in the middle of a bigger screen. WriteChunkyPixels (-1056) the presents (the card driver takes it as a
 *     chunky blit); LoadRGB32 (-882) the palette (a CLUT write on the card); WaitTOF (-270) the frame wait.
 * The input handler (platinput_amiga.c, priority 100, ahead of Intuition's) takes the keys and the mouse as on
 * the chipset displays, so the mouse is in the game's 320x200 pixels whatever the screen's size. */
#include <stdlib.h>
#include <string.h>
#include "render.h"
#include "platmem.h"
#include "platinput.h"
#include "amiga_sys.h"

#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/displayinfo.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>

#define RDR_BACKEND rtg
#include "render_backend.h"

struct IntuitionBase *IntuitionBase;

#define AW 320
#define AH 200

static uint8_t *g_back;                 /* chunky 320x200 (fast RAM when there is some) */
static struct Screen *g_scr;
static struct Window *g_win;
static UWORD *g_nullptr;                /* an empty pointer sprite (chip RAM) */
static int g_ox, g_oy;                  /* where the 320x200 sits on the screen */
static int g_shown;

static void rdr_at_exit(void);

bool rdr_init(const platform_caps_t *caps)
{
    (void)caps;
    ULONG mode = amiga_rtg_mode();
    if (mode == (ULONG)INVALID_ID || !GfxBase || GfxBase->LibNode.lib_Version < 40) return false;
    if (!IntuitionBase) IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    if (!IntuitionBase) return false;
    int sw = AW, sh = AH;
    struct DimensionInfo dims;
    if (GetDisplayInfoData(NULL, (APTR)&dims, sizeof dims, DTAG_DIMS, mode) > 0) {
        int w = dims.Nominal.MaxX - dims.Nominal.MinX + 1, h = dims.Nominal.MaxY - dims.Nominal.MinY + 1;
        if (w >= AW && h >= AH) { sw = w; sh = h; }
    }
    g_back = (uint8_t *)plat_alloc_fast(AW * AH);
    if (!g_back) g_back = (uint8_t *)plat_alloc_chip(AW * AH);
    g_nullptr = (UWORD *)plat_alloc_chip(6 * sizeof(UWORD));
    if (!g_back || !g_nullptr) return false;
    memset(g_back, 0, AW * AH);
    memset(g_nullptr, 0, 6 * sizeof(UWORD));
    struct TagItem st[] = {
        { SA_DisplayID, mode }, { SA_Width, (ULONG)sw }, { SA_Height, (ULONG)sh }, { SA_Depth, 8 },
        { SA_Quiet, TRUE }, { SA_ShowTitle, FALSE }, { SA_Type, CUSTOMSCREEN },
        { SA_Draggable, FALSE }, { SA_Exclusive, TRUE }, { TAG_DONE, 0 } };
    g_scr = OpenScreenTagList(NULL, st);
    if (!g_scr) {                        /* a driver that only opens its modes at their own size */
        st[1].ti_Tag = TAG_IGNORE; st[2].ti_Tag = TAG_IGNORE;
        g_scr = OpenScreenTagList(NULL, st);
    }
    if (!g_scr) return false;
    sw = g_scr->Width; sh = g_scr->Height;
    g_ox = sw > AW ? (sw - AW) / 2 : 0;
    g_oy = sh > AH ? (sh - AH) / 2 : 0;
    struct TagItem wt[] = {
        { WA_CustomScreen, (ULONG)g_scr }, { WA_Left, 0 }, { WA_Top, 0 },
        { WA_Width, (ULONG)sw }, { WA_Height, (ULONG)sh },
        { WA_Backdrop, TRUE }, { WA_Borderless, TRUE }, { WA_Activate, TRUE }, { WA_RMBTrap, TRUE },
        { WA_SimpleRefresh, TRUE }, { WA_NoCareRefresh, TRUE }, { TAG_DONE, 0 } };
    g_win = OpenWindowTagList(NULL, wt);
    if (g_win) SetPointer(g_win, g_nullptr, 1, 16, 0, 0);
    rdr_ui_yoff = 0; rdr_ui_yscale = 1;
    plat_mouse_hook_init(AW, AH);
    g_shown = 1;
    static int s_reg;
    if (!s_reg) { atexit(rdr_at_exit); s_reg = 1; }   /* any way out closes the screen before the pools go */
    return true;
}

void rdr_shutdown(void)
{
    plat_mouse_hook_shutdown();
    g_shown = 0;
    if (g_win) { ClearPointer(g_win); CloseWindow(g_win); g_win = NULL; }
    if (g_scr) { CloseScreen(g_scr); g_scr = NULL; }
    if (IntuitionBase) { CloseLibrary((struct Library *)IntuitionBase); IntuitionBase = NULL; }
}
static void rdr_at_exit(void) { if (g_shown) rdr_shutdown(); }

void rdr_get_caps(rdr_caps *o) { o->width = AW; o->height = AH; o->colors = 256; o->indexed = true; }
int  rdr_width(void)  { return AW; }
int  rdr_height(void) { return AH; }
uint8_t *rdr_backbuffer(void) { return g_back; }

int rdr_palette_deferred(void) { return 0; }
void rdr_set_palette(const uint8_t *rgb6, int n)
{
    static ULONG spec[1 + 256 * 3 + 1];
    if (!g_scr || n <= 0) return;
    if (n > 256) n = 256;
    ULONG *p = spec;
    *p++ = ((ULONG)n << 16) | 0;
    for (int i = 0; i < n * 3; i++) {
        unsigned v = rgb6[i] & 63;
        v = (v << 2) | (v >> 4);                         /* 6 bits -> 8 */
        *p++ = (ULONG)v * 0x01010101UL;                  /* LoadRGB32 wants the gun left-justified in 32 bits */
    }
    *p = 0;
    LoadRGB32(&g_scr->ViewPort, spec);
}

/* the low-colour data is for the 16- and 32-colour screens: a card shows the 256 */
void rdr_set_lowcolor(const uint8_t *pal16, const uint8_t *lut256) { (void)pal16; (void)lut256; }
void rdr_set_lowcolor_bands(int nb, const uint8_t *y0, const uint8_t *pal, const uint8_t *lut)
{ (void)nb; (void)y0; (void)pal; (void)lut; }
void rdr_lowcolor_cycle(const uint8_t *pal16) { (void)pal16; }
void rdr_set_ste_mode(int on) { (void)on; }
void rdr_prefer_truecolor(int on) { (void)on; }
int  rdr_is_ste(void) { return 0; }

void rdr_debug_info(uint32_t out[12])
{
    out[0] = (uint32_t)(uintptr_t)g_scr;
    out[1] = (uint32_t)(uintptr_t)g_win;
    out[2] = (uint32_t)(uintptr_t)g_back;
    out[3] = (uint32_t)g_ox; out[4] = (uint32_t)g_oy;
    for (int i = 5; i < 12; i++) out[i] = 0;
}

static void push(int x, int y, int w, int h)
{
    if (!g_scr || w <= 0 || h <= 0) return;
    WriteChunkyPixels(&g_scr->RastPort, (ULONG)(g_ox + x), (ULONG)(g_oy + y),
                      (ULONG)(g_ox + x + w - 1), (ULONG)(g_oy + y + h - 1),
                      g_back + (LONG)y * AW + x, AW);
}

void rdr_present(void) { push(0, 0, AW, AH); WaitTOF(); }

/* a card shows the frame 1:1 (no TT-style vertical doubling): the top `lh` rows; includes the frame wait, as on the TT */
void rdr_present_doubled(int lh)
{
    if (lh < 1) lh = 1;
    if (lh > AH) lh = AH;
    push(0, 0, AW, lh);
    WaitTOF();
}

void rdr_present_rect_doubled(int x, int y, int w, int h, int lh)
{
    if (lh > AH) lh = AH;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > AW) w = AW - x;
    if (y + h > lh) h = lh - y;
    push(x, y, w, h);
}

void rdr_present_rect(int x, int y, int w, int h) { rdr_present_rect_doubled(x, y, w, h, AH); }

/* the opening's scroll: the 320-wide window of `chunky` at pan_x into the back buffer, then the whole of it to the card */
void rdr_scroll_left16(const uint8_t *chunky, int cw, int lh, int pan_x)
{
    if (lh < 1) lh = 1;
    if (lh > AH) lh = AH;
    if (pan_x < 0) pan_x = 0;
    for (int y = 0; y < lh; y++) memcpy(g_back + (LONG)y * AW, chunky + (LONG)y * cw + pan_x, AW);
    push(0, 0, AW, lh);
}

/* one screen on the card, written straight: no flip (as rdr_vcard) */
void rdr_flip_begin(void) { }
void rdr_flip_end(void)   { }
void rdr_test_hscroll(int v) { (void)v; }
bool scroll_begin(const uint8_t *chunky, int cw, int ch) { (void)chunky; (void)cw; (void)ch; return false; }
void scroll_pan(int pan_x) { (void)pan_x; }
void scroll_end(void) { }

RDR_MAKE_VTABLE(rtg);
