# VS mode (US ROM, `Bust-A-Move (USA).sfc`)

Everything here is traced to code in the disassembly listing
(`python tools/dis65816.py "<US ROM>" --entry 80:8000:mx=00 --out us_full.lst`)
and cross-checked against a live run — `lua/fx44_vs.lua` walks the menu
into VS PLAY and logs the mode's WRAM variables, grids and screenshots
(`lua/out/vs_*.png`, `lua/out/vs.log`).

Addresses are SNES 24-bit; bank $80+ mirrors $00+.

## Two players, one set of routines

`$0824` is the versus flag: **2** in VS, 0 everywhere else. `$0822` is the
active player index times two (0 = P1, 2 = P2), and nearly every per-player
variable is a two-word array indexed by it. The main loop
(`loc_00BDC5`, 80:BDC5) is the whole trick:

    STZ $0822 ; JSR sub_00BE5F ; LDA #2 ; STA $0822 ; JSR sub_00BE5F

so **the VS frame is the 1P frame run twice**, once per player. Same shot
state machine, same physics, same specials. The port can follow this
exactly by making its per-player state an array and calling the existing
step functions twice.

`sub_00BE5F` (80:BE5F) per player: load the button masks
(`sub_00C53C`), copy this player's pad into `$0828` (held) / `$082A`
(edges) — pad 1 (`$0100`/`$0104`) for P1, pad 2 (`$0106`/`$010A`) for P2
unless `$0826` says one pad only — run the demo replay (`sub_05EE6F`),
run the **computer player** (`sub_05F6A2`), then aim/fire.

### The grid is one array with two halves

Cell offset = `row<<4 | col<<1`, as in 1P. **P1's grid is `$7FD200`, P2's
is `$7FD300`** (+0x100 = 16 rows of 8). Deadline row 11 is therefore
`$7FD2B0` / `$7FD3B0` (`sub_00C0EA`).

The BG1 bubble canvas holds both fields side by side. `sub_008744`
computes `$B6 = ($0824 EOR 2) OR $0822`; when that is nonzero it adds
**0x60** to the x it was passed and selects the second set of char
destination lists. So in VS **P1 paints at canvas x+0, P2 at x+0x60**
(96 px = 8 columns), while 1P always paints in the +0x60 slot.

## Getting in

Menu (`sub_0FA56C`) returns B0 = 1 for VS PLAY. `loc_00822A` (80:822A)
then clears B4/B6, calls `sub_0FE860`, sets `$0824 = 2`, `$0822 = 0`,
zeroes `$096C`/`$0960`/`$0962` and enters the runner `sub_00B8E9`.

**OPPONENT?** — `COMPUTER` / `1P VS 2P` (verified: `vs_wait_01.png`) —
is not `sub_0FE860` at all: it is the mode menu's own page, run by the
same `sub_0FA56C` the port already ports. It writes the per-player
computer flags **`$0ABC` = P1 is a computer, `$0ABE` = P2 is a
computer**, the value doubling as the computer's level, and returns
B2 = 0 for COMPUTER. Defaults come from the menu module at `8F:A6FC`:
`$0ABC = $0ABE = 0`, `$0A42 = $0A44 = 3`. Picking COMPUTER left
`$0ABE = 1` in the live run.

`sub_0FE860` is the bank-$8F screen that follows it, and `$051A` — set
at its head to `(($0ABC | $0ABE) ? -1 : 0) + 1` — picks which face:

* **`$051A` = 0, a computer is playing: the character card**, `BUB vs.
  BUBBLE BUSTER` (`vs_go_01.png`). See below.
* **`$051A` = 1, two humans: the level select**, `sub_0FED2E` — each
  player picks 1..5 into `$0A42`/`$0A44` and the screen ends 90 frames
  after both have. Ported (`HcStart`, "HANDICAP, the two-human level
  select" below).
* **the between-rounds tally / continue screen**, re-entered from
  `80:BA2B` with B4/B6 = bits 0 and 1 of `$80:B8DD[wins1*4 + wins2] AND
  $0F`. Those reach `$04DE`/`$04E2`, which is what makes `$04E6` a
  countdown state (0..3) instead of the card's flat 4. Continuing
  **adds one to that player's `$0ABC`/`$0ABE`** (8F:E73F, 8F:E7C1); the
  pair saturates at a combined 11, which is game over. So continuing
  makes the computer stronger — see the cadence table below.
  `sub_0FE557` computes the two win percentages for it
  (`$0960`/`$0962` over `$096C`, rounding at 0.5). Ported (`TlPct` and
  the two-human tally screen in lp_main.c).

## The character card

`80:822A` calls `sub_0FE860` with B2 = the menu's COMPUTER/2P answer and
B4 = B6 = 0. With a computer playing that is the card, and the whole
screen is static ROM data:

* **the background** is the menu's checkerboard: the same 4x4 map block
  (`$89:CB91`, bias +0x810) over the same two chars (`$89:CB65`, VRAM
  word 0x1110) and 4 colours (`$89:CBB1`), tiled 8x8 times over the BG2
  map shadow at `$7FB000`.
* **each side's portrait** is an 8x8-cell map block laid over it by
  `sub_0F992A(B0 = index, B2 = variant, B4 = side)`. Three tables,
  all indexed by the **character index**: the block list
  `$8F:98FA[idx]` (whose entries are offsets from `$8D:C8DC`), the
  16-colour palette `$8F:9912[idx]` (offset from `$8D:D8DC`, uploaded to
  CGRAM byte 0xC0 / 0xE0 = BG palette 6 / 7) and the shadow destination
  `$8F:98EA[side]` = 0x208 (row 8, col 4) / 0x228 (row 8, col 20). The
  chars are the big shared set `$8D:8000` decompresses into (717 of
  them, VRAM word 0x11A0 = char 0x1A with BG char base 0x1000, from
  `$210B` = 0x11). **`$B6` = -1 on the left side makes `sub_0F82A7`
  mirror the block** — columns reversed, h-flip toggled.
* **the index** is `sub_0FE48F`'s: `(~$04D2 & $0ABC)`, plus one if
  nonzero, for the left and `(~$04D4 & $0ABE) + 1` for the right, where
  `$04D4` = B2 and `$04D2` = ~B2. With B2 = 0 the left is always 0, so
  the card always reads BUB; the right is the computer's level + 1.
  Twelve indices; `$8F:E45B[idx*2 + state]` picks the variant, state 0
  for the card and state 1 for the continue screen's other pose.
* **the names** are `sub_0FE4E0`: page-list 6, item 0 and 1, one 12x2
  frame per index, over the menu's proportional BG3 font (`$89:D965`,
  text base 0xE643, 12 colours at CGRAM 0). They ride on BG3, whose
  VOFS the NMI writer leaves alone, so a map row shows **one line up**.
* **"vs."** is three 16x16 sprites, OAM slots 8..10, tiles 0x00/0x02/
  0x04 of the 32 chars `$8D:F417` puts at VRAM word 0x6000, palette
  `$8D:F57C` at CGRAM byte 0x140 = OBJ row 2, at (112, 112), (128, 112)
  and (144, 112).
* **it holds for `$04D6` = 90 frames**, or until
  Start/A/B ends it
  early (`loc_0FEACD` reads the same 0x9080 mask the title does).

Ported by `emit_vscard` in tools/extract_pb.py → `src/pb_vscard.h` and
`VsCardBuild` in lp_main.c, every table located by the byte signature of
the routine that reads it. **Verified: rendering `pb_vscard.h` back out
reproduces `lua/out/vsc_st120.png` with 0 differing pixels of
57344, and the port's own screen reads 0.17 mad against it**
(`lua/fx48_vscard.lua` is the probe that found the screen — it
samples the bank-$8F screen variables frame by frame from the moment
COMPUTER is picked, and dumps VRAM/WRAM on the card).

### …and it closes the match too

`80:BA2B` calls the same screen once a match is decided, with `$B2` = 0
when P1 is the human (`80:BA02`, so the index arithmetic is unchanged)
and B4/B6 = bits 0 and 1 of `$80:B8DD[wins1*4 + wins2] AND $0F` — the
two loser flags, which land in `$04DE`/`$04E2` and are copied into
`$04E0`/`$04E4`, the state each portrait draws in. That table, low
nibble, by (P1 wins, P2 wins):

    (0,0) 3   (0,1) 1   (0,2) 1   (0,3) 0
    (1,0) 2   (1,1) 3   (1,2) 1   (1,3) 0
    (2,0) 2   (2,1) 2   (2,2) 3   (2,3) 0

— bit 0 is "P1 lost", bit 1 "P2 lost", so over the four pairs a
first-to-two match can end on it is simply whoever has fewer wins.
`$04E6` then walks:

| `$04E6` | what runs |
| --- | --- |
| 0 | the card, loser's state-1 pose, `$04D6` up to the same hold |
| 1 | `sub_0FE6E4` slides `$0362` **down two pixels a frame** until the curtain has come the screen's own height |
| 2 | 30 frames closed (`$04D8`), then `loc_0FE71D` decides |
| 3 | the computer lost: `$0ABC`/`$0ABE` take `$04D2`/`$04D4` + 1 — so the human's stays put and the computer goes up a level — `sub_0FE48F` redraws on the new opponent and the curtain goes back **up** |
| 4 | the rest of the hold (`$04D6` restarted at 0x20), then out |

The curtain is BG1's own map: 32x28 words at `$8E:AB42` (bias 0x3410)
written to VRAM word 0x5480 = **row 36 of BG1's 32x64 map**, over 117
chars from `$8E:9D09` and 16 colours at `$8E:B242` (BG palette 5). BG1's
first screen is filled with a blank char, so at `$0362` = 0 nothing of
it shows; at `-224` it covers the screen exactly. Reduced to what the
port needs: **the curtain's top edge runs from -224 to 0, two pixels a
frame.**

On the way out `loc_0FE7D2` decides where the run goes: `$0ABC | $0ABE`
= 11 means every opponent has been beaten and `sub_0FBBF9` (a second
ending, ~6200 frames) plays; otherwise a human loss goes to `sub_0FB26C`
= **CONTINUE? YES/NO** and a win just returns, and `80:BA33` jumps back
to the top of `sub_00B8E9` for a fresh match — win tallies and all —
against the stronger computer.

Ported: `VsCardEnd`/`VsCardNext`/`VsCardFrame` in lp_main.c run the
pose, the slide, the pause and the level-up. A loss goes on to CONTINUE?
(below); a run that beats all ten still goes back to the menu, where the
original plays its versus ending. **Verified against
`lua/out/vstc_13.png`: the port's closed curtain reads 0.62 mad.**

## CONTINUE?

`sub_0FB26C`, where a lost match goes (`vstc_21.png`). **`$04DC` is its
B0 — 1 in versus, 0 in 1P — and it is what turns off both the `CREDIT n`
line (`sub_0FB4EE` returns at once) and the password display (8F:B4B8),
so the versus one is the plain screen.**

`sub_0F999B` sets it up, then `sub_0F9849` lays the checkerboard —
straight into BG1's VRAM map this time, not the `$7FB000` shadow. Its
own assets are 50 chars from `$8D:F59C` to VRAM word 0x4900 (**BG chars
912..961**) and 16 colours at `$8D:FC19` (BG palette 5); the mini-Bub
comes off the misc OBJ sheet `$82:A634` with OBJ rows 0/1 from
`$83:FBBE` — the same pair the menu's cursor uses, and in fact the same
cursor: `$8F:8671` is the menu's own idle-blink script.

`sub_0FB13D` redraws every frame: it blanks the shadow, blits the
**18x2 CONTINUE? block** from `$8D:FAF5` (bias 0x3410) at shadow byte
0x018E = row 6 col 7, puts the **selection capsule** — spec 10 of the
menu's `capspecs`, 6x4, bias 0x2010 — at `$8F:B115[cursor]` = row 11 or
15 col 13, and builds the cursor's OAM from `$8F:8671[$04E0]` at x
`$8F:B10D`-relative... x is a flat 0x48 with y from `$8F:B10D[cursor]`
= 72 or 104, and the palette bias from `$8F:B111[$04D4 AND 2]`. **YES
and NO are page-list 9 items 0 and 1, on BG3**, so one line up as usual,
at rows 12 and 16 column 14 — inside the capsule.

`$04DA` is the cursor (0 = YES), the 0x2C00 pad mask moves it and
Start/A/B (0x9080) confirms. `$04DE` = 0x78 counts the cursor animation,
**not a timeout** — the versus screen waits indefinitely. YES re-enters
the character card and a fresh match against the same opponent
(8F:E83A); NO runs RESULTS (8F:E846..E857, `sub_0FF331`) and returns
with `$B0` = -1 through 80:BA2F to loc_00BA5D, the game module's exit,
which the main task follows with `JMP loc_008004` (80:8252): the intro,
then the title. (Corrected 2026-09-06: this read "the mode menu", and
the port went there.)

Ported by the same `emit_vscard` (it shares the font, glyph pool and
checkerboard with the card) → the `pb_vq_*` half of `src/pb_vscard.h`,
and `VsContinueBuild`/`VsContinueFrame` in lp_main.c. Everything but the
capsule and the cursor is baked, since only those two move.
**Verified: the port's screen reads 0.17 mad against
`lua/out/vstc_21.png` — the same floor as the card.**

**The JP build does the same thing** — list 9 items 0 and 1, through
its own `sub_0F969E`. An earlier note here said it drew the screen
differently; it does not. What was different was where the two calls
sit: JP's screen makes several more uploads first, putting the pair at
`qat + 0x213` where the US pair is at `qat + 0xCC`, and the window
`emit_vscard` searched stopped short of it. A window wide enough for JP
reaches the CREDIT line's own list-9 call in the NEXT routine, past
`sub_0FB4EE`'s RTS, so the extractor matches the two as ONE pattern
instead — they are back to back, which is what identifies them.

## Match structure

`$095C` / `$095E` are the two players' round wins (BCD, capped at 4);
`$0960` / `$0962` are session totals (capped at 0x99). `sub_00FC2E`
credits the winner at round end: `$0994 EOR 3` picks the winner unless
`$0994` is 3 (a draw, credited to nobody).

`loc_00B998` decides whether the match continues. Wins needed =
`($0B42 >> 1) + 1`, round limit = `$0B42 + 1`, unless a computer is
playing (`$0ABC OR $0ABE` nonzero), in which case they are **2** and
**4**. `$0B42` is an OPTION variable; the live run read `$0B42 = 3`,
`$0B40 = 1`, `$0B3E = 4`.

## The starting field

`sub_00D904` (80:D904) builds both fields. `sub_0C825D` returns Y = 0x25
normally (**38 cells = rows 0-4, 8/7/8/7/8**) or 0x43 in an attract demo
(68 cells = rows 0-8). The loop (80:D90A..D91B) runs Y from the count
**down** to 0, so the first colour dealt is the last cell's (the port
dealt them first-cell-first until 2026-11-14). Per cell:

* `sub_00DD17` deals one colour. It temporarily swaps the player's
  reachable-colour mask `$08AE,Y` for a constant — **0xFF in VS**, or
  `$80:DD6E[($0ABC OR $0ABE) - 1]` when a computer is playing (bytes
  0x76, 0x7E, 0x7E, 0x7F, 0x7F, 0x7F, 0xFF, 0xFF, ...) — and calls the
  ordinary deal `sub_00DC65`.
* **the same colour goes to both players** (`STA $B4 ; STA $B6`), so the
  two fields start as mirror images. Confirmed live: P1 row 0
  `26447724`, P2 row 0 `42774462`.
* cell offsets from `$80:DB19` (P1) and `$80:DBBF` (P2, already carrying
  the +0x100 and the column reversal); paint x from `$80:D9CD`, y from
  `$80:DA73`, and **P2's x is `0x54 - x`** (the field mirrored inside its
  84 px span). All four tables are 83 words.

In an attract demo `sub_0C828B` replaces the dealt colours with a
scripted stream (`$0A62`/`$0A64` pointers, nibble per cell, `$0A66`
toggling low/high nibble). See "The versus attract demo" below.

**P2 starts on P1's two balls.** `sub_009E06` runs `sub_009E3A` for each
player, which deals a slot `$0862,Y` and an on-deck ball `$086E,Y` (two
RNG steps each). Then 80:9E1E..9E31, when `$0824` is set and `$0A6E` is
0, copies P1's over P2's: `$0862` to `$0864`, `$086E` to `$0870`. P2's
deal is thrown away but has already spent its RNG steps. Confirmed live
(`lua/fx90_vsdeal.lua`, against the computer): P2's own colours stand
for one frame, then P1's, as in `P2 slot=2 next=6` then `P2 slot=7 next=7`
with P1 on 7 and 7. Nothing tests for a computer, so two humans get the
same. Port: the end of `pb_vs_round`, whose host test also holds the RNG
count. In the versus attract demo (80:9E23) each side keeps its own.

## Cadence

`sub_00AB0C` reloads `$08D2,Y`, the shots-until-the-ceiling-drops
counter, as `table + $08B2,Y` (the popcount of the reachable-colour
mask):

| mode | table |
| --- | --- |
| 1P | `$0B3E` (difficulty) |
| challenge | `$0A46` |
| VS, computer playing | `$80:AC0C[($0ABC OR $0ABE) - 1]` = 5,5,4,4,4,3,3,3,3,2 |
| VS, two humans | `$80:AC02[$0A42,Y - 1]` = 5,4,3,2,0 |

Live check: at round start `$08D2` was 9 for both players with
`$0ABE = 1` and `$08B2 = 4` → `AC0C[0] = 5` + 4. ✓

## The attack

Three per-player counters, stride 2:

| P1 | P2 | meaning |
| --- | --- | --- |
| `$08E6` | `$08E8` | busy flag (a shot is resolving) |
| `$08EA` | `$08EC` | pending attack, this shot |
| `$08EE` | `$08F0` | committed attack, waiting to be sent |
| `$08F2` | `$08F4` | latch the opponent samples |

* Every bubble the pop/drop sweep removes adds **2** to `$08EA,Y`
  (80:A796, inside shot state 4 `sub_00A750`).
* `sub_00ABAD` adds to the same counter (1P: 3; VS: `$80:AC2A[$0A42,Y-1]`
  = 4,3,3,2,2 — or `$80:AC40[$0B40*4 + ($0ABC,Y ? 2 : 0)]` = 3,3,3,3,2,3
  with a computer). `sub_00AB57` subtracts (1P: 6; VS:
  `$80:AC20[$0A42,Y-1]` = 3,5,6,6,6, or `$80:AC34[...]` = 6,6,6,5,6,5).
* At frame end (80:BCFC) a player who is **not** busy flushes
  `$08EA` into `$08EE` and zeroes it.
* When a shot ends (state 0, `sub_00A725`) the player latches the
  **opponent's** `$08EE` into the opponent's `$08F2`.
* Shot state 10, `sub_00A53B`: if the opponent's latch is set, take the
  opponent's `$08EE` — **at most 14 (0x0E) per shot**, subtracting it and
  setting `$0896,opp = 0xFFFF` when it saturates, otherwise keeping only
  the odd bit and clearing `$0896,opp`. The result over 2 is the number
  of bubbles to rain down, held in `$0892,Y`. `$089A,Y` (used columns)
  is cleared here.
* Shot state 11, `sub_00A5B5`: while `$0892,Y` is nonzero, decrement it
  and call `sub_00A8E8` once per frame; then `sub_00AA68` drains the
  animation queue at `$7FF000`.

`sub_00A8E8` places one bubble:

* column = `$0892,Y` when `$0896,Y` is set (a saturated 7-bubble volley
  fills columns 6,5,4,3,2,1,0 in order), otherwise a pseudo-random start
  `($0332 >> 2) AND 7` (decremented unless zero) walked forward over the
  seven masks in `$80:A8E0` (1,2,4,8,0x10,0x20,0x40) skipping columns
  already recorded in `$089A,Y`.
* the cell: `$80:A9AD` holds two 18-word column walks (phase 0 at word
  index 17 down to 0, phase 1 at 35 down to 18, picked by `$0856,Y`),
  each entry added to `column*2 | player<<8`. The walk starts at the
  deadline row and climbs; the **last empty cell before the first
  occupied one** is the landing, i.e. the bubble attaches under the
  column's stack.
* colour: a fresh random 1..8 (`sub_05893D`, `AND 7`, `INC`).

## Losing

`sub_00C0EA`, per player, skipped while a shot is in flight
(`$084E,Y`):

* in VS, if this player's bubble count `$08A2,Y` is **zero**, the
  **opponent's** loser bit is set (`(Y>>1)+1 EOR 3`) — clearing your
  field wins the round.
* then the deadline row (8 cells at `$7FD2B0` / `$7FD3B0`): any occupied
  cell sets this player's own bit `(Y>>1)+1`.

`$0994` is that bitmask (1 = P1 lost, 2 = P2 lost, 3 = both). While it
is nonzero `sub_00A01C` refuses to fire for the loser, and the runner
(80:BD8C) ends the round through `sub_00F272` and `$0838 = 0x4000`.

## The computer player

`sub_05F6A2` (85:F6A2) runs for a player whose `$0ABC,Y` is nonzero. It
dispatches the *planner* through `($85:F789,X)` on `$0AC0` and then
always runs the *driver* `sub_05F6C7`.

**Driver** (85:F6C7): clears everything except Start from `$0828`/`$082A`
(`LDA #$EFFF ; TRB`), then dispatches `($85:F6E4,X)` on `$0AD6`:

| `$0AD6` | routine | action |
| --- | --- | --- |
| 0 | 85:F6F0 | idle: wait param 0 frames, or skip ahead if `$0AC4` |
| 1 | 85:F709 | count `$0ADC` down |
| 2 | 85:F714 | roll param 3: pause for param 1 (or param 2) frames |
| 3 | 85:F742 | steer and fire |

Steering compares the planned aim `$0AD2` with the live aim `$08BA,Y`
and presses Right (0x0100) or Left (0x0200) into `$0828`; when they match
and the delay has run out and `$0AD4` is positive it sets `$0AD4 = 0`,
presses B (0x8000 into `$082A`) and resets `$0AD6`.

**Planner** states (`$0AC0` is a byte offset, so 0, 2, 4, ...):

| `$0AC0` | routine | what it does |
| --- | --- | --- |
| 0 | 85:F79D | reset scratch, clear the candidate map, `$0AD4 = -1` |
| 2 | 85:F7B5 | probe one aim per frame |
| 4 | 85:F826 | reset for the scoring pass |
| 6 | 85:F83C | score one recorded landing per frame |
| 8 | 85:F890 | choose |
| 10 | 85:F8BB | choose (two-shot variant) |
| 12 | 85:F911 | reset the two-shot pass |
| 14 | 85:F91A | two-shot lookahead, one pair per frame |
| 16 | 85:F8D4 | commit `$0AD2`, clamp to 0x04..0x7C, `$0AD4 = 1` |
| 18 | 85:F910 | idle (RTS) |

Scratch lives in unused WRAM: `$7FFC00` = aim recorded per landing cell,
`$7FFE00` = that cell's score, `$7FFF00` = the list of cells found,
`$0ACE` = its length.

The probe (85:F7BB) turns `$0AC6` into an aim that walks **outward from
centre, alternating sides**: even → `0x40 + ($0AC6 >> 1)`, odd → that
value EOR 0x7F. `sub_05FB0D` resolves it with **the same trajectory
tables the real shot uses** (`$81:8200` for stagger phase 0, `$8E:C000`
for phase 1, 3-byte {probe cell, frames, landing cell} records) — so the
port can reuse `pb_shot_predict()` verbatim. A landing not yet in the map
is recorded and scored; a score of 3 or more (a pop) ends the scan early.
The scan gives up at `$0AC6 = 0x78`.

`sub_05FBC5` scores a candidate: write the colour into the cell, run the
ordinary same-colour cluster fill `sub_00D4FC`, restore the cell, and
return the cluster size — **plus 8 if it is 3 or more**, i.e. if it pops.

Fallbacks when nothing pops: `sub_05F998` takes the first recorded
landing; `sub_05F9B3` and `sub_05F9E7` walk a preference-ordered cell
list (`$85:FC31` phase 0 / `$85:FC85` phase 1, 0xFF-terminated) and take
the best-scoring / first-acceptable cell on it. `sub_05F91A` scores pairs
of (this ball `$0862,Y`, next ball `$086E,Y`) through `sub_05FBA7`.

`sub_05F8D4` commits: with probability param 7 the planned aim is exact,
otherwise it is nudged by `($0332 AND 4) - 2`; then clamped to the same
0x04..0x7C range the human aim uses.

**The personality table** is `$85:FCD8`, read by `sub_05FB73`: the index
is in **bytes** — `((($0B40 * 5) * 2 + $0ABC,Y - 1) * 16) + kind*2` — so
a block is 16 bytes, **eight words**, and there are thirty of them: three
option settings by ten computer levels. `sub_05FB93` rolls
`($0332 >> 2) AND 0x0F` against one and returns carry when the roll comes
out **at or above** it, so a small number is a good player. The blocks
read as a clean ladder, which is the check that the stride is right:

| kind | level 1 | level 10 | what it is |
| --- | --- | --- | --- |
| 0 | 220 | 30 | frames idle before it starts |
| 1 | 140 | 40 | frames it pauses before shooting |
| 2 | 120 | 20 | ...once the stack has reached row 6 |
| 3 | 8 | 2 | roll to skip that pause |
| 5 | 7 | 4 | roll to take the best cell rather than the first |
| 7 | 9 | 2 | roll to aim exactly, not three steps off |

Kinds 4 and 6 are zero in every block and never read.

## Options

The OPTION screen writes all three at 8F:A888: `$0B3E` = `5 - $0538`
(difficulty), `$0B40` = `$053A` **(0, 1 or 2)**, `$0B42` = `$053C * 2 + 1`
(1, 3, 5 or 7 — the match length, though a computer opponent overrides
it). A default session reads 4, 1 and 3, so every cursor sits in the
middle.

`$0B40` picks a column of both the gauge tables and the personality
table. The gauge index `$0B40 * 4 + 2` is a BYTE offset into a word
table (80:AB6E..AB7B, 80:ABEC..ABF9: two ASLs, a 2-byte add, then
`SBC $80AC34,X` / `ADC $80AC40,X`), so it is word `$0B40 * 2 + 1` --
inside the six entries for every `$0B40` of 0..2. An earlier reading
here took it for a word index that "walks off the end" at 1 and 2 and
the port indexed it that way until 2026-09-05: at the default `$0B40`
= 1 the computer's per-drop credit came from past the table (0x1C0),
so one faller filled its gauge and thirty-two volleys were owed.

## Where things sit on screen

The crew records' per-mode base offset table `$85:E3D0`, indexed by
`$0824 * 2 + $0822`, is {+0x50, +0x50, +0x10, +0x90}: **1P at screen x
80, VS player 1 at 16 and player 2 at 144**. The 1P entry is the port's
own `PF_X`, so the two versus fields are its field moved 64 px left and
64 px right. (In the BG1 bubble canvas they are only 96 px apart --
`sub_008744`'s `+0x60` -- because each half has its own set of character
destination lists.)

The base wheel (`sub_00CF56`) writes at map byte offset 0xD8 in 1P, 0xC8
for VS player 1 and 0xE8 for player 2 — eight map columns either side of
the 1P position — and player 2's copy comes from `loc_00D038`, the same
strip words written to mirrored cells with the h-flip bit set (bias
0x4C03 rather than 0x0C03).

The frame's own builder branches at `sub_00CDBE`: `loc_00CE3E` uses the
map-word biases 0x887 and 0x6B where 1P uses 0x895 and 0x7F (the same
relative characters, allocated elsewhere in VRAM), and lays the pillars
out with `sub_00CEFE` instead of `sub_00CEDC` — **four columns, 1 and 17
plain, 14 and 30 mirrored**, against 1P's two at 9 and 22.

**...and versus has its own art.** Every six-byte entry in the theme
loader's tables is **two packed long pointers**, not one: 80:CAB2 builds
its index as `($0824 >> 1) OR $0824` plus `theme * 6`, so versus reads
three bytes further along. The versus builds repeat — **two frames**
(block, pillars, characters, palette), **nine ceilings** and **one
backdrop** across the fifteen themes.

## The attack gauge between the fields

The two tubes in map columns 15 and 16 are `sub_00D47B` (80:D47B), which
runs only in versus. It draws **player 2's pending attack `$08F0` at
shadow byte 0x4DE (row 19, column 15) and player 1's `$08EE` at 0x4E0
(row 19, column 16)** -- so a tube shows what is on its way to the field
beside it.

`sub_00D49B` fills one tube from the bottom up: the bottom cell takes
char **0x72 with the vertical flip** (the cap), then eight cells one map
row apart each take

* char **0x75** and 14 off the value while at least 14 is left,
* char **0x74** and 2 off while at least 2 is left,
* char **0x73** (empty) otherwise,

and the tenth cell takes char 0x72 unflipped. Attack is counted in half
bubbles, so 0x74 is one bubble and 0x75 a full row of seven; the tube
holds eight segments, 112 units.

Those four chars are **8bpp** -- the same char space as the frame's
pillars, so a pixel is a CGRAM index straight off -- and only the versus
arm of the theme loader uploads them: **80:CC31 sends `$83:EAE2`
(0x80 words) to VRAM word 0x0E40 = 8bpp char 0x72**. Their sixteen
colours are CGRAM 112-127, which `sub_00C139` loads every round from
**`$83:EB9E`** (80:C164, into the CGRAM shadow at `$06FA`).

Port: `pb_vsg_*` in pb_vs.h (`emit_vs` locates all four by the code that
reads them), `GaugeCell`/`DrawGauge` in lp_main.c at palette base 0xE0.
Measured against the original's own screen the strip reads **0.71 mean
absolute difference**.

## The HUD

`sub_00C051` writes both players' from one routine. The label cell is
`((($0822 AND $0824) << 3) + 1) * 2` as a byte index — cell 1 for 1P and
versus player 1, **cell 17 for versus player 2**, i.e. 16 cells (128 px)
along — and the label constant is 0x0567 for player 1, **0x089A for
player 2**, whose digits 8, 9 and 10 land on the red 2/U/P glyphs where
5, 6 and 7 land on the green 1/U/P. There is no score beside it: 80:C009..C00E
returns before that routine's digits in versus, 85:BC1C pays nothing there, and
the map row holds the label alone (`lua/fx104_replay.lua`, 2026-11-07).

## Presentation

From `vs_play_05.png`: two framed fields side by side, `1UP` / `2UP`
over each, a NEXT box in each outer bottom corner, a launcher crew under
each field, and a `TOTAL 00 - 00` panel between them at the bottom.

* frame: `sub_00CDBE` jumps to `loc_00CE3E` for the VS variant (different
  char/map counts: 0x887 words instead of 0x895).
* the codec stream at `$83:8000`, loaded by 80:CC92, is the TOTAL
  panel's char sheet, not the wheel (an earlier guess).
* per-theme flag words at file 0x4A15 are a pair per theme, 1P and VS.
* the BG2 panel system draws the VS score pair at shadow offsets
  0x244/0x264 (1P uses 0x254).
* the sprite message system mirrors strips for the right-hand field
  (EOR $FF / offset $DE / OAM attr EOR $4000).

## The round-win markers and the TOTAL panel

Both live in the map shadow at `$7FB800`, which `sub_00862F` sends to
VRAM word 0x5EE0 every frame -- **six rows starting at map row 23**, so
shadow row 0 is the HUD row and rows 1-5 are the frame's own bottom
block (the rows `sub_00CEB2` fills from X = 0x40).

**`sub_05F439`** (80:BDBD, every frame, versus only) redraws each
player's three label cells -- `1CD0`-`1CD2` for player 1 at shadow cells
2-4 and `1CD3`-`1CD5` for player 2 at 18-20, the same green and red
1/U/P glyphs the HUD composer spells with its 0x0567 and 0x089A -- and
then one **two-cell gem per round won**, up to five, at cells 5+ and
21+. The pair comes from `$85:F421`: six phases, two shapes in three
palette groups (4, 5 and 6 = CGRAM 64, 80 and 96, which are the first
three ball rows). `$0964` counts five frames to a step of `$0968`, and
each gem after the first is one phase further on, so the row shimmers.
The gem's own four chars are `$82:FC78`, which the versus arm of the
theme loader drops at VRAM word 0x0CA0 -- **char 0xCA, straight over the
top of the HUD font it has just loaded at 0x0C00**.

**`sub_05F4CB`** (round start and round end) lays the TOTAL panel over
the frame's bottom block: three rows of eight map words from `$85:F5F1`,
`$85:F601` and `$85:F611`, biased by 0x0CEC (char 0xEC, palette group
3), at shadow row 3 column 12 -- screen (96, 184). Its chars are
composed in WRAM by `sub_05F506`: the sheet at **`$83:8000`**, which the
theme loader decompresses whole into `$7F:F400` (32 chars) but uploads
only the first twenty of, is copied to `$7F:F800` and then four digits
are blitted in from the rest of it (`$85:F621`, ten tops then ten
bottoms) at panel cells (1,1), (1,2), (1,5) and (1,6) plus the row
below. The digits are the BCD nibbles of `$0960` and `$0962`, the
session totals.

Port: `pb_vsw_*` and `pb_vst_*` in pb_vs.h, `DrawWins` / `DrawTotal` in
lp_main.c. Measured against the original's own screen the panel reads
**0.66** mean absolute difference (0.49 across its label row) and a gem
**0.69** on the frames where the phase lines up.

## How a decided round ends

`sub_00F272` sees `$0824` and jumps to **`loc_00F365`**, the versus arm:

1. **Both fields fade at once.** `$09E8`/`$09EA` = 0x70 cells, `$09E4` =
   0x00E0 and `$09E6` = 0x01E0 (each grid's last cell), and `$09EC` /
   `$09EE` take the player's own loser bit. `sub_00F416` then walks a
   grid backwards a bubble a frame and, per `$09EC,Y`, either **greys**
   the bubble (this player lost, bit 15 as in 1P) or **takes it away
   altogether** (this player won) -- so the winner's field empties while
   the loser's turns to stone. Empty cells cost no frame. The take-away
   arm also **bursts** each bubble: 80:F44B/F44F are `sub_00E13E` and
   `sub_00DF19`, the same two effect spawners the pop sweep fires at
   80:A368/A36C, so the winner's field pops itself apart a bubble a
   frame. No sound goes with them -- the fade loop calls none.
2. 60 frames pass, `sub_00FC2E` credits the round, and **`sub_00F9E3`**
   loads the banner art: `$82:9B6B` for a win or a loss, `$82:A1BF` for
   a draw, decompressed and DMA'd as 0x0A00 bytes to VRAM word 0x6A00 --
   **OBJ tile 0xA0, straight over the misc sprite sheet** -- with 16
   colours from `$82:A19F` / `$82:A614` over OBJ palette row 3.
3. **`sub_00F472`** rolls each player a motion, 0-3, into `$09EC,Y`
   (which has finished being the loser bit) and zeroes `$09E8,Y`, the
   frame counter the motion reads.
4. 180 frames of `sub_00F48F` (move) + `sub_00F7AB` (draw).

`sub_00F7AB` picks the pair from `$0994`: the player whose bit is set
gets **`$80:F8EB`, LOSE**, the other **`$80:F937`, WIN**, and a draw
gives both **`$80:F993`**. `sub_00F814` walks a record stream --
`{y<<8|x offset, OAM word}` pairs, biased by 0x36A0 -- with a negative
word switching the pieces from 16x16 to 8x8 and the second one ending
the banner; 18, 22 and 14 pieces respectively, out of a 40-slot budget.

`sub_00F48F` moves them from `$80:F58E` = {8, 136} across and 0x50 down:

| `$09EC` | how it arrives |
| --- | --- |
| 0 | orbits in, index stepping 8 bytes a frame, always negated |
| 1 | orbits the other way, 4 bytes a frame |
| 2 | drops from the top, 8 px a frame for 10 frames |
| 3 | slides 0x70 px in 14 frames -- player 1 from the left, 2 from the right |

The two orbits read `$81:8100` / `$81:8000`, the same half-turn unit
vectors the shot reads, and take them `>> 4` -- the ROM's own shift,
which sign-extends and adds one on a negative, so the radius is 16 px.

Port: `pb_vsb_*` in pb_vs.h, `pb_game_fade` in game.c (the fade's two
ways), `BannerPos` / `DrawBanner` in lp_main.c. **Verified against the
original's own WRAM** (`lua/fx46_vsend.lua` logs `$09E8`-`$09F6`
every frame of the sequence): the port's motion code reproduces all
**656** logged positions exactly, and the banners land pixel for pixel
-- 0.69 mean absolute difference over WON!!, and LOST identical row for
row where the field behind it is the same. `fx47_vsart.lua` dumps VRAM
during the hold, which is how the art was traced to `sub_00F9E3`.

## Which theme a versus round takes

`sub_00CA35` does not walk the round groups at all in versus: 80:CA4D
short-circuits them and hands the loader `$B0` = **1 for two humans, 2
when either player is a computer** (`$0ABC OR $0ABE`) -- the 1P arm's
`$80:C5D7` lookup is DEC'd onto the same 0-based scale, so those are
themes 1 and 2. The loader then reads entry `theme * 6 + 3` as usual.
Whatever round it is, a versus round takes one of those two.

## The versus ending

`sub_0FBBF9`, which plays once `$0ABC | $0ABE` reaches 11 (8F:E7DA) —
every one of the ten opponents beaten. `lua/fx51_vsending.lua`
reaches it without playing an hour: set the computer's level to 10, hand
P1 the round with the loser bits (`$0994` bit 1) and the win it needs
(`$095C`), and the ordinary path does the rest — the card closes on the
computer's loss, takes the level to 11 and falls straight through.
Captures are `lua/out/vse2_*.png`.

**It is one scene of `$04D2` = 0x1842 frames**, and much less work than
the 1P ending because it reuses its credit roll wholesale: `sub_0FC52F`
over `$8F:C209` is the same routine on the same script, so the strings,
the font, the three text palette rows and even the constants
(`PB_ED_ROLL_DELAY` 0xDC = this scene's own `$04DA`) are already in
`pb_ending.h`.

What is its own:

* **a starfield on BG2** — 51 chars from `$8E:B262` at VRAM word 0x10
  (BG chars are at word 0 here, so char 0 is the blank one and is never
  uploaded), a 32x32 map from `$8E:B75F` at 0x5800, palette row 2 from
  `$8E:BF5F`. `$0364` decrements every fourth frame, drifting it down.
* **a landscape on BG1** — a 24x7 map from `$8E:B60F` at 0x5224, which
  against BG1's 0x5000 base is **row 17, column 4**. `$0362` starts at
  -56 and rises a pixel every eighth frame from frame 0x133C, bringing
  it up into view.
* **a palette swap** at 0x16F8 (`$8E:BF7F` over the same row) and
  **THE END** at 0x1716, written to BG3 shadow 0x05A8 = x 160, row 22.
* **two HDMA channels**, which the first pass read as one and got
  wrong. `8F:BCE5..BD12` sets them both up:
  * **channel 6 is the window** — mode 1 (`$4360` = 1) at `$2126`
    (`$4361` = $26), so each band is `{scanlines, left, right}` over
    WH0/WH1. Its table is `$8F:BB58` and it is only **four** entries:
    32 lines degenerate (left 254 > right 253), 80 + 80 lines wide
    open (0..255), 1 line degenerate. `$2123` = $33 puts BG1 and BG2
    behind window 1 *inverted* and `$212E` = $03 masks them on the
    main screen, so that reads as **BG1 and BG2 draw on scanlines
    32..191 and nowhere else**. `$2124` = 0 leaves BG3 out of it
    entirely, which is why the credit roll runs over the black above
    and below the band.
  * **channel 7 is a backdrop gradient** — mode 3 (`$4370` = 3) at
    `$2121` (`$4371` = $21), so its four data bytes land as CGADD,
    CGADD, CGDATA, CGDATA: palette entry 0, rewritten per band. Its
    table (`$8F:BAFD`, 18 entries of 5 bytes, copied to `$0446` so the
    exit can walk it) ramps blue from 0 to 10 down the screen — the
    night sky the starfield floats on.

  Both cover the same 193 lines, which is what made them look like one
  table. The exit (`loc_0FBB6D`) does not slide the window shut: it
  walks the gradient copy at `$0449` and subtracts `$0400`, one step of
  blue, from every entry with a floor of 0, two frames a step for 0x20
  steps, fading the sky to black.

Extracted by `emit_ending` (it already owns the roll) as the `pb_ve_*`
half of `src/pb_ending.h`. **Verified against `vse2_10.png`**: the
gradient's band boundaries land on exactly the rows the capture changes
backdrop colour at (52, 62, 82, 92, 112, 122, 142, 152, 172, 182, 192)
and the starfield's own pixels run y 33..191, inside the band and
nowhere else. The chars, map and palette were already exact — the first
frame renders with 0 differing pixels.

**PORTED** (`VeBuild`/`VeFrame` in lp_main.c). The gradient becomes the
backdrop image — eleven distinct colours over the eighteen bands, so the
closing fade steps each colour once rather than once a band — and both
layers are clipped to the window by handing `BakeCellTo` the band as its
whole buffer. The roll is the 1P ending's own `EdRollStep`/
`EdDrawCredits`: `credits` for the JP image is `$8F:C10A`, which is
exactly the table `sub_0FC42E` reads, so the two endings really do share
the script and not just the routine. `EdBuild` was split so `VeBuild`
can take the roll's state without the 1P ending's page and backdrop.

Two things the scene needs that are easy to miss:

* the roll's quarter-speed gate rides on `$0334`, which bank $85 steps
  once a frame (`85:8926`) and `sub_0FC42E` reads (`8F:C439`). The scene
  has to step `ed.div` itself; without it the credits run four times too
  fast.
* the starfield's own map paints columns 0-3 and 28-31 with an opaque
  black cell in **every** row, so the sky is framed in black at x 0..31
  and 224..255 even though the window is open the full width there. The
  SNES does the same; a port that fills the band edge to edge is wrong.

**Verified against the captures**: at frame 6000 the backdrop's band
boundaries and colours match `vse2_50.png` row for row (52, 62, 82, 92,
112, 122, 142, 152 → 8, 16, 24, 33, 41, 49, 57), and the landscape band
y 136..191 — the ground, the machine, the tree, the swapped palette and
THE END — matches `vse2_51.png` with **no pixel off by more than
40/255** (mean 0.49). At frame 1200 the roll has placed exactly one line
at y 204, which is where the 0xDC opening delay and the /4 scroll put
it.

`SCENE=vsend FROM=<frame>` boots straight into the scene and holds that
frame, since reaching it honestly means beating all ten opponents.

**Still to do**: the RESULTS screen (`sub_0FF331`) it should hand over
to — the port has that after neither ending, so this returns to the
title as the 1P one does.

## The RESULTS screen

`sub_0FF281` in the JP image (`sub_0FF331` in the US one; the routine
moves in every release, so `extract_pb.py` finds it by signature). It
follows **both** endings — after the 1P one from bank $80, and after the
versus one from `8F:E767` — and the port has it after neither.

It is the menu's own furniture. `sub_0F9904` gives it the checkerboard
init and `sub_0F97B2` tiles BG1 with the same 4x4 block; the text is
page list **10** drawn by `sub_0F969E`, the very routine the mode menu
uses for its own pages, over the same glyphs and the same 2bpp rows.

One page of sixteen blocks scrolls up past the screen on `$0366`:

* it starts at `PB_RS_SCROLL0` = -232 and rises **a pixel a frame**.
  `$04D6` looks like an every-other-frame gate and is not: `8F:F2F4`
  sets it and `8F:F302` decrements it in the same frame, so it is zero
  from the second frame on and the initial 1 costs only the first;
* each block is written into the BG3 shadow when the scroll reaches its
  own trigger (`8F:EEB4` over a 16-entry table). That is what lets the
  page be 34 rows long inside a 32-row map — a block is written just
  before it comes into view, over one that has already left;
* eight numbers are written the same way from a second table
  (`sub_0FF097`, 8-byte records of {scroll, BG3 dest, format, value
  index}) out of the values `sub_0FF0F8` computes from the records at
  `$0B40..$0B56`. A digit is a 2x2 map block from `$8F:92F0`, so two
  cells wide, and `sub_0F970A` draws a field of them most significant
  first. Leading zeros are blanked but still take their cell, and the
  callers walk the destination back **one cell per blank** -- which is
  what keeps the number centred rather than left in its field. The five
  formats are three digits (`sub_0FEEE5`), an eight-digit score in two
  groups (`sub_0FEF0D`), three two-digit numbers 6 cells apart
  (`sub_0FEFE2`), a percentage of 3 then 2 digits with the zeros shown
  (`sub_0FF029`) and four digits (`sub_0FF085`). The percentage is
  `sub_0F8626`: win*100/total, then the remainder*100/total, both
  truncating, which together are floor(win * 10000 / total);
* **colour marks what changed.** Nine attribute words at `$053A` start
  at `$2000`, palette row 0 -- white -- and `8F:F206..F24A` puts `$2800`,
  row 2 -- **red** -- into the pair belonging to each set bit of
  `$0B5E`, which `sub_05BAC1` sets when a record is beaten. So the section
  you improved this session comes up red. Each text block names its
  attribute word in its own table record; each number takes the word at
  its own index;
* once the scroll passes `PB_RS_END` = 544 it holds `PB_RS_HOLD` frames
  (60), and then leaves. Start/A/B on either pad (`$0104 | $010A`,
  8F:F36B) leaves early, though not on the first frame, which enters
  the loop past the test (8F:F365). Both ways out run `loc_0FF2FB`: a
  32-frame fade to black, **`STZ $0B5E`** (8F:F315 -- the red marks
  belong to this one showing; the menu clears them too, 8F:A5F4) and
  every sound stopped (8F:F318..F321).

The three sections are 1P PLAY (round, score), 1P VS 2P (victory,
defeat, draw and a percentage) and CHALLENGE RECORD (bubbles cleared,
score). In the JP image they are Japanese — 《これまでの結果》,
1人で遊ぼうかな, ラウンド, スコア, VS.にんげんさま, 勝率,
記録にチャレンジ, バブルを消した数 — which is what the port's romset
will show, matching its Japanese menu.

**Extracted** as the `pb_rs_*` half of `src/pb_menu.h` (the screen
shares the menu's glyphs, checkerboard and text palette, so it belongs
in the same header). **Verified against `lua/out/jp/vse2_55.png`**:
rendering the emitted blocks at the scroll the capture is on reproduces
it with **every one of the 942 text pixels matching**. (The numbers were
left out of that render on purpose: the capture's values are one
session's, and the port's come from its own records -- below.)

**PORTED** (`RsBuild`/`RsFrame` in lp_main.c). The port keeps neither a
BG3 map nor a BCD record, and needs neither: every block's map row and
its own trigger agree that it is written when its top would sit at
screen y 223, so each item just goes at `y = at - scroll + 223` and the
34-row page needs no wrap. `MenuBuild` was split so the screen can take
the checkerboard and palettes the menu already builds.

The values it feeds are the 1P round and score, from the port's SRAM,
and **the two versus records**, kept in their own save block
(`LP_SAVE_OFF_VSTALLY`). Each is the best session's rounds won, lost and
drawn, not a running count: `$0B4C/$0B4E/$0B50` against the computer and
`$0B52/$0B54/$0B56` for two humans. `sub_05BAC1` loads the session totals
(`$0960/$0962/$096C`, zeroed only at the mode's entry, 80:8245..824B)
and `sub_05BBE7` replaces a record only on more wins, or on equal wins
with fewer other rounds, setting the bit in `$0B5E` that turns its lines
red: 2 for the computer's, 4 for two humans'. Two humans get tested
twice with the seats swapped (85:BB80, 85:BB8E), so either player can
beat it. It runs as the continue screen is left, on either answer
(8F:B245), and after the versus ending or at the tally's END (8F:E846).
Port: `pb_vs_record`, with `VsSessionTake` and `VsRecordNote` in
lp_main.c. Verified live: `lua/fx94_vs2end.lua` reads 2/1/0 with bit 4
as END is taken and `fx93_vs_sounds.lua` reads 1/2/0 with bit 2 as the
GAME OVER form goes. The port judges just before that form, which
nothing can see. The original has no battery, so it forgets these at
power-on; the port keeps them, a declared addition. The block changed
length with this, so a save holding the port's old count of matches
reads as no record. The red lines blink: every 8 frames 8F:F3BB..F402
loads row 2 from `$89:F9E3` or `$89:F9F3`, which `emit_menu` reads as
`pb_rs_blink_pal`. The CHALLENGE RECORD items are live
since 2026-09-04 (docs/disasm.md "CHALLENGE RECORD": `$0B58` the bubble
count, four digits, and the score), from their own save block.

**Verified against `lua/out/jp/`**: at the scroll `vse2_56.png` is
on, with its round, score and versus record, the port's whole 256x224
screen matches it with **not one pixel off** -- checkerboard, every
text block, the digits and their centring, and the red the freshly-set
versus record is drawn in. At `vse2_58.png` the only difference is
`50個` against the port's `0個`: the challenge-record count, which
that save had and the port's did not (the mode has since been ported).

`SCENE=results FROM=<scroll>` boots straight into the screen and holds
that scroll.

## The computer's launcher crew

A versus round where either player is a computer swaps that player's Bub
and Bob for one of ten characters. `sub_05F654` sets `$08FE`/`$0900`
from `$85:F649[$0ABC]` / `[$0ABE]` = 0,1,2,3,4,5,6,7,8,10,9,8, so a
computer at level n launches as **character id 1..10** while the human,
at level 0, keeps id 0 and stays Bub and Bob. Only one character is ever
loaded: `sub_05BEF3` takes the first of the two ids that is non-zero.

**A character brings its own everything except the geometry.** The first
trace of this said the scripts only renamed frames inside the 58 records
at `$80:E5CC`; that is wrong. `sub_00E3DC` checks `$08FE,Y` and, when it
is set, hands the entire render to **`loc_05C0E6`**, which reads the
character's own record tables. What stays the same is the shape: the
channel bases `$A834`/`$A808`, the four-piece record with piece 1 the
16x16 and the rest 8x8 (`$0312,Y` = `$08`), the two OAM slot groups, and
the mirroring.

* **Art and palette**: `$85:BEB1`, **six bytes an id** — {u16 art addr,
  u8 art bank, u16 palette addr, u8 palette bank}, all in bank $84.
  `sub_05BEF3` decompresses the art through `sub_0F8EBF` to `$7E:8000`
  and DMAs **0x1000 bytes to VRAM word 0x7800** — OBJ tiles 384..511 —
  then copies 0x20 bytes of palette into the CGRAM shadow at `$07BA`
  (P1) / `$07DA` (P2), which are OBJ rows 5 and 6, the two crew rows
  80:C1B0 fills from `$82:D39F` and `$83:FBDE`. `sub_0F8EBF` reads a
  `[u16 tile count][blocks]` stream, so `snescomp.decode(d, off + 2,
  w(off))` reads it: the ten characters come out at 64 to 128 tiles
  each, 1024 in all.

  Entry 0 of the table is a copy of the default crew that nothing loads
  — the loader returns early when both ids are zero — and it is NOT the
  art the sprite stream holds for Bub and Bob at OBJ tiles 22..158.

  The routine also does `$0902,X = $0902,Y` with X the character's
  player and Y the other: those two words are the **hurry banner's**
  attributes, not the crew's, and they move off the row the character
  just overwrote. 80:C505 does the same for the NEXT box. The port
  draws neither of those from `$0902`, so nothing follows from it.

* **Records**: `$85:DDC0`, **four bytes an id** — channel B's table then
  channel A's, both bank $85. A frame indexes them from **zero**:
  `loc_05C0E6` takes channel B's from `$08FA` while the wheel turns and
  `$0938` otherwise, and channel A's from `$0928`, where the default
  crew's single table wants `$08FA + 5`, `$0938 - 1` and `$0928 + 22`.
  Channel B's records 0..7 are the eight crank poses, so its table runs
  at least that far whatever the scripts ask for. Tables overlap between
  characters — ids 3 and 9 share both of theirs, and id 3's channel B
  runs two records into its own channel A.

  A record's tile byte is EOR'd with the attribute word at `$85:C2D2`
  (`$2B80` P1 / `$2D80` P2 — OBJ palette 5 and 6, priority 2, tile bit 8
  set), whose low byte is the block's own base, so **the byte IS the art
  index**, 0..127.

  `loc_05C0E6` has no equivalent of the default crew's win dance: no
  sway, no mirrored record set.

* **The lose extras**, two 8x8 over channel A, exist for exactly two
  characters — `loc_05C15C` names ids 2 and 8 and both read the one
  table at `$85:C7EC` — over channel A frames **12..14**
  (`CMP #$000F` / `SBC #$000B`).

* **Scripts**: `$85:DDE8`, **eight bytes an id** (id 1 first, so
  `(id - 1) * 8`), four pointers into bank $85: **+0 channel B idle, +2
  channel A idle, +4 channel A panic, +6 channel A fire**. `$85:DE38`,
  another eight bytes an id, carries the endings: **{B win, B lose, A
  win, A lose}** (`sub_05C065` indexes `$DE38` for B and `$DE3C` for A
  with `(id - 1) * 8 + lose * 2`).

  The steps are the default crew's `{frame, frames}` pairs ended by
  `$FFFF`, with one difference that matters: the default stepper writes
  the frame into **`$0910`** as well (80:E38A), and `$0910` is what the
  on-deck ball watches for its two hand-off stages. A character's
  stepper writes zero there and takes the value from a **marker word**
  instead — a negative word other than `$FFFF` sets `$0910 = 3 - word`
  and the next two words are the frame and duration, so `$FFFE` and
  `$FFFD` are stages 5 and 6. Every character's fire script carries
  them; nothing else does.

  In ending mode `$FFFF` re-enters at the loop point, which
  `sub_05C065` seeds with the script's own start. No character script
  ever moves it, so every character loop is at step 0.

  `sub_05C0A0` indexes the script table with `(id - 1) * 8 + X * 2`
  where the default crew's X selects out of a four-entry table at
  `$80:EA7E` — idle, panic, fire, **load**. Only the first three have a
  character slot; X = 3 would read the *next* id's channel B idle. The
  load script is unreachable in both builds, so the quirk never fires.

### Mirroring: the versus P2 crew is reflected

`sub_00E493` and `sub_05C17C` are the same routine for the two crews,
and both take a **`$0824 AND $0822`** arm — versus, second player — that
h-flips every piece (`$B2 EOR $4000`), complements the piece's dx
(`EOR #$00FF`) and reflects the channel base
(`EOR #$00FF : SBC #$00CE`). Both steps are constant folds, so the whole
thing reduces to **x = K - dx**, eight less for the 16x16 piece, K being
`$00FF - sub - 1 +` the reflected base's low byte:

| channel | base | K (8x8) | K (16x16) |
| --- | --- | --- | --- |
| B (Bub) | `$A834` | 180 | 172 |
| A (Bob) | `$A808` | 224 | 216 |
| hatch (`sub_00ECE4`) | `$A018` | — | 200 |

The subtrahends are `$D6` for an 8x8 and `$DE` for a 16x16; the hatch's
own drawer only ever sets `$B8`, so it reflects both of its pieces —
8x8 second one included — by the 16x16 constant, and then its caller
puts that right: for hatches 3 and 4, the two whose second piece is
8x8 (`$0312` = `$AAA2`, 80:EC51), it adds 8 to that piece's x on the
versus P2 side only (80:EC80..EC99), so it lands at 188, not 180. The
carry into the
base's `ADC` is **clear**, because the mode index that precedes it is
built with an `ASL`; assuming otherwise puts every K one pixel right.

The **on-deck ball** is reflected too, and not by the same rule:
`sub_009F72` gives versus P2 **`$3E00` minus the 8.8 x**, where the shot
and the loaded ball (`sub_009F84`) merely take the field's own
`±$4000`. It belongs to the crew, and it is drawn last, so getting this
wrong hides Bub behind a bubble.

None of this was in the port: both versus crews drew unmirrored at the
1P offsets plus 64, and P2's used P1's palette row.

### In the port

`emit_crew` in tools/extract_pb.py finds every table by the byte
signature of the instruction that reads it and writes `src/pb_crew.h`:
1024 cells, 346 records, 537 script steps and ten palettes, ~52 KB of
ROM and nothing in RAM. `pb_crew_level_id` maps `vs.cpu[who]` to the id,
which `LnReset` puts in `ln_t.chid`; `LnScr` picks the eight scripts,
`LnDraw` the record tables and the cell pool, and `CrewPalette` uploads
the row — P1's is the launcher row the 1P game uses, P2's borrows the
playfield frame's dead groups 0-1, which only the boss stage otherwise
reads and versus mode never reaches. `ln_chan_t` gained `lift` for
`$0910`, which the default crew's steps fill with their own frame.

**Verified against the original's own OAM** (`lua/fx52_crew.lua`
walks the menu into VS PLAY -> COMPUTER and logs both crews' shadow
groups — 13/14 for P1, 15/16 for P2 — with the frame counters that
built them): over fifty snapshots of idling, cranking, firing and
playing, **all 800 pieces match exactly** in position, tile and h-flip,
for the human's Bub and Bob and for the character alike. The character's
decompressed art is **byte for byte** the 112 tiles the same run finds
at VRAM word 0x7800. **The round-end scripts are verified too** (Phase
6, 2026-09-05): `lua/fx79_endscripts.lua` takes a round against
every character to a win and to a loss and `tools/crewcheck.py` replays
the extracted win/lose pairs against the logged channel frames, step
by step off each channel's own timer -- all four scripts of all ten
characters match, and ids 2 and 8 draw their lose extras into OAM
group 12 on exactly the channel-A frames 12..14 (a frame later, as the
shadow always is) while the other eight never touch it. The same runs
verify the human side's default crew both ways. Noted there and not
reproduced: the original misses every other vblank for about fifty
frames after a versus round ends, so its crews step at half speed
through that stretch; the port has no such lag.

The **JP image cannot be used for this**: see the note below.

## HANDICAP, the two-human level select

1P VS 2P goes through the same `sub_0FE860` the character card does,
but with **`$051A` set**: the routine ORs `$0ABC` and `$0ABE` and takes
`INC` of -1 when either is a computer, so 0 means the card and 1 means
two humans. On that branch it lays the menu's checkerboard into BG1
(`sub_0F9849`) and, with neither loser flag set, falls through
`loc_0FE76C` to `loc_0FE7F8`, which calls **`sub_0FED2E`** — the level
select. It also fills `$0132`/`$0136`/`$013A` with `$E000`, so the
"vs." sprites the card shows are simply hidden here.

* The screen is one page-list page, list **8**, seventeen items: the
  HANDICAP heading (8x2 at row 2), a 14x16 panel a side, the 1P and 2P
  plates, a 10x2 "1 2 3 4 5" strip a side at row 19, and **two rows of
  five 2x1 markers** at row 21, one under each level. Items 0..6 are
  laid down once; the markers are drawn every frame by `sub_0FEC9E`
  from two five-byte tables of item numbers.
* **A block is only visible when it goes down with `$2000`.** That is
  the BG3 priority bit, and BG3 without it sits *below* BG1 in this
  mode — under the opaque checkerboard. So `sub_0FEC9E` drawing four of
  the five markers with a zero bias is how they disappear, and the
  redraw that hides a strip is a redraw with the bias dropped.
* `sub_0FEBCC` puts a portrait in each panel: `sub_0F992A` with index 0
  (Bub) and 1 (Bob) and **the chosen level as the variant** — indices 0
  and 1 are the only two with six of them — at sides **4 and 5** of the
  same `$8F:98EA` destination table the card uses at sides 0 and 1.
  Palettes, chars, mirroring and the CGRAM rows are all the card's.
* `$04DA`/`$04DC` are the two cursors, seeded from `$0A42 - 1` and
  `$0A44 - 1` -- which every start from the menu puts back to 3
  (8F:A702..A708), so only the tally's START carries the last levels
  over. Right and Left step them over 0..4 with a hard clamp at each
  end, **silently** (8F:EE23..EE3E). `$9080` — Start, A or B —
  confirms, setting `$04DE`/`$04E2` to 1 and `$04E0`/`$04E4` to 3, and
  queues $0C on slot 9 (8F:EE52..EE5E).
* Confirming runs `sub_0FEBF1`'s flash: every three frames it steps the
  flag on and redraws the strip **hidden**, putting the chosen level's
  own 2x2 block (`sub_0F977F` over `$8F:938A`, two cells into the strip
  per level) back over it on the even steps. It stops at six, which is
  an even one, so the number is left showing.
* Once both have answered, `$04D6` counts 90 frames down -- at the top
  of the loop, so from the frame after the second confirm (8F:EDF8..
  EE07) -- and `loc_0FECFF` fades the screen out over 32 frames
  (`sub_0F8410` on all 256 colours, as RESULTS, the tally, the card
  and the GAME OVER form also leave) and writes **`$0A42 = $04DA + 1`,
  `$0A44 = $04DC + 1`** — the two levels the cadence and gauge tables
  are indexed by.

Ported as `pb_hc_*` in `emit_menu` (the page list, marker tables,
level blocks and its own eight text colours, all found by the byte
signature of the instruction that reads them) plus `pb_vl_*` in
`emit_vscard` (the ten portrait blocks and the two positions), with
`HcStart`/`HcFrame`/`HcDraw` in lp_main.c. The screen is static between
events, so it bakes into the backdrop and `LP_FbClear` reproduces it.
On a mixed romset the checkerboard comes from the **menu's** image, not
the card's, because the text does.

**Verified against `lua/out/vl_idle_02.png`** (`lua/fx53_vslevel.lua`
walks the menu into 1P VS 2P and logs the cursors, the picked flags and
the blink counters as each player moves and confirms): built for
`ROMSET=us`, the port's whole 256x224 screen matches it with **not
one pixel differing** of 57344.

### …and the tally that closes a two-human match

`sub_0FE860`'s third face: `$051A` set, as on HANDICAP, but with one of
the loser flags the caller passed in B4/B6 on. `8F:E8B0` is the tell —
it leaves `$04E6` at 4 when both are clear and at 0 when either is set,
which is what tells the level select from the tally.

* The screen is HANDICAP's, minus the level select: the same
  checkerboard and the same two portraits, only two rows higher.
  `sub_0FE48F` takes side **`$051A` * 2** and **+ 1** of the
  destination table, so the card's row 8 becomes row 4 here, and the
  portrait's state is that player's loser flag — with `loc_0FEAAD`
  zeroing both when they agree, so a draw shows two winners.
* Over it goes page-list **7**: a VICTORY / DEFEAT / DRAW /
  PERCENTAGE OF VICTORY block down the middle, a "%" a side, and
  START and END along the bottom.
* **`$0960`/`$0962` are session wins and `$096C` session DRAWS**, not a
  game count: the tally's third row is the draws, and the divisor
  underneath the percentages is all three added up. The wins are BCD
  (`SED; ADC #1`, capped at $99, 80:FC3C..FC56) and `sub_0FE557`
  converts them; **the draws are a plain binary count** (`INC`, capped
  at $63, 80:FC69..FC72) and go into the sum as they are (8F:E583),
  so does the record compare (85:BBCA). `sub_0F8626` divides twice — value * 100 over the
  total for the whole part, then the remainder * 100 over it again for
  the two digits after, which `8F:E58E` rounds up on at 50. Two wins
  and a loss come out 067% and 033%.
* The numbers themselves are `sub_0F97A2`: `B2 + 1` digits most
  significant first, leading zeros blanked unless `B6` is set (the two
  percentages set it, which is why they read 067 and not 67), each
  digit one map block from `$8F:9334`. **That block is 1x2 in the
  US image and 2x2 in the Japanese one**, whose glyphs are
  two cells wide, and the destination steps by its width per digit --
  so the width, the height and the step are all read out of the
  routine rather than assumed.
* Left or Right **from either pad** toggles `$04DA` between START and
  END, and `sub_0FE6B2` redraws the capsule -- spec 9 of the menu's own
  capsule table -- around whichever it is. Start, A or B leaves through
  `loc_0FE76C`, which reads `$04DA`: zero calls `sub_0FED2E` for a
  fresh HANDICAP and another match, non-zero is `loc_0FE846`: the record
  (`sub_05BAC1`), music $24, RESULTS, and then the intro, as after any
  game. So two humans loop HANDICAP -> match -> tally -> HANDICAP until
  END (`lua/fx94_vs2end.lua`; this said "the mode menu" until
  2026-11-06, and the port did that).

Ported as `pb_tl_*` in `emit_menu` (the page list, the numbers' sources
and destinations, the digit blocks, the capsule) plus `pb_tl_side` in
`emit_vscard` (the two raised portrait positions), with
`TlStart`/`TlFrame`/`TlDraw` in lp_main.c. `pb_vs_t` gained `draws` for
`$096C`; the session record itself lives in lp_main, because
`pb_vs_match` clears the per-match copy and the screen shows the
session's.

**Verified against `lua/out/vt2c_20.png`** (`lua/fx54_vs2tally.lua`
plays a two-human match out with neither pad touched and logs what
`sub_0FE557` computes beside the raw counters): built for
`ROMSET=us` with the same 2-1-0 record, the port's whole 256x224
screen matches it with **not one pixel differing** of 57344. The path
into it -- a decided match, the banners, then this instead of the
character card -- was walked in the emulator on a build cut down to one
round; both its exits were walked too.

### The one pad, shared

The original gives each player a controller. The Loopy normally has
one, so **two-human play splits it** (a deviation the user approved):

| | aim | fire |
| --- | --- | --- |
| 1P | d-pad left/right | **L** |
| 2P | **C** and **D** | **R** |

It applies to a two-human round and to HANDICAP, and to nothing else:
1P alone, and a round against the computer, keep the ordinary scheme
(d-pad, A to fire, the shoulders for fine aim, up/down toward and away
from centre). Over those bits only — 1P still cranks the wheel on the
d-pad. The mouse plays no part: two players need the gamepad, and with
a mouse on the one port no gamepad is read. On HANDICAP 1P may also confirm with
Start, A or B, the way the original does. If a **second pad is plugged
in**, 2P plays the ordinary way on it instead, on both screens.

## The versus attract demo

The attract's rotation (`loc_008063`) counts `$0A6C` up and plays demo
2, 3, 4 or 5 by its old value `& 3`; 0 is **demo 2, a versus round**
(80:8085..80BB): `$0A6E` = 2, `$0824` = 2, no computer, round 1, and
`$0A70` = 1200 frames. Reset clears `$0000..$0B08` (85:8028..8041), so
`$0A6C` starts at 0 and the first attract pass after power-on plays it.
Everything else that makes it a demo hangs off `$0A6E`:

* **Input.** 85:EAA7 points `$0A94`/`$0A96` at the `{p1, p2}` entry 0 of
  the script table `$8C:830E` (US), and 8C:818C runs once a player a
  frame on `$0822` with its own count and pointer. No lead-in: the
  first pair loads on the first call.
* **Starting fields.** `sub_0C825D` gives the deal 68 cells and points
  four streams into bank $8C: P1's field `$881E`, P2's `$8841`, and the
  garbage stream `$8864` for both. `sub_0C828B` replaces every dealt
  colour (the RNG steps are still spent) from the field streams,
  backwards from +$22, low nibble first; 0 leaves the cell empty, but
  `$08A2` is still counted up for it (80:D934).
* **Ball colours.** `sub_0C821C` takes demo 2's two lists from
  `$8C:888A` (`$0A7A` P1, `$0A7C` P2), and 80:9E23 skips the P2 copy.
  80:BB2E biases both bubble counts.
* **Garbage.** `sub_00A8E8` picks a column as ever, marking `$089A`, and
  then `sub_0C82E8` (80:A935) swaps it for the next nibble of the
  player's stream; the colour, after its RNG step, likewise (80:A986).
  The stream is 19 column/colour pairs, and the reader has no end: past
  them it reads the colour table that follows.
* **Gauge.** `sub_00AB57` and `sub_00ABAD` use level 3 (80:AB8F, 80:ABBA).
* **Cadence and hurry-up.** `sub_00AB0C` and `sub_00EE9B` read the
  HANDICAP levels `$0A42`/`$0A44` as they stand -- and only a versus start
  from the menu writes them (8F:A702 sets 3), so after power-on they are
  **0**. `DEC : ASL` then makes X = $FFFE and the long reads take the
  word two bytes before each table, in bank $81: the cadence base is
  0x9AAC (US) / 0x6686 (JP), so the field never compresses in the demo,
  and the hurry step is 300 + 0xFFFF = 299 (US) or 300 + 0x8C9C (JP),
  which 80:EBBF's `DEC : BPL` reads as negative and leaves at once: in JP
  both players are in the hurry-up from their first idle frames. After a
  versus match the demo uses that match's levels.
* **Round start.** `sub_00EF83` and `sub_00EF5B` do nothing (80:EF61,
  80:EF89), so no ROUND card, and its two sounds are skipped (80:BBDD,
  80:BBF4). US 80:BB6E sends the versus song `$C5CF[$0824]` = $26 for a
  demo; JP sends it for any two humans (80:BAEC).
* **End.** Each frame the undecided round plays counts `$0A70` down
  (80:BDA3..BDB2); at 0, or when the round is decided and its end
  (`sub_00F272`, the banners) has run, 80:B976/B998 leave the match and
  the cycle goes to RESULTS (`loc_008196`). Start on either pad leaves
  for the title.

Port: `AttractVsStart` / the versus arm's `in_attract` branch in
`lp_main.c`, `pb_vs_t.demo` in `vs.c`, `pb_rain_t.demo` in `game.c`,
the data from `emit_demo` / `emit_vs` (pb_demo.h, pb_vs.h). Checked in
LoopyMSE (`SCENE=vsdemo FROM=n`) against the original's frames
(`lua/fx97_demos.lua`): both fields, the garbage, the aims and the
hurry-up identical at 44, 324, 924 and 1164 (the original's 120, 400,
1000 and 1240 counted from `$0A6E` changing), and in JP at 1164.

## Not yet traced

* `sub_0FBBF9`, the **versus ending** — ported; see "The versus ending"
  above.
* **The RESULTS screen** — ported; see "The RESULTS screen" above.
* **The two-human level select** (`sub_0FED2E`) -- ported; see
  "HANDICAP, the two-human level select" above.
* The **two-human round tally** (`sub_0FE557`) -- ported; see
  "...and the tally that closes a two-human match" above.
* **The computer's launcher crew** — ported; see "The computer's
  launcher crew" above.
* Nothing on the versus screen is unported now. What is left
  of the mode is the frame rate: see docs/perf.md.
* **The JP build has no computer arms at all**, and that is a real
  difference rather than a relocation. `sub_00AB57` and `sub_00ABAD`
  each have three arms in US — 1P a constant, two humans a table
  indexed by the player's level, a match with a computer in it a second
  table indexed by `$0B40`. JP's 80:AB2B ORs the mode with both
  computer levels and sends everything but a two-human round down the
  1P arms, so a JP computer match debits a flat **6** and credits a
  flat **3**. The extractor reads both constants and sets
  `PB_VS_G_CPU_FLAT`; `gauge()` in src/vs.c takes that path. (Reading
  the credit constant needs anchoring to the routine: `LDA $08EA,Y ;
  INC` also opens the two per-bubble sweep arms, which add 2.)

Traced and deliberately left out: `$0AC4` is "the stack has reached row
6" (`sub_05FAD9` ORs the eight cells at `$7FD260`), and `sub_05FBA7` is
the pair-scoring helper for planner states 12 and 14 — nothing in this
build ever writes the `$0AC0` that enters them, so the two-shot lookahead
is dead code.

## No aim tracer

Versus draws no dotted aim line, for either player. `loc_00BDC5`
branches on the mode `$0824`: the versus arm runs `sub_00BE5F` for
player 0 and then for player 2 and goes straight on, where the 1P arm
follows its one `sub_00BE5F` with `JSL sub_009BC5` at 80:BDE8 -- and
that is the tracer's only call site in the ROM. The SNES's own captures
agree: `lua/out/vs_play_*.png` show a clean field on both sides,
with only the rotating pointer above each launcher.

The port drew one for both players until 2026-09-03. Removing it also
took 5.5 ms off a versus frame -- the two tracers themselves, and the
dirty area they made the partial clear restore. See docs/disasm.md
"Aim tracer" for `$09FC`, the flag the 1P arm tests.

## The ROUND card

80:BBC7..BBD9: at `$098C` = $78 the versus arm loads `$B0` from
`$0992`, the match's round count, and calls `sub_00EF83` like 1P
does. Its `$0824` arm (80:EFA5..EFE2) picks the panel -- FINAL ROUND
(panel 1) when `$0992 - 1 == $0B42` for two humans, i.e. the last
round the cap allows, or when `$0992 >= 4` with a computer in the
match (`$0ABC | $0ABE`); otherwise panel 0 with the number -- and
draws it TWICE, at shadow `$0244` and `$0264`, eight cells either
side of the 1P card's `$0254`, the number under each. `$098A` and
`$09FE` are set with it and cleared at 80:BC1A as in 1P. Port:
`DrawSceneCardVs` inside the playfield cache, `scene_card` decided in
the versus loop (2026-09-05; the port drew no versus card before).
`$0992` is 1 in the first round: the port dealt once at the mode pick
and again after the character card, so its first card read ROUND 2
and `pb_vs_match_over`'s cap fired a round early -- the deal is the
round entry's alone now (`pb_vs_round` after the card, or after
HANDICAP has set the levels it reads).
