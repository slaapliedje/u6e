# Save / Load: on-target restore of SAVED.000

Games: Ultima VI (SE/MD ship no saves yet).
Implemented by: /engine save.c (read-side offsets), /dataformats u6obj.c (record decode, now
compiled for target), /render gamedemo.c `load_game()`.

> Provenance
> - Derived from : our own format specs — nuvie_save.md (ScummVM save layout, super-chunks,
>   objlist endianness), objlist.md (actor arrays, player fields, party bit), objblk.md
>   (8-byte object records, container links). No new reference reading required.
> - References   : (see those specs)
> - Tools        : none
> - Validated by  : LOAD.REQ round-trip on emulated TT AND stock 4 MB Falcon (§4); readied-gear
>   fold parity host-vs-target (§3); §5 write-back proven by LOAD.REQ modes 2/3 (two save->load
>   cycles) and by loading the target-written file in real ScummVM (tools/savecheck.sh).
> - Confidence   : confirmed
> - Last updated : 2026-12-25 (§5b: U6 keeps its temporaries too, read in its GAME.EXE; what lies in one is kept; §5 step 5: U6 writes everyone's place); 2026-12-23 (§5 step 0: searched-out things go on top of their holder); 2026-12-19 (§5b: SE and MD keep their temporaries, as DOS); 2026-12-19 (§5 step 0: searched-out things go on the map in the save at once); 2026-12-04 (§5 SE writes every live actor's position)

## 1. What loading restores (the exact mutable set the save carries)

`load_game()` re-reads `SAVED.000` (the engine's own written save — ScummVM format,
nuvie_save.md) and rebuilds the LIVE state:

- **World objects** of the Avatar's LEVEL (`level_decode`, map_levels.md §4b): the 64 surface
  super-chunks (or dungeon chunk z-1) are decoded as one concatenated OBJBLK stream
  (`u6obj_decode_world`), then converted with the SAME keep/parent rule mkworld uses when it
  bakes the pack (top-level records of that z kept; contained objects kept when their container
  is, with x/y zeroed, alive=0, parent re-indexed). The whole `g_wobj` array is replaced.
- **Actors** (objlist, little-endian): position (0x100+i*3), appearance → tile
  (0x400+i*2, basetile+frame), str/dex/int (0x900/0xa00/0xb00), exp (0xc00, u16),
  HP (0xe00), level (0xff1; when unset, maxhp/30). A party member's max HP is level × 30 (capped
  255, combat.md §3): the save holds current HP only, so taking max HP from it would make a wounded
  member's wounds permanent (found by the bot, 2026-11-07). Others keep max HP := HP.
- **Avatar/world**: position + z-level → the camera; clock (0x1bf3 minute, 0x1bf4 hour)
  → `g_start_min` (turn clock rebased to 0); gender 0x1c71, karma 0x1bf9.
- **Party**: S)ave writes the objlist status bit 0x80 for the roster (and a fallen member still on it), clearing
  it for everyone else, so a companion who joined (Sherry, Beh Lem) comes back with what they carry; until
  2026-11-07 only the template's bits were kept and a joiner fell off at the next load (found by the bot).
  Load: rebuilt from the objlist status bit 0x80 (names kept when already known,
  else resolved from CONVERSE; the Avatar's always from the save, 0xf00: until 2026-12-25 the party
  list said "Avatar" after a new start, whatever the character was called).
- **Conversation state**: per-NPC talk flags (0x17f1), quest flag (0x1bf1), knows-Gargish
  (0x1c5f) → the conversation VM's game state (also absorbed from the template at boot).
- **Pack + equipment + gold**: from the actor-inventory super-chunk (offset 4) — carried
  (status 0x10) party items → the pooled pack (nested container contents flattened by
  walking the record-index chain, ≤8 hops); readied (0x18) items → the owner's slot set
  (equipment.md), re-folded to weapon/AC; coins (obj 88) summed into the gold pool.
  Records fold into one pack row only under the pick-up rule (same object, quality, owner
  and holder, AND the same frame unless the object stacks): a moonstone's frame is its
  phase, so the eight moonstones stay eight rows over a save and a load (2026-11-08: they
  had folded into eight frame-0 stones, and the cube's endgame could never be met).
  The inventory chunk's ON-MAP records (an item dropped from the pack, §5) join the world
  objects: every loader places a record by its own x/y, not by the chunk it sits in.
- **Vehicle state** (vehicles.md §6): the party saved on a boat's tile is aboard it again
  (skiff, or a ship via its centre part); saved on a horse's tile, it is mounted again.
- The loaded file becomes the SAVE TEMPLATE: the next S)ave patches this state, so nothing
  from an earlier session reverts (before 2026-09-29 do_save kept patching the boot-time
  SAVE.000 after a load — a save-after-load silently undid the previous session's changes).

All transient buffers (the file, the decode array, the remap table — ~415 KB for U6) come
from a chip mark/reset region: zero permanent cost, fits the stock 4 MB tier's free pool.

**Combat mode** (2026-12-27) is one of the saved globals: U6's objlist byte 0x1c69 (SE 0x1d69, MD 0x1d23). A new game's says 1 in all three.
U6 keeps it: a new game **begins in combat** (seen in DOS: `b` at the first prompt says `Break off combat!`, and the companions fight the three
gargoyles from the first turn), and a game saved in combat goes on in combat. SE and MD clear it after every load (SE 0x64fc, MD 0x22c33) and
refuse to save in combat. u6e ignored the byte until then: the companions stood by, and a load kept whatever mode was on.
u6e's own saves up to 0.9.12 all carry the new game's 1, whatever the mode was. They are known by the playing time in ScummVM's trailer
(u32 seconds at +13), which u6e left at 0; it is written now, and a save that says 0 loads at peace.

## 1b. Where the template comes from (2026-09-29)

`SAVE.000` is no longer a dev file copied from a ScummVM install: `make world` synthesizes
the PRISTINE new-game save from the player's own LZOBJBLK + LZDNGBLK (tools/mksave;
nuvie_save.md "Pristine template"), builds the pack from it, and the disk/card installs
ship it (142 KB, disk 3). So a fresh install can S)ave, "Journey Onward" resumes SAVED.000,
and the new-game party carries its real starting gear/gold/reagents (the old pristine pack
had none — mkworld only harvested inventories in save mode). The engine also writes the
player's name (0xf00), level (0xff1+actor) and magic points (0x13f1+actor) and reads them
back on load; the trailer is date-stamped for ScummVM's load menu.

## 2. Entry points

- **Ctrl-R** in play: the slot page, then "Game restored." / "No saved game." (§2b).
- **Journey Onward** at the main menu: resumes the slot last used when it exists; a character-creation
  run always starts fresh (g_cc_done wins).
- The original had no in-game verb for this (DOS U6 restored from its boot menu); Ctrl-R is
  our mapping, chosen not to collide with R)est.

## 2b. Slots and older copies (2026-11-03)
The original has one save (`savegame\\objlist`...). Ours has 8 slots, listed in deviations.md.

| file | what |
|---|---|
| `SAVED.000`..`SAVED.007` | slots 1-8 (ScummVM's format and its slot numbers) |
| `SAVED.B0n`, `SAVED.C0n` | the slot's last and next-to-last saves |
| `SAVED.TMP` | a save being written |
| `SAVES.DAT` | `[u8 last slot used][8 slots x 3 copies x 32-byte NUL-ended label]` |

A label is `name\ndate time`, the game's date and clock. A slot with a file and no label shows as
"Saved game", as a `SAVED.000` from before slots does. A missing or short `SAVES.DAT` is an empty index.

**Writing** never touches what exists until the new save is whole: write `SAVED.TMP` (GEMDOS Fcreate
0x3C, Fwrite 0x40); if that fails, delete the slot's oldest copy and try once more; if that fails, delete the
TMP (Fdelete 0x41), say "Disk full. Not saved." and stop. Then Fdelete `C0n`, Frename (0x56) `B0n` to `C0n`,
`00n` to `B0n`, TMP to `00n`, and write the index.

**S)ave and Ctrl-R** open a page on the spellbook's scroll at the same place: one row per slot, the
cursor on the slot last used. Up, Down or a digit 1-8 picks; Enter acts; Esc cancels. In Restore, Left and Right pick
the copy: the save, or older copy 1 or 2. Mouse: a row picks and acts; elsewhere cancels. Saving over a
slot asks nothing: the older copy is there. Journey Onward resumes the slot last used.

Savage Empire and Martian Dreams have no spellbook: their page is drawn in the top box where the party
is listed (`Save game` or `Restore game` at y 8, the rows from y 24, 10 pixels apart, from the scroll's
left edge), and the prompt and the slot's label go in their message scroll like any other words
(2026-12-11; before, both drew at U6's places, over the frame and across the scroll's top edge).

## 3. Known limits (v1, symmetric with do_save)

- Every level persists (2026-09-30, map_levels.md §4b): the writer addresses records by level
  and load decodes the Avatar's level; changes on other levels were reconciled into the
  template when the party left them. Eggs are still opaque (carried byte-wise).
- Pack stack consumption, gold spent and received items DO persist since 2026-09-30: the file
  is written as a rebuild (§6). What the pooled model cannot say — which companion carries what
  — is written as "the Avatar carries the pack" (companions keep only their readied gear).
- Spellbook known-spells / reagent seeds keep their session state (reagent ITEMS in the
  pack reload fine and are what casting consumes).
- A bag carried in the pack is flattened on load (its contents become loose pack items) and
  written back loose (§6). A companion who JOINS has their records absorbed into the pool at
  once (readied gear to their slots); one who LEAVES keeps their readied gear (written back to
  them, §6) but their carried items stay in the party's pool (2026-10-07).

## 4. Test hook + validation

`LOAD.REQ` byte modes:
- `'1'` (or any other byte): walk 3 turns → do_save → wander off → load_game → print the
  round-trip (`LOAD restore ok/x match/y match/clock match/party/nobjs/gold/ninv/aN weapon/ac`).
  VERIFIED 2026-09-20 on emulated TT and on the stock 4 MB Falcon (identical output):
  position/clock restored exactly; 8354 objects rebuilt from the save; gold 110; pooled pack
  21 stacks; readied fold a1(weapon 43, ac 0) a2(weapon 43, ac 13) — byte-equal to mkworld's
  host-side fold of the same save (independent parser parity).
- `'2'`: PERSISTENCE round-trip (§5) — member 2 takes off head + body, the avatar readies the
  helm, the body armour is dropped beside the party, a REAL owned skiff of the save is boarded
  and sailed 3 tiles; then TWO save→load cycles, each printing `PERSIST load ok / aboard /
  avatar on boat / boat at new pos / boat gone from old / a1 head / a2 head / a2 body / body
  on ground / body in pack`. VERIFIED 2026-09-29 on emulated TT and the stock 4 MB Falcon:
  every line holds in both cycles (helm 3 on the avatar, plate 22 on the ground, skiff at the
  sailed position with the party aboard; the second cycle proves the loaded file became the
  template). Needs the save-derived pack (`make world-svm`) so the party has gear to change.
- `'4'`: inventory REBUILD round trip (§6): consume part of a stackable stack, spend gold,
  receive an item, save → load twice; prints `REBUILD stack qty / gold / dagger / ninv / spells
  match / a2 ac / nobjs`.
- `'3'`: as '2' without the boat, so the party stays put and the written SAVED.000 shows the
  drop when loaded elsewhere. `tools/savecheck.sh build/SAVED.000` (Xvfb; run with
  `env -u WAYLAND_DISPLAY SDL_VIDEODRIVER=x11`) loaded that file in real ScummVM: "Game Loaded",
  full party, no errors — the relocated record in the inventory chunk is accepted (Nuvie's
  loader places every record by its own status + x/y whatever chunk it sits in). NOTE: the
  script now pins `--save-slot=0`; before that fix Nuvie loaded its `latest_save` slot
  instead of the swapped file, so the 2026-09-29 re-run (dropped plate mail visible on the
  throne-room carpet in ScummVM) is the first real proof.

## 5. Write side: what S)ave reconciles (do_save, engine/save.c)

The template save is patched IN PLACE; records are added or removed only by the explicit
insert / delete paths below (which fix the chunk count, links and the trailer), so every status
bit we don't model survives untouched. Steps,
in this order (each later step looks for what an earlier one produced):

0. **Searched out** (not a step of S)ave: done at the search itself). What a search brings out of a
   holder (U6's and SE's search, MD's search md_look.md §3, a body G)otten in SE and MD) lies on the
   holder's tile as a thing of the map, as in the originals: each one's record leaves the holder for
   the map at once (the save template is reconciled first, then the child record found under the
   holder's gets the holder's tile and level, as a broken holder's contents do, combat.md §3b), and
   the thing is a plain changed map object from then on. Until 2026-12-19 the records stayed in the
   holder and only the things taken were written out: after a load what was left lay inside the open
   holder again (MD's east ammunition cache: the steamer trunk's 58 rifle rounds, an elephant gun and
   its rounds). Each record goes before the tile's first one, on top of its holder as in play
   (2026-12-23; objblk.md "Stacks"). Self-tests `search keeps on the map` (MDUSE, SEUSE, PUSH.REQ;
   2 = the record lies under its holder's).
   **Destroyed things** (`WOBJ_DIRTY_DESTROYED`; before the taken items): the record is deleted. A record
   that holds something can't be (its contents would be orphaned: `sav_delete_at` refuses), so what lies
   inside goes first, the deepest first, each found through its holders' records (`rec_locate`). A holder
   still refused, because something taken out of it is written only by the next step, is tried again after
   that step. Until 2026-12-24 they went in list order, a holder mostly before its contents: refused once,
   it was forgotten, and stayed in the save, empty or with a bag inside (combat.md §3d: what a fallen
   companion lost by it). Self-test `make check-u6-body`.
1. **Taken items** (world object dead + dirty): the on-map / in-container record becomes
   carried by the Avatar (loc 0x10, x = owner 1).
2. **Changed map objects** (dirty, alive): frame, position and — for boats — quality are
   written into the record found at its ORIGINAL position. An object that moves (U6's boats and
   pushed things; SE's sliding doors, rolling boulders, the gem set on its stand, the big
   creatures' pieces) registers its record position before it moves (a table of 128), the patch
   re-anchors it, and a load clears the table (positions match the save again). Until 2026-11-30
   SE's movers did not register and the table held 24: an opened SE door came back shut after a
   load (SEUSE self-test `SE door opened keeps its record`). A record is patched in
   place, so it stays in the super-chunk it was first written in: a boat sailed across a chunk
   border is found by its position in any surface chunk when its position's chunk hasn't it
   (2026-11-08: a skiff sailed from Minoc to Stonegate's shore loaded back there after every
   later save, the party left on open water). Moved onto a tile where it now lies on top in play
   (nothing later on the map there), the record then goes before that tile's first record in its
   chunk (objblk.md "Stacks", `sav_raise_onmap`); until 2026-12-14 it kept its place, and after a
   load lay under what was already there (MD's planted seed under its hole; MDUSE self-test `MD
   moved onto a tile on top in the save`).
3. **Readied gear**: every readied record (0x18) owned by a party actor is first demoted to
   carried (0x10); then, per party actor and slot, ONE carried record of that obj_n owned by
   any party actor (own records preferred, single items preferred, a bag's contents accepted)
   is marked readied by that actor (0x18, x = actor). Records readied in the save but not
   live end up carried; items readied from a GET this session are found via step 1.
4. **Dropped items** (`WOBJ_DIRTY_DROPPED`): ONE carried record (readied ones excluded) held by
   an actor whose records the file writer rebuilds from the pack (`g_pooled`, §6) is relocated
   onto the map at the drop tile (loc 0, x/y, the level's z, frame). A thing matches by obj_n,
   quality and count (a record's 0 reads as 1, as the pack reads it); a stack by obj_n alone, and
   it takes the count dropped (low byte, then the quality byte). The holders' other records are
   rebuilt from the live pack by the writer, so a part of a stack, or one of two like things, is
   written once. When no record matches, the object is written as a new record (as step 0b): it
   came into the pack after the template was loaded (given in a conversation, made), or it
   changed after the drop. A holder (a bag, a pack: `is_holder`) is always written new, with
   what it holds appended under it (`rows_to_map`): its old record would bring the contents it
   had at the load along, a second copy of them. The old record and its contents, carried by a
   pack actor, are left out by the writer. The object is then an ordinary on-map record (dirty → STATE), so a
   later GET flips it like any other.
   - **Until 2026-12-13** every matching record moved, each with its own count, and an object no
     record matched was never written. Found by the bot in Martian Dreams: the panel dropped on
     the Hellas cabinet and fastened with the wrench (its quality 1 → 0) was gone from every
     later save, so the dream machine could not be used a second time. The same rule wrote a
     dropped part of a stack with the whole stack's count, one of two like things twice, and a
     bag carried since the load with its contents twice. Tests: check-md-use "save keeps a
     dropped thing changed after", "save drops part of a stack", "save drops a bag's contents
     once" (each fails on the old rule).
5. **Actors**: party positions (aboard a boat: all at the boat), stats, experience; the ridden
   horse (absorbed) or the last dismounted horse gets its position; clock; created-avatar id.
   **The Savage Empire** also writes every other live actor's position (not the dead, already
   written above; the egg-hatched temporaries as §5b says): DOS's
   objlist holds every actor's place, and SE's scripts move people for good (EVENT 175 takes
   the Fabozz head (25) from its cave on level 2 to (997,339) on the surface, converse.md §6c).
   Without it a load put the head back in the cave with its talk flag already set. Found
   2026-12-04 by the bot (se_walkthrough.md, fabozz). U6 writes it too since
   2026-12-25 (its objlist is the whole arrays as well, §5b): a person is where they were,
   on their way or at their place.
   **Martian Dreams** writes the same, since 2026-12-14: its scenes put people out of the world
   for good (md_dream.md §5, "Put … out of the world"); before, a load put Tiffany back from
   (55,61) in the china shop to where the template had her.
   **The creature slots 192-254 (SE and MD)** are written as they stand: a live creature that
   is not temporary (a kept one, its temporary bit 0x20 cleared: MD's minotaur in the china
   shop, MD's scene creatures, SE's helper beast) whole, its object word (kind and frame), HP,
   strength, dexterity, intelligence, experience and level, besides the place, worktype and
   status above. A temporary one is written the same way (§5b); every other slot (one gone) is
   empty, as all three games' start saves have them. DOS's objlist holds every actor, so a kept
   creature survives a load there.
   Until 2026-12-14 the object word was never written: the minotaur made on entering the
   china shop was gone after a load, and the bull rescue could not happen (found by the bot,
   md_walkthrough.md hellasdreams). check-md-use: "save keeps a kept creature", "save keeps a
   moved person", "save frees a gone creature's slot".

Region walked by steps 3-4: the actor-inventory chunk, the eggs chunk and the 64 surface
chunks (`[4, surface_end)`), ~10 k records; container links are chunk-local record indices.
Steps 1, 2 and 4 address a record by LEVEL (surface super-chunk by x/y, or dungeon chunk z-1;
a drop is relocated with the level's z). The same reconcile (`objects_reconcile`) runs before
every level switch, so the template always holds every level's current state.

- **Hull strength / destroyed objects (cannons.md §4, 2026-10-26):** a ship centre's `qty` (hull) is
  written back with its state patch; an object marked DESTROYED (a broken ship's front/back parts)
  has its record DELETED from the template in place before the other passes — chunk count, that
  chunk's in-container links, the buffer tail and the ScummVM trailer offset are fixed and the
  cached objlist offset re-derived. The centre is retyped 412 → 415 through the moved-object path.

- **New records (2026-10-28, usecode_use.md "Created and destroyed objects persist"):** a world
  object created during play that the original keeps (`WOBJ_DIRTY_NEW`: a barrier a lever raised,
  drawbridge pieces, a web, a slain NPC's body, a trap effect) gets a record in the chunk of its level
  and position (step 0b, after the deletions): `sav_insert_onmap` puts it on top of its tile (before
  the tile's first record there, the chunk's later container links moved up one; objblk.md
  "Stacks"), grows the template by 8 bytes, bumps the chunk count and shifts the ScummVM trailer
  offset; a contained new object (the
  trap under its door / chest) is appended as an in-container record linked to its holder's index
  (`sav_insert_child`). Afterwards it is an ordinary record (dirty → STATE). A new object destroyed
  before it was ever written just vanishes (no record to delete).
  A body also pulls the dead actor's inventory records out of the actor-inventory chunk into itself
  (`sav_recontain`, one top-level record at a time — the body's record is re-located after each move
  because the earlier chunk shrank), or, for a blood splat, relocates them onto the tile.
- **Dead actors (2026-10-28):** every actor's objlist status bit 0x10 (0x800 + actor) is written
  from the live dead set; a dead NPC is also parked at (0,0,0) with HP 0 (as the reference does).
  A load skips actors with the bit (`g_adead`), Resurrect clears it. The alcohol count lives at
  objlist 0x1c17 (usecode_use.md Food / drink).
- **Worktype byte (usecode_vm.md §6b, 2026-10-26):** S)ave writes every scheduled or forced NPC's
  CURRENT worktype into objlist 0x11f1; a load re-applies a saved combat / flee code that differs
  from the schedule's (a guard sent after the party stays after it).

## 5b. The temporaries: a save keeps them, as DOS (SE and MD 2026-12-19, U6 2026-12-25)

**DOS.** Martian Dreams' save (0x2303e, called from 0x13c1a) first sets the egg window's
corner (DS:0x133e-0x1342) to -1, then unloads and reloads the areas in memory (0x1eb2a: each loaded
surface chunk through 0x1df12, a dungeon level through 0x1e727, then 0x1e8e1 at the party): that
writes every object of those areas to its chunk file as it is, the temporary ones (status 0x20)
too, and the eggs with their hatched bit (0x40). It runs no temporaries clear (0x1caad). Then it
writes the objlist as the whole arrays in memory, unfiltered (objlist 0x000 = the object flags
DS:0x3266, 0x100 the places, 0x400 the object words, 0x600 = DS:0x54ba each actor's quantity and
quality, 0x800 the status, …), so a hatched creature is saved in its slot: kind, place, stats,
worktype, its flags (0x20 temporary, 0x02 hidden, 0x80 wild) and its quality (a tentacle's maw,
md_ai.md §9a; a rockworm's base or head). Its things are actor-inventory records held by it. The
restore (0x22796 → 0x22831) reads it all back and runs no clear either; the corner is -1 again,
so the next turn's window unloads only what is 20 tiles or more from its centre (md_eggs.md §2).
The Savage Empire's save (0x65b7) is the same: corner -1, the areas unloaded and reloaded
(0xa5d:0x32cc), the objlist arrays written whole. So in both games a save made after Raxachk's
maw hatched has the maw after a restore, with its egg still marked hatched.

**Ultima VI** (GAME.EXE 4.5) does the same. Its save (0x4edf) sets the window's corner
(DS:0x5da-0x5de) to -1 and calls 0xc88a, which writes the loaded areas out (0xbd48 for each of the
four surface chunks, 0xc473 for a dungeon level) and loads them again (0xc636, with nothing loaded,
so its call of the temporaries clear 0xae6a is passed over). Those writers take every object on the
map of the area, whatever its status, with what it holds (0xba62). Then the objlist is written as
the whole arrays: 0x000 the object flags (DS:0xa0ab), 0x100 the places, 0x400 the object words,
0x800 the status, and so on for all 256 actors. The restore (0x49d7, 0x4a6a) reads them back and
clears nothing; the corner is -1, so the next window step (0x8152) drops only what is outside
the window (eggs.md §7b) and scans for eggs as a step does, not as a teleport. So the creatures
that hatched, their things, the bodies they left and the spells' fields are all there after a
restore. Until 2026-12-25 the engine's U6 dropped them: the opening's gargoyles were gone after a
save and a load.

**The engine** (until 2026-12-19 it emptied every temporary slot and wrote no runtime object, while
the egg kept its hatched bit: a save between event 110 and the maw's death lost the maw for good,
md_walkthrough.md raxachk). Now, in all three games:
- **Creatures** (slots 192-254, U6 224-255, `g_temp`): written whole like a kept one (§5 step 5), objlist
  0x000 bit 0x20 set, 0x02 for hidden, 0x80 for wild; MD also its quantity and quality (0x600 /
  0x601 + 2 × slot: `g_md_rwq`, `g_md_link`). A kept creature's bit 0x20 is cleared.
- **What a creature carries** (its kit): records held by it in the actor-inventory chunk, readied
  (0x18) or carried (0x10), status 0x21.
- **Temporary things on the map** (runtime objects, `is_temp_obj`): a record each in its chunk on
  the party's level, status 0x20 plus 0x01 when free to take (MD: plus its hidden bit 0x02).
- These are written into the FILE only (`sav_write_rebuilt_more`, §6), never into the template:
  in play a temporary has no record, as before.
- **The load** (`temps_take`, `sav_take_temps`): from the file as it is read (the new template, or
  its own copy when it is too big for the template's buffer), every slot 192-254 with a kind, bit
  0x20 and not dead is a temporary, its flags, worktype and MD quantity/quality kept aside; every record held by one, and every
  record on the map with status 0x20, comes out of the template (with what lies inside it). At the
  end of the load (after a dream is resumed: md_dream.md §1), on the level the party ends on, each
  such creature is temporary again with its hidden and wild bits, worktype (also as the one it goes
  back to), MD's quantity and quality and its things (readied ones readied again); each such thing
  on the map is a runtime object again with its quantity and status. Ones on another level are
  dropped (DOS's saves hold none: its unload takes them).
- **Not yet**: MD's dream teleporters (461) made in play are still not written: the new game's 16
  are records with status 0x20 that every load must keep, and a runtime one carries its status in
  a side table (md_dream.md §5); SE's orchids (root 292, heads 282, stalks) are not written, as
  where DOS keeps a head's root is not yet read; SE's bulb eggs made in play (se_eggs.md §2) are
  not written. DOS's "original worktype" array is
  not yet found: a loaded one goes back to the worktype it was saved with.
- **What a temporary thing holds** (since 2026-12-25; before, a body was saved empty): a record in
  the same chunk after its holder's, status 0x08 with a link to it, 0x20 when it is temporary itself.
  Something the party put into it has no 0x20: it is the party's. While its holder lives it has no
  record in the template (`in_temp_holder`); when the holder goes it is put on the ground there
  (eggs.md §7b). A carried chest's contents (U6's hatchlings) hang under the chest's record in chunk 0.
- **U6's fields** (317-320, the engine's own list): a record each, status 0x21, back into the list at
  the load. The moons' gates (85) are not written; the engine raises them again (moongates.md §2).

Self-tests: check-md-use `save keeps a hatched one hatched`, `save keeps a hidden maw`, `save keeps
a tentacle linked`, `save keeps a hatched thing`, `save forgets the gone ones`; check-se-use `save
keeps a hatched man and his kit`; `make check-u6-temps` (LOAD.REQ '5'): the opening's gargoyles with a
chest of gold and a dozen daggers, one of them unseen, a body with a chest of gold and the party's axe
in it, a field and a person, twice through a save.

## 6. The written file: a streaming rebuild (2026-09-30)

In-place patching (§5) keeps the in-memory template consistent as the object store of every
level (map_levels.md §4b), but it cannot add or remove records — so the FILE is written as a
rebuild (`sav_write_rebuilt`, engine/save.c), streamed through a 2 KB buffer with no allocation:

- header copied; then every chunk (inventory, eggs, 64 surface, 5 dungeon) copied record by
  record MINUS every record held by a POOLED actor (`g_pooled`: the party members whose
  inventories the live model absorbed — carried/readied by them, or contained in something
  they carry, chunk-local links followed), counts and links re-indexed;
- the actor-inventory chunk then gets the party's inventory FROM THE LIVE MODEL
  (`build_party_records`): each pooled actor's readied items (0x19, owner = member — a former
  member who left keeps theirs this way), the pooled pack
  carried by the Avatar (0x11; a stackable type — pack section U6W5, objblk.md §2 — as one
  qty16 record, a non-stackable stack as up to 8 single records), the gold as one coins record
  (obj 88, qty16), the spellbook (57) with one spell record (58, quality = spell number) per
  known spell as its contents;
- objlist copied; a ScummVM trailer copied with its header offset shifted by the growth.

The template itself is allocated with 16 KB of headroom so an in-game load can adopt a larger
rebuilt file as the new template. At boot the party's pack is likewise absorbed from the
template's inventory chunk (`pool_from_inventory`), so a fresh game carries its real starting
items (reagent/spellbook seeds only top up what is missing).

VERIFIED 2026-09-30: `LOAD.REQ '4'` (consume 3 of a 14-stack, spend 25 gold, receive a dagger,
save → load, twice) on emulated TT and the stock 4 MB Falcon: 11 / 85 / 1, known spells and
readied AC intact, 8343 surface objects; a rebuilt file (183 inventory records = 96 NPC
records kept + the party's) loads in real ScummVM with the earlier dropped plate mail still
on the carpet.

2026-11-27: mode `'4'` also turns the party's order round (the Avatar stays first) before saving and checks
`REBUILD party order=1` after each load: the order comes back from the list at 0xfe0 (formats/objlist.md §1),
which the save now writes for U6 too. Passes both cycles on the stock 4 MB Falcon. (Its "spend 25 gold" takes from
the Avatar's own pack, and in today's template Shamino carries the gold, so that step spends nothing.)

## Status
VERIFIED (v1 scope above; §5 write-back added 2026-09-29; §6 rebuild 2026-09-30; new records / the dead
flag / alcohol 2026-10-28 — PERSIST.REQ 1-5 on TT + 4 MB Falcon, ScummVM cross-loads of a save holding a
body with contents, an open drawbridge and webs; usecode_use.md "Created and destroyed objects persist").
