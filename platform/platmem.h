// SPDX-License-Identifier: GPL-2.0-or-later
/* platmem.h — memory pools with alloc-by-INTENT (M1).
 *
 * The engine never calls a TOS allocator; it asks for memory by what the
 * memory is FOR:
 *   - plat_alloc_chip : ST-RAM, safe for the Shifter/VIDEL + DMA (screen,
 *                       sound, disk buffers).
 *   - plat_alloc_fast : Alt/TT-RAM when present (big CPU speedup), else falls
 *                       back to ST-RAM transparently.
 *   - scratch         : a bump region for per-scene churn (mark / reset).
 *
 * We grab a FEW LARGE pools up front (via Mxalloc) and sub-allocate ourselves,
 * because period TOS Malloc is unreliable with many small blocks. Allocations
 * are monotonic (bump); a SCOPED (LIFO) mark/reset frees a whole region wholesale
 * (see plat_chip_mark) so transient assets can be STREAMED — loaded off the hard
 * drive, used, and freed — instead of staying resident. See platform/CLAUDE.md.
 */
#ifndef U6E_PLATMEM_H
#define U6E_PLATMEM_H

#include <stdint.h>
#include <stdbool.h>
#include "platform.h"

typedef uint32_t plat_mark;   /* opaque scratch position */

typedef struct {
    void    *chip_base;   uint32_t chip_size,   chip_used;
    void    *fast_base;   uint32_t fast_size,   fast_used;
    void    *scratch_base; uint32_t scratch_size, scratch_used;
    uint32_t chip_peak,   fast_peak;   /* the highest *_used since boot: the low-water mark of free memory */
    bool     have_altram; /* fast pool is genuine Alt/TT-RAM, not ST-RAM       */
    bool     used_mxalloc;/* false => old GEMDOS, Malloc fallback path         */
    uint32_t phystop;     /* top of ST-RAM; addr >= this is Alt-RAM            */
} plat_mem_info_t;

/* Grab pools sized to free RAM. Returns false if the ST-RAM pool can't be
 * obtained (fatal). Safe on machines with no Alt-RAM and on pre-Mxalloc TOS. */
bool  plat_mem_init(const platform_caps_t *caps);
void  plat_mem_shutdown(void);

void *plat_alloc_chip(uint32_t n);   /* ST-RAM (chip/DMA-safe), 256-byte aligned */
void *plat_alloc_fast(uint32_t n);   /* Alt-RAM preferred, ST-RAM fallback        */
#ifdef U6E_AMIGA
void *plat_alloc_dma(uint32_t n);    /* Chip RAM only, for the custom chips: there plat_alloc_chip may overflow to Fast RAM */
#endif

plat_mark plat_scratch_mark(void);
void     *plat_scratch_alloc(uint32_t n);
void      plat_scratch_reset(plat_mark mark);

/* Scoped (LIFO) region free on the CHIP pool: mark a position, allocate transient assets after it,
 * then reset back to that mark to free them all at once. This is how transient data (e.g. the
 * front-end/intro art) is STREAMED — loaded off disk, used, then freed before the resident gameplay
 * data loads — so it never stays in RAM. On the ST the fast pool IS the chip pool, so a reset also
 * rewinds fast allocations made after the mark. Everything freed must have been allocated AFTER the
 * mark (LIFO): allocate persistent buffers first, mark, then the transient region. */
plat_mark plat_chip_mark(void);
void      plat_chip_reset(plat_mark mark);

void  plat_mem_get_info(plat_mem_info_t *out);
bool  plat_addr_is_fastram(const void *p);   /* via phystop */

#endif /* U6E_PLATMEM_H */
