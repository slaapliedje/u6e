# The bot plays Martian Dreams to the end

> Provenance
> - Derived from: the plot order in public walkthroughs (plot facts only, URLs in §5), checked against our own
>   data: `build/convkw refdata/dos/martian/MARTIAN` (keywords; one actor's `raw` text to stdout only, to see
>   which line answers which keyword), `build/convvm .../TALK.LZC <actor> kw...` with `CVM_FLAGS`/`CVM_INV`
>   seeded (to find which flags and things a script tests: the gate in §0 was found this way), and
>   docs/rules/md_*.md, docs/formats/converse.md §6e.
> - Coordinates: `build/objfind refdata/dos/martian/MARTIAN <obj_n>` (columns: obj_n frame quality quantity x y
>   level holder status) on the new game's object lists; actors from the new game's objlist (`build/md.objlist`,
>   formats/objlist.md §2-§3: position at 0x100 + 3n, look at 0x400 + 2n); the level ways from md_levels.md §2.
>   The guides give places as latitude/longitude; the sextant's rule (md_use.md §3ad) turns them into tiles:
>   x = 512 + (180 - long) x 1024/360 for W (512 - ... for E), y = 512 + lat x 1024/240 for S (512 - ... for N).
>   Checked on five places: the three tower lens holders (670,277), (281,273), (958,258), the barges, and the ruby
>   slippers (139,756) all lie within 3 tiles of the guides' figures.
> - Confidence: the gate (§0) and the flags named "proof" are read from the scripts and rule specs; the route's
>   order is the guides'; places marked "(to find)" are not yet looked up.
> - Last updated: 2026-12-13: the bot plays start to power, chapter by chapter from checkpoints (power in tough
>   mode: no harm to the party). SE's route: se_walkthrough.md.

Step 2 of the SE/MD plan (se_md_checklist.md), for MD: the bot plays MD's main quest with real keys, in chapters
that end in a save (bot_walkthrough.md §2), as it does SE's. Where it fails, the game is fixed first.

## 0. The gate the whole route aims at
The game is won in Carnegie's talk (58, in the Olympus mine at (158,193) on level 4): his greeting runs EVENT 9
(converse.md §6e: deferred, the ending, md_front_end.md §5h) when **actor 70's talk flag 0x08** is set and the
party carries **three phlogistonite canisters (239)** (seeded in convvm: with 0x08 and two canisters he says
he needs all three; with three his flags become 0x30 and event 9 runs).

Actor 70 is a flag holder (MD keeps world state in talk flags, md_power.md §1). Its 0x08 is set when the M60
(313) hits Raxachk (102) in the Argyre dream (md_combat.md §3l): the scene MIDGAME9 (md_scenes.md §3 routine 9)
makes the three canisters, kept, at the Avatar's body's place on the surface (x-2, y-2..y), gathers the freed
people beside Carnegie on level 4, and the party wakes (md_dream.md §8). After that the leader's fall wakes at
the Olympus mine (md_combat.md §3m) and the dream machines stop (md_use.md §3ak case 4).

The ruby slippers (12) are a second way out: readied and used three times, Y plays the Grand Finale
(md_use.md §3p). They lie in a hole (257) at (139,756) on the surface. The bot uses them only as the last
chapter's check of the ending, not as the route.

Progress can be read as talk flags (the F2 dump):

| Flag | Set by | Source |
|---|---|---|
| 16: 0x10, then 0x20 | Tesla's talk; the pry bar on the hatch | md_use.md §3ac |
| 115: 0x04 / 0x10 | underground power for good / surface power | md_power.md §1, md_use.md §3u kind 20 |
| 82, 84, 85, 86: 0x80 | the first dream's four rescued (Wells, Tiffany, Lenin, Carver) | md_dream.md §8 |
| 96: 0x10 | those four all rescued (Marcus) | md_dream.md §8 |
| 97: 0x08 | the pod opened (an unconscious Martian) | md_use.md §3ab rule 20 |
| 80-87: 0x80; 32: 0x10 | all eight dreamers rescued (Tekapesh) | md_dream.md §8 |
| 118: 0x20 / 0x40 | the ruby lenses aligned / the canals working | md_power.md §1 |
| 58: 0x04 | a rail car of 7 iron ore loads at Carnegie's (event 8) | converse.md §6e |
| 70: 0x01 | the second (Argyre) dream allowed | md_use.md §3ak case 4 (who sets it: to find, §3) |
| 70: 0x08 | Raxachk shot | md_combat.md §3l |

## 1. The route
Places are (x,y) on the surface unless a level is given (`L4` = level 4). The party starts in the capsule at
(417,628) with Spector (2) and Nellie Bly (3).

| Chapter | What | Our data |
|---|---|---|
| start | In the capsule: Garrett (19) `need`, `y` gives his pry bar (102). The hold: the nailed crates (frame 2) pried open (rule 17); take the sextant (96) and spyglass (94), the backpack (tent 106, lantern 117, tinder box, lamp oil, hatchet, machete), the carpet bag (sledge hammer 52, pliers 53, wrench 135, tongs 136), warm clothes from the trunks (wool overcoat, muffler, work gloves), a gun and its rounds. Tesla (16) `door`/`hatc` (his flag 0x10), then the Avatar U)ses the pry bar On the hatch (427) | Garrett (409,626), Tesla (415,628), Freud 17 (417,626), Blood 18 (409,628); the hold x 401-407, y 626-628: crates (401,626), (402,626), (402,628), (406,628) nailed, (404,626) spyglass+sextant, weapons (401,626), rounds (402,626), trunks (401,628), (406,626), backpack (403,626), carpet bag (403,628); hatch (413,629) → broken hatch 428 at (414,630); md_use.md §3ac |
| site1893 | The first expedition's capsule (sextant: about 29S 152W): the weed killer (128), the weed sprayer (129, in a crate), an elephant gun (46); Lt. Dibbs (4) `join` | killer (580,634), sprayer in the crate at (589,641), gun (604,634); hatches (584-601,635), broken hatch (598,640); Dibbs (597,645) |
| tradingpost | Arsia Mons: Calamity Jane (27) and Buffalo Bill (28): `coot` (Cooter is missing), `noct`; the steamer trunk: the arctic parka (23), rubber gloves (38). Buying (oxium, clothes, ammunition) with dollars (24) is optional | Jane (658,564), Bill (662,565); trunk (658,566) holds parka 23, gloves 38, wrench 135 |
| cooter | Coprates Chasma mine: kill the ammonoids (363); Cooter (24) `rewa`, `map`, `stas`/`cach`: his stash is buried; dig it up with the shovel (66) for the map (150) of the power plant; Cooter's notes (151). Event 5: Cooter goes home | entrances (794,562) → (36,241) L1 and (844,602) → (92,241) L1 (md_levels.md §2 q 13-16); Cooter (93,202) L1; notes q4 (39,218) L1, q5 in a crate at (46,218) L1; the map 150 q0 in a hole at (800,587) |
| voucher | Olympus' gate: Nathaniel (54) lets in only those `known` to the town; `proo`: he gives the note (151, quality 0) for the three explorers at Syrtis to sign. NEW into the pack: he sets his flag 3 (`He gives you the note.`); no free slot: flag 4 and no note (converse.md §6e) | Nathaniel (708,500) by day; off his post at night |
| syrtis | Syrtis Major (about 11N 72E), by day: Yellin (26) `cave`; the party waits off the way (207,472) while the Avatar alone takes the oil off the crate (284) at (194,470), U)ses it (`Searching here, you find a drill.`), M)oves the drill (440) north and onto the cart (439) at (194,468) and turns the wrench (135, out of the carpet bag) On it: the drill's head (441, `The drill's power is connected.`). M)ove it out of the shack's door (198,469), then east to x 203 and north up the track, round Yellin (by day he stands at (201,469), on the straight way); in party mode the step onto the entrance (203,465) takes it down to (195,111) L1 facing north (md_vehicles.md §1c, md_levels.md §4). Push it north to the hall (y 98), west to x 188 and north up the cave-in tunnel: each cave in (213) is 2x2 and reaches the tiles west and north of it, so a refused step means U)se the head (rule 39, md_use.md §3ai) until the way is clear; ten cave ins at (187-189, 82-86), the middle column takes six drillings. Sherman (5) `sign` (he joins: `He gathers his gear…`) and Duprey (25) `sign`; up the mine's way out (195,113) L1; Yellin `sign` | Yellin (206,470); drill (194,470) in crate 284, cart (194,468); entrance (203,465) → (195,112) L1; Sherman (187,77) L1, Duprey (189,78) L1; md_use.md §3w, §3ai, md_vehicles.md §1 |
| olympus | Olympus Mons, by day: Nathaniel (54) `Well, have you brought the signed note…?` Y: the three signatures (flags 0x08 of 5, 26, 25) open the gate (event 6: (707,499) to (706,499), frame 3); talk round: Segal (51), Edison (57), Curie (55: the lead box 139 and tongs for radium), Legrande (59: his brother Jean is lost in the mines), Trippet (53: he sews belts), Hearst (52), Roosevelt (56), Peary (61), Bernhardt (62) | Nathaniel (708,501), gate (707,499); Segal (696,444), Edison (707,460), Curie (707,492), lead box (710,494), tongs (710,492), Legrande (712,477), Trippet (716,453), Hearst (659,468), Roosevelt (734,461), Peary (730,457), Bernhardt (699,469); stairs to L4 (691,460) and (670,462) |
| power | The power plant (about 9N 19W; the map from Cooter shows it): the broken conveyor belt (143) to Trippet, `belt`/`fix`, back as the repaired belt (144) on the bare rollers (rule 46); coal: U)se's targets are within a tile (md_use.md §2a), so a pile of coal (444) is shovelled up beside a furnace a hop at a time (rule 12) and then into it (233; rule 16): the power runs on the coal only and stops 1 turn in 7 (md_power.md §2f), so the furnace is lit again until Coker's (112) coal has come down the repaired belt to Stoker (113), whose stoke puts the underground power on for good (md_ai.md §11d); the cable: the spool (199) carried up the east stairs, the Avatar in rubber gloves U)ses the pliers (53, from the carpet bag) On the spool To a tower top (201; rule 8): the surface power (the alien chambers 197 work, scene 3). The power levers of kind 20 no. 1 and 2 stand only in the developers' room (83-84,171) on the surface; lever 1 at (46,62) L1 Played by the bot (2026-12-13): the Avatar shovels alone (solo), the party parked at the corridor's east end (66,90), out of the 2-tile gap the pile passes; with the power on for good the vault's doors (76,100) and (76,96) open as someone comes up (md_use.md §3c); bushrats hold the tunnel to the east stairs (a blade once the rifle's rounds run out); the stairs house at the towers is left by a diagonal step, (988,477) to (987,476); the pliers go To a tower top or a live cable (215, the stoke turned the box's 214) beside the corridor. | stairs (952,452) → (10,96) L5 and (989,477) → (92,176) L5; belt (38,99) L5, cable spool (78,97) L5, furnaces (58-64,88) L5, wheelbarrow (66,106) L5, Coker (36,98) L5, Stoker (61,98) L5; the towers' box x 982-995, y 471-480 on the surface; md_power.md, md_use.md §3u, §3z, §3al |
| hellasmachine | The Hellas dream machine: radium from the rockworm lair in the Olympus mine (L4) with the tongs into the lead box (rules 40, 47, 61); Jean (60) in the mine (event 2: he dies; Legrande's door, event 7, then opens to the broken machine and the headgear 296); the control panel (458) from the canal service tunnels, rewired by Edison (event 1); at the machine: the radium into the power unit (290), the panel On the cabinet (457) with the wrench (rule 6), the headgear; the Avatar sits in the machine (289), Spector, solo, U)ses the panel: the first dream. Played by the bot (2026-12-13): the colony's stairs (691,460) lead down to the canal service tunnel (L4), where the panel lies at (146,66); the tunnel's west stairs (116,65) come up on Olympus Mons' island at (669,462), in an alcove whose only way out is north across the stairs' own trigger row, so the party goes solo, the Avatar steps up twice, and party mode resumes (a solo step changes no level, md_levels.md §1); the mine (635,497) → (179,225) L4. Hand the tongs to the Avatar above ground (a bag can't be opened in the dark mine). Jean dies on his talk and leaves the Masonic symbol (92): Legrande `jean`, `y` takes it as proof, then `drea` opens his door (event 7). Drawbridge 5's lever (191,641) bridges the canal into Hellas (rule 10, the surface power on). Mine fights: the bot plays this chapter tough (MD_TOUGH) | radium blocks (125-127,227-234) L4, chips (124-171,226-253) L4; Jean (132,229) L4; headgear (708,474), broken machine (707,475), door (711,476); Hellas machine (171,611), cabinet q4 (173,609); Marcus (96) (212,614); md_use.md §3x, §3aj, §3ak, §3ao |
| hellasdreams | In the dream (actor 0 at (100,59) L2, alone, things deleted): Lenin (85): 25 piles of 10 rubles (event 56); Carver (86): the garden, wormsbane, cave worms (event 55): the seedling's own tile (25,111) is sand, so one wormsbane planted and watered there bars every tile beside it and the worms circle two off; water it again the turn it fades (pass the minute before, so the dream self acts first: combat.md §8b), and beat the worms bare-handed from inside the ring, killing those that run but stay near (a fled worm within 7 heals and hunts again); the pod ripe (about 25 minutes) and the worms gone, pick the bloom and let it die (it lies over the pod, weighs nothing, and the knife would find it), then the pod knife on the pod: his talk, his rescue and you wake. Bot 2026-12-14, 181 blows, game minutes 605-816; Tiffany (84): the china shop, the rug, the minotaur shut in by its lever; Wells (82): the maze (114,32) from the hub's teleporter (103,57); its tiles 465 turn the keys (md_dream.md §4c, verbs and crosshair too); U)se each dreamstuff for the gear it holds (the weed sprayer (115,33), a revolver (117,41), 24 pistol rounds (118,42)), take the green paint (126,33) and a hatchet, eat the berry (117,33) for the far reach (1 + the dream self's level 1 = 2: md_use.md §1) and U)se the dreamstuff and barrel (89,31: 16 elephant gun rounds) across the walled pocket (88-91, 30-34); the paint into the sprayer (20 charges); talk to Wells (`invi`): six invisible creatures 145 around (event 53); spray each (it becomes a proto martian 364), then the revolver and the hatchet; talk again: his rescue and you wake (event 54). Bot 2026-12-14. Open: the carpet bag with the elephant gun (88,32) lies 3 from the nearest walkable tile, past the reach; UHS has the player hold the gun, so DOS may reach it some way not yet read; the Martian city (the hub's teleporter (106,61) to (53,172); walled in, no way out but waking): Prektesh (97) `plag`, `aid`, `forg`; Plashef (100) `grow`; Xaktsesh (101); Pukchep (98); Chsheket (99) `elys`, `argy`; then T)alk to yourself to wake (converse.md "Talking in MD" 3). Bot 2026-12-14. Each rescue wakes the party | Lenin's room x 73-87, y 74-81 L2; Carver (26,110) L2, the garden (25,111); the china shop x 33-61, y 51-67, Tiffany (56,61) L2; Wells' maze x 88-127, y 8-46, Wells (95,16) L2; Prektesh (43,186), Pukchep (52,171), Chsheket (43,163), Plashef (34,180), Xaktsesh (52,202) L2; md_dream.md §6, §8, §11 |
| pod | Grow a Martian: the seed cache's door (220,620) is rusted shut: the can of lamp oil (124) U)sed on it (`The door is unstuck.`; an automatic door, it opens as you come); a live seed (252, frame 0) from its tables. The bucket (213,611) and the three mixtures (potash 235: nitrogen frame 3 and phosphorous frame 1 at (213,615), potash frame 0 at (210,617)) from the greenhouse, under its glass roof. Alone (solo: a follower must not stand on the pile or the hole), dig a hole in the open south of the cache (rule 11), D)rop the seed onto it (it lies on the hole's tile, md_move.md §1 step 10) and shovel the pile onto it (rule 15: `You planted the Martian seed.`); pour the three mixtures (rule 37) and the water (the bucket filled at the fountain (177,610); §3ae) on the mound. Rest near it: ripe (the martian pod, frame 3) after about 11 days. Alone again, cut it with a blade (the martian scythe from (206,625); rule 20): an unconscious Martian (291), Prektesh's flag 0x08. Dream again (the machine), the city (106,61), tell Prektesh `bodi` (his flag 0x10), wake by talking to yourself; carry the body onto the Hellas seat (171,611) and U)se the panel: Prektesh's body (actor 33's talk, scene 5). The body weighs 25 stones: the strongest member makes room (sets its heaviest things down beside the body) and carries it alone, then walks back to the others (party mode answers `Not everyone is here.` while it stands apart). His talk: `bye` twice (he falls ill, then `I fear my job will never be complete`), then `job`, `dyin`, `soil`, `alte`, and `bye` ends it (he names Xaktsesh, Kaxishek's polar lab and Tekapesh). Found by the bot: D)rop put the seed inside the hole, a moved record stayed under the hole after a load (objblk.md "Stacks"), and a member alone lifted with the Avatar's strength and load (movement_turns.md "Alone") | live seeds at (210-221,611-619) near the Hellas machine, (298-301,394-395) Elysium, (906-909,634) Argyre; fountains (177,610), (177,615); potash 235 (frames: to find); md_use.md §3ab, §3ae, §3ak case 4 |
| elysium | Through the alien chamber by Hellas to Elysium: its piece (202,658) has quality 3, which leads to (314,378) once the surface power is on; step onto it from the east (from (203,657), the diagonal, nothing happens). The city's north gate (315,387) is two halves: U)se the west one (it slides a tile west) and the east one (frame 5 to 7). Tekapesh (32), in the house at (275,403): `bett`, then Y. He asks only Prektesh's flag 0x04, which the Hellas panel sets, so Prektesh (33) stays at Hellas. His flag 0x04, and event 11 opens the door to the Elysium machine (319,404). The Elysium machine (quality 2): the second place (147,52) L2 | Tekapesh (276,396); Elysium machine (315,403), cabinet (317,401); chambers (197) at (202,661), (845,661), (314,378), (717,506) once the surface power is on (md_levels.md §2) |
| elysiumdreams | Earp (83): the Wild West, the auction, the horse, the horse trader (91) raised (events 51, 57, 52). The bot's way: the hall teleporter (145,49) to (36,27); U)se the dreamstuff (`You imagine saber`), ready the saber, fight the proto martians; at the end the bodies lie at (16,51) and (18,50-51), each holding 13-16 dollars (search, then G)et the pile); `bid`, `grey` and 36 to the auctioneer (90); `free` to Marshall (92): you wake, Earp's flag 0x80; Clemens (87): the Mississippi, the barge (a 3x3 hull about its controller 418 at (140,15)), 25 of the 33 pages (122) lying on sandbars (120, unseen once the dream begins; each stops the barge, so the bot reads them from the game data). The controller U)sed asks `Push lever to `: a direction sets the barge going, a tile a turn on the turns a minute passes, any other key stops it (the engine had no handler for this until 2026-12-14: `Nothing happens.`). The bot plans the hull between the sandbars to beside each page, with Clemens' own corner left clear, then G)ets it. His first meeting asks `Where have you been?`, which takes any first word; `page` with 25 makes them the book (88); the hull beside the post box's island (217-220, 66-69), the book U)sed On the post box (219,68) rescues him (done 2026-12-14); Melies (81): the rooms and the potash (each 8x8 room's dreamstuff at (rx+4, ry) U)sed becomes oil; its teleporters (461) lead to the next narrower room; the oil U)sed On the door tile (map tile 8, (x, ry+7)) of the last room rescues him: the bot plans rooms, oil and door with one search; done 2026-12-14); Lowell (80): Perseus, the solar system as islands joined by hidden paths (146, forced passable: the step leaves and enters one in any direction, diagonals included, movement_turns.md §4). The arrival island (the Sun, hot) is cut off: the winged shoes at (199,154) are taken from afar (the dream self has the Avatar's level, so its reach is level + 1, md_dream.md §2) and readied, which puts the path piece at (201,155); Cupid's bow (193,155) and the hand mirror (193,156) from the third island; past Jupiter's spot of fire (403, 255 HP: walked past, never fought) and Lowell on Uranus (165,164); Neptune's canal worm (379, 35 HP) at (160,163) is off the way; the mirror U)sed at (119,202) rescues Lowell and wakes the dreamer (done 2026-12-14). All eight rescued: Tekapesh's flag 0x10, then his talk (event 10: MIDGAMEA, the dreamers back) | the Wild West x 8-31, y 16-55 L2, auctioneer 90 (12,24) L2; Melies' rooms x 48-63, y 80-103 L2; Perseus x 118-206, y 152-204 L2; md_dream.md §6, §8 |
| towers | The polar lens towers: the broken tracking motor (314, quality 3) lies at (286,277) by the motor tower, the broken lens (204) at (669,278) by the lens tower. Edison (57, Olympus) `moto`, Y mends the motor; Tiffany (46, Elysium) `brok` makes the tiffany lens (206), by day only (`It is early morning!` before 6, too dark after 18: the talk's hour, converse.md §6e). Each hands it back to the carrier only into a pack under 16 loose things (else he keeps it until asked again), so the bot gives it first to the member with room. U)se the motor On its holder, the lens On its; the weed sprayer, filled with weed killer, On a vine at the vine tower; the lenses' panel (cabinet q6) takes the time of day as hhmm (Lowell: `the approximate time of day`; within 4 minutes of the clock): the ice melts (scene 6) | lens tower (670,277), motor tower (281,273), vine tower (958,258) with vines 205 around it, cabinet q6 (958,265); the ice (315-320,278-282); md_use.md §3ai, §3ak case 6 |
| metalwoman | Through the hole in the ice to the polar lab: Cutter (117) and a radium chip; the azurite (425) from Hearst (52) for a favour: the camera (184) from the Olympus summit, the photograph (32) developed by Melies (`phot`); Cutter cuts the heart stone (426): the metal woman (287); into a dream machine and its panel: Chsheket (6) joins (Sherman leaves a full party) | the ice q17 (318,280) → (124,40) L4; Cutter (134,25) L4; metal woman 287 at (122,20) L4; camera (613,472); md_use.md §3ak case 4, §3ao |
| canals | The pumping station (18N 167W): Chsheket, solo, through the steam; the control valve (220; rule 72): the canals work | stairs (552,428) → (94,41) L4; valve (18,44) L4; md_use.md §3r, md_power.md §2g |
| iron | The cargo barge (27S 62E) to Syrtis; in the mine the drill on an iron vein (rule 39), 7 loads of iron ore (443) into a rail car (rule 13), the car on to Carnegie's turntable: event 8 | cargo barge (175-179,627-631), controller (178,628); rail cars (188,36), (188,57), (188,70) L1; veins (167-183,57) and (192-194,33) L1; Carnegie (158,193) L4, the car's box x 154-170, y 187-203 L4, turntable (179,195) L4; Olympus mine (635,497) → (179,225) L4; md_vehicles.md, md_use.md §3ab |
| theft | The phlogistonite is gone: Roosevelt (56) `sabo`, `clue` with the microscope (97) from the Hellas lab; Peary (61) `argy`; Carnegie `ball`: steel cannonballs (138); the small gun barge (4S 9W) along the Argyre canal, the cannon (333; rules 41, 25) at the gate | microscope (210,620); gun barge (999-1002,531-533), controller (1000,532); md_use.md §3ag, md_vehicles.md §4 |
| argyre | Argyre: Rasputin (64), Goldman (66), Maurice (65), Gordo (67), Miles (68), Fenton (69); rouge berries (78); Bernhardt (62) `roug`, `dye`; the pumping station: rubber (332) and rouge in the sprayer system (276), its cabinet's panel (case 5): Chsheket treated (scene 8: actors 65, 67-69 die, 64/66/70 taken out) | Rasputin (917,641), Goldman (916,644), Maurice (859,651), Gordo (918,660), Miles (930,657), Fenton (898,651); rouge berries (872,646), (877,631), (884,629), (901,663); md_use.md §3ak case 5, §3al |
| argyredream | The Argyre machine (quality 3; actor 70's flag 0x01): the second dream (53,38) L3. Rasputin's `name` first; Faulinei (107): the test, the mirror, `liar` (event 101); Astaroth (106): the elixir (event 102); Nosfentor (108): the saber, the maw (events 104, 111); Tarpch (104: 103, 107), Shartek (103: 105), Spector's double (109: 106) | Argyre machine (915,675), cabinet (917,673), power unit (915,673); Astaroth (20,33), Faulinei (53,33), Nosfentor (108,42), Tarpch (22,14), Shartek (60,12), Spector_ (44,16) L3; md_dream.md §5, §11 |
| raxachk | Raxachk (102) `ente`: three fights (events 108-110, foe count 6); the hoard (455) with brown and purple berries (the mental power) gives the M60 (313); A)ttack Raxachk with it: scene 9, wake, actor 70's 0x08, three canisters by the Avatar | Raxachk (121,22) L3, the hoard (121,25) L3; md_dream.md §5 (0xe5), §7, md_combat.md §3l |
| ending | The three canisters (heavy) from beside the Avatar at the Argyre machine to Carnegie in the Olympus mine; his greeting: event 9, the ending. Then (a separate save) the ruby slippers' third click, Y, to check the Grand Finale path | canisters at (Avatar x-2, y-2..y); Olympus mine (635,497) → (179,225) L4; Carnegie (158,193) L4; slippers in the hole at (139,756) |

Left out (optional): buying at the trading post, Cooter's Noctis home (the purple berry and the board), the
berries' powers beyond the hoard, Freud's and Nellie Bly's lore, the blue berries' cure.

## 2. Engine features each step relies on

| Step | Feature | Doc ref |
|---|---|---|
| all talk | MD's talk driver, flags, EVENT and the deferred actions | converse.md §6e (in play: not yet compared with DOS) |
| all talk | the scripts' item checks and takes (canisters, rubles, the photograph, the belt...) | converse.md §6e; host check `make check-md-scripts` covers only 6 cases |
| start | prying crates and the hatch; the fall before the hatch quits | md_use.md §3ac; md_combat.md §3m |
| start | warm clothes and the cold | md_rest.md §10a |
| cooter | digging, the stash | md_use.md §3ab rule 11; md_look.md §3 (the hole searched) |
| cooter | Cooter leaves (event 5) | converse.md §6e |
| olympus | Nathaniel's gate (event 6), Legrande's door (event 7) | converse.md §6e |
| syrtis | the drill and wrench, the drill cart pushed, the turntable | md_use.md §3w, §3ae rule 31, §3ai; md_vehicles.md §1-§2 |
| syrtis | drilling a cave-in (213) | md_use.md §3ai rule 39 (what a cave-in takes: to check) |
| power | belt, coal, levers, cable, the steam and cables' harm | md_use.md §3u, §3z, §3al; md_power.md; md_ai.md §11d; md_combat.md §6 |
| hellasmachine | radium and the lead box; rockworms | md_use.md §3aj; md_ai.md §11 |
| hellasmachine | the panel, the cabinet, the headgear, the first dream | md_use.md §3x, §3ak case 4, §3ao; md_dream.md §2 |
| hellasdreams | the dream areas, rescues, waking | md_dream.md §4-§8, §11 |
| pod | digging, burying, watering, the nutrients, growth over days, the pod | md_use.md §3ab, §3ae; md_rest.md (the tent's rest) |
| elysium | the alien chambers (surface power), Tekapesh's event 10 | md_levels.md §2; md_scenes.md §3 A |
| elysiumdreams | the Wild West's end, the horse trader, the barge, the rooms, Perseus | md_dream.md §6-§7, §11 |
| towers | the lens holders, the alignment time, the ice melting | md_use.md §3ai, §3ak case 6; md_scenes.md §3 routine 6 |
| metalwoman | the hole in the ice, the heart stone, the metal woman's join | md_levels.md §2 (q 17); md_use.md §3ao, §3ak case 4 |
| canals | the valve, the steam jets | md_use.md §3r; md_power.md §2g |
| iron | barges, rail cars (push, turn, load 7), event 8 | md_vehicles.md §1-§4; md_use.md §3ab rule 13 |
| theft | the cannon and the gun barge | md_use.md §3ag; md_vehicles.md §4 |
| argyre | the sprayer system and Chsheket's treatment (scene 8) | md_use.md §3ak case 5, §3al; md_scenes.md §3 routine 8 |
| argyredream | the second dream, the special teleporters, the Shadowlords' events | md_dream.md §2.4, §5, §11 |
| raxachk | the hoard, the berries' mental power, the M60, scene 9 | md_dream.md §11 (hoard: `MD dream hoard` test); md_combat.md §3l, §5 |
| ending | carrying three canisters (weight), Carnegie's event 9, the ending | md_look.md §5; converse.md §6e; md_front_end.md §5h |

None of the steps above is marked unbuilt in its spec, and md_deviations.md has no open rows. The bot will be the
first to play them in order.

## 3. Open points for the bot
1. **Who sets actor 70's flag 0x01** (the Argyre machine's second dream, md_use.md §3ak case 4): not found yet.
   Probe the Argyre chapter's talkers (Rasputin 64/70, Goldman 66, Segal 51, Chsheket 6) with convvm before
   writing that chapter. (A sweep over every actor with all of 32's flags timed out: some scripts wait for input;
   probe them one by one.)
2. **Water for the seed:** a bucket fills on bare ground only while the canals have pressure, and the fountain's
   line sits in the same rule (md_use.md §3ae): if the fountain also needs pressure, the pod chapter has to come
   after the canals, or use melted ice (how a bucket of ice, frame 2, becomes water is not in the spec).
3. **The potash frames** (rule 37: frame 3 nitrogen, 1 phosphorous, 0 potash; 2 acid and 4 oil spoil the seed):
   where each frame lies is not looked up yet; Melies' rooms hold potash in the dream only.
4. **The control panel's place** ("the canal service tunnels") and the cave-in (213) at Syrtis: to find with
   objfind (458 outside the store below, 213 on L1).
5. **A store of quest things** lies on the surface around x 60-170, y 118-186 (near the north pole): every quest
   item in rows (the belt, the symbol, the photograph, the M60, phlogistonite, dream machines, headgear, a metal
   woman), the mine at (57-78,49-82) L1 behind its entrance (128,141). It looks like a developers' room. The bot
   must not take things from it; objfind lists should leave that box out. Whether a player can reach it: to check
   on the map.
6. **The Masonic symbol (92):** the guides give it to the guard; the only copies on the map are in the dream (88,31)
   L2 and the store. Jean (60) probably carries it (actor inventories are not in objfind's lists): read his
   inventory from the save before the chapter.
7. **Carrying three canisters:** their weight against the party's room (CANCARRY is MD's effective strength,
   converse.md §6e); the bot may need several members or trips.
8. **The time it takes:** the pod needs 9+ days of game time, the lenses wait for the watch's time. The bot rests
   in the tent (md_rest.md) and must not run its per-chapter timeouts out.

## 5. Sources read
- https://wiki.ultimacodex.com/wiki/Martian_Dreams_walkthrough
- https://wiki.ultimacodex.com/wiki/Martian_berries
- https://www.uhs-hints.com/uhsweb/mars (the hints' order)
- https://crpgaddict.blogspot.com/2017/03/martian-dreams-won.html
- https://www.gog.com/forum/ultima_series/martian_dreams_launching_the_endgame
