# MIDI OUT — how the music's bytes reach the port (ST, STE, Mega STe, TT, Falcon)

> Provenance
> - Derived from : Atari BIOS source (gem-source-corpus bios/BIOS/BIOS.S: the ACIA interrupt and
>                  timercint), EmuTOS bios/aciavecs.S (_int_acia), the MC6850 ACIA control-register bits
>                  (ATARI_ST_TECH_REF V19, ACIA section), XBIOS 12 Midiws / 34 Kbdvbase (Compendium)
> - References   : as above. No code was taken from them; this records how TOS calls the hook.
> - Tools        : Hatari 2.6.1 (--machine megaste, TOS 2.06 US and UK, `--trace midi_raw`)
> - Validated by : Hatari, Mega STe TOS 2.06, 50 and 60 Hz: the new build sends the same bytes as the old
>                  one (3278-byte prefix identical; the combat song 5720 bytes, 1908 messages, none broken,
>                  in both); keys typed into a conversation while MT-32 music plays arrive (name/job
>                  answered); 4107 transmit interrupts served in that run. Plain ST TOS 1.04 and EmuTOS: the
>                  transmit interrupt on, stream clean, no hang. MiSTer AtariST core (Mega STe, TOS 2.06 US,
>                  4 MB, 60 Hz, Blitter option off, MIDI out unconnected): old and new builds, MT-32 and PSG
>                  music: keys work, no hang, no wrong rows in 60 sampled frames each. Not yet on a real Mega STe.
> - Confidence   : probable
> - Last updated : 2026-12-24

Implemented in platform/platmidi.c (+ platmidi.h); started from the music ticks in render/gamedemo.c
(music_isr_tick, se_isr_tick) and installed by render/rdr_st.c and plat_midi_init.

## 1. The port

Every machine of the line has the MIDI 6850 ACIA: status/control at $FFFFFC04, data at $FFFFFC06.
Status bit 1 (TDRE) says the data register can take a byte; bit 7 says the chip is asking for an
interrupt. TOS sets the control register to $95 at boot: clock /16 (31250 baud), 8 bits, 1 stop, no
parity, RTS low with the transmit interrupt off, the receive interrupt on. Control bits 6-5 = 01 ($B5)
is the same with the transmit interrupt on: the chip then asks for an interrupt whenever its data
register is empty. A byte takes 10 bits: 320 us. The chip holds one byte in the data register and one
in its shift register.

The ACIA's interrupt line goes to the MFP's GPIP4 (channel 6, below Timer-B's 8 and Timer-A's 13).
TOS's handler (vector $118) loops while that line is active: each pass calls `midisys`, then `ikbdsys`
(the keyboard ACIA), both through the table XBIOS 34 Kbdvbase returns (midisys at +28, ikbdsys at +32).
It then clears its in-service bit (software end of interrupt) and returns. TOS's own midisys reads a
received byte and handles errors; it does nothing about a transmit request. So with the transmit
interrupt on and nothing to answer it, the line never drops and the loop never ends. EmuTOS's handler
works the same way.

## 2. What we do

- The sequencer (interrupt or main context) appends bytes to a 512-byte ring. One writer, one reader,
  word indices.
- **Under TOS or EmuTOS** (no `MagX` or `MiNT` cookie): our routine replaces `midisys` and chains to the
  old one. On each call, while the transmit interrupt is on and TDRE is set, it moves the next byte from
  the ring to the data register. When the ring is empty it writes $95 (the transmit interrupt off).
  Then, if the CPU is at IPL 6, it drops to IPL 5, so Timer-B (the ST's colour switches) and Timer-A
  can cut into the rest of the keyboard/MIDI interrupt. The ACIA's in-service bit stays set, so the
  interrupt can't nest in itself.
- The music tick does not send. If the ring holds bytes and the transmit interrupt is off, it turns it
  on ($B5, interrupts masked for the test and the write). The chip asks at once, and the hook sends.
- **Under MagiC or MiNT** the keyboard interrupt is theirs, so there is no hook. The tick sends up to 52
  bytes (U6, 60 Hz) or 12 bytes (SE, 240 Hz) itself, waiting on TDRE before each, as before.
- Blocking sends (Midiws, XBIOS 12: MT-32 SysEx, the General MIDI reset) first wait for the ring to
  empty (at most 0.5 s by the 200 Hz clock, then the rest is sent by polling). The transmit interrupt
  is then off, so Midiws has the port to itself.
- The hook is installed once, before the first raster or the first MIDI song, and removed (midisys
  restored, $95 written) on every exit: rdr_shutdown and atexit.

## 3. Why

Waiting on TDRE in the tick blocked for up to 16 ms at IPL 5 (52 bytes). The VBL (IPL 4) waited the whole
time; on the ST it loads the first colour band and arms the Timer-B chain, so a VBL held past the top
border brings every band down for that frame (palette_lowcolor.md, "MIDI music and the keyboard's
interrupt"). Sending from the ACIA's own interrupt takes the same line time but never waits.

## 4. Open

- The MiSTer run (2026-12-10) showed no glitch in either build, sampled at one frame a second with the
  Blitter option off and at 60 Hz only, so it neither confirms nor rules out the waiting send as the
  tester's glitch. Still to try: the Blitter on, 50 Hz, someone watching live. (2026-12-24: the glitches were found,
  six of them, none of them this send: palette_lowcolor.md, "Every frame looked at".)
- If a desk accessory replaces `midisys` after we start, our hook is bypassed, and with the transmit
  interrupt on that would hold the machine. We know of no accessory that does that while a full-screen
  program runs.
