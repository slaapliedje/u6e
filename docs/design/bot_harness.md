# Bot harness: playing u6e through the keyboard

> Provenance
> - Derived from : our own design; the game is driven only through emulated key presses.
> - References   : Hatari's command FIFO (`hatari-event keypress`) and NatFeats (`NF_STDERR`);
>                  the reference's T)alk targeting and ASKC input (usecode_vm.md) where the bot
>                  exposed differences.
> - Tools        : tools/bot (u6bot.py, nav.py, play.py, run.py, se.py, smoke.sh), tools/convkw.c, Hatari 2.6.1.
> - Validated by  : the first milestone run (castle, drawbridge, Britain) on an emulated stock
>                   4 MB Falcon, 2026-10-30: 3,600 keys, 22 NPCs talked through every keyword.
> - Confidence   : confirmed (the harness works); the walkthrough itself is in progress.
> - Last updated : 2026-12-19 (§5: the ST bot programs, TOS key repeat off in the bot build; §5b: a whole game's chapter order, SE's refit); 2026-12-10 (§5b: one bot program per game); 2026-12-08 (§5b: the bot's own program, make bot-prg; 2026-12-04 BOTEDGE.BIN's diagonal bits; 2026-12-01 §5b: SE's crafting through the display's containers; pass_unhurt)

## 1. Purpose

Play the whole game the way a player does, so every system gets exercised in order, and collect
everything that looks wrong. The bot presses keys; it never teleports, never pokes memory and
never calls game functions. Whatever it finds, a player would find.

## 2. How it fits together

```
run.py (segments of the walkthrough)
  play.py  Player: talk_to / sweep / say / issue log
  nav.py   Nav: A* over the game's own passability dump, walking key by key
  u6bot.py Game: Hatari process, one key -> one report, dumps
      |  hatari-event keypress NN  (command FIFO)          ^  @S / @A / @O / @P lines
      v                                                    |  (NatFeats NF_STDERR -> stderr)
  Hatari: stock Falcon, 4 MB, no Fast RAM, TOS 4.04, fast-forward, --natfeats on
      GAMEF.PRG with BOT.REQ in its folder
```

## 3. The game side (render/gamedemo.c, only with BOT.REQ)

- **The report** `@S`: after every key the main loop has handled, once nothing runs on its own
  (no camp, moongate walk or click-travel in progress). Fields: `k` keys received (the lock-step
  counter), `busy`, `L X Y`, the clock and date, the armed verb, `talk` (actor id) and `ask`
  (text entry open), `askc` (the keys a y/n prompt accepts) and `num` (a number prompt), the
  cast / mantra / inventory / status / peer panels, combat mode, vehicle, `over` (the ending), `gold`, `karma`, `rest` (the camp prompt: 1 hours, 2 guard),
  `foes` (hostile actors within 8 tiles), the party `id:hp/max:mp:level:poisoned`, then the free text:
  `msg` (the message box), `conv` (the conversation transcript), `typed`.
- **Dumps** on function keys (no game effect): F2 actors on this level (with each NPC's live worktype `wt`), F3 objects within 24
  tiles plus the pack and every member's readied things (`@E id slot obj`), F4 the passability file `BOTPASS.BIN` (one byte per tile: bit0 walkable as
  the player's step decides, bit3 water) and `BOTDOOR.TXT` (every door: x y frame); a game with its own step rule
  (SE's open edges) also writes `BOTEDGE.BIN` (one byte per tile: bits 0-3 a step up / right / down / left from it
  passes the game's step test, bits 4-7 a step up-right / down-right / down-left / up-left), which nav then uses for every
  step; in SE nav also steps diagonally (dearer than two straight steps, never through a door): the stepping stones
  to the cave south of the Urali village, (986,415) to (987,414), are crossed only that way. SE's state line adds each member's combat mode
  (`id:hp/max:...:cm`); U6's stays as it was. SE/MD's F2 rows for party members add what followers_walk asks
  (`wn` worktype, `sl` asleep, `pa` paralysed, `z` level); SE/MD's other actors add `sl` (asleep) and `on` (their kind's object number).
- **Output channel**: `BOT.REQ` holding `n` sends the lines through Hatari's NatFeats `NF_STDERR`
  (opcodes $7300 / $7301), which never touches the screen; otherwise GEMDOS `Cconws` (the VT-52
  would draw over the game).

## 4. The host side

- **Lock-step**: `Game.key()` sends one scancode and waits for the report whose `k` covers it, so
  the game's "drain the backlog to the newest key" rule never merges keys. Scancodes go as two
  digits: Hatari reads a one-character argument as that character (`1` would type a "1", not Esc).
  The FIFO is opened per command: Hatari polls it non-blocking and complains on every empty read
  while a writer holds it open.
- **Esc** is sent only in text entry or with a verb armed. In plain play u6e's Esc quits.
- **Walking**: A* on the dump, 4 directions. A closed door on the route is opened with U)se and
  trusted only if the game's message says so; a refused step first re-dumps the map, then waits a
  turn, then routes around that tile. A level change ends the walk.
- **Talking**: get within 3 tiles, T)alk, walk the crosshair onto the NPC, Enter. The bot answers
  a question the script itself answers (the Compendium questions: the keyword list after the
  question text, from `convkw <dir> <npc>`), declines y/n prompts with one key, picks each party
  member in turn at "Which of you?", then sweeps the NPC's keywords (`convkw <dir>` lists them
  from the user's CONVERSE files at run time; nothing derived from game text is stored) except
  join/leave, and says bye.
- **Issues** (`issues.jsonl`, with a screenshot): "not implemented" text, console output that is
  not ours, a T)alk that did not open, a keyword with no reply, an empty reply, a conversation that
  will not end, a crash of a segment. `transcripts.json` keeps every conversation.

## 5. Running it

```
make game-falcon convkw build/mksave
mkdir hd; cp build/gamef.prg hd/GAMEF.PRG; cp refdata/dos/u6/{CONVERSE,PORTRAIT}.? hd/
cp build/U6.PAK build/U6FE.PAK hd/; build/mksave refdata/dos/u6 hd/SAVE.000; echo 3 > hd/MIDI.CFG
python3 tools/bot/run.py hd out [castle bridge britain]
```

The first milestone (Lord British, the party, the castle, the crank and the bridge, every NPC in
Britain) takes about 110 s of wall time for ~3,600 keys.

The emulator never outlives its run: Hatari can ignore SIGTERM, so the child is started with
PR_SET_PDEATHSIG (SIGKILL when the harness dies), a failed start kills it, quit falls back to a
hard kill, and SIGTERM/SIGHUP run the run's cleanup. For a hand-run Hatari use `timeout -s KILL`.

Other machines (`BOT_MACHINE`): `falcon` (the default), `tt`, `st` (GAMEST.PRG from `make bot-prg-st`,
build/bot{,-se,-md}-st/gamest.prg, a 4 MB Mega ST with TOS 1.04; the first report can take minutes). On
the ST, TOS's own key repeat turned bot keys into several: a key's release can reach the ST late while
the game is busy, and TOS repeated it (18 Spaces typed into a conversation; a second F4 rewriting the
pass dump as the bot read it, a NavError "0 bytes"; stray "Pass!" turns in Martian Dreams). So the bot's
build (`U6E_BOT`) turns TOS's key repeat off, conterm ($484) bit 1, with the key click's bit 0
(platinput.c; players keep the repeat), and each key is held 3 ms, `BOT_KEYHOLD`. The Amiga ones, `a1200`, `ecs`, `a500`,
`rtg`: the drive folder holds the Amiga bot build as `U6E`
(`make BUILD=build/bot-amiga U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=U6 game-amiga`, with
`AMIGA_CPU=-m68000` for an A500, or `make bot-prg-amiga` and `bot-prg-amiga-68k`) and the same data. The game runs in Amiberry on its own hidden X
display (`tools/amiga/run.sh start` / `stop`, `$BOT_AMIGA_DISPLAY`, default `:158`); BOT.REQ holds
`c`, so the reports go to CONSOLE.TXT, which the bot reads as it grows; keys go in by xdotool
(`BOT_XDO_LOG=FILE` logs each call). Amiberry has no fast-forward: on the A1200, U6's castle
segment took 24 minutes (2026-12-19, 0 issues, the same end state as the ST's), 13 of them two
pass dumps of the surface at 6.5 minutes each, which is why F4's wait is 20 minutes there.

A plain 68000 Amiga (`BOT_MACHINE=a500`, programs from `make bot-prg-amiga-68k`) runs best with
`AMIGA_CPU_SPEED=max`: run.sh then turns cycle-exactness off and `cpu_compatible` on. That CPU is about 130 times an
A500's and still faults on a word read at an odd address, as the 7 MHz one does (tried with a small
program, 2026-12-23; the 68020 machines read it without complaint). So the run finds alignment bugs
that the A1200 hides. Ultima VI's castle and bridge took 2 minutes there on 2026-12-23: 0 issues, the log and
every conversation the same as the baseline's.

Ultima VI was won there on 2026-12-24, from a new game to the last page of the ending (22 chapters, with the test stock of
spells), resumed only from its own checkpoints after each fix. Three bugs in the game:
- the program could not load a save on an Amiga with 1 MB of Chip RAM (working buffers now overflow into Fast RAM);
- a risen companion's body stayed in the save, and the next fall on that level could cost him what he carried
  (combat.md §3d; every machine, all three games' saves; `make check-u6-body`);
- the original chipset's sprite pointer stayed over the ending (Amiga only).

Found in the bot:
- Hunting: eggs are looked at when the party enters a new 8x8 block. Stopping 13-15 tiles off can miss every block line within
  the egg's 20 tiles, and nothing hatches for hours. 9-12 always crosses one.
- The invisibility ring vanishes one day (1 turn in 1001). Hythloth's drakes and the three statues' guards are then passed
  with Mass Invisibility, cast again on each level: mandrake and black pearl from Xiao.
- Supplies: ash and blood moss for Wind Change, 40 silk for Arbeth, 300 gold for the basket (earned from the trolls).
- A chapter that could not reach its person returned without an issue and was saved as done (the lens, missed for a day).
  `go_to_actor(..., must=True)` fails it. The object report also lists what people met carry: only the party's own counts.
- Papa takes the fish on the second visit. A red gate can open under a shopkeeper who then stands on it: another gate.

Savage Empire (31 chapters) and Martian Dreams (22) were both won there on 2026-12-23, each from a new game, resumed
from its own checkpoints after each fix. One save was repaired by hand: Martian Dreams' before the towers, where the
rounds lay under the trunk (the second bug below). No crash and nothing that only a 68000 does. Three bugs in the game,
on every machine:
- poison wounded in silence, and woke no sleeper (se_combat.md §3c);
- what a search brought out lay under its holder after a load (formats/objblk.md "Stacks");
- one walking alone shared a companion's tile, where DOS has the two change places (rules/movement_turns.md §2).

Found in the bot, most of it also behind the A1200's trouble:
- approach() gave up after six walks, whatever ended them (SE's Inara, MD's Jean). A try counts only when stuck.
- retried() saved again before each try, so a bad start replaced a good one, and the Avatar's death was not a lost
  try until the step was over. One save now, and the death ends the try.
- MD's Olympus mine: a fight at foes behind rock emptied the rifle; the tent is refused there, and the retreat led round
  the mine into worse. Now: rounds kept, the ammonoids' cave left alone, a badly hurt party climbs out to sleep, the
  Avatar goes to Jean and the radium alone with a torch (the rockworms strike whoever follows him) once no foe is near
  those who wait, and the way out is a run, with only one or two pursuers turned on.
- SE's Sharptooth fills four rows, two of them above him when he faces north: the way beside him is planned round that,
  or the spear of Shamap is thrown (it reaches 5). He can wake at once (1 turn in 21): then the save again.
- SE's drones on the way to the Thunderer: the weak who flee fall one by one behind the Avatar. Everyone fights, the
  party closes up every few steps, and a few blows go between two healings.
- MD's lost fights were empty guns each time: the rifle inside the lead box left at the pod, every spare round gone with
  Sherman, rounds dealt to the wrong member. Count what each one holds before changing the tactics.
- MD's voyages by barge end after dark: everyone needs warmth 10 (md_rest.md §10a), from what the party carries.
- SE's Tuomaxx sleeps from 02:00 to 04:00. A fall in MD's second dream only leads back to Raxachk's hall, so no try is
  given up there for being near death.

Martian Dreams was won on the A1200 on 2026-12-22 (`BOT_MACHINE=a1200 AMIGA_CPU_SPEED=max
BOT_AMIGA_DISPLAY=:159 BOT_MD_HD=... python3 tools/bot/md.py OUT ...`), chapter by chapter from a new
game, with one exception: the Hellas machine chapter failed about 16 times and was taken from the ST
run's save (its SAVES.DAT copied into the A1200 run's checkpoints). Everything else ran on the
A1200: the Hellas dreams, the pod, Elysium and its dreams, the towers, the metal woman, the canals,
iron, the theft, Argyre and its dream, Raxachk and the ending. What the run found was all in the
bot, none in the engine or the port: a give aimed by the report's cursor (0,0 during M)ove), so no
clothes ever reached the Avatar; the 16-thing limit counting readied things too; a bag dropped to
make room swallowing what was dropped after it; Sherman leaving with the wrench and the shovel; the
barge to Syrtis sailing into the night.

Savage Empire was won on the A1200 the same day (`BOT_AMIGA_DISPLAY=:158 BOT_SE_HD=... python3
tools/bot/se.py OUT ...`), every chapter on the A1200 from a new game, the queen falling to the
Avatar alone as on the ST. Again nothing in the engine or the port; the bot's faults were: the
refit ending at night beside the hub, whose drones then waited at the trap door (it now rests for
day and rides out and back in while they stand there); the metal head handed over below, which
walked the Avatar north of the Kotl stairs, the one way back being a step onto them; the Kotl
healing crystals never used (now after Aphazz, from beside the one healed: `On ` reaches one tile
from the holder); play.near_death skipping actor 9 in every game (U6's Sherry; in SE Triolo, who
fell unheeded); no heal during a fetch, the Avatar beaten alone while a soloist walked (party mode
first now); the refit skipping the pouch of 22 pinde while the party had 15, so the caves were
reached with 7 (the supply chapter takes it now, and lightens the Avatar for food); the chapter
reload treating a companion's death in the queen's caves as a lost try; and that lightening
handing the black staff to Aiela, from whom it could not be taken back in the dark (M)ove's holder
must be seen within 4 tiles), now kept and taken back by torchlight before the drum.

## 5b. The smoke check, and Savage Empire

`make bot-smoke` (tools/bot/smoke.sh) is the quick check after a change, about 4 minutes:

- **The program** is the bot's own build, `make bot-prg` (build/bot/gamef.prg): the release Falcon build
  plus the three files the bot stages (BOT.REQ, MAGIC.REQ, BOTTOUGH.TXT). Since 2026-12-08: the dev build's
  make-check scenarios (~280 KB of code) had left the 4 MB Falcon 16 KB in play, and the U6 run broke for
  want of memory (memory_streaming.md). Since 2026-12-10 it is one program per game, as the player's are:
  build/bot/gamef.prg carries only U6 (smoke.sh's U6 run), build/bot-se/gamef.prg only SE (se.py on the Falcon).
  `make bot-prg-st` builds the same three for the plain ST (se.py and md.py take them with `BOT_MACHINE=st`).

- **U6**: castle + bridge on a fresh drive. The run is deterministic, so `run.log` (times cut)
  and `transcripts.json` must match a baseline taken at a known-good commit
  (`tools/bot/smoke.sh baseline` writes build/bot-baseline). A difference is either a bug or a
  change in what keys do; find the first differing log line and explain it.
- **SE**: `tools/bot/se.py OUT smoke` boots Savage Empire and checks walking, L)ook, T)alk to the
  nearest scripted actor (Intanya, whose waking question it answers), and S)ave then restore.

`tools/bot/se.py OUT talk` is the SE conversation sweep: every actor with a TALK.LZC script on this
level, nearest first, every keyword (convkw reads TALK.LZC), BOTTOUGH.TXT on. `SE_START=x,y` builds
a pack whose party starts there (mkworld's start, as `make world-se SE_X= SE_Y=`). SE's waking
questions jump straight into their own keyword loops; `convkw <dir> <npc>` lists those too (the
question, then its keywords), and the bot answers a question that ends "(page N):" from them.

Found by the SE runs (2026-11-10):

| finding | state |
|---|---|
| Huitlapacti (31) and Zipactriotl (55) gave "No response.": the engine refused actors with 0 HP, but DOS tests the dead and asleep status bits (both start with 0 HP and talk) | fixed (converse.md §6c, se_talk) |
| L)ook said U6's "Thou dost see"; SE and MD say "You see " | fixed (game layer `see`) |
| The party cannot leave the hut it wakes in: SE's doors (obj 234, doorway 236) have no use yet | fixed 2026-11-11: SE's doors as its GAME.EXE has them (rules/se_use.md §4) |
| Restore fails on a 4 MB Falcon, "Not enough memory to restore.": SE leaves 19 KB free (910 KB with 14 MB) | fixed 2026-11-11: the faces and scripts stream (memory_streaming.md, the library tail); 777 KB free. The same shortage had kept an opened door in the blocking map |

From the waking hut on the 4 MB Falcon (2026-11-11) the sweep opens four doors and talks to 17 of the 48
surface actors in under 3 minutes with no conversation issues; the rest are behind water, other doors
or on other levels. The engine's door list for the bot (BOTDOOR.TXT) comes from the game layer
(`bot_door`): SE reports a shut door at frames 5/7 and leaves an open one out, because it has left the doorway.

SE's route (tools/bot/se.py, docs/design/se_walkthrough.md; 2026-11-30): two opt-in hooks keep U6 as it was.
`Player.shun` is a foe the bot walks around and never fights (SE: the tyrannosaurus, armour 255), and
`Nav.hazard_fn` gives the tiles near it a high cost, looked at again whenever foes are in view. se.py also wraps
`p.walk` (`keep_party`): a long walk goes in legs of 12 tiles, the party gathered after each; a straggler is walked
back for and led on in legs halved down to one step, and left after 12 tries (the next plate gathers it). Plate
rides through the hub save first and reload if a member dies there (`hub`); the issues of a retried try are only
logged. A sleeper (worktype 0x91) is waited for by resting until sunrise.

SE's crafting (2026-12-01) goes through the display's containers as a player does: Enter on a carried
container with no verb opens it (the report's `ic` is the open one's id, 0 the pack); `display_pick` picks within
the list shown; M)ove, a thing inside, then the crosshair onto the container's picture above the pack
(0x118,0x10) takes it out a level; M)ove, a loose thing, then a container's cell puts it in. SE's "On " is the
armed verb X in the report (the prompt is not in the message). A third opt-in hook, `Player.pass_unhurt`, passes
by for 300 keys a foe that a fight left unhurt and out of reach (SE: a swimmer in the river east of Kurak).

A whole game from a new one (2026-12-19), one chapter after another, each saved (`save:NAME`) so a failure is fixed and
resumed from that game's own last save (`--from NAME` and the rest of the list; `BOT_STOP=1` stops at the first failure):

- **SE** (se.py): start rafkin lab grenades jimmy party pindiro topuru bluestone urali fabozz aiela kurak barako
  disquiqui jukari haakur sakkhra barrab yolaru nahuatlaprep gem **refit** kotl kotlloot panel drum supply march queen
  ending. `refit` (pinde from the pouch by plate 13, Intanya's heal, food, torches) does nothing when the party is
  stocked; a party that reaches the Kotl city with no food heals nothing by resting (se_rest.md §4).
- **MD** (md.py): its chapters in md.py's SEGS order, start to the ending.

## 6. Found by the bot so far (2026-10-30, all fixed)

| finding | where |
|---|---|
| The starting reagents and spellbook named "Nothing": seeded before BASETILE was loaded | gamedemo.c boot |
| The opened castle drawbridge could not be crossed: forced passability (tileflags3 bit2) was never applied | world.c + build_blocked |
| The clock ran ~40× too fast: a step cost a flat 10 minutes | movement_turns.md §3 |
| U)se on a door hung in a doorway worked the arch: "Nothing happens with the doorway." | usecode_use.md Doors |
| Keyboard T)alk only took an adjacent direction; the reference's Talk- cursor reaches anyone in view (shopkeepers behind counters) | usecode_vm.md |
| A y/n prompt accepted a typed word, which ended the conversation; the reference takes one listed key | usecode_vm.md §6c |
| A backtick before a substitution was printed literally ("\`Jim") | usecode_vm.md §6d |

Two reports were the bot's own mistakes, not the game's: Chuckles's goose riddle repeats until it
is answered "n" (the bot always said "y"; it now switches keys when a question repeats), and
Wilbur's "Which of you?" ends on 0 with no reply (the script jumps back to the keyword prompt).
The castle, bridge and Britain segments now run with no issues (3,632 keys, 111 s).

## 6b. Segments added 2026-10-31: combat, a cave, the orb

- **Combat** (`Player.fight`): combat mode on, A)ttack the nearest reachable foe through the
  crosshair when adjacent, else step toward it; until no reachable foe is within 8 tiles. A foe
  behind rock or water is not a fight (`foes()` keeps only foes with a walking route). `walk()`
  stops to fight whenever a new foe appears. The castle segment fights the opening gargoyles first.
- **cave**: walk from Britain to the cave at (185,436) (the one at (234,409) is walled in by
  mountains on the Britain side), light a torch from the pack, explore level 1, take the nearest
  way down to level 2, explore it, then climb back by the remembered arrival points.
- **orb**: U)se the Orb of the Moons, walk its crosshair to positions 3, 19 and 8, step into each
  red gate and check the destination against moongates.md §3.
- A walk ends on a level change or a jump of more than 2 tiles (a moongate, a resurrection).

Found and fixed (game):

| finding | where |
|---|---|
| No party death: melee and foe spells took the Avatar and companions to 0 HP and play went on | combat.md §3d |
| A finished conversation's portrait stayed up until a walking step; U)se, the pack and messages after a talk were hidden behind it | usecode_vm.md |
| The pack list ran through the message box and showed only 15 rows: the torches (row 17) could be selected but not seen | gamedemo draw_inventory |
| The orb's "Where:" took only the eight neighbours from the keyboard, so 18 of its 26 destinations needed the mouse | moongates.md §3 |

Bot-side mistakes found on the way: answering "y" forever to Chuckles's riddle, reading a
moongate jump as a failed step, chasing foes it could not reach, and resuming a surface walk on a
dungeon level. A full run (castle, bridge, Britain, cave, orb) now takes about 200 s with no issues.

## 6c. Segment added 2026-10-31: a shrine

- **shrine** (Compassion): Ariana (13) shows the rune and sends the party to her mother; Anya (15)
  grants permission; Ariana hands it over. U)se the rune with the right mantra away from the
  shrine ("No effect!"), the orb to position 4 (beside the shrine), fight the guardians, a wrong
  mantra at the force field ("Wrong mantra!", the field stays), the right one ("Done!", the field
  goes), then T)alk to the shrine: meditate, who (the Avatar), the mantra; the level shown in
  the party report must follow a "gained a level".

Found and fixed (game, all in the conversation VM; usecode_vm.md game state and §6c):

| finding | effect |
|---|---|
| GIVE / NEW / DELETE / HASOBJ treated only actor 0 as the player | Ariana said "here you are" and gave nothing; Lord British's castle key never arrived |
| WEIGHT took one argument instead of (object, quantity); CANCARRY was a constant | "you're carrying too much right now" at Ariana with a near-empty pack |
| The gold object was 104 (the shovel), not 88 | every merchant said "you don't have enough gold" whatever the party carried |
| Pack counts were indexed by the low byte of the object number | the quest items 394-417 seven scripts give would have arrived as other objects |
| GIVE / NEW dropped the quality argument | a given key opened no lock |

Bot-side: the order of the rune talks (Anya only grants permission once Ariana has sent you), and
the y/n / number answers per word raised from 8 to 16 (Wilbur's horse sale asks each member now
that gold works). A full run (castle, bridge, Britain, cave, orb, shrine) takes about 230 s with
no issues; the guardians leave the Avatar near death, so keeping the party alive is next.

## 6d. Shopping and staying alive (2026-10-31)

- **shop**: buy 4 torches from Efram (22) — which of you: 1, how many: 4 — and check the gold
  (−12) and the pack (+4); then ask for more than the purse covers: he sells what it pays for
  ("That's all you can afford").
- **Staying alive**: after every fight and at each segment start the bot C)asts Heal while a
  member is below 60% (it lands on the most wounded); a walk under fire from foes it cannot reach
  (cyclopes throwing boulders) heals and goes on, and gives up only when no heal works (`Danger`,
  which ends exploring so the cave segment climbs out). R)est is tried after a fight when a
  member is below half (wilderness only; it walks to a spot with the 3×3 open when "Not enough
  room!"). Walking up to someone to talk fights on the way.
- The Avatar's death and a companion's death are noticed on every report (dumps included) and
  recorded as issues.
- Report fields added: `gold`, `rest` (the camp prompt).

Found and fixed (game): plural/singular markers printed literally ("4 Torch\s"; usecode_vm.md
§6e); Detect Magic could not be aimed from the C)ast menu and Heal / Great Heal used placeholder
amounts (magic_skills.md §5h).

Bot-side: the sweep answered "y" after bye and bought Wilbur's horse and a night at the inn (now
"n" unless asked); scancode 8 sent as "08" (Hatari reads octal: now hex); the death checks missed
walking keys and dumps; `use_pack` counted rows and missed after a long message (now steps until
the prompt names the item).

## 6e. A healer (2026-10-31)

`healer` (after `shop`, at 13:30 while Tiberius, 26, is in his shop: the F2 dump's `wt` is 0x90)
asks him to resurrect with nobody dead and to heal: a wounded member must come back to full for 30
gold, or free when the purse is short, and with nobody hurt he must say all are well.

Found: every healer opened with "I see that carries a parted friend" and asked 400 gold, because
OBJINPARTY was a stub that answered "actor 0 has it"; RESURRECT raised the carrier instead of the
body it carries; and per-member gold counts saw the pooled purse once for each member ("392 short"
with 2 gold in a party of four). All three in usecode_vm.md §6f; the HEALSYNC lines of the
INVSYNC.BIN hook check a carried body and a lost one rising.

`sell` (after `healer`; waits with space until Max, 18, is at work at 14:00) sells Max a weapon:
the offered item must leave what the party carries (pack or readied, the F3 `@E` rows) and the gold
rise by the offered price. Found: WOUNDED read the dead flag, so Tiberius called a hurt party well
(§6f); readied things were invisible to scripts, so Max said nobody had anything he needed; and a
DECL into a data-block element was dropped, so his "which one?" list showed every line as the first
item (usecode_vm.md §6g). Run r26: 0 issues, 302 s, a Sword sold for 25 gold.

## 6f. A companion dies (2026-10-31)

`death` (after `sell`, before `healer`; the order is now shop, sell, death, healer) has the Avatar
walk up to Shamino (3) and A)ttack him until he is hurt, then Iolo (4) until "Iolo killed!". It checks
that a struck companion never turns hostile, that Iolo leaves the map but stays in the roster at
0 HP, that his body (339, quality 4) lies where he fell, that karma drops by 5 (the `@S` report now
carries `karma`), and that G)et picks the body up. `healer` then takes it to Tiberius: carrying a
body, he asks 400 gold at once, and with too little he must say how short, keep the body and leave
Iolo dead; with 400 Iolo must stand up on the map. Heal is asked for the first living wounded
member. `Player.meant` lists companions killed on purpose, so the watcher doesn't report them.

Found while building it (combat.md §3d, usecode_vm.md §6f):
- a companion killed by the Avatar's own blow, a field or poison was taken off the map at once, so
  it left no body (party_deaths never saw it);
- striking a companion turned it hostile and could award experience;
- a companion's death cost no karma (the reference: 5, "allowing your party to die is bad karma");
- HEAL cleared the dead flag, so Lord British's "heal", or a healer told to heal the dead member,
  raised it for free.
The crosshair now names a party member by its name ("Iolo."), not its type ("musician.").
After the death, the cave segment's 8-hour camp healed dead Iolo back to 51 HP and he stood up
again (rest.md §4); a yellow potion could do the same (usecode_use.md). Both now leave the dead
alone, and the rest helper reports any member who rises from 0 HP. Run r30: 0 issues, 301 s.

`help` (after `healer`) casts Help with Iolo still dead: Lord British's revival (magic_skills.md
§5d) must put the party in the throne room (307,352), Iolo back on the map, everyone at full HP,
in one of his throne hours, with karma unchanged. Talking to Lord British raises nobody: his
"heal" only HEALs and CUREs each member, with no RESURRECT; Help is how the game has him do it.
Until 2026-10-31 u6e's Help only moved the party beside him.

Found by the runs after Help went in (2026-10-31):
- the camp put dead Iolo back on the map (laid down, stood up, and as the party's bard playing his
  lute), and the game killed him again each time: two more bodies and 10 karma (rest.md §4); a
  companion now dies once (its dead flag), and the dead take no part in the camp or the guard;
- Help, and the Avatar's death, left the raised companion's carried body in the pack (combat.md §3d);
- the to-hit roll used dexterity for every blow; the spec's rule (combat.md §2) is now the code:
  strength for clubs, maces, the spiked helm, the two-handed hammer and the unarmed blows of
  strength-based types, curse −3 on both sides, a sleeping or time-stopped defender at dexterity 1.
  The fight that led there was legitimate: a winged gargoyle with dexterity 48 cannot be hit by an
  Avatar with 18, so `fight` now notes "too nimble" after 20 straight misses instead of an issue;
- harness: a dump key pressed as a camp ends is counted in the camp's last report, so the dump
  arrived after the report the bot took as its answer (an empty pack: "rune not in the pack");
  dumps now read on to their end marker and press again if the key was swallowed;
- tactics: a cyclops out of the Avatar's view beat Iolo to death at the back of the line while the
  bot walked on; the walk now stops to heal when anyone is struck, and the orb segment camps at the
  cave mouth first. Run r36: 0 issues, 310 s.

Still not run: a paid resurrection, since the party has 27 gold against Tiberius' 400.

## 6g. Gold: loot, farm, trade, paid (2026-11-01)

Where gold comes from in the reference: Lord British's talk raises nobody and every healer asks 400
(Tiberius, Dargoth, Tara, Tobatha, Dezana, Sasha); the money is in the creatures. A hatched creature
carries a kit from the creature table (weapons, armour, treasure: gold, a chest, a caster's purse,
eggs.md §3c), and its remains hold it. u6e gave hatchlings nothing, so the party could never earn.

- `Player.loot` (after every won fight): U)se the new remains and chests, G)et what lies on top of
  them while it is worth carrying (gold, gems, potions, torches, food, and what Max buys: sword, chain
  mail, iron helm, leather armour, plate mail), leave the rest. A looted chest that blocks the way
  (chests are impassable) is picked up when a walk finds no route.
- `farm` (after `cave`): more cave trips, a camp at the cave mouth before each, while the purse plus
  Max's share of the loot is under 450 and three Heals' worth of reagents remain (at most 5 trips).
- `trade`: sell Max only pack items he lists, never readied ones; waits for his shop hours when he
  says it is shut. `paid`: with 400 gold, Tiberius cures the poisoned, then the death segment again,
  then Tiberius raises Iolo.
- `shrine` waits for daytime (fighting while it waits): Anya rests at night. `orb` moves and
  retries when a townsperson stands on the gate's tile ("Failed.").

Found by these runs (all fixed):
- hatchlings carried nothing, and kit-holding remains (dead cyclops 340, dead gargoyle 341, reaper,
  drake, mongbat, deer, mouse, dead animal) were not searchable (usecode_use.md containers);
- a foe the **Avatar** slew in melee vanished: no remains, no dead flag (combat.md §3c);
- G)et never rebuilt the blocking map, so a picked-up chest left an invisible wall;
- U6 gold picked up went into the pack as an item, which no merchant and no save counted; it now
  joins the party's gold (usecode_use.md);
- the castle's worker gargoyles' armour and the cave's hammers overloaded the pack: Ariana would
  not hand over the rune ("you're carrying too much") — correct, hence the selective loot.

Run r49: 0 → 95 gold from the first cave, 328 after two more trips, 408 after selling Max six pieces.
The paid resurrection still did not happen: chest traps had poisoned the Avatar and Shamino, the
Heal reagents were gone, and the Avatar died of poison on the way to Tiberius (poison kills in the
reference too: 1 damage, 1 chance in 8 a turn); his death's recall raised Iolo instead.

Poison (2026-11-01): `@S` now reports each member as `id:hp/max:mp:level:poisoned`.
`Player.cure_up` (before each segment and after each won fight) has a poisoned member drink a red
potion, else the Avatar casts Dispel Magic on them (U6 has no Cure spell; Dispel Magic clears poison,
magic_skills.md §5b). `farm` stops a trip early only if nothing cures (no potion, no reagents, and
Tiberius unreachable: he cures for 10 gold a member); `paid` cures first and wants 400 + 10 a
poisoned member. Trapped chests are still opened: a trap costs a Dispel, and skipping chests would
halve the gold.

Found by these runs (all fixed):
- C)ast's "where?" took one direction key, so no keyboard cast could aim at the caster's own tile
  (a click could): Enter there now does, and Dispel Magic aimed there cures the caster
  (magic_skills.md §5b, MAGICFX '7'). A failed aim had left the verb armed, which swallowed the
  next segments' keys;
- the healers' RESURRECT took the body out of the pack only after the turn, but the script asks
  "another slain friend?" in the same turn, so Tiberius raised Iolo again and again
  (usecode_vm.md §6f, cvmtest).
Not bugs: Tiberius's script charges nothing for a resurrection when the carrier holds 400 itself
(only the party collection pays), and charges heals and cures to the patient's own gold, so a
companion is healed free at karma 40 or more. The reference runs the same bytecode
(usecode_vm.md §6f); the bot now expects it.

## 7. Next

Segments still to write: the other seven shrines (their runes come from quests and NPCs), ships, the gargoyle lands and
the ending; more spells; theft (deviations.md). The paid resurrection runs (§6g).
