// SPDX-License-Identifier: GPL-2.0-or-later
/* mkworld.c — host: build the world pack the engine loads at runtime (M5/M6).
 *
 * Pack "U6W3" (big-endian header; bulk arrays are byte data):
 *   0   "U6W3"
 *   4   u32 map_len            (raw MAP)
 *   8   u32 chunks_len         (raw CHUNKS)
 *   12  u32 ntiles             (2048: full combined tileset, 256 bytes each)
 *   16  u32 nobjs              (world objects, 14 bytes each: u16 x,y,tile,obj_n,qty16,quality,parent)
 *   20  u16 startX
 *   22  u16 startY
 *   24  u16 start minute of the day
 *   26  MAP | CHUNKS | tileset(ntiles*256) | palette(768) | passable(256)
 *       | objects(nobjs * {u16 x, y, tile, obj_n, qty16, parent})  (all big-endian;
 *         parent = index of the containing object or 0xFFFF; contained x/y = 0)
 *       | font(2048: U6.CH, 256 glyphs x 8 bytes, 8x8 MSB-left, index=ASCII)
 *       | paper(64000: PAPER.BMP decoded, 320x200 8-bit indices)
 *       | u16 nport | portraits(nport * 56*64 8-bit indices)
 *       | u16 demo_npc | u16 script_len | script[script_len]
 *       | u16 nact | nact x u16 actor-tile | nact x {u16 x,u16 y,u8 z}
 *       | u16 sched_len | SCHEDULE[sched_len]
 *       | u32 look_len | look[look_len] | gettable[1024]
 *       | u8 cur_w | u8 cur_h | u8 cur_hotx | u8 cur_hoty | cursor[cur_w*cur_h]
 *       | basetile[2048]  (1024 x u16 LE: obj_n -> base tile)
 * Pack "U6WA" (=W10) adds BASETILE so the engine can recover an object's frame
 * (tile - base) for frame-aware USE (doors open/close) + future animation
 * (docs/rules/usecode_use.md). (U6W9 added the mouse cursor; U6W8 object identity
 * + LOOK names + gettable; U6W7 the NPC actor table + SCHEDULE.)
 * The font/paper/portraits are original U6 assets (loaded at runtime — never
 * committed). English glyphs 0-127, runic/gargoyle 128-255.
 * The ST runs u6map on MAP+CHUNKS, blits terrain from tileset[tile*256], and
 * draws each surface object's pre-resolved tile (transparent index 255).
 * Usage: mkworld <refdata/dos/u6> <out.world> [startX startY]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "quant.h"
#include "cvasm.h"
#include "cvhook.h"   /* progress marks for CONVERT.TOS; no-ops in the host build */
#include "mul16.h"
#include "u6lzw.h"
#include "u6lzc.h"
#include "../render/portdither.h"
#include "../render/portlines.h"    /* the ST conversation line colours (FES_PLINE) */   /* the ST portrait dither: previewed here (MKWORLD_DITHERPREVIEW) */
#include "u6lib.h"
#include "u6pal.h"
#include "u6tile.h"
#include "u6obj.h"
#include "u6shape.h"
#include "fepack.h"
#include "u6map.h"
#include "combat.h"
#include "passability.h"

#define NPORT 16            /* sample portraits shipped for the on-target demo */
#define DEMO_NPC 2          /* NPC whose conversation the on-target VM runs (Dupre) */

#define NTILES 2048
#define MAXOBJ 16384

static uint8_t *slurp(const char *d, const char *name, long *n)
{
    char p[1024]; snprintf(p, sizeof p, "%s/%s", d, name);
    FILE *f = fopen(p, "rb"); if (!f) { printf("cannot read %s\n", p); exit(2); }
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)*n);
    if (!b && *n > 0) { printf("out of memory (%s, %ld bytes)\n", name, *n); exit(2); }
    fread(b, 1, (size_t)*n, f); fclose(f); return b;
}
/* the size of <d>/<name>, or -1; and a read of it into a buffer the caller sized, so a file can
 * land at an offset inside a bigger block without a second copy (the Atari-side converter's
 * memory is tight) */
static long fsize_in(const char *d, const char *name)
{
    char p[1024]; snprintf(p, sizeof p, "%s/%s", d, name);
    FILE *f = fopen(p, "rb"); if (!f) return -1;
    fseek(f, 0, SEEK_END); long n = ftell(f); fclose(f); return n;
}
static void slurp_into(const char *d, const char *name, uint8_t *buf, long n)
{
    char p[1024]; snprintf(p, sizeof p, "%s/%s", d, name);
    FILE *f = fopen(p, "rb"); if (!f) { printf("cannot read %s\n", p); exit(2); }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { printf("short read %s\n", p); exit(2); }
    fclose(f);
}
/* a scratch buffer of n bytes set to `fill` (the front-end scene canvases); out of memory is fatal */
static uint8_t *scratch(size_t n, int fill)
{
    uint8_t *b = malloc(n ? n : 1);
    if (!b) { printf("out of memory (%lu bytes)\n", (unsigned long)n); exit(2); }
    memset(b, fill, n); return b;
}
static void be16(FILE *f, unsigned v){ fputc((v>>8)&0xFF,f); fputc(v&0xFF,f); }
static void be32(FILE *f, unsigned long v){ fputc((v>>24)&0xFF,f); fputc((v>>16)&0xFF,f); fputc((v>>8)&0xFF,f); fputc(v&0xFF,f); }
/* The ST's 4-bit tile store (docs/design/memory_streaming.md, "the diet, step 3"), appended to the finished
 * pack: [u16 ntiles][ntiles x u8 colours, 0 = raw][records], then the footer [u32 store offset]["TPK4"].
 * A tile of at most 16 colours is its colour list (16 bytes, unused entries 0) + 128 bytes of 4-bit indices,
 * the left pixel high; any other tile 256 raw bytes. Read back from the pack's own 8-bit tiles. */
static int append_tpk4(const char *out)
{
    FILE *f = fopen(out, "r+b"); uint8_t h[26];
    if (!f) return 0;
    if (fread(h, 1, 26, f) != 26) { fclose(f); return 0; }
    unsigned long ml = ((unsigned long)h[4]<<24)|((unsigned long)h[5]<<16)|((unsigned long)h[6]<<8)|h[7];
    unsigned long cl = ((unsigned long)h[8]<<24)|((unsigned long)h[9]<<16)|((unsigned long)h[10]<<8)|h[11];
    unsigned long nt = ((unsigned long)h[12]<<24)|((unsigned long)h[13]<<16)|((unsigned long)h[14]<<8)|h[15];
    if (nt == 0 || nt > 4096) { fclose(f); return 0; }
    enum { B = 32 };                                     /* tiles a read */
    static uint8_t buf[B*256], rec[B*256], cnt[4096];
    long to = 26L + (long)ml + (long)cl;
    fseek(f, 0, SEEK_END); long so = ftell(f);
    be16(f, (unsigned)nt); fwrite(cnt, 1, nt, f);        /* (the counts are patched in at the end) */
    unsigned long packed = 0, bytes = 2 + nt;
    for (unsigned long t0 = 0; t0 < nt; t0 += B) {
        unsigned long k = nt - t0 < B ? nt - t0 : B; size_t rl = 0;
        fseek(f, to + (long)t0*256, SEEK_SET);
        if (fread(buf, 1, k*256, f) != k*256) { fclose(f); return 0; }
        for (unsigned long j = 0; j < k; j++) {
            const uint8_t *q = buf + j*256; uint8_t slot[256], *r = rec + rl; int c = 0;
            memset(slot, 0xff, sizeof slot); memset(r, 0, 16);
            for (int i = 0; i < 256 && c <= 16; i++) { uint8_t v = q[i];
                if (slot[v] == 0xff) { if (c < 16) { slot[v] = (uint8_t)c; r[c] = v; } c++; } }
            if (c > 16) { memcpy(r, q, 256); rl += 256; cnt[t0+j] = 0; continue; }
            for (int i = 0; i < 128; i++) r[16+i] = (uint8_t)((slot[q[2*i]]<<4) | slot[q[2*i+1]]);
            rl += 144; cnt[t0+j] = (uint8_t)c; packed++; }
        fseek(f, 0, SEEK_END); fwrite(rec, 1, rl, f); bytes += rl;
        cv_tick(); }
    fseek(f, so + 2, SEEK_SET); fwrite(cnt, 1, nt, f);
    fseek(f, 0, SEEK_END); be32(f, (unsigned long)so); fwrite("TPK4", 1, 4, f);
    int ok = !ferror(f); if (fclose(f)) ok = 0;
    printf("ST tiles (TPK4): %lu of %lu tiles 4-bit, %lu KB\n", packed, nt, (bytes + 1023)/1024);
    return ok;
}

/* Decode one U6 shape FRAME (a U6MCGA.PTR library item / .shp frame) into a flat
 * width*height 8-bit bitmap (255 = transparent). See docs/formats/cursor.md.
 * Returns malloc'd pixels + size/hotspot; NULL on a malformed frame. */
static uint8_t *decode_shape(const uint8_t *b, int32_t blen,
                             int *ow, int *oh, int *ohx, int *ohy)
{
    if (blen < 8) return NULL;
    #define RD16(p) ((p)[0]|((p)[1]<<8))
    const uint8_t *d=b, *end=b+blen;
    int x1=RD16(d); d+=2; int hotx=RD16(d); d+=2; int width=x1+hotx+1;
    int hoty=RD16(d); d+=2; int y2=RD16(d); d+=2; int height=hoty+y2+1;
    if (width<=0||height<=0||width>1024||height>1024) return NULL;
    uint8_t *raw=malloc((size_t)width*height); memset(raw,255,(size_t)width*height);
    while (d+6<=end){
        int num=RD16(d); if(num==0) break; d+=2;
        int xpos=(int16_t)RD16(d); d+=2; int ypos=(int16_t)RD16(d); d+=2;
        if((hotx+xpos)>=width||(hoty+ypos)>=height||(hotx+xpos)<0||(hoty+ypos)<0) break;
        int n=num>>1; uint8_t *dst=raw+(hotx+xpos)+(hoty+ypos)*width;
        if(!(num&1)){ if(d+n>end) break; memcpy(dst,d,(size_t)n); d+=n; }   /* raw run */
        else { int j=0; while(j<n && d<end){                                /* encoded */
            unsigned s=*d++; int m=s>>1;
            if(s&1){ if(d>=end)break; memset(dst+j,*d++,(size_t)m); }
            else { if(d+m>end)break; memcpy(dst+j,d,(size_t)m); d+=m; }
            j+=m; } }
    }
    #undef RD16
    *ow=width; *oh=height; *ohx=hotx; *ohy=hoty; return raw;
}

/* decompress NPC `npc`'s full conversation script from CONVERSE.A (4-byte
 * offset lib, each entry LZW). Returns malloc'd bytes + *len, or NULL. */
static uint8_t *conv_script(const uint8_t *f, long flen, int npc, int32_t *len)
{
    int i=0; while(i*4+4<=flen && (f[i*4]|f[i*4+1]<<8|f[i*4+2]<<16|((uint32_t)f[i*4+3]<<24))==0) i++;
    long count=(f[i*4]|f[i*4+1]<<8|f[i*4+2]<<16|((uint32_t)f[i*4+3]<<24))/4;
    if(npc<0||npc>=count) return NULL;
    #define OFF(j) (long)(f[(j)*4]|f[(j)*4+1]<<8|f[(j)*4+2]<<16|((uint32_t)f[(j)*4+3]<<24))
    long s=OFF(npc); if(!s) return NULL;
    long e=flen; for(long j=npc+1;j<count;j++){ long o=OFF(j); if(o){e=o;break;} }
    #undef OFF
    int32_t usz=u6lzw_unpacked_size(f+s,(int32_t)(e-s));
    int32_t cap=(usz>0)?usz:(int32_t)(e-s);
    uint8_t *d=malloc((size_t)cap+4);
    int32_t got=u6lzw_decompress(f+s,(int32_t)(e-s),d,cap+4);
    if(got<=0){ free(d); return NULL; } *len=got; return d;
}

/* slurp a full path (with an optional fallback path); NULL on failure */
static uint8_t *slurp_path(const char *path, const char *fallback, long *n)
{
    FILE *f = fopen(path, "rb");
    if (!f && fallback) f = fopen(fallback, "rb");
    if (!f) return NULL;
    fseek(f,0,SEEK_END); *n=ftell(f); fseek(f,0,SEEK_SET);
    uint8_t *b=malloc((size_t)*n); if(fread(b,1,(size_t)*n,f)!=(size_t)*n){fclose(f);free(b);return NULL;}
    fclose(f); return b;
}

/* Decode Nuvie's roof_map_00.dat (sparse RLE of u16-per-tile, little-endian) into a
 * per-tile indoor flag (roof tile != 0 => indoor). Format (Map::loadRoofData): a
 * stream of records [u16 skip][u8 run][run x u16 tile]; ptr advances `skip` tiles
 * then writes `run` tile values. See docs/rules/lighting.md §4. Returns roofed-tile
 * count, or -1 if the file is absent/unreadable (caller falls back to floor-tiles). */
#define WORLDW 1024
#define INDOOR_N (WORLDW*WORLDW/8)        /* the indoor bitmap: 1 bit/tile, bit x&7 of byte idx>>3 */
static long load_roof_indoor(const char *dir, uint8_t *bits /* INDOOR_N */)
{
    long rn; uint8_t *rd = NULL;
    const char *envp = getenv("ROOF_MAP");
    char relp[1200]; snprintf(relp, sizeof relp, "%s/roof_map_00.dat", dir);
    if (envp)  rd = slurp_path(envp, NULL, &rn);
    if (!rd)   rd = slurp_path(relp, "build/roof_map_00.dat", &rn);
    if (!rd || rn < 3) { free(rd); return -1; }
    memset(bits, 0, INDOOR_N);
    long p = 0, idx = 0, nroof = 0;
    while (p + 3 <= rn){
        int skip = rd[p] | (rd[p+1] << 8); p += 2;
        int run  = rd[p++];
        idx += skip;
        for (int i = 0; i < run && p + 2 <= rn; i++){
            int val = rd[p] | (rd[p+1] << 8); p += 2;
            if (idx >= 0 && idx < WORLDW*WORLDW && val){ bits[idx >> 3] |= (uint8_t)(1 << (idx & 7)); nroof++; }
            idx++;
        }
    }
    free(rd);
    return nroof;
}

/* Build the per-tile INDOOR bitmap (U6WI). See docs/rules/lighting.md §4. PRIMARY
 * source = Nuvie's roof_map_00.dat (exact ScummVM match: only the ~2433 roofed tiles
 * — Lord British's castle + one other structure — are indoor; town shops stay lit by
 * day). FALLBACK (file absent) = U6's own manmade FLOOR/CARPET tiles + wall-dilate
 * (self-contained, but over-darkens: it marks every shop interior). Output: 1 bit/
 * tile (131072 B, idx=y*1024+x), byte-RLE'd {u16 count, u8 value} big-endian summing
 * to 131072. Returns malloc'd RLE (*out_len) or NULL.
 * Worked on bit planes (128 KB each), not a byte per tile: the converter also runs on a
 * 4 MB Atari. */
static uint8_t *build_indoor_rle(const char *dir, const uint8_t *mapb, long mn,
                                 const uint8_t *chk, long cn, const uint8_t *tflag,
                                 const u6_object_t *objs, int32_t nobj, const uint8_t *bt,
                                 const uint8_t *lookd, long look_len,
                                 int startx, int starty, long *out_len)
{
    *out_len = 0;
    uint8_t *bits = malloc(INDOOR_N);     /* indoor (the fallback: floor/carpet, then the walls that join) */
    if (!bits) { printf("indoor: OOM\n"); return NULL; }
    const char *src; int32_t nfloor = 0, nwall = 0;
    uint8_t pc[256];
    for (int v = 0; v < 256; v++){ int k = 0; for (int b = 0; b < 8; b++) k += (v >> b) & 1; pc[v] = (uint8_t)k; }

    long nroof = load_roof_indoor(dir, bits);
    if (nroof >= 0){
        src = "roof_map_00.dat (ScummVM)"; nfloor = (int32_t)nroof;
    } else {
        /* fallback: floor/carpet tiles + wall-dilate */
        src = "floor-tile FALLBACK (no roof_map_00.dat)";
        u6map_t m;
        if (!u6map_load(&m, mapb, (int32_t)mn, chk, (int32_t)cn)){ printf("indoor: u6map_load failed\n"); free(bits); return NULL; }
        uint8_t *bar = calloc(INDOOR_N, 1);                  /* barrier (wall) plane */
        if (!bar) { printf("indoor: OOM\n"); free(bits); return NULL; }
        memset(bits, 0, INDOOR_N);
        static uint8_t isfloor[NTILES]; memset(isfloor, 0, sizeof isfloor);
        { int prev = -1; long pos = 0;
          while (pos + 2 <= look_len){
              int ix = lookd[pos] | (lookd[pos+1] << 8); pos += 2; if (ix >= NTILES) break;
              const char *s = (const char *)&lookd[pos]; int sl = (int)strlen(s); pos += sl + 1;
              int fl = (strstr(s, "floor") || strstr(s, "carpet")) ? 1 : 0;
              for (int t = prev+1; t <= ix && t < NTILES; t++) isfloor[t] = (uint8_t)fl;
              prev = ix;
          } }
        #define BND(t) ((t) >= 0 && (t) < NTILES && (tflag[0x800 + (t)] & 0x04))
        #define FLR(t) ((t) >= 0 && (t) < NTILES && isfloor[t])
        /* The surface is 128x128 chunks of 8x8 tiles, so a row of 8 tiles is one of 8 rows of one of
         * 1024 chunks: pack each of those once (barrier byte, floor byte; bit b = tile b), and a map
         * row is a lookup per chunk. Entry 1024 stands for a chunk number off the end: all tile 0. */
        { uint8_t cell[256];
          for (int t = 0; t < 256; t++) cell[t] = (uint8_t)((BND(t) ? 1 : 0) | (FLR(t) ? 2 : 0));
          uint8_t *packed = malloc((U6_CHUNK_COUNT + 1) * 16L);
          if (!packed) { printf("indoor: OOM\n"); free(bar); free(bits); return NULL; }
          for (long c = 0; c <= U6_CHUNK_COUNT; c++) for (int wy = 0; wy < 8; wy++){
              uint8_t f = 0, w = 0;
              for (int b = 0; b < 8; b++){
                  int t = (c < U6_CHUNK_COUNT && (c+1)*64 <= cn) ? m.chunks[c*64 + wy*8 + b] : 0;
                  uint8_t k = cell[t]; w |= (uint8_t)((k & 1) << b); f |= (uint8_t)(((k >> 1) & 1) << b); }
              packed[c*16 + wy*2] = w; packed[c*16 + wy*2 + 1] = f; }
          uint8_t *fp = bits, *bp = bar;
          for (int y = 0; y < WORLDW; y++){
              if (!(y & 63)) cv_tick();
              uint16_t rowc[U6_SURFACE_CHUNKS]; u6map_surface_row_chunks(&m, y, rowc);
              for (int cx = 0; cx < U6_SURFACE_CHUNKS; cx++){
                  unsigned c = rowc[cx]; if (c > U6_CHUNK_COUNT) c = U6_CHUNK_COUNT;
                  const uint8_t *k = packed + ((unsigned long)c << 4) + (y & 7)*2;
                  *bp++ = k[0]; *fp++ = k[1]; }
          }
          free(packed); }
        for (int32_t i = 0; i < nobj; i++){
            if (objs[i].z != 0) continue;
            int x = objs[i].x, y = objs[i].y;
            if (x < 0 || x >= WORLDW || y < 0 || y >= WORLDW) continue;
            int base = u6_basetile(bt, objs[i].obj_n);
            if (FLR(base)) bits[(long)y*(WORLDW/8) + (x >> 3)] |= (uint8_t)(1 << (x & 7));
        }
        /* wall-dilate: a barrier that is not indoor joins the inside when a neighbour (4-way, the
         * map wraps) is indoor and not a barrier. Joining only sets bits where the barrier plane is
         * set, so "indoor and not a barrier" never changes and the planes can be marked in place.
         * Bit b of byte i is x = 8i+b: the west neighbour is bit b-1 (bit 7 of byte i-1 for b=0). */
        #define G(r, i) (bits[(r) + ((i) & (WORLDW/8-1))] & (uint8_t)~bar[(r) + ((i) & (WORLDW/8-1))])
        for (int y = 0; y < WORLDW; y++){
            if (!(y & 63)) cv_tick();
            long cur = (long)y*(WORLDW/8), up = (long)((y-1)&(WORLDW-1))*(WORLDW/8), dn = (long)((y+1)&(WORLDW-1))*(WORLDW/8);
            for (int i = 0; i < WORLDW/8; i++){
                uint8_t lone = bar[cur+i] & (uint8_t)~bits[cur+i];
                if (!lone) continue;
                uint8_t g = G(cur, i);
                uint8_t nb = G(up, i) | G(dn, i) | (uint8_t)(g << 1) | (uint8_t)(G(cur, i-1) >> 7)
                                                 | (uint8_t)(g >> 1) | (uint8_t)(G(cur, i+1) << 7);
                uint8_t add = lone & nb;
                if (add){ bits[cur+i] |= add; nwall += pc[add]; }
            }
        }
        #undef G
        #undef BND
        #undef FLR
        free(bar);
        int32_t nset = 0; for (long i = 0; i < INDOOR_N; i++) nset += pc[bits[i]];
        nfloor = nset - nwall;                               /* floor tiles, before the walls joined */
    }

    /* byte-RLE: count the runs, then fill a buffer of exactly that size */
    int N = INDOOR_N; long rl = 0;
    for (int i = 0; i < N; ){ int v = bits[i], run = (int)cv_run(bits+i, N-i < 65535 ? N-i : 65535, v);
        rl += 3; i += run; }
    uint8_t *rle = malloc((size_t)rl + 16); rl = 0;
    if (!rle) { printf("indoor: OOM\n"); free(bits); return NULL; }
    for (int i = 0; i < N; ){
        int v = bits[i], run = (int)cv_run(bits+i, N-i < 65535 ? N-i : 65535, v);
        rle[rl++] = (uint8_t)((run>>8)&0xFF); rle[rl++] = (uint8_t)(run&0xFF); rle[rl++] = (uint8_t)v;
        i += run;
    }
#ifndef __m68k__                                          /* (the Atari's output is compared with the host's) */
    { int o = 0, ok = 1;                                  /* RLE round-trip self-check */
      for (long r = 0; r+3 <= rl && o < N; r += 3){ int cnt = (rle[r]<<8)|rle[r+1], vv = rle[r+2];
          while (cnt-- > 0 && o < N){ if (bits[o] != vv) ok = 0; o++; } }
      if (!ok || o != N) printf("indoor: RLE self-check FAILED (o=%d/%d)\n", o, N); }
#endif

#ifndef U6E_AMIGA
    printf("indoor: source=%s; %d tiles%s (%.2f%%); RLE %d->%ld bytes\n",
           src, nfloor+nwall, nwall?" (incl dilated walls)":"", 100.0*(nfloor+nwall)/(WORLDW*WORLDW), N, rl);
#else
    { long h = (long)((long long)(nfloor+nwall)*10000/(WORLDW*WORLDW));      /* hundredths: no doubles (quant_rms) */
      printf("indoor: source=%s; %ld tiles%s (%ld.%02ld%%); RLE %ld->%ld bytes\n",
             src, (long)(nfloor+nwall), nwall?" (incl dilated walls)":"", h/100, h%100, (long)N, rl); }
#endif
    { struct { int x,y; const char *l; } ck[] = {
          {startx,starty,"start"},{316,367,"throne"},{313,350,"kitchen"},{303,355,"courtyard?"},
          {0,0,"open"},{500,500,"open"},{800,200,"open"} };
      for (unsigned k = 0; k < sizeof ck/sizeof*ck; k++){
          int i = ck[k].y*WORLDW + ck[k].x;
          printf("   (%d,%d) %-11s : %s\n", ck[k].x, ck[k].y, ck[k].l, ((bits[i >> 3] >> (i & 7)) & 1) ? "INDOOR" : "outdoor"); }
    }
    free(bits);
    *out_len = rl; return rle;
}

/* Darkening LUTs (U6WJ) for the lighting overlay (docs/rules/lighting.md §3). NLEV
 * brightness levels; lut[lev][i] = the palette index nearest to colour i scaled toward
 * black by lev/(NLEV-1) (lev 0 = black, NLEV-1 = identity), the lowest index on a tie.
 * The engine applies darklut[light>>5] to each map cell. Built at conversion time, not at
 * game start: 4096 nearest-colour searches over 256 colours.
 * The search walks the palette in order of red outward from the target's red and stops in
 * each direction once the red difference alone is past the best distance, which visits a
 * fraction of the 256 colours on a 68000 and finds the same entry as a full scan.
 * NLEV must match the engine's (render/gamedemo.c). Palette is RGB6 (u6pal, 0..63). */
#define NLEV 16
static void build_darklut(const uint8_t *pal, uint8_t lut[NLEV][256])
{
    uint32_t sq[511];                       /* squares of -255..255: a table read, not a muls.w (70 cycles) */
    for (int i = 0; i < 511; i++) sq[i] = (uint32_t)((i-255)*(i-255));
    const uint32_t *sq0 = sq + 255;
    /* the palette by red, index order within a red (a counting sort); first[v] = the first
     * position whose red is >= v */
    uint8_t ord[256]; int first[257] = { 0 };
    for (int j = 0; j < 256; j++) first[pal[j*3] + 1]++;
    for (int v = 0; v < 256; v++) first[v + 1] += first[v];
    { int at[256]; for (int v = 0; v < 256; v++) at[v] = first[v];
      for (int j = 0; j < 256; j++) ord[at[pal[j*3]]++] = (uint8_t)j; }
    for (int lev = 0; lev < NLEV; lev++)
        for (int i = 0; i < 256; i++){
            uint16_t rem;                   /* value * level / (NLEV-1) fits the 16-bit forms */
            int tr = divu16(mulu16(pal[i*3], (uint16_t)lev), NLEV-1, &rem), tg = divu16(mulu16(pal[i*3+1], (uint16_t)lev), NLEV-1, &rem),
                tb = divu16(mulu16(pal[i*3+2], (uint16_t)lev), NLEV-1, &rem);
            const uint32_t *sg = sq0 - tg, *sb = sq0 - tb;
            int best = 256; uint32_t bd = 0xffffffffu;
            int up = first[tr], dn = up - 1;
            while (up < 256 || dn >= 0){
                if (up < 256){
                    const uint8_t *p = pal + ord[up]*3;
                    uint32_t dr = sq0[p[0] - tr];
                    if (dr > bd) up = 256;          /* every colour further up is redder still */
                    else { uint32_t d = dr + sg[p[1]] + sb[p[2]]; int j = ord[up];
                           if (d < bd || (d == bd && j < best)){ bd = d; best = j; } up++; }
                }
                if (dn >= 0){
                    const uint8_t *p = pal + ord[dn]*3;
                    uint32_t dr = sq0[p[0] - tr];
                    if (dr > bd) dn = -1;
                    else { uint32_t d = dr + sg[p[1]] + sb[p[2]]; int j = ord[dn];
                           if (d < bd || (d == bd && j < best)){ bd = d; best = j; } dn--; }
                }
            }
            lut[lev][i] = (uint8_t)best;
        }
}

/* Load an 8-bit BMP (roof_tiles.bmp) into a top-down W*H index buffer (palette ignored;
 * it matches U6's). Tries $ROOF_TILES, build/, then <dir>/. Returns malloc'd pixels. */
static uint8_t *load_bmp8(const char *dir, int *ow, int *oh)
{
    const char *tp = getenv("ROOF_TILES"); if(!tp) tp = "build/roof_tiles.bmp";
    long bn; uint8_t *b = slurp_path(tp, NULL, &bn);
    if(!b){ char p[1200]; snprintf(p,sizeof p,"%s/roof_tiles.bmp",dir); b = slurp_path(p,NULL,&bn); }
    if(!b || bn<54 || b[0]!='B' || b[1]!='M'){ free(b); return NULL; }
    #define LE16(o) ((b)[o]|((b)[(o)+1]<<8))
    #define LE32(o) ((uint32_t)(b)[o]|((uint32_t)(b)[(o)+1]<<8)|((uint32_t)(b)[(o)+2]<<16)|((uint32_t)(b)[(o)+3]<<24))
    uint32_t doff=LE32(10); int W=(int)LE32(18), H=(int)LE32(22), bpp=LE16(28);
    if(W<=0||H<=0||bpp!=8){ printf("roof bmp %dx%d %dbpp unsupported\n",W,H,bpp); free(b); return NULL; }
    int stride=(W+3)&~3;
    uint8_t *pix=malloc((size_t)W*H);
    for(int y=0;y<H;y++) memcpy(pix+(size_t)y*W, b+doff+(size_t)(H-1-y)*stride, (size_t)W); /* flip bottom-up */
    #undef LE16
    #undef LE32
    free(b); *ow=W; *oh=H; return pix;
}

/* Decoded .SHP files. Each .SHP is one whole-file LZW stream, so decoding it once per shape was
 * most of the build time on a 68000. The front-end asks for shapes file by file but comes back
 * to the small files (BLOCKS, MONTAGE) between the big ones, so files up to SHP_SMALL bytes stay
 * decoded (about 100 KB for U6) and one slot holds the current big file (INTRO_2.SHP, 226 KB). */
#define SHP_SMALL (64L*1024)
#define SHP_SLOTS 12
typedef struct { char name[16]; uint8_t *data; int32_t len; } shp_slot_t;
static shp_slot_t shp_cache[SHP_SLOTS];   /* [0] = the big file; [1..] = small files */

static void shp_flush(void)
{
    for (int i = 0; i < SHP_SLOTS; i++) { free(shp_cache[i].data); shp_cache[i].data = NULL; shp_cache[i].name[0] = 0; }
}

/* -> the decoded bytes of `name` (owned by the cache, valid until the next call), or NULL */
static const uint8_t *shp_get(const char *dir, const char *name, int32_t *dn)
{
    for (int i = 0; i < SHP_SLOTS; i++)
        if (shp_cache[i].data && strcmp(shp_cache[i].name, name) == 0) { *dn = shp_cache[i].len; return shp_cache[i].data; }
    long n; uint8_t *raw = slurp(dir, name, &n);
    if (!raw) return NULL;
    uint8_t *d = raw; int32_t len = (int32_t)n;
    int32_t un = u6lzw_unpacked_size(raw, (int32_t)n);
    if (un > 0) { d = malloc((size_t)un); len = d ? u6lzw_decompress(raw, (int32_t)n, d, un) : -1; free(raw); }
    if (!d || len < 0) { free(d); return NULL; }
    int slot = 0;                                   /* big, or no free small slot: the big slot */
    if (len <= SHP_SMALL)
        for (int i = 1; i < SHP_SLOTS; i++) if (!shp_cache[i].data) { slot = i; break; }
    free(shp_cache[slot].data);
    shp_cache[slot].data = d; shp_cache[slot].len = len;
    snprintf(shp_cache[slot].name, sizeof shp_cache[slot].name, "%s", name);
    *dn = len; return d;
}

/* Decode shape `idx` of a U6 .SHP (whole-file LZW) -> malloc'd W*H 8-bit indexed
 * pixels + dims, or NULL (docs/formats/shapes.md; front-end title/menu/intro art). */
static uint8_t *load_shape(const char *dir, const char *name, int idx, int *ow, int *oh)
{
    int32_t dn; const uint8_t *d = shp_get(dir, name, &dn);
    cv_tick();
    if(!d) return NULL;
    int w=0,h=0; uint8_t *out=NULL;                 /* decoded straight into a block of its size */
    if(!u6shape_size(d,dn,idx,&w,&h) || (int32_t)w*h > 512*512 || !(out=malloc((size_t)w*h))) return NULL;
    if(!u6shape_decode(d,dn,idx,&w,&h,out,(int32_t)w*h)){ free(out); return NULL; }
    *ow=w; *oh=h;
    return out;
}

/* like load_shape, and also returns the shape's hotspot (origin) — nuvie draws a sprite at
 * (x - hot_x, y - hot_y); the intro's lightning bolts/strikes are the shapes that need it. */
static uint8_t *load_shape_hot(const char *dir, const char *name, int idx, int *ow, int *oh, int *hx, int *hy)
{
    int32_t dn; const uint8_t *d = shp_get(dir, name, &dn); *hx=*hy=0;
    if(!d) return NULL;
    u6shape_hotspot(d,dn,idx,hx,hy);
    return load_shape(dir,name,idx,ow,oh);
}

/* Load PALETTES.INT sub-palette `idx` as 256 x 6-bit RGB (768B, values 0..63) — the
 * intro/cutscene palettes. Format (per nuvie ScriptCutscene::set_palette): 0x240 bytes
 * per palette, 256 colours x 3 channels x 6 bits BIT-PACKED (LSB-first), value is the
 * DAC 6-bit level (our pack palette is 6-bit). Returns 1 on success. (shapes.md /
 * palette_cycling.md.) Also forces idx 254=black, 255=white for the caption strip. */
static int load_intpal(const char *dir, int idx, uint8_t out[768])
{
    long n; uint8_t *raw = slurp(dir, "PALETTES.INT", &n);
    if(!raw) return 0;
    long base = (long)idx*0x240;
    if(base+0x240 > n){ free(raw); return 0; }
    const uint8_t *buf = raw + base;
    for(int i=0;i<256;i++) for(int j=0;j<3;j++){
        int bit=i*18+j*6, bp=bit/8, sh=bit%8;
        int c = ((buf[bp] + (buf[bp+1]<<8)) >> sh) & 0x3F;
        out[i*3+j] = (uint8_t)c;                       /* keep 6-bit for the pack */
    }
    out[254*3]=out[254*3+1]=out[254*3+2]=0;            /* caption strip: black */
    out[255*3]=out[255*3+1]=out[255*3+2]=63;           /* caption text : white */
    free(raw);
    return 1;
}

/* One intro-scene layer: shape index + screen offset (nuvie sprite x,y). Most shapes
 * self-position (hotspot 0,0), but overlay sprites are placed by the intro at a fixed
 * (dx,dy) — e.g. the lounge avatar at (0,63), the remote at (143,91). */
typedef struct { int idx, dx, dy; } ishape_t;

/* Composite a list of shapes from a U6 .SHP onto a cw x ch canvas: each block at
 * (dx+leftX+blockx, dy+upperY+blocky). Block pixels are written LITERALLY (a covered
 * index 0 is opaque black); only pixels no block covers stay as the caller's prefill
 * (0 = black for a full-screen background, U6SHAPE_TRANSPARENT for an overlay layer).
 * Rebuilds whole intro scenes (base + overlays, or a wide pan panorama) at build
 * time. (shapes.md "Transparency"; nuvie.) */
static void compose_shapes(const char *dir, const char *file, const ishape_t *shp, int nsh,
                           uint8_t *canvas, int cw, int ch)
{
    int32_t dn; const uint8_t *d = shp_get(dir, file, &dn);
    if(!d) return;
    uint32_t off0 = (uint32_t)(d[4]|(d[5]<<8)|(d[6]<<16)|((uint32_t)d[7]<<24));
    int nshapes = (int)((off0-4)/4);
    const uint8_t *end = d+dn;
    for(int k=0;k<nsh;k++){
        int idx=shp[k].idx, ox=shp[k].dx, oy=shp[k].dy;
        if(idx<0||idx>=nshapes) continue;
        uint32_t off = (uint32_t)(d[4+idx*4]|(d[5+idx*4]<<8)|(d[6+idx*4]<<16)|((uint32_t)d[7+idx*4]<<24));
        if(off+8>(uint32_t)dn) continue;
        const uint8_t *sh=d+off;
        int lX=sh[2]|(sh[3]<<8), uY=sh[4]|(sh[5]<<8);
        const uint8_t *p=sh+8;
        while(p+6<=end){
            int dl=p[0]|(p[1]<<8); p+=2; if(dl==0) break;
            int blen=dl>>1, flag=dl&1;
            int px=ox+lX+(int16_t)(p[0]|(p[1]<<8)); p+=2;
            int py=oy+uY+(int16_t)(p[0]|(p[1]<<8)); p+=2;
            int wrote=0;
            /* the block's row (NULL off the canvas; canvases are < 32768 wide and high, so a
             * 16-bit multiply); each run is clipped to it once */
            uint8_t *row=((unsigned)py<(unsigned)ch)?canvas+muls16((int16_t)py,(int16_t)cw):NULL;
            while(wrote<blen && p<end){
                if(flag){ int b=*p++, cnt=b>>1;
                    if(b&1){ uint8_t v=(p<end)?*p++:0;
                        int a=px<0?0:px, e=px+cnt>cw?cw:px+cnt;
                        if(row&&a<e) memset(row+a,v,(size_t)(e-a));
                        px+=cnt; }
                    else   { int n=cnt<end-p?cnt:(int)(end-p);
                        int a=px<0?0:px, e=px+n>cw?cw:px+n;
                        if(row&&a<e) memcpy(row+a,p+(a-px),(size_t)(e-a));
                        p+=n; px+=n; }
                    wrote+=cnt;
                } else { int n=blen-wrote<end-p?blen-wrote:(int)(end-p);    /* plain literal: the rest of the block */
                    int a=px<0?0:px, e=px+n>cw?cw:px+n;
                    if(row&&a<e) memcpy(row+a,p+(a-px),(size_t)(e-a));
                    p+=n; px+=n; wrote+=n; }
            }
        }
    }
}

/* Extract the gypsy's 28 virtue questions from the user's U.EXE at build time. CLEAN-ROOM:
 * these strings are NOT in a data file and are NOT shipped or committed — they live only in
 * the user's own executable and go straight into the (never-committed) build-artifact pack.
 * Located STRUCTURALLY, not by any hardcoded copyrighted anchor: partition the file into
 * "pages" (contiguous NUL-terminated word-wrap fragments joined until a '%c' terminator) and
 * take the unique run of 28 consecutive pages that each contain " A) " and " B) " and end in
 * "?". They come out in canonical U6 order (Q1 Honesty|Compassion .. Q28 Spirituality|Humility);
 * in every question the A) option is the lower-indexed virtue, B) the higher. Fills qbuf[q]
 * (NUL-terminated, the closing %c as letter 0x7F, U6.SET's closing mark: rules/u6_front_end.md §1). Returns the
 * number extracted (0 = U.EXE absent/unknown). */
#define GQ_MAX 28
#define GQ_LEN 320
static int extract_questions(const char *dir, char qbuf[GQ_MAX][GQ_LEN])
{
    char path[1024]; snprintf(path,sizeof path,"%s/U.EXE",dir);
    long n; uint8_t *d=slurp_path(path,NULL,&n);
    if(!d){ printf("chargen questions: U.EXE not found -> generic prompts\n"); return 0; }
    /* the pages of the current run of question pages (a ring of the last GQ_MAX), not every page */
    typedef struct { long off; char text[GQ_LEN]; } page_t;
    page_t *pg=malloc(sizeof(page_t)*GQ_MAX); int npg=0, run=0;
    if(!pg){ free(d); printf("chargen questions: out of memory -> generic prompts\n"); return 0; }
    long i=0;
    while(i<n && npg<2048 && run<GQ_MAX){
        long j=i; while(j<n && d[j]!=0) j++;               /* first NUL-terminated string */
        int flen=(int)(j-i), ok=flen>0;
        for(int k=0;k<flen && ok;k++){ uint8_t c=d[i+k]; if(c<32||c>=127) ok=0; }
        if(!ok){ i=j+1; continue; }
        char acc[GQ_LEN]; int al=0; long k=i; int done=0;   /* join fragments until "%c" */
        while(!done){
            long m=k; while(m<n && d[m]!=0) m++;
            int fl=(int)(m-k), fok=fl>0;
            for(int t=0;t<fl && fok;t++){ uint8_t c=d[k+t]; if(c<32||c>=127) fok=0; }
            if(!fok) break;
            for(int t=0;t<fl && al<GQ_LEN-1;t++) acc[al++]=(char)d[k+t];
            k=m+1;
            if(al>=2 && acc[al-2]=='%' && acc[al-1]=='c') done=1;
            if(al>=GQ_LEN-1) break;
        }
        if(done && al>=2){
            acc[al-2]=0; al-=2;                              /* strip the "%c" terminator */
            int qf = (al>4 && strstr(acc," A) ") && strstr(acc," B) ") && acc[al-1]=='?');
            run = qf ? run+1 : 0;
            if(qf){ pg[npg%GQ_MAX].off=i; memcpy(pg[npg%GQ_MAX].text,acc,(size_t)al+1); }
            npg++;
            i=k;
        } else i=j+1;
    }
    if(run<GQ_MAX){ printf("chargen questions: no 28-run found in U.EXE -> generic prompts\n"); free(pg); free(d); return 0; }
    int best=npg-GQ_MAX;                                     /* the first page of the run */
    for(int q=0;q<GQ_MAX;q++){
        snprintf(qbuf[q],GQ_LEN,"%s",pg[(best+q)%GQ_MAX].text);
        size_t L=strlen(qbuf[q]); if(L<GQ_LEN-1){ qbuf[q][L]=0x7f; qbuf[q][L+1]=0; }
    }
    printf("chargen questions: extracted %d from U.EXE @%#lx\n", GQ_MAX, pg[best%GQ_MAX].off);
    free(pg); free(d); return GQ_MAX;
}

/* Extract the intro cutscene NARRATION (15 pages) from the user's U.EXE at build time. CLEAN-ROOM:
 * these strings live only in the user's own executable and go straight into the (never-committed)
 * build-artifact pack — never shipped or hardcoded. Located STRUCTURALLY, not by any copyrighted
 * anchor: the narration is the contiguous run of prose fragments immediately after the intro asset-
 * filename block (a run of >=5 "introN.ext" fragments), grouped into PAGES by the rule "join
 * NUL-terminated word-wrap fragments until one whose last byte is sentence punctuation (.!?)".
 * Line breaks inside a page stay (the engine wraps the rest). Stops at the gypsy region
 * (first fragment containing "%c") or IP_MAX pages. Fills pages[] (NUL-terminated). Returns count. */
#define IP_MAX 16
#define IP_LEN 256
static int extract_intro(const char *dir, char pages[IP_MAX][IP_LEN])
{
    char path[1024]; snprintf(path,sizeof path,"%s/U.EXE",dir);
    long n; uint8_t *d=slurp_path(path,NULL,&n);
    if(!d){ printf("intro narration: U.EXE not found -> engine paraphrase\n"); return 0; }
    /* find the intro asset-filename block: a run of >=5 consecutive "intro...<.ext>" fragments
     * (printable, no spaces, contains '.'). The narration begins at the first prose fragment after. */
    long i=0, start=-1; int run=0;
    while(i<n){
        long j=i; while(j<n && d[j]) j++;
        int L=(int)(j-i);
        int isfn=(L>=8 && L<=12 && !memcmp(d+i,"intro",5));
        if(isfn){ int sp=0,dot=0; for(int k=0;k<L;k++){ if(d[i+k]==' ')sp=1; if(d[i+k]=='.')dot=1; }
                  if(sp||!dot) isfn=0; }
        if(isfn) run++;
        else { if(run>=5){ start=i; break; } run=0; }
        i=j+1;
    }
    if(start<0){ printf("intro narration: filename block not found -> engine paraphrase\n"); free(d); return 0; }
    int np=0; long p=start;
    while(p<n && np<IP_MAX){
        long j=p; while(j<n && d[j]) j++;                  /* peek first fragment of this page */
        int L=(int)(j-p), ok=(L>0);
        for(int k=0;k<L && ok;k++){ uint8_t c=d[p+k]; if(!((c>=32&&c<127)||c==10)) ok=0; }
        if(!ok) break;                                     /* non-text fragment -> region ends */
        int haspc=0; for(int k=0;k+1<L;k++) if(d[p+k]=='%'&&d[p+k+1]=='c') haspc=1;
        if(haspc) break;                                   /* gypsy/question region -> stop */
        char acc[IP_LEN]; int al=0; long k=p;              /* join fragments until one ends in .!? */
        for(;;){
            long m=k; while(m<n && d[m]) m++;
            int fl=(int)(m-k), fok=(fl>0);
            for(int t=0;t<fl && fok;t++){ uint8_t c=d[k+t]; if(!((c>=32&&c<127)||c==10)) fok=0; }
            if(!fok) break;
            for(int t=0;t<fl && al<IP_LEN-1;t++){ acc[al++]=(char)d[k+t]; }
            char last=(char)d[m-1]; k=m+1;
            if(last=='.'||last=='!'||last=='?') break;      /* sentence end -> page complete */
            if(al>=IP_LEN-1) break;
        }
        acc[al]=0;
        while(al>0 && acc[al-1]==' ') acc[--al]=0;          /* trim trailing spaces */
        char*t=acc; while(*t==' ') t++;                     /* trim leading spaces */
        snprintf(pages[np],IP_LEN,"%s",t); np++;
        p=k;
    }
    printf("intro narration: extracted %d pages from U.EXE @%#lx\n", np, (unsigned long)start);
    free(d); return np;
}

/* Extract the intro's two DATA blocks from the user's U.EXE at build time (intro_sequence.md §1b):
 * the gypsy casting choreography (vial/arm/hand/pour positions, liquid sprite numbers, virtue
 * colours) and the living-room TV (channel programs, sprite offsets, news images). CLEAN-ROOM: the
 * bytes live only in the user's executable and go into the never-committed pack; we know each
 * block by its offset, length, Adler-32 and CRC-32 only. A U.EXE build where the block moved is
 * found by rolling the Adler-32 over the file, then confirmed by the CRC. Not found => length 0
 * and the engine leaves those animations out. */
typedef struct { const char *name; long off; int len; uint32_t adler, crc; } ublk_t;
static const ublk_t UBLK[2]={
    { "gypsy", 0x16a25, 1190, 0x56109063u, 0xd8fa202au },
    { "tv",    0x17374,  788, 0x20884298u, 0x3c5527f8u },
};
static uint32_t crc32_of(const uint8_t *p, int n)
{
    uint32_t c=0xffffffffu;
    for(int i=0;i<n;i++){ c^=p[i]; for(int k=0;k<8;k++) c=(c>>1)^(0xedb88320u&(0u-(c&1u))); }
    return ~c;
}
static long find_ublk(const uint8_t *d, long n, const ublk_t *b)
{
    if(b->off+b->len<=n && crc32_of(d+b->off,b->len)==b->crc) return b->off;
    if(n<b->len) return -1;
    uint32_t a=1, s=0;                                   /* Adler-32 of the first window */
    for(int i=0;i<b->len;i++){ a=(a+d[i])%65521u; s=(s+a)%65521u; }
    /* the roll below reduces by subtraction, not %: each divide is a library call on a 68000 */
    uint32_t lenout[256]; for(int v=0;v<256;v++) lenout[v]=(uint32_t)((b->len*(uint64_t)v)%65521u);
    for(long o=0;;o++){
        if(((s<<16)|a)==b->adler && crc32_of(d+o,b->len)==b->crc) return o;
        if(o+b->len>=n) return -1;
        uint32_t out=d[o], in=d[o+b->len];               /* roll: drop d[o], add d[o+len] */
        a=a+65521u-out+in;                     while(a>=65521u) a-=65521u;   /* < 2*65521 */
        s=s+65521u-lenout[out]+a-1u+65521u;    while(s>=65521u) s-=65521u;   /* < 4*65521 */
    }
}
/* Writes [u8 nblk] + nblk x [u16 len][len bytes] into the front-end TEXT section. */
static void write_ublk(const char *dir, FILE *fe)
{
    char path[1024]; snprintf(path,sizeof path,"%s/U.EXE",dir);
    long n=0; uint8_t *d=slurp_path(path,NULL,&n);
    fputc(2,fe);
    for(int k=0;k<2;k++){
        { char tb[1024]; snprintf(tb,sizeof tb,"%s/%s",dir,k?"TV.TBL":"GYPSY.TBL");      /* the ST release's own tables (st_data.md) */
          long tn=0; uint8_t *t=slurp_path(tb,NULL,&tn);
          if(t && tn==UBLK[k].len){ be16(fe,(unsigned)tn); fwrite(t,1,(size_t)tn,fe); free(t); printf("intro data: %s block from %s\n",UBLK[k].name,tb); continue; }
          free(t); }
        long o=d?find_ublk(d,n,&UBLK[k]):-1;
        if(o<0){ be16(fe,0); printf("intro data: %s block not found in U.EXE -> left out\n",UBLK[k].name); continue; }
        be16(fe,(unsigned)UBLK[k].len); fwrite(d+o,1,(size_t)UBLK[k].len,fe);
        printf("intro data: %s block %d bytes from U.EXE @%#lx\n",UBLK[k].name,UBLK[k].len,o);
    }
    free(d);
}

/* ---- CHARGEN CEREMONY TEXT (name/gender prompts + approach + gypsy greeting + flask outro) ----
 * Same clean-room rule as the questions/intro: these strings live ONLY in the user's U.EXE and go
 * straight into the never-committed build-artifact pack. Located STRUCTURALLY.
 *
 * U.EXE text convention (verified by inspecting the user's file): word-wrap fragments are NUL-
 * terminated; a display PAGE spans consecutive fragments and ends when a fragment ends in
 *   "%P" (pause marker) | "%c" (closing speech mark, at the true end) |
 *   a sentence . ! ? WHILE OUTSIDE open speech marks ('"' opens, "%c" closes).
 * That single rule keeps multi-sentence quoted dialogue (and the 28 questions) intact yet splits
 * plain prose per page. "%c" becomes letter 0x7F, U6.SET's closing mark; "%s" (player name) is
 * kept verbatim for the engine to substitute; line breaks stay ("\n\n" parts two paragraphs of ONE
 * page, as on the gypsy's); "%P" is stripped. (rules/u6_front_end.md §1) */
#define CG_LEN 320
#define CG_N   16
#define GARG_N 24                                       /* gargoyle §1B is ~18 pages */
typedef struct {
    char name[CG_LEN], gender[CG_LEN];              /* the two "?\n\n%P" prompts (name, gender)   */
    char approach[CG_N][CG_LEN]; int napproach;     /* woods-approach narration pages (WOODS bg)  */
    char greeting[CG_N][CG_LEN]; int ngreet;        /* gypsy greeting pages (GYPSY bg)            */
    char flask[CG_N][CG_LEN];    int nflask;        /* flask -> sleep -> wake outro pages         */
    char garg[GARG_N][CG_LEN];   int ngarg;         /* §1B gargoyle-sacrifice new-game opening    */
} chargen_text_t;

/* Read one quote-aware page from d[*pp..]; fills out[] (NUL-terminated, markers stripped, leading
 * '"' kept). *reason: 0 sentence, 1 %c, 2 an empty fragment, 3 %P, 4 EOF/non-text. Returns text length. */
static int cg_next_page(const uint8_t *d, long n, long *pp, char *out, int cap, int *reason)
{
    long p=*pp; int al=0, open=0, rsn=4;
    while(p<n){
        long m=p; while(m<n && d[m]) m++;                    /* one NUL-terminated fragment */
        int fl=(int)(m-p);
        if(fl==0){ p=m+1; if(al>0){ rsn=2; break; } continue; }   /* empty fragment = break */
        int ftext=1; for(int k=0;k<fl;k++){ uint8_t c=d[p+k]; if(!((c>=32&&c<127)||c==10)){ ftext=0; break; } }
        if(!ftext){ if(al==0) p=m+1; rsn=4; break; }          /* non-text -> region ends */
        for(int k=0;k<fl;k++){                                /* append, tracking quotes + markers */
            char c=(char)d[p+k];
            if(c=='"') open=1;
            if(c=='%' && k+1<fl){ char nx=(char)d[p+k+1];
                if(nx=='c'){ open=0; k++; if(al<cap-1) out[al++]=0x7f; continue; }   /* closing mark */
                if(nx=='P'){ k++; continue; } }               /* pause marker: drop */
            if(al<cap-1) out[al++]=c;
        }
        char t0=(char)d[m-1], t1=(fl>=2)?(char)d[m-2]:0;
        p=m+1;
        if(t1=='%'&&t0=='P'){ rsn=3; break; }
        if(t1=='%'&&t0=='c'){ rsn=1; break; }
        if((t0=='.'||t0=='!'||t0=='?') && !open){ rsn=0; break; }
        /* else: word-wrap continuation -> keep joining */
    }
    while(al>0 && out[al-1]==' ') al--;                       /* trim trailing spaces */
    out[al]=0; *pp=p; if(reason) *reason=rsn;
    return al;
}

/* Fill `o` from U.EXE. Returns 1 on success (approach+greeting+flask all found), else 0. */
static int extract_chargen(const char *dir, chargen_text_t *o)
{
    memset(o,0,sizeof *o);
    char path[1024]; snprintf(path,sizeof path,"%s/U.EXE",dir);
    long n; uint8_t *d=slurp_path(path,NULL,&n);
    if(!d){ printf("chargen text: U.EXE not found -> placeholder prompts\n"); return 0; }

    /* (1) name + gender = the first two fragments ending in "?\n\n%P" (strip "\n\n%P"). */
    { int got=0; long i=0;
      while(i<n && got<2){ long j=i; while(j<n && d[j]) j++; int L=(int)(j-i);
        if(L>=6 && d[j-1]=='P'&&d[j-2]=='%'&&d[j-3]=='\n'&&d[j-4]=='\n'&&d[j-5]=='?'){
            int keep=L-4; if(keep>CG_LEN-1) keep=CG_LEN-1;    /* drop trailing "\n\n%P", keep '?' */
            char *dst = got==0?o->name:o->gender;
            memcpy(dst,d+i,(size_t)keep); dst[keep]=0; got++; }
        i=j+1; } }

    /* (2) find the intro asset-filename block (>=5 "introN.ext" fragments); prose starts after it. */
    long start=-1; { long i=0; int run=0;
      while(i<n){ long j=i; while(j<n && d[j]) j++; int L=(int)(j-i);
        int isfn=(L>=8 && L<=12 && !memcmp(d+i,"intro",5));
        if(isfn){ int sp=0,dot=0; for(int k=0;k<L;k++){ if(d[i+k]==' ')sp=1; if(d[i+k]=='.')dot=1; } if(sp||!dot) isfn=0; }
        if(isfn) run++; else { if(run>=5){ start=i; break; } run=0; }
        i=j+1; } }
    if(start<0){ printf("chargen text: intro filename block not found -> placeholder\n"); free(d); return 0; }

    /* (3) walk pages from `start`. Skip the summoning narration (leading .!?-ended pages) up to the
     *     first %c-ended page ("Welcome, O Seeker!") = approach page 1. Then:
     *       approach = 3 pages; greeting = pages until the first question (A)/B)/?);
     *       skip the 28-question run; flask = pages after it, through the title-flourish page. */
    long p=start; char buf[CG_LEN]; int rsn; int seen_welcome=0, in_flask=0, past_q=0;
    while(p<n){
        int L=cg_next_page(d,n,&p,buf,CG_LEN,&rsn);
        if(L<=0 && rsn==4) break;
        if(L<=0) continue;
        int qflag = (L>1 && strstr(buf," A) ") && strstr(buf," B) ") && buf[L-2]=='?' && buf[L-1]==0x7f);
        if(!seen_welcome){ if(rsn==1) seen_welcome=1; else continue; }   /* wait for "Welcome" (%c) */
        if(!past_q){
            if(qflag){ past_q=1; continue; }                             /* first question: stop pre-Q collection */
            if(o->napproach<3){ snprintf(o->approach[o->napproach++],CG_LEN,"%s",buf); }
            else if(o->ngreet<CG_N){ snprintf(o->greeting[o->ngreet++],CG_LEN,"%s",buf); }
            continue;
        }
        if(qflag) continue;                                              /* still inside the question run */
        if(!in_flask){                                                   /* flask outro, thru the "Ultima VI" flourish */
            if(o->nflask<CG_N) snprintf(o->flask[o->nflask++],CG_LEN,"%s",buf);
            if(strstr(buf,"Ultima VI")) in_flask=1;
            continue;
        }
        /* §1B gargoyle-sacrifice opening: the narrative run right after the flask. It ends where the
         * game's non-narrative SYSTEM messages begin (the "game in progress" notice)
         * — that content transition is the structural stop boundary (plus the GARG_N cap). */
        if(strstr(buf,"in progress") || strstr(buf,"Please run")) break;
        if(o->ngarg<GARG_N) snprintf(o->garg[o->ngarg++],CG_LEN,"%s",buf);
    }
    int ok = (o->napproach>0 && o->ngreet>0 && o->nflask>0);
    printf("chargen text: name=%d gender=%d approach=%d greeting=%d flask=%d gargoyle=%d (%s)\n",
           o->name[0]?1:0, o->gender[0]?1:0, o->napproach, o->ngreet, o->nflask, o->ngarg, ok?"ok":"INCOMPLETE");
    if(getenv("CHARGEN_DUMP")){
        printf("  NAME  : %s\n  GENDER: %s\n", o->name, o->gender);
        for(int k=0;k<o->napproach;k++) printf("  appr[%d]: %s\n",k,o->approach[k]);
        for(int k=0;k<o->ngreet;k++)    printf("  greet[%d]: %s\n",k,o->greeting[k]);
        for(int k=0;k<o->nflask;k++)    printf("  flask[%d]: %s\n",k,o->flask[k]);
        for(int k=0;k<o->ngarg;k++)     printf("  garg[%d]: %s\n",k,o->garg[k]);
    }
    free(d); return ok;
}

/* The Acknowledgements and Transfer a Character text from U.EXE, by content, and into the pack only
 * (the rule above). Writes [u16 L][bytes] four times: the credits as they stand (NUL-separated
 * fragments, %F and %P kept; the engine lays them out), the transfer title, its prompt and its
 * "no character" notice (fragments joined, %P dropped). An empty string = not found. */
static long frag_find(const uint8_t *d, long n, const char *needle)
{
    size_t k = strlen(needle);
    for (long i = 0; i + (long)k <= n; i++) if (!memcmp(d + i, needle, k)) { while (i > 0 && d[i-1]) i--; return i; }
    return -1;
}
/* from fragment p, through the first fragment ending "%P": written joined, without the %P */
static void write_frags(FILE *fe, const uint8_t *d, long n, long p)
{
    char out[320]; int len = 0;
    while (p >= 0 && p < n) {
        long m = p; while (m < n && d[m]) m++;
        int fl = (int)(m - p), end = fl >= 2 && d[m-2] == '%' && d[m-1] == 'P';
        if (end) fl -= 2;
        if (len + fl > (int)sizeof out) { len = 0; break; }
        memcpy(out + len, d + p, (size_t)fl); len += fl;
        if (end) break;
        p = m + 1;
    }
    be16(fe, (unsigned)len); fwrite(out, 1, (size_t)len, fe);
}
static void write_menu_text(const char *dir, FILE *fe)
{
    char path[1024]; snprintf(path, sizeof path, "%s/U.EXE", dir);
    long n = 0; uint8_t *d = slurp_path(path, NULL, &n);
    long start = d ? frag_find(d, n, "A Lord British Production%P") : -1;
    long sup = d ? frag_find(d, n, "%FAdditional Support") : -1;
    long end = -1;
    if (start >= 0 && sup > start) {
        long p = sup, m;
        for (;;) { m = p; while (m < n && d[m]) m++;
            if (m >= n) break;
            if (p != sup && m - p >= 2 && d[m-2] == '%' && d[m-1] == 'P') { end = m; break; }
            p = m + 1; }
    }
    if (end > start && end - start < 2000) { be16(fe, (unsigned)(end - start)); fwrite(d + start, 1, (size_t)(end - start), fe); }
    else { be16(fe, 0); printf("acknowledgements: not found in U.EXE\n"); }
    long t = d ? frag_find(d, n, "TRANSFER A CHARACTER%P") : -1;
    if (t >= 0) {
        long q = t; while (q < n && d[q]) q++;
        long ng = frag_find(d, n, "No character found!");
        write_frags(fe, d, n, t);
        write_frags(fe, d, n, q + 1);
        write_frags(fe, d, n, ng);
    } else { be16(fe, 0); be16(fe, 0); be16(fe, 0); printf("transfer text: not found in U.EXE\n"); }
    free(d);
}

/* Extract BOOK.DAT's readable-text entries (signs / plaques / tombstones / books / scrolls).
 * BOOK.DAT is a library (docs/formats/strings.md): a 2-byte-LE offset index — offset[0] = the
 * index size, so entry count = offset[0]/2 — followed by NUL-terminated ASCII entries (\n = line
 * break). COPYRIGHTED game text: extracted at BUILD time, NEVER committed. Fills books[i] (NUL-
 * terminated, \n preserved). Returns the entry count. The engine indexes by (object quality - 1). */
#define BOOK_MAX 256
#define BOOK_LEN 2048
static int extract_books(const char *dir, FILE *f)   /* writes [u16 nbook][nbook x [u16 len][bytes]] */
{
    long n; uint8_t *d = slurp(dir, "BOOK.DAT", &n);
    int idxsz = (d && n >= 4) ? (d[0] | (d[1]<<8)) : 0; /* offset[0] = index size in bytes */
    int cnt = idxsz/2;
    if(!d || n < 4){ free(d); be16(f,0); return 0; }
    if(cnt<1 || cnt>BOOK_MAX || idxsz>n){ free(d); printf("BOOK.DAT: bad index (%d)\n", idxsz); be16(f,0); return 0; }
    be16(f,(unsigned)cnt);
    for(int i=0;i<cnt;i++){
        int off = d[i*2] | (d[i*2+1]<<8), t=0;
        if(off>=idxsz && off<(int)n)                 /* up to the entry's NUL (\n preserved) */
            while(off+t<(int)n && d[off+t] && t<BOOK_LEN-1) t++;
        be16(f,(unsigned)t); if(t) fwrite(d+off,1,(size_t)t,f);
    }
    free(d);
    return cnt;
}

/* Martian Dreams' readable text (md_use.md §3k): MDTEXT.LZC, one stored item per text, read by (object
 * quality - 1) like BOOK.DAT. Lines end CR LF; DOS prints each line that ends in LF and drops what follows
 * the last one (a 0xFF byte in every item). Kept: up to and including the last LF, CRs out. COPYRIGHTED
 * game text: extracted at BUILD time, NEVER committed. Same record as extract_books. */
static int extract_books_lzc(const char *dir, const char *file, uint8_t marker, FILE *f)
{
    long n; uint8_t *d = slurp(dir, file, &n); u6lzc_t lc; static uint8_t out[BOOK_LEN];
    if(!d || !u6lzc_open(&lc, d, (int32_t)n, marker)){ free(d); be16(f,0); return 0; }
    uint8_t *item = scratch(65536, 0);
    int cnt = u6lzc_count(&lc); if(cnt>BOOK_MAX) cnt=BOOK_MAX;
    be16(f,(unsigned)cnt);
    for(int i=0;i<cnt;i++){
        int32_t sz = u6lzc_read(&lc, i, item, 65536), t=0, last=0;
        for(int32_t k=0;k<sz && t<BOOK_LEN-1;k++){ if(item[k]==13) continue; if(!item[k]) break; out[t++]=item[k]; if(item[k]==10) last=t; }
        be16(f,(unsigned)last); if(last) fwrite(out,1,(size_t)last,f);
    }
    free(item); free(d);
    return cnt;
}

/* Build roof DRAWING data (U6WK) from Nuvie's roof_tiles.bmp + roof_map_00.dat.
 * roof_map values index roof_tiles.bmp (5 cols x N rows of 16x16; palette == U6's,
 * transparent index 255). Ship only DISTINCT used roof tiles (dense-indexed) + a sorted
 * [u32 pos, u16 idx] map. Engine overdraws these over roofed cells when the avatar is
 * OUTSIDE (Nuvie drawRoofs). Returns malloc'd tileset (*out_ntiles x 256) + *out_map
 * (nroof x 6 bytes), or NULL if no roof data. See docs/rules/lighting.md §Stage E. */
static uint8_t *build_roof(const char *dir, int *out_ntiles, uint8_t **out_map, long *out_maplen)
{
    *out_ntiles=0; *out_map=NULL; *out_maplen=0;
    int W,H; uint8_t *bmp=load_bmp8(dir,&W,&H);
    if(!bmp){ printf("roof: no roof_tiles.bmp -> roofs disabled\n"); return NULL; }
    int cols=W/16;
    const char *mp=getenv("ROOF_MAP"); if(!mp) mp="build/roof_map_00.dat";
    long rn; uint8_t *rd=slurp_path(mp,NULL,&rn);
    if(!rd){ char p[1200]; snprintf(p,sizeof p,"%s/roof_map_00.dat",dir); rd=slurp_path(p,NULL,&rn); }
    if(!rd){ free(bmp); printf("roof: no roof_map_00.dat -> roofs disabled\n"); return NULL; }
    int32_t *rpos=malloc(sizeof(int32_t)*8192); int *rval=malloc(sizeof(int)*8192), *remap=malloc(sizeof(int)*4096); int nroof=0;
    if(!rpos||!rval||!remap){ free(rpos); free(rval); free(remap); free(rd); free(bmp); printf("roof: out of memory\n"); return NULL; }
    { long p=0,idx=0; while(p+3<=rn && nroof<8192){ int sk=rd[p]|(rd[p+1]<<8); p+=2; int run=rd[p++]; idx+=sk;
        for(int i=0;i<run && p+2<=rn && nroof<8192;i++){ int val=rd[p]|(rd[p+1]<<8); p+=2;
            if(val){ rpos[nroof]=(int32_t)idx; rval[nroof]=val; nroof++; } idx++; } } }
    free(rd);
    for(int i=0;i<4096;i++) remap[i]=-1;
    int ntiles=0;
    for(int i=0;i<nroof;i++){ int v=rval[i]; if(v>=0 && v<4096 && remap[v]<0) remap[v]=ntiles++; }
    uint8_t *tiles=malloc((size_t)ntiles*256);
    for(int v=0;v<4096;v++){ int di=remap[v]; if(di<0) continue;
        int col=v%cols, row=v/cols;
        for(int ty=0;ty<16;ty++)for(int tx=0;tx<16;tx++)
            tiles[di*256+ty*16+tx] = bmp[(size_t)(row*16+ty)*W + (col*16+tx)];
    }
    free(bmp);
    uint8_t *map=malloc((size_t)nroof*6); long ml=0;
    for(int i=0;i<nroof;i++){ uint32_t pp=(uint32_t)rpos[i]; int di=remap[rval[i]];
        map[ml++]=(uint8_t)((pp>>24)&0xFF); map[ml++]=(uint8_t)((pp>>16)&0xFF);
        map[ml++]=(uint8_t)((pp>>8)&0xFF);  map[ml++]=(uint8_t)(pp&0xFF);
        map[ml++]=(uint8_t)((di>>8)&0xFF);  map[ml++]=(uint8_t)(di&0xFF); }
    printf("roof: %d roofed tiles, %d distinct roof-tiles; map %ld B, tileset %d B\n",
           nroof, ntiles, ml, ntiles*256);
    free(rpos); free(rval); free(remap);
    *out_ntiles=ntiles; *out_map=map; *out_maplen=ml; return tiles;
}

/* Parse the actor-inventory chunk (path: [u16 count][count*8] object records) for each
 * actor's READIED gear (docs/formats/objlist.md §3b): a record is readied when
 * (status & 0x18) == 0x18; its owner actor = the x field (b[1]|((b[2]&3)<<8)). Fills
 * weapon[256] (readied weapon obj_n, 0=none) + ac[256] (Σ armour_ac). (combat.md CB3b) */
static void build_actor_gear(const char *path, uint16_t weapon[256], uint8_t ac[256])
{
    for (int i = 0; i < 256; i++){ weapon[i] = 0; ac[i] = 0; }
    if (!path) return;
    long n; uint8_t *d = slurp_path(path, NULL, &n);
    if (!d || n < 2){ free(d); return; }
    int count = d[0] | (d[1] << 8); long p = 2; int nready = 0;
    for (int o = 0; o < count && p + 8 <= n; o++, p += 8){
        const uint8_t *b = d + p;
        if ((b[0] & 0x18) != 0x18) continue;                 /* readied (equipped) only */
        int owner = b[1] | ((b[2] & 0x03) << 8); if (owner < 0 || owner >= 256) continue;
        int obj_n = b[4] | ((b[5] & 0x03) << 8);
        if (weapon_dmg(obj_n) > 0 && weapon[owner] == 0) weapon[owner] = (uint16_t)obj_n;
        if (armour_ac(obj_n) > 0){ int t = ac[owner] + armour_ac(obj_n); ac[owner] = (uint8_t)(t > 255 ? 255 : t); }
        nready++;
    }
    free(d);
    printf("gear: %d readied items; readied party gear:", nready);
    for (int i = 1; i <= 8; i++) if (weapon[i] || ac[i]) printf(" a%d(weapon=%d,ac=%d)", i, weapon[i], ac[i]);
    printf("\n");
}

/* sum the party's spendable GOLD from the inventory chunk: coins are obj_n 88 (OBJ_U6_GOLD),
 * carried in actors' inventories (objlist.md). Party gold = Σ qty of obj_n-88 records owned by
 * a party member (owner actor in the `party` set), including coins nested in a bag. inv chunk =
 * [u16 count][count*8 records]; obj_n=b4|((b5&3)<<8), owner=b1|((b2&3)<<8), qty16=(b7<<8)|b6. */
static int party_gold(const char *path, const uint8_t *objl, long oln){
    if(!path || !objl) return 0;
    long n; uint8_t *d=slurp_path(path, NULL, &n);
    if(!d || n<2){ free(d); return 0; }
    int cnt=d[0]|(d[1]<<8), gold=0;
    if(2+(long)cnt*8>n) cnt=(int)((n-2)/8);
    for(int k=0;k<cnt;k++){ const uint8_t *r=d+2+(long)k*8;
        int objn=r[4]|((r[5]&3)<<8); if(objn!=88) continue;                 /* OBJ_U6_GOLD */
        /* resolve the OWNER: an in-CONTAINER record's x/y bits are a PARENT record index
         * (((y&0x3f)<<10)|x, objblk.md §2) — walk up to the in-inventory holder, whose x
         * IS the owner actor number. (e.g. gold inside a carried bag.) */
        int rec=k, depth=0, owner=-1;
        while(depth++<8){ const uint8_t *b=d+2+(long)rec*8;
            int x=b[1]|((b[2]&3)<<8), loc=b[0]&0x18;
            if(loc==0x08){ int pl=(((((b[2]>>2)|((b[3]&0xf)<<6)))&0x3f)<<10)|x;
                if(pl<0||pl>=cnt||pl==rec) break; rec=pl; continue; }
            if(loc==0x10||loc==0x18) owner=x;
            break; }
        if(owner<1 || owner>=256 || 0x800+owner>=oln || !(objl[0x800+owner]&0x80)) continue; /* party only */
        gold += (r[7]<<8)|r[6];
    }
    free(d);
    return gold;
}

/* Scan the inventory chunk for the Avatar's spellbook (obj 57, in-inventory, owner=1) and collect
 * the known spell numbers from its spell children (obj 58, in-container, quality = U6 spell_num;
 * quality 255 = MAGIC_ALL_SPELLS = every spell). Fills a 128-bit set `known` (spell_num 0..127);
 * sets *all=1 for the all-spells marker. Returns 1 if the Avatar HAS a spellbook. (Nuvie
 * Magic::spellbook_has_spell scans the book by OBJ_MATCH_QUALITY — magic_skills.md §4.) */
static int scan_spellbook(const char *path, uint8_t known[16], int *all){
    *all=0; for(int i=0;i<16;i++) known[i]=0;
    if(!path) return 0;
    long n; uint8_t *d=slurp_path(path,NULL,&n);
    if(!d||n<2){ free(d); return 0; }
    int cnt=d[0]|(d[1]<<8); if(2+(long)cnt*8>n) cnt=(int)((n-2)/8);
    int book=-1;
    for(int k=0;k<cnt;k++){ const uint8_t *r=d+2+(long)k*8;
        int objn=r[4]|((r[5]&3)<<8), loc=r[0]&0x18, owner=r[1]|((r[2]&3)<<8);
        if(objn==57 && (loc==0x10||loc==0x18) && owner==1){ book=k; break; } }   /* OBJ_U6_SPELLBOOK */
    if(book<0){ free(d); return 0; }
    for(int k=0;k<cnt;k++){ const uint8_t *r=d+2+(long)k*8;
        int objn=r[4]|((r[5]&3)<<8), loc=r[0]&0x18;
        if(objn!=58 || loc!=0x08) continue;                                       /* OBJ_U6_SPELL, in-container */
        int x=r[1]|((r[2]&3)<<8), pl=((((r[2]>>2)|((r[3]&0xf)<<6))&0x3f)<<10)|x;   /* parent link (objblk.md §2) */
        if(pl!=book) continue;
        int sn=r[7];                                                              /* quality = spell number */
        if(sn==255) *all=1;                                                        /* MAGIC_ALL_SPELLS */
        else if(sn<128) known[sn>>3]|=(uint8_t)(1<<(sn&7));
    }
    free(d);
    return 1;
}

/* Sum the Avatar's REAGENTS (obj 65..72 = SulfAsh..Mandrake) from the inventory chunk into
 * counts[8] (index obj_n-65). Reagents live in a carried bag, so resolve each record's owner up
 * the parent chain (like party_gold) and keep only actor 1 (the Avatar). qty16 = (b7<<8)|b6 (a
 * reagent's quality is 0, so this is just the byte count). Returns 1 if the Avatar carries any. */
static int scan_reagents(const char *path, uint8_t counts[8]){
    for(int i=0;i<8;i++) counts[i]=0;
    if(!path) return 0;
    long n; uint8_t *d=slurp_path(path,NULL,&n);
    if(!d||n<2){ free(d); return 0; }
    int cnt=d[0]|(d[1]<<8); if(2+(long)cnt*8>n) cnt=(int)((n-2)/8);
    int any=0;
    for(int k=0;k<cnt;k++){ const uint8_t *r=d+2+(long)k*8;
        int objn=r[4]|((r[5]&3)<<8); if(objn<65||objn>72) continue;
        int rec=k, depth=0, owner=-1;                              /* resolve owner up the container chain */
        while(depth++<8){ const uint8_t *b=d+2+(long)rec*8;
            int x=b[1]|((b[2]&3)<<8), loc=b[0]&0x18;
            if(loc==0x08){ int pl=((((b[2]>>2)|((b[3]&0xf)<<6))&0x3f)<<10)|x; if(pl<0||pl>=cnt||pl==rec) break; rec=pl; continue; }
            if(loc==0x10||loc==0x18) owner=x; break; }
        if(owner!=1) continue;                                     /* Avatar only */
        int q=(r[7]<<8)|r[6]; if(q>255) q=255;
        int c=counts[objn-65]+q; counts[objn-65]=(uint8_t)(c>255?255:c); any=1;
    }
    free(d);
    return any;
}

/* Low-colour ST section (U6WW): quantise the 256-colour VGA art to an OPTIMISED 16
 * chosen from the ST's 512-colour (3-bit/channel) hardware gamut — NOT the fixed EGA 16
 * (docs/design/palette_lowcolor.md; the "lazy EGA port" we deliberately beat). ALL work is
 * HOST-side (median-cut, tools/quant.h); the ST does only a 256->16 LUT lookup + 4-plane c2p.
 * The palette is USAGE-WEIGHTED by the tileset pixel histogram, so colours covering more of
 * the art get finer boxes. Fills:
 *   pal_lvl[48] = 16 x {u8 r,u8 g,u8 b} as raw ST 3-bit levels 0..7 (rdr_st packs r<<8|g<<4|b
 *                 straight into a shifter colour register — no runtime maths)
 *   lut[256]    = lut[i] = the 16-colour index nearest to U6PAL colour i (transparent 255 too)
 * Returns the weighted RMS error (0..255 per channel) for the build log. U6PAL is RGB6 (0..63).
 * The side-by-side vs-EGA quality comparison lives in the tools/quantize QA target. */
/* 6-bit VGA level -> 8-bit, (v*255+31)/63, from a table: a 32-bit divide is a library call on
 * the 68000 the Atari-side converter runs on. */
static int rgb6to8(int v)
{
    static int16_t t[256]; static int ready;
    if (!ready) { for (int i = 0; i < 256; i++) t[i] = (int16_t)((i*255+31)/63); ready = 1; }
    return (unsigned)v < 256 ? t[v] : (v*255+31)/63;
}
#define RGB6TO8(v) rgb6to8(v)

/* a 256-colour 6-bit palette as r,g,b bytes in 8 bits; the same palette comes back ~330 times */
static const uint8_t *pal6to8(const uint8_t *pal6)
{
    static uint8_t last[768], pal8[768]; static int have;
    if (!have || memcmp(last, pal6, 768)) {
        for (int i = 0; i < 768; i++) pal8[i] = (uint8_t)RGB6TO8(pal6[i]);
        memcpy(last, pal6, 768); have = 1; }
    return pal8;
}

/* Colour cycling on the ST (docs/formats/palette_cycling.md): the engine can't push a rotated
 * 256-colour palette to 16-colour hardware, so we RESERVE a small contiguous block of the 16 for
 * each rotated U6PAL ramp and rotate just those registers at runtime. fire = U6PAL 224..231
 * (red->orange->yellow, confirmed cycling: throne-room braziers). Reserving costs general slots so
 * keep it small; band 0 (the map) inherits these slots since it copies the U6WW palette. Mirrors
 * the engine's 256-colour CYCLE[] {224,8}. Emitted as the U6WZ pack section {first_slot, nslots}. */
#define ST_CYC_LO    224
#define ST_CYC_LEN   8
#define ST_CYC_SLOTS 3

/* build a weighted RGB8 colour list from a freq[256] U6PAL-index histogram (skips empty entries). */
static int colors_from_freq(const long freq[256], const uint8_t *palb, CCol *col)
{
    int ncol=0;
    for (int i=0;i<256;i++){ if(!freq[i]) continue;
        col[ncol].r=RGB6TO8(palb[i*3]); col[ncol].g=RGB6TO8(palb[i*3+1]); col[ncol].b=RGB6TO8(palb[i*3+2]);
        col[ncol].w=freq[i]; ncol++; }
    return ncol;
}

/* median-cut a weighted RGB8 colour list to 16 on the ST 3-bit gamut: fill pal_lvl[48] (raw 3-bit
 * levels the ST packs straight into a colour register) + lut[256] (nearest of the 16 to each U6PAL
 * colour). snap[16] returns the snapped RGB8 palette (for the RMS metric). Returns the box count. */
static int quantize_colors(CCol *col, int ncol, const uint8_t *palb,
                           uint8_t pal_lvl[48], uint8_t pal_lvl4[48], uint8_t lut[256], CCol snap[16], int nslots)
{
    if (nslots > 16) nslots = 16; if (nslots < 1) nslots = 1;
    CCol pal[16]; int npal=q_median_cut(col,ncol,nslots,pal);
    /* STE 4-bit levels (optional): snap the SAME centroids to the 4-bit gamut (0..15), BEFORE the
     * 3-bit snap below mutates pal. The ST 3-bit and STE 4-bit palettes share centroids + LUT (the
     * nearest box is the same at either precision); only the displayed intensity is finer on STE. */
    q_lv_init();
    if (pal_lvl4) for (int i=0;i<16;i++){ int r=0,g=0,b=0;
        if(i<npal){ r=q_lv4[pal[i].r]; g=q_lv4[pal[i].g]; b=q_lv4[pal[i].b]; }
        pal_lvl4[i*3]=(uint8_t)r; pal_lvl4[i*3+1]=(uint8_t)g; pal_lvl4[i*3+2]=(uint8_t)b; }
    q_snap_pal(pal,npal,3);
    for (int i=0;i<16;i++){ int r=0,g=0,b=0;               /* slots >= npal stay black (a cycle-reserve pass may overwrite them) */
        if(i<npal){ r=q_lv3[pal[i].r]; g=q_lv3[pal[i].g]; b=q_lv3[pal[i].b]; }
        pal_lvl[i*3]=(uint8_t)r; pal_lvl[i*3+1]=(uint8_t)g; pal_lvl[i*3+2]=(uint8_t)b; }
    q_lut(pal,npal,pal6to8(palb),lut);                     /* nearest among the npal general boxes only */
    for (int i=0;i<npal;i++) snap[i]=pal[i];
    return npal;
}

/* Reserve the top `nres` slots of a 16 for a rotated U6PAL ramp (colour cycling on the ST): fill
 * slots [16-nres..15] with nres samples of the ramp [src_lo, src_lo+src_len) (snapped to 3-bit) and
 * route lut[src_lo..src_lo+src_len) onto them IN RAMP ORDER, so when the engine rotates those
 * registers the shifter animates the ramp (fire/water). The general quantise must have used only
 * (16-nres) boxes (call quantize_colors with nslots=16-nres) so no non-ramp pixel lands on these
 * slots. (docs/formats/palette_cycling.md; the ST counterpart of the engine's 256-colour CYCLE[].) */
static void reserve_cycle(uint8_t pal_lvl[48], uint8_t lut[256], const uint8_t *palb,
                          int nres, int src_lo, int src_len, int maxlvl)
{
    int base = 16 - nres;
    for (int s=0; s<nres; s++){
        int si = src_lo + (s*src_len + src_len/2)/nres;          /* centre-sample the ramp */
        if (si >= src_lo+src_len) si = src_lo+src_len-1;
        pal_lvl[(base+s)*3+0]=(uint8_t)((RGB6TO8(palb[si*3+0])*maxlvl+127)/255);   /* maxlvl = 7 (ST) or 15 (STE) */
        pal_lvl[(base+s)*3+1]=(uint8_t)((RGB6TO8(palb[si*3+1])*maxlvl+127)/255);
        pal_lvl[(base+s)*3+2]=(uint8_t)((RGB6TO8(palb[si*3+2])*maxlvl+127)/255);
    }
    if (lut) for (int i=0; i<src_len; i++)                       /* source ramp index -> reserved slot */
        lut[src_lo+i] = (uint8_t)(base + (i*nres)/src_len);
}

/* weighted RMS (0..255/ch) of a freq[256] histogram remapped through lut into the snapped palette.
 * The figures only go to the log. On the Amiga they are whole hundredths (rms_t long, RMS_F / RMS_A print
 * them): its libnix does doubles through the IEEE libraries in LIBS:, which a bare machine lacks. */
#ifndef U6E_AMIGA
typedef double rms_t;
#define RMS_F "%.2f"
#define RMS_A(v) (v)
static double quant_rms(const long freq[256], const uint8_t *palb, const uint8_t lut[256], const CCol snap[16])
{
    double se=0; long wsum=0;
    for (int i=0;i<256;i++){ if(!freq[i]) continue;
        int r=RGB6TO8(palb[i*3]), g=RGB6TO8(palb[i*3+1]), b=RGB6TO8(palb[i*3+2]);
        long j=lut[i], dr=snap[j].r-r, dg=snap[j].g-g, db=snap[j].b-b;
        se += (double)(dr*dr+dg*dg+db*db)*(double)freq[i]; wsum += freq[i]; }
    return wsum ? sqrt(se/(3.0*(double)wsum)) : 0.0;
}
#else
typedef long rms_t;
#define RMS_F "%ld.%02ld"
#define RMS_A(v) (v)/100, (v)%100
static long quant_rms(const long freq[256], const uint8_t *palb, const uint8_t lut[256], const CCol snap[16])
{
    unsigned long long se=0; long wsum=0;
    for (int i=0;i<256;i++){ if(!freq[i]) continue;
        int r=RGB6TO8(palb[i*3]), g=RGB6TO8(palb[i*3+1]), b=RGB6TO8(palb[i*3+2]);
        long j=lut[i], dr=snap[j].r-r, dg=snap[j].g-g, db=snap[j].b-b;
        se += (unsigned long long)(dr*dr+dg*dg+db*db)*(unsigned long long)freq[i]; wsum += freq[i]; }
    if (!wsum) return 0;
    unsigned long long v = se*1000000ULL/(3ULL*(unsigned long long)wsum), x = 0, bit = 1ULL<<62;   /* isqrt in thousandths, */
    while (bit > v) bit >>= 2;                                                                      /* rounded to hundredths as */
    while (bit) { if (v >= x+bit) { v -= x+bit; x = (x>>1)+bit; } else x >>= 1; bit >>= 2; }       /* the host's %.2f does */
    return (long)((x+5)/10);
}
#endif

/* U6WW single global palette: quantise the whole 2048-tile set (usage-weighted, transparent 255
 * excluded) to the scene-neutral optimised 16. Fills pal_lvl[48] + lut[256]; returns weighted RMS. */
/* terrain colour histogram: every pixel of every tile but the transparent 255, counted as main()
 * writes the tileset (the low-colour and conversation palettes both weigh by it) */
static long g_terr[256];
static long g_frame_hist[256];   /* the game frame's rows 0-181 (SCREEN.LZC), x4: SE only */
static void terrain_count(const uint8_t tile[256])
{
    cv_hist(tile, 256, g_terr);
    g_terr[255] = 0;
}

static rms_t build_lowcolor(const uint8_t *palb,
                             uint8_t pal_lvl[48], uint8_t pal_lvl4[48], uint8_t lut[256])
{
    static long freq[256]; for (int i=0;i<256;i++) freq[i]=g_terr[i];
    for (int i=0;i<256;i++) freq[i]+=g_frame_hist[i];   /* SE/MD: the frame always on screen above the bar (U6's border is tiles) */
    /* Hold the fire ramp OUT of the median-cut: it gets ST_CYC_SLOTS dedicated slots (reserve_cycle
     * below) so the engine can rotate it. Leaving it in would waste a general box on a colour we
     * pin anyway, and let non-fire pixels land on the (rotating) reserved slots. */
    for (int i=ST_CYC_LO;i<ST_CYC_LO+ST_CYC_LEN;i++) freq[i]=0;
    static CCol col[256]; int ncol=colors_from_freq(freq,palb,col);
    CCol snap[16]; quantize_colors(col,ncol,palb,pal_lvl,pal_lvl4,lut,snap,16-ST_CYC_SLOTS);
    reserve_cycle(pal_lvl, lut, palb,ST_CYC_SLOTS,ST_CYC_LO,ST_CYC_LEN,7);       /* fire -> slots 13..15, 3-bit + LUT */
    if(pal_lvl4) reserve_cycle(pal_lvl4,NULL,palb,ST_CYC_SLOTS,ST_CYC_LO,ST_CYC_LEN,15); /* STE 4-bit fire slots (LUT shared) */
    rms_t rms=quant_rms(freq,palb,lut,snap);
    long wsum=0; for (int i=0;i<256;i++) wsum+=freq[i];
    printf("lowcolor (U6WW): optimised %d-colour ST palette from %d used colours, %ld px; weighted RMS " RMS_F " "
           "(+%d slots reserved for fire cycling 224-231)\n",
           16-ST_CYC_SLOTS, ncol, wsum, RMS_A(rms), ST_CYC_SLOTS);
    for (int i=0;i<16;i++)
        printf("   pal[%2d] rgb3(%d,%d,%d) ~rgb6(%2d,%2d,%2d)\n", i,
               pal_lvl[i*3],pal_lvl[i*3+1],pal_lvl[i*3+2], pal_lvl[i*3]*9,pal_lvl[i*3+1]*9,pal_lvl[i*3+2]*9);
    return rms;
}

/* U6WX band 1 (command bar: U6's rows 176..199, rules/u6_screen.md; SE's and MD's 182..199): quantise the STATIC
 * bottom-strip content — the command icon tiles + the parchment under them — to its own 16, so the
 * command bar renders in icon-optimised colours (and band 0 stops spending slots on icon-only hues).
 * SCENE-NEUTRAL: this content is identical in every scene, so it never hurts other maps. */
#define CB_Y(u6) ((u6)?176:182)
static const int CB_ICON[11] = {400,401,402,403,404,405,406,407,408,414,415};   /* U6's icons, the crossed swords and the sheathed one last (SE's are in its frame) */
/* U6's scroll runs over the line (two of its rows are below it): its paper and its ink keep band 0's own
 * colours, or the last two rows change shade. pal0/pal04/lut0 = band 0's */
static void cb_keep(int c, uint8_t *pal, uint8_t *pal4, uint8_t *lut, const uint8_t *pal0, const uint8_t *pal04, const uint8_t *lut0)
{   int k=lut[c], z=lut0[c]; memcpy(pal+k*3,pal0+z*3,3); if(pal4&&pal04) memcpy(pal4+k*3,pal04+z*3,3); }
static void build_command_band(u6tileset_t *ts, const uint8_t *paper, const uint8_t *palb,
                               uint8_t pal_lvl[48], uint8_t pal_lvl4[48], uint8_t lut[256], int u6)
{
    static long freq[256]; for (int i=0;i<256;i++) freq[i]=0;
    for (int y=CB_Y(u6);y<200;y++) for (int x=0;x<320;x++){ int c=paper[y*320+x]; if(c!=255) freq[c]++; }
    if (u6) freq[0x48] += 16*132/4;                       /* the scroll's writing in its last two rows */
    else freq[0] += 18*132/3;                            /* SE: the message box's last row (y 184-191) is in this band: its black ink */
    for (int t=0;u6 && t<11;t++){ uint8_t tile[256]; u6tile_decode(ts,CB_ICON[t],tile);
        for (int p=0;p<256;p++){ int c=tile[p]; if(c!=255) freq[c]++; } }
    static CCol col[256]; int ncol=colors_from_freq(freq,palb,col);
    CCol snap[16]; quantize_colors(col,ncol,palb,pal_lvl,pal_lvl4,lut,snap,16);   /* command bar has no cycling ramp */
    long wsum=0; for (int i=0;i<256;i++) wsum+=freq[i];
    rms_t rms=quant_rms(freq,palb,lut,snap);
    printf("lowcolor (U6WX band1): command bar 16 from its icons + parchment, %d colours, %ld px; RMS " RMS_F "\n",
           ncol, wsum, RMS_A(rms));
}

#ifndef __MINT__
/* ---- the Amiga OCS/ECS's 32 colours (docs/design/amiga_port.md, step 5b) ----------------------------------
 * An ECS Amiga shows 32 of 4096: the same method as the ST's 16 (usage-weighted median cut, the fire ramp held
 * out on 3 reserved slots the engine rotates), with 32 slots and 4-bit levels. The command bar's band changes
 * at most 16 of band 0's slots, all the copper can rewrite in a horizontal blank (build_command_band32). Written to its own file, <pack>ECS.PAK
 * ([4 "U6EC"][u8 ncol][ncol*3 band-0 levels][256 lut][u8 nb][nb y0][nb*ncol*3 levels][nb*256 luts]
 *  [u8 ncyc][ncyc x {u8 first_slot, u8 nslots}]), which only the ECS display reads: the shared pack and the
 * Atari converter (built with __MINT__) are untouched. */
#define E32_N 32
static int quantize_colors32(CCol *col, int ncol, const uint8_t *palb, uint8_t pal4[E32_N*3], uint8_t lut[256],
                             CCol snap[E32_N], int nslots)
{
    if (nslots > E32_N) nslots = E32_N;
    if (nslots < 1) nslots = 1;
    CCol pal[E32_N]; int npal = q_median_cut(col, ncol, nslots, pal);
    q_lv_init(); q_snap_pal(pal, npal, 4);
    memset(pal4, 0, E32_N*3);
    for (int i = 0; i < npal; i++) { pal4[i*3] = q_lv4[pal[i].r]; pal4[i*3+1] = q_lv4[pal[i].g]; pal4[i*3+2] = q_lv4[pal[i].b]; }
    const uint8_t *p8 = pal6to8(palb);
    for (int i = 0; i < 256; i++) lut[i] = (uint8_t)q_nearest(pal, npal, p8[i*3], p8[i*3+1], p8[i*3+2]);
    for (int i = 0; i < npal; i++) snap[i] = pal[i];
    return npal;
}
static void reserve_cycle32(uint8_t pal4[E32_N*3], uint8_t lut[256], const uint8_t *palb, int nres, int src_lo, int src_len)
{
    int base = E32_N - nres;
    for (int s = 0; s < nres; s++) {                 /* the same samples as the ST's reserve_cycle: the engine's rotated */
        int si = src_lo + (s*src_len + src_len/2)/nres;   /* 16-colour slots can be copied over these as they are */
        if (si >= src_lo+src_len) si = src_lo+src_len-1;
        for (int c = 0; c < 3; c++) pal4[(base+s)*3+c] = (uint8_t)((RGB6TO8(palb[si*3+c])*15+127)/255);
    }
    for (int i = 0; i < src_len; i++) lut[src_lo+i] = (uint8_t)(base + (i*nres)/src_len);
}
static uint8_t e32_pal[E32_N*3], e32_lut[256], e32_cb_pal[E32_N*3], e32_cb_lut[256];
static long e32_cb_freq[256];                        /* the command bar's colours, counted while the tileset is loaded */
static uint8_t e32_cross[256];                       /* background colours on both sides of the band line */
static void build_lowcolor32(const uint8_t *palb)
{
    static long freq[256]; for (int i = 0; i < 256; i++) freq[i] = g_terr[i] + g_frame_hist[i];
    for (int i = ST_CYC_LO; i < ST_CYC_LO+ST_CYC_LEN; i++) freq[i] = 0;
    static CCol col[256]; int ncol = colors_from_freq(freq, palb, col);
    CCol snap[E32_N]; quantize_colors32(col, ncol, palb, e32_pal, e32_lut, snap, E32_N-ST_CYC_SLOTS);
    reserve_cycle32(e32_pal, e32_lut, palb, ST_CYC_SLOTS, ST_CYC_LO, ST_CYC_LEN);
    rms_t rms = quant_rms(freq, palb, e32_lut, snap);
    printf("lowcolor (ECS 32): game palette %d + %d fire slots, weighted RMS " RMS_F "\n", E32_N-ST_CYC_SLOTS, ST_CYC_SLOTS,
           RMS_A(rms));
}
static int e32_cb_y = 182;
static void count_command_band32(u6tileset_t *ts, const uint8_t *paper, int u6)
{
    int icon_tiles = u6; e32_cb_y = CB_Y(u6);
    long *freq = e32_cb_freq; for (int i = 0; i < 256; i++) freq[i] = 0;
    for (int y = e32_cb_y; y < 200; y++) for (int x = 0; x < 320; x++) { int c = paper[y*320+x]; if (c != 255) freq[c]++; }
    if (u6) freq[0x48] += 16*132/4;
    uint8_t above[256] = {0};
    for (int y = e32_cb_y-6; y < e32_cb_y; y++) for (int x = 0; x < 320; x++) above[paper[y*320+x]] = 1;
    if (u6) above[0x48] = 1;                            /* the scroll's writing runs over the line */
    for (int i = 0; i < 255; i++) e32_cross[i] = above[i] && freq[i];
    e32_cross[0] = 1;                                   /* the message box's black ink runs over the line too */
    if (!icon_tiles) freq[0] += 18*132/3;
    for (int t = 0; u6 && t < 11; t++) { uint8_t tile[256]; u6tile_decode(ts, CB_ICON[t], tile);
        for (int p = 0; p < 256; p++) { int c = tile[p]; if (c != 255) freq[c]++; } }
}
/* The command bar's band: the copper has time for 16 colour moves in the horizontal blank
 * (amiga_port.md), so the band is band 0's 32 with at most 16 slots changed: the bar's own 16 (median cut, as
 * the ST's band 1), each put on a band-0 slot holding the same colour if there is one, else on the band-0 slot
 * the bar would use least. Its LUT picks among all 29 general slots; the fire slots rotate in band 0 and are
 * never chosen. A background colour on both sides of the line (the message box's parchment, the frame, the ink)
 * keeps band 0's slot, unchanged, so the box shows no seam where the bands meet (the ST's 16 have one). Returns
 * the number of slots that change. */
static int build_command_band32(const uint8_t *palb)
{
    const int ngen = E32_N - ST_CYC_SLOTS;
    static CCol col[256]; int ncol = colors_from_freq(e32_cb_freq, palb, col);
    CCol bar[E32_N]; uint8_t bar4[E32_N*3], barlut[256]; int nbar = quantize_colors32(col, ncol, palb, bar4, barlut, bar, 16);
    long use[E32_N] = {0};                              /* the bar's pixels on each band-0 slot, by band 0's own LUT */
    for (int i = 0; i < 256; i++) use[e32_lut[i]] += e32_cb_freq[i];
    int taken[E32_N] = {0}, changed = 0;
    for (int i = 0; i < 256; i++) if (e32_cross[i] && e32_lut[i] < ngen) taken[e32_lut[i]] = 1;   /* kept as band 0 has them */
    memcpy(e32_cb_pal, e32_pal, sizeof e32_cb_pal);
    for (int j = 0; j < nbar; j++) {
        int slot = -1, kept = 0;
        for (int i = 0; i < ngen; i++) if (!memcmp(bar4+j*3, e32_pal+i*3, 3)) { slot = i; kept = taken[i]; break; }
        if (kept) continue;                             /* already there, on a slot the line keeps */
        if (slot < 0) {
            for (int i = 0; i < ngen; i++) if (!taken[i] && (slot < 0 || use[i] < use[slot])) slot = i;
            if (slot < 0) break;                        /* every slot kept: the bar makes do with band 0's */
            memcpy(e32_cb_pal+slot*3, bar4+j*3, 3); changed++;
        }
        taken[slot] = 1;
    }
    CCol fin[E32_N];                                    /* the band's palette in 8 bits, for the LUT and the error */
    for (int i = 0; i < ngen; i++) { fin[i].r = (e32_cb_pal[i*3]*255+7)/15; fin[i].g = (e32_cb_pal[i*3+1]*255+7)/15;
        fin[i].b = (e32_cb_pal[i*3+2]*255+7)/15; fin[i].w = 0; }
    const uint8_t *p8 = pal6to8(palb);
    for (int i = 0; i < 256; i++) e32_cb_lut[i] = e32_cross[i] && e32_lut[i] < ngen ? e32_lut[i]
                                                 : (uint8_t)q_nearest(fin, ngen, p8[i*3], p8[i*3+1], p8[i*3+2]);
    rms_t rms = quant_rms(e32_cb_freq, palb, e32_cb_lut, fin);
    printf("lowcolor (ECS 32): command bar %d of its own on band 0's 32 (%d slots change), RMS " RMS_F "\n",
           nbar, changed, RMS_A(rms));
    return changed;
}
static void write_ecs32(const char *pack_path, const uint8_t *palb)
{
    char fn[1100]; size_t L = strlen(pack_path);
    if (L > 4 && !strcmp(pack_path+L-4, ".PAK")) snprintf(fn, sizeof fn, "%.*sECS.PAK", (int)(L-4), pack_path);
    else snprintf(fn, sizeof fn, "%s.ecs", pack_path);
    int diff = build_command_band32(palb);
    FILE *o = fopen(fn, "wb"); if (!o) { printf("cannot write %s\n", fn); return; }
    uint8_t y0[2] = {0, (uint8_t)e32_cb_y};
    fwrite("U6EC", 1, 4, o); fputc(E32_N, o); fwrite(e32_pal, 1, sizeof e32_pal, o); fwrite(e32_lut, 1, 256, o);
    fputc(2, o); fwrite(y0, 1, 2, o); fwrite(e32_pal, 1, sizeof e32_pal, o); fwrite(e32_cb_pal, 1, sizeof e32_cb_pal, o);
    fwrite(e32_lut, 1, 256, o); fwrite(e32_cb_lut, 1, 256, o);
    fputc(1, o); fputc(E32_N-ST_CYC_SLOTS, o); fputc(ST_CYC_SLOTS, o);
    fclose(o);
    printf("wrote %s: the ECS's 32 colours, 2 bands (the command bar changes %d slots)\n", fn, diff);
}
#endif

/* PER-SCENE low-colour palette (front-end intro/gypsy/woods/storm): quantise a scene's OWN 256-colour
 * palette (its PALETTES.INT palette, RGB6) weighted by the scene's pixel usage to its own optimised
 * ST 16 + 256->16 LUT, so the ST renders each cutscene scene in colour instead of the game tileset
 * 16. Fills lc[48+256] = [16 x {r,g,b} 3-bit levels][256 lut]. (docs/design/palette_lowcolor.md) */
/* What else shows over a scene with its palette (2026-11-14; the intro's wall picture and parchment went grey on
 * the ST): up to 4 extra layers, each counted at a weight (per 16: 16 = as many pixels as it has), transparent 255
 * left out. Each scene's colours are also weighted up by saturation (x1 grey .. x2 pure), so a small vivid area
 * keeps a slot against a large grey one. */
typedef struct { const uint8_t *pix; long n; int w16; } scene_extra_t;
/* A colour-cycling ramp (ramp_n entries from ramp_lo; 0 = none) gets up to 4 slots of its own: a median cut
 * of its colours, snapped. The engine rotates the LUT's ramp entries as the 256-colour targets rotate the
 * palette (the moongate's crimson rings, intro_sequence.md), so each ring keeps its own shade. */
static void build_scene_lc_r(const uint8_t *pal6, const uint8_t *pix, int npix, const scene_extra_t *xs, int nx, int ramp_lo, int ramp_n, uint8_t lc[48+256]);
static void build_scene_lc_x(const uint8_t *pal6, const uint8_t *pix, int npix, const scene_extra_t *xs, int nx, uint8_t lc[48+256])
{ build_scene_lc_r(pal6,pix,npix,xs,nx,0,0,lc); }
static void build_scene_lc(const uint8_t *pal6, const uint8_t *pix, int npix, uint8_t lc[48+256])
{ build_scene_lc_x(pal6,pix,npix,NULL,0,lc); }
static void build_lc_freq(const uint8_t *pal6, const long *freq, int ramp_lo, int ramp_n, uint8_t lc[48+256]);
static void build_scene_lc_r(const uint8_t *pal6, const uint8_t *pix, int npix, const scene_extra_t *xs, int nx, int ramp_lo, int ramp_n, uint8_t lc[48+256])
{
    static long freq[256]; for (int i=0;i<256;i++) freq[i]=0;
    cv_hist(pix,npix,freq);
    freq[0]+=freq[U6SHAPE_TRANSPARENT];          /* uncovered pixels reach the screen as the cleared colour 0 */
    freq[U6SHAPE_TRANSPARENT]=0;
    for (int k=0;k<nx;k++){ static long xf[256]; for (int i=0;i<256;i++) xf[i]=0;
        if(xs[k].pix) cv_hist(xs[k].pix,(int)xs[k].n,xf); xf[U6SHAPE_TRANSPARENT]=0;
        for (int i=0;i<256;i++) freq[i]+=xf[i]*xs[k].w16/16; }
    build_lc_freq(pal6,freq,ramp_lo,ramp_n,lc);
}
/* the quantising half: a palette (6-bit), its colours' weights (freq[0] = the background), an optional ramp -> lc */
static void build_lc_freq(const uint8_t *pal6, const long *freq, int ramp_lo, int ramp_n, uint8_t lc[48+256])
{
    CCol rr[4]; int nr=0;                        /* the ramp's own slots */
    if (ramp_n > 0) { CCol rc[16]; int n=ramp_n>16?16:ramp_n;
        for (int j=0;j<n;j++){ int i=ramp_lo+j; rc[j].r=RGB6TO8(pal6[i*3]); rc[j].g=RGB6TO8(pal6[i*3+1]); rc[j].b=RGB6TO8(pal6[i*3+2]); rc[j].w=1; }
        CCol tmp[4]; int nt=q_median_cut(rc,n,4,tmp); q_snap_pal(tmp,nt,3);
        for (int k=0;k<nt;k++){ int dup=0; for (int m=0;m<nr;m++) if(rr[m].r==tmp[k].r&&rr[m].g==tmp[k].g&&rr[m].b==tmp[k].b) dup=1; if(!dup) rr[nr++]=tmp[k]; } }
    static CCol col[256]; int ncol=0;
    for (int i=0;i<256;i++){ if(!freq[i]) continue;
        if (nr && i>=ramp_lo && i<ramp_lo+ramp_n) continue;   /* (served by its own slots) */
        col[ncol].r=RGB6TO8(pal6[i*3]); col[ncol].g=RGB6TO8(pal6[i*3+1]); col[ncol].b=RGB6TO8(pal6[i*3+2]);
        { int mx=col[ncol].r, mn=col[ncol].r;      /* saturation weight: x1 + (max-min)/max */
          if(col[ncol].g>mx) mx=col[ncol].g; if(col[ncol].b>mx) mx=col[ncol].b; if(col[ncol].g<mn) mn=col[ncol].g; if(col[ncol].b<mn) mn=col[ncol].b;
          col[ncol].w = freq[i] + (mx ? (long)((int64_t)freq[i]*(mx-mn)/mx) : 0); }   /* (64 bits: q_box_score) */
        ncol++; }
    CCol pal[16]; int np = ncol ? q_median_cut(col,ncol,16-nr,pal) : 0;
    q_snap_pal(pal,np,3);
    if (np && freq[0]) {                         /* colour 0 is the background: keep it exact, or black drifts grey */
        int r=q_snap3[RGB6TO8(pal6[0])], g=q_snap3[RGB6TO8(pal6[1])], b=q_snap3[RGB6TO8(pal6[2])];
        int k=q_nearest(pal,np,r,g,b); pal[k].r=(uint8_t)r; pal[k].g=(uint8_t)g; pal[k].b=(uint8_t)b; }
    { int d=0; for (int k=1;k<np;k++) if (pal[k].r+pal[k].g+pal[k].b < pal[d].r+pal[d].g+pal[d].b) d=k;
      if (np) { CCol t=pal[0]; pal[0]=pal[d]; pal[d]=t; } }          /* the screen border shows slot 0 */
    for (int k=0;k<nr;k++) pal[np++]=rr[k];
    uint8_t *lvl=lc; uint8_t *lut=lc+48;
    for (int i=0;i<16;i++){ int r=0,g=0,b=0;
        if(i<np){ r=q_lv3[pal[i].r]; g=q_lv3[pal[i].g]; b=q_lv3[pal[i].b]; }
        lvl[i*3]=(uint8_t)r; lvl[i*3+1]=(uint8_t)g; lvl[i*3+2]=(uint8_t)b; }
    if (np) q_lut(pal,np,pal6to8(pal6),lut); else memset(lut,0,256);
}
#undef RGB6TO8

/* U6WY per-portrait CONVERSATION palettes: when an NPC's portrait is up (talk()), the ST swaps its
 * whole 16 to one tuned for the CONVERSATION screen so the portrait renders true (the skin tones /
 * cool greys the terrain-16 lacks) instead of muddy brown — see docs/design/palette_lowcolor.md and
 * tools/splitcheck. Each palette is quantised from the PORTRAIT (up-weighted ~50% — it's the focus)
 * + the TERRAIN histogram (~35%, so the frozen map stays recognisable) + PARCHMENT (~15%, the text
 * panel). Indexed EXACTLY as the engine loads portraits: idx<98 -> PORTRAIT.A[idx], else B[idx-98].
 * [4 "U6WY"][u16 nport][nport x (48 pal 3-bit levels + 256 lut)]. */
/* MKWORLD_DITHERPREVIEW=file.ppm: one row per portrait (the first 40), five 56x64 panels at x3:
 * VGA | ST nearest | ST dithered | STE nearest | STE dithered (render/portdither.h, the engine's own
 * code). The ST shows 3-bit levels as L*255/7, the STE 4-bit as L*17. Host-only, nothing shipped. */
#define DP_N 40
#define DP_S 3
static void dither_preview(int idx, const uint8_t *port, const uint8_t *pal6, const uint8_t *lv3,
                           const uint8_t *lv4, const uint8_t *lut)
{
    static uint8_t *img; static int rows;
    const char *fn = getenv("MKWORLD_DITHERPREVIEW"); if (!fn) return;
    const int W = 5*56*DP_S, RH = 64*DP_S;
    if (idx < 0) {                                              /* flush */
        if (!img) return;
        FILE *o = fopen(fn, "wb"); if (o) { fprintf(o, "P6 %d %d 255\n", W, rows*RH); fwrite(img, 1, (size_t)W*rows*RH*3, o); fclose(o); }
        free(img); img = NULL; return; }
    if (rows >= DP_N) return;
    if (!img) img = calloc((size_t)W*DP_N*RH, 3);
    uint8_t used[256] = {0}; for (int i = 0; i < 56*64; i++) used[port[i]] = 1;
    static pdith_t d3, d4; pdith_build(&d3, pal6, lv3, 7, lut, used); pdith_build(&d4, pal6, lv4, 15, lut, used);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 56; x++) {
        int c = port[y*56+x]; uint8_t px[5][3];
        for (int k = 0; k < 3; k++) px[0][k] = (uint8_t)(pal6[c*3+k]*255/63);
        int s3n = lut[c]&15, s3d = lut[pdith_px(&d3,(uint8_t)c,x,y)]&15, s4d = lut[pdith_px(&d4,(uint8_t)c,x,y)]&15;
        for (int k = 0; k < 3; k++) { px[1][k] = (uint8_t)(lv3[s3n*3+k]*255/7); px[2][k] = (uint8_t)(lv3[s3d*3+k]*255/7);
                                      px[3][k] = (uint8_t)(lv4[s3n*3+k]*17);    px[4][k] = (uint8_t)(lv4[s4d*3+k]*17); }
        for (int p = 0; p < 5; p++) for (int sy = 0; sy < DP_S; sy++) for (int sx = 0; sx < DP_S; sx++) {
            uint8_t *q = img + (((size_t)(rows*RH + y*DP_S + sy))*W + (size_t)(p*56*DP_S + x*DP_S + sx))*3;
            q[0] = px[p][0]; q[1] = px[p][1]; q[2] = px[p][2]; } }
    rows++; (void)idx;
}

/* FES_PLINE helpers: seed 4 colours far from the fixed 12 and from each other, then refine (k-means);
 * colours are RGB6 x4, dF[v] = distance from colour v to its nearest fixed colour. Returns the error.
 * The distance is pdith_d2's, read from tables of the weighted squares of -252..252 (every component
 * and every difference here is in 0..252): some 18 million distances per conversion, three table
 * reads each instead of three MULS.W on the ST's 68000. Same values, bit for bit. */
static int32_t pl_w3[505], pl_w4[505], pl_w2[505];
static void pl_tables(void){ static int done; if (done) return; done=1;
    for (int d=-252; d<=252; d++){ int32_t q=(int32_t)d*d; pl_w3[d+252]=3*q; pl_w4[d+252]=4*q; pl_w2[d+252]=2*q; } }
#define PL_D2(dr,dg,db) (pl_w3[(dr)+252] + pl_w4[(dg)+252] + pl_w2[(db)+252])
/* One row's distinct colours, worked out once per row: components (RGB6 x4), weight (1..3) and the
 * distance to the nearest fixed colour. d[j][k] caches the distance from colour j to centre k; bit k of
 * ok says column k is valid (a centre that moves clears its bit). */
typedef struct { int nu; int16_t r[PL_W], g[PL_W], b[PL_W], u[PL_W]; int32_t df[PL_W]; } PlRow;
typedef struct { int32_t d[PL_W][4]; unsigned ok; } PlDist;
static void pl_dcol(const PlRow *R, const int c[3], PlDist *D, int k)
{
    for (int j=0;j<R->nu;j++) D->d[j][k]=PL_D2(c[0]-R->r[j],c[1]-R->g[j],c[2]-R->b[j]);
    D->ok |= 1u<<k;
}
/* Seeds: each in turn the colour whose weighted distance to the nearest colour already on screen (the
 * fixed 12 and the seeds before it) is largest. e[j] keeps that nearest distance as seeds are added. */
static void pl_seed(const PlRow *R, int cen[4][3], PlDist *D)
{
    int32_t e[PL_W]; for (int j=0;j<R->nu;j++) e[j]=R->df[j];
    D->ok=0;
    for (int k=0;k<4;k++){ int bj=-1; int32_t bw=-1;
        for (int j=0;j<R->nu;j++){ int32_t w=e[j]; if (R->u[j]>1) w+=e[j]; if (R->u[j]>2) w+=e[j];   /* e*un, un 1..3 */
            if (w > bw){ bw=w; bj=j; } }
        if (bj>=0){ cen[k][0]=R->r[bj]; cen[k][1]=R->g[bj]; cen[k][2]=R->b[bj]; } else cen[k][0]=cen[k][1]=cen[k][2]=0;
        pl_dcol(R,cen[k],D,k);                                     /* the k-means' first pass needs these too */
        for (int j=0;j<R->nu;j++) if (D->d[j][k]<e[j]) e[j]=D->d[j][k]; }
}
static long pl_kmeans(const PlRow *R, int cen[4][3], PlDist *D)
{
    long err=0;
    for (int it=0; it<5; it++){
        for (int k=0;k<4;k++) if (!(D->ok>>k&1)) pl_dcol(R,cen[k],D,k);
        uint32_t sum[4][3]={{0}}; uint16_t cnt[4]={0}; int wj=-1; int32_t we=-1; err=0;
        for (int j=0;j<R->nu;j++){ uint16_t u=(uint16_t)R->u[j];
            int32_t be=R->df[j]; int bk=-1;
            for (int k=0;k<4;k++){ int32_t e=D->d[j][k]; if(e<be){ be=e; bk=k; } }
            err += (long)mulu16((uint16_t)(be>>4),u);              /* be>>4 < 65536, un <= 3 */
            if (bk>=0){ sum[bk][0]+=mulu16((uint16_t)R->r[j],u); sum[bk][1]+=mulu16((uint16_t)R->g[j],u); sum[bk][2]+=mulu16((uint16_t)R->b[j],u); cnt[bk]+=u; }
            else if (be>we){ we=be; wj=j; } }
        if (it==4) break;                                          /* the last pass only measures */
        int moved=0;
        for (int k=0;k<4;k++){ int o0=cen[k][0], o1=cen[k][1], o2=cen[k][2];
            if (cnt[k]){ uint16_t rem;                             /* sum <= 252*168: the quotient fits 16 bits */
                for (int c=0;c<3;c++) cen[k][c]=(int)divu16(sum[k][c]+cnt[k]/2u,cnt[k],&rem); }
            else if (wj>=0){ cen[k][0]=R->r[wj]; cen[k][1]=R->g[wj]; cen[k][2]=R->b[wj]; wj=-1; }
            if (cen[k][0]!=o0 || cen[k][1]!=o1 || cen[k][2]!=o2){ moved=1; D->ok &= ~(1u<<k); } }
        if (!moved) break; }                                       /* settled: later passes would measure the same */
    return err;
}

/* FES_PLINE: per-portrait LINE COLOURS for the ST conversation (render/portlines.h, palette_lowcolor.md
 * "Portrait line colours"). Each portrait gets 12 fixed colours (portrait 30% / terrain 50% / parchment
 * 20%; the darkest in slot 0, which the border shows) and, for each of its 64 rows, the 4 colours that best cover that
 * row's pixels given those 12: a small k-means over the row's distinct colours, seeded from the row
 * above so neighbouring rows agree. Integer only (CONVERT.TOS runs this on a 68000).
 * MKWORLD_LINEPREVIEW=file.ppm: the first 40 portraits as VGA | U6WY nearest (ST) | lines ST | lines STE. */
static void build_portrait_lines(FILE *fe, const char *dir, const uint8_t *paper, const uint8_t *palb)
{
    char pa[1024], pb[1024]; snprintf(pa,sizeof pa,"%s/PORTRAIT.A",dir); snprintf(pb,sizeof pb,"%s/PORTRAIT.B",dir);
    long an=0, bn=0; uint8_t *A_=slurp_path(pa,NULL,&an), *B_=slurp_path(pb,NULL,&bn);
    u6lib_t A,B; int okA=A_&&u6lib_open(&A,A_,(int32_t)an,4,false), okB=B_&&bn>0&&u6lib_open(&B,B_,(int32_t)bn,4,false);
    int cA=okA?u6lib_count(&A):0, cB=okB?u6lib_count(&B):0, nport=98+cB;
    /* the terrain + parchment share of each colour's weight, the same for every portrait */
    static long parch[256], tp[256]; long St=0, Sc=0;
    for (int i=0;i<256;i++) parch[i]=0;
    for (int i=0;i<320*200;i++){ int c=paper[i]; if(c!=255) parch[c]++; }
    for (int i=0;i<256;i++){ St+=g_terr[i]; Sc+=parch[i]; } if(!St) St=1; if(!Sc) Sc=1;
    for (int i=0;i<256;i++) tp[i]=(long)(((uint64_t)g_terr[i]*50000u)/(uint64_t)St + ((uint64_t)parch[i]*20000u)/(uint64_t)Sc);
    be16(fe,(unsigned)nport); be16(fe,PL_REC);
    pl_tables();
    const char *prevfn=getenv("MKWORLD_LINEPREVIEW"); uint8_t *img=NULL; int prow=0; const int PS=3, PW_=4*PL_W*PS, PRH=PL_ROWS*PS;
    if (prevfn) img=calloc((size_t)PW_*40*PRH,3);
    for (int idx=0; idx<nport; idx++){
        cv_tick();
        uint8_t port[PL_W*PL_ROWS]; int have=0;
        const u6lib_t *lib=(idx<98)?&A:&B; int li=(idx<98)?idx:idx-98;
        if (((idx<98)?okA:okB) && li<((idx<98)?cA:cB)){ int32_t sz; const uint8_t *blob=u6lib_entry(lib,li,&sz);
            if (blob && u6lzw_unpacked_size(blob,sz)==PL_W*PL_ROWS && u6lzw_decompress(blob,sz,port,PL_W*PL_ROWS)==PL_W*PL_ROWS) have=1; }
        static long pf[256], comb[256]; for (int i=0;i<256;i++) pf[i]=0;
        if (have) cv_hist(port,PL_W*PL_ROWS,pf);
        long Sp=have?PL_W*PL_ROWS-pf[255]:0; pf[255]=0; if(Sp<1) Sp=1;
        /* the portrait weighs less than in U6WY (30% vs 50%): it has its line colours too, and the map
         * and parchment share only these 12 */
        for (int i=0;i<256;i++) comb[i]=tp[i] + (have ? pf[i]*30000L/Sp : 0);
        static CCol col[256]; CCol snap[16]; uint8_t pal3[48], pal4[48], lut[256];
        int nc=colors_from_freq(comb,palb,col);
        quantize_colors(col,nc,palb,pal3,pal4,lut,snap,PL_FIXED);
        { int d=0; for (int i=1;i<PL_FIXED;i++) if (pal4[i*3]+pal4[i*3+1]+pal4[i*3+2] < pal4[d*3]+pal4[d*3+1]+pal4[d*3+2]) d=i;
          if (d){ for (int k=0;k<3;k++){ uint8_t t=pal3[k]; pal3[k]=pal3[d*3+k]; pal3[d*3+k]=t; t=pal4[k]; pal4[k]=pal4[d*3+k]; pal4[d*3+k]=t; }
                  for (int i=0;i<256;i++) lut[i] = lut[i]==0 ? (uint8_t)d : lut[i]==d ? 0 : lut[i]; } }   /* darkest in slot 0: the border shows slot 0 */
        uint8_t words[PL_LINES]; memset(words,0,sizeof words);
        if (have){
            /* colours in RGB6 x4 (0..252); the fixed 12 as the STE shows them */
            int fx[PL_FIXED][3]; for (int i=0;i<PL_FIXED;i++) for (int k=0;k<3;k++) fx[i][k]=pal4[i*3+k]*252/15;
            static int32_t dF[256]; for (int v=0;v<256;v++){ dF[v]=0x7fffffff; if(!pf[v]) continue;
                for (int i=0;i<PL_FIXED;i++){ int32_t e=PL_D2(fx[i][0]-palb[v*3]*4, fx[i][1]-palb[v*3+1]*4, fx[i][2]-palb[v*3+2]*4); if(e<dF[v]) dF[v]=e; } }
            int prev[4][3]; int have_prev=0;
            for (int y=0;y<PL_ROWS;y++){
                int uc[PL_W], un[PL_W], nu=0;                          /* the row's distinct colours + weights */
                static int8_t at[256]; static int at_init; if(!at_init){ memset(at,-1,sizeof at); at_init=1; }
                for (int x=0;x<PL_W;x++){ int v=port[y*PL_W+x]; if(v==255) continue; int j=at[v];
                    if(j<0){ j=nu; at[v]=(int8_t)j; uc[nu]=v; un[nu]=0; nu++; } un[j]++; }   /* first-seen order, as before */
                for (int j=0;j<nu;j++) at[uc[j]]=-1;
                for (int j=0;j<nu;j++) if(un[j]>3) un[j]=3;            /* a few eye pixels count about as much as a patch of skin */
                static PlRow R; R.nu=nu;
                for (int j=0;j<nu;j++){ int v=uc[j]; R.r[j]=(int16_t)(palb[v*3]*4); R.g[j]=(int16_t)(palb[v*3+1]*4); R.b[j]=(int16_t)(palb[v*3+2]*4);
                    R.u[j]=(int16_t)un[j]; R.df[j]=dF[v]; }
                int ca[4][3], cb[4][3]; static PlDist Da, Db;
                if (have_prev) memcpy(ca,prev,sizeof ca);
                pl_seed(&R,cb,&Db);
                long ea = 0x7fffffffL; if (have_prev){ Da.ok=0; ea=pl_kmeans(&R,ca,&Da); }
                long eb = pl_kmeans(&R,cb,&Db);
                int (*cen)[3] = (!have_prev || eb < ea - ea/10) ? cb : ca;   /* fresh seeds only when clearly better: rows agree */
                memcpy(prev,cen,sizeof prev); have_prev=1;
                for (int k=0;k<4;k++){ int L[3]; for (int c=0;c<3;c++){ L[c]=(cen[k][c]*15+126)/252; if(L[c]>15) L[c]=15; }
                    unsigned w=(unsigned)((L[0]<<8)|(L[1]<<4)|L[2]); words[(y*4+k)*2]=(uint8_t)(w>>8); words[(y*4+k)*2+1]=(uint8_t)w; }
            }
        }
        fwrite(pal3,1,48,fe); fwrite(pal4,1,48,fe); fwrite(lut,1,256,fe); fwrite(words,1,PL_LINES,fe);
        if (img && have && prow<40){
            static CCol qcol[256]; CCol qs[16]; uint8_t q3[48], q4[48], qlut[256];   /* today's 16 (as U6WY), for comparison */
            int qn=colors_from_freq(comb,palb,qcol); quantize_colors(qcol,qn,palb,q3,q4,qlut,qs,16);
            for (int y=0;y<PL_ROWS;y++){
                int16_t c3[16][3], c4[16][3]; uint8_t s3[PL_W], s4[PL_W];
                pl_row_colours(pal3,7,words+y*8,c3); pl_row_colours(pal4,15,words+y*8,c4);
                pl_map_row(port+y*PL_W,PL_W,palb,c3,0xfffu,s3); pl_map_row(port+y*PL_W,PL_W,palb,c4,0xfffu,s4);
                for (int x=0;x<PL_W;x++){ int v=port[y*PL_W+x]; uint8_t px[4][3];
                    for (int k=0;k<3;k++){ px[0][k]=(uint8_t)(palb[v*3+k]*255/63);
                        px[1][k]=(uint8_t)(q3[(qlut[v]&15)*3+k]*255/7);
                        px[2][k]=(uint8_t)(s3[x]==255?0:c3[s3[x]][k]*255/(63*16));
                        px[3][k]=(uint8_t)(s4[x]==255?0:c4[s4[x]][k]*255/(63*16)); }
                    for (int p=0;p<4;p++) for (int sy=0;sy<PS;sy++) for (int sx=0;sx<PS;sx++){
                        uint8_t *q=img+(((size_t)(prow*PRH+y*PS+sy))*PW_+(size_t)(p*PL_W*PS+x*PS+sx))*3; q[0]=px[p][0]; q[1]=px[p][1]; q[2]=px[p][2]; } } }
            prow++; }
    }
    if (img){ FILE *o=fopen(prevfn,"wb"); if(o){ fprintf(o,"P6 %d %d 255\n",PW_,prow*PRH); fwrite(img,1,(size_t)PW_*prow*PRH*3,o); fclose(o); } free(img); }
    printf("portrait line colours (FES_PLINE): %d portraits x %d bytes\n", nport, PL_REC);
    free(A_); free(B_);
}

static void build_conv_palettes(FILE *f, const uint8_t *paper, const uint8_t *palb,
                                const uint8_t *portA, long portAlen, const uint8_t *portB, long portBlen,
                                uint8_t *conv4, int *nport_out)   /* conv4 (nport*48) = STE 4-bit companions for U6WS */
{
    static long terr[256], parch[256]; for (int i=0;i<256;i++){ terr[i]=g_terr[i]; parch[i]=0; }
    for (int i=0;i<320*200;i++){ int c=paper[i]; if(c!=255) parch[c]++; }
    long St=0,Sc=0; for (int i=0;i<256;i++){ St+=terr[i]; Sc+=parch[i]; }
    if(!St) St=1; if(!Sc) Sc=1;

    u6lib_t A,B; int okA=u6lib_open(&A,portA,(int32_t)portAlen,4,false);
    int okB=(portB && portBlen>0) && u6lib_open(&B,portB,(int32_t)portBlen,4,false);
    int cA=okA?u6lib_count(&A):0, cB=okB?u6lib_count(&B):0;
    int nport = 98 + cB;                                        /* engine split: A=0..97, B=98+ */

    /* comb for a colour the portrait doesn't use: round(terr*35000/St + parch*15000/Sc), the
     * same for every portrait, so worked out once (64-bit divides are library calls on a 68000) */
    static long nopf[256];
    { uint64_t D = (uint64_t)St*(uint64_t)Sc;
      for (int i=0;i<256;i++){
          uint64_t N = (uint64_t)terr[i]*35000u*(uint64_t)Sc + (uint64_t)parch[i]*15000u*(uint64_t)St;
          uint64_t q = N/D, r = N - q*D;
          nopf[i] = (long)(q + (2*r >= D)); } }
    /* For a colour the portrait does use, comb = round(pf*50000/Sp + terr*35000/St + parch*15000/Sc).
     * Split each term into whole + fraction: the wholes add up, and the rounding only asks how many
     * of 1/2, 3/2, 5/2 the fractions ra/Sp + rb/St + rc/Sc reach. With G = rb/St + rc/Sc = gn/StSc
     * (per colour, worked out once), the fraction reaches (2k-1)/2 when
     *   2*ra*StSc >= Sp*T[k],  T[k] = (2k-1)*StSc - 2*gn   (always, when T[k] <= 0),
     * which takes a 16-bit divide and 16x64 multiplies per colour instead of 64-bit divides; the
     * result is the same as rounding the exact sum over the common denominator Sp*St*Sc. */
    const uint64_t StSc = (uint64_t)St*(uint64_t)Sc;
    static long qbc[256];  static int64_t thr[256][3];
    for (int i=0;i<256;i++){
        uint64_t B = (uint64_t)terr[i]*35000u, C = (uint64_t)parch[i]*15000u;
        uint64_t qb = B/(uint64_t)St, rb = B - qb*(uint64_t)St, qc = C/(uint64_t)Sc, rc = C - qc*(uint64_t)Sc;
        uint64_t gn = rb*(uint64_t)Sc + rc*(uint64_t)St;
        qbc[i] = (long)(qb + qc);
        for (int k=0;k<3;k++) thr[i][k] = (int64_t)((uint64_t)(2*k+1)*StSc) - (int64_t)(2*gn); }

    fwrite("U6WY",1,4,f); be16(f,(unsigned)nport);
    int made=0;
    for (int idx=0; idx<nport; idx++){
        cv_tick();
        uint8_t port[56*64]; int have=0;
        const u6lib_t *lib=(idx<98)?&A:&B; int li=(idx<98)?idx:idx-98;
        int libok=(idx<98)?okA:okB, libc=(idx<98)?cA:cB;
        if (libok && li<libc){ int32_t sz; const uint8_t *blob=u6lib_entry(lib,li,&sz);
            if (blob && u6lzw_unpacked_size(blob,sz)==56*64 && u6lzw_decompress(blob,sz,port,56*64)==56*64) have=1; }
        static uint8_t pal_lvl[48], lut[256];
        static long comb[256];
        if (!have){                                            /* no portrait -> ship terrain-16 (near-no-op swap) */
            for (int i=0;i<256;i++) comb[i]=terr[i];
        } else {
            static long pf[256]; for(int i=0;i<256;i++) pf[i]=0;
            cv_hist(port,56*64,pf);
            long Sp=56*64-pf[255]; pf[255]=0;
            if(Sp<1) Sp=1;
            /* portrait 50% / terrain 35% / parchment 15%: comb = round(pf*50000/Sp + terr*35000/St
             * + parch*15000/Sc), exactly (see qbc/thr above). Sp <= 56*64, so pf*50000 < 2^32,
             * the quotient <= 50000 and 2*ra < 2*Sp all fit the 16-bit forms. */
            for (int i=0;i<256;i++){
                if (!pf[i]) { comb[i]=nopf[i]; continue; }   /* the same fraction with Sp cancelled */
                uint16_t ra; long c = (long)divu16(mulu16((uint16_t)pf[i], 50000u), (uint16_t)Sp, &ra) + qbc[i];
                uint64_t lhs = mulu16x64((uint16_t)(2*ra), StSc);
                for (int k=0;k<3;k++){
                    if (thr[i][k] > 0 && lhs < mulu16x64((uint16_t)Sp, (uint64_t)thr[i][k])) break;
                    c++; }
                comb[i]=c; }
            made++;
        }
        static CCol col[256]; int nc=colors_from_freq(comb,palb,col); CCol snap[16];
        uint8_t pal4[48];
        quantize_colors(col,nc,palb,pal_lvl,pal4,lut,snap,16);   /* portrait palette: no cycling ramp */
        fwrite(pal_lvl,1,48,f); fwrite(lut,1,256,f);
        if (conv4) memcpy(conv4+(size_t)idx*48, pal4, 48);        /* STE 4-bit companion for U6WS */
        if (have) dither_preview(idx, port, palb, pal_lvl, pal4, lut);
    }
    dither_preview(-1, NULL, NULL, NULL, NULL, NULL);
    if (nport_out) *nport_out = nport;
    printf("conv palettes (U6WY): %d slots, %d with portraits (PORTRAIT.A=%d, PORTRAIT.B=%d)\n",
           nport, made, cA, cB);
}

/* ------------------------------------------------------------------------ *
 * M9 multi-game: a per-game input profile. main() builds the same full pack for
 * every game from that game's own files; the inputs that differ by name or
 * wrapping come from here, and what a game lacks is written empty.
 * Selected by $MKWORLD_GAME (u6|savage|martian); unset => U6. */

typedef struct {
    const char *id;          /* MKWORLD_GAME value            */
    char        magic[4];    /* core-pack magic (per game)    */
    const char *palette;     /* palette filename in <dir>     */
    const char *font;        /* WOU proportional font (NULL = none) */
    const char *faces;       /* portrait library .LZC (NULL = none) */
    const char *talk;        /* conversation library .LZC (NULL = none) */
    const char *cursor;      /* mouse pointer library */
    const uint16_t *stack;   /* the stackable objects as its GAME.EXE lists them (NULL = from LOOK's plurals) */
} GameProfile;

/* Savage Empire's stackables, GAME.EXE DS:0x806 (48 words; 137 twice). LOOK's plurals miss 18 of them
 * (gold, corn meal, meat, charcoal, clay, gunpowder, flax, ...): rules/se_use.md §2 */
static const uint16_t SE_STACK[]={10,26,27,36,41,44,45,47,48,54,55,56,69,70,72,73,74,93,102,103,104,105,108,109,
    110,115,120,123,129,130,132,133,134,137,137,139,140,180,191,192,204,206,208,210,211,214,240,252,0};

static const GameProfile G_PROFILES[] = {
    { "u6",      { 'U','6','W','T' }, "U6PAL", NULL,         NULL,          NULL,       "U6MCGA.PTR", NULL },
    { "savage",  { 'S','E','W','T' }, "SEPAL", "SAVAGE.FNT", "FACES.LZC",   "TALK.LZC", "SECURSOR.PTR", SE_STACK },
    { "martian", { 'M','D','W','T' }, "MDPAL", "FONTS.LZC",  "MDFACES.LZC", "TALK.LZC", "MDCURSOR.PTR", NULL },
};

static const GameProfile *profile_for(const char *id)
{
    if (!id) return NULL;
    for (unsigned i = 0; i < sizeof G_PROFILES / sizeof G_PROFILES[0]; i++)
        if (strcmp(G_PROFILES[i].id, id) == 0) return &G_PROFILES[i];
    return NULL;
}

/* Load a CORE asset that may be wrapped three ways and return malloc'd LOGICAL
 * bytes (*outlen): (1) an .LZC single-item container — SE/MD wrap MAPTILES/
 * MASKTYPE/LZOBJBLK this way (docs/formats/lzc.md); (2) a bare LZW container —
 * the U6-style wrapping; (3) raw. `marker` is the game's LZC compressed flag
 * (U6LZC_COMP_SE/_MD). Verified host-side: SE/MD compressed core files are LZC
 * single stored items, the rest (MAP/CHUNKS/TILEINDX/OBJTILES/BASETILE/TILEFLAG)
 * are raw in all three games. */
/* ---- THE ENDING (docs/design/ending.md §0): narration from the user's END.EXE ----
 * CLEAN-ROOM: the text lives only in the user's own executable and goes straight into the
 * never-committed pack. Located STRUCTURALLY: END.EXE holds a block of thirty number words
 * ("zero".."twenty-nine": a run of >=20 consecutive short lowercase fragments without spaces);
 * the narration is the contiguous run of printable prose fragments right after it — 42 pre-wrapped
 * lines (15 pages) + the 3 congratulation lines. Returns the line count (0 = absent). */
#define EN_MAX 48
#define EN_LEN 96
static int extract_ending(const char *dir, char lines[EN_MAX][EN_LEN], char nums[30][16], int *nnum)
{
    char path[1024]; snprintf(path,sizeof path,"%s/END.EXE",dir);
    long n; uint8_t *d=slurp_path(path,NULL,&n); *nnum=0;
    if(!d){ printf("ending text: END.EXE not found -> engine notice only\n"); return 0; }
    /* 1. the number-word table: >=20 short lowercase words, NUL-padded (empty fragments between) */
    long i=0, after=-1; int run=0; long wpos[64]; int nw=0;
    while(i<n){
        long j=i; while(j<n && d[j]) j++;
        int L=(int)(j-i);
        if(L==0){ i=j+1; continue; }                              /* padding inside the table */
        int word=(L>=3 && L<=12);
        if(word) for(int k=0;k<L;k++){ uint8_t c=d[i+k]; if(!((c>='a'&&c<='z')||c=='-')){ word=0; break; } }
        if(word){ if(run<64) wpos[run]=i; run++; }
        else { if(run>=20){ after=i; break; } run=0; }
        i=j+1;
    }
    if(after<0){ printf("ending text: number-word block not found -> engine notice only\n"); free(d); return 0; }
    nw=run>64?64:run;
    { int from=nw>30?nw-30:0, cnt=0;                               /* the last 30 words = zero..twenty-nine */
      for(int k=from;k<nw;k++){ long p=wpos[k]; int L=0; while(p+L<n && d[p+L] && L<15) L++; memcpy(nums[cnt],d+p,(size_t)L); nums[cnt][L]=0; cnt++; }
      *nnum=cnt; }
    /* 2. the first narration line is the printable TAIL of the fragment after the table (it follows a
     *    pointer table with no NUL between); 3. then consecutive printable fragments, 42 lines in all */
    int nl=0;
    { long j=after; while(j<n && d[j]) j++;
      long t=j; while(t>after && d[t-1]>=32 && d[t-1]<127) t--;
      int L=(int)(j-t); if(L>0 && L<EN_LEN){ memcpy(lines[nl],d+t,(size_t)L); lines[nl][L]=0; nl++; }
      long p=j+1;
      while(p<n && nl<42){
          long q=p; while(q<n && d[q]) q++; int Lq=(int)(q-p), ok=(Lq>0 && Lq<EN_LEN);
          for(int k=0;k<Lq && ok;k++){ uint8_t c=d[p+k]; if(!(c>=32&&c<127)) ok=0; }
          if(!ok) break;
          memcpy(lines[nl],d+p,(size_t)Lq); lines[nl][Lq]=0; nl++; p=q+1;
      }
      /* 4. the congratulations: an all-capitals word (control bytes stripped), the "Thou hast completed..."
       *    sentence head, and the "Report thy feat..." tail after the ".\n" of a later fragment */
      int got=0;
      for(int f=0; f<16 && p<n && got<3; f++){
          long q=p; while(q<n && d[q]) q++; int Lq=(int)(q-p);
          char buf[EN_LEN]; int bl=0, caps=0, sp=0, nlpos=-1;
          for(int k=0;k<Lq && bl<EN_LEN-1;k++){ uint8_t c=d[p+k]; if(c=='\n' && nlpos<0) nlpos=bl; if(c>=32&&c<127){ buf[bl++]=(char)c; if(c>='A'&&c<='Z') caps++; if(c==' ') sp++; } }
          buf[bl]=0;
          if(got==0){ if(bl>=10 && caps==bl){ snprintf(lines[nl++],EN_LEN,"%s",buf); got=1; } }
          else if(got==1){ if(bl>=30 && sp>=4){ while(bl>0 && buf[bl-1]==' ') buf[--bl]=0; snprintf(lines[nl++],EN_LEN,"%s",buf); got=2; } }
          else { if(nlpos>=0 && bl-nlpos>=20){ snprintf(lines[nl++],EN_LEN,"%s",buf+nlpos); got=3; } }
          p=q+1;
      } }
    printf("ending text: extracted %d lines + %d number words from END.EXE @%#lx\n", nl, *nnum, (unsigned long)after);
    free(d); return nl;
}
/* an ILBM palette file's CMAP (256 x 8-bit RGB) as the pack's 6-bit RGB */
static int load_lbm_pal6(const char *dir, const char *name, uint8_t out[768])
{
    long n; uint8_t *d=slurp(dir,name,&n); if(!d) return 0;
    int ok=0;
    for(long i=0;i+8<=n;i++) if(!memcmp(d+i,"CMAP",4)){
        long sz=((long)d[i+4]<<24)|((long)d[i+5]<<16)|((long)d[i+6]<<8)|d[i+7];
        if(sz>=768 && i+8+768<=n){ for(int k=0;k<768;k++) out[k]=(uint8_t)(d[i+8+k]>>2); ok=1; }
        break; }
    free(d); return ok;
}

static uint8_t *load_core_asset(const char *dir, const char *name, uint8_t marker, long *outlen)
{
    long n; uint8_t *b = slurp(dir, name, &n);
    u6lzc_t lc;
    if (u6lzc_open(&lc, b, (int32_t)n, marker) && u6lzc_count(&lc) >= 1){   /* .LZC wrap */
        int32_t isz; uint8_t fl; const uint8_t *p = u6lzc_entry(&lc, 0, &isz, &fl);
        if (p){
            int32_t cap = u6lzc_is_compressed(&lc, 0) ? u6lzw_unpacked_size(p, isz) : isz;
            if (cap <= 0) cap = isz;
            uint8_t *out = malloc((size_t)cap);
            int32_t got = u6lzc_read(&lc, 0, out, cap);
            free(b);
            if (got > 0){ *outlen = got; return out; }
            printf("%s: LZC item0 decode failed\n", name); free(out); return NULL;
        }
    }
    int32_t un = u6lzw_unpacked_size(b, (int32_t)n);                        /* bare LZW (U6 style) */
    if (un > 0 && n >= 6 && b[4] == 0x00 && (b[5] & 1)){
        uint8_t *out = malloc((size_t)un);
        int32_t got = u6lzw_decompress(b, (int32_t)n, out, un);
        free(b);
        if (got == un){ *outlen = un; return out; }
        printf("%s: LZW decode failed\n", name); free(out); return NULL;
    }
    *outlen = n; return b;                                                  /* raw */
}

/* Convert a WOU proportional font (SE `SAVAGE.FNT` / MD `FONTS.LZC`, itself
 * LZC-wrapped LZW) to the U6.CH 8x8 1bpp format (256 glyphs x 8 bytes, MSB-left,
 * bit set = ink) so the engine's existing text renderer can draw it. See
 * docs/formats/fonts.md. WOU layout (decompressed): [0]=height(8) [3]=transparent
 * pixel value; [4..259] widths[256]; [260..515] glyph-offset LOW bytes + [516..771]
 * HIGH bytes -> u16 absolute glyph offset; glyph = width*8 bytes, ROW-major
 * (8 rows x width), a pixel is INK iff its byte != the transparent value. Widths
 * are <=9 (one glyph is 9); columns past 8 are clipped. Returns 1 on success. */
static int convert_wou_font(const char *dir, const char *name, uint8_t marker, uint8_t out[2048])
{
    long fl; uint8_t *f = load_core_asset(dir, name, marker, &fl);
    if (!f || fl < 772){ printf("%s: WOU font missing/short (%ld)\n", name, f ? fl : -1); return 0; }
    int transp = f[3];
    for (int ch = 0; ch < 256; ch++){
        int w = f[4 + ch];
        long g = f[260 + ch] | ((long)f[516 + ch] << 8);
        for (int r = 0; r < 8; r++){
            uint8_t bits = 0;
            for (int col = 0; col < w && col < 8; col++)
                if (g + (long)r * w + col < fl && f[g + (long)r * w + col] != transp)
                    bits |= (uint8_t)(0x80 >> col);
            out[ch * 8 + r] = bits;
        }
    }
    return 1;
}

/* SE's portrait frame and backdrops (rules/se_screen.md §5): BKGRND.LZC's items, each one 1-shape library,
 * decoded: [4 "CBKG"][u16 n][n x (u16 w, u16 h)][n x w*h indices]. Item 0 is the stone frame, 1-12 the scenery. */
static int convert_bkgrnd(const char *dir, uint8_t marker, FILE *out)
{
    long fl; uint8_t *b = slurp(dir, "BKGRND.LZC", &fl);
    u6lzc_t lc;
    if (!b || !u6lzc_open(&lc, b, (int32_t)fl, marker)){ printf("BKGRND.LZC: not an .LZC\n"); free(b); return 0; }
    int ni = u6lzc_count(&lc); if (ni > 32) ni = 32;
    uint8_t (*px)[160*120] = (uint8_t (*)[160*120])scratch(32 * sizeof *px, 0), *item = scratch(65536, 0); int W[32], H[32]; long tot = 0;
    for (int it = 0; it < ni; it++){
        int32_t sz = u6lzc_read(&lc, it, item, 65536);   /* stored or packed */
        W[it] = H[it] = 0;
        if (sz <= 0 || !u6shape_decode(item, sz, 0, &W[it], &H[it], px[it], (int32_t)sizeof px[it])){ W[it] = H[it] = 0; }
        tot += (long)W[it] * H[it]; }
    fwrite("CBKG", 1, 4, out); be16(out, (unsigned)ni);
    for (int it = 0; it < ni; it++){ be16(out, (unsigned)W[it]); be16(out, (unsigned)H[it]); }
    for (int it = 0; it < ni; it++) fwrite(px[it], 1, (size_t)W[it] * H[it], out);
    printf("  +CBKG: BKGRND.LZC -> %d pictures (%ld B)\n", ni, tot);
    free(px); free(item); free(b); return ni;
}

/* shape `shape` of item `item` of an .LZC shape library, decoded into px (255 = see-through); 0 if absent */
static int lzc_shape(const char *dir, const char *name, uint8_t marker, int item, int shape, int *w, int *h, uint8_t *px, int32_t cap)
{
    long fl; uint8_t *b = slurp(dir, name, &fl); u6lzc_t lc; *w = *h = 0;
    if (!b || !u6lzc_open(&lc, b, (int32_t)fl, marker) || item >= u6lzc_count(&lc)){ free(b); return 0; }
    uint8_t *it = scratch(65536, 0); int32_t sz = u6lzc_read(&lc, item, it, 65536);
    int ok = sz > 0 && u6shape_decode(it, sz, shape, w, h, px, cap);
    if (!ok) *w = *h = 0;
    free(it); free(b); return ok;
}

/* MD's portrait frame, backdrops and paper dolls (rules/md_screen.md §1, §4, §5) in SE's CBKG layout: item 0 the
 * portrait frame (MDSCREEN item 1), 1-8 MDBACK's eight backdrops, 9 on MDINV's dolls (shape 0 of each item). */
static int convert_mdbkg(const char *dir, uint8_t marker, FILE *out)
{
    enum { NMAX = 32 }; uint8_t (*px)[128*120] = (uint8_t (*)[128*120])scratch(NMAX * sizeof *px, 0); int W[NMAX], H[NMAX], ni = 0; long tot = 0;
    lzc_shape(dir, "MDSCREEN.LZC", marker, 1, 0, &W[ni], &H[ni], px[ni], (int32_t)sizeof px[0]); ni++;
    for (int k = 0; k < 8; k++, ni++) lzc_shape(dir, "MDBACK.LZC", marker, k, 0, &W[ni], &H[ni], px[ni], (int32_t)sizeof px[0]);
    { long fl; uint8_t *b = slurp(dir, "MDINV.LZC", &fl); u6lzc_t lc; int nd = 0;
      if (b && u6lzc_open(&lc, b, (int32_t)fl, marker)) nd = u6lzc_count(&lc);
      free(b); if (nd > NMAX - ni) nd = NMAX - ni;
      for (int k = 0; k < nd; k++, ni++) lzc_shape(dir, "MDINV.LZC", marker, k, 0, &W[ni], &H[ni], px[ni], (int32_t)sizeof px[0]); }
    fwrite("CBKG", 1, 4, out); be16(out, (unsigned)ni);
    for (int it = 0; it < ni; it++){ be16(out, (unsigned)W[it]); be16(out, (unsigned)H[it]); tot += (long)W[it] * H[it]; }
    for (int it = 0; it < ni; it++) fwrite(px[it], 1, (size_t)W[it] * H[it], out);
    printf("  +CBKG: MDSCREEN/MDBACK/MDINV -> %d pictures (%ld B)\n", ni, tot);
    free(px); return ni;
}

/* SE's scenes in play (rules/se_scenes.md): MIDGAME1-5.LZC, four items a scene (three text pages, then a one-shape
 * picture). "CMID" [u8 nfiles] then per file [u8 nitems][nitems x (u8 kind 0 none/1 text/2 picture, u16 w, u16 h,
 * u32 len)], then every item's bytes in order (texts as stored, NUL-ended; pictures decoded to w*h indices).
 * Written last in the library tail with a trailer [u32 block length]["CMDE"], so the tail's resident read stops
 * short of it and the engine reads a scene from the disk when it plays. */
static long convert_midgame(const char *dir, uint8_t marker, FILE *out)
{
    uint8_t *px = scratch(160*144, 0), *item = scratch(65536, 0); int nit[5]; long tot=0, start=ftell(out);
    u6lzc_t lc[5]; uint8_t *buf[5];
    for(int f=0;f<5;f++){ char nm[16]; long fl; snprintf(nm,sizeof nm,"MIDGAME%d.LZC",f+1); nit[f]=0;
        buf[f]=slurp(dir,nm,&fl);
        if(!buf[f] || !u6lzc_open(&lc[f],buf[f],(int32_t)fl,marker)){ printf("%s: missing\n",nm); free(buf[f]); buf[f]=NULL; continue; }
        nit[f]=u6lzc_count(&lc[f]); if(nit[f]>16) nit[f]=16; }
    fwrite("CMID",1,4,out); fputc(5,out);
    long hdr[5];
    for(int f=0;f<5;f++){ fputc(nit[f],out); hdr[f]=ftell(out); for(int k=0;k<nit[f]*9;k++) fputc(0,out); }   /* filled in below */
    static uint8_t ent[5][16][9];
    for(int f=0;f<5;f++) for(int it=0;it<nit[f];it++){
        int32_t sz=u6lzc_read(&lc[f],it,item,65536), n=0; int k=0, w=0, h=0;
        if(sz>0 && (it&3)==3){ if(u6shape_decode(item,sz,0,&w,&h,px,160*144)){ k=2; n=(int32_t)w*h; fwrite(px,1,(size_t)n,out); } else w=h=0; }
        else if(sz>0){ while(n<sz && item[n]) n++; fwrite(item,1,(size_t)n,out); fputc(0,out); n++; k=1; }
        uint8_t *e=ent[f][it]; e[0]=(uint8_t)k; e[1]=(uint8_t)(w>>8); e[2]=(uint8_t)w; e[3]=(uint8_t)(h>>8); e[4]=(uint8_t)h;
        e[5]=(uint8_t)(n>>24); e[6]=(uint8_t)(n>>16); e[7]=(uint8_t)(n>>8); e[8]=(uint8_t)n; tot+=n; }
    long end=ftell(out);
    for(int f=0;f<5;f++){ fseek(out,hdr[f],SEEK_SET); fwrite(ent[f],9,(size_t)nit[f],out); free(buf[f]); }
    fseek(out,end,SEEK_SET);
    long L=end-start; be32(out,(unsigned long)L); fwrite("CMDE",1,4,out);
    printf("  +CMID: MIDGAME1-5.LZC -> %d+%d+%d+%d+%d items (%ld B)\n",nit[0],nit[1],nit[2],nit[3],nit[4],tot);
    free(px); free(item); return L;
}

/* SE's front end (docs/design/se_front_end.md): SAVAGE.PAL's three palettes (6-bit, 3 x 768) and the items of TITLE,
 * INTRO, CREATE and ENDGAME.LZC as stored (each a shape library, shapes.md; the engine decodes a picture when it shows it).
 * "CSFE" [3 x 768 palette][u8 ngroups][FE_ROOM x (u8 file, u8 item, u32 len), the first ngroups used] then the items'
 * bytes in order. File 4 item 0 is SAVAGE.FNT unpacked (the WOU font); file 5 item 0 the words read from SAVAGE.EXE;
 * file 6 items 0-19 MUSIC.LZC's songs unpacked; file 7 the ST's 16 colours per screen; file 8 items 0 and 2 SAVAGE.TIM's.
 * Written in the library tail just before the scenes' block, with a trailer [u32 block length]["CFEE"]. */
#define FE_ROOM 255                                                  /* the CSFE list's room (the engine's reader agrees) */
static long convert_sefe(const char *dir, uint8_t marker, FILE *out)
{
    static const char *FN[4]={"TITLE.LZC","INTRO.LZC","CREATE.LZC","ENDGAME.LZC"};
    uint8_t *item = scratch(230000, 0); uint8_t pal[3*768]; long start=ftell(out);   /* (the largest, INTRO 1, is 223844) */
    memset(pal,0,sizeof pal);
    {   long fl; uint8_t *b=slurp(dir,"SAVAGE.PAL",&fl); u6lzc_t lc;
        if(b && u6lzc_open(&lc,b,(int32_t)fl,marker)){ int32_t n=u6lzc_read(&lc,0,item,230000);
            for(int i=0;i<3*768 && i<n;i++) pal[i]=(uint8_t)(item[i]>>2); }
        else printf("SAVAGE.PAL: missing\n");
        free(b); }
    fwrite("CSFE",1,4,out); fwrite(pal,1,sizeof pal,out);
    int ng=0; uint8_t gf[FE_ROOM], gi[FE_ROOM]; int32_t gl[FE_ROOM]; long cnt=ftell(out); fputc(0,out);
    long hdr=ftell(out); for(int k=0;k<FE_ROOM*6;k++) fputc(0,out);       /* room for the list; filled in below */
    for(int f=0;f<4;f++){ long fl; uint8_t *b=slurp(dir,FN[f],&fl); u6lzc_t lc;
        if(!b || !u6lzc_open(&lc,b,(int32_t)fl,marker)){ printf("%s: missing\n",FN[f]); free(b); continue; }
        int ni=u6lzc_count(&lc);
        for(int it=0;it<ni && ng<FE_ROOM;it++){ int32_t n=u6lzc_read(&lc,it,item,230000); if(n<=0) continue;
            fwrite(item,1,(size_t)n,out); gf[ng]=(uint8_t)f; gi[ng]=(uint8_t)it; gl[ng]=n; ng++; }
        free(b); }
    {   long fl; uint8_t *b=slurp(dir,"SAVAGE.FNT",&fl); u6lzc_t lc;   /* the cutscene font (fonts.md, WOU), unpacked: group (4, 0) */
        if(b && u6lzc_open(&lc,b,(int32_t)fl,marker) && ng<FE_ROOM){ int32_t n=u6lzc_read(&lc,0,item,230000);
            if(n>0){ fwrite(item,1,(size_t)n,out); gf[ng]=4; gi[ng]=0; gl[ng]=n; ng++; } }
        else printf("SAVAGE.FNT: missing\n");
        free(b); }
    {   long fl; uint8_t *b=slurp(dir,"MUSIC.LZC",&fl); u6lzc_t lc;          /* the songs, unpacked MIDI files: groups (6, 0-19) (formats/se_music.md) */
        if(b && u6lzc_open(&lc,b,(int32_t)fl,marker)){ int ni=u6lzc_count(&lc);
            for(int it=0;it<ni && it<20 && ng<FE_ROOM;it++){ int32_t n=u6lzc_read(&lc,it,item,230000);
                if(n>0){ fwrite(item,1,(size_t)n,out); gf[ng]=6; gi[ng]=(uint8_t)it; gl[ng]=n; ng++; } } }
        else printf("MUSIC.LZC: missing\n");
        free(b); }
    {   long fl; uint8_t *b=slurp(dir,"SAVAGE.TIM",&fl); u6lzc_t lc;       /* the sound effects' data (rules/se_sound_effects.md): groups (8, 0) the MT-32 */
        if(b && u6lzc_open(&lc,b,(int32_t)fl,marker)){                      /* timbres and patches, (8, 2) the PC speaker's records, as stored */
            for(int it=0;it<=2 && ng<FE_ROOM;it+=2){ int32_t n=u6lzc_read(&lc,it,item,230000);
                if(n>0){ fwrite(item,1,(size_t)n,out); gf[ng]=8; gi[ng]=(uint8_t)it; gl[ng]=n; ng++; } } }
        else printf("SAVAGE.TIM: missing\n");
        free(b); }
    {   long fl; uint8_t *x=slurp(dir,"SAVAGE.EXE",&fl);              /* the front end's words from the user's SAVAGE.EXE: group (5, 0) */
        long img=0, dg=-1;                                                  /* (se_front_end.md "Strings"): [u8 n][n NUL-ended strings] */
        if(x && fl>0x40 && x[0]=='M' && x[1]=='Z'){ img=(long)(x[8]|(x[9]<<8))*16;
            for(long i=img;i+30<fl;i++) if(!memcmp(x+i,"Turbo C++ - Copyright 1990",26)){ dg=i-4; break; } }
        if(dg>0 && ng<FE_ROOM){
            static const uint16_t OPEN[7]={0xd7c,0xdd3,0xe4f,0xebc,0xefe,0xf68,0xfc8};
            uint16_t at[96]; int na=0;
            for(int k=0;k<7;k++) at[na++]=OPEN[k];
            for(int q=0;q<6;q++) for(int k=0;k<4;k++){ long o=dg+0x564+q*12+k*2; at[na++]=(uint16_t)(x[o]|(x[o+1]<<8)); }   /* the questions (DS:0x564) */
            for(int k=0;k<10;k++){ long o=dg+0x623+k*2; at[na++]=(uint16_t)(x[o]|(x[o+1]<<8)); }   /* the story so far (DS:0x623) */
            for(int k=0;k<16;k++){ long o=dg+0x637+k*2; at[na++]=(uint16_t)(x[o]|(x[o+1]<<8)); }   /* the ending (DS:0x637) */
            { uint16_t t=0x1dff; for(int k=0;k<12;k++){ at[na++]=t; t=(uint16_t)(t+strlen((const char*)x+dg+t)+1); } }   /* its date words (DS:0x1dff) */
            at[na++]=0x15d2; at[na++]=0x15d9;                                                    /* "one %s", "%d %ss" */
            long n0=ftell(out); fputc(na,out);
            for(int k=0;k<na;k++){ if(at[k]) { const char*t=(const char*)x+dg+at[k]; fwrite(t,1,strlen(t),out); } fputc(0,out); }
            gf[ng]=5; gi[ng]=0; gl[ng]=(int32_t)(ftell(out)-n0); ng++; }
        else printf("SAVAGE.EXE: missing or not the one read (front end words)\n");
        free(x); }
    {   /* the ST's 16 colours for each screen (design/se_front_end.md "The ST"): group (7, k) = [16 x {r,g,b} 3-bit][256 lut],
         * quantised from what the screen shows under its palette, as U6's scenes are (palette_lowcolor.md) */
        typedef struct { int8_t f, it, lo, hi, w16, bg; } part_t;
        typedef struct { int pal; part_t p[6]; int blue; } scr_t;
        static const scr_t SCR[13]={
            {2,{{0,0,0,0,16,1},{0,12,0,0,16,0},{0,1,0,12,8,0},{0,2,0,15,8,0},{0,0,1,3,32,0},{0,11,0,23,16,0}},0},  /* 0 Origin FX (items 3-10 below) */
            {0,{{1,0,0,0,16,1}},0},                                                                             /* 1 Lord British presents */
            {0,{{1,0,1,1,16,1}},0},                                                                             /* 2 Worlds of Ultima */
            {0,{{1,1,0,0,16,1},{1,1,2,2,16,0},{1,1,5,5,16,0},{1,2,0,0,32,0},{1,1,8,12,8,0}},0},                 /* 3 the title over the dusk jungle */
            {0,{{1,1,0,0,16,1},{1,1,1,7,16,0},{1,2,1,6,32,0}},0},                                               /* 4 the pan and its credits */
            {0,{{2,0,0,0,16,1},{2,0,1,15,32,0},{2,6,0,12,16,0}},0},                                             /* 5 the menu (and About) */
            {1,{{2,1,2,2,16,1},{2,1,0,1,16,0},{2,4,2,2,16,0},{2,2,0,5,8,0},{2,3,0,19,4,0}},1},                  /* 6 character creation */
            {1,{{2,5,0,0,16,1},{2,5,1,10,16,0}},1},                                                             /* 7 the story so far */
            {1,{{3,0,0,0,16,1}},1},{1,{{3,0,1,1,16,1}},1},{1,{{3,0,2,2,16,1}},1},{1,{{3,0,3,3,16,1}},1},{1,{{3,0,4,4,16,1}},1} };  /* 8-12 the ending */
        static long fq[256]; uint8_t *px = scratch(64000, 0);
        for(int k=0;k<13 && ng<FE_ROOM;k++){ memset(fq,0,sizeof fq);
            for(int pi=0;pi<6+8;pi++){ part_t q;
                if(pi<6) q=SCR[k].p[pi]; else if(k==0){ q.f=0; q.it=(int8_t)(3+pi-6); q.lo=0; q.hi=20; q.w16=8; q.bg=0; } else break;   /* (TITLE 3-10) */
                if(!q.w16) continue;
                long fl; uint8_t *bf=slurp(dir,FN[(int)q.f],&fl); u6lzc_t lc; int32_t n=0;
                if(bf && u6lzc_open(&lc,bf,(int32_t)fl,marker)) n=u6lzc_read(&lc,q.it,item,230000);
                free(bf); if(n<=0) continue;
                int cntsh=u6shape_count(item,n);
                for(int sh=q.lo; sh<=q.hi && sh<cntsh; sh++){ int w,h; if(!u6shape_decode(item,n,sh,&w,&h,px,64000)) continue;
                    for(long i=0;i<(long)w*h;i++){ int c=px[i]; if(c==U6SHAPE_TRANSPARENT){ if(q.bg) fq[0]+=q.w16; } else fq[c]+=q.w16; } } }
            { long t=0; for(int i=0;i<256;i++) t+=fq[i];
              if(SCR[k].blue) fq[1]+=t/40;                                  /* the text box's arrow (colour 1) keeps a slot */
              fq[0]+=t/100+1; }                                             /* colour 0 (the cleared screen, the border) kept exact */
            uint8_t lcb[48+256]; build_lc_freq(pal+SCR[k].pal*768,fq,0,0,lcb);
            {   int z=lcb[48];                                              /* and in register 0: the ST's border is colour 0 */
                if(z){ for(int c=0;c<3;c++){ uint8_t t=lcb[z*3+c]; lcb[z*3+c]=lcb[c]; lcb[c]=t; }
                    for(int i=0;i<256;i++){ if(lcb[48+i]==z) lcb[48+i]=0; else if(lcb[48+i]==0) lcb[48+i]=(uint8_t)z; } } }
            fwrite(lcb,1,sizeof lcb,out); gf[ng]=7; gi[ng]=(uint8_t)k; gl[ng]=(int32_t)sizeof lcb; ng++; } free(px); }
    long end=ftell(out);
    fseek(out,cnt,SEEK_SET); fputc(ng,out);
    for(int k=0;k<ng;k++){ fputc(gf[k],out); fputc(gi[k],out); be32(out,(unsigned long)gl[k]); }
    fseek(out,end,SEEK_SET);
    long L=end-start; be32(out,(unsigned long)L); fwrite("CFEE",1,4,out);
    printf("  +CSFE: SAVAGE.PAL + TITLE/INTRO/CREATE/ENDGAME.LZC -> %d items (%ld B)\n",ng,L);
    (void)hdr; free(item); return L;
}

/* MD's front end (docs/design/md_front_end.md "The pack"): the same CSFE block as SE's, its own numbering. Palettes:
 * 0 MD_TITLE.PAL, 1 STRAX.PAL (each the 768 bytes at file offset 0x30, the IFF CMAP's data, halved twice to 6 bits as
 * MARTIAN.EXE does), 2 unused. Groups: (0, k) MDMENU.LZC, (1, k) CREATE.LZC, (2, k) SCENETXT.LZC, as stored; (4, 0)
 * FONTS.LZC unpacked (the WOU font, fonts.md); the story's (8-13, k) SCENE1, SCENE2, SCENE3, SCENE4A, SCENE4B, MOONGATE;
 * About's (14, 0) MARS; the introduction's (15-22, k) LOGOS, FAIR, CREDITS, LOWELL, FUSE, FLASH, FLIGHT, CABIN; the
 * Origin opening's (23, 0-12) TITLE; the ending's (25, 0-8) ENDGAME (§5h); the ST's 16 for each screen, (7, 0-25)
 * (§7a). The songs, unpacked MIDI files, as SE's in group 6 (formats/se_music.md): (6, 0-15)
 * MUSIC.LZC's (the game's), (6, 19) STRX_MUS.LZC item 0 (the opening's: the same file as SE's song 19), (6, 20-31)
 * MDD_MUS.LZC's items 0-11 (the front end's). MD.TIM items 0 (the MT-32's timbres and patches) and 2 (the PC speaker's
 * records) as stored, as (24, 0) and (24, 2) (SE's are group 8, which is SCENE1 here): SAVAGE.TIM's layout. Written
 * where SE's goes, with the same trailer [u32 length]["CFEE"]. */
static long convert_mdfe(const char *dir, uint8_t marker, FILE *out)
{
    static const struct { const char *fn; uint8_t f; } FL[21]={{"MDMENU.LZC",0},{"CREATE.LZC",1},{"SCENETXT.LZC",2},{"FONTS.LZC",4},
        {"SCENE1.LZC",8},{"SCENE2.LZC",9},{"SCENE3.LZC",10},{"SCENE4A.LZC",11},{"SCENE4B.LZC",12},{"MOONGATE.LZC",13},
        {"MARS.LZC",14},{"LOGOS.LZC",15},{"FAIR.LZC",16},{"CREDITS.LZC",17},{"LOWELL.LZC",18},{"FUSE.LZC",19},
        {"FLASH.LZC",20},{"FLIGHT.LZC",21},{"CABIN.LZC",22},{"TITLE.LZC",23},{"ENDGAME.LZC",25}};
    static const struct { const char *fn; int first, n, at; uint8_t f; } SL[4]={{"MUSIC.LZC",0,16,0,6},{"STRX_MUS.LZC",0,1,19,6},
        {"MDD_MUS.LZC",0,12,20,6},{"MD.TIM",0,3,0,24}};      /* (MD.TIM: items 0 and 2 only, below) */
    uint8_t *item = scratch(300000, 0); uint8_t pal[3*768]; long start=ftell(out);
    memset(pal,0,sizeof pal);
    for(int k=0;k<2;k++){ long fl; uint8_t *b=slurp(dir,k?"STRAX.PAL":"MD_TITLE.PAL",&fl);
        if(b && fl>=0x30+768) for(int i=0;i<768;i++) pal[k*768+i]=(uint8_t)(b[0x30+i]>>2);
        else printf("%s: missing\n",k?"STRAX.PAL":"MD_TITLE.PAL");
        free(b); }
    fwrite("CSFE",1,4,out); fwrite(pal,1,sizeof pal,out);
    int ng=0; uint8_t gf[FE_ROOM], gi[FE_ROOM]; int32_t gl[FE_ROOM]; long cnt=ftell(out); fputc(0,out);
    for(int k=0;k<FE_ROOM*6;k++) fputc(0,out);                          /* room for the list; filled in below */
    for(int f=0;f<21;f++){ long fl; uint8_t *b=slurp(dir,FL[f].fn,&fl); u6lzc_t lc;
        if(!b || !u6lzc_open(&lc,b,(int32_t)fl,marker)){ printf("%s: missing\n",FL[f].fn); free(b); continue; }
        int ni=u6lzc_count(&lc);
        for(int it=0;it<ni && ng<FE_ROOM;it++){ int32_t n=u6lzc_read(&lc,it,item,300000); if(n<=0) continue;
            fwrite(item,1,(size_t)n,out); gf[ng]=FL[f].f; gi[ng]=(uint8_t)it; gl[ng]=n; ng++; }
        free(b); }
    for(int f=0;f<4;f++){ long fl; uint8_t *b=slurp(dir,SL[f].fn,&fl); u6lzc_t lc;   /* the songs and MD.TIM */
        if(!b || !u6lzc_open(&lc,b,(int32_t)fl,marker)){ printf("%s: missing\n",SL[f].fn); free(b); continue; }
        for(int k=0;k<SL[f].n && ng<FE_ROOM;k++){ int it=SL[f].first+k; if(SL[f].f==24 && it==1) continue;
            int32_t n=u6lzc_read(&lc,it,item,300000); if(n<=0) continue;
            fwrite(item,1,(size_t)n,out); gf[ng]=SL[f].f; gi[ng]=(uint8_t)(SL[f].at+k); gl[ng]=n; ng++; }
        free(b); }
    {   /* the ST's 16 colours for each screen (design/md_front_end.md §7a): group (7, k) as SE's, [16 x {r,g,b}
         * 3-bit][256 lut], quantised from the pictures the screen shows under its palette. A part: screen k, the pack
         * group g its item is in, the item, shapes lo-hi, weight a pixel, bg = its uncovered pixels count as colour 0 */
        typedef struct { int8_t k, g, it; uint8_t lo, hi, w16, bg; } part_t;
        static const part_t P[]={
            {0,23,0,0,0,16,1},{0,23,12,0,0,16,0},{0,23,1,0,12,8,0},{0,23,2,0,15,8,0},{0,23,0,1,3,32,0},{0,23,11,0,23,16,0},
            {0,23,3,0,20,8,0},{0,23,4,0,20,8,0},{0,23,5,0,20,8,0},{0,23,6,0,20,8,0},{0,23,7,0,20,8,0},{0,23,8,0,20,8,0},
            {0,23,9,0,20,8,0},{0,23,10,0,20,8,0},                                         /* 0 the Origin opening (SE's parts) */
            {1,0,0,0,255,16,1},                                                            /* 1 the menu */
            {2,14,0,0,1,16,1},                                                             /* 2 About */
            {3,1,0,0,255,16,1},{3,1,1,0,255,16,0},{3,1,2,0,255,8,0},                       /* 3 Create Character */
            {4,8,0,0,1,16,1},{4,8,1,0,255,8,0},{4,8,2,0,255,8,0},{4,8,3,0,255,8,0},{4,8,4,0,255,8,0},
            {4,8,5,0,1,16,1},{4,8,6,0,255,8,0},{4,8,7,0,255,16,1},{4,8,8,0,255,8,0},       /* 4 the story's scene 1 */
            {5,9,0,0,255,16,1},                                                            /* 5 scene 2's map */
            {6,9,1,0,255,16,1},{6,9,2,0,255,16,0},{6,9,3,0,255,8,0},{6,9,4,0,255,8,0},     /* 6 scene 2's walk */
            {7,10,0,0,255,16,1},{7,10,1,0,255,8,0},{7,10,2,0,255,8,0},{7,10,3,0,255,8,0},{7,10,4,0,255,16,1},
            {7,13,1,0,255,8,0},{7,13,2,0,255,8,0},{7,13,4,0,255,8,0},                      /* 7 scene 3 */
            {8,11,0,0,255,16,1},{8,11,1,0,255,8,0},{8,11,2,0,255,8,0},{8,11,3,0,255,8,0},{8,11,4,0,255,8,0},
            {8,11,5,0,255,8,0},{8,11,6,0,255,8,0},{8,11,7,0,255,16,1},{8,11,8,0,255,16,1},{8,11,9,0,255,16,1},
            {8,12,0,0,255,8,0},{8,12,1,0,255,8,0},{8,12,2,0,255,8,0},
            {8,13,0,0,255,8,0},{8,13,1,0,255,8,0},{8,13,3,0,255,8,0},{8,13,5,0,255,8,0},   /* 8 scene 4 */
            {9,15,0,0,0,16,1},{10,15,1,0,0,16,1},{11,15,2,0,0,16,1},                       /* 9-11 the logos */
            {12,16,0,0,255,16,1},{12,16,1,0,255,8,0},{12,16,2,0,255,8,0},{12,16,3,0,255,8,0},{12,16,4,0,255,8,0},
            {12,16,5,0,255,8,0},                                                           /* 12 the fair */
            {13,17,0,0,0,16,1},{13,17,1,0,0,16,1},{13,17,2,0,0,16,1},{13,17,3,0,0,16,1},{13,17,4,0,0,16,1},
            {13,17,5,0,0,16,1},                                                            /* 13 the cards */
            {14,18,0,0,0,16,1},{14,18,0,1,255,8,0},                                        /* 14 Lowell */
            {15,19,0,0,0,16,1},{15,19,0,1,255,8,0},                                        /* 15 the fuse */
            {16,16,0,0,255,16,1},{16,16,1,0,255,8,0},{16,16,3,0,255,8,0},{16,16,4,0,255,8,0},
            {16,20,0,0,255,8,0},{16,20,1,0,255,8,0},                                       /* 16 the blast */
            {17,21,0,0,255,16,1},{17,21,1,0,255,8,0},                                      /* 17 the flight */
            {18,22,0,0,255,16,1},{18,22,1,0,255,8,0},{18,22,2,0,255,8,0},{18,22,3,0,255,8,0},{18,22,4,0,255,8,0},
            {18,22,5,0,255,8,0},{18,22,6,0,255,8,0},                                       /* 18 the cabin */
            {19,14,0,0,3,16,1},                                                            /* 19 Mars */
            {20,25,0,0,255,16,1},{21,25,1,0,255,16,1},{22,25,2,0,255,16,1},{23,25,3,0,255,16,1},
            {24,25,4,0,255,16,1},{24,13,1,0,255,8,0},
            {25,25,5,0,255,16,1},{25,25,6,0,255,8,0},{25,25,7,0,255,8,0},{25,25,8,0,255,8,0} };   /* 20-25 the ending */
        static const uint8_t TXT[26][8]={{0},{15},{6,14},{4,6,14,15},{2,9,14},{9},{0},{2,14},{2,4,6,7,9,11,14},
            {0},{0},{0},{0},{15},{0},{0},{0},{0},{0},{0},{4},{4},{4},{4},{4},{4}};   /* the words' colours, each kept a slot */
        static long fq[256]; uint8_t *px = scratch(64000, 0);
        for(int k=0;k<26 && ng<FE_ROOM;k++){ memset(fq,0,sizeof fq);
            for(size_t pi=0;pi<sizeof P/sizeof P[0];pi++){ const part_t *q=&P[pi]; if(q->k!=k) continue;
                const char *fn=NULL; for(int f=0;f<21;f++) if(FL[f].f==q->g) fn=FL[f].fn;
                long fl; uint8_t *bf=fn?slurp(dir,fn,&fl):NULL; u6lzc_t lc; int32_t n=0;
                if(bf && u6lzc_open(&lc,bf,(int32_t)fl,marker)) n=u6lzc_read(&lc,q->it,item,300000);
                free(bf); if(n<=0) continue;
                int cntsh=u6shape_count(item,n);
                for(int sh=q->lo; sh<=q->hi && sh<cntsh; sh++){ int w,h; if(!u6shape_decode(item,n,sh,&w,&h,px,64000)) continue;
                    for(long i=0;i<(long)w*h;i++){ int c=px[i]; if(c==U6SHAPE_TRANSPARENT){ if(q->bg) fq[0]+=q->w16; } else fq[c]+=q->w16; } } }
            { long t=0; for(int i=0;i<256;i++) t+=fq[i];
              for(int j=0;j<8 && TXT[k][j];j++) fq[TXT[k][j]]+=t/40;      /* the words' colours keep a slot */
              fq[0]+=t/100+1; }                                             /* colour 0 (the cleared screen, the border) kept exact */
            uint8_t lcb[48+256]; build_lc_freq(pal+(k?0:768),fq,0,0,lcb);  /* (the opening: STRAX.PAL; the rest MD_TITLE.PAL) */
            {   int z=lcb[48];                                              /* and in register 0: the ST's border is colour 0 */
                if(z){ for(int c=0;c<3;c++){ uint8_t t=lcb[z*3+c]; lcb[z*3+c]=lcb[c]; lcb[c]=t; }
                    for(int i=0;i<256;i++){ if(lcb[48+i]==z) lcb[48+i]=0; else if(lcb[48+i]==0) lcb[48+i]=(uint8_t)z; } } }
            fwrite(lcb,1,sizeof lcb,out); gf[ng]=7; gi[ng]=(uint8_t)k; gl[ng]=(int32_t)sizeof lcb; ng++; } free(px); }
    long end=ftell(out);
    fseek(out,cnt,SEEK_SET); fputc(ng,out);
    for(int k=0;k<ng;k++){ fputc(gf[k],out); fputc(gi[k],out); be32(out,(unsigned long)gl[k]); }
    fseek(out,end,SEEK_SET);
    long L=end-start; be32(out,(unsigned long)L); fwrite("CFEE",1,4,out);
    printf("  +CSFE: MD_TITLE/STRAX.PAL + MDMENU/CREATE/SCENETXT/FONTS/SCENE1-4B/MOONGATE/MARS + the introduction's 8 LZCs + TITLE + ENDGAME + the songs + MD.TIM + the ST's 16s -> %d items (%ld B)\n",ng,L);
    free(item); return L;
}
/* MD's scenes in play (rules/md_scenes.md): MIDGAME1-9, A-D.LZC (files 1-13) and MDMAP.LZC (file 14), in SE's CMID
 * layout. MD's scene is five items: three pages, the picture (item 5s+4) and an optional second picture (item 5s+5),
 * a two-shape library (the male and the female Avatar) stored as kind 3: [u16 w][u16 h][w*h] twice, see-through 255.
 * MDMAP's items are one-shape pictures. */
static long convert_mdmid(const char *dir, uint8_t marker, FILE *out)
{
    enum { NF=14 };
    uint8_t *px = scratch(2*(4+160*144), 0), *item = scratch(65536, 0); static uint8_t ent[NF][16][9]; int nit[NF]; long tot=0, start=ftell(out);
    u6lzc_t lc[NF]; uint8_t *buf[NF]; long hdr[NF];
    for(int f=0;f<NF;f++){ char nm[16]; long fl; nit[f]=0;
        if(f<13) snprintf(nm,sizeof nm,"MIDGAME%c.LZC","123456789ABCD"[f]); else snprintf(nm,sizeof nm,"MDMAP.LZC");
        buf[f]=slurp(dir,nm,&fl);
        if(!buf[f] || !u6lzc_open(&lc[f],buf[f],(int32_t)fl,marker)){ printf("%s: missing\n",nm); free(buf[f]); buf[f]=NULL; continue; }
        nit[f]=u6lzc_count(&lc[f]); if(nit[f]>16) nit[f]=16; }
    fwrite("CMID",1,4,out); fputc(NF,out);
    for(int f=0;f<NF;f++){ fputc(nit[f],out); hdr[f]=ftell(out); for(int k=0;k<nit[f]*9;k++) fputc(0,out); }   /* filled in below */
    for(int f=0;f<NF;f++) for(int it=0;it<nit[f];it++){
        int32_t sz=u6lzc_read(&lc[f],it,item,65536), n=0; int k=0, w=0, h=0;
        int pic=f==13 || (it>0 && it%5==4), two=f<13 && it>0 && it%5==0;
        cv_tick();
        if(sz>0 && pic){ if(u6shape_decode(item,sz,0,&w,&h,px,160*144)){ k=2; n=(int32_t)w*h; fwrite(px,1,(size_t)n,out); } else w=h=0; }
        else if(sz>0 && two){ int w0=0,h0=0,w1=0,h1=0;
            if(u6shape_count(item,sz)>=2 && u6shape_decode(item,sz,0,&w0,&h0,px+4,160*144)
               && u6shape_decode(item,sz,1,&w1,&h1,px+8+w0*h0,160*144)){
                px[0]=(uint8_t)(w0>>8); px[1]=(uint8_t)w0; px[2]=(uint8_t)(h0>>8); px[3]=(uint8_t)h0;
                uint8_t *q=px+4+w0*h0; q[0]=(uint8_t)(w1>>8); q[1]=(uint8_t)w1; q[2]=(uint8_t)(h1>>8); q[3]=(uint8_t)h1;
                n=8+w0*h0+w1*h1; k=3; fwrite(px,1,(size_t)n,out); } }
        else if(sz>0){ while(n<sz && item[n]) n++; fwrite(item,1,(size_t)n,out); fputc(0,out); n++; k=1; }
        uint8_t *e=ent[f][it]; e[0]=(uint8_t)k; e[1]=(uint8_t)(w>>8); e[2]=(uint8_t)w; e[3]=(uint8_t)(h>>8); e[4]=(uint8_t)h;
        e[5]=(uint8_t)(n>>24); e[6]=(uint8_t)(n>>16); e[7]=(uint8_t)(n>>8); e[8]=(uint8_t)n; tot+=n; }
    long end=ftell(out);
    for(int f=0;f<NF;f++){ fseek(out,hdr[f],SEEK_SET); fwrite(ent[f],9,(size_t)nit[f],out); free(buf[f]); }
    fseek(out,end,SEEK_SET);
    long L=end-start; be32(out,(unsigned long)L); fwrite("CMDE",1,4,out);
    printf("  +CMID: MIDGAME1-D.LZC + MDMAP.LZC -> %ld B\n",tot);
    free(px); free(item); return L;
}

/* Decode the SE/MD portrait library (`FACES.LZC` / `MDFACES.LZC`) and stream a
 * "CFAC" section to `out`: [4 "CFAC"][u16 nface][u16 w][u16 h][nface x w*h indices].
 * Each .LZC item IS a U6 shape file (docs/formats/shapes.md) — byte0 = size, an
 * offset table, then one shape with an rightX/leftX/upperY/lowerY header + RLE
 * pixel blocks; SE faces are 79x85. We ship every present face that matches the
 * first face's dimensions (SEPAL indices, index 0 = background). Returns nface. */
static int convert_faces(const char *dir, const char *name, uint8_t marker, FILE *out)
{
    long fl; uint8_t *b = slurp(dir, name, &fl);
    u6lzc_t lc;
    if (!u6lzc_open(&lc, b, (int32_t)fl, marker)){ printf("%s: not an .LZC\n", name); free(b); return 0; }
    int ni = u6lzc_count(&lc);
    uint8_t *px = scratch(256 * 256, 0);
    #define px_cap (256 * 256)
    int FW = 0, FH = 0, nvalid = 0;
    for (int it = 0; it < ni; it++){                     /* pass 1: max dims (faces vary 79x85/79x86) */
        int32_t sz; uint8_t flg; const uint8_t *p = u6lzc_entry(&lc, it, &sz, &flg);
        if (!p) continue;
        int w, h; if (!u6shape_decode(p, sz, 0, &w, &h, px, px_cap)) continue;
        if (w > FW) FW = w; if (h > FH) FH = h; nvalid++;
    }
    if (nvalid == 0 || FW <= 0){ printf("%s: no decodable faces\n", name); free(px); free(b); return 0; }
    /* SLOT-INDEXED bank: emit ALL ni slots at a uniform FWxFH cell so bank[i] is
     * FACES.LZC slot i (the SE actor->portrait map is face(actor N) = slot N-1;
     * see docs/formats/portraits.md). Absent/undecodable slots -> blank (index 0
     * = transparent); shorter faces are top-left padded to FH. */
    fwrite("CFAC", 1, 4, out); be16(out, (unsigned)ni); be16(out, (unsigned)FW); be16(out, (unsigned)FH);
    uint8_t *cell = scratch((size_t)FW * FH, 0);
    for (int it = 0; it < ni; it++){                     /* pass 2: one cell per slot */
        memset(cell, 0, (size_t)FW * FH);
        int32_t sz; uint8_t flg; const uint8_t *p = u6lzc_entry(&lc, it, &sz, &flg);
        int w = 0, h = 0;
        if (p && u6shape_decode(p, sz, 0, &w, &h, px, px_cap) && w <= FW && h <= FH){
            if (marker != U6LZC_COMP_SE && marker != U6LZC_COMP_MD) for (int i = 0; i < w * h; i++) if (px[i] == U6SHAPE_TRANSPARENT) px[i] = 0;   /* opaque cell; SE and MD keep 255 so the backdrop shows (rules/se_screen.md §5, md_screen.md §5) */
            for (int y = 0; y < h; y++) memcpy(cell + (size_t)y * FW, px + (size_t)y * w, (size_t)w); }
        fwrite(cell, 1, (size_t)FW * FH, out);
    }
    printf("  +CFAC: %s -> %d slots %dx%d (%d present, %d B)\n",
           name, ni, FW, FH, nvalid, ni * FW * FH);
    #undef px_cap
    free(cell); free(px); free(b);
    return ni;
}

/* Decode the SE/MD conversation library (`TALK.LZC`) into a "CTLK" section that
 * maps ACTOR NUMBER -> {name, look-description}. Each present TALK item begins
 * [0xff][u8 actor][name...][0xf1][description...][0x0a][0x2a][0xf2 usecode...],
 * i.e. the item self-describes its actor (byte 1) — no ordering assumption. We
 * ship only the plain leading text (name + "look" description); the usecode
 * script after 0xf2 is a separate milestone (the conversation VM). Section:
 * [4 "CTLK"][u16 nact=256][u16 blob_len][256 x u16 off][blob of "name\0desc\0"].
 * off[a] = 0xffff when actor a has no conversation. See docs/design/multigame.md. */
static int convert_talk(const char *dir, const char *name, uint8_t marker, FILE *out)
{
    long fl; uint8_t *b = slurp(dir, name, &fl);
    u6lzc_t lc;
    if (!u6lzc_open(&lc, b, (int32_t)fl, marker)){ printf("%s: not an .LZC\n", name); free(b); return 0; }
    int ni = u6lzc_count(&lc);
    enum { NDEC = 1 << 17, NBLOB = 1 << 15 };
    uint8_t *dec = scratch(NDEC, 0), *blob = scratch(NBLOB, 0);
    static uint16_t off[256];
    for (int i = 0; i < 256; i++) off[i] = 0xFFFF;
    int blen = 0, nnpc = 0;
    for (int it = 0; it < ni; it++){
        int32_t sz; uint8_t flg; if (!u6lzc_entry(&lc, it, &sz, &flg)) continue;
        int32_t got = u6lzc_read(&lc, it, dec, NDEC);
        if (got < 3 || dec[0] != 0xFF) continue;
        int actor = dec[1];
        if (actor <= 0 || actor >= 256 || off[actor] != 0xFFFF) continue;   /* first wins */
        int j = 2;
        int ns = j; while (j < got && dec[j] >= 32 && dec[j] < 127) j++;     /* name run */
        int nlen = j - ns;
        while (j < got && !(dec[j] >= 32 && dec[j] < 127)) j++;              /* skip 0xf1 sep */
        int ds = j; while (j < got && dec[j] >= 32 && dec[j] < 127) j++;     /* description run */
        int dlen = j - ds;
        if (nlen <= 0) continue;
        if (blen + nlen + dlen + 2 > NBLOB) break;                          /* blob full */
        off[actor] = (uint16_t)blen;
        memcpy(blob + blen, dec + ns, (size_t)nlen); blen += nlen; blob[blen++] = 0;
        memcpy(blob + blen, dec + ds, (size_t)dlen); blen += dlen; blob[blen++] = 0;
        nnpc++;
    }
    free(dec); free(b);
    if (nnpc == 0){ printf("%s: no conversations decoded\n", name); free(blob); return 0; }
    fwrite("CTLK", 1, 4, out); be16(out, 256); be16(out, (unsigned)blen);
    for (int i = 0; i < 256; i++) be16(out, off[i]);
    fwrite(blob, 1, (size_t)blen, out);
    printf("  +CTLK: %s -> %d NPC names/descriptions (blob %d B)\n", name, nnpc, blen);
    free(blob);
    return nnpc;
}

/* The SE/MD conversation scripts themselves, repackaged without change for the conversation VM
 * (converse.md §6b): [4 "CTSC"][u16 nact=256][u32 blob_len][256 x u32 off][blob], big-endian;
 * off[a]=0xFFFFFFFF when actor a has none; at off[a]: [u8 kind][u32 len][len bytes], kind 1 = the
 * item's own LZW container, 0 = stored bytes. The actor is the item's byte 1, read by decompressing. */
static int convert_talk_scripts(const char *dir, const char *name, uint8_t marker, FILE *out)
{
    long fl; uint8_t *b = slurp(dir, name, &fl);
    u6lzc_t lc;
    if (!u6lzc_open(&lc, b, (int32_t)fl, marker)){ free(b); return 0; }
    int ni = u6lzc_count(&lc);
    enum { NDEC = 1 << 17 };
    uint8_t *dec = scratch(NDEC, 0);
    static long off[256]; static int item[256];
    for (int i = 0; i < 256; i++){ off[i] = -1; item[i] = -1; }
    long blen = 0; int n = 0;
    for (int it = 0; it < ni; it++){
        int32_t sz; uint8_t flg; if (!u6lzc_entry(&lc, it, &sz, &flg)) continue;
        int32_t got = u6lzc_read(&lc, it, dec, NDEC);
        if (got < 3 || dec[0] != 0xFF) continue;
        int actor = dec[1];
        if (actor <= 0 || actor >= 256 || item[actor] >= 0) continue;            /* first wins */
        item[actor] = it; off[actor] = blen; blen += 5 + sz; n++;
    }
    free(dec);
    if (!n){ free(b); return 0; }
    fwrite("CTSC", 1, 4, out); be16(out, 256); be32(out, (unsigned long)blen);
    for (int i = 0; i < 256; i++) be32(out, off[i] < 0 ? 0xFFFFFFFFul : (unsigned long)off[i]);
    for (int i = 0; i < 256; i++){
        if (item[i] < 0) continue;
        int32_t sz; uint8_t flg; const uint8_t *e = u6lzc_entry(&lc, item[i], &sz, &flg);
        fputc(u6lzc_is_compressed(&lc, item[i]) ? 1 : 0, out); be32(out, (unsigned long)sz);
        fwrite(e, 1, (size_t)sz, out);
    }
    printf("  +CTSC: %s -> %d conversation scripts (%ld B)\n", name, n, blen);
    free(b);
    return n;
}

int main(int argc, char **argv)
{
    /* M9: $MKWORLD_GAME picks the game (u6|savage|martian; unset = u6). Every game gets the same
     * full pack from its own files; what a game lacks is written empty (docs/design/se_md_checklist.md
     * item 1). SE/MD wrap their compressible files in a one-item .LZC (lzc.md). */
    const char *gid = getenv("MKWORLD_GAME");
    const GameProfile *gp = profile_for(gid ? gid : "u6");
    if (!gp){ printf("unknown MKWORLD_GAME '%s' (u6|savage|martian)\n", gid); return 2; }
    const int u6 = (strcmp(gp->id, "u6") == 0);
    const uint8_t marker = !strcmp(gp->id, "savage") ? U6LZC_COMP_SE
                         : !strcmp(gp->id, "martian") ? U6LZC_COMP_MD : U6LZC_COMP_SNIFF;
    const long tail = u6 ? 0 : 0x100;     /* the objlist's player fields (clock...) sit 0x100 later in SE/MD */

    const char *dir = argc > 1 ? argv[1] : "refdata/dos/u6";
    const char *out = argc > 2 ? argv[2] : "build/u6.world";
    int startx = argc > 3 ? atoi(argv[3]) : 336;
    int starty = argc > 4 ? atoi(argv[4]) : 336;
    /* optional ScummVM-save mode: argv[5]=objblk stream, argv[6]=objlist (both
     * extracted by tools/nuviesave from a save). LITTLE-endian (DOS lineage); the
     * world is then built from that exact save state. (docs/formats/nuvie_save.md) */
    const char *svm_objblk  = argc > 5 ? argv[5] : NULL;
    const char *svm_objlist = argc > 6 ? argv[6] : NULL;
    const char *svm_inv     = argc > 7 ? argv[7] : NULL;   /* actor-inventory chunk (readied gear, CB3b) */
    int svm = (svm_objblk && svm_objlist) ? 1 : 0;
    /* The front-end/intro art ALWAYS goes to a separate, sectioned U6FE.PAK (dataformats/fepack.h;
     * docs/design/memory_streaming.md): the engine loads it whole on big-RAM machines or streams it
     * a group of sections at a time on 4 MB ones. (MKWORLD_SLIM used to select this; it is now the
     * only mode — one U6.PAK + U6FE.PAK pair serves ST/TT/Falcon.) */
    int slim = 1; (void)getenv("MKWORLD_SLIM");
    char fe_path[1024];                          /* the front-end pack, a sibling of the core pack */
    { const char *s=strrchr(out,'/'); int d=s?(int)(s-out)+1:0;
      snprintf(fe_path,sizeof fe_path,"%.*sU6FE.PAK",d,out); }

    long mn,cn,pn,tn,on,bn,in,zn,fn;
    cv_step("Map and objects");
    uint8_t *mapb=slurp(dir,"MAP",&mn), *chk=slurp(dir,"CHUNKS",&cn);
    uint8_t *palb=slurp(dir,gp->palette,&pn);
    uint8_t *bt=slurp(dir,"BASETILE",&bn), *lz=NULL;
    uint8_t *font;                                 /* 2048 bytes: U6.CH, or SE/MD's WOU font made 8x8 */
    if (u6) font=slurp(dir,"U6.CH",&fn);
    else { font=malloc(2048); fn=2048;
        int sysfont=0;
        if (font && (marker==U6LZC_COMP_SE || marker==U6LZC_COMP_MD)){   /* SE's and MD's game text: SYSTEM.LZC item 3, 128 glyphs 8x8 as DOS draws it (rules/se_screen.md §1; fonts.md) */
            long sn; uint8_t *sb=slurp(dir,"SYSTEM.LZC",&sn); u6lzc_t sl;
            if (sb && u6lzc_open(&sl,sb,(int32_t)sn,marker) && u6lzc_count(&sl)>3){
                memset(font,0,2048); if (u6lzc_read(&sl,3,font,2048)==1024) sysfont=1; }
            free(sb); }
        if (!font || (!sysfont && (!gp->font || !convert_wou_font(dir,gp->font,marker,font)))){ printf("font conversion failed\n"); return 2; } }
    long adn; uint8_t *adat=slurp(dir,"ANIMDATA",&adn);   /* tile-animation table */
    if (fn != 2048) { printf("U6.CH is %ld bytes, expected 2048\n", fn); return 2; }

    u6pal_t pal; u6pal_parse(&pal, palb, (int32_t)pn);


    static uint8_t passable[256];   /* filled from TILEFLAG below (after it loads) */

    /* objects: decode on-map, keep surface (z==0), pre-resolve tile. Default =
     * DOS LZOBJBLK (decompress). ScummVM-save mode = the extracted surface
     * super-chunk stream (already an OBJBLK stream, uncompressed). */
    uint8_t *od; int32_t uz;
    if (svm){ long sz; od = slurp_path(svm_objblk, NULL, &sz); uz=(int32_t)sz;
        if(!od){ printf("cannot read svm objblk %s\n",svm_objblk); return 2; } }
    else if (u6){ lz=slurp(dir,"LZOBJBLK",&zn);
        uz = u6lzw_unpacked_size(lz, (int32_t)zn); od = malloc(uz); u6lzw_decompress(lz, (int32_t)zn, od, uz); free(lz); }
    else { long l; od = load_core_asset(dir, "LZOBJBLK", marker, &l); uz=(int32_t)l;
        if (!od){ printf("LZOBJBLK decode failed\n"); return 2; } }
    u6_object_t *objs = malloc(sizeof(u6_object_t)*MAXOBJ);
    int32_t nobj = u6obj_decode_world(od, uz, objs, MAXOBJ);   /* on-map + in-container chains */
    free(od);
    /* REPACK to the shipped world set: on-map surface (z==0) roots + the contained chains
     * rooted in them, remapping each parent link to the packed index (parents always precede
     * children in decode order, so one forward pass suffices). objblk.md §2 Containment. */
    int nsurf = 0, ncontained = 0;
    { int32_t *shipidx = malloc(sizeof(int32_t)*MAXOBJ);
      if (!shipidx){ printf("out of memory (objects)\n"); return 2; }
      for (int32_t i=0;i<nobj;i++){
          int keep; uint16_t newpar=U6OBJ_PARENT_NONE;
          if (objs[i].parent==U6OBJ_PARENT_NONE) keep = (objs[i].z==0);
          else { int32_t r=shipidx[objs[i].parent]; keep=(r>=0); if(keep){ newpar=(uint16_t)r; ncontained++; } }
          shipidx[i] = keep ? nsurf : -1;
          if (keep){ objs[nsurf]=objs[i]; objs[nsurf].parent=newpar;
              if (newpar!=U6OBJ_PARENT_NONE){       /* contained: raw x/y/z bits are link garbage — */
                  objs[nsurf].x=0; objs[nsurf].y=0; objs[nsurf].z=0xF; }  /* neutralize (off-surface) */
              nsurf++; }
      }
      free(shipidx);
      nobj = nsurf;
      u6_object_t *fit = realloc(objs, sizeof(u6_object_t)*(size_t)(nobj ? nobj : 1));   /* give back the rest */
      if (fit) objs = fit; }

    /* object look-names (LOOK.LZD, whole-file LZW; tile-indexed run-fill table)
     * + a precomputed gettable[obj_n] from TILEFLAG (see docs/formats/look.md,
     * tileflag.md). gettable = weight in (0,255) AND base tile not a toptile. */
    long lkn, tfn;
    int32_t look_len; uint8_t *lookd;
    if (u6){ uint8_t *lkc = slurp(dir,"LOOK.LZD",&lkn);
        look_len = u6lzw_unpacked_size(lkc,(int32_t)lkn);
        lookd = malloc((size_t)(look_len>0?look_len:1));
        if (look_len<=0 || u6lzw_decompress(lkc,(int32_t)lkn,lookd,look_len)!=look_len){
            printf("LOOK.LZD decode failed (got %d)\n", look_len); return 2; }
        free(lkc); }
    else { lookd = load_core_asset(dir, "LOOK.LZC", marker, &lkn); look_len = (int32_t)lkn;   /* the same table (look.md) */
        if (!lookd || look_len<=0){ printf("LOOK.LZC decode failed\n"); return 2; } }
    uint8_t *tflag = slurp(dir,"TILEFLAG",&tfn);
    if (tfn < 0x1C00){ printf("TILEFLAG too small (%ld, need 7168)\n",tfn); return 2; }
    compute_passable_tflag(tflag, passable);   /* real terrain passability (Impassable|Wall) */
    static uint8_t gettable[1024]; int ngettable=0;
    for (int o=0;o<1024;o++){
        uint8_t w = tflag[0x1000+o];                 /* weights block, by obj_n   */
        uint16_t base = u6_basetile(bt,(uint16_t)o);
        int toptile = (base<NTILES) && (tflag[0x800+base]&0x10); /* flags2 bit4   */
        gettable[o] = (w!=0 && w!=255 && !toptile) ? 1 : 0;
        ngettable += gettable[o];
    }
    /* STACKABLE object types (objblk.md §2): the LOOK string of the object's base tile
     * carries a plural form (a '\' splits singular\plural) => quantity is 16-bit
     * qty16=(quality<<8)|qty. Build per-tile plural flags from the run-fill table,
     * then map by base tile. */
    static uint8_t tile_plural[NTILES]; static uint8_t stackable[1024]; int nstack=0;
    { int prev=-1; long pos=0;
      while (pos+2<=look_len){
          int ix = lookd[pos] | (lookd[pos+1]<<8); pos+=2; if (ix>=NTILES) break;
          const char *s=(const char*)&lookd[pos]; int sl=(int)strlen(s); pos+=sl+1;
          int pl = (strchr(s,'\\')!=NULL);
          for (int t=prev+1;t<=ix && t<NTILES;t++) tile_plural[t]=(uint8_t)pl;
          prev=ix; }
      for (int o=0;o<1024;o++){ uint16_t base=u6_basetile(bt,(uint16_t)o);
          stackable[o] = (base<NTILES) ? tile_plural[base] : 0; }
      if (gp->stack){ memset(stackable,0,sizeof stackable); for (const uint16_t *k=gp->stack; *k; k++) stackable[*k]=1; }
      for (int o=0;o<1024;o++) nstack+=stackable[o]; }

    /* Object frame-animation table (objanim[obj_n] = frame count, 0 = static).
     * CAUTION: in U6 an object's frame_n usually encodes STATE or ORIENTATION, NOT an
     * animation sequence — a fireplace's 4 frames face 4 walls, a campfire/torch has
     * lit/unlit frames, etc. So we CANNOT just cycle every fire-named object's frames
     * (that made fireplaces "rotate"). Only objects U6 actually animates belong here,
     * and only over their animation frames. This set is GAME LOGIC (no data flag),
     * confirmed by OBSERVING ScummVM cycle the tile. Currently just the magical
     * brazier (obj_n 206: 4 colour frames, gray/orange/blue/purple — the throne-room
     * braziers visibly cycle in ScummVM). Extend per-object only after verifying the
     * frames are an animation, not state/orientation. (docs/rules/object_anim.md) */
    static const struct { int obj_n, nframes; } ANIM_OBJ[] = {
        { 0, 0 },     /* (none) — frame_n is state/orientation, not animation. Fire/brazier
                       * glow is handled by COLOUR CYCLING (CLUT), not frame swaps. */
    };
    static uint8_t objanim[1024]; int nobjanim=0;
    for (unsigned i=0;i<sizeof ANIM_OBJ/sizeof*ANIM_OBJ;i++){
        int o=ANIM_OBJ[i].obj_n, nf=ANIM_OBJ[i].nframes;
        if(o>0 && o<1024 && nf>=2 && nf<=8){ objanim[o]=(uint8_t)nf; nobjanim++; }
    }

    /* mouse cursor: U6MCGA.PTR (whole-file LZW) -> 4-byte library; item 0 = the
     * arrow pointer (a shape frame). Decode to a flat bitmap + hot spot here so
     * the runtime just blits it. See docs/formats/cursor.md. */
    long curn; uint8_t *curc=NULL, *curd; int32_t cursz; int curok;
    if (u6){ curc = slurp(dir,gp->cursor,&curn);
        cursz = u6lzw_unpacked_size(curc,(int32_t)curn);
        curd = malloc((size_t)(cursz>0?cursz:1));
        curok = cursz>=12 && u6lzw_decompress(curc,(int32_t)curn,curd,cursz)==cursz; }
    else { curd = load_core_asset(dir, gp->cursor, marker, &curn); cursz=(int32_t)curn;   /* one stored item: the same library */
        curok = curd && cursz>=12; }
    int cw=0,ch=0,chx=0,chy=0; uint8_t *cpix=NULL;
    /* decompressed PTR = [u32 filesize][u32 offsets...][shapes]; offsets are
     * absolute from file start. num = (offset[0]-4)/4. Item 0 = the arrow. */
    if (curok){
        #define LE32(p) ((uint32_t)(p)[0]|((uint32_t)(p)[1]<<8)|((uint32_t)(p)[2]<<16)|((uint32_t)(p)[3]<<24))
        uint32_t off0=LE32(curd+4);
        if (off0>=8 && (int32_t)off0<cursz){
            int num=(int)((off0-4)/4);
            uint32_t i0=LE32(curd+4), i1=(num>1)?LE32(curd+8):(uint32_t)cursz;
            if ((int32_t)i1>(int32_t)i0 && (int32_t)i1<=cursz)
                cpix=decode_shape(curd+i0,(int32_t)(i1-i0),&cw,&ch,&chx,&chy);
        }
        #undef LE32
    }
    free(curc); free(curd);
    if (!cpix||cw<=0||ch<=0||cw>64||ch>64){ printf("%s cursor decode failed\n", gp->cursor); return 2; }

    /* authentic background: PAPER.BMP (whole-file LZW U6Bmp -> 320x200 indices). SE/MD draw their
     * screens differently (SCREEN.LZC / MDSCREEN.LZC, checklist item 8): black until then */
    uint8_t *paperd;
    if (u6){ long ppn; uint8_t *paperc = slurp(dir,"PAPER.BMP",&ppn);
        int32_t pun = u6lzw_unpacked_size(paperc,(int32_t)ppn);
        paperd = malloc((size_t)pun);
        u6lzw_decompress(paperc,(int32_t)ppn,paperd,pun); free(paperc);
        int pw=paperd[0]|(paperd[1]<<8), ph=paperd[2]|(paperd[3]<<8);
        if (pw!=320||ph!=200){ printf("PAPER.BMP %dx%d unexpected\n",pw,ph); return 2; } }
    else { paperd = calloc(4+64000,1); if(!paperd){ printf("out of memory (paper)\n"); return 2; }
        if (!strcmp(gp->id,"savage")){                 /* SE's game frame: SCREEN.LZC, one 320x200 shape (rules/se_screen.md §1) */
            long scn; uint8_t *scd = load_core_asset(dir,"SCREEN.LZC",marker,&scn); int sw=0, sh=0;
            if (!scd || !u6shape_decode(scd,(int32_t)scn,0,&sw,&sh,paperd+4,64000) || sw!=320 || sh!=200){
                printf("SCREEN.LZC: not a 320x200 shape (%dx%d)\n",sw,sh); return 2; }
            free(scd);
            for (int i=0;i<182*320;i++){ int c=paperd[4+i]; if(c!=255) g_frame_hist[c]+=4; } }
        else if (!strcmp(gp->id,"martian")){           /* MD's game frame: MDSCREEN.LZC item 0, its 255s see-through to black (rules/md_screen.md §1) */
            long scn; uint8_t *scd = load_core_asset(dir,"MDSCREEN.LZC",marker,&scn); int sw=0, sh=0;
            if (!scd || !u6shape_decode(scd,(int32_t)scn,0,&sw,&sh,paperd+4,64000) || sw!=320 || sh!=200){
                printf("MDSCREEN.LZC: not a 320x200 shape (%dx%d)\n",sw,sh); return 2; }
            free(scd);
            for (int i=0;i<64000;i++) if(paperd[4+i]==255) paperd[4+i]=0;
            for (int i=0;i<182*320;i++) g_frame_hist[paperd[4+i]]+=4; } }
    uint8_t *paper = paperd+4;                      /* 64000 pixels */


    /* NPC actors: appearance from OBJLIST (savegame), schedules from SCHEDULE.
     * We pre-resolve each actor's tile (basetile(obj_n)+frame) and ship that +
     * the raw SCHEDULE so the engine places NPCs by game time on-target. */
    #define NACT 256
    long oln; uint8_t *objl;
    if (svm){ long sz; objl=slurp_path(svm_objlist,NULL,&sz); oln=sz; }
    else { char olp[1100]; snprintf(olp,sizeof olp,"%s/SAVEGAME/OBJLIST",dir);
        objl=slurp_path(olp, "refdata/st/u6/SAVEGAME/OBJLIST", &oln); }
    long scn; uint8_t *schd = slurp(dir,"SCHEDULE",&scn);
    static uint16_t actile[NACT], actx[NACT], acty[NACT]; static uint8_t actz[NACT];
    /* per-actor stats (1 byte each => endianness-agnostic; same on ST & DOS):
     * HP @0xE00, strength @0x900, dex @0xA00, int @0xB00; in-party flag @0x800
     * (bit 0x80). See docs/formats/objlist.md. */
    static uint8_t achp[NACT], astr[NACT], adex[NACT], aint[NACT];
    static uint8_t amana[NACT];   /* current magic points @objlist 0x13f1 (Nuvie ActorManager); 0xFF = unknown */
    static uint8_t ahostile[NACT];   /* 1 = monster type hostile to the party by alignment (CB4) */
    static uint8_t acoward[NACT];    /* 1 = coward: worktype COMBAT_RETREAT, flees until struck (CB4 follow-on) */
    static uint16_t aexp[NACT];      /* experience (objlist 0xc00) for exp-based leveling (combat.md §3) */
    static uint8_t atrainer[NACT];   /* 1 = level-advancing trainer (Lord British, obj_n 409) */
    static uint8_t party[NACT]; int nparty=0;
    int nact_ok=0;
    for (int i=0;i<NACT;i++){
        uint16_t t=0xFFFF; actx[i]=0; acty[i]=0; actz[i]=0xFF;   /* 0xFF = no live position */
        achp[i]=astr[i]=adex[i]=aint[i]=0; amana[i]=0xFF; ahostile[i]=0; acoward[i]=0; aexp[i]=0; atrainer[i]=0;
        if (objl && oln>=0xF00){   /* stat arrays present (1 byte each, both byte orders) */
            achp[i]=objl[0xE00+i]; astr[i]=objl[0x900+i];
            adex[i]=objl[0xA00+i]; aint[i]=objl[0xB00+i];
            if (u6 && oln>0x13f1+i) amana[i]=objl[0x13f1+i];    /* current mana @0x13f1 (Nuvie ActorManager) */
            /* experience @objlist+0xc00 (2 bytes): LE on DOS/ScummVM, BE on ST. (combat.md §3) */
            { const uint8_t *e=objl+0xc00+i*2;
              aexp[i]=(uint16_t)(svm ? (e[0]|(e[1]<<8)) : (e[1]|(e[0]<<8))); }
            /* worktype @objlist+0x11f1 (Nuvie actor_manager). 0x07 = COMBAT_RETREAT -> coward. */
            if (u6 && oln>0x11f1+i) acoward[i]=(uint8_t)(objl[0x11f1+i]==0x07);
            if (svm && i>0 && (objl[0x800+i]&0x80) && nparty<NACT) party[nparty++]=(uint8_t)i;
        }
        if (objl && oln>=0x600){
            const uint8_t *q=objl+0x400+i*2;                     /* appearance word */
            uint16_t obj_n, fr;
            if (svm){ obj_n=(uint16_t)(q[0]|((q[1]&3)<<8)); fr=(uint8_t)((q[1]&0xfc)>>2); }   /* DOS LE */
            else    { obj_n=(uint16_t)(q[1]|((q[0]&3)<<8)); fr=(uint8_t)((q[0]&0xfc)>>2); }   /* ST  BE */
            if (obj_n){ int tt=u6_basetile(bt,obj_n)+fr; if (tt>=0 && tt<NTILES){ t=(uint16_t)tt; nact_ok++; }
                /* hostility = the AUTHENTIC U6 per-actor ALIGNMENT (objlist.md): status byte
                 * (0x800) bit 0x20 set ⇒ EVIL(0x20)/CHAOTIC(0x60) ⇒ enemy. Party=GOOD(0x40),
                 * townsfolk/citizen-gargoyles=NEUTRAL(0x00) are not hostile — so the gargoyle
                 * "peace" is handled per-actor (post-treaty gargoyles are NEUTRAL in the save).
                 * (Supersedes the old obj_n+worktype heuristic and the separate peace flag.) */
                ahostile[i]=(uint8_t)( oln>0x800+i && (objl[0x800+i]&0x20) );
                atrainer[i]=(uint8_t)(u6 && obj_n==409); }       /* Lord British: level-advancing trainer */
            if (svm){   /* live actor position (LE 3-byte packing) -> place NPCs exactly */
                const uint8_t *p=objl+0x100+i*3;
                actx[i]=(uint16_t)(p[0]|((p[1]&3)<<8));
                acty[i]=(uint16_t)(((p[1]&0xfc)>>2)|((p[2]&0xf)<<6));
                actz[i]=(uint8_t)((p[2]&0xf0)>>4);
            }
        }
        actile[i]=t;
    }
    if (!objl) printf("warning: OBJLIST not found (NPCs will be absent)\n");
    if (!schd) printf("warning: SCHEDULE not found (NPCs will be absent)\n");
    if (svm && startx==0 && starty==0){ startx=actx[1]; starty=acty[1];   /* start where the Avatar (actor 1) stands */
        printf("ScummVM-save mode: start at avatar (%d,%d)\n", startx, starty); }
    else if (svm) printf("ScummVM-save mode: start overridden to (%d,%d) (avatar at %d,%d)\n", startx, starty, actx[1], acty[1]);

    /* game-time of day: from the OBJLIST clock (U6 stores it at objlist+0x1bf3 = minute,
     * +0x1bf4 = hour) — the pristine new-game OBJLIST says 08:00, a save its own time.
     * Starting at the real time keeps NPCs at their schedule-correct spots (e.g. Lord
     * British ON his throne at 08:00 for the canonical (307,352) start, instead of
     * walking to his noon dining spot). Noon only if there is no OBJLIST at all;
     * $START_MIN below overrides either. */
    int start_min = 12*60;
    if (objl && oln > tail+0x1bf5){
        int mm=objl[tail+0x1bf3], hh=objl[tail+0x1bf4];
        if (mm<60 && hh<24){ start_min = hh*60 + mm;
            printf("save clock: %02d:%02d (start_min=%d)\n", hh, mm, start_min); }
    }

    /* test hook: $START_MIN (minutes 0..1439) overrides the game time-of-day, for
     * validating night lighting without a night save. (docs/rules/lighting.md Stage D) */
    { const char *sm = getenv("START_MIN");
      if (sm){ int vv = atoi(sm); if (vv>=0 && vv<24*60){ start_min = vv;
          printf("START_MIN override: %02d:%02d\n", vv/60, vv%60); } } }

    /* indoor bitmap (U6WI): per-tile "under a roof" via building-enclosure flood.
     * Gates daylight to outdoors so castle interiors are dark away from torches. */
    long indoor_rle_len = 0; uint8_t *indoor_rle = NULL;   /* built once the tileset is freed, below */

    FILE *f = fopen(out, "wb"); if (!f) { printf("cannot write %s\n", out); return 2; }
    fwrite(gp->magic, 1, 4, f);   /* U6WT (SEWT/MDWT): 14B object records {x,y,tile,obj_n,qty16,quality,parent} (quality = key id on locks/keys); U6WS 12B; U6WR gold; U6WP trainer; U6WO exp */
    be32(f,(unsigned long)mn); be32(f,(unsigned long)cn);
    be32(f, NTILES); be32(f,(unsigned long)nsurf);
    be16(f,(unsigned)startx); be16(f,(unsigned)starty);
    be16(f,(unsigned)start_min);
    fwrite(mapb,1,(size_t)mn,f); fwrite(chk,1,(size_t)cn,f);
    cv_step("Tiles");
    /* combined tileset blob + per-tile index (loaded here, at its first use, and freed after
     * U6WX band 1 below: it is the converter's biggest block) */
    uint8_t *mtc, *ti=slurp(dir,"TILEINDX.VGA",&in); int32_t musz;
    if (u6){ mtc=slurp(dir,"MAPTILES.VGA",&tn); musz = u6lzw_unpacked_size(mtc, (int32_t)tn); }
    else { mtc=load_core_asset(dir,"MAPTILES.VGA",marker,&tn); musz=(int32_t)tn;
        if (!mtc){ printf("MAPTILES.VGA decode failed\n"); return 2; } }
    on=fsize_in(dir,"OBJTILES.VGA"); if(on<0){ printf("cannot read %s/OBJTILES.VGA\n",dir); exit(2); }
    int32_t comb_len = musz + (int32_t)on;
    uint8_t *comb = scratch((size_t)comb_len, 0);
    if (u6) u6lzw_decompress(mtc, (int32_t)tn, comb, musz); else memcpy(comb, mtc, (size_t)musz);
    free(mtc);
    slurp_into(dir, "OBJTILES.VGA", comb + musz, on);
    u6tileset_t ts; u6tile_init(&ts, comb, comb_len, ti, (int32_t)in);

    /* MASKTYPE.VGA (LZW): per-tile encoding so transparent / pixel-block tiles
     * (e.g. the map-window border tiles 432-439) decode correctly, not as raw
     * 256-byte garbage. */
    long mskn; int32_t msksz; uint8_t *msk;
    if (u6){ uint8_t *mskc = slurp(dir,"MASKTYPE.VGA",&mskn);
        msksz = u6lzw_unpacked_size(mskc,(int32_t)mskn);
        msk = malloc((size_t)(msksz>0?msksz:1));
        if (msksz < NTILES || u6lzw_decompress(mskc,(int32_t)mskn,msk,msksz)!=msksz){
            printf("MASKTYPE.VGA decode failed (got %d, need >=%d)\n",msksz,NTILES); return 2; }
        free(mskc); }
    else { msk = load_core_asset(dir,"MASKTYPE.VGA",marker,&mskn); msksz=(int32_t)mskn;
        if (!msk || msksz < NTILES){ printf("MASKTYPE.VGA decode failed\n"); return 2; } }
    u6tile_set_masktype(&ts, msk);
    memset(g_terr, 0, sizeof g_terr);
    for (int t=0;t<NTILES;t++){ uint8_t tile[256];          /* full combined tileset */
        if (!(t & 63)) cv_tick();
        u6tile_decode(&ts,t,tile);                          /* MASKTYPE-aware decode */
        terrain_count(tile);
        fwrite(tile,1,256,f); }
    /* U6WX band 1 (the command bar's 16) is the tileset's last use: work it out now, so the
     * 400 KB tileset is freed before the front-end art (written below U6WW) */
    static uint8_t cb_pal[48], cb_pal4[48], cb_lut[256];
    build_command_band(&ts, paperd+4, palb, cb_pal, cb_pal4, cb_lut, u6);
#ifndef __MINT__
    count_command_band32(&ts, paperd+4, u6);
#endif
    free(comb); free(msk); free(ti); comb=NULL;
    cv_step("Indoor map");
    if (u6) indoor_rle = build_indoor_rle(dir, mapb, mn, chk, cn, tflag, objs, nobj, bt,   /* SE/MD: all outdoors for now */
                                          lookd, look_len, startx, starty, &indoor_rle_len);
    fwrite(palb,1,768,f);
    fwrite(passable,1,256,f);
    for (int32_t i=0;i<nobj;i++){                 /* repacked world objects (surface roots + contained chains) */
        int tile = u6_basetile(bt, objs[i].obj_n) + objs[i].frame;
        int contained = (objs[i].parent != U6OBJ_PARENT_NONE);
        unsigned q16 = objs[i].quantity;          /* stackables: quality is the high byte (objblk.md §2) */
        if (stackable[objs[i].obj_n]) q16 |= (unsigned)objs[i].quality << 8;
        be16(f, contained ? 0 : objs[i].x);       /* {u16 x, y, render tile, obj_n, qty16, quality, parent} */
        be16(f, contained ? 0 : objs[i].y);       /* contained: x/y meaningless until spilled */
        be16(f, (unsigned)tile); be16(f, objs[i].obj_n);
        be16(f, q16);
        be16(f, (unsigned)(objs[i].status & 1) << 8 | (stackable[objs[i].obj_n] ? 0 : objs[i].quality));   /* KEY ID on locks/keys (consumed by qty16 on stackables) */
        be16(f, objs[i].parent); }
    printf("objects: %d shipped (%d contained in containers; %d stackable types)\n",
           (int)nobj, ncontained, nstack);
    free(objs); free(mapb); free(chk); objs=NULL;
    fwrite(font,1,2048,f);                         /* authentic U6.CH font */
    fwrite(paper,1,64000,f);                        /* PAPER.BMP 320x200 background */
    /* sample portraits (PORTRAIT.A items 0..NPORT-1: 4-byte lib of LZW 56x64); SE/MD ship their
     * faces in CFAC at the end of the pack instead */
    long prn; uint8_t *pra;
    int32_t scr_len=0; uint8_t *scr=NULL;
    if (!u6){ be16(f,0); be16(f,0); be16(f,0); }     /* no portraits; no demo NPC script */
    else {
    pra = slurp(dir,"PORTRAIT.A",&prn);
    u6lib_t plib;
    if (!u6lib_open(&plib,pra,(int32_t)prn,4,false)){ printf("PORTRAIT.A open failed\n"); return 2; }
    uint8_t (*portbuf)[56*64] = malloc((size_t)NPORT*56*64);
    if (!portbuf){ printf("out of memory (portraits)\n"); return 2; }
    for (int i=0;i<NPORT;i++){ int32_t sz; const uint8_t *blob=u6lib_entry(&plib,i,&sz);
        if (!blob||u6lzw_unpacked_size(blob,sz)!=56*64){ printf("portrait %d bad\n",i); return 2; }
        u6lzw_decompress(blob,sz,portbuf[i],56*64); }
    free(pra);                         /* read again, with PORTRAIT.B, for the conversation palettes */
    be16(f,NPORT);                                  /* portrait count, then 56x64 each */
    for (int i=0;i<NPORT;i++) fwrite(portbuf[i],1,56*64,f);
    free(portbuf);

    /* demo NPC: ship the FULL decompressed conversation script so the engine's
     * usecode VM runs it on-target. [u16 npc][u16 script_len][script bytes].
     * (Portrait = NPC-1, already in the shipped portrait set.) */
    long ccn; uint8_t *ccb = slurp(dir,"CONVERSE.A",&ccn);
    scr=conv_script(ccb,ccn,DEMO_NPC,&scr_len); free(ccb);
    if (!scr) printf("warning: demo NPC %d script not decompressed\n", DEMO_NPC);
    be16(f,DEMO_NPC); be16(f,(unsigned)(scr?scr_len:0));
    if (scr&&scr_len>0) fwrite(scr,1,(size_t)scr_len,f);
    }

    /* actor block: [u16 nact][nact x u16 appearance-tile]
     *              [nact x {u16 x, u16 y, u8 z}]          (live positions; z=0xFF none)
     *              [nact x {u8 hp, u8 str, u8 dex, u8 int}] (stats; U6WC)
     *              [u8 nparty][nparty x u8 actor-id]       (saved party; 0 if none)
     *              [u16 sched_len][SCHEDULE] */
    be16(f,NACT);
    for (int i=0;i<NACT;i++) be16(f,actile[i]);
    for (int i=0;i<NACT;i++){ be16(f,actx[i]); be16(f,acty[i]); fputc(actz[i],f); }
    for (int i=0;i<NACT;i++){ fputc(achp[i],f); fputc(astr[i],f); fputc(adex[i],f); fputc(aint[i],f); fputc(amana[i],f); }  /* U6WC now 5B/actor: +current mana */
    fputc(nparty,f); for (int i=0;i<nparty;i++) fputc(party[i],f);
    be16(f,(unsigned)((schd&&scn>0)?scn:0));
    if (schd&&scn>0) fwrite(schd,1,(size_t)scn,f);

    /* object verbs: [u32 look_len][LOOK payload][gettable 1024 by obj_n] */
    be32(f,(unsigned long)look_len);
    fwrite(lookd,1,(size_t)look_len,f); free(lookd);
    fwrite(gettable,1,1024,f);

    /* mouse cursor: [u8 w][u8 h][u8 hotx][u8 hoty][w*h pixels] (255=transparent) */
    fputc(cw,f); fputc(ch,f); fputc(chx,f); fputc(chy,f);
    fwrite(cpix,1,(size_t)cw*ch,f);

    cv_step("World tables");
    /* BASETILE (2048 bytes = 1024 obj_n x u16 LE): obj_n -> base tile, so the
     * engine can recover an object's frame (tile - base) for frame-aware use
     * (doors) and future animation. Shipped verbatim (little-endian). */
    fwrite(bt,1,(size_t)(bn<2048?bn:2048),f);
    if(bn<2048){ for(long k=bn;k<2048;k++) fputc(0,f); }
    free(bt);

    /* ANIMDATA tile-animation table (U6WD): [u16 nanim] then nanim x
     * {u16 dest_tile, u16 src_base, u8 mask, u8 shift}. The engine fills the
     * (blank) dest slot with src + ((counter & mask) >> shift) on its anim timer.
     * Source is little-endian: count u16, then tile[32] u16, src[32] u16, mask[32]
     * u8, shift[32] u8. (docs/formats/animdata.md) */
    int nanim=0;
    if (adat && adn>=194){
        nanim=adat[0]|(adat[1]<<8); if(nanim>32) nanim=32;
        const uint8_t *at=adat+2, *as=adat+2+32*2, *af=adat+2+32*4, *asp=adat+2+32*5;
        be16(f,(unsigned)nanim);
        for (int i=0;i<nanim;i++){
            be16(f, at[i*2]|(at[i*2+1]<<8));        /* dest tile  */
            be16(f, as[i*2]|(as[i*2+1]<<8));        /* src base   */
            fputc(af[i],f); fputc(asp[i],f);        /* mask, shift */
        }
    } else { be16(f,0); }

    /* object frame-animation table (U6WE): objanim[1024] = per-obj_n frame count
     * (0 = static). The engine cycles frame_n for fire/flame objects. */
    fwrite(objanim,1,1024,f);

    /* tileflags2[2048] (U6WF): per-TILE render flags (bit4 Foreground/toptile,
     * bits6-7 multi-tile size). The renderer uses these for the foreground pass
     * and double-width/height objects. Shipped verbatim. (docs/formats/tileflag.md) */
    fwrite(tflag+0x800,1,2048,f);

    /* tileflags1[2048] (U6WG): per-TILE movement flags (bit1 Impassable, bit2 Wall).
     * The engine builds an object-blocking map so NPCs/player can't walk through
     * impassable OBJECTS (walls/furniture/closed doors). (docs/formats/tileflag.md) */
    fwrite(tflag+0x000,1,2048,f);

    /* indoor bitmap (U6WI): [u32 rle_len][RLE pairs {u16 count, u8 value}].
     * 1 bit/tile (idx=y*1024+x); decodes to 131072 bytes. See docs/rules/lighting.md. */
    be32(f,(unsigned long)indoor_rle_len);
    if (indoor_rle && indoor_rle_len>0) fwrite(indoor_rle,1,(size_t)indoor_rle_len,f);
    free(indoor_rle);

    /* darkening LUTs (U6WJ): NLEV x 256 bytes for the lighting overlay (lighting.md §3) */
    { static uint8_t darklut[NLEV][256]; build_darklut(palb, darklut);
      fwrite(darklut, 1, NLEV*256, f); }

    /* roof drawing data (U6WK): [u16 n_rtiles][n_rtiles*256 roof tiles (255=transparent)]
     * [u16 nroof][nroof x {u32 pos=y*1024+x, u16 dense roof-tile idx}]. The engine overdraws
     * roofs over roofed cells when the avatar is OUTSIDE. (docs/rules/lighting.md Stage E) */
    { int n_rtiles=0; uint8_t *roof_map=NULL; long roof_map_len=0;
      uint8_t *roof_tiles=u6?build_roof(dir,&n_rtiles,&roof_map,&roof_map_len):NULL;   /* the roofs are U6's (ultima.dat) */
      be16(f,(unsigned)n_rtiles);
      if (roof_tiles && n_rtiles>0) fwrite(roof_tiles,1,(size_t)n_rtiles*256,f);
      be16(f,(unsigned)(roof_map_len/6));
      if (roof_map && roof_map_len>0) fwrite(roof_map,1,(size_t)roof_map_len,f);
      free(roof_tiles); free(roof_map); }

    /* per-actor readied combat gear (U6WL): 256 x {u16 weapon obj_n, u8 armour class}
     * parsed from the save's actor-inventory chunk. (docs/rules/combat.md CB3b) */
    { static uint16_t gw[256]; static uint8_t gac[256];
      build_actor_gear(u6?svm_inv:NULL, gw, gac);    /* U6's weapon and armour numbers (combat.c) */
      for (int i=0;i<256;i++){ be16(f,gw[i]); fputc(gac[i],f); } }

    /* per-actor READIED ITEM LIST (U6WQ, magic-guarded — docs/rules/equipment.md §6): the actual
     * items each actor has equipped in the source save, so the engine can ready/unready live
     * (U6WL above stays as the folded weapon/AC for older engines; the engine re-folds from this).
     * [4 "U6WQ"][u16 n] + n x [u8 actor][u8 count][count x u16 obj_n]. */
    { fwrite("U6WQ",1,4,f);
      long npos=ftell(f); be16(f,0);
      int nact_q=0, nitems_q=0;
      if(svm_inv){ long invn; uint8_t *inv=slurp_path(svm_inv,NULL,&invn);
        if(inv && invn>=2){ int icount=inv[0]|(inv[1]<<8);
          for(int a=0;a<256;a++){ uint16_t items[8]; int ni=0;
            long q=2;
            for(int o=0;o<icount && q+8<=invn;o++,q+=8){ const uint8_t*b=inv+q;
              if((b[0]&0x18)!=0x18) continue;                    /* readied only (objlist.md §3b) */
              int owner=b[1]|((b[2]&0x03)<<8); if(owner!=a) continue;
              int obj_n=b[4]|((b[5]&0x03)<<8);
              if(ni<8) items[ni++]=(uint16_t)obj_n; }
            if(ni){ fputc(a,f); fputc(ni,f); for(int k=0;k<ni;k++) be16(f,items[k]);
                    nact_q++; nitems_q+=ni; } } }
        free(inv); }
      long endq=ftell(f); fseek(f,npos,SEEK_SET); be16(f,(unsigned)nact_q); fseek(f,endq,SEEK_SET);
      printf("readied lists (U6WQ): %d actors, %d items\n", nact_q, nitems_q); }
    /* STACKABLE object types (U6W5, magic-guarded): 1024-bit bitmap by obj_n (bit set = the type
     * stacks, its record count is qty16 = quality<<8 | qty — objblk.md §2). The on-target save
     * writer needs it to emit correct pack records (save_load.md §6). */
    { fwrite("U6W5",1,4,f);
      for(int o=0;o<1024;o+=8){ int b=0; for(int k=0;k<8;k++) if(stackable[o+k]) b|=1<<k; fputc(b,f); } }

    /* object WEIGHTS by obj_n (U6WB, magic-guarded): the TILEFLAG weight block verbatim (tileflag.md,
     * block 0x1000) for M)ove's movable test — weight 0 = fixed scenery (rules/usecode_use.md). */
    { fwrite("U6WB",1,4,f); fwrite(tflag+0x1000,1,1024,f); }
    /* per-tile TILEFLAGS3 (U6W3, magic-guarded): the TILEFLAG block at 0x1400 verbatim (tileflag.md) — bit3 is
     * the Vanish / Replicate flag, bit1 Support, bits 6-7 the article (rules/magic_skills.md §5f). */
    { fwrite("U6W3",1,4,f); fwrite(tflag+0x1400,1,2048,f); }
    free(tflag);

    /* per-actor hostile-by-alignment flag (U6WM): 256 x u8 (combat.md §7 / CB4) */
    { int nh=0; for (int i=0;i<NACT;i++){ fputc(ahostile[i],f); nh+=ahostile[i]; }
      printf("alignment: %d/%d actors EVIL/CHAOTIC (status 0x800 bit 0x20 = enemy)\n", nh, NACT); }
    /* per-actor coward flag (U6WN): 256 x u8 — worktype COMBAT_RETREAT (combat.md §7 / CB4) */
    { int nc=0; for (int i=0;i<NACT;i++){ fputc(acoward[i],f); nc+=acoward[i]; }
      printf("cowards: %d/%d actors (worktype COMBAT_RETREAT)\n", nc, NACT); }
    /* per-actor experience (U6WO): 256 x u16 BE — for exp-based leveling (combat.md §3) */
    for (int i=0;i<NACT;i++) be16(f, aexp[i]);
    printf("exp: avatar=%u party=[%u,%u,%u]\n", aexp[1], aexp[2], aexp[3], aexp[4]);
    /* per-actor trainer flag (U6WP): 256 x u8 — Lord British advances thy level (combat.md §3) */
    { int nt=0; for (int i=0;i<NACT;i++){ fputc(atrainer[i],f); nt+=atrainer[i]; }
      printf("trainers: %d/%d actors (Lord British)\n", nt, NACT); }
    /* party GOLD (U6WR): u16 BE — Σ obj_n-88 coins over party members (objlist.md; combat.md §3) */
    { int gold = (u6&&svm) ? party_gold(svm_inv, objl, oln) : 0;
      be16(f, (uint16_t)(gold>65535?65535:gold));
      printf("gold: party=%d (obj_n 88 coins)\n", gold); }
    /* avatar KARMA (U6WR cont.): u8 — objlist 0x1bf9 (objlist.md §Player fields). The ztats
     * screen shows it; conversation ADDKARMA/SUBKARMA then move it. 0 when no save (demo world). */
    { int karma = (u6 && svm && objl && oln>0x1bf9) ? objl[0x1bf9] : 0;
      fputc((uint8_t)karma, f);
      printf("karma: avatar=%d (objlist 0x1bf9)\n", karma); }
    free(objl); objl=NULL;
    /* avatar SPELLBOOK (U6WR cont.): [u8 present][u8 all][16B known-spell bitset by U6 spell_num].
     * Loaded from the save's spellbook (obj 57 -> spell 58 by quality); present=0 => engine keeps its
     * demo/implemented set. (magic_skills.md §4; Nuvie Magic::spellbook_has_spell.) */
    { uint8_t known[16]; int all=0;
      int has = (u6&&svm) ? scan_spellbook(svm_inv, known, &all) : 0;
      fputc((uint8_t)has, f); fputc((uint8_t)all, f);
      if(!has){ for(int i=0;i<16;i++) fputc(0,f); }
      else { for(int i=0;i<16;i++) fputc(known[i],f); }
      { int nsp=0; for(int i=0;i<16;i++){ uint8_t b=has?known[i]:0; while(b){ nsp+=b&1; b>>=1; } }
        printf("spellbook: present=%d all-spells=%d known=%d (obj 57->58 by quality)\n", has, all, nsp); } }
    /* avatar REAGENTS (U6WR cont.): [u8 present][8 x u8 counts] — obj 65..72 carried by the Avatar.
     * present=0 => engine keeps its seeded starter stock (magic_skills.md §2). */
    { uint8_t rc[8]={0}; int has = (u6&&svm) ? scan_reagents(svm_inv, rc) : 0;
      fputc((uint8_t)has, f); for(int i=0;i<8;i++) fputc(has?rc[i]:0, f);
      printf("reagents: present=%d [%d,%d,%d,%d,%d,%d,%d,%d] (obj 65-72 carried by Avatar)\n",
             has, rc[0],rc[1],rc[2],rc[3],rc[4],rc[5],rc[6],rc[7]); }
    long o_frontend = ftell(f);   /* footprint: front-end/intro art starts here (U6WU..U6WV) */
    /* The slim ST pack OMITS the whole front-end/intro art block (~1.35 MB) to fit a real 4 MB ST —
     * gameplay never uses it — and writes a "NOFE" marker the engine loader skips. */
    /* The front-end/intro art is written to `fe`: for the full pack (TT/Falcon) that's the core pak
     * itself (inline, as before); for the slim ST pack it's a SEPARATE U6FE.PAK the engine STREAMS
     * (loads, runs the menu/intro/chargen, frees) so it never stays resident during gameplay. The
     * core slim pak gets a "NOFE" marker in its place. U6FE = [4 "U6FE"][48 low-colour palette]
     * [256 lut][2048 font][front-end block] — the palette/lut let the ST render the front-end in the
     * game's optimised 16 while its core (U6WW) isn't loaded yet. Computed once, reused for U6WW. */
    static uint8_t g_lc_pal[48], g_lc_pal4[48], g_lc_lut[256];   /* g_lc_pal4 = STE 4-bit game 16 (U6WS) */
    build_lowcolor(palb, g_lc_pal, g_lc_pal4, g_lc_lut);   /* the game 16 + 256->16 LUT (also shipped as U6WW) */
#ifndef __MINT__
    build_lowcolor32(palb); write_ecs32(out, palb); /* the Amiga ECS's 32 colours, in their own file */
#endif
    FILE *fe = f;
    /* U6FE.PAK v2 section directory (fepack.h): [u8 nsec] + nsec x [u8 id][u32 off][u32 len], written
     * as a placeholder here and PATCHED at the end (fe_dir_close) once every section's extent is known.
     * FE_SEC(id) marks the start of section `id`; the previous section ends there. */
    long fe_dir_pos = 0, fe_sec_off[FEPACK_MAX_SEC], fe_sec_len[FEPACK_MAX_SEC]; int fe_nsec = 0, fe_cur = -1;
    for(int i=0;i<FEPACK_MAX_SEC;i++){ fe_sec_off[i]=0; fe_sec_len[i]=0; }
    static const char *const fe_label[FES_N] = { "Main menu", "Intro scenes", "Intro: TV", "Intro: moongate",
        "Portraits", "Intro text", "Gypsy", "Woods", "Storm", "Stones", "Into the gate", "Gargoyles",
        "Vellum", "Font", "Logos", "Scroll", "Ending", "Pointer", "Portrait lines" };
    #define FE_SEC(id) do { long _p=ftell(fe); if(fe_cur>=0) fe_sec_len[fe_cur]=_p-fe_sec_off[fe_cur]; \
                            cv_step(fe_label[(id)]); fe_cur=(id); fe_sec_off[fe_cur]=_p; if(fe_cur+1>fe_nsec) fe_nsec=fe_cur+1; } while(0)
    long fepn=0; char fep[1024]; snprintf(fep,sizeof fep,"%s/FEPAL",dir); uint8_t *fepal=slurp_path(fep,NULL,&fepn);          /* the ST release's: the front end's own colours (st_data.md) */
    if(!fepal||fepn!=768){ free(fepal); fepal=malloc(768); if(fepal) memcpy(fepal,palb,768); }
    if(!u6){ fwrite("NOFE",1,4,f); fe=NULL; }        /* SE/MD front ends: checklist item 9 */
    else if(slim){ fwrite("NOFE",1,4,f);
        fe = fopen(fe_path,"wb");
        if(fe){ fwrite(FEPACK_MAGIC,1,4,fe); fwrite(fepal,1,768,fe); fwrite(g_lc_pal,1,48,fe); fwrite(g_lc_lut,1,256,fe); fwrite(font,1,2048,fe);
                fe_dir_pos=ftell(fe); fputc(FES_N,fe); for(int i=0;i<FES_N*FEPACK_DIR_ENT;i++) fputc(0,fe);   /* placeholder dir */
                printf("front-end/intro art -> %s (sectioned: %d sections + base palette + ST 16 + font)\n", fe_path, (int)FES_N); }
        else  { fe = f; printf("WARN: cannot open %s; front-end inline\n", fe_path); } }
    if(fe){
    FE_SEC(FES_MENU);
    /* FRONT-END art (rules/u6_front_end.md §5): MAINMENU.SHP 0, TITLES.SHP 0 (the logo) and 1 ("The False Prophet"),
     * each [u16 w][u16 h][w*h], then two ST 16s [48 levels][256 lut]: the logo and the line under it (rows 0-79, up
     * all through the menu, the credits and the creation's parchment), and the menu below them. The menu's five
     * text colours (14 and 33..36) are weighted up so that they stay five on the ST. */
    static uint8_t inkpx[1600]; memset(inkpx,0x3e,sizeof inkpx);      /* the captions' writing, counted in every captioned scene's 16 */
    int ptw=0,pth=0,pthx=0,pthy=0; uint8_t *ptpix=load_shape_hot(dir,"INTRO.PTR",0,&ptw,&pth,&pthx,&pthy);   /* the front end's own pointer */
    if(!ptpix){ ptw=cw; pth=ch; pthx=chx; pthy=chy; ptpix=malloc((size_t)cw*ch); if(ptpix) memcpy(ptpix,cpix,(size_t)cw*ch); }
    { int mw=0,mh=0,tw=0,th=0,uw=0,uh=0;
      uint8_t *menu =load_shape(dir,"MAINMENU.SHP",0,&mw,&mh);
      uint8_t *title=load_shape(dir,"TITLES.SHP",  0,&tw,&th);
      uint8_t *sub  =load_shape(dir,"TITLES.SHP",  1,&uw,&uh);
      be16(fe,(unsigned)mw); be16(fe,(unsigned)mh); if(menu &&mw>0&&mh>0) fwrite(menu, 1,(size_t)mw*mh,fe);
      be16(fe,(unsigned)tw); be16(fe,(unsigned)th); if(title&&tw>0&&th>0) fwrite(title,1,(size_t)tw*th,fe);
      be16(fe,(unsigned)uw); be16(fe,(unsigned)uh); if(sub  &&uw>0&&uh>0) fwrite(sub,  1,(size_t)uw*uh,fe);
      uint8_t lc[48+256]; static uint8_t black[320*40];
      { scene_extra_t xs[3]={{sub,(long)uw*uh,16},{black,sizeof black,16},{ptpix,(long)ptw*pth,32}};
        if(title&&tw>0&&th>0) build_scene_lc_x(fepal,title,tw*th,xs,3,lc); else memset(lc,0,sizeof lc);
        fwrite(lc,1,sizeof lc,fe); }
      { static uint8_t ramp[5*600]; static const uint8_t RAMP[]={14,33,34,35,36};   /* mirror gamedemo MENU_RAMP */
        for(int r=0;r<5;r++) memset(ramp+r*600,RAMP[r],600);
        scene_extra_t xs[3]={{ramp,sizeof ramp,16},{black,sizeof black,16},{ptpix,(long)ptw*pth,32}};
        if(menu&&mw>0&&mh>0) build_scene_lc_x(fepal,menu,mw*mh,xs,3,lc); else memset(lc,0,sizeof lc);
        fwrite(lc,1,sizeof lc,fe); }
      printf("front-end: menu %dx%d, logo %dx%d, second line %dx%d (+2 ST 16s)\n", mw,mh,tw,th,uw,uh);
      free(menu); free(title); free(sub); }
    FE_SEC(FES_INTRO);
    /* INTRO SCENES (U6WV): [u8 n] then per scene [u8 type][768B pal(6-bit)] + layers.
     *   type 0 (static hold): [u16 w=320][u16 h=200][320*200 idx]
     *   type 1 (horizontal pan): [u16 pw=640][u16 h=200][640*200 panorama, 255 in the window]
     *                            [u16 fw][u16 fh][u16 fx][u16 fy][fw*fh foreground (255 = transparent)]
     *                            [u16 x0][u16 y0][u16 x1][u16 y1 = the window's box][u16 w][u16 h][w*h field behind it]
     * Each scene ships its own PALETTES.INT palette (living room=1, stones/moongate=3).
     * The living room PANS (nuvie scroll_lounge): the room panorama scrolls 1x, the
     * avatar/remote foreground 2x (parallax). Others are static. (shapes.md; intro.lua.) */
    int g_scw=0,g_sch=0; uint8_t *g_scrollpix=load_shape(dir,"BLOCKS.SHP",2,&g_scw,&g_sch);   /* the narration parchment, over every captioned scene */
    { static const struct { const char *file; ishape_t bg[6]; int nbg;
                            ishape_t fg[4]; int nfg; int pal; int type; } SC[] = {  /* type 0=static 1=pan 2=gate-rise */
        /* living room: panorama = room (0) + its right half (1 at 320), whose window is a hole: the field (15) hangs behind
         * it and moves at its own pace in the pan. The Avatar in the chair (13 at (0,63)) pans twice as fast. The finger
         * on the remote (14) ships with the TV. (rules/u6_front_end.md §4) */
        {"INTRO_1.SHP", {{0,0,0},{1,320,0}}, 2, {{0,0,0}}, 0, 1, 1},
        {"INTRO_3.SHP", {{0,0,0}}, 1, {{0,0,0}}, 0, 3, 0},   /* ring of standing stones (lightning-lit, obsidian present) */
        {"INTRO_3.SHP", {{5,0,0}}, 1, {{0,0,0}}, 0, 3, 2},   /* gate RISES: bg = shape 5 (obsidian gone, scene re-lit by the
                                                                gate's glow — nuvie sets bg.image=img[5] before the rise; the
                                                                gate_cover strip (shape 4) is a cut-out of THIS ground) */
      };
      int nsc = (int)(sizeof SC/sizeof SC[0]);
      fputc(nsc, fe);
      for(int i=0;i<nsc;i++){
        uint8_t pal[768]; if(!load_intpal(dir, SC[i].pal, pal)) memset(pal,0,sizeof pal);
        fputc(SC[i].type, fe);
        fwrite(pal,1,768,fe);
        uint8_t lc[48+256];                                   /* per-scene ST 16 + 256->16 LUT (after the pal) */
        if(SC[i].type != 1){                                  /* type 0 (static) or 2 (gate-rise): bg only */
          uint8_t *canvas=scratch(320*200,0);
          compose_shapes(dir, SC[i].file, SC[i].bg, SC[i].nbg, canvas, 320, 200);
          { scene_extra_t xs[3]={{g_scrollpix,(long)g_scw*g_sch,16},{inkpx,sizeof inkpx,16},{NULL,0,0}}; int nx=2; uint8_t *spr=NULL; long sn=0;
            if(!strcmp(SC[i].file,"INTRO_3.SHP")){                    /* the stones' sprites: hand 1, gate 2, obsidian 3, clutching hand 6 */
                static const int SP[]={1,2,3,6}; long cap=0;
                for(int k=0;k<4;k++){ int w=0,h=0; uint8_t*sp=load_shape(dir,SC[i].file,SP[k],&w,&h); if(sp) cap+=(long)w*h; free(sp); }
                spr=scratch((size_t)(cap>0?cap:1),U6SHAPE_TRANSPARENT);
                for(int k=0;k<4;k++){ int w=0,h=0; uint8_t*sp=load_shape(dir,SC[i].file,SP[k],&w,&h); if(sp&&w>0){ memcpy(spr+sn,sp,(size_t)w*h); sn+=(long)w*h; } free(sp); }
                xs[2].pix=spr; xs[2].n=sn; xs[2].w16=48; nx=3; }   /* x3: the gate's few shades each keep a colour */
            build_scene_lc_r(pal, canvas, 320*200, xs, nx, SC[i].type==2?144:0, SC[i].type==2?16:0, lc); free(spr); } fwrite(lc,1,sizeof lc,fe);   /* the gate's crimson ramp (144..159) its own slots */
          be16(fe,320); be16(fe,200); fwrite(canvas,1,320*200,fe); free(canvas);
          printf("intro scene %d: type %d %s shape0=%d pal %d\n", i, SC[i].type, SC[i].file, SC[i].bg[0].idx, SC[i].pal);
        } else {
          uint8_t *pano=scratch(640*200,U6SHAPE_TRANSPARENT); int fw=0,fh=0,lw=0,lh=0;
          uint8_t *fg=load_shape(dir,SC[i].file,13,&fw,&fh), *field=load_shape(dir,SC[i].file,15,&lw,&lh);
          compose_shapes(dir, SC[i].file, SC[i].bg, SC[i].nbg, pano, 640, 200);
          int wx0=640,wy0=200,wx1=0,wy1=0;               /* the window: what neither half covers, right of the seam; elsewhere black */
          { uint8_t *q=pano; for(int y=0;y<200;y++) for(int x=0;x<640;x++,q++) if(*q==U6SHAPE_TRANSPARENT){
              if(x<320){ *q=0; continue; }
              if(x<wx0) wx0=x; if(x+1>wx1) wx1=x+1; if(y<wy0) wy0=y; if(y+1>wy1) wy1=y+1; } }
          /* blank the 4 LED digit cells (over the baked "88:88") so the engine can draw
           * a live ticking clock over black; leave the colon (gap between cells). */
          { static const int CX[]={0xdd,0xdd+4,0xdd+0xa,0xdd+0xe};
            for(int c=0;c<4;c++) for(int yy=0x14;yy<0x14+5;yy++)
              for(int xx=CX[c];xx<CX[c]+3;xx++) pano[yy*640+xx]=0; }
          { scene_extra_t xs[6]={{g_scrollpix,(long)g_scw*g_sch,32},{fg,(long)fw*fh,128},{inkpx,sizeof inkpx,32},{field,(long)lw*lh,16},{NULL,0,0},{NULL,0,0}};   /* the panorama is 2 screens wide: parchment and fg at x2 */
            int nx=4; uint8_t *tvall=NULL; long tvn=0;                  /* the TV's pictures (their pixels at x4: the screen is small but always in view) */
            { long cap=0; for(int k=0;k<53;k++){ int w=0,h=0; uint8_t*tp=load_shape(dir,"INTRO_1.SHP",16+k,&w,&h); if(tp) cap+=(long)w*h; free(tp); }
              tvall=scratch((int)(cap>0?cap:1),U6SHAPE_TRANSPARENT);
              for(int k=0;k<53;k++){ int w=0,h=0; uint8_t*tp=load_shape(dir,"INTRO_1.SHP",16+k,&w,&h); if(tp&&w>0){ memcpy(tvall+tvn,tp,(size_t)w*h); tvn+=(long)w*h; } free(tp); } }
            if(tvn){ xs[4].pix=tvall; xs[4].n=tvn; xs[4].w16=8; nx=5; }   /* half: the pictures are many, the screen small */
            /* The opening view (the left 320 columns) is on screen for both pages; the right half shows only
             * as the pan ends. Counted once more at x3, so the room's warm wood and the wall poster keep their
             * colours against the grey wall, window and carpet of the right half (the forum report: "the wall
             * picture is pale"; the original ST's 16 for this room hold three browns, yellow, red and magenta). */
            uint8_t *left=scratch(320*200,0); for(int yy=0;yy<200;yy++) memcpy(left+yy*320,pano+yy*640,320);
            xs[nx].pix=left; xs[nx].n=320*200; xs[nx].w16=48; nx++;
            build_scene_lc_x(pal, pano, 640*200, xs, nx, lc); free(tvall); free(left); }
          fwrite(lc,1,sizeof lc,fe);   /* quantise the panorama */
          be16(fe,640); be16(fe,200); fwrite(pano,1,640*200,fe);
          be16(fe,(unsigned)fw); be16(fe,(unsigned)fh); be16(fe,0); be16(fe,63); if(fg) fwrite(fg,1,(size_t)fw*fh,fe);
          if(wx1<=wx0) wx0=wy0=wx1=wy1=0;
          be16(fe,(unsigned)wx0); be16(fe,(unsigned)wy0); be16(fe,(unsigned)wx1); be16(fe,(unsigned)wy1);
          be16(fe,(unsigned)lw); be16(fe,(unsigned)lh); if(field) fwrite(field,1,(size_t)lw*lh,fe);
          free(pano); free(fg); free(field);
          printf("intro scene %d: PAN %s pal %d (640 panorama, window %d,%d..%d,%d + figure %dx%d + field %dx%d)\n", i, SC[i].file, SC[i].pal, wx0,wy0,wx1,wy1, fw,fh, lw,lh);
        } }
      FE_SEC(FES_SCROLL);
      /* the narration parchments BLOCKS.SHP 0, 1 and 2 (251x25, 320x35, 320x48; 255 = torn edges):
       * [u8 n=3] + n x [u16 w][u16 h][w*h]. Its own section (COMMON group): every captioned scene uses them. */
      fputc(3,fe);
      for(int b=0;b<3;b++){ int sw=0,sh=0; uint8_t *scr=load_shape(dir,"BLOCKS.SHP",b,&sw,&sh);
        be16(fe,(unsigned)sw); be16(fe,(unsigned)sh);
        if(scr&&sw>0&&sh>0) fwrite(scr,1,(size_t)sw*sh,fe);
        printf("parchment: BLOCKS.SHP[%d] %dx%d\n", b, sw, sh); free(scr); }
      FE_SEC(FES_TV);
      /* living-room TV (nuvie display_tv program interpreter — docs/design/intro_sequence.md §1):
       * the 57x37 screen at (0xE5,0x32) shows sprites INTRO_1.SHP 16+image (image 0..52) placed by
       * per-image x/y offsets, up to 5 per 50 ms step, plus generated static; the Avatar's FINGER on
       * the remote (shape 14 @143,91) shows only during static. Ship the raw sprite set + finger:
       * [u16 bx][u16 by][u8 nimg] + nimg x [u16 w][u16 h][pix] + [u16 fw][u16 fh][u16 fx][u16 fy][pix]. */
      { be16(fe,0xe5); be16(fe,0x32); int nimg=53; fputc(nimg,fe); long tb=0;
        for(int k=0;k<nimg;k++){ int w=0,h=0; uint8_t*tp=load_shape(dir,"INTRO_1.SHP",16+k,&w,&h);
          be16(fe,(unsigned)w); be16(fe,(unsigned)h); if(tp&&w>0){ fwrite(tp,1,(size_t)w*h,fe); tb+=(long)w*h; } free(tp); }
        int fw=0,fh=0; uint8_t*fp=load_shape(dir,"INTRO_1.SHP",14,&fw,&fh);
        be16(fe,(unsigned)fw); be16(fe,(unsigned)fh); be16(fe,143); be16(fe,91); if(fp&&fw>0) fwrite(fp,1,(size_t)fw*fh,fe); free(fp);
        printf("intro TV: %d program sprites (%ld bytes) + finger %dx%d\n", nimg, tb, fw, fh); }
      /* clock digits: INTRO_1.SHP 2..12 = LED glyphs 0..9 + blank (3x5), drawn over the
       * blanked cells at (0xdd,0x14) with x-steps 0,4,10,14. [u16 cx][u16 cy][u8 nd] +
       * nd x [u16 w][u16 h][w*h]. */
      { be16(fe,0xdd); be16(fe,0x14); int nd=11; fputc(nd,fe);
        for(int k=0;k<nd;k++){ int w=0,h=0; uint8_t*dg=load_shape(dir,"INTRO_1.SHP",2+k,&w,&h);
          be16(fe,(unsigned)w); be16(fe,(unsigned)h); if(dg&&w>0) fwrite(dg,1,(size_t)w*h,fe); free(dg); }
        printf("intro clock: 11 LED digits @ 0xdd,0x14\n"); }
      FE_SEC(FES_GATE);
      /* moongate rise (type-2 scene): the gate (INTRO_3.SHP shape 2) rises at x=0x7c; the
       * ground cover (shape 4 @ 0x5e,0x66) is drawn OVER it so it emerges from the earth.
       * [u16 gw][u16 gh][u16 gx][gate] [u16 cw][u16 ch][u16 cx][u16 cy][cover]. (nuvie stones.) */
      { int gw=0,gh=0; uint8_t*g=load_shape(dir,"INTRO_3.SHP",2,&gw,&gh);
        be16(fe,(unsigned)gw); be16(fe,(unsigned)gh); be16(fe,0x7c);
        if(g&&gw>0) fwrite(g,1,(size_t)gw*gh,fe); free(g);
        int cvw=0,cvh=0; uint8_t*cv=load_shape(dir,"INTRO_3.SHP",4,&cvw,&cvh);
        be16(fe,(unsigned)cvw); be16(fe,(unsigned)cvh); be16(fe,0x5e); be16(fe,0x66);
        if(cv&&cvw>0) fwrite(cv,1,(size_t)cvw*cvh,fe); free(cv);
        printf("intro moongate: gate %dx%d @124 + cover %dx%d @94,102\n", gw,gh, cvw,cvh); }
      FE_SEC(FES_CCPORT);
      /* CHARACTER-CREATION portraits (MONTAGE.SHP 0..11 = 6 female @0..5, 6 male @6..11,
       * each 56x64; montage index = gender*6 + portrait_num — nuvie create_character). The
       * new-game portrait picker renders these OPAQUELY under the boot palette (portrait skin
       * tones match; PALETTES.INT 0), and the created face doubles as the in-game Avatar
       * portrait (over black there; here the parchment shows round it: 255 stays). [u8 n][u16 pw][u16 ph] + n x [pw*ph idx]. */
      { int nmp=12, pw0=0,ph0=0; uint8_t *p0=load_shape(dir,"MONTAGE.SHP",0,&pw0,&ph0);
        fputc(nmp,fe); be16(fe,(unsigned)pw0); be16(fe,(unsigned)ph0); free(p0);
        for(int k=0;k<nmp;k++){ int w=0,h=0; uint8_t*mp=load_shape(dir,"MONTAGE.SHP",k,&w,&h);
          if(mp&&w==pw0&&h==ph0) fwrite(mp,1,(size_t)w*h,fe);
          else { static uint8_t z[56*64]; memset(z,0,sizeof z); fwrite(z,1,(size_t)pw0*ph0,fe); }
          free(mp); }
        printf("chargen portraits: %d montage %dx%d\n", nmp, pw0, ph0); }
      FE_SEC(FES_TEXT);
      /* gypsy virtue questions (extracted from U.EXE at build time; NEVER shipped/committed):
       * [u8 nq] + nq x [u16 len][len bytes] (quote/%c stripped). 0 => engine uses generic prompts. */
      { static char qb[GQ_MAX][GQ_LEN]; int nq=extract_questions(dir, qb);
        fputc(nq,fe);
        for(int q=0;q<nq;q++){ int L=(int)strlen(qb[q]); be16(fe,(unsigned)L); fwrite(qb[q],1,(size_t)L,fe); } }
      /* intro NARRATION pages (extracted from U.EXE at build time; NEVER shipped/committed):
       * [u8 np] + np x [u16 len][len bytes]. 0 => engine uses its own paraphrase. Engine re-wraps
       * each page to 320px. Page order = living(3) storm(4) forest(1) stones(2) moongate(5). */
      { static char ib[IP_MAX][IP_LEN]; int nip=extract_intro(dir, ib);
        fputc(nip,fe);
        for(int q=0;q<nip;q++){ int L=(int)strlen(ib[q]); be16(fe,(unsigned)L); fwrite(ib[q],1,(size_t)L,fe);
          if(getenv("INTRO_DUMP")) printf("  intro[%2d] (%d) %s\n", q, L, ib[q]); } }
      /* CHARGEN CEREMONY TEXT (extracted from U.EXE at build time; NEVER shipped/committed). Layout:
       *   [u16 nameL][name][u16 genderL][gender]
       *   [u8 nApproach] + n x [u16 L][bytes]   (woods-approach narration pages)
       *   [u8 nGreet]    + n x [u16 L][bytes]   (gypsy greeting pages)
       *   [u8 nFlask]    + n x [u16 L][bytes]   (flask -> sleep -> wake outro pages)
       * All zero/empty => engine falls back to its own paraphrase. Strings keep "%s" (name splice). */
      { static chargen_text_t cg; extract_chargen(dir, &cg);
        int nl=(int)strlen(cg.name), gl=(int)strlen(cg.gender);
        be16(fe,(unsigned)nl); fwrite(cg.name,1,(size_t)nl,fe);
        be16(fe,(unsigned)gl); fwrite(cg.gender,1,(size_t)gl,fe);
        fputc(cg.napproach,fe);
        for(int q=0;q<cg.napproach;q++){ int L=(int)strlen(cg.approach[q]); be16(fe,(unsigned)L); fwrite(cg.approach[q],1,(size_t)L,fe); }
        fputc(cg.ngreet,fe);
        for(int q=0;q<cg.ngreet;q++){ int L=(int)strlen(cg.greeting[q]); be16(fe,(unsigned)L); fwrite(cg.greeting[q],1,(size_t)L,fe); }
        fputc(cg.nflask,fe);
        for(int q=0;q<cg.nflask;q++){ int L=(int)strlen(cg.flask[q]); be16(fe,(unsigned)L); fwrite(cg.flask[q],1,(size_t)L,fe); }
        fputc(cg.ngarg,fe);                                    /* §1B gargoyle-sacrifice opening pages */
        for(int q=0;q<cg.ngarg;q++){ int L=(int)strlen(cg.garg[q]); be16(fe,(unsigned)L); fwrite(cg.garg[q],1,(size_t)L,fe); } }
      write_menu_text(dir, fe);                                /* Acknowledgements + Transfer a Character */
      write_ublk(dir, fe);                                     /* intro data blocks (U.EXE): gypsy + TV tables */
      /* NOTE: BOOK.DAT readable text moved OUT of the front-end block into the RESIDENT core section
       * U6BK (below) — on the ST the front-end (U6FE) is FREED after chargen, which nulled in-game
       * book/sign reading. Books belong with gameplay data, not the transient front-end. */
      FE_SEC(FES_GYPSY);
      /* GYPSY SCENE (character-creation "casting", PALETTES.INT 5). To run nuvie's EXACT pour
       * animation (create_character gypsy_vial_anim), we ship the RAW GYPSY.SHP shape table so
       * the engine can address arm/hand/vial/vial_liquid/pour/jar sprites by shape number, just
       * as nuvie's image_load_all("gypsy.shp") does. The bg is shape 0 @ (0,-20) ALONE — the
       * vials + jar are separate sprites drawn (and animated) by the engine. Ships pal5 + the
       * tall question parchment (BLOCKS.SHP 3). All GYPSY.SHP hotspots are 0 so nuvie's sprite
       * x,y are absolute. Layout:
       * [768 pal5][u16 gw][u16 gh][bg][u16 sw][u16 sh][scroll][u16 nsh] + nsh x [u16 w][u16 h][w*h]. */
      { static const ishape_t GYP[] = { {0,0,-20} };    /* bg only: gypsy + empty table (no vials/jar) */
        uint8_t p5[768]; if(!load_intpal(dir,5,p5)) memset(p5,0,sizeof p5);
        fwrite(p5,1,768,fe);
        uint8_t *gsc=scratch(320*200,0);
        compose_shapes(dir,"GYPSY.SHP",GYP,(int)(sizeof GYP/sizeof GYP[0]),gsc,320,200);
        int sw=0,sh=0; uint8_t*sc=load_shape(dir,"BLOCKS.SHP",3,&sw,&sh);
        /* what stands over it counts too: the parchment, the writing, the eight full bottles (their colours are the
         * scene's point), the jar, the buttons and the pointer */
        { static const ishape_t OV[]={{66+2,44,77},{66+5,65,77},{66+8,86,77},{66+11,107,77},{66+24,190,77},{66+27,211,77},{66+30,232,77},{66+33,253,77},
              {20,41,66},{20,62,66},{20,83,66},{20,104,66},{23,187,66},{23,208,66},{23,229,66},{23,250,66},{16,142,56},{7,279,174},{8,296,174}};
          uint8_t *ov=scratch(320*200,U6SHAPE_TRANSPARENT); compose_shapes(dir,"GYPSY.SHP",OV,(int)(sizeof OV/sizeof OV[0]),ov,320,200);
          scene_extra_t xs[4]={{sc,(long)sw*sh,16},{ov,320*200,64},{inkpx,sizeof inkpx,24},{ptpix,(long)ptw*pth,32}};
          uint8_t lc[48+256]; build_scene_lc_x(p5,gsc,320*124,xs,4,lc); fwrite(lc,1,sizeof lc,fe); free(ov); }  /* gypsy ST 16 */
        be16(fe,320); be16(fe,200); fwrite(gsc,1,320*200,fe); free(gsc);
        be16(fe,(unsigned)sw); be16(fe,(unsigned)sh);
        if(sc&&sw>0&&sh>0) fwrite(sc,1,(size_t)sw*sh,fe); free(sc);
        /* RAW GYPSY.SHP shape table 0..GYP_NSH-1: [u16 nsh] + per shape [u16 w][u16 h][w*h, 255 =
         * transparent]. The engine composites the casting scene + the pour animation from these
         * (jar 16, jar_liquid 9..15, vial glass 20/23, vial_liquid 0x42+.., arm 1..6, hand 9+.., pour). */
        { enum { GYP_NSH = 200 }; be16(fe, GYP_NSH); int nshipped=0;
          for(int i=0;i<GYP_NSH;i++){ int w=0,h=0; uint8_t*sp=load_shape(dir,"GYPSY.SHP",i,&w,&h);
            if(sp&&w>0&&h>0){ be16(fe,(unsigned)w); be16(fe,(unsigned)h); fwrite(sp,1,(size_t)w*h,fe); nshipped++; }
            else { be16(fe,0); be16(fe,0); }
            free(sp); }
          printf("gypsy scene: bg 320x200 pal5 + scroll BLOCKS.SHP[3] %dx%d + %d/%d raw shapes (nuvie pour animation)\n", sw,sh,nshipped,GYP_NSH); }
        /* the flask close by (shape 198) and the figure over the hills (199) under PALETTES.INT 6 (rules/u6_front_end.md §7):
         * [768 pal6][48+256 lc of the flask][48+256 lc of the hills] */
        { uint8_t p6[768]; if(!load_intpal(dir,6,p6)) memset(p6,0,sizeof p6);
          fwrite(p6,1,768,fe);
          static uint8_t noise[8*400]; static const uint8_t NC[8]={239,14,231,103,228,5,15,219};
          for(int k=0;k<8;k++) memset(noise+k*400,NC[k],400);
          for(int k=0;k<2;k++){ int w=0,h=0; uint8_t *sp=load_shape(dir,"GYPSY.SHP",198+k,&w,&h); uint8_t lc[48+256];
            static const uint8_t black[320*20];            /* (the border shows slot 0: neither picture has black, and the hills' was blue) */
            scene_extra_t xs[4]={{g_scrollpix,(long)g_scw*g_sch,16},{inkpx,sizeof inkpx,16},{black,sizeof black,16},{noise,k?0:(long)sizeof noise,16}};
            if(sp&&w>0) build_scene_lc_x(p6,sp,w*h,xs,4,lc); else memset(lc,0,sizeof lc);
            fwrite(lc,1,sizeof lc,fe); free(sp); } } }
      FE_SEC(FES_WOODS);
      /* WOODS forest-path lead-in (PALETTES.INT 4): the approach to the gypsy's wagon. Panorama
       * = WOODS.SHP[0] (320 wide) + WOODS.SHP[1] (191) @x=320 = 511 wide; the engine pans it
       * left (nuvie scroll_lounge-style). [768 pal4][u16 ww][u16 wh][ww*wh]. */
      { uint8_t p4[768]; if(!load_intpal(dir,4,p4)) memset(p4,0,sizeof p4);
        fwrite(p4,1,768,fe);
        uint8_t *wpano=scratch(511*200,0);
        static const ishape_t WD[]={{0,0,0},{1,320,0}};
        compose_shapes(dir,"WOODS.SHP",WD,2,wpano,511,200);
        { uint8_t lc[48+256]; { scene_extra_t xs[2]={{g_scrollpix,(long)g_scw*g_sch,26},{inkpx,sizeof inkpx,26}}; build_scene_lc_x(p4,wpano,511*200,xs,2,lc); } fwrite(lc,1,sizeof lc,fe); }  /* woods ST 16 */
        be16(fe,511); be16(fe,200); fwrite(wpano,1,511*200,fe); free(wpano);
        printf("gypsy woods: WOODS.SHP panorama 511x200 pal4\n"); }
      FE_SEC(FES_STORM);
      /* STORM WINDOW scene (INTRO_2.SHP, PALETTES.INT 2 — nuvie window_sequence/display_window): a
       * curtained, mullioned window onto a stormy pine forest, ANIMATED IN LAYERS (2026-08-16, real-
       * Falcon report: "no rain or clouds; the lightning flashes behind the trees and lights the
       * ground"). Draw order = nuvie's sprite order: sky(1) -> 2 big scrolling clouds(0) + 5 small
       * (2/3) -> lightning bolt(11-18, random, BEHIND the ground+trees) -> ground(10@76) -> trees(8)
       * -> strike(19-23 @158,114) -> 100 rain drops(4-7) -> frame(28) -> glass(26 / 27 = white flash)
       * -> door leaves(24/25). Palette 0x58/0x5a/0x5c = the ground highlights that light up blue on a
       * flash. Everything ships as raw layers (255 = transparent) so the engine composites per step:
       * [768 pal2][48+256 lc][u8 nbolt]+nbolt x [u16 w][u16 h][pix][u8 nstr][u16 sx][u16 sy]+nstr x
       * [u16 w][u16 h][pix], then in this order each as [u16 w][u16 h][pix]: sky, ground, trees,
       * cloud big, cloud 2, cloud 3, rain 4,5,6,7, frame 28, glass 26, glass 27, door 24, door 25. */
      { uint8_t p2[768]; if(!load_intpal(dir,2,p2)) memset(p2,0,sizeof p2);
        fwrite(p2,1,768,fe);
        uint8_t *sbase=scratch(320*200,0);
        static const ishape_t WIN[]={{1,0,0},{10,0,76},{8,0,0},{28,0,0},{26,57,0}};   /* for the ST 16 only */
        compose_shapes(dir,"INTRO_2.SHP",WIN,(int)(sizeof WIN/sizeof WIN[0]),sbase,320,200);
        { uint8_t lc[48+256]; uint8_t *bolts=NULL; long bn=0, cap=0;   /* the bolts and strikes (11-23), small but the scene's point: x4 */
          for(int k=11;k<=23;k++){ int w=0,h=0; uint8_t*bp=load_shape(dir,"INTRO_2.SHP",k,&w,&h); if(bp) cap+=(long)w*h; free(bp); }
          bolts=scratch((size_t)(cap>0?cap:1),U6SHAPE_TRANSPARENT);
          for(int k=11;k<=23;k++){ int w=0,h=0; uint8_t*bp=load_shape(dir,"INTRO_2.SHP",k,&w,&h); if(bp&&w>0){ memcpy(bolts+bn,bp,(size_t)w*h); bn+=(long)w*h; } free(bp); }
          { scene_extra_t xs[3]={{g_scrollpix,(long)g_scw*g_sch,16},{bolts,bn,64},{inkpx,sizeof inkpx,16}}; build_scene_lc_x(p2,sbase,320*200,xs,3,lc); }
          free(bolts); fwrite(lc,1,sizeof lc,fe); }  /* storm ST 16 */
        free(sbase);
        /* bolts + strikes carry their HOTSPOT: nuvie draws a sprite at (x - hot_x, y - hot_y) — the
         * strikes' hotspot is the ground-splash point (e.g. 57,130), so (158,114) is where the bolt HITS;
         * the small bolts' hotspot is their right edge. [u16 w][u16 h][u16 hx][u16 hy][pix]. */
        static const int BOLT[]={11,12,13,14,15,16,17,18}; int nbolt=(int)(sizeof BOLT/sizeof BOLT[0]);
        fputc(nbolt,fe);
        for(int k=0;k<nbolt;k++){ int w=0,h=0,hx=0,hy=0; uint8_t*bp=load_shape_hot(dir,"INTRO_2.SHP",BOLT[k],&w,&h,&hx,&hy);
          be16(fe,(unsigned)w); be16(fe,(unsigned)h); be16(fe,(unsigned)hx); be16(fe,(unsigned)hy); if(bp&&w>0) fwrite(bp,1,(size_t)w*h,fe); free(bp); }
        static const int STK[]={19,20,21,22,23}; int nstk=(int)(sizeof STK/sizeof STK[0]);
        fputc(nstk,fe); be16(fe,158); be16(fe,114);     /* nuvie strike sprite position (= its ground point) */
        for(int k=0;k<nstk;k++){ int w=0,h=0,hx=0,hy=0; uint8_t*sp=load_shape_hot(dir,"INTRO_2.SHP",STK[k],&w,&h,&hx,&hy);
          be16(fe,(unsigned)w); be16(fe,(unsigned)h); be16(fe,(unsigned)hx); be16(fe,(unsigned)hy); if(sp&&w>0) fwrite(sp,1,(size_t)w*h,fe); free(sp); }
        static const int LAY[]={1,10,8,0,2,3,4,5,6,7,28,26,27,24,25}; long lbytes=0;
        for(unsigned k=0;k<sizeof LAY/sizeof LAY[0];k++){ int w=0,h=0; uint8_t*lp=load_shape(dir,"INTRO_2.SHP",LAY[k],&w,&h);
          be16(fe,(unsigned)w); be16(fe,(unsigned)h); if(lp&&w>0){ fwrite(lp,1,(size_t)w*h,fe); lbytes+=(long)w*h; } free(lp); }
        printf("storm window: pal2 + %d bolts + %d strikes + 15 animation layers (%ld bytes)\n", nbolt, nstk, lbytes); }
      FE_SEC(FES_STONES);
      /* STONES obsidian-pickup assets (INTRO_3.SHP, palette 3 — nuvie stones_sequence): the hand
       * (img 1) rises into the circle to grab the obsidian stone (img 3); afterwards the stone is
       * gone (bg img 5). The engine animates the hand rising over the stones bg. Layout:
       * [u16 hw][u16 hh][hand][u16 ow][u16 oh][obs] and the hand with the orb. */
      { int hw=0,hh=0; uint8_t*hand=load_shape(dir,"INTRO_3.SHP",1,&hw,&hh);
        be16(fe,(unsigned)hw); be16(fe,(unsigned)hh); if(hand&&hw>0) fwrite(hand,1,(size_t)hw*hh,fe); free(hand);
        int ow=0,oh=0; uint8_t*obs=load_shape(dir,"INTRO_3.SHP",3,&ow,&oh);
        be16(fe,(unsigned)ow); be16(fe,(unsigned)oh); if(obs&&ow>0) fwrite(obs,1,(size_t)ow*oh,fe); free(obs);
        /* + the "clutch the stone" hand (img 6, 114x134): after the gate rises the hand lifts the
         * obsidian to the eye (x 0x9b, y 0xc7 -> 0x44) while the whole scene scrolls up 65 px
         * (nuvie stones_sequence @911-955); appended [u16 w][u16 h][pix]. */
        int cw=0,chh=0; uint8_t*clutch=load_shape(dir,"INTRO_3.SHP",6,&cw,&chh);
        be16(fe,(unsigned)cw); be16(fe,(unsigned)chh); if(clutch&&cw>0) fwrite(clutch,1,(size_t)cw*chh,fe); free(clutch);
        printf("stones pickup: hand %dx%d + obsidian %dx%d + clutch hand %dx%d\n", hw,hh, ow,oh, cw,chh); }
      FE_SEC(FES_AVATAR);
      /* AVATAR-into-gate climax (INTRO_3.SHP frames 7..26 — nuvie stones_sequence tail): the Avatar
       * walks up into the risen moongate and dissolves. The source shapes are full 320x200 canvases
       * that are ~empty (uncovered = transparent) except for the small figure, so each is CROPPED to
       * its covered bounding box + a per-frame (ox,oy) offset — else 20x64000B blows the fast pool.
       * Engine draws each at (ox-2, oy + 0x12 - 3*i). [u8 nav] + nav x [u16 ox][u16 oy][u16 w][u16 h][w*h]. */
      { int nav=20; long apre=ftell(fe);
        fputc(nav,fe);
        long tot=0;
        for(int k=0;k<nav;k++){ int w=0,h=0; uint8_t*ap=load_shape(dir,"INTRO_3.SHP",7+k,&w,&h);
          int x0=w,y0=h,x1=-1,y1=-1;
          if(ap){ int aw=w, ah=h; const uint8_t *ar=ap;
            for(int y=0;y<ah;y++,ar+=aw){                     /* in from each edge: the middle can't move the box */
              int l=(int)cv_run(ar,aw,U6SHAPE_TRANSPARENT); if(l==aw) continue;
              int r=aw-1; while(r>x1 && ar[r]==U6SHAPE_TRANSPARENT) r--;
              if(l<x0)x0=l; if(r>x1)x1=r; if(y<y0)y0=y; if(y>y1)y1=y; } }
          if(x1<0){ x0=y0=0; x1=y1=0; }                       /* empty frame -> 1x1 at (0,0) */
          int cw=x1-x0+1, ch=y1-y0+1;
          be16(fe,(unsigned)x0); be16(fe,(unsigned)y0); be16(fe,(unsigned)cw); be16(fe,(unsigned)ch);
          for(int y=0;y<ch;y++) if(ap) fwrite(ap+(size_t)(y0+y)*w+x0,1,(size_t)cw,fe);
                                else { uint8_t z=U6SHAPE_TRANSPARENT; fwrite(&z,1,1,fe); }
          tot+=(long)cw*ch; free(ap); }
        printf("avatar climax: %d cropped frames, %ld px total (%ld bytes)\n", nav, tot, ftell(fe)-apre); } }
      FE_SEC(FES_GARG);
      /* GARGOYLE-SACRIFICE opening (§1B, docs/design/chargen_authentic.md §1B.1): the RAW 13-shape
       * INTRO.SHP table + PALETTES.INT 7 + the two extra BLOCKS.SHP scrolls (0 small / 1 short;
       * shape 2 already ships as the shared narration scroll). The engine composites the animated
       * scene per frame from the sprite list — no baked canvas, nearly every layer moves.
       * [768 pal7][48+256 ST lc][u16 nsh] + nsh x [u16 w][u16 h][w*h] + 2 x [u16 w][u16 h][w*h]. */
      { enum { GG_NSH = 13 };
        uint8_t p7[768]; if(!load_intpal(dir,7,p7)) memset(p7,0,768);
        fwrite(p7,1,768,fe);
        /* ST 16: weight the quantizer with the full mid-scene tableau (bg + hordes at their
         * arrived spots + priest + bound Avatar + altar + ropes + risen gate). */
        { static const ishape_t GG[] = { {6,0,0},{3,-4,77},{4,182,79},{8,144,30},{11,222,44},
                                         {9,49,68},{5,0,112},{12,210,132},{7,120,58} };
          uint8_t *gsc=scratch(320*200,0);
          compose_shapes(dir,"INTRO.SHP",GG,(int)(sizeof GG/sizeof GG[0]),gsc,320,200);
          /* and the narration parchment drawn over it, which carries every caption (as the intro scenes,
           * palette_lowcolor.md "Cutscene palettes"): without it the dark plain outvoted the parchment and
           * the captions went grey. Counting the scene's two smaller scrolls and the rescuers (INTRO.SHP
           * 0..2) as well was tried: they turned the Avatar's blue shirt and the altar olive or purple. */
          { scene_extra_t xs[2]={{g_scrollpix,(long)g_scw*g_sch,16},{inkpx,sizeof inkpx,16}};
            uint8_t lc[48+256]; build_scene_lc_x(p7,gsc,320*200,xs,2,lc); fwrite(lc,1,sizeof lc,fe); }
          free(gsc); }
        be16(fe, GG_NSH); { int nshipped=0; long gpre=ftell(fe);
        for(int i=0;i<GG_NSH;i++){ int w=0,h=0; uint8_t*sp=load_shape(dir,"INTRO.SHP",i,&w,&h);
          if(sp&&w>0&&h>0){ be16(fe,(unsigned)w); be16(fe,(unsigned)h); fwrite(sp,1,(size_t)w*h,fe); nshipped++; }
          else { be16(fe,0); be16(fe,0); }
          free(sp); }
        /* the 200 twinkling stars (STARPOS.DAT, packed as the shapes are): 200 words x, y, colour -> [u8 n] + n x [u16 x][u8 y][u8 colour].
         * The ST release's words are the other way round, told by x being on the screen. */
        { long sn=0; uint8_t *sr=slurp(dir,"STARPOS.DAT",&sn); int32_t un=sr?u6lzw_unpacked_size(sr,(int32_t)sn):0; uint8_t *sd=un>=1200&&un<4096?malloc((size_t)un):NULL;
          int ok = sd && u6lzw_decompress(sr,(int32_t)sn,sd,un)==un;
          int le=1; for(int k=0;ok&&k<200;k++) if((sd[k*2]|(sd[k*2+1]<<8))>=320) le=0;
          fputc(ok?200:0,fe);
          for(int k=0;ok&&k<200;k++){ int v[3]; for(int j=0;j<3;j++){ const uint8_t *q=sd+j*400+k*2; v[j]=le?q[0]|(q[1]<<8):(q[0]<<8)|q[1]; }
            be16(fe,(unsigned)(v[0]<320?v[0]:0)); fputc(v[1]&255,fe); fputc(v[2]&255,fe); }
          if(!ok) printf("STARPOS.DAT: not read, the stars stand still\n");
          free(sd); free(sr); }
        printf("gargoyle scene: pal7 + %d/%d raw INTRO.SHP shapes + stars (%ld bytes, animated §1B)\n",
               nshipped, GG_NSH, ftell(fe)-gpre); } }
      FE_SEC(FES_VELLUM);
      /* The PARCHMENT screens under the logo (rules/u6_front_end.md §6-8): VELLUM1.SHP 0 = the 284x118 parchment at
       * (18,80); buttons 3 New Sex, 18 New Portrait, 16 Continue, 4 ESC-Abort, 1 Transfer, 2 New Name, 5..15 the drive
       * letters A..K. The ST's 16 are for the rows below the logo: parchment, buttons, a face, and the writing's colours
       * (0x3D; headings 12; a transfer's old values 2 and new ones 9).
       * [48+256 ST lc][u8 n=18] + n x [u16 w][u16 h][w*h] (255 = transparent). */
      { static const int VEL[18]={0,3,18,16,4,1,2,5,6,7,8,9,10,11,12,13,14,15}; static const ishape_t VS[]={{0,18,80},{3,94,112},{18,62,129},{16,86,146},{4,80,163}};
        uint8_t *vsc=scratch(320*200,0); compose_shapes(dir,"VELLUM1.SHP",VS,5,vsc,320,200);
        { int mw=0,mh=0; uint8_t *m0=load_shape(dir,"MONTAGE.SHP",0,&mw,&mh), *m1=load_shape(dir,"MONTAGE.SHP",7,&mw,&mh);
          static uint8_t vink[1500]; memset(vink,0x3d,1500); static uint8_t vlab[3*150]; memset(vlab,12,150); memset(vlab+150,2,150); memset(vlab+300,9,150);
          scene_extra_t xs[5]={{m0,(long)mw*mh,16},{m1,(long)mw*mh,16},{vink,sizeof vink,16},{vlab,sizeof vlab,16},{ptpix,(long)ptw*pth,32}};
          uint8_t lc[48+256]; build_scene_lc_x(fepal, vsc+320*80, 320*120, xs, 5, lc); fwrite(lc,1,sizeof lc,fe); free(m0); free(m1); }
        free(vsc);
        fputc(18,fe);
        for(int k=0;k<18;k++){ int w=0,h=0; uint8_t *vp=load_shape(dir,"VELLUM1.SHP",VEL[k],&w,&h);
          be16(fe,(unsigned)w); be16(fe,(unsigned)h); if(vp&&w>0&&h>0) fwrite(vp,1,(size_t)w*h,fe); free(vp); }
        printf("parchment screens: VELLUM1.SHP 0 + 17 buttons\n"); }
      FE_SEC(FES_FSET);
      /* FRONT-END FONT: U6.SET (docs/formats/fonts.md "U6.SET"), the proportional font nuvie's
       * cutscene/chargen text uses (image_print) — a DIFFERENT typeface from the 8x8 U6.CH (60 of 94
       * printable glyphs differ) with per-glyph widths (1 leading blank column, 0 trailing; space=4).
       * Shipped decoded: [u8 height (0 = absent)][256 x u8 width][256 x 8 x u16 row bits, BE, bit15 =
       * leftmost]. The engine's proportional text (ptext/pwrap/fe_print) uses it for ALL front-end
       * text; U6.CH stays the in-game font. */
      { long sn=0; uint8_t *sraw=slurp(dir,"U6.SET",&sn); int ok=0;
        if(sraw && sn>4){ int32_t un=u6lzw_unpacked_size(sraw,(int32_t)sn);
          if(un>=0x304){ uint8_t *sd=malloc((size_t)un); int32_t got=u6lzw_decompress(sraw,(int32_t)sn,sd,un);
            if(got==un && sd[0]>0 && sd[0]<=8){ int h=sd[0], ink=sd[2];
              fputc(h,fe); for(int c=0;c<256;c++) fputc(sd[4+c],fe);
              for(int c=0;c<256;c++){ int w=sd[4+c]; long g=sd[0x104+c]|((long)sd[0x204+c]<<8);
                for(int r=0;r<8;r++){ unsigned bits=0;
                  if(r<h) for(int x=0;x<w&&x<16;x++){ long o=g+(long)r*w+x; if(o<un && sd[o]==ink) bits|=0x8000u>>x; }
                  fputc((bits>>8)&0xFF,fe); fputc(bits&0xFF,fe); } }
              ok=1; printf("front-end font: U6.SET %d px, %d bytes decoded (ink %d)\n", h, un, ink); }
            free(sd); } }
        free(sraw);
        if(!ok){ fputc(0,fe); printf("front-end font: U6.SET missing/undecodable -> engine falls back to U6.CH\n"); } }
      FE_SEC(FES_LOGOS);
      /* BOOT LOGOS (nuvie play(): INTRO_1.SHP 0x45 "ORIGIN Presents", 0x46 "A Lord British Production",
       * each faded in/out under PALETTES.INT 0 before the summoning story). Full-screen but mostly
       * black, so shipped run-length coded: [768 pal0] + 2 x [u16 w][u16 h][u32 rlelen][rle: (u8 run
       * 1..255, u8 value)*] over the 320x200 canvas (uncovered = black; the logo shapes use no 255). */
      { uint8_t p0[768]; if(!load_intpal(dir,0,p0)) memset(p0,0,sizeof p0);
        fwrite(p0,1,768,fe);
        static const int LOGO[2]={0x45,0x46};
        for(int k=0;k<2;k++){ int w=0,h=0; uint8_t *lp=load_shape(dir,"INTRO_1.SHP",LOGO[k],&w,&h);
          if(!lp||w<=0||h<=0){ be16(fe,0); be16(fe,0); be32(fe,0); free(lp); continue; }
          long n=0; long tot=(long)w*h; uint8_t *rle=scratch((size_t)tot*2,0);
          for(long i=0;i<tot;){ uint8_t v=lp[i]; if(v==U6SHAPE_TRANSPARENT) v=0; long r=1;
            while(i+r<tot && r<255){ uint8_t u=lp[i+r]; if(u==U6SHAPE_TRANSPARENT) u=0; if(u!=v) break; r++; }
            rle[n++]=(uint8_t)r; rle[n++]=v; i+=r; }
          be16(fe,(unsigned)w); be16(fe,(unsigned)h); be32(fe,(uint32_t)n); fwrite(rle,1,(size_t)n,fe); free(rle);
          printf("boot logo %d: INTRO_1.SHP %d %dx%d -> %ld RLE bytes\n", k, LOGO[k], w, h, n); free(lp); } }
      FE_SEC(FES_END);
      /* THE ENDING (docs/design/ending.md §2): ENDPAL.LBM as 6-bit + an ST 16 for the tableau + the RAW
       * 13-shape END.SHP table (shape 0, the see-through wall, keyed on colour 0 by the reference: its
       * index-0 pixels become 255 = transparent) + the narration lines and number words extracted from
       * the user's END.EXE (never shipped). [768 pal][48+256 lc][u8 nsh] + nsh x [u16 w][u16 h][w*h]
       * + [u8 nlines] + n x [u16 len][bytes] + [u8 nnum] + n x [u16 len][bytes]. */
      { enum { EN_NSH=13 };
        uint8_t ep[768]; if(!load_lbm_pal6(dir,"ENDPAL.LBM",ep)) memset(ep,0,768);
        fwrite(ep,1,768,fe);
        { static const ishape_t ES[] = { {7,0,0},{8,0,0},{3,9,30},{10,1,133} };   /* chamber + tableau + gate + scroll */
          uint8_t *esc=scratch(320*200,0);
          compose_shapes(dir,"END.SHP",ES,(int)(sizeof ES/sizeof ES[0]),esc,320,200);
          static const uint8_t black[320*20]; int bw=0,bh=0,kw=0,kh=0; uint8_t *bk=load_shape(dir,"END.SHP",2,&bw,&bh), *kg=load_shape(dir,"END.SHP",9,&kw,&kh);   /* the open book, the second picture of the kings */
          scene_extra_t xs[4]={{inkpx,sizeof inkpx,16},{black,sizeof black,16},{bk,(long)bw*bh,32},{kg,(long)kw*kh,8}};
          uint8_t lc[48+256]; build_scene_lc_x(ep,esc,320*200,xs,4,lc); fwrite(lc,1,sizeof lc,fe); free(esc); free(bk); free(kg); }
        fputc(EN_NSH,fe); long epre=ftell(fe); int nshipped=0;
        for(int i=0;i<EN_NSH;i++){ int w=0,h=0; uint8_t*sp=load_shape(dir,"END.SHP",i,&w,&h);
          if(sp&&w>0&&h>0){ if(i==0){ long np=(long)w*h; for(long k=0;k<np;k++) if(sp[k]==0) sp[k]=U6SHAPE_TRANSPARENT; }
            be16(fe,(unsigned)w); be16(fe,(unsigned)h); fwrite(sp,1,(size_t)w*h,fe); nshipped++; }
          else { be16(fe,0); be16(fe,0); }
          free(sp); }
        static char el[EN_MAX][EN_LEN]; static char en[30][16]; int nnum=0; int nl=extract_ending(dir,el,en,&nnum);
        fputc(nl,fe); for(int q=0;q<nl;q++){ int L=(int)strlen(el[q]); be16(fe,(unsigned)L); fwrite(el[q],1,(size_t)L,fe); }
        fputc(nnum,fe); for(int q=0;q<nnum;q++){ int L=(int)strlen(en[q]); be16(fe,(unsigned)L); fwrite(en[q],1,(size_t)L,fe); }
        printf("ending: endpal + %d/%d END.SHP shapes + %d text lines + %d number words (%ld bytes)\n", nshipped, EN_NSH, nl, nnum, ftell(fe)-epre); }
      /* the front end's mouse pointer: INTRO.PTR's first (the game's are the core pack's U6PT) */
      FE_SEC(FES_CURSOR);
      fputc(ptw,fe); fputc(pth,fe); fputc(pthx,fe); fputc(pthy,fe); fwrite(ptpix,1,(size_t)ptw*pth,fe); free(ptpix);
      FE_SEC(FES_PLINE);                       /* the ST conversation's portrait line colours (portlines.h) */
      build_portrait_lines(fe, dir, paper, palb);
    }   /* end front-end/intro art block */
    if(fe && fe!=f){                              /* close the section directory + the file */
        { long _p=ftell(fe); if(fe_cur>=0) fe_sec_len[fe_cur]=_p-fe_sec_off[fe_cur]; }
        fseek(fe, fe_dir_pos, SEEK_SET); fputc(FES_N,fe);
        for(int i=0;i<FES_N;i++){ fputc(i,fe); be32(fe,(unsigned long)fe_sec_off[i]); be32(fe,(unsigned long)fe_sec_len[i]); }
        fseek(fe, 0, SEEK_END);
        long biggest=0; for(int i=0;i<FES_N;i++) if(fe_sec_len[i]>biggest) biggest=fe_sec_len[i];
        long g_common=0,g_intro=0,g_cg=0;
        for(int i=0;i<FES_N;i++){ if(FEG_COMMON&(1u<<i)) g_common+=fe_sec_len[i]; if(FEG_INTRO&(1u<<i)) g_intro+=fe_sec_len[i]; if(FEG_CHARGEN&(1u<<i)) g_cg+=fe_sec_len[i]; }
        printf("U6FE.PAK: %ld KB total; groups common %ld KB / intro %ld KB / chargen %ld KB; largest section %ld KB\n",
               ftell(fe)/1024, g_common/1024, g_intro/1024, g_cg/1024, biggest/1024);
        fclose(fe); }
    #undef FE_SEC

    long o_lowcolor = ftell(f);   /* footprint: front-end/intro art ends here, low-colour starts */
    printf("footprint: core+gameplay %ld KB | front-end/intro art %ld KB (U6WU..U6WV)\n",
           o_frontend/1024, (o_lowcolor-o_frontend)/1024);
    cv_step("Colour tables");
    /* LOW-COLOUR ST palette + 256->16 LUT (U6WW): appended LAST so older loaders (which stop
     * at EOF) are unaffected, and guarded by a "U6WW" magic so the reader detects desync.
     * [4 "U6WW"][16 x {u8 r,u8 g,u8 b} ST 3-bit levels][256 x u8 lut]. The shifter backend
     * (rdr_st) consumes it; TT/Falcon/vcard ignore it (they show all 256 VGA colours). */
    /* STE 4-bit companion palettes (hoisted so U6WS can emit them after U6WY/U6WZ): band 0 = the game
     * 4-bit palette; band 1 = the command bar 4-bit; conv4 = the per-portrait 4-bit palettes. */
    static uint8_t bpal4[2*48]; static uint8_t g_conv4[256*48]; int g_nconv4=0;
    { uint8_t *pal_lvl=g_lc_pal, *lut=g_lc_lut;   /* computed once above (also shipped in U6FE) */
      fwrite("U6WW",1,4,f); fwrite(pal_lvl,1,48,f); fwrite(lut,1,256,f);

      /* BAND-RASTER low-colour (U6WX): >16 on-screen colours on the ST via a Timer-B palette split
       * (docs/design/palette_lowcolor.md). 2 horizontal bands: band 0 (rows 0..181, map+panel+status)
       * = the scene-neutral global 16 above; band 1 (command bar) = a 16 tuned to the
       * command icons + parchment. SCENE-NEUTRAL (band 1's content is identical in every scene).
       * [4 "U6WX"][u8 nb][nb u8 y0][nb*48 pal 3-bit levels][nb*256 lut]. */
      { static uint8_t bpal[2*48], blut[2*256]; uint8_t y0[2]={0,(uint8_t)CB_Y(u6)};
        memcpy(bpal, pal_lvl, 48); memcpy(blut, lut, 256);            /* band 0 = the U6WW map palette */
        memcpy(bpal4, g_lc_pal4, 48);                                 /* band 0 4-bit = the game 4-bit  */
        memcpy(bpal+48, cb_pal, 48); memcpy(bpal4+48, cb_pal4, 48); memcpy(blut+256, cb_lut, 256);  /* band 1 = command bar (3+4-bit) */
        if(u6){ cb_keep(0x31,bpal+48,bpal4+48,blut+256,pal_lvl,g_lc_pal4,lut); cb_keep(0x48,bpal+48,bpal4+48,blut+256,pal_lvl,g_lc_pal4,lut); }
        fwrite("U6WX",1,4,f); fputc(2,f); fwrite(y0,1,2,f); fwrite(bpal,1,2*48,f); fwrite(blut,1,2*256,f); } }

    /* per-portrait CONVERSATION palettes (U6WY): the ST swaps to one while an NPC's portrait is up.
     * MUST precede U6WZ — the engine parses WW, WX, WY, WZ, WS in that order. Also fills g_conv4. */
    cv_step("Portrait palettes");
    if(!u6){ fwrite("U6WY",1,4,f); be16(f,0); }      /* SE/MD: no per-portrait palettes yet */
    else { long prbn=0; uint8_t *prb = slurp_path("refdata/dos/u6/PORTRAIT.B", NULL, &prbn);   /* full set for U6WY conv palettes */
      if(!prb){ char pbp[1100]; snprintf(pbp,sizeof pbp,"%s/PORTRAIT.B",dir); prb=slurp_path(pbp,NULL,&prbn); }
      pra = slurp(dir,"PORTRAIT.A",&prn);
      build_conv_palettes(f, paper, palb, pra, prn, prb, prbn, g_conv4, &g_nconv4);
      free(pra); free(prb); }

    /* COLOUR-CYCLING metadata (U6WZ): which reserved ST-16 slots the engine rotates each tick to
     * animate a U6PAL ramp on 16-colour hardware. The slots are identical in band 0 (the map), which
     * copies the U6WW palette. [4 "U6WZ"][u8 ncyc][ncyc x {u8 first_slot, u8 nslots}]. fire = the top
     * ST_CYC_SLOTS slots (build_lowcolor's reserve_cycle). (palette_cycling.md.) */
    { fwrite("U6WZ",1,4,f); fputc(1,f); fputc((uint8_t)(16-ST_CYC_SLOTS),f); fputc((uint8_t)ST_CYC_SLOTS,f);
      printf("lowcolor (U6WZ): 1 cycle range -> ST slots %d..%d (fire 224-231)\n", 16-ST_CYC_SLOTS, 15); }

    /* STE 4096-colour variant (U6WS): the STE has 4 bits/channel (vs the ST's 3), so it ships a
     * PARALLEL set of 16-colour palettes snapped to the finer 4-bit gamut — same centroids + LUT as
     * the 3-bit ST palettes (they share the U6WW/U6WX/U6WY LUTs), just finer intensity. The backend
     * uses these (STE register format) on an STE; the plain ST ignores U6WS. Levels are raw 0..15 (the
     * rdr_st STE rotated-LSB packing is applied at set-palette time). Order mirrors U6WW/U6WX/U6WY:
     * [4 "U6WS"][48 game4][2*48 band4][u16 nconv][nconv*48 conv4]. (docs/design/palette_lowcolor.md) */
    { fwrite("U6WS",1,4,f); fwrite(g_lc_pal4,1,48,f); fwrite(bpal4,1,2*48,f);
      be16(f,(unsigned)g_nconv4); fwrite(g_conv4,1,(size_t)g_nconv4*48,f);
      printf("lowcolor (U6WS): STE 4-bit palettes — game + 2 bands + %d conv slots\n", g_nconv4); }

    cv_step("Books");
    /* BOOK.DAT readable text (U6BK): signs / plaques / tombstones / books / scrolls. A RESIDENT core
     * section (moved out of the front-end block, which the ST FREES with U6FE — that nulled in-game
     * reading). COPYRIGHTED game text, extracted at build time, NEVER committed. Engine indexes by
     * (object quality - 1). [4 "U6BK"][u16 nbook][nbook x [u16 len][bytes]] (\n preserved). */
    { fwrite("U6BK",1,4,f); int nb=0; if(u6) nb=extract_books(dir, f); else if(marker==U6LZC_COMP_MD) nb=extract_books_lzc(dir,"MDTEXT.LZC",marker,f); else be16(f,0);
      printf("books: %d %s entries (U6BK, resident core section)\n", nb, marker==U6LZC_COMP_MD?"MDTEXT.LZC":"BOOK.DAT"); }
    /* the spellbook page (U6WN, background.md), resident: [4 "U6WN"][144*82 indices]; only U6 has one */
    { char np[512]; snprintf(np,sizeof np,"%s/NEWMAGIC.BMP",dir); FILE *t=fopen(np,"rb");
      if(t){ fclose(t); long nn; uint8_t *nc=slurp(dir,"NEWMAGIC.BMP",&nn);
        int32_t nu=u6lzw_unpacked_size(nc,(int32_t)nn); uint8_t *nd=malloc((size_t)nu);
        u6lzw_decompress(nc,(int32_t)nn,nd,nu); free(nc);
        if((nd[0]|(nd[1]<<8))==144 && (nd[2]|(nd[3]<<8))==82){ fwrite("U6WN",1,4,f); fwrite(nd+4,1,144*82,f); }
        free(nd); } }
    /* the mouse pointers (rules/u6_screen.md §6, formats/cursor.md): the plain arrow, the cross, and the eight arrows a
     * step's way. [4 "U6PT"][u8 n] + n x [u8 w][u8 h][u8 hotx][u8 hoty][w*h], 255 = transparent */
    if(u6){ fwrite("U6PT",1,4,f); long np=ftell(f); int n=0; fputc(0,f);
        for(int i=0;i<10;i++){ int w=0,h=0,hx=0,hy=0; uint8_t *sp=load_shape_hot(dir,gp->cursor,i,&w,&h,&hx,&hy);
            if(!sp||w<=0||h<=0||w>32||h>32){ free(sp); break; }
            fputc(w,f); fputc(h,f); fputc(hx,f); fputc(hy,f); fwrite(sp,1,(size_t)w*h,f); free(sp); n++; }
        long e=ftell(f); fseek(f,np,SEEK_SET); fputc(n,f); fseek(f,e,SEEK_SET);
        printf("pointers: %d of %s\n", n, gp->cursor); }
    /* MD's sky strips and command levers (rules/md_screen.md §3, §6), resident: MDSCREEN item 2's shapes 2-3 and 0-1.
     * [4 "MDSK"][u16 sw][u16 sh][strip 2][strip 3][u16 lw][u16 lh][lever down][lever up] */
    if(marker==U6LZC_COMP_MD){ static uint8_t sk[2][302*11], lv[2][12*24]; int sw=0,sh=0,sw2=0,sh2=0,lw=0,lh=0,lw2=0,lh2=0;
        lzc_shape(dir,"MDSCREEN.LZC",marker,2,2,&sw,&sh,sk[0],(int32_t)sizeof sk[0]); lzc_shape(dir,"MDSCREEN.LZC",marker,2,3,&sw2,&sh2,sk[1],(int32_t)sizeof sk[1]);
        lzc_shape(dir,"MDSCREEN.LZC",marker,2,0,&lw,&lh,lv[0],(int32_t)sizeof lv[0]); lzc_shape(dir,"MDSCREEN.LZC",marker,2,1,&lw2,&lh2,lv[1],(int32_t)sizeof lv[1]);
        if(sw==302&&sh==11&&sw2==sw&&sh2==sh&&lw==12&&lh==24&&lw2==lw&&lh2==lh){
            fwrite("MDSK",1,4,f); be16(f,(unsigned)sw); be16(f,(unsigned)sh); fwrite(sk,1,sizeof sk,f);
            be16(f,(unsigned)lw); be16(f,(unsigned)lh); fwrite(lv,1,sizeof lv,f);
            printf("MDSK: the sky strips and levers (%u B)\n",(unsigned)(sizeof sk+sizeof lv)); }
        else printf("MDSCREEN.LZC item 2: unexpected shapes (%dx%d %dx%d %dx%d)\n",sw,sh,sw2,sh2,lw,lh); }
    /* SE/MD: the portrait bank (CFAC, face(actor N) = slot N-1) and each NPC's name and look text
     * (CTLK), magic-guarded after everything else (portraits.md, converse.md §6b) */
    if(!u6){ long tail=ftell(f);                     /* the library tail: a 4 MB machine reads it on demand (memory_streaming.md) */
             cv_step("Portraits"); if(gp->faces) convert_faces(dir, gp->faces, marker, f);
             if(marker==U6LZC_COMP_SE) convert_bkgrnd(dir, marker, f);
             if(marker==U6LZC_COMP_MD) convert_mdbkg(dir, marker, f);
             cv_step("Conversation art"); if(gp->talk){ convert_talk(dir, gp->talk, marker, f); convert_talk_scripts(dir, gp->talk, marker, f); }   /* SE and MD: their scripts run (converse.md §6e) */
             if(marker==U6LZC_COMP_SE){ convert_sefe(dir, marker, f);        /* the front end's art, then the scenes': never read with the tail */
                 convert_midgame(dir, marker, f); }   /* (rules/se_scenes.md §4) */
             if(marker==U6LZC_COMP_MD){ convert_mdfe(dir, marker, f); convert_mdmid(dir, marker, f); }   /* (md_front_end.md) */
             be32(f,(unsigned long)tail); fwrite("CLIB",1,4,f); }   /* footer: [u32 tail offset]["CLIB"] */
    fclose(f);
    cv_step("ST tiles");                              /* the ST's 4-bit tiles: the last tail, after the library */
    if (!append_tpk4(out)) { printf("cannot add the ST tiles to %s\n", out); return 2; }

    printf("demo NPC %d script = %d bytes; %d actors w/ tiles, SCHEDULE %ld bytes; "
           "look %d bytes, %d/1024 gettable; cursor %dx%d hot(%d,%d)\n",
           DEMO_NPC, scr?scr_len:0, nact_ok, (schd?scn:0), look_len, ngettable,
           cw, ch, chx, chy);
    printf("stats: party=%d [", nparty);
    for (int i=0;i<nparty;i++) printf("%s%d(hp%d)", i?",":"", party[i], achp[party[i]]);
    printf("]  avatar hp/str/dex/int=%d/%d/%d/%d mana=%d\n", achp[1],astr[1],adex[1],aint[1],amana[1]);
    printf("animdata: %d animated tiles%s; %d frame-animated objects\n",
           nanim, (adat&&adn>=194)?"":" (ANIMDATA missing!)", nobjanim);

    int npass=0; for(int i=0;i<256;i++) npass+=passable[i];
    printf("wrote %s: start(%d,%d) %d tiles, %d surface objects, %d/256 passable, "
           "+paper(320x200) +%d portraits\n",
           out, startx, starty, NTILES, nsurf, npass, NPORT);
    shp_flush();
    free(fepal); free(palb); free(font); free(adat); free(cpix); free(paperd); free(schd); free(scr);
    return 0;
}
