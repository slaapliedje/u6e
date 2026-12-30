# M7 — Low-colour palette enhancement (ST / STE 16-colour path)

> Provenance
> - Derived from : U6PAL + MAPTILES.VGA/TILEINDX.VGA (the user's own data) decoded host-side;
>                  the original ST port's palettes read from refdata/st/u6/U.PRG (see the
>                  st-palette-m7 memory) as the baseline to beat.
> - References   : tools/CLAUDE.md "Quantization strategy"; Atari ST/STE hardware palette
>                  (512 = 3 bits/ch, 4096 = 4 bits/ch). No reference SOURCE transcribed.
> - Tools        : tools/quant.h (shared median-cut core), tools/quantize.c (QA + PNG),
>                  tools/mkworld.c (ships the U6WW pack section), tools/png.c QA output.
> - Validated by : side-by-side QA PNG (build/quant_qa.png) + RMS error metric vs a naive
>                  EGA-16 baseline; the shipped U6WW section verified on-target (`make lowcol`
>                  → LOWCOL have=1 + the 16 palette regs match mkworld's host output byte-for-byte);
>                  the shifter backend rendered on an emulated plain ST (`make shot-st` →
>                  build/gamest_screen.png: throne room in the optimised 16 colours); the Timer-B
>                  BAND raster proven with an R↔B-swap band 1 (`make shot-st-raster`, crisp seam).
> - Confidence   : confirmed — quantiser core + U6WW pack + rdr_st shifter backend + U6WX band
>                  rasters all validated on the ST. Remaining work is footprint + per-scene palettes.
> - Last updated : 2026-12-24

## Goal
Base ST/STE looks BETTER than the original "lazy" ST port, which reused a fixed EGA-ish
16-colour palette and ignored the ST's wider gamut. We start from the rich 256-colour VGA art
and reduce it to an OPTIMISED 16-colour palette chosen from the REAL hardware gamut.

## Hardware gamut
- **ST**  : 512 colours = **3 bits per channel** (0..7), value word `0x0RGB`.
- **STE** : 4096 colours = **4 bits per channel** (0..15). Straight 4-bit nibbles here (the
  STE register's rotated LSB form is applied at the present/`set_palette` layer, not in the
  asset). The original ST port already carried STE 4-bit palettes (U.PRG @0x17900) — so 4096
  is confirmed available; see the `st-palette-m7` memory.
- Snap 8-bit VGA channel `v` to a `b`-bit hardware value: `level = round(v/255 * (2^b-1))`,
  displayed back as `level * 255/(2^b-1)`.

## Quantiser (tools/quantize.c) — the method
1. **Source** = the 256-colour art rendered to RGB8 (currently the 512 map tiles @16×16 =
   512×256; the plan is per-scene/per-region, below). Build the unique-colour histogram
   weighted by pixel count.
2. **Median-cut** the used colours into 16 boxes: repeatedly split the box with the largest
   `weighted-range × total-weight` along its longest RGB axis, at the weighted median. Each
   box's centroid = its weighted average colour.
3. **Snap the 16 centroids to the hardware gamut BEFORE measuring error** (3-bit ST / 4-bit
   STE), so the optimiser accounts for hardware rounding — not an afterthought.
4. **Remap** each source pixel to the nearest of the 16 snapped colours by a luma-weighted
   squared distance (~3:6:1 R:G:B). Dithering is OFF for tiles/UI (muddies readability); it is
   a per-asset option for gradients (TODO).
5. **QA**: emit `build/quant_qa.png` — panels `VGA-256 | our ST-16 | our STE-16 | naive
   EGA-16`, 2×-upscaled — and print the per-target **RMS per-channel error**.

## Result (first run, 512 map tiles, 211 distinct source colours)
| palette            | gamut       | RMS error |
|--------------------|-------------|-----------|
| our ST-16          | 512 (3-bit) | **26.1**  |
| our STE-16         | 4096 (4-bit)| **25.4**  |
| naive EGA-16 (fixed)| —          | 33.5  (the "lazy port" baseline) |

Our optimised palette is ~22 % lower error than the naive EGA-16, and visibly faithful to the
VGA original (natural terrain greens/blues/browns) where EGA-16 is garish (oversaturated
primaries, browns→orange). STE's extra bit edges out ST as expected.

## Per-scene / per-region palettes
U6 swaps its palette by context, so a palette fit to each REGION beats one global 16 applied
everywhere. quantize.c picks the 4 most tile-varied, spread-out surface regions (32×32 tiles),
gives each its own STE-16, and compares against one global STE-16 built from all four
(build/quant_regions.png — rows = regions, cols = VGA-256 | per-region-16 | global-16):

| region @ tile   | per-region RMS | global RMS | win |
|-----------------|----------------|------------|-----|
| (480,352)       | 15.2           | 18.1       | 16% |
| (672, 96)       | 22.9           | 23.6       |  3% |
| ( 96,512)       | 16.7           | 20.4       | 18% |
| (128,864)       | 15.3           | 16.6       |  8% |
| **total**       | **70.2**       | **78.6**   | **11%** |

Per-region is ~11 % lower error, most visible in region-specific highlights — e.g. white
snow/mountain that the global palette can't afford and shifts to a muddy lavender. NOTE the
U6 SURFACE is fairly uniform (grassland + water + roads + buildings), so the surface-to-surface
win is modest; the LARGER per-scene wins are between radically different palettes — dungeons
(dark), town interiors, and the vivid PALETTES.INT cutscenes — which quantise to their own
palettes for free by the same method (extending the tool to those scenes is TODO).

## Shipped pack section (U6WW) — the engine-facing artifact
`tools/mkworld.c` (`build_lowcolor`) ships a low-colour section the shifter backend consumes.
The core is shared with the QA tool via **`tools/quant.h`** (`q_build_hist` / `q_median_cut` /
`q_snap_pal` / `q_nearest`), so the pack palette and the QA PNG come from the SAME quantiser.

- **Weighting** = the tileset PIXEL histogram: decode all 2048 combined tiles, count each
  U6PAL index (transparent index 255 excluded). Colours covering more of the art get finer
  median-cut boxes. (First run: 245 used colours over 318 570 opaque tile pixels.)
- **Palette** = median-cut → 16, snapped to the ST 3-bit gamut (`q_snap_pal(...,3)`).
- **Section layout** (appended LAST in the pack, after the front-end art, self-guarded so older
  loaders that stop at EOF are unaffected):
  ```
  "U6WW"                     4-byte guard magic
  16 x { u8 r, u8 g, u8 b }  ST palette as raw 3-bit levels 0..7
  256 x u8                   lut[i] = the 16-colour index nearest to U6PAL colour i
  ```
  The palette is stored as raw 3-bit levels so `rdr_st` packs `r<<8 | g<<4 | b` straight into a
  shifter colour register (`$FF8240…`, `Setcolor`/`Setpalette`) with NO runtime maths. The ST
  does only: LUT lookup (256→16) per backbuffer pixel, then 4-plane c2p. TT/Falcon/vcard ignore
  the section entirely (they show all 256 VGA colours).
- **Quality** (build log): weighted RMS **25.19** vs the naive EGA-16's 33.5 — the tileset-usage
  weighting (+ excluding transparent 255) edges even the QA tool's unweighted 26.1.
- **First shipped 16** (rgb 3-bit): black · dark-red · dark-grey · tan · brown · mid-grey ·
  grass-green · muted-rose · deep-blue · water-blue · orange-red · gold · near-white · brown ·
  olive · purple — a genuine spread across the ST gamut, exactly what the fixed EGA-16 lacked.
- **Determinism**: byte-identical rebuild confirmed (`cmp` of two `mkworld` runs).
- **Scope note**: this is the single GLOBAL surface palette (the MVP the base shifter backend
  needs). The per-region / per-scene CLUTs (above) and band-palette rasters layer on top later;
  the section can grow more palettes without moving any existing offset.

## Band rasters (U6WX) — the "cheat past 16 colours"
The ST shifter has 16 colour registers, but they can be RELOADED mid-frame by a timed interrupt,
so each horizontal band of the screen shows its own 16 → up to nb×16 colours per frame.

- **Mechanism** (`render/rdr_st.c`): the MFP Timer-B in EVENT-COUNT mode counts DE (display-enable)
  pulses = one per displayed scanline. The VBL routine loads band 0's palette during vblank and arms
  Timer-B for the first boundary; each Timer-B interrupt loads the next band's 16 colours straight
  into `$FF8240..` and re-arms (stop/reload/restart). A few interrupts/frame — negligible cost.
  `rdr_present` also picks each row's LUT from a per-row table so the c2p remaps to the right band.
- **Clean first rows (2026-11-21).** The handler was C and wrote the 16 registers 200-400 cycles after
  the row before the band ended (its register saving, the exception, the 68000's interrupt latency),
  which is into the band's first visible row: that row's left part showed the old band's colours.
  On the command bar (row 182) it was a streak of map colours over the icons' top edge, a little
  different each frame. Hatari shows it too (`make shot-st`), and so did a tester's Mega STe
  ("glitching with the menu bar", 2026-11-19). Now Timer-B fires a row early (event count gap-1, then
  reload 1). A hand-written handler loads the 16 words into d0-d7, polls Timer-B's pending bit for the end of
  the last row before the band, writes them with one movem in that row's blank and re-arms through
  `tb_next` (C). It holds the CPU about a row per boundary. Bands one row apart are handled in the same
  interrupt. A band starting at row 1 can't be fired early from the VBL and switches a row late.
- **Data** (`tools/mkworld.c` → U6WX, appended after U6WW): `[u8 nb][nb u8 y0][nb*48 pal][nb*256 lut]`,
  palette as raw 3-bit levels. Loaded into `g_lcx_*` and handed over via `rdr_set_lowcolor_bands`.
- **Layout** (2 bands, SCENE-NEUTRAL so it never hurts other maps): band 0 (rows 0..181 = map + panel
  + status) = the global U6WW 16; band 1 (rows 182..199 = command bar) = a 16 quantised from the
  command icon tiles (400..409) + the parchment under them. So the command bar renders in
  icon-optimised colours and band 0 stops spending slots on icon-only hues.
- **Validated**: `make shot-st-raster` installs a diagnostic band 1 with R↔B swapped — the command bar
  visibly inverts at a crisp row-182 seam (proof the Timer-B split fires, no flicker). The real 2-band
  render adds ~16 colours in the command band (frame total ~31 distinct > the 16 of one palette).
- **Honest scope**: U6's UI is a VERTICAL split (map left, panel right, SAME scanlines), so horizontal
  bands can't give the *map* its own palette — the big win needs the mid-line split (see status list).
  A supervisor note: the shifter registers ($FF8240) are supervisor-only; the interrupt handlers write
  them directly (they run supervisor), but the one user-mode load in `rdr_set_lowcolor_bands` must go
  through XBIOS `Setpalette` — a direct write there bus-errors.

## Mid-line split — investigated, ruled out (`make splitcheck`)
A mid-line (horizontal-position) raster would reload the palette at x=176 so the map (left) keeps a
terrain-16 while the panel (right) gets its own 16 on the SAME scanlines — the only way past U6's
vertical UI split. We measured whether it would actually help (`tools/splitcheck.c`):

| content (via ST 3-bit 16)        | through the map's terrain-16 | through its OWN 16 |
|----------------------------------|------------------------------|--------------------|
| MAP window                       | already optimal — band 0 IS the tileset palette | (same) |
| PARCHMENT (PAPER.BMP)            | RMS 17.74                    | RMS 8.25           |
| conversation PORTRAIT (item 0)   | RMS 35.09                    | RMS 17.49 (**101% worse via terrain**) |

So the **map has zero headroom** (its palette is built from exactly the tiles it shows), and the
real headroom is the **panel portrait** — the terrain-16 has no cool greys/whites, so a grey
portrait renders muddy brown (build/splitcheck.png: VGA | via terrain-16 | via portrait-16).

BUT a mid-line raster **cannot deliver** that win: a portrait needs a *full* different 16, and on an
8 MHz 68000 writing N palette registers takes ~0.75N µs → the beam crosses ~6N pixels mid-write,
far exceeding the ~16 px parchment gap between map and panel. Only ~2 registers swap cleanly; the
rest smear into the portrait. So the split can change a couple of colours at most — not a portrait.

**Conclusion**: the deliverable for the portrait/parchment headroom is a per-MODE palette swap
(conversation / dungeon / town → its own ST 16 via `Setpalette` + LUT, a cheap mode change, no
raster, full 16). The frozen map during a conversation would share that palette — acceptable since
the eye is on the portrait, and a map+portrait compromise 16 keeps both decent. Tracked above.

## Conversation-mode palette (U6WY) — capturing the portrait headroom
The split-check found the real low-colour headroom is the conversation PORTRAIT, and that a mid-line
raster can't reach it — but a per-MODE palette swap can. So while an NPC's portrait is up, the ST
swaps its whole 16 to a palette tuned for the conversation screen (no raster, full 16):

- **Data** (`tools/mkworld.c` → U6WY, after U6WX): one 16 + 256-LUT per portrait, indexed exactly as
  the engine loads portraits (idx<98 → PORTRAIT.A[idx], else PORTRAIT.B[idx-98]). Each is quantised
  from the PORTRAIT (up-weighted ~50% — it's the focus) + the TERRAIN histogram (~35%, so the frozen
  map stays recognisable) + PARCHMENT (~15%, the text panel). 194 slots, ~59 KB. `[4 "U6WY"][u16
  nport][nport × (48 pal + 256 lut)]`.
- **Engine** (`render/gamedemo.c`): `talk()` calls `conv_palette_enter(id-1)` → `rdr_set_lowcolor`
  (the portrait's 16 + LUT); `end_talk()` calls `conv_palette_leave()` → restores the banded game
  palette. The main loop's full `present_frame()` re-c2p's the whole backbuffer through the new LUT,
  so map + panel both re-map. No-op on TT/Falcon (`rdr_set_lowcolor` is a no-op — they show 256).
- **Validated** (`make shot-st-conv`): Lord British's portrait renders with smooth natural skin
  instead of the terrain-16's red-blotched face (build/conv_compare.png: left terrain-16 | right
  conversation palette; 93% of portrait pixels change), and the frozen map stays correct. Cool-toned
  portraits gain more (the split-check's 101%). Baseline toggle: CONVPAL.BIN byte1 bit0 disables the
  swap.

## Portrait dithering (ST/STE, 2026-11-14)
Even under its own conversation palette (U6WY above), a portrait snapped pixel by pixel to the
nearest of 16 colours shows flat bands across skin, beards and shading. So the ST draws a portrait
with an **ordered dither**: each source colour is shown as a fixed pattern of two of the 16 slots.

- **Choosing the pair.** Source colours are compared in RGB6 (0..63) with weights red 3, green 4,
  blue 2. A slot's colour is its hardware level scaled to that range (L·63/7 on the ST, L·63/15 on
  the STE). For a colour C, the candidates for slot A are its two nearest slots; B can be any other
  slot. The share t of B is the projection of C onto A→B, rounded to sixteenths (1..15). The
  error of the mix is |A + t(B−A) − C|². A **penalty** of (6/32)·|B−A|² is added whatever t is, so
  two distant colours are not mixed: a sparse sprinkle of a far colour costs as much as an even mix. The pair with the smallest total wins. Showing solid
  nearest A instead (no penalty) is the other candidate. Colour 255 is never dithered.
- **The pattern.** A 4×4 Bayer matrix (thresholds 0..15) at the pixel's screen position: B where
  the threshold < 16·t, A elsewhere. The pattern is fixed to the screen, not to the portrait.
- **Into the backbuffer.** The backbuffer stays 8-bit and the backend still maps it through the
  256→16 LUT. The dither writes, for a slot, the lowest source colour that the LUT maps to it.
  A slot that no colour maps to is not used.
- **Which palette.** While a conversation palette is up, its 16 and LUT. Otherwise (the status
  and look views) the game band that holds the portrait's top row. Only the colours the portrait
  contains are worked out (some 30–60), and only when the face or palette changes.
- **Where.** `render/portdither.h` (shared by the engine and `tools/mkworld.c`).
  `MKWORLD_DITHERPREVIEW=file.ppm` writes 40 portraits side by side: VGA | ST nearest |
  ST dithered | STE nearest | STE dithered. The penalty was picked from that preview.
  A first form, |B−A|²·t(1−t), shrinks when B is rare, and the engine capture (Shamino) showed
  dark-red specks in the eye sockets. With the flat form, 2/32 speckled even the parchment backdrop
  and 4/32 kept the specks. 8/32 barely differed from nearest. 6/32 softens the shading with
  neither. The gain is modest, because each conversation palette is already fitted to its portrait.
  The 16 themselves (e.g. tan where the VGA skin is pink) are the larger limit. Off on 256-colour backends.
  `CONVPAL.BIN` byte 1 bit 1 turns it off, for a nearest-colour baseline.

## Portrait line colours (ST/STE conversation, 2026-11-14)
(On an original-chipset Amiga the copper loads the same data: amiga_port.md, "Talks on the original chipset".)

A Timer-B interrupt on every portrait row reloads four colour registers, so each row of the face sees
12 fixed colours plus 4 of its own. The mid-line split ruled out above failed because the colours
changed on rows the map shares. Here the map and parchment simply never use the four reloaded slots,
so it does not matter where along the row the reload lands.

- **Data** (`tools/mkworld.c`, U6FE.PAK section `FES_PLINE`; layout in `render/portlines.h`). Per portrait:
  - a 12-colour palette, quantised from the same portrait 50% / terrain 35% / parchment 15% weights as
    U6WY, as ST 3-bit and STE 4-bit levels;
  - a 256→12 LUT;
  - for each of the 64 rows, 4 colours as STE 4-bit levels (a plain ST shows each level >> 1).

  The 4 colours are a k-means over that row's distinct colours (weighted by count). A pixel already
  near a fixed colour stays with it. The row above seeds the row below, so neighbouring rows agree.
  The arithmetic is integer only, because CONVERT.TOS runs it on the Atari. 194 records of 864 bytes
  (164 KB) sit in the front-end pack. That pack is loaded whole only on machines with plenty of RAM;
  otherwise the engine reads one record when a conversation opens.
- **Reserved colours.** The backbuffer stays 8-bit. In the portrait's 16-pixel columns, on its rows,
  the present uses a second LUT that sends four source colours to slots 12..15. Those four are
  chosen when the face is drawn: the highest indices not found in those columns outside the
  portrait (frame and parchment). Elsewhere on screen the same indices go through the ordinary
  LUT, so the map can use them freely.
- **Each pixel** becomes the nearest of its row's 16 colours (the same weighted RGB distance as the
  dither). A fixed slot is written as a source colour the LUT sends there. A line slot is written
  as its reserved colour. Dithering is not used in this mode.
- **The interrupt.** The VBL routine points the Timer-B vector at the row handler. With the timer
  stopped it writes TBDR = y0 (loading the counter), starts it in event-count mode, then writes
  TBDR = 1 (the reload value from the first timeout on). So it fires at row y0−1 and after that on
  every row. The handler is hand-written (`pl_tb_line`). The first version, in C, spent longer than
  a scanline saving registers: interrupts landed only every 2–3 rows, and the face showed stripes.
  Under TOS (1.04 and 2.06 in Hatari) the timer counts the end of display-enable: each interrupt
  comes at the end of a row, in the border, and loads the colours of the row after it. The VBL
  routine points a row pointer at the first row's colours each frame. The handler copies the 4
  colours under the pointer into $FF8258..$FF825E and advances it. After the last row it masks
  Timer-B (IMRA bit 0), and it clears ISRA bit 0 itself (software end-of-interrupt). (Were the edge
  the start of a row, each row would show the colours of the row above it.)

  The handler must leave most of the row free. Timer-B (MFP priority 8) ranks above the keyboard
  and MIDI ACIAs (priority 6; MFP priorities per Peel ch. 1), so while a Timer-B interrupt is pending again at every return the keyboard is
  never served. Its one-byte buffer overruns, a key-release byte is lost and TOS repeats the key.
  The first hand-written version found the row from the video address counter ($FF8207/09 less the screen base,
  ceil(offset/160) with a DIVU): about 570 cycles, more than the row's 512, and exactly that
  happened (Hatari's ACIA trace: 263 overruns in one castle run, all at the portrait's last row;
  the bot's words came out as "nnnnnnnname"). The pointer version takes about 230 cycles, 64 times a
  frame (roughly a tenth of an 8 MHz 68000 while a conversation is open), and the keyboard is served
  in the rest of each row. The cost: an interrupt held up by more than a whole row (a long keyboard
  or mouse handler, a Blitter burst) is lost, and the rest of the portrait shows its colours one row
  down until the next frame. One held up by less is served late within its row.
- **The music's interrupt (2026-11-25).** A tester's video from a 68030 STacy and a Mega STe showed the
  colours under a conversation portrait jumping about: from the portrait's lower rows down, a band of
  the map and panel in the wrong colours, its depth changing from frame to frame. Hatari's plain 8 MHz ST
  showed the same (40% of the frames of a held conversation). The cause was the music: its Timer-A
  handler (MFP priority 13, above Timer-B's 8) ran the whole sequencer tick at IPL 6 with Timer A in
  service, several rows' worth of an 8 MHz 68000, and every Timer-B row interrupt that fell inside it was
  lost. The handler (platform/plattime.c) now clears its in-service bit and drops to IPL 5 before the
  tick, so Timer-B and the keyboard cut in; a tick that would overrun the next is skipped, never nested.
  Same run: 0 wrong frames (and the same 0 with the music timer off altogether). The polls for the end of
  a row were also bounded at 64, under a row on a fast 68030 (each pass is little more than the MFP read);
  now 512, which the loop leaves at the row's end on any machine.
- **MIDI music and the keyboard's interrupt (2026-12-10).** The same tester, on v0.9.4 with an MT-32 on
  the Mega STe, still saw the portrait glitch, and afterwards glitches near the top and bottom of the
  game screen. With MIDI music the tick also sent the queued bytes itself, waiting on the MIDI ACIA
  before each (320 us a byte at 31250 baud; up to 52 a tick, 16 ms, at IPL 5). That held off the VBL
  (IPL 4), whose routine loads band 0 and arms Timer-B. A VBL held past the top border (about 63 rows
  at 50 Hz, 34 at 60 Hz) arms the chain late, and every band and portrait row comes that much lower
  for the frame. Hatari's trace showed such waits running across the frame start (old build, 50 Hz).
  Hatari's frames showed no wrong rows with either build, though, so this is not proven to be his glitch. Now the tick only starts the ACIA's
  transmit interrupt and the bytes go out from TOS's keyboard/MIDI interrupt through the `midisys` hook
  (docs/design/midi_out.md). That hook also drops the CPU to IPL 5 for the rest of the keyboard/MIDI
  interrupt, so a mouse packet or a key no longer holds off a Timer-B row for its whole handler. What was
  still at IPL 6 for its whole length, TOS's 200 Hz Timer-C handler, turned out to be the glitch: next section.
- **The game's colours below the face (2026-11-20).** The 12 are a compromise and flatten the map
  (the castle's brick floor, the carpet's stripes) and the command bar's icons; an outside tester on a
  Mega STe took it for a glitch. So the portrait's 16 hold only down to its last row. From the next
  row the game's own bands come back: band 0 is the portrait's 16, band 1 the game band found at that
  row, then the game's later bands (the command bar). The map runs through that row, so there is no
  quiet row to switch on: the interrupt that loads the last portrait row's colours goes on. It loads
  the game's 16 words into eight registers, polls Timer-B's pending bit (IPRA bit 0, at most 512
  polls) until the last portrait row ends, and writes all 16 in that row's blank with one movem
  (about 76 cycles of the roughly 190 the blank leaves). It then clears the pending bit and arms the
  next band (the command bar) with the ordinary band handler. That holds the CPU for about one row a
  frame; the keyboard ACIA waits that row, well inside a byte's time (ST bot: castle conversations
  clean). The engine passes the game's bands with `rdr_portrait_tail` before the portrait's rows.
  The two parchments differed ((255,255,187) against the game's (238,238,221) in the Mega STe frame),
  a visible step across the panel. So when a conversation opens, the portrait palette's slot for
  PAPER.BMP's commonest panel colour takes the game's colour for it, and portrait pixels of exactly
  that colour are written as the panel's index (the row's line colours had been nearer on some rows).
  The map's two LUTs turn the native planar path off during a conversation; the map is frozen then.
- **Every frame looked at (2026-12-24).** On the MiSTer's Mega STe the same glitches showed at last, and Hatari shows
  them too when every frame is recorded instead of one now and then. v0.9.8 had six faults (v0.9.4 shows the first and the
  fifth too; the others were not looked for there):
  1. *The system tick.* TOS's Timer-C handler runs at IPL 6 and does long work on every fourth tick, 50 times a
     second. The Timer-B interrupt of the row it falls on was lost, and as the handler counts interrupts, the rest of
     the face showed its colours a row late and the split below it came a row late. The tick drifts against the frame (a
     period of about 19 s), so it went on for seconds at a time: 834 of 3684 recorded frames of a standing talk. In play the
     command bar's switch came late the same way. `tc_shim` now stands before TOS's handler (vector $114): it
     masks the MFP's other channels above Timer C, drops to IPL 5 and lets Timer-B alone cut in. Alone, because the
     AES runs its part of the tick on a stack of 23 longs (Atari's AES source, RATRBP.S): a first version also let the
     music's interrupt in, which ran over that stack and crashed. The Timer-B handlers put their work on a stack of their own
     for the same reason.
  2. *The music tick.* It ran its callback, up to 8 ms on an 8 MHz 68000, at IPL 5, and so held off the VBL
     (IPL 4). A VBL held into the picture armed the bands late: the top rows showed the command bar's
     colours and the bar's came late by as much. Now the callback runs at IPL 3, or at the interrupted code's level when that is higher.
  3. *The VBL queue.* The bands were armed from the queue, after TOS's own part of the VBL, and a music tick could fall in
     between. `vbl_shim` (vector $70) arms them first, with the MFP held off.
  4. *Arming the next band.* After the face's last row the handler has less than a row to arm the timer for the command bar. Its count is
     now worked out beforehand (`rs_list`), and the timer is stopped before its pending bit is cleared. Before, the row
     sometimes ended in between, and the bar's colours came 30 rows early for a frame.
  5. *The order of drawing.* When a talk opened, the map was composed before the face's first drawing had split the
     screen's colours, so all of it went through the face's table and stood green and brown below the face for the whole talk. Now it is
     composed after.
  6. *The picture and its colours.* The palette changed at once and the picture followed when it was ready: on an 8 MHz
     machine a talk opened with about 5 s of wrong colours. Now `rdr_pal_hold` keeps what is on show (the interrupts read `g_live`, the calls
     write `g_rs`), a copy of the old screen is shown while the new picture is drawn, and `rdr_pal_commit` changes the screen's
     address and the colours in the same frame. The talk only asks for the change; the main loop makes it with its redraw
     (`conv_palette_apply`), and a talk's closing key first puts the game's screen back, then acts.
  The hooks on $70 and $114 go in with the raster and come out with it. They are not used under MagiC or MiNT, whose kernels own
  those vectors; there the old limits stand. `make check-st-frames` records every frame of still play, of a standing talk and of a talk
  opening and closing, and fails on any that is not a whole picture (it lets a few late pixels in one row pass: an interrupt held up within
  the row, about one drawn frame in 300). Before: 1035 of 9973 still frames, and a dozen changes of picture as a talk opens. After the fixes: none in 28,600 frames (Mega STe at 50 and 60 Hz,
  ST with TOS 1.04), and on the MiSTer 52 shots of a talk show only the cursor's three shapes.
- **Costs and limits.** The map and parchment share 12 colours instead of 16 beside and above the face.
  The darkest is kept in slot 0, which the screen border shows. The mouse pointer gets no colours of
  its own: with its own (nearest-slot) colours its white and light grey came out lavender or blue and
  faint over the parchment. So while the line colours are up it is drawn in two colours: its light
  colours (6-bit R+G+B >= 96) as the brightest of the 12, its dark ones as slot 0. Its pixels are put
  back when the conversation closes. Giving the pointer's colours weight in the choice of the 12
  instead was tried: it worked for the pointer, but it flattened the map's brick floor and the
  carpet's stripes (2026-11-14).
- **Where.** `render/portlines.h` (shared), `render/rdr_st.c` (`rdr_portrait_lines`, `rdr_portrait_tail`, `pl_tail_next`, `c2p_seg`,
  `tb_handler`), `render/gamedemo.c` (`pl_enter`/`pl_draw`/`pl_leave`). Off on 256-colour backends
  and with old packs without the section, where U6WY with dithering applies.
  `CONVPAL.BIN` byte 1 bit 2 turns it off. `MKWORLD_LINEPREVIEW=file.ppm` writes VGA | the 16 as
  U6WY | line colours on ST | on STE for 40 portraits.

## Footprint — booting on a real 4 MB ST
Measured on a real 4 MB ST (`MEMINFO.BIN` diagnostic → the `MEM ...` console lines): the ST-RAM
pool is **2579 KB** (after the TPA — text 194 KB + BSS ~1019 KB — and GEMDOS headroom). The FULL
pack is 2473 KB (incl. 64 KB scratch), leaving only **106 KB** — so the conv/portrait libs (~583 KB)
fail to load and rdr_init dies "no renderer".

The dominant lever: the **front-end/intro art is 1383 KB** — over half the pack — and gameplay
never touches it (intro cutscene + gypsy chargen visuals). So the ST ships a **slim pack**:

- `tools/mkworld.c` with `MKWORLD_SLIM=1` writes a 4-byte **`NOFE`** marker in place of the whole
  front-end art block (U6WU..avatar-climax). Slim pack = **1025 KB** (vs 2409 KB full).
- The engine loader gates the front-end parse on that marker (`NOFE` → skip, pointers stay NULL);
  `run_menu`/`run_intro` already no-op on absent art, and the default boot goes straight to the
  shipped world. `-DPACK_NAME="U6ST.PAK"` selects the slim pack for the ST build.
- Result on a real 4 MB ST (`make shot-st`, `--memsize 4`): pack+scratch 1089 KB, libs load
  (**libs_ok=1**), **906 KB free** — the throne room renders and conversations work
  (`make shot-st-conv`). TT/Falcon are unaffected (they load the full U6.PAK).

The front-end on ST is then STREAMED (loaded, run, freed) from a separate U6FE.PAK — see "Front-end
streaming (DONE)" below. BSS is a further target (the full-world maps g_indoor/g_sightblk/g_blocked/
wf are 128 KB each) if more headroom is ever needed.

## Front-end streaming (DONE) — the ST title/intro/chargen off the hard drive
> **2026-08-16 — superseded by [memory_streaming.md](memory_streaming.md).** The ST-only
> `ST_STREAM` path became the boot order for EVERY target: `U6FE.PAK` is now a *sectioned* pack
> (v2, `dataformats/fepack.h`), the front-end is streamed by section GROUP (common / intro /
> chargen — the whole 1.8 MB U6FE no longer fits a 4 MB ST pool at once), or kept resident on
> big-RAM machines; the "slim" `U6ST.PAK`/`U6TT.PAK` names are gone (`U6.PAK` IS the core pack for
> all machines) and CONVERSE/PORTRAIT are read on demand when RAM is tight. The paragraphs below are
> the history of the ST-first implementation and stay accurate as far as they go.

The 1.35 MB front-end art can't coexist with the gameplay core+libs on a 4 MB ST, so the ST STREAMS
it — the period-correct pattern (load from HD, use, free; don't hold it resident). The foundation
is `plat_chip_mark()`/`plat_chip_reset()` (platform/platmem.h): a scoped (LIFO) region free on the
ST-RAM pool.

- `tools/mkworld.c` (`MKWORLD_SLIM`) writes the front-end art to a separate **U6FE.PAK** =
  `[4 "U6FE"][48 pal][256 lut][2048 font][front-end art]`; the core slim pak gets a `NOFE` marker.
  The palette/lut are the game 16 (U6WW), so the front-end can render before the core loads.
- `render/gamedemo.c` (`-DST_STREAM`) reorders the ST boot: `rdr_init` early → `plat_chip_mark` →
  load U6FE → `rdr_set_lowcolor(fe pal/lut)` + `parse_frontend(fe art)` → run the menu/intro/chargen
  → `plat_chip_reset` (frees the 1.35 MB) → then the core + libs load into the reclaimed space. The
  chargen result (name/stats) lives in globals, so it survives the free. `parse_frontend()` is the
  extracted loader block (also used inline by the full pack). All `#ifdef ST_STREAM` — TT/Falcon keep
  the inline path byte-for-byte.
- **Validated on a real 4 MB ST** (MEMINFO): U6FE resident = 1543 KB used; freed → core+libs load
  (1183 KB, 808 KB free, libs_ok=1); the "Ultima VI" title + main menu render in the optimised 16
  (`make`, MENU.REQ → build/gamest_menu.png); character creation runs from the streamed pack and
  survives the free (`CHARGEN.REQ=N` → "NEWGAME avatar: Milady"). TT boots unchanged.
- **Follow-ups**: per-SCENE low-colour palettes for the front-end are now DONE — each intro/chargen
  scene ships its own ST 16 next to its PALETTES.INT palette in U6FE and swaps in on entry (see the
  status list). BOOK.DAT text (which used to live in the front-end block the ST frees, nulling in-game
  reading) now ships in a RESIDENT core section (U6BK, after U6WS) so sign/book/scroll reading survives
  on the ST — validated `make read-st` ("The crypt of Romero") and `make read` on TT. Remaining:
  per-CONTEXT palettes for gameplay dungeon / town scenes (a different trigger than the front-end scene
  entry — detect the map context at play time; deferred, blocked on dungeon-map navigation).

## Colour cycling (must survive the reduction) — DONE for fire
U6 animates fire/water/etc. by rotating small U6PAL ranges (palette_cycling.md — fire 224–231
confirmed). On 16-colour hardware `rdr_set_palette(256)` can't be honoured, so the ST path RESERVES
a small contiguous block of the 16 for each cycling ramp and rotates just those registers at runtime:

- **Host** (`mkworld` `build_lowcolor` + `reserve_cycle`): hold the fire ramp (224–231) OUT of the
  median-cut, quantise the rest into `16 − ST_CYC_SLOTS` general boxes, then pin `ST_CYC_SLOTS` (=3)
  slots to 3 ramp samples and route `lut[224..231]` onto them in ramp order (so no non-fire pixel
  lands on a rotating slot). Emit a **U6WZ** section `[u8 ncyc][ncyc × {u8 first_slot, u8 nslots}]`.
  Cost: the global surface 16 drops to 13 general colours → weighted RMS 25.2 → 28.0 (still well under
  EGA-16's 33.5). Band 0 (the map) inherits the reserved slots since it copies the U6WW palette.
- **Engine** (`cycle_palette`): on the same phase used for the 256-colour rotation, build a rotated
  copy of the ST 16 (each range's `nslots` registers advanced by phase) and push it via
  `rdr_lowcolor_cycle`. Guarded on `!g_talking` (a conversation/scene palette is active then and has
  no reserved slots).
- **Backend** (`rdr_st` `rdr_lowcolor_cycle`): re-push the 16 shifter registers (Setpalette) and, when
  a band raster is active, update `g_band_reg[0]` too (the VBL reloads band 0 = the map next frame).
  No c2p, no recompose — the shifter re-reads the CLUT. No-op on TT/Falcon (they cycle the real 256).
- **Validated** on a real 4 MB ST (`make GX=228 GY=167 shot-st-fire`): a 4-brazier hall, two frames at
  different cycle phases, diffed — ONLY the four brazier flames change (760 px, 4 clean dots), nothing
  else redraws. The ST counterpart of the TT's cyc2_diff.

TODO: flag scenes needing more cycling slots than fit; water (232–239 / frame-anim) once confirmed.

## STE 4096-colour variant — DONE
The STE shifter has **4 bits/channel** (16 levels) vs the ST's 3 (8), so the same 16 chosen colours
land more precisely — most visible where the ST's coarse levels band a gradient (portrait skin, sky).
We ship a PARALLEL 4-bit palette set rather than touching the validated 3-bit ST palettes:

- **Host** (`mkworld`): `quantize_colors` snaps the SAME median-cut centroids to BOTH gamuts — 3-bit
  (U6WW/U6WX/U6WY) and 4-bit — and they share the 256→16 LUT (the nearest box is identical at either
  precision). The 4-bit palettes ship in a new **U6WS** section, order mirroring the 3-bit ones:
  `[4 "U6WS"][48 game4][2×48 band4][u16 nconv][nconv×48 conv4]`. Levels are raw 0..15.
- **Backend** (`rdr_st`): `st_reg()` packs the register format per hardware — classic `0x0RGB` (3-bit)
  on a plain ST, or the STE's **rotated-LSB 4-bit** nibble on an STE: `nibble = (v>>1) | ((v&1)<<3)`
  (register bits [2:0] = the high 3 bits, bit [3] = the intensity LSB — the STE's ST-compatible layout).
  `rdr_set_ste_mode(on)` flips it; `rdr_is_ste()` lets the engine choose the array. XBIOS Setpalette
  writes the STE words directly.
- **Engine** (`gamedemo`): `g_is_ste = (caps.video==VIDEO_STE) && U6WS-present`, set AFTER the core
  pack loads. Every gameplay set-site (`LCPAL(p3,p4)` — init map, bands, conv enter/leave, cycle) then
  hands the backend the 4-bit array. The front-end runs BEFORE this (3-bit), which an STE shows fine via
  hardware backward-compat (a 3-bit `0x0RGB` reads as an even 4-bit level), so no front-end change.
- **Detection**: the `_VDO` cookie (`platform/detect.c`, `VIDEO_STE`); a plain ST or a pre-cookie ST
  stays on the 3-bit path. TT/Falcon ignore U6WS (they show all 256).
- **Validated** on an emulated 4 MB STE (TOS 2.06): `make shot-ste-conv` — the STE picks up the 4-bit
  path and renders the conversation portrait correctly (register format proven), with finer skin tones
  than the plain-ST 3-bit `make shot-st-conv`.

## Status / remaining
- [x] Quantiser core: 256→16, ST/STE gamut snap (snap-before-error), remap, RMS metric, QA PNG,
      EGA-16 baseline. `make quantize`.
- [x] Per-REGION palettes vs global — demonstrated on 4 surface regions (per-region 11 % lower
      error; build/quant_regions.png). TODO: extend to non-surface SCENES (dungeon / town /
      PALETTES.INT cutscenes), where the per-scene win is much larger, + decide the emit
      granularity (per-superchunk region CLUT swap vs per-scene).
- [x] Shared quantiser core `tools/quant.h`, used by BOTH the QA tool and mkworld.
- [x] Emit the low-colour pack section (**U6WW**: global ST-16 palette words + 256→16 LUT),
      usage-weighted by the tileset histogram; deterministic; verified on-target (`make lowcol`).
      TODO: the STE-16 variant + per-region CLUTs in the same section.
- [x] 4-plane shifter renderer backend `render/rdr_st.c` (256→16 LUT remap + chunky→4-plane c2p,
      Setscreen rez 0 = ST-low 320×200×16, Setpalette). 1:1 present (no TT doubling/letterbox).
      Pure-68000 `gamest.prg` (`make game-st`); validated on an emulated plain ST (`make shot-st`
      → the throne room renders in the optimised 16 — natural brick-red/stone-grey/parchment,
      not garish EGA). C c2p for now; a hand-asm span can replace it later (performance.md).
- [x] **Footprint** — DONE: the ST now boots + plays on a REAL 4 MB ST (below). A slim pack
      (`MKWORLD_SLIM` → U6ST.PAK) omits the ~1.35 MB front-end/intro art gameplay never uses.
- [x] Per-SCENE low-colour palettes (front-end) — DONE. Each front-end scene ships its OWN ST 16 +
      256→16 LUT (`build_scene_lc`, quantised from that scene's PALETTES.INT palette weighted by the
      scene's own pixels), streamed in U6FE next to the scene's 6-bit palette; the engine calls
      `rdr_set_lowcolor` on scene entry and restores the base 16 on exit (`g_fe_base_lc`). Covers the
      intro cutscene scenes + the gypsy/woods/storm chargen scenes + the TITLE SCREEN (menu + logo).
      Validated on a real 4 MB ST: `make shot-st-gypsy` (GYPSY_REQ=G/P) — the gypsy parlour renders
      skin tones, the magenta headscarf, red vest, and 8 distinct virtue-vial hues the terrain-16
      can't afford. TITLE screen (`build_scene_lc` on MAINMENU.SHP+TITLES.SHP via U6PAL, shipped in
      U6WU; `g_menu_lc`, re-asserted each menu frame): the "Ultima VI" logo renders in its blue
      metallic gradient instead of the terrain-16's dithered grey. The gold menu-highlight ramp
      (U6PAL 14 + 33..36, recoloured per option by `menu_highlight`) is up-weighted at quantise time
      so it keeps a distinct yellow→orange spread.
      Background: uncovered pixels and the screen the title clears to 0 count as colour 0, and the
      slot nearest colour 0 is set to exactly that colour. Without this the art alone chose the 16,
      so the title's black came out grey and the intro's olive.
- [x] Colour-cycling on ST (FIRE) — DONE. Host reserves ST-16 slots for the 224–231 ramp (U6WZ),
      the engine rotates them each tick, rdr_st re-pushes the registers (+ band 0). Validated: only
      the brazier flames animate (`make GX=228 GY=167 shot-st-fire`, 760 px / 4 dots). Section above.
- [x] Band-palette rasters (Timer-B) for >16 on-screen colours — the "cheat past 16" (below). Ships
      the U6WX section (2 bands) + a Timer-B palette-swap chain in rdr_st; validated on the ST.
- [x] Reserve palette slots for colour-cycling ranges (fire) — DONE (U6WZ, `reserve_cycle`). TODO:
      flag scenes needing more cycling slots than fit; extend to water once its range is confirmed.
- [ ] Optional ordered dithering (per-asset, off for UI/tiles).
- [~] MID-LINE split (map/panel, x=176) — INVESTIGATED, NOT the right tool (see below). The real
      headroom is the panel PORTRAIT, which a mid-line raster can't deliver; a per-mode palette can.
- [x] CONVERSATION-mode palette (U6WY) — DONE (below). Per-portrait ST 16 swapped in on talk().
- [ ] Extend per-mode palettes to dungeon / town scenes (same mechanism as the conversation swap).

## Implemented / consumed by
- Host: `tools/quant.h` (core) + `tools/quantize.c` (`make quantize`, QA PNG) +
  `tools/mkworld.c` `build_lowcolor` (ships the U6WW section).
- Engine: `render/gamedemo.c` loads U6WW → `g_lc_pal[48]` / `g_lc_lut[256]` / `g_have_lowcolor`
  (`make lowcol` prints the load check), and hands it to the backend via `rdr_set_lowcolor`.
- Backend: `render/rdr_st.c` (16-colour shifter) consumes it — `make game-st` / `make shot-st`.
  `rdr_tt.c` / `rdr_falcon.c` implement `rdr_set_lowcolor` as a no-op (they show all 256).
- Band rasters: `tools/mkworld.c` ships U6WX; `render/gamedemo.c` loads `g_lcx_*` + calls
  `rdr_set_lowcolor_bands`; `render/rdr_st.c` runs the Timer-B palette-swap chain (no-op on TT/Falcon).
  Mechanism check: `make shot-st-raster` (RASTER.BIN → R↔B-swapped command band).
- Conversation palettes: `tools/mkworld.c` ships U6WY (per-portrait); `render/gamedemo.c`
  `conv_palette_enter/leave` swap on `talk()`/`end_talk()`. Check: `make shot-st-conv`.
- Split-check (why mid-line was ruled out, where the headroom is): `tools/splitcheck.c`,
  `make splitcheck`.

## Cutscene palettes: what else shows over a scene (2026-11-14)
An outside tester saw the intro's wall picture pale on a Mega STe, and every caption was grey: each scene's 16 was
quantised from the scene picture alone, so the narration parchment (drawn over every captioned scene with the scene's
palette), the living room's foreground and TV pictures, the storm's bolts and the stones' hand, gate and obsidian had
no say, and large grey areas outvoted small colourful ones. `build_scene_lc_x` (tools/mkworld.c) now counts those
layers too, at a weight each (the parchment as its screen share, the bolts x4, the stones' sprites x3, the TV pictures
at half), and weighs each colour up by saturation (x1 grey .. x2 pure). Result: yellow parchment everywhere, the wall
picture's oranges and yellows back, a coloured TV, blue lightning ("searing blue fire"), a skin-toned hand, the gate's
inner frame kept. Tried and backed off: a saturation weight up to x3 with the TV pictures at full weight turned the
TV cabinet's tan edges magenta.

The living room was still pale next to the original ST release (2026-11-15). The original's frame holds three browns,
yellow, red and magenta; ours had four greys and an olive for the wood, and the poster had lost its yellow and red.
The cause: the room's 16 is quantised from the whole 640-wide panorama, and the right half (grey wall, window,
carpet) outvoted the opening view, which is what stays on screen for both pages; the right half shows only as the
pan ends. The left 320 columns are now counted once more at x3 (so x4 in all), and the seated Avatar (the fg layer)
went from x2 to x8 so his blue shirt keeps its slot. Result on a plain ST: brown wood, a yellow-orange-red poster, a
blue shirt, grey walls; the right half still reads. The original's own 16 was not found by a raw search of its files
(the intro pictures, INTRO_1.NEW etc., look compressed); reading it from there would need their format first.

The gargoyle-sacrifice opening (§1B) got the same treatment afterwards. Its 16 had been built from the mid-scene
tableau alone, and its captions showed on grey parchment. It now counts the narration parchment too, at its screen
share (weight 16), and the captions are yellow as in the 256-colour version. Tried and backed off: counting the
scene's two smaller scrolls (BLOCKS.SHP 0, 1) and the rescuers (INTRO.SHP 0..2, x2) as well. Against the TT's
256-colour frames, they turned the Avatar's blue shirt and the grey altar olive or purple. The parchment alone keeps
both. (The Avatar's brown hair shows grey on the ST with or without it.)

### The moongate's crimson rings (2026-11-20)
The gate (INTRO_3.SHP shape 2) is sixteen concentric rings, one palette entry each (144..159), and the
256-colour targets rotate those entries (nuvie's stones palette rotation), so the rings ripple outward.
The ramp's reds are close (R 55..61, G 6..15 of 63): the scene's 16 merged them into one or two slots and
the ST showed a flat glow with a faint inner frame (the outside tester's Mega STe, against a DOS frame). So
`build_scene_lc_r` gives the gate-rise scene's ramp up to 4 slots of its own (a median cut of the 16 ramp
colours, snapped; the 3-bit grid has 5 distinct ones), quantising the rest of the scene to the other 12; the
ramp's entries are left out of the main cut. On the shifter `intro_crimson_cycle` turns the LUT instead of
the palette: entry 144+i takes the base LUT's slot for 144+((i+shift)&15), and `rdr_set_lowcolor(NULL, lut)`
loads it; the gate's rectangle is re-presented on each turn during the caption holds (the rise, the clutch
beat and the walk present anyway). During the walk the base is the walk's LUT (entry 25 black). Only the gate
uses those entries, so nothing else on screen changes. Result on a plain ST: four reds in rings that move.

### The title with DOS's layout (2026-12-30)
Two bands: rows 0-79 hold the logo and the line under it with their own 16, which stay through the menu, the acknowledgements, the creation's parchment and the
transfer; rows 80-199 the 16 of the menu or of the parchment. The menu's five colours (14, 33..36) are weighted up, so each keeps a slot no other pixel uses, and
the lit line moves by changing those five registers. (This replaces the seven bands below.) Every captioned scene now counts the captions' dark red ink (0x3E), and the
flask and the hills count some black, since the screen's border shows slot 0: the hills' border was blue.

### The main menu's highlight (2026-11-21; until 2026-12-30)
The menu tints each option by its distance from the selected one (14, 33..36). On the ST all the text is
drawn in 14, and seven bands (title, the five option rows, the rest) carry the menu's 16 with 14's slot
set, per option row, to the colour that row's tint has in those 16. A highlight move rewrites six bands'
registers and draws nothing, so it shows at once (it was 1.1 s on an 8 MHz ST, docs/design/performance.md).
The shades are the same as before: Hatari's frames match colour for colour. Only used when nothing else in the option rows, nor
the pointer, maps to 14's slot (checked once per menu art); otherwise the menu is redrawn. The bands go off
before any sub-screen (`rdr_set_lowcolor`).
