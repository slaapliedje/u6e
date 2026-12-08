# The bot plays The Savage Empire to the end

> Provenance
> - Derived from: the plot order in three public walkthroughs (plot facts only, URLs at the end), checked
>   against our own data: `build/convkw refdata/dos/savage/SAVAGE` (keywords, and per-actor sections / `raw`
>   to stdout only, to see which flag a script sets and which object it checks), and docs/rules/se_*.md plus
>   docs/formats/converse.md §6c.
> - Coordinates: our docs, and `objfind` on the new-game object lists (LZOBJBLK/LZDNGBLK; x,y,level).
> - Last updated: 2026-12-07 (start, rafkin, lab, grenades, jimmy, party, pindiro, topuru, bluestone, urali, fabozz, aiela, kurak, barako, disquiqui, jukari, haakur played by the bot; sakkhra not yet proven). U6's route: bot_walkthrough.md.

Step 2 of the SE plan (se_md_checklist.md): the bot plays SE's main quest with real keys, as it did U6's,
in chapters that end in a save (bot_walkthrough.md §2). Where it fails, the game is fixed first.

## 0. The gate the whole route aims at
The jungle drum (148) at Drum Hill plays the march underground only when bit 0x80 (talk flag 7) is set for
all eleven chiefs (se_use.md §5r): 16 Aloron (Kurak), 17 Apaton (Yolaru), 19 Balakai (Barrab), 20 Chafblum
(Disquiqui), 27 Grugorr (Haakur), 29 Halawa (Barako), 32 Inara (Pindiro), 34 Jumu (Jukari), 40 Moctapotl
(Nahuatla), 48 Sysskarr (Sakkhra), 53 Wamap (Urali). Also the leader must carry small bones (91, drumsticks),
and talk flag 1 bit 0x08 must be clear. So the bot's progress can be checked as those eleven bits.

Where each bit comes from (read from the scripts and docs):

| Chief | Bit set by | Source |
|---|---|---|
| 16 Aloron | Aiela's scene (door 275) | se_scenes.md §3 scene 1 |
| 17 Apaton | his script, when 10 Nahuatla swords are brought | convkw 17 |
| 19 Balakai | his script, when the orchid root/bulb is brought (Nakai healed) | convkw 19 |
| 20 Chafblum | the bell on tyrannosaurus actor 181 | se_use.md §5i |
| 27 Grugorr | his script, when the Shield of Krukk is brought | convkw 27 |
| 29 Halawa | Halisa's script (actor 30) when found | convkw 30 (SETF(29,7)) |
| 32 Inara | her script, `unit` | convkw 32 |
| 34 Jumu | his script, when the sacred hide (obj 19) is in the party | convkw 34 |
| 40 Moctapotl | the control panel's scene | se_combat.md §3g |
| 48 Sysskarr | the death of actor 180 (the Thunderer) | se_combat.md §3d |
| 53 Wamap | the camera/ribbon flash at Fabozz (actor 25) | se_use.md §5e |

## 1. The route

| Chapter | What | Our data |
|---|---|---|
| start | wake in Intanya's hut (Kurak); answer Intanya's questions right (a wrong answer is EVENT 10: the game quits); Triolo (9) in the party; talk to Aloron (16): `aiel`, `dard` | converse.md §6c EVENT 10 |
| rafkin | Yolaru, east of Kurak: Rafkin (7) `join`; Sahree (46) `drum` for the lore (optional). Don't talk to the chiefs yet (Jimmy's remarks; optional) | |
| lab | Rafkin's lab (south-east of Kurak, walkthrough): take the metal hammer (119), fire axe (118), fire extinguisher (94), wire screen (177), metal bucket (136) (no rifle lies there). Before Jimmy: the axe (15) and hammer (6) are the start's best weapons, the axe for the Avatar, the hammer for Rafkin | the lab (472-479,396-399): hammer 119 (476,399), fire axe 118 (479,399), extinguisher 94 (472,396), wire screen 177 (473,399), buckets 136; magnesium ribbon 10 and camera 51 in containers there |
| grenades | (after lab, before jimmy) a stock of grenades (137) and torches from what lies about, as a player would: the cloth (180) on Rafkin's hut floor, cut with the start's knife into 10 strips (§5f); the lab's jars (97) of charcoal, sulfur and potassium nitrate out into the lab's mortar, ground to 18 gunpowder (§5l); the strips tarred at the tar field north of the lab (§5v); in Disquiqui, its fired pots (133) take a tarred strip and 5 gunpowder each (§5s), its tree branches (206) a strip each for torches. The long way (wire screen on a sulphur pit, the crystal garden with Rafkin, clay and the fire, flax and the loom) makes more later | cloth (597,332); jars (473,393) x2, (476,393) x2, (477,393); mortar 59 (472,399); tar pits 229 (450,338-339); pots (384,558), (381,553), (406,556); branches (397,564), (405,555); se_use.md §5f, 5l, 5s, 5v |
| jimmy | Disquiqui: open the shut jail door; Jimmy (4) joins and his talk opens. He brings the camera (51) and the notebook | Jimmy's door (388,565), se_use.md §4 |
| party | the fifth member (five besides Aiela, Yunapotli, Johann): Shamuru (8) in Barako, `join`; his own leather armour and bow readied. Barako is not walkable from the mainland: plate 9 (369,604) south-west of Disquiqui to the hub, the hub's plate 7 (183,452) to (376,173). The hub's egg (177,458) holds 6 myrmidex drones, 25% on each arrival: a reload if it goes badly. At night he sleeps (worktype 0x91): rest until sunrise | plates se_levels.md §1b; egg se_eggs.md §3 |
| pindiro | Inara (32): `unit` -> allied (her bit). Pindiro is not walkable from Barako: Barako's plate 14 to the hub, the hub's plate 6 out to (534,286) east of Yolaru, north to the river and over the bridge (531,241)-(531,233). Paddles (12) | Inara near (531,161)-(570,115); 8 paddles at (570,117-118); 4 more at (283-285,193-194) beside Barako's raft (282,193); 5 in Disquiqui (374,563), (401,554-556), (405,555) |
| topuru | 4 paddles from Pindiro's gate (570,117-118), one M)oved to each of 4 members; back over the bridge to plate 13 (534,286), the hub, plate 7 to Barako (376,173); the raft (282,193) west along the river and north up the channel to the island's east shore (274,190); Topuru (50) at (268,185) sleeps at night (rest till sunrise, more than 5 tiles from anyone awake: swimmers lie off the island); `blue`/`ston`: his mind is in a small blue stone, which Balakai of the Barrab has. Gorillas roam Barako's shore: the stretch is retried from a save | se_use.md §5w; se_invoke.md §2 (Triolo heals with Aphazz and pinde) |
| bluestone | the raft back from the island to Barako's shore (it is left where it landed, (277,188)); Barako's plate 14 to the hub, the hub's plate 5 out to plate 12 (103,615); Rafkin alone (solo: the hammer works from its holder, a tile off) beside the blue boulder (116,603), U)se his readied metal hammer on it -> a blue stone (58), then back to the others (party mode wants everyone within 8 tiles); plate 12 to the hub, plate 7 to Barako, the raft to the island. Topuru: `Has the spirit-stranger found Topuru's mind?` y: he takes the stone; `turt` and y: 8 turtle bait (47); `hidd`: the second cave from the north, north-east of the Nahuatla city, is the tunnel to the Urali. Other blue boulders: (169,600), (160,618), and four on level 2. objfind finds no blue stone (58) in the new game's objects, so the walkthroughs' "Balakai has one" is not a thing to pick up | se_use.md §5g, §5w |
| urali | Barako's plate 14 to the hub, the hub's plate 6 out to (534,286); east to Topuru's cave (685,373) (163 quality 114, the second from the north of the five north-east of the Nahuatla city) down to level 2 (13,244); through the caves to the cave up (149,236) (227 quality 105), out at (821,349) on the swamp's west edge, past the Mighty Lizard; Wamap (53) near (951,330): `ques` gives the Fabozz quest. Not this way: the cave up (13,245) beside the landing leads back out, and (20,219) (quality 119, out at (956,236)) is walled off from the landing on level 2. No turtles needed; the bait stays for later | se_levels.md §2 (the link list); se_use.md §5w |
| fabozz | fetch Jimmy (the swamp walk leaves followers behind) and M)ove his camera (51) to the Avatar, so the flash is at the leader's tile; the cave north of the village (956,235) (163 quality 119) down to level 2 (20,218); light a torch (the caves are dark); to (46,205) beside the stone head (actor 25, 2x2 at (48,206)); U)se the camera: the head talks, Wamap's flag 0x80 (his bit), EVENT 175 takes the head to (997,339) on the surface. Wamap's `fabo`/`stat` are lore only | actor 25 at (48,206) L2; se_use.md §5e; converse.md §6c |
| aiela | up the head's cave (20,219) to (956,236); a torch from the tree branch at (986,314) and a tarred strip; by Wamap's village (a long swamp walk is past the route search's limit) to the cave south of the village (986,412) (163 quality 106), the one way to Aiela's cage: from the south over the stepping stones (986,416), (986,415), diagonally to (987,414), then (987,413), (986,413); down to level 2 (74,195); to (116,164), south of the cage door (275) at (116,163) with Aiela inside at (116,162); U)se it: her scene, she joins (Aloron's bit) with the giant gem (6); Darden (23) stands at (115,168): kill him (Wamap's flag 5, which his `unit` checks). A village woman's `aiel` is lore only | cage door 275 at (116,163) L2; stepping stones 154 (objfind); se_use.md §4; se_scenes.md §3; se_combat.md §3d |
| kurak | back from the cage: the cave up (74,196) to (986,413) over the stepping stones; by Wamap's village to the swamp's cave (821,349) (163 quality 105) down to level 2 by (149,236); the cave up (13,245) (227 quality 114) to Topuru's tunnel mouth (685,374); west by Yolaru (600,330) to Aloron (16) at (409,284) in Kurak. He sleeps past sunrise: a rest to sunrise, then turns until he wakes. `unit`, `y`: "Aloron has already told Avatar how to enlist the aid of the Kuraks: Rescue Aiela"; Kurak's bit (flag 7 of 16) was set by her scene | flag 16; se_rest.md §2 |
| barako | Kurak east to plate 13 (534,286), the hub, plate 7 out at Barako's plate 14 (376,173); Halawa (29) at (337,202): `hali` (Halisa held on a ledge by an ape; lore). The ledge above the falls can't be walked to: walking in from the south to the falls' foot (292,67) hatches the boulders (eggs (295,64), (299,65), chance 201, from more than 8 tiles off); light a grenade (137) and D)rop the lit one (138) onto (296,64), one east of the boulder's anchor: it bursts there (the engine's reading, se_deviations.md 5), the boulder goes west onto (292,64), and the falls (292,66) are gone. The cave behind (293,67) (163 quality 101) down to level 2 (45,130); the cave up (25,132) (quality 102) to the plateau (272,69), closed in; a gorilla; Halisa (30) at (273,99): her greeting is the rescue (Halawa's bit). Back the same way (272,68) down, (45,131) up, to Halawa: `unit`, `y`: Barako joins | boulder eggs (295,64)/(299,65); falls (292,66), cave (293,67); se_use.md §5b-5c; se_move.md §6; se_levels.md §1 |
| disquiqui | Barako's plate 14, the hub, plate 2 out at plate 9 (369,604); Chafblum (20) at (383,559): `unit`, `y` to the plachta: the bell (43) and a jug of plachta (63) (too laden and he says "he's got too much stuff": the Avatar's bamboo pole, rattle and wire screen go to Aiela first); a spear (26) lies at (378,564); the jug on it (`On `) makes the spear of Shamap (1). The fire axe comes off (its readied place picked with no verb armed), the spear goes on. The party waits 10 tiles west of Sharptooth (181, the tyrannosaurus at (421,584)); the Avatar goes alone (solo, 1): one blow that lands, aimed at its own tile (its other cells are only drawn), puts it to sleep; the bell on that tile: "You put the bell on the dinosaur's neck.", Chafblum's bit. Party mode (0), the axe back | tyrannosaurus actor 181 at (421,584); se_use.md §5m, §5i; se_combat.md §3c |
| jukari | Disquiqui's plate 9, the hub, plate 3 out at plate 10 (689,775); Jumu (34) at (684,838): `hide` (lore). The flowing rock is a lava belt east of the village: from its west edge (761,835) the Avatar's fire extinguisher (94), U)sed on each of (762..765,835) in turn, hardens it (frozen lava 57, stays), a step onto each; out at (766,835) the way leads on to the sacred cave (929,844) (163 quality 120) down to level 2 (177,131); the sacred hide (19) at (170,100), no more lava there. Back up the same cave and over the hardened tiles to Jumu: he takes the hide; `unit`, `y`: Jukari joins. Jaguars and a pteranodon on the way: a reload if a member dies | sacred hide 19 at (170,100) L2; se_use.md §5o |
| haakur | From Jukari: the heavy tools M)oved to Jimmy; food from the Jukari huts (666-670,810-812); Jukari's plate 10, the hub, plate 7 to Barako (376,173) for the pile of 17 pinde at (390,201) (a lit torch lies on each sliding door there: G)et it, then U)se the door), and back. Three torches from the tree by the Haakur cave (843,655), a tarred strip on each branch. The spiders' cave (905,748) to (209,92) L2: every web on the way and under any spider within 6 is burnt with a lit torch in the Avatar's own hand (webs kept off every walk: a step on one may hold the walker, and the lead passes on); the shield of Krukk (2) at (229,44) under a web. Back up, the cave (845,653) to (141,60) L2, the party trailing in party mode (behind that cave's foot lies a pocket reached only over its tile); Grugorr (27) at (141,39): the first talk sets the task, the second (`Does Avatar have shield?` yes) takes the shield: Haakur joins. Out through (141,61): the climb gathers every member | se_combat.md §3b, §3h; se_use.md §4, §5s, §5t; se_rest.md §4; se_levels.md §1, §3 |
| sakkhra | From Haakur: back through HAAKUR_VIA, Jukari's plate 10, the hub, plate 4 out at plate 11 (619,602); the armour lying west of it at (580-581,572-573) taken and readied (leather armour on Rafkin, Jimmy, Aiela; leather shields on Jimmy and Aiela, Rafkin is too weak for one; the cloth armour on the Avatar; the spare knife to Jimmy, the throwing axe to Aiela). Plate 11, the hub, plate 5 out at plate 12 (103,615); the cave (124,597) down to Sysskarr (48) on L2: `unit`, `thun`. Up again; the drones' country on foot from the hub to the ledge (211,400) north of the Thunderer's canyon (the weak in FLEE, the rest fight; the eggs west of the hub shunned; the only way passes the egg at (145,418)). A lit grenade thrown at (212,402) blasts the boulder (211,403) south over the cliff onto the Thunderer (actor 180) as he stands below: crushed, he dies (no immunity spares a crush), which sets Sysskarr's talk flag 7. After a restore the boulder is gone (its egg stays hatched in the save) until the party walks up the valley to (216,375) and back. Sysskarr again: `unit`, and Sakkhra joins | actor 180; se_use.md §5c (crush); se_combat.md §1, §3d; se_eggs.md §2-3; se_ai.md §5 |
| barrab | Balakai (19) `naka`, `root`. Lesser Mesa: fell the tall tree with the fire axe (bridge); the carnivorous orchid (292): kill its heads; the bulb (78); bring it to Balakai | se_combat.md §3b (tree 263), se_eggs.md §5 |
| yolaru | Apaton (17) `unit`, `y`, `myrm` (the reason), then bring 10 obsidian swords (33): from Nahuatla warriors (Huitlapacti's `Guards!` spawns them, each carries a sword) or bought from Atlipacta (18) for emeralds | convkw 17; se_eggs.md §4 kit; EVENT 1 |
| nahuatla prep | Tichticatl: Oaxtepac (44) in prison (`unit`, `gian`, `gem`), Moctapotl (40) in Disquiqui (`huit`, `unit`: he joins after Huitlapacti falls). Fritz (26) west of Pindiro: the crystal brain (optional). The metal head (190) from Huitlapacti's treasure room (walkthrough) | metal head 190 at (553,527) |
| gem | Aiela's gem on the gem stand: the clock to noon, a trap door opens | stand (170,483), gem to (169,482); trap door (192,460) L0; se_use.md §5d |
| kotl | the trap door -> the Kotl city; the metal head on the headless statue (247): Yunapotli (11) joins; `door` (EVENT 222) or U)se door 161 with him | statue 247 at (145,138) L3; trap door -> (157,137) L3; door 161 at (146,137) L3; se_use.md §4, §5s |
| kotl loot | before the panel (no way back): black staves (21), Kotl shields, the device/locator, healing crystals (252) | black staves 21 on L3: (198,51), (71,124), (106,151), (155,229), (141,234) |
| panel | the generator room: attack the control panel until it breaks: scene; Spector/Huitlapacti/Zipactriotl/Yunapotli die; Johann (5) joins; Moctapotl's bit. Out by the stairs (259): the trap door seals | panel (215,197) L3; stairs -> (192,460) L0; se_combat.md §3g; se_levels.md §2 |
| moctapotl | Moctapotl `unit` (already set; confirm) | flag 40 |
| drum | Tuomaxx (52) at Drum Hill: `drum`, `y`, `larg`, `real`, `bigg`; bring the folded skin (92: lying at (402,283) near Kurak and elsewhere, or a knife on a dead tiger); talk again, `y`: EVENT 150 builds the drum | drum (148) appears at (533,453) L0; se_use.md §5f |
| march | heal; the leader carries small bones (91: one at (414,292), beside the waking hut; more at (342,209), (344,211), (585,323)); U)se the drum: scene 4, the party to the Myrmidex caves | (243,204) L1; se_use.md §5r; se_levels.md §1 |
| queen | through the drones to the queen Xyxxxtl (328, hits go to actor 54); the charged black staff (range 7, 40) or devices (240) | se_combat.md §3a-3b |
| ending | attack the dark moonstone behind her: scene 5 and the ending (LA with Aiela as mate, LT with Tristia, else none) | moonstone (147) at (67,67) L1, count 20; se_combat.md §3g |

Left out (optional): Tristia (51) as mate, Seggalion's hidden huts, Kysstaa/Ugyuk/Kipotli joins, the
Oloro lore, Jimmy's notebook. Tristia/Aiela only change the ending's companion (se_combat.md §3g).

## 2. Engine features each step relies on

| Step | Feature | Doc ref |
|---|---|---|
| all talk | SE talk driver, flags 0-15, EVENT | converse.md §6c (in play: not yet compared with DOS) |
| all talk | the scripts' item checks and takes (HAS / take ops: hide 19, folded skin 92, shield, root, 10 swords, blue stone) and gifts (turtle bait, bell, paddles?) | **not found as SE-specific in docs**; converse.md says SE = U6's interpreter; untested in play |
| start | EVENT 10 quits the game on wrong answers | converse.md §6c |
| jimmy | Jimmy's door join | se_use.md §4 |
| party | join limit, three free members | se_use.md §4 |
| grenades | crafting chain | se_use.md §5f, 5l, 5p, 5r-5v |
| topuru | raft, 4 paddlers | se_use.md §5w |
| bluestone | hammer on blue boulder | se_use.md §5g |
| urali | turtle bait, turtles, solo mode | se_use.md §5w; solo-mode moves: se_move.md (not re-checked) |
| fabozz | camera flash wakes the head | se_use.md §5e; EVENT 175 converse.md §6c |
| aiela | door 275 + scene 1 + join; Darden's death flag | se_scenes.md §3; se_combat.md §3d |
| barako | grenade blast, boulder roll, waterfall dam, eggs hatch boulders | se_use.md §5b-5c; se_eggs.md |
| barako | gorillas (2x2) | se_big.md |
| barako | Halisa going home after talk (worktype change) | **not found in docs** (CD WORKTYPE op: converse.md §6c) |
| disquiqui | plachta drink in talk; spear of Shamap; sleep; bell | se_use.md §5m, §5i; se_combat.md §3c |
| jukari | extinguisher on lava | sacred hide 19 at (170,100) L2; se_use.md §5o |
| jukari | lava harm when crossing | se_combat.md §3h |
| haakur | burning webs (lit torch, grenade), fire spreading | se_combat.md §3b; se_use.md §5q |
| sakkhra | vines climbable (map), boulder crush of actor 180, his death flag | se_use.md §5c; se_combat.md §3d. Vines as a way up: **not found in docs** (rope/vine §5h is a hole) |
| barrab | felling the tree to a bridge; orchid heads/root; bulb | se_combat.md §3b, 206-213; se_eggs.md §5 |
| barrab | Nakai healed in Balakai's talk | script only |
| yolaru | warriors' kit (obsidian sword), remains keep things; EVENT 1 spawns | se_eggs.md §4; se_combat.md §3e; converse.md §6c |
| yolaru | buying from Atlipacta (trade in emeralds) | script only: her menus, a count, OBJCOUNT of emeralds (73), NEW then DELETE; NEW's outcome in variable 0x1D, what the pack refuses lies at the buyer's feet (converse.md §6c, built 2026-12-07) |
| nahuatla prep | metal head in a treasure room: how to get in | no lock: the room (550-556,527-528: the head 190 and gems 69-74) is shut by plain sliding doors (234 at (555,526) frame 5, (552,525) frame 7) that U)se opens (se_use.md §4); SE has no locks. Read from the map 2026-12-07 |
| gem | gem stand, noon, trap door | se_use.md §5d |
| kotl | trap door down; floor plates (teleporters, mode 1) | se_levels.md §1-§2, §1b |
| kotl | metal head / statue -> Yunapotli; door 161; EVENT 222 | se_use.md §4, §5s; converse.md §6c |
| kotl | Katalkotl's hologram (35) talk | script only |
| kotl loot | the pointing device | object 267 ("device"; 240 is the explosive one) at (197,53) L3: carried by the leader its tile shows an arrow to the level's target, on level 1 the dark moonstone (se_use.md §5x, read and built 2026-12-07) |
| panel | panel breaks, scene 3, deaths, Johann joins, plates go inert | se_combat.md §3g |
| panel | stairs out, trap door sealed | se_levels.md §2 |
| drum | knife on a tiger -> folded skin | se_use.md §5f |
| drum | EVENT 150 makes the drum | converse.md §6c |
| march | drum gate (11 bits + small bones), scene 4, level 1 | se_use.md §5r; se_scenes.md §3; se_levels.md §1 |
| march | where the small bones (91) come from | they lie on the map: 12 of them, 11 on the surface, the nearest to Drum Hill at (585,323) and (590,324); G)et them (read from the map 2026-12-07) |
| queen | black staff charge, devices, drones; EVENT 2/5 drone spawns unless Moctapotl's flag 7 | se_combat.md §3a-3b; converse.md §6c; se_eggs.md (drone eggs after the drum) |
| queen | the queen's place on level 1 | actor 54 (obj 328, frame 4) at (67,74) on level 1, just south of the dark moonstone (67,67); hits on a 328 go to actor 54 (se_combat.md §3c). Read from the new game's actor list 2026-12-07 |
| ending | moonstone breaks, scene 5, ending | se_combat.md §3g; design/se_front_end.md |
| ending | the way back up the rope (only after going down it) | se_levels.md §2 (rope/hole quality) |

## 3. Open points for the bot
1. The scripts' item checks and takes: hide, shield, blue stone, turtle bait, bell and plachta played in the bot's
   chapters; the later ones (the orchid bulb to Balakai, 10 swords to Apaton, Atlipacta's trade, the folded skin to
   Tuomaxx and EVENT 150, Yunapotli's EVENT 222, Moctapotl's unit) pass on the host: `make check-se-scripts`
   (tools/se_scripts_check.sh, 2026-12-07).
2. Read in DOS or the map 2026-12-07: buying from Atlipacta (NEW's variable 0x1D, built), Huitlapacti's treasure
   room (plain sliding doors), the pointing device (267, built), the small bones (on the map), the queen (actor 54 at
   (67,74) L1). The vines to the Thunderer's ledge were not needed (the ledge is reached on foot), and Halisa's
   going home played in the barako chapter.
3. Places still unknown: Topuru's island (found), the Urali cave mouth (found: (685,373)), the Shield of Krukk, the Thunderer's
   boulder, the orchid's place (292 at (175,509) lies inside a container), Drum Hill (the drum lands at
   (533,453)), the queen (an actor: the game's actor dump gives her place).
4. Apaton's swords: he takes all 10 and sets his flag 0x80 (`make check-se-scripts`).

## 4. What the first SE runs found
- 2026-11-28, at 8e03cee (smoke + talk sweep from the waking hut, Falcon): smoke clean; 18 actors talked to
  with no interpreter complaints; 30 out of reach without the quest's own steps. The sweep says `no` to
  Kipotli's "Will you free me?", he calls the guards, and the bot then "fought" him in his cell for 40 turns
  (a bot fault: an unreachable foe; Triolo's "has no ranged weapons!" is DOS's RANGE rule, se_ai.md §3).

- 2026-11-28: Disquiqui (the jimmy chapter) is an island village ringed by cliffs; the river below it has
  stepping stones between two strips of shore. The bot could not route there. In DOS SE (DOSBox-X, the party
  placed by editing the save) the cliffs refuse as ours do, but the low bank along the river (tile 97) could be
  walked onto from the south: SE's GAME.EXE treats the high nibble of an Impassable tile as open edges
  (movement_turns.md §4), now built. Even so, by DOS's rule as read, no walk reaches the island or its shore
  strips; the guides only say "teleport near said tribe and cross the river". Open: how the party crosses.
- 2026-11-29: solved. A big object forces passage on its other cells too (movement_turns.md §4): the 2x2
  ladder on the south bank and the tall stump against the north cliff make a walk over the stepping stones,
  walked in DOS SE end to end. Route: plate 9 (to (369,604)), east to the south shore, (386,584) north to
  (386,582), west over the ladder (385,582) to (384,582), north through the shallows to the stone (385,579),
  north to (385,578), north-east onto the stump's top (386,577), north to (386,576). The flood from plate 9
  now reaches the village (170,239 tiles). Still out of walking reach: (954,332) (the eastern sea, turtles)
  and (273,99).
- 2026-11-29: the jimmy chapter plays (fresh boot -> start -> rafkin -> jimmy, no issues). Found on the way:
  the engine never opened Intanya's waking talk, so his flag stayed clear and every load healed and reset
  actors 1-15 (now built, formats/objlist.md §4); DOS starts with nothing readied and Triolo in RANGE, so a
  jaguar south of Yolaru killed him while he only said he had no ranged weapons; the bot now readies the
  knife and the bow and puts companions without a ranged weapon in CLOSE (the mode button, by keys). The
  bot's nav follows SE's open edges from BOTEDGE.BIN (the engine's step test per tile and direction).
- 2026-11-30: lab and party play (start -> rafkin -> lab -> jimmy -> party, 0 issues apart from Jimmy's knife).
  Found on the way: (1) an opened SE door came back shut after a load: its save record is found by position and
  the door's move was not registered (render/gamedemo.c moved_register; likewise SE's boulder, the gem on its stand
  and the big pieces; the table grew from 24 places to 128); with Rafkin talked to through his shut door, then,
  he stayed shut in. (2) Followers and the walkers' path search asked of tiles alone, so SE's open-edge tiles
  were walls to them (movement_turns.md §4: they now step by the edges too). (3) The tyrannosaurus (293-295,
  armour 255; only the spear of shamap puts it to sleep) roams east of Disquiqui: the bot walks around it.
  (4) Barako needs the plates and the hub's drones. (5) A follower that only scores its neighbours stays
  behind in woods and pockets on the long walk south (as DOS's rule reads); the next plate gathers it. Open:
  handing the knife to Jimmy fails ("Out of range!" beside him at night; the pick by day).
- 2026-12-01: grenades plays (start -> rafkin -> lab -> grenades -> jimmy -> party, 0 issues). The cloth, the
  lab's jars into its mortar (18 gunpowder), the knife (10 strips), a tar pit, then in Disquiqui 3 grenades and
  2 torches; 3 gunpowder and 5 tarred strips left for more pots. Found on the way: the bot needed the display's
  containers (open one, a thing out onto its picture, a thing onto a container's cell; the open one is `ic` in
  the bot's report); SE's "On " shows as the armed verb X, not in the message; Rafkin's hut (a table and a bed
  beside a one-tile door) holds him once the leader is out, so its cloth is taken before he joins; the way south
  from the tar field swings far east and strands followers, so the bot goes back by the lab; a hostile swimmer
  in the river east of Kurak kept starting one-turn fights (now passed by for a while once a fight left it
  unhurt and out of reach).

- 2026-12-01: pindiro plays (from the party save, 0 issues; Inara's bit set). Found on the way: the bridge
  north of the river (232, Impassable with open edges north and south, and force passage) was a wall to every
  walker: our step test let the object's Impassable bit win over its forced passage. In DOS the forced object's
  own edges decide (movement_turns.md §4). The raft west of Barako (282,193), its 4 paddles beside it and
  Topuru (268,185) are 82 steps from Barako's plate.
  The whole chain from the lab save (lab -> grenades -> jimmy -> party -> pindiro) then ran: an allosaurus by
  (532,256) just north of plate 13 killed Rafkin once, so the walk north is retried from a save if a member dies
  (as the hub's rides are); SE's rest asks one question (`Rest until sunrise?`/`sunset?`), answered Y; a foe
  badly hurt that keeps away is let go.

- 2026-12-02: topuru plays (from the pindiro save). Found on the way: the bridges took walkers north only. Their
  ends lie on wet shore, and our step from wet ground used the plain Impassable test even onto a forced object;
  DOS sets the ground's verdict aside there (movement_turns.md §4). The party had reached Pindiro and could not
  come back. SE's M)ove handed over every paddle of the pack's one row at once; in DOS each is its own object, so
  it now hands over one (se_move.md §3). The bot heals with Triolo's Aphazz and pinde (taken out of his pouch
  first; only when the hurt stand within the 11 x 9 it reaches), waits a few turns when someone stands in a
  gate, and rests for Topuru more than 5 tiles from anyone awake. SE's rest heals 5 HP once in 12 hours, so
  Aphazz is the bot's healing.

- 2026-12-02: bluestone plays (from the island save). No engine fault; the bot learned to U)se a readied thing
  (the crosshair on the figure's place), that solo puts the soloist in slot 1 (the display's first member is them)
  and that party mode is refused while anyone is more than 8 tiles off ("Not everyone is here."), to step off a
  plate before riding it, to find the raft where it was left, and to route the raft round a step the pass map
  does not show as blocked. Topuru slept by day here and a foe stood within 39 tiles, so the night wait passed turn
  by turn (14 hours); his turtle bait comes from `turt`, not with the stone.

- 2026-12-02: urali plays (from the bluestone save). No engine fault. The bot learned: the game's pass map flags only
  U6's cave mouth and hole as a level change, so in SE the regroup walk stepped onto the cave up beside the landing
  and the party came out again; the bot now reads every cave (163, 227), the stairs (259) and the trap door (160) from
  the new-game objects and keeps off them unless one is the goal. The hub's drones (dexterity 45, two or three blows
  each a turn, and a night key is 2 minutes) killed members whether the bot rushed for the next plate or fought;
  a reload got through, as a player would. A retry now waits a few turns after the reload. Open: early tries in
  one session lost the same members to the same blows several times over; a later test showed reloads do vary.
  The loot pass after the hub fight took 8 minutes of real time over the drones' remains.

- 2026-12-04: fabozz plays (from the urali save). Two engine faults found on the way. (1) The save wrote only
  the party's places, so a load put the Fabozz head back in its cave, its flag already set: SE now writes every
  live actor's place (save_load.md §5). (2) The same Enter that U)sed the camera from the inventory display
  opened the head's talk and closed it at once, its words never shown: only a talk open before the key closes
  now (converse.md §6d). The bot learned to fetch a straggler before a hand-over ("That person isn't here!"
  beyond 4 tiles), and to light a torch below ground: in the dark it could not reach a warrior by the head.
  Open: one torch is left; Rafkin stays stuck at (864,345) in the swamp until a level change gathers him.

- 2026-12-04: aiela plays (from the fabozz save). The cave south of the village is reached only over stepping
  stones, one step of it diagonal; the bot's nav knew only four ways, so it found no route. The engine's edge map
  now carries the diagonals too (bot_harness.md) and nav takes one where nothing straight will do. A walk from
  the head's cave to that cave also ran past the route search's limit across the swamp (each swamp tile costs 25):
  it goes by Wamap's village now. The torch comes from the branch at (986,314); the second branch in the object
  list, (986,338), lies in a hut. Darden fell in 9 turns to the party of six.

- 2026-12-05: kurak plays (from the aiela save). The way back reverses the Urali tunnel. A long walk west in one
  leg (500,300) found no route; it goes by Yolaru and then straight to Aloron. He sleeps past sunrise: after the
  rest to sunrise the bot asked to rest again, which in daytime rests until sunset; now, by day, it waits turn by
  turn for a sleeper to wake. No torches were left for the tunnel; the walk and a fight there went without one.

- 2026-12-05: barako plays (from the kurak save). The ledge with the boulder is out of reach on foot, so the lit
  grenade is thrown up onto it from the falls' foot. The plateau beyond the cave is closed in: the way back is
  the caves again. Slow walks found: on a walk's first failed step nav fetched a fresh pass map, about 2 minutes on
  SE's surface each time; most failures are a villager in the way, so nav now checks for someone on the tile first.

- 2026-12-05: disquiqui plays (from the barako save). The bot's own slips, one by one: the spear of Shamap would not
  go on beside the fire axe (`No place to put!`) until the axe came off, and the display had to be shut first, as
  earlier display work left its crosshair where the arrows could not reach the figure; the bot counted only the
  pack, not readied things; it aimed at Sharptooth's drawn cells, which are only grass to a blow; and it routed
  through Sharptooth's body. With the whole party there the beast killed Aiela or Jimmy on every try, so the
  Avatar goes in alone. The engine's F2 rows now give, for SE's other actors, their sleep (`sl`) and kind (`on`).
- 2026-12-05: jukari plays (from the disquiqui save). The walk from the village to the cave found no route: the land
  east of the village is cut off by a lava belt, the flowing rock of Jumu's talk, and the step test (edges) stops
  at its rim. Four hardened tiles at (762..765,835) cross it at its narrowest; the bot walks back over them with no
  special care (the pass map after the level change sees them). The dev pass map now marks harmful ground (`+`) and,
  with SE_FLOOD (and SE_FROM), the tiles the bot's own step test reaches (`o`): a plain flood over walkable tiles
  had said the cave was reachable. A jaguar killed Rafkin on one try; the reload got through. Food is running low
  (Shamuru had none on day 13).

- 2026-12-06: jukari's proof of 2026-12-05 (26cdcc2) was hollow: after the climb out of the sacred cave the
  companions never moved again and the Avatar finished alone. The arrival puts everyone on the landing, then the
  followers' routine five times; Triolo took the cave's tile, the others stood beside him and stay put (movement_turns.md
  §3c). DOS does the same: only the leader's step changes the level (0x1553a) and a follower's step uses the walker's own
  test, so a follower may stand on a cave tile; the engine matches. The bot now walks a member off the cave tile after an
  arrival, fetches stuck members one by one in solo (a soloist passes through members but may not enter a cave tile),
  and reports anyone left behind at the end of every segment. Re-proved from the disquiqui save: 0 issues, the party
  together.
- 2026-12-06: haakur plays (from the jukari save). Found on the way:
  - SE hands a thing (M)ove) only to a member within 4 tiles on a tile that is seen: at night a torch first.
  - U)se snaps the display back to the Avatar, so only a torch in the Avatar's own hand can be picked to burn a web;
    the bot lights the Avatar's own torch.
  - A spider on a web cannot be struck (the blow lands on the web); the bot burns the web under it instead.
  - A step onto a web may hold the walker (se_combat.md §3h); held, the Avatar passes the lead to the next member and
    the bot was driving Triolo. Webs are now kept off every walk in the spider caves, and a hold is waited out.
  - With no food and no pinde nothing healed, and every trip through the spiders killed members. The bot now stocks
    food at the Jukari huts (most of it lies on tables, reached from any side) and fetches the 17 pinde by Barako.
  - Barako's sliding doors each have a lit torch lying on them, and U)se in a direction takes the top thing: the bot
    cancels the torch's `On`, gets it, then opens the door.
  - Grugorr's cave foot has a pocket behind it reached only over the cave tile; no solo fetch there, and the party
    leaves through the cave, whose climb gathers everyone.
  - A foe the party could not reach was fought 29 times over; the SE bot now walks past after one stalled fight.
  - Hatari was ended from outside several times (a plain kill signal: it shuts down cleanly with `Floppy B: has been
    removed`), sender not found; the bot now relaunches itself up to 3 times, and on a hang too.

- 2026-12-07: sakkhra, not yet proven (from the haakur save; one early pass, then the drones on the walk from the hub
  to the ledge kept killing members: the bot runs wait until the build-out is done). Found on the way:
  - The boulder did not kill the Thunderer: our crush went through the wound, where his immunity held. DOS's crush
    (0x19201) calls the death routine itself (0x1a6ad), so nothing is spared. Fixed in the engine (se_crush_die).
  - A grenade thrown onto a boulder's own cell is refused ("Not possible"); thrown at (212,402), north-east of the
    boulder, its blast pushes the boulder south over the cliff.
  - A save keeps a hatched egg hatched, and nothing hatches on a load: after a restore at the ledge the boulder was
    gone. The bot walks up the valley until the egg leaves the 40x40 window (re-armed) and back (se_eggs.md §2-3).
  - The myrmidex drones (dex 45, damage 1-10) killed the weak, unarmoured members on the walk from the hub. The weak now
    flee there, the eggs west of the hub are shunned, and the party first takes the armour lying by plate 11.
  - M)ove hands over every row in our bot's give_to; the outfit hands over one piece at a time. Followers step only
    when the leader steps, so waiting does not bring them near for a hand-over: the bot fetches them.
  - At night M)ove reaches only a member on a lit tile; with no torch left the bot rests till sunrise first.
  - The drones are DOS's (dexterity 45, armour 8): every egg between the hub, Sysskarr's cave and the ledge holds
    them. The bot rerolls the hub's egg (straight back out by plate 12) and keeps the weak fighting there, not fleeing
    (fleeing members were left at the hub by the plate).
  - Bot faults found: a retry reloaded save slot 1 (whatever was saved last, here a hub save with two members dead)
    instead of its own checkpoint; losses on a last try raised no issue. Both fixed for every chapter.

## 5. Sources read
- https://ultimacodex.com/archive/savage/sewalk.html (Shrapnel Dragon's walkthrough, v1.2)
- https://wiki.ultimacodex.com/wiki/Savage_Empire_Walkthrough
- https://rpggamers.com/walkthrough/savage-empire (the old the-spoiler.com page redirects here)
- https://ultimacodex.com/archive/savage/semaps.html (map key: Myrmidex entrances, the queen marked, no coordinates)
- StrategyWiki refused the fetch (HTTP 403); GameFAQs did not come up in search.
