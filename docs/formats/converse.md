# Format: Conversation container (CONVERSE.A / CONVERSE.B)

Games: U6 (CONVERSE.A/.B) / Savage (TALK.LZC, §6b–6c) / both: page waits §6d / Martian (not yet read)
Implemented by: /dataformats (u6conv.c/.h, u6lzw.c), /tools (convspike)
Tracked in: /docs/INDEX.md  ·  Milestone: M4 (spike) / M6 (full VM)

> Provenance
> - Derived from : reading the user's own DOS U6 file CONVERSE.A — decompressing
>                  the first entry and reading the byte stream of Dupre (NPC 2)
>                  and several other NPCs (Shamino, Iolo, Lord British, ...).
> - References   : community knowledge that Nuvie/U6Edit decode these (read for
>                  orientation; the byte meanings below were derived from our own
>                  decompressed scripts, not transcribed).
> - Tools        : our u6lzw decoder + /tools/convspike.
> - Validated by  : convspike runs Dupre's conversation end-to-end (greeting +
>                  name/job/quest/leave/default/bye) producing the real game
>                  text; name+greeting+responses parse for many other NPCs.
> - Confidence   : confirmed (container + readable layer); the usecode
>                  EXPRESSION/flag/branch opcodes are NOT yet decoded (probable).
> - Last updated : 2026-11-10 (Savage Empire: who answers, §6c)

## 1. Container layout
CONVERSE.A is a **library** (see library.md) of per-NPC conversation scripts:
- An index of **4-byte little-endian, file-relative offsets**, one per NPC
  number. Offset 0 = that NPC has no conversation in this file.
- Index size = the first non-zero offset (U6 CONVERSE.A: 396 → 99 entries).
- Each entry is **independently LZW-compressed** (lzw.md): a 4-byte LE
  uncompressed-size header then the bit stream. (NPC 2's entry: 852 → 1238 B.)
- CONVERSE.A holds the low NPC numbers, CONVERSE.B the rest.

So: read offset[npc] → entry bytes → u6lzw_decompress → conversation script.

## 2. Conversation script (decompressed) — readable layer
A script is text interleaved with single-byte control opcodes. Observed:

| Opcode | Meaning                                                           |
|--------|------------------------------------------------------------------|
| `0xFF` | start of conversation; **next byte = NPC number**                |
| (text) | NPC **name** (bare ASCII) follows the NPC number                  |
| `0xF1` | end name → **look description** (bare text) follows               |
| `0xF2` | → **greeting**: a usecode EXPRESSION (high bytes) then quoted text|
| `0xF7` | begin the **keyword input loop**                                  |
| `0xEF` | **keyword section**: keyword list (bare ASCII) then `0xF6`        |
| `0xF6` | end keyword list → **response** (quoted text) follows             |
| `0xB0` | end of a response (+4 arg bytes), return to the input prompt      |
| `0xB6` | **end conversation** (follows the "bye" response)                 |
| `0xEE` | end of conversation data (follows the `*` default section)        |
| `0x0A` | line break within text                                            |

Text conventions:
- **All spoken text is double-quoted**; the look description is bare. (This is
  what lets the readable layer be parsed without an expression evaluator.)
- `$P` = player name substitution; `$G` = a title/gender token (not yet handled).
- `@word` = a highlighted keyword the player can ask about (strip the `@`).
- Keywords are matched on the **first 4 characters**, case-insensitive; a
  section may list several comma-separated keywords; `*` is the catch-all.
- `bye` ends the conversation.

## 3. Usecode opcode set (DECODED — executed by engine/converse_vm.c)
The conversation is bytecode. Bytes are classified: **print** (0x0a, 0x20–0x7a,
0x7b, 0x7e) = display text; **data-push** 0xD3/0xD2/0xD4 = next 1/4/2 LE bytes
are a literal; **valop** = an operator/query used inside expressions; **ctrl** =
a statement opcode (high byte, not a valop/data-push). `0xA7` (EVAL) reduces the
collected value-expression. Execution model: see /docs/rules/usecode_vm.md.

Value operators / queries (RPN, via EVAL):
| Op | Meaning | | Op | Meaning |
|----|---------|-|----|---------|
| 0x81–0x86 | GT GE LT LE NE EQ | | 0xa0 | RAND(min,max) |
| 0x90–0x95 | ADD SUB MUL DIV LOR LAND | | 0xab | FLAG(npc,bit) |
| 0x9a/9b/9d/9f | CANCARRY/WEIGHT/HORSED/HASOBJ | | 0xb2/b3 | VAR/SVAR |
| 0xc6/c7 | INPARTY/OBJINPARTY | | 0xb4/b7/bb | DATA/INDEXOF/OBJCOUNT |
| 0xca/cc | JOIN/LEAVE | | 0xe0–0xe4 | EXP/LVL/STR/INT/DEX |

Control statements:
| Op | Meaning | | Op | Meaning |
|----|---------|-|----|---------|
| 0xa1/a2/a3 | IF / ENDIF / ELSE | | 0xb0 | JUMP(4-byte loc) |
| 0xa4/a5 | SETF / CLEARF (npc,flag) | | 0xb5 | DPRINT(db,idx) |
| 0xa6/a8 | DECL / ASSIGN (input var) | | 0xb6 | BYE (end) |
| 0xc9 | GIVE | 0xca…| 0xc4/c5 | ADDKARMA/SUBKARMA |
| 0xee/ef | ENDANSWER / KEYWORDS | | 0xf1/f2/f3 | SLOOK/SCONVERSE/SPREFIX |
| 0xf6/f7/f8 | ANSWER / ASK / ASKC | | 0xf9/fb/fc | INPUTSTR/INPUT/INPUTNUM |
| 0xb8 | ENDDATA | | 0xff | SIDENT (+npc, name) |

Text substitutions in display runs: `$P` player, `$G` gender title, `$N` NPC
name, `#n` value of var n (`$n` = string var). `0x0a` = line break. The earlier
"readable layer" (u6conv.c) text-scans the same scripts WITHOUT executing the
opcodes; it remains for bulk transcript coverage. The VM is the real executor.

## 3b. Transcript coverage (M6)
`make convtest` decompresses + parses EVERY conversation in CONVERSE.A and .B
(200 total, incl. the one STORED entry), drives name/job/bye, and golden-checks
known NPCs. Result: 200/200 parse + named, 197 with keyword sections, all golden
texts correct. Conditional-gated NPCs show their content via the flow layer
(branch selection awaits the expression VM).

## 4. Per-game deltas
Savage Empire: its own container (TALK.LZC, §6b) and a few opcode differences (§6c). Martian Dreams:
not yet read.

## 5. Validation method
`make convspike` runs NPC 2 (Dupre) end-to-end with scripted keywords and
asserts the real responses; `build/convspike <CONVERSE.A> <npc> -i` runs any
NPC interactively.

## 6. Open questions
- [ ] The `0xF2` expression encoding and the full opcode set (flags, branches,
      arithmetic, item/gold ops, asking for input strings/numbers).
- [ ] `$G` and any other substitution tokens; the `0xB0`/arg semantics.
- [x] Savage Empire opcode deltas (§6c). [ ] Martian Dreams.

## 6b. Savage / Martian: `TALK.LZC` (per-actor conversations)

SE/MD do **not** use CONVERSE.A/.B. Conversations live in **`TALK.LZC`** — an
[.LZC](lzc.md) multi-item container (SE 77 slots / 68 present, LZW items). Each
present item is ONE actor's conversation and **self-describes its actor number**:

| Offset | Field | Notes |
|--------|-------|-------|
| 0      | `0xFF` | item marker |
| 1      | `u8 actor` | the OBJLIST actor number this conversation belongs to |
| 2..    | name | printable ASCII (e.g. `Jimmy`) |
| —      | `0xF1` | name / description separator |
| ..     | description | the "look" text (`a lanky, sharp-eyed man in his mid-20s.`) |
| —      | `0x0A 0x2A` | end of the plain header |
| —      | `0xF2` … | the **usecode** conversation script (opcodes, keyword loop) |

VERIFIED (2026-07-19): byte 1 gives the actor directly — TALK item0 `actor=2`
(Aiela), item7 `actor=9` (Triolo), item2 `actor=4` (Jimmy) — matching the captured
objlist and the FACES map `face(actor)=slot actor−1` (portraits.md). Companions
occupy actors 2–11 (TALK items 0–9); general NPCs follow, actor-numbered so their
TALK items land alphabetically (Aloron…Darden…).

Host pipeline: `tools/mkworld.c::convert_talk` ships the plain **name + look
description** per actor in the world pack's **`CTLK`** section (after everything else; SE/MD only)

`[4 "CTLK"][u16 nact=256][u16 blob_len][256 × u16 off][blob of "name\0desc\0"]`,
`off[a]=0xFFFF` when actor `a` has no conversation. Beside it, **`CTSC`** carries
the whole scripts, repackaged without change so the conversation VM runs them:

`[4 "CTSC"][u16 nact=256][u32 blob_len][256 × u32 off][blob]`, all big-endian;
`off[a]=0xFFFFFFFF` when actor `a` has none. At `off[a]`: `[u8 kind][u32 len][len bytes]`,
kind 1 = the TALK item's own [lzw.md] container (SE), kind 0 = stored bytes.

## 6c. Savage Empire's talk driver (GAME.EXE)

> Provenance
> - Derived from : reading the user's own DOS Savage Empire GAME.EXE (plain Turbo C image,
>                  header 0x3400; disassembled in the RE workspace, outside this repo): the
>                  statement switch (ops 0x9C–0xDF, a jump table), the value-op switch (41
>                  cases), the event routine behind 0xD1, the text-step loop, the character
>                  output routine and the talk entry; plus a byte census of all 68 TALK items.
> - Validated by : every SE script parses with no unknown statement; the census below counts
>                  every statement and value op the scripts use. Behaviour in play: NOT YET
>                  compared against DOS running.
> - Confidence   : probable (read from the code; not yet watched in DOSBox)
> - Last updated : 2026-12-14 (the talk's variables); 2026-12-07 (NEW: what the pack refuses goes to the ground, variable 0x1D; 2026-11-10: who answers: the status flags, read again)

SE's interpreter is U6's: the same byte classes, data pushes (0xD2/D3/D4), EVAL (0xA7), frames
(IF/ELSE/ENDIF, KEYWORDS/ANSWER), keyword loop, data block, string variables and text tokens.
What differs:

| Op | U6 | SE |
|----|----|----|
| 0xA4 SETF / 0xA5 CLEARF / 0xAB FLAG | flags 0–7 | flags **0–15**: 0–7 in the talk-flag byte (objlist 0x18F1 in SE), 8–15 in a second per-actor byte (objlist **0x12F1**); a flag above 15 is ignored, FLAG reads 0 |
| 0xC4 ADDKARMA / 0xC5 SUBKARMA | karma | **not in SE**: "Unknown command." (no SE script uses them) |
| 0xD1 EVENT(n) | — | runs scripted event *n* (table below) |
| 0xDF (n) | — | $Y := "you" if n is 1, else actor n's name (no SE script uses it) |
| 0xD0 (n) | — | steps the game clock n × 20 times (no SE script uses it) |
| 0xC8 (npc, x) | — | an actor routine with (npc, x, 16) (no SE script uses it; not read further) |
| 0xCB WAIT | waits for a key | the same |
| 0xCD WORKTYPE(npc, w) | sets the worktype | sets it; w = 0x91 also puts the actor to sleep |
| value ops 0xBC 0xBD 0xC1 0xC2 0xC3 | — | present in SE's value switch; no SE script uses them |
| 0x9B WEIGHT(obj, qty) | | weight × qty, × 10 more unless the object is weighed per ten (the same in U6) |
| 0xB9 NEW(npc, obj, qual, qty) | puts the things in the pack | the give routine (0xa5d:0x21ac, statement at 0x1145e) puts them in the actor's pack: a stackable kind as one stack, any other kind one at a time. The pack refuses (0xb5fa) when the actor already holds 16 loose things (readied ones not counted; a container is always taken) or when the weight would pass strength × 20; what it refuses is made on the ground at the actor's feet, with no message. Then variable **0x1D** := 1, or 0 if the give failed (a bad actor, or nothing could be made even on the ground). Seven scripts read it after NEW (Atlipacta's trade: `IF var 0x1D` takes the emeralds, `ELSE` "You couldn't carry…"), so in DOS a load too heavy is bought and lies at the buyer's feet; U6's scripts never read it |

Text: a byte 0x20–0x7F or 0x0A prints; any other byte below 0x80 in a text run is an error
("Try to print out a control char"). `$x` reads string variable x (0–9, then A–Z = 10–35), so `$P`,
`$N`, `$Y`, `$Z` are variables 25, 23, 34, 35 as in U6; `#`, `/`, `\`, `@`, `^` take the next
character, `*` waits for a key, `` ` `` capitalises the next letter. SE's font draws `&` as the
closing quote mark: scripts open speech with `"` and close it with `&`.

**EVENT (0xD1)**, by number (all SE uses):

| n | Used by | What happens |
|---|---------|--------------|
| 1, 3, 4 | "Guards! Kill this man!" (Huitlapacti, Kipotli, the Nahuatla queen) | warriors (obj 320, "man") come for the party: count = random 2–10; for each try, pick a spot on the edge of the box round the party (x ± 5 by a random side at y ± 4, or the other way round), and where a man may stand create one there, hostile (alignment 3, chaotic), worktype 6. A try that places one counts twice |
| 2, 5 | the Myrmidex queen and soldiers | the same with Myrmidex drones (obj 323), count random 5–10, alignment 1 (hostile) — unless actor 40's (Moctapotl's) talk flag 7 is set |
| 10 | Intanya, when the Avatar fails his questions on waking | the game ends: DOS shuts down and returns to DOS. (Ours leaves once the talk's last page is read. Until 2026-12-24 it showed the victory ending here, which shared the flag) |
| 149 | (none) | adds 1 to a game counter |
| 150 | the drum-maker: "you can beat it now" | a jungle drum (obj 148, frame 3) appears at (533, 453, level 0), beside Tuomaxx (actor 52) |
| 175 | Fabozz fades away | actor 25 (Fabozz) moves to (997, 339, level 0); actor 179 gets worktype 0 and alignment 0 |
| 222 | Yunapotli, "There! It is done." | the door (obj 161) at (146, 137) on the party's level opens (the data has it on level 3) |

Other numbers do nothing.

**Who answers** (the talk entry, before the script runs): a party member who isn't near prints
`No response.`; so do the dead (actor status bit 0x10, objlist 0x800), the asleep (status bit
0x04) and an actor whose worktype is 0x9B, 0x13 or 0x07, and nobody answers while the game's byte
at DS:0x205 is set (not yet identified); talking to yourself prints `Talking to yourself?`. In solo
mode the game prints `Not in solo mode!`, except to actor 25 (Fabozz). The test is the status
flag, not hit points: Huitlapacti (31) and Zipactriotl (55) start with 0 HP in the new-game objlist
and talk. A paralysed actor is not refused here. (Re-read 2026-11-10 from the talk entry, image
0x11998, after the bot's talk sweep found both silent.)

**The talk's variables** (the talk start, image 0xf79e, read 2026-12-14; the variables are the words at DS:0xb5fa, so
DS:-0x49cc is 0x1D). SE has no read-only system variables: each talk sets these, and the scripts may change them.
Variables 0-9 are cleared; 0x0D := the day (1-28), 0x11 := the hour, 0x16 := the month (the clock's bytes DS:0x27ec,
0x27eb, 0x27ed); 0x17 := for an actor 0x40 and up, ((actor - 0x40) & 7) + 1, else 0; 0x18 := the party count less 1
(DS:0x9cf6); 0x1D := 0; 0x20 := the actor's worktype; 0x21, 0x22, 0x23 := the party's x, y and level (DS:0x27f4,
0x27f6, 0x27f8). The others keep what they held. Scripts read: 0x17 (64-70: which of eight names a generic man or
woman bears, from a data table; 33 Intanya and 56 Kunawo: as the companions' number, `a stranger` / `strangers`,
which DOS's 0 for them never gives: slip 33 in se_deviations.md), 0x18, 0x1B (their own), 0x1D, 0x21-0x23 (7, 11:
Rafkin asks whether the party stands in his lab). (Before 2026-12-14 u6e gave U6's read-only party counts for 0x17
and 0x18 and nothing for the rest.)

Census (68 scripts): statements a1 616, a2 619, a3 343, a4 208, a5 18, a6/a8 121, b0 1780, b6 191,
b9 23, ba 15, bf 265, c9 2, cb 987, cd 28, d1 18, d6 3, d8 12, d9 3, db 2, ee 55, ef/f6 1185, f1/f2/ff
68, f3 8, f7 83, f8 59, fb 11, fc 2. Value ops: only ones U6 has.

## 6d. Page waits (U6 and SE GAME.EXE)
Read from the text routine both games share. In U6 GAME.EXE 4.5: the token switch at image 0x7a13
(table at 0x7a54, cs base 0x4640), the character routine at 0x753a, the key wait at 0x7099, the
cursor at 0x54ae. SE has the same code: tokens at 0x8858, `*` at 0x8891, the page loop at 0x8466.
Martian Dreams' GAME.EXE has no such loop; it is read with the rest of MD (se_md_checklist.md item 13).

- **The count.** A window that pages keeps a count of lines left. Every key read and every line read
  sets it to the window's height. Each line the routine puts out (at a line break, or where a line
  wraps) takes one off first. When that leaves 0, it waits before putting the line out.
- **The page wait.** The cursor is glyph 1 (below), on the empty row the next line will go to. Only
  Space, Enter, Esc or a click go on; other keys do nothing. The row is cleared and the count set to
  the height less one, so each later page brings a window less one of new lines.
- **`*` in text** (and the WAIT op, which puts out a `*`): the part of the line so far is drawn, the
  cursor is shown just after it, and any one key goes on. That key is a key read, so the count starts
  again at the height. The text goes on from the same place on the line.
- **The cursor.** Glyph `base + frame`, frame 0–3, one step for each pass of the wait loop: base 1
  waiting for a key, base 5 for typed input. In U6.CH glyphs 1, 3, 4 are a down arrow and 2 is
  blank (it blinks); 5–8 are an ankh turning. SAVAGE.FNT has an arrow with glyph 3 blank, and a
  skull whose eyes blink. u6e steps the frame every 33 ticks of the 200 Hz clock, the pace of its
  tile animation: DOS's pace is whatever its loop takes, so there is no number to copy.

**Which windows page** (2026-12-29): the flag (0x10 at the window's +8) is set at three places only: a conversation (0xebba), a book's
or sign's text (0x1fea5) and L)ook (0x20308), and taken off at the next command's key (0x49f, 0x54d7). Everything else runs on:
a fight's lines scroll past without a wait. (u6e waited at every long message until then; a page less one row, the arrow on the last row.)

In u6e (render/gamedemo.c `talk_page_sync`/`talk_advance`/`talk_draw`): the count's height is 8, the typing
row counting as a line. U6 shows the talk in the message box (10 rows, the older scroll above it; the first
page's count starts at 6, `Talk-name` and a blank row having taken two: message_scroll.md §2b); SE shows the
newest 16 rows in the map window. The `*`s
stay in the transcript (the bot and the tests read it whole) and are not drawn. The colour marks (byte 1 before a keyword, byte
2 starting SE's blue input line) take no column when a row is wrapped (fixed 2026-11-22: they took one, so a row
with a keyword wrapped a column early).

**The end of a talk** (seen in DOS, 2026-12-27). U6: when the script is done and its last page is out, the talk closes by itself.
SE and MD print a blank row and `Press any key...`, whatever ended the talk (MD 0x5ac8d, no condition; SE has the same string), wait for a
key, and the map comes back; the key does nothing else. In u6e those words end in a `*`, so the wait is an ordinary one, and the main
loop closes a talk that neither asks nor waits. (Before, a finished talk stood until a key, which closed it and then acted: a turn passed.)

## 6e. Martian Dreams' talk driver (GAME.EXE, in an overlay)

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE: the talk driver sits in overlay 92 (VROOMM;
>                  the RE workspace's tools/md_overlays.py places it at linear 0x58de0), the event routine in
>                  overlay 91 (stub 0x2f83 entry 5, linear 0x5829a). Compared handler by handler with SE's
>                  (§6c): addresses and data offsets set aside, the instruction sequences.
> - Validated by : MD's scripts run in the SE dialect on the host (convvm: Johann, Nellie Bly, Dibbs, Sherman,
>                  Chsheket); the census below. tools/md_scripts_check.sh (`make check-md-scripts`). `make check-md-use` (MD.PAK booted: Spector's script runs, event 7). Behaviour in play: NOT YET compared against DOS running.
> - Confidence   : probable for what is listed as the same; the differences are being read
> - Last updated : 2026-12-07 (first reading); 2026-12-13 (NEW's variable 0x1D, MD's own; IF/ELSE's byte scan); 2026-12-14 (the talk's variables)

**The talk's variables** (the talk start, overlay 0x57570, read 2026-12-14; the variables at DS:0xeb86, as SE's
read the same way): 0-9 cleared; 0x0A := actor 1's effective dexterity (7d1:576); 0x0D := the day (DS:0x1676); 0x0E
:= actor 1's word in the table DS:0x51ae; 0x10 := the Avatar's sex (DS:0x16a8, 1 a woman); 0x11 := the hour
(DS:0x1675); 0x12 := 7d1:5c0 for actor 1; 0x16 := the month (DS:0x1677); 0x17 := the party count, the Avatar
counted (DS:0x9cc0); 0x18 := how many of actors 0-255 pass 1b09:90b; 0x19 := actor 1's byte in DS:0x6dbe; 0x1C :=
actor 1's effective strength (7d1:521); 0x1D := 0; 0x20 := the actor's worktype; 0x21-0x23 := the party's x, y,
level (DS:0x167c, 0x167e, 0x1680). Scripts read 0x10, 0x11 (43 Melies, 46 Tiffany: `It is early morning!` under
6, too dark over 18), 0x17 (4: a join under 5; 34, 58: `my friends`, `you and $Y`; 18, Dr. Blood, tests 0 and
under 1 for a lone Avatar, which the count never is: DOS greets a lone Avatar `Greetings, my friends!` and says
`All in your party are now well.`; kept), 0x1B (its own), 0x1D. Built: all but 0x0A, 0x0E, 0x12, 0x18, 0x19, 0x1C,
which no script reads. (Before 2026-12-14 u6e set none of them, so Tiffany always found it early morning: found by
the bot at the lens towers.)

MD's interpreter is SE's. The statement switch (0x9C–0xDF, 68 entries, table cs:0x16ce) has the same handlers
as SE's but for the calls they make: EVENT (0xD1) calls MD's own event routine, and 0xD8 another routine. The
value-op switch has the same 41 cases (table cs:0xf6d); six handlers differ from SE's:

| Op | What differs (being read) |
|----|---------------------------|
| 0x9A CANCARRY | the room is the effective strength × 200 (a routine, 0x7d1:0x521: strength, −3 with flag 0x40, −3 more for actors 1–15 when the low nibble of their word at DS:0x16b0 is set, +3 with flag 0x80, then 1–30); SE reads the strength itself |
| 0xCA JOIN | the join routine (overlay 91 entry 0, 0x57ff5) is SE's (0xf8d:0x290) without SE's three exceptions: already in the party → 0; five rows of the party list counting everyone (SE does not count Aiela 2, Yunapotli 11 or Johann 5, and lets them join a full party) → 2 when none is left; DS:0x167a (SE DS:0x27f2, the member who moves alone) equal to the party count → 1; otherwise the actor joins and the answer is 0. Scripts test the answer: Dibbs (5) says "There seems to be an adequate number of people in your group already." on 2. The engine's `vm_join` answers for SE and MD; answer 1 is not built (its condition is being read) |

**NEW (0xB9) is not SE's** (read 2026-12-13: the statement 0x5a214, the give routine 1b09:2837 = 0x1d8c7; the
variables are the words at DS:-0x147a, so DS:-0x1440 is variable 0x1D). The give reads variable 0x1D *before* it
works: when the pack refuses a thing (0x1c37e returns -1) and 0x1D is not 0, the give stops and fails (-1), nothing
made; when 0x1D is 0, the thing is made on the ground at the actor's feet (0x1c1fe), as in SE. After the give,
0x1D := **1 if it failed, 0 if not** (SE: 1 if given). So a script sets 0x1D to 1 before NEW to ask "only into the
pack", then reads 1 as "no room": Nathaniel's voucher (`He sees that you don't even have an empty pocket…`, flag 4;
else `He gives you the note.`, flag 3), Jean's Masonic symbol, the pilot's cap in the dream. Until 2026-12-13 the
engine kept SE's rule for MD, so every such give took the "no room" branch: Nathaniel never set flag 3 and the gate
never opened, Jean's symbol was made twice.

**IF and ELSE pass over bytes, not blocks** (SE 0x1138f / 0x113f5, MD 0x5a106 / 0x5a16c; usecode_vm.md §3a): a
false IF goes on past the first ELSE (0xA3) or ENDIF (0xA2) after it, an ELSE reached while running past the first
ENDIF; on the way a JUMP's four bytes, a 0xD3 literal's one and a 0xD4 literal's two are stepped over, nothing
else is looked at (no nesting count, keyword lists inside not seen). ENDIF itself does nothing.

With calls compared as calls (a near call in SE where MD calls through an overlay stub), INPARTY, OBJINPARTY, LEAVE
and 0xD7 are SE's. Two rules are MD's own, both for the dream (md_dream.md §1): the actor-argument mapper
(0x58e5a) turns actor 1 into actor 0 while dreaming (DS:0x16aa bit 0x10), and OBJINPARTY's search (overlay 91 entry
3, 0x58230) while dreaming looks only in actor 0's things.

**Talking in MD** (read 2026-12-14 from the T)alk target routine, overlay 91 entry 4, 0x576d7, and the talk
entry 0x5a712; found by the bot, which could not leave the dream city). The verb prints `Talk-` and hands the
routine the crosshair's target: an actor, a thing, or nothing (the leader's own tile is the acting member). The
acting member's berry count B (`sensitivity to the feelings of objects`, md_use.md §3af) is the telepathy. In order:
1. **A thing or nothing.** With B, a thing whose status lacks bit 0x01 (the bit the view outlines blue, md_screen.md
   §2a): `You receive no psychic impressions.`, done. A thing with the bit, by kind: the belts and bare rollers
   (188, 191, 192) are talked to as actor 114, the towers and power cables (200, 201, 214, 215) as actor 115, the
   dream machines and the power unit (100, 288, 289, 290) as actor 116 (on to step 2); the others print a text and
   are done:

   | Kind | Text |
   |---|---|
   | 247 strange saw | `This saw was used by a Martian doctor, or "Arborist&, for surgery.` |
   | 249 injector | `This device was used by a Martian doctor, or "Arborist&, on patients.` |
   | 92 masonic symbol | `This was worn last by a dying man.` |
   | 12 ruby slippers | `You receive a momentary impression of a house falling on you.` |
   | 231 gong hammer | `This was used by a Martian whose entire life focussed on measuring time.` |
   | 234 Martian jewelry | `This jewelry was worn by a distinguished Martian, a mayor or "Agrarian&.` |
   | 246 footbags | `These footbags were worn by an elderly, distinguished Martian whose job, "Gatherer&, has no human analog - a combination of undertaker, dustman, and treasurer.` |
   | 275 strange sculpture | `This sculpture had great ritual or religious significance to a city, or "Grove&, of Martians.  The image is of "very proud soil&.` (no line end) |

   Any other thing, or no B, or nothing there: `nothing!`.
2. **An actor** whose status has bit 0x01 (freezing, md_rest.md) while the acting member has no B: `nothing!`.
3. **Yourself** (actor 0 or 1): `yourself`, then, dreaming: `You try to wake yourself up.` and, unless the party is on
   level 3, **you wake** (md_dream.md §8). Awake: in solo mode `Not while in solo mode!`, else `You aren't yet that
   insane.` (MD has no `Talking to yourself?`.)
4. **Your mother** (391): her look name, then `No backtalk from you, young man!` (`young woman!` for a female Avatar).
5. Anyone else: the name (the talk name once met, talk flag 0x01, else the look name; it goes to the next row when it does not fit
   after `Talk-`, and two blank rows follow the talk), then the talk entry, which
   refuses with `Not while in solo mode!` when the solo member is not slot 0, and with `There is no response.` (a line
   before it) for the dead (status 0x10), the asleep (0x04), worktypes 0xa0, 0x1b and 0x07, and an actor with no
   script. SE's other refusals (a member not near, DS:0x205, talking to yourself) are not in MD's entry. Then the
   deferred actions (§EVENT).
A scripted talk (the rescues, md_use.md §3n) passes no echo, and solo mode is set aside while it runs.

**EVENT (0xD1)**: 31 numbers in the routine's switch: 1–11, 51–57, 101–111, 254, 255. The scripts use 28 of them
(by actor): 1 (57), 2 (60), 3 (43), 5 (24, 33), 6 (54), 7 (59), 8 and 9 (58), 10 and 11 (32), 51 and 57 (90),
52 (92), 53 and 54 (82), 55 (86), 56 (85), 57 (90), 101 (107), 102 (106), 103 and 107 (104), 104 and 111 (108),
105 (103), 106 (109), 108–110 (102). 4, 254 and 255 are in the switch but no script uses them. A number not in
the switch prints `CallGuards(N)!` (a leftover name; SE prints nothing). Failures print `Aargh!`.

Many events only store a number (DS:0x247a) that the talk entry acts on after the conversation closes (the
*deferred* actions, a 10-case switch). The talk flags 0-7 are the bytes at DS:0x6ec6 + actor. Actor 0 is the
Avatar's dream self. Read from the code (the RE workspace's dos/md_events_spec.md has the full reading):

| Event | Who | What | Built |
|---|---|---|---|
| 1 | Edison | every panel (458) the party carries (not readied): sound 4, quality bit 0x02 cleared, count 4; two or more set Edison's flags | yes |
| 2 | Jean | Jean (60) dies | yes |
| 3 | Melies | nothing | yes (nothing) |
| 4 | — | actors 24 and 30 come back (status bit 0x80 cleared) | yes |
| 5 | Cooter, 33 | Cooter (24) leaves: off the map at (24,24,6), worktype 0 | yes |
| 6 | Nathaniel | the gate (181) at (707,499) to frame 3 and moved to (706,499); the gate at (708,499) to frame 7 | yes |
| 7 | Legrande | the door (152) at (711,476) to frame 7 | yes |
| 8 | Carnegie | a rail car (410) in x 154-170, y 187-203 with frame over 3 and quality 3 sets Carnegie's flag 0x04 | yes |
| 9 | Carnegie | deferred: the game ends, MARTIAN.EXE runs (the ending; md_scenes.md §3 D) | yes (the ending itself: md_front_end.md) |
| 10 | Tekapesh | deferred: the MIDGAMEA scenes and the world change after them (md_scenes.md §3 A) | yes |
| 11 | Tekapesh | the door (152) at (319,404) to frame 7, quality 0 | yes |
| 51 | Auctioneer | the hitching post (79) at (9,31) to frame 1 | yes |
| 52, 54 | Marshall, Wells | the dream rescue of 92 / 82, then deferred: `You wake up.` | yes (md_dream.md §11) |
| 53 | Wells | six creatures (145) on the party's tile for Wells' dream | yes (md_dream.md §11) |
| 55 | Carver | Carver's dream garden: 86 moved, temporaries removed, seeds and a knife into actor 0's pack | yes (md_dream.md §11) |
| 56 | Lenin | Lenin's ruble puzzle judged (rubles 132 in x 73-87, y 48-81), his flags; deferred: wake | yes (md_dream.md §11) |
| 57 | Auctioneer | the horse trader (91) raised from his body (341) in x 8-22, y 24-57 | yes (md_dream.md §11) |
| 101, 102, 104 | the Shadowlords | deferred: an obelisk (292) and a dream teleporter (461) made | yes (md_dream.md §11) |
| 103 | Tarpch | deferred: Tarpch kills the next figure on the slabs | yes (md_dream.md §11) |
| 105 | Shartek | sound 50; the door (219) at (59,12) or (43,15) by Shartek's place | yes (md_dream.md §11) |
| 106 | Spector | the party moved to the dream respawn point | yes (md_dream.md §11) |
| 107 | Tarpch | temporaries removed, the party to (106,44), actor 0's things deleted, the respawn point set | yes (md_dream.md §11) |
| 108-110 | Raxachk | combat on, the party moved (110,23) / (122,13) / (130,24), bridges (224), the foe count | yes (md_dream.md §11) |
| 111 | Nosfentor | the dream self healed to the Avatar's maximum | yes (md_dream.md §11) |
| 254 | — | adds 1 to DS:0x1686 | yes (md_dream.md §11) |
| 255 | — | quits to DOS | no |

255 (quit to DOS) is not built: the engine keeps running.

## 7. Status
Savage Empire (2026-11-07): its scripts run on the same VM in SE's dialect (§6c), in the game and on
the host (`build/convvm TALK.LZC <actor> kw...`); `make check-se-talk` drives one in the game.

U6: VERIFIED — container + readable layer + the full usecode VM
(engine/converse_vm.c) which executes the bytecode (expression eval, IF/ELSE/
ENDIF, keyword loop, BYE) for NPCs across CONVERSE.A, on host and on the TT.
Game-mutation opcodes (SETF/CLEARF, GIVE/NEW/DELETE, ADDKARMA/SUBKARMA,
JOIN/LEAVE, HEAL/CURE/RESURRECT, PORTRAIT, WORKTYPE, WAIT) apply to the VM's
game-state model; the DATA BLOCK (DPRINT strings, DATA integers + $n string
vars) + INDEXOF (name→index lookup) + INPUT/INPUTNUM (pause + store) work —
merchants list/sell from their item tables, by number or name. Text tokens
$P/$G/$N/$n/$Y/$Z + #n resolve. System numeric vars (karma 0x14, party
0x17/0x18, sex 0x10, hp 0x19, quest 0x1A, worktype 0x20, ...) read from game
state so karma/party/quest-gated branches work. $T resolves to the time-of-day
greeting word (morning/afternoon/evening — the 3-word table in U6 GAME.EXE at file
offset 188628) by the game-clock hour. Still stubbed: the in-conversation INVENTORY UI — see
/docs/rules/usecode_vm.md §3.
