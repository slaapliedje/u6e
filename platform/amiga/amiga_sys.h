// SPDX-License-Identifier: GPL-2.0-or-later
/* amiga_sys.h — what the Amiga platform files share among themselves (docs/design/amiga_port.md).
 * Not seen by the engine or the game shell: they go through the platform headers as on the Atari. */
#ifndef U6E_AMIGA_SYS_H
#define U6E_AMIGA_SYS_H

#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <stdint.h>

extern struct GfxBase *GfxBase;          /* graphics.library, opened at startup (platos_amiga.c) */
extern volatile ULONG g_amiga_vbl;       /* vertical blanks since startup (the VERTB server) */
extern ULONG g_amiga_eclock_hz;          /* the E clock: 709379 Hz PAL, 715909 NTSC (ReadEClock) */

/* the display (detect_amiga.c): the chipset's own class (VIDEO_AGA or VIDEO_ECS, platform.h), and the 8-bit
 * mode of a graphics card (INVALID_ID when there is none) */
int   amiga_native_video(void);
ULONG amiga_rtg_mode(void);

/* up to four routines the VERTB server calls every frame, at interrupt level (no OS calls) */
int  amiga_vbl_hook_add(void (*fn)(void));
void amiga_vbl_hook_remove(void (*fn)(void));

/* the input handler's key ring, for plat_con_getc while the game owns the screen */
int  amiga_input_installed(void);

/* the console mirror (test builds): every plat_con_puts also goes to CONSOLE.TXT beside the game */
void amiga_con_mirror(const char *s);

/* Paula (platdma_amiga.c, platpsg_amiga.c): the clock (3546895 Hz PAL, 3579545 NTSC); AUD0/AUD1 belong to the
 * DMA-sound layer while a song plays (amiga_paula_dma01), and amiga_paula_gen01 counts each time it takes or gives
 * them back, so the PSG layer knows to program them afresh before it uses them again */
ULONG amiga_paula_hz(void);
extern volatile int amiga_paula_dma01;
extern volatile unsigned amiga_paula_gen01;

#endif
