# Martian Dreams: eggs and hatchlings

Games: Martian Dreams. U6's eggs are rules/eggs.md, SE's rules/se_eggs.md; MD keeps SE's window, unload, scan
and toss, and brings back U6's hatch periods and alignment digit, with its own special embryos.
Implemented by: /render gamedemo.c (`md_eggs_update`, `md_egg_hatch`, `md_hatch_creature`); MD's creature table
is md_combat.md §4.

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin), read in the RE workspace outside this repo:
>                  the window rebuild 0x1561c, the unload 0x1caad, the scan 0x16ca6 (1649:81e), the hatch
>                  0x1662b, the creature spawn 0x1652c with its row lookup 0x1649a and stat roll 0x164ed, the
>                  toss 0x8126 with its stand test 0x104e7, the object maker 0x1c1fe, the hear cue 0x1ff7d; the
>                  direction names at DS:0xbe. The new game's eggs and embryos counted in our mksave output.
> - References   : none (DOS GAME.EXE only); se_eggs.md for the parts MD shares.
> - Tools        : objdump (8086), the RE workspace's mdread.py and twin.py; a scratch count of the eggs chunk.
> - Validated by : `make check-md-use` "MD egg ..." (§7); not watched in DOS
> - Confidence   : probable (read from the code, not watched in DOS)
> - Last updated : 2026-12-19 (§5: a save keeps the hatched); 2026-12-14 (§2: the unload with -1, every egg re-armed); 2026-12-11

## 1. The egg
Object 466. Its quantity is the hatch chance in percent; its contents are the embryos (an obj_n, a quantity, a
quality, a frame and a status each). Its quality, as U6's: the units digit an alignment for what hatches (1 neutral,
2 evil, 3 good, 4 chaotic; 0 the creature's own), the tens digit a period (0 always, 1 by day: hours 6-17, 2 by
night: hours 0-5 and 18-23). A quality of 100 or more also needs actor 70's talk flag 0x08.

The new game has 990 eggs (901 on the surface, then 14, 8, 4, 52 and 11 on levels 1-5) holding 1,098 embryos (984
on the surface). The eggs' qualities: 0 (954), 2 (13), 100 (8), 104 (15).

## 2. When eggs are looked at (the window, 0x1561c)
SE's: a 40 x 40 window whose corner is (party x - 16, party y - 16) rounded down to a multiple of 8; whenever the
corner or the level changes:
1. **Unload** (0x1caad, around the window's centre, 20 tiles): on another level, or 20 or more tiles from the centre
   on either axis:
   - a temporary creature (actors 192-255 with status 0x20) is deleted; a rockworm (372) takes its parts with it
     (the objects 370 and 371 whose quality is its slot);
   - a temporary object (status 0x20) is deleted, except a dream teleporter (461) and a rockworm's body piece (371)
     whose quality names a living 372;
   - an egg marked hatched (0x40) is re-armed.

   Called with -1 for the centre (0x1cb18, 0x1cc20: "every temporary removed" of the dreams, md_dream.md §5, §8, §11,
   and of md_levels.md §2 step 6), nothing counts as near: every temporary creature and object goes, with the same
   two exceptions, and every hatched egg is re-armed. So an egg that hatched when the party came near is ready to
   hatch again at the next move: Raxachk's beans' egg (109, 22) hatches as the party reaches his hall (124, 22),
   15 tiles off; his event 108 then removes those beans and re-arms it, and the move to (110, 23) hatches it again.
   Test `MD clear re-arms the eggs` (the engine's `md_temps_clear`, 2026-12-14; before, it left the eggs marked and
   deleted the temporary dream teleporters, so event 108 found no beans).
2. **Scan** (0x16ca6): each egg in the window on the party's level hatches (§3) when it is more than 8 tiles from
   the party on either axis, or at any distance when DS:0x13f0 is set (the moves of md_levels.md §5 and the
   level-3 way of md_levels.md §2 step 6; an ordinary level change does not set it).

Nothing hatches while a game is started or loaded (DS:0x13f2).

## 3. Hatching (0x1662b)
An egg already marked 0x40 does nothing. A quality of 100 or more without actor 70's flag 0x08, or outside its
period, makes nothing; else one roll of 1-100, and a roll above the chance makes nothing. In every one of these
cases (but §3's first embryo rule below) the egg is then marked 0x40 | 0x02.

DOS reads the period as quality / 10, so a quality of 100 or more never hatches even with the flag (slip 14,
md_deviations.md): the engine reads (quality mod 100) / 10, as the flag's test intends.

For each embryo, the number: its quantity, or 1 to its quantity (a roll) unless the chance is exactly 100. Then:
- **324** (the oxygenated air bottle): when one already lies on the egg's tile the egg stops at once, unmarked;
  else up to that many are made on the egg's tile, one at a time (permanent, quantity 1), and no hearing follows.
- **A heap** (an obj_n below 342, or an embryo of quality 26, of a kind that stacks: md_look.md's counted list, 0x10345): one object holding
  the number, temporary, with the embryo's frame, at a tile 0-6 minus 3 off on each axis; 3 tries, each refused
  on open water (0x5b65: terrain flags 0x01 and 0x02 with nothing on it whose flags have 0x02 or 0x04), on a tile
  whose terrain flags have 0x02 or 0x04, or on one that already holds one of that kind.
- **Single things** (the rest below 342, and quality-26 embryos that don't stack): that many, one at a time, each
  at such a tile (also refused where dreamstuff 331 lies), temporary, quality the embryo's for the five kinds
  that take one (0x1043e: the closed door 179, the glow worm 388, the devil pod 307, the devil plant 300 and the glass
  pitcher 217), else 0, the embryo's frame. A devil plant (300) has one chance in two of a heap of 4-10 devil pods
  (307) on its tile.
- **Creatures** (342 and up): that many new creatures (§4) at the egg (a rockworm base 370 not when one stands on
  the egg's tile). Each takes the embryo's frame; the egg's alignment digit 1-4 sets its alignment bits (0x00, 0x20,
  0x40, 0x60); its worktype is the embryo's quality, kept as its original worktype too; worktype 0x12, or the embryo's
  status 0x02, gives it status 0x02; the embryo's status 0x80 gives it 0x80. A creature whose alignment bit 0x20 is
  set makes the hatch heard. The first creature an egg makes is put on the egg's tile when it can stand there
  (0x104e7); every later one, or a first that cannot, is tossed (SE's toss, 8 tries of d4 + d4 - 5, never within 5
  tiles of the party on both axes unless DS:0x13f0 is set); one that finds no tile is deleted. A rockworm base
  then puts out its body (0xd230, md_combat.md §3k).

After the embryos, if a creature was heard, nothing was heard yet (DS:0x1437) and the party is not in a dream:
`You hear something to the <direction>!` (North, Northeast, ... from the party toward the egg), with the danger
cue (0x1ff7d: song 5 on the surface, 15 below, then the place's song; with the game's songs, md_front_end.md §9).

DOS prints `monster <n> (0x<n>) unplaced.` while the counter DS:0x16a3 runs (md_levels.md §2 step 6) and a
creature finds no tile: a programmer's line (slip 15); the engine does not print it.

## 4. A new creature (0x1652c)
A slot from the free list (SE's, se_eggs.md §4), at the tile, with its obj_n. With a row in the creature table:
strength, dexterity, intelligence and HP rolled as SE's, level 0, its status the row's. Without: 15, 15, 15, 30 HP,
level 1, status 0x60. Experience 0, worktype 8, no kit.

## 5. Engine notes
- The egg table holds 1,000 eggs and the loader 3,072 records when MD is built in (U6's and SE's sizes otherwise).
- The rockworm's parts (370-372) and their unload wait for md_combat.md §3k.
- A save keeps what eggs hatched (DOS 0x2303e writes the hatched creatures, their things and the
  temporary things whole, with the eggs' hatched bit; the restore runs no clear): save_load.md §5b.

## 6. Not built
The danger cue (the game's songs).

## 7. Test hooks
`make check-md-use`: `MD egg table` (the surface's 901 eggs loaded), `MD egg period` (a night egg by day makes
nothing), `MD egg gated` (quality 100 without and with actor 70's flag), `MD egg creature` (a creature with the egg's
alignment and the embryo's worktype), `MD egg heard` (the words), `MD egg bottle` (324 made on the egg's tile, not
twice).

## Status
2026-12-11: built (§1-§4).
