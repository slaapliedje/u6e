# Rules: Martian Dreams' level changes (mine entrances, stairs, the ice, the alien chambers)

Games: Martian Dreams. The party walks into a mine entrance, onto the stairs, into the hole in the ice or into
one of the four alien chambers, and comes out at a place from a fixed list. SE's level change has the same shape
(se_levels.md); this file gives MD's own objects, list, tests and drawing.
Implemented by: /render gamedemo.c (`md_step_levels`, `md_level_change`, `md_gather`, `md_arrive`). MD only.

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin), read in the RE workspace outside this repo:
>                  the step after the leader moves 0x17ee6 (1534:2a86), the level change 0x15cac (1534:96c), the
>                  gather 0x158d9 (1534:599), the arrival 0x15b56 (1534:816), the place update 0x158af, the move for
>                  scenes 0x15c46 (1534:906); the lists at DS:0x133e and DS:0x13d0; the tile iterator 1b09:7d8 /
>                  1b09:32a (0x1b868 / 0x1b3ba, its part number at DS:0x14f2); the temporaries' clean-up 0x1caad;
>                  the song 0x1fc44 / 0x1fd45; the present routine 0x122a6 (DS:0x80e chooses the driver's entry
>                  0x48 over 0x45); the pause 26d3:104 (the PIT). The starting objects from our mksave output.
> - References   : none (DOS GAME.EXE only). U6's GAME.EXE sets its own flag (DS:0x2a48) for the same entry 0x48
>                  before the moongate's draws, which moongates.md §6 read as the dissolve; SE has the same (DS:0x24d6).
> - Tools        : objdump (8086), the RE workspace's mdread.py and twin.py; tools/objfind.
> - Validated by : `make check-md-use` "MD level ..." (§7); not watched in DOS
> - Confidence   : probable (read from the code, not watched in DOS)
> - Last updated : 2026-12-14 (§2 step 6 read: the foe count and the eggs at the way to Raxachk's second fight); 2026-12-13 (§4: the drill's head arrives in frame 3)

## 1. What changes the level (the step, 0x17ee6)
After the leader's step, DOS goes through every object on the leader's tile, the parts of larger objects included
(the iterator's part number p: 0 for an object on the tile itself, 1 for one whose right part covers it, 2 for a
lower part, 3 for the diagonal), skipping the acting member itself. The first that matches:

| Object | Matches when |
|---|---|
| 175 ground (the mine entrance; frame 3 carries the quality) | always |
| 163 mine exit | always |
| 210 ice (the hole; frame 3 carries the quality) | always |
| 178 stairs up | frame - p is 0 or 1 (the upper row of the stairs' four tiles) |
| 180 stairs down | frame - p is 0 or 1 |
| 197 chamber | frame - p is 3 (the chamber's frame-3 piece, on its own tile) |

In solo mode (DS:0x16a5 not 0xff) nothing moves and, after the step's other work, DOS prints
`You must be in party mode to leave.` for the mine exit (163) and the stairs up (178), `You must be in party mode
to enter.` for the others. Otherwise the level change (§2) runs for that object. The rest of the step's list
(the dream teleporters 461, 462, 465, and the obelisk test at its start) belongs to the dream world (§6).

## 2. Where each leads (0x15cac)
The object's quality q chooses the place:
- **197 chamber**: without the surface power (actor 115's talk flag 0x10, md_power.md) `The alien device doesn't
  seem to be functioning.`; q = 0 `Nothing appears to happen.`; q over 4 `Aargh!`; else the list at DS:0x13d0, on
  the surface: 1 = (202,661), 2 = (845,661), 3 = (314,378), 4 = (717,506), the four chambers' frame-3 pieces.
- **The others**: q from 1 to 24 reads the list at DS:0x133e (x, y, level); else `Aargh!` and nothing happens.

| q | to | q | to | q | to | q | to |
|---|---|---|---|---|---|---|---|
| 1 | (67,81) 1 | 7 | (115,64) 4 | 13 | (36,241) 1 | 19 | (10,96) 5 |
| 2 | (128,141) 0 | 8 | (669,462) 0 | 14 | (794,562) 0 | 20 | (951,452) 0 |
| 3 | (118,242) 3 | 9 | (179,225) 4 | 15 | (92,241) 1 | 21 | (92,176) 5 |
| 4 | (122,12) 3 | 10 | (635,497) 0 | 16 | (844,602) 0 | 22 | (988,477) 0 |
| 5 | (154,64) 4 | 11 | (195,112) 1 | 17 | (124,40) 4 | 23 | (94,41) 4 |
| 6 | (690,460) 0 | 12 | (203,465) 0 | 18 | (318,280) 0 | 24 | (551,427) 0 |

The new game's objects pair up: the mine entrance at (128,141) has q 1 and the exit at (67,82) on level 1 has q 2,
and so on; the ice at (318,280) has q 17. The stairs carry odd and even qualities the same way.

Then, in order:
1. A combat in progress ends (DS:0x16a4; 0x7fd4).
2. The party's place becomes the object's own (x, y), its base tile (for the stairs, not the tile stepped on),
   and the place update runs (0x158af: the map window's surroundings and the egg window, as SE's).
3. The song fades out (0x1fc44 with -1: over 60 ticks, one second).
4. The gather (§3) in mode 0 for the mine exit (163), 2 for the chamber (197), 1 for the rest.
5. What stands beside the way goes too (§4).
6. On level 3, through q 3, while actor 102's talk flag 0x10 is clear (0x15eeb): every temporary creature and
   object is cleared (0x1caad with -1), the dream's foe count (DS:0x16a3, md_dream.md §7) := 6, and DS:0x13f0 := 1
   for step 7's place update, which then hatches every egg in the egg window at any distance (md_eggs.md §2); it
   is cleared after (0x15f43, the same test). This is Raxachk's second fight (md_dream.md §11, event 109): event 109
   leaves the party in his north room at (122, 13), whose ground at (122, 12) (q 3) leads down to (118, 242), the
   ammonoids' room, and its egg at (115, 236), 3 and 6 tiles off, hatches the six ammonoids. (DOS's egg window
   around (122, 13) spans rows 1016-1023 and 0-31 in the surface's numbering, 0x1561c, so event 109's own move
   hatches nothing.)
7. The party's place becomes the destination, the place update, the view worked out, the top box drawn (the sky,
   0xf39a), the time routine with 0 minutes (0x12b27), then the arrival (§3) in the gather's mode, and the
   place's song (0x1fd45).

There is no message for the move.

## 3. The gather and the arrival
**The gather (0x158d9)**, with the mode: the place update first. Mode 0, or a dream (the acting member's index,
DS:0x167a, equal to the party count: md_use.md §3m), skips the rounds. Otherwise up to 30 rounds; in each, every
member (sleepers woken first, their pictures given back) on the party's level, not held (status 0x16) and not dead:
- On the party's tile: the view drawn; the member taken off the map (to level 6); then in mode 2 the flash: object
  316 put on the tile, the view drawn, sound 34, a pause (26d3:104 with 595,750 counts of the PIT, about 0.25 s),
  the flash deleted; in mode 1 the next draw dissolves (DS:0x80e); then the view drawn.
- Else a step toward the tile; failing that, within one tile (the larger of |dx| and |dy| under 2) it is put on
  the tile, further off a step N, E, S or W at random.

The view is drawn after each round; the rounds stop after one in which nobody stepped. Then: in a dream the
dreamer is taken off (and in modes 1 and 2 the view dissolves and is drawn); otherwise every member not yet off is
taken off at the party's place.

**The arrival (0x15b56)**: the dreamer, or every member, put on the destination; outside a dream the members'
duties set again for party mode (0x13aba: the leader the player's, the rest following). Mode 1: the view
dissolves in. Outside a dream, five rounds of the followers' routine (0x17a46, with its flag 2 in mode 2's first
round, else 1), the view drawn after each unless the mode is 0.

The dissolve is the one moongates.md §6 describes (the driver's entry 0x48, which U6 and SE use the same way).

## 4. What travels with the party
- Through the ground (175) or the ice (210): every object on the tile north of the object's base tile (x, y-1) is
  moved to the tile north of the destination (x', y'-1, the new level). An object 441 (the drill's head) among
  them is set to frame 3, facing north (0x15e30 replaces the frame bits with 0xc00; read as "frame + 3" until
  2026-12-13, which drew the coal pile's picture: 441 has six frames).
- Through the mine exit (163): every object on the tile south (x, y+1) goes to (x', y'+2).
The iteration stops if the iterator is on a larger object's part (DS:0x14f2 not 0).

## 5. The move for scenes (0x15c46)
Scenes and the dream world move the party with 0x15c46(mode, x, y, level): the gather in the mode (mode 1 adds
sound 51), the party's place, the place update with DS:0x13f0 set, the view, the top box, the time routine with 0
minutes, then the arrival in the mode. The step's dream teleporters (§6) use it; so do the scenes (13h) and the
dream world (md_dream.md).

## 6. The dream's part of the step (built with md_dream.md §4a)
The step's start tests the terrain under the party (0x163b2 = 0x6f: overlay 0x51aa3), and its list goes on with:
- 461 dream teleporter: unless the dreamer is held or the like (status 0xe5; 0xa5 with DS:0x6dbe at most 4 does
  nothing), the temporaries cleared and the move for scenes (§5) to (q, quantity) on this level in the mode of
  the teleporter's frame; when the obelisk (292) stands north of the party it is turned first (driver entry 4,
  0.1 s).
- 462 dream teleporter: q not 0 shows the dreamer as 319 or 318 (DS:0x16a8), q 0 as its own picture.
- 465: a new q & 7 (DS:0x16ae): sound 50, `You feel dizzy...`.

## 7. Test hooks
`make check-md-use`: `MD level ground down` (the entrance at (128,141), q 1, to (67,81) on level 1),
`MD level exit up` (q 2 back to (128,141)), `MD level party came along`, `MD level solo refused` (the words),
`MD level stairs lower half` (no move from the stairs' lower row), `MD level chamber needs power`, `MD level
chamber` (q 3 to (314,378) with the power on), `MD level beside the hole` (an object north of the entrance goes
down with the party), `MD level 3 way hatches the ammonoids` (step 6: from (122, 12) to (118, 242), the foe count 6
and six ammonoids).

## 8. Open
Nothing (step 6's counters were read 2026-12-14).

## Status
2026-12-11: §1-§5 built (the step, the list, the gather and the arrival with the dissolve and the chamber's flash,
what travels along); 2026-12-11: §6 built with the dream world (md_dream.md), the obelisk's flash
included (md_dream.md §4a).
