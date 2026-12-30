# Rules: Ultima VI's main screen (where everything stands)

Games: U6 (SE: se_screen.md, MD: md_screen.md)
Implemented by: render/gamedemo.c (screen_layout, draw_border_tiles, draw_sky, draw_party_roster, draw_panel_buttons, draw_command_bar, draw_status)
Tracked in: /docs/INDEX.md

> Provenance
> - Derived from : GAME.EXE 4.5 running in DOSBox-X (320x200, 256 colours; every place below read from the pixels: tiles matched
>                  against the user's tile files, words against U6.CH) and its code (image offsets given)
> - References   : none (until 2026-12-29 this screen followed nuvie, which places most of it differently)
> - Tools        : DOSBox-X + Xvfb, a tile and a letter recogniser over the screenshots, objdump
> - Validated by  : our picture beside DOS's at the same moment, pixel by pixel
> - Confidence   : confirmed; "probable" where noted
> - Last updated : 2026-12-29

## 1. The colours
Paper: palette 0x31 (255,247,195). All writing (panel, scroll, date line, displays): palette **0x48 (130,0,0)**, dark red. Hit
points: 0x0c (red) under 10, 0x0a (green) when poisoned. (DS:0x2a54, 0x2a56, 0x2a4a, 0x2a4c.)

## 2. The map
11 x 11 cells from (0,0): the Avatar's cell is (80,80). The frayed border tiles (432-439) stand on the outer cells, also from
(0,0), and hide their outer halves: 8..167 shows each way. The date line covers the last rows.

## 3. The date line
`%2d-%02d-%04d Wind:%s` (month, day, year, wind) from (16,168): a one-figure month leaves (16,168) empty (0x3a1c).

## 4. The panel, x 176-311, y 6-103 (cleared before each drawing, 0xd267)
**The sky strip** (0x29255): drawn into a 144 x 20 picture over paper, of which rows 4-19 and x 0-135 show at (176,6). In it, in
this order: the sun or eclipse (x 8 (19 - hour), y table[19 - hour], hours 5-19), the moons (x 8 pos, y table[pos], pos 0-14),
then the hills, tiles 352-360 at x 16 i, y 4, **over them**. table = 10 7 5 3 2 1 0 0 0 1 2 3 5 7 10: near noon the top rows of
the sun are cut off. Underground (levels 1-4): tiles 372, seven of 373, 374 at x 0, 16 .. 112, 128, y 4.

**The party list** (0xd25c), five rows from the first shown, row k:
- the figure at (176, 24 + 16k): the member's kind, *facing south and standing* whatever it does (§4a), over paper;
- the hit points `%3d` from (288, 24 + 16k), so ending at x 311;
- the name from (200, 32 + 16k).
- The arrows, characters 0x18 and 0x19, at (168,24) when rows are above and (168,96) when below.

**§4a the figure's frame** (0x9533 with direction 4): kinds 221, 252, 354, 359, 388: 2; 342, 346, 348-351, 358, 361, 367-372, 392,
413, 426 and up: 4; 362: 31; 424: 19; 363: 7; 376-387, 409, 410: 9; others 0.

**The status display and the inventory**: the name centred in 17 columns at y 8. The buttons at y 88: previous (192-16 = 176), the party
(192), inventory/portrait (208), next (224); on the inventory the combat mode's button (tile 391) at 240 for a companion, and the
mode's word at y 96 from x 256 + 8 ((8 - length) / 2), **the leader's `COMMAND` too** (0xd40c). `E:` at (176,80), `I:` at (256,80).

A stack's count (0x52bd) stands on its tile in 3 x 5 figures of the writing's colour, no box, rows 11-15: one figure at x 7, two at
4 and 9, three at 3, 7, 11, four at 1, 5, 9, 13; none from 10000 on. A key (kind 64) shows its number as a letter at x 7 (0x5371):
figure 10 (`A`) for quality 1 and so on. (SE and MD draw their counts the same way.) The arrows of a longer pack at (240,32) and (240,72).

**§4b L)ook at a creature with a face or readied things**: the displays' part cleared, no sky; the face (56 x 64, no frame) at (216,24), or
(248,24) with the figure at (192,40) and its places beside it; the name in the 17 columns at y 88; the scroll goes on
(`>Look-Thou dost see Shamino`), no next prompt yet; the typing ankh at (176,96) until a key.

## 5. The command icons
Tiles 400-408 at x 8 + 16 i, y **176**; the tenth, at x 152: tile **414** (crossed swords) at peace, **415** (a sheathed sword on
blue) in combat (0x1e97, 0x1ebb).

## 6. The scroll's lines
Every message ends its line: a blow, a wound, a death each stand on a line of their own, and a creature's name begins with a
capital there (the formats begin with a mark for it: `Gargoyle grazed.`). Each command gets its own prompt, two passed turns
two `Pass!`. T)alk with no one there: `nothing!`. (message_scroll.md has the rest.)

## 7. The pointer
U6MCGA.PTR holds ten: 0 the plain arrow, 1 a small cross, 2..9 arrows to N, NE, E, SE, S, SW, W, NW. Which one stands (0x483b, 0x46a9):
- **Over the map** (x and y 8..167): the cross while a command waits for its target. Else the way a step there would go, from the leader's cell, whose
  middle is c = (88,88): within 24 pixels of c both ways, by the ring of cells around his own (dx < -8, -8..7, >= 8, the same for dy), the cross over himself.
  Further away: straight (N, E, S, W) if one distance is at least twice the other (whole numbers: `big / small >= 2`), else the diagonal.
- **Elsewhere**: the cross while a command waits, else the plain arrow.
The front end has its own (INTRO.PTR's first, u6_front_end.md §5).
