// SPDX-License-Identifier: GPL-2.0-or-later
/* platmem.c — pool grab + bump sub-allocators.
 *
 * TOS calls used (named for verification):
 *   - Mxalloc(amt,mode)  : XBIOS-era GEMDOS 0x44; mode MX_STRAM/MX_TTRAM (size
 *                          query when amt == -1). Needs GEMDOS >= 0.19.
 *   - Malloc(amt)        : GEMDOS 0x48 fallback when Mxalloc absent.
 *   - Mfree(p)           : GEMDOS 0x49.
 *   - Supexec(fn)        : XBIOS 0x26, to read phystop (protected sysvar).
 * mintlib's startup already Mshrinks the TPA, so GEMDOS has free memory to
 * hand back here — we do NOT Mshrink ourselves. (Verified: Mxalloc(-1,...) at
 * startup reports several MB free.)
 */
#include "platmem.h"

#include <osbind.h>
#include <mint/ostruct.h>   /* MX_STRAM, MX_TTRAM */

/* ST-RAM left OUT of the pool for the system while the game runs. Plain TOS needs little: GEMDOS takes
 * its file and folder records from its own fixed pool and its disk buffers at boot (EmuTOS bdos/osmem.c,
 * the same design as Atari's), so the only runtime taker is mintlib's malloc behind atexit(), a hunk of
 * a few KB. A multitasking kernel (MiNT, MagiC) allocates from free memory as it runs, and a replacement
 * VDI (NVDI, EdDI, fVDI) may when the vcard backend opens its workstation: they keep the old 128 KB.
 * The 96 KB this frees on plain TOS is what lets a 4 MB ST with a hard-disk driver and an accessory
 * load a saved game (docs/design/memory_streaming.md, 2026-12-10). */
#define ST_HEADROOM_TOS (32u  * 1024u)
#define ST_HEADROOM     (128u * 1024u)
#define ALT_HEADROOM    (64u  * 1024u)
/* Scratch is carved from the FAST pool at init, when it's still empty, so it
 * permanently shrinks the fast pool available to the game (which never uses
 * scratch — only the selftest does, and only 8 KB of it). On a 4 MB-TT-RAM
 * machine the fast pool is only ~2.7 MB (the TPA also lives in TT-RAM), so an
 * over-large carve here can starve rdr_init's 150 KB backbuffer of fast RAM and
 * push it into slow ST-RAM. Keep this small; grow it only alongside an actual
 * per-scene scratch consumer AND pool headroom to spare. */
#define SCRATCH_SIZE    (16u  * 1024u)   /* 2026-12-10: was 64 KB; without Alt-RAM it came out of ST-RAM, and a
                                          * stock 4 MB TT needed those 48 KB to load a saved game */

typedef struct { uint8_t *base; uint32_t size; uint32_t off; uint32_t peak; } bump_t;   /* peak: the highest off since boot */

static bump_t  g_chip;
static bump_t  g_fast_alt;     /* used only when real Alt-RAM exists */
static bump_t *g_fast;         /* -> g_fast_alt, or -> g_chip on ST   */
static bump_t  g_scratch;
static bool    g_have_alt;
static bool    g_used_mxalloc;
static uint32_t g_phystop;

static long read_phystop(void) { return *(long *)0x42eL; }

static void *bump_alloc(bump_t *b, uint32_t n, uint32_t align)
{
    /* Align the ABSOLUTE address, not just the offset: the pool base from
     * Mxalloc is only word/paragraph aligned, so aligning the offset alone
     * leaves screen/DMA buffers mis-aligned (the shifter then mis-fetches). */
    uintptr_t base    = (uintptr_t)b->base;
    uintptr_t aligned = (base + b->off + (align - 1)) & ~(uintptr_t)(align - 1);
    uint32_t  off     = (uint32_t)(aligned - base);
    if (n == 0u || off + n > b->size) return (void *)0;   /* out of pool */
    b->off = off + n;
    if (b->off > b->peak) b->peak = b->off;
    return b->base + off;
}

/* Grab one pool of (largest-free - headroom) in the requested RAM kind.
 * Returns base (and sets *got_size) or NULL. */
static uint8_t *grab_pool(int mx_mode, uint32_t headroom, uint32_t *got_size,
                          bool use_mxalloc)
{
    long avail = use_mxalloc ? Mxalloc(-1L, mx_mode)
                             : Malloc(-1L);             /* size of largest block */
    if (avail <= 0) { *got_size = 0; return (void *)0; }

    uint32_t want = (uint32_t)avail;
    if (want <= headroom) { *got_size = 0; return (void *)0; }
    want -= headroom;

    long base = use_mxalloc ? Mxalloc((long)want, mx_mode)
                            : Malloc((long)want);
    if (base <= 0) { *got_size = 0; return (void *)0; }
    *got_size = want;
    return (uint8_t *)base;
}

bool plat_mem_init(const platform_caps_t *caps)
{
    g_used_mxalloc = caps->has_mxalloc;
    g_phystop = (uint32_t)Supexec(read_phystop);

    /* Chip pool: ST-RAM. Fatal if we can't get it. */
    static const uint32_t busy[] = { 0x4D694E54u /* MiNT */, 0x4D616758u /* MagX */,
                                     0x4E564449u /* NVDI */, 0x45644449u /* EdDI */, 0x66564449u /* fVDI */ };
    uint32_t headroom = ST_HEADROOM_TOS;
    for (unsigned i = 0; i < sizeof busy / sizeof busy[0]; i++)
        if (plat_cookie(busy[i], (uint32_t *)0)) headroom = ST_HEADROOM;
    g_chip.base = grab_pool(MX_STRAM, headroom, &g_chip.size, g_used_mxalloc);
    g_chip.off  = 0;
    if (!g_chip.base) return false;

    /* Fast pool: prefer genuine Alt/TT-RAM. */
    g_have_alt = false;
    if (g_used_mxalloc) {
        g_fast_alt.base = grab_pool(MX_TTRAM, ALT_HEADROOM, &g_fast_alt.size, true);
        g_fast_alt.off  = 0;
        if (g_fast_alt.base) g_have_alt = true;
    }
    g_fast = g_have_alt ? &g_fast_alt : &g_chip;   /* fall back to ST-RAM pool */

    /* Scratch: carve a fixed region out of the fast pool. */
    uint32_t sc = SCRATCH_SIZE;
    if (sc > g_fast->size - g_fast->off) sc = (g_fast->size - g_fast->off) / 2u;
    g_scratch.base = bump_alloc(g_fast, sc, 16u);
    g_scratch.size = g_scratch.base ? sc : 0u;
    g_scratch.off  = 0;
    return true;
}

void plat_mem_shutdown(void)
{
    if (g_chip.base)     { Mfree((void *)g_chip.base);     g_chip.base = 0; }
    if (g_fast_alt.base) { Mfree((void *)g_fast_alt.base); g_fast_alt.base = 0; }
    g_fast = 0;
}

void *plat_alloc_chip(uint32_t n) { return bump_alloc(&g_chip, n, 256u); }
void *plat_alloc_fast(uint32_t n) { return bump_alloc(g_fast,  n, 16u);  }

plat_mark plat_scratch_mark(void)          { return g_scratch.off; }
void     *plat_scratch_alloc(uint32_t n)   { return bump_alloc(&g_scratch, n, 16u); }
void      plat_scratch_reset(plat_mark m)  { if (m <= g_scratch.size) g_scratch.off = m; }

/* Scoped (LIFO) region free on the chip pool — the streaming primitive (see platmem.h). */
plat_mark plat_chip_mark(void)             { return g_chip.off; }
void      plat_chip_reset(plat_mark m)     { if (m <= g_chip.size) g_chip.off = m; }

bool plat_addr_is_fastram(const void *p)
{
    return (uint32_t)(uintptr_t)p >= g_phystop;
}

void plat_mem_get_info(plat_mem_info_t *out)
{
    out->chip_base    = g_chip.base;     out->chip_size    = g_chip.size;     out->chip_used    = g_chip.off;
    out->fast_base    = g_fast->base;    out->fast_size    = g_fast->size;    out->fast_used    = g_fast->off;
    out->scratch_base = g_scratch.base;  out->scratch_size = g_scratch.size;  out->scratch_used = g_scratch.off;
    out->chip_peak    = g_chip.peak;     out->fast_peak    = g_fast->peak;
    out->have_altram  = g_have_alt;
    out->used_mxalloc = g_used_mxalloc;
    out->phystop      = g_phystop;
}
