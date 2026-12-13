# Martian Dreams: the game screen (frame, map window, panels, levers)

Games: Martian Dreams. Like SE (rules/se_screen.md), MD draws one picture for the frame and puts the map, the
panels and the text in its boxes. The map window, the scroll and the conversation window sit where SE's do;
the panel, the sky, the faces and the command levers are MD's own.
Implemented by: /tools mkworld.c (MDSCREEN.LZC as MD's background; the sky and levers resident; the portrait
frame, backdrops and paper dolls in the picture library), /render gamedemo.c (the framed-screen paths SE and MD
share, and MD's party list, status page, inventory, sky, levers and faces).

> Provenance
> - Derived from : the user's own DOS Martian Dreams, run in DOSBox-X (an installed copy in the scratch area,
>   never the original folder): screenshots of the game screen, the party list, the status page, the inventory,
>   Look, and conversations with Spector and Nellie Bly; GAME.EXE read for the drawing routines (the party list,
>   the HP colours, the status page, the inventory and its readied places and pack grid, the weights, the face
>   routine and its backdrop table, the sky, the levers); MDSCREEN.LZC, MDBACK.LZC and MDINV.LZC decoded with our
>   own LZC and shape decoders and compared with the screenshots pixel by pixel.
> - References   : none beyond our own SE work.
> - Tools        : DOSBox-X + Xvfb + xdotool; our u6lzc/u6shape decoders; scratch pixel-diff scripts; our
>   disassembly notes (kept outside this repository).
> - Validated by  : our Falcon frame (the first-frame pixel dump) against the DOS screenshots, pixel by pixel: the
>   party list, the status page, the inventory, a conversation's opening and the talk prompt with its lever down.
>   Outside the map window they differ only where the saves differ (the DOS save went through character creation:
>   HP 30, level 1; ours is the game's template: HP 126, level 4), in the pocket watch's hands (the time) and where
>   DOS's mouse pointer sits. The map window differs only in animated tiles and moving people.
> - Confidence   : confirmed for what those screens show; probable for what was only read (the sky's other hours,
>   the dream world, the other combat modes, the face rules for other actors)
> - Last updated : 2026-12-09

## 1. The pictures
- **MDSCREEN.LZC** item 0: one shape, 320x200, the whole frame: the map's border with the sky window at the top,
  the two boxes on the right, the lever bar at the bottom. **Index 255 is see-through**: DOS draws the frame over
  a black screen, so 255 shows black until something is drawn there (the map window, the panel boxes, thin lines
  round the edges). Checked: with 255 as black the frame matches the DOS screen everywhere the game draws nothing
  over it.
- MDSCREEN item 1: one shape, 128x118: the portrait frame with its name plate (§5).
- MDSCREEN item 2: four shapes: 0 and 1 (12x24) a command lever pulled down and up; 2 and 3 (302x11) the sky,
  midnight to noon and noon to midnight (§3).
- **MDBACK.LZC**: 8 items, one 76x83 shape each, the scenery behind a face (§5). Their 255s are see-through.
- **MDINV.LZC**: the paper dolls, 23x28, one per item (item 13 holds 6 shapes, 21x28; DOS draws shape 0). Every
  doll's **hot spot is (9,0)**: a doll drawn "at (x,y)" has its top-left corner at (x - 9, y). Every other picture
  here has its hot spot at (0,0).
- **MDFACES.LZC**: the faces (portraits.md); item N is actor N's face. Index 255 is see-through, inside and
  outside the oval, so the backdrop shows through (§5).
- The game's text: SYSTEM.LZC item 3, 8x8 glyphs in 8-px cells, as SE.

## 2. The map window
As SE's: 11x11 tiles on the 16-px grid from (0,0); visible **x 8-167, y 16-159**; around it the frame's own
pixels, and a 1-px black line (the frame's 255s) at x 7, x 168 and y 160.

### 2a. Outlined things (the view builder 0x1eea8, 0x1f447; the VGA library SYSTEM.LZC item 0, entry +0x42)
The view builder gives a thing in view a drawing mode from its status byte (DS:0x3266), each later test
overriding an earlier one:
- status 0x02 (invisible): mode 2, colour 12;
- status 0x01 while the acting member (DS:0x4ea4 at DS:0x167a) has count B (the high nibble of the first byte of
  its berry counts, DS:0x16b0: md_use.md §3af, the berry of "sensitivity to the feelings of objects") above 0:
  mode 3, colour 9;
- an actor (0-255) with status 0x04 (charmed): mode 1, colour 11.

The mode is kept in the tile word's top bits (0x800 mode 1, 0x1000 mode 2, 0x1800 mode 3; the tile itself is the
low 11 bits). A tile with a mode is drawn as an outline: each of its pixels of colour 0 (the black edging of the
shapes) is drawn in the mode's colour, and every other pixel, its transparent ones included, is left as it was, so
what lies under it shows through. A tile drawn in two halves (double width or height) has the mode on both.

Before the modes, an invisible thing is left out of the view altogether unless it is an actor of the party (actor
flag 0x80) or the acting member has count C (the low nibble of the second byte, the berry of "sense of your spatial
location") above 0. 41 bridge pieces (195) start invisible, so a bridge can be there unseen.

The same drawing, mode 2, is the obelisk's flash before a dream teleporter (md_dream.md §4a); there the outlined
copy is added on top of the obelisk (it is no Background tile, tileflags3 0x20), so its edges turn red.

As built (2026-12-11): the invisible bit is kept with each thing from the save (the engine's `owned` byte, bit 1)
and each actor's invisibility, freezing and charm from the engine's own flags. The outline is lit like the cell.
Seen in a Falcon picture (the Avatar charmed in its seat, an invisible crate with berry C). Test hooks: `MD
invisible thing hidden`, `MD berry C shows it red`, `MD berry B blue`, `MD charmed cyan`, `MD obelisk flash`, `MD
look skips the invisible`.

## 3. The sky (the top border's window, x 32-143, y 2-12)
Read from GAME.EXE (0xf39a), drawn each time the clock moves:
- party on level 2 or 3: the window filled with palette 7;
- party on another level below the surface: filled with black;
- on the surface: the strip MDSCREEN item 2 shape 2 (hours 0-11) or 3 (hours 12-23), from its column
  16 x (hour mod 12) + 4 x (minute / 15) (whole division), 112 columns: the strip moves 4 px each quarter hour.

## 4. The right panels
Two boxes, both filled with palette 220 (the panel's colour, DS:0x81c): the **top box x 184-311, y 2-119**, and
the **scroll x 184-311, y 128-195**. Their text cells are 8 px square; the top box's text from (184,8),
the scroll's from (184,128), 8 rows.

Each view of the top box first fills it and draws two corner tiles over the frame's top edge: 0x124 at (184,0) and
0x125 at (296,0).

- **Party list** (GAME.EXE 0x2080d): at most **5** members, rows **24 px** apart. Member k:
  - the figure: tile 0x110 at (192, 8 + 24k), and over it the member's kind facing south: base tile of its obj_n,
    plus 8 for obj_n 0x157-0x166 (the people), else plus 0 (GAME.EXE 0x1b153 with direction 4);
  - the berry icons after it, at y 8 + 24k: the first kind (status 0x16b0 low nibble) tile 0x120 at x 208; the
    second and third at x 224, both kinds the one tile 0x121 then 0x122 over it, else whichever is eaten
    (0x121 or 0x122) over tile 0x110;
  - the name in text row 3k, column 9 - length/2 (whole division);
  - the HP in text row 3k + 1, column 12, in 3 places.
  Checked against DOS: the Avatar's and Spector's names at x 232, Nellie Bly's at 216, the HP's last digit
  ending at x 303.
- **The HP's colour** (GAME.EXE 0x20773; the colour table DS:0x810): poisoned palette 4; else freezing 15; else
  under 10 HP 12; else gasping for air 9; else (not the Avatar) status-2 flag 0x80 1; else black. GAME.EXE also
  tests paralysis (13) first, but every later branch overwrites the colour, so it never shows. SLIP (intent
  built, the user's call 2026-12-11; md_deviations.md slip 25): the engine shows paralysis in 13 before the
  other tests. DOS branch: never shown.
- **Status page** (GAME.EXE 0x20b61): the name centred on text row 0 (column (17 - length)/2); the face routine's
  picture with x 185, y 16 (§5: the backdrop at (186,18), the face at (185,18)); from column 10, rows 1-8:
  `STR:`, `DEX:`, `INT:` (values in column 14), `HP:` and the HP in 3 places coloured as in the list, `HM:` and the
  maximum in 3, `Lev:` in 2, `Exper:`, and the experience in 4 places after two spaces. The strength's colour:
  gasping 9, else berry 1 eaten 13, else flag 0x80 1, else black; dexterity and intelligence: gasping 9, else flag
  0x80 1 (intelligence: not for the Avatar), else black. The buttons at y 102: tile 0x11a (previous member, not for
  the first) at x 184, 0x117 (party) at 200, 0x119 (inventory) at 216, 0x11b (next, not for the last) at 232.
  Seen in DOS: the Avatar with STR, DEX and INT 15, HP 30, HM 54, level 1, 50 experience.
- **Inventory** (GAME.EXE 0x2195d, 0x21137, 0x215a4):
  - the name centred on text row 0 (column (17 - length)/2);
  - the doll (GAME.EXE 0xfa0b, called with x 200, y 32): tiles 0x113, 0x114 (x + 16), 0x115 (y + 16), 0x116
    (both) at (200,32), and over them the MDINV picture drawn at (x + 13, y + 2) = (213,34) by its hot spot, so its
    top-left corner is at (204,34): for obj_n 0x126 item 1, 0x127 item 2, 0x156-0x166 item obj_n - 0x156,
    anything else 17;
  - the readied places, each an empty ring (tile 0x111) or the readied thing over tile 0x110, at these places by
    MD's ready slot: 0 (208,16), 1 (184,24), 2 (184,40), 3 (184,56), 4 (232,24), 5 (232,40), 6 (232,56),
    7 (208,64); a slot a two-handed weapon blocks shows tile 0x112;
  - the pack: the member's own figure (as the party list's) over tile 0x110 at (272,16), and the 4x4 grid of rings
    from (248,32), 16 px apart; a pack thing its tile over 0x110; more than 16 scroll by rows of 4;
  - the weights: `E:` text row 9, `I:` row 10, column 0; the numbers from column 2 as `n/ms`: E the readied things
    over the effective strength, I the readied things and the pack over twice it, each in stones rounded as SE's
    (tenths half up, 0.1-0.9 shows 1);
  - the buttons at y 102: 0x11a (previous) at 184 if not the first, 0x117 (party) at 200, 0x118 (portrait) at 216,
    0x11b (next) at 232 if not the last, and the combat mode box: 0x11c (for the Avatar, or a member with flag 0x80)
    or 0x11d at 248, 0x11e at 264 and 280, 0x11f at 296, and the mode's word over it (GAME.EXE 0x20ad0) at text
    column 10, row 12 (264,104), not centred, its row's cells painted in the panel's colour to the box's edge
    (x 303; seen with `CMND`). The word comes from the member's combat mode (its worktype; the table DS:0x1a88 +
    2 x mode): 2 `CMND`, 4 `RANGE`, 6 `WILD`, 7 `FLEE`, 8 `ATTK`, 3 and 5 nothing. A member other than the Avatar
    with status-2 flag 0x80 (an egg's creature, a battle frenzy: md_combat.md) shows `WILD` whatever its mode.
    A click on the box (a member other than the Avatar, GAME.EXE 0x23b2c, read 2026-12-12) steps the mode: one
    up; above 8 it is 2, 3 becomes 4 and 5 becomes 7. So `CMND`, `RANGE`, `FLEE`, `ATTK` and round, as SE's
    (se_screen.md); `WILD` (6) is never reached by the button. Until 2026-12-12 ours stepped U6's way, one up
    from 2 to 8, through the two blank modes and `WILD` (found by the bot, which could not set its members' modes).
    MDUSE self-test: `MD mode cycle`.
  - a thing whose tile is an animated slot (ANIMDATA) shows its frame of the moment: DOS animates by rewriting the
    slot in the tile set, so the panel draws whatever the slot holds. The pocket watch (obj 98, tile 616) is one:
    its slot is blank in the tile files and shows frames 416-423, the hands moving.
- **The scroll**: the leader's name and `>`, then the cursor, after the last line (message_scroll.md).

Palettes 7 replace these tiles when the panel's colour is 7 (DOS never sets that in the game; not built).

## 5. Conversations and faces
The talk fills the map window as in SE: the window filled with palette 220, text from x 16, rows 8 px apart from
y 24, 16 rows of 18 columns. The text is black; a keyword (`@` in the script) is palette 4; `You say:` and the word
typed are palette 1. The top box holds:
- MDSCREEN item 1 at (184,2) (not in the dream world);
- the face routine (GAME.EXE 0xf548) with x 209, y 8: the backdrop at (x + 1, y + 2) = (210,10), the face at
  (x, y + 2) = (209,10);
- the name on the plate: text row 12, column (14 - length)/2 + 1, as SE's.

**The face** for actor a (GAME.EXE 0xf548): an actor from 0xbf up has none (the routine returns; a later branch for
object 0x179, face 0x1d, can never be reached); actors 10-15 use 0x51; actor 0 or 1 is the Avatar, 0 or 1 by the
Avatar's sex (DS:0x16a8, kept in the save's objlist at 0x1d27: 1 female → 0); actor 6 with talk flag 0x02
(DS:0x6ec6 + actor) → 0x16; any actor with status-2 flag 0x01 → 0x72 (0x73 for a female Avatar), but nothing in
GAME.EXE sets that flag, so it never shows (not built); actor 0x21 without talk flag 0x04 → 0x61; any other
actor N → N. In a conversation (not the obelisks' dream) actor 0x67 without talk flag 0x04 shows face 0x6d.
That number chooses the backdrop; the picture then maps: 0x15,
0x47-0x4a and 0x4e → 0x14; 0x4b-0x4d → 0x16; 0x1e → 0x18; 0x46 → 0x40; 0x50-0x57 → 0x2a-0x31; 0x5e → 6; 0x68,
0x77, 0x78 → 0x67; 0x69 → 0x19; 0x6d → 2.

**The backdrop** (GAME.EXE 0xf4fb): in the dream world 0; else for faces up to 0x79 a table of 4-bit entries
(DS:0xaf4, two to a byte, the even face in the high nibble); a face past 0x79 a random 0-6. The table, faces 0-0x79:
2 2 1 7 5 0 0 0 0 0 0 0 0 0 0 0 · 5 6 2 7 0 0 0 0 5 5 4 5 7 0 0 0 · 5 3 2 5 4 5 1 5 1 7 3 7 4 5 3 2 ·
2 4 5 3 2 1 4 2 1 3 6 6 6 1 2 0 · 6 7 2 3 1 5 6 0 0 0 0 0 0 0 0 0 · 3 7 4 5 3 2 2 4 7 5 7 3 5 0 1 2 ·
5 1 0 2 6 5 6 1 4 5 4 6 3 1 0 0 · 2 4 7 7 0 6 5 0 0 0. DOS draws a face once when it opens, so a face past 0x79
keeps the backdrop it was drawn with while it stays open.

## 6. The command levers
Eight levers in the bar, in 18-px cells from x 16: attack, talk, look, get, drop, move, use, combat. A lever's
picture is at (21 + 18k, 169): MDSCREEN item 2 shape 1 up (as the frame shows them), shape 0 pulled down. A
command chosen pulls its lever down while it waits for its target and puts it back after (GAME.EXE 0x14217,
0x14404, 0x23dae). A click in a cell picks that command: (mouse x - 16) / 18.

## Test hooks
- The first-frame pixel dump (SHOT.REQ) of the Falcon build, with SHOTVIEW.REQ (`s` the status page, `i` the
  inventory, `v` and a letter a command waiting) or TALKTEST.REQ (an actor to talk to), against the DOS
  screenshots in the scratch area. The start needs SAVE.000 staged, as `make check-md-use` does, or the packs are
  empty.
- `make check-md-use`: `MD screen face numbers`, `face pictures`, `backdrops`, `hp colour`, `dolls`, `levers`
  (and the clicks on them), `watch ticks`.

## Status
BUILT 2026-12-09 (checklist item 13g). Not built: status-2 flags 0x01 and 0x80 (nothing sets them yet), palette 7's
tiles (DOS never uses them). 2026-12-11: the dream's panel (colour 7, tiles 0x126-0x12e, actor 0's inventory only)
is md_dream.md §3. The leader is drawn from actor 1's own picture (MD has no fixed Avatar shape; before this the
engine drew no leader at all in MD).
