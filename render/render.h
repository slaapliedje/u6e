// SPDX-License-Identifier: GPL-2.0-or-later
/* render.h — platform-agnostic renderer interface (M3).
 *
 * The engine talks ONLY to this interface; all video-hardware divergence lives
 * in the backends (render/rdr_*.c). The canonical internal surface is an 8-bit
 * indexed (chunky) backbuffer; per-target present converts it to the screen's
 * real layout (e.g. interleaved bitplanes on the TT/Falcon shifter).
 *
 * Per project rules: VDI/XBIOS only for capability discovery / mode set /
 * palette / present — never per-tile blits (those go into the backbuffer).
 */
#ifndef U6E_RENDER_H
#define U6E_RENDER_H

#include <stdint.h>
#include <stdbool.h>
#include "platform.h"

typedef struct {
    int  width, height;   /* backbuffer / visible size in pixels */
    int  colors;          /* 256 for the M3 backend              */
    bool indexed;         /* true = palette-based                */
} rdr_caps;

/* Detect the target, set a 256-color mode, allocate screen (ST-RAM) + chunky
 * backbuffer. Returns false if no supported backend for this machine. Saves the
 * prior video state for rdr_shutdown(). */
bool     rdr_init(const platform_caps_t *caps);
void     rdr_shutdown(void);                 /* restore prior video mode */

void     rdr_get_caps(rdr_caps *out);
int      rdr_width(void);
int      rdr_height(void);
uint8_t *rdr_backbuffer(void);               /* chunky 8-bit, width*height */

/* rgb6 = n*3 bytes, 6-bit-per-channel (U6 palette format). */
void     rdr_set_palette(const uint8_t *rgb6, int n);
/* 1 if a palette change is NOT visible until the next present (the Falcon 16-bit truecolor
 * present expands indices through a LUT at present time — no hardware CLUT). Palette-only
 * effects (fades, colour cycling) must re-present the affected area on such backends. */
int      rdr_palette_deferred(void);

/* SHIFTER (16-colour) backend only: hand it the host-quantised low-colour data from the pack
 * (U6WW, docs/design/palette_lowcolor.md). pal16 = 16 x {r,g,b} as ST 3-bit levels (0..7);
 * lut256 = a 256->16 index map. The backend loads pal16 into the 16 hardware colour registers
 * and LUT-maps the 8-bit backbuffer at present. No-op on 256-colour backends (TT/Falcon/vcard,
 * which show all 256 VGA colours). Call once after loading the pack, before presenting. */
void     rdr_set_lowcolor(const uint8_t *pal16, const uint8_t *lut256);

/* SHIFTER band rasters (M7 "cheat past 16 colours"): install `nb` horizontal bands, each with
 * its OWN 16-colour palette (3-bit levels) + 256->16 LUT. y0[i] = first display row of band i
 * (ascending; y0[0] MUST be 0). pal = nb*48 bytes (16 x {r,g,b} per band), lut = nb*256 bytes.
 * The backend LUT-maps each row with its band's LUT at present, and reloads the shifter palette
 * at each band boundary via a Timer-B raster interrupt — so the frame shows up to nb*16 colours.
 * nb<=1 disables the raster (falls back to the single rdr_set_lowcolor palette). No-op on the
 * 256-colour backends. Timer-B counts DE (display-enable) events; see docs/design/palette_lowcolor.md. */
void     rdr_set_lowcolor_bands(int nb, const uint8_t *y0, const uint8_t *pal, const uint8_t *lut);

/* SHIFTER colour cycling (M7): re-push the 16 hardware colour registers from pal16 (16 x {r,g,b}
 * 3-bit levels) WITHOUT re-c2p'ing the backbuffer — the shifter re-reads the CLUT, so rotating a
 * few reserved slots animates fire/water for free. Updates band 0 (the map) too when a band raster
 * is active. Cheap (16 register writes); call each cycle tick. No-op on 256-colour backends. */
void     rdr_lowcolor_cycle(const uint8_t *pal16);

/* STE 4096-colour mode (M7): on an STE the shifter has 4 bits/channel (vs the ST's 3). When enabled,
 * the shifter backend interprets the pal16 arrays it is given as 4-bit levels (0..15) and packs the
 * STE register format; the engine passes the pack's U6WS 4-bit palettes instead of the 3-bit ones.
 * rdr_is_ste() lets the engine choose which palette array to hand over. No-op on TT/Falcon. */
void     rdr_set_ste_mode(int on);
int      rdr_is_ste(void);

/* TRUECOLOR present (M8): request a 16-bit direct-colour present mode instead of the indexed
 * default. Call BEFORE rdr_init (it selects the video mode). The backbuffer stays 8-bit indexed;
 * the backend expands each pixel through the palette to 16-bit RGB565 at present (no hardware
 * CLUT). Only the Falcon VIDEL backend honours this today (mode BPS16); the indexed backends
 * (ST shifter / TT) are no-ops and stay indexed. For U6's 256-colour art this is lossless-equal to
 * the indexed path — it exists to complete the hardware matrix + de-risk the direct-colour present
 * shared with the graphics-card backend. */
void     rdr_prefer_truecolor(int on);

/* Physical-cursor -> logical-UI map. The active backend's rdr_init sets these so a line-A mouse
 * (x,y) in physical screen space maps to the 320x200 UI: ui_y = (phys_y - rdr_ui_yoff)/rdr_ui_yscale,
 * ui_x = phys_x. Defaults (0,1) = identity (plain ST). Read by the front-end mouse handlers. */
extern int rdr_ui_yoff, rdr_ui_yscale;

/* Convert the backbuffer to the screen's native layout and display it. */
/* 1 = the RAM is tight (set by the caller before rdr_init): a backend skips its optional buffers (TT: the second
 * screen for tear-free flips), leaving the room to the game data and the save template. */
extern int rdr_low_mem;
void     rdr_present(void);

/* Present only a sub-rectangle (x and w MUST be multiples of 16). This is the
 * key perf lever: a windowed map redraws just its region, not the whole screen. */
void     rdr_present_rect(int x, int y, int w, int h);

/* Present the top `lh`-row (320 x lh) region of the backbuffer, scaled 2x
 * vertically and vertically centred, into the (taller) physical screen with
 * black bands. Used on TT-low (320x480) to show the 320x200 UI at a sensible
 * size instead of a small letterboxed band. */
void     rdr_present_doubled(int lh);

/* Double-buffered (tear-free) present: between rdr_flip_begin/end, rdr_present_doubled draws
 * into a hidden buffer and flips the video base at the frame boundary — no visible c2p tear.
 * For full-screen animation like the intro. Outside this pair, presents are single-buffered. */
void     rdr_flip_begin(void);
void     rdr_flip_end(void);

/* LINCHPIN TEST (TT backend): write the STE $FF8265 horizontal fine-scroll register.
 * If TT-low honours it the image shifts left v (0..15) px. Gates the HW-scroll design. */
void     rdr_test_hscroll(int v);

/* HARDWARE HORIZONTAL SCROLL: c2p a cw x ch chunky frame into a wide planar buffer once,
 * then pan it with the video hardware (base-address + fine-scroll), no per-frame c2p.
 * scroll_begin returns false if unsupported/too big (caller falls back to CPU scroll). */
bool     scroll_begin(const uint8_t *chunky, int cw, int ch);
void     scroll_pan(int pan_x);   /* absolute horizontal offset, 0 .. (cw-320) */
void     scroll_end(void);        /* restore normal full-screen video */

/* Like rdr_present_doubled, but only the sub-rectangle [x,x+w) x [y,y+h) of the
 * backbuffer (logical coords; x and w MUST be multiples of 16). The perf lever for
 * animation/movement: present just the map window, not the whole doubled screen.
 * No Vsync (caller batches). */
void     rdr_present_rect_doubled(int x, int y, int w, int h, int lh);

/* INCREMENTAL horizontal scroll (CPU, no HW scroll): the visible screen currently shows the
 * `lh`-row 320-wide window of `chunky` (cw wide) at source-x = pan_x-16. Shift the displayed
 * image LEFT by 16 px (one c2p group) in place, then c2p only the newly-revealed rightmost
 * 16-px column from `chunky` at source-x = pan_x. ~1/20 the c2p of a full present per step.
 * The caller establishes the pan_x=0 baseline with a full present, then calls this for
 * pan_x = 16, 32, ... Single-buffer (writes the visible screen); no Vsync (caller paces). */
void     rdr_scroll_left16(const uint8_t *chunky, int cw, int lh, int pan_x);

/* NATIVE-PLANAR compose (ST shifter only; docs/design/native-planar-st.md). The engine keeps its
 * shared chunky compose logic and drives WHICH cells change; the renderer owns the planar buffers +
 * the 256->16 LUT and composites/present directly in ST-low planar, deleting the per-frame c2p.
 * PREDIM-only. Declared here but only defined in rdr_st.c (guard engine calls with HAVE_RDR_ST). */
void     rdr_pstatic_rebuild(const uint8_t *dimmed, int cstride);       /* c2p all 176 rows -> g_pdimmed */
void     rdr_pstatic_cell(const uint8_t *dimmed, int cstride, int vx, int vy); /* c2p one dirty cell */
void     rdr_pstatic_shift(int dx, int dy);                             /* planar shift g_pdimmed (cells) */
void     rdr_pframe_begin(void);                                        /* g_ptmp = g_pdimmed (static), full copy */
void     rdr_ptmp_restore(const uint8_t *dmask);                        /* idle: g_ptmp[cell]=g_pdimmed[cell] for masked cells only */
void     rdr_pframe_end(void);                                          /* drain queued dynamic blits -> g_ptmp (Blitter) */
void     rdr_pfray_tile(int32_t key, const uint8_t *tile, int x, int y);       /* the frayed border over g_ptmp at map px (x,y), clipped */
/* tile NULL: the renderer asks fn(key) for the chunky pixels, and only when its planar cache misses (the
 * ST's 4-bit tiles cost a decode to read; the border is cached nearly always) */
void     rdr_planar_set_src(const uint8_t *(*fn)(int32_t key));
void     rdr_pdyn_cell(int32_t key, const uint8_t *dimmed_tile, int vx, int vy); /* planar dynamic blit -> g_ptmp */
void     rdr_pstatic_blit(int32_t key, const uint8_t *dimmed_tile, int vx, int vy); /* planar static blit -> g_pdimmed (4c) */
int      rdr_pdissolve_begin(void);                                     /* the view changes pixel by pixel (moongates.md §6) */
void     rdr_pdissolve_end(int to_black);
void     rdr_ppresent(void);                                            /* shifted planar copy -> screen */
void     rdr_ppresent_offset(int dx, int dy);                           /* the same, moved: screen p shows composite p+(dx,dy) (ST) */
void     rdr_planar_geom(int ox, int x0, int x1, int y0, int y1);       /* where the planar map shows (ST; gamedemo g_mo, g_mx0..g_my1) */
void     rdr_present_diff(void);                                        /* c2p only the groups changed since the last present (ST) */
void     rdr_present_diff_pmap(void);                                   /* the same, leaving the planar map window alone (ST) */
void     rdr_portrait_lines(int x, int y0, int w, int n, const uint8_t *lutp, const uint8_t *lv); /* ST, OCS/ECS: 4 colours per portrait row (palette_lowcolor.md) */
void     rdr_pal_hold(void);            /* ST, OCS/ECS: the colours set from here on are shown at rdr_pal_commit, with the new picture */
int      rdr_pal_begin(void);           /* ST, OCS/ECS: before that picture's present: 1 = held (rdr_pal_commit ends it) */
void     rdr_pal_commit(void);
void     rdr_portrait_tail(int nb, const uint8_t *y0, const uint8_t *pal, const uint8_t *lut);    /* ST, OCS/ECS: the game's bands below the portrait */
void     rdr_pfray_ring(int32_t key, const uint8_t *(*src)(int32_t key));   /* the whole ring of it at once: tile t's cache key is key|t, src its picture */
void     rdr_pcell_save(int vx, int vy, uint16_t *buf);           /* ST: one 16x16 cell of the planar map (64 words) */
void     rdr_pcell_restore(int vx, int vy, const uint16_t *buf);
int      rdr_native_planar_ok(void);   /* 1 = ST map uses a single LUT (no band raster) -> planar OK */
int      rdr_planar_take_dirty(void);  /* 1 (once) after a LUT change -> caller must rebuild the planar static */
/* the front end's scenes in planes (planar_sprite.h): the stage's memory, a picture's size and convert, drawing it into the stage
 * within cx0..cx1, cy0..cy1 (rdr_ps_opaque: one that covers the part, whole groups), and showing a part of the stage */
void     rdr_ps_stage(uint16_t *mem);                          /* 32,000 bytes: 200 rows of 20 groups of 4 plane words */
void     rdr_ps_lut(const uint8_t *lut);                       /* the 256 -> 16 table the converts and fills use */
int32_t  rdr_ps_size(int w, int h, int opaque);
void     rdr_ps_make(uint16_t *out, const uint8_t *pix, int stride, int w, int h, int opaque);
void     rdr_ps_opaque(const uint16_t *p, int w, int h, int x, int y, int cx0, int cy0, int cx1, int cy1);
void     rdr_ps_draw(const uint16_t *p, int w, int h, int x, int y, int cx0, int cy0, int cx1, int cy1);
void     rdr_ps_small(const uint16_t *p, int h, int x, int y, int cx0, int cy0, int cx1, int cy1);   /* one with holes, at most 16 wide; cx0, cx1 whole groups */
void     rdr_ps_fill(int x0, int y0, int x1, int y1, int col);
void     rdr_ps_show(int x0, int y0, int x1, int y1);
void     rdr_ps_dots(const uint16_t *pos, int n);              /* single pixels of the stage to the screen: n places (y*64+x) of a 64x64 tile, in every
                                                                 tile of the screen, each row of tiles 23 further left */
/* planar mouse cursor: drawn straight into the planar screen (save-under), for the native-planar path
 * where the present reads g_ptmp not the chunky backbuffer. curpix = w x h chunky, 255 = transparent. */
void     rdr_pcursor_show(const uint8_t *curpix, int w, int h, int ox, int oy);
void     rdr_pcursor_place(const uint8_t *curpix, int w, int h, int ox, int oy);   /* show unless already there (ST) */
void     rdr_pcursor_auto(int on, int hx, int hy);   /* the VBL moves the shown pointer to the mouse (hotspot hx,hy) (ST) */
void     rdr_pcursor_hide(void);        /* restore the pixels under the cursor */
void     rdr_pcursor_invalidate(void);  /* forget the save-under (after a full present erased it) */

/* Diagnostic: out[0]=Physbase, [1]=Logbase, [2]=our screen, [3]=EgetShift/VsetMode,
 * [4]=Getrez/VgetMonitor, [5]=our screen byte size, [6]/[7] backend-specific (Falcon: requested
 * mode|truecolor, init recovery flags; [8..11] raw VIDEL SPSHIFT/(STSHIFT<<8|montype)/linewidth/base).
 * Backends that don't use [6..11] leave them 0. */
void     rdr_debug_info(uint32_t out[12]);

/* Which backend the runtime dispatcher (render.c) selected: 0=ST/STE shifter, 1=TT, 2=Falcon,
 * 3=graphics-card/VDI, 4=Amiga AGA, 5=Amiga OCS/ECS, 6=Amiga graphics card, -1=none yet. Valid after rdr_init (or the first
 * rdr_prefer_truecolor). */
int      rdr_active_backend(void);

#ifdef HAVE_RDR_ECS
/* Amiga OCS/ECS (rdr_ecs.c): the converter's 32-colour file (U6ECS.PAK). While the game's own palette (its LUT
 * game_lut) or bands (band_lut) are up, the ECS display shows the file's 32 colours in their place. d stays
 * the caller's (keep it for the run). */
void     rdr_ecs32_data(const uint8_t *d, int32_t n, const uint8_t *game_lut, const uint8_t *band_lut);
/* source colour c as the game's screen shows it with those 32 (its top band), 4-bit levels; 0 = the 16 are in use */
int      rdr_ecs32_rgb(int c, uint8_t rgb[3]);
/* 1 = this OCS/ECS display draws the map planar (native-planar-st.md), as the ST does: on a 68000, in the ST's 16
 * colours (the 32-colour file is not used there). The pointer is then a hardware sprite. */
int      rdr_ecs_planar(void);
#endif

#endif
