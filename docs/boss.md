# Round 100: the boss battle (M7.5 recon)

Captured 2026-08-24 by walking all 99 rounds in-emulator
(`lua/fx16_boss.lua`, level-signature ground truth) and observing
round 100 hands-off, then with probe shots. Artifacts in `lua/out/`:
`post99_o01..45.png` (observation), `post99_p01..10.png` (probes),
`post99_w*.bin` (WRAM traces), `post99_vram*.bin` +
`post99_final_vram.bin` (boss/palace art for future extraction), and
savestates `round99.State`, `post99.State`, `post99_obs.State`.

## What it is

After round 99 clears (its completion pays a **+100,000 bonus**), a
"ROUND 100" card introduces the boss: the hooded Drunk (Bubble Bobble's
boss) hanging top-centre in a palace backdrop, ringed by purple
bubbles. The launcher plays as usual below.

## How it works (measured)

- **The same grid engine runs the fight, and there is no ring.** The
  sixteen bubbles are **live code C (12)** in the ordinary grid at
  $7ED200, in a fixed **cage**: left wall (col 0, rows 0-3), right wall
  (the last cell of rows 0-3, so cols 7/6/7/6 with the stagger), and the
  full 8-cell row 4 under the boss. They do not orbit, undulate or move
  at all -- the grid reads identically over 540 frames from two
  different entries, and not one pixel of them changes between frames
  (`lua/fx36_bossgrid.lua`, and the frame diffs behind
  `fx35_bosseyes.lua`). An earlier note here called it a ring that
  "orbits (rendering only)"; that was wrong, and the port had built an
  ellipse of sixteen orbiters out of it.
- **Row 4 seals the field.** Eight cells at a 12 px pitch span the whole
  96 px interior, so nothing ever reaches the boss or the walls above
  it: play happens in row 5 and below.
- **A hit is a special-orb trigger on code 12.** 80:A144 sticks the shot
  into the grid like any other, then `sub_00A24E` resolves it and
  `$0896,Y` comes back with the code of the special it touched: 9..11
  are the orbs, and **0x0C jumps to 80:A1B0** -- +100,000, `$0AB4` = -5
  (the cage flashes blue), HP--, and the shake or the death. So the hit
  is "land against the cage", not "thread a shot to the middle", and the
  cage cell is **not** consumed: sixteen cells all fight.
- **`sub_00A24E` is fully read now** (it used to be inferred). It probes
  the six neighbours of the cell the shot stuck in, in this order:
  **left, right, up-left, up-right, down-left, down-right** (80:A271
  onward, each `JSR sub_00A2C6` followed by a `BCS` out). `sub_00A2C6`
  bounds-checks the doubled column against 0x0F and the row against
  0x0E -- the same bounds the orb zone stepper has -- skips an empty or
  negative cell, and then tests `$B6`: **zero matches ANY occupied
  neighbour, non-zero only codes >= 9** (the `INC $B6 / DEC $B6 / BEQ`
  at 80:A2EC is a zero test that needs no load). The first match sets
  `$0896,Y` to the code and `$089A,Y` to the cell and returns carry
  set, and **the walk stops there** -- so exactly one neighbour is ever
  reported. 80:A16C, the ordinary landing, passes `$B6` = 1.
- **That settles whether a cage cell can be destroyed: nothing can.**
  Four things clear a cell, and none reaches a code 12:
  * the pop sweep (state 4) takes the group `sub_00D4E0` marked from
    the landed cell's own colour, and a shot is never colour 12;
  * the drop sweep (state 6) takes what `sub_00D5D0` found unanchored,
    and the cage's side walls run to row 0;
  * an orb's zone stepper writes into cells its script names, and a
    boss round has no orbs;
  * the hit path itself (80:A1B0) does not touch the cell.
  There is no special case for code 12 anywhere in that list -- it
  simply cannot be reached, which is why every run saw the ring
  unchanged.
- Measured end to end (`lua/fx37_bosshit.lua`): shots settling in
  row 5 took HP 12 -> 11 -> 10 -> 9 at +100,000 each; once row 5 filled,
  every later shot landed in rows 6+ and scored only its bounces. That
  is the fight -- keep popping row 5 clear so there is somewhere left to
  land against the cage, twelve times, before the timer runs out.
- This retroactively explains the old poke mysteries: **code 12 is the
  cage bubble type**, why poked C's persisted on normal rounds, and the
  "100,050-point event" seen when a shot landed next to one.
- **The boss is a sprite in the grid-empty centre** (rows 0-3, cols
  1-6), drawn over the bubbles.
- **Hurry-up runs during the fight**: with no input the countdown
  digits (the sprite bank's digits 1-5, previously unplaced) appear by
  the launcher and shots auto-fire on the usual cadence.
- **Failing restarts the fight**: after a stretch of aimless shots the
  round reset to a fresh 16-C ring with the score at 0 (continue
  semantics). **SOLVED: there is no boss-specific fail and no fight
  timer.** The only writer of `$0AAC` = 12 is `sub_05EECE` (85:EF00),
  called once from 80:BB2A at round start, so a "fresh ring, score 0"
  is the ordinary continue restarting round 100. The fail itself is
  the ordinary deadline: `sub_00C0EA` has no `$0AAA` gate, so the row
  that ends any round ends this one. What IS special is that the
  ceiling never comes down -- see below -- so the cage cannot be
  pushed onto the deadline row. **The boss fills the field itself
  instead**, which is the next bullet.
- **The flap rains garbage, exactly as a versus volley does.** This is
  what the wing-flap animation is FOR, and the port had only the
  animation.
  - `$0AAE` counts shots (`INC` at 80:A060) and `$0AB0` counts hits.
    Every reload ends at **state 0x10** (80:A625), whose handler is
    `sub_00A6DC`: with `$0AAE` >= 8 it looks at `$0AB2` -- zero starts
    the flap (`sub_05EF93`: `$0AA6` = the flap script, `$0AB2` = 1),
    positive waits, and **negative** (85:F025, the script's `$FFFE`
    writes `$FFFF` there) falls into loc_00A716, which clears `$0AB2`
    and `$0AAE` and jumps to **`loc_00A581`**. It stays in state 0x10 for the
    whole flap (80:A70F), so the launcher does not fire until the flap has paid.
    `lua/fx104_replay.lua` lost presses there on the original.
  - `loc_00A581` is the versus volley entered with a literal **4**:
    `$0896` = 0 (pick columns, do not fill them in order), `$0AAA` = 4,
    `$0892` = 4, `$089A` = 0, `sub_00A9F5` clears the carrier slots,
    sound 9 / `$B6` = 0x10, then state 11 -- `sub_00A5B5`, the same
    handler versus uses, one `sub_00A8E8` a frame. The bubbles land in
    the player's OWN field (`LDY $0822` throughout).
  - `$0AAA` = 4 is how `loc_00A5CF` knows whose volley just ended: it
    puts `$FFFF` back and goes to state 0x10 rather than the reload.
  - The third-hit trigger does not start a flap itself -- 80:A1B0 puts
    **`$8000`** in `$0AAE`, which is >= 8 unsigned, so the next state
    0x10 does.
  - Port: `pb_rain_t` (the volley and its carriers, factored out of
    `pb_game_t` so boss.c can have one), `pb_rain_one` = sub_00A8E8 in
    game.c, and `flap` as the ROM's three states rather than a busy
    flag. `SCENE=boss FROM=8` boots the fight one frame from the
    volley; captured, it puts four bubbles under the cage that
    `FROM=0` does not have.
- **A landing resolves the way it does in any other round, cage hit
  included.** Once the ball is in the grid, `sub_00A24E` probes the
  neighbours (80:A16C): a code 12 goes to `loc_00A1B0` for the hit --
  100,000, a point of HP, `$0AAE` armed -- and then **falls through to
  `loc_00A1A9` like everything else, which is state 3**. So a shot that
  fires the boss still has its own colour group counted, and a group of
  three or more starts the ordinary pop sweep; under three it is
  `loc_00A41F`, state 7, with no floater search at all. Nothing in
  states 3 to 6 tests `$0AAA`.
  - The port had been resolving a boss landing with a single
    `pb_grid_resolve` -- the whole group gone in one frame, no bursts,
    no fallers -- and returning early on a cage hit so the group was
    never counted. Both fixed: the sweeps are `pb_sweep_t` /
    `pb_sweep_step`, shared with the 1P and versus rounds, and the
    platform gives the fight the same `FxFromSwept` and the same pop
    and drop sounds.
  - The cage survives all of it, as the earlier reading said it must:
    a group is same-coloured so a code 12 can never join one, and the
    floater search can never strand one either -- the walls run from
    the ceiling row down and the floor row hangs off them.
- **The boss round never compresses.** `sub_00A426` reaches the
  shots-until-compress countdown past two gates, and `loc_00A43B` is
  the second: `LDA $0AAA : BEQ : JMP loc_00A4C9` jumps past the
  `DEC $08D2` entirely. (The first, 80:A432, is `LDA $0A6E : DEC :
  BNE`, which does the same for **attract demo 1** -- see
  docs/disasm.md "Attract".) The port matches: boss.c has no compress
  at all, and game.c has `no_compress`.

## The fight against the shot-state table (audit, 2026-09-04)

The boss round is the ordinary 1P round with `$0AAA` set, so the right
way to find what the port is missing is the shot-state table itself --
`$80:9FED`, seventeen `$0852,Y` handlers -- rather than the fight's own
routines. Every entry, whether it is reachable with `$0AAA` set, and
where the port stood:

| state | handler | in the fight? | port |
| --- | --- | --- | --- |
| 0 idle | `sub_00A725` | yes | ok -- the hurry auto-fire is `$08F6` |
| 1 fire | `sub_00A01C` | yes | **was missing the `$098C` gate** |
| 2 flight | `sub_00A09F` | yes | ok -- bounce +50 and its sound |
| 3 group | `sub_00A3DB` | yes | fixed 2026-09-04 |
| 4 pop | `sub_00A750` | yes | fixed 2026-09-04 |
| 5 find | `sub_00A7BF` | yes | fixed 2026-09-04 |
| 6 drop | `sub_00A7DB` | yes | fixed 2026-09-04 |
| 7 tail | `sub_00A426` | yes | ok -- `loc_00A43B` skips the compress |
| 8 top row | `sub_00A497` | **no** -- and not in any 1P round: 80:A46C..A474 reaches it only for versus and CHALLENGE, where it deals the row a compress vacated (docs/disasm.md "The states past a landing") | n/a |
| 9 reach | `sub_00A4F3` | yes | **was dealing wrongly** -- see below |
| 10 bank | `sub_00A53B` | yes, a no-op | n/a in 1P |
| 11 volley | `sub_00A5B5` | yes | fixed 2026-09-04 |
| 12 reload | `sub_00A5E3` | yes | ok; ends by setting state 0x10 |
| 13 orb sweep | `sub_00A33F` | **no** -- needs a fired orb, and the fight's deal cannot produce one | n/a |
| 14 orb effect | `sub_00A3B0` | **no**, same reason | n/a |
| 15 deal-in | `sub_00A661` | **no** -- reached only from state 12's `$0A48` arm, which is CHALLENGE | n/a |
| 16 boss | `sub_00A6DC` | yes | fixed 2026-09-04 |

Two more came out of it, both now ported:

- **The deal is forced.** `sub_00DC65` opens `LDA $0AAA : BEQ`, and in a
  boss round it does not read the reachable mask at all: it writes
  **`$7F`** into `$08AE` and deals from that. Bit (8 - code), so that is
  colours **8 down to 2 -- seven of them, and colour 1 never**. Which
  the fight needs: its field is cage alone at the start, and the real
  mask would be empty. The port had been rolling `1 + (entropy & 7)`,
  so it dealt colour 1 an eighth of the time and ignored the mask
  entirely. Now `pb_deal_from_mask(0x7F, ...)`.
- **The fight has the ordinary round intro.** `80:BB89` puts 0xA0 in
  `$098C` at every round start with no `$0AAA` gate; `80:BBB7` counts it
  down, runs `sub_00EF83` at 0x78, and plays the round-start sound at 0.
  State 1 refuses to fire while `$098C` stands (80:A036), and the round
  clock at 80:BCDE does not tick either. The port's boss round had no
  intro at all -- it opened straight into play with no card. Now
  `intro` on `pb_boss_t`, 160 frames, input wiped, card over the last
  120.
  - **SETTLED, and it was a port bug**: `sub_00EFF5` draws panel `$BC`
    and then, while `$BC` is zero, the number in `$BA`; `sub_00EF83`
    only ever sets `$BC` outside the `$0824 == 0` arm. So a 1P card is
    **always panel 0 plus the round number**, round 100 included, and
    **FINAL ROUND (panel 1) is the VERSUS card** -- the last game of a
    match. The port had been showing FINAL ROUND with no number from
    round 99 on since `b91b9df`, which asserted it without a trace.
    `lua/out/post99_o01.png` is the original's own round-100 intro
    and reads **ROUND 100**; the port's now diffs to zero against it
    (2069 white pixels, nothing either way).
- And the **hurry banner**: the fight ran the hurry script correctly but
  drew a `DrawFontText("HURRY!!")` stand-in over it. It now draws the
  same ROM banner every other round does (`DrawHurryBanner`, given the
  script step).

## `sub_0C8000`: the completion bonus (SOLVED)

80:BCAB runs it at clear tick 0x12C (300) in a boss round -- 120 frames
before the white-out starts -- and it is the whole game-completion
award, in five parts:

- `$09FE` = 0xFFFF, which makes 80:BDF7 jump past the block at 80:BDFC
  that reads the pad into `$083C`/`$0840` and toggles `$09FC` (the aim
  tracer) and `$0B00`: a **debug-key bypass**, invisible here.
- `$098A` = 0xFFFF, which makes 80:FE5C skip `sub_00FE91` (twice) and
  `sub_00FEBE` -- the object slots at `$09B8`..`$09E0` that
  `sub_00FCE9` / `sub_00FD02` arm when a shot sticks (80:A135,
  80:A160). Nothing can be landing during the clear sequence, so this
  is invisible too.
- the **tier** from `$0B3E` (the difficulty: 5 -> 2, 4 -> 1, 2 -> 0,
  anything else -> 3) with `$09F8` (the continue count) forcing 3;
- panel **`0x0D + tier`** through `sub_00F156` at shadow `$0244`;
- and the score, the word at `$8C:8062[tier]` pushed as the HIGH half
  of a BCD long: 50,000,000 / 10,000,000 / 1,000,000 / 500,000.

All three visible parts were already ported -- `pb_score_complete_tier`
has that exact tier ladder, `PB_CD_BONUS_PANEL` is the geometry table's
id 13 and `PB_CD_BONUS_SHADOW` is 0x244 -- so reading the routine
confirms the port rather than changing it. What it adds is the two
flags above, and that the panel table has four more entries than the
overlay note claimed (docs/disasm.md).

## Win condition and ending (measured, fx17/fx18)

- **Boss HP = $7E0AAC, starting at 12.** Every centre hit decrements it
  (and scores +100,000); a fight reset restores 12. Confirmed by
  poking HP to 1 and landing one hit: boss down.
- Hits only land while the path to the centre is clear; shots that
  brush the ring stick to it and progressively wall the boss off, so
  the real game is landing 12 hits before the field clogs and the
  **fight timer** runs out (the timeout is the fail that resets the
  ring with the score zeroed; the timer variable itself is outside the
  dumped WRAM window -- fights lasted ~60-75 s in our runs).
- **The cage pops** (found 2026-09-07 by the uncited-routine audit;
  port: `cage_step` in boss.c). Once HP is zero, state 16 (`sub_00A6DC`,
  80:A6F1..A6FA) runs `sub_0C8908` every frame and re-arms itself
  (80:A70F), so the shot machine never gets back to state 0. Phase 0
  (`sub_0C8923`): one cage cell a frame in the `$8C:8969` order -- row
  4 from the centre outward, then the walls bottom-up, left before
  right -- cleared, given colour 1's burst (`sub_00E13E`, $B4 = 1) and
  repainted; at the list's end `sub_00D5D0` marks what no longer hangs
  from the ceiling. Phase 1 (`sub_0C898B`): from cell $DE downward the
  first marked cell falls (`sub_00DDC1`), one a frame; at cell 0 the
  phase steps to 2. No sound, no score; the boss's own death animation
  runs alongside. `pb_boss_cage_pop` in pb_boss.h carries the order.
- **Victory sequence**: boss flash -> ROUND CLEAR panel -> time bonus
  ("7SEC 30000PTS" -- remaining seconds paying 30,000-class points) ->
  **SPECIAL BONUS 10,000,000 PTS** (which is `sub_0C8000`'s
  game-completion award, not a second one the fight pays: at the
  difficulty the port runs, that table entry is exactly 10,000,000 --
  the port had been paying it twice) -> a floating-bubble transition ->
  the treasure-hoard scene (chest, gold, a starred tome rising) ->
  animated CONGRATULATIONS -> the full staff credits with character
  vignettes. Captured end to end in `ending_01..90.png` +
  `ending_vram*.bin`; savestates `boss_down.State`, `ending_end.State`.

## The boss driver (SOLVED; port: src/boss.c, pb_boss.h)

`sub_05EF79`, gated on `$0AAA`, is the whole of the boss's own frame:
the fall, the animation script, the OAM build and a palette swap.

- **The animation script** lives at `$85:F3A7`, immediately after the
  OAM pointer table, and `sub_05F003` walks it with `$0AA4` as the pc,
  `$0AA2` as the frame countdown and `$0AA6` as the loop target. A
  positive word is `{frame + 1, duration}` and costs two words; the
  negatives cost one -- `$FFFF` jumps to the loop target and clears it,
  `$FFFE` sets `$0AB2`, `$FFFD` plays a sound and sets `$0AB8` to
  `$FDFF` (the death hop), anything else sets `$0ABA`. 61 words,
  identical in both ROMs. Four sequences:
  - **idle** (word 0): pose 0 for 16 frames, pose 1 for 16, looping.
  - **flap** (word 5, queued by `sub_05EF93`, which sets the *loop
    target* rather than the pc so it plays after the current idle pass):
    pose 2 for 16, 3/2 flickering three frames at a time, pose 2 for 16,
    then `$FFFE` and back to idle. `80:A6FC` starts it when `$0AAE`
    reaches 8 or a third hit forces `$0AAE` to `$8000` (`80:A1B0`), with
    `$0AB2` keeping it from re-triggering. **`$0AAE` counts shots
    FIRED**: its `INC` at `80:A060` is inside the fire routine
    `sub_00A01C` (80:A01C..A09E), not the landing path.
  - **shake** (word 0x15, `sub_05EFC3`): poses 4 and 6 eight frames each,
    four steps, back to idle. This is the hit reaction.
  - **death** (word 0x1E, `sub_05EFA8`): the same 4/6 shake twelve
    steps over, then `$FFFC`, pose 5 for 90 frames, the hop, and pose 7
    for **zero** frames -- a zero duration freezes the script, so the
    boss holds that pose while it falls.
  - **The hop's sound is id 0x1A.** 85:F036, the `$FFFD` arm, puts
    `$B6` = 0x1A and `$B4` = 9 into the sound ring (`sub_05B8BB`, the
    same shape the orb sounds use) before it sets `$0AB8` going.
- **`$0AB4` is the hit flash and `$0AAC` the HP**, and `sub_05F0EF`
  turns them into a palette. `80:A1D1` writes **-5** to `$0AB4` on a
  hit, scores 100,000, decrements the HP and starts the shake -- or the
  death at 0. `sub_05F0EF` copies 16 colours from `$88:F739` into the
  shadow at `$069A`: `+0x100` (a bright blue ramp) while the timer runs,
  else `+0x180`, `+0x1A0`, `+0x1C0` or `+0x1E0` as the HP is >= 9, >= 5,
  >= 1 or 0 (`sub_05F0D0`).
  **`sub_05F0EF` hands the palette over entirely once `$0A98` is
  running** (85:F127): it sets the CGRAM-dirty flag, calls
  `sub_0C89D1` and returns without touching the boss's own rows.
  `$0A98` is the **round-clear white-out**, started by 80:BCB6 when the
  clear clock `$098E` reaches 0x1A4 (420) -- and only in a boss round,
  where the sequence runs to 0x1EA (490) instead of a normal round's
  0x12C (300). `sub_0C89D1` INCs `$0A98` itself, so it self-runs:
  **under 0x21 it brightens every one of the 256 shadow colours by one
  step a channel a frame** (saturating, so 31 frames reach white),
  **from 0x21 to 0x41 it takes the LAST colour, darkens it once, and
  writes that one value into all 256** -- which works only because the
  first half already flattened everything to white. The port's
  `EndingFade()` darkens each entry independently, which from an
  all-white palette is the same thing, and `PB_CLEAR_FADE` /
  `PB_CLEAR_FINISH` are already those two frame numbers.

  **That row is the ring bubbles' own palette** -- they are grid code 12,
  canvas-painted out of CGRAM row 4 -- so the ring flashes blue on a hit
  and darkens as the boss weakens, which is exactly the "ring flashes
  blue" the observation captures recorded. Confirmed by poking the HP
  through its tiers and the timer through a flash in the round-100 state
  (`lua/fx34_bosspal2.lua`); the earlier attempt saw nothing only
  because it used `boss_r99.State`, which is round 99, where the boss
  tick never runs.
- **`$0ABA`** (the death script's `$FFFC`) swaps the boss's own OBJ row
  from `$82:FC18` to `$82:FC58` via `sub_05F13E`: the defeated colours,
  which is what turns the X-eyed face on. It is a palette change, not a
  different face sheet.
- **The fall** is `sub_05EFDE`: while `$0AB8` is non-zero it takes
  `+0x40` a frame and carries `$0AB6` with it, and when the sum reaches
  `$E000` (224 px) the boss stops and the bubble counters `$08A2`/`$08A4`
  are zeroed -- which is what clears the round. So the win is paid when
  the boss lands, not when its HP hits zero.

Ported in full: `anim_step`/`fall_step`/`pb_boss_ring_row` in src/boss.c
walk the ROM's own script table (`pb_boss_script`), and lp_main.c draws
the ring from code 12's canvas art (`pb_boss_ring_art`) in the row the
fight selects. The extracted ring bubble matches the original's to 2.6
mean absolute over its 136 opaque pixels, and the port's own render of
it is exact. Host tests cover the idle loop, the four HP tiers, the
shake and the death sequence end to end. The hop's sound is in now
(`PB_EV_HOP` -> `LP_SFX_BOSS_HOP`), and `$0AAE` counts shots FIRED, in
the fire branch, as the original does -- an older note here said the
port counted shots that stick, which has not been true for some time.

## Port status

Implemented (src/boss.c, `3b777be`): palace backdrop from the ROM theme
block (see docs/gfx.md -- the map is ROM data at the char stream's
end), the measured HP/scoring/timeout/win flow.

**The boss body now comes from its own OAM records** (`sub_05F074`),
not from tile-matched screenshots. The pointer table at `$85:F397`
(US file 0x2F397, JP 0x2F398) names 8 frames; each is a run of
6-byte pieces `{x | y<<8, tile | attr<<8, high-table word}` ended by
bit 15 of the first word. x/y are offsets from the boss base -- `$B0 =
0x60` plus the animated y in `$0AB6` -- the high word's bit 15 is the
16x16 size bit, attr bits 6/7 are the flips, and the tile is the boss
sheet's index + 0x80 (the sheet uploads at VRAM tile 0x180 and the
attr carries tile bit 8). Frame 0's nine body quads decode to exactly
the screenshot-matched `(0,2,4),(6,8,10),(12,14,32)` -- including the
odd 32 -- and the record offsets put them exactly where the port
already drew them, so the old placement was right; what it was missing
is the **three head pieces** (16x16 tile 0xC4 at (18,16), 8x8 0xEA at
(34,16) and 0xEB at (20,32)). Frames 1-4 animate the tail and boots,
5 and 7 are a second body (7 v-flipped) and 6 is frame 4 h-flipped.
The frame index `$0AA8` is set by the boss animation script at
`$85:F3A7`, which is now decoded and ported (below).

**Verified against the real round 100** (`post99_o03.png`, the
hands-off observation capture): rendering frame 0 from the records and
searching for it in the capture locks on at **(96, 24)** -- exactly the
ROM's `x = 0x60` base and the `$0AB6` the fight starts at (0x1800).

**The pupils were never a separate sprite.** The eye whites showing up
as a mismatch, and the port's blank-eyed boss, were one bug: the record
list is OAM order, where the *earlier* entry draws on top, and its first
three pieces are the face (the 16x16 tile 0xC4 at (18,16) plus 0xEA and
0xEB). Drawing the list forwards paints the body over them. The port now
walks it backwards and the face -- brows, pupils, beak -- matches the
original at **0.52 mean absolute** over the eye region, against 26.5
before. The same measurement caught the base: `BOSS_BASE_Y` was the
port's own 20 rather than the ROM's 24, so the whole body had been
sitting 4 px high.

Reaching round 100 in the port is the original's way -- the password
screen is ported (src/password.c, docs/disasm.md "Passwords") -- or
`SCENE=boss` (`FROM=` the shot counter) for a build that boots the
fight.

The fight is now the ordinary grid engine (src/boss.c holds a
`pb_grid_t`, `pb_shot_step` flies the shot and `pb_grid_resolve` pops
it), so the bespoke orbiters, their hitbox and their stuck-shot drift
are gone.

**And there is no fight timer.** Round 100 is an ordinary round with
`sub_05EF79` bolted on: the boss init at 85:EEDC..EF12 sets the HP, the
pose and the fall, and nothing else. So the clock is the round's own
`$0842`/`$0844`, losing is the deadline row `sub_00C0EA` tests, and the
win pays the ordinary field-clear bonus -- the ending's "7SEC 30000PTS"
is 7 seconds landing in the first band of `$85:BE7D`, which pays exactly
30,000. The port's 4500-frame timer, its timeout-resets-the-fight rule
and its flat 30,000-per-second are all gone; a lost fight now greys out
and goes to the continue screen sixty frames after the fade like any
round (`sub_00F5F3`). The ending that follows a win is the ROM's
nine-stage scene, ported (docs/disasm.md "The ending").

**The round-100 scene is just a theme.** `sub_00CA35` (80:CA6C) walks
the round to a group -- rounds 1-8 are group 0 and every seven after
that steps one -- and reads the theme from the word table at `$80:C5D7`.
That table has **fifteen** entries, and round 100 is group 14, whose
theme is the palace. So the boss round loads its backdrop, frame and
palettes through the ordinary theme loader like every other round; the
port's separate `PalaceBuild` is gone, and with it the missing frame.

Making room for the boss and cage palettes needed one observation: the
frame's map words only ever carry palette groups 2 and 3, and its 8bpp
pillars index CGRAM 41-46, which is inside group 2. Its groups 0-1
duplicate the backdrop block, which the port uploads separately, so that
half of the range was free. The whole round-100 screen now reads 3.2
mean absolute against the original, and a normal round's ROUND-card
screen is unchanged at 0.83.

## Open

1. ~~Ending art extraction from the captured VRAM~~ -- settled: the boss
   body, the palace and the ending's art all come from the ROM
   (`pb_ending.h`, docs/disasm.md "The ending").
2. ~~Whether the cage's code-12 cells can be destroyed~~ -- settled
   above from the four paths that clear a cell: none of them can name
   one.
3. ~~The exact fail trigger~~ -- settled above: there is none. The
   boss round is lost on the deadline row like any other, and the
   observed "reset" was the continue path. `sub_00A426` also proves
   the ceiling never compresses in it.
