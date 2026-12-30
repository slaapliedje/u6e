# The ending cutscene (U6) — the Codex, the two kings and the lenses

Games: Ultima VI only (SE/MD have their own endings — later).
Implemented by: /render u6_end.h (`run_ending`, with u6_front.h's calls) and gamedemo.c (`fe_bind_end`),
/tools mkworld.c (the FES_END front-end section: assets + text extracted from the user's files),
dataformats/fepack.h (section id). Triggered by the vortex cube (docs/rules/usecode_use.md).

> Provenance
> - Derived from : since 2026-12-30 the DOS program END.EXE itself (§3, §4: read for its behaviour, and a recording of it running, DOSBox-X at
>   6000 cycles). Before that: READING the U6 script in Nuvie's `ultima.dat` (`u6/ending.lua`: the sprite
>   list, placements, clips, beats, music cues, fades and the elapsed-time wording) and the
>   reference's canvas/sprite primitives — to understand the choreography; re-expressed. The
>   user's own END.SHP (13 shapes, sizes via tools/shapedump), ENDPAL.LBM (ILBM CMAP) and
>   END.EXE (the narration as C strings) inspected for the asset facts below.
> - References   : docs/formats/shapes.md (SHP decoding, transparency), fonts.md (U6.SET),
>   docs/design/chargen_authentic.md (the same input-advanced scene model + U.EXE text rule),
>   memory_streaming.md (U6FE.PAK sections).
> - Tools        : build/shapedump, python on ENDPAL.LBM / END.EXE (string survey).
> - Validated by  : ENDING.REQ headless captures on emulated TT + the stock 4 MB Falcon (§6).
> - Confidence   : confirmed (code and pictures agree). On a TT every page has DOS's pixels, but for the stars.
> - Last updated : 2026-12-30

## 0. Clean-room rules for this scene

- **The narration is Origin's text.** It lives ONLY in the user's own `END.EXE` as NUL-terminated
  C strings. mkworld extracts it at build time into the never-committed pack; nothing of it is in
  this repo. Below each page is identified by its opening words + length only (as
  chargen_authentic.md does). A closing quote is stored as `%c` (glyph 0x7F at display).
- **Structural location** (no copyrighted anchor): END.EXE holds a block of **thirty number
  words** ("zero" … "twenty-nine": a run of ≥20 consecutive short lowercase fragments with no
  spaces); the narration is the contiguous run of printable prose fragments that FOLLOWS it —
  **42 pre-wrapped lines** (15 pages, line counts 1,4,2,1,5,3,1,2,6,1,1,3,4,4,4) then the **3
  congratulation lines**, then a DOS quip we do not use. The number words are generic English
  (an engine fallback table exists); the 45 lines are the extracted text.
- The art (END.SHP) and palette (ENDPAL.LBM) are the user's files, packed into U6FE.PAK.

## 1. Assets

| asset | what | size |
|---|---|---|
| END.SHP 7 | the chamber of the Codex (background; its window hole at (106,0) is uncovered) | 320×200 |
| END.SHP 4 | the solid wall filling the window | 113×94 at (106,0) |
| END.SHP 0 | the see-through wall (its colour-0 pixels are transparent: the stars show) | 113×94 at (106,0) |
| END.SHP 1 / 2 | the Codex closed / open | 22×27 at (151,29) / 57×41 at (133,23) |
| END.SHP 3 | the red moongate | 82×138, rises from y=125 to −12 at x=9, later x=230; clipped to y<126 |
| END.SHP 8 | tableau A: Lord British + Nystul (left half), the gargoyles (right half) | 320×200 |
| END.SHP 9 | tableau B: the lenses raised (left half, later full width) | 320×200 |
| END.SHP 5 / 6 | the blue (concave) lens / the red (convex) lens on the floor | 36×52 at (73,87) / 24×54 at (218,87) |
| END.SHP 10 / 11 / 12 | the big / small / medium parchment scrolls | 318×65 / 318×35 / 318×48 |
| ENDPAL.LBM | the scene palette (ILBM CMAP, 256 × 8-bit RGB → 6-bit in the pack); entries 16..31 are the gate's red ramp that rotates | 768 B |

Music: `brit.m` as the scene opens, `gargoyle.m` when the second gate rises, `end.m` when the
book opens (the music manager's BRIT / GARGOYLE / END songs).

## 2. Pack section FES_END (U6FE.PAK, dataformats/fepack.h)

`[768 pal (6-bit)][48+256 ST 16 + LUT][u8 nsh=13] + nsh × [u16 w][u16 h][w×h]` (shape 0 with
its index-0 pixels remapped to 255 = transparent) `+ [u8 nlines] + nlines × [u16 len][bytes]`
(the 45 END.EXE lines, `%c` kept) `+ [u8 nnum] + nnum × [u16 len][bytes]` (the 30 number words).
Resident machines bind it with the rest of the front-end; streamed machines (4 MB) load it on
demand when the ending starts, together with the front-end font and scroll sections. Absent or
unloadable → the engine's plain notice ("The Codex has vanished!" — our own words).

## 3. The picture

Back to front: the window's wall (4, or 0 when it is open, over black) at (106,0) with the book on it; the chamber (7), whose hole they fill; the gate (3), seen
down to row 125, in its half of the screen (left up to x 160, right from 160); from the gargoyles on the right half of 8, later of 9; the red lens (6) at (218,87)
until the king holds it (so it stands before the gargoyles); the left half of 8 with the blue lens (5) at (73,87), later the left half of 9; the parchment.

**Text** by u6_front_end.md §1, ink 0x3E on paper 0x31, the window 304 wide from x 8. END.EXE's strings are source splits: a page is all of its strings
one after the other.

| Page | Parchment, place | Text at | |
|---|---|---|---|
| 1, 4, 7, 10 | 11 at (0,160) | (8,174) | C |
| 2, 13, 14, 15 | 10 at (1,133) | (8,146) | J |
| 3, 6, 12 | 12 at (1,151) | (8,163) | J |
| 5, 9 | 10 at (1,133) | (8,142) | J |
| 8 | 11 at (0,152) | (8,162) | J |
| 11 | 11 at (0,152) | (8,162) | C |
| the congratulations | 10 at (1,68), on black | (8,77) | C |

**The stars**: 64, each with a colour of its own out of 224..239. Each tick of the 18.2 Hz clock each flies away from (56,47), the middle of the window: `(|dx| >> 4) + 1`
pixels across, the same down. One that leaves the window (113x94) comes again anywhere in it. They are drawn only where the picture has colour 0, that is in the open wall.

**The gate's reds** (16..31) turn one place every second tick, as long as there is a gate (until "Quickly you reach down").

## 4. The beats

Any key or button goes on (Esc is a key like the others). A key while a gate moves ends that: it is up, or gone, and the next page comes. Nothing stops the
window's changes, and keys pressed meanwhile do not count.

| # | what comes | page | music |
|---|---|---|---|
| 1 | all fades in with the page; the gate rises at x 9 from y 125 to -12, 137 pixels in 2 s | "A glowing portal" | BRIT |
| 2 | Lord British and Nystul (8, left) before the gate | "From its crimson depths" | |
| 3 | the gate sinks, and is gone | "Thou didst have just cause" | |
| 4, 5 | | "WHAT HAST THOU DONE", "You pick up the concave lens" | |
| 6 | they hold the lens (9, left). At once the wall opens on the stars pixel by pixel in an irregular order (7 s), then the closed book comes the same way (3 s) | "As Lord British holds the glass" | |
| 7 | | "Yet the book remains closed." | |
| 8 | the second gate rises at x 230 | "And waves of heat" | GARGOYLE |
| 9 | the king of the gargoyles (8, right) before it | "King Draxinusom" | |
| 10 | the gate sinks, and is gone | "Thy time hath come" | |
| 11, 12 | | "Quickly you reach down", "...and you press it" | |
| 13 | he holds the red lens (9, right) | "At your urging" | |
| 14 | the open book comes over the closed one (3 s) | "The ancient book opens" | END |
| 15 | | "...and when its wisdom" | |
| 16 | no page; the book goes (1.5 s), then the wall closes (8 s) | | |
| 17 | all fades out; on black the congratulations fade in | the congratulations | |

Then a key ends the game (DOS: back to the prompt; ours: the desktop).

**The congratulations**: `CONGRATULATIONS`, a line break, the "completed" string, "in ", then the years, months and days that are not 0, in words up to twenty-nine
("one year, two months," line break "and three days"; "zero days" if all are 0), a full stop, a line break, the "Report" string.

**The time** is counted by GAME.EXE (0x16ce) from 7-04-0161, each unit by itself. Two slips: a month too few borrows **13** months from the year, and a day too few borrows
nothing (the test compares an unsigned byte with 0), so END.EXE prints whatever stands before its number words. Ours counts days, 28 to the month and 12 months to
the year, as meant.

## 5. u6e

- On 16 colours the reds stand still, and the gate's rings with them: turning them takes four slots of their own, which this colourful scene needs.
- The window is presented by groups of 16 pixels where a star moved, whole while it changes.

## 6. Test hook

`ENDING.REQ` byte = the beat to HOLD at ('1'..'9', 'a'..'h' = 10..17; '0' = played by keys): the game jumps straight to
the ending (as if the cube had fired), auto-advances every earlier beat (animations run to their
end), then holds that beat for a capture. Console prints `END hold beat=`, `END assets=`
(13 shapes + 45 lines bound), `END streamed=` (a 4 MB machine's on-demand load succeeded).

## Status
Rebuilt 2026-12-30 from END.EXE and compared with DOS page by page on a TT; played on an ST.

History, 2026-10-27: ENDING.REQ holds on emulated TT (beats 1, 7, 10, 15, 18) and the stock 4 MB
Falcon (beats 1, 10, 18): the chamber with the risen gate, both lenses and the first line on the
small scroll; Lord British and Nystul with the concave lens, the wall dissolved to the star window
with the closed Codex; the second gate risen behind King Draxinusom and his attendants with the
six-fragment page re-wrapped to five lines of the big scroll; both lenses raised and the open Codex;
the congratulations scroll ("CONGRATULATIONS" / the completion sentence wrapped as the reference
lays it out / "Report thy feat …" on two lines). On the 4 MB Falcon the 280 KB section streams in
at game end (`END streamed=1`); mkworld extracts 45 lines + 30 number words from the user's END.EXE
(`ending text: extracted 45 lines`). Found on the way: END.EXE's fragments are source splits, not
display lines — pages must be re-wrapped (§3). `make check` ST+TT passes.
