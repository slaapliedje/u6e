# Martian Dreams' front end: findings and plan

Checklist item 13h (docs/design/se_md_checklist.md). As in SE (design/se_front_end.md), DOS MD's front end is its
own program, MARTIAN.EXE (Turbo C++ 1990, not packed; image = the file from 0x1400, DGROUP segment 0x172a, so data
at image 0x172a0; unpacked copy outside the repo at `~/src/u6e-re/dos/martian.bin`). It plays the Origin opening
and the introduction, then shows the menu: Run Introduction (the story), Create Character, Continue Game (runs
GAME.EXE) and About. It is run again for the ending, and by GAME.EXE when no character has been made.
Implemented by: /tools mkworld.c (`convert_mdfe`: the pack's front-end block), render/gamedemo.c (`md_run_menu`,
`md_run_create`, `mdc_show`, `mdc_tree`, `md_cc_apply`, `md_halt_screen`; the story: `md_run_story`, `mds_scene1`-`4`, `md_run_about`
and the `mds_*` helpers; the introduction: `md_run_intro`, `mdi_parts`, `mdi_card`, `mdi_song`; the opening:
`origin_fx`, shared with SE; the songs: `md_fe_song`, `md_song_end_wait`; the ending: `md_ending`, `md_end_film`), dataformats/u6shape.c
(`u6shape_draw`, a shape's blocks drawn straight onto a surface).

> Provenance
> - Derived from : the user's own DOS Martian Dreams: MARTIAN.EXE and GAME.EXE read (objdump -m i8086); every
>   front-end file decoded with our LZC and shape readers; both programs run in DOSBox-X on a copy in the scratch
>   area (never the original folder), recorded and captured
> - References   : none beyond our own SE work
> - Tools        : objdump; our u6lzc/u6shape decoders; DOSBox-X + Xvfb + ffmpeg; Hatari (Falcon) for ours
> - Validated by  : the menu (both bars), creation's first three screens and its name entry, the "Run INSTALL"
>   refusal and GAME.EXE's "You must first create a character." screen compared pixel by pixel with DOSBox
>   captures (§8); the answers' paths, the made character's numbers and the refusal's test by `make check-md-use`
>   (`fe tree`, `fe apply`, `fe refuses`); a character made in ours played: STR/DEX/INT/HP/level/experience as
>   the rules give; the story: the whole of it captured every 3 s in both, every still frame identical (§8), the
>   turned letter fitted against DOS's frames of it; About and the introduction: ours shot every 1-1.5 s, each shot
>   matched to the nearest frame of a DOS recording at 15 frames a second (§8)
> - Confidence   : confirmed for the menu, creation, Continue Game, the story's, About's and the introduction's
>   frames, and for where each song starts, fades, waits and stops (§5g); the Origin opening is SE's code
>   (design/se_origin_fx.md, probable there); probable for the turned shape's exact pixels and the files table
>   entries not yet used; the ending (§5h) confirmed for its stills, order and words, probable for its animated
>   frames (seen, not compared pixel by pixel)
> - Last updated : 2026-12-11

## Files it reads
| File | What (decoded with our LZC + shape readers) |
|---|---|
| CONFIG.MD | the sound setup (11 bytes of text) |
| FONTS.LZC | the fonts (shared with GAME.EXE); item 0 is the front end's one font (§3) |
| MD.TIM | 19425 bytes, SAVAGE.TIM's layout: item 0 the MT-32's timbres and patches (50 of each, sent at start-up), item 2 the PC speaker's records (§5g) |
| MD_TITLE.PAL, STRAX.PAL | Deluxe Paint IFF `FORM PBM` files; the palette is the CMAP chunk's 768 bytes (file offset 0x30), 8 bits a component (shifted right 2 for the VGA's 6) |
| TITLE.LZC | 13 items, the Origin opening with STRAX.PAL (item 0: 320x128 + 3 parts; 1-11 animation frames; 12: 182x128). Items 0-11 are byte for byte SE's; item 12 is Mars where SE has its globe (§5f) |
| LOGOS.LZC | 3 pictures: 320x185, 320x200, 294x200 ("Origin and Lord British present", "An Ultima Worlds of Adventure game") |
| MDMENU.LZC | the menu: item 0, shape 0 the 320x200 background, shapes 1 and 2 the bar (266x19) unlit and lit |
| CREDITS.LZC | 6 pictures 320x200: the introduction's caption screens, the words drawn into the picture, a frame left for the scene |
| FAIR.LZC, LOWELL.LZC, FUSE.LZC, FLASH.LZC, FLIGHT.LZC, CABIN.LZC, MARS.LZC | the introduction's scenes: pictures and animation frames, mostly 320x128 or 239x128 |
| CREATE.LZC | character creation (§4): item 0 six 320x128 shapes (the cabin; Freud's face in five poses, each drawing only 160-187 x 24-46), item 1 a 72x43 part (his hand on the clipboard), item 2 seven 27x29 shapes (the writing hand; the seventh 33x29) |
| SCENE1-3.LZC, SCENE4A/4B.LZC, SCENETXT.LZC | the story (Run Introduction); SCENETXT holds the words: 6 items, lines ending CR LF; item 5 is the interview's |
| ENDGAME.LZC, MOONGATE.LZC | the ending's pictures and animations |
| MDD_MUS.LZC | 12 standard MIDI files (`MThd`), the front end's songs (§5g) |
| STRX_MUS.LZC | 2 standard MIDI files; item 0, the opening's song, is byte for byte SE's (§5f) |
| STRAX.DRV, TM.DRV, SUPERTM.DRV | sound drivers (DOS only) |

In play, GAME.EXE's own scenes: MIDGAME1-D.LZC (each: item 0 `bogus!`, then five items a scene: three text pages,
a 160x144 picture, an optional second picture), and MUSIC.LZC (16 standard MIDI files, the game's songs).

## 1. Where things are in MARTIAN.EXE (image addresses)
- 0x5777: main: CONFIG.MD, FONTS.LZC, MD.TIM, the palettes, the Origin opening (0xd9fe, TITLE.LZC with STRAX.PAL),
  the introduction (0x675e), then the menu (0x5a0c-0x5c5a, §2).
- 0x5c1a: Continue Game runs GAME.EXE (0x12c4); MARTIAN.EXE ends there.
- 0x5c84-0x675d: the ending (§5h); it reads SAVEGAME\OBJLIST first (SCENETXT, ENDGAME.LZC, MOONGATE.LZC).
- 0x675e: the introduction: LOGOS, FAIR, CREDITS, LOWELL, CREDITS, FUSE, CREDITS, FAIR, FLASH, CREDITS, FLIGHT,
  CABIN, CREDITS, MARS, CREDITS.
- 0x7e7a: the interview's pages (§4b); 0x8557: Create Character (§4); 0x9266: Run Introduction, the story
  (SCENETXT 0-3, SCENE1-4B, MOONGATE); 0xc90b: About.
- 0x52b5 (with 0xe7ea): the text (§3); 0x5610: wait for a key (below 0: for good) and report Esc, Ctrl-E, Ctrl-Q
  or Alt-X.

## 2. The menu
- MDMENU item 0 shape 0 at (0,0) with palette MD_TITLE; the chosen item's bar, **shape 2**, at x 26 and
  y 130 / 147 / 164 / 181 (DS:0xe5); the others show the background's own words.
- Keys: Up or Left the item before, Down or Right the one after, both going round; Enter acts; Ctrl-E, Ctrl-Q or
  Alt-X end the program; Backspace, or 120 seconds with no key (C `time()`), plays the introduction (0x675e) and
  comes back. No mouse.
- The items: 0 Run Introduction (the story, 0x9266), 1 Create Character (§4), 2 Continue Game (GAME.EXE, §5),
  3 About. After an action the music stops and the menu is drawn again; **the chosen item stays chosen**
  (seen in DOS after creation and after the idle introduction). A fresh MARTIAN.EXE starts on item 0.

## 3. The text (0x52b5)
- One font, FONTS.LZC item 0, in the WOU layout: height 11 (byte 0); byte 3 the see-through index (0); the ink 220
  replaced by the colour asked for.
- Arguments: x, y (the top of the glyphs), the words, the alignment (0 left, 2 centred), the colour.
- A row ends at its last space once the running width, counted from x, reaches 319 (no space: the first word's
  end). Rows are 11 apart; the rows after the first start at x 0. Centred, a row is moved right by
  (320 - x - its width + 1) / 2. A `^` starts a new piece 12 below the last piece's start, again from x.
- Checked against DOS's rows: y 160/171/182, the centred rows' extents.

## 4. Create Character (0x8557)
- **Refused** while SAVEGAME\OBJLIST's byte 0x1d28 is 1 (a character made): the screen cleared to 0,
  `Run INSTALL to remove your existing character before creating another.` centred from (0,20) in colour 15, then
  0x5610 waits for a key, and back to the menu. (Ours reads the save Continue Game would resume, i.e. the last slot
  used, else the template.)
- The rolls (0xe59f, pascal-style, both ends included): high 24-26, middle 22-24, low 18-22. Strength, dexterity
  and intelligence start at the low roll; the interview gives two of them the high and middle rolls (§4c).
- Then: objlist 0x15f2 = 20; experience (word 0xc02) 600; level (0xff2) 4; hit points (0xe01) = (24 x 4 + 2 x
  strength) & 0xff; the first answer `b` (a woman): 0x1d27 = 1 and the figure 0x158, else 0x1d27 = 0 and 0x157,
  put into word 0x402 as (old & 0xfc00) | figure and copied to words 0x16f1 and 0x16f3; 0x1d28 = 1; the name into
  0xf00; the file written; the music faded; back to the menu.

### 4a. The pictures (0x8089-0x8221), each time a page is drawn
The screen cleared to 0; CREATE item 0 shape 0 at (0,24); the face (item 0 shape `face`) at (0,24); the writing
hand (item 2 shape `f`) at (128 - a, 83 + b); item 1 at (89,109); the page's words centred from (0,160): Freud's
(text line above 0) in colour 6, the narration (below 0) in colour 4. The face: blinking, 5 if the page's face is 2
else 4; else, paused, 1; else the page's own.

### 4b. The pages (0x7e7a, table DS:0x1e3)
Eight bytes a page: the text line (its absolute value is the line of SCENETXT item 5, `$P`/`$p` the name), the
face, 1 if Freud writes meanwhile, the wait: -1 any key (an extended key reads two), -2 A or B, -3 A, B or C,
-4 the name, and 0 or above a time-out (unused here). A call shows pages from the one asked for until a page whose
line is 0, and returns the last page's answer (only the last page of a run ever asks).

The animation, while a page waits (BIOS ticks, 18.2 a second; the state is reset at each call, not each page):
- a blink ends when it has lasted its length; a pause likewise;
- after 100-200 ticks from the last blink a new one, 2-10 ticks long;
- on a writing page, not blinking, every 2-20 ticks: after 150-300 ticks from the last pause a new one, 20-80
  long; not paused, the hand moves: a += 0-3, past 29 a = a mod 30 and b = (b + 2) mod 20, and its shape
  f = (f + 0..2 - 1) mod 7 (unsigned: from 0 it goes to 1);
- each change draws the page again.
DOS rolls each wait again on every pass of a loop that runs many times a tick, so a wait ends almost at its least;
ours uses the least (100, 2, 150). Seen in DOS: having spent over 150 ticks on the first pages, the pause began at
once on the writing page, so the hand never moved and the name's page showed face 1.

The name (-4, 0x83a2): no animation. `_` to start; letters (a-z after lowering, typed case kept), 12 at most;
Backspace takes one (not below none); Enter with one or more ends it; extended keys and Esc do nothing. Each pass
draws the name in colour 0 at (120,184), left-aligned; on a key, or when the BIOS count's (count mod 16) / 8 changes,
the place after it becomes `_` (that bit set and room left) or a space, and the name is drawn in colour 14 and shown.

The table, page by page (line, face, writes, wait):
```
  0 {-1,1,0,-1} {-2,1,0,-1} {3,2,0,-1} {4,3,1,-1} {5,2,0,-4} {6,3,1,-1} {7,1,0,-2} {0,2,0,-1}
  8 {8,3,1,-1} {9,1,0,-1} {0,2,0,-1}
 11 {10,3,1,-1} {11,1,0,-1} {0,2,0,-1}
 14 {12,2,0,-1} {13,1,0,-1} {14,1,0,-3} {0,2,0,-1}
 18 {15,3,1,-1} {0,2,0,-1}
 20 {16,3,1,-1} {17,1,0,-2} {0,2,0,-1}
 23 {18,3,1,-1} {19,2,0,-2} {0,2,0,-1}
 26 {20,3,1,-1} {21,2,0,-2} {0,2,0,-1}
 29 {22,3,1,-2} {0,1,0,-1}
 31 {23,3,1,-1} {24,2,0,-1} {0,2,0,-1}
 34 {25,3,1,-1} {26,3,1,-1} {0,2,0,-1}
 37 {27,3,1,-1} {28,1,0,-2} {0,2,0,-1}
 40 {29,3,1,-1} {30,2,0,-1} {0,2,0,-1}
 43 {31,3,1,-1} {32,2,0,-1} {0,2,0,-1}
 46 {33,3,1,-1} {34,1,0,-2} {0,2,0,-1}
 49 {35,3,1,-1} {36,1,0,-1} {0,2,0,-1}
 52 {37,3,1,-1} {38,2,0,-1} {0,2,0,-1}
 55 {39,3,1,-1} {40,2,0,-1} {0,2,0,-1}
 58 {41,3,1,-1} {42,2,0,-1} {0,2,0,-1}
 61 {43,3,1,-1} {44,1,0,-2} {0,2,0,-1}
 64 {45,3,1,-1} {0,2,0,-1}
 66 {46,3,1,-1} {47,1,0,-1} {0,2,0,-1}
 69 {48,3,1,-1} {49,1,0,-1} {0,2,0,-1}
 72 {50,3,1,-1} {51,2,0,-2} {0,2,0,-1}
 75 {52,3,1,-1} {53,2,0,-1} {0,2,0,-1}
 78 {54,1,0,-1} {55,3,1,-1} {0,2,0,-1}
 81 {56,2,0,-1} {57,3,1,-1} {0,2,0,-1}
 84 {58,3,1,-1} {59,2,0,-2} {0,2,0,-1}
 87 {60,3,1,-1} {61,1,0,-1} {0,2,0,-1}
 90 {62,3,1,-1} {63,1,0,-1} {0,2,0,-1}
```

### 4c. The answers (0x86ee-0x9188)
`show(n)` shows the run from page n and gives its answer. S, D, I: strength, dexterity, intelligence; "S/I" gives
S the high roll and I the middle one.
```
q1 = show(0)      (a: a man, b: a woman)
q1 a: show(8); q1 b: show(11)
q2 = show(14)
q2 a: show(18); q3 = show(20)
   q3 a: q4 = show(23):  a -> R29   b -> R37
   q3 b: q4 = show(26):  a -> R46   b -> r = show(61): a I/D, show(64); b D/I, show(66)
q2 b: q3 = show(26)
   q3 a: q4 = show(23):  a -> R29   b -> R37
   q3 b: q4 = show(20):  a -> r = show(72): a I/S, show(75); b S/I, show(78)   b -> R46
q2 c: show(81); q3 = show(23)
   q3 a: q4 = show(26):  a -> R46   b -> R37
   q3 b: q4 = show(20):  a -> R29   b -> r = show(84): a D/S, show(87); b S/D, show(90)
then show(69) for everyone.
R29: r = show(29): a S/I, then show(31) if q1 a else show(34); b I/S (nothing more)
R37: r = show(37): a I/D, show(40); b D/I, show(43)
R46: r = show(46): a S/D, then show(49) if q1 a else show(52); b D/S, then show(58) if q1 a else show(55)
```

## 5. Run Introduction, the story (0x9266-0xc90a)
The menu's first item. Four scenes told with pictures, lines of SCENETXT and waits, then back to the menu.

### 5a. The pieces
- **Pictures.** Six libraries of shapes, read whole as each scene needs them: `1` SCENE1, `2` SCENE2, `3` SCENE3,
  `4a` SCENE4A, `4b` SCENE4B, `G` MOONGATE. Written here `1.5#1` = SCENE1 item 5, shape 1. A shape is drawn at
  (x,y) less its hot spot, 255 see-through (the same draw as creation's, TM.DRV item 0 entry 7), into the picture
  view (DS:0x2384: the back buffer clipped to rows 24-151, 0x58e2-0x5906); the lines go through the text view
  (0x2394), not clipped so.
- **A frame**: the back buffer cleared to 0; the pieces drawn in the order listed; then, when a line is given,
  line n of a SCENETXT item centred from (0,160) (§3), in the colour the line's table gives (5b); then the frame is
  either **shown** (copied to the screen, TM entry 11) or **faded in** (below).
- **Lines.** SCENETXT items 0, 1 and 2 (the story's three parts) as creation's: lines end CR LF, line 0 is what
  comes before the first (empty here).
- **Waits** (0x5610 with a time): the time is spent in pieces of the least of what is left and 240 ms, 250 being
  taken off what is left after each piece (so 4000 lasts 16 x 240 = 3840 ms, 100 lasts 100, 400 lasts 390); keys
  are looked at after each piece, and a key ends the wait. Then every waiting key is read (an extended key as
  256 + its scan code): Esc, Ctrl-E, Ctrl-Q or Alt-X answers -1 (the story ends, back to the menu, no fade); any
  other key answers 1, none 0. A 1 ends the frame early: in a run of frames (a loop below) it ends the run, and the
  pause that would follow the run (marked "then, unless a key ended it") is skipped too.
- **Fade in** (0x55db -> 0xcb71; VGA only): the colours the new frame uses (each different value in the back
  buffer) are all set to the colour of the screen's top-left pixel; the frame is shown; then once a retrace (70 Hz)
  each of those colours steps toward its own value, all components arriving together (a line drawn in steps), in
  as many retraces as the largest 6-bit difference. Waiting keys are then read and dropped (at the story's start
  only, 0x9361).
- **Fade out** (0x55a5 -> 0xcc95 with speed 1, towards colour 0): the colours the screen uses step the same way,
  one step a retrace, to colour 0's value (black); the screen is cleared; the palette is put back.
- **The route's dots** (TM entry 21, a filled ellipse of radius 1 x 1): five pixels in a plus, the centre and its
  four neighbours, colour 9 (seen in DOS's frames).
- **The turned letter** (SUPERTM.DRV item 0 entry 1): a shape turned and scaled: arguments x, y, the shape, the
  angle in degrees (below 0: + 360), the scale (256 = as stored), flags. At angle 0 and scale 256 it is the plain
  draw. Otherwise the shape turns about its hot spot, placed at (x,y), by the angle (a negative angle turns it
  anticlockwise on the screen), SUPERTM taking its cosines from its own table of 91 bytes (256 cos k, at most 255:
  255 for 0-6 degrees, 254 for 7-8 ... 4 for 89, 0 for 90; sin k = cos (90 - k)). Fitted against DOS's frames of
  scene 1's letter (SCENE1 6#0, 176 x 158, hot spot 0,0): each frame matches that turn and rise (y = -20 - i,
  angle -2i) to within a pixel at the edges; how SUPERTM picks each pixel exactly is not yet read (open, §9).
- **Songs and sounds** (songs §5g; the crackle not built, §9): the story's song starts after the first fade (when
  music is on), another with scene 3, another with scene 4; each scene that ends with a fade first fades its song
  (0x118fc with 120). In scene 4 the coils crackle (0x10951 with the sound at DS:0x4d3) in frames 5-15 of its opening and stop at
  frame 16.

### 5b. The lines' colours
- Item 0 (scene 1), lines 1-14: 14, 14, 2, 14, 2, 9, 9, 2, 9, 2, 14, 2, 2, 14.
- Item 1 (scene 3): each step's own (table below).
- Item 2 (scene 4), line n's colour (DS:0x1ad + 2n), n = 0-26: 4, 6, 7, 7, 14, 2, 2, 7, 4, 4, 7, 9, 7, 4, 7, 4, 7,
  2, 7, 7, 7, 7, 7, 11, 2, 7, 7.

### 5c. The frames
"F(...)" is a frame: its pieces, `L n` its line; `show`/`fade` how it comes; then its wait in ms. `i` counts a run.

**Scene 1, Spector's office** (SCENETXT 0):
1. F(1.0#0 (0,24), 1.0#1 (0,24), 1.1#0 (240,151), L1) fade; keys dropped; the song; 3000.
2. F(1.0#0, 1.1#1 (240,151), 1.8#0 (0,151), 1.2#0 (60,151), L2) show; 4000.
3. F(1.0#0, 1.1#3 (240,151), 1.8#0 (0,151), 1.2#1 (80,151), L3) show; 4000.
4. F(1.0#0, 1.1#3, 1.8#1 (0,151), 1.2#1 (80,151), L4) show; 4000.
5. F(1.0#0, 1.1#3, 1.8#2 (0,151), 1.2#2 (100,151), L5) show; 3000.
6. F(1.0#0, 1.1#3, 1.3#0 (-10,155), 1.2#3 (145,151), L6) show; 3000.
7. i = 0-10: F(1.0#0, 1.1#3, 1.3#min(i,9) (-10,155), 1.2#(i+5) (145,151), L7) show; 100. Then, unless a key ended
   it, 2000.
8. F(1.0#0, 1.1#3, 1.3#9 (-10,155), 1.2#15 (145,151), L8) show; 4000.
9. F(1.7#0 (0,24), L9) show; 4000.
10. F(1.0#0 (0,24), 1.0#1 (0,24), 1.1#1 (270,151), 1.2#16 (193,161), L10) show; 3000.
11. F(1.5#0 (0,24), 1.5#1 (50,24), 1.4#0 (235,78), L11) show; 4000.
12. F(1.5#0, 1.5#1 (50,24), L12) show; 4000.
13. i = 0-19: F(1.5#0 (0,24), the photograph 1.6#0 at (0, -20 - i) turned -2i degrees, scale 256, L13) show; 25.
    Then, unless a key ended it, 2000.
14. F(1.5#0, L14) show; 3000. Fade out.

**Scene 2, the map and the walk** (no lines):
1. F(2.0#0 (0,24)) fade; 1000.
2. i = 0-12: a dot at (x_i, y_i - 5) drawn over the screen as it is, shown; 400. (x,y) = (190,80), (180,82),
   (170,84), (162,81), (154,75), (145,73), (135,73), (125,74), (115,76), (105,78), (95,81), (86,86), (0,0) (the
   last falls off the screen). Then, unless a key ended it, 2000. Fade out.
3. i = 0-94: F(2.1#0 (0,24), 2.3#(i mod 12) (4i - 15, 148), 2.4#((i + 4) mod 12) (4i - 45, 149), 2.2#0 (0,24)),
   faded in at i = 0, else shown; 50. The song fades; fade out.

**Scene 3, Tesla's lab today** (SCENETXT 1). The steps' table (DS:0x149, 10 bytes a row): line, colour, a, b,
wait: 0 (1,2,0,0,1000), 1 (1,2,0,1,4000), 2 (2,14,0,1,4000), 3 (3,2,0,2,4000), 4 (4,2,-1,0,4000), 5 (5,14,-2,0,4000),
6 (6,2,-1,0,4000), 7 (7,14,1,3,4000), 8 (8,2,1,2,4000), 9 (9,14,0,2,4000).
- The room for row r and gate g (an extra piece, or none): 3.0#0 (0,24), [g], 3.3#b (165,137), 3.2#min(a,7)
  (65,150), then 3.1#k (151,82) with k = 0 before the gate and 1 from it.
1. Rows 0-6: a below 0: F(3.4#(-a - 1) (0,24), L line); else F(the room without a gate, k 0, L line). Row 0 faded
   in (then its song), the others shown; the row's wait.
2. i = 0-8: F(the room for row 7's b = 3 and a = 1, gate G.0#i (125,130), k 1) show; 50. (No line.)
3. Rows 7-9, each i = 0-39: F(the room for the row, gate G.1#(i mod 8) (125,130), k 1, L line) show; 50. A key
   ends only that row's run.
4. i = 0-64: F(3.0#0, G.1#(i mod 8) (125,130), G.4#0 (165,137), G.2#(i div 2) (65,150), 3.1#1 (151,82)) show; 50.
5. i = 0-39: F(3.0#0, G.1#(i mod 8) (125,130), G.4#(i div 2) (165,137) while i < 39, 3.1#1 (151,82)) show; 50.
   The song fades; fade out.

**Scene 4, Tesla's lab in 1895** (SCENETXT 2). The lab's people, drawn after 4a.0#0 (0,24) in this order unless a
frame says otherwise: Freud 4a.6#f (180,133) (f per frame), the coils 4b.2 (32,24) when crackling, Tesla 4a.5#t
(240,40), the newcomers, 4a.4#0 (0,74) and 4a.4#h (23,100). Pieces are listed in drawing order.
1. Lines 1 and 2, each i = 0-20: F(4a.0#0, 4a.6#min(10 - |i - 10|, 5) (187,125), while 4 < i < 16 the coils
   4b.2#(i mod 10) (32,24), 4a.5#0 (240,40), 4a.4#0 (0,74), 4a.4#2 (23,100), L line) faded in for line 1's i = 0
   (then the song), else shown; 100. A key ends that line's run; then, unless a key ended it, 2000.
2. i = 0-8: F(4a.0#0, 4a.6#(6 + (i > 4)) (188,128), G.0#i (140,125), 4a.5#(i > 1) (240,40), 4a.4#0, 4a.4#2)
   show; 100.
3. i = 0-68: F(4a.0#0, 4a.6#8 (180,133), G.1#(i mod 8) (140,125), 4a.5#(1 + (i > 2)) (240,40), G.3#(i div 2)
   (80,150), 4a.4#0 (0,74), 4a.4#(2 + (i > 3)) (23,100), L3 while i > 10) show; 50.
4. i = 0-24: F(4a.0#0, 4a.6#8 (180,133), G.1#(i mod 8) (140,125), 4a.5#2 (240,40), G.5#(i div 2) (140,130),
   G.3#34 (80,150), 4a.4#0, 4a.4#3 (23,100), L4) show; 50.
5. F(4a.9#0 (0,24), 4a.9#1 (0,24), L5) show; 4000.
6. F(4a.0#0, 4a.6#9 (180,133), 4a.5#2, 4a.3#1 (145,140), 4a.2#1 (80,150), 4a.4#0, 4a.4#2, L6) show; 4000.
7. F(4a.7#0 (0,24), 4a.7#3 (0,24), L7) show; 4000.
8. Lines 8 and 9: F(4a.8#0 (0,24), 4a.8#(line - 7) (0,24), L line) show; 4000.
9. F(4a.0#0, 4a.6#10 (180,133), 4a.5#2, 4a.3#0 (145,140), 4a.2#0 (80,150), 4a.4#0, 4a.4#2, L10) show; 4000.
10. i = 0-31: F(4a.0#0, 4a.6#10, 4a.5#2, 4a.3#(2(i > 4)) (150,140), 4a.2#min(i,10) (80,150), 4b.0#i (270,45),
    4a.4#0, 4a.4#2, L11) show; 50. Then, unless a key ended it, 1000.
11. Lines 12-20, one frame each, show; 4000:
    - lines 13, 16, 20, the close-ups: F(4a.8#0, 4a.8#1) for 13; F(4a.7#0, 4a.7#2) for 16; F(4a.7#0, 4a.7#1) for 20;
      all at (0,24);
    - the others: F(4a.0#0, 4a.6#(11 - 2[n = 12 or 17] - [n = 14 or 15]) (180,133), 4a.5#2, 4a.3#(2[n < 14])
      (155,140), 4a.2#10 (80,150), 4b.0#31 (270,45), 4a.4#0, 4a.4#1 (23,100), L n).
12. i = 0-31: F(4a.0#0, 4a.6#10 (180,133), 4b.1#(i mod 4) (320 - 3i, 125 + 2 max(i - 26, 0)), 4a.1#0 (242,24),
    4a.5#2, 4a.3#0 (160,140), 4a.2#clamp(20 - i, 4, 10) (80,150), 4b.0#clamp(45 - i, 18, 31) (270,45), 4a.4#0,
    4a.4#(1 + (i > 6)) (23,100), L21) show; 100. (No pause after.)
13. Lines 22-26: F(4a.0#0, 4a.6#(12 - 3[n = 25] - [n = 26]) (180,133), 4b.1#(5 + 2[n = 24] + [n = 23]) (227,135),
    4a.1#0 (242,24), 4a.5#2, 4a.3#(3[n = 24]) (165,140), 4a.2#4 (80,150), 4b.0#18 (270,45), 4a.4#0, 4a.4#2, L n)
    show; 4000. The song fades; fade out; back to the menu.

([c] is 1 when c holds, else 0.)

### 5d. About (0xc90b)
The menu's fourth item: the credits scrolling up over Mars.
- SCENETXT item 4 read as lines (the loader, 0x51f3, ends a line at each CR, skips the LF, and stops at the item's
  end: 82 lines); MARS.LZC item 0 (4 shapes of 320 x 129: 0 the picture, opaque; 1-3 a small piece at
  (235,105)-(256,122)). The song playing is stopped and About's own started (MDD_MUS item 8, §5g), before the drawing.
- The first frame: the buffer cleared, MARS 0 and then MARS 1 drawn at (0,24) into the whole buffer (not the picture
  view, so the picture's 129th row lands on row 152); faded in; waiting keys read and dropped (0xc9ca).
- Then for d = 0, 1 ... while d < lines + 9, and for a = 0-13 within each d, a frame: MARS 0 at (0,24) (shape 1 is
  not drawn again); for i = 0-9 the line k = d + i - 9, when 0 <= k < lines, left aligned at (11, 14i - a + 26) in
  colour 6 and then at (12, 14i - a + 25) in colour 14; rows 12-23 and 152-162 of x 11-240 filled with colour 0 (TM
  entry 18: a filled rectangle, both corners included, clipped to the surface); the start of the next retrace
  (0xf2ae: port 0x3DA bit 3); shown; a wait of 10 ms (5a's wait). So the lines rise one pixel a frame, 14 frames a
  line, inside the picture. (Ours: a frame that falls more than 24 ms a frame behind, a retrace and the wait, is
  skipped, the last always drawn, as the film's clock, §7; a key's four lines move the clock with them. DOS draws all
  1274 frames however long they take: 47 s on the 386 we recorded, and on an 8 MHz ST, 0.7 s a frame, about a quarter
  of an hour. Behind that pace, the 1274 take about 31 s; a machine ahead of it draws every frame at its own pace, as DOS.)
- The wait's answer: -1 (Esc, Ctrl-E, Ctrl-Q, Alt-X) ends About at once, back to the menu, no fade; 1 (any other key)
  moves d on by 4 at once, within the same run of 14.
- After the last line has gone: About's song is faded (120) and the screen faded out (5a). The menu is then drawn
  again at once, its bar where it was.
- Started with the argument `!`, MARTIAN.EXE shows About and stops (0x597c), with MD_TITLE's palette: the ending's
  credits (the ending: §5h).

### 5e. The introduction (0x675e-0x7e79)
The cannon's story, played at start-up (after the Origin opening, unless MARTIAN.EXE is started with `X`) and from
the menu (below). Pictures (MD_TITLE's palette throughout; L = LOGOS, F = FAIR, C = CREDITS, W = LOWELL, U = FUSE,
H = FLASH, T = FLIGHT, B = CABIN, M = MARS; `item#shape`; every hot spot 0,0 but T1's (114,60), B3's (33,56) and
B6's (14,10)):
- L0 "Origin and Lord British present" 320 x 185, L1 "An Ultima Worlds of Adventure game" 320 x 200, L2 the
  Martian Dreams plate 294 x 200.
- C0-C5, the six cards, 320 x 200 each, a small picture and a caption: C0 "At the Columbian Exposition of 1893,
  Astronomer Percival Lowell unveiled his Space Cannon", C1 "Before the greatest minds of his day, he proposed a
  Mission to Mars", C2 "But disaster struck!", C3 "The Cannon discharged a day early!", C4 "With the leaders of the
  Victorian Era on board", C5 "Now YOU must rescue them from the Red Planet!".
- F0 the sky (320 x 116), F1 the halls (2 shapes, 320 x 128), F2 the wheel (5), F3 (30 x 128), F4 (239 x 128),
  F5 the crowd (2); W0 Lowell (21 shapes, 0 the room); U0 the fuse (29, 0 the room); H0 (10) and H1 (9) the
  blast (239 x 128); T0 the Earth, T1 the shell (226 x 127); B0 the cabin, B1 (15 small shapes), B2 a passenger
  (215 x 118), B3 a figure (109 x 125), B4-B6 small things; M0 Mars (§5d).

How a frame goes:
- **Draw** = DOS's shape draw at (x,y) less the hot spot, into the whole buffer unless "in the view" is said (the
  view clips to rows 24-151, §5a). Every frame starts with the whole buffer cleared to 0.
- **Turned** = the turned and scaled draw of §5a (SUPERTM item 0 entry 1): the shape's hot spot placed at (x,y),
  turned by the angle, scaled by scale/256.
- A run's first frame is **faded in** (5a's fade: from the colour of the screen's top-left pixel); the others are
  **shown** at the start of the next retrace (0xf2ae). Waits are 5a's.
- **Skipped frames.** At start-up MARTIAN.EXE times how often it can read the clock in one second (0x4ffd); from
  it a step k (DS:0x23c2) that is 1 on any machine reading it at least 2400 times a second (k = 1 when
  25 - count/100 is below 1). A run draws (and waits on) only the frames whose number is a multiple of k, and
  always its last. With k = 1 every frame is drawn. Ours keeps the pace by the clock instead (§7).
- **Keys.** A wait's -1 (Esc, Ctrl-E, Ctrl-Q, Alt-X) ends the introduction at once, no fade. A 1 (any other key)
  ends the frame's wait; inside a run it ends the whole run, the runs that share its count (the fair's two runs,
  Mars's three loops) and the pause marked "unless a key"; the next part then starts. A key also lets the next song
  start without fading the last.
- **A card** C n: the retrace; the screen filled with colour 15 (white); the buffer cleared, C n#0 drawn at (0,0);
  faded in (so from white); 3000.
- **Songs** (when music is on; DS:0x23c4 + 4n, seven of them: song n is MDD_MUS item n - 1, §5g): each starts
  between its picture's drawing and its showing. Before songs 2-7, 0x11f74 waits (with music on, and unless a key
  came since the last song began) until the player marks the last song's end (a bit in DS:0x1c1d), then clears the
  mark. So with music on, DOS holds whatever is on screen until the song before has ended: in our DOSBox recording
  with music on, card C1 stayed 24 s, where the waits give 3. With music off (MARTIAN.EXE started with `N`) there
  is no such wait.

The parts, in order:
1. L0#0 at (0,0); song 1; faded in; the waiting keys read and dropped; 4000.
2. L1#0 at (0,0); faded in; 4000.
3. L2#0 at (15,0); song 2; faded in; 3000.
4. The fair. 10 frames i = 0-9: F0#0 (0,24), F1#0 (0,24), F2#(i mod 5) (0,24), F3#0 (190,24), F4#0 (240,24),
   F5#0 (0,24); 50 each. Then 80 frames i = 0-79: F0#0 (0,24), F1#0 (-i,24), F1#1 (320-i,24), F2#(i mod 5)
   (-2i,24), F3#0 (190-2i,24), F4#0 (240-2i,24), F5#0 (-3i,24), F5#1 (320-3i,24); each shown; 50 each (the
   frame-skip test counts these as i + 10). Then, unless a key, 1000.
5. Card C0.
6. Lowell, 20 frames i = 1-20: W0#0 (0,24), W0#i (0,24); 50 each.
7. Card C1.
8. The fuse, 28 frames i = 1-28: U0#0 (0,24), U0#i (0,24); song 3 before the first; 50 each.
9. Card C2.
10. The blast, 20 frames i = 0-19: F0#0 (0,24), F1#0 (-80,24), F1#1 (240,24), F3#0 (30,24), F4#0 (80,24); then
    H0#(i-1) (80,24) for i = 1-10, H1#(i-11) (80,24) for i = 11-19; a sound at i = 1 (0x10951 with DS:0x4cb;
    MD's sounds not built); song 4 before the first; 75 each.
11. Card C3.
12. The flight, 12 frames i = 0-11, in the view: T0#0 (0,24); T1#0 turned 0 degrees at scale 4i² with its hot
    spot at (270 - 4i², 140 - 2i²) (scale 0 draws nothing); song 5 before the first; 5 each.
13. The cabin, 30 frames i = 0-29, in the view: B0#0 (0,24); B1#((i+2) mod 15) (116,28); B1#(i mod 15) (222,53);
    turned at scale 256: B3#0 by 32i mod 360 at (64i - 900, 16i - 150), B4#0 by 16i mod 360 at (32i + 62, 8i + 15
    for i up to 6, 4i + 15 after), B5#0 by 32i mod 360 at (32i - 150, 8i), B6#0 by 16i mod 360 at (32i - 500, 4i);
    then B2#0 turned 0 degrees at scale 256 + 64i at (-4i, 2i² + 50); song 6 before the first; 5 each.
14. Card C4.
15. Mars: M0#0 and M0#1 at (0,24) (the whole buffer: row 152 too); song 7; faded in; 80. Then for a = -1, 0, 1,
    for b = 0-2, for s = -1, 0, 1, 2: M0#0 (0,24), M0#(3 - |s|) (0,24) (the glint: shapes 2, 3, 2, 1); shown;
    80 when a = 0, else 20 (the skip test counts (a+1)12 + 4b + s + 1); after each b, unless a key, 420 when a = 0,
    else 60; after each a, unless a key, 1000.
16. Card C5. Then (0x7e3e), with music on: unless a key came since song 7 began, the wait for its end (0x11f74);
    the music stopped (0x118fc with 0); fade out (5a); back.

From the menu (0x5b11-0x5bb1): Backspace, or 120 seconds with no key (DOS's clock in whole seconds: from 120 to 121
s after the menu was last drawn; any key draws it again), plays the introduction; then the menu is drawn again at
once, its bar where it was.

### 5f. The Origin opening (0xd9fe)
At every start-up MARTIAN.EXE plays the Origin FX opening (called at 0x59da, before the introduction at 0x59fd).
It is SE's opening (SAVAGE.EXE 0x6fcd, design/se_origin_fx.md): the two modules compared instruction by
instruction are the same code with their addresses moved, and their tables are the same. The pictures are
TITLE.LZC with STRAX.PAL; items 0-11 are byte for byte SE's, and item 12, the globe the logo rises from behind in
SE, is Mars here. The song is STRX_MUS item 0, byte for byte SE's opening song, so the song's cues pace the scenes
as in SE. A key ends it (its end sequence runs), and the introduction follows, as in SE.

### 5g. The songs
MARTIAN.EXE's player has SAVAGE.EXE's calls (formats/se_music.md): **play** (0x11eb8: the song playing stopped,
the new one started), **fade out** over n ticks (0x118fc; it returns at once; 0 stops the music at once) and
**wait for the mark** (0x11f74, §5e). Nothing is played, faded or waited for with music off (DS:0x422a not 1).
| MDD_MUS item | Played |
|---|---|
| 0-6 | the introduction's songs 1-7 (§5e): the first logo, the plate, the fuse, the blast, the flight, the cabin, Mars |
| 7 | Create Character: after the numbers are rolled (0x867e); faded (120) when the interview ends (0x9252) |
| 8 | Run Introduction: after scene 1's first fade (5a); About: before its first drawing (5d), faded (120) at its end |
| 9 | scene 3, with its first fade |
| 10 | scene 4, with its first frame |
| 11 | the ending (§5h) |

- The menu starts no song. The music is stopped (0x118fc with 0) after the introduction at start-up (0x5a05) and
  after every action of the menu, the introduction replayed by Backspace or the idle clock included (0x5c3e).
- STRX_MUS item 0 is the opening's (§5f). MUSIC.LZC holds the game's songs (GAME.EXE's; §9).
- MD.TIM has SAVAGE.TIM's layout: item 0 the MT-32's timbres and patches (50 of each), sent to the MT-32 when the
  program starts; item 2 the PC speaker's records.

### 5h. The ending (0x5c84-0x675d)
GAME.EXE ends the game (md_scenes.md: the ruby slippers' Y, or the talk's deferred action 9: song 12, the temporary
files deleted) by running MARTIAN.EXE with the argument `!`. MARTIAN.EXE then (0x597c) loads MD_TITLE.PAL's palette,
runs the ending, stops the music (0x118fc with 0), shows About (§5d, its own song) and ends (0x53cf): back to DOS.

The ending reads the first 0x1cf1 bytes of `savegame\objlist`; if that fails it does nothing more (About still
follows). The Avatar's shape word (objlist 0x402, actor 1's) picks the Avatar's picture in scenes 1, 4 and 5: shape
1 when its object number is 0x157, shape 2 otherwise (below, `A` = that shape). SCENETXT item 3's lines 0-9 are the
words (line 0 is the item's first line here); each frame's line is centred from (0,160) in colour 4, as the story's
(§5a). The pieces, frames, fades and waits are the story's (§5a): `E.k#s` = ENDGAME item k, shape s; `G.1#s` =
MOONGATE item 1. ENDGAME's items are read as each scene needs them and dropped after it. With music on, the song
playing is stopped and MDD_MUS item 11 started before the first frame (§5g).

A wait answering -1 (Esc, Ctrl-E, Ctrl-Q, Alt-X) ends the ending at once, no fade (About follows); a wait answering
1 (another key) ends the run it is in, and the pause after the run when there is one.

1. **The phlogistonite** (E.0): i = 0-1: F(E.0#0 (0,24), E.0#A (155,151), L i): faded in at i = 0, else shown after
   the retrace; 6000.
2. **The launch** (E.1): i = -1 .. 39: F(E.1#0 at ((i + 2) mod 5 - 2, (i + 3) mod 4 + 23) (the ground shaking);
   when 0 <= i <= 12 also E.1#1 turned (§5a's turned shape) at (105 + 2i²/3, 112 - i²), angle 0, scale 16 + 2i²
   (256 = as stored), and E.1#(i/2 + 2) at (105,112); L 2): faded in at i = -1, else shown after the retrace; 100.
   Then, unless a key ended it, 2000. (Divisions truncate.)
3. **The splash-down** (E.2): k = 0-9, i = 0-3: F(E.2#0 (0,24), E.2#(|2 - i| + 1) (170,150), L (k <= 4 ? 3 : 4)):
   faded in at the first, else shown after the retrace; 300. A key ends both loops; no pause after.
4. **The heroes** (E.3): F(E.3#0 (0,24), E.3#A (190,151), L 5) faded in; 6000; fade out.
5. **The photograph** (E.4, G.1): i = 0-79: at i = 40, E.4#5 at (0,24) alone, shown at once (no retrace), a fade
   out, a wait of 10 (a key ends the run there). Otherwise F(E.4#0 (0,24), G.1#(i mod 8) (35,135), E.4#A (195,151),
   E.4#(38 <= i <= 42 ? 4 : 3) (75,151), L (i <= 39 ? 6 : 7)), then a retrace; at i = 0 and i = 41 faded in, else
   a second retrace and shown; 100. After the run a fade out.
6. **The dust** (E.5-E.8): i = 0-62: F(E.5#0 (0,24), E.7#min(i/8, 4) (240,140), when i < 56 E.8#max(i - 50, 0)
   (0,140), five copies of E.6#0 at (x - r, 24 - q) with x = 340 - 10i, 420 - 20i, 500 - 30i, 580 - 30i, 660 - 20i,
   r a random number 0-19 and q one 0-9, drawn for each copy (0xe59f, both ends included), L (i <= 61 ? 8 : 9)):
   faded in at i = 0, else shown after the retrace; 50. Then, unless a key ended it, 6000. With music on the song
   fades over 120 ticks; a fade out.

**Ours** (md_ending, md_end_film): run from the game layer's ending when the game is won (md_finale), with VGA's
256 colours (the ST: §9); the Avatar's picture from actor 1 as it is (DOS reads the saved objlist, the same shape
once a game is saved; a missing objlist, which skips DOS's film, cannot happen in ours); then About and the desktop.
The song's fade is a cut (§9). Checked 2026-12-11 against DOS recorded in DOSBox-X (`MARTIAN.EXE !` on a saved
game): the same six scenes, pictures, lines and order; the stills of scenes 1 and 4 identical pixel for pixel but
for DOS's mouse pointer (palettes compared to 4 bits a component); each scene's length close to DOSBox's slow 386
(DOS 14, 8, 16, 7.5, 18, 15 s; ours on a 4 MB TT 13, 10, 14, 7, 15, 15 s; a 4 MB Falcon slower in scenes 3 and 5).
The player's build on a stock 4 MB TT: 526 KB free at the save template, every picture loaded.

## 6. Continue Game
MARTIAN.EXE runs GAME.EXE. GAME.EXE (0x3c3e), with objlist 0x1d28 = 0, prints
`You must first create a character. ` (a space at the end) and waits for a key with its spinning mark after it,
then runs MARTIAN.EXE again. On screen meanwhile (DOSBox capture): only the frame (MDSCREEN item 0 over black),
the levers (all up) and the scroll filled with its colour, holding the words and the mark; no map, no party, no
prompt, no mouse pointer. A fresh MARTIAN.EXE plays its opening and the introduction again (ours too).

## 7. Ours
- The pack: the front-end block (`CSFE`, as SE's, up to 255 items) in MD's numbering: palette 0 MD_TITLE, 1 STRAX;
  groups (0,0) MDMENU, (1,0-2) CREATE, (2,0-5) SCENETXT, (4,0) FONTS item 0; the songs in group 6 (0-15 MUSIC.LZC,
  19 STRX_MUS item 0, 20-31 MDD_MUS items 0-11); TITLE items 0-12 as group 23; MD.TIM items 0 and 2 as (24,0) and
  (24,2) (SE's timbres are group 8, which is SCENE1 in MD's pack); ENDGAME items 0-8 as group 25 (§5h). Groups are read from the pack one by one when
  used, so the songs cost disk, not memory. A `CMID` block (empty for now, the
  scenes in play to come) follows it; an empty one costs no memory (the 23 KB picture buffer is taken only for a
  block with scenes: without that, a 4 MB Falcon lost room for the save template).
- Boot: with MENU.REQ and 256 colours, MD's menu runs (§2); Continue Game starts play: the last save, or a made
  character (§4's numbers applied at play start).
- DOS writes the new character into the save at once. Ours writes a save (the last slot used) when play starts with
  a made character, silently; so after quitting, Continue Game resumes it, as in DOS. Not the same: a character
  made and then left at the menu (Ctrl-Q) is lost.
- Continue Game with no character made: §6's screen, then the menu again.
- Not as DOS, on purpose: DOS lets an extended key answer when its scan code is 0x61 or 0x62 (a PC's Ctrl-F4 and
  Ctrl-F5 answer A and B); on the Atari those codes are Undo and Help, so ours takes letters only.

- The story: the pack holds SCENE1, SCENE2, SCENE3, SCENE4A, SCENE4B and MOONGATE as groups 8-13 (about 950 KB
  more in MD's pack; with too little memory to hold the front end it is read from the pack as needed, as SE's).
  Played as §5; the menu fades in from black the first time it is shown (0x5a4f), and after the story it is shown
  again at once. Not the same as DOS, for speed only: a scene's pictures are kept (Drawing, below); only the parts of a frame that changed are copied to the screen; when showing the screen takes
  longer than a retrace, a fade's steps that fell due meanwhile are taken together (every step is taken). On a
  stock Falcon and a 4 MB TT the whole story plays with every picture and returns to the menu.

- About: MARS is group 14 of the pack. Ours copies only the lines' columns (x 0 to the widest line's end) to the
  screen each frame, as the picture beside them does not change.

- The introduction: LOGOS, FAIR, CREDITS, LOWELL, FUSE, FLASH, FLIGHT and CABIN are groups 15-22 of the pack (about
  650 KB more in MD's pack; read from the pack as needed where memory is short, as the story). Played as §5e at
  start-up, after the Origin opening, and from the menu on Backspace or after 120 seconds with no key. Esc (or
  Ctrl-E, Ctrl-Q, Alt-X) ends it.
- The Origin opening: SE's (design/se_origin_fx.md §13), with MD's TITLE (group 23), palette 1 and the song SE's
  opening plays, at a step every 73 ms (as SE's: rules/md_deviations.md 13).
- The songs (§5g) through the sequencer SE's songs use: on MIDI out (MT-32, with MD.TIM's timbres sent at start-up,
  or General MIDI) and on the PSG; with DMA music chosen, MD has no rendered songs yet, so the PSG plays them. A
  fade (120 ticks in DOS) is a cut in ours (rules/md_deviations.md, "Not yet as DOS"). The introduction's waits for
  a song's end are DOS's: ours holds the picture until the song before has passed its end or its loop jump.
- Drawing (the story, About and the introduction): a picture is drawn straight from its blocks the first time it is
  used (so a block's pixel of index 255 is drawn, as DOS draws it: CREDITS item 2 has 12; formats/shapes.md); used
  again, it is kept decoded, as rows of pixel runs, while 160 KB of memory stays free. A frame that covers the
  view with an opaque picture clears only the rows outside it.
- Not the same as DOS, for speed only: a run's frame j falls due (j + 1) x (its wait + 14 ms) after the run began;
  a frame that is not yet drawn when a later one falls due is left out (the first and the last never are), as
  DOS's own step k leaves frames out on a slow PC (§5e). Mars's glint leaves none out: its waits are shortened
  instead. Without songs, on a 4 MB Falcon (the player's build) the introduction takes about 73 s from the first
  logo to the menu (counted in frames: Hatari's Falcon runs at 50 Hz, though its recordings are labelled 60 frames
  a second); DOS on the slow 386 we recorded (DOSBox-X, 6000 cycles, music off) about 71 s. (An earlier "about
  68 s" here was not counted in frames.)
- On the Falcon's true colour (where a palette shows only when the screen is copied again) a fade copies the
  whole screen each step: the logos and cards fill rows 0-23, above the view.
- Memory: it plays whole on a 4 MB Falcon and a 4 MB TT. In the player's build (make release) both then keep room
  for the save template (405 KB and 322 KB free at it); the dev build, with its test hooks, does not (73 KB on the
  4 MB Falcon, under the template's 94 KB).

## 7a. The ST (16 colours)
As SE's front end on the ST (design/se_front_end.md "The ST"): each screen shows in 16 colours of its own, chosen on
the host from the pictures the screen draws under its palette (palette_lowcolor.md's method: a weighted median cut,
snapped to the ST's 3-bit levels), with colour 0 kept exact and moved to register 0 (the ST's border). mkworld writes
them as the front-end block's group (7, k), 48 + 256 bytes each (the 16 levels, then the 256 -> 16 table); MD's
numbering leaves group 7 free. Every screen counts colour 0 at 1/100 of the rest, and the words' colours each at 1/40,
so each keeps a slot. A picture counted "x16" with its uncovered pixels as colour 0 is a screen's background; frames
and moving parts count x8.

| k | screen | counted |
|---|---|---|
| 0 | the Origin opening (STRAX.PAL) | TITLE as SE's opening (its sky and Mars x16, the logo x32, the frames x8) |
| 1 | the menu | MDMENU 0; the words' colour 15 (the refusal) |
| 2 | About | MARS 0 shapes 0-1; the credits' 6 and 14 |
| 3 | Create Character | CREATE 0, 1 (x16), 2 (x8); 4, 6 and 14 |
| 4 | the story's scene 1 | SCENE1 0, 5, 7 (x16), the rest x8; 2, 9 and 14 |
| 5 | scene 2's map | SCENE2 0; 9 (the dots) |
| 6 | scene 2's walk | SCENE2 1-2 (x16), 3-4 (x8) |
| 7 | scene 3 | SCENE3 0, 4 (x16), 1-3 and MOONGATE 1, 2, 4 (x8); 2 and 14 |
| 8 | scene 4 | SCENE4A 0, 7-9 (x16), the rest of 4A, SCENE4B 0-2 and MOONGATE 0, 1, 3, 5 (x8); 2, 4, 6, 7, 9, 11 and 14 |
| 9-11 | the logos | LOGOS 0, 1, 2 |
| 12 | the fair | FAIR 0 (x16), 1-5 (x8) |
| 13 | the cards | CREDITS 0-5; 15 (the white they come from) |
| 14 | Lowell | LOWELL 0: shape 0 (x16), its frames (x8) |
| 15 | the fuse | FUSE 0 likewise |
| 16 | the blast | FAIR 0 (x16), 1, 3, 4 and FLASH 0-1 (x8) |
| 17 | the flight | FLIGHT 0 (x16), 1 (x8) |
| 18 | the cabin | CABIN 0 (x16), 1-6 (x8) |
| 19 | Mars | MARS 0 shapes 0-3 |
| 20-25 | the ending's scenes 1-6 | ENDGAME 0, 1, 2, 3, 4 with MOONGATE 1 (x8), 5 with 6-8 (x8); 4 |

The engine reads a screen's 16 as it opens. A fade in sets all 16 to the colour of the screen's top-left pixel and
the table with it, shows the frame, then moves each of the 16 to its level over the time the VGA's fade takes (the
cards: from white); a fade out moves them to colour 0's level. Where DOS shows a screen without a fade (the menu
again after an action, Create Character), its 16 are set at once.

On an 8 MHz 68000 a frame of the film takes 0.15-0.4 s to draw and show, where DOS's come every 64-314 ms. The film
keeps DOS's clock (§7: a frame that falls late is skipped), so a scene lasts about as long as DOS's and its movement is
coarser. Ours, to keep it so:
- A picture is drawn straight from its blocks until its third draw, then from a kept copy; keeping one costs a decode
  and three walks of its blocks, over a second for a scene's ground. The holds before the animated scenes ready the
  pictures that move (`mds_hold`): scene 1's last 6 s those of the launch and the splash-down (whose own hold, 2 s, is
  too short), the heroes' 6 s the photograph's and the dust's ground and cloud. Those scenes' pictures are kept until
  the next scene is readied. The hold is no longer than DOS's when the readying fits in it.
- The film's captions are drawn with each glyph clipped once, and a one-palette screen goes to the ST's planes
  through a table folded with its 256 -> 16 table (performance.md, 2026-12-11).
- About (from the menu and after the film) keeps the same clock (§5d): about 31 s on the ST, not a quarter of an hour.

Measured on an emulated STE (US TOS, 60 Hz), black to black, the next scene's first frame included: scenes 1-6
14.4, 8.9, 15.8, 8.7, 9.1 + 7.9 (the photograph, the flash between) and 13.0 s; DOS's, from the waits and frame
counts, about 12.4, 7.5, 13.5, 7.6, 6.5 + 6.2 and 11.5 s.

## 8. Checked against DOS (pixel by pixel, the 320x200 screens)
- The menu with Run Introduction lit and with Create Character lit: identical.
- Creation's first three pages (narration, narration, Freud's greeting): identical.
- The name's page with "Test" typed, the mark both on and off: identical but for Freud's eyes: ours caught a blink
  as the page began (a matter of when the keys came: §4b), DOS did not. With the same timing as DOS (over 150
  ticks before the writing page, a key at once there) the hand and the face 1 match too.
- The "Run INSTALL" screen: as §4 (the words' layout as the rule gives).
- GAME.EXE's refusal: identical to the DOS capture, the mark aside (the DOS captures caught it half redrawn; its
  frames are glyphs 5-8 of the game font, as ours).
- The story: both played through with a screenshot every 3 s (ours on a stock Falcon); each DOS shot matched to the
  nearest of ours: every still frame (the four scenes' lines, close-ups and rooms, 50 shots) identical; those that
  differ are moments inside an animation (the walk, the gate, the coils) caught at different frames. Before this
  check ours showed the story at about 60% brightness: a fade's last steps were lost while the screen was being
  shown (fixed).
- About: DOS recorded at 15 frames a second for 47 s; 14 shots of ours on a stock Falcon each matched to the nearest
  DOS frame: the 8 within DOS's recording identical (one other caught mid-update), the scroll's pixel rows included.
- The turned letter: DOS's frames of it (DOSBox recording at 15 frames a second) against ours computed on the
  host: the same pivot, steps and swing; a pixel or so apart at the edges.
- The introduction: DOS (MARTIAN.EXE `N`, music off, so no song holds a card) recorded at 15 frames a second from
  start-up to the menu; ours shot every 1.55 s on a stock Falcon, 60 shots, each matched to the nearest DOS frame:
  55 identical (every logo and card, card C2 with its 12 pixels of index 255; frames of the fair, Lowell, the fuse,
  the blast, the flight, the cabin and Mars; the menu after), the other 5 caught mid-fade or mid-animation (the
  plate fading in, the fair between two of DOS's steps, Lowell's lamp, card C1 and the cabin fading in). The pieces
  were also drawn on the host both ways (straight from the blocks, and from the kept rows of runs), 422 shapes of
  the front end's files: identical.
- The story again after the drawing changed (shots every 3 s, as before): every still frame identical; the few
  that differ are moments inside an animation (the route's dots, two more of them in ours at that instant).
- The opening and the songs (2026-12-10): ours recorded from start-up on a 4 MB Falcon and a 4 MB TT (the player's
  build; PSG): the opening's scenes in SE's order with Mars (the orchestra, the conductor, the zoom, Mars, the logo
  rising, the fireworks), then the introduction. The songs hold the pictures as in DOS: from the first logo to the
  plate (song 1 is 14.2 s long) 14.3 s on both machines, DOS about 14 s; from the plate to the fuse (song 2, 49.8 s)
  49.9 s on the Falcon, DOS about 49 s (card C1 held to the song's end; how long it shows depends on how fast the
  fair before it is drawn). Times counted in frames (the Falcon 50 Hz, the TT 60 Hz). With the MT-32 chosen
  (Hatari's MIDI trace): MD.TIM's 50 timbres and 50 patches sent at start-up (the first timbres "Thud",
  "Takedamage", "Givedam"), then the opening's and the introduction's notes on channels 1-8.

## 9. Not built yet (order of work)
1. The coils' crackle and the blast's sound; a song's fade (a cut in ours, for SE too); SUPERTM's exact rule for a
   turned shape's pixels (5a), which the introduction, the opening and the ending also use.
2. GAME.EXE's scenes in play (MIDGAME1-D) and the game's songs (MUSIC.LZC on MIDI out and the PSG, as SE's); the
   morning tune after a rest (md_rest.md). (Built 2026-12-11, md_scenes.md.)
3. The ending: built 2026-12-11 (§5h).
4. The front end on the ST (16 colours): built 2026-12-11 (§7a).
5. The save written at creation rather than at play start (§7).

## Status
IN PROGRESS: the menu, Create Character, Continue Game, Run Introduction (the story), About and the introduction
DONE and checked (2026-12-09); the Origin opening and the front end's songs DONE (2026-12-10); the ending DONE and
checked (2026-12-11, §5h); the rest in §9.
