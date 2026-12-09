# Martian Dreams' front end: findings and plan

Checklist item 13h (docs/design/se_md_checklist.md). As in SE (design/se_front_end.md), DOS MD's front end is its
own program, MARTIAN.EXE (Turbo C++ 1990, not packed; image = the file from 0x1400, DGROUP segment 0x172a, so data
at image 0x172a0; unpacked copy outside the repo at `~/src/u6e-re/dos/martian.bin`). It plays the Origin opening
and the introduction, then shows the menu: Run Introduction (the story), Create Character, Continue Game (runs
GAME.EXE) and About. It is run again for the ending, and by GAME.EXE when no character has been made.
Implemented by: /tools mkworld.c (`convert_mdfe`: the pack's front-end block), render/gamedemo.c (`md_run_menu`,
`md_run_create`, `mdc_show`, `mdc_tree`, `md_cc_apply`, `md_halt_screen`).

> Provenance
> - Derived from : the user's own DOS Martian Dreams: MARTIAN.EXE and GAME.EXE read (objdump -m i8086); every
>   front-end file decoded with our LZC and shape readers; both programs run in DOSBox-X on a copy in the scratch
>   area (never the original folder), recorded and captured
> - References   : none beyond our own SE work
> - Tools        : objdump; our u6lzc/u6shape decoders; DOSBox-X + Xvfb + ffmpeg; Hatari (Falcon) for ours
> - Validated by  : the menu (both bars), creation's first three screens and its name entry, the "Run INSTALL"
>   refusal and GAME.EXE's "You must first create a character." screen compared pixel by pixel with DOSBox
>   captures (§7); the answers' paths, the made character's numbers and the refusal's test by `make check-md-use`
>   (`fe tree`, `fe apply`, `fe refuses`); a character made in ours played: STR/DEX/INT/HP/level/experience as
>   the rules give
> - Confidence   : confirmed for the menu, creation and Continue Game; probable for the files table entries not
>   yet used; the opening, the introduction, About and the ending are not yet read in detail
> - Last updated : 2026-12-09

## Files it reads
| File | What (decoded with our LZC + shape readers) |
|---|---|
| CONFIG.MD | the sound setup (11 bytes of text) |
| FONTS.LZC | the fonts (shared with GAME.EXE); item 0 is the front end's one font (§3) |
| MD.TIM | 19425 bytes, timing (not yet read) |
| MD_TITLE.PAL, STRAX.PAL | Deluxe Paint IFF `FORM PBM` files; the palette is the CMAP chunk's 768 bytes (file offset 0x30), 8 bits a component (shifted right 2 for the VGA's 6) |
| TITLE.LZC | 13 items, the Origin opening with STRAX.PAL (item 0: 320x128 + 3 parts; 1-11 animation frames; 12: 182x128) |
| LOGOS.LZC | 3 pictures: 320x185, 320x200, 294x200 ("Origin and Lord British present", "An Ultima Worlds of Adventure game") |
| MDMENU.LZC | the menu: item 0, shape 0 the 320x200 background, shapes 1 and 2 the bar (266x19) unlit and lit |
| CREDITS.LZC | 6 pictures 320x200: the introduction's caption screens, the words drawn into the picture, a frame left for the scene |
| FAIR.LZC, LOWELL.LZC, FUSE.LZC, FLASH.LZC, FLIGHT.LZC, CABIN.LZC, MARS.LZC | the introduction's scenes: pictures and animation frames, mostly 320x128 or 239x128 |
| CREATE.LZC | character creation (§4): item 0 six 320x128 shapes (the cabin; Freud's face in five poses, each drawing only 160-187 x 24-46), item 1 a 72x43 part (his hand on the clipboard), item 2 seven 27x29 shapes (the writing hand; the seventh 33x29) |
| SCENE1-3.LZC, SCENE4A/4B.LZC, SCENETXT.LZC | the story (Run Introduction); SCENETXT holds the words: 6 items, lines ending CR LF; item 5 is the interview's |
| ENDGAME.LZC, MOONGATE.LZC | the ending's pictures and animations |
| MDD_MUS.LZC | 12 standard MIDI files (`MThd`), the front end's songs |
| STRX_MUS.LZC | 2 standard MIDI files, the opening's song |
| STRAX.DRV, TM.DRV, SUPERTM.DRV | sound drivers (DOS only) |

In play, GAME.EXE's own scenes: MIDGAME1-D.LZC (each: item 0 `bogus!`, then five items a scene: three text pages,
a 160x144 picture, an optional second picture), and MUSIC.LZC (16 standard MIDI files, the game's songs).

## 1. Where things are in MARTIAN.EXE (image addresses)
- 0x5777: main: CONFIG.MD, FONTS.LZC, MD.TIM, the palettes, the Origin opening (0xd9fe, TITLE.LZC with STRAX.PAL),
  the introduction (0x675e), then the menu (0x5a0c-0x5c5a, §2).
- 0x5c1a: Continue Game runs GAME.EXE (0x12c4); MARTIAN.EXE ends there.
- 0x5c85-0x6700: the ending; it reads SAVEGAME\OBJLIST first (SCENETXT, ENDGAME.LZC, MOONGATE.LZC).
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

## 5. Continue Game
MARTIAN.EXE runs GAME.EXE. GAME.EXE (0x3c3e), with objlist 0x1d28 = 0, prints
`You must first create a character. ` (a space at the end) and waits for a key with its spinning mark after it,
then runs MARTIAN.EXE again. On screen meanwhile (DOSBox capture): only the frame (MDSCREEN item 0 over black),
the levers (all up) and the scroll filled with its colour, holding the words and the mark; no map, no party, no
prompt, no mouse pointer. A fresh MARTIAN.EXE plays its opening again (ours: not built yet, so straight to the menu).

## 6. Ours
- The pack: the front-end block (`CSFE`, as SE's, up to 255 items) in MD's numbering: palette 0 MD_TITLE, 1 STRAX;
  groups (0,0) MDMENU, (1,0-2) CREATE, (2,0-5) SCENETXT, (4,0) FONTS item 0. A `CMID` block (empty for now, the
  scenes in play to come) follows it; an empty one costs no memory (the 23 KB picture buffer is taken only for a
  block with scenes: without that, a 4 MB Falcon lost room for the save template).
- Boot: with MENU.REQ and 256 colours, MD's menu runs (§2); Continue Game starts play: the last save, or a made
  character (§4's numbers applied at play start).
- DOS writes the new character into the save at once. Ours writes a save (the last slot used) when play starts with
  a made character, silently; so after quitting, Continue Game resumes it, as in DOS. Not the same: a character
  made and then left at the menu (Ctrl-Q) is lost.
- Continue Game with no character made: §5's screen, then the menu again.
- Not as DOS, on purpose: DOS lets an extended key answer when its scan code is 0x61 or 0x62 (a PC's Ctrl-F4 and
  Ctrl-F5 answer A and B); on the Atari those codes are Undo and Help, so ours takes letters only.

## 7. Checked against DOS (pixel by pixel, the 320x200 screens)
- The menu with Run Introduction lit and with Create Character lit: identical.
- Creation's first three pages (narration, narration, Freud's greeting): identical.
- The name's page with "Test" typed, the mark both on and off: identical but for Freud's eyes: ours caught a blink
  as the page began (a matter of when the keys came: §4b), DOS did not. With the same timing as DOS (over 150
  ticks before the writing page, a key at once there) the hand and the face 1 match too.
- The "Run INSTALL" screen: as §4 (the words' layout as the rule gives).
- GAME.EXE's refusal: identical to the DOS capture, the mark aside (the DOS captures caught it half redrawn; its
  frames are glyphs 5-8 of the game font, as ours).

## 8. Not built yet (order of work)
1. Run Introduction (the story, 0x9266), About (0xc90b), the idle introduction (0x675e) and the Origin opening
   (0xd9fe); the menu's songs (MDD_MUS) and the opening's (STRX_MUS).
2. GAME.EXE's scenes in play (MIDGAME1-D) and the game's songs (MUSIC.LZC on MIDI out and the PSG, as SE's); the
   morning tune after a rest (md_rest.md).
3. The ending.
4. The front end on the ST (16 colours): today it runs only with 256 colours.
5. The save written at creation rather than at play start (§6).

## Status
IN PROGRESS: the menu, Create Character and Continue Game DONE and checked (2026-12-09); the rest in §8.
