// SPDX-License-Identifier: GPL-2.0-or-later
/* platos.h — the game shell's few direct operating-system services, named by intent.
 *
 * render/gamedemo.c used to call TOS itself for these. On the Atari each one is still the TOS
 * call, inline, so the Atari programs compile to the same code; the Amiga build supplies them
 * from platform/amiga/ (docs/design/amiga_port.md).
 *
 * TOS calls (named for verification):
 *   Cconws  GEMDOS 0x09   Crawcin GEMDOS 0x07   Dsetdrv GEMDOS 0x0E   Dsetpath GEMDOS 0x3B
 *   Dgetpath GEMDOS 0x47  Malloc(-1) GEMDOS 0x48 (the largest free block)
 *   Pexec mode 0 GEMDOS 0x4B   Pterm0 GEMDOS 0x00
 *   Vsync XBIOS 37        Supexec XBIOS 38
 */
#ifndef U6E_PLATOS_H
#define U6E_PLATOS_H

#ifdef U6E_AMIGA

void plat_con_puts(const char *s);          /* text to the console (and the test log)         */
long plat_con_getc(void);                   /* wait for a key: ASCII in bits 0-7               */
void plat_vsync(void);                      /* wait for the next vertical blank                */
long plat_super(long (*fn)(void));          /* run fn where the hardware answers               */
void plat_set_drive(int d);                 /* 0 = A: ... (no meaning on the Amiga: a no-op)   */
void plat_set_path(const char *path);       /* change the current directory                   */
void plat_get_path(char *buf);              /* the current directory (80 bytes)               */
long plat_mem_largest(void);                /* the largest free block, bytes                  */
long plat_exec(const char *cmd, const char *tail);  /* run a program and wait for it          */
void plat_exit(void) __attribute__((noreturn));      /* quit at once                           */

#else

#include <osbind.h>

/* macros, not inline functions: they expand to exactly the calls gamedemo.c used to make, so the
 * Atari programs compile byte for byte as before (inline wrappers shifted GCC's other choices) */
#define plat_con_puts(s)      Cconws(s)
#define plat_con_getc()       Crawcin()
#define plat_vsync()          Vsync()
#define plat_super(fn)        Supexec(fn)
#define plat_set_drive(d)     Dsetdrv((short)(d))
#define plat_set_path(path)   Dsetpath(path)
#define plat_get_path(buf)    Dgetpath((buf), 0)
#define plat_mem_largest()    ((long)Malloc(-1L))
#define plat_exec(cmd, tail)  Pexec(0, (cmd), (tail), NULL)
#define plat_exit()           Pterm0()

#endif
#endif /* U6E_PLATOS_H */
