# Rules: Martian Dreams' rail cars, wheelbarrow and barges

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin), read in the RE workspace outside this repo:
>                  the push check 0x6aec (M)ove's caller 0x73cf), the stand test 104e:7 (0x104e7) and its one-tile part 0x106b8, the surface 0x5913, the no-diagonal list 100b:222 (0x102d2), the step
>                  test 0x10a4f (its push part 0x11065-0x1129a, the push carried out 0x114ae-0x1150b), the object
>                  mover 1b09:1f52 (0x1cfe2; its rail car part 0x1d259-0x1d416), the water test 222c:8, the track
>                  ground test 222c:33, the barge module (segment 0x3ce: the queue 0x3ed1/0x3edc, the sweep 0x3f41,
>                  the gathering 0x40f9, the move test 0x41c7, the load 0x4378, the move 0x449b) and its caller in the
>                  time routine 0x12b27; the main data segment's strings (base 0x2fab0 in md.bin) and the direction
>                  tables DS:0xae (x) and DS:0xb6 (y); the tile-flag loader 0x3a32 (DS:0xb4c4 tileflags1, DS:0x6dba
>                  tileflags2, DS:0x760a tileflags3)
> - References   : none (DOS GAME.EXE only); md_move.md (M)ove), md_use.md §3ab, §3ae, §3ah (loads, the barge
>                  controller, the switch bar), formats/tileflag.md
> - Tools        : objdump -m i8086; scratch string and table readers
> - Validated by  : `make check-md-use` (`MD vehicle ...`); NOT YET compared with DOS on screen
> - Confidence   : probable (read from the code)
> - Last updated : 2026-12-13 (§1c: the stand test 104e:7 / 106b8 and the surface 0x5913 read); 2026-12-14 (§1a: the tile ahead with the tile iterator, a car into a mine; §4a: a load aboard)

Implemented by: render/gamedemo.c (`md_push_check`, `md_stand`/`md_stand1`/`md_surface` (§1c), `md_lead_step` (MD's lead-step hook), `md_car_lands`, `md_barge_sweep`
(from `md_status_tick`)). Per game: MD only.

The eighths: 0 north, 1 north-east, 2 east, 3 south-east, 4 south, 5 south-west, 6 west, 7 north-west (DS:0xae and
DS:0xb6 hold their x and y steps). The terrain tests: **canal water** is terrain 0x10-0x17 or 0xc0-0xc3 (222c:8);
**track ground** is terrain 0x4d, 0x4f, 0x6c, 0x6d or 0x6e (222c:33).

## 1. The push check (0x6aec): may a thing go one tile on?
Given the thing, its tile and an eighth; the answer is **0** (it goes), **1** (`Blocked!`) or **2** (`It won't go in
that direction!`). M)ove (md_move.md §3a step 10) prints the words for 1 and 2.

### 1a. The rail car (410)
1. An eighth that is not straight (odd): 2.
2. The car's frame says its axis: an even frame runs east-west, an odd one north-south. Pushed across it: 2.
3. The objects on the tile ahead are looked at in turn with the tile iterator (1b09:7d8 / 1b09:32a, as in §1c: larger
   things' parts included, the tile's own first), ignoring blood, ichor and sap (334-336) and barge pieces
   (417). The first that is a track 414 or 419, a turntable 413, a rail switch 412, ground 175 or a mine exit 163 is
   the **track**; the first of anything else is an **obstacle**; either ends the look.
4. No track object and no track ground, or an obstacle: 1.
5. No track object (track ground only): 0.
6. A track object: 0 when its frame is the car's frame & 1, or 2 (a crossing), or it is a rail switch, ground or
   mine exit; else 2.

Nothing else is asked: the car needs no passable terrain, only its track.

**Into a mine.** A mine entrance's ground (175, frame 3) is a 2x2 picture (tile 759, tileflags2 0xd0), so its part
covers the tile north of it: that tile counts as track (step 6: ground), and a car on the entrance goes on north onto
it. The leader who pushed it there stands on the entrance, and the level change takes what is north of the ground
along (md_levels.md §4): the car goes down. At Olympus (635,497) a car comes up the dock's rail terrain from (635,504)
and lands on level 4 at (179,224), on the track to Carnegie's yard; Carnegie's words say the ore came by the canals.
Until 2026-12-14 the engine looked only at the objects standing on the tile ahead, and a car stopped on the entrance.

### 1b. Anything else
1. The tile ahead free (§1c): a straight eighth gives 0. A diagonal one
   gives 2 for the wheelbarrow 268, object 441 (and the rail car, which never comes here: 100b:222's list); else 0
   when either of the two straight tiles beside the way is free, else 1.
2. Not free: 1. Object 441 also turns: by the eighth, 0 or 7: frame 5 if ground (175) lies south of where it
   stands (x, y + 1), else 3; 1 or 2: frame 4; 3 or 4: frame 5; 5 or 6: frame 1. The map is drawn again.

**DOS's slip (north-west):** the two tiles beside a diagonal way are read at the eighth before and after it, from
the x and y tables. For 7 the one after is the eighth 8, past the x table's end: DOS reads (x - 1, y - 23) instead of
the tile north (x, y - 1). The engine tests the tile north (the evident intent; md_deviations.md 19).

### 1c. "Free" for a thing (104e:7, 106b8; the surface 0x5913)
A tile is free for a pushed thing when the thing may stand there (104e:7) or a surface lies there (0x5913).

**May stand (104e:7).** The wheelbarrow and the drill's head (441) are tested on the one tile, as is any thing
whose tile has neither or both of tileflags2's size bits (0x40, 0x80). Otherwise a thing with 0x40 needs that tile
and the one north of it, a thing with 0x80 that tile and the one west of it. (Objects 359-361 take a path of their
own, by frame; they are never pushed and it was not read.)

**One tile (106b8, for a thing).** The map tile must lack tileflags1 0x02, 0x04 and 0x08. Then each thing on the
tile is looked at in turn (the tile iterator 1b09:7d8 / 1b09:32a, larger things' parts included: the part's tile is
the thing's tile less its part number, DS:0x14f2), the pushed thing itself passed over:
- the wheelbarrow and the drill's head pass over the ground (175) of a mine entrance;
- a part that is ignored (tileflags3 0x10) and neither impassable (tileflags1 0x02) nor a breakthrough
  (tileflags3 0x04) is passed over;
- a breakthrough part decides: free unless it is impassable; an ignored breakthrough lets the look go on while the
  answer is yes, any other ends it;
- any other part makes the tile not free if it is impassable or has tileflags1 0x08;
- a person there makes it not free unless its kind has the creature table's flag 0x100 (2de5:1c6 by 1649:a; which
  kinds carry it was not read; the engine lets no person share the tile).
The look ends at the first "not free".

**A surface (0x5913).** The first part on the tile whose tileflags3 has 0x02 makes it a surface; an impassable part
(tileflags1 0x02) met first ends the look with no.

This is how the drill's head goes into the Syrtis mine: pushed north up the track from the entrance's ground at
(203,465) it passes the entrance's own parts on (203,464), and the party's step onto the entrance takes it down
(md_levels.md §4).

## 2. Walking pushes (the step test 0x10a4f)
When the stepping actor is the party's leader, the terrain of the tile it steps to lets it through, and on that tile
lies a rail car (410), the wheelbarrow (268) or object 441 that is not merely ignored (tileflags3 bit 0x10 without
tileflags1's impassable bit 0x02 or tileflags3's breakthrough bit 0x04), the leader pushes it ahead:
1. The eighth is the step's (its x and y each compared with the leader's place).
2. The wheelbarrow faces the way: frame 0 north, 1 north-east to south-east, 2 south, 3 south-west to north-west.
   Object 441 shows frame 5 when ground (175) lies on the tile it is pushed from or on the leader's tile; else 3
   for north and north-west, 4 north-east and east, 5 south-east and south, 1 south-west and west. The map is drawn
   again.
3. The push check (§1) from the thing's tile with the eighth. 0: it will go and the leader may step in.
4. Else, a rail car whose next tile is canal water with nothing on it (0x1b94c: the first object of any kind on a
   tile of the 40 x 40 window, actors included) goes all the same (§3). Otherwise 2 prints
   `It won't go in that direction!`, and the leader does not step.
5. The other objects on the tile are tested as usual (another blocking thing still stops the leader, though the
   pushed thing has gone on). The thing is then moved to its next tile; a rail car sounds 12, and over a track 419
   it pauses 0.1 s (238,300 counts of the PC timer) and sounds 13.

Followers and other walkers are stopped by these things as by any blocking object.

## 3. A rail car that lands in a canal (the object mover 1b09:1f52)
Whatever moves a rail car onto canal water: if anything lies on that tile (1b868 and 1b3ba: the first object there
not inside another), nothing more. Else:
1. The eighth it came by is the first whose step from its old tile matches the new x **or** the new y; none:
   `BOOM!!!` and nothing more (it never happens for a one-tile move).
2. The map is drawn again and there is a pause of 0.15 s (357,450 counts).
3. The canals have water and work (actor 118's talk flags 0x20 and 0x40): the splash effect (1fa9:be4),
   `Splash!!`, and the car is gone.
4. Else the crash effect (1fa9:a8a). From the new tile, by its terrain: 0x10 or 0x12, one south-east; 0x11 or 0x13,
   one south; 0x14 or 0x15, one east. Around that tile, the eight neighbours from the eighth it came by, clockwise:
   the first with terrain 0x16 or 0x17 and no actor gets a smashed rail car (416, frame 0, quantity 1). `Crash!!`
   (with or without one), and the car is gone.

**DOS's slip:** the mover asks what lies on the tile after it has put the car there (at the head of the tile's run
in the window's grid, 0x1d1eb), so it always finds the car itself, and §3's steps never run inside the window: in
DOS the car pushed into an empty canal just stands in the water (only a car landing outside the window, which no
move makes, would sink or crash). The step's own test (§2 step 4) and the crash's search for the canal bed both
ask for an empty tile, and `Splash!!`, `Crash!!` and the smashed rail car (416, one placed on the map) exist for
it: the evident intent is that a car pushed into an empty canal sinks, or crashes into a drained one. The engine
does that, asking whether anything **but the car** lies there (a car riding a barge's track lands on the barge's
own pieces and stays), and reads the eighth it came by as the one whose step matches both x and y
(md_deviations.md 20). The smashed car is made by the object maker 0x1c1fe, so it is temporary (status 0x20),
like everything that maker makes.

## 4. The barges (segment 0x3ce, from the time routine)
A barge is a controller (418) and its pieces (417): they share the **quality** (the barge's number), and the
controller's **quantity** is how many parts the barge has, itself included (the map's five: quality 127 with 15
parts at (108, 176) on the surface; 6 with 15 at (564, 474); 7 with 25 at (178, 628); 4 with 12 at (684, 621);
5 with 12 at (1000, 532)). The controller's frame is its lever: 0-3 north, east, south, west (md_use.md §3ae), 4
centre (still).

Each time the time routine runs with minutes passing (0x12b27, after its object sweep's other kinds):
1. **The queue.** Unless the canals have water and work (actor 118's flags 0x20 and 0x40) or the party dreams
   (DS:0x16aa bit 0x10), nothing. Else every controller inside the 40 x 40 window on the party's level (170d:2; the
   window of md_eggs.md §2, set by 0x1561c) with a frame below 4 is queued (up to 16) with its quality.
2. Each queued controller, the last first:
   1. Not a controller any more (the object changed): `The barge creaks.`, sound 12.
   2. **Its parts:** the controller, then every barge piece (417) of its quality lying within 6 tiles of it on
      either axis and inside the window (up to 32).
   3. The parts found differ from the controller's quantity: more found, the programmer's line `Found %d barge
      pieces when expecting %d!`; fewer, nothing. Either way it stays.
   4. **May it go?** The step is the frame's: north (0, -1), east (1, 0), south (0, 1), west (-1, 0). For each
      part: party members (status 0x80) standing on it are counted; a tile ahead outside the window (170d:7e)
      and it stays, the lever as it was; the tile ahead's terrain must be canal water, and among the objects there
      (actors too) a barge part of its own number lets it pass, another barge's part stops it, and any other
      object below 461 stops it unless an own part lies there too. A stop: the controller goes to frame 4 (the
      lever to centre) and the barge stays.
   5. In party mode (DS:0x16a5 = 0xff), out of a dream, with some members aboard but not all: it stays (the
      lever as it was).
   6. **Its load:** every object on its tiles but breakthrough tiles (tileflags3 0x04: the barge's own parts),
      foreground tiles (tileflags2 0x10) and objects 461 and up, actors included. 512 or more: `The barge is
      scraping the bottom of the canal.` and it stays. 412-511: `The barge is riding low in the water.`, and it
      goes.
   7. **It goes:** each part moves a tile (one that is not a barge part: `The barge groans!`, sound 12); then the
      load, the last first (a barge part among it: `The barge shudders!`, sound 12; else it moves). When the
      leader is in the load, the party's place follows it and the map is drawn again.
3. When any barge went, the view and the doors are worked out again (120e:221, 1b09:3e18).

### 4a. A load aboard
MD has no vessel the party boards: a barge moves with the party standing on its deck, and DOS's restore routine
(0x22796; md_save.md §1) boards nothing. The engine's U6 load step (vehicles.md §6: a party saved on a boat's tile
over water is aboard it) looks only for the game's own vessels, which MD and SE leave unset: U6's skiff and ship
numbers, 414 and 412, are MD's rail track and switch, and the cargo barge carries its own track, so a game saved on
its deck came back "aboard" the track, the members hidden and no step taken (found by the bot, 2026-12-14).

## 5. The engine
- §1-§4 as above, with the two slips' intent (§1b, §3); the `g_dos_slips` setting puts DOS's ways back.
- The push's "free" test is the engine's push test (md_move.md); the walk's terrain test is the leader's.
- The barge sweep runs once for each world turn with minutes passing (md_rest.md §10's turn), and for each step
  of a rest; the window is the egg window's (the engine's md_eggs_update keeps it).
- The splash and crash effects (1fa9:be4, 1fa9:a8a) are MD's own (md_sound_effects.md §4, built 2026-12-11), as
  are sounds 12 and 13.
- Object 441 (unnamed; two on level 4, at (98, 147) and (211, 178)) follows §1b and §2's frames; what it is was
  not read.

## 6. Test hook
`make check-md-use`: `MD vehicle rail along` (a rail car pushed along its track moves), `MD vehicle rail across` (across
it: the words), `MD vehicle rail no track` (Blocked!), `MD vehicle barrow diagonal` (the words), `MD vehicle walk
push` (the leader walks into a rail car on its track: both move), `MD vehicle walk refused` (across the track: the
words, nobody moves), `MD vehicle car splash` (into a canal with water: gone), `MD vehicle car crash` (drained: a
smashed car in the canal bed), `MD vehicle car onto the entrance` (from the Olympus entrance north: it goes), `MD vehicle car goes
down` (the leader's step: the car, its load kept, at (179,224) on level 4), `MD vehicle barge moves` (a barge with the canals on goes a tile with its load and the
party), `MD vehicle barge blocked` (land ahead: the lever to centre), `MD vehicle barge stays off` (canals off: it
stays), `MD load on barge track stays afoot` (§4a: the load's vessel step with the party on the cargo barge's track over
the canal: nobody boards, the party stays shown).

## Status
2026-12-11: read and built (§1-§4); the 11 `MD vehicle` tests pass. Martian Dreams has no airship or balloon:
none of its 1,024 object names nor any GAME.EXE string names one. The splash and crash effects built 2026-12-11
(md_sound_effects.md); `MD sfx car splash` and `MD sfx car crash` check them.
