# Rules: Martian Dreams' dream world

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin, md_ovl.bin), read in the RE workspace outside
>                  this repo (its dos/md_dream_notes.md and dos/md_events_spec.md): overlay 83 (stub 0x2f5f, linear
>                  0x50d90: the entering 0x50d90, the second dream 0x5105e, waking 0x51207, the special teleporter
>                  0x51418, the rescue 0x51851), overlay 84 (stub 0x2f63, 0x51a60: the kept-object maker, the belt,
>                  the Wild West's end, Raxachk's end, the cave worm), overlay 85 (stub 0x2f68, 0x52840: the twelve
>                  area routines); in the main image the step 0x17ee6, the death routine 0x9300 (0x983c), the leader's
>                  death 0x20093 (its dream part 0x200aa-0x2027c), the worktype 0x16 routine 0xc710, the key reader
>                  0x2442d, the mouse reader 0x23e5c, the panel views 0x2195d and 0x23a22/0x23aaa/0x23b2c, the
>                  objlist reader's globals; the talk events (converse.md §EVENT)
> - References   : none (DOS GAME.EXE only); md_levels.md, md_use.md, md_ai.md, md_combat.md, md_screen.md,
>                  md_scenes.md for the routines named
> - Tools        : objdump -m i8086; scratch switch-table and string readers
> - Validated by  : `make check-md-use` (`MD dream ...`, 11 tests); a panel dump; NOT YET compared with DOS on screen
> - Confidence   : probable (read from the code)
> - Last updated : 2026-12-14 (§11 events 108-110: their removal re-arms the eggs, 110's move hatches the maw; §2 the Avatar's data copied to the dream self)

Implemented by: render/gamedemo.c (`md_dream_*`, `md_in_dream`). Per game: MD only.

## 1. The state (all in the save's globals block, formats/objlist.md §4b)
| objlist | DOS | Meaning |
|---|---|---|
| 0x1d29 (word) | DS:0x16aa | bit 0x10: **dreaming** |
| 0x1d2d (word) | DS:0x16ae | the **turn**: walking directions turned by eighths (§4c) |
| 0x1d53 (word) | DS:0x16d4 | the **area**: which part of the dream the dreamer is in (§5); 0 = the dream's first room |
| 0x1d03, 0x1d04 | DS:0x1684/0x1685 | the **respawn** place (x, y; 0 = none) where a dream death wakes the dreamer (§7) |
| 0x1d22 | DS:0x16a3 | the **foe count**: foes left in an area's fight (§7) |
| 0x1d25 | DS:0x16a6 | the worktype of party slot 1's actor, kept at waking (§8) |
| 0x1d4f-0x1d52 | DS:0x16d0-0x16d3 | the **wake date**: day, month, year (word) |
| 0x1d05 | DS:0x1686 | the dizziness counter (md_use.md §3af); entering clears it |

**The dream self is actor 0.** While dreaming DOS puts actor 0 in the party list's slot after the last member
(the slot at the count, the count itself unchanged), copies slot 0's name to that slot and makes that slot the
acting member (DS:0x167a). The other members stay where they stood and take no part. Waking takes actor 0 out.

**What a talk sees while dreaming** (the talk driver, overlay 92; converse.md §6c): the actor-argument mapper
(0x58e5a) turns 0xeb into the speaker and, while dreaming, **actor 1 into actor 0**; OBJINPARTY's search (overlay 91
entry 3, 0x58230) while dreaming looks only in actor 0's things (answering 0 or none) and never reads the list. The
other party ops (INPARTY, NPC(index), the party counts 0x17/0x18, JOIN, LEAVE) read the list, but no script of an
actor on the dream's levels (2 and 3) uses them: their scripts ask about the party only through OBJINPARTY (actors 84,
85 and 93; 85 also counts rubles with OBJCOUNT(1, 132), which the mapper sends to actor 0). So no talk in a dream
can tell the members are still listed.

**Ours:** the engine keeps the dream self as actor 1 (actor 0 holds the Avatar, md_dream_swap01) and the party as
that one actor, the members aside. A talk's actor 1, its OBJINPARTY and its OBJCOUNT(1, ...) reach the dream self,
as DOS's do; the save is written in DOS's layout (members listed, actor 0 after them). Checked 2026-12-11 against the
census above (every actor on levels 2 and 3).
The members set aside stand still, as DOS's: no worktype and no hourly schedule moves them (found by the bot
2026-12-13: Dibbs, with his schedule, had walked home to (585,634) by the waking).

## 2. Going to sleep in a dream machine
The dream machine (the panel's case 4, md_use.md §3ak; the dream levers 2 and 3, md_use.md rule 21) seats a member:

1. **The wake date** := today; when the hour is 8 or later, tomorrow (day past 28 → day 1 of the next month; month
   past 12 → month 1 of the next year).
2. **Not the Avatar:** the member falls asleep (flag 0x04), the party mode is restored, `<name> dreams until dawn
   while the party waits.`; time passes to the next full hour, then in 20-minute steps (each with the view, the
   doors and the turn's sweep) until the date is the wake date and the hour is 8 or later; the member wakes (flag
   0x04 cleared) and the morning tune plays (md_music.md §3e). No dream world.
3. **The Avatar — the first dream** (the machine's quality 0-1 and 2-up give the place):
   1. the scene MIDGAME4 (md_scenes.md routine 4); in solo mode, the party mode first;
   2. actor 0 is made the Avatar's dream self. First the Avatar's data is copied to it (7d1:11bb with 1, 0, at
      0x50dfa and 0x5107d): the object flags (DS:0x3266), the picture word, the word at objlist 0x600, the status,
      strength, dexterity, intelligence, experience, hit points, **level**, worktype, combat mode and the bytes at
      objlist 0x10f1, 0x14f1 and 0x16f1; its movement count (DS:0x44c4) := 0. Then: picture `yourself` (343; 344 for
      a female Avatar), frame 1; hit points the Avatar's maximum; the object flags kept only 0x18; good, in the
      party, the low five status bits cleared; movement points := its dexterity; its berry counts (DS:0x16b0,
      md_use.md §3af) cleared; worktype 2. So the dream self has the Avatar's level, and its far reach (md_combat.md
      §5a) is the Avatar's: Lowell's dream needs it (the winged shoes lie 3 from the arrival). Built 2026-12-14
      (before, the dream self kept the new game's actor 0: level 1, strength 5; found by the bot);
   3. the dizziness counter := 0;
   4. actor 0 to **(100, 59, 2)** when the quality is 0 or 1, else **(147, 52, 2)**; the view centred there;
   5. actor 0 joins as above (§1); the panel shows its inventory (§3);
   6. **everything actor 0 carries is deleted**;
   7. the dream panel (§3); dreaming on; the area 0; the respawn (0, 0); the place's song (md_music.md).
4. **The second dream** (the panel with quality 3 when actor 70 has talk flag 0x01, or dream lever 3): the same with
   the scene MIDGAMEB first, actor 0 at **(53, 38, 3)**, the dizziness counter left, no song, the area **0xe1**
   and the respawn **(53, 38)**.

## 3. The screen while dreaming
- **The panel's colour is 7** (DS:0x81c), not 220, for the top box, the scroll and the text cells' background; the
  text already in the scroll is recoloured. Its tiles change too: 0x110 → 0x126, 0x111 → 0x127, 0x112 → 0x128,
  0x124 → 0x12d, 0x125 → 0x12e (every view that draws them tests the colour). Waking restores 220 and the tiles.
- The top box is empty (no MDSCREEN item 1, md_screen.md §4) unless a view is drawn in it.
- **The only view is actor 0's inventory** (md_screen.md §4), drawn without the buttons row and the combat mode box;
  in their place: the first berry kind's icon tile 0x120 at (184,96) and the second/third at (200,96) (as the party
  list draws them, over 0x126), `HP:` at text row 11, column 0, and the hit points after it in their colour.
- Keys that would show another view do nothing: `*` (the party), `/` and F10 (back to the list), `+` and `-` (the
  next or previous member), `` ` `` and `~` (the status button), F1-F8 (a member); a click on the panel's buttons
  or a portrait shows actor 0's inventory. (GAME.EXE 0x2442d, 0x23a22, 0x23aaa, 0x23b2c.)
- The leader's death text, the HP of the party list and the like name actor 0 (`yourself`'s name is the Avatar's).
- After a load in a dream the panel comes back as above (the load routine 0x22f82).
- **The light is level 6** (a radius of 6 about the leader, lighting.md §2): both ways into a dream (overlay 83
  0x50f93 and 0x511f2, beside the dreaming bit) set the level of light (DS:0x167b) to 6, and the time routine's light
  step leaves it alone while the dreaming bit is set (0x13903; md_use.md §3h), so no clock, level or readied light
  changes it until you wake. Built 2026-12-14 (before, the dreams were dark: level 2 counted as underground).

## 4. Walking in a dream
### 4a. What the step finds (md_levels.md's list; the step 0x17ee6)
- **A dream teleporter (461)**: status & 0xe5 = 0: the plain kind: all temporaries removed and the move for scenes
  (md_levels.md §5) to (its quality, its quantity) on this level, in the mode of its frame; when an obelisk (292)
  stands north of the party it flashes first: drawn as a red outline (mode 2, md_screen.md §2a) on the view, shown,
  and held 0.1 s (238,300 counts); built 2026-12-11. Otherwise the special kind (§5).
- **462**: quality not 0: actor 0's whole object word becomes 319 for a female Avatar, 318 for a male one (frame 0);
  quality 0: actor 0's original word back (the far table of originals, entry 0).
- **465**: its quality's low three bits, when not the turn already: the turn := that, sound 50, `You feel dizzy...`.
- **Terrain 0x6f (the belt)** (overlay 0x51aa3): each step onto it adds 1 to a count (DS:0x1e4a, at most 4); the
  belt tile's animation entry (ANIMDATA's for tile 0x6f, found once: DS:0x1e48) gets the shift 4 - count and the mask
  3 << that, so its four frames change every 8, 4, 2, then 1 ticks; from the second step on: `...faster!`. The count
  is not saved and is 0 at the start; only the cliff (0x40, 0x52cc6) sets it to 0 again, then steps once. The move
  into 0x25 (0x52bbe) stops the belt's animation (its mask 0) and keeps the count. Built 2026-12-11. The dream
  self walks the belt only straight south (the step test's belt rule, movement_turns.md §4 "The belt"; built
  2026-12-13).

### 4b. Eggs and the rest
Eggs do not announce creatures (md_eggs.md); R)est is refused (md_rest.md); the hour's checks skip actor 0
(md_rest.md §10); a seed grows 1-2 a sweep (md_use.md §3ab).

### 4c. The turn
A direction key's direction (0-7, N first, clockwise) becomes (direction + turn) & 7. DOS turns it in the key
routine itself (0x245b1, before it looks at whether the crosshair is up, DS:0x1baa), so a verb's direction and the
crosshair's steps are turned as walking is (UHS: "directions are mixed for getting stuff, as well as moving!").
Built for walking 2026-12-11, for the verbs and the crosshair 2026-12-14. A click in the map window is
turned about the window's centre (88, 88): with c = (1, 1, 0, -1, -1, -1, 0, 1)[turn], s = (0, 1, 1, 1, 0, -1, -1,
-1)[turn], d = the click - (88, 88): the point (88 + c dx - s dy, 88 + s dx + c dy). The dream lever 1 sets 4 and
back to 0 (md_use.md rule 21); a 465 sets any value.

## 5. The special teleporters (461 with status & 0xe5 = st not 0; overlay 83's 0x51418)
x = its quality, y = its quantity, the mode its frame.
1. **Leaving** (the area not 0 and st not 0xa5 or 0xe5), by the area: 5 → §6 *Perseus* leaving; 0x20 → actor 0's
   things deleted; 0x40 → actor 0's picture := the Avatar's kind, frame 9; 0x44 → §6 *the china shop* leaving;
   0xa0 → §6 *after the Wild West* leaving.
2. **Before the move**, by st:
   - 0: the move. 1: the area := 0; no move; stop.
   - 4: §6 *the barge* (x, y); the move.
   - 0x24: **you wake** (§8); stop.
   - 0x40: §6 *the cliff*; the move.
   - 0x85: §6 *the rooms* (first = the area was not 0x85, x, y); the move.
   - 0xa1: §6 *Wells*; the move.
   - 0xa4: actor 87's talk flags keep only 0x01; actor 86 put at (25, 111, 2) (the pod's tile: 1b09:1f52 takes the actor, x, y, level), frame 1, worktype 0, out of the
     world, alignment 0; the move.
   - 0xc0: actor 0's hit points := the Avatar's maximum, the panel redrawn, actor 0's things deleted; the move.
   - 0xc1: actor 107's talk flag 0x04; the obelisk north of the teleporter and the teleporter deleted; on a roll of
     1-100 at most 50, actors 109 and 103 swap places; the move.
   - 0xc4: actor 0's things deleted; the move.
   - 0xc5: actor 106's talk flag 0x04, the obelisk and the teleporter deleted; the move.
   - 0xe0: actor 108's talk flag 0x04, the obelisk and the teleporter deleted; the move.
   - other st: the move.
3. **The move**: unless st is 0xa5: every temporary removed (md_levels.md's clearing with -1) and the foe count 0.
   Actor 0's berry counts cleared (both nibbles of the first byte, the low nibble of the second). The party (actor
   0) moved to (x, y) on this level in the mode (md_levels.md §5).
4. **After the move**, by st: 5 → §6 *Perseus*; 0x20 → §6 *the Wild West* (x, y); 0x25 → §6 *the belt* (x, y);
   0x44 → §6 *the china shop*; 0x60 → §6 *Lenin*; 0xa5 → stop (the area kept); 0xc0 → actor 0's hit points := the
   Avatar's maximum, the respawn := (x, y), actor 0's things deleted; 0xc4 → the respawn := (x, y); 0xc5 → actor
   104's talk flags := 0; 0xe5 → when actor 102 lacks talk flag 0x08 the foe count := 6; stop (the area kept).
5. The doors near the party are updated; the area := st.

"Put … out of the world" below: the actor's off-map bit (0x80 of the far table DS:0x3262) set and its worktype 0
(DOS's way of keeping a person in place, still drawn: md_ai.md). "Kept": a made object's temporary bit (0x20)
cleared. "Made" objects are temporary unless kept. A failure to make prints `Aargh!` and goes on.

## 6. The areas (overlay 85)
- **The Wild West (after the move into 0x20; (x, y) the destination):** unless actor 91 is a cowboy (347) on level 2:
  actor 91 raised (alive, hit points full, flag 0x08 cleared, its original picture) at (13, 29, 2). Talk flags: 93
  keep 0xa7, 92 keep 0xe6, 91, 90, 89 := 0. Actors 89-93 alignment 0; worktypes: 91 0x8f, 89, 90, 92, 93 0. The
  hitching post (79) at (9, 31) frame 0. Map things in x 8-31, y 16-55 that are a bloody saber 16, saber 56,
  dreamstuff 331, blood 334 or body 341: deleted. Actor 0 gets a kept dreamstuff holding a kept saber. The panel
  redrawn. The foe count n = the party count - 1, or 4 when that is below 1; n proto martians (364) made at the destination + the k-th even direction (k = n-1 down to 0: N, E, S, W); combat on.
- **After the Wild West (leaving 0xa0):** the dream panel again (§3); every thing actor 0 holds directly but dollars
  (24) deleted; the party list redrawn; the place's song.
- **The belt (after the move into 0x25):** the belt count's animation found and stopped; a `your mother` (391) made
  at (x, y - 1), worktype 0x15 (md_ai.md §9d: it steps south).
- **The cliff (before leaving through a 0x40 teleporter):** the belt's animation stopped; `You fall off the
  cliff!`; actor 0's picture := 295 (female) or 294, frame 0; the view and doors; in (x-1, y-8)..(x+1, y-4) around
  the party the first 391 dies and is deleted; the belt count 0, then the belt step once (§4a).
- **The china shop (after the move into 0x44):** actor 84's talk flags lose 0x41; actor 84 put at (55, 61, 2), frame
  9, out of the world. Map things in x 33-61, y 51-67 that are a red throw rug 161, red cape 162, glass pitcher
  217, broken crystal 218 or minotaur 398: deleted. Kept: a rug 161 at (36, 54); glass pitchers 217 (frame 0-2,
  quantity 3) at (55, y) for y 57-65 but 62, at (57, y) for y 59-65 but 64, at (59, y) for y 57-65, and at (56, 57),
  (56, 65), (58, 57), (58, 65). A minotaur 398 at (59, 65), worktype 0x16 (§9), kept.
  **Leaving 0x44:** unless actor 84 has talk flag 0x80: flag 0x08 set → also 0x10, else 0x08 (failed visits). The
  first minotaur in (33, 51)..(61, 67) deleted.
- **Wells (before the move through 0xa1):** actor 82's talk flags := 0; put at (95, 16, 2), frame 9, out of the world.
  In (88, 8)..(127, 46): a carpet bag (89) keeps one elephant gun (46) (none: one given, kept), anything else in it
  deleted; an open barrel (104) to frame 1 keeps its elephant gun rounds (60) (none: 16 given, kept), anything else
  deleted; a bottle of green (119) deleted unless at (126, 33); berries (73) unless at (117, 33); a dreamstuff whose
  first content is 42, 57 or 129 deleted with it; a loose revolver 42, elephant gun 46, pistol rounds 57, rounds 60
  or weed sprayer 129 deleted. None found: a kept carpet bag at (88, 32) with a gun; a kept barrel (frame 0) at
  (88, 32) with 16 rounds; a kept bottle of green at (126, 33); kept berries at (117, 33); kept dreamstuff at (115,
  33) holding a weed sprayer, at (117, 41) a revolver, at (118, 42) 24 pistol rounds (each only when missing).
- **Perseus (after the move into 5):** actor 80's talk flags lose 0x21; put at (165, 164, 2), frame 9, out of the
  world. The 146 at (201, 155) deleted (the hidden path's piece off the arrival island; readying the winged shoes on
  level 2 makes it again, md_combat.md §1). In x 118-206, y 152-204: winged shoes 15, Cupid's bow 40, hand mirror 147,
  map 150, note 151, blood 334, ichor 335, 336 deleted. Kept on level 2: the mirror at (193, 156), the bow at (193,
  155), the shoes at (199, 154), a map 150 quality 1 and a note 151 quality 8 at (193, 161). Actor 0's first berry
  count := 2. Creatures (worktype 8, kept): 403 at (176, 162); 379 frame 15 at (160, 163).
  **Leaving 5:** every actor 2-255 on this level in x 118-206, y 152-204 that is a 379 or 403 deleted.
- **The barge (before the move through 4; (x, y) the destination):** the box (x-3, y-8)..(x+92, y+55). Its sandbar
  markers (120) take status 0x02; dreamstuff deleted with what it holds; things of kinds 1, 3, 7, 44, 75, 88, 101,
  122, 184, 256, 278, 301, 385, 417, 418 deleted. A kept barge: 417 frames 0, 1, 2 at (x..x+2, y-2), 3 and 5 at (x,
  y-1) and (x+2, y-1), 6, 7, 8 at (x..x+2, y), the controller 418 frame 4 at (x+1, y-1) (the quantity words: frame
  0 0x102, frame 6 0x101, the controller 0x109, the rest 0x100). Actor 87's talk flags := 0; put at (x, y-2), frame
  9, out of the world. Each marker in the box by its quality q: the kind t = (-, 122, 75, 3, 7, 184, 44, 101, 45, 22,
  129, -, 89, 111, 117, 32)[q]; t 122: kept pages (122, quantity 1) on its tile; other t: kept dreamstuff there
  holding a t (quantity 4 for berries 75, else 0).
- **Lenin (after the move into 0x60):** actor 85's talk flags := 0; put at (78, 77, 2), frame 1, out of the world.
  In x 73-87, y 74-81: candlesticks 111, lit candles 112, rubles 132, azurite 425, heart stones 426 deleted. Kept on
  level 2: lit candles (quality 255) at (73, 74), (81, 74), (73, 81), (81, 81); an azurite stone and 9 rubles at
  (77, 80); rubles: d + k + 2 at (73 + d, 74 + k) for d 0, 2, 6, 8 and k 2, 4, 6; 10 at (73 + d, 74 + k) for d 1,
  3, 5, 7 and k 5, 7; 11 at (74, 75), (74, 77), (80, 75), (80, 77).
- **The rooms (before the move through 0x85; first = the area was not 0x85):**
  first: actor 0's things deleted; actor 81's talk flags := 0; out of the world on level 2: 81 at (57, 101), 10 at
  (61, 102), 11 at (52, 102), 12 at (60, 94), 13 at (52, 94), 14 at (60, 86), 15 at (52, 86), frame 9; dreamstuff
  and potash (235) in x 48-63, y 80-103 deleted with their contents; a kept dreamstuff at (52, 80, 2) holding a kept
  potash, frame 4.
  Room to room: the rooms are 8 x 8 (x and y & 0xf8). In the destination's room the first dreamstuff or potash is
  deleted; the first in the party's room moves to the destination room's (x + 5, y) when the destination had x over
  58 and y at least 96, else (x + 1, y) when the room is (56, 96), else (x + 4, y).

## 7. Dying in a dream
- **The foe count** (the death routine, md_combat.md §3j): dreaming, the area not 0 and the count not 0, a death
  (but of a 362 or 384) counts it down. At 0, by the area: 0x20 → **the Wild West's end**; 0xa1 → actor 82's talk
  flag 0x02; 0xc0 → **Raxachk's end** (the last one killed: 385 → the 466 at (109, 22) deleted, a kept dream
  teleporter frame 1 at (112, 23) to (115, 23) unless one is there, actor 102's talk flags |= 0x0a; 363 → the 466
  at (115, 236) deleted, flags |= 0x12; either: Raxachk's talk (actor 102) opens).
- **The Wild West's end:** `Overcome by fatigue, you pass out.`; combat off; a fade. The objects in x 33-39, y 25-31
  move to (x - 19, y + 24) and change: each figure 337 becomes a kept body (341) of the next party member (slot k,
  frame = its original kind - 342; with one member, actor k) given step + 0-3 dollars (step = 52 / (count - 1), 13
  with one member; in stacks of 240); 336 → blood 334, kept; a saber 56 → a bloody saber 16; blood moves; dreamstuff
  and teleporters stay; another temporary thing: `Moving <name> to new room.` and moves. Actor 0's sabers become
  bloody sabers, its other things are deleted. Actor 0 gets copies of the Avatar's things (the readied ones readied,
  a weapon-hand thing skipped when actor 0 already holds a saber readied). Actor 0 to (16, 51, 2), its picture the
  Avatar's kind, frame 11; a fade; the normal panel (§3 undone for the panel only); `You wake up!`; the morning
  tune; the area := 0xa0; `All your friends have been killed!`.
- **The dream self dies** (the leader's death 0x20093, dreaming): actor 0 alive again, the foe count 0.
  - A respawn place set: hit points := the Avatar's maximum, flag 0x08 cleared; actor 0 to the respawn (this
    level), the view there; combat off; `You feel your dream consciousness returning.` In the area 0xc0 with actor
    102's talk flags & 0x3c = 0x18: every living giant maw (373) at (135, 23) whose worktype is 0x12 dies and goes;
    a kept bridge (224) frame 3 at (127, 24) unless one is there; actor 102's flag 0x80; Raxachk's talk opens.
  - No respawn: (in combat, a picture over the map) combat off; `You shake yourself awake from the nightmare.`; **you
    wake** (§8).

## 8. Waking and the rescue
**You wake** (2f5f:2a; the teleporter st 0x24, events 52/54/56, the nightmare, the bull, the pod opened in
Carver's dream (md_use.md §3ab), and talking to yourself off level 3 (converse.md "Talking in MD" 3: the way out of
a dream at will, the cluebook's "you simply had to talk to yourself"; built 2026-12-14, found by the bot in the dream
city, which has no teleporter out)):
1. the leaving step of §5 for the area, the temporaries removed and the foe count 0;
2. the acting member := slot 0; actor 0 leaves the party, its things deleted; the turn 0; the foe count 0;
3. **the clock := 08:00 on the wake date**;
4. every member's berry counts cleared; a poisoned member (flag 0x08) loses hit points: above 30 by 24-30, 11-30 to
   1-10, else to 1;
5. the party's place := the Avatar's; actor 0 parked at (that x, that y, 6); the view there;
6. the panel back to colour 220 and its tiles (§3); dreaming off; the inventory view member 0;
7. the Avatar's worktype := 2 (slot 1's kept at 0x1d25); in combat, combat off; `You wake up.`; the morning tune.

**The rescue** (2f5f:25, actor n; events 52, 54, 56, the bull, the pod for 86): n 92 → 92 parked at (92, 92, 6) out of the world and
n := 83. Actor n goes to the place of its first schedule entry; the dream teleporter (461) there and the obelisk
(292) north of it are deleted (`Aargh!` for a missing one); n's talk flag 0x80. When 86, 84, 82 and 85 all have it,
actor 96's flag 0x10; when 80-87 all have it, actor 32's (Tekapesh) flag 0x10.

## 9. The bull (worktype 0x16; GAME.EXE 0xc710)
In the area 0x60 it is deleted. The target: actor 0 when it carries a red cape (162); else the first red cape on the
map in the 40 x 40 box from the view's corner; neither: it acts as the dust devil (md_ai.md §9b) and stops.
- Within 1 of a carried cape: it attacks actor 0 (the strike, md_ai.md §2) and pays 10.
- Within 1 of a cape on the map: the cape flashes; when actor 84 lacks talk flag 0x40 and the bull stands at x 55 or
  more and y 55 or less: actor 84 is rescued (§8), its talk flag 0x02, its talk opens, and you wake.
- Else: the screen shakes (0.25 s), it walks one step toward the target, then everything on its new tile but itself
  takes a wound of 1-10 plus 1-10 (md_combat.md §3g); it pays 5.
(Actor 84's flag 0x40 is set when a glass pitcher breaks in the area 0x44 and none is left in (55, 55)..(71, 71):
md_combat.md.)

## 10. The cave worm (worktype 0x18; overlay 84 0x5229c)
It seeks the first pod plant (251) in the 21 x 21 box about it (within 10): beside it (within 1 each way): sound 36,
`The cave worm eats the pod plant!`, sound 5, the plant deleted, it pays 10. Else it walks toward the plant, or the
party's tile when none is within 10. **A tile's score** (0x52186): 200 - 15 d, +50 when d is 1 or less (d the
distance to the target); then the step test (0x10a4f) with damaging ground refused (DS:0x1435 = 1): it passes,
nothing more; it passes only with damaging ground allowed: -50; it fails: the map tile's flags & 6 make the score
-1000 outright, & 8 take 100, else 50. Then the things in the 3 x 3 about the tile: a wormsbane plant (157) in a
frame above 0 makes the score -1000 outright, one in frame 0 takes 5, a wormsbane seed (158) takes 1, each.
**The choice:** staying is scored the same way and is the mark; each of the eight directions in turn (north first,
clockwise) that scores more takes it, one that scores the same takes it on a coin. When the best is below 0, a
random direction instead; none chosen: it stays. The step (170d:2231); it pays 5. So a blooming wormsbane keeps
every worm off the tiles beside it: one that can only come nearer through them waits. Built 2026-12-14 (before, a
worm with no better step than staying walked at random, and staying was scored without the penalties, so a bloom
did not hold it off). Self-tests `MD dream worm eats the pod`, `MD dream worm kept off by a bloom`.
A worm struck down to critical runs (worktype 7, FLEE: md_combat.md §3e): it walks away from the party and, more
than 7 tiles from the leader, stands still without healing; within 7 it heals 1 in 4 turns and, back at a quarter
of its hit points, takes up 0x18 again. The worms never strike. So the dream self can hold them off bare-handed
from beside the seedling, as players did (built 2026-12-14; before, a critical worm kept coming).

## 11. The talk events and the deferred actions
converse.md §EVENT lists who calls them. "Deferred" runs once the talk has closed (converse.md §6e).
- **52, 54:** the rescue (§8) of 92 / 82; deferred: you wake.
- **53 (Wells):** the place's song again; the foe count 0; six creatures 145 made on the party's tile, each tried
  in up to 8 places within 3 that it may stand on (not the party's own tile: the leader stands there; until
  2026-12-14 u6e could put one under the dream self, found by the bot); placed: worktype 8 and the foe count + 1;
  not placed: deleted.
  None placed: `Aargh!`.
- **55 (Carver):** actor 86 out of the world at (86, 86, 6); every temporary removed; into actor 0's pack 4
  wormsbane seeds (158), a ritual pod knife (242) and an empty bucket (160, frame 1) (one that cannot be given:
  `Aargh!`, stop); at (25, 111) a hole (257) and a covered seed (251, quality 15), both temporary, a live seed
  (252) inside the hole; three groups of four cave worms (366, frame 1, worktype 0x18) made at (10, 111),
  (25, 96) and (40, 111), each scattered more than 5 tiles from the party (one not placed is deleted); the song
  again.
- **56 (Lenin):** his flags: 0x08 and 0x10 set, 0x04 cleared; over the map in x 73-87, y 48-81: each ruble pile
  (132) clears 0x10, a pile whose quantity differs from the first clears 0x08; an azurite (425) or heart stone
  (426) sets 0x04; over what actor 0 holds directly: a ruble pile clears 0x08 and 0x10 and sets 0x20, a stone sets
  0x04. Last, 0x08 is cleared unless there are 0 or 25 piles, all of quantity 10. Deferred: when his flags & 0x0c
  = 0x08, Lenin is rescued and you wake.
- **57 (the auctioneer):** the first body (341) of quality 91 in x 8-22, y 24-57 (none: `Aargh!`): actor 91 goes to
  its place (the body's, or that of what holds it), is alive, not poisoned, alignment 0, his maximum hit points,
  his original picture, his talk flag 0x10 cleared. What the body holds goes to him first, each thing in turn
  (0x1ce85, 1b09:1df5): readied when its status has bit 0x40 (set when it went into the body at his death,
  md_combat.md §3j; cleared now), else into his pack with whatever it holds; the first give that fails (a hand
  or slot taken, no room) prints `Oh no!` and the rest stays in the body. Then the body goes, with whatever is
  left in it. (Built 2026-12-11; test `MD horse trader gear`.)
- **101, 102, 104 (the Shadowlords):** the song again; deferred: an obelisk (292, frame 3, temporary) and a dream
  teleporter (461, frame 1, temporary) south of it; actor 0 standing on the obelisk's tile moves to (52, 34) /
  (19, 35) / (107, 43):

  | event | obelisk | quality | teleporter to | its status | then |
  |---|---|---|---|---|---|
  | 101 | (52, 32) | 14 | (52, 11) | 0xc1 | — |
  | 102 | (18, 34) | 15 | (27, 26) | 0xc5 | Tarpch's (104) talk flags keep only 0x01; the bodies (341) at (20, 11), (22, 11), (24, 11) become figures (393) frames 0, 1, 2 |
  | 104 | (106, 42) | 16 | (83, 40) | 0xe0 | actor 105's talk flag 0x01 |

  (Either not made: `Aargh!`; DOS keeps the action for the next talk, a slip: the engine drops it.)
- **103 (Tarpch strikes):** by his flags: 0x04 clear → set it, the figure at (20, 11), the victim actor 4; 0x08 →
  (22, 11), actor 3; 0x10 → (24, 11), actor 5; all set → the party's place, the victim the Avatar. Sound 2;
  `Tarpch heavily wounded.` (`critical!` once 0x08 is set); sound 10; a missile from Tarpch to the place; sound 1;
  `<victim> killed!`. A figure: the figure (393) there becomes the victim's body (341, frame its kind - 342).
  The Avatar: actor 0 and Tarpch take their original pictures again and the party goes to the respawn place.
- **105 (Shartek):** sound 50; the door (219) at (59, 12) frame 3 when actor 103 stands at x 44, else the one at
  (43, 15) frame 7 (missing: `Aargh!`, stop); actor 103 becomes a Martian (369), its frame kept; deferred: the
  doors near the party updated.
- **106:** the party to the respawn place. **107:** sound 4; every temporary removed; the party to (106, 44);
  actor 0's things deleted; the respawn (106, 44); the area 0xe4.
- **108, 109 (Raxachk):** combat on; the foe count 6; every temporary removed; the party to (110, 23) / (122, 13)
  with DS:0x13f0 set for the move (the eggs in the window hatch at any distance, md_eggs.md §2); a kept bridge (224)
  at (117, 23) frame 3 / (122, 18) frame 7 unless one is there. (The removal re-arms every egg, md_eggs.md §2, so
  108's beans hatch around (110, 23) though their egg hatched when the party reached the hall. 109's ammonoids hatch
  only below his north room: its ground (122, 12) leads down to (118, 242), md_levels.md §2 step 6.)
  **110** (0x58b71): combat on, DS:0x13f0 set, temporaries removed, the party to (130, 24), DS:0x13f0 cleared: the
  giant maw's egg (135, 23), 5 tiles off, hatches the maw (worktype 0x12) on its tile, the fight §7 ends.
- **111:** actor 0's hit points := the Avatar's maximum. **254:** the dizziness counter + 1.

## 12. Test hooks
`make check-md-use`: `MD dream enter` (MIDGAME4 then actor 0 at (100, 59, 2) alone, dreaming, the panel colour 7,
the Avatar kept at its place, actor 0 carrying nothing), `MD dream turn` (a key turned by 4, 2 and 1 eighths, a
click by 2), `MD dream teleporter area` (a special teleporter 0xc4 moves the party, sets the area and the respawn),
`MD dream death respawn` (the dream self dies with a respawn: healed there), `MD dream save` (a save and load in a
dream: the area, the respawn, the Avatar's place and things, actor 0's pack), `MD dream death wakes` (no respawn:
the nightmare, 08:00 on the wake date, the party back at the Avatar's place, actor 0 parked on level 6),
`MD dream wake` (the second place (147, 52); a teleporter 0x24 wakes), `MD dream hoard` (no mental power: the
refusal; with it, dreamstuff holding an M60, 313), `MD dream dreamstuff` (imagining: the held thing comes out, a creature
stands beside, hostile), `MD dream pod` (a covered seed, 251, in a dream: actor 86 comes, the pod opens, its talk), `MD dream
crystal wakes` (the crystal on Raxachk: awake, actor 70's flag 0x08). MDUSE.BIN `D` leaves the game dreaming
for a picture (SHOT.REQ).

## Status
2026-12-11: built (§1-§11), `make check-md-use` passes; the panel seen in a dump (colour 7, the dream tiles, the
berries, `HP:`); the metal woman's actor-5 talk built 2026-12-11 (md_use.md §3ak, tests `MD metal woman alone`,
`MD metal woman full party`); the raised horse trader's belongings built 2026-12-11 (§11). The members
kept in DOS's party list while dreaming are invisible to every talk a dream can run (§1, checked 2026-12-11).
NOT YET compared with DOS on screen.
