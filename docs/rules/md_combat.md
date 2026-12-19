# Rules: Martian Dreams combat, readying and creatures

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin; overlays placed by the RE workspace's
>                  tools/md_overlays.py), read routine by routine. MD shares Savage Empire's codebase: the RE
>                  workspace's tools/u6fnmatch.py pairs MD's functions with SE's (dos/md_se_fnmatch.txt), and
>                  where a routine is SE's but for data addresses, se_combat.md applies and is cited.
> - References   : none (DOS GAME.EXE only); se_combat.md for the shared routines
> - Tools        : objdump (8086), the RE workspace's md_overlays.py, u6fnmatch.py, fndiff.py, mdread.py; tools/objsurvey (names)
> - Validated by : `make combattest` "MD ready classes", "MD places", "MD weapons", "MD armour" (equip.c and combat.c against the tables below);
>                  `make check-md-use` `MD death ...` (§3m).
> - Confidence   : probable (read, not yet watched in DOS)
> - Last updated : 2026-12-19 (§3g a broken pitcher is frame 0); 2026-12-14 (§1 the winged shoes' path piece at (201,155), built; §5a the crosshair's measure); 2026-12-11 (§3m the leader falls); 2026-12-09 (§3 a blow, §4 the creature table); 2026-12-07 (§1 readying, §2 weapons and armour)

## 1. Readying (0x21e9c)

`Ready-` and the thing's name (obj 109 at frame 0 is called `torch`, as in SE), then:
1. Its class (0x10370), by obj_n. MD's eight places are head, neck, main hand, hands (gloves), body,
   off hand, legs and feet:

   | class | place | objects |
   |---|---|---|
   | 0 | head | 1-5: cap, cowboy hat, pith helmet, military helmet, derby |
   | 1 | neck | 6-8: kerchief, silk scarf, muffler; 234 martian jewelry |
   | 3 | hands | 33-39: lady's silk gloves, driving gloves, cotton work gloves, work gloves, wool mittens, rubber gloves, welding gloves |
   | 4 | body | 17-23: cloth jacket, wool sweater, cape, duster, wool overcoat, sheepskin jacket, arctic parka; 90 electric belt |
   | 6 | legs | 25-30: cotton pants, cotton dress, denim jeans, wool pants, wool dress, chaps and jeans |
   | 7 | feet | 9-15: man's shoes, woman's shoes, riding boots, ruby slippers, thigh boots, hip boots, winged shoes |
   | 8 two hands | main + off hand | DS:0xe00: 43 shotgun, 44 rifle, 45 Belgian combine, 46 elephant gun, 47 sling, 48 bow, 52 sledge hammer, 65 pick, 66 shovel, 67 hoe, 68 rake, 69 pitchfork, 70 cultivator, 71 scythe, 72 saw, 401 pool cue, 240 heat ray gun, 241 freeze ray gun, 313 M60 machine gun, 162 red cape, 161 red throw rug, 40 Cupid's bow and arrows |
   | 2 a hand | main hand, else off hand | DS:0xe2c: 41 derringer, 42 revolver, 49 hatchet, 50 axe, 51 ball-peen hammer, 54 knife, 55 machete, 56 saber, 16 bloody saber, 242 martian ritual pod knife, 129 weed sprayer, 261 spray gun, 136 tongs, 102 pry bar |
   | 5 off hand | off hand, else main hand | DS:0xe48: the lights: 109/110 torch, 111/112 candlestick, 113/114 candelabra, 115/116 oil lamp, 117/118 lantern |

   Anything else: `Can't be readied!`. MD has no shields and no rings, and no "modern weapons" test (SE's
   §1.2 is gone).
2. The placement (0x21f3f) is SE's and U6's: a hand thing goes to the main hand, else the off hand if it
   is free; an off-hand thing the other way; a two-hand thing needs both hands free and marks the off hand
   taken. A taken place: `No place to put!`.
3. One of a stack is readied (the stackable list DS:0xdd6, 0x10345).
4. What readying does besides:
   - the red throw rug (161) becomes a red cape (162) as it is readied;
   - the tongs (136): `The tongs will now protect your hands.`;
   - the winged shoes (15) on level 2 (DS:0x1680 = 2) make a temporary object 146 at (201,155) on that level
     (0x220bb; the create routine 0x1c1fe, which takes the level, y, x, quantity, status and the object word,
     pushed last to first: here 0x92, 0, 0, 0xc9, 0x9b). If none can be made: `Aargh!`. Object 146 (`something you
     shouldn't`) is the hidden path of Lowell's dream: its tile forces passage (tileflags3 0x04) and is drawn
     invisible. The Perseus arrival deletes the piece at (201,155) (md_dream.md §6), which leaves the arrival island
     cut off; the shoes put it back. (Read as (155,201) until 2026-12-14, the push order taken the wrong way.)

## 2. Weapons and armour

**Damage** (0x100be, SE's 0x1a03d without the black staff): a creature bare-handed does its table's damage;
a thing does this table's (DS:0xbb2 obj_n, DS:0xbf2 damage):

| weapon | damage | range |  | weapon | damage | range |
|---|---|---|---|---|---|---|
| 16 bloody saber | 30 | 1 | | 56 saber | 25 | 1 |
| 40 Cupid's bow and arrows | 1 | 6 | | 65 pick | 15 | 1 |
| 41 derringer | 15 | 4 | | 66 shovel | 8 | 1 |
| 42 revolver | 18 | 5 | | 67 hoe | 10 | 1 |
| 43 shotgun | 20 | 4 | | 68 rake | 10 | 1 |
| 44 rifle | 30 | 9 | | 69 pitchfork | 15 | 1 |
| 45 Belgian combine | 30 | 9 | | 70 cultivator | 12 | 1 |
| 46 elephant gun | 45 | 9 | | 71 scythe | 20 | 1 |
| 47 sling | 8 | 4 | | 72 saw | 10 | 1 |
| 48 bow | 12 | 5 | | 102 pry bar | 12 | 1 |
| 49 hatchet | 15 | 1 | | 129 weed sprayer | 60 | 2 |
| 50 axe | 20 | 1 | | 240 heat ray gun | 20 | 6 |
| 51 ball-peen hammer | 10 | 1 | | 241 freeze ray gun | 15 | 6 |
| 52 sledge hammer | 25 | 1 | | 261 spray gun | 60 | 2 |
| 54 knife | 10 | 1 | | 313 M60 machine gun | 254 | 9 |
| 55 machete | 20 | 1 | | 401 pool cue | 12 | 1 |

**Range** (0x10136, DS:0xc12 obj_n, DS:0xc36 range; anything else 1): the weapons above, and four creatures
that reach: 366 cave worm 3, 386 sand trapper 4, 364 proto martian 3, 384 pod devil 2.

**Armour** (0x10174, SE's 0x18f39 with a 14-row table at DS:0xc48/0xc64): 3 pith helmet 1, 4 military helmet 2,
11 riding boots 1, 13 thigh boots 2, 14 hip boots 3, 21 wool overcoat 1, 22 sheepskin jacket 2, 23 arctic
parka 2, 27 denim jeans 1, 30 chaps and jeans 3, 34 driving gloves 1, 36 work gloves 2, 38 rubber gloves 1,
39 welding gloves 3. Everything else 0. How the actor's armour class sums these: SE's rule (se_combat.md §2),
pending a check of MD's caller.

What shoots, its missile and ammunition: §3.

## 3. A blow (0xadca, 0xa6f2, 0xa0e5, 0xa45c, 0x9a74)

MD's blow is its own code, not SE's (the RE workspace's function match pairs almost none of it).

### 3a. Strength and dexterity in a fight (0x8231, 0x8286)

What a fight reads is not the stat but this: **strength** less 3 while gasping for air (actor status 0x40, the
air of item 13f), less 3 for a member (actors 0-15) whose first berry count is not 0 (md_use.md §3af), plus 3
with status 0x80, kept within 1-30; **dexterity** less 3 while gasping (at least 1), plus 3 with status 0x80 (at
most 30), and 1 while asleep (actor flag 0x04, DS:0x6cba). Status 0x80 is a creature's from its egg (0x16b6f).

### 3b. The player's A)ttack (0xadca)

Once for each readied weapon, or once bare-handed. Before the target is named, the weapon's ammunition is looked
for in the attacker's pack, not counting what is readied (1b09:1026):
- the bow (48) without an arrow (64): `Out of arrows!`;
- the sling (47) without a sling stone (63), the derringer and revolver (41, 42) without a pistol round (57), the
  elephant gun (46) without an elephant gun round (60), the rifle (44) without a rifle round (59), the shotgun (43)
  without a shotgun shell (58): `Out of ammunition!`;
- the Belgian combine (45): it fires when it has a rifle round and is not set to `Shotgun` (quality 2), or a
  shotgun shell and is not set to `Rifle` (quality 1); else `Out of ammunition!`;
- the weed sprayer (129) and spray gun (261) with no charges (quantity 0), the heat and freeze ray guns (240,
  241) with none, or set to spread (quality 2) with fewer than 4: `Out of ammunition!`.

Each with sound 5, and that weapon's turn ends. Then the target: the attacker itself `pass.`; anyone or anything
by its name and `.`; nothing there by the ground's name and `.`. The M60 machine gun (313) has its own blow
(7d1:5fef, not yet read). The blow (3c) answers 2 `Out of range!` or 3 `That is not possible.` (sound 5).

### 3c. The blow (0xa6f2; weapon, target tile, attacker)

1. Past the weapon's range (§2): 2.
2. The ammunition again, for anyone (a fighter other than the player who lacks it does nothing, silently): as
   3b. Then how it fires:
   - the Belgian combine and the ray guns by their setting (quality): 0 both a single shot and a spread, 1 a
     single shot only, 2 a spread only. The combine fires its single shot only with a rifle round and its
     spread only with a shotgun shell. A ray gun has charges (quantity): a single shot costs 1, a spread 4; when
     both would cost more than it has, the spread is dropped. Nothing left to fire: it does nothing;
   - the shotgun a spread only; every other weapon a single shot.
   - The kind of harm: 3 the heat ray, 1 the freeze ray, else 0; weed killer is 2 (below).
3. **The single shot.** It flies (3d) when the target is more than one tile away, or always for the guns 41-48,
   the sprayers 129 and 261, the ray guns and Cupid's bow (40). Its damage: bare-handed, the creature table's
   (§4; no row 1); a weapon, §2's (none 1). The target is who is on the tile (a rockworm's base, 370 or 371, is
   its rockworm, the actor its quality names, unless that one is dead: actor flag 0x10).
   - At an actor, except with a sprayer: the hit (0xa0e5). A thing is always hit. A weapon that flies may end on
     someone else; then the hit is rolled for whoever it ended on, unless it was rolled already.
   - Not flying, within 6 of the party: sound 0. A miss: sound 3, and nothing more of the single shot.
   - **The freeze ray:** a bucket of water (160, frame 1) freezes: `The water freezes.`, frame 3. A creature whose
     row has flag 0x4000 or 0x80 is paralyzed (actor flag 0x02): `<Name> paralyzed!` (the name with a capital);
     with 0x80 and not 0x4000 it is then hurt as harm 1, else it only flashes (§3f). Anything else: `It has no
     effect.`
   - **The sprayers** (129, 261): with paint (quality not 0), monster footprints (145) become a proto martian
     (364), frame kept; an invisible one (status 0x02) shows: `<Name> becomes visible!`; else `It has no effect.`
     With weed killer (quality 0), a creature with a row, flag 0x80 and not 0x4000 is hurt as harm 2; else `It
     has no effect.`
   - **Cupid's bow** (40): an actor not already good (alignment 0x40) flashes, its alignment is kept aside
     (DS:0x45cc), it becomes good with status 0x04: `<name> charmed!`.
   - Otherwise it is hurt (3e) with its harm.
4. **The spread** (0x8a64; DS:0x704 set skips it once): sound 8 (the shotgun, the combine) or 10 (the ray guns);
   12 bolts fly from the attacker to the 12 tiles of the cone toward the target (below); whoever and whatever
   they end on (each once) is struck:
   - the freeze ray: a bucket of water freezes as above; an actor dodges when 1-45 is not above its dexterity
     (`<name> dodges!`, sound 3), else it is paralyzed as above (hurt by 10 as harm 1 when 0x80 without 0x4000),
     or `It has no effect.`;
   - the others: an actor dodges when 1-60 is not above its dexterity; anyone else and every thing is hurt (3e):
     the shotgun and combine 20 as harm 0, the heat ray 25 as harm 3.
   Then the shotgun and the combine use one shotgun shell; a ray gun 4 charges.

**The cone** (0xf1a3): the direction from the attacker to the target (each of dx, dy cut to -4..4, the table at
DS:0xaa3 by [dy+4][dx+4]) is one of eight; its 12 tiles (DS:0x9e3 and 0xa43, 12 per direction) are, for north,
(0,-1) (0,-2) (-1,-2) (1,-2) (0,-3) (-1,-3) (1,-3) (0,-4) (-1,-4) (1,-4) (-2,-4) (2,-4), and the same turned for
the others (the diagonals: (1,-1) (1,-2) (2,-1) (2,-2) (2,-3) (3,-2) (3,-3) (2,-4) (4,-2) (3,-4) (4,-3) (4,-4)).
A bolt stops at the first actor, thing that can be broken (3e) or bucket on its way (0xe453; read from where it
fills the list, the drawing not traced).

### 3d. The flight (0x8cdc)

| weapon | missile tile | sound | uses |
|---|---|---|---|
| 41 derringer, 42 revolver | 259 | 7 | a pistol round (57) |
| 44 rifle, 45 Belgian combine | 259 | 8 | a rifle round (59) |
| 46 elephant gun | 259 | 8 | an elephant gun round (60) |
| 47 sling | 574 | 6 | a sling stone (63) |
| 48 bow | 575 | 6 | an arrow (64) |
| 40 Cupid's bow and arrows | 575 | 6 | nothing |
| 240 heat ray gun | 363 | 10 | a charge |
| 241 freeze ray gun | 362 | 10 | a charge |
| 129 weed sprayer, 261 spray gun | 266 | 6 | a charge |
| 313 M60 machine gun | 267 | 50 | nothing |
| 366 cave worm | 367 | 34 | nothing |
| 386 sand trapper | 364 | 34 | nothing |
| 364 proto martian | 365 | 6 | nothing |
| 384 pod devil | 366 | 6 | nothing |

(DS:0xc72 kinds, 0xc94 tiles, 0xcb6 sounds, 0xcd8 what is used.) Anything else flies as itself, silently: a
thrown weapon, when the target is more than one tile away, lands where the flight ended (gone in deep water,
0x47a:0x13c5), and the next of its kind in the pack is readied in its place (one off a stack). The sound
plays before the flight; it goes as far as the weapon's range toward the target and stops at what blocks it.

### 3e. Hurt (0xa45c; harm, damage, target, attacker)

- Damage d from 2 to 254 rolls 1-d (-1 counts as 1). Except for weed killer (harm 2), armour takes 1-a off: an
  actor's (0x89d2: the armour, §2, of each thing it wears, status 0x18), a glow worm (388) at frame 0 has 2.
- Nothing left: it flashes (§3f; the freeze flash for harm 1): `<Name> grazed.`
- Otherwise the wound (3g); then, for an actor: when it is the target the player picked, the struck one turns
  (§3h); a creature with flag 0x04 that dealt it paralyzes 1 time in 4 (`<Name> paralyzed!`, actor flag 0x02), unless the victim is one of the unharmed (3g); and, when still alive
  and hurt, how bad it looks: hit points × 4 / its most, 0 `<Name> critical!`, 1 `heavily`, 2 `lightly`, 3
  `barely`, then ` wounded.` for a creature whose row has 0x4000 or 0x80, else ` damaged.` (0xa199).
  **Critical, it runs** (0xa223, only from the blow routine 0xa353, for one still alive): working at 0xd it and
  the actor its quality names (a rockworm's head and its base) work at 0x11; working at 0, 1, 2, 6, 0xe, 0x11 or
  0x19 nothing changes; otherwise, when it has no creature row or its row has 0x80 or 0x4000, its effective
  intelligence (§5d's 0x82d0) is 5 or more and it is not monster footprints (145), its current worktype becomes
  7, FLEE (md_ai.md §6), until it heals back to a quarter of its hit points. A party member takes up its combat
  mode again at its next turn (md_ai.md §1), so on a member it has no lasting effect. So a cave worm beaten to
  critical runs from the party and stops going for Carver's pod until it heals (md_dream.md §10).

### 3f. The flash (0x8f7d; the freeze ray's 0x9088)

On screen (within 5 of the party): tile 257 (the freeze ray's 258), sound 1 for a member, else 2. A sleeper
(actor flag 0x04) wakes and stands as its own kind.

### 3g. The wound (0x9a74)

Only on the party's level, and only a damage of 0 or more.
- An **actor**: it flashes. The **unharmed** (0x7d85: whose own kind is 381 dust devil, 391 your mother, 390
  shadowlord, 358 or 382 mechanical man, and actors 60, 64, 82, 84, 89, 90, 92, 93, 103, 104, 105, 109, 119, 120)
  take nothing (hit points 255), but: actor 105 `<actor 25's name> critical!`; 60 `<its name> critical!`; 82
  `<its name> heavily wounded.`; 104 `<its name> critical!` once actor 104's talk flag 0x04 is set, else
  `heavily wounded.`, and then talk flag 0x20 and its talk (2f83:34); `your mother` (391): `How dare you, young
  man!` (`woman` by DS:0x16a8) and three blows of 45 back at the attacker; actors 103 and 109 set actor 107's...
  (talk flag 0x08 of DS:0x6f31) and 1534:906; 64 7d1:632c. Any other of them: `It has no effect.`
  - The heat ray (harm 3) on a creature with flag 0x08: `It has no effect.` (no row has it).
  - Harm 0: when a roll of 6-100 is not above the damage, it bleeds (§3i) (not actor 0 while DS:0x16d4 is 0xe0;
    actor 0 then never drops below 1 hit point either).
  - At or below its hit points' worth: it dies (§3j). Else the damage comes off; a creature with flag 0x40 would
    split (`<name> divides!`; no row has it). One still alive changes its worktype (the current one, DS:0x46d0;
    the saved one stays; the jump table at 7d1:23cd): working at 9 or 11 it now works at 8, at 10 or 12 at 0x1b.
- A **thing** that can be broken (DS:0xe5c: 179 closed door, 388 glow worm, 307 devil pod, 300 devil plant, 217
  glass pitcher), with hit points in its quantity (not 0): harm 1 and 2 hurt only the plants (DS:0xe86: 205 vine,
  408 tree, 168 Porcupod, 170 flower, 171 hard-shelled plant, 300 devil plant, 307 devil pod, 299 hedge). It
  flashes; the heat ray burns a thing that burns (md_use.md §3c) to nothing. With hit points left: a devil pod
  `The pod splits open!` and a pod devil (384) stands there; a glow worm at frame 0 gets quality 11-18 and sound
  0x22; the damage comes off. None left: a glass pitcher breaks (sound 26) into broken crystal (218), frame 0 whatever its frame was (the
  whole kind-and-frame word is set to 218, 0x9fcb: 218's frames 1 and 2 are a door that blocks, so a broken crystal glass
  kept at frame 2 would wall a tile; found 2026-12-19 when the dream's minotaur penned itself in the china shop) (and when
  dreaming in the area 0x44 no pitcher is left in (55,55)..(71,71): actor 84's talk flag 0x40, md_dream.md §9); anything else is gone
  (sound 0).
- A **bucket** (160): the heat ray thaws ice (frame 2): `The ice thaws.`, frame 1; the freeze ray freezes water.

### 3h. The struck one turns (0xa353)

Only for an actor that is neutral (alignment 0), not a member and not working at 0x11-0x7f. Struck by a member
(worktype 2) for more than 0, a person (flag 0x4000 without 0x80) says `<Name> attacks!`. Then: an actor below
0xc0 working at 0x80 or above, struck by a member, works at 0xa0, and nothing more; otherwise, struck by a good
actor (alignment 0x40), it turns evil (0x20), and a temporary actor (0xc0 and up) works at 8 (attack).

### 3i. Blood (0x9193)

Only for a creature with flag 0x2000, not on water (0x222c:33) or where 412-415 or 419 lie: 334 blood for 0x4000
alone, 336 sap for 0x80 alone, 335 ichor for both; an old pool of any of the three there is used again. A
temporary thing (status 0x20) at frame 0-2.

### 3j. A death (0x92fe)

- **The words:** none for a rockworm's base (370) or during a scene (DS:0x2805); actors 0-15 `<Name> falls!`;
  a creature with flag 0x4000 or 0x80 `<Name> killed!`; anything else `<Name> destroyed!`.
- **The experience** goes to the striker: for an evil or chaotic victim (alignment bit 0x20), (A × damage +
  (HP + armour) × dexterity) / 16 from its row, A its strength with flag 0x20, else its dexterity (SE's rule).
- **Rockworms:** a rockworm's base (370) dying takes its living rockworm (372) instead; a rockworm's death takes
  its base with it, silently.
- **The giant maw** (373) takes its tentacles (362; the temporary actors 0xc0-0xff whose quality is the maw)
  with it, adding their experience; on level 3 the hole at (0x87,0x17) closes (1d2) and the thing 0xe0 is laid
  at (0x7f,0x18) (`Aargh!` when it cannot be), actor 102's talk flags 0x22, and its talk.
- **The story:** actor 54 or 59: actor 59's talk flag 0x02, and actors 51-62 turn evil and attack (worktype 8).
  Actor 18 or 26: `You have killed someone whose help you need to win the game!`. DS:0xf15 := 1 for actors 54,
  59, 18, 26 and 32 (needed), 2 for the historical figures 10-17, 19-25, 27, 28, 34-52, 55-58, 61, 62, 66 and
  70: S)ave refuses until a load (md_save.md). Actor 91: its talk flag 0x10.
- **A member** leaves the party (the list closes up).
- **Remains** (0x83d1): the actor itself turns into them where it lies: 342-357 (the people) a body (341) at
  frame (kind - 342); 361-369 a dead plantellope (337) at frame (kind - 361); 359, 360 a dead sextelleger (338) at
  frame (kind - 359) × 4 + 1, + 2 when its frame was 4 or more; 376 agrobot 339 at frame 3; 372 rockworm a
  rockworm (159) at half its frame; 408 tree a tree stump (253); 370 a rockworm casing (340). A creature with flag
  0x800 or 0x1000 leaves nothing, and with 0x800 7d1:5f2b plays where it was. Others lie as themselves. Blood
  (§3i) where it fell, and for the giant maw on its three other tiles too. **What it carried** goes into its
  remains (0x1ccd3, 1b09:1c43; a give that fails prints `Oh no!`): what it had readied is marked with status bit
  0x40 (so a raising can ready it again: md_dream.md §11, event 57), the rest goes in as it is.
- The leader's death: §3m.

### 3k. What the engine builds, and what waits

Built (2026-12-09): 3a (without status 0x80: MD's eggs are not built), 3b, 3c, 3d (ammunition and charges;
a ray gun's or sprayer's charges travel with it readied, in the save's readied record), 3e, 3f, 3g, 3h, 3i,
3j (the words, the experience, the story's deaths, the remains, the blood), 3l (the M60; Raxachk's scene and
waking with md_dream.md, 2026-12-11); the wear-offs: a charm ends 1 time
in 26 each turn, paralysis as U6's roll on the effective strength, and actor 6 shakes it off at once (0x130ff).
3h's 0xa0 is its own worktype since 2026-12-15; before, the engine used U6's 0x9b, which in MD is Coker waiting for
his coal (md_ai.md §11d), so the waiting Coker counted as a foe and a party walking past him fought him for ever.
The engine's remains are an object made where the actor lay, its things inside (U6's way); DOS turns the actor
itself into them. What the player sees is the same.

Waiting:
- a thrown weapon (none of MD's weapons reaches past one tile without being in the missile table, so it never
  happens in play);
- 1534:906 (actors 103 and 109 struck), 7d1:632c (actor 64 struck); 7d1:5caf (read: combat mode comes on by
  itself when a strength-based creature strikes a member while the party is not in combat mode: every member
  back to its combat worktype, the first able member taken in hand, the panel's combat sign; it waits for
  MD's combat-mode switch, item 13g); 7d1:5db2 (read: the canal worm 379 `Gulp!`s, sound 0x24, what lies
  there, and its swallowing is animated; with the creatures' behaviour), the pitcher's actor-84 check, and
  (DS:0xf15: md_save.md);
- MD's own sounds: the numbers above play the engine's U6 set until MD's are read.

### 3l. The M60 machine gun (313; 7d1:5fef, called from the player's A)ttack at 0xb06c)

The player's A)ttack with the M60 does not take the blow (3c) but this, which returns as the blow does:
1. Beyond its range (9): `Out of range!`.
2. While it lasts, actor 0's picture (the dream self) becomes `yourself` with the gun, 396 (397 for a woman,
   DS:0x16a8), its frame by the facing; it is put back afterwards.
3. The aim: the actor at the crosshair (its tile), else the crosshair's tile. A flight with no tile (7d1:cfc,
   range 9) from the attacker to the aim: where it stops, and whether it got there.
4. Where it stopped, unless a crystal wall (182) already stands there, a ground tile 0x90, 0x91, 0x95 or 0x96
   (crystal walls) breaks: sounds 8 and 6, the bullets (tile 0x10b) fly there, sound 11; a crystal wall 182 is
   put there (frame 0, 1, 2, 3 by those tiles) and broken crystal (218) one tile beyond, away from the
   attacker (slip 10); sound 26; the view is worked out again.
5. If the flight got to the aim, that is all in DOS (SLIP, intent built, the user's call 2026-12-11;
   md_deviations.md slip 24: the engine goes on to fire unless a wall broke at the aim in step 4). Otherwise: sounds 8 and 6; while the bullets
   fly from the attacker to the aim the tiles 0x90-0x97 lose their missile boundary (tile flag 0x20); the
   first actor reached, if any and not the attacker: sound 11; Raxachk (actor 102): it flashes, a pause, a
   scene (2f75:66: md_scenes.md routine 9), you wake (2f5f:2a; md_dream.md §8) and actor 70's talk flag 0x08; anyone else is
   hurt (3e) by harm 0 and 254, with no roll to hit.
Other actors' M60 takes the plain blow.

### 3m. The leader falls (0x1a851, 0x20093; the waking 1534:c51 = 0x15f91)

The party's death check (0x1a851, SE's 0x17a33) runs the fall (0x20093) when actor 1 has the dead flag (actor
flag 0x10), or actor 0 has it while the party dreams. In a dream it is the dream self's death (md_dream.md §7).
When the acting slot (DS:0x167a) is 16 (a value only set outside play; not read further) nothing happens. Else:
1. With the music on (DS:0xd6), the song fades over 90 ticks (2710:14a6 with 0x5a).
2. `\nOvercome by your wounds, you fall unconscious..... \n` (the overlay strings' 0x6e). The screen goes dark
   (120e:18b4, e1a:11d2; probable: SE's fade).
3. With the music on (0x2027f), song 11 at once, then the place's song (0x1fd00, md_music.md §3a) for where the
   party fell, queued behind it; the song number becomes the place's.
4. **Too early to wake:** while actor 16's talk flag 0x10 is clear (it is set in actor 16's conversation and opens
   the way to prying the capsule's hatch, md_use.md rule 18), DOS stops the music, its timer and sound, goes back
   to text mode, prints `Your character cannot be resurrected before the capsule door is open.` and `Please try
   again!` (DS:0x19a8) and quits to DOS (exit code 4).
5. Else `\n....You awaken back at %s, feeling restored.\n` (0xa4): `the Olympus mine` when actor 70's talk flag
   0x08 is set (the crystal on Raxachk, md_dream.md §8), else `the space capsule` (DS:0x1a67, 0x1a78). Then the
   waking (1534:c51):
   1. The acting slot is none (0xff); the party mode (2077:9d); DS:0x1bac 0x91.
   2. Each actor 0-191 with the party flag (0x80) and the dead flag: the first body (341) on the map whose
      quality is that actor. Actor 1: it stands up there with what the body held (1b09:1df5), the dead flag and
      0x08 go, its hit points are its most (7d1:64e), its picture its own again (the original object table),
      and its low five flag bits clear. Another: the body revive (2f55:20 = 0x50500, the air bottle's; md_use.md
      §3s), with DS:0x1580 0 (its words not shown).
   3. Every actor 0-191 working at 0xa0 (fighting back, §3h) works at 0x81 (its schedule) again.
   4. Each living member (actor 1 too): asleep (flag 0x04), it wakes and shows its own picture again;
      alignment good (flags & 0x9f | 0x40); status & 0xb9 (invisibility 0x02, the charm 0x04 and gasping 0x40
      end; poison 0x08 and freezing 0x01 stay); flags & 0xe1 (paralysis 0x02 and sleep 0x04 end); hit points to
      its most; experience × 3 / 4 (see the slip below); its combat points its effective dexterity (7d1:576).
   5. A table of 64 words (DS:-0x462a) is cleared to -1: the bolt routine's list of what it reached, which each
      use fills first (0xe453, 0xf08a), so nothing a player sees.
   6. The party mode (120e:19da); combat mode ends (7d1:2c4) when on. In party mode each living member works
      at 1 (following) in its party slot, a dead one at 0; the leader (the solo member's slot, else 0) works at 2,
      its old worktype kept (DS:0x16a6).
   7. The mouse pointer is hidden over a rectangle and shown again (2238:0, 2238:49): nothing to build.
   8. The party moves (0x15c46, mode 0) to (164, 195) on level 4 (the Olympus mine) when actor 70's flag 0x08
      is set, else to (413, 632) on the surface (the space capsule).
   9. **A week passes:** the day + 7 (over 28: - 28 and the next month; over 12: month 1 and the next year);
      the hour 7; the minute a roll of 0-59 (26ce:27).
   10. The time routine with no minutes (120e:a47 with 0; md_rest.md §10), as at the end of the move in 8.
   11. Actor 18's talk flags gain 0x20, and actor 18 talks (2f83:34 with actor 18, the acting member 1).
   12. The view and the doors are worked out again (1b09:3e18, 120e:221).

**DOS's slip (experience):** the three quarters are reckoned in 16 bits: (experience × 3) keeps its low 16 bits
before the division by 4, so from 21 846 experience on most of it is lost (30 000 leaves 6 116). The engine keeps
three quarters (md_deviations.md 21).

**The engine:** the fall is `md_avatar_death`, MD's avatar-death hook (avatar_death). The song fades over 90
ticks as DOS's; the dark screen is SE's dissolve. Step 4 stops the music and ends the game; once the program has
shut down (the desktop's screen back), it clears the TOS text screen, prints DOS's string as it is (with its
`\n\r` and `\r\n`), and returns exit code 4. From a command shell the lines stay as at the DOS prompt; the
program waits for a key before it returns, because the GEM desktop would cover them at once (test `MD death
capsule shut`). Actor 1 leaves no body in the engine (it keeps
its things), so step 5.2 for actor 1 is its hit points, the dead flag and its picture; the dead members are those
the engine holds as lost party members (their bodies raise them, `md_revive`, and they join again). Steps 5.5
and 5.7 change nothing a player sees (the bolt routine fills its list before each use; the mouse pointer), so the
engine has none; 5.10 is the time routine with no minutes after the move (built 2026-12-11, md_rest.md §10).

**Test hook:** `make check-md-use`: `MD death capsule shut` (the flag clear: the two lines, the game ends),
`MD death member lies dead` (a member's death leaves it lost), `MD death wakes at the capsule` (a week on, 07:00, at
(413, 632), the Avatar healed with three quarters of 4000 experience, the dead member raised and back in the party,
actor 18 talking), `MD death wakes at the mine` (actor 70's flag 0x08: (164, 195) on level 4).

## 4. The creature table (segment 0x2de5)

SE's layout (se_combat.md §4) at other places: 49 creatures by obj_n (0x2de5:2, ended by 0), then a byte column
each: strength (0x67), dexterity (0x99), intelligence (0xcb), armour (0xfd), damage (0x12f), HP (0x161), the status
byte a new one gets (0x193: its alignment, bits 0x60: 0 neutral, 0x20 evil, 0x40 good, 0x60 chaotic), and a word
of flags (0x1c6). A thing not in the table reads the word before the flags (0x1000) and no stats; the row lookup
is 0x1649:0xa. The rolls of strength, dexterity, intelligence and HP are SE's.

What the flag bits do, where MD reads them:
- 0x20: its own blow rolls to hit on strength, not dexterity (0xa0e5); the experience its death pays uses
  strength (0x946f).
- 0x80 and 0x4000: alive in the sense of the wounds: either one, `wounded` (else `damaged`, §3); the freeze ray
  paralyzes either (§3); weed killer harms 0x80 without 0x4000 (the plants and beasts, not people).
- 0x04: its blow that lands paralyzes 1 time in 4 (0xa614; the sand trapper).
- 0x100, 0x200, 0x400: the steps (0x10714): read as SE's flier (0x100) and swimmer (0x200) until MD's
  movement is read; 0x400 is not yet read.
- 0x800, 0x1000, 0x2000: the remains (0x83d1, not yet read), 0x2000 also blood.
- 0x8000: the steps (0x1081c, not yet read).
- 0x08 (immune to the heat ray) and 0x10 (the heat ray doubled) are tested (0x9cd6, 0x9cfb) but no row has them;
  0x40 (splits when wounded, `%s divides!`, 0x9d99) likewise.

| creature | str | dex | int | armour | damage | HP | status | flags |
|---|---|---|---|---|---|---|---|---|
| 343 yourself | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 344 yourself | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 342 poor monk | 22 | 22 | 22 | 0 | 6 | 60 | 0x20 | 0x6000 |
| 345 scientist | 15 | 15 | 25 | 0 | 6 | 30 | 0x40 | 0x6000 |
| 346 young woman | 18 | 18 | 22 | 0 | 6 | 60 | 0x40 | 0x6000 |
| 347 cowboy | 20 | 25 | 18 | 0 | 6 | 60 | 0x40 | 0x6000 |
| 348 gentleman | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 349 uniformed man | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 350 adventurer | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 351 common fellow | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 352 man | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 353 man in white | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 354 lady | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 355 woman | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 356 adventuress | 25 | 25 | 25 | 0 | 6 | 90 | 0x40 | 0x6000 |
| 357 metal woman | 25 | 25 | 25 | 0 | 10 | 90 | 0x40 | 0x0000 |
| 358 mechanical man | 25 | 15 | 10 | 4 | 12 | 40 | 0x40 | 0x0000 |
| 369 martian | 15 | 15 | 20 | 0 | 6 | 30 | 0x00 | 0x2080 |
| 359 sextelleger | 20 | 20 | 10 | 4 | 35 | 45 | 0x60 | 0x2080 |
| 360 bushalo | 25 | 12 | 11 | 8 | 20 | 35 | 0x00 | 0x20a0 |
| 361 plantellope | 15 | 22 | 9 | 1 | 12 | 20 | 0x00 | 0x2080 |
| 372 rockworm | 20 | 15 | 10 | 8 | 25 | 40 | 0x60 | 0x6080 |
| 377 wisp | 20 | 20 | 20 | 3 | 30 | 80 | 0x00 | 0x5400 |
| 378 airsquid | 10 | 20 | 15 | 0 | 6 | 10 | 0x20 | 0x0980 |
| 380 airsquid | 15 | 15 | 8 | 4 | 20 | 30 | 0x20 | 0x3080 |
| 373 giant maw | 30 | 10 | 9 | 3 | 30 | 100 | 0x60 | 0xe080 |
| 362 tentacle | 20 | 20 | 9 | 2 | 20 | 10 | 0x60 | 0xe0a0 |
| 383 creeping cactus | 20 | 12 | 3 | 4 | 25 | 30 | 0x60 | 0x3080 |
| 363 ammonoid | 15 | 15 | 3 | 10 | 12 | 20 | 0x60 | 0x2080 |
| 364 proto martian | 20 | 19 | 10 | 2 | 10 | 20 | 0x20 | 0x20a0 |
| 145 monster footprints | 20 | 19 | 10 | 2 | 12 | 20 | 0x20 | 0xa0a0 |
| 384 pod devil | 15 | 18 | 3 | 4 | 12 | 25 | 0x60 | 0x3080 |
| 385 jumping bean | 10 | 22 | 10 | 1 | 4 | 10 | 0x60 | 0x3080 |
| 365 hedgehog | 17 | 12 | 8 | 3 | 20 | 20 | 0x60 | 0x2080 |
| 374 creeper | 15 | 15 | 3 | 1 | 16 | 20 | 0x60 | 0x3080 |
| 376 agrobot | 29 | 18 | 10 | 10 | 20 | 30 | 0x60 | 0x0020 |
| 379 canal worm | 20 | 20 | 15 | 5 | 25 | 30 | 0x60 | 0x1280 |
| 381 dust devil | 30 | 30 | 30 | 99 | 60 | 255 | 0x00 | 0x9000 |
| 386 sand trapper | 25 | 25 | 10 | 4 | 18 | 40 | 0x60 | 0xb084 |
| 375 oxy leech | 10 | 25 | 12 | 1 | 10 | 20 | 0x60 | 0x7080 |
| 366 cave worm | 15 | 15 | 15 | 2 | 15 | 30 | 0x20 | 0x6080 |
| 367 janitor | 20 | 15 | 10 | 10 | 20 | 30 | 0x60 | 0x0020 |
| 387 bushrat | 10 | 25 | 10 | 2 | 12 | 20 | 0x20 | 0x3080 |
| 368 planther | 15 | 22 | 12 | 4 | 20 | 20 | 0x60 | 0x2080 |
| 398 minotaur | 20 | 18 | 8 | 2 | 15 | 90 | 0x00 | 0x7020 |
| 391 your mother | 12 | 20 | 15 | 9 | 1 | 255 | 0x60 | 0x5020 |
| 408 tree | 25 | 18 | 5 | 3 | 12 | 90 | 0x00 | 0x8080 |
| 424 something you shouldn'tt | 25 | 18 | 5 | 3 | 12 | 90 | 0x00 | 0x8080 |
| 403 huge red spot | 20 | 20 | 10 | 99 | 12 | 255 | 0x20 | 0x8000 |

## 5. The berries' powers (md_use.md §3af)

Each of actors 0-15 has three counts: A (berry 73), B (74), C (75). The powers belong to the active member
(DS:0x4ea4 at DS:0x167a).

### 5a. Far-reaching (A)

The power is there when the member's A is not 0 and its level (the byte table at DS:0x4eb6) is not 0; every
member has a level, so A alone decides. With it:
- **The crosshair** (DS:0x1b87, 0x13d4e and the two verbs after it: G)et, U)se, M)ove): without the power the
  range is 0xff, a direction acting at once on the next tile (as U6's, usecode_use.md); with it the crosshair
  walks, as far as level + 1 from the acting member, measured as the larger of the two distances across and
  down (7d1:fb at 0x24813), not the distance table: so with reach 3 it may stand 3 across and 3 down, where
  U)se's own test (the table) then says `Out of range!`. Built 2026-12-14 (before, the table).
- **G)et** from more than one tile (0x6517): without the power `Out of range!` (sound 5); with it the thing must
  be within 8 in the line of sight (7d1:cfc, a flight of no tile and range 8), else `Blocked!` (sound 5); then
  sound 50, and it flies to the leader (md_look.md §5).
- **M)ove** (0x6f31): the thing within level + 1 (the distance table), else `Out of range!`; where it goes
  (0x75f7): within level + 1 of the leader, or beside the thing (the engine's push goes one tile, so always).
- **U)se** (md_use.md §2a): within level + 1; from afar, sound 50 before the handler.
- **Radium** does not burn (the get 0x66f9, the drop 0x5cb9, M)ove 0x6f88, 0x7441 and the radium handler;
  md_look.md §5.5, md_use.md §3x); also safe: actor 6, and tongs (136) in a hand. 0x60be not yet traced.
- It costs 3 of the member's strength in a fight (0x8254; §3a).

### 5b. Feelings of objects (B)

GAME.EXE reads B only where it wears off (5d). What it does must be elsewhere (the talk scripts, probably):
not yet found.

### 5c. Spatial sense (C)

The view's routine at 0x11882, with C not 0 (or DS:0xea4 set), fills the light grid of the 24 x 24 around the
party (0x6fc6 cells 4, 0x3e84 cells 3) before the rest of its work: read so far only that far; it is probably
seeing in the dark.

### 5d. Wearing off (the turn's sweep, 0x13251)

Built (2026-12-09): 5a, 5d. For each of actors 0-7, each count above 0 loses 1 when a roll of 1 to 4 x its effective intelligence comes up
1 (0x82d0: the intelligence less 3 while gasping for air, or for an egg's creature other than actor 1; at least
1). A count that reaches 0, for a party member: sound 50 and `A psychic power fades...` (actor 0 only while
DS:0x16aa has 0x10, the others only while it has not: the dream, md_dream.md; the engine's party of one while
dreaming gives the same), and DS:0xf12, 0xf13 set; when it
is the active member's B, the map is redrawn (DS:0x1431). The every-turn sweep at 0x12bed also brings any count
above 10 down to 10 (md_use.md §3af).

## 6. Harmful things on a tile (0x12780, 0x12382)

**Who is checked** (0x12780; actor, x, y), as SE's (se_combat.md §3h): each actor when it steps, and every
actor near the party as time passes, once per pass (bit 0x08 of its byte in the far table at DS:0x45cc).
Passed over: one whose creature row has both 0x100 and 0x400, one off the party's level, one outside the 40 x
40 window around the party. The things on its tile, in order, but itself: one whose tile has tile flag 3 bit
0x04 covers the ground and nothing harms; the first whose tile has tile flag 1 bit 0x08 harms, by its kind.
**The ground never harms** in MD: its entry (0x1237b) returns at once.

**The harm** (0x12382; the one standing, the thing): the mark is set first. The unharmed (0x7d85, §3g) and
the dead take nothing. Then by the thing's kind, a damage that goes straight to the wound (§3g; no armour)
with its harm:
- **Porcupod** (168): 1-20, harm 0.
- **steam leak** (209): none for actor 6; else from half its hit points to half its most (7d1:64e), harm 3.
- **power cable** (215): sound 21; (1-20) + (1-20), harm 0.
- **dust devil** (381; but dust devils are themselves unharmed): (1-10) + (1-10), harm 0.
- **a trap** (463), by its quality (0: a roll of 1-8; the map has quality 20 at (202-205, 154-157, 2) and 0 at
  (82-84, 27 and 36, 3)):
  - 20: `It's hot here!` and 1-20, harm 0.
  - else only while the one standing has 2 hit points or more (see slip 9), by the quality:
    1 `Fire!` sound 9, harm 3; 2 `Frost!` sound 10, harm 1; 3 `Fire bomb!` sound 11, a burst (the cannon's, md_use.md
    §3ag, tile 0x107, which hurts nobody here) at a tile in the 3 x 2 around the party (x - 1 to + 1, y - 1 to 0),
    harm 3; 4 `Fragmentation bomb!` the same with tile 0x106, harm 0; 5 `Steam jet!` sound 25, a flight
    (tile 0x104) from a tile up to 2 aside and 1-5 north of the party to the party, harm 3; 6 `Heat Ray!` sound 10,
    the same flight with tile 0x16b, harm 3; 7 `Freeze Ray!` sound 10, tile 0x16a, harm 1; 8 `Acid!` sound 26,
    harm 0; above 8 nothing said, harm 0. The damage: 1 to its hit points less 2 (DOS's roll swaps bounds the
    wrong way round: at 2 hit points 0-1), so a trap never kills.
- DS:0xf13 is set for traps (a redraw); nothing else is said.

## 7. Open questions

