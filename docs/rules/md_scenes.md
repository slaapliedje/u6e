# Rules: Martian Dreams' scenes in play (MIDGAME1-D, MDMAP)

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin, md_ovl.bin), read in the RE workspace outside
>                  this repo: overlay 88 (stub 0x2f75, linear 0x54ea0-0x56591): the player 0x54ea0 (entry 4), the
>                  map 0x551cd (entry 15), the scene routines (entries 0-3, 5-14) and their callers in GAME.EXE and
>                  the overlays; the MIDGAMEn.LZC files read with our LZC and shape decoders (formats/lzc.md,
>                  shapes.md); the pictures composited in scratch and looked at
> - References   : rules/se_scenes.md (SE's player, which MD's follows in shape)
> - Tools        : objdump -m i8086; tools/mkworld (CMID); scratch LZC listers and compositors
> - Validated by  : the pictures decoded and composited (the second picture lands on the Avatar's place in the
>                  first, male shape 0, female 1); `make check-md-use` (`MD scene ...`); NOT YET compared with DOS
> - Confidence   : probable (read from the code)
> - Last updated : 2026-12-14 (routine 9's world changes built, `MD scene Raxachk`); 2026-12-11

Implemented by: render/gamedemo.c (`md_scene`, the routines `md_sc_*`), tools/mkworld.c (CMID for MD).
Per game: MD only (SE's are se_scenes.md).

## 1. The files
`MIDGAME1.LZC` .. `MIDGAME9.LZC`, `MIDGAMEA.LZC` .. `MIDGAMED.LZC` (the file's character from `123456789abcdef`,
DS:0x2103, put into `MIDGAMEX.LZC`, DS:0x20f6). Each an LZC library: item 0 is `bogus!`; then five items a
scene: items 5s+1, 5s+2, 5s+3 its text pages (plain text, NUL-ended; `*END*` pages are skipped), item 5s+4 its
picture (a one-shape library, 160 x 144), item 5s+5 an optional second picture (a two-shape library: shape 0 for
a male Avatar, shape 1 for a female one, DS:0x16a8; empty in some scenes).

| File | Scenes | Routine (entry) | Song first | Called by |
|---|---|---|---|---|
| 1 | 2 | 0x55181 (6) | - | U)se, the prybar on the hatch (md_use.md, actor 18) |
| 2 | 3 | 0x552cd (7) | - | the coal lever (md_use.md §3u 5) and Stoker's stoking (md_ai.md §11d) |
| 3 | 2 | 0x553d2 (8) | - | the power lever (§3u 2) and the cable on the tower (md_use.md) |
| 4 | 2 | 0x555f7 (9) | (3 at scene 2) | the first dream (md_dream.md) |
| 5 | 3 | 0x5564a (10) | - | the dream machine's panel: the unconscious Martian (md_use.md §3ak 4) |
| 6 | 3 | 0x5569a (11) | - | the ruby lenses aligned (lever §3u 3, panel §3ak 6) |
| 7 | 3 | 0x557f1 (12) | - | the canals (the control valve and lever, md_use.md §3r) |
| 8 | 3 | 0x55904 (13) | - | Chsheket treated (lever §3u 6, the sprayer §3ak 5) |
| 9 | 2 | 0x55a30 (14) | -1 | Raxachk dies in the dream (md_combat.md) |
| A | 2 | 0x562c9 (0) | - | Tekapesh's deferred event 10 (converse.md §6e) |
| B | 1 | 0x5641a (1) | 15 | the second dream (md_dream.md) |
| C | 3 | 0x564a7 (2) | - | the panel: the metal woman (§3ak 4) |
| D | 1 | 0x564f7 (3) | -1 | the ruby slippers' question answered N: play goes on (md_use.md §3p) |

The faces are none in every call.

## 2. The player (0x54ea0: the faces, the number of scenes, the file)
It hides the pointer, clears the message box (x 184-311, y 128-191) to its colour (DS:0x81c), and for each scene:
1. the second scene of the first dream (DS:0x20f4 set by its routine) starts song 3 (md_music.md);
2. its picture at the map window's place (x 8, y 16); a picture that cannot be read ends the play;
3. its second picture, when there is one, drawn over the first at the same place, the Avatar's shape;
4. the box cleared; each of the three pages that is not `*E...`: printed in the text colour (DS:0x81e), then a key
   or a click (0x2238:0x28cc), the box cleared again.

The pointer comes back after the last scene. A page beginning `*E` is skipped, not the end of the scene (SE's
player ends the scene there; the files put such pages last, so both read the same).

## 3. After the play (each routine)
Every routine ends by drawing the view and the panel again; those marked "song" play the place's song
(md_music.md §3a). "Loads the map at" is a temporary move of the party's place to reach far objects, put back after.

- **1 (the hatch):** song.
- **2 (the power):** over the box x 976-1008, y 464-487 on the surface: every tower top (201) takes frame bit 4,
  every power cable 214 becomes 215 (its frame kept). (Power-on does the same over the whole world, md_power.md
  §2a.) Song.
- **3 (the surface power):** over the same box every 215 becomes 214; every chamber piece (315) in the boxes
  x 200-215 y 656-672, x 840-855 y 656-672, x 312-327 y 376-391 and x 712-727 y 504-519 on the surface is removed.
  Song.
- **4 (the first dream):** the view drawn; the dream's own work follows (md_dream.md).
- **5 (Prektesh's body):** song.
- **6 (the lenses):** on the surface every ice (210) of frame 0 or 1 on the ground in x 315-320, y 278-282 is removed.
  Song.
- **7 (the canals):** in the 40 x 40 window around (577, 635) on the surface (x 560-599, y 616-655: the window's
  corner is the view less 16, rounded down to 8) every object 459 in frame 1 takes frame 2; an object 460 (frame 0)
  is made at (579, 634) on the surface and kept (its temporary bit 0x20 cleared); failing that, `Aargh!`. Song.
- **8 (Chsheket):** actors 65, 67, 68 and 69 die (0x9300); actor 66 is taken out (flags 8-15 bit 0x80, worktype 0)
  and moved to (916, 644, 0); actor 64 the same to (64, 64, 6); actor 70 the same to (915, 642, 0). Song.
- **9 (Raxachk):** at the Avatar's body's place (actor 1) on the surface: three things 239 (frame 0) are made at
  (x-2, y-2), (x-2, y-1), (x-2, y), kept; each failure `Aargh!`. Then on level 4: actor 5, unless a party member,
  is taken out (bit 0x80, worktype 0), its frame 9, and moved to (163, 196, 4); actors 16-22, 25-28, 30, 42-44 the
  same at (164-178, 196) in that order; actors 45-49, 52-57, 59, 61, 62, 66 with frame 1 at (163-178, 194) (49 at
  167, 52 at 169), actor 70 frame 1 at (168, 194); actor 51 frame 13 at (161, 189). The view (no song: the caller
  wakes the party, md_dream.md).
- **A (Tekapesh):** converse.md §6e's deferred event 10: actors 32-41 but 33 taken out to (n, n, 6); actors 42-49
  brought back to their schedule's place; actors 80-87 taken out. Song.
- **B (the second dream):** the view; the dream's own work follows.
- **C (the metal woman):** song.
- **D (staying):** song. (The question's Y and the talk's deferred action 9 go to the ending instead, 0x56548: song
  12, the temporary files deleted, and MARTIAN.EXE runs with `!`: the ending, md_front_end.md §5h; built.)

## 4. The map (rule 43; 0x551cd with the map's quality)
The box is cleared; `MDMAP.LZC` item (the quality: 0 or 1) is drawn at the picture's place (x 8, y 16),
`Press any key...` printed in the scroll, a key or a click, a new line; then the view and the place's song. A quality
with no picture skips the line and the key.

## 4a. A place the party is not on
DOS moves its view to the place (1534:56f), changes the objects it then holds and moves back. The engine holds the
objects of the party's level only, so a routine whose place is on another level changes that level's records in the
save (the same change: a kind or frame, a removal, a new kept object).

## 5. Test hooks
`make check-md-use`: `MD scene items` (MIDGAME4's two scenes: the pages, the picture, the man's and the woman's
second pictures differ, song 3 at the second scene), `MD scene canals` (routine 7: the frame 1 to 2, the object 460
made), `MD scene lenses` (routine 6: the ice of frames 0 and 1 gone, the others kept), `MD scene other level` (§4a:
a record made and removed on level 1 while the party is on the surface), `MD scene Raxachk` (routine 9: the three
canisters at (x-2, y-2..y) of the Avatar, actors 70, 52, 44 and 51 at their places, 16 taken out), `MD scene map`
(§4: the picture, the line, one key).

## 6. Open
- Routines 4, 5, 9, B and C are called by the dream world (md_dream.md): 4 the first dream, B the second, 5 the
  panel's Martian, C the metal woman, 9 the crystal on Raxachk.
- DOS's DS:0xf13, set by routine 2, is not read.
- DS:0x2805, 0x1b8d, 0xf12, 0x80e (the redraw state each routine sets) and the pointer hiding (DS:0xda) are drawing
  details the engine does its own way.

## Status
2026-12-11: read and built: the player, MDMAP, routines 1-3, 6-8, A (Tekapesh's deferred action 10) and D (the
slippers' N). 2026-12-11: routines 4, 5, 9, B and C called by the dream world. 2026-12-14: routine 9's world
changes built (the canisters and the freed; the bot found them missing: the Avatar's body is the engine's actor 0
while dreaming). Not yet compared with DOS on screen.
