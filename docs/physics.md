# Physics / controls (US ROM, NTSC)

Tools: `lua/fx10_aimvar.lua` … `fx13_walls.lua` (WRAM frame traces +
offline analysis); earlier partial probes in flight_scan/probe_aim/aim2.
The port implements everything in this file (src/shoot.c, src/game.c).

## Aim state (WRAM)

- **$08BA (u8): the logical aim step.** Centre = 64; pins at 4 and 124,
  i.e. **±60 steps**. One step = **1/256 turn (1.40625°)**.
- $08C2 (u16) = 352 x step + const (same variable, finer units).
  $08B6 = a related ramp counter.
- `$7E00BC` is only the *animated* arrow angle: it carries a shimmer
  sawtooth even at rest and eases after input stops — useless as the
  logical aim (this misled earlier probes).

## Controls

- **D-pad Left/Right: 3 steps per 4 held frames** (every frame except
  each cycle's 4th), effective immediately — short taps accumulate.
- **Shoulder R / L: exactly one fine step right / left per press.**
  (The old "L snaps to centre" observation was wrong.)
- Fire = B. Button *edges* are eaten during the round-card wipe and for
  ~120 frames after a savestate load; held directions still register.

## Velocity (from the code, sub_00A01C)

The fire routine reads the aim and indexes two 8.8 unit-vector tables
(80:A07F..A096):

    LDA $08BA,Y : AND #$007F : ASL : TAX
    LDA $818100,X : ASL : ASL : STA $0872,Y     ; vx = 4 * table
    LDA $818000,X : ASL : ASL : STA $0876,Y     ; vy = 4 * table

`$81:8100` is the cosine and `$81:8000` the sine, 128 entries over half a
turn at 256 = 1.0, and `sub_00A09F` moves the shot by **subtracting**
both from the position -- so the port's `x += vx` convention takes them
negated. `$08BA` starts at **0x40** (80:BAD0), which is exactly straight
up, steps by one (80:BF5C/BF5F) and is clamped to **[0x04, 0x7C]**
(80:BF60..BF71): sixty steps either side. Speed is a constant 4.0
px/frame.

The extractor emits the whole table from those two ROM addresses
(`pb_aim_vx` / `pb_aim_vy` in pb_physics.h) -- and they come out
byte-identical to the 122 numbers that had been sampled by hand, which
is a decent check on both.

**Two things this file used to claim are refuted by the code:**

- **There is no centre flat spot.** At the centre index the cosine is
  exactly zero, so straight up is vx = 0 -- but one step off centre the
  table already reads -6, i.e. vx = 24. The "|d| <= 6 fires straight up"
  reading came from samples with a gap at d = 7 and no code behind it.
- **There is no straight-up drift.** `$0872` is written once at fire and
  otherwise only negated by the two wall reflections (80:A0C7, 80:A0FE);
  `$0876` is written only at fire. No term adds a constant -4 to either.

Both had been implemented in the port and are now gone.

## Landing (sub_009D98) -- there is no collision test

The original never checks the flying ball against the settled ones. When
a shot is fired it already knows where it will land and how long it will
take, and 80:A121 simply counts the frames down and writes the bubble
into the cell:

    LDA $0886,Y : DEC : STA $0886,Y : BMI land   ; else keep flying
    ...
    LDX $087E,Y : LDA $0862,Y : STA $7FD200,X    ; the cell, directly

Both answers come from `sub_009D98` (80:9DAA..9E00), which runs whenever
the aim changes. The aim indexes a pointer table; each entry is a list of
**three-byte records `{probe cell, frames, landing cell}`**, ordered
along the shot's path. The walk stops at the first record whose probe
cell is **occupied**, or at the `0xFF` terminator -- which is the
ceiling -- and that record supplies the flight time (`* 4`, then halved
at fire, so `frames * 2`) and the landing cell. A cell byte is
`row << 4 | col << 1`.

There are **two complete sets**, one per stagger phase: the compress
toggles `$0856` (80:9D13) and 80:9DB2 picks `$81:8200` when it is zero
and `$8E:C000` when it is one. Between them they are 28,749 bytes over
121 reachable aims, and the port ships them verbatim (`pb_traj`,
`pb_traj_off`) and walks them the same way, treating the rows the
compress has swallowed as occupied the way the original's sentinel cells
are. That equivalence is now read off the code rather than assumed
(Phase 5, F2): the walk at 80:9DD0..9DE7 tests nothing but the grid --
`LDA $7FD200,X` with X = the record's probe cell OR the player's $0100
-- and the compress, `sub_009D06`, shifts the thirteen grid rows down a
slot (80:9D2B..9D76) and then writes the vacated top row as **$FFFF in
1P** (80:9D85, not in versus or CHALLENGE, where it is 0 and state 8
deals into it). So after n compresses grid rows 0..n-1 hold $FFFF, the
walk stops at the first record probing any of them, and `$0856` feeds
the walk only through its choice of table. The port's `r < g->ceil`,
with `ceil` counting the same shifts in `pb_grid_compress`, is that
test exactly.

So the port's `PB_STICK_DIST` contact radius and its nearest-free-cell
snap were both inventions standing in for a lookup. They are gone.

## Flight, walls, ceiling

- Shot slot observed at **$085A (x) / $085E (y)**, 8.8 fixed, screen
  pixels (slot-allocated; can move between runs — detect by the 4 px/f
  ramp pair). Launcher rest position (127, 180).
- **Wall bounce: pure reflection x' = 2L - x** at centre-x limits
  **L = 85.0 and 169.0** = launcher axis ±42 px (the gold frame's inner
  faces at 77/177 plus the 8 px ball radius). NOT the resting-grid
  edges: the flight corridor is narrower than the visible field.
- **Ceiling stick: when the centre enters the top row's band** (~8 px
  above the row-centre line), then snaps to a cell.
- Row 0 centres at screen y=32 (no compress); rows at 16 px pitch.

## Open

Nothing. Each of the four items this list used to carry was answered by
the code rather than measured:

1. ~~Ball-ball contact distance + the snap rule~~ -- there is neither:
   the landing is a table walk (`sub_009D98`, "Landing" above), and the
   port's contact radius and nearest-cell snap are gone.
2. ~~Aim step 7 (flat-spot boundary)~~ -- the aim is the ROM's own
   cos/sin tables at `$81:8000`/`$81:8100` (`pb_aim`, docs/disasm.md
   "Aiming"), so there is no boundary to fit.
3. ~~Hurry-up timing constants~~ -- the script at `$80:EE23`: the
   banner at 300 idle frames, the self-fire at 630 (docs/disasm.md
   "Hurry-up").
4. ~~The +1/-1 px slot ambiguity~~ -- the slot rests at `$085A/$085E` =
   0x7F00/0xB400, x 127 and y 180 in 8.8 (80:9E79..9E7F), which is what
   the port uses.
