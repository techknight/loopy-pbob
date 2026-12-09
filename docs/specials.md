# Special bubbles — behaviour (engine-verified)

Measured on the US ROM with controlled poke experiments
(`lua/fx2_special.lua` … `fx8_drop.lua`; grids + screenshot bursts in
`lua/out/fx*`). All statements below are engine-verified unless
marked open.

## Identity and codes

Three special types, all "dark orb with an element symbol" sprites
(sprite-bank quads 1986/1988/1990, raw ROM art at 0x45EB9/0x464B9/0x46AB9):

| live code | ROM nibble | orb       | first appears |
|-----------|------------|-----------|---------------|
| 9         | A (10)     | FLAME     | round 3       |
| 10        | C (12)     | LIGHTNING | round 5       |
| 11        | B (11)     | WATER     | round 8       |

Cross-verified two ways: the round-3/5/8/19 live grids hold exactly those
codes at the cells where the corresponding orbs render (screenshots
`special_r03/05/08/19.png` vs `grid_us_r*.bin`), and the ROM records for
those levels hold the matching nibbles (A/C/B). The loader translation is
thus A→9, C→10, B passes through as 11 (and ROM 9 = randomiser,
see levels.md).

## Which levels contain them (ROM census, all 99 records)

- US set: FLAME (A) in 13 levels (3, 12, 16, 28, 33, 43, 49, 57, 68,
  73, 87, 93, 98); LIGHTNING (C) in 15 (5, 11, 17, 25, 31, 38, 48, 55,
  59, 66, 70, 74, 86, 91, 95); WATER (B) in 12 (8, 19, 24, 36, 41, 46,
  52, 62, 82, 83, 90, 97); randomiser (9) in 14 levels starting at 14.
- JP set: same water list; flame adds 78, randomiser adds 21 (its other
  differences lie in the standard-colour cells).

## Trigger rules

- **The fired shot sets an orb off by landing in a cell adjacent to it**
  (80:A167..A16C, `sub_00A24E`). The landing cell comes from the table at
  fire time and the shot is always written (80:A15C), so there is no
  head-on case. What fx2-A and fx7 read as one was a shot whose only
  anchor was the orb: the orb goes, the shot is stranded and falls, and
  the drop table pays it 20 (states 5/6, 80:A854). So the shot survives
  unless the zone covers it or it is left unanchored (fx3, fx4, fx8).
- **Detachment does NOT fire an orb** — an orb whose anchors pop falls
  inert and scores as a normal drop (fx9 "detach": pair pop + purple +
  hanging flame orb = 30 + 40, no 1000, no burn). fx8's apparent
  detach-trigger was really the shot landing side-adjacent to the orb:
  its score decomposes exactly as 1000 + 6x800 with the "popped" trio
  actually consumed by the burn.
- **A pop adjacent to a still-anchored orb does NOT fire it** when the
  shot itself lands out of reach — the orb stays on the field (fx2
  phase B).
- **No chain**: an orb destroyed by another orb's effect does not fire
  its own zone (fx2-A) — it scores 800 like any other burned bubble.
- Orbs have no colour for matching purposes; a shot resting next to one
  never pops through it.

## Scoring (from the ROM's adders — docs/disasm.md "Scoring")

Every award below is now read off the original's own code and tables;
the screen measurements that first produced them (fx9 + fx2-fx8) agree
wherever they reached, and the two places they did not are marked.

- Pop of n bubbles (shot included): the BCD table at `$85:BDB2`
  (`sub_05BD1A`) — 0, 0, 0, 30, 60, 120, 240, 480, 960, 1920, i.e.
  **30 x 2^(n-3)** for n under ten. **From ten up the doubling stops**:
  3800 for each whole ten plus 380 for each unit.
- Drop of k bubbles in one resolution: the BCD table at `$85:BE08`
  (`sub_05BDC6`) — **20 x 2^(k-1)**, with k **clamped to 17**, so 17 or
  more bubbles all pay 1,310,720.
- Orb trigger: **+1000 flat** per fired orb (`80:A17F`).
- Bubble destroyed by an effect (flame burn, lightning zap): **+800
  each** — `85:E5DE` pays it as the effect stepper writes an empty cell
  (orbs destroyed by another orb's zone count 800 too).
- Water-washed (recoloured) bubble: **+500 each** — the same site, on
  the tick that writes a non-empty cell. The orb's own cell is skipped.
- Clearing the field: a **time bonus**, not a flat 30000. `sub_05BE50`
  bands the round's elapsed seconds `$0844` ten at a time and reads
  `$85:BE7D`: 30000, 20000, 12000, 8000, 5000, 5000, 3000, 3000, 2000,
  2000, 1000, 1000, 500. The 30000 that got measured on round 1 was
  simply a clear inside ten seconds.
- The adders all saturate at **99,999,990**.

## Which orb fires (SOLVED from sub_00A24E, 2026-09-03)

**Exactly one.** 80:A16C runs `sub_00A24E` with `$B6` = 1, which probes
the six neighbours of the cell the shot stuck in -- **left, right,
up-left, up-right, down-left, down-right** -- and returns on its FIRST
one holding a code >= 9, with that code in `$0896,Y` and its cell in
`$089A,Y`. The caller fires that one and no other. This register used
to say every adjacent orb fired, which came from a field that only ever
had one beside the landing; the port now follows the probe order and
fires one.

(The same walk is what makes the boss fight work: code 0x0C matches
too, and 80:A17C sends it to the cage-hit path instead. A code 12 poked
into a normal round therefore scores 100,000 + the landing's own points
-- the "100,050-point event" the old notes recorded.)

## Effects

## The shapes, from the ROM (sub_05E358 / sub_05E58E)

The zones below were established by poke experiment; they are now read
from the game's own data, and they agree. `sub_05E358` points the effect
stepper at one of four scripts -- flame `$85:E7C7`, lightning `$E7FF`
and `$E82B`, water `$E857` -- and `sub_05E58E` walks it a record at a
time. A record is six bytes, `{delay, doubled-column offset, row
offset}`, the offsets measured from the orb's own cell with the stagger
parity in bit 0 of the column, and **a delay of zero ends the effect**
(85:E58F returns on it). That terminator gives flame 9 cells, lightning
7 and water 20, which is exactly what was measured.

**The delay is the point, not padding** (ported 2026-09-03, was
dropped until then): a zone arrives ONE CELL AT A TIME. The stepper
counts the delay down and, when it expires, takes the cell the last
record named and prepares the next; the first record waits 2 frames
(85:E385). Flame is 2,1,2,1,1,1,2,1,1 -- 12 frames over its nine cells;
lightning 2 then six sixes, 38 frames over seven, which is the bolt
visibly crossing the row; water 8 then nineteen ones, 27 frames, which
is the fall. Each cell pays as it is taken (800 destroyed, 500 washed,
the orb's own cell exempt) rather than in one lump, and a record that
lands outside the field names nothing but does NOT end the walk
(85:E5FF / 85:E604 put 0xFFFF in `$0A38` and step on).

**And the script is not what ends the effect** -- the SPRITE over it is
(docs/assets.md item 9): flame after its 20-frame animation, lightning
when the bolt has slid off the field two pixels a frame, water when its
column has poured past the floor. Shot state 14 waits on that, so an
orb holds the launcher for longer than its cells take.

**Lightning has two scripts and picks by the aim**: 85:E40D tests
`$08BE & 0x40`, so a bolt fired while aiming right of centre sweeps
*left* and vice versa. The old note called it "strictly leftward" -- the
probe runs simply always aimed the same way.

**FLAME (9)** — destroys an *upward fan* of hex-radius 2 around the orb:
its two side neighbours, both up-neighbours, and the full distance-2
upward arc (the row two above spans orb col −1..+1 in even-row terms; the
row one above spans 4 cells due to the hex offset). Nothing below the
orb's row is touched, and the fan does not extend past two rows up
(fx7: five full rows above, only two burned). Removed bubbles are
destroyed outright (seven kills pay 5,600, 800 each at 85:E5D2);
anything left unanchored then drops normally.

**LIGHTNING (10)** — destroys the orb's own row **from the orb to the wall
on one side**, chosen as the effect arms (above): a bolt sweeps left when
`$08BE` has bit 6 set, which is the aim right of centre, or dead centre
if the aim has not left it this round ($08BE starts at $40, 80:BADF). The
direction is latched, so moving the aim during the bolt changes nothing.
No effect on other rows. In fx3 and fx4 the sweep was leftward: an orb at
col 3 in a full row removed cols 0-3, and with material only to the right
only the orb itself vanished. Round 5's orbs are at (0,7), (4,0) and (8,7).

**WATER (11)** — a waterfall pours from the orb's cell straight down to
the field floor (clearly visible sprite column in the capture bursts,
`fx5_*_t*.png`). Every resting ball whose cell overlaps the orb's 16px
x-extent, all the way down and *through gaps*, is **recoloured to the
RAREST colour on the field** — nothing but the orb itself is removed
from the field. Read as "fixed red" from fx5/fx6 until 2026-09-07, when
the uncited-routine audit found the rule: `sub_00A302` (80:A302) counts
codes 1..8 over the player's first fourteen rows at the landing, the
shot included (80:A164; 80:A1F4 is reached only for a shot of code 9 or
more, which no deal produces), and as the
water arms `sub_05E703` (85:E455) decrements every count in place and
takes the smallest, ties to the lower code, absent colours never
(85:E709..E723); the result is `$0A3A`, copied into each washed cell
at 85:E63F. Red was simply the rarest colour in both captures. Only one
orb fires per landing and 80:A164 zeroes the census each time, so the
in-place decrement is never seen twice.
A +2000 score event was observed. The fired shot, if it comes to rest in
the wash column, is recoloured with the rest. Port:
`pb_game_colour_census` / `pb_game_water_colour` in game.c.

## Open details (minor)

- ~~Whether the triggering shot survives~~ — settled: it always lands
  (80:A15C), and goes only if the zone covers it or nothing holds it up.
- ~~Lightning's score event~~ — settled: the effect stepper pays per
  cell as it walks its script (800 destroyed, 500 washed), so the
  water +2000 that was read once is four washed bubbles.
- Live code 12 never occurs in level data: it is the **boss-ring
  bubble** (docs/boss.md), which is why poked 12s persisted. A landing
  beside one pays 100,000 (80:A17C, 80:A1C5); the poke run's 100,050 was
  never split, and where the 50 came from is not traced.
