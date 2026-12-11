# Known deviations from the reference (Martian Dreams)

Games: Martian Dreams. Its rules follow its DOS GAME.EXE, read as U6's and SE's were
(design/se_md_checklist.md). Like SE's register (se_deviations.md), it is meant to end up empty but for the
user's choices.

> Provenance
> - Derived from: reading MD's GAME.EXE. The rule specs named in each row cite the routines read.
> - Validated by: `make check-md-use` checks each fix below.
> - Last updated: 2026-12-11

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

## Open: slips whose intent is unclear (the user's call; the engine does as DOS meanwhile)

| # | What DOS does | Where | The likely intent |
|---|---|---|---|
| 1 | The panel fastened into its cabinet never sets actor 116's flag 0x08 (nor 96's 0x04): the cabinet's quality is tested after it was replaced by the panel's | md_use.md §3x | Set them for the cabinet of quality 4, as two other repairs set 116's 0x04 and 0x10 (what reads them is not yet known) |
| 2 | After the cable shocks the Avatar and actor 2 speaks, actor 2 keeps only its talk flag 0x04 (`and 4`), losing every other | md_use.md §3z | Clear 0x04 again (`and ~4`), as the member's talk two lines before puts its 0x10 back |
| 3 | The M60 fires only when something stands between it and the aim: at an open target nothing happens (a wall at the aim still breaks) | md_combat.md §3l | Perhaps meant: the gun always fires (the test `got there` is inverted). Perhaps not: the gun swaps the dream self's picture and its one scripted target (Raxachk) is in a dream, so it may be a dream-only tool meant to shoot only through crystal walls. |
| 4 | A paralysed member's HP is never coloured: the colour routine sets palette 13 for paralysis first, then every later branch (poisoned, freezing, under 10 HP, gasping, flag 0x80, otherwise black) overwrites it | md_screen.md §4 | Perhaps meant: paralysis shows in 13 (the test may have meant to return at once, as each other branch's colour is final). Perhaps not: paralysis already shows on the map, and DOS shows it nowhere else on the panel. |

## Not yet as DOS (to build)

| What DOS does | Where | Ours meanwhile |
|---|---|---|
| A front-end song ends with a fade over 120 ticks (2 s; 0x118fc with 120): Create Character's, the story's scenes 2-4, About's, the ending's | design/md_front_end.md §5g | Cut at once (SE's songs are cut the same way where DOS fades them: se_deviations.md) |
| In play a song changes by a crossfade over 60 ticks, and song -1 fades out over 60 (0x1fc44) | md_music.md §2 | Cut at once |
| Stepping on the belt (terrain 0x6f) speeds the belt tile's animation (speed 4 - count) | md_dream.md §4a | The count and `...faster!` only; the animation keeps its pace |
| The bull (and the dreamed minotaur as a dust devil) shakes the screen for 0.25 s | md_dream.md §9, md_ai.md §9b | A pause of the same length |
| A plain dream teleporter with an obelisk (292) north of the party turns the obelisk first (driver entry 4, 0.1 s) | md_dream.md §4a | Not turned |
| The metal woman in the dream machine: when actor 0's kind is 5, actor 5's flag 0x04 and a talk with actor 5 before actor 6's | md_dream.md §2, md_use.md §3ak | Actor 6's talk only |
| The raised horse trader (event 57) gets what his body holds (readied when its status had 0x40) | md_dream.md §11 | The body's contents are deleted |
| While dreaming, the members stay in the party list after actor 0 (DOS makes actor 0 the acting slot) | md_dream.md §1 | The party is actor 0 alone; the members wait aside (a talk script sees a party of one) |
| A creature imagined from dreamstuff copies the held one's status bit 0x80 | md_use.md §3an | Not copied |
| A rail car sinking or crashing in a canal plays MD's own splash (1fa9:be4) and crash (1fa9:a8a) effects | md_vehicles.md §3 | Silent: MD's own effects are not read |
| The leader's fall fades the song over 90 ticks | md_combat.md §3m | Cut at once |
| Falling before the capsule's door is open, DOS quits to the DOS prompt and leaves its two lines on the text screen | md_combat.md §3m | The lines in the message area; a key ends the game and returns to the desktop (which would cover DOS's text at once) |
| Waking also clears a table of 64 words (DS:-0x462a), opens a window (2238:0, 2238:49) and runs the time routine with no minutes (120e:a47) | md_combat.md §3m | Not read; not done |
| The ending draws the Avatar's face as the saved objlist gives actor 1's shape, and skips the film (straight to About) when the objlist cannot be read | design/md_front_end.md §5h | Actor 1's shape as it is in play (the same once a game is saved); the film always plays |
| The front end, the ending included, on a 16-colour machine | design/md_front_end.md §9 | The ST skips the ending's film and About; the game returns to the desktop |
