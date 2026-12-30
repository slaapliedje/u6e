# u6_front_end.md: what Ultima VI's opening program shows, and where

Games: U6 only. The opening, the title menu, the acknowledgements, a character's creation or transfer and the
gargoyles' scene are one DOS program, U.EXE. This page is how it looks and what it does; the texts themselves
stay in the user's file.

> Provenance
> - Derived from : the DOS program U.EXE (not packed), read for its behaviour, and photographs of it running
>   (DOSBox-X, 320x200, 256 colours, 386 at 6000 cycles) of every page, 2026-12-30.
> - Replaces     : what intro_sequence.md and chargen_authentic.md say about places, pages and keys (they came
>   from nuvie). Those two stay for the art's numbers and the text's extraction.
> - Confidence   : confirmed (code and pictures agree), unless a line says otherwise.
> - Last updated : 2026-12-30

Coordinates are screen pixels, origin top left. A shape is placed by its hotspot, which is its top left corner
for nearly all of them (shapes.md).

## 1. Printing text

The font is U6.SET (fonts.md), a line is 8 pixels high, each letter has its own width. Text goes into a window
`left..right` (both on it; the captions' is 304 wide). For each line:

1. Take letters while the width taken, this letter included, stays under `right - left`. A line break in the
   text ends the line. Otherwise the line ends at the last blank passed, and the blanks after it are skipped.
2. `room = right - left + 1`, `w` = the line's width without the closing blank.
3. Place it: **left**; **right** (`x = right - w + 1`); **centred** (`x += (room - w + 1) / 2`); or
   **justified**: a line that ends its paragraph (a line break or the end) stands at the left; in any other,
   `slack = room - w` is shared by the blanks, `slack / n` pixels each and one more for the first `slack % n`.

Speech marks: the text's `"` is the opening mark, and a closing one (letter 0x7F) is filled in where the text
has `%c`. `%s` is the new character's name.

## 2. Captions

A caption is a parchment (BLOCKS.SHP) with a text window on it. Ink 0x3E (dark red), paper 0x31. Parchments:
0 = 251x25, 1 = 320x35, 2 = 320x48, 3 = 320x77. C = centred, J = justified. The window is laid on the parchment whole, in
paper, before the text: 304 wide (or as given), 8, 16, 24, 32, 40, 48 or 56 high (the text's lines, or one or two more).

| Page | Parchment, place | Text at | |
|---|---|---|---|
| "Upon your world..." | 1 at (1,159) | (8,169) | C (305 wide) |
| "You have traded..." | 2 at (1,152) | (8,160) | J |
| "Outside, a chill wind..." | 0 at (33,157) | (40,165) | C (235 wide) |
| "...and in moments..." | 1 at (0,152) | (8,166) | C |
| "Tongues of lightning...", "In a cataclysm..." | 1 at (1,152) | (8,162) | J |
| "Lightning among the stones!" | 1 at (1,152) | (8,162) | C |
| "You bolt from your house..." | 2 at (1,152) | (8,164) | J |
| "Near the stones..." | 2 at (1,12) | (8,20) | J |
| "Wondering, you pick it up...." | 0 at (33,30) | (40,38) | C (235) |
| "...and from the heart..." | 1 at (1,160) | (8,170) | J |
| "Exultant memories..." | 2 at (1,152) | (8,160) | J |
| "But your joy..." | 2 at (1,152) | (8,160) | C |
| "Abruptly, the portal..." | 1 at (1,160) | (8,170) | J |
| "Desperation makes..." | 1 at (1,160) | (8,174) | C |
| "Welcome, O Seeker!" | 1 at (1,160) | (8,174) | C |
| "A lonely stroll...", "A woman's voice..." | 2 at (1,152) | (8,164) | J |
| the gypsy's two welcomes (two paragraphs each) | 3 at (1,124) | (8,143) | J |
| the 28 questions | 3 at (1,124) | (8,133) | J |
| "The path of the Avatar..." | 3 at (1,124) | (8,140) | J |
| "As you drink...", "You wake...", "The sagas..." | 2 at (1,152) | (8,160) | J |
| "Finally, tempered..." | 2 at (1,152) | (8,164) | J |
| gargoyles 1, 2, 14, 15, 16, 17, 20 | 2 at (1,152) | (8,160) | J |
| gargoyles 4, 7, 8 | 2 at (1,152) | (8,164) | J |
| gargoyles 3, 19 ("...but") | 0 at (33,157) | (40,165), (41,165) | C (235) |
| gargoyles 5, 6, 9, 18 | 1 at (1,160) | (8,170) | C |
| gargoyles 10..13, on black | 1 at (1,80) | (8,94) | C |

(gargoyles n = the n-th page of that scene.) A page waits for a key or a click for as long as it takes; nothing
turns by itself.

## 3. Fades

A fade changes only the colours that the faded part of the screen uses, each from (or to) one colour, black
unless said: all of them travel in a straight line and arrive together, in as many frames as the largest
difference has steps (63 of 64 at most), so about 0.9 s at the VGA's 70 frames. The rest of the screen keeps its
colours: the logo stays lit while the parchment below it goes.

## 4. The story

The start plays it once; Esc ends all of it at any point, any other key or a click turns the page or ends the
motion that is running. A **digit** is no page turn: it sets the television to channel `digit mod 7` (from the
living room on; harmless later). Song: BOOTUP.

1. **Two logos** (INTRO_1 69, 70): fade in, 50 frames, fade out.
2. **The living room**, faded in with no parchment; the television runs. After about 2 s the first page comes,
   then the second. The clock on the shelf shows **the computer's own time**, 12 hours, no leading nought.
3. **The pan**, with "Outside..." already up and staying put: the room 1 to 1 to the left, 320 pixels in about
   5 s, the Avatar and chair (13, at y 63) twice as fast; from s = 135 on, the field (15) behind the second half's
   window, at `x = 77 + (320 - s) + (s - 135) * 10/36`, y 0: it moves a little slower than the wall.
   The television, the finger and the clock go with the room (the finger with the chair). Then a key.
4. **The storm** follows at once, no fade: the window (28, its glass 26 at (57,0)) with clouds, trees and
   rain; "...and in moments" comes after some 40 frames (2.5 s), then two more pages. The big bolt stands from
   "In a cataclysm" until half way through the pan. The key after it starts the pan (320 pixels, about 4.5 s)
   under "Lightning among the stones!"; the window goes, the doorway's two leaves (24, 25) come from the right
   and stand at 0 and 253. A key; the parchment goes and the leaves part, 76 pixels each. "You bolt..." stands
   over the wood. A key, fade out.
5. **The stones** (INTRO_3 0), faded in; "Near the stones" at the **top** after a moment. A key: "Wondering" and
   the hand (1) rises at x 189 from y 199 to 84 (2 s), the stone (3, at (150,100)) drawn over it. A key.
6. **The gate**: at once the scene is INTRO_3 5 with its ground piece (4, at (94,102)); the hand still stands,
   and the gate (2, x 124) rises behind the ground from 101 to 6, seen only above row 102, under "...and from
   the heart". Then the hand goes down again, to 204 (1 s). A key.
7. The scene moves up 63 pixels (1 s) while the hand with the orb (6, x 155) comes up twice as far, to y 74;
   black below (from row 199 - s while it moves, from row 135 once it stands). No parchment meanwhile. "Exultant memories", a key, and all of it goes back.
8. "But your joy" with the gate still; "Abruptly" with the gate trembling (x + 0..1, y 5 + 0..1); "Desperation"
   with y 5 + 0..3 and colour 0x19 black. No parchment while the Avatar (7..26, at x -2) walks in: 59 steps, one
   pixel up each, a new picture every third (2.5 s); the last at y -42. The Avatar then vanishes pixel by
   pixel in an irregular order (about 3 s). The gate sinks from 5 to 101, no longer trembling.
9. The stones (0) with the stone (3) lying there again, **until a key**. Fade out.

All through the stones and the gate the gate's reds (colours 144..159) turn one place every second tick of the PC's
18.2 Hz clock (0.11 s).

## 5. The title menu

- Logo TITLES 0 at (19,0); then TITLES 1 ("The False Prophet") at (59,47); then the menu MAINMENU 0 at (49,83).
  They come one after the other: the logo fades in, the second line appears pixel by pixel in an irregular
  order (about a second), the menu fades in. Logo and second line then stay through the acknowledgements, the
  creation's parchment and the transfer; only what is below them fades out and in. After the scenes that take
  the whole screen they come again.
- The five lines answer at x 58..262, y 87..107, 108..127, 128..148, 149..168, 169..193. Their colours are the
  entries 14, 33, 34, 35, 36; the line d away from the lit one takes the colour entry d of that list had.
- Keys: up and down (they stop at the ends), Enter, and I, C, T, A, J at once. **1 to 9, 0, - and =** play the
  songs ULTIMA, BOOTUP, INTRO, CREATE, FOREST, HORNPIPE, ENGAGE, STONES, DUNGEON, BRIT, GARGOYLE, END.
  **Ctrl-Q** leaves for DOS. Nothing else does anything.
- A pointer that moves onto a line lights it; a button starts the line lit. The menu always opens with
  Introduction lit.
- The pointer here and in the creation is INTRO.PTR's first (10x14, hotspot (1,1)), not the game's.

## 6. Acknowledgements

VELLUM1 0 at (18,80), without its last column (it ends at x 300). On these pages its inside is cleared in paper down to y 191.
The header's two lines centred in 28..292 from y 89, in 0x3D; a one-pixel line in 0x3D under
them at y 106; the text centred from y 111 (112 on the first page), 8 pixels a line, blank lines and all: headings
in colour 12, names in 0x3D. Four pages, a key each.

## 7. Creating a character

Song CREATE from the parchment on.

**Name.** VELLUM1 0 at (18,80), the text window 44..276 from y 103, in 0x3D: the question, centred. The name is typed on
the second line after it (y 119), from x 53, with an underscore after it that blinks (20 frames on, 20
off). Letters, digits, space `' , - .`, 13 at most; Backspace and the left arrow take one away. Nothing
else types: no letter wheel. Enter with a name goes on; **Enter with none, or Esc, ends the creation.**

**Sex.** The name moves to the middle, and below it (y 135) stands the second question, centred; the answer goes
at x 157, y 151, again with the underscore. M or F answers at once; another letter is not taken. Enter or
Esc go **back to the name**, which must be typed again.

**Face.** A fresh parchment inside (paper 0x31 from (28,87) to (292,189)): the name centred at y 89, a line in 0x3D at
y 98, four buttons (VELLUM1): New Sex (3) at (94,112), New Portrait (18) at (62,129), Continue (16) at (86,146),
ESC-Abort (4) at (80,163), and the face (MONTAGE, women 0..5, men 6..11) at (195,118), cut
to rows 118..173, its transparent colour black. A click on a button, or S, P,
C, and A or Esc for the last. Nothing is lit, and the arrows and Enter do nothing. New Portrait goes round the six.

**The wood.** All fades out. WOODS under colours 4, faded in at its left end with no parchment; "Welcome, O
Seeker!"; a key; the parchment goes and the wood moves 191 pixels to the left (some 3 s) to the wagon; two pages.
Fade out.

**The gypsy.** Colours 5, GYPSY 0 at (0,-20). Order of drawing: the scene; the arm; what is in the lifted bottle, the
hand (with the bottle); the other bottles, each its liquid and then its glass; the jar's contents; the jar
(16) at (142,56); the stream. The jar's contents are noise: every pixel of x 147..172, y 107 - 4n..107 (n = bottles
poured so far) is drawn anew each frame from the colours poured, and the jar's glass goes over it. Two welcomes, then
seven questions. The buttons A (7) at (279,174) and B (8) at (296,174) stand from the first question on. **Only A,
B or a click on them answers.** The pointer shows from the first question to the last answer. While she pours, the
question and the buttons stand as they are.

The pour is 16 poses (0 = nothing lifted), 1..8 there and 8..15 back, 0.17 s each at 6000 cycles, of which some are left
out:

| the bottle holds | poses shown | the stream runs in |
|---|---|---|
| 3 | 1 2 3 4 5, 12 13 14 15 | 5 |
| 2 | 1 .. 6, 11 .. 15 | 6 |
| 1 | 1 .. 8, 11 .. 15 | 8 |

The bottle's level falls at pose 11, the jar rises when the stream starts.

**The end.** "The path of the Avatar", then a fade out. Colours 6: noise in x 116..203, y 35..127 from the seven
colours poured, over it the flask close by (GYPSY 198), faded in under "As you drink". A key: the parchment
goes, and all colours travel to **sky blue** (0x75) instead of black. The figure over the hills (199) fades in from that
blue, alone for 2 s, then its three pages. Fade to black. Then the gargoyles' scene, unless it was watched from the menu
since the program started, and the game.

(DOS refuses to create a character over a game in progress. We do not: transfer_saves.md §4.)

## 8. Transfer a Character

1. VELLUM1 0 at (18,80); the title centred at y 89 with the line at y 98, in 0x3D; the prompt centred from y 121. One
   button a drive, A to K (VELLUM1 5..15), at x 31 + 17i, y 174, and ESC-Abort (4) at (221,174).
2. No character there: a buzz, and the notice in the prompt's place, buttons gone. A key: back to the menu.
3. The two characters side by side: "Ultima IV" or "Ultima V" at x 83 and "Ultima VI" at x 164, y 89; the line at y 98;
   the nine labels from y 101 ending at x 77, 8 pixels a line, all in 0x3D; the old values at x 83 in colour 2, the
   new at x 164 in colour 9. Buttons at y 174: New Name (2) x 28, New Sex (3) x 95, Continue (16) x 154, ESC-Abort (4) x
   221. N types a new name in its place, in colour 0.
4. Continue leads to the face page of §7, with Transfer (1) at (86,146) in Continue's place, T its key. Abort there
   comes back to 3; abort at 3 comes back to 1. After it, as after a creation, the gargoyles' scene (unless it was watched
   from the menu) and the game.

## 9. The gargoyles' scene

The menu's Introduction, and the end of a creation. Song INTRO. INTRO.SHP under colours 7; art and pages as in
chargen_authentic.md §1B.1. What moves:

- **Stars.** STARPOS.DAT holds 200 stars: 200 words x, 200 words y, 200 words colour. A few (1 to 5) are white
  (15) for one tick of the 18.2 Hz clock, wherever nothing stands before them, then as before; every 20th tick
  another few, seven further on in a list shuffled once.
- **The gate's rings** (colours 232..239) turn one place every second tick, all through.
- **The hordes come** in straight lines, all four coordinates together: left (3) from (-84,109) to (-8,77), right
  (4) from (320,200) to (182,79). From then on they stand at (-8,77) and (182,79). For "steps forward" they are 4 lower.
- **The priest** (8, the head 11 at + (78,14)) walks from (214,141) to (144,30): y falls all the way, x until it
  is there, swinging by -3..+4 a frame down to y 60.
- **The sway**: two of three frames each horde moves a pixel, and turns at 2 either side. After the bolt they also
  jump (each frame 3..6 lower than their place) and sway by 3.
- **"You close your eyes"**: the gate (7, x 120) rises from 134 to 58 behind everything but the sky. Then the whole
  screen turns black pixel by pixel in an irregular order; the four black pages fade in and out; and the scene
  comes back the same way.
- It sways like that for a second or two, then the priest's head changes (10). A second later, "Silent red light".
- **The priest falls** from 30 to 141, tottering -3..+5 a frame.
- **The friends** (Dupre 0, Shamino 2, Iolo 1) come in straight lines, together: from (-32,122), (68,122), (168,202) to
  (99,40), (183,53), (240,62). Then "Friendly faces".
- The rope goes. The friends go to (18,142), (18,142), (118,122) and the Avatar (9) from (49,68) to (49,138), together.
- "The gate wanes" stands while it sinks from 58 to 134. "...but not", "From the mob's vanguard". After the last page the
  hordes go on for a second or two. Fade out.
- Whenever the gate stands behind the Avatar, nine pixels between (87,85) and (89,88) are painted 0xAD: a hole in the Avatar's picture.
