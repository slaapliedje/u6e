# Known deviations from the reference (Martian Dreams)

Games: Martian Dreams. Its rules follow its DOS GAME.EXE, read as U6's and SE's were
(design/se_md_checklist.md). Like SE's register (se_deviations.md), it is meant to end up empty but for the
user's choices.

> Provenance
> - Derived from: reading MD's GAME.EXE. The rule specs named in each row cite the routines read.
> - Validated by: `make check-md-use` checks each fix below.
> - Last updated: 2026-12-15

## Fixed by the user's rule (dos-slips-intent, 2026-11-12): DOS's own slips we don't copy

Where DOS's code plainly can't do what it was written to do, the engine does what it was meant to do. Each
row says what DOS does; the engine's `g_dos_slips` setting (not yet offered to the player) puts DOS's way
back at each slip's site.

| # | Difference | Where | What DOS does |
|---|---|---|---|
| 1 | A door's opening lever needs the power for that door (`the lever seems stuck.`) | md_use.md §3u kind 2 | Tests the kind of the last object its search looked at (the list's last), not the door's: the test almost never refuses |
| 2 | The surface power lever's refusal has a space between `underground` and `power` | md_use.md §3u kind 20 | Prints the two parts with nothing between them |
| 3 | Water poured on bare ground says only `The <ground> is all wet.` | md_use.md §3ae | Lacks the jump past the things' rules, so it goes on with thing -1: a second `The <name> is all wet.` naming whatever word lies before the object table (not reproducible: the engine's slip branch is this line only) |
| 4 | An empty bucket used on the fountain 274 fills it | md_use.md §3ae | Tests for an empty bucket before the fountain, so only a bucket already holding water is "filled"; an empty one says `There is nothing in the bucket.` |
| 5 | A lens or motor offered to the wrong part of the lens holder finds the right part in the 3x3 around the chosen one | md_use.md §3ai | Overwrites the chosen holder with -1 before reading its place, so it searches around whatever word lies before the position table: practically always `You cannot install it there.` |
| 6 | `Radium has already been installed.` when the power unit's frame is already past 0 | md_use.md §3aj | Tests a local word the routine never sets (-0xa): whatever the stack held, so a second block can be installed, raising the frame again |
| 7 | Aligning the lenses at night waits until the coming 05:00 | md_use.md §3ak | Waits (28 - hour) x 60 + 60 - minute minutes, which from midnight to 05:00 runs to 05:00 of the next day, a day too long (the engine takes the wait modulo a day) |
| 8 | The healing elixir aimed at the leader heals actor 1 | md_use.md §3am | Heals only on the picker's 0, the crosshair never moved off the leader; moved away and back it gives actor 1 and the elixir does nothing (L)ook takes both as `Yourself`). The engine's picker does not record whether the crosshair moved, so the DOS branch is not kept |
| 9 | A trap (463) hurts only one with 2 hit points or more, so it never kills | md_combat.md §6 | Tests actor 0's hit points (the dream self, 200 at the start), not the one standing: at 1 hit point the roll of 1 to (hit points less 2) runs 1-65535 and kills |
| 10 | The M60's broken crystal lands one tile beyond the wall it broke | md_combat.md §3l | Takes its y from the crosshair, not from the wall: shooting along a column at something behind a wall, the crystal lands beyond the aim |
| 11 | `<name> feels better.` after the rest names the member who was cured | md_rest.md §9 | Indexes the party's name table by the member's actor number, not its place in the party: another member's name, or a blank, or whatever lies past the table |
| 12 | A member at level 8 dreams no more | md_rest.md §8 | With 32 767 experience or more it levels again, comparing with the word past its table (whatever the stack holds), up to level 9 and beyond |
| 13 | The Origin opening runs at a steady pace: a step every 73 ms | design/md_front_end.md §5f | Draws a step a frame with one retrace's wait, so its pace is the machine's. The same code as SE's opening, whose slip 30 the user confirmed (2026-11-27); MD's speed step k (§5e) only lets a slow machine skip steps |
| 14 | An egg of quality 100 or more hatches once actor 70's talk flag 0x08 is set, in the period its tens digit names | md_eggs.md §3 | Tests the flag, then reads the period as quality / 10 (10 or more), which no period matches: the 23 such eggs of the new game never hatch |
| 15 | No `monster <n> (0x<n>) unplaced.` | md_eggs.md §3 | Prints that programmer's line for each creature that finds no tile while the counter set by level 3's way q 3 runs (up to 6) |
| 16 | A creature fighting at range steps directly away from a foe within 2 | md_ai.md §4 | Walks to the tile whose coordinates are the difference of the two positions (`(x - fx, y - fy)`), not the tile opposite the foe; SE's code is the same (se_deviations.md slip 32) |
| 17 | A roaming creature (worktypes 0xa, 0xb) walks 10 tiles one way along an axis | md_ai.md §7 | Sets that coordinate to 10 (or 1014) instead of adding 10 to it: the sum and its test read as one expression. SE adds 10 |
| 18 | Stoking without the repaired belt leaves the furnace lit | md_ai.md §11d | After the coal lever's routine, sets the furnace's frame to the frame of the thing four places on in the object list (its index ORed with 4; the event 0x552cd ORs the frame) |
| 19 | A diagonal push to the north-west may go when the tile west or the tile north of the thing is free | md_vehicles.md §1b | Reads the second tile from past the end of its x table: (x - 1, y - 23) instead of the tile north |
| 20 | A rail car pushed into an empty canal sinks (`Splash!!`, the canals full) or crashes into the drained canal bed (`Crash!!`, a smashed rail car) | md_vehicles.md §3 | Asks what lies on the tile after putting the car there, finds the car itself, and does nothing: the car stands in the water |
| 21 | Waking after the leader's fall, each member keeps three quarters of its experience | md_combat.md §3m | Reckons experience × 3 in 16 bits: from 21 846 on most of it is lost (30 000 leaves 6 116) |
| 22 | The panel fastened into a cabinet of quality 4 sets actor 116's talk flag 0x08 (and, with 116's 0x01, actor 96's 0x04), as the two other repairs set 116's 0x04 and 0x10 | md_use.md §3x | The panel fastened into its cabinet never sets actor 116's flag 0x08 (nor 96's 0x04): the cabinet's quality is tested after it was replaced by the panel's |
| 23 | After the cable shocks the Avatar and actor 2 speaks, actor 2's talk flag 0x04 is cleared again, its other flags kept | md_use.md §3z | After the cable shocks the Avatar and actor 2 speaks, actor 2 keeps only its talk flag 0x04 (`and 4`), losing every other |
| 24 | The M60 fires at any aim within range: at an open target the bullets fly and hit the actor there | md_combat.md §3l | The M60 fires only when something stands between it and the aim: at an open target nothing happens (a wall at the aim still breaks) |
| 25 | A paralysed member's HP shows in palette 13 | md_screen.md §4 | A paralysed member's HP is never coloured: the colour routine sets palette 13 for paralysis first, then every later branch (poisoned, freezing, under 10 HP, gasping, flag 0x80, otherwise black) overwrites it |
| 26 | A looped effect (the ambient sound of a furnace, a steam leak, a power cable...) repeats its record until it is stopped | md_sound_effects.md §2 | Builds the looped copy of the record (flag 0x08 added) on the play call's stack and hands the effect engine a pointer to it; the engine reads its flags and length again at every step, after the call has returned and the stack has been reused, so the loop runs on whatever is written there later. No DOS branch is kept: what it does depends on unrelated stack contents |
| 27 | A steam jet (464) of period 0 fires 1 time in its count, one of a period above 0 every period + 1 calls | md_power.md §2g | Tests the whole quantity byte instead of its count: both jets fire every turn |
| 28 | Dropping an unlit light (109, 111, 113, 115, 117) in a frame above 0 runs the time routine with no minutes | md_rest.md §10 | Compares the dropped thing's number, not its kind, with the unlit lights, so it almost never runs |
| 29 | After Sherman's talk for the metal woman, the member in solo mode before it is in solo mode again | md_use.md §3ak | Puts back the solo member's slot number: when Sherman's slot came before it, the next member (or none) is put in solo mode |
| 30 | A burning pile of rubles hurts creature kind 343 ("yourself") like the others | md_use.md §3i | Spares it: its creature lookup takes index 0, the table's first kind, for "none" |
| 31 | A burnt-down torch, candle or candelabra says `The lit torch went out.` | md_use.md §3f | Prints `lit torch went out.`: the name with no article or capital (the lamps' line has `The`) |

## Not yet as DOS (to build)

| Difference | Where | What DOS does |
|---|---|---|
| On the hour, an actor far from the party whose schedule names that hour goes to the entry's place | md_ai.md §1b | Marks only actors whose DS:0x9cc4 word is set (read as: loaded near the party); a far one keeps its place and worktype (watched 2026-12-13: Yellin over 06:00) |
| The talk's window: no blank row between the look line, the answers and `You say:`, and each question clears what stood before | message_scroll.md | Seen 2026-12-27: a blank row between them all; the last exchange stays above, moving up |
| The scroll is blank during a talk | md_screen.md | Seen 2026-12-27: it stands, ending in `Talk-` and the name |
| No blank row after a line that ends itself (`Pass!`) | message_scroll.md | Seen 2026-12-27: `Pass!` ends its line, then the prompt goes to a new one: a blank row; `Look-You see ...` does not end its line and has none |
| A pushed thing never shares a tile with a person | md_vehicles.md §1c | A person of a kind with the creature table's flag 0x100 (2de5:1c6) lets it share; which kinds carry the flag was not read |

(2026-12-11: the dream's party list, the capsule fall's quit and the ending's Avatar picture closed. 2026-12-13: a
load no longer sends actors to their schedule's place, md_ai.md §1b; the hourly row above found with it. Also
2026-12-13: a pushed thing's free tile is DOS's own test, md_vehicles.md §1c; the person row found with it.)
