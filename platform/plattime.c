// SPDX-License-Identifier: GPL-2.0-or-later
/* plattime.c — 200Hz / VBL timing.
 *
 * TOS calls + sysvars used (named for verification):
 *   _hz_200  (0x4ba) : 200 Hz system timer counter (long).
 *   _vbclock (0x462) : VBL interrupt counter (long).
 *   Vsync()  (XBIOS 0x25) : wait for the next vertical blank.
 *   Supexec  (XBIOS 0x26) : read the protected sysvars in supervisor mode
 *                           (required under MiNT memory protection).
 */
#include "plattime.h"

#include <osbind.h>

static int g_refresh_hz = 50;   /* until measured */

static long read_hz200(void)  { return (long)*(volatile unsigned long *)0x4baL; }
static long read_vbclock(void){ return (long)*(volatile unsigned long *)0x462L; }

/* ---- MFP Timer-A periodic interrupt (for the steady music tick) --------------
 * The 68901 MFP timer is clocked at 2.4576 MHz; TACR mode 7 divides by 200 (=>
 * 12288 Hz), then the data register divides again: rate = 12288 / data. Timer A is
 * MFP interrupt channel 13 => in-service register ISRA ($FFFFFA0F) bit 5. The MFP
 * runs in software-EOI mode, so the handler clears that bit before returning. */
void (* volatile g_timer_cb)(void);
/* The handler, by hand (2026-11-25, Darklord's STacy and Mega STe video): it clears its in-service bit and drops the
 * CPU to IPL 5 BEFORE the callback runs. The callback (a music tick, ~1000-5000 cycles on an 8 MHz 68000) used to
 * run at IPL 6 with Timer A in service, which holds off every other MFP interrupt: Timer B's per-row palette
 * writes under a conversation portrait were lost for several rows, so the colours below the portrait jumped
 * about from frame to frame. Now Timer B (and the keyboard ACIA) cut in. A tick that overruns the next one is
 * skipped (g_timer_busy), never nested. The callback is C: d0-d1/a0-a1 are its scratch registers.
 * 2026-12-24: it drops to IPL 3, or to the interrupted code's level when that is higher (never below it), so the VBL
 * (IPL 4) cuts in too. At IPL 5 a tick of 8 ms that began near the end of a frame held the VBL off until the 13th
 * row of the next (Hatari's trace, Mega STe): the ST's colour bands are armed there, so for that frame the
 * top rows had the command bar's colours and the bar's own came 13 rows late. */
volatile char g_timer_busy;
extern void tima_isr(void);
__asm__(
"	.text\n"
"	.globl	_tima_isr\n"
"_tima_isr:\n"
"	move.b	#0xdf,0xfffffa0f\n"          /* clear Timer A in-service (ISRA bit 5; software EOI) */
"	tst.b	_g_timer_busy\n"            /* (no TAS: its locked cycle is unsafe on some Atari buses; IPL 6 here keeps this atomic) */
"	bne.s	9f\n"
"	st	_g_timer_busy\n"
"	movem.l	%d0-%d1/%a0-%a1,-(%sp)\n"
"	move.w	16(%sp),%d0\n"               /* the interrupted code's level (its SR, above the four registers) */
"	and.w	#0x0700,%d0\n"
"	cmp.w	#0x0300,%d0\n"
"	bcc.s	2f\n"
"	move.w	#0x0300,%d0\n"
"2:	or.w	#0x2000,%d0\n"
"	move.w	%d0,%sr\n"                   /* supervisor, at that level, at least 3: the VBL and the MFP may interrupt the tick */
"	move.l	_g_timer_cb,%a0\n"
"	cmpa.w	#0,%a0\n"
"	beq.s	1f\n"
"	jsr	(%a0)\n"
"1:	movem.l	(%sp)+,%d0-%d1/%a0-%a1\n"
"	clr.b	_g_timer_busy\n"
"9:	rte\n");

int plat_timer_start(void (*cb)(void), int hz)
{
    if (hz < 48)  hz = 48;
    if (hz > 250) hz = 250;
    g_timer_cb = cb;
    if (hz >= 200) {                 /* control 4 (/50): 49152 Hz / data, finer steps (240 -> 205 = 239.77 Hz, /4 = 59.94 Hz as below) */
        int data = (49152 + hz / 2) / hz;
        Xbtimer(0, 4, data, tima_isr);   /* XBIOS 31: Timer A, control 4 (/50), our ISR */
        return 1;
    }
    int data = (12288 + hz / 2) / hz;                     /* 12288 Hz / hz, rounded */
    if (data < 1)   data = 1;
    if (data > 255) data = 255;
    Xbtimer(0, 7, data, tima_isr);   /* XBIOS 31: Timer A, control 7 (/200), our ISR */
    return 1;
}

void plat_timer_stop(void)
{
    Xbtimer(0, 0, 0, tima_isr);      /* control 0 = stop Timer A */
    g_timer_cb = 0;
}

uint32_t plat_ticks_200hz(void) { return (uint32_t)Supexec(read_hz200); }

/* Wall-clock date/time from GEMDOS: Tgetdate() opcode $2A (bits 15-9 year-1980, 8-5 month,
 * 4-0 day) and Tgettime() opcode $2C (bits 15-11 hour, 10-5 minute, 4-0 sec/2). */
void plat_date(int *year, int *month, int *day, int *hour, int *minute)
{
    unsigned d = (unsigned)Tgetdate() & 0xffffu, t = (unsigned)Tgettime() & 0xffffu;
    if (year)   *year   = (int)(d >> 9) + 1980;
    if (month)  *month  = (int)((d >> 5) & 0x0f);
    if (day)    *day    = (int)(d & 0x1f);
    if (hour)   *hour   = (int)(t >> 11);
    if (minute) *minute = (int)((t >> 5) & 0x3f);
}
uint32_t plat_vbl_count(void)   { return (uint32_t)Supexec(read_vbclock); }

/* 200 Hz -> ms: each tick is 5 ms. Wraps with the 32-bit counter (~248 days). */
uint32_t plat_ticks_ms(void)    { return plat_ticks_200hz() * 5u; }

void plat_wait_vbl(void) { Vsync(); }

int plat_refresh_hz(void) { return g_refresh_hz; }

void plat_time_init(void)
{
    /* Count 200Hz ticks across N VBLs. Both clocks advance in EMULATED time,
     * so the ratio is valid even under Hatari fast-forward. N is large enough
     * that integer-tick quantization stays well under 1 Hz (at 60 Hz, 100
     * frames ~= 333 ticks => rounding error < 0.2 Hz).
     *   frames/sec = N * 200 / (ticks elapsed) */
    enum { N = 100 };
    uint32_t t0 = plat_ticks_200hz();
    for (int i = 0; i < N; i++) Vsync();
    uint32_t dt = plat_ticks_200hz() - t0;

    if (dt == 0u) { g_refresh_hz = 50; return; }
    g_refresh_hz = (int)((N * 200u + dt / 2u) / dt);   /* rounded */
}
