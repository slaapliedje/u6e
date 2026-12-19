# Rules: Martian Dreams L)ook, the search and counts

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin), the look routine 0x4ed4, the search
>                  0x4d04, the count-or-article routine 0x4bf5 (SE's 0x1eb7b, the same but for its table), and
>                  the lists they test. Object names from the user's LOOK.LZC through tools/objsurvey.
> - References   : se_look.md (SE's look, the same codebase); none outside the DOS program
> - Tools        : objdump (8086), the RE workspace's mdread.py / fndiff.py / twin.py; tools/objsurvey
> - Validated by : `make check-md-use` (the game booted on MD.PAK on an emulated Falcon; §6)
> - Confidence   : probable (read, not yet watched in DOS)
> - Last updated : 2026-12-19 (§3 what a search brings out stays on the map in a save); 2026-12-14 (§2a the reflective surface shows who stands south of it; §2 the broken strap: Spector's talk; §5 the light things and top tiles go into the pack); 2026-12-08 (the sprayer's flag is Bernhardt's talk flag)

Implemented in render/gamedemo.c (`md_look`, `md_look_pack`, `md_counted`, `md_get`), the gl_md game layer.

## 1. What is looked at

As SE (se_look.md §1): the cursor's tile; darkness says `You see darkness.`; an invisible thing (object status
0x02) or an ignored one (tileflags3 0x10) gives the map tile instead, with its article, and off the map window
`nothing!`. (The engine, 2026-12-11: an invisible thing or actor gives way to what is under it, as an ignored one
does.) Looking at a thing that is counted (§4) with a count of 0 makes its count 1 first.

## 2. L)ook (0x4ed4)

`You see ` and then:
- **Darkness:** `darkness.` and a new line.
- **The Avatar** (actor 0 or 1): `Yourself` and a new line.
- **Another actor** (2-255): unless in the party, its count or article (§4); its name; then the portrait view,
  as SE.
- **The obelisk (292):** its article and name, `.` and a new line, then a picture chosen by its quality is shown
  (0xf771; part of the screens, md_screen item 13g, not yet built).
- **A thing:** its count or article and name, `.`, a new line, then by kind:

  | object | what follows |
  |---|---|
  | 251 covered martian seed, frame 0-3 | quality 15: `It is growing.`, 16: `It is ripe.`, else `It is not growing.` |
  | the lights: 109 torch, 111 candlestick, 113 candelabra, 115 oil lamp, 117 lantern and their lit forms 110, 112, 114, 116, 118 | a stack of torches (more than 1) says nothing more. Else by its quality Q (minutes of fuel): Q over 30 `Plenty of `; 7-30 `It has Q more minutes of `; 1-6 `It's almost out of `; 0 `No ` for the oil lamps and lanterns (115-118), `Plenty of ` for the others; then `fuel.` for the oil lamps and lanterns, `wick.` for the others |
  | 411 switch bar | quality 1: `It seems to be loose.`; 2: `It is not installed.` |
  | 287 metal woman | quality not 0: `It has a heartstone.` |
  | 410 rail car, 268 martian wheel barrow | count 0: `It is empty.`; else `It has N load\s of ` and, by quality, 1 `dirt.`, 2 `rock.`, 3 `iron ore.`, 4 `coal.` (another quality: nothing after) |
  | 91, 98 pocketwatch | a blank line, `The time is ` and `12:MM A.M.` (hour 0), `H:MM A.M.` (1-11), `12:MM P.M.` (12), `H-12:MM P.M.` (13-23); at any hour |
  | 45 Belgian combine | `It is set to 'Combination'` (quality 0), `'Rifle'` (1), `'Shotgun'` (2 and more), then `.` |
  | 240 heat ray gun, 241 freeze ray gun | the same three settings by quality (`It is set to 'Rifle'`...), then `, and has N charge\s left.` with N its count |
  | 129 weed sprayer, 261 spray gun | `It's loaded with ` and the name of the base tile of 119 bottle of green paint (quality not 0) or 128 weed killer (quality 0), then `, and has N charge\s left.` |
  | 314 tracking motor | quality bit 0x01, not in a pack or readied: `It appears to be loose.`; bit 0x02: `It appears to be broken.` |
  | 458 panel | by its count: 0 by its frame: 0 `These appear to be mechanical controls.`, 1 `... valve controls.`, 2 `... electrical controls.`; 4 `It appears to control a dream machine.`, 5 `... a spray system.`, 6 `... the ruby lens system.`, 7 `... the cistern valves.`; 1-3 and over 7 `You cannot decipher its purpose.`. Then quality bit 0x01 (not in a pack): `The panel is loose.`; bit 0x02: `The panel is broken.` |
  | 457 cabinet | by quality: 1 `It appears to control a mechanical system.`, 2 `... a valve system.`, 3 `... an electrical system.`, 4 `... this dream machine.`, 5 `... this spray system.`, 6 `... the ruby lens system.`, 7 `... the cistern valves.`, else `You cannot decipher what it controls.` |
  | 276 sprayer system | quality bit 0x01 clear: `There is no rubber in the sprayer system.`, and when the flag DS:0x6f04 bit 0x20 (talk flag 0x20 of actor 62, Bernhardt) is set and quality bit 0x02 clear, `It is also not flesh-colored.`. Bit 0x01 set: with that flag set and bit 0x02 clear, `The rubber in the sprayer system is not flesh-colored.`, else `It is ready to use.` |
  | 179 closed door, 227 door | quality bit 0x80 (locked): the rest (quality − 128) 64 or more `It is apparently rusted shut.`, else `It is apparently locked.` |
  | 172 marker flag, on level 0 only | quality 1-12: the place's name (Coprates Chasma, Arsia Mons, Pavonis Mons, Ascraeus Mons, Alber Tholus, Elysium Mons, Hecates Tholus, Terra Sirenum, Noctis Labyrinthus, Deuteronicus Mensae, Syrtis Major Planum, Olympus Mons); over 12 `Aargh!`. Then the leader's place as latitude and longitude: L = (y − 512) × 240 / 1024 (whole, toward 0), ` LS ` above 0, ` -LN ` below, ` 0 ` at 0; G = (x − 512) × 360 / 1024: when G is 180, −180 or 0, `G` and a new line; then G above 0: ` (180−G)W` and a new line; G below 0: ` (G+180)E` and a new line |
  | 232 brass plaque | quality 1: `Test Plaque`; over 1: `Aargh!`; 0 nothing |
  | 333 cannon | quality not 0: `The cannon will fire steel cannon balls.` |
  | 460 broken strap | actor 2's talk flag 0x40 (DS:0x6ec8) and his talk (the talk entry 2f83:34 = 0x576d7 with 0, 2, 1: Spector's `The phlogistonite must have been stolen!`); the search below is skipped (0x5882-0x58a0) |

  Then the search (§3) when it is a container beside the leader.

A thing in the pack is looked at the same way; it is never searched.

### 2a. The reflective surface (301): what it shows
Not a look rule but what a looker sees: the view routine (1b09:3e18 = 0x1eea8, run after each move and turn) goes over
the map objects from (x - 5, y - 5) to (x + 6, y + 6) about the party, and gives each reflective surface 301 in frame
0, 1 or 2 (0x1f303) the frame for whoever stands on the tile south of it: the first living actor there by number
(0x1c111: a picture word, not dead, at the place). Frame 0 (nothing): nobody, actor 93, the Shadowlords 106-108, or
actor 112 and up. Frame 1 (a human): actors below 32 but Chsheket (6), 42-92, 96, Dupre (105), Spector's image
(109). Frame 2 (a Martian): the rest (6, 32-41, 94, 95, 97-104, 110, 111), Shartek (103) among them. The object's
frame changes in the object table, so a save keeps the last one. This is Faulinei's test in the second dream
(md_dream.md §11, event 101): the surface (54, 9) on level 3, M)oved above one of the two Spectors, shows which is
the Martian. Built 2026-12-14 in the engine's view turn (`md_view_turn`); before, the surface never changed, which
left the test a guess (found by the bot's route).

## 3. The search (0x4d04)

Only beside the leader, only a container (DS:0xd60: 80 backpack, 81 large sack, 82 small pouch, 83 brass chest,
85 obsidian box, 86 wooden crate, 87 steamer trunk, 89 carpet bag, 304 open brass trunk, 139 lead box, 341 body,
257 hole, 104 open barrel, 284 open crate, 285 bag), not in a pack or readied; an ignored thing gives way to the
thing under it, as SE. A container numbered below 337 is searched only in frame 0 (shut ones are not). With nothing
inside: `\nSearching here, you find nothing.`; else `\nSearching here, you find ` and each thing inside goes out
onto the container's tile, named by count or article: `A`, `A and B`, `A, B and C`, then `.`. They stay
there: a save keeps them on the map (save_load.md §5 step 0).

## 4. Counts (0x4bf5, the list DS:0xdd6)

The 21 counted kinds are named with their count, else the article: 57 pistol rounds, 58 shotgun shells, 59 rifle
rounds, 60 elephant gun rounds, 63 sling stones, 64 arrows, 124 cans of lamp oil, 107 matches, 109 torches, 131
blobs of oxium, 73, 74, 75, 76, 77 berries, 449 chips of radium, 24 dollars, 132 rubles, 158 wormsbane seeds, 122
pages, 324 oxygenated air bottles. The same list is what readying splits one from (md_combat.md §1.3).

## 5. G)et (0x63ae)

The leader takes. An ignored thing gives way to the thing under it, as SE. None, or a thing in a pack or readied
(status 0x18): `nothing!`. A counted thing with a count of 0 is made 1. Then its count or article and name, a new
line, then:
1. **Reach:** beside the leader; or, when the leader has the far-reaching power (the low nibble of its word at
   DS:0x16b0 and its level, the byte table at DS:0x4eb6, both set: md_combat.md §5a), within 8 (0xb2b8) and in
   the line of sight (`Blocked!` when not). Otherwise `Out of range!`.
2. **Weight:** a body (341) its own; anything else its own and what it holds. `That is not possible.` for weight
   255, for an actor, and for weight 0 unless the kind is one of the light things taken anyway (DS:0xdb2: 57-60
   rounds and shells, 63 sling stones, 64 arrows, 91 pocketwatch, 93 spectacles, 92 masonic symbol, 107 matches,
   131 oxium, 73-75 and 77 berries, 331 dreamstuff, 24 dollars, 132 rubles). These go into the pack like any other,
   and so does a thing whose tile is drawn on top (tileflags2 0x10: the tracking motor and the lenses on their
   holders), which U6's G)et refuses but MD's does not (built 2026-12-14: before, u6e's pack applied U6's rule, so
   G)et said `You are carrying too much already.` for both; found by the bot with the Wild West's dollars and the
   broken tracking motor; tests `MD get dollars`, `MD get tracking motor`).
3. The leader's room is its effective strength (md_combat.md, the CANCARRY note) × 20: over it, `\nThe total is
   too heavy.`
4. From afar, sound 50 and the thing flies to the leader. The take costs the leader 3 movement points (0x17938, as
   SE's 0x14ebc).
5. **Radium** (448 block, 449 chips), unless the leader has the power above, is actor 6, or holds the tongs (136)
   in a hand: the leader flashes as if struck, is poisoned (actor status 0x08, probable) and `OUCH. It is very
   hot.` The radium is still taken.
6. By kind:
   - a counted kind: the whole stack to the leader's pack;
   - a body (341): what it holds goes out onto its tile, `\nSearching the body, you find A, B and C.` (or
     `nothing!`), then the body is taken;
   - 411 switch bar, 458 panel, 314 tracking motor, 206 tiffany lens: taken only when loose (quality odd), keeping
     its quality; else `Won't budge !`;
   - a lit light (110, 112, 114, 116, 118): `\nYour hands are full.` with both hands taken; else readied in a hand;
     a lit torch's fuel is set to 180 minutes, another keeps its own; then the time routine with no minutes
     (md_rest.md §10);
   - anything else: taken; a chunk of ice (256) adds `The ice is melting.`
   A take the pack refuses: `You are carrying too much already.`

## 6. Slips and open questions

- The ray guns show the Belgian combine's settings (`It is set to 'Rifle'`): DOS uses the same three strings for
  both. Kept as DOS until it is seen running.
- The brass plaque's quality 1 reads `Test Plaque` (the table entry after `Olympus Mons`); no plaque in the
  world was checked yet.
- Not built: G)et from afar (the power belongs with MD's powers, item 13e: the engine says `Out of range!`);
  the leader's effective strength (plain strength is used).
- Not built: the obelisk's picture, and turning the leader to face an adjacent target
  (as SE, se_look.md §7).

## 7. Test hook

`make check-md-use` (MDUSE.BIN staged, MD.PAK booted): `MD look lamp fuel`, `lamp empty`, `candle plenty`,
`lantern low`, `wheelbarrow`, `rail car empty`, `door rusted`, `door locked`, `ray gun`, `cabinet`, `panel loose`,
`panel in pack`, `seed ripe`, `look counted`, `look strap Spector talks` (the strap in the pack: the flag, his talk), `mirror shows who stands south` (§2a: the Avatar south, frame 1; nobody, frame 0), `get panel won't budge`, `get ice melts`, `get radium burns`. Not tested by a want: the marker flag's latitude, the search, the body.

## Status

IN PROGRESS: read; built in the engine; not yet watched in DOS.
