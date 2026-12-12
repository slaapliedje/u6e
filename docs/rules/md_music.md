# Rules: Martian Dreams' songs in play (which song plays when)

> Provenance
> - Derived from : the user's own DOS Martian Dreams GAME.EXE (md.bin and its overlays), read in the RE workspace
>                  outside this repo: the song routines in segment 0x1fa9 (0x1fc44 play, 0x1fd00 the place's song,
>                  0x1fd45, 0x1fd5e the morning tune, 0x1fdbb and 0x1ffe5 combat begun, 0x1fe6a combat over,
>                  0x1ff0e the tide, 0x1ff7d the level's song again) and their callers (the hour 0x138fe, the sound
>                  toggle 0x14661-0x146a3, the level moves 0x147cd/0x149a8/0x15f84, combat on 0x7ecb/0x7fcb,
>                  combat forced 0xd9bf, combat off 0x80f7, the round 0x151cb, the death code 0x93bb-0x93e6 and
>                  0xa20f-0xa21d); the scenes (md_scenes.md)
> - References   : formats/se_music.md (SE's songs and its rules, which MD's code follows in shape)
> - Tools        : objdump -m i8086 on the RE workspace's images
> - Validated by  : `make check-md-use` (`MD song ...`); NOT YET heard against DOS
> - Confidence   : probable (read from the code)
> - Last updated : 2026-12-11

Implemented by: render/gamedemo.c (`md_song`, `md_place_song`, `md_morning`, `md_music_update`).
Per game: MD only (SE's are formats/se_music.md §5; U6's st_music.md / music.md).

## 1. The songs
MUSIC.LZC's sixteen songs (items 0-15, the same SMF dialect as SE's, formats/se_music.md §3), with a timbre bank
each (DS:0x189e by song). The song playing is DS:0x16da (-1 none).

| Song | When |
|---|---|
| 0 | the surface by day (6:00-17:59) |
| 1 | the surface by night |
| 2 | underground (levels 1, 4, 5) |
| 3 | levels 2 and 3; the dream's second scene |
| 4 | the morning tune |
| 5 | the surface's song again (talk events, §3f) |
| 6, 7 | combat begun by the party, forced on it |
| 8 | combat on the surface |
| 9, 10 | the tide of a fight turns against the party, for it |
| 11, 12 | combat over, lost or won; 12 also the ending |
| 13, 14 | combat on levels 2 and 3, on the other levels |
| 15 | underground's song again (§3f); the second dream |

## 2. Playing a song (0x1fc44)
Only with music on (DS:0xd6). Song -1: a fade over 60 ticks, then none. With none playing: the song starts at once.
Another song playing: a fade over 60 ticks (2710:1a8e: the song playing fades out, then the new one starts at
full volume; not a crossfade), the song number the new one's from the call on. The same song: started again only
when it has ended (DS:0x2e23). The fade itself is SE's (formats/se_music.md §4.2); built 2026-12-11.

"Then" below is DOS's queue (0x2710:0x1afa): the second song starts when the first ends.

## 3. Situations
**a. The place's song (0x1fd00, played by 0x1fd45):** levels 2 and 3: 3; other levels below the surface: 2; on
the surface in combat: 8; else by the hour (DS:0x1675): 6:00 to 17:59 song 0, else 1. Played at the game's
start, every level change, after the scenes, after the sound comes on (§3g), and **each time the hour changes**
(0x138fe): so day and night change songs on the hour, and a song that has ended starts again.

**b. Combat begun (combat on, 0x7ecb, calls 0x1ffe5):** the tide set to 0. On the surface: song 6, then 8.
Levels 2 and 3: song 13; other levels: 14 (each by the fade, 2710:1a8e with 60). **Forced** (0xd9bf, combat on when a foe
attacks the party, md_ai.md; SE's 0x1dac8): the same with 7 in place of 6.

**c. The tide (DS:0x6be):** when an actor dies in combat mode (0x9300): a party member sets it to -1; a hostile
one (alignment flag 0x20), not a tentacle (362), sets it to +1 when it is 0 or below; the maw (373) dying in
combat sets +1 (0xa21d). After each round in combat mode (0x151cb) a tide of exactly +1 or -1 is doubled
(0x1ff0e: so it fires once a change) and, on the surface with music on, song 9 (negative) or 10 (positive) plays
at once, then 8.

**d. Combat over (0x80f7 calls 0x1fe6a with the tide, then the tide is 0):** below the surface the place's song.
On the surface: tide below 0: song 11 at once, then the place's song; above 0: 12, then the place's song; 0: the
fade over 60 to the place's song (0x1fefc).

**e. The morning tune (0x1fd5e, flag):** with the flag, or on the surface from 5:00 to 11:59: song 4 at once, then
0. Its callers: waking after the night in the tent (md_rest.md §9), a member waking from the dream machine's
sleep (md_scenes.md §4), and two more in the dream's overlay.

**f. The level's song again (0x1ff7d):** not in combat: song 5 on the surface, else 15, at once; then the place's
song. Called by the talk events 53, 55, 101, 102, 104 and at 0x16c61.

**g. Sound off and on (0x14661):** off: song -1. On: in combat song 8 and the tide check (§3c); else the place's
song.

**h. The scenes** (md_scenes.md): Raxachk's and Kansas's fade the song out first (-1); the second dream starts 15;
the ending 12; the first dream plays 3 at its second scene (all through §2). After the others the place's song.

**i. A level change** (0x15da9, md_levels.md §2 step 3): song -1 after the place update, before the gather; the
place's song when the party has arrived.

**j. The leader's fall** (0x2027f, md_combat.md §3m): the song fades out over 90 ticks (2710:14a6), the words,
the dark; then song 11 at once and the place's song behind it, the song number the place's.

**k. The front end** (MARTIAN.EXE 0x118fc, design/md_front_end.md §5g): a fade out over n ticks (120 where it
is called) that returns at once; the next picture is shown while the song fades.

## 4. Per-game deltas
SE (formats/se_music.md §5.2): the surface's song is 0 or 1 at random, not by the hour, and the hour never
changes it; SE's tide song is queued at song 8's next exit point, MD's plays at once; SE has no songs 13-15 for
fights below; SE's foe sets the tide only while it is 0. U6 plays its own groups (music.md).

## 5. Test hooks
`make check-md-use`: `MD song day night` (the place's song by the hour), `MD song combat below` (13 on level 2),
`MD song tide` (a party member's death in combat: 9 then 8), `MD song fades` (another song: the PSG's volume
falls over 60 ticks, then the new song at full volume), `MD song fades out` (-1: faded, then stopped).

## 6. Open
- The sound effects' guard.
- 0x16c61's caller (what restarts the level's song there).

## Status
2026-12-11: read and built (§3a-§3e, §3g, §3h); §3f's callers (the dream's talk events) built 2026-12-11 (md_dream.md §11). The
engine cuts where DOS fades (as SE's). Not yet heard against DOS.
