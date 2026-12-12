# Rules: Martian Dreams' S)ave (its refusals)

Games: Martian Dreams only.
Implemented by: render/gamedemo.c (g_md_kill, md_kill_mark, md_save_refusal, save_refusal; the S)ave and Ctrl-S keys)
Tracked in: /docs/INDEX.md  ·  Milestone: MD item 13k

> Provenance
> - Derived from : READING the user's own DOS Martian Dreams GAME.EXE (md.bin): the S)ave command's case in the
>                  command switch (0x1447f-0x14521), the death routine's story part (0x9700-0x97a3; md_combat.md
>                  §3j), the restore routine 2238:0x416 (0x22796) and its callers (0x14504, 0x1455b, 0x1519e).
> - References   : none (DOS code only).
> - Tools        : objdump -mi8086 over md.bin; the strings of segment 0x2bb4.
> - Validated by  : `make check-md-use` (`MD save refused needed`, `MD save refused historical`, `MD save refused
>                  combat`, `MD save load clears`). NOT YET compared with DOS running.
> - Confidence   : confirmed for the order and the words (read in the code); the actor sets read in the code.
> - Last updated : 2026-12-11

## 1. The flag (DS:0xf15)
A death (md_combat.md §3j) sets it:
- **1, a needed figure:** actors 54 and 59 (actors 51-62 turn on the party), 18 and 26 (`You have killed someone
  whose help you need to win the game!` at once), and 32 (no words).
- **2, a historical figure:** actors 10-17, 19-25, 27, 28, 34-52, 55-58, 61, 62, 66 and 70.

It is 0 when the program starts, and the restore routine (0x22796) clears it: any load (Continue Game, a restore,
the reload DOS does straight after a save). It is not in the save.

## 2. S)ave
In order:
1. The flag 1: `You have killed someone whose help you need to win the game!` and nothing more.
2. The flag 2: `One of the important historical figures you were here to rescue is dead!` and nothing more.
3. Combat mode on (DS:0x16a4): `Not while in combat mode!`.
4. `Save game? ` and the Y/N answer; Y saves (2238:0xcbe), then reloads (2238:0x416).

A restore is never refused by the flag (its own case, 0x14524).

**Ours:** the refusals 1-3, then the 8-slot page in place of step 4 (deviations.md, the save slots: the user's
addition). Ctrl-S, our second key for the page, refuses the same; Ctrl-R (the restore page) is not refused. A load clears the flag (load_game).
