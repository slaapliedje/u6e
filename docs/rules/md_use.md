# Rules: Martian Dreams U)se

Games: Martian Dreams (U6's U)se is usecode_use.md, Savage Empire's se_use.md)
Implemented by: /render gamedemo.c — `gl_md` `.use` / `.use_pack` (`md_use_map`, `md_use_pack`, `md_use_go`,
`md_use_target`, the picker's tile `g_md_ctx`/`g_md_cty`/`g_md_far` set by `se_on_map`), the tables `MD_USES`
and `MD_RULES`; rule 60 `md_h_pour`; rule 2 `md_h_ready`; rules 68-69 `md_h_mirror`, the dreams' `md_dream_free`; 66 `md_h_spit`, 67 `md_h_slippers`, 71
  `md_h_buckets`, 74 `md_h_air` / `md_revive`, 3 and 57 `md_h_play`; rule 1 `md_h_read` and the reading window `md_book_view` (the texts: mkworld's
`extract_books_lzc`, the pack's U6BK section); the lights `md_light_with`, `md_h_douse`, `md_h_burn`,
`md_pyre`, `md_h_oil`, and `gl_md` `.take_off` / `.burn_tick` / `.ambient` (`md_take_off`, `md_burn_tick`,
`md_ambient`); a readied thing's quality `g_md_q`
Tracked in: /docs/INDEX.md · Checklist: design/se_md_checklist.md item 13d

> Provenance
> - Derived from : READING the user's own DOS Martian Dreams GAME.EXE (md.bin): U)se 0x261ac, the dispatch
>                  0x25f0d and its helpers 0x25c31 (gather), 0x25cfe (asks?), 0x25dcd/0x25d73 (match), 0x25e6d/
>                  0x25e47 (choose), the target picker 0x25972 (and its wrapper 0x25b9f); the tables at image 0x2e080 (objects) and 0x2e670 (rules); the handlers in
>                  the overlays 84, 86, 93 and 95 (addresses below are the overlays' linear addresses, md_ovl.bin);
>                  for reading the handler 0x5afc1, the window set-up 0x39ef (window 0xebe2), the text routine's page count
>                  (0x2502c) and wait (0x243e9), MDTEXT.LZC; for the lights also the time routine 0x12b27 (the burn-down, the level of light 0x138f8), the
>                  unready routine 0x221e8 / 0x2213d, the find routine 0x1bc7e, the lists DS:0xd80 (unlit lights),
>                  DS:0xd8a (lit lights), DS:0xd94 (what burns) and the creature table at 0x2de50 (flags at +0x1c6).
>                  The disassembly stays outside the repo.
> - References   : se_use.md (Savage Empire: one switch, not a table)
> - Tools        : objdump -m i8086; the RE workspace's mdread.py, md_usetab.py; tools/objsurvey (names)
> - Validated by : `make check-md-use` (MD use ... wants)
> - Confidence   : probable (read, not yet watched in DOS)
> - Last updated : 2026-12-19 (§3f: the burn-out line after the turn's own); 2026-12-15 (§3f, §3i: slips 30-31 built, the user's choice); 2026-12-14 (§3ag the gate's frames: a frame 0 or 1 piece takes two balls; §3ae the barge's lever built); 2026-12-08 (the target picker §2a; rule 60 §3j; reading §3k; readied by use §3l; the tent read §3m; the
>                  manuscript and the mirror §3n; the spittoon, slippers, buckets, valve and air bottle §3o-§3s; the instruments §3t;
>                  2026-12-13: the drill finds a larger thing's part in front, §3ai)

## 1. The front (0x261ac)

1. The thing under the cursor; an actor gives way to the thing under it, and so does a thing whose tile has
   tile flag 3 bit 0x10 (as SE). None: `nothing!`
2. Its name and a new line. Not carried: in reach, else `Out of range!` (no sound). The reach is measured from the
   acting member (DS:0x4ea4 at DS:0x167a; 7d1:35a8) and is 1, plus that member's level when its berry count A is
   not 0 (0x262bf: the far-reaching power, md_combat.md §5a); no line of sight is asked. From afar (over 1) sound
   50 (0x26326). Built 2026-12-14 (before, only the next tile: found by the bot in Wells' dream).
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
4. A new line (DS:0x1cba; also when nothing was asked, so a blank line follows the front's name). Of what is left the rule whose lists are most particular wins (each list scores: a list of
   kinds 2, none asked 1, anything 0; the On and To scores are added; on a tie the later rule wins). Its
   handler is called with the thing, the target (or none) and the second target (or none).

An actor is a target by its own kind (actors are objects 0-255 in MD's object table).

### 2a. The target picker (0x25972; the wrapper 0x25b9f passes the acting member's place)
After the prompt (`On - `, or `To -` and a new line) a target is picked:
- Cancelled: `nothing!`, and the U)se ends.
- A thing (or an actor): its name, bare (no article: 0x1f7e9), and a new line. Carried (status bits 0x18)
  it is in reach; on the map its distance from the acting member is measured (7d1:35a8).
- Bare ground under the crosshair: the name of its map tile (1534:1072 for the tile, 0x1f774 for the name)
  and a new line; the rules see the target as none (-1), so only rules that take anything or ask nothing are
  left (rule 60's film set, §3j).
- Out of reach: the reach is 1, plus the far-reaching power's level (md_look.md §5.1). Past it, and not on a
  neighbouring tile (1534:1129): `Out of range!` (sound 5), and the U)se ends.
- From afar (a distance over 1, only with the power) the dispatch plays sound 50 before the handler.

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
else bit 0x80 `It is apparently locked.`; else the door 227 without talk flag bit 0x04 of actor 115, the Martian tower (DS:0x6f39 = 0x6ec6 + 115), or the
closed door 179 without bit 0x10 there: `It has no power.` Nothing opens it by hand.

**What opens them (the view builder 0x1eea8, each time the view is built; the engine: after each turn).** Each door
227 while the underground power is on (actor 115's bit 0x04), and each closed door 179 while the surface power is
on (0x10), not locked (quality bit 0x80), lying from 5 west and north of the party to 6 east and south. Its frame
(0-3 shut, 4-7 moving, 8-11 open) has its facing in bit 1. The test for someone is the first actor on the tile, on
the party's level, not dead (1c111):
- Someone on the door: unless already open, it opens (frame 9 or 11), with the door's hiss (1fa9:afd,
  md_sound_effects.md §4) when it is in view; it opens even out of view.
- Otherwise "beside" is someone on either side of it across its facing: facing 0, the tiles north and south;
  facing 2, east and west (DS:0xae, 0xb2, 0xb6, 0xba). In view only (1b99b: within 5 of the party across and 4
  up and down, or one column further east for a double-width tile, one row further south for a double-height one),
  each change with the hiss:
  - shut, someone beside: it moves (frame 5 or 7);
  - moving, nobody beside: it shuts (1 or 3);
  - open, nobody beside: it moves (5 or 7).
So a door half-opens as someone comes up to it, opens as they step onto it, stays open while they stand beside it,
and closes behind them in two steps. The moving and open frames can be walked through (TILEFLAG), the shut ones
not. Until 2026-12-11 the engine had no such opening, so these doors stayed shut; until 2026-12-13 it ran only after a
command or a vehicle's move, not after a step on foot or a Pass, so walking up to one left it shut (found by the bot at
the power plant's oxium vault). Test hooks: `MD door opens as you come`, `MD door locked stays`, `MD door opens on a
pass`.

### 3d. The gate (rule 70: gate 181; handler 0x60c93)
Locked (quality bit 0x80): `It is apparently locked.` Else by frame:

| frame | becomes | moves |
|-------|---------|-------|
| 0 | 3 | stays |
| 1 | 3 | one tile west |
| 2, 3 | 1 | one tile east |
| 4, 5 | 7 | stays |
| 6, 7 | 5 | stays |

### 3e. Lights: lighting, refuelling, putting out (rules 28, 29, 30, 63)
A light's KIND says whether it burns: torches 109 / lit torch 110, candlestick 111 / lit candle 112, candelabra
113 / lit candelabra 114, oil lamp 115 / lit oil lamp 116, lantern 117 / lit lantern 118. Its QUALITY is its
fuel in minutes (the look reads it, md_look.md). A readied thing keeps its quality (and the save writes it).

**Lighting (rule 29, 0x5f4be): a lighter (matches 107, the tinder box 108 or a burning light) On an unlit light.**
1. The light in the pack goes into a hand of its carrier first: from a pile of torches a new torch (unburnt,
   1b09:12ee), anything else itself (the ready routine 2077:172c). No free hand: `Your hands are full.` (a line
   before; sound 5) and nothing more.
2. `(using <lighter>)` (DOS starts it with a back-quote, left out as in §3c); matches are named `a match`.
3. If the light has no fuel: the oil lamp and the lantern need a can of lamp oil 124 in the pack of whoever holds
   the light (on the map: the leader), at any depth but not readied (0x1bc7e). None: `There is no fuel.` (a line
   before; sound 5), and the light stays unlit (in the hand, if step 1 put it there); else one can is used. The
   new fuel: the oil lamp 255, the lantern 180, the candlestick and candelabra 100, a torch 180. A light with
   fuel left keeps it.
4. The light turns to its lit kind (its frame kept). A match used to light it is used up (one from the pile);
   the tinder box and a burning light are not.

**An unlit light used alone (rule 28, 0x5f75a):** the leader's tinder box, else a match, does step 1-4. Neither:
`Nothing to light the <name> with.` (a line before; sound 5).

**Lamp oil On the oil lamp or the lantern (rule 30, 0x5f7ce),** lit or not: the lantern with 126 or more, the oil
lamp with 178 or more: `It's already full.` (a line before; sound 5). Else one can is used and the fuel becomes
180 (lantern) or 255 (oil lamp).

**A burning light used On a burning light (rule 63, 0x5f340):**
- On another one: `It's already lit.`
- On itself: a lit torch (kind 110, any frame) in hand: `No.` (it is put out by taking it off, §3g); a lit
  torch on the map or in the pack is gone: `A torch burns out.` Any other light turns to its unlit kind, its
  fuel kept: `The <unlit name> is extinguished.`

### 3f. Burning down (the time routine 0x12b27)
The time routine runs with the minutes that pass; the turn loop calls it with one minute each time every actor
has used its movement points (0x1ad88), i.e. once a world turn. For each party member, each burning light in
hand (readied): half the time (a roll of 0 or 1) it burns: fuel over the minutes passed: the minutes are taken
off; else it runs out: the lit oil lamp and lit lantern turn unlit with no fuel, `The <unlit name> is out of
fuel.`; a lit torch, lit candle or lit candelabra is gone, `The <lit name> went out.` (DOS prints the name without
an article or capital, a slip the engine fixes; §6). Each line goes to the message scroll after what the turn's
command printed (`Party mode`, then `The lantern is out of fuel.`), not over it; until 2026-12-19 the engine's
message box showed only the light's line (found by the bot). Lights on the map or in the pack do not burn down. (The same routine's heat, cold and
air checks are item 13f's.)

### 3g. Taking off (the unready routine 0x221e8, 0x2213d)
`Unready-<name>`, a new line, then:
- the winged shoes 15: `They won't come off!` and they stay;
- a lit torch (110, frame 0): a blank line, `A torch burns out.`, and it is gone;
- any other burning light (DS:0xd8a): rule 63 on itself (`The <unlit name> is extinguished.`), then it comes
  off into the pack as anything does, its fuel kept.

### 3h. The level of light (0x138f8, at the end of the time routine)
While dreaming (DS:0x16aa bit 0x10) none of this runs and the level stays as the dream set it, 6 (md_dream.md §3).
Otherwise, by the clock (minutes since midnight): before 6:40 and after 18:00, 0; 6:40-7:19 (minutes-400)/10+2; 7:20-17:20
7 (full); 17:21-18:00 (1080-minutes)/10+2. Below the surface (any level over 0): 0. Then, under 4, the
brightest light any party member has readied sets it: the light bits of its tile (tile flags 2, bits 0-1): the
lit torch, candle and candelabra 1, the lit oil lamp and lantern 2. The view lights a radius of the level about
the leader (lighting.md §2). Lights on the map light their own tiles as in U6.

### 3i. A flame On anything (rule 19, 0x5f437)
Used by matches, the tinder box and the burning lights; nothing is used up.
- What burns (DS:0xd94: dollars 24, rubles 132, photograph 185, thread 62, box of cigars 101, matches 107, book
  148, map 150, note 151, wormsbane seeds 158, scroll 243, live Martian seed 252, pile of coal 444, huge lump of
  coal 447, chunk of ice 256 (sic)): `You incinerated the <name>.` (a line before), sound 9, and the whole of
  it is gone.
- Rubles: `The paper money flares into a great pyre!` On the map (0x52473) a fire starts on their tile and the
  pyre (0x5266c, 0x5252f) burns a generation at a time: on each burning tile sound 9; everyone standing there
  whose creature flags (0x2de50+0x1c6) have 0x80 or 0x4000 takes 1-10 (the routine 7d1:1d64, kind 3); DOS
  spares kind 343, the table's first entry, a slip the engine fixes (§6); everything there that burns is gone; for each pile of rubles burnt
  there, every one of the eight neighbouring tiles with rubles on it catches fire in the next generation; the
  fire then goes out. It ends when a generation sets nothing alight. Rubles in the pack: their carrier takes
  1-10 (§6) and they are gone.
- Anything else, actors included: `It has no effect.` (sound 5).

### 3j. Oil and potash poured (rule 60: lamp oil 124, potash 235; handler 0x60520)
- Potash not in frame 4: `It has no effect.`
- On bare ground (§2a): the map tile 8 (the dream's film set) frees Melies: actor 81's talk flag 0x40 is set
  (DS:0x6f17), his conversation (script 81) is held (the talk entry 0x576d7 with the actor: none of the
  player's checks, `No response.` and the like, for actors 0-255), and then DOS rescues him from the dream and the party
  wakes (overlay 83 entries 1 and 2: the dream rescue and the waking, built with the dream, item 13h). Any
  other ground: `It has no effect.`
- On a door (179, 227, 421, 152, 219, 222): rusted (quality 0xc0 and over): its quality gains 0x80, that is
  loses bit 0x80 and keeps 0x40 (0xc0 -> 0x40: neither locked nor rusted), `The door is unstuck.`, sound 4,
  and one of what was poured is used (one off a pile, else the thing). Otherwise `This door is not rusted.`
- On anything else, actors included: `It has no effect.` No sound in any of these.

### 3k. Reading (rule 1: book 148, note 151, scroll 243; handler 0x5afc1)
The text goes into its own window, DOS's window 0xebe2: columns 2-19 and rows 3-18 of the screen (8-px cells:
x 16-159, y 24-151, the map's place; 18 characters by 16 rows), which is cleared first and pages (window flag
0x10, below). What is read, by the thing's quality:
- **0: the affidavit**, built from strings in GAME.EXE: `--Affidavit--`, a blank line, `The undersigned do
  hereby vouch for the trust-` / `worthiness of <the player's name>, who bears this chit, commending same to
  the members of the Olympus Mons outpost.`, a blank line, `*Signed:`, then three lines: ` Richard Sherman`
  if actor 5's talk flag 0x08 is set (DS:0x6ecb), ` Capt. Gregory Duprey` if actor 25's (0x6edf), ` Doctor
  David Yellin` if actor 26's (0x6ee0), each an empty line otherwise; then a blank line and `*`. (DOS writes
  `$P` for the name and sets the talk's name pointer, DS:0xec2c = 0x50ce, before printing it.)
- **1 and over: text (quality - 1) of MDTEXT.LZC** (31 stored items: books, letters, Martian scrolls). DOS
  prints it line by line, each line as far as its LF (a line over 79 characters goes in pieces, which run
  on); what follows the last LF (a byte 0xFF in every item) is not printed. Lines end CR LF in the file.
- Not there: `You can't read it.`
Then `Press any key...` after a new line, and a key. The window goes, the map is drawn again, and a new line
goes into the message scroll.

**The page count** (the text routine 0x2502c, MD's form of U6's, converse.md §6d): a window with flag 0x10
counts the lines it puts out (each line break or wrap takes one); when the count runs out the routine waits
for a key with the arrow (the text font's glyph 1, blinking with 2), clears the window's bottom row, and sets
the count to the height less one. The reader starts the count at the window's height. MD's text routine has
no `*` wait: a `*` is a glyph like any other (a small star in MD's font, fonts.md). The engine pages as its
message scroll does: a window less one of lines at a time, the arrow on the row the next line goes to.

### 3l. Readied by using them (rule 2: rubber gloves 38, tongs 136, pool cue 401; handler 0x5b276)
- On the map: it goes into the acting member's pack (1b09:239c); too heavy: `You are carrying too much
  already.` (sound 5), and nothing more.
- Not readied: the ready routine (md_combat.md §1: `Ready-` and its name, its place, the tongs' `The tongs
  will now protect your hands.`) readies it onto whoever holds it.
- Readied already: nothing (the inventory is drawn again).

### 3m. The folded tent (rule 0: 106; handler 0x5ae00) — built (md_rest.md)
- In solo mode (DS:0x16a5 not 0xff): `Not while in solo mode!` (sound 5).
- In a dream (the acting member's index, DS:0x167a, equal to the party count DS:0x9cc0: the dreamer is
  past the party's list): `You can't sleep in a dream.` (sound 5).
- The place: the party's if the tent is carried, else the tent's own (x, y).
- The map window is worked out again (1b09:3e18, the 11x11 view) and 120e:221 is called (not read).
- The ground must be clear: the first thing in the box x-1..x+1, y-2..y (1b09:0xede) that is not a party
  member, not of a kind whose tile flag (DS:0x760a) has 0x10, and not a folded tent stops it: `The <name> is
  in the way.` (sound 5). Then the map tiles x-1..x by y-2..y: one whose tile flag (DS:-0x4b3c) has 0x02:
  `The ground is not flat enough.` (sound 5).
- Else the camp at (x, y): overlay 89 entry 3 (0x56a97), MD's resting (md_rest.md).

### 3n. The manuscript and the hand mirror (rules 68 and 69; handlers 0x60c06, 0x60c33)
Two more of the dream's puzzles, solved as the film set is (§3j): the dreamer's talk flag 0x40 is set, their
conversation is held, and then DOS rescues them and the party wakes (built with the dream, item 13h).
- Rule 68: the manuscript (88) On the mailbox (84): Clemens, actor 87 (DS:0x6f1d).
- Rule 69: the hand mirror (147), when the party stands at x 118-120, y 202-204 on level 2: Lowell, actor
  80 (DS:0x6f16). Anywhere else: `You see yourself.`

### 3o. The spittoon (rule 66: 286; handler 0x5ea08)
- The acting member gasping for air (their status bit 0x40, DS:0x3266: set by the time routine's air check
  with `<name> gasps for air!`, cleared with `<name> breathes easier!`, item 13f): `Your mouth is too dry.`
- Else `You spit into the spittoon.`

### 3p. The ruby slippers (rule 67: 12; handler 0x5ea3d)
- Not readied: readied as rule 2 does (§3l; DOS calls that handler, 2f8d:20, with no target).
- Readied, quality under 2: quality + 1, `Click.` (the heels clicked).
- Readied, quality 2 (the third click): `You may use the ruby slippers to go home. If you choose to, you may now
  view the Grand Finale.`, `Afterwards, you will exit to DOS. You will be able to resume play from your last
  saved game.` and `Would you like to see the Grand Finale now? If so, press Y. To resume play now, hit N: (Y
  N)`; a key until Y or N. N: the screen is set up again (0x564f7) and play goes on; Y: the Grand Finale
  (0x56548: its music 12, then MARTIAN.EXE `!`, the ending). N plays MIDGAMED first (0x564f7, md_scenes.md);
  each `*` of the first two paragraphs is a key.

### 3q. Pouring between buckets (rule 71: 160 On 160; handler 0x610ee)
The bucket's frame says what is in it (0 empty).
- On itself: `An item can't be placed inside itself!` (sound 5).
- The used bucket empty and the other full: the two swap parts, so the full one pours.
- Both full: `There is already something in the bucket.` (sound 5); both empty: `There is nothing in the
  bucket.` (sound 5).
- Else the empty one takes the full one's frame and the full one is empty (frame 0); the pack is drawn again
  if either is carried, the map window if either is on the map.

### 3r. The control valve (rule 72: 220; handler 0x5ef03)
The canals' flag is actor 118's talk flags (DS:0x6f3c).
- Bit 0x40: `The canals are already working.`
- Bit 0x20 (pressure): bit 0x40 is set, then 3ce:a42 with 0 and the canals' routine (2f75:5c = 0x557f1: a
  scene, the view at (577,635) on the surface, the canal objects in sight turned to frame + 2, a new object
  460 at (579,634); md_scenes.md §3, routine 7).
- Else `There is no water pressure in the valve system.`

### 3s. The oxygenated air bottle (rule 74: 324 On anything; handler 0x5ef47)
- On a body (341): the revive routine (0x50500):
  - the body's quality (who it was) 16 or more: the body is gone and `body is beyond help.` (the body's own
    name, bare, 0x1f7e9; sound 5);
  - else the person stands up where the body lay (the body's top holder's place, 1b09:1df5), the body's
    contents back in their pack (what was readied, readied); dead and poison gone, hit points to their most
    (7d1:64e), their own tile, good again; then on the first free tile of the rings 1 to 4 around it (as
    Resurrect's, combat.md §3d), else where they stand; for a party member DOS then calls 2f83:25 and 170d:976 (not read).
    `<name> is revived!` (sound 4).
  - DOS tests its register DI under 16 before trying: DI is the dispatch's To target, -1 for this rule, so
    the test always passes.
- On a party member (an actor with flag 0x80 at DS:0x6cba): `<name> is revived!` (sound 4) and their hit
  points to their most.
- Else: `The <name> doesn't need oxygenated air.` (sound 5); nothing used.
- Revived or beyond help, one bottle is used (the last one gone).
- The engine: until MD's death and bodies (item 13e) leave bodies, the revive is reached by a body put there; a
  gasping member (§3o) waits for 13f's air check.
- Their most hit points (7d1:64e): actor 6, 240; a party member, 2 x (DS:0x53b2) + 24 x (the byte table
  DS:0x4eb6); others, the creature table's +0x161; at least 1. MD's own numbers are item 13e's: until then
  the engine's.

### 3t. The instruments and the gong (rule 57: 280-283; rule 3: the gong hammer 231 On the gong 298; handler 0x60ff6)
With the gong hammer, the gong is what is played.
- 280 cymbals: `Ching!` (sound 54). 281 tamborine: `Shing!` (sound 53). 283 accordion: `Wheeeeze` (sound 55).
- 282 drum: `Thump! Thump!`, sound 52, a pause (26d3:104: 476,600 counts of the PC timer, which the game runs
  in mode 3, counting by two: about 0.2 s), sound 52 again.
- 298 gong: `GONG!!!!` (sound 15).
- Anything else (no rule sends it): `You play the <name>.`

### 3u. Levers and switches (rule 24: lever 196, switches 311 and 312; handler 0x54420, overlay 86)
The lever's quality says what kind it is; its quantity is the number that ties it to what it moves. After any
of them but the ones that refuse early, sound 17. Kinds:
- **1 and 2, a door's lever (0x54496).** Every door 179 or 227 whose quality without bit 0x80 is the lever's
  number (DOS keeps the last found) and up to 4 levers or switches (196, 311, 312) of quality 1 or 2 with the
  same number. No such door: `Strangely, nothing happens.`; no such lever: `Strangely, it doesn't move.`
  - Kind 1 locks: the door's lock bit (quality 0x80) flips; unlocked, the levers show frame 1, locked frame 0.
  - Kind 2 opens: the door 227 needs the underground power, the door 179 the surface power (md_power.md §1),
    else `the lever seems stuck.` (so, lower case). (DOS tests the kind of the last object its search looked
    at, the list's last, not the door's, so it almost never refuses: a slip, md_deviations.md 1; the engine
    tests the door.) The door (frames 0-3 shut, 4-7 moving, 8-11 open; bit 1
    its facing) shows frame 5 or 7, the door's sound (1fa9:afd: on a music card, an effect and its pause),
    then frame 9 or 11 if it was shut (the levers frame 1), else 1 or 3 (the levers frame 0) and the sound
    again. Shut, in the dream of the minotaur (DS:0x16aa bit 0x10 and the dream DS:0x16d4 = 68), with Tiffany
    not yet freed (actor 84's flag 0x40): a minotaur 398 among actors 192-255 on the party's level at x 55
    or more and y 55 or less is shut in: Tiffany (84) is freed (rescued 2f5f:25, her flag 0x02, her talk
    2f83:34, the party wakes 2f5f:2a), and nothing more.
- **10, a drawbridge (overlay 81, 0x50750).** No surface power: `There doesn't seem to be any power for the
  machinery.` (sound 5). The bridge's levers (196 of quality 10 and the number, up to 2) and its markers
  (195 in frame 0 with quality the number, up to 5) are gathered; either missing: `Argh--drawbridge data
  inconsistent!` The markers' box, made longer by the first marker's quantity (bits 0-4 its length; bit 0x80:
  north-south) on the north or west side and one shorter on the other, is the bridge. Anything in it but
  bridge pieces (195): `The bridge doesn't move.` (sound 5). Pieces in it: the bridge is out. The levers show
  frame 0 if it was out, else 1; sound 18. Out: it retracts, from the far end, a row or column at a time (the
  pieces in frames 1-3 removed, the map window and a pause of 150,000 timer counts, 0.06 s, between), `The
  drawbridge retracts into its slot.` In: it slides out from the slot, a row (north-south) or column at a
  time with the same pause: pieces 195 with the bridge's number for quality, frame 1, the slot's last line
  frame 3 (north-south, its east column) or 2 (its south row); `The drawbridge slides out to cross the canal.`
- **20, the power plant's levers (0x5476b), by number** (md_power.md); the lever's frame flips, then sound 17,
  unless said:
  1. Underground power on: off: on (2a) and the scene 2f75:43; on the coal only: off, on for good, the scene;
     on for good: `Sorry, boss, the power is on for good.`
  2. Surface power: no underground power for good: `You can't turn the surface power on until the underground`
     `power is permanently on.` (no flip, no sound; DOS prints the two parts with no space between them, so
     `undergroundpower`: a slip, md_deviations.md 2); on: `Sorry, boss.  The surface power can't be turned
     off.` (the same); else on (2c) and the scene 2f75:48.
  3. The ruby lenses: aligned: `The ruby lenses are already aligned.`; else aligned (actor 118 bit 0x20;
     actors 46, 57 and 48 their flag 0x80), 3ce:a42 with 1, the scene 2f75:57.
  4. The canals: as the control valve, §3r.
  5. The coal: power on the coal only: `Power prematurely cut off.`, off (2b); on for good: `Power is
     already permanently on.` (no flip, no sound); off: the coal (md_power.md §2f).
  6. Chsheket (actor 6): not in its sick shape (object 357): `Chsheket has already been treated.`; else it
     becomes 354, its talk flag 0x02, the scene 2f75:61.
  Else: `The lever doesn't do anything!` (no flip, no sound).
- **21, the dream levers (0x54976), by number:** 1: the world turned (DS:0x16ae 4): `You feel a strange
  disorientation.`, frame 1; turned back: `The world returns to normal.`, frame 0; sound 17. (DS:0x16ae turns
  the walking directions by eighths, so 4 reverses them; stepping on object 465 sets it to its quality's low
  three bits: md_dream.md §4c.) 2: the acting
  member dreams (2f5f:20); 3: 2f5f:34. Else `Strangely, the lever does nothing at all!`
- Any other kind: `What an odd lever!`

### 3v. The switch bar (rule 4: the wrench 135 On the switch bar 411; handler 0x5b2e4)
- Loose (quality 1): a turntable (413) on the tile north-west of it (x - 1, y - 1) is needed, else `This switch
  cannot be fixed.` (sound 5). With one: the bar takes the turntable's frame, quality 0, sound 31, `The switch is
  fastened.`
- Fastened (any other quality): quality 1, sound 31, `The switch is loose.`

### 3w. The drill (rule 5: the wrench On the drill 440; handler 0x5b3de)
A drill cart (439) on the drill's tile is needed, else `The drill must be installed onto a drill cart.` With
one: a mounted drill (441, frame 1, quantity 1, kept) is made on that tile, the drill and the cart are gone,
sound 31, `The drill's power is connected.` (`Aargh!` if no object is free.)

### 3x. The panel (rule 6: the wrench On the panel 458; handler 0x5b4c1)
- In a pack or a container (status 0x18): `It has no effect.`
- Fastened (quality 0): quality 1, sound 31, `The panel is loose.`
- Broken (quality bit 0x02): `It must be repaired first.` (sound 5).
- Loose: a cabinet (457) on its tile is needed, else `Panels are only installed onto cabinets.` (sound 5). The
  cabinet's quality says which panel fits: 0, a panel of quantity 0; 1 to 3, a panel of quantity 0 in frame
  quality - 1; else (or a panel with a quantity) the panel whose quantity is the cabinet's quality. A wrong one:
  `This cabinet requires a different type of panel.` (sound 5). The right one: quality 0, sound 31, `The panel
  is fastened.`
- DOS then tests for a cabinet of quality 4, to set actor 116's talk flag 0x08 (and, with its flag 0x01, actor
  96's flag 0x04), as two other repairs set 116's 0x04 and 0x10; but it tests the panel's old quality (1), so
  this never happens. SLIP (intent built, the user's call 2026-12-11; md_deviations.md slip 22): the engine sets
  them when the cabinet's quality is 4. DOS branch: never.

### 3y. The track (rule 7: the sledge hammer 52 On the replacement track 404 To the broken track 405; handler 0x5b649)
Sound 32, `Which section of rail needs fixing -` (so, as DOS prints it after both targets), the replacement
track is gone and the broken track becomes a track (414) in the same frame.

### 3z. The cable spool (rule 8: the pliers 53 On the cable spool 199 To the tower top 201 or a power cable 215; handler 0x5b695)
- From afar (the power that reaches; item 13e): `The work is too precise to perform telekinetically.`
- The underground power not on for good: `The cable does not need replacement.`
- The acting member not the Avatar: that member's conversation is held (the talk entry 0x576d7 with 1, as
  §3j) with actor 2's talk flag 0x10 set and DS:0x16a5 set to -1 for it, both put back after.
- The Avatar without rubber gloves (38) readied: a flash on the Avatar (7d1:126d) and a wound of 0 to half
  the most hit points (7d1:1d64); then, if actor 2 is within 5 tiles (2f83:2a), actor 2's flag 0x04 set and
  actor 2's conversation held, after which DOS leaves actor 2 only flag 0x04 (`and 4`: the rest of the
  flags are lost). SLIP (intent built, the user's call 2026-12-11; md_deviations.md slip 23): the engine clears
  0x04 again and keeps the rest, as the member's talk above puts its 0x10 back. DOS branch: `and 4`.
- Else: sound 31, the spool used up, the surface power on (md_power.md §2c) and its scene (2f75:48, item 13h).

### 3aa. Words on what a thing is for (rules 9 and 64; handler 0x5bbfe)
Rule 9 is a digging tool On a hole (257, 255); rule 64 is one of 77 78 131 184 199 288 293 323 427 440 442 443
444 used alone. The handler says one line by the kind of the thing used (a table of 18 kinds at 0x5bc93):

| Used | Says |
|---|---|
| 65, 66, 67, 263, 267, 327 (the picks, shovels and hoes) | `You can't dig any deeper.` |
| 427 hatch | `It is stuck.` |
| 288 dream machine | `The control panel operates the dream machine.` |
| 199 cable spool | `You need to use pliers to attach the cable.` |
| 131 oxium | `You will chew it instinctively.` |
| 184 camera | `The plate in the camera has already been exposed.` |
| 442, 443, 444 (the piles) | `You must use a shovel to move that.` |
| 293 martian clock | `You can't determine how to read the time.` |
| 77, 78 (the berries) | `The berries are not edible.` |
| 323 oxygenated air machine | `You don't know how it works.` |
| any other (the drill, 440) | `It has no effect.` |

### 3ab. Digging and the shovel (rules 10-16, 20, 62)
The digging tools are 65 pick, 66 shovel, 67 hoe, 263 martian hoe, 267 martian shovel, 327 martian pick; the shovels
(66, 267) also carry piles. A pile's place beside the digger is the first tile around the acting member, in the order
N, NE, E, SE, S, SW, W, NW, with no object on it and a map tile that is not impassable (tileflags1 bit 1). Made
objects are kept by the save. "The hole is searched" is the search of md_look.md §3 on a hole 257 at that tile.

**Digging (rule 11, any target; 0x5bf45).** A target object whose tile lacks tileflags3 bit 4 (the flag that L)ook
and G)et step past): `The ground is not clear for digging.` Else the map tile at the target decides: 12, 13, 32-36
and 40-63 give a hole 257 and a dirt pile 258; 124, 125 and 127 (ice) give a hole in the ice 255 and a chunk of ice
256; any other: `It has no effect.` The hole is made at the target and the pile beside the digger, with sound 27.
No place for the pile, or no free object: `You can't dig here.` and the hole goes again. (A hole itself as the target
is rule 9: `You can't dig any deeper.`)

**Digging up a covered seed (rule 10, On 251; 0x5bd1c).** A dirt pile is made beside the digger; no place:
`You can't dig here.` Then the hole 257 under the covered seed; none: `It has no effect.` (the pile stays). The
hole's first content, if a live seed 252, comes out onto the tile (frame 0 becomes frame 1); every content after
the first is destroyed. A covered seed in a frame above 0 adds `You uprooted the pod plant.` Sound 27; the covered
seed is destroyed; the hole stays.

**Moving a pile (rule 12, a pile of rocks 442, iron ore 443 or coal 444, To anything; 0x5c345).** The pile goes to
the target tile. An impassable map tile there: `That is not possible.` (sound 5); an object there: sound 5 and
nothing said. Else sound 27, the pile moves (frame 0), and a hole where it lay is searched.

**Loading (rule 13, a dirt pile 258 or 442-444, To a martian wheel barrow 268 or rail car 410; 0x5c13f).** A load
is a kind kept in the holder's quality (1 dirt, 2 rocks, 3 iron ore, 4 coal); the quantity counts the loads.
- The wheelbarrow holds one: with one, `There is no more room.` (sound 5); else quantity 1, quality the kind, sound
  27, `You put the <pile> into the wheelbarrow.`, the pile destroyed.
- The rail car holds 7: at 7, `There is no more room.`; another kind already in it, `You can't mix different
  things in the same load!` (both sound 5); else one load more, quality the kind, frame (frame & 1) + 2, or + 4 at
  7 loads, sound 27, `You put the <pile> into the rail car.`, the pile destroyed.

**Unloading (rule 14, a wheelbarrow or rail car, To anything; 0x5c783).** None in it: `There is nothing to
unload.` (sound 5). A pile of the load's kind (quality 2 rocks, 3 iron ore, 4 coal, any other dirt) is made on the
holder's tile; no free object: `Aargh!` (sound 5). The pile then follows the shovel's rule for the target: no object
picked, rule 12's moving; a furnace 233, rule 16; a hole 257, rule 62; a wheelbarrow or rail car, rule 13; anything
else, rule 15. If that rule refused (below), the new pile is destroyed again. Else the holder has a load less, and
a rail car's frame is frame & 1 when empty, else (frame & 1) + 2.

A refusal, here, is: rule 12's impassable tile or object; rule 13's no room or mixed load; rule 15's refusals and its
`Aargh!`; rule 62's searched hole. Rule 16 never refuses.

**Coal into the furnace (rule 16, a pile of coal 444 To a furnace 233; 0x5c729).** Sound 27, the pile is destroyed.
A pile that is not coal (only by unloading): `It has no effect.` A furnace in a frame below 4 (cold) starts the coal
as the coal lever does (md_power.md 2e).

**Burying (rule 15, a dirt pile 258, To anything; 0x5c421).**
- No object picked: the pile moves as in rule 12.
- A person: `` `Don't bury people on Mars!`` (sound 5; the backquote is DOS's text).
- The shovel itself: `You can't bury something using itself!` (sound 5).
- A dirt pile 258 or a covered seed 251 already on the target's tile: `You can't pile any more dirt there.`
  (sound 5).
- No hole 257 on the target's tile: `You must bury the <target> in a hole.`
- Else sound 27, and the things on that tile lying above the hole, from the top down: a person among them,
  `` `Don't bury people on Mars!``; a second live seed 252, `You can't bury anything here.` (sound 5 and nothing
  more). Each of them without tileflags3 bit 4 goes into the hole; if one will not go, `Aargh!`, the hole is
  searched, and nothing more.
- The pile moves onto the target's tile (frame 0), sound 27. With a live seed among the things buried, the pile
  becomes a covered seed 251: `You planted the Martian seed.`; else one thing: `It is covered with dirt.`, more:
  `They have been covered with dirt.` Then a hole where the pile lay is searched.

**Filling a hole (rule 62, a dirt pile To a hole 257; 0x5c2bc).** Something in the hole: the hole is searched (a
refusal). Else a hole where the pile lay is searched, the pile and the hole are destroyed, sound 27 twice, `You
filled in the hole.`

**Opening the pod (rule 20, 50 axe, 54 knife, 55 machete, 71 scythe, 72 saw, 242 martian ritual pod knife or 264
martian scythe On a covered seed 251; 0x5b99d).**
- In frame 3 (ripe) it opens (frame 4). In a dream (DS:0x16aa bit 0x10), actor 86 is put on the pod's tile, its
  talk flags gain 0x88, and its conversation runs (md_dream.md); after it, the rescue of 86 (2f5f:25, 0x5ba48) and
  you wake (2f5f:2a, 0x5ba4d; md_dream.md §8). (Built 2026-12-14; before, the talk ran and the party stayed in the
  garden: found by the bot.) Else an unconscious Martian 291 is made on the pod's
  tile, `An unconscious Martian falls out of the pod.`, the opened pod is made temporary (DOS's status bit 0x20: it
  is not saved), and actor 97's talk flags gain 0x08.
- Below frame 3: `It is not fully grown.`; above: `The pod is already open.`

An object on a tile, for rule 12, is a thing of the window's object grid (DS:-0x224e); whether a person standing
there counts was not read, and the engine counts only things. The loads (a wheelbarrow's or rail car's quantity)
are kept by the save.

**Feeding the mound (rule 37, potash 235 On a covered seed 251; 0x602d5).** The live seed 252 is the one on the
covered seed's tile, else the one inside the hole 257 there. None: the potash is used up and `It has no effect.`
Else by the potash's frame, against the covered seed's quality (the nutrients it has had, as bits):
- frame 3: bit 0x01, `You pour the nitrogen compound onto the mound.`; frame 1: bit 0x02, `You pour the
  phosphorous solution onto the mound.`; frame 0: bit 0x04, `You pour the potash mixture onto the mound.`; the
  bit already set: `It has no effect.`
- frame 2: `The seed is destroyed by acid.` (sound 5), the seed is destroyed and the covered seed becomes a dirt
  pile 258 (same frame); frame 4: `The seed is poisoned by oil.` (sound 5), the seed goes to frame 1, quality and
  quantity 0. Either way the bits are cleared.
- The covered seed's quality becomes the bits; the potash is used up. At 0x0f (bit 0x08 comes from elsewhere, not
  read) with the seed in frame 0, the seed records the date: quality the day, quantity the month (DS:0x1676,
  0x1677; the clock's minute, hour, day 1-28, month 1-12 and year are DS:0x1674-0x1678).

**The growth (0x128e0; not part of U)se).** From the timed sweep of the world's objects (120e:a47, which also
handles 157 wormsbane plant, 418 barge controller and 464): a covered seed of quality 0x0f below frame 3, with a
hole under it holding a live seed (else `Aargh!`), grows a frame when more than 3 days have passed since the seed's
date (or the month count wrapped), and the seed records the date again; at frame 3 its quality is 0x10 (ripe). In
a dream (DS:0x16aa bit 0x10) the seed's quantity counts up 1-2 per sweep instead and the plant grows past 12. The
sweep is the time routine's (md_rest.md §10), each call with minutes passing; built 2026-12-11.

### 3ac. Prying, the hatch and the geode (rules 17, 18, 21, 22)
**Prying and nailing (rule 17, 102 pry bar, 272 chisel or 273 hammer On a wooden crate 86; rule 22, 51 ball-peen
hammer, 52 sledge hammer, 231 gong hammer or 273 hammer On 83 brass chest, 85 obsidian box, 87 steamer trunk or 304
open brass trunk; both 0x5b7c9).** In frame 2 (nailed or locked) it goes to frame 1, sound 31, `You pried the nails
out of the crate.` (DOS says crate for the chests too). In frame 1 with the hammer 273: frame 2, sound 32, `You
nail the crate shut.` Else `It has no effect.`

**The hatch (rule 18, a pry bar or chisel On the hatch 427; 0x5b867).** Not the Avatar acting: `<member> is not
strong enough.` The Avatar: while actor 16's talk flag 0x10 is clear, its flag 0x04 is set and actor 16's
conversation is held. Once set: the scene 2f75:3e (item 13h), actor 18's flags gain 0x48 and its conversation is
held; the hatch becomes a broken hatch 428 in frame 0 one tile south-east (x+1, y+1), actor 16's flags gain 0x20,
and the timed sweep runs (120e:a47).

**The geode (rule 21, 51, 52, 231 or 273 On an oxium geode 130; 0x5bafc).** In frame 0: sound 32, frame 1, and
2-100 blobs of oxium 131 (two rolls of 1-50) appear: on its tile when it is on the map, else in the same pack or
container. Nothing is said. In another frame: `It has no effect.`

### 3ad. The sextant and the spyglass (rules 33 and 32)
**The sextant (rule 33, sextant 96; 0x5e4c9).** Below the surface: `Not while underground.` Else from the acting
member's place (x, y): the longitude L = (x - 512) * 360 / 1024 and the latitude B = (y - 512) * 240 / 1024, both
divided with the remainder dropped toward zero. Its letters: B above 0 is `S`, 0 a space, else `N`; L of 0, 180 or
-180 a space, below 0 `E`, else `W`. Shown are |B| and 180 - |L|: sound 4, then
`You are somewhere near \nLat:<|B|> <letter>\nLong:<180-|L|> <letter>`.

**The spyglass (rule 32, spyglass 94; 0x5fd5b).** Only on levels 0, 2 and 3: else `Not while underground.` On the
surface only from hour 5 to 17: else `Not at night!` A temporary tree 408 (a moving tree) among the things from
(x-6, y-5) to (x+7, y+5) around the party: `There are too many moving trees nearby.` Else the view goes to the
spyglass (its tile, or its carrier's when carried) and asks `Direction-`; not a direction: `nowhere.` A direction
prints its name and a period (`North.` ... `Northwest.`) and the view flies that way a tile at a time, drawn at each
step, for up to 41 steps, stopping where the map tile is 255; then it comes back to the party. (U6's telescope flies
the same way but stops at tile 252 and says `Done`.)

### 3ae. The switch bar turned and the bucket (rules 31 and 42)
**The switch bar turned (rule 31, the switch bar 411 used; 0x5f8a2).** No turntable 413 at (x-1, y-1): `It has no
effect.` (sound 5). Else the bar's frame flips (0 to 1, else 0). A loose bar (quality 1) only says `It turns
loosely.` A fastened one turns the turntable to the same frame, and a rail car 410 on the turntable's tile flips
its frame's lowest bit (it turns with it).

**The bucket (rule 42, the bucket 160 On anything; 0x5ff82).** By the bucket's frame (0 empty, 1 water, 2 ice):
- Ice: `` `Dump out the ice? `` and a key; y or Y empties it (frame 0); nothing else is done.
- Bare ground while the canals have pressure (actor 118 bit 0x20): a water tile 1-4, or a canal tile (md_power.md
  §6's list) while the canals work (bit 0x40), fills it: `` `You fill the bucket with water.`` (frame 1). The
  fountain 274 fills it too (DOS only when it is not empty: md_deviations.md 4).
- Empty otherwise: `There is nothing in the bucket.` (sound 5).
- Water, poured:
  - on bare ground: `The <ground> is all wet.`;
  - on a covered seed 251: its seed (on the tile, else in the hole there); none: `You pour the water onto the
    ground.`; else the covered seed's quality gains bit 0x08, sound 4, `You pour the water onto the seed.`, and at
    0x0f with the seed in frame 0 the seed records the date (as potash, §3ab);
  - on wormsbane seeds 158 lying on diggable ground (§3ab's soil and ice): sound 4, they become a wormsbane plant
    157 (frame 0) with quality 10-15; carried or elsewhere: `It has no effect.`;
  - on a wormsbane plant 157 in frame 0: sound 4, frame 1, quality 10-15; another frame: `It has no effect.`;
  - on a person: `<name> is all wet.`; on anything else: `The <name> is all wet.`
  - Then, unless in a dream (DS:0x16aa bit 0x10), the bucket is empty (frame 0).
- The wet lines play the sound 1fa9:be4 (not identified).

DOS, after the bare ground's line, goes on into the things' rules with no thing (md_deviations.md 3).

**The barge controller (rule 23, the barge controller 418 used; 0x5e3b4).** Unless the canals have pressure and work
(actor 118 bits 0x20 and 0x40) or the party dreams: `the lever seems stuck.` (DOS's lower case). Else the cursor
stands on the controller, `Push lever to ` waits for a key, and sound 17 plays. A direction prints its name and a
period (`North.` ...) and sets the controller's frame to the direction's eighth halved (north and northeast 0, east
and southeast 1, south and southwest 2, west and northwest 3); any other key prints `center.` and sets frame 4.
(The names and `%s.`, `center.` are the overlay's own strings at its DS:0xbe/0x2999/0x2990; the key is read before the
sound.) Built 2026-12-14 (tests `MD use barge lever stuck`, `MD use barge lever`).
The barge itself moves by its controller's frame in the timed sweep (120e:a47 calls 3ce:1fc for each controller):
md_vehicles.md §4 (built 2026-12-11).

### 3af. The berries (rule 26, berries 73-76 used; 0x60818) and dizziness
The member eating is the active member (DS:0x4ea4 at the place DS:0x167a). Actor 6: `A mechanical person can't
eat berries!` Anyone else: sound 50, then by the kind. Each of actors 0-15 has two bytes of berry counts
(DS:0x16b0, saved at objlist 0x1d2f, formats/objlist.md §4b): A, the first byte's low nibble; B, its high nibble;
C, the second byte's low nibble.

| Berry | The words after `strange ` | Count |
|---|---|---|
| 73 | `relationship with things around you.` | A + 1 (the far-reaching power, md_look.md §5) |
| 74 | `sensitivity to the feelings of objects around you.` | B + 1 |
| 75 | `sense of your spatial location.` | C + 1 |
| 76 | `sudden flush, dizziness, and nausea.` | none: the eater is wounded (5-20) + (5-20) (7d1:1d64, kind 2), dizziness grows by 1-2, and poison is cured (status 0x08 cleared) |

The line begins `You eat a Martian berry. You feel `, then `an increase in the` when the eater already has that
count (for 73 DOS reads the eater's level once A is set: the level is never 0 for a member, so it is A's test), else
`a`; berry 76 always `a`. A count wraps at 16 (the nibble); every turn's sweep (0x12bed) lowers any count above 10
to 10, for actors 0-15. The first B or C also sets DS:0x1431 (the map's redraw). One berry is used up (the last
one gone).

**Dizziness** (DS:0x1686, objlist 0x1d05): counted down each hour (0x13899). While above 0, each step of the party
(0x181b1) has an even chance of `you are dizzy!` and a random one of the eight directions instead (the same table
as the step's).

The engine: actors past 15 have no counts (DOS would index past the array: no member is). What the counts do is
item 13e's (the powers).

### 3ag. The cannon (rules 41 and 25)
**Loading (rule 41, steel cannonballs 138 On the cannon 333; 0x5d7f7).** A cannon whose quality is not 0: `It
already has steel cannon balls.` Else its quality becomes 1, `The cannon will fire steel cannon balls.`, and the
cannonballs are deleted, the whole stack.

**Firing (rule 25, the cannon used; 0x5d583).** `` \nFire!`` and sound 48. The cannon points by its frame (0
north, 1 east, 2 south, 3 west: the step table at twice the frame). The aim is the first of the six tiles in
front that holds a live actor of this level (1b09:1081: not dead, the lowest number), else the seventh tile; the
ball flies there from the cannon (7d1:cfc, tile 0x105, range 6, which can stop it short and moves the aim to where
it stopped).
- When something stopped it short (7d1:cfc returns 1 when the ball got to the aim, 0 when the flight, 0xe1a:0x2b3,
  ended elsewhere), the objects where it stopped are searched for 173 (the door the cannon breaks) in a frame below 4: with no steel balls (quality 0) the shot is a splat; else the door's
  frame goes up 2, and a piece that was in frame 2 or 3 before the shot is blown down (0x5d6c2 tests the old frame:
  a piece in frame 0 or 1 takes two balls, the first one silent). Unless it was blown down, the burst is one tile back
  toward the cannon.
- Sound 11 and the burst at the spot (0xe1a:0xeea, tile 0x107: SE's blast of 9 rays to the 3x3, se_use.md §5b):
  every actor reached takes (1-15) + (1-15) (7d1:1d64, kind 0); an object reached is hurt too when its kind
  passes 100b:38e and its count is not 0 (item 13e's, with objects that can be hurt).
- Then `Splat! There is no effect.` (sound 5) for the splat, or `Kaboom! You blew the door down!` (sound 4) for
  the door, which also sets actor 65's talk flag 0x04.

### 3ah. The pool table and the organ (rules 35 and 36)
**The pool table (rule 35, the pool table 399 used; 0x5d080).** The active member needs a pool cue 401 readied
(status 0x18 both set): else `You need a cue stick in your hands.` The balls are object 400 (frames 0 to the kind's
frames less one: 0-6): one on the table's own tile and one on the tile west of it; a missing one is made with a
random frame. If one cannot be made: `Aargh!` Then shots: before each but the first a pause of 200-500 (26d3:104,
the count times 0x94f), a sound 28-30, a pause of 10-200, a sound 28-30; both balls take a new random frame and the
map is redrawn; another shot follows while a roll of 0-40 is below the member's effective dexterity (7d1:576:
dexterity, -3 with object flag 0x40 (at least 1), +3 with 0x80 (at most 30), 1 when asleep or held). After the
last, one more such roll below it: `Good shot, old bean!`

**The organ (rule 36, the pipe organ 165 or sheet music 409 used; 0x5d2e7).** Sheet music carried, or lying where
no organ stands on the tile east of it: `Organ music must be played on a pipe organ.` Sheet music by an organ plays
that organ. An organ with sheet music on the tile west of it: `Tocatta and Fugue in D minor (J.S. Bach).` and the
tune (1fa9:c15). Without: `Press keys 1-0 to play -`, then each key 0-9 plays sound 38-47 (the key's code less
10) and any other key ends (1fa9:2b5).

The engine plays the tune once the line is on the screen (md_sound_effects.md §4, §6).

### 3ai. The lens holder and the drill (rules 38 and 39)
**The lens holder (rule 38, the tiffany lens 206 or the tracking motor 314 On a lens holder 202; 0x60678).** A tool
whose quality has bit 0x02: `The <name> is broken.` The lens wants the holder's frame 0 and is refused (`It has no
effect.`) once actor 46's talk flag 0x80 is set; the motor wants frame 1 and actor 57's flag. The holder chosen, if
in that frame, takes it; else a holder 202 in that frame among the 3x3 around the chosen one (1b09:ede) (DOS:
md_deviations.md 5); none: `You cannot install it there.` Installed: the tool is put on the holder's tile, its
quality 0, and the flag 0x80 set (actor 46 for the lens, 57 for the motor).

**The drill (rule 39, the drill's head 441 used; 0x5fa09).** Sound 16. The head faces by its frame: 1 west, 3
north, 4 east, any other south; the tile in front is searched for iron ore 445, a vein of coal 446 or a cave in 213
with the tile iterator (1b09:7d8 / 1b09:32a), so a larger thing whose part covers that tile is found too: the cave
ins at Syrtis are 2x2 (frame 3, tile 951, tileflags2 0xd0), and each one reaches the tiles west and north of it.
- None: a rock wall there (map tile 240-251, 222c:a4) gives a pile of rocks 442; else the drill strikes what stands
  there (7d1:be1 picks it; 7d1:274c, 40: item 13e), and with nothing `There is nothing to drill into.` (sound 5).
- Iron ore gives a pile of iron ore 443, a vein of coal a pile of coal 444; a cave in gives nothing.
- A pile goes beside the drill: the eight tiles around the head, from the one its frame starts at (1: north, 3:
  east, 4: south, others: west) going clockwise; a tile whose map tile is impassable or whose top object is a thing
  (blood, ichor and sap 334-336 count as none) is passed. None free: `There is no room left for the ore.`; the pile
  not made: `Not now.`; else a pile of 1 (its object flag 0x20 cleared).
- Then the ore, vein or cave in loses 1 quality, gone at 1; a cave in is gone anyway.

### 3aj. The ray guns' setting and radium (rules 40, 47, 61)
**The setting (rule 40, the Belgian combine 45 or a ray gun 240/241 used; 0x5c929).** `It is set to "<s>".`, where s
is `Combination` for quality 0, `Rifle` for 1, `Shotgun` above; a ray gun adds `  It has <n> charges left.` (its
count). Then `  New setting (R%/S%/C)?` (Borland's printf drops each `%` before `/`: `(R/S/C)?`) and a key,
upper-cased, until one of R, S, C, Return: S `Shotgun` (quality 2), R `Rifle` (1), C `Combination` (0), each on its
own line; Return leaves it.

**Radium (one handler, 0x5ca20: rule 61, a block of radium 448 On the power unit 290 or on itself; rule 47, chips
of radium 449 On a ray gun).** The member is the active one.
- A block used on itself: carried, `It has no effect.`; on the map, the object it lies in (the word table DS:0xc59c)
  is the target when that is on the map at the block's place and level, else `It has no effect.`
- Unless the member has the far-reaching power (count A and level, §3af), holds tongs 136 readied, or is actor 6:
  the member is burnt (7d1:126d) and poisoned (status 0x08), `OUCH. It is very hot.`; then a new line.
- A block on the power unit: `Radium has already been installed.` when it is installed (DOS: md_deviations.md 6);
  else the block is deleted, sound 4, `The radium has been installed.`, the unit's frame goes up 1, actor 116's
  talk flag 0x04 is set and, when actor 116 has flag 0x01, actor 96's 0x04 too. On anything else: `It has no
  effect.`
- Chips on a ray gun: above 210 charges, `The <gun> is fully charged.` Else each chip is 30 charges, up to 240: when
  the chips (47a:1209: the stack's count) would pass it, only (240 - charges) / 30 are used, `The <gun> only needed
  <n> radium blocks.` and `The <gun> is fully charged.`; the gun's count grows by 30 a chip and the chips used go
  (the stack gone when all are).

### 3ak. The map and the panel (rules 43 and 45)
**The map (rule 43, a map 150 used; 0x60e40 calls 2f75:6b = 0x551cd with its quality).** The picture `MDMAP.LZC`
item <quality> fills the map window's place, then `Press any key...` and a key, and the screen is drawn again
(md_scenes.md §4).

**The panel (rule 45, a panel 458 used; 0x5ded3).** Quality bit 0x02: `The panel is broken.`; bit 0x01 (loose):
`The panel is not installed.`; no cabinet 457 on its tile (1b09:9c7): `Panels are only installed onto cabinets.`
The cabinet's quality picks (a jump table, cs:0xf78):
- 0 `You are completely unsure what you just did.`; 1 `You actuate the mechanism to no apparent effect.`; 2
  `Status lights change but you see no other effect.`; 3 `Lights flash and change color but nothing else happens.`
- 4, the dream machines (0x5d843; md_dream.md §2): actor 70's flag 0x08: `The dream machines seem to have ceased
  functioning.` Else the 11x11 around the cabinet (1b09:ede) gives a power unit 290 in frame 1, the place of a dream
  machine 289, a dream machine 100 and the quality of a dream machine 288 (the list's last of each). The one sitting
  in 289 (1b09:1081 with 1) is noted. No power unit, 288 or 100: `The machine does not work.` Then:
  - an unconscious Martian 291 on 289's tile: actor 33's flag 0x04, or actor 97's 0x10 clear: `It has no effect.`
    Else the scene 2f75:52, actor 33's talk (2f83:34), its flag 0x04; actor 97 to (97,97) on level 6, its combat
    mode and worktype 0, its flags 8-15 |= 0xcb; actor 33 to the tile south of 289 (7d1:15f0 then); the 291 gone.
  - else a metal woman 287 there: quality 0: `It has no effect.` Else the scene 2f75:2a; then, when the party has 5
    members (the party's count, DS:-0x6340: full), Richard Sherman (actor 5) makes room for her: when he is the one
    in solo mode, solo mode ends (120e:19da); when he leads, the party mode (2077:9d); with nobody in solo mode for
    the talk (DS:0x16a5 := -1, put back after), his flag 0x04 is set for a talk with him and cleared after (his
    script: he leaves the party, and yells his farewell when he is not nearby); then actor 6's talk (the metal
    woman joins), actor 6 to the tile south of 289, actor 99 to (99,99) on level 6 as above, the 287 gone. DOS's
    test does not ask whether Sherman is in the party: a full party without him hears his farewell, nobody leaves,
    and the metal woman's join finds the party full (as DOS). DOS puts back the solo member as a slot number, which
    after Sherman's leaving can name the next member (slip 29 of md_deviations.md).
  - else nobody sitting: `There is nobody sitting in the machine.`; not on the surface: the party wakes (2f5f:2a);
    288's quality below 2: actor 96's flag 0x08; quality not 3: a dream (2f5f:20 with the quality and the sitter);
    3: with actor 70's flag 0x01 a dream (2f5f:34), else `The machine does not work.`
- 5, the sprayer (0x5dbaf): the 11x11 around the cabinet holds a sprayer system 276 (the last found), else `Funny, no
  sprayer near sprayer controls!` Its quality bit 0x01 clear: `There is no rubber in the sprayer system.` Bit 0x02
  clear: actor 62's flag 0x10: `The rubber in the sprayer system is not flesh-colored.`; else actor 6's flag 0x04
  and actor 6's talk. Bit 0x02 set: nobody living on the sprayer's tile: `Nobody is standing under the sprayer.`;
  not actor 6: `You don't think it would be safe to coat an animal or plant with rubber.`; actor 6 not in its sick
  shape 357: `Chsheket has already been treated.`; else actor 6 becomes 354 (its frame kept; its kept shape too,
  the word table -0x4af8), its flags 0x22, the scene 2f75:61, actor 6's talk, then its flag 0x20 cleared.
- 6, the ruby lenses (0x5dd73): aligned (actor 118 bit 0x20): `The ruby lenses are already aligned.`; any of
  actors 46, 57, 48 without flag 0x80 (the lens, the motor, the third part): `Some of the lenses are not
  responding.` Else `Alignment coordinate:` and a line of up to 10 characters read as a number (47a:16f); the
  clock as hour x 100 + minute must be within 4 of it, else `It has no effect.` At night (hour 18 or more, or 5
  or less): `You wait until dawn...*` and (28 - hour) x 60 + 60 - minute minutes pass (120e:a47), to 05:00 (from
  midnight to 05:00 a day more: md_deviations.md 7). Then aligned as the lever (§3u, 3: the three flags, bit 0x20, 3ce:a42
  with 1, the scene 2f75:57), and a talk with actor 5 with its flag 0x10 set for it.
- 7, the canals: as the control valve (§3r).
- any other: `It has no effect.`

### 3al. The belt, the spray gun, the oxium bin and the sprayer system (rules 46, 48-51)
**The belt (rule 46, a repaired belt 144 On bare rollers 192; 0x5d42a).** From the rollers chosen, west along the
row while the roller's frame is not 0 (the roller 192 one tile west, 1b09:9c7); none: `Ooops. These rollers can
never be fixed!` From that one east, each roller 192 in the row becomes a conveyor belt 188 (its frame kept), and
the 5th, 10th, ... gets a coal 189 (frame 0, quantity 0, status 0x01; none made: `Aargh!`). The belt is used up,
the view worked out again (1b09:3e18, 120e:221), and actor 114's flag 0x04 set.

**Filling the spray gun (rule 48, green paint 119 or weed killer 128 On a weed sprayer 129 or a spray gun 261;
0x5e008).** The gun's count is its charges, its quality what it holds (1 paint, 0 weed killer).
- Paint into a gun holding weed killer: `The spray gun now contains 20 charges of green paint.` (20, quality 1).
- Weed killer into a gun holding paint: `The spray gun now contains 10 charges of weed killer.` (10, quality 0).
- Else 10 more, up to 30: `The spray gun has 10 more charges.` The paint or weed killer is used up. (The words say
  spray gun for the weed sprayer too.)

**Spraying (rule 49, a weed sprayer 129 or a spray gun 261 On anything; 0x5e108).** No charges: `There is nothing
in the gun.`
- Paint: a charge is used. A person whose kind is 145 (monster footprints) becomes a proto martian 364 (frame
  kept): `<Name> becomes visible!` (the name capitalised, 1b09:4759). Else a thing or person with status bit 0x02
  (invisible) loses it: the same words. Else `It has no effect.`
- Weed killer: on a person, the gun is fired at them as a weapon (7d1:29e2: item 13e). On a plant (the list
  DS:0xe86: vine 205, tree 408, Porcupod 168, flower 170, hard-shelled plant 171, devil plant 300, devil pod 307,
  hedge 299; 100b:410): a charge is used, the hit shows (7d1:126d), `You killed the plant.`; a vine sets actor
  48's flag 0x80 and is gone; a tree becomes a dead tree 166 (frame kept); any other plant is gone. Anything else:
  a charge is used, `It has no effect.`

**The oxium bin (rule 50, an oxium bin 212 used; 0x5e5e8).** The active member takes it. Farther than 1 tile
(7d1:35a8): a line from the member to the bin (7d1:cfc, nothing drawn) that stops short: `Blocked!` A stack of 20
blobs of oxium 131 goes into the member's pack (1b09:12ee; status 0x10, carried), unless the member's effective
strength x 20 is below the load and its weight: `You are carrying too much already.` From afar the blobs fly from
the bin to the member (7d1:cfc with their tile). `You get two handfuls of oxium from the bin.`, actor 18's flag
0x10 set.

**The sprayer system (rule 51, rubber 332 or a pigment jar 123 On a sprayer system 276; 0x60efc).** Rubber: used
up, the sprayer's quality bit 0x01, `The sprayer system now has rubber.` Pigment: used up, bit 0x02, `The sprayer
system now has dye.`

### 3am. The elixir and wormsbane (rules 55, 58, 59)
**The magical healing elixir (rule 55, 121 On anything; 0x5ee88).** It reads the picker's choice (DS:0xebce, the
thing or person the crosshair chose; the crosshair starts on the leader with 0 there).
- Actor 104: its flag 0x40 set and its talk (2f83:34).
- 0 (the crosshair left on the leader): actor 1 below its most hit points (7d1:64e): `\n<name> is healed.` (actor
  1's name) and its hit points to the most. (DOS takes only 0, so aiming at the leader after moving the crosshair,
  which gives 1, does nothing: md_deviations.md 8.)
- Else `It has no effect.` The elixir is not used up.

**Wormsbane harvested (rule 58, a wormsbane plant 157 used; 0x5e6ea).** The active member farther than 1 tile from
it: a line to it that stops short: `Blocked!` Frame 0: `No seed to harvest yet.` A wormsbane seed 158 into the
member's pack (1b09:12ee; status 0x10), unless too heavy: `You are carrying too much already.` From afar the seed
flies to the member (its tile). The plant shows frame 0 and its quality is a roll of 10-15 (26ce:27); the view is
worked out again. **The plant's time** (the time routine's sweep, md_rest.md §10): each call with minutes passing
its quality goes down by 1; at 0 a plant in a frame above 0 goes back a frame with a new quality of 10-15, one in
frame 0 dies (it is destroyed). So watering gives a seed (frame 1) that is lost if not harvested within 10-15
turns, and a plant not watered again within the next 10-15 dies.

**Wormsbane planted (rule 59, a wormsbane seed 158 used; 0x5e835).** `Location: ` and the crosshair (2238:28cc); no
place chosen: `nowhere.` Else a new line, and from the active member farther than 1 tile a line to the place that
stops short: `Blocked!` (sound 5). The place's map tile must be soil (222c:5f: 12, 13, 32-36, 40-63, 124, 125, 127),
else `Won't grow there!` (sound 5). From afar the seed flies there. A stack gives one seed (a new 158 there,
quantity 1; none made: `Aargh!`), a single seed is moved there. `Now it just needs watering.`

### 3an. Dreamstuff (rules 53 and 54)
**The dreamstuff hoard (rule 54, a dreamstuff hoard 455 used; 0x5eaf5).** The active member's second berry count
(DS:0x16b0, the first byte's high nibble, §3af) 0: `You lack the mental power to affect the dreamstuff hoard.`
Farther than 1 tile from the picker's place (DS:0xebf6/0xebf8): a line there that stops short: `Blocked!` A
dreamstuff 331 into the member's pack (1b09:12ee, status 0x10), unless too heavy: `You are carrying too much
already.`; from afar it flies to the member. `You pull some of the dreamstuff from the hoard.` Inside it (status
0x08) goes an M60 machine gun 313 when the hoard's quality is not 0, else a roll of 49-56 (hatchet, axe, ball-peen
hammer, sledge hammer, pliers, knife, machete, saber; 26ce:27); not made: `Aargh!`, else the hoard's quality 0.

**Dreamstuff (rule 53, dreamstuff 331 used; 0x5ec36).** Sound 50, `You imagine `. What it holds (1b09:b1d, the
first inside); nothing: `nothing!`
- A thing (kind below 342): its name (47a:455 then 1b09:4759, `%s` and a new line); it takes the dreamstuff's place,
  on the map or where it is carried (1b09:239c); the dreamstuff is gone.
- A creature (342 and up): one is made at the party's place (1649:9c), its frame the held one's, its
  status 0x20 kept only if the held one has it; it moves to the first tile of the eight around the party it can
  stand on (104e:7); none and 7d1:416 refusing: `nothing!` and it is gone. The held one's quality 1-4 gives its
  alignment (0x00, 0x20, 0x40, 0x60 in the actor flags) and is its worktype and combat mode; status 0x80 copied
  (the actor's wild bit, md_ai.md). Then its name (47a:416, 1b09:4759); the held one and the dreamstuff are gone.
  (No dreamstuff in the game's data holds a creature (checked over every level), and creatures cannot be carried or
  moved into one, so in play this branch is never reached. The engine keeps the held one's bit 0x80 as it loads a
  thing on the map's side (test `MD dream dreamstuff wild`); a creature in carried dreamstuff would lose it.)

### 3ao. The headgear, the heartstone, the mechanical man (rules 52, 65, 73)
**The headgear (rule 52, headgear 296 On a dream machine 288 or 289; 0x5e2b7).** On 289 the 288 on its tile is the
one (none: `It has no effect.`). A dream machine 100 is made there (quantity 0, status 0x01; none: `Not now.`), the
headgear used up, the new one in frame 1: `The headgear is installed.`; actor 116's flag 0x10 set and, when actor
116 has flag 0x01, actor 96's flag 0x04 (as radium in the power unit, §3aj).

**The heartstone (rule 65, a heart stone 426 On a metal woman 287; 0x5b957).** Its quality bit 0x01: `The robot
already has a heartstone.` Else its quality 1, sound 31, the heartstone used up: `The heartstone is installed.`

**The mechanical man (rule 73, chips of radium 449 On a mechanical man 358; 0x5cd92).** Anyone but actor 117: `This
mechanical man already has radium.` Else one chip is used, actor 117 shows frame 9 and its flag 0x08 is set.

## 4. The rules

| rule | On | To | used by | handler | built |
|---|---|---|---|---|---|
| 0 | — | — | 106 | 0x5ae00 | read §3m (with R)est) |
| 1 | — | — | 148 151 243 | 0x5afc1 | built §3k |
| 2 | — | — | 38 136 401 | 0x5b276 | built §3l |
| 3 | 298 gong | — | 231 | 0x60ff6 | built §3t |
| 4 | 411 switch bar | — | 135 | 0x5b2e4 | built §3v |
| 5 | 440 drill | — | 135 | 0x5b3de | built §3w |
| 6 | 458 panel | — | 135 | 0x5b4c1 | built §3x |
| 7 | 404 replacement track | 405 broken track | 52 | 0x5b649 | built §3y |
| 8 | 199 cable spool | 201 tower top, 215 power cable | 53 | 0x5b695 | built §3z but from afar (13e) |
| 9 | 257 hole, 255 hole in the ice | — | 65 66 67 263 267 327 | 0x5bbfe | built §3aa |
| 10 | 251 covered martain seed | — | 65 66 67 263 267 327 | 0x5bd1c | built §3ab |
| 11 | any | — | 65 66 67 263 267 327 | 0x5bf45 | built §3ab |
| 12 | 442 pile of rocks, 443 pile of iron ore, 444 pile of coal | any | 66 267 | 0x5c345 | built §3ab |
| 13 | 258 dirt pile, 442 pile of rocks, 443 pile of iron ore, 444 pile of coal | 268 martian wheel barrow, 410 rail car | 66 267 | 0x5c13f | built §3ab |
| 14 | 268 martian wheel barrow, 410 rail car | any | 66 267 | 0x5c783 | built §3ab |
| 15 | 258 dirt pile | any | 66 267 | 0x5c421 | built §3ab |
| 16 | 444 pile of coal | 233 furnace | 66 267 | 0x5c729 | built §3ab |
| 17 | 86 wooden crate | — | 102 272 273 | 0x5b7c9 | built §3ac |
| 18 | 427 hatch | — | 102 272 | 0x5b867 | built §3ac but the timed sweep |
| 19 | any | — | 107 108 110 112 114 116 118 | 0x5f437 || built §3i |
| 20 | 251 covered martain seed | — | 50 54 55 71 72 242 264 | 0x5b99d | built §3ab |
| 21 | 130 oxium geode | — | 51 52 231 273 | 0x5bafc | built §3ac |
| 22 | 83 brass chest, 85 obsidian box, 87 steamer trunk, 304 open brass trunk | — | 51 52 231 273 | 0x5b7c9 | built §3ac |
| 23 | — | — | 418 | 0x5e3b4 | built §3ae (the barge's moving: the timed sweep) |
| 24 | — | — | 196 311 312 | 0x54420 | built §3u (the dreams and the minotaur's door: md_dream.md) |
| 25 | — | — | 333 | 0x5d583 | built §3ag but objects hurt by the burst (13e) |
| 26 | — | — | 73 74 75 76 | 0x60818 | built §3af |
| 27 | — | — |  | 0x60b14 | never reached: no kind uses it (a battle frenzy: out of combat `That would be a waste outside of combat.`, sound 5; in combat `<name> enters a battle frenzy!`, sound 50, the member's object flag 0x80, one used up) |
| 28 | — | — | 109 111 113 115 117 | 0x5f75a || built §3e |
| 29 | 111 candlestick, 113 candelabra, 117 lantern, 115 oil lamp, 109 torches | — | 107 108 110 112 114 116 118 | 0x5f4be || built §3e |
| 30 | 117 lantern, 118 lit lantern, 115 oil lamp, 116 lit oil lamp | — | 124 | 0x5f7ce || built §3e |
| 31 | — | — | 411 | 0x5f8a2 | built §3ae |
| 32 | — | — | 94 | 0x5fd5b | built §3ad |
| 33 | — | — | 96 | 0x5e4c9 | built §3ad |
| 34 | — | — | 83 85 86 87 104 284 304 | 0x60d9c |yes, §3a |
| 35 | — | — | 399 | 0x5d080 | built (§3ah) |
| 36 | — | — | 165 409 | 0x5d2e7 | built (§3ah) |
| 37 | 251 covered martain seed | — | 235 | 0x602d5 | built §3ab |
| 38 | 202 lens holder | — | 206 314 | 0x60678 | built (§3ai) |
| 39 | — | — | 441 | 0x5fa09 | built (§3ai); what stands in front is struck: 13e |
| 40 | — | — | 45 240 241 | 0x5c929 | built (§3aj) |
| 41 | 333 cannon | — | 138 | 0x5d7f7 | built §3ag |
| 42 | any | — | 160 | 0x5ff82 | built §3ae |
| 43 | — | — | 150 | 0x60e40 | built §3ak (md_scenes.md §4) |
| 44 | — | — | 152 222 421 | 0x60e58 |yes, §3b |
| 45 | — | — | 458 | 0x5ded3 | built §3ak (the dream machines: md_dream.md §2; the metal woman with Sherman's talk 2026-12-11) |
| 46 | 192 bare rollers | — | 144 | 0x5d42a | built §3al |
| 47 | 240 heat ray gun, 241 freeze ray gun | — | 449 | 0x5ca20 | built (§3aj) |
| 48 | 129 weed sprayer, 261 spray gun | — | 119 128 | 0x5e008 | built §3al (a readied gun's charges: 13e) |
| 49 | any | — | 129 261 | 0x5e108 | built §3al but weed killer at a person (13e) |
| 50 | — | — | 212 | 0x5e5e8 | built §3al |
| 51 | 276 sprayer system | — | 123 332 | 0x60efc | built §3al |
| 52 | 288 dream machine, 289 dream machine | — | 296 | 0x5e2b7 | built §3ao |
| 53 | — | — | 331 | 0x5ec36 | built §3an (a creature's status 0x80 not copied) |
| 54 | — | — | 455 | 0x5eaf5 | built §3an |
| 55 | any | — | 121 | 0x5ee88 | built §3am |
| 56 | — | — | 179 227 | 0x60f6e |yes, §3c |
| 57 | — | — | 280 281 282 283 | 0x60ff6 | built §3t |
| 58 | — | — | 157 | 0x5e6ea | built §3am (its regrowth: the timed sweep) |
| 59 | — | — | 158 | 0x5e835 | built §3am |
| 60 | any | — | 124 235 | 0x60520 | built §3j |
| 61 | 290 power unit, 448 block of radium | — | 448 | 0x5ca20 | built (§3aj) |
| 62 | 258 dirt pile | 257 hole | 66 267 | 0x5c2bc | built §3ab |
| 63 | 118 lit lantern, 112 lit candle, 114 lit candelabra, 116 lit oil lamp, 110 lit torch | — | 110 112 114 116 118 | 0x5f340 || built §3e |
| 64 | — | — | 77 78 131 184 199 288 293 323 427 440 442 443 444 | 0x5bbfe | built §3aa |
| 65 | 287 metal woman | — | 426 | 0x5b957 | built §3ao |
| 66 | — | — | 286 | 0x5ea08 | built §3o (the air check, 13f) |
| 67 | — | — | 12 | 0x5ea3d | built §3p (the ending itself: md_front_end.md) |
| 68 | 84 mailbox | — | 88 | 0x60c06 | built §3n |
| 69 | — | — | 147 | 0x60c33 | built §3n |
| 70 | — | — | 181 | 0x60c93 |yes, §3d |
| 71 | 160 empty bucket | — | 160 | 0x610ee | built §3q |
| 72 | — | — | 220 | 0x5ef03 | built §3r |
| 73 | 358 mechanical man | — | 449 | 0x5cd92 | built §3ao |
| 74 | any | — | 324 | 0x5ef47 | built §3s |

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
- SLIP (intent built): with bare ground as the target, `has no effect on` names object -1 in DOS (0x25ffa
  passes the target unchecked to the name routines); the engine names the ground, as the picker just did.
  DOS branch: name nothing.
- Reading: when the count runs out, DOS waits before the line break, with the bottom row still holding the
  last line, then clears that row; read literally the last line of each full window would be lost. Not yet
  watched; the engine shows every line (a window less one at a time).
- Reading: how DOS turns `$P` into the name is not found (its print routine 0x25778 takes only `%`); the
  name pointer it sets says what is meant, and the engine prints the name.
- The reading window's colours are the engine's MD panel's (white on black) until MD's screen is built
  (item 13k).
- The far-reaching power: built 2026-12-09 (md_combat.md §5a).
- The engine picks an actor before the things on its tile, as the front does (§1); the picker's own order
  for a tile holding both is not yet read.
- The handlers not yet built answer `Nothing happens.` (an engine stand-in, not DOS's words).
- SLIP (intent built): rubles burnt in the pack hurt actor 0 in DOS (0x52507 pushes 0), a slot no actor fills
  (the time routine skips it); the engine hurts their carrier, as the flaring money evidently means. DOS branch:
  hurt no one.
- SLIP (intent built, the user's choice 2026-12-15; md_deviations.md 30): the pyre spares creature kind 343
  ("yourself", one of the two Avatar kinds) in DOS, because the creature lookup's index 0 is taken for "none"
  (0x52573); the engine burns it like every other kind. DOS branch: spare it. Test `MD use pyre burns yourself`.
- SLIP (intent built, the user's choice 2026-12-15; md_deviations.md 31): DOS's `<lit name> went out.` has no
  article or capital (`lit torch went out.`); the engine prints `The lit torch went out.`, as the lamps' `The
  <unlit name> is out of fuel.` DOS branch: no article. Test `MD use candle went out`.
- The pyre's fires burn in the order the engine finds them (DOS: by object slot, highest first); the number of
  times someone standing in it is hurt can differ when two piles set the same tile alight.
- The ready routine DOS uses to put a light into a hand (2077:172c = 0x21e9c, md_combat.md §1) is read but
  the lights' handler does not call the engine's form of it yet: the engine only finds a
  free hand (no weight check, no message).
- Sounds: the handlers' sound numbers (DOS's 1fa9:919) play MD's own effects (md_sound_effects.md, built
  2026-12-11; before, they went to U6's speaker effects).
- The pyre's fire is shown a moment on each burning tile (the engine's one-tile overlay); DOS draws the fire
  objects it creates and waits (26d3:104).

## 7. Test hook
`make check-md-use`: `MD use crate opens`, `MD use door opens`, `MD use automatic door`, `MD use gate`,
`MD use can't be used`; the lights: `MD use nothing to light with`, `torch lit with a match`, `torch burns out`,
`lantern no fuel`, `lantern burns oil`, `oil fills the lantern`, `oil already full`, `lantern put out`, `book
incinerated`, `flame no effect`, `rubles pyre`, `candle went out`, `lantern out of fuel`, `light level`, `readied
lantern put out`, `lamp taken off goes out`, `lit torch taken off`, `candle into the hand`; the picker and rule 60:
`oil unsticks the door`, `door not rusted`, `potash no effect`, `out of range`, `On the ground`; reading: `read the
affidavit`, `read a book`, `can't read it`; `rubber gloves readied`, `tongs readied`; `mirror shows yourself`, `manuscript in the mailbox`; `spittoon`, `ruby slippers click`, `bucket pours`, `buckets both
empty`, `air bottle revives`, `air bottle beyond help`, `air bottle heals`, `air not needed`; `instruments`; and since: the sextant, spyglass, switch bar, bucket, berries, cannon, pool table, organ, lens holder, drill's head, ray gun setting, radium, the panel's machines, the belt, the spray gun, the oxium bin, the sprayer system, the elixir, wormsbane, the headgear, the heartstone and the mechanical man (the Makefile's `check-md-use` list).

## Status
DONE for item 13d: the dispatch, the tables and the target picker built, and every handler built or read. Built:
1-26, 28-74 (53 and 54 and the dreams with md_dream.md, 2026-12-11; 23, the barge's lever, 2026-12-14: before, it fell
to `Nothing happens.`, found by the bot in Clemens' dream). What remains belongs to other items: 0
(sleep, with R)est, 13f), and the parts named in the table: combat and the powers (13e: weed killer at a person, the objects a
burst hurts, a readied gun's charges, from afar), the timed sweep (the seeds' and wormsbane's growth;
the barge's moving is built with md_vehicles.md, 2026-12-11). 27 is never reached.
