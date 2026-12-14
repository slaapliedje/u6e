# Rules: Martian Dreams D)rop, M)ove and what a container takes

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin): D)rop 0x5bfe, M)ove 0x6e45 (its push
>                  check 0x6aec, the strength test 0x4814); the tests it calls:
>                  0x5b65 (a tile that swallows), 0x5913 (a surface), 0x5ac5 (can stand there), 0x485a (a
>                  container takes a thing), the lists 0xd60 (containers), 0xd7e (breakable), 0xe5c.
> - References   : se_move.md (Savage Empire's, the same codebase)
> - Tools        : objdump (8086), the RE workspace's mdread.py / twin.py; tools/objsurvey (names)
> - Validated by : `make check-md-use` (MD drop ... wants)
> - Confidence   : probable (read, not yet watched in DOS)
> - Last updated : 2026-12-13 (the crosshair on the leader picks the leader)

Implemented in render/gamedemo.c (`md_drop_ok`, `md_dropped`, `md_store`, `md_takes`, `objs_md`, `md_push_select`,
`md_push_to`, `md_move_to`, `md_move_into`).

## 1. D)rop (0x5bfe)

1. Not carried (in a pack or readied), or the container being shown: `nothing!`. Else its name and a new line.
2. Radium (448, 449) burns the leader as G)et does (md_look.md §5.5): `OUCH. It is very hot.`, poisoned.
3. A readied thing other than a lit light comes off first (0x2213d may refuse, and then nothing more happens). A
   counted thing asks how many (as SE).
4. `Location: `; anything but a place: `nowhere.`
5. An actor on the place: `That is not possible.` Out of the line of sight (range 8): `Blocked!`
6. **A tile that swallows** (0x5b65: map tile flags 1 with bits 0x01 and 0x02, deep water, and nothing on it
   whose tile has flag 0x02 or 0x04): the thing flies there and is gone (the plank, 395, is not swallowed but
   placed); a sound by the ground it fell into: the splash for a working canal or a water tile 1-4 with the canals'
   water, else the crash (md_sound_effects.md §4).
7. Else the place must be one it can stand on (0x5ac5), a surface (0x5913: a thing there whose tile has flag
   0x02), or a container there that takes it (§2); else `That is not possible.` The tracking motor (314) and
   the tiffany lens (206) must go onto a surface: else `The <name> cannot be dropped on the ground.`
8. The member pays 3 movement points; the thing flies there.
9. **Thrown more than a tile** (and past the far-reaching power's reach, md_look.md §5.1), the breakable list
   (DS:0xd7e, one entry: 307 devil pod): the pod lands and bursts there (0x9a74, md_combat.md §3, not yet read).
   The code for other broken things (`It broke!`) is never reached in MD: its list holds only the pod.
10. Where it lands:
    - a chunk of ice (256) onto an empty bucket (160) in frame 0: the ice is gone and the bucket shows frame 2
      (a bucket of water);
    - a container there that takes it (§2) and is not a hole (257; 0x6275): into it. A thing dropped onto a hole
      lies on its tile, above the hole, as with M)ove: that is how a seed is planted (rule 15, md_use.md §3ab).
      (Found by the bot: the engine put the seed inside the hole, and burying then found no seed.)
    - else it lies there (a counted thing joins its kind's stack).

## 2. What a container takes (0x485a)

A thing (not an actor) goes into a container on the map when the container holds fewer than 16 things and:
the chunk of ice into an empty bucket in frame 0; or the container is on the list (md_look.md §3), in frame 0,
not a body (341), and the thing is not itself a container (and not an unlit light in a frame above 0).

## 3. M)ove (0x6e45)

The words differ from SE's: the target is asked with `Where? ` (SE: `To `), and the refusals read `Nobody.`,
`Yourself`, `An item can't be placed inside itself!`, `It's already full.`

### 3a. A thing on the map
1. Nothing: `nothing!`. Else its name and a new line. Out of reach (beside the leader, or the far-reaching
   power's reach, md_look.md §5.1): `Out of range!`
2. Radium burns as G)et (md_look.md §5.5). The switch bar (411) and the panel (458) not loose (quality even):
   `It is fastened securely.`
3. `Where? ` and a direction; anything else `nowhere.`; a direction prints its name and `.`
4. Weight 0, not on the light-things list (md_look.md §5.2): `That is not possible.`
5. **An actor:** `Failed.` when it is the leader, when it lies (frame & 3 = 3) and is not a body (341), or when
   the strength test fails (a roll of 1-30 below ((its strength / 2 + 30) - the leader's strength) / 2, as SE).
6. The leader pays 5.
7. The tile it goes to swallows (§1.6): a thing is gone (the plank stays); an actor `Failed.`
8. The tracking motor and the lens onto no surface: `The <name> cannot be moved onto the ground.`
9. Ice onto an empty bucket: the bucket of water (§1.10). A container there that takes it (§2), the weight not
   255, and not a hole (257, which lets the thing onto its tile): into it.
10. Else the push check (0x6aec): `Blocked!`, or for the rail car (410) pushed across its track
    `It won't go in that direction!` (the push check's 2: the rail car across its track or off it diagonally, the
    wheelbarrow and object 441 diagonally; md_vehicles.md §1); else it moves (a rail car landing in a canal: §3 there).

### 3b. A thing in a pack
1. Radium burns (as above). A readied thing comes off first (0x2213d may refuse).
2. The owner not here: `That person isn't here!` A counted thing asks how many.
3. `Where? ` and the crosshair; nothing: `Nobody.`; a thing on the map out of reach: `Out of range!` The
   crosshair starts on the leader, and there it picks the leader (a companion's thing goes to the Avatar; SE's too).
4. **An actor:** the owner itself: `Yourself` (5 points). Else its name and `.`: not here `That person isn't
   here!`; not in the party `Only within the party!`; its strength × 20 below what it carries and the thing,
   or 16 things carried: `<name> is carrying too much already.` Else the thing goes to it (a lit light is
   readied by it). 5 points.
5. **Another thing:** not carried: `Nobody.` Else, after the container's name and two new lines:
   - the two not carried by the same one: `That container belongs to someone else!`;
   - readied: `You have to unready it first.`; the container itself: `An item can't be placed inside itself!`;
   - the thing in it: `out of <container>`: up a level (to its holder, `You are carrying too much already.`
     when that one has 16 things);
   - else `into <container>`: 16 things there `It's already full.`; it doesn't take it (§2) `You can't do
     that!`; the ice into an empty bucket makes the bucket of water. 5 points.

## 4. Slips and open questions

- The radium burns when the leader drops it in DOS before `Location: ` is asked; the engine burns it when it
  lands (same effect, the words come later).
- Not built: the devil pod bursting (with md_combat.md §3); the sound of a swallowed thing; 0x2213d's refusal to
  take a readied thing off.
- A pack container takes what §2 allows (any container on the list); the engine's holder list (backpack, large
  sack, small pouch, brass chest, obsidian box, steamer trunk, carpet bag, lead box, bag) only decides which
  rows show as bags in the pack.
- Not built: a lit light handed over readied. (The rail car's push: built 2026-12-11, md_vehicles.md.) (The far-reaching power: built 2026-12-09, md_combat.md §5a.)
- The strength used is plain strength until MD's effective strength (md_combat.md) is built.

## 5. Test hook

`make check-md-use`: `MD drop bucket takes ice`, `MD drop ice fills the bucket`, `MD drop no pack in a pack`, `MD move fastened`, `MD move motor needs a surface`, `MD move prompt`.

## Status

IN PROGRESS: read; built; not yet watched in DOS.
