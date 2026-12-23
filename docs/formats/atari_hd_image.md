# Atari hard disk images: partitions and FAT16

What the PC installer needs to put files into a disk image ([design/pc_installer.md](../design/pc_installer.md) section 2a).

> Provenance
> - Derived from : ten disk images from real Ataris, a MiSTer and Hatari, read sector by sector (2026-12-23); the FAT16
>   layout as every DOS and TOS uses it.
> - References   : EmuTOS's partition scan (read to learn which fields TOS drivers check; no code taken).
> - Confidence   : high. Images written by our code are read by EmuTOS and by TOS 2.06 and 3.06 with HDDRIVER.
> - Last updated : 2026-12-23

An image is the disk's bytes from sector 0. Sectors are 512 bytes; the Atari's own numbers are big-endian, the FAT
file system's little-endian. A fixed-size `.vhd` is the same with 512 more bytes at the end.

## 1. Atari partition table (AHDI), sector 0

| Offset | Size | What |
|---|---|---|
| 0x156 | 8 x 12 | ICD's eight extra partitions, when the first has a valid entry |
| 0x1C2 | 4 | the disk's size in sectors (EmuTOS finds no partitions when it is 0) |
| 0x1C6 | 4 x 12 | the four partitions |
| 0x1FE | 2 | makes the sector's 256 big-endian words add up to 0x1234 when it is bootable |

An entry: flag (bit 0 = exists, bit 7 = boots), a three-letter type, first sector (4), size in sectors (4).

- `GEM`: FAT16, the original type, for small partitions. `BGM`: FAT16, for the bigger ones (all the real ones read here).
- `XGM`: a chain. Its first sector holds a table like this one, with one real partition (its start counted from
  that sector) and perhaps another `XGM` (its start counted from the first `XGM`'s).
- Others (`UNX`, `LNX`, `RAW`, `SWP`, ...) are not TOS's.

## 2. PC partition table (MBR), sector 0

Ends in 55 AA. Four entries of 16 bytes at 0x1BE: flag, type at +4, first sector at +8, size at +12. FAT16 is type 04, 06
or 0E; 01 is FAT12; 0B and 0C are FAT32; 05 and 0F start a chain of extended partitions. EmuTOS reads these
too. (HDDRIVER's "TOS & DOS compatible" partitions are said to keep one FAT under two boot sectors; none was read here.)

## 3. The FAT16 partition

The usual boot sector fields (bytes per sector at 11, sectors per cluster 13, reserved 14, FATs 16, root entries 17,
sectors 19 or 32, sectors per FAT 22), with two Atari habits:

- **Logical sectors up to 16384 bytes**, so that the sector count stays under 65536 with two sectors per cluster. Seen: 512
  (MiSTer), 8192 (TT) and 16384 (Falcon). Every sector number inside the partition counts these.
- **Always FAT16 on a hard disk**, by the partition's type, even with fewer than 4085 clusters, where a PC would read FAT12.

The BIOS hands GEMDOS the start of the second FAT (Getbpb's `fatrec`), and PCs read the first: both must be written, and
must agree. The FAT starts F8 FF FF FF. A chain ends
at FFF8 or above. Folder entries are 32 bytes; names are 8.3 capitals.
