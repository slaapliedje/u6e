// SPDX-License-Identifier: GPL-2.0-or-later
/* u6shape.c — U6 SHAPE decoder. See u6shape.h + docs/formats/shapes.md.
 * Clean-room: implemented from our shapes.md spec (container [u32 size][N u32
 * offsets], shape hdr rightX/leftX/upperY/lowerY, plain/RLE pixel blocks). */
#include "u6shape.h"
#include <stddef.h>
#include <string.h>
#include "mul16.h"

static uint32_t le32(const uint8_t *p){ return (uint32_t)(p[0]|(p[1]<<8)|(p[2]<<16)|((uint32_t)p[3]<<24)); }
static uint16_t le16(const uint8_t *p){ return (uint16_t)(p[0]|(p[1]<<8)); }
static int16_t  le16s(const uint8_t *p){ return (int16_t)(p[0]|(p[1]<<8)); }
/* runs are mostly a few pixels: short ones copied inline (a library call costs more than the bytes on a 68030) */
static void run_fill(uint8_t *d, uint8_t v, int n){ if (n > 16) memset(d, v, (size_t)n); else while (n-- > 0) *d++ = v; }
static void run_copy(uint8_t *d, const uint8_t *s, int n){ if (n > 16) memcpy(d, s, (size_t)n); else while (n-- > 0) *d++ = *s++; }

int u6shape_count(const uint8_t *d, int32_t len)
{
    if (!d || len < 8) return 0;
    uint32_t off0 = le32(d + 4);
    if (off0 < 8 || off0 > (uint32_t)len) return 0;
    return (int)((off0 - 4) / 4);
}

/* Hotspot (origin) of shape idx = canvas pixel (leftX, upperY) (shapes.md). Most U6 shapes have
 * (0,0); the intro's lightning bolts/strikes don't (a strike is placed by its ground point). */
int u6shape_hotspot(const uint8_t *d, int32_t len, int idx, int *hx, int *hy)
{
    int n = u6shape_count(d, len);
    if (idx < 0 || idx >= n) return 0;
    uint32_t off = le32(d + 4 + idx * 4);
    if (off + 8 > (uint32_t)len) return 0;
    *hx = le16(d + off + 2); *hy = le16(d + off + 4);
    return 1;
}

int u6shape_size(const uint8_t *d, int32_t len, int idx, int *w, int *h)
{
    int n = u6shape_count(d, len);
    if (idx < 0 || idx >= n) return 0;
    uint32_t off = le32(d + 4 + idx * 4);
    if (off + 8 > (uint32_t)len) return 0;
    const uint8_t *sh = d + off;
    int W = le16(sh + 2) + le16(sh) + 1, H = le16(sh + 4) + le16(sh + 6) + 1;
    if (W <= 0 || H <= 0 || W > 2048 || H > 2048) return 0;
    *w = W; *h = H;
    return 1;
}

int u6shape_decode(const uint8_t *d, int32_t len, int idx,
                   int *w, int *h, uint8_t *out, int32_t outcap)
{
    int n = u6shape_count(d, len);
    if (idx < 0 || idx >= n) return 0;
    uint32_t off = le32(d + 4 + idx * 4);
    if (off + 8 > (uint32_t)len) return 0;
    const uint8_t *sh = d + off, *end = d + len;
    int rX = le16(sh), lX = le16(sh + 2), uY = le16(sh + 4), lY = le16(sh + 6);
    int W = lX + rX + 1, H = uY + lY + 1;
    if (W <= 0 || H <= 0 || W > 2048 || H > 2048) return 0;
    if ((int32_t)W * H > outcap) return 0;

    /* TRANSPARENCY = "not covered by any pixel block": prefill the canvas with 255 (the
     * transparent key; no U6 shape uses 255 inside a block) and copy block pixels LITERALLY —
     * index 0 inside a block is OPAQUE BLACK (eyes, boot soles, the altar's dark band ...).
     * shapes.md "Transparency". */
    memset(out, U6SHAPE_TRANSPARENT, (size_t)((int32_t)W * H));
    const uint8_t *p = sh + 8;
    while (p + 6 <= end) {
        uint16_t dl = le16(p); p += 2;
        if (dl == 0) break;
        int blen = dl >> 1, flag = dl & 1;
        int px = lX + le16s(p); p += 2;
        int py = uY + le16s(p); p += 2;
        int wrote = 0;
        /* a block is one row: NULL when it is off the canvas (W, H <= 2048, so a 16-bit multiply).
         * Each run is clipped to the row once, then filled or copied whole. */
        uint8_t *row = (py >= 0 && py < H) ? out + muls16((int16_t)py, (int16_t)W) : NULL;
        while (wrote < blen && p < end) {
            if (flag) {                              /* RLE */
                uint8_t b = *p++; int cnt = b >> 1;
                if (b & 1) { uint8_t v = (p < end) ? *p++ : 0;
                    int a = px < 0 ? 0 : px, e = px + cnt > W ? W : px + cnt;
                    if (row && a < e) run_fill(row + a, v, e - a);
                    px += cnt; }
                else { int n = cnt < end - p ? cnt : (int)(end - p);   /* a literal run, cut at the end of the data */
                    int a = px < 0 ? 0 : px, e = px + n > W ? W : px + n;
                    if (row && a < e) run_copy(row + a, p + (a - px), e - a);
                    p += n; px += n; }
                wrote += cnt;
            } else {                                 /* plain literal: the rest of the block at once */
                int n = blen - wrote < end - p ? blen - wrote : (int)(end - p);
                int a = px < 0 ? 0 : px, e = px + n > W ? W : px + n;
                if (row && a < e) run_copy(row + a, p + (a - px), e - a);
                p += n; px += n; wrote += n;
            }
        }
    }
    *w = W; *h = H;
    return 1;
}

/* Draw shape idx straight into a picture (pitch bytes a row) with its hotspot at (x,y): each block at (x + block x,
 * y + block y), its pixels literal, nothing written where no block covers (shapes.md "Transparency"). Clipped to
 * [cx0,cx1) x [cy0,cy1) and to the shape's own canvas, as u6shape_decode's canvas clips. Returns 1 on success. */
int u6shape_draw(const uint8_t *d, int32_t len, int idx, uint8_t *dst, int32_t pitch,
                 int x, int y, int cx0, int cy0, int cx1, int cy1)
{
    int n = u6shape_count(d, len);
    if (idx < 0 || idx >= n) return 0;
    uint32_t off = le32(d + 4 + idx * 4);
    if (off + 8 > (uint32_t)len) return 0;
    const uint8_t *sh = d + off, *end = d + len;
    int rX = le16(sh), lX = le16(sh + 2), uY = le16(sh + 4), lY = le16(sh + 6);
    if (x - lX > cx0) cx0 = x - lX;
    if (x + rX + 1 < cx1) cx1 = x + rX + 1;
    if (y - uY > cy0) cy0 = y - uY;
    if (y + lY + 1 < cy1) cy1 = y + lY + 1;
    const uint8_t *p = sh + 8;
    while (p + 6 <= end) {
        uint16_t dl = le16(p); p += 2;
        if (dl == 0) break;
        int blen = dl >> 1, flag = dl & 1;
        int px = x + le16s(p); p += 2;
        int py = y + le16s(p); p += 2;
        int wrote = 0;
        uint8_t *row = (py >= cy0 && py < cy1 && cx0 < cx1) ? dst + (int32_t)py * pitch : NULL;
        while (wrote < blen && p < end) {
            if (flag) {
                uint8_t b = *p++; int cnt = b >> 1;
                if (b & 1) { uint8_t v = (p < end) ? *p++ : 0;
                    int a = px < cx0 ? cx0 : px, e = px + cnt > cx1 ? cx1 : px + cnt;
                    if (row && a < e) run_fill(row + a, v, e - a);
                    px += cnt; }
                else { int m = cnt < end - p ? cnt : (int)(end - p);
                    int a = px < cx0 ? cx0 : px, e = px + m > cx1 ? cx1 : px + m;
                    if (row && a < e) run_copy(row + a, p + (a - px), e - a);
                    p += m; px += m; }
                wrote += cnt;
            } else {
                int m = blen - wrote < end - p ? blen - wrote : (int)(end - p);
                int a = px < cx0 ? cx0 : px, e = px + m > cx1 ? cx1 : px + m;
                if (row && a < e) run_copy(row + a, p + (a - px), e - a);
                p += m; px += m; wrote += m;
            }
        }
    }
    return 1;
}
