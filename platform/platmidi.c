// SPDX-License-Identifier: GPL-2.0-or-later
/* platmidi.c — MIDI OUT (M10). Design: docs/design/midi_out.md.
 *
 * TOS calls used (named for verification, per platform/CLAUDE.md):
 *   Midiws(cnt, ptr)  : XBIOS opcode 12 — write cnt+1 bytes to the MIDI ACIA, waiting for
 *                       the port before each. Main context only, with the music timer off
 *                       (MT-32 SysEx, the General MIDI reset).
 *   Kbdvbase()        : XBIOS opcode 34 — the keyboard/MIDI vector table; its `midisys`
 *                       entry is the routine TOS's ACIA interrupt (vector $118) calls first
 *                       on every pass of its loop.
 *   Getcookie         : the cookie jar ('MagX', 'MiNT': the hook is TOS/EmuTOS only).
 *   Supexec           : XBIOS opcode 38 — the ACIA and the vector table need supervisor mode.
 *
 * The MIDI 6850 ACIA (every ST/STE/TT/Falcon; TOS sets it up at boot):
 *   $FFFFFC04  status (read): bit 0 RDRF, bit 1 TDRE (transmit data register empty), bit 7 IRQ
 *              control (write): TOS writes $95 = /16 clock, 8 bits 1 stop no parity, RTS low with
 *              the transmit interrupt off, receive interrupt on. $B5 = the same with the transmit
 *              interrupt on (control bits 6-5 = 01).
 *   $FFFFFC06  data
 * A byte is 10 bits at 31250 baud: 320 us. The ACIA holds one byte in its data register and
 * one in its shift register.
 *
 * Why: the music tick used to wait on TDRE for each byte, up to 52 bytes (16 ms) a tick, at IPL 5.
 * That held off the VBL interrupt (IPL 4), which loads the ST's top colour band and starts the
 * Timer-B line count, so the colours at the top of the screen and the switch above the command
 * bar came late (a Mega STe with an MT-32, 2026-12-09). Now the tick only queues bytes and turns
 * the transmit interrupt on; the ACIA asks for each byte when it can take it, and the hook gives
 * it. TOS's ACIA interrupt loops while the line is active and its own midisys only reads received
 * bytes and errors, so the hook must answer every transmit request: send a byte, or turn the
 * transmit interrupt off when the queue is empty (else that loop would never end).
 */
#include "platmidi.h"

#include <stdlib.h>
#include <osbind.h>
#include <mint/cookie.h>

#define MIDI_ACIA_CTRL  ((volatile uint8_t *)0xFFFFFC04UL)
#define MIDI_ACIA_DATA  ((volatile uint8_t *)0xFFFFFC06UL)
#define ACIA_TDRE       0x02                              /* transmit data register empty */
#define ACIA_CR_TXOFF   0x95                              /* TOS's setting: transmit interrupt off */
#define ACIA_CR_TXON    0xB5                              /* ... with the transmit interrupt on */

/* TX ring: written by the sequencer (queue, in the timer tick or main context), read by the
 * hook (ACIA interrupt) or the tick's own drain. One writer, one reader, word-sized indices
 * (atomic on the 68000), the byte stored before the head moves: no lock needed. The size is
 * a power of two: the hook masks with MIDI_RING-1. */
#define MIDI_RING 512
volatile uint8_t  g_midi_ring[MIDI_RING];
volatile uint16_t g_midi_head, g_midi_tail;               /* head=write, tail=read */
volatile char     g_midi_txon;                            /* the transmit interrupt is on */
long (*g_midisys_old)(void);                              /* TOS's midisys, chained */
static int s_hooked;                                      /* our midisys is in the table */
static _KBDVECS *s_kv;

extern long plat_midisys_hook(void);
/* The hook, by hand. Called by TOS's ACIA interrupt (IPL 6, MIDI/keyboard in service) on each pass
 * of its loop, before TOS's midisys: while the transmit interrupt is on and the data register is
 * empty, give it the next queued byte; with nothing left, turn the transmit interrupt off. Then
 * drop to IPL 5 (only from 6) so Timer-B can cut into the rest of this interrupt, and go on to
 * TOS's midisys. d0-d1/a0 saved (no specification says which registers a midisys may use). */
__asm__(
"	.text\n"
"	.globl	_plat_midisys_hook\n"
"_plat_midisys_hook:\n"
"	movem.l	%d0-%d1/%a0,-(%sp)\n"
"	tst.b	_g_midi_txon\n"
"	beq.s	3f\n"
"	lea	_g_midi_ring,%a0\n"
"1:	btst	#1,0xfffffc04\n"             /* TDRE? */
"	beq.s	3f\n"                         /* full: the next request comes when it empties */
"	move.w	_g_midi_tail,%d0\n"
"	cmp.w	_g_midi_head,%d0\n"
"	beq.s	2f\n"
"	move.b	0(%a0,%d0.w),0xfffffc06\n"
"	addq.w	#1,%d0\n"
"	and.w	#511,%d0\n"                   /* MIDI_RING-1 */
"	move.w	%d0,_g_midi_tail\n"
"	bra.s	1b\n"
"2:	move.b	#0x95,0xfffffc04\n"         /* queue empty: transmit interrupt off (TOS's setting) */
"	clr.b	_g_midi_txon\n"
"3:	move.w	%sr,%d0\n"
"	and.w	#0x0700,%d0\n"
"	cmp.w	#0x0600,%d0\n"
"	bne.s	4f\n"
"	move.w	%sr,%d0\n"
"	and.w	#0xf8ff,%d0\n"
"	or.w	#0x0500,%d0\n"
"	move.w	%d0,%sr\n"                    /* IPL 6 -> 5 */
"4:	movem.l	(%sp)+,%d0-%d1/%a0\n"
"	move.l	_g_midisys_old,-(%sp)\n"      /* on to TOS's midisys (it returns to TOS's loop) */
"	rts\n");

/* Under MagiC or MiNT the ACIA interrupt is theirs; whether it calls midisys is not ours to know,
 * and a transmit interrupt nobody answers would hold the machine. There: no hook, the old way. */
int plat_tos_kernel(void)
{
    long v;
    if (Getcookie(C_MagX, &v) == C_FOUND) return 0;
    if (Getcookie(C_MiNT, &v) == C_FOUND) return 0;
    return 1;
}

static long hook_set(void)
{
    __asm__ volatile("ori.w #0x0700,%%sr" ::: "memory");  /* (the old SR comes back with Supexec's return) */
    g_midisys_old = s_kv->midisys; s_kv->midisys = plat_midisys_hook;
    return 0;
}
static long hook_clr(void)
{
    __asm__ volatile("ori.w #0x0700,%%sr" ::: "memory");
    *MIDI_ACIA_CTRL = ACIA_CR_TXOFF; g_midi_txon = 0;
    if (s_kv->midisys == plat_midisys_hook) s_kv->midisys = g_midisys_old;
    return 0;
}
void plat_acia_hook_shutdown(void)
{
    if (!s_hooked) return;
    (void)Supexec(hook_clr); s_hooked = 0;
}
void plat_acia_hook_init(void)
{
    static int s_tried;
    if (s_hooked || s_tried) return;
    s_tried = 1;
    if (!plat_tos_kernel()) return;
    s_kv = Kbdvbase(); if (!s_kv) return;
    (void)Supexec(hook_set); s_hooked = 1;
    atexit(plat_acia_hook_shutdown);                      /* never leave our vector behind */
}

/* Main context, the music timer off. Whatever is still queued is sent (plat_midi_flush leaves the ring empty
 * and the transmit interrupt off), so the indices never move under the hook. */
void plat_midi_init(void) { plat_acia_hook_init(); plat_midi_flush(); }

void plat_midi_queue(const uint8_t *buf, int len)
{
    for (int i = 0; i < len; i++) {
        uint16_t nh = (uint16_t)((g_midi_head + 1) & (MIDI_RING - 1));
        if (nh == g_midi_tail) break;                     /* ring full: drop (should not happen) */
        g_midi_ring[g_midi_head] = buf[i];
        g_midi_head = nh;
    }
}

/* Supervisor. Turn the transmit interrupt on when there is something to send: the ACIA then
 * raises its line at once (its data register is empty) and the hook sends. Masked so the hook
 * can't turn it off between the test and the write. */
static int hook_live(void) { return s_hooked && s_kv->midisys == plat_midisys_hook; }
static void midi_kick(void)
{
    uint16_t sr;
    if (g_midi_txon || g_midi_head == g_midi_tail) return;
    __asm__ volatile("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) :: "memory");
    if (!g_midi_txon && g_midi_head != g_midi_tail) { g_midi_txon = 1; *MIDI_ACIA_CTRL = ACIA_CR_TXON; }
    __asm__ volatile("move.w %0,%%sr" :: "d"(sr) : "memory");
}

/* Without the hook: send up to `budget` queued bytes, waiting for the port before each
 * (320 us a byte). */
static void midi_send_waiting(int budget)
{
    while (budget-- > 0 && g_midi_tail != g_midi_head) {
        while (!(*MIDI_ACIA_CTRL & ACIA_TDRE)) { }        /* wait for TX ready */
        *MIDI_ACIA_DATA = g_midi_ring[g_midi_tail];
        g_midi_tail = (uint16_t)((g_midi_tail + 1) & (MIDI_RING - 1));
    }
}

/* The transmit interrupt only while our hook is still the one TOS calls: a transmit request nobody answers
 * would keep TOS's ACIA loop going for ever (if something replaced midisys after us, the old way). */
void plat_midi_drain(int budget)
{
    if (hook_live()) midi_kick();
    else if (!g_midi_txon) midi_send_waiting(budget);
}

/* Main context: send everything queued. With the hook: start it and wait (interrupts run) until
 * the ring is empty, at most 0.5 s by the 200 Hz clock; if it has not emptied by then, the
 * transmit interrupt goes off and the rest is sent waiting. Then the transmit interrupt is off,
 * so a following Midiws has the port to itself. */
static long midi_flush_super(void)
{
    if (hook_live()) {
        midi_kick();
        volatile uint32_t *hz = (volatile uint32_t *)0x4baUL;   /* _hz_200 */
        uint32_t t0 = *hz;
        while (g_midi_head != g_midi_tail && *hz - t0 < 100) { }
    }
    if (g_midi_txon) {
        uint16_t sr;
        __asm__ volatile("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) :: "memory");
        *MIDI_ACIA_CTRL = ACIA_CR_TXOFF; g_midi_txon = 0;
        __asm__ volatile("move.w %0,%%sr" :: "d"(sr) : "memory");
    }
    midi_send_waiting(MIDI_RING);
    return 0;
}
void plat_midi_flush(void) { (void)Supexec(midi_flush_super); }

void plat_midi_write(const uint8_t *buf, int len)
{
    plat_midi_flush();                                    /* the queue first: no bytes interleaved */
    if (len > 0) Midiws(len - 1, (const void *)buf);      /* XBIOS 12: sends len bytes */
}

/* All-notes-off + all-sound-off on every MIDI channel — QUEUED so it is ISR-safe
 * (the sequencer's reset() calls this; sent by the tick or plat_midi_flush). */
void plat_midi_all_off(void)
{
    for (int ch = 0; ch < 16; ch++) {
        uint8_t m[6] = { (uint8_t)(0xB0 | ch), 123, 0,     /* CC 123 all-notes-off */
                         (uint8_t)(0xB0 | ch), 120, 0 };   /* CC 120 all-sound-off */
        plat_midi_queue(m, 6);
    }
}
