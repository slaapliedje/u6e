# Rules: Savage Empire's S)ave (its refusals)

Games: Savage Empire only.
Implemented by: render/gamedemo.c (save_refusal; the S)ave and Ctrl-S keys)
Tracked in: /docs/INDEX.md  ·  Milestone: SE item 5

> Provenance
> - Derived from : READING the user's own DOS Savage Empire GAME.EXE (se.bin): the S)ave command's case in the
>                  command switch (0x55e6-0x5611) and the shared refusal at 0x522a.
> - References   : none (DOS code only).
> - Tools        : objdump -mi8086 over se.bin; the strings of segment 0x2f65.
> - Validated by  : `make check-se-use` (`SE save refused raft`, `SE save refused combat`). NOT YET compared with
>                  DOS running.
> - Confidence   : confirmed for the order and the words (read in the code).
> - Last updated : 2026-12-11

## S)ave
In order:
1. **Aboard the raft** (the acting slot DS:0x27f2 equal to the party count DS:-0x630a, which only boarding the raft
   makes: se_use.md, the raft): `Not while aboard ship!`.
2. Combat mode on (DS:0x2860): `Not in combat mode!`.
3. `Save game? ` and the Y/N answer.

**Ours:** the refusals 1 and 2 (aboard = the raft as the party's vehicle, 237), then the 8-slot page in place of
step 3 (deviations.md, the save slots: the user's addition). Ctrl-S, our second key for the page, refuses the same;
Ctrl-R (the restore page) is not refused.

U6's S)ave has neither refusal (GAME.EXE 0x430e: it only does nothing once the endgame's flag DS:0x33d is set, by
which time our game has ended), so U6 saves aboard a ship and in combat, as ours does.
