# Known deviations from the reference (U6)

Games: Ultima VI. The rules follow the DOS release (GAME.EXE 4.5), decided 2026-11-04. From 2026-11-05 the aim is that this
register is empty. What's left is listed by why it's left.

> Provenance
> - Derived from: reading GAME.EXE 4.5. The rule specs listed name the routines read.
> - Last updated: 2027-01-01 (the dice start from the clock, as in DOS: combat.md §9); 2026-12-30 (that list built: opening, ending, pointers); 2026-12-27 (what DOS shows beside ours: a list to build); 2026-11-21 (the Jaguar pad, an addition); 2026-11-18 (the pack pickers removed, as DOS); 2026-11-08 (the user keeps the foes' "casts" line as an addition); 2026-11-07 (conversation page waits found and built; the user fixes both DOS faults; stat limits settled); 2026-11-05 (turn order and worktypes, carried containers, deaths, spells, rest, M)ove, lighting; the user kept the additions and accepted the machine rows; the three open questions settled in DOS; the cast effect found and built)

## Found, not yet built
**Seen in DOS side by side, 2026-12-27** (U.EXE and GAME.EXE under DOSBox-X, 320x200, 256 colours): all of it is as in DOS now. What acts was
fixed the same day (the menu's keys, Esc in the introduction, combat from the first turn, the end of a talk, the words at a death), the main
screen on 2026-12-29 (u6_screen.md), the opening program on 2026-12-30 (u6_front_end.md: title, captions, introduction, creation, transfer, the
gargoyles' scene) and the ending (design/ending.md), and with them the ten pointers (u6_screen.md §7). On the TT every page that stands still has DOS's pixels. What is left:

| What DOS shows | Ours |
|---|---|
| The pointer is cut off at the screen's edges | in the game it is moved in, to stand whole on the screen (the front end cuts it) |
| Transfer a Character has a button for each of A to K | one for each drive there is |
| The gate's rings turn in the gargoyles' scene and in the ending | they stand still on 16 colours (an ST, a 68000 Amiga); the introduction's gate turns there too |

(The pack pickers, found 2026-11-18, were removed the same day at the user's call: a carried thing is picked in the
inventory display, as DOS; equipment.md §5.)

(The conversation page waits, found 2026-11-07, are built: converse.md §6d.) The foes' charge roll was read in DOS
2026-11-07 (weapon pick at image 0x1dcb7: each readied charge or spellbook, 1 in 4 with no storm, then
rand(0..spell) < 16): it matches combat.md §7b.

## Fixed by the user's choice (2026-11-07): DOS's own faults we don't copy
| Difference | Where | DOS's fault |
|---|---|---|
| Help or the Avatar's death aboard a vessel leaves the vessel behind | combat.md §3d | DOS leaves the Avatar's figure a ship in the castle |
| The time taken in the congratulations counts 28 days to a month and 12 months to a year | design/ending.md §4 | DOS borrows 13 months, and no days at all, so an early day of the month prints rubbish |
| The Covetous switch (quality 113) finds its doorway of quality 0 | usecode_use.md (Levers) | DOS has no such rule, so its data can't open that door, and the way is blocked |

## Kept by the user's choice (2026-11-05): things added to the original
| Addition | Where |
|---|---|
| 8 save slots with two older copies each, and a slot page on S)ave and Ctrl-R. The original keeps one save and asks "Save game?" | save_load.md §2b |
| Transfer a Character looks on any drive and in the game's folder, for a DOS or ST save | transfer_saves.md §5 |
| Transfer decodes ST Ultima IV's BCD numbers, which the ST original misreads | transfer_saves.md §1 |
| Create and Transfer don't refuse a game in progress | transfer_saves.md §4 |
| The DOS sound effects are a setting (Ctrl-X, on by default); the ST original has none | sound_effects.md |
| A foe's spell prints "<creature> casts <spell>."; GAME.EXE shows only the effect (kept 2026-11-08) | combat.md §7b |
| A Jaguar pad plays beside the keyboard on a 1040 STE or a Falcon (asked for by the user, 2026-11-21) | design/jagpad.md |

## The machine (accepted by the user, 2026-11-05)
| Difference | Where |
|---|---|
| Sound effects play on the YM at 200 Hz, where DOS drives the speaker faster; nobody has heard them yet | sound_effects.md |
| The view dissolve takes about 0.6 s on a TT and 3 s on an 8 MHz ST, drawn in steps on TT and Falcon; DOS runs it at CPU speed | moongates.md §6 |
| Schedule walkers re-use a route of up to 16 steps, as DOS keeps its stored path, but found by our own search | design/performance.md |
| No memory for a level leaves the party where it stood; DOS can't fail there | moongates.md §5 |
| The cast effect's two sweeps vary the speaker's duty; the YM can't, so u6e plays the pitch with the volume following the duty (added 2026-11-05, after the user accepted the machine rows) | magic_skills.md §12 |

## Settled in DOS (2026-11-05, DOSBox-X, the GOG copy)
- The far cranks work their own bridge (DOS holds only the superchunks round the party); u6e now finds the bridge the same way.
- The mealtime lasts 3 s from `Mealtime!`, a member every 4 ticks; u6e now paces it so.
- X-ray holds 5.48 s (100 ticks), then `Done`; u6e now holds it so, and potions print nothing else, as in DOS.
- (2026-11-07, read in GAME.EXE while reading Savage Empire's) Conversation stat changes: DOS caps STR, DEX and INT at 30 and EXP at 9999, compared unsigned; u6e capped at 255 and floored at 0. Now as DOS (usecode_vm.md §6c).
- (2026-11-07, found by the bot, seen in DOSBox-X) The eight walking directions: DOS walks the diagonals
  (Home PgUp End PgDn; the keypad); u6e had only the arrows. A diagonal step between two blocked tiles is
  refused. A big object blocks on all its cells, not only its anchor. Alt+letter (A C T L G D M U R B)
  sets that command as the default. G)et, U)se and M)ove act at once on a direction key (their cursor doesn't
  walk). A thing may not be pushed onto the leader's own tile (`Blocked`, seen in DOS), as ours already had.
  A mouse alone (Sherry in solo mode) goes through mouse holes; u6e walked every leader as the Avatar.
  All now as DOS (movement_turns.md §4, tileflag.md, usecode_use.md).
- The cast effect, found while timing X-ray, is built: the rattle, the view XORed with 0x0D while two sweeps play, for the sixteen spells DOS gives it (magic_skills.md §12).
