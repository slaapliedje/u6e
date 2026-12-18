// SPDX-License-Identifier: GPL-2.0-or-later
/* platdma_amiga.c — the "DMA sound" layer on Paula: the twin of platform/platdma.c (platdma.h for the
 * contract; docs/design/amiga_port.md step 4). The host-rendered songs (U6PC, signed 8-bit mono) stream
 * into a ring in chip RAM that Paula loops; the effects (U6FX) are mixed into the ring just ahead of the
 * play position, exactly as on the Atari. Everything but the hardware is the Atari file's logic, kept in
 * step with it by hand: the ring refill, the resident song cache, the effect voices and the fade.
 *
 * Paula (Amiga Hardware Reference Manual, audio chapter; custom chips at $DFF000):
 *   AUD0 and AUD1 ($0A0/$0B0: LC, LEN in words, PER, VOL 0..64) both play the SAME ring, so the mono song
 *   is centred (Paula hard-pans 0/3 left, 1/2 right). They start in ONE write to DMACON ($096: SETCLR |
 *   DMAEN | AUD0EN | AUD1EN) so they run in lockstep; Paula reloads LC/LEN at the end by itself, a ring.
 *   ADKCON ($09E) clears the modulation bits first; the audio interrupts stay as the system left them.
 *   AUD2/AUD3 stay free (the PSG stand-in, later).
 *   Period = Paula clock / rate, the Paula clock being 3546895 Hz PAL / 3579545 NTSC.
 * The play position: Paula has no readable pointer, but its clock and the E clock (timer.device ReadEClock,
 * which may be called from interrupts) come from the same crystal, the Paula clock being exactly 5 E clocks.
 * So the samples played since the start are (E-clock ticks since the start) * Paula clock / (E-clock Hz *
 * period): no drift, no interrupt. The only uncertainty is the few periods between the DMACON write and
 * the first sample, far inside the effects' 25 ms lead. */
#include "platdma.h"
#include "platmem.h"
#include "platfile.h"
#include "amiga_sys.h"

#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <stdlib.h>
#include <string.h>

#define CUSTOM ((volatile struct Custom *)0xDFF000)
extern struct GfxBase *GfxBase;
extern struct Device *TimerBase;

#define RING_SIZE  32768u          /* chip RAM ring: ~2.6 s at 12517 Hz */
#define HDR_SIZE   16              /* U6PC header bytes before the PCM body */
#define PUMP_CHUNK 4096            /* refill granularity: fewer, larger disk reads */

static int       g_avail;
static uint8_t  *g_ring;
static uint32_t  g_ring_size = RING_SIZE;
static plat_file g_f = PLAT_BADFILE;
static int32_t   g_nframes, g_loop_start, g_frame_pos;
static int32_t   g_last_off;
static int       g_playing;
static int32_t   g_play_rate;
static UWORD     g_per;            /* Paula period for the song */
static ULONG     g_paula_hz;       /* Paula clock */
static uint64_t  g_e0;             /* E clock at the start */

/* ---- resident song cache (as platdma.c) ---- */
static uint8_t  *g_cache;
static uint32_t  g_cache_size, g_cache_head, g_cache_used;
#define CACHE_MAX 16
typedef struct { char name[14]; uint32_t off, len; int32_t rate, loop_start; int32_t fill; int complete; int used; } cache_ent_t;
static cache_ent_t g_cent[CACHE_MAX];
static cache_ent_t *g_ent;
static int        g_from_cache;

volatile int amiga_paula_dma01;
volatile unsigned amiga_paula_gen01;
ULONG amiga_paula_hz(void) { return (GfxBase && (GfxBase->DisplayFlags & PAL)) ? 3546895UL : 3579545UL; }

static uint64_t eclock(void)
{
    struct EClockVal ev; ReadEClock(&ev);
    return ((uint64_t)ev.ev_hi << 32) | ev.ev_lo;
}
/* samples Paula has played since the start (loops included) */
static uint32_t played(void)
{
    uint64_t de = eclock() - g_e0;
    return (uint32_t)((de * g_paula_hz) / ((uint64_t)g_amiga_eclock_hz * g_per));
}
static int32_t hw_pos(void) { return (int32_t)(played() % g_ring_size); }

static void paula_off(void)
{
    CUSTOM->dmacon = (UWORD)(DMAF_AUD0 | DMAF_AUD1);
    CUSTOM->aud[0].ac_vol = 0; CUSTOM->aud[1].ac_vol = 0;
    if (amiga_paula_dma01) { amiga_paula_dma01 = 0; amiga_paula_gen01++; }
}

void plat_dma_init(const platform_caps_t *caps)
{
    (void)caps;
    if (g_ring || !TimerBase) return;
    g_ring = (uint8_t *)plat_alloc_chip(RING_SIZE);   /* Paula reads chip RAM only */
    if (!g_ring) return;
    memset(g_ring, 0, RING_SIZE);
    g_paula_hz = amiga_paula_hz();
    atexit(paula_off);
    g_avail = 1;
}
int plat_dma_available(void) { return g_avail; }
int plat_dma_music_playing(void) { return g_playing; }

static void stream_into(int32_t dst, int32_t n)
{
    while (n > 0) {
        if (g_frame_pos >= g_nframes) {
            g_frame_pos = g_loop_start;
            if (g_ent && !g_ent->complete && g_ent->fill >= g_nframes) {
                g_ent->complete = 1; g_from_cache = 1;
                if (g_f != PLAT_BADFILE) { plat_fclose(g_f); g_f = PLAT_BADFILE; } }
        }
        int32_t file_avail = g_nframes - g_frame_pos;
        int32_t ring_avail = (int32_t)g_ring_size - dst;
        int32_t chunk = n;
        if (chunk > file_avail) chunk = file_avail;
        if (chunk > ring_avail) chunk = ring_avail;
        if (chunk <= 0) break;
        if (g_from_cache) {
            memcpy(g_ring + dst, g_cache + g_ent->off + (uint32_t)g_frame_pos, (size_t)chunk);
        } else {
            plat_fseek(g_f, HDR_SIZE + g_frame_pos, PLAT_SEEK_SET);
            plat_fread(g_f, g_ring + dst, chunk);
            if (g_ent && !g_ent->complete && g_frame_pos == g_ent->fill) {
                memcpy(g_cache + g_ent->off + (uint32_t)g_frame_pos, g_ring + dst, (size_t)chunk);
                g_ent->fill += chunk; }
        }
        g_frame_pos += chunk;
        dst += chunk; if (dst >= (int32_t)g_ring_size) dst = 0;
        n -= chunk;
    }
}

void plat_dma_music_cache_init(uint32_t bytes, int prefer_fast)
{
    if (!g_avail || g_cache || bytes < 65536u) return;
    g_cache = (uint8_t *)(prefer_fast ? plat_alloc_fast(bytes) : plat_alloc_chip(bytes));
    if (!g_cache) return;
    g_cache_size = bytes; g_cache_head = 0; g_cache_used = 0;
    for (int i = 0; i < CACHE_MAX; i++) g_cent[i].used = 0;
}
uint32_t plat_dma_music_cache_size(void) { return g_cache ? g_cache_size : 0; }
uint32_t plat_dma_music_cache_used(void) { return g_cache_used; }
int      plat_dma_music_cached(void) { return g_playing && g_from_cache; }

static int name_eq(const char *a, const char *b)
{
    for (int i = 0; i < 13; i++) { char x = a[i], y = b[i];
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 0;
        if (!x) return 1; }
    return 1;
}
static cache_ent_t *cache_find(const char *path)
{
    if (!g_cache) return 0;
    for (int i = 0; i < CACHE_MAX; i++) if (g_cent[i].used && name_eq(g_cent[i].name, path)) return &g_cent[i];
    return 0;
}
static cache_ent_t *cache_alloc(const char *path, uint32_t len)
{
    if (!g_cache || len == 0 || len > g_cache_size) return 0;
    uint32_t start = g_cache_head; if (start + len > g_cache_size) start = 0;
    uint32_t end = start + len;
    for (int i = 0; i < CACHE_MAX; i++) { cache_ent_t *e = &g_cent[i]; if (!e->used) continue;
        if (e->off < end && start < e->off + e->len) { e->used = 0; g_cache_used -= e->len; } }
    cache_ent_t *e = 0;
    for (int i = 0; i < CACHE_MAX; i++) if (!g_cent[i].used) { e = &g_cent[i]; break; }
    if (!e) { uint32_t best = 0xFFFFFFFFu;
        for (int i = 0; i < CACHE_MAX; i++) if (g_cent[i].off >= start && g_cent[i].off < best) { best = g_cent[i].off; e = &g_cent[i]; }
        if (!e) e = &g_cent[0];
        g_cache_used -= e->len; }
    { int i = 0; for (; i < 13 && path[i]; i++) e->name[i] = path[i]; e->name[i] = 0; }
    e->off = start; e->len = len; e->fill = 0; e->complete = 0; e->used = 1;
    g_cache_used += len;
    g_cache_head = (end + 15u) & ~15u; if (g_cache_head >= g_cache_size) g_cache_head = 0;
    return e;
}

static int32_t g_mix_to = -1;
int plat_dma_music_start(const char *path)
{
    if (!g_avail) return 0;
    plat_dma_music_stop();
    int32_t rate;
    g_ent = cache_find(path); g_from_cache = 0;
    if (g_ent && g_ent->complete) {
        rate = g_ent->rate; g_nframes = (int32_t)g_ent->len; g_loop_start = g_ent->loop_start;
        g_from_cache = 1;
    } else {
        g_f = plat_fopen(path, PLAT_RDONLY);
        if (g_f == PLAT_BADFILE) return 0;
        uint8_t h[HDR_SIZE];
        if (plat_fread(g_f, h, HDR_SIZE) != HDR_SIZE || h[0] != 'U' || h[1] != '6' || h[2] != 'P' || h[3] != 'C') {
            plat_fclose(g_f); g_f = PLAT_BADFILE; return 0; }
        rate         = ((int32_t)h[4] << 24) | ((int32_t)h[5] << 16) | ((int32_t)h[6] << 8) | h[7];
        g_nframes    = ((int32_t)h[8] << 24) | ((int32_t)h[9] << 16) | ((int32_t)h[10] << 8) | h[11];
        g_loop_start = ((int32_t)h[12] << 24) | ((int32_t)h[13] << 16) | ((int32_t)h[14] << 8) | h[15];
        if (g_nframes <= 0 || rate < 4000 || rate > 28000) { plat_fclose(g_f); g_f = PLAT_BADFILE; return 0; }
        if (g_loop_start < 0 || g_loop_start >= g_nframes) g_loop_start = 0;
        if (g_ent) g_ent->fill = 0;
        else g_ent = cache_alloc(path, (uint32_t)g_nframes);
        if (g_ent) { g_ent->rate = rate; g_ent->loop_start = g_loop_start; }
    }
    g_play_rate = rate;
    g_per = (UWORD)((g_paula_hz + (ULONG)rate / 2) / (ULONG)rate);

    g_frame_pos = 0;
    stream_into(0, (int32_t)g_ring_size);
    g_last_off = 0;

    paula_off();
    amiga_paula_dma01 = 1; amiga_paula_gen01++;           /* the PSG layer keeps off AUD0/AUD1 from now */
    CUSTOM->adkcon = (UWORD)0x0033;                       /* AUD0/AUD1 modulate nothing (ADKCON clear bits 0,1,4,5) */
    for (int c = 0; c < 2; c++) {
        CUSTOM->aud[c].ac_ptr = (UWORD *)g_ring;
        CUSTOM->aud[c].ac_len = (UWORD)(g_ring_size / 2);  /* words */
        CUSTOM->aud[c].ac_per = g_per;
        CUSTOM->aud[c].ac_vol = 64;
    }
    Disable();
    g_e0 = eclock();
    CUSTOM->dmacon = (UWORD)(DMAF_SETCLR | DMAF_MASTER | DMAF_AUD0 | DMAF_AUD1);
    Enable();
    g_mix_to = -1;
    g_playing = 1;
    return 1;
}

void plat_dma_music_pump(void)
{
    if (!g_playing) return;
    int32_t cur = hw_pos();
    int32_t consumed = cur - g_last_off;
    if (consumed < 0) consumed += (int32_t)g_ring_size;
    if (consumed < PUMP_CHUNK) return;
    stream_into(g_last_off, consumed);
    g_last_off += consumed; if (g_last_off >= (int32_t)g_ring_size) g_last_off -= (int32_t)g_ring_size;
}

uint32_t plat_dma_music_elapsed(void) { return g_playing ? played() : 0; }
int32_t  plat_dma_music_rate(void) { return g_play_rate; }

/* ---- sound effects mixed into the ring (platdma.h; as platdma.c) ---- */
#define FXV 8
#define FX_FADE 1024
typedef struct { const int8_t *p; int32_t n, i; int16_t handle, fade; uint16_t age; } fxv_t;
static volatile fxv_t g_fxv[FXV];
static uint8_t *g_fxbank;  static int32_t g_fxn, g_fxsongs;  static const uint8_t *g_fxdir, *g_fxscale;  static const int8_t *g_fxdata;
static int8_t   g_fxlut[256];
static uint16_t g_fx_age;
static volatile int16_t g_mgain = 256;
void plat_dma_music_gain(int g) { g_mgain = (int16_t)(g < 0 ? 0 : g > 256 ? 256 : g); }

static uint32_t be32(const uint8_t *b) { return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3]; }
int plat_dma_fx_load(const char *path)
{
    if (g_fxbank) return 1;
    if (!g_avail) return 0;
    plat_file f = plat_fopen(path, PLAT_RDONLY); if (f == PLAT_BADFILE) return 0;
    uint8_t h[16]; int32_t len = 0;
    if (plat_fread(f, h, 16) == 16 && h[0] == 'U' && h[1] == '6' && h[2] == 'F' && h[3] == 'X') {
        int32_t n = (int32_t)be32(h + 8), ns = (int32_t)be32(h + 12);
        len = plat_fsize(f);
        if (n <= 0 || n > 64 || ns < 0 || ns > 64 || len < 16 + n * 8 + ns * 2) len = 0;
        else { g_fxn = n; g_fxsongs = ns; } }
    if (len <= 0) { plat_fclose(f); return 0; }
    uint8_t *m = 0; uint32_t need = ((uint32_t)len + 15u) & ~15u;
    if (g_cache && g_cache_size >= need + 1024u * 1024u) {
        uint32_t at = g_cache_size - need;
        for (int i = 0; i < CACHE_MAX; i++) { cache_ent_t *e = &g_cent[i];
            if (e->used && e->off + e->len > at) { if (e == g_ent) { g_ent = 0; g_from_cache = 0; } e->used = 0; g_cache_used -= e->len; } }
        g_cache_size = at; if (g_cache_head >= at) g_cache_head = 0;
        m = g_cache + at; }
    else { plat_mem_info_t mi; plat_mem_get_info(&mi);
        long ff = mi.have_altram ? (long)mi.fast_size - (long)mi.fast_used : 0, cf = (long)mi.chip_size - (long)mi.chip_used;
        if ((ff > cf ? ff : cf) > (long)need + 512L * 1024L) m = (uint8_t *)plat_alloc_fast(need); }
    if (!m) { plat_fclose(f); g_fxn = 0; return 0; }
    plat_fseek(f, 0, PLAT_SEEK_SET);
    if (plat_fread(f, m, len) != len) { plat_fclose(f); g_fxn = 0; return 0; }
    plat_fclose(f);
    g_fxbank = m; g_fxdir = m + 16; g_fxscale = g_fxdir + g_fxn * 8; g_fxdata = (const int8_t *)(g_fxscale + g_fxsongs * 2);
    for (int v = 0; v < FXV; v++) g_fxv[v].p = 0;
    plat_dma_fx_song(-1);
    return 1;
}
void plat_dma_fx_song(int n)
{
    int sc = 256;
    if (g_fxbank && n >= 0 && n < g_fxsongs) sc = (g_fxscale[n * 2] << 8) | g_fxscale[n * 2 + 1];
    for (int i = 0; i < 256; i++) { int v = ((i - 128) * sc) >> 8; g_fxlut[i] = (int8_t)(v > 127 ? 127 : v < -128 ? -128 : v); }
}
int plat_dma_fx_count(void) { return g_fxbank ? (int)g_fxn : 0; }
int plat_dma_fx_sounding(void) { for (int v = 0; v < FXV; v++) if (g_fxv[v].p) return 1; return 0; }

void plat_dma_fx_play(int n, int handle)
{
    if (!g_fxbank || n < 0 || n >= g_fxn) return;
    int32_t off = (int32_t)be32(g_fxdir + n * 8), len = (int32_t)be32(g_fxdir + n * 8 + 4);
    if (len <= 0) return;
    int v = -1;
    for (int k = 0; k < FXV; k++) if (g_fxv[k].p && g_fxv[k].handle == handle) { v = k; break; }
    if (v < 0) for (int k = 0; k < FXV; k++) if (!g_fxv[k].p) { v = k; break; }
    if (v < 0) { uint16_t best = 0; for (int k = 0; k < FXV; k++) { uint16_t a = (uint16_t)(g_fx_age - g_fxv[k].age); if (a >= best) { best = a; v = k; } } }
    g_fxv[v].p = 0;
    g_fxv[v].n = len; g_fxv[v].i = 0; g_fxv[v].handle = (int16_t)handle; g_fxv[v].fade = 0; g_fxv[v].age = g_fx_age++;
    g_fxv[v].p = g_fxdata + off;
}
void plat_dma_fx_stop(int handle)
{
    for (int k = 0; k < FXV; k++) if (g_fxv[k].p && (handle < 0 || g_fxv[k].handle == handle) && !g_fxv[k].fade) g_fxv[k].fade = FX_FADE;
}

/* mix ahead of the play position, as platdma.c (called from the 240 Hz timer's soft interrupt) */
void plat_dma_fx_isr(void)
{
    int gain = g_mgain;
    if (!g_playing || (!g_fxbank && gain >= 256)) return;
    int32_t cur = hw_pos(), RS = (int32_t)g_ring_size;
    int32_t lead = g_play_rate / 40;
    int32_t ahead = g_mix_to < 0 ? -1 : g_mix_to - cur; if (ahead < 0 && g_mix_to >= 0) ahead += RS;
    if (g_mix_to < 0 || ahead > RS / 2) { g_mix_to = cur; ahead = 0; }
    int32_t cnt = lead - ahead; if (cnt <= 0) return;
    if (gain < 256) { int32_t pos = g_mix_to, left = cnt;
        while (left > 0) { int32_t run = RS - pos; if (run > left) run = left;
            int8_t *d = (int8_t *)g_ring + pos; for (int32_t j = 0; j < run; j++) d[j] = (int8_t)((d[j] * gain) >> 8);
            pos += run; if (pos >= RS) pos = 0; left -= run; } }
    for (int k = 0; k < FXV; k++) {
        volatile fxv_t *vp = &g_fxv[k]; const int8_t *p = vp->p; if (!p) continue;
        int32_t i = vp->i, n = vp->n, pos = g_mix_to, left = cnt; int fade = vp->fade;
        while (left > 0 && i < n) {
            int32_t run = RS - pos; if (run > left) run = left; if (run > n - i) run = n - i;
            int8_t *d = (int8_t *)g_ring + pos; const int8_t *s = p + i;
            const int8_t *L = g_fxlut + 128;
            if (fade) { for (int32_t j = 0; j < run && fade > 0; j++) { int x = d[j] + ((L[s[j]] * fade) >> 10); d[j] = (int8_t)(x > 127 ? 127 : x < -128 ? -128 : x); fade--; }
                        if (fade <= 0) { i = n; break; } }
            else for (int32_t j = 0; j < run; j++) { int x = d[j] + L[s[j]]; d[j] = (int8_t)(x > 127 ? 127 : x < -128 ? -128 : x); }
            i += run; pos += run; if (pos >= RS) pos = 0; left -= run; }
        if (vp->p == p) { if (i >= n) vp->p = 0; else { vp->i = i; if (vp->fade) vp->fade = (int16_t)fade; } }
    }
    g_mix_to += cnt; if (g_mix_to >= RS) g_mix_to -= RS;
}

void plat_dma_music_stop(void)
{
    for (int k = 0; k < FXV; k++) g_fxv[k].p = 0;
    g_mgain = 256;
    g_mix_to = -1;
    if (g_playing) { paula_off(); g_playing = 0; }
    if (g_f != PLAT_BADFILE) { plat_fclose(g_f); g_f = PLAT_BADFILE; }
}
