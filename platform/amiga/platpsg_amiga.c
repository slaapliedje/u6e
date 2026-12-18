// SPDX-License-Identifier: GPL-2.0-or-later
/* platpsg_amiga.c — the YM2149 PSG layer on Paula: the twin of platform/platpsg.c (platpsg.h for the contract;
 * docs/design/amiga_port.md step 4). The callers write YM registers (the ST tunes player, engine/sttune.c) or
 * ask for notes (the PSG sequencer, the sound effects on voice C); this file keeps the register file the chip
 * would hold and turns each voice into a Paula channel that plays a looped waveform:
 *
 *   voice A -> AUD0 (left), voice B -> AUD1 (right), voice C -> AUD2 + AUD3 (both sides: the effects' voice is
 *   centred). While a DMA-sound song plays, AUD0/AUD1 are its (platdma_amiga.c); voices A and B are then held
 *   silent, which costs nothing, since the game never runs PSG music and a DMA song together; the effects use C.
 *
 *   tone : a square wave of N samples a cycle (N = 64, 32 ... 2; +127 then -127). The YM tone is 2 MHz / 16 / TP
 *          Hz; an N-sample loop at Paula period P plays clock / NP Hz, so P = 2 TP * clock / 250000 / N (28.4 TP / N
 *          on PAL). The longest N whose P stays at 256 or more is taken (pitch within 0.2%): the loop restarts every
 *          cycle, not every two samples, so a long note is one steady DMA loop.
 *   noise: 2048 samples of a 17-bit LFSR (+-127), one sample per YM noise step: 2 MHz / 16 / NP steps a second,
 *          so P = NP * clock / 125000 (28.4 NP). Tone and noise together (the YM's AND) play as the noise.
 *   level: the YM's 16 levels (about 3 dB a step) as Paula volumes 0-64. The hardware envelope (level bit 4)
 *          is not emulated, it plays at level 15: no caller uses it (st_music.md: U6's ST song never sets it).
 *   Paula's lowest period with DMA is 124 colour clocks; shorter ones are held there (tones above 14 kHz).
 *
 * Paula registers (Hardware Reference Manual, audio chapter; $DFF0A0 + 16 n): LC (pointer), LEN (words), PER,
 * VOL (0-64); DMACON $096 (AUDnEN); ADKCON $09E (no channel modulates another). A new pointer is taken at the
 * end of the loop playing: one cycle of the square at most, so a new note lands at the old one's next cycle, as on
 * the YM; going to or from the noise restarts the channel at once (DMA off, then on once Paula has seen it off:
 * two sample periods, timed on the beam, VHPOSR $006).
 * Callers run at interrupt level (the music tick) and in the main program (the effects, init, silence); the
 * main program's calls are wrapped in Disable()/Enable(), as the Atari's are masked to IPL 7. */
#include "platpsg.h"
#include "psgperiod.h"
#include "amiga_sys.h"

#include <exec/types.h>
#include <exec/memory.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <proto/exec.h>
#include <stdlib.h>
#include <stdint.h>

#define CUSTOM ((volatile struct Custom *)0xDFF000)
#define NOISE_LEN 2048
#define SQ_BYTES  126            /* the squares of 64, 32, 16, 8, 4 and 2 samples, end to end; then the noise */
#define PER_MIN 124

static const UBYTE VOLTAB[16] = { 0, 1, 1, 1, 1, 2, 3, 4, 6, 8, 11, 16, 23, 32, 45, 64 };

static BYTE  *s_wave;            /* chip RAM: the squares (SQ_BYTES), then the noise */
static ULONG  s_tone_k, s_noise_k;   /* Paula periods per YM tone / noise period, x 4096 (32 bits hold 4095 x k) */
static UBYTE  s_chip[16];        /* what the chip would hold */
static UBYTE  s_shadow[16];      /* the music's last value of each register */
static volatile UBYTE s_fx_lock; /* voice C lent to an effect */
static UBYTE  s_fx_r7c = 0x24;   /* the effect's voice C bits of R7 */
static UBYTE  s_tone_off = 0x07; /* plat_psg_voice's R7 tone bits, as platpsg.c */
static unsigned s_gen_seen;

typedef struct { const BYTE *wave; UWORD len, per, vol; UBYTE on, resync; } chan_t;
static chan_t s_ch[3];           /* per voice (voice C drives AUD2 and AUD3 together) */
static const UWORD VMASK[3] = { DMAF_AUD0, DMAF_AUD1, DMAF_AUD2 | DMAF_AUD3 };

static void wait_lines(int n)
{
    UBYTE l = (UBYTE)(CUSTOM->vhposr >> 8);
    while (n > 0) { UBYTE m = (UBYTE)(CUSTOM->vhposr >> 8); if (m != l) { l = m; n--; } }
}

static void chan_regs(int v, const BYTE *wave, UWORD len, UWORD per, UWORD vol)
{
    for (int c = 0; c < 4; c++) if (VMASK[v] & (1u << c)) {
        CUSTOM->aud[c].ac_ptr = (UWORD *)wave; CUSTOM->aud[c].ac_len = len;
        CUSTOM->aud[c].ac_per = per;           CUSTOM->aud[c].ac_vol = vol; }
}

/* voice v from the register file -> its Paula channel(s); writes only what changed */
static void voice_update(int v)
{
    chan_t *ch = &s_ch[v];
    if (v < 2) {
        if (s_gen_seen != amiga_paula_gen01) { s_gen_seen = amiga_paula_gen01; s_ch[0].on = s_ch[1].on = 0; }
        if (amiga_paula_dma01) { ch->on = 0; return; }
    }
    UBYTE r7 = s_chip[7], lv = s_chip[8 + v];
    UWORD vol = (lv & 0x10) ? 64 : VOLTAB[lv & 15];
    int tone = !(r7 & (1 << v)), noise = !(r7 & (8 << v));
    if (!tone && !noise) vol = 0;
    const BYTE *wave; UWORD len; ULONG per;
    if (noise) {
        ULONG np = s_chip[6] & 31; if (!np) np = 1;
        wave = s_wave + SQ_BYTES; len = NOISE_LEN / 2; per = (np * s_noise_k + 2048) >> 12;
    } else {
        ULONG tp = (ULONG)s_chip[2 * v] | ((ULONG)(s_chip[2 * v + 1] & 15) << 8); if (!tp) tp = 1;
        ULONG q = tp * s_tone_k * 2;                  /* x 4096: the period of a 1-sample cycle */
        int n = 64, at = 0;
        while (n > 2 && (q / (ULONG)n) < (256UL << 12)) { at += n; n >>= 1; }
        wave = s_wave + at; len = (UWORD)(n / 2); per = (q / (ULONG)n + 2048) >> 12;
    }
    if (per < PER_MIN) per = PER_MIN;
    if (per > 65535) per = 65535;
    if (!vol) {                                       /* silent: the volume only; the loop keeps running */
        if (ch->on && ch->vol) { ch->vol = 0; chan_regs(v, ch->wave, ch->len, ch->per, 0); }
        return;
    }
    if (!ch->on || ch->resync) {                      /* (re)start the channel(s): voice C's two start as one */
        CUSTOM->dmacon = VMASK[v];
        wait_lines(ch->on ? (int)((2UL * ch->per) / 227) + 2 : 2);
        ch->resync = 0;
        chan_regs(v, wave, len, (UWORD)per, vol);
        CUSTOM->dmacon = (UWORD)(DMAF_SETCLR | DMAF_MASTER | VMASK[v]);
    } else if (wave != ch->wave) {
        if ((ch->wave == s_wave + SQ_BYTES) != (wave == s_wave + SQ_BYTES)) {   /* to or from the noise: restart now */
            CUSTOM->dmacon = VMASK[v];
            wait_lines((int)((2UL * ch->per) / 227) + 2);   /* (noise <= 880, square <= 1816: a millisecond) */
            chan_regs(v, wave, len, (UWORD)per, vol);
            CUSTOM->dmacon = (UWORD)(DMAF_SETCLR | DMAF_MASTER | VMASK[v]);
        } else chan_regs(v, wave, len, (UWORD)per, vol);   /* square to square: taken at the end of this cycle */
    } else {
        for (int c = 0; c < 4; c++) if (VMASK[v] & (1u << c)) {
            if (ch->per != per) CUSTOM->aud[c].ac_per = (UWORD)per;
            if (ch->vol != vol) CUSTOM->aud[c].ac_vol = vol; }
    }
    ch->wave = wave; ch->len = len; ch->per = (UWORD)per; ch->vol = vol; ch->on = 1;
}

static void chip_write(int reg, int val)
{
    reg &= 15; s_chip[reg] = (UBYTE)val;
    if (reg <= 1) voice_update(0);
    else if (reg <= 3) voice_update(1);
    else if (reg <= 5) voice_update(2);
    else if (reg == 6 || reg == 7) { voice_update(0); voice_update(1); voice_update(2); }
    else if (reg <= 10) voice_update(reg - 8);
}

static void psg_off(void)
{
    CUSTOM->dmacon = (UWORD)(DMAF_AUD2 | DMAF_AUD3 | (amiga_paula_dma01 ? 0 : DMAF_AUD0 | DMAF_AUD1));
    for (int c = 0; c < 4; c++) if (c >= 2 || !amiga_paula_dma01) CUSTOM->aud[c].ac_vol = 0;
    if (s_wave) { FreeMem(s_wave, SQ_BYTES + NOISE_LEN); s_wave = 0; }   /* its channels stopped above */
}

static int psg_ready(void)
{
    if (s_wave) return 1;
    s_wave = (BYTE *)AllocMem(SQ_BYTES + NOISE_LEN, MEMF_CHIP);     /* Paula reads chip RAM only */
    if (!s_wave) return 0;
    for (int n = 64, at = 0; n >= 2; at += n, n >>= 1)
        for (int i = 0; i < n; i++) s_wave[at + i] = i < n / 2 ? 127 : -127;
    ULONG lfsr = 1;
    for (int i = 0; i < NOISE_LEN; i++) {                       /* 17 bits, taps 17 and 14 (the YM's) */
        ULONG b = ((lfsr >> 0) ^ (lfsr >> 3)) & 1; lfsr = (lfsr >> 1) | (b << 16);
        s_wave[SQ_BYTES + i] = (lfsr & 1) ? 127 : -127; }
    s_tone_k = (ULONG)(((uint64_t)amiga_paula_hz() << 12) / 250000);     /* 14.19 x 4096 on PAL */
    s_noise_k = s_tone_k * 2;
    atexit(psg_off);
    return 1;
}

/* ---- the music's side (interrupt level), as platpsg.c ---- */
static void psg_write(int reg, int val)
{
    reg &= 15; s_shadow[reg] = (UBYTE)val;
    if (s_fx_lock) {
        if (reg == 4 || reg == 5 || reg == 10) return;
        if (reg == 7) val = (val & ~0x24) | s_fx_r7c;
    }
    chip_write(reg, val);
}
void plat_psg_write(int reg, int val) { if (s_wave) psg_write(reg, val); }
int  plat_psg_read(int reg)
{
    reg &= 15;
    if (s_fx_lock && (reg == 4 || reg == 5 || reg == 10 || reg == 7)) return s_shadow[reg];
    return s_chip[reg];
}

/* ---- the effect's side (main program) ---- */
void plat_psg_fx_begin(void)
{
    if (!s_wave) return;
    Disable();
    if (!s_fx_lock) {
        UBYTE r7 = s_chip[7];
        s_shadow[7] = r7; s_shadow[4] = s_chip[4]; s_shadow[5] = s_chip[5]; s_shadow[10] = s_chip[10];
        s_fx_r7c = 0x20;
        s_fx_lock = 1;
        s_ch[2].resync = 1;                           /* start the effect with AUD2 and AUD3 in step (an emulator's may drift) */
        chip_write(7, (r7 & ~0x24) | s_fx_r7c);
    }
    Enable();
}
void plat_psg_fx_write(int reg, int val)
{
    if (!s_wave) return;
    Disable();
    if ((reg & 15) == 7) { s_fx_r7c = (UBYTE)(val & 0x24); val = (s_shadow[7] & ~0x24) | s_fx_r7c; }
    chip_write(reg, val);
    Enable();
}
int plat_psg_fx_read(int reg) { return s_chip[reg & 15]; }
void plat_psg_fx_end(void)
{
    if (!s_wave) return;
    Disable();
    if (s_fx_lock) {
        s_fx_lock = 0;
        chip_write(4, s_shadow[4]); chip_write(5, s_shadow[5]); chip_write(10, s_shadow[10]); chip_write(7, s_shadow[7]);
    }
    Enable();
}

/* ---- notes (as platpsg.c) ---- */
static void psg_mixer(void) { psg_write(7, 0xC0 | 0x38 | s_tone_off); }

void plat_psg_init(void)
{
    if (!psg_ready()) return;
    Disable();
    CUSTOM->adkcon = (UWORD)0x00FF;                  /* no channel modulates another */
    s_fx_lock = 0;
    s_tone_off = 0x07;
    psg_write(8, 0); psg_write(9, 0); psg_write(10, 0);
    psg_mixer();
    Enable();
}

void plat_psg_voice(int v, int midinote, int vol)
{
    if (!s_wave || v < 0 || v > 2) return;
    if (midinote < 0) midinote = 0;
    if (midinote > 127) midinote = 127;
    if (vol < 0) vol = 0;
    if (vol > 15) vol = 15;
    int p = PSG_PERIOD[midinote];
    psg_write(v * 2, p & 0xFF);
    psg_write(v * 2 + 1, (p >> 8) & 0x0F);
    psg_write(8 + v, vol);
    s_tone_off &= (UBYTE)~(1 << v);
    psg_mixer();
}

void plat_psg_tone(int v, int period, int vol)
{
    if (!s_wave || v < 0 || v > 2) return;
    if (period <= 0) { plat_psg_voice_off(v); return; }
    if (period > 4095) period = 4095;
    psg_write(v * 2, period & 0xFF); psg_write(v * 2 + 1, (period >> 8) & 0x0F);
    psg_write(8 + v, vol < 0 ? 0 : vol > 15 ? 15 : vol);
    if (s_tone_off & (1 << v)) { s_tone_off &= (UBYTE)~(1 << v); psg_mixer(); }
}

void plat_psg_volume(int v, int vol)
{
    if (!s_wave || v < 0 || v > 2) return;
    psg_write(8 + v, vol < 0 ? 0 : vol > 15 ? 15 : vol);
}

void plat_psg_voice_off(int v)
{
    if (!s_wave || v < 0 || v > 2) return;
    psg_write(8 + v, 0);
    s_tone_off |= (UBYTE)(1 << v);
    psg_mixer();
}

void plat_psg_silence(void)
{
    if (!s_wave) return;
    Disable();
    s_fx_lock = 0;
    psg_write(8, 0); psg_write(9, 0); psg_write(10, 0);
    s_tone_off = 0x07;
    psg_mixer();
    Enable();
}
