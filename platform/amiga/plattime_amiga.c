// SPDX-License-Identifier: GPL-2.0-or-later
/* plattime_amiga.c — timing on the Amiga: the twin of platform/plattime.c (docs/design/amiga_port.md).
 *
 * OS calls and hardware (named for verification):
 *   timer.device ReadEClock (-60): the E clock, a 64-bit count at 709379 Hz (PAL) / 715909 Hz (NTSC);
 *     the 200 Hz tick the game paces itself by is derived from it, as the Atari reads _hz_200.
 *   graphics.library WaitTOF (-270): wait for the next vertical blank (XBIOS Vsync on the Atari).
 *   dos.library DateStamp (-192): the wall clock, days since 1 January 1978.
 *   ciab.resource AddICRVector (-6) / AbleICR (-18) / RemICRVector (-12): CIA-B timer A (or B when A
 *     is taken) as the steady music tick, the Atari's MFP Timer A. Its registers at $BFD400/$BFD500
 *     (timer A) or $BFD600/$BFD700 (timer B), control at $BFDE00 / $BFDF00; the timer counts E clocks.
 *   exec Cause (-180): the CIA interrupt only Causes a software interrupt, and the music tick runs
 *     there, so a long tick never holds off the level 3-5 interrupts (display, sound, disk). A tick
 *     that overruns the next one is skipped, never nested, as on the Atari.
 * When neither CIA-B timer is free, the tick runs from the VERTB server, hz/50 times a frame. */
#include "plattime.h"
#include "amiga_sys.h"

#include <exec/interrupts.h>
#include <hardware/cia.h>
#include <hardware/intbits.h>
#include <resources/cia.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <proto/cia.h>
#include <proto/graphics.h>
#include <proto/dos.h>
#include <stdlib.h>

#define CIAB ((volatile struct CIA *)0xBFD000)

void (* volatile g_timer_cb)(void);
static volatile UBYTE s_busy;
static struct Library *s_ciab;
static struct Interrupt s_cia_int, s_soft;
static int s_cia_bit = -1;              /* CIAICRB_TA / CIAICRB_TB once ours, -1 none, -2 none free */
static volatile int s_vbl_hz, s_vbl_acc;  /* the VERTB fallback */

static void run_tick(void)
{
    if (s_busy) return;
    s_busy = 1;
    void (*cb)(void) = g_timer_cb;
    if (cb) cb();
    s_busy = 0;
}

static void soft_code(void) { run_tick(); }
static void cia_code(void)  { Cause(&s_soft); }

static void vbl_tick(void)
{
    int hz = s_vbl_hz;
    if (!hz) return;
    int frame = GfxBase && (GfxBase->DisplayFlags & PAL) ? 50 : 60;
    s_vbl_acc += hz;
    while (s_vbl_acc >= frame) { s_vbl_acc -= frame; run_tick(); }
}

static void cia_release(void)
{
    if (s_cia_bit < 0) return;
    AbleICR(s_ciab, 1L << s_cia_bit);                               /* disable (no SETCLR) */
    if (s_cia_bit == CIAICRB_TA) CIAB->ciacra &= (UBYTE)~CIACRAF_START;
    else                         CIAB->ciacrb &= (UBYTE)~CIACRBF_START;
    RemICRVector(s_ciab, s_cia_bit, &s_cia_int);
    s_cia_bit = -1;
}

static int cia_claim(void)
{
    if (s_cia_bit >= 0) return 1;
    if (s_cia_bit == -2) return 0;
    s_ciab = (struct Library *)OpenResource((CONST_STRPTR)CIABNAME);
    if (!s_ciab) { s_cia_bit = -2; return 0; }
    s_soft.is_Node.ln_Type = NT_INTERRUPT; s_soft.is_Node.ln_Pri = 0;
    s_soft.is_Node.ln_Name = (char *)"u6e music tick";
    s_soft.is_Code = (void (*)())soft_code;
    s_cia_int.is_Node.ln_Type = NT_INTERRUPT; s_cia_int.is_Node.ln_Pri = 0;
    s_cia_int.is_Node.ln_Name = (char *)"u6e music timer";
    s_cia_int.is_Code = (void (*)())cia_code;
    if (!AddICRVector(s_ciab, CIAICRB_TA, &s_cia_int))      s_cia_bit = CIAICRB_TA;
    else if (!AddICRVector(s_ciab, CIAICRB_TB, &s_cia_int)) s_cia_bit = CIAICRB_TB;
    else { s_cia_bit = -2; return 0; }
    atexit(cia_release);
    return 1;
}

int plat_timer_start(void (*cb)(void), int hz)
{
    if (hz < 48)  hz = 48;
    if (hz > 250) hz = 250;
    g_timer_cb = cb;
    if (!cia_claim()) {
        s_vbl_acc = 0; s_vbl_hz = hz;
        amiga_vbl_hook_add(vbl_tick);
        return 1;
    }
    ULONG period = (g_amiga_eclock_hz + (ULONG)hz / 2) / (ULONG)hz;
    if (period > 65535) period = 65535;
    if (s_cia_bit == CIAICRB_TA) {
        CIAB->ciacra &= (UBYTE)~CIACRAF_START;
        CIAB->ciatalo = (UBYTE)period; CIAB->ciatahi = (UBYTE)(period >> 8);
        CIAB->ciacra = (UBYTE)((CIAB->ciacra & (CIACRAF_SPMODE | CIACRAF_TODIN)) | CIACRAF_LOAD | CIACRAF_START);
    } else {
        CIAB->ciacrb &= (UBYTE)~CIACRBF_START;
        CIAB->ciatblo = (UBYTE)period; CIAB->ciatbhi = (UBYTE)(period >> 8);
        CIAB->ciacrb = (UBYTE)((CIAB->ciacrb & CIACRBF_ALARM) | CIACRBF_LOAD | CIACRBF_START);
    }
    AbleICR(s_ciab, CIAICRF_SETCLR | (1L << s_cia_bit));
    return 1;
}

void plat_timer_stop(void)
{
    if (s_cia_bit >= 0) {
        AbleICR(s_ciab, 1L << s_cia_bit);
        if (s_cia_bit == CIAICRB_TA) CIAB->ciacra &= (UBYTE)~CIACRAF_START;
        else                         CIAB->ciacrb &= (UBYTE)~CIACRBF_START;
    }
    s_vbl_hz = 0;
    amiga_vbl_hook_remove(vbl_tick);
    g_timer_cb = 0;
}

/* The 200 Hz count is E clocks * 200 / f. A 64-bit division is a long libgcc routine on a 68000 (a 68020 has
 * DIVU.L), and the game reads the clock often, so the count runs from a base that moves on in whole seconds:
 * what is left is under a second of E clocks (< 2^20), and rest * 200 / f is 32-bit work. The base changes under
 * exec Disable (-120) / Enable (-126); a read that meets a change (its sequence number moved) does the sum the
 * long way, as before. */
static volatile ULONG s_seq;
static ULONG s_base_hi, s_base_lo, s_base_ticks, s_base_f;

uint32_t plat_ticks_200hz(void)
{
    struct EClockVal ev;
    ULONG f = ReadEClock(&ev);
    if (!f) return 0;
    ULONG q = s_seq, bh = s_base_hi, bl = s_base_lo, bt = s_base_ticks, bf = s_base_f;
    ULONG dl = ev.ev_lo - bl, dh = ev.ev_hi - bh - (ev.ev_lo < bl ? 1u : 0u);
    if (q == s_seq && bf == f && dh == 0 && dl < f) return bt + dl * 200u / f;
    uint64_t e = ((uint64_t)ev.ev_hi << 32) | ev.ev_lo, sec = e / f;      /* first read, or a second has gone */
    uint32_t ticks = (uint32_t)(sec * 200u) + (uint32_t)(e - sec * f) * 200u / f;
    if (q == s_seq) {
        uint64_t b = sec * f;
        Disable();
        s_seq = q + 1; s_base_hi = (ULONG)(b >> 32); s_base_lo = (ULONG)b; s_base_ticks = (ULONG)(sec * 200u); s_base_f = f;
        Enable();
    }
    return ticks;
}

void plat_date(int *year, int *month, int *day, int *hour, int *minute)
{
    static const UBYTE ml[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    struct DateStamp ds;
    DateStamp(&ds);
    long days = ds.ds_Days;
    int y = 1978, m = 0;
    for (;;) {
        int n = (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365;
        if (days < n) break;
        days -= n; y++;
    }
    int leap = (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    for (; m < 11; m++) { int n = ml[m] + (m == 1 && leap); if (days < n) break; days -= n; }
    if (year)   *year   = y;
    if (month)  *month  = m + 1;
    if (day)    *day    = (int)days + 1;
    if (hour)   *hour   = (int)(ds.ds_Minute / 60);
    if (minute) *minute = (int)(ds.ds_Minute % 60);
}

uint32_t plat_vbl_count(void) { return g_amiga_vbl; }
uint32_t plat_ticks_ms(void)  { return plat_ticks_200hz() * 5u; }
void     plat_wait_vbl(void)  { WaitTOF(); }
int      plat_refresh_hz(void){ return GfxBase && (GfxBase->DisplayFlags & PAL) ? 50 : 60; }
void     plat_time_init(void) { }
