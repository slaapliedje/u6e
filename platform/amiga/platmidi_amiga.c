// SPDX-License-Identifier: GPL-2.0-or-later
/* platmidi_amiga.c — MIDI OUT on the Amiga's serial port: the twin of platform/platmidi.c (platmidi.h for the
 * contract; docs/design/amiga_port.md step 4). A MIDI interface on the serial port is the Amiga's usual one.
 *
 * Hardware (Amiga Hardware Reference Manual, serial chapter; custom chips at $DFF000):
 *   SERPER  $032  bits 0-14 = Paula clock / baud - 1 (bit 15 = 9-bit data, clear): 113 on PAL (31113 baud),
 *                 114 on NTSC (31127), both within half a percent of MIDI's 31250
 *   SERDAT  $030  the byte with one stop bit: 0x100 | byte
 *   SERDATR $018  bit 13 TBE (the buffer is empty), bit 12 TSRE (the shift register too)
 *   INTENA/INTREQ bit 0 TBE (level 1): raised when the buffer passes its byte to the shift register
 * The port is taken from misc.resource (AllocMiscResource -6, MR_SERIALPORT and MR_SERIALBITS) so serial.device
 * can't be using it, and given back at exit (FreeMiscResource -12); if another program holds it, MIDI stays silent.
 * The bytes go out from the TBE interrupt (exec SetIntVector -162 on INTB_TBE; the old vector is put back at exit):
 * each interrupt writes the next byte and the last one turns the interrupt off, so the music tick only queues and
 * never waits for the port. The port is taken at the first plat_midi_init (when MIDI music starts), not at boot. */
#include "platmidi.h"
#include "plattime.h"
#include "amiga_sys.h"

#include <exec/types.h>
#include <exec/interrupts.h>
#include <hardware/custom.h>
#include <hardware/intbits.h>
#include <resources/misc.h>
#include <proto/exec.h>
#include <proto/misc.h>
#include <stdlib.h>
#include <stdint.h>

#define CUSTOM ((volatile struct Custom *)0xDFF000)
#define MIDI_RING 512
#define SERDATR_TBE  (1u << 13)
#define SERDATR_TSRE (1u << 12)

struct Library *MiscBase;
static volatile uint8_t  s_ring[MIDI_RING];
static volatile uint16_t s_head, s_tail;
static volatile uint8_t  s_txon;
static int s_state;                         /* 0 not tried, 1 the port is ours, -1 unavailable */
static struct Interrupt s_tbe, *s_old_tbe;

/* the TBE interrupt (exec calls it with interrupts of its level masked; D0/D1/A0/A1/A5/A6 free) */
static void tbe_code(void)
{
    CUSTOM->intreq = INTF_TBE;
    if (s_tail != s_head) {
        CUSTOM->serdat = (UWORD)(0x100 | s_ring[s_tail]);
        s_tail = (uint16_t)((s_tail + 1) & (MIDI_RING - 1));
    } else { CUSTOM->intena = INTF_TBE; s_txon = 0; }
}

/* start the interrupt chain if bytes wait and it isn't running: raising TBE by hand sends the first byte */
static void midi_kick(void)
{
    if (s_state != 1 || s_txon || s_head == s_tail) return;
    Disable();
    if (!s_txon && s_head != s_tail) {
        s_txon = 1;
        CUSTOM->intena = (UWORD)(INTF_SETCLR | INTF_TBE);
        CUSTOM->intreq = (UWORD)(INTF_SETCLR | INTF_TBE);
    }
    Enable();
}

/* main context: send what is queued, waiting at most half a second; then the port is idle */
static void midi_wait_empty(void)
{
    midi_kick();
    uint32_t t0 = plat_ticks_200hz();
    while ((s_head != s_tail || s_txon) && plat_ticks_200hz() - t0 < 100) { }
    while (!(CUSTOM->serdatr & SERDATR_TSRE) && plat_ticks_200hz() - t0 < 102) { }
    if (s_txon || s_head != s_tail) {                  /* (the interrupt never ran: drop what is left) */
        Disable(); CUSTOM->intena = INTF_TBE; s_txon = 0; s_tail = s_head; Enable();
    }
}

static void midi_release(void)
{
    if (s_state != 1) return;
    midi_wait_empty();
    CUSTOM->intena = INTF_TBE;
    SetIntVector(INTB_TBE, s_old_tbe);
    FreeMiscResource(MR_SERIALBITS);
    FreeMiscResource(MR_SERIALPORT);
    s_state = 0;
}

void plat_midi_init(void)
{
    if (s_state == 1) { midi_wait_empty(); return; }
    if (s_state < 0) return;
    s_state = -1;
    MiscBase = (struct Library *)OpenResource((CONST_STRPTR)MISCNAME);
    if (!MiscBase) return;
    if (AllocMiscResource(MR_SERIALPORT, (CONST_STRPTR)"u6e MIDI")) return;
    if (AllocMiscResource(MR_SERIALBITS, (CONST_STRPTR)"u6e MIDI")) { FreeMiscResource(MR_SERIALPORT); return; }
    CUSTOM->intena = INTF_TBE;
    s_tbe.is_Node.ln_Type = NT_INTERRUPT; s_tbe.is_Node.ln_Pri = 0;
    s_tbe.is_Node.ln_Name = (char *)"u6e MIDI out";
    s_tbe.is_Code = (void (*)())tbe_code;
    s_old_tbe = SetIntVector(INTB_TBE, &s_tbe);
    CUSTOM->serper = (UWORD)((amiga_paula_hz() + 15625) / 31250 - 1);
    s_head = s_tail = 0; s_txon = 0;
    s_state = 1;
    atexit(midi_release);
}

void plat_midi_queue(const uint8_t *buf, int len)
{
    for (int i = 0; i < len; i++) {
        uint16_t nh = (uint16_t)((s_head + 1) & (MIDI_RING - 1));
        if (nh == s_tail) break;                       /* ring full: drop (should not happen) */
        s_ring[s_head] = buf[i];
        s_head = nh;
    }
}

void plat_midi_drain(int budget) { (void)budget; midi_kick(); }   /* the interrupt sends; the tick never waits */
void plat_midi_flush(void) { if (s_state == 1) midi_wait_empty(); else s_tail = s_head; }

void plat_midi_write(const uint8_t *buf, int len)
{
    plat_midi_flush();
    plat_midi_queue(buf, len);
    plat_midi_flush();
}

void plat_midi_all_off(void)
{
    for (int ch = 0; ch < 16; ch++) {
        uint8_t m[6] = { (uint8_t)(0xB0 | ch), 123, 0,     /* CC 123 all-notes-off */
                         (uint8_t)(0xB0 | ch), 120, 0 };   /* CC 120 all-sound-off */
        plat_midi_queue(m, 6);
    }
}

/* the Atari's ACIA hook (Timer-B colour switches inside the keyboard interrupt): nothing to do here */
void plat_acia_hook_init(void) { }
void plat_acia_hook_shutdown(void) { }
