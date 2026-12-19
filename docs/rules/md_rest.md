# Rules: Martian Dreams resting (the tent), the obelisks' dream, air, cold, and what passes each minute

Games: Martian Dreams. MD has no R)est key: the party sleeps by U)sing the folded tent (md_use.md §3m). No meal
(MD's food is eaten by U)se, md_use.md); rest heals by itself. The dream that raises a level asks about three
obelisks. The time routine also checks each member's air (oxium), warmth and what they carry.
Implemented by: /render gamedemo.c (`md_h_tent`, `md_rest_*`, `md_dream*`, `md_minute`, `md_hour_air`).

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin and its overlays, placed by the RE workspace's
>                  tools/md_overlays.py), read in the RE workspace outside this repo: the tent 0x5ae00 (overlay 93), the
>                  rest 0x56a97 (overlay 89 entry 3) with its tests 0x56700 (foes) and 0x56787 (too near; the seen test
>                  7d1:b2a), the dream 0x56831 (its table copied from DS:0x2143, the keys at 0x56a7f, the pronoun
>                  170d:2bb4), the gather 1534:599, the wake 1534:816, the pause 26d3:104 (the PIT), the morning tune
>                  1fa9:2ce; the time routine 0x12b27 (air 0x12c79, warmth 0x12d1e with the table 100b:15c / DS:0xcfa,
>                  cold 0x12ed0, the per-minute block 0x13085, the hour 0x13684, oxium 0x136f2), the find-in-pack
>                  1b09:bee, the box scan 1b09:ede.
> - References   : none (DOS GAME.EXE only); se_rest.md for the shape SE's rest shares.
> - Tools        : objdump (8086), the RE workspace's md_overlays.py and twin.py; tools/objsurvey (names).
> - Validated by : `make check-md-use` "MD rest ...", "MD tent ...", "MD air/cold/ice/radium ..." (§12); not watched in DOS
> - Confidence   : probable (read from the code, not watched in DOS)
> - Last updated : 2026-12-09

## 1. The tent (U)se of the folded tent 106)
md_use.md §3m: the refusals (solo mode, a dream), the place (the party's when the tent is carried, else the
tent's own), the clear box x-1..x+1, y-2..y and the flat ground x-1..x, y-2..y; then the rest at (x, y). The box
is scanned as DOS's list is sorted, by x then y; the engine looks at each tile's actor before its things. The
ground test reads tile flags 1 bit 0x02 (impassable) of the map tile; the box skips a thing whose tile has tile
flags 3 bit 0x10, a party member, and the folded tent itself.

## 2. Refusals (the rest, 0x56a97)
`Rest` is printed, then, in this order:

| condition | the rest of the line | sound |
|---|---|---|
| combat mode on | ` - Not while in combat mode!` | 5 |
| a foe: an actor 16-255 with an object, alignment bit 0x20, on the party's level, at most 39 tiles from the party on each axis | ` - Not while foes are near!` | 5 |
| someone: an actor 1-255 not dead (0x10), not asleep (0x04), not of the party (0x80), at most 5 tiles off on each axis, on the level, and seen (7d1:b2a: not invisible, not marked 0x10, its tile without tile flags 3 bit 0x10) | ` - <name> is too near to set up camp.` (the name as the thing's, 1b09:4759) | 5 |
| solo mode | ` - Not while in solo mode!` | 5 |
| a dream (the acting member past the party's list) | ` - You can't sleep while dreaming!` | 5 |

The distances are from the party's place before the tent (DS:0x167c/0x167e), not the tent's.

## 3. Poison and the berries
- Each poisoned member (status 0x08), in party order: a new line and `<name> is poisoned!`. If any was:
  `Do you really want to sleep anyway? ` on a new line, one key, echoed with a new line; anything but `Y`/`y`
  ends the rest (no sound). If none was: a new line.
- Each member with berry count C (DS:0x16b1 low nibble) or B (DS:0x16b0 high nibble, md_combat.md §5) not 0: a
  new line and `<name> complains of too much light and inanimate things keep talking.` (both),
  `<name> complains of inanimate things talking.` (B) or `<name> complains of too much light.` (C). If any did:
  `Nobody can sleep.` (more than one in the party) or `You can't sleep.` (alone), each on a new line; the rest
  ends (no sound). (DOS ends these three lines with `*`, the scroll's wait; the engine prints them without it,
  as md_use.md §3ak's dawn line.)

## 4. The camp
- The party's place becomes (x, y). Five temporary pieces of the tent (134) go up on the party's level:
  frame 3 at (x, y-1), 5 at (x+1, y-1), 6 at (x-1, y), 9 at (x+1, y), 8 at (x, y). (In DOS they are temporary
  actors; the engine makes them temporary things, not saved.)
- The party goes in (1534:599 with 1): up to 30 drawn rounds while anyone moved. Each member, in party order:
  a sleeper wakes (its own shape back); one off the level, dead, or held is passed over; one standing on (x, y)
  goes into the tent (off the map, DOS's level 6); else it steps toward (x, y); one that can't, and is within
  1 tile, is put on (x, y); one farther takes a step N, E, S or W at random. After the rounds everyone left goes
  in. The leader goes as the others.
- A pause of 0.8 s (953 200 ticks of the PIT); the middle piece shows frame 7 (shut).

## 5. How long
On a new line `Rest until sunrise? ` when the hour is below 7 or above 16, else `Rest until sunset? `. One key:
- `N`/`n`: `N`, a new line, `How many hours? `, one key: `1`-`9` is echoed with a new line and is the hours;
  anything else prints `0` and a new line, and the party comes out at once (§9) with no healing and no night.
- any other key: `Y` and a new line; the hours are 7 - hour (before 7), 24 - hour + 7 (after 16), else 18 - hour
  (the minutes are not counted).

## 6. Healing (before the night)
When the rest counter (DS:0x1673) is 0 and the hours are more than 4: each member gains
(a roll of 3-8 + a roll of 3-8) x (hours / 2) hit points, up to its maximum (2 x strength + 24 x level, md_combat.md),
and the rest counter becomes 6. It counts down once a game hour (as U6's). The panel shows the party meanwhile
(DS:0x1bac 0x91).

## 7. The night
Hours x 3 steps. Each step: the clock moves 20 minutes and the time routine runs with 20 minutes (§11: the
lights burn 20 minutes' worth; the per-minute block runs 20 times; the cold and the air are not checked while
resting, nor the hourly oxium); the view is drawn; the world takes its turn. When hours x 3 is more than the
number in the party and the step's number is below it, the member with that index has its level test (§8).

## 8. The level and the dream (0x56831)
Only actors 1-15. A member levels up when its experience is at least the table's entry for its level:

| level | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|---|
| experience needed | 0 | 100 | 200 | 400 | 800 | 1600 | 3200 | 6400 | 32767 |

The level goes up by one and the member gains 30 hit points, up to its new maximum. Its face is drawn and the
talk's window shows (window flags 0x10 and 0x20; the text paged as a talk's, converse.md §6d; `@` a keyword):

    <name> has a dream...

    <He> sees three stone obelisks, one inscribed with a book, one a heart, and one a sword.

    *<He> feels drawn to one of the obelisks.

    Does <name> touch the obelisk with the @book, the @heart, or the @sword?
    Which (B H S):

`<He>` is `He` or `She` by the dreamer's kind (170d:2bb4): `He` for 342, 343, 345 and 347-353, `She` for 344,
346 and 354-357; any other kind, at random. `Which (B H S):` is in the window's second colour (DS:0x826). Then
one key; any but `B`, `H`, `S` (either case) is ignored: `B` intelligence, `H` dexterity, `S` strength rises by
1 unless it is already 30. A blank line; the window and the panel come back.

DOS reads one word past its table for a level-8 member with 32 767 experience or more (whatever the stack
holds); the engine stops at level 8 (md_deviations.md).

## 9. Waking
- Poison: each poisoned member rolls 1-8 twice: 15 or more, the poison lifts: `<name> feels better.`; else it
  loses hours x 2 hit points, but is left at 5 when it has fewer than hours x 2 + 5. (DOS prints the name of the
  party slot numbered by the member's actor, not the member's own: a slip, md_deviations.md.)
- A pause of 0.8 s; the middle piece shows frame 8 (open). Then, with music on, the morning tune (1fa9:2ce: only
  from 5:00 to 11:59 on the surface, as SE's 0x2724f) else another 0.8 s.
- Everyone comes out onto (x, y) on the party's level (1534:816 with 1), then five rounds of the followers
  taking their places (as SE's arrival, se_levels.md); each member's movement points are renewed.
- Up to five tent pieces (134) within 6 tiles of (x, y) are taken away. The folded tent stays where it was.

## 10. The time routine (0x12b27, 120e:a47 with the minutes passing)
**When it runs.** With 0 minutes: after G)et of a lit light (0x6a62) and D)rop of an unlit light (109, 111, 113,
115, 117) in a frame above 0 (0x6390; DOS's test reads the dropped thing's number, not its kind: slip 28 of
md_deviations.md), after each step of the party (0x1812a),
a change of level (0x15f56), the move for scenes (md_levels.md §5, which the wake after a fall uses too, md_combat.md
§3m, and again after the week passes, 0x16293), loading a game (0x22810) and the start of play (0x13c31). With 1:
each turn (0x1ad88), the end of a combat (0x8106 in 0x7fd4: the combat key, the fight ending, a change of level,
the wake, loading) and the hatch's opening (md_use.md §3ac). (With 60 from a key of
the developers' own, only with actor 1's talk flag 0x40: not part of play.)

**In order:**
1. **The quake.** With actor 70's talk flag 0x08 (set when the dream machines stop, md_combat.md §3m): a roll of 0-4
   (26ce:27); on 0 the shake (0xf289, md_sound_effects.md) of 4-20 frames (26ce:27) by up to 1 pixel. So Mars
   trembles one call in five from then on.
2. **The sweep** (only with minutes passing, once for the call, not per minute): each object 0x101-0xbff inside the
   40 x 40 window on the party's level (170d:2, md_eggs.md §2), by its kind (the table at 120e:18a4):
   - 157 wormsbane plant (0x12aa7): its quality goes down by 1; at 0, in a frame above 0 it goes back a frame with a
     new quality of 10-15 (26ce:27), in frame 0 it is destroyed (1b09:1872): a plant left unwatered loses its seed
     and then dies (md_use.md §3am);
   - 251 covered seed (0x128e0): the pod's growth (md_use.md §3ab);
   - 418 barge controller: queued for the barges (md_vehicles.md §4);
   - 464 (2f80:25): the steam jets by the boiler's pipes (md_power.md §2g).
   When a plant changed (DS:0x1431) the view is worked out again (0x12360).
3. **The members** (below).
4. The per-minute block (§11), once for each minute.

The berry cap (actors 0-15: each count at most 10, 0x12bed) and the burning lights (md_use.md §3f, with no test of
the minutes: with 0, a light whose fuel is 0 goes out) are part of the member loop. Built 2026-12-11: the engine's
clock routine is the call with 1 minute; the calls with 0 and the hatch's are its own (test hooks `MD time quake`,
`MD time zero`, `MD wormsbane wilts`, `MD pod grows`, `MD steam jet`).

### 10a. Who is checked (per member)
For each party member not dead, in turn, unless the dream world is on (DS:0x16aa bit 0x10) or it is actor 0:
1. **Air** (only with minutes passing, the member awake and inside the 40 x 40 window): when the thin air is on
   (actor 16's talk flag 0x20), the member is not actor 6, and carries no blob of oxium (131, anywhere in its pack
   but not readied, 1b09:bee): not already gasping, it gasps: status bit 0x40 (DS:0x3266), `<name> gasps for
   air!`. Otherwise a gasping member breathes again: `<name> breathes easier!`. Gasping costs 3 of strength,
   dexterity and intelligence (md_combat.md §3a, §5d) and dries the mouth (md_use.md §3o).
2. **What it wears**: its warmth is the sum of the readied things' (100b:15c): 1 cap, kerchief, silk scarf,
   man's and woman's shoes, the six gloves but 36 and 37 and 39; 2 cowboy hat, derby, muffler, riding boots,
   cloth jacket, cotton pants, cotton dress, denim jeans, work gloves; 3 pith and military helmet, thigh boots,
   wool sweater, cape, sheepskin jacket, wool pants, wool dress, chaps and jeans, wool mittens, welding gloves;
   4 hip boots, duster, wool overcoat; 5 arctic parka; 12 the electric belt (90). A burning light in hand burns
   (md_use.md §3f).
3. **Cold** (not while resting, only on the surface): from 22:00 to 3:59 the cold is 2 with warmth under 10, else
   1; from 4:00 to 6:59 and 18:00 to 21:59 it is 1 with warmth under 10, else 0; else 0; actor 6 feels none.
   Cold: not already freezing, `<name> is freezing!` and status bit 0x01; then each minute passing: half the time
   `<name> is freezing!` and a wound of 1-2 (harm 1), and with cold 2 a second wound of 1-2; the other half, with
   cold 2 only, `<name> is freezing!` and one wound of 1-2. No cold: a freezing member `<name> feels warmer!`.

## 11. Each minute (the per-minute block 0x13085; every actor with an object, actor 0 aside)
- Poison (status 0x08) lifts 1 time in 26; then a poisoned actor but 6 takes a wound of 1 (harm 0) 1 time in 8.
- The charm (status 0x04 of DS:0x3266) ends 1 time in 26 (built, md_combat.md).
- Actors 0-7: the berries wear off (md_combat.md §5d, built); then, for what the actor carries (not readied):
  each empty bucket 160 holding ice (frame 2), 1 time in 10: `Some ice has melted.` and it holds water (frame 1);
  each chunk of ice (256), 1 time in 10: `Some ice has melted.` and it is gone; then, not already poisoned and
  not actor 6, a block or chip of radium (448, 449) not inside a lead box (139) anywhere above it: a new line,
  `<Name> is poisoned!`, and it is poisoned.
- DS:0x3266 bit 0x80 (wild) is cleared out of combat (built 2026-12-11, md_ai.md §1).
- Not built (read only): the helper turning chaotic (DS:-0x13b6, worktype 0x1b) out of combat; paralysis (status 0x02) lifting (actor 6 at once, else 1 in 4 when 1-30 is not above
  the effective strength; U6's roll stands); sleep lifting (1 in 21, not for worktype 0x91, a member not while
  resting, only on screen: U6's roll with MD's odds).

The hour (0x13684): the clock rolls on, the rest counter counts down; then, not resting, not in the dream world,
with the thin air on: each member but actor 6 and the asleep uses a blob of oxium (one off its count; the last
one gone). With none left, not already gasping, it gasps (`<name> gasps for air!`); with some, a gasping one
breathes easier. The lamp posts and the level of light follow (md_use.md §3h, md_power.md).

## 12. Test hook
`make check-md-use`: `MD rest combat`, `MD rest foes`, `MD rest too near`, `MD rest poisoned`,
`MD rest berries`, `MD rest tent pitched`, `MD rest sunrise`, `MD rest until sunrise`, `MD rest heals`,
`MD rest dream`, `MD rest dream keys`, `MD rest night`, `MD rest wake`, `MD rest hours`, `MD rest hours none`,
`MD rest feels better`, `MD rest poison hurts`, `MD tent in the way`, `MD tent not flat`, `MD air gasps`,
`MD air oxium hourly`, `MD air spares actor 6 alone`, `MD cold freezing`, `MD cold warm clothes`, `MD ice melts`, `MD radium poisons`,
`MD radium in lead`. Not yet seen on screen: the dream's page and the tent going up (the bot phase).

## 13. The engine
- The night's step takes 1/8 s as U6's and SE's; the gather's rounds are drawn as SE's level gather.
- The dream shows in the talk's place for now (MD's own talk window waits for item 13g, as its colours do).
- The minutes passing are 1 a world turn; the rest's step passes 20 (`g_turn_minutes`). Waiting until dawn
  (md_use.md §3ak) moves the clock without the per-minute block, so its hours of oxium are one.

## Status
Built: §1-§11 but §11's "not built" line; the morning tune (md_music.md §3e). Open: the dream's window and colours
(13g); the per-minute block during a long wait (§13).
