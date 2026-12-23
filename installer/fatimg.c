// SPDX-License-Identifier: GPL-2.0-or-later
/* fatimg.c: see fatimg.h and docs/formats/atari_hd_image.md */
#define _FILE_OFFSET_BITS 64
#include "fatimg.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#define SEEK(f, o) _fseeki64(f, (__int64)(o), SEEK_SET)
#define SYNC(f) (fflush(f) == 0 && _commit(_fileno(f)) == 0)
static uint64_t file_size(FILE *f) { _fseeki64(f, 0, SEEK_END); return (uint64_t)_ftelli64(f); }
#else
#include <unistd.h>
#define SEEK(f, o) fseeko(f, (off_t)(o), SEEK_SET)
#define SYNC(f) (fflush(f) == 0 && fsync(fileno(f)) == 0)
static uint64_t file_size(FILE *f) { fseeko(f, 0, SEEK_END); return (uint64_t)ftello(f); }
#endif

static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v & 0xffff); put16(p + 2, v >> 16); }
static int rd(FILE *f, uint64_t at, void *b, size_t n) { return SEEK(f, at) == 0 && fread(b, 1, n, f) == n; }
static int wr(FILE *f, uint64_t at, const void *b, size_t n) { return SEEK(f, at) == 0 && fwrite(b, 1, n, f) == n; }

/* ---- the partition ------------------------------------------------------------------------------- */
#define FATV(v, c) le16((v)->fat + 2 * (size_t)(c))
#define EOC(x) ((x) >= 0xfff8)
static uint32_t clus_bytes(const fi_vol_t *v) { return v->bps * v->spc; }
static uint64_t clus_at(const fi_vol_t *v, uint32_t c) { return v->base + ((uint64_t)v->datasec + (uint64_t)(c - 2) * v->spc) * v->bps; }

/* the boot sector's numbers; 0 and why when this is no FAT16 file system we know how to write */
static int read_bpb(fi_vol_t *v, uint64_t size, int fat16_by_type, const char **why)
{
    uint8_t b[512];
    *why = "it is not formatted as FAT16";
    if (!rd(v->f, v->base, b, 512)) { *why = "it lies outside the image"; return 0; }
    v->bps = le16(b + 11); v->spc = b[13]; v->res = le16(b + 14); v->nfats = b[16]; v->nroot = le16(b + 17); v->spf = le16(b + 22);
    uint32_t n = le16(b + 19); if (!n) n = le32(b + 32);
    if (v->bps < 512 || v->bps > 16384 || (v->bps & (v->bps - 1)) || !v->spc || (v->spc & (v->spc - 1)) || !v->res) return 0;
    if (!v->spf || !v->nroot) { *why = "it is FAT32 or not FAT at all"; return 0; }
    if (v->nfats < 1 || v->nfats > 2 || (uint64_t)v->bps * v->spc > 65536) return 0;
    v->rootsec = v->res + v->nfats * v->spf; v->datasec = v->rootsec + (v->nroot * 32 + v->bps - 1) / v->bps;
    if (n <= v->datasec || (uint64_t)n * v->bps > size * 512) { *why = "its size does not fit the partition table"; return 0; }
    v->nclus = (n - v->datasec) / v->spc;
    if (v->nclus > 65524 || (uint64_t)(v->nclus + 2) * 2 > (uint64_t)v->spf * v->bps) return 0;
    if (v->nclus < 4085 && !fat16_by_type) { *why = "it is a small FAT12 one"; return 0; }
    *why = ""; return 1;
}

static int load_fat(fi_vol_t *v, const char **why)
{
    size_t n = (size_t)v->spf * v->bps; uint8_t *two = malloc(n); int ok = 0;
    v->fat = malloc(n); v->used = calloc(v->spf, 1); *why = "its FAT cannot be read";
    if (v->fat && v->used && two && rd(v->f, v->base + (uint64_t)v->res * v->bps, v->fat, n)) {
        ok = 1;
        if (v->nfats == 2) {
            ok = rd(v->f, v->base + (uint64_t)(v->res + v->spf) * v->bps, two, n);
            if (ok && memcmp(v->fat, two, (size_t)(v->nclus + 2) * 2)) { ok = 0; *why = "its two FATs differ: repair it with a disk tool first"; } }
        if (ok && (v->fat[0] < 0xf0 || v->fat[1] != 0xff || v->fat[3] < 0xf0)) { ok = 0; *why = "it is not formatted as FAT16"; }
    }
    free(two);
    if (ok) *why = "";
    return ok;
}

/* every file's and folder's chain, once: a partition that is already damaged is not written to */
static int check_dir(fi_vol_t *v, const uint8_t *d, size_t n, uint8_t *seen, int depth);
static int check_chain(fi_vol_t *v, uint32_t c, uint8_t *seen, uint32_t *len)
{
    for (*len = 0; !EOC(c); c = FATV(v, c)) { if (c < 2 || c >= v->nclus + 2 || seen[c]) return 0; seen[c] = 1; ++*len; }
    return 1;
}
static uint8_t *read_chain(fi_vol_t *v, uint32_t c, size_t *n)
{
    uint32_t cb = clus_bytes(v), k = 0, x; for (x = c; x >= 2 && x < v->nclus + 2 && k <= v->nclus; x = FATV(v, x)) k++;
    uint8_t *b = malloc((size_t)k * cb + 1); if (!b) return NULL;
    for (x = c, *n = 0; k--; x = FATV(v, x), *n += cb) if (!rd(v->f, clus_at(v, x), b + *n, cb)) { free(b); return NULL; }
    return b;
}
static int check_dir(fi_vol_t *v, const uint8_t *d, size_t n, uint8_t *seen, int depth)
{
    if (depth > 32) return 0;
    for (size_t o = 0; o + 32 <= n; o += 32) {
        const uint8_t *e = d + o; uint32_t c = le16(e + 26), len, z = le32(e + 28);
        if (!e[0]) break;
        if (e[0] == 0xe5 || (e[11] & 0x08) || e[0] == '.') continue;        /* free, a label or part of a long name, . and .. */
        if (!(e[11] & 0x10) && !c) { if (z) return 0; continue; }
        if (!check_chain(v, c, seen, &len)) return 0;
        if (!(e[11] & 0x10)) { if (((uint64_t)z + clus_bytes(v) - 1) / clus_bytes(v) > len) return 0; continue; }
        size_t m; uint8_t *s = read_chain(v, c, &m); int ok = s && check_dir(v, s, m, seen, depth + 1);
        free(s); if (!ok) return 0;
    }
    return 1;
}
static uint8_t *read_root(fi_vol_t *v, size_t *n)
{
    *n = (size_t)v->nroot * 32; uint8_t *b = malloc(*n);
    if (b && !rd(v->f, v->base + (uint64_t)v->rootsec * v->bps, b, *n)) { free(b); b = NULL; }
    return b;
}
static int check_all(fi_vol_t *v)
{
    size_t n; uint8_t *seen = calloc(v->nclus + 2, 1), *r = read_root(v, &n); int ok = seen && r && check_dir(v, r, n, seen, 0);
    free(seen); free(r); return ok;
}

long fi_free_kb(const fi_vol_t *v)
{
    uint64_t k = 0; for (uint32_t c = 2; c < v->nclus + 2; c++) if (!FATV(v, c)) k++;
    return (long)(k * clus_bytes(v) / 1024);
}
long fi_need_kb(const fi_vol_t *v, long bytes) { uint32_t cb = clus_bytes(v); return (long)((((uint64_t)bytes + cb - 1) / cb) * cb / 1024); }

static int vol_open(fi_vol_t *v, const char *image, uint64_t start, uint64_t size, int by_type, const char *mode, const char **why)
{
    memset(v, 0, sizeof *v); v->base = start * 512; *why = "the image cannot be opened for writing (is it in use?)";
    if (!(v->f = fopen(image, mode))) return 0;
    if (read_bpb(v, size, by_type, why) && load_fat(v, why)) return 1;
    fi_close(v); return 0;
}
void fi_close(fi_vol_t *v) { if (v->f) fclose(v->f); free(v->fat); free(v->used); memset(v, 0, sizeof *v); }

/* ---- the partition tables ------------------------------------------------------------------------ */
typedef struct { fi_part_t *out; int n, cap; FILE *f; const char *image; uint64_t size; } scan_t;
static void add(scan_t *s, const char *type, uint64_t start, uint64_t size, const char *no, int by_type)
{
    if (s->n >= s->cap || !size) return;
    fi_part_t *p = &s->out[s->n++]; memset(p, 0, sizeof *p);
    p->num = s->n; snprintf(p->type, sizeof p->type, "%s", type); p->start = start; p->size = size; p->total_kb = (long)(size / 2);
    if (start >= s->size || size > s->size - start) no = "it lies outside the image";
    if (no) { snprintf(p->why, sizeof p->why, "%s", no); return; }
    fi_vol_t v; const char *why;
    if (!vol_open(&v, s->image, start, size, by_type, "rb", &why)) { snprintf(p->why, sizeof p->why, "%s", why); return; }
    p->total_kb = (long)((uint64_t)v.nclus * clus_bytes(&v) / 1024); p->free_kb = fi_free_kb(&v);
    size_t m; uint8_t *r = read_root(&v, &m);
    for (size_t o = 0; r && o + 32 <= m && r[o]; o += 32) if (r[o] != 0xe5 && (r[o + 11] & 0x3f) == 0x08) {
        int k = 11; for (int i = 0; i < 11; i++) p->label[i] = r[o + i] >= 32 && r[o + i] < 127 ? (char)r[o + i] : ' ';
        while (k && p->label[k - 1] == ' ') k--;
        p->label[k] = 0; break; }
    free(r);
    if (!check_all(&v)) snprintf(p->why, sizeof p->why, "%s", "its files are damaged: repair it with a disk tool first");
    fi_close(&v);
}
static int ahdi_id(const uint8_t *e) { return (e[0] & 1) && isalnum(e[1]) && isalnum(e[2]) && isalnum(e[3]); }
static void add_ahdi(scan_t *s, const uint8_t *e, uint64_t from)
{
    char id[4] = { (char)e[1], (char)e[2], (char)e[3], 0 };
    int fat = !strcmp(id, "GEM") || !strcmp(id, "BGM");
    add(s, id, from + be32(e + 4), be32(e + 8), fat ? NULL : "it is not a TOS partition", 1);
}
static int scan_ahdi(scan_t *s, const uint8_t *b)
{
    int any = 0;
    for (int i = 0; i < 4; i++) { const uint8_t *e = b + 0x1c6 + 12 * i; uint64_t st = be32(e + 4), sz = be32(e + 8); if (ahdi_id(e) && st && st < s->size && sz) any = 1; }
    if (!any) return 0;
    for (int i = 0; i < 4; i++) {
        const uint8_t *e = b + 0x1c6 + 12 * i; if (!ahdi_id(e)) continue;
        if (memcmp(e + 1, "XGM", 3)) { add_ahdi(s, e, 0); continue; }
        uint64_t first = be32(e + 4), at = first; uint8_t x[512];           /* a chain of sectors, each with one partition and the next link */
        for (int g = 0; g < FI_MAXPART && rd(s->f, at * 512, x, 512); g++) {
            uint64_t next = 0;
            for (int k = 0; k < 4; k++) { const uint8_t *q = x + 0x1c6 + 12 * k; if (!ahdi_id(q)) continue;
                if (!memcmp(q + 1, "XGM", 3)) next = first + be32(q + 4); else add_ahdi(s, q, at); }
            if (!next || next == at) break;
            at = next; }
    }
    if (isalnum(b[0x157]) && (b[0x156] & 1) && isalnum(b[0x158]) && isalnum(b[0x159]))      /* ICD: eight more */
        for (int i = 0; i < 8; i++) { const uint8_t *e = b + 0x156 + 12 * i; if (ahdi_id(e)) add_ahdi(s, e, 0); }
    return 1;
}
static void add_mbr(scan_t *s, const uint8_t *e, uint64_t from)
{
    char t[8]; int y = e[4]; snprintf(t, sizeof t, "%02X", y); if (!y) return;
    add(s, t, from + le32(e + 8), le32(e + 12), y == 1 ? "it is a small FAT12 one" : y == 0x0b || y == 0x0c ? "it is FAT32" : y == 4 || y == 6 || y == 0x0e ? NULL : "it is not a FAT16 partition", 1);
}
static int scan_mbr(scan_t *s, const uint8_t *b)
{
    int any = 0; if (b[510] != 0x55 || b[511] != 0xaa) return 0;
    for (int i = 0; i < 4; i++) { const uint8_t *e = b + 446 + 16 * i; if (e[0] & 0x7f) return 0; if (e[4] && le32(e + 8) && le32(e + 8) < s->size && le32(e + 12)) any = 1; }
    if (!any) return 0;
    for (int i = 0; i < 4; i++) {
        const uint8_t *e = b + 446 + 16 * i;
        if (e[4] != 5 && e[4] != 0x0f && e[4] != 0x85) { add_mbr(s, e, 0); continue; }
        uint64_t first = le32(e + 8), at = first; uint8_t x[512];
        for (int g = 0; g < FI_MAXPART && rd(s->f, at * 512, x, 512) && x[510] == 0x55 && x[511] == 0xaa; g++) {
            add_mbr(s, x + 446, at); uint64_t rel = le32(x + 446 + 16 + 8); int y = x[446 + 16 + 4];
            if ((y != 5 && y != 0x0f && y != 0x85) || !rel) break;
            at = first + rel; }
    }
    return 1;
}
int fi_scan(const char *image, fi_part_t *out, int cap, char *why, int whycap)
{
    scan_t s = { out, 0, cap, fopen(image, "rb"), image, 0 }; uint8_t b[512]; const char *w = "";
    if (!s.f) { snprintf(why, (size_t)whycap, "it cannot be opened"); return -1; }
    s.size = file_size(s.f) / 512;
    if (!rd(s.f, 0, b, 512)) w = "it is empty";
    else if (!memcmp(b, "conectix", 8) || !memcmp(b, "QFI\373", 4) || !memcmp(b, "KDMV", 4) || !memcmp(b, "CHD", 3) || !memcmp(b, "MComprHD", 8)) w = "it is a compressed or growing image, not a plain one";
    else {
        /* a bare partition first: its boot sector can end in 55 AA too, and code in it look like a table */
        fi_vol_t v; const char *y; int bare = vol_open(&v, image, 0, s.size, 0, "rb", &y); if (bare) fi_close(&v);
        if (bare) add(&s, "FAT", 0, s.size, NULL, 0);
        else if (!scan_mbr(&s, b) && !scan_ahdi(&s, b)) w = "no Atari or PC partition table in it";
    }
    fclose(s.f);
    if (*w) { snprintf(why, (size_t)whycap, "%s", w); return -1; }
    return s.n;
}
int fi_is_image(const char *path)
{
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    uint64_t n = file_size(f); fclose(f);
    if (n < 5u << 20 || n % 512) return 0;
    fi_part_t p[FI_MAXPART]; char w[96]; return fi_scan(path, p, FI_MAXPART, w, sizeof w) > 0;
}

/* ---- writing ------------------------------------------------------------------------------------- */
int fi_open(fi_vol_t *v, const char *image, const fi_part_t *p)
{
    const char *why; return vol_open(v, image, p->start, p->size, p->start != 0, "r+b", &why);
}
static void set_fat(fi_vol_t *v, uint32_t c, uint32_t x) { put16(v->fat + 2 * (size_t)c, x); v->used[2 * (size_t)c / v->bps] = 1; }
static int flush_fat(fi_vol_t *v)
{
    for (uint32_t s = 0; s < v->spf; s++) if (v->used[s]) {
        for (uint32_t k = 0; k < v->nfats; k++) if (!wr(v->f, v->base + (uint64_t)(v->res + k * v->spf + s) * v->bps, v->fat + (size_t)s * v->bps, v->bps)) return 0;
        v->used[s] = 0; }
    return SYNC(v->f);
}
static uint32_t find_free(const fi_vol_t *v, uint32_t after) { for (uint32_t c = after + 1; c < v->nclus + 2; c++) if (!FATV(v, c)) return c; return 0; }
static void free_chain(fi_vol_t *v, uint32_t c)
{
    for (uint32_t g = 0; c >= 2 && c < v->nclus + 2 && g <= v->nclus; g++) { uint32_t n = FATV(v, c); set_fat(v, c, 0); c = n; }
}
/* "GAMEST.PRG" as the folder keeps it; 0 when it is no 8.3 name */
static int to83(const char *name, uint8_t *o)
{
    memset(o, ' ', 11); int i = 0, k = 0, dot = 0;
    for (; name[i]; i++) {
        if (name[i] == '.') { if (dot || !k) return 0; dot = 1; k = 8; continue; }
        if (k >= (dot ? 11 : 8) || (unsigned char)name[i] <= ' ' || strchr("\"*+,/:;<=>?[\\]|", name[i])) return 0;
        o[k++] = (uint8_t)toupper((unsigned char)name[i]); }
    return i > 0;
}
/* a folder: the root (c = 0) or a chain. find: the byte in the image of the entry named n, or of a free one (n = NULL) */
static uint64_t find_entry(fi_vol_t *v, uint32_t c, const uint8_t *n, uint8_t *e)
{
    uint32_t cb = clus_bytes(v), left = c ? 0 : v->nroot, g = 0; uint64_t at = c ? clus_at(v, c) : v->base + (uint64_t)v->rootsec * v->bps;
    for (;;) {
        for (uint32_t o = 0; c ? o < cb : left > 0; o += 32) {
            if (!c) left--;
            if (!rd(v->f, at + o, e, 32)) return 0;
            if (!n) { if (!e[0] || e[0] == 0xe5) return at + o; continue; }
            if (!e[0]) return 0;
            if (e[0] != 0xe5 && !(e[11] & 0x08) && !memcmp(e, n, 11)) return at + o; }
        if (!c) return 0;
        c = FATV(v, c); if (c < 2 || c >= v->nclus + 2 || ++g > v->nclus) return 0;
        at = clus_at(v, c); }
}
static void stamp(uint8_t *e)
{
    time_t t = time(NULL); struct tm *m = localtime(&t); int y = m ? m->tm_year - 80 : 0; if (y < 0) y = 0; if (y > 119) y = 119;
    if (m) { put16(e + 22, (uint32_t)(m->tm_hour << 11 | m->tm_min << 5 | m->tm_sec / 2)); put16(e + 24, (uint32_t)(y << 9 | (m->tm_mon + 1) << 5 | m->tm_mday)); }
}
/* room for one more entry in folder c: a free slot, or (not in the root) one more cluster, emptied first */
static uint64_t new_slot(fi_vol_t *v, uint32_t c)
{
    uint8_t e[32]; uint64_t at = find_entry(v, c, NULL, e);
    if (at || !c) return at;
    uint32_t n = find_free(v, 1), last = c, cb = clus_bytes(v); if (!n) return 0;
    uint8_t *z = calloc(cb, 1); int ok = z && wr(v->f, clus_at(v, n), z, cb) && SYNC(v->f); free(z); if (!ok) return 0;
    while (!EOC(FATV(v, last))) last = FATV(v, last);
    set_fat(v, n, 0xffff); set_fat(v, last, n);
    return flush_fat(v) ? clus_at(v, n) : 0;
}
static int find_dir(fi_vol_t *v, const char *dir, uint32_t *c)      /* 1 found, 0 not there, -1 a file has the name */
{
    uint8_t n[11], e[32]; *c = 0;
    if (!dir[0]) return 1;
    if (!to83(dir, n) || !find_entry(v, 0, n, e)) return 0;
    if (!(e[11] & 0x10)) return -1;
    *c = le16(e + 26); return 1;
}
static uint32_t make_dir(fi_vol_t *v, const char *dir)
{
    uint8_t n[11]; uint32_t c = find_free(v, 1), cb = clus_bytes(v); uint64_t at = new_slot(v, 0);
    if (!to83(dir, n) || !c || !at) return 0;
    uint8_t *z = calloc(cb, 1); if (!z) return 0;
    memset(z, ' ', 11); z[0] = '.'; z[11] = 0x10; stamp(z); put16(z + 26, c);
    memcpy(z + 32, z, 32); z[33] = '.'; put16(z + 32 + 26, 0);
    int ok = wr(v->f, clus_at(v, c), z, cb); free(z);
    uint8_t e[32] = { 0 }; memcpy(e, n, 11); e[11] = 0x10; stamp(e); put16(e + 26, c);
    set_fat(v, c, 0xffff);
    return ok && flush_fat(v) && wr(v->f, at, e, 32) && SYNC(v->f) ? c : 0;
}
int fi_exists(fi_vol_t *v, const char *dir, const char *name)
{
    uint32_t c; uint8_t n[11], e[32]; return find_dir(v, dir, &c) == 1 && to83(name, n) && find_entry(v, c, n, e) != 0;
}
int fi_put(fi_vol_t *v, const char *dir, const char *name, const char *from, char *why, int whycap)
{
#define FAIL(m) do { snprintf(why, (size_t)whycap, "%s", m); goto out; } while (0)
    uint32_t cb = clus_bytes(v), dc, first = 0, last = 0, c = 1, old = 0; uint8_t n[11], e[32], *b = malloc(cb), *r = malloc(cb);
    uint64_t at, size = 0; size_t k; int ok = 0, linked = 0; FILE *i = fopen(from, "rb"); why[0] = 0;
    if (!b || !r) FAIL("out of memory");
    if (!i) FAIL("it cannot be read");
    if (v->bad) FAIL("an earlier write failed");
    if (!to83(name, n)) FAIL("its name is not 8.3");
    int d = find_dir(v, dir, &dc);
    if (d < 0) FAIL("a file has the folder's name");
    if (!d && !(dc = make_dir(v, dir))) { v->bad = 1; FAIL("the folder cannot be made (is the partition full?)"); }
    at = find_entry(v, dc, n, e);
    if (at && (e[11] & 0x11)) FAIL("a folder or a write-protected file has its name");
    if (at) old = le16(e + 26);
    else { if (!(at = new_slot(v, dc))) FAIL("no room for another file name"); memset(e, 0, 32); memcpy(e, n, 11); }

    /* 1. the contents, into free clusters only, read back as they go */
    while ((k = fread(b, 1, cb, i)) > 0) {
        if (!(c = find_free(v, c))) FAIL("the partition is full");
        if (k < cb) memset(b + k, 0, cb - k);
        if (!wr(v->f, clus_at(v, c), b, cb) || fflush(v->f) || !rd(v->f, clus_at(v, c), r, cb) || memcmp(b, r, cb)) { v->bad = 1; FAIL("the image cannot be written"); }
        if (last) set_fat(v, last, c); else first = c;
        set_fat(v, c, 0xffff); last = c; size += k; }
    if (ferror(i)) FAIL("it cannot be read");
    /* 2. the FATs: until step 3 the new clusters belong to nobody, and the old file is whole */
    if (!SYNC(v->f) || !flush_fat(v)) { v->bad = 1; FAIL("the image cannot be written"); }
    /* 3. the folder entry: from here the name means the new file */
    e[11] = 0x20; stamp(e); put16(e + 26, first); put32(e + 28, (uint32_t)size);
    if (!wr(v->f, at, e, 32) || !SYNC(v->f)) { v->bad = 1; FAIL("the image cannot be written"); }
    linked = 1;
    /* 4. the old file's clusters are free */
    if (old) { free_chain(v, old); if (!flush_fat(v)) { v->bad = 1; FAIL("the image cannot be written"); } }
    ok = 1;
out:
    if (!ok && first && !linked) { free_chain(v, first); if (!flush_fat(v)) v->bad = 1; }
    if (i) fclose(i);
    free(b); free(r); return ok;
#undef FAIL
}
