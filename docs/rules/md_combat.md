# Rules: Martian Dreams combat, readying and creatures

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin; overlays placed by the RE workspace's
>                  tools/md_overlays.py), read routine by routine. MD shares Savage Empire's codebase: the RE
>                  workspace's tools/u6fnmatch.py pairs MD's functions with SE's (dos/md_se_fnmatch.txt), and
>                  where a routine is SE's but for data addresses, se_combat.md applies and is cited.
> - References   : none (DOS GAME.EXE only); se_combat.md for the shared routines
> - Tools        : objdump (8086), the RE workspace's md_overlays.py, u6fnmatch.py, fndiff.py, mdread.py; tools/objsurvey (names)
> - Validated by : `make combattest` "MD ready classes", "MD places", "MD weapons", "MD armour" (equip.c and combat.c against the tables below).
> - Confidence   : probable (read, not yet watched in DOS)
> - Last updated : 2026-12-07 (§1 readying, §2 weapons and armour)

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
   - the winged shoes (15) on level 2 (DS:0x1680 = 2) make actor-object 146 at (155,201) on that level
     (0x1c1fe, the routine that places a temporary actor); if none can be made: `Aargh!`. What actor 146
     is for: not yet read (§5).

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

What shoots, its missile and ammunition: §3, not yet read. Until then the engine treats a weapon reaching
past 1 as shooting, with no missile drawn and no ammunition spent (a placeholder, not a reading).

## 5. Open questions

- The winged shoes' level-2 actor (obj 146, named "something you shouldn't"): what it does once made.
