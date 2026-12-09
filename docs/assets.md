# Asset fidelity rule and audit

**Project rule (2026-08-24):** every visual asset — sprites,
backgrounds, animation data, layers, text — must be extracted from the
user's SNES ROM at build time and reproduced accurately. Deviations are
permitted only where a specific Casio Loopy hardware constraint forces
one, and each such deviation requires explicit approval before it
ships. Audio joined the rule on 2026-09-05 (docs/audio.md): every song
and effect is decoded from the ROM's SPC700 sequence data at build time
-- its notes, their times and lengths and the pitch each sounds at. The
one hand-made element is the instrument-to-preset map
`assets/audio/instruments.toml`, because the Loopy's synth cannot play
the BRR samples the original uses; it is declared there, and the items
below say what else the conversion cannot carry.

The repository itself never contains ROM-derived bytes (BYO-ROM: the
extractor runs against the user's own image, hash-verified). Committed
"measured data" is limited to layout/placement facts (OAM positions,
tilemap arrangements, cadences) — and even those are being replaced by
the game's own ROM tables as they are found.

## Compliant today (ROM-derived; verified against captures)

- **Bubbles**: art + palette row per colour code from the ball
  sprite's own table `$80:9E92`; resting bubbles from the canvas
  painter's separate 8bpp art `$88:A8B9` (they are not the sprite
  quads); special orb art and their palette rows.
- **Launcher**: crew scripts, hatch, base wheel, rotating pointer, the
  original's dotted aim tracer -- **1P only, as in the ROM**: the tracer
  has one call site (80:BDED) and it is on the 1P arm of `loc_00BDC5`,
  so versus shows none (docs/disasm.md "Aim tracer") -- and the win/lose
  scripts (the latter data-verified only -- the capture harness cannot
  hold an aim key).
- **Field**: all 15 theme backdrops and per-theme frames from the
  loader's tables; grid pitch and origin.
- **Overlays**: ROUND / FINAL ROUND / ROUND CLEAR panels, HURRY banner
  and countdown digits driven by the ROM's own script `$80:EE23`.
- **HUD**: glyphs and their positions, from the composer at `$80:C051`
  rather than measured off a screen.
- **Title**: logo, starfield and its twinkle pages, font, text lines,
  PUSH START blink, character animation. **Menu** and the **attract
  demos** (ROM input replay).
- **Round 100**: the same scene as any round -- `sub_00CA35`'s walk puts
  it in group 14, whose theme is the palace, so backdrop, frame and
  palettes all come from the theme loader.
- **Boss**: body from its OAM records at `$85:F397`, in OAM order so
  the face draws over it, posed by the ROM's own animation script at
  `$85:F3A7` (idle, flap, hit shake, death) with the defeated palette
  the script swaps in; the cage bubbles from code 12's canvas art in
  the row `sub_05F0EF` picks, in the grid shape the fight uses;
  palace backdrop.
- **Input/timing**: aim stepping incl. the auto-repeat accumulator,
  and the hurry-up thresholds.
- **Losing**: the field greys out a bubble a frame, with the grey row
  from `$80:F252` (there is no GAME OVER panel in the original).

## Deviations to fix (no hardware constraint — extraction work owed)

1. ~~**The ending's short form**~~ — done. **`8F:C019` reads `$0B04`,
   the credit count, and only `>= 4` reaches the stage dispatch**;
   below it `loc_0FC0BD` is the whole ending. The old note here called
   it "one still picture", which was two misreadings: `sub_05B8BB` is
   the sound ring, not a loader, and `sub_0F81E4` writes the CGRAM
   shadow, not a screen. What the arm actually does is queue sound
   0x25, copy the roll's own three palette rows into CGRAM 20..31, and
   then hold a **blank** field for 0x334 frames — the prologue paints
   nothing and the boss's white-out fade left every colour at zero —
   before running `sub_0FC52F` and nothing else for 0x1464, so the
   credits roll over black. `loc_0FC120` closes it: one brightness-0
   frame for `sub_0F999B` + `sub_0F9849`, then a single page-list
   block held 0x258 frames, *TRY TO CLEAR WITH LESS CREDIT NEXT TIME.*

   Ported as `EdShortFrame` over `PB_ED_SHORT*` (pb_ending.h) and
   `pb_ed_msg` (pb_vscard.h, where that screen's font, palettes and
   checkerboard already live). **`SCENE=edshort` boots it and `FROM=`
   skips into it**, because reaching it honestly means clearing round
   100 on a password carrying NO credits (nibble 0): the arm is a
   second test away, and that one is what most players get instead.

   **The third arm is the usual short ending** (Phase 5, B4; ported as
   `ed.mid_form`, `SCENE=edmid`). 8F:C0BD reads `$0B06`, the "had
   credits" flag, which the reset clears (85:8028), **the mode menu
   sets whenever 1P PLAY or VS PLAY is picked** (8F:A6DE) and the
   password decoder sets from its credit nibble (8F:90F7). Nonzero --
   every game started from the menu, `lua/fx75_credflag.lua` --
   plays the dispatcher's stages 0 and 1 through `sub_0FC155`'s cues
   and then the same roll and message (`loc_0FC111`), which
   `lua/fx77_edmid.lua` ran from post99.State and the port plays by
   handing `EdFrame` over to `EdShortFrame`'s roll phase after stage 1
   (`PB_ED_MID_STAGES`, read off the arm by the extractor and checked
   against the dispatcher's own stage routines). The blank short form
   above is only a no-credit password's.

   **The Japanese build has neither** — 8F:BFE3 enters the dispatcher
   with no credit test and no such message exists in its page lists —
   so `PB_ED_SHORT` is 0 for the JP build, a genuine build difference like
   its missing computer gauge tables.
2. **Two ROMSETs build** (`us`, `jp`), each producing its own ROM from its
   own image. The European releases are not supported.
   Getting there took roughly a dozen US-centric assumptions out of the
   extractor across `a6b937d`, `0d168d9` and `7cb5bc8` -- nearly all of
   one kind: an address hardcoded where the code that uses it could
   have been read instead. The title and menu offset tables are gone
   entirely; `title_offsets()` and `menu_offsets()` walk the two
   modules, whose entry points are the JSLs the reset path takes at
   file 0x15 and 0x19.

   Two things in the title are still not code-derived, and are marked
   so in `tools/extract_pb.py`: the four text colours (whose loader is
   none of the module's five upload shapes) are found by their own byte
   content, which is identical in both images and unique in each;
   and `TITLE_SPRITES`, the ground-shadow ovals, is a transcribed OAM
   list.

   Genuine build differences, ported as such rather than worked around:
   JP has no computer attack-gauge tables (a flat 6 debit and 3 credit)
   and a kana password alphabet in two-cell glyphs. Two more, found
   later: JP has **no short-form ending** (item 1) and **no credit
   economy** at all (item 3 and *Additions*).

   **One of the same class survived to 2026-09-03** and is fixed:
   ending stage 3's falling-bubble attr and seed tables were hardcoded
   at `$8F:C6ED`/`$8F:C6FD`, which is US. They move — `$8F:C5EC`/`C5FC`
   in JP — so that build seeded
   eight falling bubbles from garbage and collected the wrong OBJ art
   behind them. They are read from their indexing instructions now (the
   copy that fills `$053A`, and the one attr load reached through it),
   with a range check so a wrong address cannot pass silently again.
   It was the compiler that noticed, truncating coordinates in the tens
   of thousands into a `uint8_t`; the `-Woverflow` warnings are gone and
   the US ROM is unchanged to the byte.
3. **Passwords** — DONE (docs/disasm.md "Passwords"). Codec in
   `src/password.c`, screen in `src/pb_password.h` + `PasswordBuild` /
   `PasswordFrame` / `PasswordInput`, the display state over the
   original's own banner (page-list 9 item 2, `PB_PW_BLK_SHOW`).

   The old note here owed two more things off that screen and both
   turned out to be mistakes. **There is no continue countdown**:
   `$04DE` and `$04E0` are the step timer and index of the mini-Bub's
   idle-blink script (8F:B1D2 reads `$8F:8671[$04E0]` into
   `sub_0F84B8`), which the port already runs as `pb_mn_idle`; the
   only timer on the screen is `$04F0`, a 600-frame auto-confirm that
   applies **after** a choice is made and **only** in versus (8F:B444).
   And the `CREDIT n` line's **char set is not unlocated** — the tail of
   `sub_0F999B` (8F:9B32) DMAs `$8D:EE71` to VRAM word 0x0D00 against a
   BG3 char base of 0, i.e. chars 0x1A0..0x1FF for ASCII 0x20..0x7F,
   which is exactly what `sub_0F8337`'s +0x180 lands on (docs/disasm.md
   "the strings are plain ASCII" already had it).

   The line itself is now in, together with the credit economy the port
   had been doing without: **the CREDIT line and the password display
   are mutually exclusive arms** of `LDA $0B04 : BNE` at 8F:B3B1 — with
   credits you get CONTINUE? and `CREDIT n` and confirming spends one
   (8F:B467's `DEC $0B04`), out of credits you get the password and
   then RESULTS. See the *Additions* entry below for what that changed
   and for the Japanese build, which has no such economy at all.
4. ~~**The versus ending's HDMA window**~~ — settled from the channel
   setup rather than from a frame, which is why it had sat: the left
   byte is 0 in every entry and the starfield behind it near-black, so
   no capture can separate the two orders. 8F:BD1B sets **DMAP6 = $01**,
   HDMA transfer mode 1 (two bytes, to B and B+1), and **BBAD6 = $26**,
   so the first data byte is `$2126` = WH0, window 1's **left** edge,
   and the second `$2127` = WH1, its **right**. The extractor's order
   was already this one; it now cites it. (The old note also named the
   table `$8F:BB33`, which is channel 7's gradient — the window's is
   `$8F:BB8E`, `STA $4362` at 8F:BD2C, and the extractor reads it from
   there.)
5. ~~**Data-verified only**~~ -- **SEEN RUNNING (2026-09-05, Phase 6).**
   The launcher crews' round-end win/lose scripts and the lose extras
   of character ids 2 and 8. `lua/fx79_endscripts.lua` plays a
   versus round against the computer at every level 1..10 (ids 1-8, 10,
   9) to a win and to a loss -- the loser's shots-until-compress held at
   1 -- and `fx80_1pwin.lua` clears a 1P round with the round-skip
   trick; fx62's real 1P game over covers the default crew's loss. From
   the frame `$0906` goes nonzero each run logs both crews' channel
   frames, their step timers, the sway, the loser mask and the OAM
   groups. `tools/crewcheck.py` replays the extracted scripts against
   those logs, counting a step in stepper runs read off the channel's
   own timer: **every channel of every run matches** -- the default
   crew's win dance (B 16-19 x5 with the +/-12 one-pixel-a-frame sway
   in `$0918`, A the 14-step hop) and loss (B 14/15 x8, A 12-15 then
   16-19 looping), and all ten characters' four ending scripts,
   including character 10's doubled `{19, 5}` step -- and the extras
   land in the group above the hatch (18 in 1P, 12 for versus P2) on
   exactly the frames channel A shows 12..14, a frame later as the OAM
   shadow always is, for ids 2 and 8 and never for the other eight.
   One thing the original does that the port does not: for some fifty
   frames after a versus round ends its main loop misses every other
   vblank (BizHawk's lag flag, alternate frames 25-79 in every run),
   so every crew step there lasts twice as long on screen. That is the
   SNES running out of time under the round-end work, not code; the
   port plays the same steps at the nominal rate.
6. **The pop burst and the falling bubbles** — **DONE** (2026-09-03).
   Noticed in play and found to be entirely absent and never previously
   recorded: nothing in this register or docs/disasm.md had it. The port
   used to resolve a shot in ONE frame — `pb_grid_resolve()` deleted the
   colour group, dropped the orphans, and `PB_EV_POP` / `PB_EV_DROP` did
   nothing but pick a sound. The original does none of that at once.

   **The pop sweep is shot state 4** (`80:A750`, handler table
   `$80:9FED`). `$0892,Y` walks the grid index down from 0xDE; unmarked
   cells (`$7F:D400`, the group mask) are skipped within the frame, and
   each MARKED one is cleared, credited, and then **the routine returns
   — one popped bubble per frame**. At the end it pays `sub_00AB57` and
   moves to state 5, which runs `sub_00D5D0` (the floater search),
   re-arms `$0892,Y` and enters state 6.

   **The drop sweep is shot state 6** (`80:A7DB`), the same shape: one
   FALLING bubble a frame, each crediting `sub_00ABAD`.

   Each swept bubble spawns an object:

   * **`sub_00E13E` — the burst.** A slot table at `$7F:D800` (frame),
     `$7F:D900` (art), `$7F:DA00`/`$7F:DB00` (x, y). Art is
     `$80:E05D[(colour - 1) * 2]` — a tile/attr word a colour, palette
     rows 0x30/0x32/0x34/0x36 over two tiles. `sub_00E18D` steps the
     frame and wraps at **0x12, so the burst is 18 frames**;
     `sub_00E1B4` renders it as **four 16x16 sprites an object**, the
     quartered ring expanding: `((frame - 2) >> 1) & 6` picks one of
     four steps, four frames each, and the step indexes `$80:E07D` for
     the quarters' offsets and `$80:E0BD` for their tiles and flips.
     x is `$80:E075[$0824*2|$0822]` plus the cell's own offset.
   * **`sub_00DDC1` — the faller.** A slot table at `$7F:F100`
     (velocity), `$7F:DC00` (kind), `$7F:D600`/`$7F:D700` (x, y 8.8),
     `$7F:F200` (the ball's own sprite attr from `$80:9E92`) — which is
     why a faller needs no art of its own. Kind 0. The mover at
     `80:DE90` adds **0x30 to the velocity every frame** and the
     velocity to y, and frees the slot once y passes **0xE000**.
   * **`sub_00DF19` — the popped bubble itself.** Called at `80:A782`,
     one instruction after the burst at `80:A77E`, so **every popped
     bubble spawns two objects, not one**. It is kind 2 in the same
     mover table, thrown UPWARD at velocity **0xFC7F** — so it rises,
     turns over and falls off the bottom under the same gravity. Its
     art is NOT the ball's: `sub_00DF79` walks `$80:DFA4[(colour - 1)
     * 8 + step]`, four OAM words a colour, **eight frames a step**
     (`$7F:DD00` the frame, `$7F:DE00` the step). Two tiles a colour
     used twice: the second pair is the first with the attribute's
     flip bits set, so the four steps are tile A, tile B, and both
     again rotated 180°. The art is the squashed, cross-eyed bubble
     face, quite unlike the round resting one.

   **What is in.** `pb_grid_mark_group()` / `pb_grid_mark_floaters()`
   answer the two questions WITHOUT removing anything, in the order the
   original's own sweeps take cells (grid index `(r << 4) | (c << 1)`
   walked downward from 0xDE, so bottom row first and right to left).
   `pb_game_t` gained the sweep state the two shot states are, and
   `pb_game_sweep()` takes one bubble a frame, credits the gauge per
   bubble, pays `sub_00AB57`'s debit at the end of the pop sweep and the
   drop table once at the end of the drop sweep. Firing, the versus
   latch, rain landing and commit banking are all gated on the sweep,
   because the original is in a shot state throughout. `lp_main.c` holds
   the object table (`FX_MAX 48`, `FxSpawn`/`FxStep`/`FxDraw`), and
   `tools/extract_pb.py` extracts the burst's 14 unique quads, its four
   step offsets, its per-colour variant and palette row, and the
   faller's gravity and floor.

   The step offsets are added to a PACKED `(y << 8 | x)` in the
   original, so the low byte's carry lands in y. It is decoded at
   extract time, which is exact rather than approximate: the burst
   anchors are 0x4E for one player and 0x0E / 0x8E for the two versus
   sides, and a field is eight cells at the 12 px pitch, so an anchored
   x runs 0x14..0xE8 — never under 8, where a 0xF8 entry would stop
   carrying, and never at 0xF0, where step 3's one positive entry would
   start.

   Verified in LoopyMSE: the burst renders at the popped cell in the
   bubble's own colour and expands through all four steps, and the
   fallers cascade one a frame. The four burst tables live in bank $80,
   which shifts between builds, so `FX_TABLES` lists them per ROM; the
   JP addresses are the operands of the very instructions that read
   them, and the JP image's decoded tables come out byte-identical to
   the US one.

   `sub_00DF19` was read and ported on the same day (2026-09-03), which
   is the piece that had been making a pop look thin: the burst alone
   is a puff of sparks, and it is the popped bubbles themselves flying
   up out of the field that carries it.

   The mover's kind-1 arm (`80:DED4`) was chased down from there and
   turned out to be item 7 below.

   The orbs' zone removals were the last of these, and are item 8.

7. **The garbage bubble's flight** — **DONE** (2026-09-03), found by
   asking what spawns the mover's kind-1 objects. Nothing in the sweeps
   does: `sub_00A8E8` does, the versus garbage rain, and the port had
   been popping each bubble into the field the instant it was chosen.

   `sub_00A8E8` FALLS THROUGH into `$80:A943` — they are one routine.
   It picks the column, rolls a colour, writes the cell into the grid
   (`80:A98C`), computes the cell's position (`sub_00A886`) and then
   calls **`sub_00DE13`**, which launches a carrier at the bottom of
   the field, `$80:DE43`'s `0xB0` below the ball frame's origin. The
   kind-1 arm at `80:DED4` counts its velocity down by 8 a frame,
   raises it 8 px (`80:DF11`) and sways x by a pixel on `(v & 0x1F)` —
   which cycles in fours, so it is a two-pixel sway, not a drift. The
   flight is `(0xB0 - the cell's y) >> 3` frames.

   The bubble is in the LOGICAL grid at once — the next one stacks on
   it and the deadline counts it — but it is not DRAWN until the
   carrier arrives. `sub_00AA16` queues the canvas blit for the same
   count in ten slots (`80:AA19`'s X runs 0x12 down to 0 in twos, and
   the search never tests slot 0, so a full queue overwrites it rather
   than dropping the bubble), and `sub_00AA68` lets **at most one
   appear a frame**: a slot whose turn comes while another is appearing
   is left at 0xFFFF and takes the next frame, which is why the test at
   the top of a slot is a sign test and not just a zero one. `$B8` says
   whether anything is still arriving, and shot state 11 stays up while
   it does — so a volley holds the launcher exactly as a sweep does.

   In the port `pb_game_t` carries the ten slots (the blit countdown
   and the carrier's velocity are the same bubble seen twice, so one
   array holds both), `pb_game_rain_fly()` runs both halves where state
   11 runs them, and `SceneGrid()` in lp_main.c is the grid AS DRAWN —
   the cache key and every routine that paints resting bubbles go
   through it, so the two cannot disagree about a cell. Verified in
   LoopyMSE with `SCENE=vs`: a volley climbs the field in a staggered
   line, one bubble a frame, and joins the mass as each arrives.

8. **The orb zones are walked, not applied** — **DONE** (2026-09-03).
   The zone shapes were already read from the ROM's own scripts; what
   was dropped was the **delay in every record**. A record is six bytes,
   `{delay, doubled-column offset, row offset}`, and the extractor kept
   only the two offsets, so the port wiped a whole zone in the frame the
   shot landed.

   `sub_05E58E` counts that delay down and, when it expires, takes the
   cell the LAST record named and prepares the next one -- so a zone
   arrives a cell at a time. The first record waits 2 frames (85:E385).
   Flame is 2,1,2,1,1,1,2,1,1 = 12 frames over nine cells; lightning is
   2 then six sixes = 38 over seven; water is 8 then nineteen ones = 27
   over twenty. Each cell pays as it is taken -- 800 destroyed
   (85:E5D2), 500 washed (85:E5CD) -- and the orb's own cell is exempt
   (the `CPX $0A3E` at 85:E5D5). A record that lands outside the field
   names nothing and the walk CONTINUES (85:E5FF, 85:E604 load 0xFFFF
   into `$0A38`); the port used to stop there, which with delays would
   also have cut the timing short.

   Shot state 14 (`80:A3B0`) waits on `$0A18` while this runs and only
   then counts the colour group, so the port defers that too: the sweep
   gained `PB_SWEEP_ORB` ahead of the pop and drop sweeps, which also
   gives the effect every gate the sweeps already had (no firing, no
   versus latch, no rain).

   Verified in LoopyMSE with a planted lightning orb in a full row: the
   row clears one cell every six frames away from the orb, +800 a cell,
   and the launcher waits for it.

   The effect's own SPRITE followed the same day and is item 9.

   The "which orb fires" question was settled the same day by reading
   `sub_00A24E` (docs/boss.md): it probes the six neighbours in a fixed
   order and returns on the FIRST holding a code >= 9, so **exactly one
   fires**. The port used to fire every adjacent one, which came from a
   measurement of a field that only ever had one; it follows the probe
   order now.

9. **The orb effects' sprites** — **DONE** (2026-09-03), and with them
   the thing that actually ENDS an effect. `sub_05E358` sets the
   sprite's position (`$0A1A`/`$0A1C` = the orb's cell + (0x4E, 0x1F),
   which is the burst's own anchor) and its art base (`$0A26` = 0x3E00
   flame, 0x3200 lightning, 0x3400 water -- OBJ palette rows 7, 1 and
   2); `sub_05E494` steps it and `sub_05E654` builds its OAM.

   * **Flame** walks `$85:E727`'s six `{frame, duration}` records --
     3,4,4,3,3,3 = **20 frames** -- and the zero at the end is what
     clears `$0A18` (85:E4C9). Each frame's id indexes `$85:E741` for a
     piece list: `[count]` then `{packed position, tile|attr}` pairs,
     one to six 16x16 sprites, the same packed-position decode the
     burst uses.
   * **Lightning** walks `$85:E7AD`'s two records the same way but
     LOOPS on the terminator (85:E4F4), and slides **two pixels a
     frame** the way its cell script sweeps: `$0A28` (the aim bit) picks
     left or right, and the effect ends when the bolt passes 0 or 0xF0
     (85:E528 / 85:E534).
   * **Water** has no piece list. It repeats ONE tile (0x1AE) down a
     column, 16 px apart, at most 11 of them and never below 0xE0
     (85:E6A6). `$0A1E` grows two steps a frame-pair to 0x0E and the
     column then falls eight pixels every other frame until it passes
     0xE0 (85:E565); its flip turns over every third frame (85:E57D).

   So the sprite outlasts the cell script by a few frames (flame: 20
   against 12) to a few dozen (lightning, water), and the port now waits
   for the sprite, as shot state 14 does.

   **The flame's palette was the one thing with nowhere to live.** The
   bolt and the water are drawn on ball rows 1 and 2, which the port
   already holds, but the flame is OBJ row 7 (CGRAM 15) and the
   framebuffer palette had no sixteen free entries: 0x10..0x8B is balls
   and backdrop, 0x8C..0xCB the frame. Its art reaches only ten colours
   (checked at extract time), so the card/panel palette moved to the
   four free entries above the frame's rows (`CARD_PAL_BASE` 0xCC) and
   the flame took the ten it vacated (`OFX_PAL_BASE` 0x04, using
   0x05..0x0E, with 0x0F still the aim dot).

   Verified in LoopyMSE with each orb planted and fired in turn: the
   flame blooms orange and white out of its cell, the bolt flies across
   the field clearing the row behind it, and the waterfall grows and
   pours off the bottom while the column under it turns red.

   The last two details followed the same day. **Lightning and water
   spawn a burst on the orb's own cell** as their effect is armed
   (85:E3F2, 85:E435) -- the flame does not -- and that burst is
   coloured by the ORB's code, which is why `$80:E05D` runs to twelve
   entries and not to the eight live colours ($80:E075 starting
   immediately after the twelfth is what says where it ends). The port
   was reaching that table through `pb_code_art[]`, which is only
   defined for colours; it indexes it by the code now, as the original
   does.

   **And each orb queues its own sound**: `sub_05E472` passes 0x15
   (flame), 0x16 (lightning) or 0x17 (water) to the sound ring at the
   top of `sub_05E358`, i.e. as the effect is armed, so a landing that
   fires more than one orb is heard more than once. The port played one
   `LP_SFX_ORB` for all three at the LANDING; it now has three gestures
   and fires them where the original does. The gestures themselves are
   the port's own, as every effect in `lp_sfx.c` is -- no ROM audio is
   extracted. The boss's cage hit, which had been borrowing that one
   orb sound, keeps it under its own name (`LP_SFX_BOSS_HIT`).

## Methodology (user directive, 2026-08-24; HARDENED 2026-09-01)

Emulator capture, observation, and measured reconstruction are not an
acceptable SOURCE for assets or behaviour. The ROM is to be fully
disassembled (65816) and graphics, timing, and logic pulled from the code
and the data structures it references; emulator runs may only VERIFY a
result that was derived from the disassembly first.

**2026-09-01, user directive: nothing further is to be implemented from
measurement at all.** Every value and behaviour must be traced to ROM
code or ROM data before it is written, and the routine or table cited in
the code comment and the commit message. If it cannot be traced, it does
not get implemented: leave it unported, say so, and add it to the debt
register below. The earlier allowance -- that existing measured constants
could stay until re-derived -- now means only that they are tolerated as
*flagged debt*; nothing new joins them.

This was prompted by measurement repeatedly producing confident, wrong
answers that then propagated: the boss "ring that orbits" (a static cage
in the ordinary grid, on which an ellipse renderer and an invented hitbox
were built), the boss "pupils are a separate sprite" (a draw-order bug),
and a per-second boss time bonus read off one screenshot when every other
time bonus in the game is a banded table.

Plan:

1. A tracing 65816 disassembler in tools/ — entry from the LoROM
   header vectors, recursive traversal with M/X flag tracking, known
   data regions annotated so code and data stay separated.
2. Title module first (the open defect): the title loop and NMI, the
   scroll register writes and their variables, the OAM build code and
   the character animation tables; the full 32-row starfield map.
3. Then the remaining deviations above, each from its routine: the aim
   arrow builder, HURRY/countdown, card/panel renderers, the ending
   sequence, the boss's orbit/hit/timer code, the theme loader (and
   round→theme table), the attract demo, passwords.

## Measurement debt register

Everything that shipped on a measurement rather than a ROM citation has
now been re-derived or deleted -- the aim tables and clamp, the landing,
the grid geometry and launcher slot, the compress cadence, the deal, the
orb effect shapes, the boss cage, its timer and time bonus, and the
synthetic fallback layout. What is left is one declared substitution and
one hardware constraint:

1. ~~The port's `entropy` stands in for the original's RNG~~ -- CLOSED
   2026-09-04. `$0332` is `sub_05893D` (85:893D): `x = x * 5 + 1`,
   sixteen bits, stepped every vblank (85:843E) and before most draws;
   the deal's dividend is 80:DCA0..DCA9's mix of it. `pb_rng_t` in
   src/pb.h is that word, every draw site cites its own reader
   (docs/disasm.md "Random numbers"), and the port's entropy is gone
   from the core. Two rules came out with it: an EMPTY reach mask
   deals from all eight colours (80:DC86..DC91), and a level's random
   cells deal from the record's leading byte (docs/levels.md).
2. ~~The hurry-up thresholds are the ROM's script (`$80:EE23`), but the
   boss round reuses them without that having been traced to the boss's
   own path.~~ Traced (Phase 5, F1): the boss round runs the same
   per-player frame routine, `sub_00BE5F`, which calls `sub_00EB87` at
   80:BFFE with no gate on the boss flag `$0AAA` (docs/disasm.md
   "Hurry-up"), so the thresholds are the boss's own.

Anything new must cite the routine or table it came from, per the
directive above.

## Hardware-constrained deviations (need approval)

1. ~~**Gold frame 512→256 box-filter**~~ -- **HISTORICAL, no longer in
   the build.** Approved 2026-08-24 on the belief that the SNES drew the
   frame on a hi-res 512-wide layer; it does not (docs/disasm.md "Display
   bands": no hi-res anywhere -- the frame is BG1's 4bpp and 8bpp chars
   at 256 wide), and since the frame has been read from `sub_00CDBE`'s
   own block the extractor decodes those chars as they are. Nothing is
   averaged; there is no deviation here.

2. ~~The opening's logo blend~~ -- **not a deviation after all**
   (2026-09-04). The character cards hand off to the title through
   colour math (the logo added onto the card, then a half blend). The
   Loopy has none, but under the logo the card holds only five distinct
   pixel classes and the logo sixteen colours, so every pair gets its
   own palette entry computed by the PPU's rules each frame
   (docs/disasm.md "The opening"). Exact; nothing to approve.

3. **The backdrop scroll on themes 2, 3 and 13** (found 2026-09-05,
   Phase 5, D6; docs/disasm.md "Backdrop animation"). On rounds 16-22,
   51-57 and 93-99 `sub_00D223` scrolls the backdrop's middle band
   (screen lines 32-165) every in-play frame -- a drift on 2 and 3, a
   four-frame step every ten frames on 13 -- and the round clear waits
   for it to come home. The state machine and that wait are ported
   frame-exact, and **the scroll is drawn too** (`BdScrollCompose`: the
   middle band, screen lines 32-165, read from the 256-row backdrop
   image at `line + $7FD184` whenever the scene composite is rebuilt,
   the pillars drawn over it, `$7FD184` in the scene key) -- but the
   port composes the backdrop and the resting bubbles once into a
   cached image and restores it every frame, and a backdrop that moves
   under the bubbles on most frames means recomposing that image on
   most frames of those twenty-one rounds, the very cost the cache
   removed (docs/perf.md). **Status: IMPLEMENTED, SHIPPED OFF
   (2026-09-05, user decision).** The code's default is on; the
   Makefile's `BDSCROLL ?= 0` turns it off. Measured the same day
   (`PROFILE=1 BDSCROLL=1 SCENE=round FROM=16`, the drift's fast
   stretch): 52-81 ms a frame, 12-19 fps, every frame over a field,
   against 17 ms with it off -- the cost is the resting bubbles redrawn
   at every rebuild, not the band copy. Those rounds meanwhile show the
   scroll's rest position and keep the original's clear timing.

4. **The ending's CONGRATULATIONS: the letters the OBJ budget refuses**
   (2026-09-05, docs/perf.md pass 14). The chest scene's sparkles,
   characters and letters are OAM sprites on the SNES and are OAM
   sprites in the port now, but the fifteen letters on their resting
   row are 240 sprite pixels on one scanline against the 128 the Loopy
   fetches (perf.md pass 11), so each frame offers them to the OAM in
   slot order while a per-line tally allows and draws the rest into
   the bitmap -- seven of the fifteen on the resting row. Pixel-
   identical to the software rendering at every held frame (600, 1225,
   1500 of the stage), and the alternative on a console is letters
   missing. The one visible consequence: a software letter lies UNDER
   an OBJ sparkle where the two cross, where the SNES has the letter
   on top. That needs a letter refused (seven or more others on its
   lines) and a sparkle on those same lines, which only the wave's
   first bottom offers (letters at y 0x60..0x80 over the fallen
   sparkles at y 98-122, for a few frames); never on the resting row,
   where no sparkle reaches. **Status: SHIPPED, APPROVED 2026-09-05.**

5. **The title's starfield stands still** (2026-09-07, user decision).
   The title loop scrolls BG2 a pixel a frame both ways (8F:A4F7); the
   port's scrolled backdrop is a whole-surface restore and blit every
   frame, 17 ms of copy on the console, so the title ran at half rate
   there. Makefile `TITLESTILL` (shipped 1 until 2026-11-14): the starfield is one still
   picture -- no scroll, and since 2026-09-07 (second decision) no
   twinkle either, whose page swap every sixteen frames was the same
   whole-surface restore and blit; the two characters' scripts play as
   they do. `TITLESTILL=0` restores both. **Status: SHIPPED OFF** since 2026-11-14,
   restored (docs/perf.md pass 55: the field on BG1, scrolled and
   swapped by the hardware, frame-identical to the original's rendering;
   `TITLESTILL` ships 0).

6. **The Taito mark without its zoom** (2026-09-07, user decision).
   The intro zooms the mark from nothing to 1:1 at 4 a frame
   (8F:9CCE); the port renders that zoom in software, a full screen a
   frame. Makefile `LOGOSTILL` (shipped 1 until 2026-11-14): the mark is drawn at its
   final size from the first frame, once, and the zoom's frames pass
   as they did, so the screen lasts as long. `LOGOSTILL=0` restores the
   zoom. **Status: SHIPPED OFF** since 2026-11-14, restored (docs/perf.md
   pass 56: the zoom drawn only where the mark is, frame-identical;
   `LOGOSTILL` ships 0).

7. **The bubbles' glint on one pick in four** (2026-09-07, user
   decision). `sub_00FDB6` picks a bubble from the RNG and plays the
   trapped creature's stir over it -- the OBJ ball art is the creature's
   second frame, a mouth or an eye moved, shown six frames on, six off,
   six on -- one bubble after another; the port redraws that bubble over
   the cached field on every frame it shows. Makefile
   `GLINTDIV` (ships 4): of the picks that land on a bubble, one in
   GLINTDIV is shown. The picks themselves, and so the RNG the deals
   share, are unchanged. `GLINTDIV=1` restores every glint. **Status:
   SHIPPED ON.**

8. **A quarter of a popped group's creatures fly out** (2026-09-07,
   user decision). 80:A782 throws a copy of every popped bubble upward
   beside its burst (80:A77E). Makefile `POPDIV` (ships 4): one in
   POPDIV of a group's creatures flies out -- never fewer than one,
   rounded up -- and they are the group's lowest bubbles; the bursts
   play for every bubble as before. `POPDIV=1` restores every creature.
   In versus (`POPVS`, ships 1, user decision the same day) one creature
   a group, the lowest; `POPVS=0` leaves versus to POPDIV. **Status:
   SHIPPED ON.**

9. **The hurry-up badge shown once** (2026-09-07, user decision). The
   ROM's script ($80:EE23) alternates thirty frames of HURRY UP!! with
   thirty of a digit, 6 down to 2, and a sixth badge before the
   auto-fire. Every switch is a strip redrawn, kept and blitted, on
   what is usually an aiming frame -- a doubled field every half second
   of the countdown, the last hitch in 1P on the console. Makefile
   `HURRYHOLD` (ships 1): the badge once, then each digit held for the
   sixty frames the original spent alternating; the digits appear on
   the same frames with the same beeps, and the sixth badge is held as
   the 2. `HURRYHOLD=0` restores the alternation. **Status: SHIPPED
   ON.**

10. **The pre-compress tremble left out** (2026-09-07, user decision).
   sub_00D2E4 lifts the field 2 px for the last two shots before a
   compress and drops it back for one frame in sixteen, then one in
   eight (docs/disasm.md "The pre-compress tremble"; SNES-verified). In
   the port every drop is two full field rebuilds, ~45 ms apiece on the
   console, and the user judged it "awful" there. Makefile `TREMBLEFX`
   (ships 0): the field stays put; the warning sound $09 keeps its ROM
   frame (two shots to go). `TREMBLEFX=1` restores it, as do the test
   hooks `TREMBLE=1/2`. **Status: SHIPPED OFF.** A cheap vertical-shift
   path for the drop frames is the way back if it is ever wanted.

11. **A game cannot be started from pad 2** (2026-11-06, user decision;
   a scope choice, not a hardware limit). The original's title takes
   Start on either pad (8F:A392..A39A, `$051C` = -1), and then the menu
   runs on that pad with the blue cursor (8F:A576..A57C), 1P and
   CHALLENGE run as player index 2 (80:8214..8223, 80:8279..8288), a
   computer match seats the computer on the left (8F:A71A..A725), and
   GAME OVER shows BOB (docs/disasm.md). The port's title and menu read
   pad 1, player index 2 and a computer on the left do not exist, and
   GAME OVER always shows BUB. Sharing one pad between two players
   (docs/vs.md "The one pad, shared") and pad 2 in a versus match both
   still work. **Status: NOT PORTED, declared.**

12. **The versus attract demo is left out** (2026-11-07, user decision; a
   scope choice). The original rotates through four demos, and slot 2 is a
   versus match with its own two scripts (80:806B, the pointer table at
   `$8C:830E`). The port plays only the three 1P ones (rotation demos 3, 4
   and 5), since versus is the heaviest thing the console draws.
   **Status: PORTED** since 2026-11-14 (docs/vs.md "The versus
   attract demo": the rotation's four slots, the versus one first after
   power-on, frame-identical to the original's in LoopyMSE).

   Proposed with these and NOT taken: a black backdrop behind the versus
   fields. The clear and the blit cost per byte moved whatever the bytes
   hold (docs/perf.md, the bus), so it would buy nothing measurable.

13. **Fallers and garbage carriers drawn over the field** (2026-11-08,
   user decision; a performance choice). Both take the ball's attribute
   `$80:9E92` unchanged (80:DE0A, 80:DE83), OBJ priority 0, so on the
   SNES they pass behind everything BG1 draws -- the resting bubbles,
   the frame, the rail, the launcher wheel -- and show only over the
   theme backdrop. The port draws them as ordinary sprites, in front.
   Tried the same day: a per-pixel test against the field image, with
   open cells copied straight, cost about twice the faller drawing
   (LoopyMSE, round 16 replay: 0.8 -> 1.6 ms a frame with fallers,
   worst frame 2 -> 4-6 ms; the console runs two to four times that).
   The draw order between effects and the SNES's 80-sprite budget,
   which drops sprites in very big pops, are left out with it.
   **Status: NOT PORTED, declared.**

## Audio: what the synth cannot carry (declared 2026-09-05)

The reduction tools/pb_audio.py performs, each reported per sound by
its `--report`:

- **Timbre** is a preset chosen by description (the map above); the
  original's samples do not exist on the Loopy.
- **Three music channels** (6, 4 and 4 notes) hold a song's three
  most-played programs; notes of any other program are dropped (the
  round music loses 53 of 748, the ending 578 of 2332). One effect
  channel plays one effect at a time -- which is the original's own
  slot 9 (a new effect stops the last).
- **Velocity, per-voice volume, vibrato, tremolo, portamento, echo and
  fine tune under half a semitone** have no counterpart: the synth's
  velocity is binary and its channels have no volume.
- **Slot volume fades** ($F0..$F3) become the library's fade only when
  they fade the song; the master volume ($F4) is a no-op.
- **The ending layers a second looping piece** (sound $19 on slot 9
  under the music, 8F:C1E1) that the synth's one sequencer cannot
  play; it is dropped.
- **The alternate block C** the original uploads for fourteen rounds
  swaps two effect samples; the presets do not follow.

## Additions (not in the original — flag, not art)

- **The Sticker Shock splash** (2026-11-07, user decision). Before the intro
  the screen fades in to the event's mark, its name and its address on navy,
  with the build's version at the lower right, holds two seconds and fades
  out. It is LoopyAttorney's, none of it from the ROM
  (`platform/lp_splash.c`; `SPLASH=0` leaves it out; the version is the newest
  `v*` tag, v0.0 before the first).
- **The CREDIT count in decimal** (2026-09-07, user decision). The
  continue screen's `sub_0FB4EE` prints the count as ONE character of
  the ASCII font, `0x1B0 + ($0B04 & 15)`, so anything past nine is the
  glyph after the digits: thirteen credits read "CREDIT =" on the SNES
  (lua/fx88_credit13.lua, out/credit13_0256.png), and a password can
  hand out up to 99. Makefile `CREDITDIGITS` (ships 1): ten and up draw
  the tens digit in the original's cell and the units one cell right,
  same font, same palette. `CREDITDIGITS=0` restores the glyph.
  **Status: SHIPPED ON.**
- **CONTROLLER SELECT for the Loopy's pad** (2026-11-08, user decision).
  The rows the original labels with a circled Y and X are the Loopy's C
  and D (they always stood in for them), and now say so: the circled C
  and D are generated by the extractor from the ROM's circled B -- its
  ring as it is, the letter redrawn in the same strokes. The layout on
  the left is saved in SRAM (its own block) and used in every mode but
  1P VS 2P, which keeps its fixed shared-pad keys (1P: d-pad and L; 2P:
  C, D and R). The 2P column, its header and its mini-Bub are gone; in
  their place the right half explains those 1P VS 2P keys, in the ROM's
  own ASCII font (the credit roll's) and the menu's text colours. The
  code still reads a second pad for 2P (the registers report up to
  four), but the Loopy has one controller port and no multi-tap was
  ever released, so the screen does not mention it. HANDICAP, the
  two-human level select, carries the same explanation under its
  panels (2026-11-14, the user's request; `HcHelp`): the shared pad,
  then each side's aim and fire keys under its own panel -- the keys
  that also pick and confirm the level there.
- **The password caret shows at once after an edit** (2026-11-08, the
  user's request). The caret is the slot being filled blinking: shown
  for 30 frames, hidden for 30 (`sub_0FB625`, 8F:B62D; tick `$04D6`,
  phase `$04EA`). An edit in the original leaves the blink where it
  was. Typing the sixth symbol leaves the caret on that slot, since
  there is no seventh, so the symbol could stay hidden for up to half a
  second and read as the game not taking it. Entering a symbol, moving
  the caret with the arrow cells or deleting now restarts the blink in
  its shown half (`PwCaretShow`), so the slot shows at once and then
  blinks as before.
- **The XN-110 mouse, end to end** (2026-11-14, the user's request: "no
  mouse support rather than incomplete mouse support"). The console has
  one controller port, so with a mouse on it the gamepad is not read at
  all, and everything one player does takes the mouse:
  - in a round, motion aims (the fine step, below) and the left button
    fires;
  - on every screen that chooses -- the mode menu's three pages, OPTION,
    CONTROLLER SELECT, the password entry, CONTINUE? -- an arrow pointer
    (the port's own art, drawn over the screen) moves the screen's own
    cursor to the item it is moved onto, with the cursor's own sound,
    and a left click on an item picks it: on a setting of OPTION or a
    row of CONTROLLER SELECT the click steps the value on, as A and
    Right do;
  - the right button is Start everywhere: PAUSE, and every screen Start
    leaves or skips; a left click also skips the intro and the cards and
    leaves the title, the character card, GAME OVER and RESULTS.

  1P VS 2P is two players on one gamepad, so it and its HANDICAP and
  tally screens stay the gamepad's. The controller scan follows the
  device: with a mouse present it is the mouse's alone, because under
  the boot's both-kinds scan the XN-110's counters never count
  (loopy-maniac's console probe; `LP_VideoScanMouse`). No menu has a
  "back" (the original's have none; the password screen's GO BACK is
  its own cell).
- **The crank pose for mouse aiming** (2026-11-08, user decision). The
  XN-110 mouse aims through the shoulders' fine step, and on the SNES a
  fine press alone turns the wheel without Bub's crank pose (the flag is
  set only while a direction is held, 80:BFAF..BFC4). Mouse motion shows
  the pose as a held direction does (`PB_IN_MOUSE`).
- ~~The title-screen CONTINUE line (SRAM feature, rendered with the ROM
  font)~~ — RETIRED 2026-09-02. It stood in for the original's continue
  mechanism until the password system was reverse-engineered; the menu's
  CONTINUE now opens the original's own password screen. SRAM keeps the
  high score and the best round reached, which is a record, not a
  shortcut.
- ~~The game-over "PUSH START" prompt~~ — RETIRED 2026-09-04. The
  original has no GAME OVER panel and waits for nothing: after the grey
  fade `sub_00F5F3` holds sixty frames and the round exit goes to the
  continue screen by itself (docs/disasm.md "The loss, to the continue
  screen"). The port does the same now, for the boss fight too.
- ~~The pause's music: `sub_00C218` pauses and resumes the driver's
  track in place (op 2); the sound library has no resume, so the port
  stops the track and starts it over.~~ -- RETIRED 2026-09-05. The
  library pauses and resumes its sequencer in place (`LPS_MusicPause`,
  driven by bit 7 of the slot-2 id exactly as `sub_1476` reads it),
  and the pause sound plays on the effect channel over the held
  track, as sound 20 plays on slot 2 over the driver's frozen voices.
  (Until this date sound 20 was baked as a SONG, because the driver
  plays it on a music slot, so "pause" replaced the track with the
  pause jingle and the resume had nothing to resume -- found on real
  hardware, where the music never came back after a pause.)

- ~~**Unlimited continues**~~ — RETIRED 2026-09-03: the user asked for
  the original's credit economy back, and it is in. Game over now goes
  to the continue screen the ROM's own way — 8F:B3B1 branches on
  `$0B04`, and **with credits left** it shows CONTINUE? over a
  `CREDIT n` line (sub_0FB4EE prints the ASCII run at `$8F:B119` into
  BG3 cell 0x618 and the digit `0x1B0 + ($0B04 & 15)` at 0x626, both on
  the ending's font and the 2bpp palette row `$09FA` names), a YES
  spends one (8F:B467) after the screen has held
  `PB_VQ_PICK_HOLD` frames so you can watch it go, and **at zero** the
  screen hands back the password and leaves through `sub_0FF331`, the
  RESULTS screen. `SCENE=continue` boots it, `FROM=` being the credit
  count.

  **The Japanese build has no credit economy** — one read of `$0B04`
  in the whole image, no `DEC`, no `$051A` on its continue screen — so
  `PB_VQ_HAS_CREDIT` is 0 for the JP build and every 1P loss shows CONTINUE?
  with nothing to spend, as that ROM does. Its continue screen is traced:
  `sub_0FB164` in the JP image (docs/disasm.md "The continue screen").
