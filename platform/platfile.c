// SPDX-License-Identifier: GPL-2.0-or-later
/* platfile.c — GEMDOS file I/O.
 *
 * TOS calls used (named for verification):
 *   Fopen 0x3D, Fcreate 0x3C, Fclose 0x3E, Fread 0x3F, Fwrite 0x40, Fseek 0x42; BIOS Drvmap 0x0A.
 *
 * Two transfers go through a fixed ST-RAM buffer (g_bounce; `static`, so program BSS in ST-RAM, no pool, no init order):
 *
 * - to or from Alt/TT-RAM: GEMDOS disk transfers DMA into chip (ST) RAM, so a direct one is unsafe on older TOS;
 * - any whose whole sectors would fall on an ODD address. GEMDOS copies the part before a sector boundary and passes
 *   the whole sectors straight to the disk driver, at (buffer - file position) mod 2; the ST's DMA address has no bit 0.
 *   HDDRIVER copes. P. Putnik's driver (V1.05 demo, 2020) does not: the data went over low memory and the driver
 *   itself, and all three games bombed as the opening loaded (2026-12-24, on an emulated Mega STe). Here such a
 *   transfer starts at the buffer's odd byte, so the sectors land even.
 */
#include "platfile.h"
#include "platmem.h"   /* plat_addr_is_fastram, plat_alloc_* */

#include <osbind.h>
#include <string.h>

#define BOUNCE_SIZE  (16u * 1024u)
static uint16_t g_bounce_w[BOUNCE_SIZE / 2 + 1];   /* ST-RAM (BSS) DMA bounce buffer; words, so it is even */
#define g_bounce ((uint8_t *)g_bounce_w)

/* where a transfer of len bytes at the file's position must go through the bounce buffer: 0 or 1, its first byte there
 * (so whole sectors land even); -1: straight to p. Below a sector nothing goes straight to the driver. */
static int bounce_at(plat_file f, const void *p, int32_t len)
{
    int fast = plat_addr_is_fastram(p);
    if (!fast && len < 512) return -1;
    long pos = Fseek(0L, (short)f, PLAT_SEEK_CUR);
    if (pos < 0) pos = 0;
    return fast || ((pos ^ (long)p) & 1) ? (int)(pos & 1) : -1;
}

plat_file plat_fopen(const char *path, int mode)
{
    long h = Fopen(path, (short)mode);
    return (h < 0) ? PLAT_BADFILE : (plat_file)h;
}

plat_file plat_fcreate(const char *path)
{
    long h = Fcreate(path, 0);   /* attr 0 = normal file */
    return (h < 0) ? PLAT_BADFILE : (plat_file)h;
}

int plat_fclose(plat_file f) { return (int)Fclose((short)f); }

int32_t plat_fread(plat_file f, void *dst, int32_t len)
{
    int odd = bounce_at(f, dst, len);
    if (odd < 0) return (int32_t)Fread((short)f, (long)len, dst);

    uint8_t *out = (uint8_t *)dst;
    int32_t total = 0;
    while (len > 0) {
        int32_t chunk = (len < (int32_t)BOUNCE_SIZE) ? len : (int32_t)BOUNCE_SIZE;
        long got = Fread((short)f, (long)chunk, g_bounce + odd);
        if (got < 0) return (int32_t)got;      /* GEMDOS error */
        if (got == 0) break;                    /* EOF */
        memcpy(out, g_bounce + odd, (size_t)got);     /* (was a byte loop: a 1.8 MB read into TT-RAM took seconds) */
        out   += got;
        total += (int32_t)got;
        len   -= (int32_t)got;
        if (got < chunk) break;                 /* short read => EOF */
    }
    return total;
}

int32_t plat_fwrite(plat_file f, const void *src, int32_t len)
{
    int odd = bounce_at(f, src, len);
    if (odd < 0) return (int32_t)Fwrite((short)f, (long)len, src);

    const uint8_t *in = (const uint8_t *)src;
    int32_t total = 0;
    while (len > 0) {
        int32_t chunk = (len < (int32_t)BOUNCE_SIZE) ? len : (int32_t)BOUNCE_SIZE;
        memcpy(g_bounce + odd, in, (size_t)chunk);
        long put = Fwrite((short)f, (long)chunk, g_bounce + odd);
        if (put < 0) return (int32_t)put;
        in    += put;
        total += (int32_t)put;
        len   -= (int32_t)put;
        if (put < chunk) break;
    }
    return total;
}

int32_t plat_fseek(plat_file f, int32_t off, int whence)
{
    return (int32_t)Fseek((long)off, (short)f, (short)whence);
}

int32_t plat_fsize(plat_file f)
{
    int32_t cur = (int32_t)Fseek(0L,  (short)f, PLAT_SEEK_CUR);
    int32_t end = (int32_t)Fseek(0L,  (short)f, PLAT_SEEK_END);
    (void)Fseek((long)cur, (short)f, PLAT_SEEK_SET);   /* restore */
    return end;
}

void *plat_load_file(const char *path, bool fast, int32_t *out_len)
{
    if (out_len) *out_len = 0;

    plat_file f = plat_fopen(path, PLAT_RDONLY);
    if (f == PLAT_BADFILE) return (void *)0;

    int32_t size = plat_fsize(f);
    if (size <= 0) { plat_fclose(f); return (void *)0; }

    void *buf = fast ? plat_alloc_fast((uint32_t)size)
                     : plat_alloc_chip((uint32_t)size);
    if (!buf) { plat_fclose(f); return (void *)0; }

    int32_t got = plat_fread(f, buf, size);
    plat_fclose(f);
    if (got != size) return (void *)0;          /* short/failed read */

    if (out_len) *out_len = size;
    return buf;
}

int32_t plat_fdelete(const char *path){ return (int32_t)Fdelete(path); }
int32_t plat_frename(const char *from, const char *to){ return (int32_t)Frename(0, from, to); }

uint32_t plat_drvmap(void)
{
    return (uint32_t)Drvmap();
}

int32_t plat_fsize_path(const char *path)
{
    plat_file f = plat_fopen(path, PLAT_RDONLY);
    if (f == PLAT_BADFILE) return -1;
    int32_t n = plat_fsize(f);
    plat_fclose(f);
    return n;
}

int32_t plat_load_into(const char *path, void *dst, int32_t cap)
{
    plat_file f = plat_fopen(path, PLAT_RDONLY);
    if (f == PLAT_BADFILE) return -1;
    int32_t size = plat_fsize(f);
    if (size <= 0 || size > cap) { plat_fclose(f); return -1; }
    int32_t got = plat_fread(f, dst, size);
    plat_fclose(f);
    return (got == size) ? got : -1;
}

int32_t plat_read_at(plat_file f, int32_t off, void *dst, int32_t len)
{
    if (plat_fseek(f, off, PLAT_SEEK_SET) < 0) return -1;
    return plat_fread(f, dst, len);
}
