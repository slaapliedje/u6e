// SPDX-License-Identifier: GPL-2.0-or-later
/* platmidi.h — MIDI OUT (M10 music, the MIDI-enabled path).
 *
 * Sends raw MIDI bytes out the Atari's MIDI OUT port (present on every ST/STE/
 * TT/Falcon). Used by the music sequencer's MIDI backend to drive an external
 * synth (e.g. a Roland MT-32) with U6's score. See docs/formats/music.md and
 * docs/design/midi_out.md.
 */
#ifndef U6E_PLATMIDI_H
#define U6E_PLATMIDI_H

#include <stdint.h>

void plat_midi_init(void);                          /* prepare the MIDI port: installs the ACIA hook (below) */
void plat_midi_write(const uint8_t *buf, int len);  /* send `len` raw MIDI bytes via Midiws (BLOCKS; main context only;
                                                       waits for the queue to empty first) */
void plat_midi_all_off(void);                       /* panic: queue all-notes-off on every channel */

/* Interrupt-safe MIDI path (for the Timer-driven music tick). `Midiws` is XBIOS and
 * must NOT be called from an interrupt, so the sequencer QUEUES bytes here. Under TOS
 * (or EmuTOS) the bytes then go out from the MIDI ACIA's own transmit interrupt, served
 * through the Kbdvbase `midisys` hook: nothing ever waits for the port. Elsewhere (MagiC,
 * MiNT) the tick sends them itself, waiting for the port, as before. */
void plat_midi_queue(const uint8_t *buf, int len);  /* append to the TX ring (ISR-safe, non-blocking) */
void plat_midi_drain(int budget);                   /* from the tick (supervisor): start the transmit interrupt;
                                                       without the hook, send up to `budget` bytes, waiting */
void plat_midi_flush(void);                          /* send the whole ring now (main context; waits, bounded) */

/* The ACIA hook (Kbdvbase()->midisys, called by TOS's keyboard/MIDI interrupt each pass):
 * serves the MIDI transmit interrupt, then drops the CPU to IPL 5 for the rest of that
 * interrupt so Timer-B's colour switches (rdr_st) can cut into the keyboard and mouse
 * handling. Installed once (idempotent), removed by plat_acia_hook_shutdown (every
 * rdr_shutdown, and atexit). Not installed under MagiC or MiNT. */
void plat_acia_hook_init(void);
void plat_acia_hook_shutdown(void);
int  plat_tos_kernel(void);          /* 1 = TOS or EmuTOS alone (no MagiC, no MiNT): the interrupts are ours to hook */

#endif /* U6E_PLATMIDI_H */
