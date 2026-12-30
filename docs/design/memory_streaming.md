# Memory: resident where the RAM permits, streamed where it doesn't

Status: IMPLEMENTED 2026-08-16 (all targets: ST/STE, TT, Falcon, cards); the SE/MD library tail 2026-11-11.
Owner: /render (loader in gamedemo.c), /platform (pools, file I/O), /tools (mkworld pack layout).

## Why

The target baseline is the machine the community actually owns: a **stock 4 MB Falcon030 or
TT030 with no Fast RAM**, then the ST/STE (4 MB, 16 colours). The user's own DFB1X (50 MHz,
128 MB Fast RAM) is a convenience, not the target. Before this change the TT/Falcon builds loaded
the whole 2.9 MB `U6.PAK` (front-end art inline) plus 0.6 MB of CONVERSE/PORTRAIT libraries into
RAM — measured on Hatari `--machine falcon --memsize 4 --ttram 0`: the ST-RAM pool after the
program is **2050 KB**, the resident set was **3535 KB**. It could not even open the pack.

At the same time the user wants the *opposite* on a big machine: "we definitely want extra RAM
taken advantage of if it's available" — the MegaSTe-ramdisk feeling of no load times. So the
policy is not "small everywhere"; it is **decide at boot from the free pools**, and keep one binary
per CPU class and one data set for every machine.

## The budget (measured, Hatari)

| config | ST-RAM pool | Fast pool | note |
|---|---|---|---|
| Falcon 4 MB, no Fast RAM | 2014 KB | — | program (text 251K + BSS 1.4 MB) already taken |
| Falcon 14 MB | 12290 KB | — | |
| Falcon 4 MB + 4 MB TT-RAM (DFB1X-like, small) | 3765 KB | 2252 KB | program lands in Fast RAM |
| ST 4 MB, TOS 1.04 | ~1.9 MB | — | |

Data (from `make world`, U6): core `U6.PAK` 1084 KB; `U6FE.PAK` 1800 KB (sections: common 69 KB /
intro 999 KB / chargen 728 KB, largest section 361 KB); CONVERSE.A/.B + PORTRAIT.A/.B 597 KB
(largest single entry 4.3 KB). Video buffers: Falcon truecolour 77 K back + 154 K screen; TT 3 × 77 K;
ST ~100 K. DMA-sound ring 32 K.

Result on the 4 MB Falcon with this design: after the core loads, **1380 KB used, 634 KB free**;
front-end streamed (peak ≈ common + intro ≈ 1.07 MB, freed before the core), libraries on demand.

## Data files: one pair for every machine

`make world` writes:

- **`U6.PAK`** — the gameplay core (map, tiles, objects, actors, books, low-colour palettes, …).
  Where the front-end block used to be inline it carries a 4-byte `NOFE` marker. The old
  `U6ST.PAK`/`U6TT.PAK` "slim" packs were byte-identical to this; they are gone (`world-st`/
  `world-tt` are aliases of `world`).
- **`U6FE.PAK` v2** — the front-end/intro/chargen art, **sectioned** (below). Never inline any more;
  an engine that meets an old inline pack says so on the console and skips the tail.

The engine (`PACK_NAME`, default `U6.PAK`) is the same binary regardless of RAM size.

### U6FE.PAK v2 layout (`dataformats/fepack.h`)

```
[4  "U6F3"]                      magic ("U6F2" through v0.9.13-beta: the game then asks to convert again)
[768 base palette]               U6PAL as RGB6 — the menu/title palette, so the front-end can run
                                 BEFORE the core pack is loaded (TT/Falcon need a real palette)
[48  ST 16 palette][256 lut]     low-colour game 16 for the shifter (palette_lowcolor.md)
[2048 font]                      U6.CH 8x8 glyphs for front-end text
[u8 nsec] nsec x [u8 id][u32 off][u32 len]   directory (off from file start)
sections...
```

Section ids (stable; append new ones):

| id | name | contents | group |
|---|---|---|---|
| 0 | MENU | main menu, logo, the line under it + two ST 16s (logo; menu) | COMMON |
| 1 | INTRO | intro scenes (living-room pan / stones / gate-rise) | INTRO |
| 2 | TV | TV sprites + finger + LED clock digits | INTRO |
| 3 | GATE | moongate + ground cover | INTRO |
| 4 | CCPORT | chargen portraits (MONTAGE 0..11) | CHARGEN |
| 5 | TEXT | gypsy questions + intro narration + ceremony text (from U.EXE at build time) | COMMON |
| 6 | GYPSY | gypsy casting scene + scroll + GYPSY.SHP shapes | CHARGEN |
| 7 | WOODS | woods panorama | CHARGEN |
| 8 | STORM | storm window: palette, bolts, strikes, 15 layers | INTRO |
| 9 | STONES | stones pickup: hand, obsidian, bg5, clutch hand | INTRO |
| 10 | AVATAR | Avatar-into-gate climax frames | INTRO |
| 11 | GARG | §1B gargoyle-sacrifice scene | CHARGEN |
| 12 | VELLUM | chargen vellum screens | CHARGEN |
| 13 | FSET | U6.SET proportional font | COMMON |
| 14 | LOGOS | ORIGIN / Lord British boot logos | INTRO |
| 15 | SCROLL | the narration parchments, BLOCKS.SHP 0..2 | COMMON |
| 17 | CURSOR | the front end's pointer, INTRO.PTR 0 | COMMON |

Each section keeps the exact byte layout the inline block always had, cut at these seams — the
per-section binders in `gamedemo.c` (`fe_bind_*`) are the old `parse_frontend` split up. A binder
called with a NULL base **unbinds** (every pointer the runners test goes NULL/0), so a scene whose
art isn't loaded degrades to "absent" rather than reading freed memory.

## Runtime policy (`main()` in gamedemo.c)

Boot order is now the same on every target: **pools → audio → memory plan → video → front-end →
core pack → libraries → play.** (The TT/Falcon used to init video after the core; the front-end
must run before the core so its art can be freed first.)

Memory plan, before the video switch (so it prints on the console):

```
sz_fe, sz_core, sz_libs   from Fopen/Fseek only
chip_free = ST-RAM pool free - VIDEO(256K)      fast_free = Fast pool free (0 if none)
FE resident in FAST  if fast_free >= sz_fe + sz_core  and chip_free >= sz_libs + RESERVE(384K)
FE resident in CHIP  if chip_free >= sz_fe + (core in fast ? 0 : sz_core) + sz_libs + RESERVE
else                 FE streamed
```

- **Front-end resident**: `U6FE.PAK` read once (Fast pool preferred when the core also fits there,
  else ST-RAM), every section bound for good; group load/free are no-ops. Menu/intro/chargen can be
  revisited later without touching the disk.
- **Front-end streamed**: `fe_group_load(FEG_COMMON, depth 0)` at front-end start; `run_intro`
  and `run_chargen`/`chargen_capture` wrap their bodies in `fe_group_load(FEG_INTRO|FEG_CHARGEN,
  depth 1)` … `fe_group_free(1)`; `fe_group_free(0)` before the core loads. Groups are read section
  by section (`plat_read_at`) into `plat_alloc_chip` regions and released LIFO with
  `plat_chip_mark/plat_chip_reset`. A group that does not fit is released again and its runner
  returns (no partial scenes; `MEM fe_missing=1` in the MEMINFO diagnostics).
- **Libraries** (after the core): resident if `free_now >= sz_libs + 384K`, else *indexed* — only
  the 4-byte offset table (≤ 640 B) stays in RAM and `lib_get()` reads an entry into a static 8 KB
  bounce buffer per talk/portrait (one Fopen/Fseek/Fread; U6's largest entry is 4.3 KB). The four
  call sites (`talk`, `resolve_name`, the portrait decode, `portrait_for_actor`) go through the
  same `lib_get()` in both modes.
- **Music** (`music_play_seq`): the .M song, its unpacked stream and MIDI.DAT now live in static
  buffers (`g_mus_raw/g_mus_song/g_mus_dat`, 14 KB BSS). They used to be bump-allocated per play,
  which leaked and — worse — could land inside the streamed front-end region and be freed under
  the still-running sequencer ISR.
- **The chosen chargen face** is copied to `g_cc_face[56*64]` when the portrait screen completes:
  it doubles as the in-game Avatar portrait and the art it pointed into may be freed before play.

### LIFO discipline (what makes the scoped free safe)

Everything persistent is allocated **before** the first front-end mark: pools, DMA ring, video
buffers. That is why `rdr_tt.c`/`rdr_st.c` now allocate their second (flip) screen **eagerly in
rdr_init** — the old lazy allocation on the first `rdr_flip_begin` (called by the intro) would have
landed inside the streamed region and been freed while still in use. Anything that must survive the
front-end must not be pool-allocated during it (hence the static music/lib buffers).

### Console lines (real-hardware triage)

```
u6e loading (stage 1: memory)...
  ST-RAM pool KB = 2014
  Fast-RAM: none
stage 1b: audio...
  front-end: streamed (tight RAM)        | resident
stage 2: video...
```
Nothing prints after the video switch (text would scribble on the game screen); a pack failure
restores the desktop mode (`rdr_shutdown`) before printing which file it could not open and where.
`MEMINFO.BIN` in the game folder still dumps the pool numbers (`MEM …`) via `--conout 2`.

## Validation

- Hatari Falcon `--memsize 4 --ttram 0` (stock): boots to the throne room, party names resolved
  through on-demand CONVERSE reads, `MEM after_pack_free KB=634`, `libs_resident=0`; the full logos
  + intro plays streamed (INTRO.REQ `L`).
- Falcon 14 MB and 4+4 MB: `front-end: resident`, libraries resident (the ramdisk feel).
- ST 4 MB, TOS 1.04: streamed front-end plays; the ST had silently lost its front-end once the
  storm/TV/logo art pushed U6FE past what the ST pool could hold whole — grouped streaming fixes that.
- `make game-st game-tt game game-falcon` all build from the same source; the disks ship
  `U6.PAK` + `U6FE.PAK` for every target (`scripts/make-st-disks.sh`).

## DMA music: resident song cache (2026-08-16)

The last thing that streamed from disk during play on a big machine was the DMA music: the
pump refills a 32 KB ST-RAM ring from the song's `.PCM` (1–3 MB each, 21 MB for U6's twelve)
in 4 KB sector-aligned reads. `platform/platdma.c` now has a **resident song cache**:

- On the resident tier the **arena is allocated in the memory plan — before the front-end** — so
  the front-end's own songs (BOOTUP/ULTIMA/CREATE/INTRO) cache on their first play too. It is
  sized from the plan's per-pool predictions (each pool's free space minus the fe/core/libs/save
  loads still to come + a 512 KB reserve, bigger pool wins, Fast RAM preferred, cap 24 MB), so
  the later loads cannot fail. A late fallback at the end of boot (cache_init self-guards)
  covers borderline machines where the front-end streamed but RAM is left over. Stock 4 MB
  machines get no arena → streaming exactly as before. Measured: Falcon 14 MB → **7561 KB**
  arena, core+libs still resident, 926 KB free at play; DFB1X-like → 24 MB in Fast RAM (all
  songs); 4 MB → 0.
- Songs are placed by a **ring allocator** (head advances, wrapping to 0 evicts whatever the new
  extent overlaps — the oldest first). Up to 16 entries; each keeps the header facts (rate,
  length, loop point).
- **Progressive fill**: the FIRST pass of a song streams from disk as usual, and every contiguous
  chunk is also copied into the song's slot. The first pass reads the body sequentially from 0,
  so at its first loop wrap the whole file has gone by → the entry is COMPLETE, the file is
  closed, and from then on the ring is refilled by `memcpy` from RAM (the DMA itself still plays
  the ST-RAM ring; that's why the arena can be Fast RAM). A later replay of a complete song opens
  no file at all. An interrupted first pass leaves a partial entry that refills from 0 next time.
- No stall on song change (unlike loading the file whole), no disk activity after a song has been
  heard once, and the same code path serves both tiers (`plat_dma_music_cached()` tells).

Validation (Hatari Falcon 14 MB, `--conout 2`, AVI audio vs the PCM): BRIT.PCM (74.7 s, loop at
37.3 s) tracks with corr ≈ 0.995 and a constant offset through the first pass AND after the wrap
(t = 90…117 s, served from RAM); `MEM music_cache KB=7976`. `SONG.REQ` accepts a playlist
(`GARGOYLE,BRIT,GARGOYLE`, 80 s each) so a replay-from-cache can be exercised headlessly
(`music from_cache=1` on the console).

## Save-load transient (2026-10-27)

Loading a save (and every level change) decodes the object chunks through a transient batch taken
from the chip mark/reset region. It used to be sized for the WHOLE level (12 000 records × 14 B +
a 12 000-entry remap ≈ 216 KB) on top of the 142 KB file; when the §5f spell code grew the binary by
~35 KB the stock 4 MB Falcon could no longer load a game ("Not enough memory to load."). The decode now
runs ONE CHUNK AT A TIME (container links are chunk-local, objblk.md §2), with a 4096-record batch
(~72 KB) — see rules/map_levels.md §4b. Lesson: every save/load hook must run on the 4 MB Falcon too,
not only the TT; the margin is tens of KB.

## The SE/MD library tail (2026-11-11)

Savage Empire and Martian Dreams have no CONVERSE/PORTRAIT files to stream from: their faces (CFAC,
625 KB for SE), names and look texts (CTLK, 4 KB) and conversation scripts (CTSC, 160 KB) were
sections of the core pack, loaded whole. On the stock 4 MB Falcon that left 18 KB of pool, too little
for `build_blocked`'s 52 KB of scratch (an opened door stayed in the old blocking map, so the party
could not leave the waking hut) and for a restore.

mkworld now writes them as a **tail** after the core, then a footer `[u32 tail offset]["CLIB"]`
(U6's pack has no tail and stays byte-identical). The engine reads the footer before the memory plan
(`clib_find`), loads only the core (`load_prefix`), and counts the tail as a library. After the core,
`clib_open` decides like the libraries: **resident** if the pool has the tail + 384 KB, else **on
demand**: the names (4 KB) and the script offsets (1 KB) stay, a face is read into one 7 KB buffer
when it changes (`se_face`), and a script is read and unpacked per conversation through a chip-pool
transient (`se_script`). An older engine stops at the footer's bytes; an older pack (tail inline)
still parses. Measured, SE on the 4 MB Falcon: **777 KB free** after boot (was 18).

## Follow-ups (not done)

- ~~`build_blocked` keeps the last blocking map when its scratch can't be had~~: closed 2026-12-08, the full
  rebuild takes no scratch (see that date below).

- Finer streaming granularity (per scene inside INTRO) if a smaller-RAM config ever matters — the
  directory already allows it; only the group masks change.
- BSS: see "Reclaimed statics, second round" for what is left.
- SAVE.000 template stays a whole-file load when present (optional dev file).
- PCM quality/size knobs already exist and are header-driven (`make m2pcm PCM_RATE=25033`
  renders 25 kHz; the backend programs the STE mode bits / Falcon prescaler from the header) —
  the shipped default stays 12517 Hz 8-bit mono (21 MB set).

## Reclaimed statics (2026-10-28)
The stock 4 MB Falcon lost the in-game LOAD again once the binary grew past ~508 KB of code: 209 KB of
chip pool were free against a 139 KB save plus the decode batch. Three buffers that only live for a moment
were static BSS and are now chip-pool transients inside a mark / reset scope: the intro's 640×200 pan frame
(128 KB, allocated for the pan of one scene and released after it) and the two 31 KB reference buffers of
the incremental-scroll / dim self-test hook (mode 11). BSS fell from 1,536,100 to 1,346,148 bytes, and the
load has 190 KB more headroom. Rule of thumb kept from item 2b: every save / load hook also runs on the
4 MB Falcon, because the margin is what the binary's growth leaves.

## Reclaimed statics, second round (2026-11-03)
A new player's first start on a 4 MB TT (`--memsize 4 --ttram 0`) stopped at "not enough free memory":
BSS had crept back up to 1,636,084 bytes and the code to 556 KB, against a TT that also spends 231 KB on
screens. Nobody had run that machine since the first round. BSS is now 1,033,080 bytes:
- **The three whole-map bitmaps** (384 KB) became page tables, `engine/sparsebits.h`: 1024 pages of 32x32
  tiles at 128 bytes each. The whole game uses 135 (`g_blocked`), 100 (`g_sightblk`) and 109 (`g_indoor`)
  pages. The blocked and sight stores are fixed at 340 and 256 pages, about 2.5x that; a bit set with a
  store full is dropped. The indoor store is sized when the pack loads. Clearing one now touches 2 KB
  instead of 128 KB, so `build_blocked` got cheaper too.
- **The planar path's buffers** (167 KB, render/rdr_st.c) come from the pool in that backend's `rdr_init`:
  the unified GAME.PRG links the ST backend and a TT or Falcon never uses it.
- **`build_blocked`'s work lists** (52 KB at the full object count) are pool transients inside a mark /
  reset. If they don't fit it keeps the last map; at these margins that has not happened. (2026-12-08: it
  happened; the full rebuild now takes none, see below.)
- **The black paper stub** (64 KB, SE/MD only) is allocated in that branch.

| 4 MB, no Fast RAM | pool before | pool now | free after the core, before | now |
|---|---|---|---|---|
| ST, GAMEST.PRG | 1633 KB | 2216 KB | 467 KB | **876 KB** |
| TT, GAME.PRG | 1495 KB | 2078 KB | did not load | **541 KB** |
| Falcon, GAME.PRG | 1594 KB | 2177 KB | 296 KB | **865 KB** |

Frame times are unchanged within noise (TT and Falcon scroll benches against the last commit). On all
three: convert, title menu, play, S)ave, reboot, Journey Onward, "Game restored.".

**2026-11-05:** the view dissolve's two copies (62 KB of BSS) and a dead fade buffer (31 KB) had taken the 4 MB TT to 63 KB free in play, below the 72 KB a level change needs: "Not enough memory to change level." at the first cave. The dissolve's copies are now pool transients (the ST uses its second screen), the fade buffer is gone, and BSS is 1,032,796 bytes.

**2026-11-14:** a 4 MB TT (`--memsize 4 --ttram 0`) stopped at "not enough free memory to load U6.PAK" with 23 KB
more code and BSS (the incremental build_blocked's 16 KB of bucket sums, the DOS line of sight): the margin at boot
had fallen below that, BSS having grown to 1,111,812 bytes since 2026-11-05. Taken back: the headless checks' four
12 KB per-object arrays are one shared pair (24 KB), and the intro's two save-under buffers (41.6 KB) borrow the
tile-dimming cache, idle before play (it is marked empty after). BSS 1,062,868; the 4 MB TT's pool at boot 1,664 KB
(was 1,623) and the bot's castle and bridge play through on it.

Rule of thumb kept: the margin is what the binary's growth leaves, so **a release test runs the 4 MB TT**,
the tightest machine, not only the Falcon. Still in BSS if more is needed: `g_wobj` 216 KB, `g_dimcache`
128 KB, four 31 KB map layers, the intro's `pbg` and `holdbg` (41 KB), the LZW dictionary 32 KB.

## U6FE.PAK: the pointer section (2026-10-28)
The main menu runs BEFORE the core pack loads (on the 4 MB machines the front-end is freed first),
so the pointer sprite — which lived only in the core pack's U6W9 block — was never there for the menu:
the menu's pointer blit found no sprite and drew nothing (in Hatari too; nobody had looked at that
screen with a mouse). The front-end pack now carries `FES_CURSOR` (the same 4 + w×h bytes as U6W9) in
the COMMON group; `fe_bind` sets the cursor globals from it, and the core's U6W9 later sets the same
bytes again. Old packs without the section still load (a missing directory entry binds nothing).
(2026-12-30: it is INTRO.PTR's first now, the front end's own pointer in DOS; the core brings the game's ten.)

## The front end's pictures made ready (2026-12-30)
`fe_ready_on` (render/u6_front.h) takes up to 430 KB of the chip pool behind the scene group for its pictures converted to planes (an ST, a 68000 Amiga; there what
Chip RAM cannot hold goes to Fast RAM), with 16 KB left free and at least 160 KB, else the scenes are drawn as on the other machines. Those keep only lists of runs
(under 30 KB), in the tile-dimming cache, idle before play (`intro_scratch`, 128 KB: ranks and noise 12 KB, then the stage and the caption or the runs,
at its end a second screen for the dissolves). Nothing of it outlives the scene: on a 4 MB ST, TT and Mega STe the save template has as much room as before.

## The save template on a 4 MB TT (2026-11-14)
The bot found it: on a 4 MB TT (`--memsize 4 --ttram 0`) a new game had no opening gargoyles and the party no gold.
After the core loaded, 44 KB of the pool was left, and the save template (`SAVE.000`, 142 KB + 16 KB headroom: the
eggs, S)ave, the other levels' objects, what NPCs have said) silently did not load. The code had grown from 556 KB
(2026-11-03) to 951 KB, and the TT spends 460 KB on video: a chunky backbuffer, the screen and a second screen.
- The TT's chunky backbuffer holds 240 rows, not 480: every doubled present clamps to TTH/2 rows and the game
  composes 200 (77 KB, every TT).
- `rdr_low_mem` (render.h): set at boot when there is no Fast RAM and the free pool is short of the core, the
  template and 320 KB for play. The TT then leaves out its second screen (150 KB): single-buffered, as it already is
  in play; a cutscene can tear.
- If the template still does not fit, play starts with "Not enough memory to save: ..." instead of silently.

| 4 MB, no Fast RAM | free after the core | template | free after it |
|---|---|---|---|
| TT, GAME.PRG, before | 44 KB | did not load | — |
| TT, GAME.PRG, now | 268 KB | loads | 113 KB |
| Falcon, GAME.PRG | 368 KB | loads | 213 KB |
| ST, GAMEST.PRG | 301 KB | loads | 145 KB |

## 2026-11-15: the 68000 builds compile the game file for size

A Mega STe tester (TOS 2.06, 4 MB) was told there was not enough memory to save, and a ladder said there was
no dungeon data: the save template had not fitted. Measured in Hatari (MEMINFO.BIN), 4 MB, nothing else loaded:

| machine | free after the pack | free after the template |
|---|--:|--:|
| ST, TOS 1.04, `-O2` | 277 KB | 122 KB |
| Mega STe, TOS 2.06, `-O2` | 220 KB | 65 KB |
| Mega STe, TOS 2.06, `-Os` + hot `-O2` | 445 KB | 290 KB |

TOS 2.06 takes ~25 KB more of the pool, and one desk accessory took the rest. The 68000 builds (gamest, its
KEYPROF and BENCH variants, gamevc, gamevcs) now compile `render/gamedemo.c` with `-Os` (`SMALL_68K` in the
Makefile): the ST program's code went from 1,005 KB to 774 KB. Pathing, the map compose and the combat search
keep `-O2` (`OPT_HOT_BEGIN`/`OPT_HOT_END` in gamedemo.c): `make bench-st` scroll compose 181.2 ms, full
239.8 ms, against 177.5 / 236.5 at `-O2` (all of it at `-Os`: 196.0 / 252.5).

The intro's living-room pan takes a transient 128 KB (270 KB free there on a stock 4 MB ST); when it cannot
be had, the scene now ends unpanned and the intro goes on (it used to end the whole intro).

## 2026-11-16: release builds leave the test hooks out

About 70 headless scenarios (`*.REQ`/`*.BIN` files that make check and the bot stage) lived in the player's
program. `make release` now builds the programs apart in `build/rel` with `U6E_RELEASE`, where `TEST_REQ` in
gamedemo.c reads every such file as absent and the compiler drops the scenario code. A player's folder holds
none of these files, so play is the same code path as the dev build. MENU.REQ, MEMINFO.BIN, DIAG.REQ and the
renderer switches (LIGHTSTY/PLANAR/BLITTER.REQ) stay live.

| program | code, dev build | code, release |
|---|--:|--:|
| GAME.PRG (TT/Falcon) | 969 KB | 670 KB |
| GAMEST.PRG | 774 KB | 521 KB |
| GAMEVC.PRG | 760 KB | 508 KB |

The release GAMEST.PRG at 4 MB, nothing else loaded (MEMINFO.BIN):

| machine | free after the pack | free after the template |
|---|--:|--:|
| ST, TOS 1.04 | 784 KB | 629 KB |
| Mega STe, TOS 2.06 | 727 KB | 572 KB |

## 2026-12-08: the blocking map is rebuilt without scratch

The bot's U6 smoke run stopped at the castle's first door: "opened!", then the party could not step into the
doorway. MD's L)ook commit had added 30 KB of code, and on the bot's machine (a 4 MB Falcon, no Fast RAM, the dev
build with its test hooks) the free pool in play fell from 46 KB to 16 KB, below the full rebuild's 52 KB of work
lists. The rebuild then kept the old map without a word (a temporary console line counted 8 skipped rebuilds in
the first two minutes), so the opened door stayed shut to the party.

- **The full rebuild takes no memory.** Each object's class and bucket are worked out again in a second pass
  instead of kept in two per-object lists (25 KB), and the three bucket indexes are filled from the last object
  back, each bucket's slot counting down from its end to its start, instead of through a cursor per bucket
  (24 KB). The indexes come out byte for byte as before: a `-DBBVERIFY` build (each incremental rebuild checked
  against a full one) ran the bot's castle and bridge on a 14 MB Falcon with no mismatch.
- **The incremental rebuild** no longer keeps a per-object bucket list (24 KB at the full object count); its
  largest piece is now the 16 KB of bucket sums. When it can't have its scratch it hands over to the full
  rebuild, which is only slower.

| 4 MB, no Fast RAM, U6 | code | free after the pack | free in play (after the template) |
|---|--:|--:|--:|
| Falcon, dev `gamef.prg`, 2026-12-07 | 1,035 KB | 201 KB | 46 KB |
| Falcon, dev `gamef.prg`, now | 1,066 KB | 171 KB | 16 KB |
| TT, release `GAME.PRG`, now | 786 KB | 361 KB | 205 KB |

Players run the release program and keep about 200 KB in play on the tightest machine. The dev build was what
the bot ran: at 16 KB in play, other transients (a level change, a save) were close to failing on a 4 MB
machine, and 10 KB more code (MD's lights) then cost the save template, so a new game had no opening
gargoyles. **The bot now runs its own program**, `make bot-prg` (build/bot/gamef.prg): the release Falcon build
with only the three files the bot stages still read (`U6E_BOT`, gamedemo.c `TEST_REQ`; the names are folded at
compile time, so the other scenarios' code is dropped as in a release). 765 KB of code; 1891 KB of pool at boot
on the 4 MB Falcon (the dev build: 1560). The bot so plays what a player runs, in a player's memory; make check
keeps the dev build. The smoke's U6 run plays the same as the baseline taken with the dev build; three long
conversation texts end a character sooner, because the status line's free-pool field has three digits now
(tools/bot/tcmp.py compares such texts up to the shorter one).


## 2026-12-10: the boot check, and a load in less memory

**What the MiSTer showed.** The MiSTer test package (a Mega STe core, 4 MB, mister-be's hard-disk image with its
ACSI driver) ran the *dev* program. Under the UK TOS 2.06 the throne room came up under the castle's roof; under
the US TOS 2.06 the dais steps were missing. Hatari did the same from a copy of the image. Nothing was corrupt:
- the dev program has about 400 KB of test hooks, and with the disk driver (35 KB) the core pack took the whole
  pool ("MEM after_pack_free KB=0"). The UK TOS leaves 22 KB less free than the US one on the same disk, which
  decided between a few KB left and none;
- with nothing left, the indoor map (2 KB, `g_indoor`) did not get its store. Its fallback is "all outdoors", and
  outdoors the roofs are drawn (rules/lighting.md §4), so the castle's roof covered the room. The stacking order
  (`objects_stack_order`, 35 KB of work) did not run, so a tile's objects were drawn in file order and the steps
  went under the carpet. The save template (158 KB) did not load either;
- even from a host folder the dev program never had the template on a 4 MB ST (55 KB after the pack). A 4 MB
  machine must be tested with the player's program (or the bot's, `make bot-prg`), never the dev one.

**The player's program was short too.** Measured with a release build that also reads `LOAD.REQ` and `DUNGEON.REQ`
(a temporary local change, not committed) and the new low-water lines (below):

| 4 MB, no Fast RAM, U6, release | free after the template | lowest during a save, then a load |
|---|--:|--:|
| Mega STe, host folder, before | 261 KB | 50 KB |
| Mega STe, MiSTer disk + UK TOS, before | about 204 KB (estimated) | short: the load fails |
| TT, before | 126 KB | the load fails ("PERSIST load ok=0") |
| Mega STe, host folder, now | 405 KB | 265 KB |
| Mega STe, MiSTer disk + UK TOS, now | 347 KB | 208 KB |
| TT, now | 174 KB | 34 KB |
| Falcon, now | 335 KB | (not measured; the check passes with 175 KB over) |

A load kept the whole save file (143 KB) while it decoded a level from it (about 70 KB): 211 KB at once. Going
down a dungeon level takes 72 KB. "Continue Game" uses the same loader, so on the TT a saved game could not be
continued at all. The TT's code had grown from 786 KB (2026-12-08) to 929 KB, MD's front end, which every
program links: watch this, the margin on the TT is tens of KB.

**Changes.**
- *ST-RAM left to the system* (platmem.c): 32 KB instead of 128 KB on plain TOS. GEMDOS takes its file and folder
  records from its own fixed pool and its disk buffers at boot (EmuTOS bdos/osmem.c, the same design as Atari's
  GEMDOS); the one taker while the game runs is mintlib's malloc behind atexit(), a few KB. With a MiNT, MagX,
  NVDI, EdDI or fVDI cookie it stays 128 KB: a multitasking kernel, or a VDI the vcard backend opens, allocates as
  it runs. +96 KB on plain TOS.
- *Scratch* (platmem.c): 16 KB instead of 64 KB. Only the selftest uses it (8 KB), but without Alt-RAM it came out
  of ST-RAM. +48 KB on every machine without Fast RAM.
- *A load copies the file into the template as soon as it is checked* (gamedemo.c `load_game`), frees the copy,
  and decodes from the template: the peak is the file *or* the decode, not both (143 KB instead of 211 KB). A
  damaged file is still refused before the template is touched; a file too big for the template's buffer is
  decoded from its copy as before.
- *The boot check* (gamedemo.c, right after `rdr_init`, before the front-end): the pool must hold the core pack
  (unless it goes to Fast RAM), the template (save + 16 KB), the larger of a load's copy (save + 16 KB) and a
  level's decode (80 KB), and 8 KB for the indexes and the indoor map (3 KB measured). Short of it, a player's
  program goes back to the desktop and says how many KB more it needs and to start without accessories or
  AUTO-folder programs; a test program goes on (the hooks: a 4 MB ST never fits it). Checked with a 200 KB
  resident AUTO program on a 4 MB Mega STe: "Not enough free memory to play: 151 KB more are needed."
- *2 MB* now says "Not enough free memory to start: the game needs a 4 MB machine." (was "memory init failed").
- *Measuring*: platmem keeps each pool's high-water mark (`chip_peak`, `fast_peak`). With `MEMINFO.BIN` the game
  prints "MEM after video free", "MEM play needs", and "MEM low-water ..." at boot, after `DUNGEON.REQ`'s level
  and after `LOAD.REQ`'s save and load: the least free memory since boot. (The bot's status line is not changed:
  a new field would shift its conversation texts.)

What the check asks for, release programs, 4 MB: U6 1383 KB (TT 1397 free, Falcon 1558, Mega STe 1628 from a
folder and 1570 from the MiSTer's disk); SE 929 KB and MD 1031 KB on the Mega STe (1634 free).

## 2026-12-10: the diet, step 1 — the starting objects are read through

The user's call after the boot check: cut RAM the original's way first, then measure (the original ST program
was 396 KB in all and ran in 1 MB; ours was 1.87 MB of program before any data). Four steps, in order: the
starting objects (this), the save on disk as the working store, one program per game, 4-bit tiles on the ST.

The core pack carries the world's starting objects (the U6WT records, 14 bytes each after the tiles, palette and
passability: 8,343 on U6, 114 KB). They are read once, to fill the object store (`g_wobj`), and never again; the
save template holds the same objects anyway. The pack's file is unchanged; the engine now
- loads the core in two reads with that span cut out (`load_core`; the span from the 26-byte header,
  `pack_objs_span`; a header that makes no sense loads whole, and the magic check then refuses it);
- fills the object store straight from the file, 512 records (7 KB) a read through a transient freed at once;
- counts the core without them everywhere the boot plans (`sz_core`; the check's "play needs" fell 114 KB).

| 4 MB, no Fast RAM, U6, release | free after the template, before | now |
|---|--:|--:|
| TT | 174 KB | 295 KB |
| Mega STe, host folder | 405 KB | 525 KB |
| Falcon | 335 KB | 449 KB |

Checked: the throne room on the 4 MB TT and Mega STe draws every object (steps, throne, orbs, the party).

## 2026-12-10: the diet, step 2 — one program per game

The plan's third step, done second: it is mechanical and gives the most. Every program carried all three
games' code (the SE and MD front ends, rules, use handlers and sound); a player runs one game.

- `make U6E_GAME=U6` (or `SE`, `MD`) defines `U6E_ONLY_U6`; `engine/ruleset.h` turns that into
  `HAS_U6/HAS_SE/HAS_MD` and `GAMES_N`. In a one-game program
  - the game tests `IS_U6/IS_SE/IS_MD` (gamedemo.c; were `g_gd==&gamedef_*`) are constants;
  - `rules_game()` (engine/combat.h) is a constant;
  - the game layer `g_gl` is a constant pointer to that game's const table, so every
    `g_gl->hook ? g_gl->hook(...) : u6_default(...)` folds to one direct call;
  - each SE or MD entry point starts with a one-line guard on what the PROGRAM carries
    (`if(!HAS_SE && !HAS_MD) return;`, `if(!HAS_MD) return;`), so what lies below it is dropped wherever a
    shared caller still names it. Not on the loaded game (`IS_*`): in the all-games program `g_gd` is U6
    until the core pack loads, after the front end and the library lookup, so an `IS_U6` guard there took
    SE for U6 and skipped its scenes (check-se-use caught it). Identifying the game earlier would change
    the front ends (present_frame's SE strip), so the guards are build-time only and change nothing at all
    in the all-games program;
  - `gamedef_for_magic` knows only that game: another game's pack is refused at boot, naming the folder of
    its programs, and another game's DOS files are refused before the conversion (first_start).
- The dev and test programs (no `U6E_GAME`) are unchanged: the macros fold to the old run-time tests. The
  all-games ST program's every function is identical to the build before the split (disassembly compared
  per function, addresses masked); only the layer tables moved, now declared together.
- `make release` builds each game's three programs into `build/rel/{u6,se,md}`; the zip has a folder per game
  (ULTIMA6, SAVAGE, MARTIAN), each with GAME.PRG, GAMEST.PRG, GAMEVC.PRG and CONVERT.TOS, so every name
  stays what it was. `make bot-prg` likewise builds the bot's U6 and SE programs apart.

| player's program | code before -> now | fixed buffers before -> now |
|---|--:|--:|
| U6, TT/Falcon (GAME.PRG) | 908 -> 567 KB | 1,141 -> 1,047 KB |
| U6, ST (GAMEST.PRG) | 689 -> 461 KB | 1,133 -> 1,039 KB |
| SE, ST | 689 -> 517 KB | 1,133 -> 1,087 KB |
| MD, ST | 689 -> 541 KB | 1,133 -> 1,088 KB |

(SE's and MD's programs still carry U6's own code: its front end, magic and ending. Not yet trimmed.)

Spare memory beyond what play needs (the boot check), 4 MB, U6's release program:

| | before the diet | step 1 | step 2 |
|---|--:|--:|--:|
| TT | 14 KB | 135 KB | 420 KB |
| Mega STe | 251 KB | 365 KB | 686 KB |
| Falcon | 175 KB | 289 KB | 723 KB |

On the Mega STe and Falcon the conversation libraries now fit the resident rule (sz_libs + 384 KB), so they
are cached and "free at template" reads lower (263 / 299 KB); that is the cache, which nothing needs. The
4 MB TT still streams them, with 580 KB free at the template. Checked: the throne room on the 4 MB TT and
Mega STe; SE and MD programs boot on the Mega STe (template ok); U6's ST program given SE's pack names the
SAVAGE folder.

## 2026-12-10: the diet, step 3 — 4-bit tiles on the ST

The plan's fourth step, done third: the save stays in memory until a target such as 2 MB needs it on disk.
The ST shows 16 colours but kept every tile as 256 bytes of 256-colour indices (512 KB for 2,048 tiles),
because its lighting, band rasters and conversation palettes all work on the 256-colour values. The
original ST program kept its tiles 16-colour on disk and in memory.

**The store is lossless.** A tile that uses at most 16 of the 256 colours is kept as its colour list (16
bytes: the 256-colour indices, transparent 255 included, unused entries 0) and 128 bytes of 4-bit indices
into that list, two pixels a byte, the left pixel in the high nibble: 144 bytes instead of 256. A tile with
more colours stays 256 raw bytes. Every reader gets the same 256-colour values as before, so nothing
downstream changes. U6: 1,808 of 2,048 tiles fit (318 KB); SE 1,863 (312 KB); MD 1,871 (311 KB).

**The converter builds it once** (mkworld, inside CONVERT.TOS). Counting and repacking 2,048 tiles at every
start took 20 s on an 8 MHz 68000 (8 s to size the store before the memory plan, 12 s to fill it), so the
store is a tail of U6.PAK, after the core and after the SE/MD library tail:

    [core][SE/MD: library tail + its "CLIB" footer][store][u32 store offset]["TPK4"]
    store = [u16 ntiles][ntiles x u8 colours (0 = raw)][the records, in tile order]
            record = colours > 0: colour list[16] + nibbles[128]; 0: 256 raw bytes

A record's place follows from the counts (144 or 256 bytes each), so no offsets are stored.

**The engine:**
- every program reads the footer before the memory plan (`tpk_find`) and cuts the tail off the core
  before it looks for the library tail; the TT, Falcon and graphics-card programs never read the store;
- the ST program (`TILES_PACKED`: the ST renderer alone) counts the store instead of the 8-bit tiles,
  loads the core with the tile span cut out (`load_core`), and reads the store into one allocation plus
  the per-tile counts and record offsets (2 KB + 4 KB);
- the readers go through three accessors: `tile_px` (a tile's 256 pixels: a raw record as it lies, a
  packed one decoded into one of 16 slots, found through a per-tile slot index), `tile_pixel` (one pixel,
  no decode) and `tile_mapped` (the tile through a colour table: the darkening maps the 16-entry list,
  not 256 pixels). The planar caches read pixels only on a miss; the frayed map border, drawn about 235
  times a frame, passes no pixels at all and the renderer asks for them on a miss
  (`rdr_planar_set_src`);
- a pack from an older converter has no tail: the ST program keeps that pack's 8-bit tiles, as before.

Checked in Hatari on the dev ST program: every tile of all three games decodes byte-identical to the
pack's 8-bit tile (TPKCHECK.REQ); the throne room by day and at night, a conversation and the inventory
match the previous program pixel for pixel apart from the flames' and cursor's animation frame; an
8-step walk takes 3,473 ms a step in both, and Hatari's CPU profile of the walk counts 0.07% fewer cycles
(before the border passed no pixels it was 0.6% more: each lookup costs about 500 cycles on a 68000).

The player's ST programs on a 4 MB Mega STe:

| | play needs, before -> now | spare over play needs (the boot check), before -> now |
|---|--:|--:|
| U6 | 1,269 -> 1,075 KB | 686 -> 870 KB |
| SE | 868 -> 668 KB | 983 -> 1,173 KB |
| MD | 953 -> 752 KB | 874 -> 1,065 KB |

(SE's library tail now fits its resident rule, so its "free at template" reads lower: 376 KB, the rest a
cache.) The stock 4 MB TT and Falcon report the same memory to the KB as before: they cut the tail and
never read it. The ST reaches its first full map 0.2 s later in Hatari, whose disk reads cost nothing:
the first screen's tiles are decoded once; it reads 194 KB less from the disk.

The conversion: the stage takes 11.6 s on an 8 MHz ST, 0.5 s on a TT and 2 s on a Falcon. The store
CONVERT.TOS writes on an ST is byte-identical to the host's (SE compared). The converter's disk-space
check now counts the tail; its SE and MD figures were already short (1.5 and 1.7 MB against 3.6 and 4.1 MB
written since their front-end art went into the pack), as were its time estimates and progress weights
for them (first_boot_convert.md §2a): all measured again the same day.

## 2026-12-24: no disk transfer at an odd address

GEMDOS copies the part of a read or write before a sector boundary itself and hands the whole sectors straight to the
disk driver, with the caller's buffer. Their address is then (buffer - file position) mod 2, and the ST's DMA address
register has no bit 0. The packs' sections start anywhere, so about half of the big reads were odd.

HDDRIVER and EmuTOS cope. P. Putnik's ACSI driver (V1.05 demo, 2020, on a hard disk image made for a MiSTer) does not: the
first such read (the opening's art) went over low memory and the driver itself, and all three games bombed at the
start, in every release from v0.9.5-beta to v0.9.8-beta (tried with v0.9.5 to v0.9.8, emulated Mega STe, TOS 2.06).

`plat_fread` and `plat_fwrite` (platform/platfile.c) now send such a transfer through the 16 KB bounce buffer, started
at its odd byte so the sectors land even. Transfers under 512 bytes never reach the driver directly. Everything else is
read in one piece as before.

Checked on that image: the three games start; Ultima VI and Savage Empire walk, save, load and stand where they saved; the image's file
system is sound afterwards. `CONVERT.TOS` was never affected (its packs are the same as the PC's through this driver too).
**Test releases on a hard disk image with a real driver, not only from an emulated folder:** Hatari's GEMDOS folder
has no driver, no sectors and no DMA, so no earlier test could show this.
