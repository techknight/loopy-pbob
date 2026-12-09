# The sound driver

Phase 4 of the finishing plan. Everything the port plays is read off the
ROM's SPC700 driver and its data; the only hand-made element is the
instrument-to-preset map (`assets/audio/instruments.toml`), declared as
such, because the Loopy's synth cannot play BRR samples. Tools:
`tools/spc_image.py` (the RAM image), `tools/dis_spc700.py` (the
disassembler), `tools/pb_seq.py` (the sequence decoder).

## The upload (65816 side)

`sub_058B10` is the stock IPL protocol -- wait for `$BBAA`, send `$CC`,
then chunks of `[u16 size][u16 dest]` + data; a zero size is the last
chunk and its dest is where the SPC700 jumps (`ADC #$7F` at 85:8B64 sets
V for "more"). Three blocks at reset (85:810C..8132): **A** `$8B:86EB`,
**B** `$8C:8BBB`, **C** `$8B:E643`; A and B end with a jump to `$FFC0`
(the IPL, ready for the next block), C jumps to `$1000`, the driver.
Every round start (`sub_05FEB8`, from 80:B951, not in versus, the demos,
the boss or CHALLENGE) sends `$FF` (shutdown), waits for `$BBAA`, and
re-sends C -- or the **alternate C at `$8C:F06B`** when the round's bit
in the bitmaps at 85:FF30 (bit masks) / 85:FF38 (bytes) is set: rounds
3, 12, 16, 28, 33, 43, 49, 57, 68, 73, 78, 87, 93, 98 -- then resends
the volume (`sub_05BA54`). US and JP images are byte-identical.

The image (chunk map from `spc_image.py --map`):

| SPC | bytes | what |
|---|---|---|
| `$1000..$21F5` | 4598 | the driver (code, the pan curve at `$20EB`, the command tables at `$1CAD`/`$1CE7`) |
| `$2300..$2F3E` | 3135 | sequences: sounds $20 (1P round) and $23 (title) |
| `$3000` | 168 | pitch table, 84 words, 2^(1/12) apart |
| `$3100` | 32 | echo FIR sets |
| `$31C0` | 32 | config, copied to `$40..$5F` at init |
| `$3200` | 108 | 18 instruments x 6 bytes (block C; the alternate C differs) |
| `$3300` | 24 | the gate curve (8) and the velocity curve (16) |
| `$3400` | 80 | 40 sound pointers, id 1..40 |
| `$3C00` | 80 | DSP sample directory, 18 samples + 2 empty |
| `$4000..$CACF` | | BRR samples (A, B, C) |
| `$CC00..$FB56` | 12119 | the other 38 sequences |

Config `$31C0`: `$48/$49` master volume `$C0`, `$4A` = 24 (the tempo
multiplier), `$4B` = 4, `$4C` = 16, `$4D` = 8, `$4E:$4F` = 60000,
`$54` = `$3000` (pitch table), `$56` = `$3100`, `$58` = `$3200`
(instruments), `$5A` = `$3300` (curves), `$5C` = `$3400` (sounds), `$5E`
= `$3C` (the DIR page).

## The port protocol

The 65816's `sub_05B8BB` queues `{$B0, $B4, $B6}` into an 8-entry ring
(`$0502/$050A/$0512`, flags `$04FA`, write index `$04F6`); the drain
`sub_05B8ED` (85:B915..B94C, once a frame) sends one entry as **port 0 =
$B0, port 2 = $B4, port 3 = $B6**, then flips `$04F4` into **port 1**
as the handshake. The driver's main loop (`$10CA`) waits for a timer-0
tick, then acts only when port 1 differs from its copy `$C2`:

- port 0 `$F0..$FF`: a class command, dispatched on the low nibble
  through the table at `$10F8`:
  - `$FF` shutdown (`$1118`): DSP FLG = `$E0`, CONTROL = `$80` -- the
    IPL ROM back in, i.e. `$FFC0`, ready for a new block C.
  - `$FE` re-handshake (`sub_21AF`: `$AA/$BB`, wait `$CC`, then a
    chunk transfer -- the IPL protocol re-implemented).
  - `$FD/$FC`: `$C3` = port 0 & 1 (the stereo flag the pan uses,
    `$1680`).
  - `$FB` RAM write / `$FA` RAM read through ports 2/3 (`$116E/$1197`).
  - `$F9` DSP write / `$F8` DSP read (`$11BE/$11DD`).
  - `$F7..$F4`: **master volume** `$84/$85` = port 2/3 (L/R). The game
    sends `($F4, $7F, $7F)`.
  - `$F3..$F0`: **slot volume fade**, slot = port 0 & 3: over port-2
    ticks, to port-3 (`sub_1439`: the slide into `$8E+X/$92+X`). The
    game's `($F0..$F3, 1, $FF)` snaps a slot to full, the ending's
    `($F3, $3C, 0)` fades slot 3 out over 60 ticks.
- port 0 below `$F0`: a **play command**, `sub_1476` with X = port 2 =
  the SLOT and A = port 3 = the SOUND ID. Slots 0..2 are music (eight
  fixed voices: slot n uses voices 8n.. -- so only slot 0 has all
  eight; `sub_20BF`), 3..10 are effects (up to four voices taken from
  the free ones, `sub_153F/sub_1560`), 11 and up are ignored. Id 0
  stops the slot; ids above 40 are ignored. Slot 2 is special: **bit 7
  of the id is the pause flag `$C4`** -- set, the tick serves slot 2
  only and the others freeze with their voices keyed off; clear, every
  voice is re-keyed (`sub_1494`) -- and the id's low seven bits play
  on slot 2 either way: `(0, 2, $94)` = pause and play sound 20 on
  slot 2, `(0, 2, $14)` = resume and play sound 20 again. So the
  game's "op" is a slot: op 0 = the music slot, op 9 = an effect slot.

Port 3 is written back with the eight voices' busy bits (`$1269..$1279`)
and port 2 with the fades' and slots' state; `$C5`, sent on port 0, is
a counter the sequence command `$E3` bumps (a sync marker the CPU can
poll). `sub_05FEB8` waits for port 3 = 0 before its shutdown.

## Timing

`sub_215F`: `$82:$83` = 60000 / 4 = 15000, T0TARGET = 8 * 4 = 32 (timer
0 at 8 kHz: a **4 ms tick**), T1TARGET = 128 (timer 1, the shutdown
fade's clock in `sub_1352`). Each tick (`sub_12C0`) a slot adds
`tempo * 24` to a 16-bit accumulator and, for each 15000 it passes,
steps its tracks once (`sub_1967`). One step is therefore 2500 / tempo
ms and **24 steps are a quarter note at `tempo` beats a minute**; the
default tempo is 60 (`sub_2088`), the command `$E5` sets it and `$E6`
slides it.

## The sequence format

A sound's word at `$3400 + 2 * (id - 1)` is its **section list**
(`sub_1B2B`): words, each either a block pointer, `$00FF addr` --
continue at `addr`, which is how a song loops -- or any other `$00nn`,
the end. A **block** is eight track pointers, one per voice of the
slot; zero means the voice has no track in this section. Each voice
walks the sections on its own: when its track ends it reads the next
section's block and takes its own pointer there, so the tracks of a
section need not be equal in length (they are, in this game's data).

Track bytes (`sub_1B78`, `$1B78..$1C0A`; the next-byte reader
`sub_1FFB` keeps a one-byte pushback in `$0920/$0940`):

| byte | meaning |
|---|---|
| `$00` | end of track |
| `$01..$7F` | **duration** in steps (`$09A0`). A second byte below `$80` is gate:velocity -- gate = `$3300[hi & 7]`, velocity = `$3308[lo]` (`$1B89..$1B9C`); both persist until changed |
| `$80..$C7` | **note**: pitch table entry `note - $80` after the transposes (`$02E0`, cmd `$EB`; `$0CF6`, cmd `$E4`), fine tune `$0820` (cmd `$FE`), key on; then the duration passes |
| `$C8..$DB` | **percussion**: instrument `byte - $C8` plus the slot's offset (`$0CEB`, cmd `$FF`), keyed at note `$A4` (`loc_1BC4`) |
| `$E9` | **tie**: the sounding note runs through the next duration too (the look-ahead at `$1C3B` adds the tied durations to the gate) |
| `$EA` | **rest** for the duration |
| `$E3..$FF` | commands: table `$1CAD`, argument counts `$1CE7` |

The note's **gate** is `duration * gate / 256` steps (`$1A9F..$1ACB`,
the `$0C80` flag), after which the voice is keyed off; velocity scales
the voice's volume (`$0A20`). The eighth curve entries: gate 32 65 7F
98 B2 CB E5 FC (of 256); velocity 19 32 4C 65 72 7F 8C 98 A5 B2 BF CB
D8 E5 F2 FC.

Commands (handler; the count is the look-ahead's from `$1CE7`, and
`$E3` reads none though the table says one):

| cmd | args | what |
|---|---|---|
| `$E3` | 0 | `$C5++`: the sync counter on port 0 |
| `$E4` | 1 | slot transpose `$0CF6` |
| `$E5` | 1 | **tempo** `$0D0C` (BPM) |
| `$E6` | 2 | tempo slide: over n steps to t (`$0D17/$0D22/$0D2D`) |
| `$E7` | 1 | slot volume `$0D43` (default `$C0`) |
| `$E8` | 2 | slot volume slide |
| `$E9`, `$EA` | 0 | tie, rest (above) |
| `$EB` | 1 | voice transpose `$02E0` |
| `$EC` | 1 | LFO depth/rate `$0340`/`$0320` (low 5 bits the rate) |
| `$ED` | 2 | LFO slide |
| `$EE` | 1 | **instrument**: the 6-byte record at `$3200 + 6n` (`sub_1DD4`): SRCN (bit 7 = noise, clock in the low 5 bits), ADSR1, ADSR2, GAIN, pitch multiplier hi:lo (8.8) |
| `$EF` | 3 | vibrato: delay, rate, depth (`$03C0/$03E0/$0400..`) |
| `$F0` | 1 | pitch envelope `$0560..` |
| `$F1` | 0 | vibrato off |
| `$F2` | 3 | tremolo: delay, rate, depth (`$0580/$05A0/$05C0`) |
| `$F3` | 0 | tremolo off |
| `$F4` | 1 | **voice volume** `$0660` |
| `$F5` | 2 | volume slide: over n steps to v |
| `$F6` | 3 | no-op (three bytes read and dropped) |
| `$F7`, `$F8` | 3 | portamento types 1 and 2: delay, steps, target (`$06E0`, `$07A0/$07E0/$0700`) |
| `$F9` | 0 | portamento off |
| `$FA` | 3 | echo: voice mask, feedback, volume (`$0D6F/$0D85/$0D9B`) |
| `$FB` | 3 | echo params (`$0DA6/$0DB1/$0DBC`) |
| `$FC` | 3 | echo slides |
| `$FD` | 0 | echo off |
| `$FE` | 1 | fine tune `$0820` |
| `$FF` | 1 | slot instrument offset `$0CEB` |

The voice tick (`sub_1628`) turns all of that into DSP registers: the
volume is velocity x voice volume x tremolo x slot volume x the slot's
L/R master through the pan curve at `$20EB` (21 entries) and the stereo
flag `$C3`; the pitch is the table entry for the note, linearly
interpolated by the fine tune (`sub_210E`), times the instrument's 8.8
multiplier, plus vibrato and portamento.

## The sounds

`pb_seq.py` walks all forty without a stray byte (`--selftest`, with
its digest in test/golden/audio_sha1.txt, which the extractor checks).
Ids 1..3 share one sequence, 23/24 and 26..31 likewise. Music: 32
(`$20`, the 1P round: two sections looping, six voices, 43 s at tempo
212), 33 (`$21` ROUND CLEAR, 3.2 s), 34 (`$22`, 6.5 s, no loop), 35
(`$23` the title, 7.9 s, no loop), 36 (`$24` CONTINUE?, loops), 37 (`$25`
the endings, five sections, 99 s, nine tempo changes), 38 (`$26` versus,
loops), 39 (`$27` the boss), 40 (`$28` CHALLENGE). The rest are effects
of one to three voices, all under two seconds; 20 is what the pause
command plays on slot 2 and 25 (`$19`) the ending's looping piece.

## Instruments

The 18 records at `$3200` (block C; the alternate C carries 17, with
samples 16 and 17 swapped). The BRR decode of each sample gives the
looped ones -- single-cycle waves -- a period, and so a frequency at 32
kHz; the driver plays note `$80` at DSP pitch `table[0] * mult`, i.e. at
`32000 * that / 4096` Hz, so each instrument's sounding pitch for a
note follows from the data (`pb_seq.py --inst`): instruments 0, 1, 3,
5, 6, 8 and 15 put note `$80` near MIDI 24, instrument 4 near 12 and 7
near 5 (the basses). One-shot samples (2, 9..14, 16, 17) have no period
to measure: 2 is played melodically over a wide range and its attack's
autocorrelation puts `$80` near MIDI 29; the rest are struck once per
hit. Which preset stands in for each is the map in
assets/audio/instruments.toml, the only hand-made element.

## The sites (65816)

Every `JSL sub_05B8BB`, read as {port 0, port 2 = slot, port 3 = id}
(the table `tools/` derives from the listing, checked live with
`lua/snd_watch.lua`, which logs the ring from the title through a
1P round):

| site | command | when |
|---|---|---|
| 85:BA64..BAA4 | ($F4,$7F,$7F), ($F0..$F3, 1, $FF) | the volume resend (`sub_05BA54`): reset, and after every block C |
| 85:FEE3 | ($FF) | the round's driver shutdown before block C |
| 80:BB7C | (0, 0, `$C5CF`[Y]) | the round's music: $20 1P, $26 versus, $27 boss, $28 CHALLENGE |
| 80:BBEE | (0, 9, $0F) | the ROUND card goes up (`$098C` = $78), 39 frames after the music |
| 80:BC05 | (0, 9, $10) | the intro's end (`$098C` = 0), 120 frames later |
| 80:A05C | (0, 9, $03) | fire |
| 80:A0E0, A117 | (0, 9, $05) | the wall bounce |
| 80:A402 | (0, 9, $06), then $0B ten frames on | the pop, as the group is counted |
| 80:A45B | (0, 9, $0A) | the ceiling compress, as the countdown reaches zero (state 7); also the ending, 8F:C1AE |
| 80:A5A5 | (0, 9, $10), then $08 ten frames on | a volley starting (state 10, or the boss's flap by 80:A71C); a reload with none owed goes past it at 80:A57D |
| 80:A800 | (0, 9, $07), then $0C ten frames on | the first faller of a sweep (state 6), once: `$089A,Y` latches it and state 5 clears it |
| 80:D314 | $09 ten frames on, once a cycle | the compress WARNING: the frame `$08D2` first reads under 3, two shots before the ceiling comes down (sub_00D2E4, the tremble's first frame; `$0834,Y` re-arms at 3 or more). Read as "the first compress" until 2026-09-07 |
| 80:EBD9 | (0, 9, $12) | HURRY UP |
| 80:BC89 | (0, 0, $21) | ROUND CLEAR at `$098E` = 60 |
| 80:F2E5, F2F8 | (0, 0, 0), (0, 9, $11) | the loss; `$0B02` gates a pending tail |
| 80:F371 | (0, 9, $04) | a versus round decided |
| 80:C226, C253 | (0, 2, $94), (0, 2, $14) | pause, resume |
| 85:E483 | (0, 9, $15..$17) | the orbs (`sub_05E472`) |
| 85:F042 | (0, 9, $1A) | the boss's hop |
| 8F:9EF4 | (0, 0, 0) | the title module's entry |
| 8F:A0ED | (0, 0, $23) | the title's music, as the character cards start |
| 8F:A370 | (0, 0, 0) | thirty frames into the title proper |
| 8F:A3A9.., 8F:A75E.. | (0, 9, $0C) / (0, 9, $0B) | the menus' confirm and move; the title's Start |
| 8F:A598, AE3C | (0, 0, 0) | the mode menu, entry and exit |
| 8F:B3ED / B3D5 | (0, 0, $24) / (0, 0, $22) | CONTINUE?, its credit form / its password form |
| 8F:B25F | (0, 0, $24) | leaving CONTINUE? on NO |
| 8F:B4B0 | (0, 0, $22) | the password shown after NO |
| 8F:B8FB | (0, 9, $03) | the password entry's rejection |
| 8F:B95A | (0, 0, 0) | leaving the password entry |
| 8F:BD5E, C0CB | (0, 0, $25) | the ending, both forms |
| 8F:C171..C190 | (0, 9, 0), ($F3, 1, $FF), (0, 0, $25) | stage 1 at `$04D2` = $4B0: the effect slot stops, its group back to full, the music restarts |
| 8F:C1A2 | (0, 9, $0A) | stage 0 at $1C7 |
| 8F:C1C2..C1E1 | ($F3, 1, $A0), (0, 9, $19) | stage 1 at $186: the group drops and the loop starts under the music |
| 8F:C204 | ($F3, $3C, 0) | stage 1 at $438: the effect group fades |
| 8F:E853 | (0, 0, $24) | the versus continue |
| 8F:EA61 | (0, 0, $26) | the versus character card -- and the two-human LEVEL SELECT, the same module ahead of its `$051A` branch; gated at 8F:EA50 on the loser bits `$04DE \| $04E2`, so a fresh card sends it and the end card does not. The round start never resends in versus (80:BB6C..BB71) |
| 8F:F321 | (0, 0, 0) | RESULTS' end |

`snd_watch.log` (a title, a menu, a 1P round lost to the deadline, its
CONTINUE? and a YES): the reset's volume run at f106; `(0,0,0)` at the
title's entry and `$23` 26 frames on; `(0,0,0)` + `$0C` on Start;
`$FF`, then `$20` 57 frames later, `$0F` after 39, `$10` after 120;
`$03` per shot; `$09` once after the sixth; `$0A`, `(0,0,0)`, `$11` at
the loss; `$24` 150 frames on; `$0C`, `(0,0,0)` on YES, and the round's
`$FF`, `$20`, `$0F`, `$10` again.

## The port

`platform/lp_sfx.c` is the ring and its once-a-frame drain
(`LP_SoundCmd`, `LP_SoundFrame`), with the delayed follow-up and its
gate (`LP_SoundDelay`, `LP_SoundLoseGate`); every site above is a call
with the same bytes, the ids named in `src/pb_sound_ids.h`. The music
sites live in the screen builders (`TitleBuild`, `OpeningBuild`,
`MenuBuild`, `VsContinueBuild`, `HandBackPassword`, `EdBuild`,
`VsCardStart`, `MusicStart`) and the round's in `RoundSoundsCommon`,
which fires them off the core's events at the frames the original does
(the pop once as the group is counted, the first faller of a sweep, the
compress, a volley, the card and the go off `$098C`). In versus both
players' events play, P1's first, with no site testing which player it
is; the round card and go come from P1's side alone because `$098C` is
one word, and the decided round's $04 comes from `pb_vs_t.decided`.

Those three rows were misread until 2026-11-05, and the port played the
wrong sound at each. `lua/fx92_snd_states.lua` logs every sound with
the game's state in 1P: 276 shots against 15 sends of $10, all at round
starts, with $0A in state 9 as the count reloads and $07 in state 6.
`lua/fx93_vs_sounds.lua` does it in versus. The ROM's own uncalled
sound test (8B:8000) agrees in its labels: `07 Rakka`, falling;
`08 Ukiagari`, rising; `0a Tenjyo rakka`, ceiling falling; `10 Go!`.

`tools/pb_audio.py` turns the decoded sounds into the library's tables
(`src/pb_audio.h`, generated): songs for the ids the game sends to
slot 0 or that loop, gestures for the rest -- the pause's sound 20
among them, although the driver plays it on slot 2: it sounds over
the held track (`sub_1476` keys the other slots' voices off and
serves slot 2 alone), and the synth's one sequencer is holding that
track, so the port plays it on the effect channel over the paused
sequencer (`LPS_MusicPause`, from bit 7 of the id as the driver reads
it). The synth has four
channels; music takes 0, 1 and 3 (6, 4 and 4 notes), each a song's
most-played program, drums on the kit, and every effect goes to
channel 2 -- one at a time, a new one stopping the last, which is what
slot 9 does on the original (docs/assets.md lists what the reduction
drops). `--check` plays every song through the byte-exact
driver model: nothing is over the wire budget and no note-off is lost.

Not carried (docs/assets.md): the second song the ending layers, the
master volume, the alternate block C's two samples, and everything
the synth lacks (velocity, per-voice volume, vibrato, tremolo,
portamento, echo). The 39 frames between the music and the card sound
on the original are its level load, which the port has no need of, so
there the card's `$0F` comes 39 frames sooner.
