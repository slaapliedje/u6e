# Rules: Martian Dreams D)rop and what a container takes

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin): D)rop 0x5bfe; the tests it calls:
>                  0x5b65 (a tile that swallows), 0x5913 (a surface), 0x5ac5 (can stand there), 0x485a (a
>                  container takes a thing), the lists 0xd60 (containers), 0xd7e (breakable), 0xe5c.
> - References   : se_move.md (Savage Empire's, the same codebase)
> - Tools        : objdump (8086), the RE workspace's mdread.py / twin.py; tools/objsurvey (names)
> - Validated by : `make check-md-use` (MD drop ... wants)
> - Confidence   : probable (read, not yet watched in DOS)
> - Last updated : 2026-12-07

Implemented in render/gamedemo.c (`md_drop_ok`, `md_dropped`, `md_store`, `md_takes`, `objs_md`).

## 1. D)rop (0x5bfe)

1. Not carried (in a pack or readied), or the container being shown: `nothing!`. Else its name and a new line.
2. Radium (448, 449) burns the leader as G)et does (md_look.md §5.5): `OUCH. It is very hot.`, poisoned.
3. A readied thing other than a lit light comes off first (0x2213d may refuse, and then nothing more happens). A
   counted thing asks how many (as SE).
4. `Location: `; anything but a place: `nowhere.`
5. An actor on the place: `That is not possible.` Out of the line of sight (range 8): `Blocked!`
6. **A tile that swallows** (0x5b65: map tile flags 1 with bits 0x01 and 0x02, deep water, and nothing on it
   whose tile has flag 0x02 or 0x04): the thing flies there and is gone (the plank, 395, is not swallowed but
   placed); a sound by the ground it fell into.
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
    - a container there that takes it (§2): into it;
    - else it lies there (a counted thing joins its kind's stack).

## 2. What a container takes (0x485a)

A thing (not an actor) goes into a container on the map when the container holds fewer than 16 things and:
the chunk of ice into an empty bucket in frame 0; or the container is on the list (md_look.md §3), in frame 0,
not a body (341), and the thing is not itself a container (and not an unlit light in a frame above 0).

## 3. Slips and open questions

- The radium burns when the leader drops it in DOS before `Location: ` is asked; the engine burns it when it
  lands (same effect, the words come later).
- Not built: the devil pod bursting (with md_combat.md §3); the sound of a swallowed thing; 0x2213d's refusal to
  take a readied thing off.
- The carried containers that take pack things (the engine's holder list): backpack, large sack, small pouch,
  brass chest, obsidian box, steamer trunk, carpet bag, lead box, bag. The pack side of M)ove in MD is not yet
  read; this list is an engine choice until it is.

## 4. Test hook

`make check-md-use`: `MD drop bucket takes ice`, `MD drop ice fills the bucket`, `MD drop no pack in a pack`.

## Status

IN PROGRESS: read; built; not yet watched in DOS.
