# Amiga port — plan

> Provenance
> - Derived from : our own platform/ and render/ interfaces; the user's OpenUA project
>                  (~/dev/OpenUA, GPL-2.0-or-later, same author), whose Amiga backends run on a
>                  real A500 + ACA500plus (ECS) and an A1200 + IceDrake (AGA): platform/amiga/,
>                  docs/toolchain-amiga.md, docs/headless-retro-harness.md,
>                  .claude/skills/run-amiga-port/.
> - Hardware refs : the Amiga Hardware Reference Manual (copper, bitplanes, Paula, CIA);
>                  the OS calls are named at each use in the code, as on the Atari side.
> - Status       : plan 2026-12-17; steps 1-5 built, step 6 the converter, first start and packaging
>                  built 2026-12-18 (the bots still to run). See Status.

## What carries over unchanged

- `engine/` and `dataformats/` compile with OpenUA's m68k-amigaos GCC 16
  (`~/dev/toolchains/amigaos-gcc16`) with no change (checked 2026-12-17: every file, -m68020
  -msoft-float -noixemul). The 68k assembly (`u6lzw_68k.s`, `c2p_asm.s`) assembles too.
- The renderer draws into one 8-bit indexed back buffer (`render/render.h`); a backend only
  presents it (`render/render_backend.h`). Lighting, raster bands and conversation palettes
  work on the 256-colour values, so no game code knows the display.
- The platform layer is by intent (`plat_alloc_chip`, `plat_fopen`, `plat_ticks_200hz`,
  `plat_dma_music_start`, `plat_midi_queue`, `plat_psg_voice` ...). The Amiga gets twins of
  the eight files; their callers stay as they are.
- Memory: the boot already decides what is resident and what streams from the free pools.

## What has to change

1. **`render/gamedemo.c` calls TOS directly** in 19 kinds of call, ~350 sites, nearly all
   console text: Cconws 298, Crawcin 13, Vsync 10, Supexec 6, Fopen/Fcreate/Fwrite/Fread/
   Fseek/Fclose 18, Dsetpath/Dgetpath/Dsetdrv 6, Pexec 3, Pterm0 2, Setscreen, Setpalette,
   Malloc, Kbrate 1 each. They go through the platform layer (a `plat_con_*` console pair and
   the existing file/time/memory calls). The Atari programs must stay function-for-function
   the same (compare `nm --size-sort` before/after, as for the one-program-per-game split).
2. **Platform twins** (`platform/amiga/`):
   - detect: chipset from GfxBase->ChipRevBits0 (AGA/ECS/OCS), CPU from SysBase->AttnFlags,
     RTG from Picasso96/CyberGraphX presence;
   - memory: AllocMem MEMF_CHIP for display and sound, MEMF_ANY (fast first) for the rest;
   - files: dos.library Open/Read/Seek/Write;
   - input: an input.device handler at priority 100 taking rawkey and rawmouse, rawkeys
     mapped to the Atari IKBD scancodes the game already reads (OpenUA's way: keyboard.device
     owns the CIA-A interrupt, so the handler is the only clean hook);
   - time: a VERTB interrupt server for the VBL count, a CIA-B timer for the 200 Hz tick and
     the music tick;
   - sound: Paula. The STE/TT/Falcon "DMA sound" API (pre-rendered PCM streaming + the effects
     mixer) maps onto one looping Paula ring, as OpenUA does; the PSG tunes and effects play as
     square-wave voices on Paula; MIDI goes out of the serial port at 31250 baud (done: see Status).
   - console: dos.library PutStr to Output(), mirrored to a log file for the test harness.
3. **Display backends** (`render/rdr_aga.c`, `rdr_ecs.c`, `rdr_rtg.c`):
   - **AGA** (A1200/A4000): 320x200, 8 bitplanes, 256 colours of 24 bits through BPLCON3's
     banks, a copper list we own, chunky-to-planar at present (OpenUA's masked-swap transpose
     is the starting point; our TT c2p writes interleaved planes, the Amiga wants separate
     ones). Same 256-colour path as the TT and Falcon.
   - **ECS/OCS** (A500/A600/A2000): 32 colours, 5 bitplanes. The ST's reduction machinery
     already exists (tools/quant.h median cut, pack sections U6WW palette, U6WX bands, U6WY
     conversation palettes, the portrait dithering); ECS runs it with a budget of 32 and the
     STE's 4096-colour gamut, and the copper replaces the Timer-B raster, so band changes cost
     the CPU nothing and need no interrupt.
   - **RTG**: a Picasso96 / CyberGraphX 8-bit chunky screen, the counterpart of our
     graphics-card build (done: see Status, step 5c).
4. **The converter** (CONVERT.TOS) gets an Amiga build the same way, so a player converts the
   DOS files on the Amiga itself.
5. **Test harness**: Amiberry (the flatpak, 8.5.0) headless on Xvfb, a driver patterned on
   OpenUA's run-amiga-port (boot, wait on the log, keys with xdotool one at a time, screenshot),
   the game drive a host folder mounted as DH0: so the TEST_REQ/BOT.REQ files work as with
   Hatari's GEMDOS drive. Our own driver kills only the PID it started. The four check suites,
   the smoke test and the bots then run against the Amiga build too.

## Machines and memory

- First target: **A1200 (68EC020, AGA) with fast RAM**, the usual owner's setup; then ECS with
  an accelerator (OpenUA's real ECS test was an A500 + ACA500plus).
- A stock A1200 has 2 MB of chip RAM; we need about 4 MB today. That is the held
  "save on disk" step and more (memory-diet plan), to be decided when we get there.
- A bare 68000 at 7 MHz with 1 MB is not a target.

## Order

1. Console and the other direct TOS calls through the platform layer; Atari programs unchanged.
2. `make game-amiga`: platform twins, links to a hunk executable, runs the self-test text in
   Amiberry, harness driver in place.
3. AGA backend: the game boots and plays in Amiberry; the four suites pass on the Amiga build.
4. Paula sound and serial MIDI.
5. ECS backend at 32 colours; RTG. (Done: 5a, 5b, 5c.)
6. The Amiga converter, the release packaging (zip / ADF), bot runs. (Done: the converter, first start, icons, zip;
   no ADF; Martian Dreams and Savage Empire bot-played to the end on the A1200, 2026-12-22.)

## Status

- 2026-12-17: steps 1 and 2 done, step 3 well along. The 15 Atari programs and both Atari self-tests
  are byte-identical to before the refactor; only a symbol-table size in the startup header changes
  with the build folder's name. `make game-amiga` builds `build/amiga/U6E` with m68k-amigaos-gcc 16.
  On an emulated A1200 (Amiberry, Kickstart 3.2, 4 MB chip + 8 MB fast):
  - the dev program boots into U6's game screen in Lord British's throne room, right colours;
  - the player's U6 program (`U6E_RELEASE=1 U6E_GAME=U6`, with `MENU.REQ` as the release ships it)
    plays the whole opening and shows the title menu; Escape skips, the menu and play take keys;
  - the arrow keys walk the party, `L` looks with the crosshair;
  - `make check-amiga` (the platform self-test: pools, files, timing) passes in 20 s;
  - `make check-se-use-amiga` and `make check-md-use-amiga` pass, their test lines identical to the
    Atari runs' (SE 254 s, MD 411 s at A1200 speed). The pass lists are shared with the Atari targets
    (`se-use-verify`, `md-use-verify`).
- 2026-12-17, later: the mouse and step 4 done.
  - Mouse: the pointer moves and the buttons click (the party walks to a clicked place).
  - DMA music (`platdma_amiga.c`): the prerendered songs stream through a 32 KB chip ring on AUD0+AUD1,
    started by one DMACON write so both run in step. Paula's period is rounded (283 for 12517 Hz songs
    = 12533 Hz, 2 cents sharp); the play position comes from the E-clock, so song time stays right.
    The effects mix into the same ring as on the STE/Falcon. Measured: a recording matches the song file
    at 0.995 over 58 s; song changes; SE's 34 effects at the right moments (0.86-0.998).
  - PSG (`platpsg_amiga.c`): the YM2149 tunes and effects as Paula voices, A on AUD0, B on AUD1,
    C on AUD2+AUD3 (centred); while a DMA song plays, AUD0/1 are the song's and only voice C sounds.
    Tones are squares of 64 down to 2 samples a cycle, picked so Paula's period stays at 256 or more;
    noise is a 2048-byte 17-bit LFSR. The ST tunes match a host render at 0.93-0.98; U6's wall bumps
    play at 309 Hz, centred (an effect restarts AUD2 and AUD3 together, or Amiberry lets them drift
    half a cycle apart).
  - MIDI (`platmidi_amiga.c`): the serial port at SERPER 113 PAL / 114 NTSC (31113/31127 baud, within
    0.5% of 31250), taken from misc.resource, bytes sent from the TBE interrupt. The Amiga's events
    for the opening match the Atari TT build's, all 254 in order.
  - Quitting (Ctrl-Q, Y) returns to the shell and the game starts again cleanly: the pools, the display
    and the serial port are given back. Two exit bugs found on the way: the system (timer device,
    graphics.library, frame interrupt) was closed before the atexit handlers ran, while the music
    timer's interrupt still used it; and nothing freed the memory pools (TOS does, AmigaOS doesn't).
    `sys_close` is now registered first so it runs last, and the pools and the display have handlers.
  Not yet tried: the bots.
- 2026-12-17, step 5a: the OCS/ECS display (`render/rdr_ecs.c`), 16 colours from 4096 in 4 bitplanes, with
  the ST's host-quantised data unchanged (U6WW palette + LUT, U6WX bands, U6WY conversation palettes,
  U6WZ cycle slots, the U6WS 4-bit companions: `g_is_ste` is on for ECS, which has the STE's gamut).
  At present each row goes through its band's 256->16 LUT, then c2p-68k with 4 planes. The band
  palette switches are copper WAITs at the right edge of the line above, so the 16 moves land in the
  horizontal blank (no Timer-B interrupt, no CPU). Two copper lists: a palette change is built into
  the one not running and switched at the next frame. The game treats ECS like the ST where the
  16-colour data is concerned (`LC_SCREEN()`: the crimson gate's ring LUT, the title menu's bands),
  all under `HAVE_RDR_ECS`, so the Atari sources preprocess identically (96 configurations checked).
  The ST's speed paths (the native-planar map, the per-row portrait colours) are not used.
  Seen on an emulated ECS machine (`AMIGA_MACHINE=ecs`: A600 chipset, 68020, 2 MB chip + 8 MB fast,
  Kickstart 3.2): the opening, the title menu and the game screen in the ST's colours.
- 2026-12-18, step 5b: 32 colours on ECS in play. The host converter (tools/mkworld.c, host build only,
  not CONVERT.TOS) writes a 1 KB file beside each pack: `build/U6.PAK` -> `U6ECS.PAK`, `SE.PAK` ->
  `SEECS.PAK`, `MD.PAK` -> `MDECS.PAK`; on the Amiga it is always `U6ECS.PAK` beside `U6.PAK`. The packs
  themselves are byte-identical (checked for U6, U6FE, SE and MD). Format: `[4 "U6EC"][u8 32][32 x {r,g,b}
  4-bit levels][256 LUT][u8 nb][nb y0][nb x 32 x 3][nb x 256 LUTs][u8 ncyc][ncyc x {first, n}]`.
  - Band 0 (rows 0-181): the ST's method with 29 general colours + the 3 fire slots (U6WZ's samples), 4-bit.
    Weighted colour error: U6 27.96 (the ST's 13 + 3, 3-bit) -> 18.44; SE 14.04; MD 13.48.
  - Band 1 (the command bar, rows 182-199): band 0's 32 with at most 16 slots changed, the number of colour
    moves that fit in the horizontal blank: the bar's own 16 (median cut) go onto band 0's least-used slots.
    Background colours on both sides of the band line (the message box's parchment, the frame, black ink)
    keep band 0's slot unchanged, so the box has no seam at the line (the ST's 16 have one). Slots changed:
    U6 15, SE 11, MD 5.
  - The backend (`rdr_ecs32_data`, render.h, HAVE_RDR_ECS) knows the game's own palette by its LUT pointer
    (`g_lc_lut`, `g_lcx_lut`; nothing else installs them) and shows the file's 32 in 5 planes then; every
    other palette (front end, cutscenes, conversation portraits) stays 16 in 4 planes. Going to 5 planes
    converts the whole screen once (plane 5 would be stale). The copper writes only the colours that differ
    at a band line; band 0's cycling slots get a move in a band below only if that band's LUT can use them.
  - Seen in Amiberry (ECS): U6's throne room in 32 colours, much closer to the VGA reference (red floor,
    cream parchment, where the ST's 16 give brown and grey); SE's conversation and feast; MD in play.
  - Atari: the 15 game programs are identical in code and data to the commit before (the only bytes that
    differ are the symbol table's size and object paths: build the two sets in folders whose names have
    the same length, or compare only text and data).
- 2026-12-18, step 5c: graphics cards (`render/rdr_rtg.c`, HAVE_RDR_RTG). An 8-bit Intuition screen on the card's
  mode, a borderless backdrop window over it whose pointer is an empty sprite (the game draws its own), presents by
  WriteChunkyPixels from the same chunky back buffer, the palette by LoadRGB32; no flip, no bitplanes, 12 bytes of
  chip RAM. The 320x200 sits in the middle when the card's smallest 8-bit mode is bigger. The opening's scroll
  copies the window into the back buffer and pushes it, as `rdr_vcard` does.
  - Choice (`detect_amiga.c`): OCS/ECS + a card = the card; AGA + a card = AGA unless `RTG.REQ` is beside the
    game; `NATIVE.REQ` keeps the chipset's display. If the card's screen won't open, `rdr_init` (render.c, Amiga
    only) falls back to the chipset's display.
  - The card's mode is found by walking the display database (NextDisplayInfo): available, ID above the chipset's
    monitors (they end at DBLPAL, 0x000A9xxx), depth 8 (a card lists each depth as its own mode), smallest at least
    320x200. `BIDTAG_DIPFMustHave DIPF_IS_FOREIGN` finds nothing: Picasso96's uaegfx modes don't set the flag
    (their properties are 0x00100380, uaegfx 320x200x8 is 0x50001000).
  - Seen in Amiberry (ECS + 68020 + UAE graphics card, Workbench 3.2 + Picasso96): U6's opening, menu and throne
    room in the full 256 colours; walking, Look, the pointer and a click to walk. `make check-amiga` reports
    "video: RTG card" there; SE's and MD's use suites pass with the card (`AMIGA_MACHINE=rtg`), and on the A1200.
  - Proof that the card is in use: Amiberry's log has `SetSwitch() - Picasso96 320x200x8`, and the self-test's
    video line says "RTG card". A screenshot alone misled me: the original's art is dithered too, so the ECS
    16 colours and the card's 256 look alike in the opening; the throne room's floor and parchment tell them apart.
  - Atari: the 15 game programs are identical in code and data to the commit before.
- 2026-12-18, step 6 (part): the converter, the first start, the icons, the zip.
  - `CONVERT` (`make convert-amiga`): the same tools/convert.c and converters as CONVERT.TOS, built with
    `-DU6E_AMIGA -include tools/cv_amiga.h`. Its screen is ANSI to the console (`Output()`), keys by `SetMode`
    raw + `WaitForChar`; files by `Lock`/`Info`/`DeleteFile`/`Rename`/`Examine`/`ExNext`; memory by
    `AvailMem`. cv_amiga.c maps `./NAME` to `NAME` (in AmigaDOS "." is not the current directory, a
    leading "/" is the parent). 128 KB stack (libnix's `__stack`). No doubles: libnix routes them to
    mathieeedoubbas.library from LIBS:, so mkworld's log figures are integers on the Amiga (same text).
  - It writes U6.PAK, U6FE.PAK (U6), SAVE.000 and the 32-colour U6ECS.PAK. On the A1200 (Amiberry at
    real speed) U6 99 s, SE 35 s, MD 64 s; all three games' packs `cmp`-identical to the PC's, the
    saves differ in the 1-byte timestamp.
  - It found a 68000 bug in the shared quantiser: Martian Dreams' story scene 4 came out in one colour
    from CONVERT.TOS too (first_boot_convert.md §3, 2026-12-18). Fixed in tools/quant.h; the PC's packs
    are unchanged, CONVERT.TOS's U6/SE/MD packs now match the PC's.
  - First start (platform/firstrun.h, render/gamedemo.c): the game with only DOS files beside it says
    "about N minutes on this computer", runs CONVERT on a key and starts the game when it is done.
    The estimate: the A1200's times scaled by a speed probe (the Atari's memory loop timed by
    `DateStamp`; 86 on the A1200, steady over 8 runs). CIA-A's time-of-day counter, read directly, did
    not step once a frame in Amiberry.
  - Started from Workbench, libnix opens `__stdiowin` for the text: the game's is
    `CON:0/12/360/180/u6e/AUTO/CLOSE`, CONVERT's the same size (the default, a few lines with WAIT, cut
    the converter's screen off). Seen on the A1200 booting Workbench 3.2 (`AMIGA_MACHINE=a1200wb`):
    the folder shows both icons, the game's icon opens the notice, the converter runs in that console,
    the opening follows. Workbench passes over GOG's `goggame-*.info` (not an icon) without a word.
  - Icons (tools/amiga/mkicon.py): a Workbench tool icon for the game (an ankh), one for CONVERT (a disk,
    an arrow, a pack), a drawer icon per game folder; 2 planes in the Workbench's 4 colours, no
    position (Workbench places them).
  - `make release`: each folder gets U6E, CONVERT and their icons, the zip a drawer icon per folder; the
    programs keep the x bit (a host folder mounted on an Amiga refuses a file without it).
  - Not made: an ADF (MD's program and CONVERT pass a DD floppy's 880 KB) or an LHA (no LHA writer on the
    host; Lhasa only extracts). The player unpacks the zip on a PC (or with an Amiga unzip) and copies
    the game's folder over, beside their DOS files.
  - Not yet: a real Amiga. The bots: Martian Dreams and Savage Empire won on the A1200 (Amiberry) on
    2026-12-22, every bug found being the bot's own, and on a plain 68000 (the A500 machine with fast RAM, its
    CPU unthrottled) on 2026-12-23, which found three bugs all machines had (docs/design/bot_harness.md §5).
- 2026-12-18, a 68000 Amiga: nothing in the engine needs a 68020 (the same code is GAMEST.PRG on the
  ST); `-m68020` was the A1200's flag. `make AMIGA_CPU=-m68000 game-amiga` builds one (573 KB for U6), and on
  `AMIGA_MACHINE=a500` (68000 at 7 MHz cycle-exact, ECS, 1 MB chip + 8 MB fast, Kickstart 3.2) it loads
  the save and walks (pools: 886 KB chip, 6.3 MB fast). It is slow: a step's map redraw spreads over
  0.5-1.2 s, against about 80 ms on the 68020 ECS machine (video of six steps each, the map window's
  changed pixels per frame). The ECS present converts the whole picture in C every frame; the ST is
  quick at 8 MHz on its 68000 paths (c2p_st.s, ppresent_st.s, the map drawn native-planar). Those are
  for the ST's interleaved planes; the Amiga's are separate bitplanes, so they need adapting.
- 2026-12-19, the 68000 Amiga made playable (A500/A600/A2000 with fast RAM):
  - The slowness above was not the drawing. `plat_ticks_200hz` divided a 64-bit E-clock count, which a
    68000 does in a long libgcc routine (a 68020 has DIVU.L), and the game reads the clock very often.
    It now runs from a base that moves on in whole seconds, so a read is 32-bit work (plattime_amiga.c).
    A 4-step walk on `AMIGA_MACHINE=a500` (AUTOWALK): 29071 -> 4041 ms a step (compose 2031 -> 161,
    the NPCs 26305 -> 3772, present 720 -> 95), against 3279 ms on an 8 MHz ST. A pure-CPU check (the
    OPL synth loop) ran at 85% of the ST's speed, as 7.09 against 8 MHz should.
  - The ST's native-planar map runs on ECS (rdr_ecs.c includes render/planar_tile.h, planar_cache.h and
    planar_layers.h, moved verbatim out of rdr_st.c; the ST's objects are unchanged). The composite stays
    in the ST's interleaved layout; `prow` and `ppresent_at` copy it into the separate bitplanes (bytes,
    since a plane word's halves are 8-px groups). It is on for a 68000 (`AttnFlags` without AFF_68020),
    with 4 planes, so in play it stays at 16 colours (rdr_ecs32_data skips the 32-colour file); a 68020
    keeps the chunky path and its 32 colours. `ECSPLANAR.REQ` (dev builds) forces it on.
  - With the planar map the pointer is a hardware sprite: sprites 0-3 as two attached pairs (15
    colours, registers 17-31, set from the band the pointer is in), placed from a VERTB hook.
  - gamedemo.c: `HAVE_RDR_PLANAR` (ST or ECS) guards the planar code, and `PLANAR_SCREEN()` stands for the
    ST-only `rdr_active_backend()==0` tests; the Atari programs build byte-identical (only the object
    folder's name in the debug symbols differs).
  - The 68020 ECS machine with `ECSPLANAR.REQ`: compose 169 -> 38 ms a step, present 78 -> 22; the map's
    pixels and the pointer's match the chunky path's (AUTOWALK skips draw_border_tiles, so its chunky
    shots lack the map's frayed edge; the game loop draws it).
- 2026-12-24, Chip RAM on a 1 MB machine: Ultima VI in play left 31 KB of the 886 KB chip pool, and a load answered
  "Not enough memory to restore." with 4 MB of Fast RAM free: the engine takes its working buffers with
  `plat_alloc_chip`, which on an Atari is just main memory. Now only the display and Paula's ring ask for real Chip RAM
  (`plat_alloc_dma`); what `plat_alloc_chip` cannot fit goes to the end of the fast pool, in 4 KB steps, and a mark holds
  both positions (platmem_amiga.c). Savage Empire and Martian Dreams had room (694 and 662 KB), so their runs never saw it.
- Testing sound and MIDI:
  - `AMIGA_SOUND=FILE` records Paula (SDL3's disk driver; the flatpak reads `SDL_AUDIO_DRIVER`, not
    SDL2's `SDL_AUDIODRIVER`). Under host load the recorder drops blocks of samples: allow a lag search.
  - `AMIGA_MIDIOUT=aseqdump` sends the serial port's MIDI to `aseqdump` (start it with `stdbuf -oL`).
    Amiberry won't open a pty as its serial port. A Hatari run for comparison needs its own config
    (`-c FILE` with `[Midi] sMidiOutPortName = aseqdump`), or it uses the hatari.cfg MIDI port.
- Driver: `tools/amiga/run.sh` (suite / shots / keys / sys) with the machine in `tools/amiga/a1200.uae.in`
  (`AMIGA_MACHINE=ecs` and `rtg` pick `ecs.uae.in` and `rtg.uae.in`); Kickstart from `$AMIGA_KICK`, display
  `$AMIGA_DISPLAY` (default :151, one emulator per display). The rtg machine boots Workbench 3.2 from a
  read-only system drive, `$AMIGA_SYS` (default `~/.cache/u6e-amiga/sys`), made once with
  `run.sh sys SRC` from a Workbench 3.2 folder with Picasso96 installed (OpenUA's test folder has one);
  the game folder is still DH0:.
- The chunky-to-planar conversion is the user's MIT c2p-68k, copied from OpenUA into
  `third_party/c2p-68k` (VENDORED.txt says what and from which commit).

- 2026-12-25, the first release packaging (a preview in the zip of 0.9.10):
  - `make release RELEASE_AMIGA=1` puts two programs in each game's folder: `U6E` (68020 or better, as the bots played
    it on the A1200) and `U6E68000` (`AMIGA_CPU=-m68000`, as on the A500 and the MiSTer), each with the game's icon.
    `CONVERT` is built for a 68000 only and serves every Amiga: 112 s for Ultima VI on the A1200 (99 s as a 68020
    program), 565 s on the A500 (the notice had said 7 minutes; the host was busy). SE 40 s and MD 68 s on the A1200.
    All packs are the PC installer's, byte for byte.
  - `U6E` on a 68000: libnix's start code has its own check (`__cpucheck`, start list 48), which shows an alert with
    the number 00068020 and exits; later entries of that list already use 68020 instructions, so a check in main() is
    too late. platos_amiga.c defines `__cpucheck` itself in the same place and says which program to start, on the
    Shell's console or, from the Workbench, in a window for 8 seconds.
  - Seen in Amiberry: Kickstart 2.04 and 3.1 (A500), 3.0 (A1200) and 3.2 start the game; 1.3 stops with libnix's
    "utility.library failed to open". `AMIGA_MACHINE=a500wb` boots Workbench 3.2 on a 68000: both icons.
  - Memory (`AMIGA_FAST`, `AMIGA_CHIP` in run.sh): 4 MB of fast RAM are enough for all three games, with 1 MB of
    Chip RAM on the A500 and 2 MB on the A1200; Ultima VI saved and loaded so on both, Martian Dreams was started,
    saved and loaded on the A500. With 2 MB of fast RAM the A1200 still starts, the A500 lacks 144 to 468 KB and says
    so (the message is the Amiga's own now).

## Talks on the original chipset (2026-12-24)

Recorded at 25 frames a second, a talk on the A500 opened with four seconds of the old picture in the new
colours and closed with two or three seconds of the reverse, and every face was wrong. `render/rdr_ecs.c` now has what the ST has:

- **The picture and its colours change together.** `rdr_pal_hold` makes the palette calls prepare only; the running copper
  list keeps the old colours, plane count and planes. `rdr_pal_begin` sends the presents to the other plane set (a copy of the
  shown one, so what is not redrawn is right). `rdr_pal_commit` builds one new list with the new planes and colours; COP1LC
  takes effect at a vertical blank, so all of it changes in one frame.
- **The face's row colours** (palette_lowcolor.md, "Portrait line colours"). The engine drew the face for them, but the
  call that loads them was compiled for the ST alone, so four of the face's 16 colours were whatever the table held. The copper waits at the
  right edge of the line above each of the 64 rows and moves four colours into registers 12-15: 640 words a list and no CPU
  time. Below the face the game's own bands come back, also as on the ST; where the game shows the converter's 32 colours
  (68020 and up) those come back, in 5 planes. Their registers 16-31 are loaded at the top of the screen, as the rows above do
  not use them: the change below the face then fits in the blank. The face's parchment takes the tint of those 32 (`rdr_ecs32_rgb`).
- **A black border.** The border shows colour 0. BPLCON3's BRDRBLNK makes it black on an ECS Denise. For the OCS one and
  the ST the converter now puts each scene's darkest colour in slot 0 (`build_lc_freq`): of Ultima VI's scenes only the forest path had
  another (a green), and Savage Empire's and Martian Dreams' packs come out the same as before.

`make check-amiga-talk` (`tools/amiga/talk_frames.sh`) records a talk on the A500 and on the 68020 machine and wants the picture to
change as a whole exactly twice.

**On the MiSTer** (Minimig core of 2026-12-05 as a 68000 at 7 MHz, ECS, 1 MB chip and 8 MB fast RAM, Kickstart 3.1, a 40 MB FFS image on its
IDE port): all three games start, take a new character, play, talk, save and load. That was with the first of the three
changes; the other two have been seen in Amiberry only. No sound was heard (a board without speakers).
Again on 2026-12-27 with 0.9.12, from drawers the PC installer made: the same, and the face and talk changes are right there too. A turn in the
opening fight took 3 to 4 seconds, a talk opened in about two. Shots taken once a second caught what no check looks for: two strips, 8 pixels wide,
at the map's edges for a tenth of a second (black, or a talk's yellow). The map's part begins and ends half way through a 16-pixel group; when the
whole screen had to be converted again, groups 0 and 10 came with the old pixels of the chunky buffer and the map was laid over them only at
the end. `pm_edge` (render/rdr_ecs.c, and rdr_st.c) now puts the map's own pixels back row by row. The conversion itself came from a step taken with
a message up, which ran a talk's end without a talk (SE and MD set the game's palette there): it does not any more.

## Pitfalls already found by OpenUA (keep)

- `m68k-amigaos-strip` corrupts hunk executables: strip at link time with `-s`.
- A Shell-launched program has a ~4 KB stack: swap to an AllocMem'd stack with StackSwap.
- Amiberry: `-f` is not the config flag (use `--config`); `sound_output=exact` or audio
  capture is silent; an instant xdotool click is invisible (the button is sampled at 50 Hz),
  so press, wait 0.3 s, release; one key per xdotool call, window focused first; the flatpak
  takes DISPLAY from the launching shell, not from `--env`. Its X11 socket is shared only when
  no Wayland session shows: launch with `env -u WAYLAND_DISPLAY` and `--socket=x11`, or SDL
  reports "x11 not available" and nothing boots. The sandbox also has its own /tmp and /var/tmp: a
  config or game folder there is invisible to it ("loading file ... failed").
- Kickstart 3.2 in Amiberry reports an A1200 as AA_MLISA without AA_LISA in ChipRevBits0: test any
  AA bit, not ALICE and LISA both, or the A1200 is taken for ECS.
- A log line is not proof the screen is drawn: wait, take the frame and look at it.
- `run.sh` stops the emulator on its display before it starts one: two runs on one display stop each
  other. Give each concurrent run its own `AMIGA_DISPLAY`. Don't edit `run.sh` while a run is going:
  bash reads the script as it goes.
