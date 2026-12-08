# Rules: Martian Dreams U)se

Games: Martian Dreams (U6's U)se is usecode_use.md, Savage Empire's se_use.md)
Implemented by: /render gamedemo.c — `gl_md` `.use` / `.use_pack` (`md_use_map`, `md_use_pack`, `md_use_go`,
`md_use_target`), the tables `MD_USES` and `MD_RULES`
Tracked in: /docs/INDEX.md · Checklist: design/se_md_checklist.md item 13d

> Provenance
> - Derived from : READING the user's own DOS Martian Dreams GAME.EXE (md.bin): U)se 0x261ac, the dispatch
>                  0x25f0d and its helpers 0x25c31 (gather), 0x25cfe (asks?), 0x25dcd/0x25d73 (match), 0x25e6d/
>                  0x25e47 (choose); the tables at image 0x2e080 (objects) and 0x2e670 (rules); the handlers in
>                  the overlays 86, 93 and 95 (addresses below are the overlays' linear addresses, md_ovl.bin).
>                  The disassembly stays outside the repo.
> - References   : se_use.md (Savage Empire: one switch, not a table)
> - Tools        : objdump -m i8086; the RE workspace's mdread.py, md_usetab.py; tools/objsurvey (names)
> - Validated by : `make check-md-use` (MD use ... wants)
> - Confidence   : probable (read, not yet watched in DOS)
> - Last updated : 2026-12-08

## 1. The front (0x261ac)

1. The thing under the cursor; an actor gives way to the thing under it, and so does a thing whose tile has
   tile flag 3 bit 0x10 (as SE). None: `nothing!`
2. Its name and a new line. Not carried: in reach (the distance at most 1, or the far-reaching power's reach,
   md_look.md §5.1; from afar sound 50), else `Out of range!`
3. The leader turns to it; the dispatch (§2); then the leader pays 5 movement points.

## 2. The dispatch (0x25f0d)

MD's U)se is a table, not a switch. Each usable kind lists up to ten **rules** (§4); each rule has an **On**
list, a **To** list (each up to eight object numbers; empty = none asked; -2 = anything) and a handler.

1. Gather the kind's rules. None: `<name> can't be used.`
2. If any of them has an On list: `On - ` and a target is picked (cancelled: nothing more). Keep the rules
   whose On list holds the target's kind (or -2). None left: a new line, `<article><name> has no effect on
   <article><target name>.` Thrown far (the distance over 1): sound 50.
3. If any left has a To list: `To -`, a new line, a second target; keep those whose To list holds it. None
   left: `<article><name> on <article><target> to <article><second> has no effect.`
4. A new line. Of what is left the rule whose lists are most particular wins (each list scores: a list of
   kinds 2, none asked 1, anything 0; the On and To scores are added; on a tie the later rule wins). Its
   handler is called with the thing, the target (or none) and the second target (or none).

An actor is a target by its own kind (actors are objects 0-255 in MD's object table).

## 3. The handlers built

### 3a. Containers (rule 34: crate 86, the brass and steamer trunks and chests 83 87 304, the obsidian box 85,
the open barrel 104, the open crate 284; handler 0x60d9c)
- Frame 2 (shut fast): the crates (86, 284) `It is nailed shut.`; the others `It is locked.`
- Frame 1 (shut): it opens (frame 0) and is searched (md_look.md §3: what it holds comes out onto its tile).
- Frame 0 (open): it shuts (frame 1).

### 3b. Doors and hatches (rule 44: doors 152 and 222, the closed hatch 421; handler 0x60e58)
- Locked (quality bit 0x80): `It is locked.`
- Someone stands in it: `Blocked!` (sound 5).
- Else sound 49 and the frame's bit 1 flips (open <-> shut).

### 3c. Automatic doors (rule 56: door 227, closed door 179; handler 0x60f6e)
Always `It is automatic and can't be opened by hand.` (DOS starts it with a back-quote, a mark its text
printer reads; the engine leaves it out), then: quality bits 0xc0 both set `It is apparently rusted shut.`;
else bit 0x80 `It is apparently locked.`; else the door 227 without game flag bit 0x04 (DS:0x6f39), or the
closed door 179 without bit 0x10 there: `It has no power.` Nothing opens it by hand.

### 3d. The gate (rule 70: gate 181; handler 0x60c93)
Locked (quality bit 0x80): `It is apparently locked.` Else by frame:

| frame | becomes | moves |
|-------|---------|-------|
| 0 | 3 | stays |
| 1 | 3 | one tile west |
| 2, 3 | 1 | one tile east |
| 4, 5 | 7 | stays |
| 6, 7 | 5 | stays |

## 4. The rules

| rule | On | To | used by | handler | built |
|---|---|---|---|---|---|
| 0 | — | — | 106 | 0x5ae00 | |
| 1 | — | — | 148 151 243 | 0x5afc1 | |
| 2 | — | — | 38 136 401 | 0x5b276 | |
| 3 | 298 gong | — | 231 | 0x60ff6 | |
| 4 | 411 switch bar | — | 135 | 0x5b2e4 | |
| 5 | 440 drill | — | 135 | 0x5b3de | |
| 6 | 458 panel | — | 135 | 0x5b4c1 | |
| 7 | 404 replacement track | 405 broken track | 52 | 0x5b649 | |
| 8 | 199 cable spool | 201 tower top, 215 power cable | 53 | 0x5b695 | |
| 9 | 257 hole, 255 hole in the ice | — | 65 66 67 263 267 327 | 0x5bbfe | |
| 10 | 251 covered martain seed | — | 65 66 67 263 267 327 | 0x5bd1c | |
| 11 | any | — | 65 66 67 263 267 327 | 0x5bf45 | |
| 12 | 442 pile of rocks, 443 pile of iron ore, 444 pile of coal | any | 66 267 | 0x5c345 | |
| 13 | 258 dirt pile, 442 pile of rocks, 443 pile of iron ore, 444 pile of coal | 268 martian wheel barrow, 410 rail car | 66 267 | 0x5c13f | |
| 14 | 268 martian wheel barrow, 410 rail car | any | 66 267 | 0x5c783 | |
| 15 | 258 dirt pile | any | 66 267 | 0x5c421 | |
| 16 | 444 pile of coal | 233 furnace | 66 267 | 0x5c729 | |
| 17 | 86 wooden crate | — | 102 272 273 | 0x5b7c9 | |
| 18 | 427 hatch | — | 102 272 | 0x5b867 | |
| 19 | any | — | 107 108 110 112 114 116 118 | 0x5f437 | |
| 20 | 251 covered martain seed | — | 50 54 55 71 72 242 264 | 0x5b99d | |
| 21 | 130 oxium geode | — | 51 52 231 273 | 0x5bafc | |
| 22 | 83 brass chest, 85 obsidian box, 87 steamer trunk, 304 open brass trunk | — | 51 52 231 273 | 0x5b7c9 | |
| 23 | — | — | 418 | 0x5e3b4 | |
| 24 | — | — | 196 311 312 | 0x54420 | |
| 25 | — | — | 333 | 0x5d583 | |
| 26 | — | — | 73 74 75 76 | 0x60818 | |
| 27 | — | — |  | 0x60b14 | |
| 28 | — | — | 109 111 113 115 117 | 0x5f75a | |
| 29 | 111 candlestick, 113 candelabra, 117 lantern, 115 oil lamp, 109 torches | — | 107 108 110 112 114 116 118 | 0x5f4be | |
| 30 | 117 lantern, 118 lit lantern, 115 oil lamp, 116 lit oil lamp | — | 124 | 0x5f7ce | |
| 31 | — | — | 411 | 0x5f8a2 | |
| 32 | — | — | 94 | 0x5fd5b | |
| 33 | — | — | 96 | 0x5e4c9 | |
| 34 | — | — | 83 85 86 87 104 284 304 | 0x60d9c |yes, §3a |
| 35 | — | — | 399 | 0x5d080 | |
| 36 | — | — | 165 409 | 0x5d2e7 | |
| 37 | 251 covered martain seed | — | 235 | 0x602d5 | |
| 38 | 202 lens holder | — | 206 314 | 0x60678 | |
| 39 | — | — | 441 | 0x5fa09 | |
| 40 | — | — | 45 240 241 | 0x5c929 | |
| 41 | 333 cannon | — | 138 | 0x5d7f7 | |
| 42 | any | — | 160 | 0x5ff82 | |
| 43 | — | — | 150 | 0x60e40 | |
| 44 | — | — | 152 222 421 | 0x60e58 |yes, §3b |
| 45 | — | — | 458 | 0x5ded3 | |
| 46 | 192 bare rollers | — | 144 | 0x5d42a | |
| 47 | 240 heat ray gun, 241 freeze ray gun | — | 449 | 0x5ca20 | |
| 48 | 129 weed sprayer, 261 spray gun | — | 119 128 | 0x5e008 | |
| 49 | any | — | 129 261 | 0x5e108 | |
| 50 | — | — | 212 | 0x5e5e8 | |
| 51 | 276 sprayer system | — | 123 332 | 0x60efc | |
| 52 | 288 dream machine, 289 dream machine | — | 296 | 0x5e2b7 | |
| 53 | — | — | 331 | 0x5ec36 | |
| 54 | — | — | 455 | 0x5eaf5 | |
| 55 | any | — | 121 | 0x5ee88 | |
| 56 | — | — | 179 227 | 0x60f6e |yes, §3c |
| 57 | — | — | 280 281 282 283 | 0x60ff6 | |
| 58 | — | — | 157 | 0x5e6ea | |
| 59 | — | — | 158 | 0x5e835 | |
| 60 | any | — | 124 235 | 0x60520 | |
| 61 | 290 power unit, 448 block of radium | — | 448 | 0x5ca20 | |
| 62 | 258 dirt pile | 257 hole | 66 267 | 0x5c2bc | |
| 63 | 118 lit lantern, 112 lit candle, 114 lit candelabra, 116 lit oil lamp, 110 lit torch | — | 110 112 114 116 118 | 0x5f340 | |
| 64 | — | — | 77 78 131 184 199 288 293 323 427 440 442 443 444 | 0x5bbfe | |
| 65 | 287 metal woman | — | 426 | 0x5b957 | |
| 66 | — | — | 286 | 0x5ea08 | |
| 67 | — | — | 12 | 0x5ea3d | |
| 68 | 84 mailbox | — | 88 | 0x60c06 | |
| 69 | — | — | 147 | 0x60c33 | |
| 70 | — | — | 181 | 0x60c93 |yes, §3d |
| 71 | 160 empty bucket | — | 160 | 0x610ee | |
| 72 | — | — | 220 | 0x5ef03 | |
| 73 | 358 mechanical man | — | 449 | 0x5cd92 | |
| 74 | any | — | 324 | 0x5ef47 | |

## 5. The objects and their rules

| object | rules |
|---|---|
| 12 ruby slippers | 67 |
| 38 rubber gloves | 2 |
| 45 Belgian combine | 40 |
| 50 axe | 20 |
| 51 ball-peen hammer | 21,22 |
| 52 sledge hammer | 7,21,22 |
| 53 pliers | 8 |
| 54 knife | 20 |
| 55 machete | 20 |
| 65 pick | 9,10,11 |
| 66 shovel | 9,10,11,12,13,14,15,16,62 |
| 67 hoe | 9,10,11 |
| 68 rake | — (can't be used) |
| 69 pitchfork | — (can't be used) |
| 70 cultivator | — (can't be used) |
| 71 scythe | 20 |
| 72 saw | 20 |
| 73 berr/yies | 26 |
| 74 berr/yies | 26 |
| 75 berr/yies | 26 |
| 76 berr/yies | 26 |
| 77 berr/yies | 64 |
| 78 clump of rouge berries | 64 |
| 83 brass chest | 34 |
| 85 obsidian box | 34 |
| 86 wooden crate | 34 |
| 87 steamer trunk | 34 |
| 88 manuscript | 68 |
| 94 spyglass | 32 |
| 96 sextant | 33 |
| 102 pry bar | 17,18 |
| 104 open barrel | 34 |
| 106 folded tent | 0 |
| 107 matches | 29,19 |
| 108 tinder box | 29,19 |
| 109 torches | 28 |
| 110 lit torch | 29,19,63 |
| 111 candlestick | 28 |
| 112 lit candle | 29,19,63 |
| 113 candelabra | 28 |
| 114 lit candelabra | 29,19,63 |
| 115 oil lamp | 28 |
| 116 lit oil lamp | 29,19,63 |
| 117 lantern | 28 |
| 118 lit lantern | 29,19,63 |
| 119 bottle of green paint | 48 |
| 121 magical healing elixir | 55 |
| 123 pigment jar | 51 |
| 124 cans of lamp oil | 30,60 |
| 128 weed killer | 48 |
| 129 weed sprayer | 49 |
| 131 blobs of oxium | 64 |
| 135 wrench | 4,5,6 |
| 136 tongs | 2 |
| 138 steel cannonballs | 41 |
| 144 repaired belt | 46 |
| 147 hand mirror | 69 |
| 148 book | 1 |
| 150 map | 43 |
| 151 note | 1 |
| 152 door | 44 |
| 157 wormsbane plant | 58 |
| 158 wormsbane seeds | 59 |
| 160 empty bucket | 42,71 |
| 165 pipe organ | 36 |
| 179 closed door | 56 |
| 181 gate | 70 |
| 184 camera | 64 |
| 196 lever | 24 |
| 199 cable spool | 64 |
| 206 tiffany lens | 38 |
| 212 oxium bin | 50 |
| 220 control valve | 72 |
| 222 door | 44 |
| 227 door | 56 |
| 231 gong hammer | 3,21,22 |
| 235 Potash | 37,60 |
| 240 heat ray gun | 40 |
| 241 freeze ray gun | 40 |
| 242 martian ritual pod knife | 20 |
| 243 scroll | 1 |
| 261 spray gun | 49 |
| 263 martian hoe | 9,10,11 |
| 264 martian scythe | 20 |
| 265 martian pitchfork | — (can't be used) |
| 266 martian rake | — (can't be used) |
| 267 martian shovel | 9,10,11,12,13,14,15,16,62 |
| 272 chisel | 17,18 |
| 273 hammer | 21,22,17 |
| 280 cymbals | 57 |
| 281 tamborine | 57 |
| 282 drum | 57 |
| 283 accordion | 57 |
| 284 open crate | 34 |
| 286 spittoon | 66 |
| 288 dream machine | 64 |
| 293 martian clock | 64 |
| 296 headgear | 52 |
| 304 open brass trunk | 34 |
| 311 switch | 24 |
| 312 switch | 24 |
| 314 tracking motor | 38 |
| 323 oxygenated air machine | 64 |
| 324 oxygenated air bottles | 74 |
| 327 martian pick | 9,10,11 |
| 331 dreamstuff | 53 |
| 332 rubber | 51 |
| 333 cannon | 25 |
| 399 pool table | 35 |
| 401 pool cue | 2 |
| 409 sheet music | 36 |
| 411 switch bar | 31 |
| 418 barge controller | 23 |
| 421 closed hatch | 44 |
| 426 heart stone | 65 |
| 427 hatch | 64 |
| 440 drill | 64 |
| 441 ? | 39 |
| 442 pile of rocks | 64 |
| 443 pile of iron ore | 64 |
| 444 pile of coal | 64 |
| 448 block of radium | 61 |
| 449 chips of radium | 47,73 |
| 455 dreamstuff hoard | 54 |
| 458 panel | 45 |

## 6. Slips and open questions
- The article before the names in `has no effect` (0x4bb6) is printed as the look's article; whether DOS
  capitals it at the start of a line is not yet watched.
- What DOS's target picker (0x25972) allows (reach, actors, the pack) is not yet read; the engine takes the
  thing under the crosshair or a pack row, an actor first.
- The handlers not yet built answer `Nothing happens.` (an engine stand-in, not DOS's words).

## 7. Test hook
`make check-md-use`: `MD use crate opens`, `MD use door opens`, `MD use automatic door`, `MD use gate`,
`MD use can't be used`.

## Status
IN PROGRESS: the dispatch and the tables built; handlers 34, 44, 56, 70 built; the rest to read.
