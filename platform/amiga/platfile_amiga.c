// SPDX-License-Identifier: GPL-2.0-or-later
/* platfile_amiga.c — file I/O on the Amiga: the twin of platform/platfile.c (docs/design/amiga_port.md).
 *
 * dos.library calls (named for verification):
 *   Open (-30) MODE_OLDFILE / MODE_NEWFILE, Close (-36), Read (-42), Write (-48), Seek (-66),
 *   DeleteFile (-72), Rename (-78).
 * Differences from GEMDOS, handled here so the callers stay as they are:
 *   - a dos.library handle is a 32-bit BPTR; plat_file is a small index into a table of them;
 *   - Seek returns the OLD position: plat_fseek asks again for the new one, as Fseek returns it;
 *   - the game's paths use '\' (TOS); AmigaDOS wants '/';
 *   - the filesystem reads into any memory, so there is no bounce buffer. */
#include "platfile.h"
#include "platmem.h"

#include <dos/dos.h>
#include <proto/dos.h>
#include <string.h>

#define MAXF 16
static BPTR g_fh[MAXF];

static void amiga_path(const char *in, char *out, int cap)
{
    int i = 0;
    if (in[0] && in[1] == ':' && in[2] == '\\') in += 3;            /* "C:\..." from a TOS habit: relative here */
    for (; in[i] && i < cap - 1; i++) out[i] = in[i] == '\\' ? '/' : in[i];
    out[i] = 0;
}

static plat_file slot_for(BPTR h)
{
    if (!h) return PLAT_BADFILE;
    for (int i = 0; i < MAXF; i++) if (!g_fh[i]) { g_fh[i] = h; return (plat_file)i; }
    Close(h);
    return PLAT_BADFILE;
}

static BPTR fh_of(plat_file f) { return (f >= 0 && f < MAXF) ? g_fh[f] : 0; }

plat_file plat_fopen(const char *path, int mode)
{
    char p[256]; amiga_path(path, p, (int)sizeof p);
    (void)mode;                                         /* MODE_OLDFILE reads and writes an existing file */
    return slot_for(Open((CONST_STRPTR)p, MODE_OLDFILE));
}

plat_file plat_fcreate(const char *path)
{
    char p[256]; amiga_path(path, p, (int)sizeof p);
    return slot_for(Open((CONST_STRPTR)p, MODE_NEWFILE));
}

int plat_fclose(plat_file f)
{
    BPTR h = fh_of(f);
    if (!h) return -1;
    Close(h); g_fh[f] = 0;
    return 0;
}

int32_t plat_fread(plat_file f, void *dst, int32_t len)
{
    BPTR h = fh_of(f);
    return h ? (int32_t)Read(h, dst, len) : -1;
}

int32_t plat_fwrite(plat_file f, const void *src, int32_t len)
{
    BPTR h = fh_of(f);
    return h ? (int32_t)Write(h, (APTR)src, len) : -1;
}

int32_t plat_fseek(plat_file f, int32_t off, int whence)
{
    BPTR h = fh_of(f);
    if (!h) return -1;
    LONG mode = whence == PLAT_SEEK_SET ? OFFSET_BEGINNING : whence == PLAT_SEEK_CUR ? OFFSET_CURRENT : OFFSET_END;
    if (Seek(h, off, mode) < 0) return -1;
    return (int32_t)Seek(h, 0, OFFSET_CURRENT);
}

int32_t plat_fsize(plat_file f)
{
    BPTR h = fh_of(f);
    if (!h) return -1;
    LONG cur = Seek(h, 0, OFFSET_END);                  /* the old position: where we were */
    LONG end = Seek(h, cur, OFFSET_BEGINNING);          /* back there; returns the end */
    return (int32_t)end;
}

void *plat_load_file(const char *path, bool fast, int32_t *out_len)
{
    if (out_len) *out_len = 0;
    plat_file f = plat_fopen(path, PLAT_RDONLY);
    if (f == PLAT_BADFILE) return (void *)0;
    int32_t size = plat_fsize(f);
    if (size <= 0) { plat_fclose(f); return (void *)0; }
    void *buf = fast ? plat_alloc_fast((uint32_t)size) : plat_alloc_chip((uint32_t)size);
    if (!buf) { plat_fclose(f); return (void *)0; }
    int32_t got = plat_fread(f, buf, size);
    plat_fclose(f);
    if (got != size) return (void *)0;
    if (out_len) *out_len = size;
    return buf;
}

int32_t plat_fdelete(const char *path)
{
    char p[256]; amiga_path(path, p, (int)sizeof p);
    return DeleteFile((CONST_STRPTR)p) ? 0 : -33;       /* -33: GEMDOS "file not found", as callers expect */
}

int32_t plat_frename(const char *from, const char *to)
{
    char a[256], b[256]; amiga_path(from, a, (int)sizeof a); amiga_path(to, b, (int)sizeof b);
    return Rename((CONST_STRPTR)a, (CONST_STRPTR)b) ? 0 : -33;
}

uint32_t plat_drvmap(void) { return 1u << 2; }          /* one "C:" — drive letters mean nothing here */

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
