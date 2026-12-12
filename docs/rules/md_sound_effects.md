# Martian Dreams: sound effects (as DOS GAME.EXE plays them)

Games: Martian Dreams (MD) only. MD plays its effects as SE does (rules/se_sound_effects.md): notes on the music
driver, from a table of 8-byte records, through the same effect engine. This spec gives what MD changes: its own
table, its calls, a looped effect chosen by what is in view, and four special sounds.
Implemented by: render/gamedemo.c (`g_mdfx` the table, `md_sfx`, `md_fx_loop`, `md_view_turn` the ambient choice,
`md_sfx_crash`, `md_sfx_splash`, `md_sfx_burst`, `md_sfx_tune`, `md_sfx_sink`), engine/sesfx.c (flag 0x08, the speaker
records).

> Provenance
> - Derived from : MD GAME.EXE image `~/src/u6e-re/dos/md.bin` (DGROUP image 0x2fab0, so DS:X = image 0x2fab0+X;
>                  the far string segment 0x2bb4 is not DS): the play call 1fa9:919 (image 0x203a9), the loop call
>                  1fa9:9a5 (0x20435), the crash 1fa9:a8a (0x2051a), the burst 1fa9:afd (0x2058d), the splash 1fa9:be4
>                  (0x20674), the tune 1fa9:c15 (0x206a5); the table DS:0x16dc; the effect engine 2710:4fb (start,
>                  0x275fb, SE's 0x2ba8f), its step 0x27283 and tick 0x2749e (SE's 0x2b731, 0x2b93f); the view builder
>                  0x1eea8 (the ambient choice, its table DS:0x15f2 and DS:0x1606); D)rop 0x5bfe and M)ove 0x6e45 (their
>                  splash or crash at 0x5f4c, 0x72a0); the shake 0xf289 (SE's tremor 0x28cf7).
> - References   : none (no engine source read)
> - Tools        : objdump -m i8086; scratch Python (the table and tune dumps)
> - Validated by : `make check-md-use` (`MD sfx ...`); NOT YET heard against DOS
> - Confidence   : probable (read from the code)
> - Last updated : 2026-12-11

## 1. The play call (1fa9:919, one argument: the effect n)
1. Sound off (DS:0x1687 = 0) or n >= 56: nothing.
2. Start record n (DS:0x16dc + 8n): call-flags 0, volume 0xff, pan 0x3f, handle 1, priority 12 (SE's start,
   se_sound_effects.md §3.2; SE passes volume 127, handle 0, priority 2).
3. n = 13: a pause of 0.2 s (476,600 counts of the PC timer, run counting by two), and record 13 again.
4. A looped effect running (DS:0x189c not -1): it is started again (§2 with -2), since the new effect may have taken
   its channel.

The volume 0xff goes to the driver unchanged as controller 7's value (STRAX.DRV item 0 sends every call as it is,
se_sound_effects.md §4.1), which is not a MIDI data byte. Ours sends 127, full volume.

## 2. The looped effect (1fa9:9a5, one argument: the effect n)
Sound off or n >= 56: nothing. n the running one (DS:0x189c): nothing. n = -2: the running one again. Otherwise the
running one, if any, is stopped (2710:86a, its slot, handle 2), and with n = -1 none runs from now on. Else a copy of
record n with flag 0x08 (repeat) starts: call-flags 0, volume 0xff, pan 0x3f, **handle 2**, priority 12; it becomes
the running one.

**Flag 0x08 in MD's engine** (the tick 0x2749e): when a step's length runs out, the note is released, a glide moves
its key (flag 0x02), and then with flag 0x08 the note is struck again at once for another length, whether or not it
glides. (SE's spec reads 0x08 only as the glide's repeat; no SE effect has it.) So a looped effect sounds until it
is stopped.

**DOS's slip:** the copy is built on the call's stack and the engine keeps a pointer to it, reading its flags and
length again at every step after the call has returned, when that stack has been reused: what the loop does then
depends on whatever is written there. The evident intent is the record repeating until stopped; ours does that
(md_deviations.md 26).

## 3. The ambient effect (the view builder 0x1eea8)
Each time the view is built the running looped effect is chosen again, and §2 is called when the choice differs:
- In the dream (DS:0x16aa bit 0x10) in the area 0x40: effect 37.
- Else for each object in the view's window (the party's x and y, -5 to +6), the table below in order; the first
  row whose condition fails ends the search for that object; a row whose object is this one: when its distance in x
  or its distance in y (the map's wrap distance, 1534:1129) is under the best so far (at first 99), its effect is
  chosen and the best becomes the smaller of the two; then the search for that object ends.
- Nothing found: -1 (the loop stops).

| Object | Effect | Condition |
|---|---|---|
| 381 dust devil | 37 | — |
| 209 steam leak | 24 | — |
| 215 power cable | 21 | — |
| 233 furnace | 22 | the power on (DS:0x6f39 bit 0x04) |
| 188 conveyor belt | 23 | the power on |
| 432 pump | 23 | the power on |
| 435 drive wheel | 23 | the power on |
| 201 tower top | 20 | the power on and DS:0x6f39 bit 0x10 |
| 214 power cable | 20 | the power on and DS:0x6f39 bit 0x10 |

(The table's effect byte carries the condition in its top bits: 0x40 and above need bit 0x04, 0x80-0xc3 need bit
0x10, 0xc4 and above need bit 0x10 clear; the effect is its low 6 bits. DS:0x6f39 is the power flags, actor 119's
talk flags in the objlist: md_power.md.)

## 4. The special sounds
- **The crash** (1fa9:a8a): for k = 0x2f to 0x60, record 14's key **is set** to k and record 14 plays at pan k
  (volume 0xff, handle 1, priority 12), then a pause of 59,575 counts (25 ms); then record 11 at pan 0x60, priority
  20. Record 14 keeps the key 0x60 afterwards: DOS changes its table in place.
- **The splash** (1fa9:be4): record 35's key set to 0x30 (it already is), record 35 played (as §1, no pause).
- **The burst** (1fa9:afd): record 19 five times, a pause of 47,660 counts (20 ms) between them.
- **The tune** (1fa9:c15, the organ, md_use.md): with music on, the song fades out (song -1) and a pause of 1 s
  (2,383,000 counts); then 23 notes on record 38's program and velocity: (key, length) from DS:0x18ae, key 0 a
  rest; each note a one-step record of length - 1 ticks (handle 1), each followed by a pause of length x 39,717
  counts (length 60ths of a second); then stop-all, and with music on the place's song (md_music.md §3a).
  The notes: (28,12) (26,12) (28,24) rest 12, (28,12) (26,12) (24,12) (23,12) (21,12) (20,24) (21,24) rest 24,
  (52,12) (50,12) (52,24) rest 12, (52,12) (50,12) (48,12) (47,12) (45,12) (44,24) (45,24).
- **The shake** (0xf289(n frames, m pixels), SE's tremor, se_sound_effects.md §5a): the same with **effect 0** in
  place of SE's effect 1. The bull and the dreamed minotaur shake 4 frames by 1 pixel (md_dream.md §9, md_ai.md §9b).

The crash, the splash and the burst test the sound switch first, as §1, and start their records directly: unlike §1
they do not start the looped effect again.

Who calls them:
- The crash or the splash ends a thing swallowed by a tile in D)rop and M)ove (md_move.md §1.6, §3a.7; D)rop 0x5f4c,
  M)ove 0x72a0): a canal tile (222c:8) while the canals have water and work (actor 118's talk flags 0x20 and 0x40), or
  a map tile 1-4 while they have water (0x20), splashes; anything else crashes. A rail car landing in a canal splashes
  or crashes as md_vehicles.md §3 says.
- The splash also follows each `... is all wet.` of the bucket (md_use.md §3ae; overlay 0x600b5, 0x602aa).
- The burst is a powered door's hiss: each change the view builder makes to a door (md_use.md §3c) and the door
  lever's two (md_use.md §3u, overlay 0x54607, 0x54718).
- The tune: the organ (md_use.md §3ah, overlay 0x5d3c7).

## 5. The table (DS:0x16dc, 56 records: flags, program + 1, key, velocity, length in 60ths of a second)
| n | rec | n | rec | n | rec | n | rec |
|---|---|---|---|---|---|---|---|
| 0 | 0,0x04,48,127,60 | 14 | 2,0x16,48,127,25 | 28 | 0,0x3c,48,127,60 | 42 | 0,0x6b,55,64,40 |
| 1 | 0,0x06,48,127,60 | 15 | 0,0x17,64,127,60 | 29 | 0,0x3d,48,127,60 | 43 | 0,0x6b,57,64,40 |
| 2 | 0,0x07,48,127,60 | 16 | 0,0x18,48,96,90 | 30 | 0,0x3e,48,127,60 | 44 | 0,0x6b,58,64,40 |
| 3 | 0,0x08,48,127,30 | 17 | 0,0x1b,48,96,60 | 31 | 0,0x3f,48,127,60 | 45 | 0,0x6b,60,64,40 |
| 4 | 0,0x02,48,127,30 | 18 | 0,0x38,48,127,90 | 32 | 0,0x40,48,127,60 | 46 | 0,0x6b,62,64,40 |
| 5 | 0,0x36,48,127,20 | 19 | 0,0x70,48,84,10 | 33 | 0,0x64,48,127,30 | 47 | 0,0x6b,64,64,40 |
| 6 | 0,0x0b,48,96,30 | 20 | 0,0x29,48,64,10 | 34 | 0,0x65,48,127,23 | 48 | 0,0x74,24,127,100 |
| 7 | 0,0x0c,48,127,60 | 21 | 0,0x2a,48,96,60 | 35 | 0,0x75,48,127,30 | 49 | 0,0x28,48,127,15 |
| 8 | 0,0x10,24,127,60 | 22 | 0,0x63,24,127,60 | 36 | 0,0x35,48,127,10 | 50 | 0,0x6e,48,96,90 |
| 9 | 0,0x1d,48,96,60 | 23 | 0,0x37,48,127,10 | 37 | 0,0x6a,48,127,60 | 51 | 0,0x6f,48,96,75 |
| 10 | 0,0x61,48,127,20 | 24 | 0,0x2d,48,127,10 | 38 | 0,0x6b,65,64,40 | 52 | 0,0x52,48,96,60 |
| 11 | 0,0x13,48,127,100 | 25 | 0,0x2e,48,127,10 | 39 | 0,0x6b,50,64,40 | 53 | 0,0x51,48,96,60 |
| 12 | 0,0x14,48,127,60 | 26 | 0,0x2f,48,127,30 | 40 | 0,0x6b,52,64,40 | 54 | 0,0x50,48,96,30 |
| 13 | 0,0x15,48,127,60 | 27 | 0,0x30,48,127,60 | 41 | 0,0x6b,53,64,40 | 55 | 0,0x58,48,96,30 |

All glide bytes are 0 (record 14's glide flag has no target, so its key sinks toward 0 after each length: probable).
Records 38-47 are the organ's ten pitches (md_use.md).

## 6. As built in u6e (2026-12-11)
- The table is in the program's RAM, so the crash's change to record 14's key stays, as in DOS.
- MD's handlers' sound numbers go to §1. Until now they went to U6's speaker effects (U6's numbers, so the wrong
  sounds); U6's own effects (a step's bump, a death, a missile's flight) are silent in MD, as in its DOS.
- MIDI OUT and the YM2149 play the records through engine/sesfx.c, as SE's: MD.TIM item 0 gives the MT-32 its sounds
  (design/md_front_end.md), item 2 the speaker model's 42 records (the model holds 48 in MD's program, 40 in U6's and
  SE's).
- DMA music: MD has no rendered songs yet (the PSG plays them when DMA is chosen), so its effects take the PSG's way
  too; no effect bank is made.
- The ambient choice (§3) runs after each turn the party spends, with the powered doors (md_use.md §3c), rather than
  at each drawing of the view.
- The tune waits until the organ's line is on the screen (DOS prints it, then plays). The shake (§4) is SE's tremor
  with effect 0; on the TT and Falcon it borrows the view's static cache for its copy of the map window.
- Ctrl-X (the effects off) stops the looped effect; on again, it resumes.

## 7. Test hooks
`make check-md-use`: `MD sfx ambient` (a furnace with the power on: 22; off: none; a steam leak: 24), `MD sfx lever
hiss`, `MD sfx bucket splash`, `MD sfx car splash`, `MD sfx car crash` (and record 14's key left at 0x60), `MD door
opens as you come`, `MD door locked stays`.

## Status
Built; checked by the test hooks. Not yet heard against DOS: the effects' sound on each output is the engine's
(engine/sesfx.c), as for SE.
