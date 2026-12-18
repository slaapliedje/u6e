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

/* up to four routines the VERTB server calls every frame, at interrupt level (no OS calls) */
int  amiga_vbl_hook_add(void (*fn)(void));
void amiga_vbl_hook_remove(void (*fn)(void));

/* the input handler's key ring, for plat_con_getc while the game owns the screen */
int  amiga_input_installed(void);

/* the console mirror (test builds): every plat_con_puts also goes to CONSOLE.TXT beside the game */
void amiga_con_mirror(const char *s);

#endif
