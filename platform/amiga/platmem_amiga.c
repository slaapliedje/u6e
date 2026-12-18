// SPDX-License-Identifier: GPL-2.0-or-later
/* platmem_amiga.c — the memory pools on the Amiga: the twin of platform/platmem.c
 * (docs/design/amiga_port.md). The same two bump pools by intent:
 *   chip : Chip RAM, what the custom chips can reach (display, Paula's sound ring)
 *   fast : Fast RAM when the machine has it, else the chip pool
 * plus the small scratch region carved from the fast pool.
 *
 * exec.library calls (named for verification):
 *   AvailMem (-216) with MEMF_LARGEST: the largest free block of a kind;
 *   AllocMem (-198) / FreeMem (-210): the pools themselves.
 * AmigaOS keeps running beside the game (dos.library does the file work), and it allocates as it
 * runs, so each pool leaves headroom behind it. Nothing frees a program's memory at exit on the Amiga,
 * so the pools go back with an atexit handler (platos_amiga.c closes the system after it). */
#include "platmem.h"

#include <exec/memory.h>
#include <proto/exec.h>
#include <stdlib.h>

#define CHIP_HEADROOM (128u * 1024u)   /* the OS's own chip needs: dos buffers, the shell's window */
#define FAST_HEADROOM (128u * 1024u)
#define SCRATCH_SIZE  (16u  * 1024u)

typedef struct { uint8_t *base; uint32_t size; uint32_t off; uint32_t peak; } bump_t;

static bump_t  g_chip, g_fast_alt, g_scratch;
static bump_t *g_fast;
static bool    g_have_alt;

static void *bump_alloc(bump_t *b, uint32_t n, uint32_t align)
{
    uintptr_t base    = (uintptr_t)b->base;
    uintptr_t aligned = (base + b->off + (align - 1)) & ~(uintptr_t)(align - 1);
    uint32_t  off     = (uint32_t)(aligned - base);
    if (n == 0u || off + n > b->size) return (void *)0;
    b->off = off + n;
    if (b->off > b->peak) b->peak = b->off;
    return b->base + off;
}

static uint8_t *grab_pool(ULONG kind, uint32_t headroom, uint32_t *got)
{
    ULONG avail = AvailMem(kind | MEMF_LARGEST);
    *got = 0;
    if (avail <= headroom + 64u * 1024u) return (uint8_t *)0;
    uint32_t want = (uint32_t)(avail - headroom) & ~15u;
    uint8_t *p = (uint8_t *)AllocMem(want, kind);
    if (p) *got = want;
    return p;
}

bool plat_mem_init(const platform_caps_t *caps)
{
    (void)caps;
    g_fast_alt.base = grab_pool(MEMF_FAST, FAST_HEADROOM, &g_fast_alt.size);
    g_have_alt = g_fast_alt.base != 0;
    g_chip.base = grab_pool(MEMF_CHIP, CHIP_HEADROOM, &g_chip.size);
    if (!g_chip.base) return false;
    static int s_reg;
    if (!s_reg) { atexit(plat_mem_shutdown); s_reg = 1; }   /* AmigaOS frees nothing for us at exit (TOS does); registered
                                                            before the display and sound, so it runs after their handlers */
    g_fast = g_have_alt ? &g_fast_alt : &g_chip;
    uint32_t sc = SCRATCH_SIZE;
    if (sc > g_fast->size - g_fast->off) sc = (g_fast->size - g_fast->off) / 2u;
    g_scratch.base = bump_alloc(g_fast, sc, 16u);
    g_scratch.size = g_scratch.base ? sc : 0u;
    return true;
}

void plat_mem_shutdown(void)
{
    if (g_chip.base)     { FreeMem(g_chip.base, g_chip.size);         g_chip.base = 0; }
    if (g_fast_alt.base) { FreeMem(g_fast_alt.base, g_fast_alt.size); g_fast_alt.base = 0; }
    g_fast = 0;
}

void *plat_alloc_chip(uint32_t n) { return bump_alloc(&g_chip, n, 256u); }
void *plat_alloc_fast(uint32_t n) { return bump_alloc(g_fast,  n, 16u);  }

plat_mark plat_scratch_mark(void)          { return g_scratch.off; }
void     *plat_scratch_alloc(uint32_t n)   { return bump_alloc(&g_scratch, n, 16u); }
void      plat_scratch_reset(plat_mark m)  { if (m <= g_scratch.size) g_scratch.off = m; }
plat_mark plat_chip_mark(void)             { return g_chip.off; }
void      plat_chip_reset(plat_mark m)     { if (m <= g_chip.size) g_chip.off = m; }

/* the fast pool's own range: TypeOfMem would also do, but the pool is the only fast memory we use */
bool plat_addr_is_fastram(const void *p)
{
    uintptr_t a = (uintptr_t)p, b = (uintptr_t)g_fast_alt.base;
    return g_have_alt && a >= b && a < b + g_fast_alt.size;
}

void plat_mem_get_info(plat_mem_info_t *out)
{
    out->chip_base    = g_chip.base;     out->chip_size    = g_chip.size;     out->chip_used    = g_chip.off;
    out->fast_base    = g_fast->base;    out->fast_size    = g_fast->size;    out->fast_used    = g_fast->off;
    out->scratch_base = g_scratch.base;  out->scratch_size = g_scratch.size;  out->scratch_used = g_scratch.off;
    out->chip_peak    = g_chip.peak;     out->fast_peak    = g_fast->peak;
    out->have_altram  = g_have_alt;
    out->used_mxalloc = true;
    out->phystop      = 0;
}
