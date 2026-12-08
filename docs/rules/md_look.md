# Rules: Martian Dreams L)ook, the search and counts

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin), the look routine 0x4ed4, the search
>                  0x4d04, the count-or-article routine 0x4bf5 (SE's 0x1eb7b, the same but for its table), and
>                  the lists they test. Object names from the user's LOOK.LZC through tools/objsurvey.
> - References   : se_look.md (SE's look, the same codebase); none outside the DOS program
> - Tools        : objdump (8086), the RE workspace's mdread.py / fndiff.py / twin.py; tools/objsurvey
> - Validated by : `make check-md-use` (the game booted on MD.PAK on an emulated Falcon; §6)
> - Confidence   : probable (read, not yet watched in DOS)
> - Last updated : 2026-12-07

Implemented in render/gamedemo.c (`md_look`, `md_look_pack`, `md_counted`), the gl_md game layer.

## 1. What is looked at

As SE (se_look.md §1): the cursor's tile; darkness says `You see darkness.`; an invisible thing (object status
0x02) or an ignored one (tileflags3 0x10) gives the map tile instead, with its article, and off the map window
`nothing!`. Looking at a thing that is counted (§4) with a count of 0 makes its count 1 first.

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
  | 276 sprayer system | quality bit 0x01 clear: `There is no rubber in the sprayer system.`, and when the flag DS:0x6f04 bit 0x20 is set and quality bit 0x02 clear, `It is also not flesh-colored.`. Bit 0x01 set: with that flag set and bit 0x02 clear, `The rubber in the sprayer system is not flesh-colored.`, else `It is ready to use.` |
  | 179 closed door, 227 door | quality bit 0x80 (locked): the rest (quality − 128) 64 or more `It is apparently rusted shut.`, else `It is apparently locked.` |
  | 172 marker flag, on level 0 only | quality 1-12: the place's name (Coprates Chasma, Arsia Mons, Pavonis Mons, Ascraeus Mons, Alber Tholus, Elysium Mons, Hecates Tholus, Terra Sirenum, Noctis Labyrinthus, Deuteronicus Mensae, Syrtis Major Planum, Olympus Mons); over 12 `Aargh!`. Then the leader's place as latitude and longitude: L = (y − 512) × 240 / 1024 (whole, toward 0), ` LS ` above 0, ` -LN ` below, ` 0 ` at 0; G = (x − 512) × 360 / 1024: when G is 180, −180 or 0, `G` and a new line; then G above 0: ` (180−G)W` and a new line; G below 0: ` (G+180)E` and a new line |
  | 232 brass plaque | quality 1: `Test Plaque`; over 1: `Aargh!`; 0 nothing |
  | 333 cannon | quality not 0: `The cannon will fire steel cannon balls.` |
  | 460 broken strap | sets flag DS:0x6ec8 bit 0x40 and starts a scene (0x576d7 with 0, 2, 1); not yet read |

  Then the search (§3) when it is a container beside the leader.

A thing in the pack is looked at the same way; it is never searched.

## 3. The search (0x4d04)

Only beside the leader, only a container (DS:0xd60: 80 backpack, 81 large sack, 82 small pouch, 83 brass chest,
85 obsidian box, 86 wooden crate, 87 steamer trunk, 89 carpet bag, 304 open brass trunk, 139 lead box, 341 body,
257 hole, 104 open barrel, 284 open crate, 285 bag), not in a pack or readied; an ignored thing gives way to the
thing under it, as SE. A container numbered below 337 is searched only in frame 0 (shut ones are not). With nothing
inside: `\nSearching here, you find nothing.`; else `\nSearching here, you find ` and each thing inside goes out
onto the container's tile, named by count or article: `A`, `A and B`, `A, B and C`, then `.`.

## 4. Counts (0x4bf5, the list DS:0xdd6)

The 21 counted kinds are named with their count, else the article: 57 pistol rounds, 58 shotgun shells, 59 rifle
rounds, 60 elephant gun rounds, 63 sling stones, 64 arrows, 124 cans of lamp oil, 107 matches, 109 torches, 131
blobs of oxium, 73, 74, 75, 76, 77 berries, 449 chips of radium, 24 dollars, 132 rubles, 158 wormsbane seeds, 122
pages, 324 oxygenated air bottles. The same list is what readying splits one from (md_combat.md §1.3).

## 5. Slips and open questions

- The ray guns show the Belgian combine's settings (`It is set to 'Rifle'`): DOS uses the same three strings for
  both. Kept as DOS until it is seen running.
- The brass plaque's quality 1 reads `Test Plaque` (the table entry after `Olympus Mons`); no plaque in the
  world was checked yet.
- Not built: the obelisk's picture, the broken strap's scene, and turning the leader to face an adjacent target
  (as SE, se_look.md §7).

## 6. Test hook

`make check-md-use` (MDUSE.BIN staged, MD.PAK booted): `MD look lamp fuel`, `lamp empty`, `candle plenty`,
`lantern low`, `wheelbarrow`, `rail car empty`, `door rusted`, `door locked`, `ray gun`, `cabinet`, `panel loose`,
`panel in pack`, `seed ripe`, `look counted`. Not tested by a want: the marker flag's latitude, the search.

## Status

IN PROGRESS: read; built in the engine; not yet watched in DOS.
