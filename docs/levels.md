# Level data — reverse-engineering notes

All discovered with the discovery-only Lua in `lua/` plus Python offset
work; the shipping extractor (`tools/extract_pb.py`) hard-codes the results
recorded here. Verified byte-exact against live WRAM for every round the
discovery walk reached (`tools/verify_levels.py`, 0 mismatches; see "Open
questions", all closed).

## Live grid (WRAM, both ROMs)

- Base **$7ED200** (WRAM dump offset 0x1D200), 16-bit cells.
- One 0x20-byte line per **row pair**: even row = 8 cells at +0x00, staggered
  odd row = 7 cells at +0x10 (each cell 2 bytes, low byte = colour code,
  high byte = flags/0).
- Rows above the ceiling hold sentinel `FF A0` cells (0x1D1C0, 0x1D1E0).
- **The table is indexed by round + 1** (`sub_00D813`, 80:D82B..D855):
  record 2 is round 1, and the loader substitutes index **1** when
  `$0AAA` marks the boss round -- so the round-100 cage is the record
  immediately before round 1's, and record 0 is attract demo 1's own
  field (`sub_00D813` multiplies index 0 for `$0A6E` == 1, 80:D82B..D830;
  verified against the live grid, lua/out/demo1_grid.bin, 2026-09-07).
  Each record is `[attr][34 nibble-packed bytes]`, which is why the
  grid of round 1 starts one byte after its record does.
- Codes translate through `sub_00D8E0`: under 9 stands, 9 rolls a colour
  at load, and 10 and up index a word table (10 -> 9 flame, 11 -> 11
  water, 12 -> 10 lightning, **13 -> 12, the boss cage**).
- Colour codes (low byte): **1=black, 2=red, 3=yellow, 4=green,
  5=purple, 6=orange, 7=blue, 8=silver**; the palette row and art each
  code draws with come from the ball sprite's own table at `$80:9E92`
  (docs/gfx.md "Ball art + palettes"). A and C in a record are the
  loader's specials (10 -> 9 flame, 12 -> 10 lightning, 11 -> 11 water,
  13 -> 12 the boss cage, above).
- A shot that sticks writes its colour into the cell (verified: green shot →
  `04` at row 4, col 4 = dump offset 0x1D248).

## Useful state flags (WRAM)

| Addr | Meaning |
|---|---|
| $7E920E | 0 in menus, 1 once the 1P game is entered |
| $7E1FFB | 1 during active play (0 while the ROUND card is up) — but it also dips during hurry-up moments, so don't use it alone as a "round cleared" signal |
| $7E08A2 | u16 bubbles-on-field count (30 at level 1 start; +1 per stick). The win check uses this, **not** a grid scan — editing the grid alone doesn't end a round |

## Ceiling compress and the deal (SOLVED, from the code)

The compress cadence is **not per-round data at all**, which is why no
ROM table held the measured sequence: it is computed from the field.

- `$7E08D2` = shots-until-compress, decremented per shot; at 0 the
  ceiling drops and `sub_00AB0C` reloads it (80:AB3C, the 1P path) with
  **`$08B2` + `$0B3E`** -- the difficulty code, 4 at the settings the
  port runs, plus `sub_00A8B9`'s population count of the colour mask in
  `$08AE`. It is recomputed at every reload, so the ceiling speeds up as
  colours leave the field.
- **`$08AE` is the reachable-colour mask** (`sub_00D71F` /
  `sub_00D778`): a flood fill from **row 11** -- the deadline row, empty
  in any live round -- through empty cells, over six neighbours, that
  records the colour of every bubble it runs into. The column is carried
  **doubled**, which is how the stagger is expressed: left and right are
  +-2 there and the four diagonals +-1, while the cell a state names is
  `dcol >> 1`, since the index is masked with `AND #$01FE`. The two
  parities therefore share a visited slot, and that sharing is part of
  the answer. The starting parity is the stagger phase (`$BC` =
  `$0856 ^ 1`). The fill steps one column outside either edge without
  marking (80:D787/D78E), so it can round the sides -- walling a bubble
  in takes a real pocket, not just a full row. The 0x60 step cap is
  time-slicing, not a limit: `sub_00D704` resumes the fill, and the mask
  is only consumed once it completes.
- Colour to bit is `$80:D6E6`: code 1 -> 0x80 down to code 8 -> 0x01,
  and **codes 9 and up are zero** -- orbs and the boss cage are never
  dealt.
- **The deal** (80:DCC6..DD11) divides its RNG (`$0332` through the
  hardware divider) by the population count and walks the mask from bit
  0 up -- colour 8 first -- taking the remainder'th set bit; the bit
  index is the colour code, and an empty mask returns 0.

Verified against the original on **30 real rounds**
(`lua/fx38_maskwatch.lua` walks them and logs the grid beside
`$08AE`, `$08B2` and `$08D2`): replaying each grid through
`pb_reach_mask` reproduces the mask **30 out of 30**, and
`pb_cadence_shots` reproduces the round's own `$08D2` **30 out of 30**.
Only the port's phase 0 matches a fresh round, which is what pins
`g->phase` to `$0856`.

**The old measured cadence table was sampling a random variable.** The
loader rolls a fresh colour for every ROM nibble 9 (see above), so two
runs of the same round can have different colour counts and different
cadences; the 99 values in `data/cadence_us.csv` were one roll each.
That is why 43 of them disagreed with a naive "colours present + 4", and
why the table is gone rather than re-derived.
- The drop's grid model (verified in dumps): every row shifts down one
  0x20-slot, the top row becomes 0xFF sentinels, and **the stagger phase
  flips** -- odd storage rows physically hold 8 cell slots, so a flush
  8-cell row keeps its cells while landing on the other storage parity.
  The core mirrors this exactly (pb_grid_compress).

Round-skipping trick (used by `lua/rip_round2.lua`): zero the grid,
write a same-colour pair at row 0 cols 3–4, set $7E08A2 = 2, fire straight
up; when the loaded colour matches (iterate colours from a savestate), the
trio pops, the count hits 0 and the next round loads. Detect the new round
by its known row-0 layout at $7ED200. Works identically on both ROMs.

The ROUND-card wipe **eats button edges** — a fire press during the wipe is
ignored even though aiming (level-triggered) works. Wait ~120 frames after
`$7E1FFB` flips before pressing fire. Fire = **B** (A and Y fire too,
80:BEC1..BF14); **L/R fine-step the aimer**; the hurry-up script
`$80:EE23` puts the banner up 300 idle frames in and fires the shot
itself at 630 (docs/disasm.md "Hurry-up").

## ROM level table

- One record = **35 bytes**: 34-byte grid + 1 trailing byte.
- Grid = 9 rows nibble-packed in reading order (8/7/8/7/8/7/8/7/8 = 68
  nibbles); nibble 0 = empty. 0xF never appears inside a grid (used by the
  table-end heuristic).
- Colour codes mostly match the live grid (2=red, 3=yellow, 4=green,
  7=blue; 1, 5, 6, 8 = the other standard colours), with three loader
  translations:
    - ROM code A (10) -> live 9: FLAME orb (from round 3)
    - ROM code C (12) -> live 10: LIGHTNING orb (from round 5)
    - ROM code B (11) -> live 11 unchanged: WATER orb (from round 8) --
      behaviour of all three in docs/specials.md
    - **ROM code 9 = randomiser**: rolls a random standard colour at level
      load (first used round 14; full per-code level census in
      docs/specials.md)
  Verified byte-exact against live grids for every walked round
  (tools/verify_levels.py: 0 mismatches, no content beyond the 9 stored
  rows anywhere).
- ~~Trailing byte~~ **SOLVED 2026-09-04: it is the LEADING byte of the
  next record, and it is the colour mask for that level's random
  cells.** `sub_00D813` reads the record as `[mask][34 nibble bytes]`:
  80:D855..D85B stores byte 0 into `$08AE,X` -- the reachable-colour
  mask the launcher deals from -- before it walks the nibbles from byte
  1 (80:D866). A nibble of 9 goes through `sub_00D8E0` (80:D8E7..D8EB):
  a step of `$0332` (`sub_05893D`) and then the ordinary deal
  `sub_00DC65`, which takes the nth set bit of `$08AE` -- so 0xFF (most
  levels) means any of the eight colours and level 5's 0x72 = bits 1, 4,
  5, 6 = colours 7, 4, 3 and 2. The extractor already emitted it as
  `pb_level_attr`; `pb_level_load` now deals from it through the same
  routine (src/level.c). The old note called it "trailing" because the
  99-record walk started one byte late.
- **US ROM: level 1 at file offset 0xBB7B** (LoROM $01:BB7B), 99 records,
  then 0xFF fill from 0xC904.
- **JP ROM: level 1 at file offset 0x8247**, 99 records, same format.
- **47 of 99 levels differ between the US and JP sets**
  (e.g. JP level 2 lacks the US version's bottom row; level 3 is
  identical). This is why `ROMSET=jp` produces genuinely different
  content, and why the extractor carries per-ROM offsets. (An earlier note
  said 48 — that count was inflated by a stderr-interleaving artifact in
  the comparison script.)

Decoder: `tools/decode_levels.py` (renders ASCII grids for eyeballing).

## The final stage: a boss battle (answered)

The table's 99 records are all the *puzzle* rounds. After round 99's
clear, the 1P mode ends with a **boss battle** (longplay ~1:20:14-1:23:00):
the hooded boss hangs top-centre inside the frame, ringed by orbiting pink
bubbles, in a palace backdrop; the player fires bubbles up at him under
different rules (no grid snap for the ring; the orbit rotates). Its data
and logic live outside the level table and are entirely un-reverse-
engineered -- a dedicated milestone item alongside the endings. So: 99
puzzle rounds + 1 boss stage = the "100 levels" of the marketing.

## Open questions

1. ~~Trailing-byte meaning~~ -- answered above (the random-cell colour
   mask).
3. ~~Colour-code -> palette mapping~~ -- read from `$80:9E92`
   (docs/gfx.md "Ball art + palettes").
4. ~~Verify a sample of decoded levels against live WRAM~~ -- done for
   every walked round (see the ROM level table section above).
