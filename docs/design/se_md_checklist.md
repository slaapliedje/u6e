# Savage Empire and Martian Dreams: the road to the U6 standard

Started 2026-11-06, after U6's deviations register came down to the user's choices and the
machine rows. The bar is the same as U6's: each game plays as its DOS GAME.EXE has it, and the
differences left are listed in its own register. Rules come from that game's GAME.EXE
(`~/src/u6e-re/dos/{se,md}.bin`, Turbo C++, not EXEPACKed), read the way U6's were
(docs/design/multigame.md has the history).

Each item names what it is done by. Savage Empire goes first; Martian Dreams follows the same
list once SE's seams exist.

## Shared groundwork
1. **Full packs.** `mkworld` builds SE and MD in the full pack layout from each game's own
   files: actors and schedule (LZDNGBLK roster), basetile, animation, tile flags 1-3, indoor and
   roof data, darkening tables, weights, stackables, cursor, readied gear, gold. Sections a game
   lacks are written empty, not stubbed in the engine. The core-pack path in gamedemo.c goes.
   Done when SE and MD boot from full packs with NPCs walking their schedules, and the U6 pack is
   byte-identical.
2. **Game layer seams.** gamedemo.c holds U6's game layer: about 120 literal obj_n tests plus
   the use switch, spells, food, light sources, the paper doll. These move behind a per-game
   table (use, look/search, ready, combat numbers, rest, the casting verb, new game, panel art),
   with U6's code moved, not changed. Done when U6 plays byte-identical through the bot run and the
   test suite, and SE/MD no longer reach U6 rules by accident.

## Savage Empire
3. Conversation: TALK.LZC scripts on the conversation VM, with SE's opcode differences read from
   its talk driver (`talkdr`).
4. Objects: SE's ready table (modern weapons, "can't use modern weapons"), weapons and armour,
   look and search texts.
5. U)se: SE's whole use switch (grinding, gunpowder, pots and clay, tar, torches, fishing, the
   bucket, skinning, the camera, the raft and turtles, flintlocks, grenades), read case by case.
6. Combat and the party's powers: Triolo's and Intanya's invocations (Heluzz, Aphazz, Motazz),
   offerings, ranged weapons, monsters; the totems (rules/se_use.md §5n); fallen creatures as bodies in their actor slots (status 0x10)
   and the bell on a fallen tyrannosaurus (rules/se_use.md §5i); the hazard routine (fire and other
   harmful tiles, 0x359:0xda8, used by the bucket's fires §5q); trees in a blast (§5b); a readied
   flintlock's frame (loading, firing; §5k).
7. Rest and food: SE's rest rules and the dream at the first rest.
8. Panel and screens: SCREEN.LZC and BKGRND.LZC, SE's portraits, cursor and font as DOS draws them.
9. Front end and scenes: intro, character creation, MIDGAME1-5, ENDGAME, MUSIC.LZC.
10. Saves: SE's objlist layout, the 8 slots.
11. Levels: the underground levels, the trap door, level transitions (SE's level change 0x8cb:0x855:
    the rope, the hole in the ceiling, the trap door 160, the stairs 259 and the gem's trap door sealing
    behind the party, caves 163 and 227; the jungle drum's scene, rules/se_use.md §5r).
12. Register: SE's own deviations list, worked to zero like U6's.

## Martian Dreams
13. Items 3-12 again against MD's GAME.EXE (its overlay after the MZ image included), plus what
    MD alone has: the era technology, berries, the Lowell interview at creation, the many scenes.
    Broken down 2026-12-07 (the user: build SE's gaps and MD before more bot runs):
    - 13a. **Reading MD.** GAME.EXE is an MZ image (271,024 bytes, `md.bin`) plus 70,688 bytes of Borland
      VROOMM overlays (`FBOV`). Extract the overlay segments, map each stub to its code, disassemble, in the
      RE workspace (outside the repo). Done when every overlaid routine has an address we can read.
    - 13b. **Conversation.** MD's TALK.LZC already runs in the SE dialect (Johann, Nellie Bly, Dibbs, Sherman,
      Chsheket answer name and job, 2026-12-07). Read MD's talk driver: the statement and value-op switches, its
      EVENT table, flags, and what differs from SE (converse.md §6d). A census of every script; a host check
      like `make check-se-scripts`.
    - 13c. **Objects.** The ready table, weapons and armour, look and search texts, weights, containers. 2026-12-07: built (md_combat.md §1-2, md_look.md, md_move.md: L)ook, G)et, D)rop, M)ove, containers); left for 13e: the far-reaching power and effective strength; for 13j: the rail car pushed on its track.
    - 13d. **U)se.** MD's whole use switch, case by case (the machines, tools, the rail cars, the berries' use).  2026-12-08: MD's U)se is a TABLE (125 kinds, 75 rules with On/To lists, ~65 handlers), not a switch: the dispatch and the table built (md_use.md); handlers built: containers, doors, automatic doors, the gate; the lights (lighting, lamp oil, putting out, burning down, taking off, MD's level of light, a flame on what burns, the rubles' pyre; md_use.md §3e-§3i); the target picker as DOS (the target's name, bare ground, out of reach; §2a) and rule 60 (oil or potash on a rusted door, the film set; §3j); reading (rule 1: MDTEXT.LZC and the affidavit in a paged window over the map, §3k; MD's text font is SYSTEM.LZC item 3 as SE's); rule 2 (gloves, tongs, pool cue readied by use, §3l); the tent read (§3m, built with R)est); the manuscript and the mirror (dream puzzles, §3n); the spittoon, the ruby slippers' clicks, pouring between buckets, the oxygenated air bottle, the instruments and the gong (§3o-§3t; the slippers' finale waits for the scenes, 13h); the levers and the power plant (§3u, md_power.md: door locks and doors, drawbridges, the underground and surface power, the coal and the conveyor, the ruby lenses, the canals and the valve, Chsheket's treatment; the scenes they start wait for 13h, the dream levers' dreams and the turned directions for 13j); MD's register of DOS slips started (md_deviations.md, 2 rows); the machine repairs: switch bar, drill, panel, track, cable spool (which turns on the surface power), and the hint words (§3v-§3aa); digging, burying and planting, the pod, the shovel's loads, coal into the furnace (§3ab); feeding the mound; prying and nailing, the hatch, the geode (§3ac); the sextant and the spyglass (§3ad); the switch bar turned and the bucket (§3ae); the berries and dizziness, saved at MD's places (§3af); the cannon (§3ag); the pool table and the organ (§3ah); the lens holder and the drill's head (§3ai); the ray guns' setting and radium (§3aj); the panel's machines, the map read (§3ak); the belt, the spray gun, the oxium bin, the sprayer system (§3al); the elixir and wormsbane (§3am); dreamstuff read (§3an); the headgear, the heartstone, the mechanical man (§3ao). 2026-12-09: 13d DONE: every handler built or read; the leftovers are listed in md_use.md's status (13e/13f/13h/13j/13k and the timed sweep). For 13f: the time routine 0x12b27's heat, cold and air checks.
    - 13e. **Combat and powers.** MD's combat numbers, ranged weapons and ammunition, the creatures' table,
      the berries' effects, the dream powers, death and bodies, the hazards. 2026-12-09: the creatures' table
      (md_combat.md §4) and the whole blow built (§3: ammunition and charges, the hit, the flight, the spread,
      the freeze ray, sprayers, Cupid's bow, hurt, the wound, the unharmed, things that break, death, remains,
      blood, experience, MD's effective strength and dexterity); waiting: §3k's list (the M60, rockworms and
      the maw's tentacles, fleeing, a few unread calls), then the berries' powers, the dream powers, the hazards.
      2026-12-09: the far-reaching power and the powers wearing off (§5a, §5d); the hazards (§6: porcupods,
      steam leaks, power cables, dust devils, traps; slip 9); the M60 (§3l; slip 10, open question 3). Waiting: §5b/§5c (they need the view's grids),
      the dream powers (13j), §3k's list.
      2026-12-11: the leader's fall in the waking world (md_combat.md §3m): before the capsule's door is open the
      game ends (DOS quits to DOS); after, a week later you awaken at the space capsule (or the Olympus mine once
      Raxachk is beaten), the dead members raised from their bodies, everyone healed with three quarters of its
      experience (DOS's slip 21), and actor 18 talks; 4 `MD death` tests.
    - 13f. **Rest and food.** MD's rest rules, food and drink.  2026-12-09: DONE (md_rest.md): the folded tent and the rest (refusals, the poison question, the berries, the camp and its gather, sunrise/sunset or 1-9 hours, healing with the rest counter, the night in 20-minute steps, the obelisks' dream raising a level and one of three attributes, poison after the night, waking); the time routine's member checks (air and oxium hourly, warmth and cold, carried ice melting, radium poisoning outside a lead box, MD's poison). Food and drink are U)se rules (md_use.md, 13d). Open: the morning tune (13h); the per-minute block during a long wait.
    - 13g. **Panel and screens.** MDSCREEN, MDBACK, MDINV, MDFACES, FONTS, MDCURSOR as DOS draws them.  2026-12-09: DONE (md_screen.md): MD's frame and map window, the sky, the party list (5 rows, berries, HP colours), the status page with face and backdrop, the inventory (doll, readied places, pack, weights, combat mode box), the conversation's face, backdrop and name in the frame with the talk in the map window, the eight levers (pulled down while a command waits, clicks); pixel-compared with DOS's party list, status page, inventory, conversation and talk prompt. Open question 4 (paralysed HP colour). Not built: status-2 flags 0x01/0x80, the dream world's top box (13j). MDCURSOR: the pack ships its first shape (the arrow) as SE's does; DOS's per-command pointers (the magnifier for Look, seen in the DOS screens) are not read for either game.
    - 13h. **Front end and scenes.** TITLE, the intro, character creation with the Lowell interview
      (LOWELL.LZC), the MIDGAME1-D and SCENE scenes, FLASH, FLIGHT, FAIR, CABIN, MOONGATE, ENDGAME, CREDITS,
      MUSIC and the music drivers' data.  2026-12-09: IN PROGRESS (design/md_front_end.md): the menu, Create Character
      (the interview is Freud's, CREATE.LZC; LOWELL.LZC belongs to the introduction: its pages, animation, name
      entry, the answers' paths, the made character's numbers and save bytes, the "Run INSTALL" refusal) and Continue
      Game (GAME.EXE's "You must first create a character." screen, then the menu) built and pixel-compared with
      DOS. Run Introduction (the story's four scenes: pictures, lines, waits, fades, the route's dots, the turned
      letter) built and every still frame pixel-identical to DOS's; it plays whole on a stock Falcon and a 4 MB TT.
      About (the credits over Mars) built and pixel-identical to DOS. The introduction (the cannon's story: logos,
      the fair, six cards, Lowell, the fuse, the blast, the flight, the cabin, Mars) built: at start-up and from the
      menu (Backspace, 120 idle seconds); every still frame identical to DOS's (music off), and it plays whole on a
      4 MB Falcon and a 4 MB TT. Next: the Origin opening, the songs, SUPERTM's exact turn rule, the scenes in play
      (MIDGAME), the ending, the front end on the ST. Corrected: the 4 MB figures first written here (a 4 MB TT 29 KB
      short of the save template, a 4 MB Falcon 4 KB to spare) were the dev build's, with its test hooks; the
      player's build (make release) keeps 405 KB free at the template on a 4 MB Falcon and 322 KB on a 4 MB TT.
      2026-12-10: the Origin opening (SE's own code and pictures, Mars for the globe) and the front end's songs
      (MDD_MUS: the introduction's seven with DOS's waits for a song's end, Create Character's, the story's and
      About's; MD.TIM's MT-32 timbres sent at start-up) built; MUSIC.LZC (the game's songs) is in the pack for
      GAME.EXE's rules (md_front_end.md §9 item 2). Next: SUPERTM's turn rule, the scenes in play (MIDGAME), the
      game's songs, the ending, the front end on the ST.
      2026-12-11: the scenes in play and the game's songs built (rules/md_scenes.md, md_music.md): MIDGAME1-D and
      MDMAP in the pack (+1.0 MB on disk, read on demand), MD's player (the Avatar's second picture, `*E` pages
      skipped), the routines' world changes (the power's tower, the surface power's chambers, the lenses' ice, the
      canals, Chsheket, Tekapesh's deferred action 10; a place on another level changes the save's records), their
      callers (the levers, the valve, the hatch, the sprayer, the lenses' panel, the stoke, the cable spool, the map,
      the slippers' Grand Finale question), the talk events 1, 2, 4, 5 and 9; the place's song by the hour, combat
      begun and forced, the tide, combat over, the morning tune, sound on. Waiting for the dream (13j): routines 4,
      5, 9, B, C. Next: SUPERTM's turn rule, the ending, the front end on the ST.
      2026-12-11: the ending (md_front_end.md §5h): MARTIAN.EXE's six scenes from ENDGAME.LZC (now the pack's group 25)
      and MOONGATE, SCENETXT item 3's lines, the ending's song, then About and back to the desktop; run when the game
      is won (the slippers' Y, the talk's action 9). Recorded against DOS in DOSBox-X: the same scenes, words and
      order, the stills identical; on a stock 4 MB TT (player's build) every picture loads. `MD finale wins` test.
      Next: SUPERTM's turn rule, the front end on the ST.
      2026-12-11: the front end on the ST (md_front_end.md §7a): 16 colours a screen chosen on the host (the pack's
      group 7, 26 screens), the fades in 16 colours; the opening, menu, About, Create Character, the story, the
      introduction and the ending. For an 8 MHz 68000: the film's frame clock, the holds ready the next scene's moving
      pictures, About on the same clock, a folded c2p table (performance.md 2026-12-11). On a 4 MB plain ST (player's
      build) the ending plays whole in about DOS's time per scene, 1,087 KB free at the save template.
      2026-12-11: the song fades DONE (front end, play, the fall; SE's too, with its combat forced). Next:
      SUPERTM's turn rule.
    - 13i. **Saves.** MD's objlist layout and slots. 2026-12-09: the layout read (formats/objlist.md §4b: SE's, array for array); the engine now loads and saves MD's talk flags, combat modes, levels and globals (clock, date) at MD's places, not U6's (it had read the clock and talk flags from U6's offsets and written U6's fields into an MD table). The slots are still to do.
      2026-12-11: the slots are ours, as U6's and SE's: DOS MD keeps one save (`savegame\\`; S)ave says `Saving...`,
      Ctrl-R asks `Restore game?`), and the engine's slot page with 8 slots and two older copies each serves all three
      games (deviations.md row 27). `MD save round trip` covers MD's places; a save made in a dream loads back into it
      (`MD dream save`). The slot page itself was drawn at U6's spellbook places in SE and MD, over the frame and
      across the scroll's edge; it now sits in their top box with the prompt in their scroll (save_load.md §2b),
      checked on screen in both games with a save made from it. Item 13i done.
    - 13j. **Levels and travel.** The underground, caves and level changes, the dream world, and MD's
      vehicles (rail cars, barges, the airship), the eggs.
      2026-12-11: the level changes built (rules/md_levels.md: the mine entrances and exits, the stairs' upper
      row, the ice, the four alien chambers with the surface power; MD's gather and arrival with the dissolve and
      the chamber's flash; what stands beside the way goes along). Found for SE: the floor plates' draws dissolve
      (se_levels.md §3).
      2026-12-11: the eggs built (rules/md_eggs.md: SE's window, unload and toss; U6's periods and alignment
      digit; the gated eggs of quality 100+ hatch once actor 70's flag is set, DOS's slip 14; heaps, single
      things, creatures with the embryo's worktype and frame, the air bottles). Next: the dream world, the vehicles.
      2026-12-11: the creatures' turns built (rules/md_ai.md: MD's worktype switch; the foe finder with chaotic
      kin; the two-tile distance; the weapon choice with the sprayers and the careful setting; CLOSE, RANGE, WILD,
      FLEE with corner walks; the airsquid's turn, the hidden maw and its tentacles, the dust devil, the oxy leech,
      0x15, the talker 0x95; DOS's slips 16 and 17, and SE's slip 32 found in its twin).
      2026-12-11: the rest of the turns built (md_ai.md §11-§11d): the rockworm (its base, head and body pieces,
      the pull-back, a blow at the base or a piece striking the head, the two dying together), the settling thing
      (0x1a), the walking tree (0x17), the guard (0x98), Coker and Stoker's coal (0x99-0x9e, DOS's slip 18); the
      maw's death takes its tentacles. Still unread: 0x16 and 0x18 (the dream world).
      2026-12-11: the dream world built (rules/md_dream.md): the dream machines and levers, actor 0 as the dream
      self (the engine plays it in slot 1, the Avatar and the members wait aside; a save is written in DOS's
      layout), the grey dream panel, the special teleporters and the twelve areas, the turn, the belt, dying
      (the respawn, the nightmare, the Wild West's and Raxachk's ends), waking and the rescue, the bull and the
      cave worm (0x16, 0x18), the dream's talk events (converse.md 52-57, 101-111, 254), dreamstuff and the hoard
      (md_use.md rules 53, 54), the pod in a dream, the crystal on Raxachk, the minotaur's door; 11 `MD dream`
      tests. Found on the way: the engine never drew MD's Avatar on the map (no fixed Avatar shape); it now draws
      actor 1's own picture. Seven small parts listed in md_deviations.md. Next: the vehicles.
      2026-12-11: the vehicles built (rules/md_vehicles.md): the push check (the rail car on its track, the
      wheelbarrow and object 441 refusing diagonals, 441's facing), the leader walking into one pushes it ahead, a
      rail car landing in a canal sinks or crashes (DOS's slip 20: in DOS it never does), the barges moving by
      their levers in the time routine with their load and the party; DOS's slips 19 and 20; 11 `MD vehicle`
      tests. MD has no airship or balloon (no such object or text). Next: the Avatar's death in the waking world
      (built the same day, 13e).
      2026-12-11 (release work, the register's rows): the belt speeds up (md_dream.md §4a); MD's own sound effects
      (rules/md_sound_effects.md: its table, the play call, the looped ambient effect chosen from what is in view,
      the crash, splash, door hiss and organ tune, the shake). Found on the way and built: MD's sounds had gone to
      U6's speaker effects; the powered doors never opened as people came near (md_use.md §3c), so they stayed
      shut; the door lever played the wrong sound. DOS's slip 26 (the looped effect's record read from a dead
      stack).
    - 13k. **Register.** MD's own deviations list, worked to zero (rules/md_deviations.md). 2026-12-11: DONE: no
      "not yet as DOS" rows left; the last closed were the time routine's sweep, the metal woman's full party,
      the horse trader's belongings, dreamstuff's wild bit, the capsule fall's quit, the ending's Avatar picture
      and the dream's party list (shown equivalent: md_dream.md §1). Found on the way and built: S)ave's refusals
      after a needed or historical figure's death and in combat (md_save.md), and SE's aboard the raft and in
      combat (se_save.md). Slips 27-29 built as intended.

## Status
- 2026-11-06: list written. Item 1 done: SE and MD boot from full packs (Kurak hut with the
  Avatar on the bed, MD inside the capsule); SE's NPCs walk their schedules (NPCWALK hook); U6.PAK
  and U6FE.PAK byte-identical to the old builder; SEUSE self-test, make check and the logic tests
  pass. Found on the way: SE's party carries 23 items but none read as readied (item 4), and the
  border and command bar still use U6's tile numbers (item 8). Item 2 next.
- 2026-11-06: item 2 done (design/game_layer.md): gamedemo.c's U6 rules sit behind a per-game
  table of 25 entries (23 hooks, 2 flags) and 75 named objects; SE and MD reach only their own entries (talk,
  their use, the gold pool) and otherwise none. U6 checked unchanged: the bot run (castle, bridge,
  Britain, shop, cave) gives the same log and transcripts as before, every U6 self-test hook and
  mode gives the same console output, make check and the logic tests pass. SE and MD boot; SEUSE
  passes. Item 3 next.
- 2026-11-07: item 3 done (converse.md §6c): SE's talk driver read from GAME.EXE. Its scripts ship in the
  pack (CTSC) and run on the shared VM in SE's dialect: flags 0-15, EVENT (0xD1: guards, Myrmidex,
  the drum, Fabozz, Yunapotli's door, Intanya's quit), 0xDF, no karma; SE's own refusals; the face
  follows PORTRAIT; talk flags load and save at SE's objlist places. All 68 scripts run on the host
  (convvm TALK.LZC); `make check-se-talk` passes in the game. Found for U6 too: DOS caps STR/DEX/INT
  at 30 and EXP at 9999 in conversations (now so). Open: '*' page waits and long replies (both games
  show '*' and cut a reply at 8 lines; DOS waits for a key); SE's other objlist fields still sit at
  U6's places (item 10); the spawned men and drones use U6's creature table (item 6). Item 4 next.
- 2026-11-07: the page waits built for U6 and SE (converse.md §6d, read from both GAME.EXEs): the line
  count, the page wait (Space/Enter/Esc/click, the arrow), `*` waits, the cursor glyphs (arrow; ankh in
  U6, skull in SE); the message scroll pages the same way. MD's GAME.EXE pages differently (item 13).
- 2026-11-10: SE bot runs (bot_harness.md §5b): `make bot-smoke` checks U6 against a baseline and
  runs an SE smoke; `tools/bot/se.py OUT talk` sweeps SE's conversations. Fixed: who answers (the
  dead and asleep status bits, not HP; converse.md §6c) and SE/MD's look line ("You see "). Open:
  SE's doors (item 5): the party cannot leave the hut it wakes in; on a 4 MB Falcon SE leaves 19 KB
  free and restore fails ("Not enough memory to restore.").
- 2026-11-11: item 5 started (rules/se_use.md): SE's use dispatcher read from its GAME.EXE (the usable
  list of 84 objects, "Not possible.", "nothing!", what an actor on the tile yields) and its 81-case
  switch mapped object by object; the three doors built as DOS has them (234 turns along the wall and
  can be blocked, Jimmy's door wakes him and he joins and talks, Yunapotli's door, 275 swings; Aiela's
  scene waits for item 9). `make check-se-use`. The party now leaves the waking hut. SE's faces and
  scripts stream on 4 MB machines (memory_streaming.md, the library tail): 777 KB free on the stock
  Falcon, restore works, `make bot-smoke` is clean. Next in item 5: the empty-tile uses (trees, lava,
  yucca), food, the crate, then the other handlers in §3's order.
- 2026-11-11: item 5 continued: the bare-tile uses (a tree's branch, the yucca's flax, lava), the
  "On " prompt for a second thing (map or pack, verb X), the fire (pots, tortillas, charcoal,
  incinerating), food and the crate as DOS has them. SE's stackables now come from its GAME.EXE's list
  (LOOK's plurals missed 18, gold and corn meal among them). Gunpowder in the fire waits for the
  grenades' explosion.
- 2026-11-11: item 5 continued (rules/se_use.md §5b): grenades and the anti-Myrmidex device (lighting, the
  one 3-turn fuse, the 3x3 blast, chained grenades, webs cleared), gunpowder in the fire, and U)se of
  carried and readied things (SE had none). Left in the blast: boulders and trees (with item 6's
  object damage); the device going off when moved and thrown breakables are SE's M)ove rules.
- 2026-11-11: item 5 continued (rules/se_use.md §5c): the boulder in a blast (the push, the roll down
  slopes, crushing, and damming the waterfall at (292,66) to open the cave behind it). The boulders
  hatch from SE's eggs (object 230, e.g. at (295,64)); **SE's eggs are not built and no item lists
  them** — they belong with item 11 (levels) or a new item before the register.
- 2026-11-11: item 5 continued (rules/se_use.md §5d): the giant gem set on the gem stand at (170,483):
  the first time the clock runs on to noon and a trap door opens at (192,460). Its song waits for item 9,
  the border's blue eyes for item 8, the trap door's way down for item 11; moving the gem onto the
  stand waits for SE's M)ove rules. The magnesium ribbon and the camera (§5e): the flash, and waking the giant stone head.
  Knives and scissors (§5f): cloth strips, butchering, skinning the tiger, plucking.
  The hammers (§5g): blue stone, charcoal. The vine (§5h): a rope over a hole. The bell (§5i) waits
  for item 6. Jimmy's notebook (§5j). The flintlock loads (§5k; readied ones with item 6). The turtle bait goes with the raft and the turtles. The rope and the hole in the ceiling go to item 11 (they are SE's level change).
- 2026-11-11: item 5 continued (rules/se_move.md): SE's M)ove read from its GAME.EXE and built: pushing (its
  words, the strength test, things lost in deep water, lava or down a slope, into a container on the map),
  giving (16 things or the weight), its nine containers (what each takes, the jar's picture), and the
  mortar's grinding (se_use.md §5l); and SE's D)rop (§6: things lost, breakables, the squished pot, into a
  container, the device going off). The stalks, the bones and the jug of plachta (se_use.md §5m); the totems go to item 6
  (§5n). The folded skin, the fire extinguisher and the liquor (§5o). The digging stick and the cloth strips (§5p). The metal bucket and fire (§5q; the burning
  of people waits for item 6's hazard). The machine, the loom and the wire screen (§5r); the jungle drum's
  scene goes to item 11. The crate as DOS opens it (it was wrong), the brazier, the burnt logs, the metal head and the
  tarred strips (§5s). The clay, the gunpowder and the torches (§5t). The fishing pole and the crystal garden (§5u). The tar pit, the headless statue and the crystals (§5v, §5s). Every
  case of §3 is now built but the raft, the turtles and 307 (one vehicle slice, next) and those
  waiting on items 6 (the totems, the bell, fire's harm, the readied flintlock) and 11 (the rope, the
  hole in the ceiling, the drum).
- 2026-11-12: SE's register started (rules/se_deviations.md, item 12). The user takes the developers'
  intent over DOS's slips: eleven fixed (the gem on the hour, the charcoal message, the mortar, the fishing
  pole, the thrown lit grenade, the folded skin, the bucket's water, tar on webs and eggs, the gem stand,
  thrown containers spilling, the fire waves). ScummVM's SE U)se, looked at first, is mostly unwritten.
- 2026-11-12: item 5: the vehicles (rules/se_use.md §5w), read from SE's GAME.EXE and built: the raft
  (four paddlers, a 2x2 vessel on water, N/E/S/W, landing by the shore), the turtles and their riders
  (307, swimmers on deep water, a turtle left behind on landing), the turtle bait. Every case of SE's
  U)se switch is now built but those waiting on items 6 and 11. Three engine choices went to
  se_deviations.md for the user.
- 2026-11-12: item 4's weapons and readying, and item 6 begun (rules/se_combat.md): SE's ready classes and
  the modern weapons, weapon damage and range, armour, the hit (on the threshold, U6 needs over it) and
  damage rolls, poison from a blow, and SE's 47-creature table, read from its GAME.EXE. The engine's
  combat, equip and monster tables answer for SE when it is loaded (rules_select). Left in item 4: SE's
  look and search texts. Next in item 6: the special blows, ammunition and shooting, death and experience.
- 2026-11-12: item 6's blows (rules/se_combat.md §3): ammunition and its words, the flintlock's load (kept
  while readied, loaded by a fighter in combat), shooting and the flight's tiles, thrown weapons landing with
  a spare readied, grenades and devices thrown into their blasts, what can be struck (webs, trees), the
  spear of shamap, the blowgun's poison, a torch on a web, the charged black staff, the queen's wound and
  the unharmed actors. DOS slip 13 (a failed hit roll strikes anyway) built as the intent. Next in item 6:
  death, experience and remains, and the breaking of things (bamboo, trees, the control panel).
- 2026-11-12: item 6's deaths and broken things (rules/se_combat.md §3c-3f): `killed!` / `falls!` for any death,
  SE's experience from its creature table (blows only, to 9999), the remains by kind (bodies 249, dead creatures
  280, the roast pteranodon, the big creatures' second piece and blood), actor 23's and 180's story flags, a
  rider off its turtle, the tyrannosaurus sleeping through blows, the Avatar's fall (Intanya's hut, a week on,
  three quarters of the experience), things with a count breaking (bamboo to a pole, trees felled onto
  whoever stands there, by a blow or a grenade's 30). Next in item 6: the
  control panel's and the dark moonstone's scenes, the orchids with SE's creatures and eggs.
- 2026-11-12: item 6's control panel and dark moonstone (rules/se_combat.md §3g). The panel's burst darkens the
  large crystals. Its scene, once: Yunapotli left a statue, five of the Kotl's people dead, Johann back in the
  party, two nobles made, a day gone, the robots dead, the floor plates stopped. The moonstone ends the game:
  play stops, and item 9 adds the ending. Waiting on other items: the robot eggs (SE eggs), the songs and eyes
  (items 8 and 9). Next in item 6: the orchids, with SE's creatures and eggs.
- 2026-11-12: item 6, SE's eggs (rules/se_eggs.md): SE's map eggs load from its save template (the self-test now stages
  SAVE.SE as the SE bot does) and hatch by DOS's rules: the chance, the counts per kind (bamboo 10-20, drones by talk flag
  1 and level 1, the people, sergeants and orchids 1 to n), objects scattered, every later piece tossed, assault or
  wander by alignment, `You hear something to the <direction>!`, hatchlings in slots 192-254 with stats from SE's
  table and the two men's kits; re-armed beyond 20 tiles, temporaries purged there, a bulb left behind becoming an
  orchid's egg. The orchid: a root with four heads (worktype 13); its wounds by 0x1a3f0 (root halves to the heads, a
  stalk to its head, a dead head takes its stalks, the last one the root, leaving a bulb). Slips 14 and 15 built as
  the intent. Next in item 6: the creatures' doings (worktype 13, the heads reaching out with stalks, SE's AI), then
  invocations, totems, bell, hazards.
- 2026-11-12: item 6, the orchid heads' turn (rules/se_eggs.md §6): SE's worktype switch 0x17211 has U6's case list, so
  the engine's scheduler stays and only worktype 13 is SE's own (game-layer hook wt_act): the root sways, a foe of the
  root beside the head is struck, one within 4 draws the head out (a stalk left on each tile it leaves, 5 by 4 tiles
  from the root at most), else 1 in 4 a random reach. SE's foe finder 0x1c491 built for it. Next in item 6: the other
  worktypes read against U6's (their SE differences), then invocations, totems, bell, hazards.
- 2026-11-12: item 6, SE's turns (rules/se_ai.md): every worktype routine read against U6's. Built through the gl_se
  wt_act hook: CLOSE (8/0x9b) with SE's foe finder and the grenade/device area target, RANGE (4: steps back from a foe
  within 2, `<name> has no ranged weapons!`, keeps within 5 x 4 of the leader), WILD (6, charmed actors), FLEE (one
  routine for 7/9/0x13/0x9a: never fights back, heals unless in the party), 0xa to the leader, 0xb, 0xe, the dance
  (0xf/0x10/0x8b-0x8e: the dancer's look 329), and 3/5/0x12/0x97/0x98 pay 5. Combat modes CMND/RANGE/FLEE/CLOSE
  (WILD for the charmed) on the inventory button. Slip 16 (orchid reach) switched by the user; slips 17-19 built as the
  intent; g_dos_slips is the one setting a future "as DOS" option would flip. Next in item 6: invocations, totems, bell,
  hazards.
- 2026-11-12: item 6, Triolo's invocations (rules/se_invoke.md): the totems (only Triolo, or anyone while he leads),
  `offering-- ` with chocolatl, pinde or yopo, and the nine effects: the view from above, light, sensing danger;
  healing, charming foes, protecting the party; cursing foes, Motazz's beast (surface, in combat), the party's
  frenzy. Charm, curse, protection and frenzy change the hit rolls and armour and wear off as time passes (SE's
  own rolls, gl_se status_tick). Slips 20-21 built as the intent. Next in item 6: the bell, hazards (fire), the
  big creatures' reach.
- 2026-11-12: item 6, the bell and harmful tiles. The bell's `On ` takes an actor: a sleeping tyrannosaurus wears it
  once (talk flag 0xff; actor 181 sets talk flag 20 bit 0x80). SE's hazard routine (se_combat.md §3h): lava, webs,
  fires, the myrmidex's dust, the orchid's stalks, with the things on a tile before the ground (gl_se hazard,
  hazard_obj_first); creature flags 0x08 fire-proof and 0x10 fire doubled. Next in item 6: fallen creatures as bodies in
  their actor slots (status 0x10), the big creatures' reach and pieces, a readied flintlock's frame.
- 2026-11-13: item 6, the big creatures (rules/se_big.md): the dinosaurs' pieces (quality = the creature) move with
  each step and turn with it, a quarter turn needing room and swinging the pieces round; frames by facing and walk
  phase (three phases for the allosaurus and tyrannosaurus); the enter test looks at the new leading edge and refuses
  diagonals for every creature not of normal size; hatched ones get their pieces; the reach is the box round the head
  (gl_se big_step, actor_tile; se_dist). The two-cell creatures (jaguars, bears ...) take SE's frames and turns too.
  Slip 23 (the pteranodon's open box) built as the intent. Open: the pteranodon's and gorilla's own turns.
- 2026-11-13: item 6 finished. The pteranodon's own turn (three phases; slip 24: DOS tests the cells it already
  covers), the gorilla's and the raft's 2x2 frames (the raft now turns and paddles; slip 25), the pteranodon's and
  plesiosaur's room rules (walls only; water). Lying as remains (rules/se_combat.md §3i): a sleeper is drawn as its
  remains (gl_se sleep_body), a sleeping big creature's pieces give way to its second remains and come back as it
  wakes (slip 26), a thing 246 under a sleeper shows it, sleepers wake 1 in 21; the bell takes the tyrannosaurus by
  its second tile (slip 22 built). A readied flintlock loads by U)se and shows its load on the figure. Engine choice
  for the user: the dead leave a map object, not a body in their actor slot (matters to item 10's saves).
- 2026-11-13: item 4 finished (rules/se_look.md). SE's L)ook read from its GAME.EXE and built (gl_se look/look_pack):
  `You see ` and the thing only (no weights, damage or books), the count list of 47 kinds, the bucket's tar or water,
  the sundial by day, the statue's note, a big creature's piece naming the creature, sleepers by their saved object
  (slip 27), the bare map with no search line; the search only for containers and bodies beside the leader (not a
  shut crate or the empty jar). SE's G)et built (gl_se get): `nothing!`, `Out of range!`, `Not possible.`, the body
  searched as it is taken (`Searching the body, you find ...`), the lit torch into a hand (slip 28), the egg and skin
  into their carried forms, a handful of diamonds, the bulb taking its egg. Engine choices for the user: the pooled
  gold, and the dead looked at as their remains object.
- 2026-11-13: slips 22-28 taken as the intent by the user (each keeps its DOS branch behind g_dos_slips).
- 2026-11-13: item 7 finished (rules/se_rest.md). SE's R)est read from its GAME.EXE and built (gl_se rest/rest_tick/
  rest_key): its own refusals (combat, foes within 39, noise within 5, solo, the raft, a turtle rider), `Rest until
  sunrise?`/`sunset?` or N hours, U6's ring with no fire and no guard, the meal only past 4 hours (each fed member
  5 HP while the rest counter is 0; the counter then 12), everyone lying as their remains under a blanket, hours x 3
  steps of 20 minutes with nothing coming in the night, and the level test per member with SE's dream (bear,
  jaguar, monkey: strength, dexterity, intelligence; else the highest). The dream's window and portrait and the
  border's pictures wait for item 8.
- 2026-11-22: item 8: SE's clicks driven in a test (MOUSE.REQ), the status page as DOS (rules/se_screen.md §4: the face
  routine's picture, STR..Exper, the list's HP colours). Item 10 begun (formats/objlist.md §4a): SE's objlist read from
  its GAME.EXE; the combat modes (0x13f1), levels, no magic points, the globals an array later (clock, date, rest
  counter, drinks) now load and save at SE's places, U6's own globals are left alone, and DOS's after-load step (0xdedd:
  SE's max HP, and a new game's full HP and modes) runs. Open in item 8: the planar map on the ST (speed). Open in item
  10: a save/load round trip in a test, the 8 slots, the leader's place (0x1cfb). (Triolo's pack weight fixed the same day: SE's weight rules, se_screen.md §4.)
- 2026-11-22: item 10 done. A save/load round trip through SE's places in `make check-se-use` (combat mode, level,
  rest counter, drinks, talk flags 8-15, the clock; the max HP after the load). The slots are ours, as U6's (DOS SE keeps
  one save, `savegame\\`; the 8 slots are listed in deviations.md). The leader's place (0x1cfb) is not written: as in U6, a
  load ends solo play.
- 2026-11-22: item 9 largely built: the scenes in play (rules/se_scenes.md), the front end from the pack (menu, character
  creation, the story, About, the ending; design/se_front_end.md), SE's music on MIDI out and the PSG with the song
  queue and situations (formats/se_music.md). Left in item 9: the intro film (Origin FX opening 0x636:0xc6d with song 19's
  cues, then 0x41de: Lord British presents, Worlds of Ultima, the title, the credits pan), the AdLib render for DMA
  sound, the ST's 16-colour palettes for the front end. Item 11 next (it matters more to play), then 12, then these.
- 2026-11-22: item 11 built (rules/se_levels.md): the caves 163 and 227, the stairs 259 and the trap door 160 walked into,
  the rope and the hole in the ceiling used, the destinations from DOS's coordinate list by quality, the rope showing in
  the hole above, the sealing of the stairs after the panel's scene, the drum's scene and its move. Left: DOS's walk/fade
  around the move (built 2026-11-27: the gather and the arrival), the black staff's picture (built 2026-11-27), a check
  against DOS on screen; the floor plates (68) found and built 2026-11-27.
- 2026-11-22: item 12 done. The user chose DOS's behaviour for every engine choice and kept the eight save slots
  (rules/se_deviations.md): the boulder rolls with no limit, the turtle moves the view, the raft is saved as actor 0
  and steps at a walk's price, SE's actors 0-15 pay 2 less out of combat, eggs use DOS's window, hatchlings DOS's
  free list, the dead lie in their slots as their remains, gold is carried; slip 29 (the boulder's flags) taken as
  the intent. What is left in the register: the user's slips (built as the intent, each restorable) and the slots.
  2026-11-27: the black staff's picture (rules/se_levels.md §2b): lit (tile 268) down a rope or by the drum, dark (267) up a hole; the old note had the copy backwards.
  2026-11-27: the floor plates (68, 0x983b; rules/se_levels.md §1b) built, and mode 1's extra draws; mode 2's arrival no longer draws the stacked party first.
  2026-11-27: slip 31 (the user's choice): song 0 at a menu reached by skipping the intro (DOS leaves it silent).
  Found on the way: U6's save doesn't write the party list (0xfe0) (fixed 2026-11-27); SE's follower charge per step (0x14fb7) read 2026-11-27: two passes of 5 each, as the engine already charged.
- 2026-11-23: item 9: the intro built (design/se_front_end.md "The intro", design/se_origin_fx.md): the Origin FX opening
  (the orchestra tuning, the conductor's taps, the zoom, the logo rising past the globe, the fireworks, on song 19's cues)
  and the film (Lord British presents, Worlds of Ultima, the title rising with its shine, the dissolve, the three-layer pan
  with the credits on song 18), DOS's fades and dissolve, the menu dissolving in after it with song 18 going on (the menu
  starts no song in DOS). Slip 30: a step every 73 ms (DOS's pace is the machine's). Left in item 9: the opening's sound
  effects, the AdLib render for DMA sound, the ST's 16-colour palettes for the front end.
- 2026-11-23: item 9: the front end on the ST (design/se_front_end.md "The ST"): a 16 per screen from the player's art
  (CSFE group 7), the fades and dissolves in 16 colours, flip-buffered intro; menu, About, story, creation and the ending
  checked on a 4 MB plain ST. The sequencer's last cue now stays after a song ends (the ST reached the fireworks after
  song 19 ended and waited forever). Left in item 9: the opening's sound effects, the AdLib render for DMA sound.
- 2026-11-23: item 9: SE's songs on DMA sound (the AdLib sound): the driver read in full (formats/se_adlib.md), `make se-pcm`
  (tools/se2pcm.c) renders all 20, and the game plays them with the sequencer running silently beside the DMA for cues, ends
  and the queue. Recorded in Hatari (TT) through the intro: sound throughout (waveform checked, not yet listened to). Left in item 9: the opening's sound effects (and SE's sound effects
  generally on DMA).
- 2026-11-23: item 9: SE's sound effects (rules/se_sound_effects.md): read in full from GAME.EXE (one play call, 34 effects
  as notes borrowed from the music's channels 2-9, the PC speaker's recipes in SAVAGE.TIM item 2) and built: engine/sesfx.c,
  the MT-32 upload, the speaker on the YM2149's voice C (also beside DMA and General MIDI music, our choices in
  se_deviations.md), the opening's fireworks on the MT-32, every GAME.EXE call site but the tremor (its routine is not
  built). Checked in Hatari: the MIDI stream (TT) and the PSG writes (TT, Falcon); not yet heard by ear. Item 9 is done
  but for the tremor's sound and the AdLib effects beside DMA music (a mixing question).
- 2026-11-24: item 9: the tremor built (rules/se_sound_effects.md §5a, GAME.EXE 0x4264 / 0x28cf7): on level 3 once the
  control panel is broken, 1 chance in d/4+2 near the trap door (157,137), 4 frames of the view shaken a pixel with
  effect 1 sounding in each; tremors can follow on. Rolled once per turn spent (DOS: each view refresh). Checked in
  Hatari (TREMOR.REQ). Item 9 is done but for the AdLib effects beside DMA music.
- 2026-11-24: item 9 DONE: the AdLib's effects with DMA music (rules/se_sound_effects.md §7a): host-rendered into
  SEFX.PCM by se2pcm, mixed into the DMA ring by the 240 Hz interrupt at each song's balance. Checked in Hatari
  (Falcon) by matching the recorded sound against the renderings. Not yet heard by ear.
- 2026-11-25: item 8 DONE: the planar map for SE on the ST (design/native-planar-st.md §9): SE's 1:1 layout presented
  as a group-aligned copy, the top strip from g_back when it changes, the planar path off under SE's talk, dream and
  scenes, the tremor shown moved from the planar composite. Plain 8 MHz ST, a walk in Kurak: a step 1276 -> 666 ms
  (compose 421 -> 251, present 354 -> 48, NPC turns 489 -> 356 through two exact fixes to the turn picker, which U6
  shares); the map pixel-identical to the chunky path's.
- 2026-12-07: MD broken down into 13a-13k (the user: SE's gaps and MD built before more bot runs). 13a done: the
  17 VROOMM overlays (66,603 bytes of code, 153 entries, every entry on a function prologue) extracted with a map
  from each stub entry to its code, in the RE workspace (tools/md_overlays.py). MD's talk scripts already run in
  the SE dialect; 13b next.
- 2026-12-07: 13b: MD's talk interpreter is SE's (statements and value ops compared handler by handler); the
  differences are its EVENT table (31 numbers, 28 used; being read), CANCARRY's effective strength, and JOIN
  (no SE exceptions). JOIN's answer (0 / 2 full) is now built for SE and MD (`vm_join`); `make check-md-scripts`.
  13c started: md_combat.md §1 readying (MD's eight places, the red cape, the tongs) and §2 weapons, range,
  armour, in equip.c/combat.c under RULES_MD. The RE workspace's u6fnmatch.py pairs MD's functions with SE's.
