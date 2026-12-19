# Martian Dreams: what creatures and companions do on their turns

Games: Martian Dreams. U6's turn order and worktypes are rules/combat.md §8b, SE's changes rules/se_ai.md; MD keeps
the turn order and changes the routines below.
Implemented by: /render gamedemo.c (gl_md `wt_act` = `md_wt_act`; `md_nearest_foe`, `md_dist`, `md_pick_weapon`).

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin), read in the RE workspace outside this repo:
>                  the worktype switch 0x19ce2 (its 45 cases at cs 0x170d : 0x32c9), CLOSE 0xb936, RANGE 0xbb87 with
>                  its weapon 0xba72, WILD 0xbdb5, FLEE 0xc062, 0xa 0xc1e8, 0xb 0xc322, 0xe 0xc4e8, 0x12 0xc91a,
>                  0x13 0xc622, 0x14 0xcdc2, 0x15 0xd819, 0x19 0xcb44, 0x95 0x1b00e; the foe finder 0xb69d, the
>                  weapon choice 0xb4bf with its spread test 0xb432, the distance 0xb305 and 0xb2b8 (table DS:0x6c0),
>                  the walk 0x196a5, the step 0x19301; the plant list DS:0xe86. Each compared with SE's twin.
> - References   : none (DOS GAME.EXE only); se_ai.md for SE's routines.
> - Tools        : objdump (8086), the RE workspace's mdread.py and twin.py.
> - Validated by : `make check-md-use` "MD ai ..." (§12); not watched in DOS
> - Confidence   : probable (read from the code)
> - Last updated : 2026-12-19 (§1 the walk's diagonal: no corner rule); 2026-12-13 (§1b, watched in DOS)

## 1. The switch (0x19ce2)

A party member who is not asleep first takes up its combat mode (0x7e5c, as SE). An actor whose object status has
0x80 (wild) fights WILD; out of combat the per-minute block clears that bit (md_rest.md §11), so a hatchling given
it (md_eggs.md §3) is wild only in a fight. Otherwise its worktype picks:

| worktype | MD does |
|---|---|
| 4 | RANGE, §4 |
| 6 | WILD, §5 |
| 7, 9, 0x1b, 0x9f | FLEE, §6 (SE's) |
| 8, 0xa0 | CLOSE, §3 |
| 0xa | §7 |
| 0xb | §7 |
| 0xc, 0x8f | wander (SE's) |
| 0xd, 0x11 | the rockworm, §11 |
| 0xe | §8 |
| 0xf, 0x10, 0x8b-0x8e | nothing (MD has no dance) |
| 0x12 | the hidden giant maw and sand trapper, §9a |
| 0x13 | the dust devil, §9b |
| 0x14 | the oxy leech, §9c |
| 0x15 | §9d |
| 0x16, 0x18 | the bull, the cave worm (md_dream.md §9, §10) |
| 0x17, 0x1a | §11b |
| 0x19 | the tentacle, §9e |
| 0x82-0x85, 0x90, 0x94, 0x96 | as U6 (the walked path, the post, the meeting); 0x96 talks, §10 |
| 0x95 | §10 |
| 0x98 | the guard, §11c |
| 0x99-0x9e | Coker and Stoker, §11d |
| anything else | pays 5 |

When the routine spent no points it pays 10, as in U6.

**The walk's diagonal (0x195c1, read 2026-12-19).** The walk toward a place (0x196a5) tries its straight steps with
the step 0x19301 and its diagonal with 0x195c1: the direction is the two straight ones' middle (north-west for north
and west), and the step test (0x10a4f) is asked once, for the tile it goes to. The two tiles beside the diagonal are
not read: MD has no corner rule for its creatures either (movement_turns.md §4, MD). Seen in play (the bot, 2026-12-19):
the dreamed minotaur in the china shop's west doorway (55, 62), Tiffany standing at (55, 61) and the wall's edge east
of it, reaches (56, 61) only so; with U6's corner rule it stayed at the doorway and Tiffany was never freed.
Self-test `MD ai diagonal no corner rule`.

## 1b. Schedules and a loaded game

> Provenance: the hourly routine 0x1ae6d, the pass that serves worktype 0x81 (0x1a755) and its "put at the place"
> 0x189df (the move 0x1cfe2) read 2026-12-13; then WATCHED in DOS (DOSBox-X, GAME.EXE, a new game with its clock set
> in the objlist, turns passed, saved, the objlist read back).

- A load takes the worktypes back as saved (objlist 0x11f1); it sends nobody anywhere. An actor whose only entry is
  a placeholder stays where the objlist has it: **Cooter (24)**, whose one entry is (1,1,1) worktype 0x89, was still
  at (93,202) on level 1 with 0x90 after DOS ran from 23:57 to 00:09; so were the dreamers 42-49 at (1..6,1),
  whose entries are their homes in the Martian city.
- On the hour, 0x1ae6d marks an actor 0x81 (go to the entry's place) when an entry has that hour and day, the
  actor is not in the party, its worktype is 0x80 or more (or 7), and its word at DS:0x9cc4 is not 0. 0x1a755 then
  puts up to three 0x81 actors a pass at their places at once (0x189df) and gives them the entry's worktype.
  Watched: Yellin (26), far from the party, kept (206,470) and 0x90 from 05:57 to 06:13 although his 06:00 entry is
  (201,469); so the DS:0x9cc4 word is read as "loaded near the party" (probable, its writer not read).
- Ours: a load keeps every SE and MD actor where the save has it, except one saved on its way (0x81-0x86), which
  goes on to its place. The hourly change for actors far from the party is still U6's (they move to a new entry's
  place); to be made DOS's (§Status).

## 2. The parts shared by the fights

**The nearest foe (0xb69d).** None when the one looking is not on the party's level. Otherwise SE's (se_eggs.md
§6a: living, seen, within 11 on both axes, the nearest by the square of the distance, a tie to the bigger blow in
the creature table, one in worktype 7 only within 5 of the party), on the party's level, never the dust devil
(381), and by alignment:
- neutral: anyone not neutral; good: anyone with the evil bit (evil or chaotic); evil: anyone with the good bit;
- chaotic: anyone not of its own kind (SE: neither chaotic nor neutral), and a rockworm (372) not its base (370) or
  body (371), and the tentacles (254, 362) and the giant maw (373) not each other.

**The distance (0xb305)** from an attacker to a tile: U6's table (combat_dist), measured from the attacker's tile,
except for the creatures drawn on two tiles. One whose tile is twice as wide or twice as tall (one of the tile flags
0x80, 0x40) measures from the tile north of it when it faces north, west of it when it faces east, else its own; one
on four tiles (both flags) is at distance 1 from any tile 2 left to 1 right and 2 above to 1 below, else the table.

**The weapon (0xb4bf).** The attacker is *careful* when it is not evil and 1-30 is not above its intelligence. Its
choice starts with its own hands (damage 0); each readied item whose range reaches the foe is weighed, the most
damage winning (first on a tie):
- the weed sprayer (129) and spray gun (261) only where they work: with paint (quality not 0) at a foe whose status
  has 0x02 (unseen), with weed killer at one of the plants (DS:0xe86: 205, 408, 168, 170, 171, 300, 307, 299) or a
  creature whose row has flag 0x80 without 0x4000;
- the heat ray (240), freeze ray (241) and Belgian combine (45) have their setting chosen: a careful attacker whose
  spread would take in a party member (0xb432: anyone with flag 0x80 among those the cone, md_combat.md §3c, reaches)
  sets 1 (single shot only), anyone else 0 (both);
- a careful attacker does not weigh the shotgun (43) when its spread would take in a party member.

**The strike.** In reach (the distance not past the weapon's range) and either beside the foe (distance 1 or less)
or with a clear line of fire (0x8a0c): it strikes (md_combat.md §3c) and pays 10. In reach but blocked: it walks to
one of the two corners (a coin: its own x and the foe's y, or the foe's x and its own y); SE steps at right angles.
Out of reach: it walks at the foe.

## 3. CLOSE (8, 0xa0; 0xb936)
The foe, the weapon, the strike (§2). No foe: it wanders. (SE's without its grenades and devices, and with one walk
to the corner, not SE's two.)

## 4. RANGE (4; 0xbb87)
SE's (se_ai.md §3), with MD's foe, distance and corners. Its ranged weapon (0xba72) is SE's. A foe within 2 on both
axes: it steps away. DOS walks to the tile whose coordinates are the difference of the two positions (slip 16,
md_deviations.md; SE's code is the same, its slip 32); the engine walks to the tile opposite the foe. RANGE has no beside-the-foe
shortcut: in reach, the line of fire decides.

## 5. WILD (6; 0xbdb5)
SE's choice of target (the highest strength + dexterity + intelligence within 8, seen and living, the first on a
tie), by alignment: good only the evil (exactly 0x20), evil only the good (exactly 0x40), chaotic anyone not of its
own kind (with §2's pairs), neutral anyone. No target: it fights as CLOSE. The weapon and strike as §2; a strike
pays 10 and ends it; a failed walk gives its points back and it fights as CLOSE. Every way but the strike pays 5
more.

## 6. FLEE (7, 9, 0x1b, 0x9f; 0xc062)
SE's (se_ai.md §5), with MD's foe.

## 7. 0xa (0xc1e8) and 0xb (0xc322)
- **0xa:** a party member within 2 on both axes: 1 in 2 it walks to the leader. Otherwise 1 in 2 it pays 5, else a
  coin picks an axis and it walks 10 tiles one way along it. DOS sets that coordinate to 10 (or 1014), not 10 from
  where it stands (slip 17: its sum and test read as one expression; SE adds 10); the engine walks 10 tiles.
- **0xb:** a party member within 2 on both axes and 1 in 6 (U6 and SE: 1 in 8): it turns to CLOSE (8), its status
  gains the evil bit (a good one becomes chaotic), and the airsquid 378 becomes the airsquid 380 (its frame kept),
  with 5 more strength, 5 less dexterity, 5 fewer points this turn, 7 less intelligence and 20 more hit points; it
  fights (§3). Otherwise it roams as 0xa (the same slip).

## 8. 0xe (0xc4e8)
The giant maw (373), the tentacle (362) and the sand trapper (386) first take frame 3 or 7 (a coin). A neutral one,
or one with no foe, pays 5. Otherwise the weapon and distance (§2): in reach and beside or clear, it strikes and pays
10; in reach but blocked, it pays 5. Out of reach, a giant maw or sand trapper 8 or more from its foe sinks: its
status gains 0x02 (unseen) and its worktype and original worktype become 0x12; it pays 5.

## 9. MD's creatures
### 9a. 0x12: the hidden giant maw and sand trapper (0xc91a)
No foe: it pays 2. A foe within 1 of it (by its distance, or the foe's): `Suddenly, something bursts up through the
sand!`, sound 33, combat begins, it becomes 0xe (worktype and original worktype) and seen. A giant maw puts out 10 to
30 tentacles (two rolls of 0-10, plus 10): each a new creature 362 at frame 3, worktype and original worktype 0x19,
its quality the maw, its alignment its own row's, placed on the first of 8 tries at the maw's tile plus 0-12 less 6 on each axis where it can
stand and nothing lies (or only a tentacle's far part); none found, it is removed. Then it acts as 0xe (§8). A foe
farther: it pays 2.

### 9b. 0x13: the dust devil (0xc622)
Pays 5. In the dream of the minotaur (DS:0x16d4 = 68) a minotaur (398) with this worktype either shakes the screen
(a coin; 0xf289, 4, 1) and goes on, or stops there. It steps in a random direction (0-7), then strikes everything on
its new tile but itself and those who take no harm (0x7d85): a wound (md_combat.md §3g) of 1-10 plus 1-10. The step
(0x19301) asks the usual test (0x10a4f), which has no exception for it, so it never steps onto an actor: what it
wounds is the things lying on its tile. The shake is SE's tremor with MD's effect 0 (md_sound_effects.md §4).

### 9c. 0x14: the oxy leech (0xcdc2)
No foe: it pays 5. A foe not within 1 (either way): it walks at it and pays 5. Within 1: when the foe carries oxium
(131) it is drained; otherwise the first other party member within 1 who carries oxium is; otherwise it strikes its
foe (§2's strike with its hands) and pays 10. Drained: a flash on the one drained (0x8f7d), the whole stack of oxium
goes into the leech's pack and keeps 0 to its quantity, `Oxium stolen!`, sound 36, it pays 10; then when 0-50 is not
above the quantity it had, it turns to flee (worktype and original worktype 0x1b).

### 9d. 0x15 (0xd819)
It steps south. When the step fails and its foe is within 1, the foe is hurt (md_combat.md §3e, harm 0, 6). It pays 3.

### 9e. 0x19: the tentacle (0xcb44)
Its foe, weapon and distance (§2). In reach and beside or clear: an unseen tentacle rises (seen, 0.4 s, back to
object 362 at frame 3, or 7 one time in 3), then it strikes and pays 10. In reach but blocked: nothing. Out of reach:
- seen: it pays 5. When its hit points are below a quarter of its most (`most / 4 > hp`), or a 1-100 roll is above 50, it sinks
  (object 254 at frame 0, 0.4 s): a wounded one is gone, the other becomes unseen;
- unseen: when its maw (its quality) is more than 8 away it is gone; otherwise it walks at the foe, and when 0 to
  twice the distance is 1 or less it rises (as above).

## 10. The talkers
- **0x95 (0x1b00e):** on the party's level, within the window, and within 2 of the Avatar (actor 1): it talks to the
  Avatar. Otherwise it pays 5. Nothing changes its worktype, so it talks again on its next turn while still that
  near; the one who starts with it, Jean (60), dies at the end of his talk.
- **0x96:** within 4 of the leader: it goes to the nearest member (0x19ad6) and, reaching one, turns to 0x90 and
  talks to it. Otherwise it works at its post (0x90).

## 11. The rockworm (0xd 0xd230, 0x11 0xd7e6, its pull-back 0xcff6)
Three kinds make one worm: the base (370, an actor that never moves, its frame its direction 0-3), the head (372, an
actor; its frame twice its direction plus an animation bit 0/1) and the body pieces (371, things, each on a tile the
head has left, its quality the head). The base's quality is its head, the head's its base (0: none). The head's
quantity remembers the direction it last pulled back from, plus 1 (0xff: none). The directions are 0-7 from north
clockwise (DS:0xae/0xb6); the worm uses the four even ones.

**0xd, each of the three's turn (the base and the head work at 0xd):**
1. One whose partner (its quality) is dead (actor flag 0x10) or gone dies at once and silently (hp 0, dead, worktype
   0, deleted) and spends nothing.
2. Off the 40x40 window only the base acts (anything else pays 5). A head whose base is off the window or more than
   8 away on an axis pulls back one piece (below) and pays 5.
3. Its foe (§2's finder), the distance (§2), and the direction toward the foe (0x7d1d); a diagonal one is made even
   (the turn counter-clockwise), remembering that it was diagonal.
4. **The base:** with no head and its foe more than 1 away, it puts out a head (a new creature 372, worktype and
   original worktype 0xd) on the tile in that direction. Where the head can't stand (0x104e7) it tries the other
   three directions clockwise (+2 each); none: the head and the base are deleted (and DS:0x16a3, the scripted-foe
   count, goes down by one when above 0). Placed: the base takes frame direction/2, the head frame direction + a coin,
   the head pays 5, and the two name each other. Whatever happens, the base then pays all its points; it never
   strikes.
5. **Anything else at 0xd** (the head): a foe at distance under 2 is struck (§2's strike with its own body) and it
   pays 10. Otherwise it looks at the tile in the direction:
   - one of its own pieces lies there: it pulls back one piece, spending nothing more;
   - the direction is not the one it last pulled back from, it can enter the tile (0x10a4f), no actor stands there
     (0x1714e) and it turns to face it (0x17923, which sets frame direction + the other animation bit): it **grows**:
     a piece goes on the tile it stands on, the head moves on, faces there, forgets its pull-back, pays 5. The
     piece's frame: going on straight, 1 north-south, 0 east-west; a bend, (2^(new/2) + 2^(back/2)) / 3 + 1 (north
     and east 2, east and south 3, north and west 4, south and west 5), back being the head's old frame + 4. A piece
     that can't be made: it stays and pays 5;
   - otherwise, when the foe's direction was diagonal and the other side is untried, it tries that one (+2);
   - else on a coin it pulls back one piece, and pays 5.

**Pulling back one piece (0xcff6, with a flag):** the piece behind the head (its facing + 4) with its quality the
head. Found and in the window: the head's new facing is the piece's other end (a bend: (frame - 1) × 3 less the bit of
the head's facing, its one bit's place × 2, + 4; straight: its facing kept); the piece is deleted, the head moves onto
its tile with the other animation bit, and the answer is the old facing. Found but off the window: -1. None: without
the flag it pays 5 and answers -1; with the flag, when its base lies there, the head is gone (dead, deleted), the
base's quality is 0 and the base dies (0x9300: no words, the rockworm casing 340 as its remains).

**0x11 (going home):** the base pays all its points; the head pulls back one piece with the flag.

**Deaths (0x92fe, md_combat.md §3j):** a base dying while its head lives kills the head instead (its words,
experience and remains), and the head's death takes the base with it at once, silently (no words, no remains); a head
dying takes its base the same way. The pieces stay where they lie.

**No foe:** DOS reads a position for actor -1. The engine's base pays its points; its head pulls back on a coin and
pays 5 (the last branch). A blow at a base or a piece strikes its head unless that one is dead (md_combat.md §3c).

## 11b. Things that walk or settle (0x17 0xd89e, 0x1a 0x1af67)
- **0x1a (settles):** the creature becomes a thing: a new temporary thing (status 0x20, as every thing the game makes:
  0x1c1fe) with its object number and frame, its quality the creature's quality and its quantity the creature's hit
  points, on its tile; the creature pays all its points and is deleted. (When no thing can be made DOS prints a
  programmer's line, 0x22f1, and keeps the creature.) The eggs' trees hatch this way.
- **0x17 (a walking tree):** a tree creature (408) with the marker thing 424 on its tile pays all its points and is
  deleted. Otherwise it becomes the marker creature 424 (frame 0) and goes on as one: a 424 makes sure a tree thing
  lies on its tile (none: a new temporary 408 at frame 3), steps in a random direction (0x19301), and the tree thing
  follows it onto its new tile. It pays 5. Anything else at 0x17 steps at random and pays 5.

## 11c. The guard (0x98, inline in the switch)
Three times in four it works at its post (0x19508, as 0x90). Otherwise its foe (§2); none, or the foe 5 or more from
the post (the larger axis, 0x7e0b): the post. A foe within 2 of the guard (the larger axis) is flashed (0x8f7d) and the
guard walks back toward its post (0x196a5). Otherwise it walks at the foe.

## 11d. The coal (0x99-0x9e, inline in the switch): Coker (112) and Stoker (113)
Each changes only the worktype (not the original). A step is the usual step (0x19301); "on screen" is within 5
across and 4 down of the party (0x1b99b).
- **0x99 (Coker mines):** a step north. Blocked: a vein of coal (446) two tiles north: the sound 0x10 when on screen,
  and 0x9a.
- **0x9a (Coker carries):** a conveyor belt (188) on the tile south: a huge lump of coal (447) is put there, kept (not
  temporary), and 0x9b. Bare rollers (192) there: 0x9b. Neither: a step south.
- **0x9b (Coker waits):** a lump or bare rollers on the tile south: nothing. Neither: 0x99.
- **0x9c (Stoker returns):** a conveyor belt (191) two tiles south: 0x9d. Otherwise a step south; blocked and on
  screen: `Stoker's path is blocked!` and the sound 0.
- **0x9d (Stoker takes the coal):** every lump on the tile south is removed, then 0x9e. None: nothing.
- **0x9e (Stoker stokes):** a step north. Blocked: a furnace (233) on the tile north or north-east is stoked, then
  0x9c; none: when on screen, `Stoker's path is blocked!` and the sound 0.

**Stoking.** With the belt repaired (actor 114's flag 0x04, md_use.md §3al): when the underground power is on and not
on the coal only, nothing; otherwise, when on the coal only, both flags are cleared and the power goes off
(md_power.md §2b); then the underground power is on for good (actor 115's flag 0x04, §2a) and the event 0x552cd
plays: the scene MIDGAME2 (3 pictures), then the tower tops (201) around (992, 480) take frame bit 4 and the cables
214 there become 215. Without the repaired belt: the coal lever's routine (md_power.md §2f: `The coal begins moving
down the belt.`, the power on the coal only, the conveyor once); DOS then sets the furnace's frame to the frame of the
thing four places on in the object list (the index ORed with 4 where 0x552cd ORs the frame: slip 18); the engine
leaves the furnace lit. The scene and its tower are md_scenes.md's routine 2 (on another level, the save's records).

## 11e. The dream's two (built with md_dream.md)
0x16 the bull and the red cape (162; actor 84): md_dream.md §9. 0x18 the cave worm (overlay 84): md_dream.md §10.

## 12. Test hook
`make check-md-use`: `MD ai foe chaotic` (a chaotic creature passes over its own kind), `MD ai range away` (RANGE steps
away from a foe beside it), `MD ai 0xb airsquid` (the airsquid turns: 380, evil, CLOSE), `MD ai maw surfaces` (the
hidden maw's words, worktype 0xe, seen, tentacles linked to it), `MD ai leech drains` (the Avatar's oxium is stolen),
`MD ai rockworm grows` (the base puts out its head; three turns lay three body pieces toward the foe),
`MD ai rockworm pulls back` (one piece taken up, the head a tile back), `MD ai rockworm dies` (a blow killing the base
kills the head, and both go), `MD ai maw takes tentacles` (the maw's death removes its tentacles), `MD ai settles`
(0x1a: a thing with the creature's hit points as its quantity), `MD ai stoker stokes` (with the repaired belt the
power is on for good and the coal-only state cleared; without it, the coal lever's routine).
Not yet tested: the corner walk, the dust devil, the tentacle sinking and rising, the walking tree, the guard, the
Coker's and Stoker's walks (the bot phase).

## Status
2026-12-13: §1b's load rule built (Cooter stayed out of reach of the bot, md_walkthrough.md cooter); still U6's: the
hourly move of actors far from the party (listed in md_deviations.md).
2026-12-11: §1-§11e built (§11e and the dust devil's minotaur with the dream world, md_dream.md), the hook `make
check-md-use` passing.
