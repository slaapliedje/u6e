# The PC installer (`u6e-install`)

A program for the player's PC. It finds their DOS games, converts them there and copies what the Atari
or the Amiga needs onto a mounted card, so nobody has to pick files by hand or wait for the conversion on an ST.

> Provenance
> - Derived from : tools/convert.c and platform/firstrun.h (the same steps and the same lists of files a
>   conversion cannot do without); a log of every file the converter and the games open (2026-12-22).
> - References   : first_boot_convert.md, distribution.md (the floppy sets' `INSTALL.TOS`).
> - Confidence   : built and tested on Linux and on Windows 11 in a virtual machine (section 4). Not yet tried on
>   a Mac, or with a real card in a real Atari.
> - Last updated : 2026-12-25 (the Amiga: section 2b)

Source: [`installer/pcinstall.c`](../../installer/pcinstall.c). `make pc-installer` builds
`build/u6e-install` (this PC) and `build/u6e-install.exe` (MinGW, 32-bit, one file).

## 1. What it does

1. Looks for the three DOS games where GOG, GOG Galaxy and Heroic put them; the player can give other
   folders. A game counts as found when all of its core files are there.
2. Asks which games, which computer (it offers those the package has programs for), and which card. It offers removable drives (Windows) or mounted FAT and
   exFAT volumes (Linux, macOS), with their free space; any folder can be typed instead.
3. Warns when the card is FAT32 or exFAT: TOS reads only FAT12 and FAT16 partitions (FAT32 needs MagiC
   or MiNT). It can go on.
   Hard disk images on the card (or named by the player) can be chosen instead: see section 2a.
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

## 2a. Into a hard disk image

ZuluSCSI and similar adapters, MiSTer and the emulators keep the Atari's disk as one file on the card. The
installer lists the images in the card's top folder (or takes a path), shows their partitions with size, free
space and name, and says why one cannot be used. It writes into the FAT16 partition the player picks. First it
offers to copy the whole image to the PC (`before-u6e-NAME`, beside the installer).

[`installer/fatimg.c`](../../installer/fatimg.c) does the writing (layout: [../formats/atari_hd_image.md](../formats/atari_hd_image.md)).
It is careful in this order: a file's contents go into free clusters and are read back; then both FATs are
written; then the folder entry; and only then are the old file's clusters freed. Stopped at any moment, every
file that was there is still whole. The worst left behind is unused space marked as taken, or two FATs that
differ, which it then refuses to write to until a disk tool has repaired them. It also refuses a partition whose
files are already damaged, and it never touches anything outside the partition.

Not supported: FAT12 and FAT32 partitions, GPT tables, growing or compressed images (VHD dynamic, QCOW2, CHD), and
byte-swapped IDE images.

## 2b. For the Amiga (2026-12-25)

`--machine amiga` (a 68020 or better) and `amiga68000`. The packs are the Atari's, so each drawer holds the files
of section 2 with these differences:

- the program is `U6E` or `U6E68000`, with its icon beside it (`U6E.info`);
- `U6ECS.PAK` (1 KB, the 32 colours for an OCS or ECS machine; the converter's own `U6.TMP.ecs`) goes along;
- the drawer's icon (`ULTIMA6.info`) goes next to the drawer, since Workbench shows no drawer without one;
- on Linux and a Mac the program gets its x bit: an emulator that shows a folder as a drive takes the bits over, and
  AmigaDOS then refuses a program without it.

The target is a card or a folder, never a disk image: an Amiga's holds FFS or PFS partitions, which `fatimg.c` cannot
write. For a FAT32 card it names fat95; for exFAT it says the Amiga cannot read it, except as a MiSTer's shared folder.

Room: counted from the finished files before the first one is written, for a folder as for an image (until 2026-12-25 a
folder had a fixed figure per game, which was a little too small).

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

- Disk images (2026-12-23): `make pc-installer-test`, under the address and undefined-behaviour checkers: every kind of
  table, 2160 random writes against a model at three sector sizes, a stop at 80 moments of a write, full and
  damaged partitions, 550 scrambled images. The judge, `installer/test/fatcheck.py`, is a separate reader.
- All three games, twice each, into copies of real disks: a TT's (8 KB sectors, 2309 files), a Falcon's (16 KB and 8 KB
  sectors) and a MiSTer Falcon's (PC table). Old files unchanged, nothing outside the partition changed, no space lost.
- Ultima VI played from such images: EmuTOS on an ST (ACSI), a TT (SCSI) and a Falcon (IDE); real TOS 3.06 (TT) and 2.06
  (Mega STe) with HDDRIVER, all emulated.
- Windows 11: an exFAT stick laid out like a ZuluSCSI card; the image found, a partition picked, the backup identical.

- The Amiga (2026-12-25): the packs are identical to `make world`'s, and to those of the Atari install. The Atari install
  itself has the same 36 files, byte for byte, as the installer of v0.9.10 made. The Windows build under Wine: the same 25 files.
  - On Windows 11 (the virtual machine), questions answered by keyboard, onto a FAT16 stick: the same 25 files as Linux's, long
    names and icons included (`SAVE.000` differs in the hour and minute it was made).
  - From a 64 MB FAT16 card image, on an emulated A1200 with Workbench 3.2 and its own CrossDOS: long names and icons
    are there; the drawer copied to the hard disk is identical, and Ultima VI starts from the card's icon as well.
  - From a folder as a drive: the three drawers with their icons, Ultima VI on the A1200, Savage Empire and Martian Dreams
    on a 68000, each started by its icon up to the opening.
  - A FAT32 card (the warning), an image as the target (refused), a full card (refused before writing), a package without
    the Amiga's programs (it offers the Ataris only).

## 5. Not yet

- A real card in a real Atari.
- **Atari-partitioned (AHDI) cards**, where the card itself, not a file on it, holds the partitions.
- A Mac build: the source has the macOS parts, but it has never been compiled there.
- The Atari ST floppies as the source (CONVERT.TOS does that on the Atari).
- An Amiga card with real FFS or PFS partitions, or an Amiga hard disk image. An old CrossDOS (before Workbench 3.2)
  and fat95 are untried.
