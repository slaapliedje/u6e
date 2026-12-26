# u6e — Ultima VI for the Atari ST, TT and Falcon

A from-scratch, clean-room reimplementation of the **Ultima VI: The False Prophet** engine for
the Atari 68000 line, written in C11. One source tree builds for a plain 4 MB ST, the TT030,
the Falcon030 and VDI graphics cards, and picks its display path at run time. An **Amiga version**
is available as a first preview (see [On an Amiga](#on-an-amiga-preview)).

You need **your own copy of the DOS Ultima VI data** (GOG sells it). This repository contains no
game data: the engine reads the original files you provide, as ScummVM/Nuvie and other engine
remakes do.

## Status

The whole game is playable from the intro to the ending:

- **Front end:** the animated intro, title menu, character creation with the gypsy's questions,
  and the gargoyle opening, using the original art and music.
- **World:** the full surface, the dungeons and the gargoyle lands. NPCs follow their daily
  schedules, and there is day and night, light sources, eclipses, moongates, the orb, ships,
  skiffs, rafts, horses, wind and ship cannons.
- **Conversations:** every NPC's conversation script runs on our own interpreter, with the
  original portraits.
- **Systems:**
  - combat, with the A)ttack crosshair, missiles, and foes that cast;
  - all 80 spells, reagents and spellbooks;
  - shrines, mantras and leveling;
  - equipment, containers, pushing, levers, doors and keys;
  - resting, food and healers;
  - joining and leaving the party.
- **Saving:** S)ave writes a ScummVM/Nuvie-format save, so a save can be loaded in either engine.
- **Music:** the DOS songs, played through the YM2149 sound chip on any Atari, a Roland MT-32 or
  General MIDI module on the MIDI port, or pre-rendered AdLib audio through STE/TT/Falcon DMA sound.
  With `U.PRG` from your ST disks in the game folder or a folder named `ST`, the ST release's own YM
  tunes too, the default without DMA sound. F9 cycles through the sources.

Speed (idle frame rate, measured in Hatari): about **13 fps on a stock TT** and **11 fps on a
stock Falcon**, both with no Fast RAM.

**Savage Empire and Martian Dreams** run on the same engine, each from its own programs: every
rule found in their DOS games is built, from the intro and character creation to the ending, and our
test bot has played each from a new game to its ending ([docs/design/se_md_checklist.md](docs/design/se_md_checklist.md)).

What is still rough is listed under [Known issues](#known-issues). This is a **test release**:
expect bugs, and please report them (see [Reporting bugs](#reporting-bugs)).

| Machine | Binary | Display |
|---|---|---|
| ST / STE / Mega ST (68000, 4 MB) | `GAMEST.PRG` | 16 colours, quantised palettes per scene and per portrait |
| TT030 | `GAME.PRG` or `GAMETT.PRG` | 256 colours (TT low) |
| Falcon030 (stock, no FPU needed) | `GAME.PRG` or `GAMEF.PRG` | 256 colours (VIDEL) |
| Graphics card (NVDI/EdDI), 68020+ | `GAME.PRG` | through the card's VDI driver |
| Graphics card on a 68000 | `GAMEVC.PRG` | through the card's VDI driver |
| Amiga, 68020+ with fast RAM (preview) | `U6E` | 256 colours on AGA or a graphics card, 32 on OCS/ECS |
| Amiga, 68000 with fast RAM (preview) | `U6E68000` | 16 colours on OCS/ECS |

`GAME.PRG` is the unified 68020+ binary: it detects the TT, the Falcon or a card at start-up. No
FPU is required anywhere. A 4 MB machine works; the engine streams the intro and front-end art
when RAM is short.

## Playing it

### From a release, with the PC installer

The release zip holds the programs, `CONVERT.TOS` and an installer for Windows and Linux, and no game
data. Unpack all of it on your PC, put the card for your Atari or Amiga in, and start `U6E-INSTALL.EXE` (Windows) or
`./u6e-install-linux` in a terminal (Linux). It finds your DOS games, asks which computer and which card, converts
the games on the PC and copies what the game needs, one folder per game. Your DOS files and any saved
games on the card stay as they are. An Atari's card needs a FAT16 partition for TOS to read it. If it holds hard
disk images instead (ZuluSCSI, MiSTer and the like), the installer can write into a FAT16 partition of one
of those. Such images work on a MiSTer's Atari ST core and in emulators, but nobody has tried one with a real card
in a real Atari yet, so let it back up the image first
([docs/design/pc_installer.md](docs/design/pc_installer.md)).

### From a release, by hand (no PC needed)

The zip's programs and `CONVERT.TOS` are in one folder per game: `ULTIMA6`, `SAVAGE` and `MARTIAN`.

1. Make a folder on your hard drive or CF card, with about 14 MB free.
2. Copy every file from your DOS `ULTIMA6` folder into it, then the program for your machine (see
   the table above) and `CONVERT.TOS` from the zip's `ULTIMA6` folder.
   Or, for Ultima VI from the Atari ST floppies: copy every file from all the disks, with their
   `SAVEGAME` folder, to a folder named `ST` inside it. The ST's own colours and YM music then
   come with it, and the DOS version's music does not.
3. Run the program from the desktop. The first time, it offers to convert your files and says how
   long that takes: about 8 minutes on an 8 MHz ST, 1 to 2 minutes on a stock TT or Falcon. It then
   starts the game ([docs/design/first_boot_convert.md](docs/design/first_boot_convert.md)).

Savage Empire and Martian Dreams install the same way, each in its own folder with its DOS files
and the programs from the zip's `SAVAGE` or `MARTIAN` folder. Their conversions need about 3.7 MB
and 5.6 MB besides the DOS files, and take 2 to 3 minutes on an ST, under half a minute on a TT or
Falcon.

### On an Amiga (preview)

The Amiga version plays all three games in an emulator and on a MiSTer, but nobody has tried it on a
real Amiga yet, so please tell us how it does on yours. It needs Kickstart 2.0 or later and 4 MB of
fast RAM.

The easiest way is the PC installer (above): choose your Amiga there, and it puts a finished drawer on a card or
into a folder. Copy the drawer to the Amiga's hard disk and start the program in it. By hand:

1. Make a drawer on the hard drive with about 15 MB free and copy every file from the DOS game's folder into it.
2. From the same game's folder in the zip, copy `CONVERT` and the program for your Amiga: `U6E` for a 68020 or
   better, `U6E68000` for a 68000 or 68010. Take their `.info` files too.
3. Double-click the program. The first time, it offers to convert your files and then starts the game.

How it works: [docs/design/amiga_port.md](docs/design/amiga_port.md).

Skip to [Controls](#3-controls).

### 1. Build the files on a PC (for developers)

`make release` needs no game data and writes the release zip to `build/`. To build the data packs on
the PC as well:

You need `m68k-atari-mint-gcc` (see [docs/design/toolchain.md](docs/design/toolchain.md)), a host
C compiler, `make`, and optionally Hatari for testing.

```sh
mkdir -p refdata/dos/u6
cp /path/to/your/ULTIMA6/* refdata/dos/u6/      # the DOS game folder (MAP, CHUNKS, U.EXE, ...)
make world          # converts your data -> build/U6.PAK, build/U6FE.PAK, build/SAVE.000
make game game-st game-falcon                    # -> build/game.prg, gamest.prg, gamef.prg
```

Optional extras:
- **Roofs:** if ScummVM is installed, `make world` takes the roof overlay from its `ultima.dat`
  (Nuvie's add-on data, `ULTIMA_DAT=/path/to/ultima.dat`). Without it, buildings show their
  floors from outside.
- **AdLib music:** `make m2pcm` converts the AdLib songs to audio (about 20 MB of `.PCM` files
  in `build/music/`) for the DMA sound path; copy them next to the game.

### 2. Install on the Atari

Copy these into one folder on the hard drive or CF card:

- the `.PRG` for your machine;
- `U6.PAK`, `U6FE.PAK`, `SAVE.000` from `build/`;
- `CONVERSE.A`, `CONVERSE.B`, `PORTRAIT.A`, `PORTRAIT.B`, all `*.M` and `MIDI.DAT` from your DOS
  folder;
- a one-byte file `MENU.REQ` (any content), which boots to the intro and title menu.

`make st-disks-falcon` (or `-st` / `-tt`) instead builds a set of `.ST` floppy images with an
installer, `INSTALL.TOS`, for a Gotek or real floppies
([docs/design/distribution.md](docs/design/distribution.md)).

Music: with no `.PCM` files the game uses the YM2149. For an MT-32 or General MIDI module, press
F9 (on the title screens too); the choice is saved in `MIDI.CFG`.

### 3. Controls

The original's keys: arrow keys walk. The first letter of each command starts it:

- A)ttack, C)ast, T)alk, L)ook, G)et, D)rop, U)se, M)ove (push), E)quip, R)est, I)nventory, S)ave;
- B toggles combat mode.
- Ctrl-R opens the saved games, Ctrl-X turns the DOS sound effects on and off, F9 changes the music source;
- F1–F8 show each party member's status.

Commands that need a direction or target take the arrow keys (or a crosshair, then Enter). Esc
cancels; with nothing to cancel, it asks whether to quit. The mouse works on the command bar, the party roster and the map.

## Known issues

- Where u6e knowingly behaves differently from the original (for example, eight save slots instead
  of one), the difference is listed in [docs/rules/deviations.md](docs/rules/deviations.md).
- Savage Empire and Martian Dreams have each been played from start to finish by our test bot
  (on both the ST and the TT/Falcon programs), but hardly by people: in releases before 0.9.9 the converters made
  faulty data for these two and a new game did not start properly. Expect bugs there, and please report them.
- Transfer a Character has been tried with real ST and DOS saves from Ultima IV and V, made by
  the games themselves, but only with new characters: a veteran's high level, or the all-zero
  karma of a real Avatar, has only been tried with test files.
- Everything so far has been tested in Hatari on stock configurations, and partly on a MiSTer (as a Mega STe and as a
  68000 Amiga). MagiC on a 4 MB ST leaves too
  little memory for the game.
- Only the GOG/DOS release's `U.EXE` has been tested for the intro data. With another version,
  the TV and the gypsy's pour animation are left out rather than drawn wrong (`make world` says
  so).

## Reporting bugs

Open an issue with:
- the machine (or emulator and settings);
- which program you ran;
- what you did and what you saw;
- if you can, a save (`SAVED.000`) from just before the problem.

Screenshots help. For crashes, the console output (Hatari `--conout 2`) is the most useful thing.

## For developers

- **Clean-room discipline.** ScummVM/Nuvie, community tools and format pages may be **read** to
  understand a format or behaviour and to write our own spec in [docs/](docs/). The engine is then
  written from that spec, never transcribed. Original data (art, tables, conversations, narration) is never committed
  or compiled in: anything the game needs from the original, such as the intro narration, the
  gypsy's questions, or the TV and casting tables, is read from your files when they are converted.
  The exception is about twenty short interface messages, such as "Not enough magic points.", whose
  wording matches the original's. See
  [CLAUDE.md](CLAUDE.md) and [docs/CLAUDE.md](docs/CLAUDE.md).
- **Layout:**
  - [engine/](engine/): game logic;
  - [render/](render/): the renderer and its per-machine backends, plus the game shell (`gamedemo.c`);
  - [platform/](platform/): TOS, GEMDOS and XBIOS calls;
  - [dataformats/](dataformats/): decoders for the original files;
  - [tools/](tools/): the host-side converters and tests;
  - [docs/](docs/): the specs (index in [docs/INDEX.md](docs/INDEX.md)).
- **Tests:**
  - `make check`: the headless self-test on an emulated ST and TT;
  - `make enginetest convtest cvmtest combattest`: host logic tests;
  - [tools/bot/](tools/bot/): a bot that plays the game through Hatari to find bugs
    ([docs/design/bot_harness.md](docs/design/bot_harness.md)).
- **Emulation:** Hatari with EmuTOS or real TOS images. The primary targets are the stock TT and
  Falcon, then the 4 MB ST.

## License

u6e is licensed under the **GNU General Public License, version 2 or later**
(`GPL-2.0-or-later`); see [LICENSE](LICENSE). This matches ScummVM and Nuvie, whose behaviour and
data formats we studied (read to understand, never transcribed) to write our own specs.

The GPL covers our engine code and documentation only. Ultima VI and its assets remain the
property of their rights holders and are supplied by you (see
[refdata/README.md](refdata/README.md)). Ultima is a trademark of Electronic Arts; this project is
not affiliated with or endorsed by EA or Origin Systems.
