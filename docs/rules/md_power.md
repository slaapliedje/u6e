# Rules: Martian Dreams' power plant (the power, the canals, the machines)

Games: Martian Dreams only.
Implemented by: render/gamedemo.c (md_power_on, md_power_off, md_surface_power, md_canal_water, md_power_load, md_conveyor; anim_tile's run states)
Tracked in: /docs/INDEX.md  ·  Milestone: MD item 13d

> Provenance
> - Derived from : READING the user's own DOS Martian Dreams GAME.EXE (md.bin, md_ovl.bin): the power overlay 87
>                  (0x54a90 underground power on, 0x54ca0 off, 0x54e2e the surface power), the lever overlay 86
>                  (0x54420; the power levers 0x5476b), overlay 79 (0x50473 the coal lever, 0x50000 the conveyor),
>                  the load routine 0x22831 (its power part 0x22c9e-0x22f82), the tile animation tick 0x120ed.
> - References   : none (DOS code only).
> - Tools        : objdump -mi8086 over md.bin / md_ovl.bin; ~/src/u6e-re/dos/md_ovl_map.txt.
> - Validated by  : `make check-md-use` (the levers turning the power, the lenses and canals, the coal, the conveyor carrying coal,
>                  the state at load); not yet compared with DOS running.
> - Confidence   : probable (read)
> - Last updated : 2026-12-08

## 1. System
The power plant is a few talk flags (MD keeps world state in the talk flags, DS:0x6ec6 + actor) and the routines
that set the map to match them. The levers (md_use.md §3u) and some conversations change the flags.

| flag | DS | meaning |
|------|----|---------|
| actor 115 bit 0x04 | 0x6f39 | the underground power is on (the automatic doors 227 open, md_use.md §3c) |
| actor 115 bit 0x10 | 0x6f39 | the surface power is on (the closed doors 179 open; the drawbridges move) |
| actor 113 bit 0x08 | 0x6f37 | the underground power runs on the coal only (not yet for good) |
| actor 118 bit 0x20 | 0x6f3c | water pressure in the canals (the ruby lenses aligned) |
| actor 118 bit 0x40 | 0x6f3c | the canals are working |

## 2. Observed behavior (read)

### 2a. The underground power on (overlay 87 entry 2, 0x54a90)
- The machines run: every animated tile (the tile animation table, animdata.md) of the conveyor belts 188 and
  191, the pump 432 and the drive wheel 435 is set running (state 1).
- Every object past the actors (0x101-0xbff): the lamp 154 to frame 1; the tower top 201 frame bit 4 set; a
  crack 208 gets a steam leak 209 (frame 1) on the tile south of it unless one is there; the power cable 214
  becomes 215 (the same frame); the furnace 233 in frame 1 or 3 goes to frame 5 or 7.
- The map is drawn again (DS:0x1431).

### 2b. The underground power off (overlay 87 entry 0, 0x54ca0)
The reverse: those animations stop (state 0: the first frame shows); the lamp 154 to frame 0; the tower top's
frame bit 4 cleared; every steam leak 209 is removed; 215 becomes 214; the furnace in frame 5 or 7 back by 4.

### 2c. The surface power (overlay 87 entry 1, 0x54e2e)
At night (the hour, DS:0x1675, under 6 or over 17), every lamp post 228 goes to frame 7 (lit). (By day nothing
changes here.)

### 2d. Tile animation states (the tick 0x120ed)
Each animated tile has a state: 1 runs forward (the counter through its mask and shift, animdata.md), 2 runs
backward (the counter inverted), 0 is stopped (its first frame).

### 2e. At load (the load routine 0x22831, 0x22c9e-0x22f82)
For each animated tile:
- the power off: the machines' tiles (2a) stopped;
- a canal water tile (222c:8 says so): no animation (its mask 0), showing its next frame when the canals have
  pressure and work;
- the tiles 1-4 (water): no animation, showing their next frame when the canals have pressure;
- the tile of object 98: no animation;
- else running (state 1).
Then the objects: the power on: the lamp 154 to frame 1, a crack 208's steam leak as in 2a, the furnace in frame 1
or 3 to 5 or 7; the power off: the lamp and the furnace in frame 5 or 7 back by 4, every steam leak removed.

### 2f. The coal (overlay 79)
- The coal lever (md_use.md §3u, power lever 5 with the power off, 0x50473): `The coal begins moving down the
  belt.`; the underground power on, on the coal only (actor 113 bit 0x08); 2a; then the conveyor (0x50000) once.
- The conveyor (0x50000): Pass (0x145ba) and the end of the party's move (0x18167) call it with 1, the coal lever
  with 0. Only while the underground power is on. Each conveyor belt 188 in the 40x40 area around the view
  (the eggs' window):
  - quality bit 0x01, a westward belt: its frame 2 is the head: a quantity of 0 puts a coal 189 there
    (`Aargh!` if no object is free) and the quantity to 4; then the quantity goes down by 1 (a coal every 4
    turns). Its frame 0 is the end: a coal there is removed (into the furnace). Then, unless at the area's
    west edge, the coal on it moves one tile west, and so does everything else on it that is a person, the
    object 447 or anything with weight; the acting member moved, the view follows; the last person moved is
    moved once more after the others (to stand on top).
  - bit 0x01 clear, an eastward belt: kept in a list (up to 512, not at the area's east edge) and worked after
    the westward ones, the last first: frame 0 the head, frame 2 the end, things move east.
  - With 1, on the coal only: a roll of 0-6 (26ce:27, the random range); 0: `The conveyor belt stops.`, both
    power flags cleared and 2b.

## 3. Per-game deltas -> RuleSet hooks
Martian Dreams only.

## 4. Determinism / RNG
The conveyor's stop roll: 26ce:27 (0, 6), the game's random range, 1 in 7 each call with 1.

## 5. Test hooks
`make check-md-use`: `lever power on`, `lever surface power`, `lever coal`, `lever lenses and canals`, `conveyor carries coal`,
`power at load`.

## 6. Open questions
- 222c:8 (which tiles are canal water).
- 0x1a2b2 calls the coal routine (2f52:20) too, and 0x1a296 the power on and off: not read (a conversation?).
- 1534:1101, the area's edge test, read by its use only.

## 7. Status
IN PROGRESS: 2a-2f built. Not built: the scenes the levers start (item 13h). Where DOS acts on every object it holds,
the engine acts on the objects of the level the party is on (DOS holds those near the party).
