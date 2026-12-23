# The PC installer (`u6e-install`)

A program for the player's PC. It finds their DOS games, converts them there and copies what the Atari
needs onto a mounted card, so nobody has to pick files by hand or wait for the conversion on an ST.

> Provenance
> - Derived from : tools/convert.c and platform/firstrun.h (the same steps and the same lists of files a
>   conversion cannot do without); a log of every file the converter and the games open (2026-12-22).
> - References   : first_boot_convert.md, distribution.md (the floppy sets' `INSTALL.TOS`).
> - Confidence   : built and tested on Linux and on Windows 11 in a virtual machine (section 4). Not yet tried on
>   a Mac, or with a real card in a real Atari.
> - Last updated : 2026-12-22

Source: [`installer/pcinstall.c`](../../installer/pcinstall.c). `make pc-installer` builds
`build/u6e-install` (this PC) and `build/u6e-install.exe` (MinGW, 32-bit, one file).

## 1. What it does

1. Looks for the three DOS games where GOG, GOG Galaxy and Heroic put them; the player can give other
   folders. A game counts as found when all of its core files are there.
2. Asks which games, which Atari, and which card. It offers removable drives (Windows) or mounted FAT and
   exFAT volumes (Linux, macOS), with their free space; any folder can be typed instead.
3. Warns when the card is FAT32 or exFAT: TOS reads only FAT12 and FAT16 partitions (FAT32 needs MagiC
   or MiNT). It can go on, for a player who copies the folders into a disk image afterwards.
4. Per game: copies the DOS files into a temporary folder under their DOS names, converts there, and copies
   the result into `ULTIMA6`, `SAVAGE` or `MARTIAN` on the card. Every copy is read back and compared, and
   gets its name only then; `U6.PAK` comes last, since the game starts by it.

It is in the release zip (`make release`): `U6E-INSTALL.EXE` and `u6e-install-linux` (static). The Atari programs are
not inside it: it takes them from the zip's folders beside it.

It never writes to the DOS folder, and on the card it writes only the files below, so saves
(`SAVED.*`, `SAVES.DAT`) and settings survive a reinstall.

## 2. What goes on the card

| Game | Files | Size with `GAME.PRG` |
|---|---|---|
| Ultima VI | program, `U6.PAK`, `U6FE.PAK`, `SAVE.000`, `MENU.REQ`, `CONVERSE.A/B`, `PORTRAIT.A/B`, `MIDI.DAT`, the `.M` songs | 5.0 MB |
| Savage Empire | program, `U6.PAK`, `SAVE.000`, `MENU.REQ` | 4.4 MB |
| Martian Dreams | program, `U6.PAK`, `SAVE.000`, `MENU.REQ` | 6.7 MB |

The rest of the DOS files are read by the conversion only, or never (CGA, EGA and Tandy art, sound drivers).
`CONVERT.TOS` is left out, since it could do nothing without them. After an update that needs a new
conversion the player runs the installer again.

## 3. How it converts

The converter's tools (`mksave`, `nuviesave`, `mkworld`) are linked in with their `main()`s renamed, as in
CONVERT.TOS. Each game is converted in a process of its own, because the tools are written to run once and
call `exit()` on an error. If one fails, its `CONVERT.LOG` is left beside the installer.

## 4. Tests (2026-12-22)

- The packs are byte-identical to those CONVERT.TOS makes on an emulated 4 MB TT, for all three games.
  `SAVE.000` differs in one byte, the minute it was made.
- Windows 11 Pro 25H2 (a virtual machine, Defender and SmartScreen on), as a player gets it: the zip marked as
  downloaded, unpacked with Explorer, double-clicked. SmartScreen's warning comes up and "More info", "Run
  anyway" goes past it. It found the games in `C:\GOG Games`, took a folder with accents in its name, listed the
  removable drives with their names and formats, warned about FAT32, and filled a FAT16 stick with the same
  files as the Linux one makes. Found there and fixed: Windows asked for an administrator because of "install"
  in the name (the manifest now says `asInvoker`), and typed accents came in the console's own code page.
- The Windows program under Wine writes the same files as the Linux one, also from the release zip with the
  questions answered through a pipe.
- On a FAT16 and a FAT32 card image mounted by the desktop: both listed and told apart.
- Reinstalling over saves, DOS files with small letters, a missing file, a damaged file, installing into the
  DOS folder itself, a full card (the old install stays usable).
- Each game booted from its card folder alone on an emulated 4 MB ST and TT, with every file it opens
  logged: nothing it asks for is missing except optional files (`*.PCM`, `U.PRG`, settings).

## 5. Not yet

- **Disk images** (ZuluSCSI, SCSI2SD, MiSTer): the installer would write into the FAT16 partition inside
  the image. Until then the folders can be copied in with other tools.
- **Atari-partitioned (AHDI) cards**, which Windows does not mount.
- A Mac build: the source has the macOS parts, but it has never been compiled there.
- The Atari ST floppies as the source (CONVERT.TOS does that on the Atari), and the Amiga's programs.
