# Rules: Movement, turn cost, time advance

Games: U6 / Savage / Martian — default = U6; verify deltas
Implemented by: /engine (world.c, ruleset.c) + RuleSet hook move_turn_cost
Tracked in: /docs/INDEX.md  ·  Milestone: M5

> Provenance
> - Derived from : our world model design + reading the U6 surface (u6map).
> - References   : general U6 knowledge (tile-based movement, time advances per
>                  step); §3 time per step from READING ScummVM/Nuvie `core/player.cpp`
>                  (the base step cost) and the U6 actor script `u6/actor.lua` (the turn
>                  loop: one game minute per turn, every actor's movement points refilled
>                  by its dexterity) — re-expressed, no code transcribed.
> - Tools        : /tools/enginetest (headless), /render game demo.
> - Validated by  : enginetest asserts passable steps move + advance the clock,
>                  water steps are blocked (no move/turn), toroidal wrap, and
>                  deterministic RNG. All pass.
> - Confidence   : confirmed (movement mechanics) / PLACEHOLDER (passability
>                  source) / guessed (exact turn-cost value).
> - Last updated : 2026-12-23 (§2 the leader and a member change places); 2026-12-14 (§4 MD's forced objects: their own edges, no corner rule); 2026-12-02 (§4 a forced object sets the ground's verdict aside: the bridges both ways)

## 1. System
The player occupies one surface tile (0..1023 on each axis, toroidal wrap). A
direction input attempts a one-tile step; it succeeds only onto a passable tile,
and a successful step advances the game clock by the move's turn cost.

## 2. Observed / implemented behavior
| Input / situation        | Result                                            |
|--------------------------|---------------------------------------------------|
| step onto passable tile  | player moves; turns += 1; clock += turn cost      |
| step onto blocked tile   | no move; no turn; clock unchanged                 |
| step off an edge         | wraps to the opposite edge (toroidal, 1024 = 2^10)|
| step onto another actor  | no move, as a blocked tile (DOS, seen 2026-11-07) |
| step onto a party member | the two change places, alone or not (DOS, below)  |

**Someone in the way (DOS U6 4.5, observed 2026-11-07 in DOSBox).** The Avatar at (305,350) pressed Up
into Nystul's chair at (305,349): the Avatar stayed where he was. The same Avatar pressed down-right into
Dupre at (306,351): the Avatar took Dupre's tile and Dupre moved to (307,351), aside, not back onto the
Avatar's old tile. So only party members give way: they change places, and with the party walking the member then
follows (§3c), which is why it was seen beside him and not behind him. The small creatures that anyone may share a tile with
(combat.md §7c) are let through for the Avatar as for everyone else. Until 2026-11-07 u6e let the Avatar walk onto
anyone: the bot found him standing on a giant ant in the Ant Mound, where the fight could no longer go on.

**Changing places (read 2026-12-23: MD's leader step 0x18167, SE's 0x155b3, U6's 0x1787e).** Once the step is
allowed and before the leader moves, the party is searched in roster order for a member who is not the leader, not
dead (status 0x10) and stands on the tile to be entered, on the leader's level. The first found is put on the tile the
leader is leaving, by the common mover, and turned to face the way opposite to the step ((d + 4) & 7). Nothing asks
whether the leader walks alone (solo), so there too no two members share a tile. U6 adds two exceptions: a mouse
(object 354), as the leader or as the member, changes no places (it shares the tile); and a member whose worktype is
3 (FRONT) first tries a step to the tile ahead of him, the leader's way (0x19317), and changes places only when that
does not move him. Until 2026-12-23 u6e left the member under the leader and relied on the followers' pass to move him
off, so when one walked alone the two stayed on one tile, where a crosshair picks only one of them (found by the bot:
rounds M)oved to Dibbs went to the Avatar on his tile). The engine: `member_gives_way`; self-tests `alone swaps
places` (MDUSE, SEUSE, SCHED.REQ).

## 3. Turn cost and the clock (RuleSet hook)
`move_turn_cost(world, dx, dy)` → the step's **movement points**; U6 = **5** for a walking step.
The game clock counts **minutes**. In the reference one turn is one minute, and each minute every
actor's movement points are refilled up to its **dexterity**; a step spends 5. So the Avatar takes
about dexterity / 5 steps per game minute (dex 20 → 4 steps).

u6e keeps one world turn per step (NPCs and the party act once per step, which matches the
reference while their dexterities are close to the Avatar's) and charges the clock separately:
the step's points accumulate and a minute passes per *Avatar dexterity* points (`world_spend`).
A passed turn (space) ends the current minute. Vehicles spend their own points (wind.md §2) the
same way; §3b has every other price. Rest keeps explicit ten-minute rest turns (rest.md).

### 3b. What DOS GAME.EXE 4.5 does (read 2026-11-04)
Every actor holds movement points, a signed byte. **Spending** (one routine for everybody): an actor of
type 431, the horse with a rider, pays half, rounded down; the minimum is 1.

**The next to act** is the actor with the highest points / dexterity, among those alive, on the party's
level, within 39 tiles of the leader, with points above 0 and able to move. A follower out of combat is not
picked: it walks when the leader does, and when any follower is at 0 or below the leader's points go to 0,
so **the slowest walker sets the pace**. An actor that is too far away loses its points.

**When nobody has points** the minute ends: an actor below 0 gets its dexterity added, any other is set to its
dexterity, so debts carry over and savings don't, and the clock moves one minute.

| Action | Points |
|---|---|
| A step | 5 + the impedance of the ground (below). The leader pays for the tile it enters, others for the tile it leaves. |
| A diagonal step by the leader | 5 more |
| Raft, balloon | 5 |
| Skiff, ship | by the angle to the current or the wind (wind.md) |
| A)ttack, by anyone | 10 |
| A foe with nothing to do | 5 |
| G)et, D)rop | 3 |
| M)ove, U)se | 5 (a refused use costs nothing) |
| C)ast | 10 + 3 × the spell's circle |
| L)ook, T)alk, readying | nothing |
| P)ass | all the leader has left |

**Impedance:** the high nibble of tileflags1, for the map tile and for each thing on it, skipped for an
impassable tile. So open ground costs 5, forest 12 and swamp 20.

**Ours.** The same: `sched_run` picks as above and hands the keys back when the actor at them comes up (combat.md §8b). The clock moves in
`minute_end`. What the minute does (`minute_effects`), from the routine behind DOS's clock: the magic timers (Light 100, Great Light 255,
Infravision, Eclipse and Negate Magic 20, Time Stop 10 and it stops the clock too); torches and readied rings and cloak for the party; the
conditions' own rolls (magic_skills.md §5b); the wind; what lies underfoot. On the hour: schedules (§8b), the drunk sobers, each magic-user
gains mana equal to its level up to its maximum. **Nobody regains health by walking**, only by resting, potions, spells and the regeneration ring. R)est and the test hooks use `step_npcs`, a minute's worth for everyone at once.

**Savage Empire** (its spend routine 0x14ebc, read 2026-11-22): actors 0-15 pay 2 less while there is no combat
(DS:0x2860, set by 0x1810:0x12a and cleared by 0x1810:0x23b), never below 1; a step is charged by 0x16856 (5 + the
impedance where the walker now stands) and a diagonal 5 more, as U6's. Aboard the raft actor 0 walks this way
(se_use.md §5w). The followers (0x14fb7, read 2026-11-27) are U6's
§3c: two passes after the leader's step, and in each pass every follower it considers pays a flat 5 through the
spend routine (so 3 out of combat), whether it moved or stayed. It passes over, with no charge, the leader, anyone
on another level, the dead (status 0x10), and those failing two more tests not yet named (a per-actor byte that
must be 1, probably the following worktype, and bits 0x16 of another per-actor array, probably held or asleep); aboard the
raft it returns at once. A follower keeps its facing. The engine does the same.

### 3c. Followers (DOS, read 2026-11-05)
Out of combat the others take places behind the leader. Slot n (roster order, leader skipped) lies `back[n]` tiles behind it and
`across[n]` to the side, along the leader's facing: across -1, 1, 0, -2, 2, -1, 1, -3, 3, 0; back 1, 1, 2, 2, 2, 3, 3, 3, 3, 1.
Two passes after each step of the leader. In each pass, each follower: if it stands clear of those before it in the line and beside one of
them it stays, except that in the second pass it still moves if its place lies ahead along the facing. Moving, it scores all eight neighbours it
could enter: 0x100 (a damaging tile 0x80, or none at all if it was already beside someone); 0x100 more for ending beside one of those
before it, or 0 if it was beside one and wouldn't be; less the distance to its place. It takes the best above 0. Either way it
pays 5, each pass, so **10 points for each step of the leader**, and a follower at 0 or below ends the leader's points.

Every other walker refuses a damaging tile.

Until 2026-10-30 a step cost a flat **10 minutes** (a placeholder): a day passed in ~144 steps,
about 40× too fast, so schedules, nightfall and torch fuel ran away while walking.

## 4. Passability — from TILEFLAG (real)
Derived from **TILEFLAG** tileflags1: a tile is impassable for walking if
**Impassable (bit1)** or **Wall (bit2)** is set (`flags1 & 0x06`). Water carries
Impassable (blocked); shore is "Wet" only (walkable); swamp is Damaging but
passable. /tools (mkworld, passability.h `compute_passable_tflag`) precomputes the
256-entry terrain table; this replaced the old water-colour heuristic and now
blocks mountains/walls/bushes too. (Confirmed against real tiles: tools/passprobe.)

**Object blocking:** impassable OBJECTS (wall/furniture/closed-door tiles, again
`flags1 & 0x06`) are tracked in a 1024×1024 bitmap the engine builds from the
surface objects (render/gamedemo build_blocked, rebuilt on door open/close);
`world_is_passable` checks the terrain table AND this bitmap, so the player and
NPCs no longer walk through wall/furniture objects. tileflags1 ships in the world
pack (U6WG). (See docs/formats/tileflag.md.) A big object (tileflags2 size bits) blocks on each of
its cells by that cell's own tile, not only on its anchor: a fountain blocks all four of its tiles
(seen in DOS U6 2026-11-07: the castle garden fountain at (304..305, 378..379)).

**Eight ways.** DOS GAME.EXE 4.5 reads Up, Down, Left, Right, Home, PgUp, End and PgDn as the eight
directions (its key switch at image 0x648b, extended codes 0x147..0x151, direction index 0..7 into the
dx/dy tables at DS 0x1a2/0x1aa); on a PC the keypad's 7 9 1 3 are those last four. u6e: the arrows,
the keypad digits (8 2 4 6 and 7 9 1 3) and Clr/Home for north-west.

**A diagonal step needs one side open.** If both tiles beside the diagonal (the one across and the one
down) are blocked, the step is refused, with no message and no time spent; with one of them open it
goes. Seen in DOS U6 (DOSBox-X, 2026-11-07): from (304,377) to (303,378) with a bush and the fountain
either side, refused both ways, the target reached the long way; from (303,379) to (304,380) with the
fountain on one side only, taken. M)ove has the same rule for a pushed thing.

**Alone, a member walks as its kind.** In solo mode the one who walks keeps its own walker rules: a mouse
(Sherry) goes through mouse holes (213, 282, 310) as combat.md §7c has it for every mouse; that is how the
Rune of Valor is reached. Until 2026-11-07 the leader always walked as the Avatar (found by the bot).
It also lifts and carries as itself: G)et weighs what it carries against its own strength × 20, the thing goes
into its own pack, and the radium test asks for the tongs in its own hands. (The engine swaps the member's
data into the Avatar's slot while it plays alone, its readied things' fuel and charges with them; until
2026-12-14 SE and MD's G)et weighed the Avatar's load and put the thing in the Avatar's pack. Found by the
bot: in Martian Dreams no member could lift the grown Martian body. MDUSE self-test `MD alone lifts with its
own strength`.)

**The Savage Empire: open edges (2026-11-28).** Read from SE's GAME.EXE (the walker's test 0x130f:0x265,
image 0x13355; the step by direction 0x1693c calls it; TILEFLAG's first 0x800 bytes are its tileflags1)
and seen in DOS SE (DOSBox-X): on a tile whose tileflags1 has Impassable (0x02), the high nibble is not a
cost but a set of open edges: **0x10 west, 0x20 south, 0x40 east, 0x80 north**. A step by an ordinary
walker (not flying, swimming or a boat) from the current tile (cur) to the next (dst), map tiles only:

1. dst has Wall (0x04): refused.
2. cur is Wet (0x01): the plain rule, dst refused if Impassable.
3. A straight step: it must enter dst through an open edge if dst is Impassable (moving west needs dst's
   east edge 0x40, east needs its west edge 0x10, north its south edge 0x20, south its north edge 0x80),
   and leave cur through an open edge if cur is Impassable (west needs cur's 0x10, east 0x40, north 0x80,
   south 0x20).
4. A diagonal step: refused if cur, dst or either tile beside it (across, down) is Impassable.
5. Then the objects on dst, as before. Only dst's objects count, so U6's rule that a diagonal needs one
   side open does not apply to objects in SE.

On a tile without Impassable the high nibble stays the step's cost (§3; 0x16856 adds it only then). A tile
an object forces passable (tileflags3 bit 2: the steps cut into cliffs, 158) is walked as open ground.
**A big object forces its other cells too, each by its own tile** (2026-11-29, seen in DOS SE): an object
double-width (tileflags2 0x80) and/or double-height (0x40) covers the cells left and above its tile with
tiles T-1 (left, or above), T-1/T-2 (left, above) and T-3 (the corner), as it draws and blocks; a cell
whose tile has tileflags3 bit 2 is forced passable as the object's own tile is. The river crossing below
Disquiqui depends on it: the tall stump (157, frame 1, tile 785) in the water at (386,578) has its top
(tile 784, forced) on the cliff at (386,577), and the 2x2 ladder (156, frame 3, tile 783) at (385,582) has
its left cell (tile 782, forced) at (384,582) and its top cells (781, 780, not forced) above. In DOS the
party walked from the south shore (386,584) north to (386,582), west over the ladder to (384,582), north
into the shallow water (384,581), (384,580), east and north onto the stone (385,579); and from the stone
north into the water (385,578), north-east onto the stump's top (386,577), and north to (386,576) by the
village (positions read from the saved OBJLIST). From the ladder's top (385,581) north stays refused.
Shallow water (tileflags1 0x01 without 0x02) is walked; the edge tiles around it keep walkers out except
where such objects let them in.
SE has 43 map tiles with open edges: the low banks along rivers and cliff feet (97, 102, 107, 114 ...).
Seen: from (390,584) north onto tile 97 (0x72: west, south and east open) at (390,583), by the river below
Disquiqui; the cliff tile 112 (0x02, no edges) refuses from every side. Not built: the humanoid list
(0x131dd) outside which diagonals are refused, and the big creatures' side tiles (se_big.md has its own).
U6's TILEFLAG has 8 such tiles (water 8-15); whether U6's GAME.EXE has the same rule is not yet read.
**A forced object brings its own edges** (2026-12-01, read from GAME.EXE: dst 0x130f:0xc9c, cur 0x130f:0xb53):
an object on dst whose tile has tileflags3 bit 2 (force passage) makes the step pass whatever the ground and the
other objects say, but if that tile's own tileflags1 has Impassable, its high nibble is the open edges as above
(entering through the edge that faces the step); an object like it on cur is left only through its open edges.
The bridges over water are such objects: 232 frames 1-3 (tileflags1 0xa2: Impassable, north and south open,
tileflags3 bit 2), the bridge from (531,241) to (531,233) north of the river that leads to Pindiro. Walked
lengthwise, refused from the side. Until then ours let the object's Impassable bit block the forced tile, and
Pindiro (the queen Inara, a chief) could not be reached on foot. SEUSE self-tests: `SE bridge lengthwise`,
`SE bridge side shut`.
**The step has two verdicts** (2026-12-12, read from GAME.EXE 0x13355, whose result is leaving AND entering): the
ground gives both (rules 2-4: leaving cur through its open edge, entering dst through its); a forced object on dst
sets the entering verdict (0x130f:0xc9c), one on cur the leaving verdict (0xb53), each refused again only by that
object's own edges. So a forced object on dst does not excuse cur's ground: from a bank tile whose edge on that
side is shut, the step onto a bridge is refused, as anywhere else. Leaving wet ground always passes (0x13a87), and
from it entering is the plain test of dst's ground. (2026-12-02's reading, that a forced object on dst sets the
whole ground verdict aside, was too broad; it hid the misplaced fallen log at Barrab, se_combat.md §3f.) SEUSE
self-test: `SE fallen log both ways`. The rule "from wet ground, only the plain Impassable test" does not apply to
a step onto a forced object. Each bridge's
ends lie on wet shore (the rope, 232 frame 0, is not forced), and until then ours judged the step from that shore
onto the bridge by the plain rule, so the bridges took walkers north only: the party reached Pindiro and could not
come back. The bot's edge map (BOTEDGE.BIN) also runs the full test onto a forced tile now.
**Everyone steps by the edges** (2026-11-30): the rule sits in the step test DOS gives every walker, so the
party's followers (§3c) and the walkers' path search judge a step from the tile they leave too. Until then ours
asked of the destination alone there, and a follower stopped at a corridor of edge tiles the leader walked up (x
374-375, y 188-197, south of plate 14). SEUSE self-test: `SE follower path up the bank`.

**Martian Dreams: open edges, and no corner rule (2026-12-13).** Read from MD's GAME.EXE: the walker's test
0x10a4f (104e:56f; its ground part 0x10d72-0x10edd), called by the leader's step (0x18219) once, for the
destination. MD has SE's open edges (the same four bits, 141 of its map tiles carry them: cliff tops, walls, the
dream world's platforms) and judges a step by the ground of cur and dst only. For an ordinary walker (none of the
creature flags 0x100, 0x200, 0x400 at DS 2de5:0x1c6):

1. dst has Wall (0x04): refused.
2. dst Impassable: entered only through the edges facing the step: moving west needs its 0x40, east its 0x10,
   north its 0x20, south its 0x80; a diagonal needs both of its parts' edges.
3. cur Impassable: left only through its edges: west 0x10, east 0x40, north 0x80, south 0x20; a diagonal, both.
4. Then the objects on dst (as before).

**The belt** (0x10ab9-0x10b28, read 2026-12-13): before all of this, when the walker is actor 0 (the dream
self, our actor 1 while dreaming: md_dream.md §1) and dst's terrain is 0x6f (the belt below the first dream's
cliff), the answer is given at once and nothing else is asked, not the edges, not the objects:
- an object 417 on dst (found by 0x1b09:0x9c7): passes, unless an object 292 is there too;
- otherwise it passes only when dst is straight south of actor 0's own place (the same x, y + 1), else refused.

The belt tiles are Impassable with only the 0x20 edge, so by the plain rule no step goes from one belt tile to
the next; the party fell off the cliff onto (60,21) and could not move. The stand test 0x104e7 has the same
exception for object 0 on belt ground (0x1054d: it can stand there); DOS asks it from the step test only for a
walker off the current level or held (0x10c1b, 0x10c24), never for the dream self, so u6e does not need it. The
engine: `md_terrain_step` answers 2 (passed outright) for the leader while dreaming; `world_step_ok` takes 2 as
passed. Self-test `MD dream belt south only`.

**No corner rule:** the two tiles beside a diagonal are not read (the routine's diagonal flag, -0x14, is used
only for a double-size creature, whose diagonal steps it refuses), so a diagonal between two solid tiles goes when
dst allows it. U6's rule (above) is not MD's. When the step is refused and DS:0x1ba6 is set (not yet identified),
the leader's step tries the diagonal's two straight parts (x alone when the x distance to DS:0x1bb2/0x1bb4 is the
larger, else y first): not built. Seen in play: the first dream's hub (100,59) on level 2 reaches its teleporters
only so: (98,60) (tile 203, 0xe2: open north, east and south) is entered from the east, and (98,61) from (99,60)
diagonally between two solid tiles.

**Forced objects (read 2026-12-14, 0x10f0a-0x11047 and 0x1129d-0x11344).** The routine keeps two verdicts, may
leave (-0x20) and may enter (-0x22); the step goes when both hold (0x11547). The ground sets them as above. Then,
for an ordinary walker:
1. **The things under the walker**, in the tile's order (not the walker itself): a thing whose tile has tile flag
   3 bit 0x10 and neither Impassable nor bit 0x04 is passed over; one without bit 0x04 (forced) is passed over too.
   A forced one makes leaving pass, then, when its own tile is Impassable, takes it back unless its own edges are
   open the way of the step (west 0x10, east 0x40, north 0x80, south 0x20: the leaving bits; a diagonal both).
   With bit 0x10 the search ends there, else the next thing is read.
2. Leaving refused: the step is refused.
3. **The things on dst**: a forced one makes entering pass, then its own edges as in 1 (the same leaving bits,
   0x112eb); with bit 0x10 the next thing is read, else the search ends. Other things there are the objects'
   rule (blocking things, the pushed ones).

So a hidden path (146, tile 686: flags 1 0x00, flags 3 0x14) under the walker lets it leave in any direction,
diagonals included, and one on dst lets it enter from any side: Lowell's dream's way from (196,155) to (195,156)
is such a diagonal off a path piece, past Venus's north rim (195,155) and the void (196,156), neither of which U6's
corner test counts as open. Built 2026-12-14 (before, a forced object's tile
kept U6's rule, whose corner test refused that diagonal; found by the bot). Self-test `MD forced path diagonal`.
Not yet read: the creature flag 0x8000 with 222c:5f on open ground (0x10e6f), Damaging ground (0x08) with
DS:0x1435 (0x10edd).

## 5. Determinism / RNG
All randomness goes through the engine rng_t (xorshift32), seeded per game, so
logic tests reproduce exactly (enginetest verifies same-seed == same sequence).

## 6. Test hooks
- `make enginetest` — the M5 headless gate (movement, block, wrap, turn, RNG).

## 7. Open questions
- [x] Decode TILEFLAG for real passability (replaced the colour heuristic; terrain
      + object blocking via tileflags1).
- [x] Directional flags (tileflags1 bits 4-7 on an Impassable tile): SE's open edges (§4, 2026-11-28).
- [ ] Does U6's GAME.EXE use open edges too (its 8 water tiles 8-15 carry them)?
- [ ] Confirm U6's real turn-cost / time-advance granularity by observation.
- [x] Diagonal movement + cost (§3 cost; §4 keys and the corner rule, 2026-11-07).
- [ ] Running; party-follow movement.

## Status
IN PROGRESS (movement mechanics confirmed; passability + exact costs pending).
