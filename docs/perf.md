# Frame time

Build with `PROFILE=1` (`scripts/build.sh PROFILE=1`) and the game draws
a two-line breakdown over the top of the playfield, in **tenths of a
millisecond per frame**, averaged over the last 64 frames:

    FRM 830 L    0 C  137
    D  212 S  221 O  139 P  121

| field | phase |
| --- | --- |
| `FRM` | the whole frame — the other phases add up to it exactly |
| `L` | input + game logic (`pb_game_frame` / `VsFrame`, sound events) |
| `C` | `LP_FbClear()` — restoring the backdrop under what the last frame drew over (pass 6), or under the whole screen when the backdrop itself changed |
| `D` | `DrawGame()` after the clear. Since pass 5 that is a rebuild of the cached field only when one is needed, plus the wheel, the HUD and the versus gems every frame |
| `S` | the round card / clear banner / hurry pieces, then `DrawGameSprites()` |
| `O` | the overlay's own cost — zero since it is baked into the backdrop once a window, not drawn |
| `P` | `LP_VideoPresent()` — measured as **almost entirely the `bios_vsync()` wait**; the DMA blit itself is 0.0 ms, so read this as the remainder up to the next 16.67 ms boundary, not as a cost |

`X`, `Y`, `Z` and `W` split the sprite pass: `X` is the 1P aim tracer,
`Y` the launcher furniture (wheel in versus, pointer, crew, hatch and
the two still balls -- one call, cached or not), `Z` the shot in flight,
and `W` is the DMA blit of the composed frame into the back page
(the CPU spins on the DMAC's TE bit; `P` is then the vblank wait and
the flip alone -- split 2026-09-05 for the console, where DMA is not
free). In versus `X`..`Z` each collect BOTH sides, because
the caller runs the whole routine twice. `F` on the first line is
`10000 / FRM`, and `H` on the third is the percentage of side-frames on
which the launcher strip hit (pass 9). `M` and `B` on the second are
the worst frame of the window in CPU work and the percentage of frames
that went over one display field -- **read those before the mean**, for
the reason pass 10 gives. `Q` is patches/rebuilds of the playfield
cache; in a `PROFILE=1` build one rebuild a window is the overlay's own
bake, so `M` in such a build is the instrument rather than the game.

The clock behind it is ITU1 at `LP_CLOCK_TICK_MS` (2 ms), which is coarse
against one phase but exact in aggregate: the per-phase deltas of a frame
sum to that frame's elapsed ticks, so accumulating over a window and
dividing once at the end is unbiased. A frame only counts if it reaches
`PROF_END()`, so the title, menu, card and password screens — which all
`continue` out of the loop early — never pollute the average.


## The passes

Forty-eight so far. Passes 1-15 (2026-09-02..05) were measured in
LoopyMSE and have sections of their own below; 16-37 (from 2026-09-05)
were driven by console readings and sit inside "Real hardware".

1. hoist the invariants
2. wider memory operations -- measured, rejected
3. the frame is quantised, and the clear was doing it the slow way
4. the five painters pass 1 missed
5. stop redrawing the frame that has not changed
6. restore only what was drawn over
7. sixteen instructions a pixel, and the frame crosses
8. the round card belongs in the cache too
9. versus, and the strip that is copied instead of drawn
10. the row setup, and what the mean was hiding
11. the OBJ layer does not fit, and what to do instead
12. patch the cached field, do not rebuild it
13. the three slow places a re-profile found
14. the ending's sprites onto the OBJ engines
15. the chest scene on the SNES's own layers
16. the dirty-band blit
17. the 1P launcher and wheel as strips
18. run sprites
19. the pixel loops into work RAM (2026-09-06)
20. eight loads, then eight stores (2026-09-06)
21. an instrument that can compare (2026-09-06)
22. the launcher split on the frozen line
23. a strip nobody touched stays where it is
24. layers, releases and streaks
25. the launcher in pieces: built, measured, taken out
26. the pointer as run lists
27. what a heavy frame is made of
28. the profiler was aliased
29. a patch frame is an ordinary frame
30. the resting bubbles as run sprites
31. the 1P wheel's twenty-four faces
32. the arena in two halves, and a clean canvas
33. mask sprites
34. the restores and the strip copies by DMA
35. a band's rows in one loop
36. the touch walks the armed guards; the wheel and a burst touch once
37. touches inside a strip are deferred to its hull
38. what LoopyAttorney found on the console
39. round 100 under the profiler
40. the boss round's field in the playfield cache
41. the boss as a run sprite a pose
42. the boss round's cards in its cache, copied back on top
43. the boss round's wheel, HUD and launcher on 1P's strips
44. the clock race, the bake, card changes and the ring
45. the SRAM log for every mode
46. the worst frame taken apart, and patches that skip what they cannot touch
47. a patch draws only what it reaches, and a compress patches its side
48. the ending under the profiler


## Real hardware

Every figure in this file was read under LoopyMSE. **On a Floopy
Drive (first test, 2026-09-05) 1P was reported at well under 30 fps**,
against 56-59 in the emulator, and the emulator's own source says
why the two cannot agree:

* `LoopyMSE/src/core/sh2/sh2.cpp`, `run()`: the pipeline advances when
  the instruction FETCH is paid for and nothing else. `fetch_cycles`
  comes from `Bus::read_cycles(pc)` -- **3 cycles for an opcode in
  cartridge ROM, 1 in work RAM** (`sh2_bus.cpp`, `read_cycles`, the
  `0x6` and `0x1` arms). **Data reads and writes cost zero cycles**:
  `Bus::read8/16/32` and the writes return the value and charge
  nothing, and `last_instruction_done` is a `TODO` -- multiplies,
  loads and branches all take one slot.
* So the emulator's frame is a count of instructions weighted 3:1 by
  where they live, and pass 10's "this machine does not charge by
  the instruction" was true of the EMULATOR: it charges by the fetch
  and the fetch alone. The real SH7021 pays a bus cycle (plus wait
  states, plus DRAM refresh) for every byte the blitter reads from
  ROM art and writes to the framebuffer, and the framebuffer blit,
  the strip copies and the clear are exactly that traffic. Pass 3's
  memcpy figure and pass 7's instructions-per-pixel were both read
  from a model that prices a store at zero.

What that means for the numbers: the phase SPLIT is still roughly
right (every phase is pixel traffic in about the same proportion) but
the absolute frame is not, and neither is the boundary arithmetic --
the 2-vblank / 1-vblank thresholds have to be re-read on the console.

How to measure there: `scripts/build.sh PROFILE=1` and flash the ROM.
The overlay's clock is ITU1 (platform/lp_clock.c), a hardware timer
that runs whatever the CPU is doing, so every column above is a real
measurement on real hardware -- the readout is the same. Read `FRM`,
`M` and `B` first, then the phases, on a quiet 1P frame and a versus
one; a photograph of the screen is enough (the overlay is two rows of
digits over the playfield). One caveat: `LP_VideoPresent`'s
`bios_vsync()` blocks interrupts for stretches on the console, which
merges ITU1 ticks (lp_video.c), so `P` may read low there -- CPU work
= `FRM` - `P` is the robust figure, as it is under LoopyMSE.

**The console numbers (2026-09-05, photographs of a Floopy Drive on a
CRT).** 1P quiet frame: `FRM 340`, `F 29`, `L 8 C ~37 D 41 S 3 X 20
Y 68`, `P 155`, `M 640`, `B 25`. 1P with the hurry banner: `FRM 338`,
`D 51`, `B 100`. Versus: `FRM ~336`, `D ~87`, `Y ~109`, `H 60`, `B 75`.
So the drawing phases cost only 1.2-1.5x what the emulator says (the
clear 3.7 ms against 3.5, the field 4.1 against 3.9, the launcher 6.8
against 5.5) -- and yet every frame is two display fields with only a
quarter of them over a field of counted work. The time was inside
`P`. Splitting the present (`W` = the DMA blit into the back page, `P`
= the vblank wait) put it beyond doubt: **`W 81`, `P 74`** -- the 57 KB
blit is 8.1 ms on the console, half a display field, and LoopyMSE
completes a DMA in zero cycles.

### Pass 16: the dirty-band blit

`BlitToPage` now sends only the
8-row bands that differ between the frame and what the page still
holds: the bands this frame drew (`blit_mask`, OR'd from the same
`LP_FbTouch` calls the clear relies on), the bands the page's own
frame drew (`page_mask[page]`), and the bands whose backdrop changed
since the page was written (`page_pending[page]`: a new backdrop, a
scroll, a whole-surface clear, or the playfield cache's in-place
patch, which calls `LP_FbBackdropMark`). That third term is the one
the first version forgot -- the page NOT written on the frame the
ROUND card came down kept the card -- and **`PAGETEST=1`** is what
found it: after every blit it reads the VRAM page back and compares it
with the framebuffer, reddening rows 4-7 (with the first offending
band, column and byte as bar lengths on rows 5-7). `PAGETEST=2`
withholds a band on purpose, and did redden at once, before the test
was trusted; the real build then ran two minutes of 1P and two of
versus without a fault. `BLITALL=1` restores the whole-frame blit
for an A/B. Emulator frame times are unchanged (the DMA was free
there). **Console: `W 81` -> `W 58`** -- less than hoped, because on a
quiet 1P frame the aim tracer's dotted column alone crosses twenty of the
twenty-eight bands, and a band went whole (2 KB) however little of it
was drawn. So the blit now sends the horizontal SPAN of each band, kept
beside the clear's own `band_lo/hi` (`blit_lo/hi`, `page_lo/hi`): the
hull of what this frame and the page's frame drew, as eight row
transfers, or one whole-band transfer when the span is 192 px or wider
(`BLIT_FULL_W`); a band whose backdrop moved still goes whole.
PAGETEST=2 reddened at once, PAGETEST=1 ran two minutes of 1P and two of
versus clean. The console's `W` for this version is the next reading.

**Console after the span blit and the tracer fix: `W 20 FRM 340 F 29`**,
then after the wheel strip `FRM 299 F 33 W 22 D 24 Y 73`: the blit is
solved and the drawing is what has to shrink.

### Pass 17: the 1P launcher and wheel as strips

Pass 17 gives 1P what versus has had since pass 9: the wheel (keyed on the crank, at its own
place above the hurry banner) and the launcher -- pointer, crew, hatch
and the two still balls -- as strips, with the hurry banner's step and
"a carrier in flight" added to the launcher key, since both are drawn
under that rectangle before the sprite pass. The aim tracer is drawn
AFTER the launcher now, where its OAM entries (0..47) put it above the
crew's (68..83) on the SNES, so no dot is ever baked into a copy. The
clear's promises (`ClearSkipStrips`) cover 1P too. Emulator: `Y 55 ->
23`, `D 39 -> 12`, `H 98`, F 59. STRIPTEST=1 green through 75 s of 1P
with aiming, shots and a hurry banner -- though that build crawls under
LoopyMSE in 1P since this pass (a frame a second or so; the readout
never accumulates its 64 frames), which is unexplained and confined to
the test build: the release reads F 59 there and plays at wall speed.

**Console after pass 17: `FRM 197 F 50 W 23 D 17 Y 40`, B 4 standing
still, 25 with the hurry banner, 80-90 while an aim is held.** The
aiming frames were the strip's misses: the wheel, Bub's crank pose and
the pointer all change on every one of them, and a rectangle strip
recomposes everything it holds when anything in it moves (about 10 ms
there). Masked rectangle copies were tried and dropped: a bounding box
is mostly transparent, so the copy cost as much as the draw.

### Pass 18: run sprites

Every draw on the console is per-pixel work
at roughly a microsecond a pixel, so the only copy that pays is one
that touches a sprite's own pixels and nothing else. Each crew pose
(a script channel's record, the extras, the hatch), each ball colour
and each wheel TILE is composed once into a scratch canvas and kept in
an arena as horizontal runs of its pixels, laid out so that source and
destination share an alignment (the sprite is keyed on its x mod 4);
drawing it again is a longword copy a run (`RsDraw`/`RsCopy`, the
lookup a small hash). The 1P launcher no longer uses a rectangle strip
at all: the wheel strip stays (a copy on the frames the crank is
still), and the pointer is drawn -- its 128 positions would not fit
an arena, and it is 2 ms. The arena is 32 KB and flushes whole when
full; the working set is about half that. STRIPTEST=1 (now usable:
its checksum no longer multiplies per byte) green through a minute of
aiming and shooting. Emulator, aiming: FRM 220 -> 196, B 23 -> 15;
the emulator prices a copy and a draw alike (it charges fetches only),
so the console's `Y`, `O` and `B` while aiming are the reading that
decides it. `O` on line 3 is the wheel alone now (it replaced Q).

The three candidates that were queued behind the pass-18 console
reading, in the order they were expected to pay: (1) the hot blitters
and the clear into work RAM; (2) the ball and crew art that every blit
reads out of cartridge ROM, copied to RAM at scene build; (3) the
SH7021 bus controller's wait-state registers for the cartridge area.
(3) turned out to need no console at all, and (1) is pass 19.

**What the BIOS does to the bus (2026-09-06).** LoopyMSE has no model
of the SH7021's bus state controller, so it logs every access to it as
unmapped -- which makes a boot log the dump: `[OCPM] unmapped write
00000FA0: 9000`, then `FA2: B9FD`, `FA4: B9B9`, `FA6: A800`, `FA8:
5D00`, `FAA: 0000`, `FAC: 5A80`, `FAE: A508`, `FB0: 6900`, `FB2:
967A` -- BCR, WCR1, WCR2, WCR3, DCR, PCR, RCR, RTCSR, RTCNT, RTCOR, in
that order. They are the BIOS's, not the port's: bios.bin keeps the
values as a table at 0x4A4 and stores them through GBR = 05FFFF00 at
0x47C..0x4A0 (`mov.l r0,@(160,gbr)` and on), and nothing in the port
touches the block. Read against the SH7032/7034 hardware manual's BSC
chapter (the SH7021 is that die without the on-chip ROM; the field
positions below should be checked there before anyone WRITES the
register): with A27 ignored the cartridge at 0E000000 is area 6, and
WCR3 = A800 is WPU set, A02LW = 01, A6LW = 01 -- **two long wait
states on every access to areas 0, 2 and 6: the BIOS ROM, the cartridge
SRAM and the cartridge ROM** -- with WCR1's RW6 = 0, so the WAIT pin is
not sampled there and the count is fixed. That is three bus cycles for
an opcode or a data byte from the cartridge, the same 3:1 that
LoopyMSE's `read_cycles` hard-codes, and it applies to every ROM art
table the blitters read as much as to the code. BCR = 9000 (DRAME,
RDDTY) makes work RAM the DRAM area with RCR 5A80's refresh running
under it. The port COULD rewrite WCR3 to one wait state on area 6 and
take a third off every cartridge fetch -- but whether a Floopy Drive's
flash, or a real cartridge's mask ROM, answers in time at one wait
state is a property of the cartridge, and a ROM that boots on one kind
of cartridge and not another is not a port. Not done; a user decision
if ever.

### Pass 19: the pixel loops into work RAM (2026-09-06)

The leaf
loops carry `LP_RAMFUNC` (platform/lp_platform.h: `section(".ramfunc")`,
which the linker script folds into `.data` and crt0 copies up from ROM
with the initialised data): in lp_video.c `RestoreSpan`,
`FbRestoreAll`, `RestoreBand`, `LP_FbClear`, `FbClip`, `FbUnpack8`,
`FbRun8`, `LP_FbSpriteF`, `LP_FbTouch`, `LP_FbTouchAt`; in lp_main.c
`RsFind`, `RsDraw`, `RsCopy`, `BakeCellTo`, `DrawBall`,
`DrawCanvasBall`, `TotalCell`, and with `LP_RAMLEAF` (the same plus
`noinline`) `RowCopy`, `StripCopy`, `GaugeCell`, `CeilCell` and
`DrawRingBall`. The second attribute exists because the first build
showed what `-O2` does with a small static helper: `StripCopy` had
been folded into `StripHit`, `GaugeCell` and `CeilCell` into their
panel loops, and the loop was back in the cartridge with the attribute
sitting on a function that no longer existed. `sh-elf-nm -n
obj/LoopyPbob-US.elf | grep '^09'` is the check, and a name missing
from it is a name inlined somewhere in ROM. 5.3 KB of code; work RAM
448.8 -> 454.1 KB of 504 (88%). Nothing else changed: same source,
same loops, different address.

Measured under LoopyMSE, six 64-frame windows each, the same build
flags either side:

| | before | pass 19 |
| --- | --- | --- |
| 1P (`PROFILE=1 AUTOPILOT=1`): `C` clear | 21-27 | 11-14 |
| `Y` launcher furniture | 40-44 | 15-17 |
| `X` tracer / `D` field / `O` wheel | 6-10 / 5-11 / 8-13 | 3-5 / 3-4 / 2-5 |
| CPU work (`FRM` - `P`) | ~10.5 ms | ~5.1 ms |
| `M` (worst; the overlay's own bake) | 460-640 | 260-300 |
| Versus (`PROFILE=1 SCENE=vs`, computer opponent): `C` | 34-36 | 17-19 |
| `Y` both launchers | 61-75 | 23-36 |
| CPU work | ~13.6 ms | ~7.6 ms |
| `B` frames over a field | 4-14% | 1-7% |
| `M` | 900-1100 | 440-740 |

The emulator prices a fetch and nothing else, so what it shows here is
the fetch half of those loops going from three cycles to one and the
data half staying at zero; on the console the data half is real and
does not move, so the console's gain will be smaller than the halving
above.

**Console after pass 19: `FRM 177 F 56 C 26 Y 29`** (it was `FRM 197 F
50 Y 40` after pass 17, `C ~37` on the first readout; pass 18 was
never photographed on its own). A 17.7 ms mean over 16.7 ms fields
says about one frame in sixteen still crosses, and the overlay's own
bake is one in sixty-four of those, so 1P on the console is nearly
all single-field frames now. What is left is the data half: the clear
reads 2.6 ms on the console against 1.3 in the emulator, the launcher
2.9 against 1.6 -- a factor of two on both, where it was 1.2-1.5x
before the code moved. And the clear touches no cartridge ROM at all:
it copies work RAM to work RAM. So candidate (2), the art tables into
RAM, cannot be what the clear is waiting for, and the number that
explains a 2:1 on a RAM-to-RAM copy is in `DCR`.

### Pass 20: eight loads, then eight stores (2026-09-06)

`DCR =
5D00` is RASD (RAS-down) with BE (high-speed page mode): the DRAM
keeps its row open between accesses, an access to that row is a CAS,
and a change of row is a precharge and a RAS on top. The compiler's
copy loop was `mov.l @r1,r3 / mov.l r3,@r4` -- load, store, load,
store, through one register -- and the backdrop and the framebuffer
are 57 KB apart, so every access of the clear changed row; the run
sprites (arena to frame) and the strips (image to frame) the same.
`LP_CopyEq` in lp_video.h is one copy for all of them: head bytes to a
longword boundary, then eight longwords loaded into eight registers
before the first is stored (a `"memory"` asm barrier pins the order),
then a group of four, then singles and the tail. `RestoreSpan`,
`FbRestoreAll`'s whole-surface copy, `RsCopy`, `StripCopy` and
`RowCopy` are all it now; `sh-elf-objdump` on the RAM copy shows the
eight `mov.l @(n,r5)` then the eight `mov.l rN,@(n,r1)`. BLITTEST
gained a case for it -- sixty-four copies across all sixteen alignment
pairs and lengths 0..96, against a byte loop -- which read `OK`, and
`DIFF` when the copy was built one byte short on purpose. The emulator
is unchanged to the digit (`C 13-15 Y 15-17`, CPU ~5.2 ms), as it has
to be: it prices no data access. If the row model is right the
console's `C` should fall from 26 toward the emulator's 13 and `Y`
from 29 toward 16 -- **the next photograph decides**, and if `C` does
not move the DRAM is not paying per row change and the residual is
something else (refresh, or the ITU1 tick under the copy).

**Console after pass 20: 1P `C 34 Y 36`; hurry banner `B 4 M 700`;
versus `B 32 M 1220`** -- and the player's note that 1P felt faster
than pass 19 even though its numbers read higher. Both readings are
honest and neither is a comparison: a window's mean is what its 64
frames were doing (how long the tracer was, whether a shot was in
flight, whether the crew stepped), and two photographs of two builds
are never of the same 64. `M` is the instrument in a PROFILE build --
the overlay bake's frame, a whole-surface clear plus a scene rebuild,
70 ms in 1P and 122 in versus on the console. What the versus `B 32`
does say is that a third of versus frames cross a field there, where
the emulator's `B` is 1-7: versus is the console's real remaining
work, and it has no autopilot.

### Pass 21: an instrument that can compare (2026-09-06)

In a
`PROFILE=1` build of a deterministic scene -- `AUTOPILOT=1`'s 1P
round, `SCENE=vs`'s match against the computer -- the third overlay
line is cumulative: the phases summed over the first 18 windows (1152
frames, one loop of the autopilot's script) and then HELD, `t` while
it still accumulates, `T` once it is frozen: `T <frame> C <clear> Y
<launcher> D <field> W <blit>`, tenths of a millisecond a frame over
all 1152. Two builds photographed at any time after the freeze are
read over the same frames. `COPYGROUP=0` builds the copy loops in the
compiler's own order for the A/B pass 20 needs; the emulator cannot
tell the two apart, so there is no emulator column for it. The
recipe: flash, leave the pad alone, wait for the capital `T` (about
25 s), photograph line 3.

**The opening's flicker, same day.** The Bub and Bob cards flickered
on the console in the pass 19 and 20 builds. They are an animation --
the opening's script alternates two maps every eight frames -- and
`OpDraw` draws the whole surface on the frame a card changes and
leaves it alone until the next, with no clear between. The dirty-band
blit rested on the clear: a page owes the bands its own frame drew
(they will be restored under it) and the bands whose backdrop moved,
and nothing for what the OTHER page's frame drew, because the clear
takes those back before this page is written. Without a clear that
frame's drawing persists, it went into one page only, and the display
alternated the new card with the old one, a field each. A probe build
(a bar on row 2 = bands the previous blit sent) showed it directly
under LoopyMSE: one band on the frames between card changes. The fix
is in `BlitToPage`: this frame's spans join the other page's record
too, so what that page sends next is the hull of what it drew, what
this frame drew and what it draws itself -- in play very nearly the
same rectangle, so the blit volume barely moves. PAGETEST=2 still
reddens at once. What PAGETEST=1 did NOT do is redden on the old code
during the opening, though the probe shows the page was not written
and the console showed the stale card; why the emulator's page
read-back agreed with the framebuffer there is not understood, and
until it is, PAGETEST=1 clean on a scene without a clear proves less
than it does in play.

**Console A/B on the frozen line (2026-09-06; 1152 frames of the
autopilot's round, the same frames in both builds):** pass 20's
grouped copies `T 184 C 34 Y 34 D 7 W 24`; the compiler's own order `T
184 C 29 Y 30 D 8 W 24`. Versus (`SCENE=vs`, the computer opponent,
P1 idle): `T 260 C 50 Y 66 D 12 W 39`. **Pass 20 is out**: eight loads
then eight stores cost the clear half a millisecond and the launcher
pass a third, over the same frames. The row model looked wrong (it was not: pass 38). Against
the emulator's fetch-only `C 13`, the console's `C 29` says a load or a
store to work RAM costs about two bus cycles whichever row it lands on
-- the clear moves ~13,000 longwords a frame, and 1.6 ms over the
emulator's figure is two cycles each -- and the order of them buys
nothing. `LP_CopyEq` stays as the one copy loop, plain (four longwords
a step, as pass 19 had it), and BLITTEST keeps its case. What is left
to win on a copy is bytes, not order.

The frame: 18.4 ms mean in 1P, so roughly one frame in ten is still
two fields there, and 26.0 in versus, most of them two fields. Versus
is the work, and its launcher pass is 6.6 ms for the two sides against
3.0 for 1P's one, its clear 5.0 against 2.9.

### Pass 22: the launcher split on the frozen line

`PROFT=2`
replaces the frozen line's fields with the launcher's own: `Y` its
total, `S` the strip copies (a versus hit's copy back, or the keep
after a miss), `G` the wheel (versus only; 1P's wheel is `O`), `A` the
pointer, `L` the crew, `R` the hatch and the balls, tenths of a
millisecond a frame over the 1152. The sub-timer runs beside the phase
timer, not inside it, so `Y` on a PROFT=1 build is unchanged. The next
photographs: PROFT=2 autopilot 1P and PROFT=2 versus, which say which
of the five to take apart.

**Console, the split (2026-09-06):** 1P `Y 30 = S 0 G 0 A 15 L 11 R
5`; versus `Y 59 = S 32 G 7 A 7 L 8 R 3`. The opening's flicker is
gone on the console with pass 21's blit rule. So in versus more than
half of the launcher pass is the strips COPYING -- a hit copies its
rectangle back and a miss copies it out again -- and in 1P the pointer
is 1.5 ms and the crew 1.1 on every frame, still or not.

### Pass 23: a strip nobody touched stays where it is

A strip hit
copies its image back over a rectangle the clear had already promised
to leave alone (pass 13), so on a frame where nothing else drew there
the copy rewrites pixels that are already right -- and then, being a
touch, sends them to VRAM as well. Now a hit is HELD when three things
are true: the rectangle was promised to this frame's clear (so the
clear did not restore under it; `strip_frame` stamps the promise),
nothing has rewritten the whole surface since the frame last received
the strip (`LP_FbGen`, bumped by BlitMarkAll), and nothing has drawn
inside the rectangle since the strip's own copy. That last is an
`LP_FbGuard`: armed after every copy or keep, it collects the bounding
box of every intersecting `LP_FbTouch` (and of `LP_FbBackdropMark`),
and the hit puts back from the image ONLY that box -- the 1P tracer's
dot column, a shot leaving the pivot, a faller crossing -- rather than
the whole rectangle. A held hit copies nothing and touches nothing, so
the clear and the blit see nothing there either; it reports its extent
to an enclosing tracker (`LP_FbTrackNote`) so the launcher strip
around the wheel strip still learns the wheel's rectangle. For the
promise to protect every row, `StripKeep` rounds a rectangle out to
the clear's 8-row bands, and the clear takes eight promises instead of
four so the wheel strip can be promised on its own when the launcher
around it misses. The touch check costs one AND against the armed
guards' band mask on every touch outside them. And 1P gets its
launcher strip back (pass 17's, keyed on the aim; pass 18 had replaced
it with run sprites because a strip copied back on every frame cost
more than it saved): held between aims, a partial copy under the
tracer, a recompose plus a keep while the aim moves. A first cut tried
a crew-only strip beside a drawn pointer, and STRIPTEST went red at
once: the crew's second group anchors at x 132 and the pointer's cells
run from 94 to 162, so the pointer was inside the crew's rectangle on
every frame and got baked into the kept image. `K` on the overlay's
first line is held or partial hits a frame now.

What it should do on the console, from the split above: versus `S 32`
-> near zero on frames neither side's key changed, `G 7` likewise, and
the two rectangles (about 10 KB each) leave the blit, which at 8 ms
per 57 KB is most of `W 39`; 1P loses `A 15 L 11 R 5` on still frames
against a keep on aiming ones, plus its share of the blit. STRIPTEST=1
is the test that owns this: its second pass forces every strip to
miss, so a held or partially restored rectangle that was wrong would
differ.

**Console after pass 23:** versus `T 212 C 25 Y 42 D 13 W 23` (from
260 / 50 / 66 / 12 / 39), its split `Y 43 = S 11 G 8 A 8 L 8 R 3`; 1P
`T 187 C 24 Y 30 D 8 W 25` (from 184 / 29 / 30 / 8 / 24), its split
`Y 30 = S 14 G 0 A 7 L 5 R 2`. Versus gained five milliseconds a
frame. 1P gained nothing, and its split says why: the strip was
copying 1.4 ms a frame, a whole rectangle nearly every frame, not
holding. The 1P wheel strip lives in DrawGameOnce and the launcher
strip covers it, and each one's copy landed in the other's guard: the
wheel restored the overlap to bare wheel, which dirtied the launcher,
which restored the overlap to wheel-plus-crew, which dirtied the
wheel, every frame. Versus nests the wheel inside the launcher and
never saw it. The draws (A L R) say the other thing: the launcher is
redrawn on about 45% of 1P frames and on every frame the computer
aims in versus, and each of those misses paid a keep copy the next
frame's miss threw away.

### Pass 24: layers, releases and streaks

Three rules on top of
pass 23. (1) A strip's copies are quiet to the guards of the strips
UNDER it (`under`, a bit per guard; `LP_FbTouchSkip`): the launcher's
image already carries the wheel and the banner beneath it, so its copy
is not dirt to them. The lower strips are then promised only on a
frame the one above hits; on a frame the launcher is redrawn its
rectangle comes back from the backdrop and the wheel is copied whole,
which is what those frames cost before. (2) A strip that will not be
restored this frame -- its key moved, or it is not drawn at all --
but whose image the frame still holds touches its rectangle before the
clear (`StripRelease`), so the clear takes the old image back.
Copy-every-frame had that for free, since the copy was a touch; a
held strip touches nothing, and the frame it stops has to say so, or
the old crew stays under the new one and a hurry banner that has just
ended stays up. STRIPTEST did not catch this in 70 s of pass 23
because the autopilot's changes happened to land on dirty bands; it
was found by reading. (3) The second consecutive miss and on does not
keep: the picture is changing every frame, and a keep is a copy the
next frame throws away. The key is remembered without the image, so
the frame after a streak recognises the same key, keeps, and the frame
after that holds. The 1P wheel, HUD and hurry keys moved into
functions so the pre-clear pass and the draw compute the same bytes.

**Console after pass 24:** 1P `T 184 C 26 Y 21 D 8 W 23`, split `Y 22
= S 5 G 0 A 6 L 6 R 2`; versus `T 225 C 33 Y 44 D 13 W 26`, split `Y
43 = S 9 G 8 A 10 L 9 R 3`. 1P's launcher pass fell from 3.0 to 2.1 ms
with the ping-pong gone, and the frame did not move, because the frames
that cross a field are the aiming ones and those got no cheaper. Versus
went UP 1.3 ms: the release rule now restores the whole launcher
rectangle on every frame the computer aims (pass 23 had been leaving
the old image under the new one), and the streak rule adds a miss at
the end of every short aim. Both readings say the same thing: the cost
that decides the frame now is the miss itself -- erase the whole
rectangle, redraw everything in it, blit the whole rectangle -- on a
frame where only the pointer moved.

### Pass 25: the launcher in pieces: built, measured, taken out

The launcher was made seven pieces in the original's order -- pointer,
crew channel A, channel B, the round-end extras, the hatch, the on-deck
ball, the loaded ball -- each keyed on the fields of the launcher key
it reads and remembered with the rectangle it last covered; a frame
whose key moved erased only the changed pieces' old rectangles (inside
the clear, so the fallers drawn after it still went under the
launcher) and redrew only the changed pieces and the unchanged ones
overlapping the erased area. The console read it SLOWER: 1P `T 190 C
26 Y 28 D 8 W 23`, split `Y 28 = S 3 G 1 A 9 L 6 R 3`; versus `T 235
C 30 Y 64 D 13 W 26`, split `Y 64 = S 7 G 11 A 17 L 14 R 6`. Every
draw column went up. The reason is the geometry: the pieces'
rectangles overlap, the pointer's sits in the middle of the crew's
(pointer cells x 94..162, crew anchors x 88 and 132, the wheel under
all of them), so erasing the pointer's old rectangle brought the crew,
the balls and the wheel back with it, and a pieces frame redrew
nearly everything a full miss did plus the erase and the bookkeeping;
and the frame after every change (the "settle") redrew the pieces
under the tracer's dirt where a hit had copied 300 bytes. Rectangles
are the wrong grain for this launcher: while the aim moves, the wheel
turns every crank step, the arm every other, the pointer every frame,
and they share their pixels. The machinery went out again; the
pass-24 launcher stands.

What stayed from the attempt: the win dance's sway steps once a frame
(`LnSwayStep`) rather than inside a draw a cached launcher does not run
every frame; frames whose clear is the scene patch's or the rebuild's
stand every strip down first (`StripsStandDown` -- pass 24's release
rule had the same hole on those frames); the launcher key carries the
B record, the parked flag and the pause; STRIPTEST reports WHERE the
first differing 8x8 block is (rows 5 and 6, bars 8 px a band down and
a block across); the strip key buffer is 32 bytes with a compile-time
check that the launcher key fits, after the grown key overflowed the
old 24 into the second launcher's image pointer -- versus only, which
is why 1P's test stayed green; and the versus STRIPTEST build, which
crawls (its second pass rebuilds both fields every frame), had been
sitting under the ROUND card for the whole of every 70 s run since
pass 23, so its greens had covered no frame of play. Versus STRIPTEST
runs are 130 s now and photographed, and read only once the fields
are moving. The frozen line's `D` gave way to `U`, the CPU's share of
the frame (frame less the vblank wait): what has to fit in a field.

Where that leaves the launcher on the console: a frame the aim moves
on costs the whole rectangle (erase ~0.6 ms, wheel ~0.8, crew ~0.8,
pointer ~1.0, balls ~0.3, blit ~1.4, a keep on the first such frame)
and a frame it does not costs nothing but the tracer's dirt. The one
piece that would pay to lift out is the pointer, and the way to lift
it out is the hardware: eleven 8x8 OBJ sprites a side, no draw, no
erase, no blit, no dirt, at most six cells on a scanline a side
against the 128 px budget even with two launchers level. What decides
whether that is a port or a deviation is the original's OAM order --
whether the pointer's slots sit above or below the crew's (76-83) --
which docs/disasm.md does not record; the pointer routine's OAM base
has to be read from the ROM first.

**Console with the pass-24 launcher back, and the CPU column:** 1P `T
185 U 102 C 26 Y 21 W 23`, versus `T 227 U 139 C 34 Y 44 W 26`. The
CPU's share is 10.2 ms a frame in 1P and 13.9 in versus on average,
both under a field; the doubles are the aiming peaks.

**The pointer's OAM order, read from the ROM (2026-09-06).** The
pointer routine is `sub_00AC60` (80:AC60). It takes its OAM shadow
offset from the word table at `$80:AC4C`, indexed by `($0824 << 1) |
$0822` (versus flag, player): `{0x1C0, 0x1C0, 0x190, 0x1C0}`, so the
eleven sprites sit at **OAM 112..122 in 1P and for versus P2, 100..110
for versus P1** (offset / 4), with the x/y bias from `$80:AC54` and
the tile/attribute word from `$80:AC5C` (`$3800`, the second player
`$380B`), one tile up per sprite (80:ACBF..ACD8). The crew is at
76..83 and a lower OAM index wins on the SNES, so the crew is ABOVE
the pointer and the port's order -- pointer first, crew over it -- is
the original's. Whether that order is ever visible was computed from
the extracted tables (scratchpad overlap.py: every aim index against
every in-play crew pose, hatch record and computer crew, unmirrored
and mirrored): 13,156 (aim, pose) pairs share opaque pixels, up to
139 px against a hatch record and 80 against a Bub/Bob body frame.
The hardware pointer, which the Loopy would composite above the
bitmap, would draw over Bub's arm and the hatch lid on every one of
them. **Not a port; not done.** Putting the crew on OBJ with it is
pass 11's arithmetic again (two launchers level on the same scanlines
in versus), and an OBJ layer under the bitmap is under an opaque
backdrop.

### Pass 26: the pointer as run lists

The eleven cells went through
BakeCellTo at about 16 instructions a pixel over 704 cell pixels, of
which ~320 are opaque; the console read it at 1.0 ms a side, 1.5 when
it was the only thing moving. The extractor now also emits every aim
index's opaque pixels as horizontal runs (`pb_arrow_run_off`,
`pb_arrow_runs`, from the same `$80:ACDD`/`$80:ADDD` tables and the
bank $83 sheet -- the same pixels), each run's bytes placed in the
blob at an offset congruent to its screen x modulo four; the pointer's
x is only ever offset by pf_dx, a multiple of four, so `DrawArrow` is a
run copy: head bytes, longwords with the palette row added as one
add per four pixels (offsets 1..15 plus 0x50, no lane carries), tail.
About 320 loads and stores a side instead of 704 cell pixels' worth of
nibble tests. 63 KB of ROM. BLITTEST compares it with the cell path
(`RefArrow`) over all 128 aims at the three field offsets, wiping the
rows between aims so a later aim cannot hide an earlier difference;
OK, and DIFF with the last run of every aim left out on purpose. The
per-aim sum is a rotate and an XOR over the pointer's rows: the first
version summed the whole frame with the byte-wise multiply 768 times
and the SH-1, multiplying in software, had not finished in two
minutes.

**Console after pass 26, versus:** `T 215 U 133 C 34 Y 38 W 26`,
split `Y 38 = S 9 G 6 A 4 L 9 R 4` -- the pointer column from 10 to
4, the launcher pass from 4.4 to 3.8 ms, the frame from 22.7 to 21.5.
The 1P lines came back identical to the digit to pass 24's (`T 184 U
101 C 26 Y 21 W 22`, split `21 5 0 6 6 2`), which the deterministic
autopilot only produces for the same ROM; they are being re-read.

### Pass 27: what a heavy frame is made of

Versus's CPU share is
13.3 ms a frame on average and its frame 21.5, so about three frames
in ten cross a field, and nothing on the frozen line says which ones.
`PROFT=3` keeps, for the frames whose work exceeded a field, the sum
of each phase, and shows their share and their mean clear, launcher,
blit, field and tracer-and-anims: against the T line's means over
every frame, the excess is the culprit.

**Correction, same day:** the flash log named all four new checksums
(the programmer backs SRAM up under the previous ROM's sum and
restores under the new one), so the 1P lines were read from the new
ROMs and the pointer column really did not move in 1P (`A 6` before
and after) while it fell 10 -> 4 in versus, with the same code. That
is not understood, and inferring a per-draw cost from a guessed miss
rate is what led to the wrong call. `PROFT=4` measures the draw
itself: pointer draws per 100 frames and microseconds a draw, and the
crew likewise.

Under LoopyMSE `PROFT=4` reads 40 pointer draws per 100 frames and
about 1.28 ms a draw, and BLITTEST, timing the two routines alone over
25,600 draws, reads the run path at roughly 300-400 us a draw against
the cell path's ~750. A twofold gain, not the tenfold the model
promised, and the tables say why: the arrow's runs average 5.8 pixels
(55 runs, 318 pixels an aim), so most pixels go through the byte head
and tail loops at nine instructions each and rarely reach the
longword. The BLITTEST ROM now shows both timings on its verdict row
and is the cleanest way to read the two on the console, with no game
state in the way.

**Console, the draw and over lines (2026-09-06):** 1P `N 40 A 1632 M 40
L 1444`, versus `N 53 A 800 M 53 L 1834`; heavy frames 1P `O 7 C 64 Y
55 W 54 D 93 X 6`, versus `O 20 C 63 Y 107 W 44 D 63 X 5`. The
BLITTEST ROM showed nothing on the console in five minutes (nor,
reportedly, in an emulator; under LoopyMSE here its row came up after
about a hundred seconds) -- not chased.

### Pass 28: the profiler was aliased

The same pointer routine
reading 1632 us a draw in 1P and 800 in versus, against BLITTEST's 300-
400 for the same code back to back, is not the code: it is the clock.
The profiler counts ITU1's 2 ms ticks, and the frame is locked to the
16.67 ms field: 16.67 mod 2 is 0.67, so a routine that starts at a
fixed point of the frame meets the tick edge at only three phases, and
a 0.3 ms routine catches an edge in none or one of them -- 0, 667 or
1333 us a time, averaging to whatever the game's timing happens to
select. The frame-level columns start at less fixed points (whatever
ran before them varies) but carry the same third of a millisecond of
alias, which is the size of several of the differences read off them
since pass 19: pass 20's half a millisecond, pass 24's, pass 25's
against pass 24's. Those verdicts stand where the effect was large
(pass 19, pass 23 in versus, pass 25) and are in doubt where it was
not. `LP_ClockFine()` is the same clock under the tick -- ticks times
the counts in a tick plus ITU1's live counter, 0.5 us a count, with
the compare flag catching a wrap the handler has not yet counted --
and `PROFFINE=1` runs the whole profiler on it: phases, sub-timer,
field threshold and all. Console builds only: LoopyMSE asserts on a
16-bit read of TCNT. Every frozen line is re-read on it before
anything else is decided.

What the over lines do say, alias and all: 1P's heavy 7% are landing
frames -- the field phase 9.3 ms against 0.8 normally, the clear 6.4
against 2.6 (a scene patch or rebuild, and the strips standing down);
versus's heavy 20% carry a 10.7 ms launcher pass (both sides missing,
with keeps) and the same 6.3 ms field and clear.

**Console on the fine clock (2026-09-06):** 1P `T 186 U 105 C 27 Y 22
W 23`, split `22 5 0 6 6 2`, over `O 8 C 61 Y 54 W 51 D 83 X 7`, draw
`N 40 A 1596 M 40 L 1511`; versus `T 216 U 134 C 34 Y 38 W 26`, split
`38 9 6 4 9 4`, over `O 21 C 62 Y 103 W 44 D 58 X 6`, draw `N 53 A 801
M 55 L 1836`. Every line agrees with the tick line within noise, the
pointer included: 1596 us a draw in 1P and 801 in versus, same code.
So either the alias was never the dominant term (the phases before the
launcher vary enough frame to frame to scatter its start) and the
draw really costs twice as much in 1P, for a reason not yet seen, or
the fine clock is not fine on the console -- a counter read that
returns nothing degenerates exactly to the tick. The PROFT=4 line now
carries a boot-time bench with the same clock: B, V and R are
microseconds a draw over 2560 back-to-back draws of the run path at
1P's offset, at versus P1's, and of the cell path, and F says
whether the fine count ever shows a sub-tick remainder. B against A
separates the routine from its context; B against V, the two
offsets; F, the clock from the claim.

**Console, the bench (2026-09-06):** 1P `P 40 A 773 B 645 V 645 R 1362
F 1`, versus `P 53 A 849 B 683 V 683 R 1408 F 1`. The fine clock is
alive (F 1). Back to back the run-list pointer is 645-683 us a draw on
the console against 1362-1408 for the cells -- 2.1x, the emulator's
ratio -- and in play it costs 773 and 849, its isolated cost plus a
little context. So the earlier 1596 in 1P was not the routine: the
same code reads half that now, and the only thing that differs between
those two builds is the ROM layout (this one links RefArrow and its
cells, 25 KB earlier in the image). A ROM-reading loop whose cost
depends on where in the cartridge its table landed is a confound for
every ROM-resident table the port reads, and is recorded here as open;
the Floopy Drive's flash is the suspect, not the SH7021.

### Pass 29: a patch frame is an ordinary frame

The over lines
said the heavy frames of both modes carry the field phase (the scene
patched) and a large launcher phase together -- 1P `O 8 ... Y 54 D
83`, versus `O 21 ... Y 103 D 58`. The launcher part was pass 25's
stand-down: the clear sat inside ScenePatch, so the pre-clear pass
could not run on a patch frame, and every strip was released there
instead -- both launchers redrawn and re-kept on every landing, about
3.5 ms in 1P and 7 in versus on frames that already carry the patch.
ScenePatch is now the decision alone; DrawGameOnce runs the ordinary
pre-clear pass, the clear, then `ScenePatchApply` (the rectangles and
the invalidation of the strips the patch reached, which the miss then
redraws). The rebuild path keeps the stand-down: it restores the whole
surface anyway.

**Console after pass 29: identical to the digit** -- 1P `T 186 U 105 C
27 Y 22 W 23`, over `O 8 C 61 Y 54 W 51 D 83 X 7`; versus `T 216 U
135 C 34 Y 38 W 26`, over `O 21 C 61 Y 103 W 43 D 59 X 6`. So the
stand-down was not what the heavy frames carried. Their 6.1 ms clear
is a whole-surface restore, and a whole restore means a rebuild frame
(or the overlay's own bake, 1.6% of frames): the scene is being
rebuilt on about one 1P frame in twelve and one versus frame in five,
far more often than a landing, and the emulator never showed it
because it prices a rebuild at a third of a field. The over line now
says what share of the heavy frames were rebuilds (R) and patches
(P), before their field, clear and launcher means (pass 30). Under
LoopyMSE that line reads `O 2 R 84 P 0 D 172 C 32 Y 43`: the emulator's
few heavy frames are nearly all rebuilds, and its rebuild rate is about
1.7% -- the overlay's bake plus the odd landing -- which puts the
console's rebuilds at about 2% too and the rest of its heavy 8% at
frames that merely tip over the field. A console rebuild is the
expensive thing: the field phase alone reads ~30 ms there (ninety
`DrawCanvasBall`s at ~0.3 ms, a byte of ROM a pixel), three fields for
one frame.

### Pass 30: the resting bubbles as run sprites

`DrawCanvasBall`
composes each art (eight, times the loss fade's grey, times x mod 4)
into the run-sprite arena once and copies it after, as the crew and
the balls have been since pass 18; the arena is 48 KB and 192 entries
for it. The patch path relies on the field painters' clip window, so
the copy is `RsDrawClip`: every run cut to the window and the touch
with it. The arena's own miss falls back to the old byte loop. What it
should do: a rebuild's field phase from ~30 ms toward the ~5 of ninety
short copies, and every patch by the same ratio -- the one frame that
was three fields becomes one, or nearly. BLITTEST's canvas case (both
colour and grey, at the four edges) and CACHETEST (the field composed
twice, cached and not) are the checks.

**Console, pass 30 (2026-09-06):** 1P `T 186 U 106 C 27 Y 22 W 23`,
versus `T 215 U 133 C 33 Y 37 W 26` -- unchanged -- and the kinds line
says why: 1P `O 8 R 21 P 11 D 86 C 60 Y 55`, versus `O 21 R 8 P 5 D 63
C 62 Y 97`. Of 1P's heavy 8%, 21% are rebuilds -- that is 1.7% of all
frames, the overlay's own bake and nothing else -- 11% are patches and
68% are ordinary cached frames; versus 87% cached. The game does not
rebuild in play; the doubles are aiming frames that sit just over the
field (1P: the launcher's miss at ~5.5 ms plus the frame's ~10 idle,
its clear and its blit), and pass 30 had nothing there to shorten. It
stays for the rebuilds and patches it does shorten.

The lesson underneath is the cost model: every per-run and per-pixel
estimate has come out about twice what the emulator predicts, and pass
19 gained a quarter where the emulator gained half. That fits an
instruction fetch from work RAM costing two bus cycles, not one -- a
DRAM access, like the data. The bench's V (which was B again) became
I: tenths of a cycle per instruction over a register-only loop of 23
instructions run from RAM (copied into the run-sprite canvas), 23,000
instructions on the fine clock. If I reads near 20, instruction count
is the console's currency and short runs are what the sprites pay for;
if near 10, the bus accesses are.

**Console, the cycle bench (2026-09-06): I 11.** One cycle per
instruction fetched from work RAM, what the emulator charges; the
doubled per-run costs are the data accesses, each about two cycles to
DRAM and three to the cartridge. Memory accesses are the console's
currency, and the next cut should remove accesses, not instructions.

To choose it, PROFT=5 shows the CACHED frames that crossed a field
alone (`H`): their share of all frames, then their mean field, clear,
launcher and blit phases and the rest of their CPU time (`L`, logic
and sprites and overlay). Under LoopyMSE it reads `H 0 D 0 C 20 Y 60
W 5 L 115` over a handful of frames, which are round transitions
there; the console's aiming frames are the ones the line is for.

**Console, PROFT=5 (2026-09-06):** 1P `H 5 D 1 C 34 Y 55 W 42 L 68`,
versus `H 18 D 1 C 53 Y 88 W 40 L 34`. A 1P aiming frame that tipped
over is 20 ms of CPU: 5.5 launcher, 4.2 blit, 3.4 clear and 6.8 of
everything else -- twice what versus carries outside its draw phases
with both sides' logic. The 1P-only work on an aiming frame is the
tracer (`DrawAimGuide`): `pb_shot_predict` every frame, then up to
sixteen dots baked a byte at a time from the ROM cell into the
surface, whose bands -- the whole height of the shot -- the clear and
the blit then carry too, which is where a 10 KB launcher rectangle
becomes 3.4 ms of clear and 4.2 of blit. Versus has no tracer, and its
aiming frame is the launcher (8.8, two of them) and the clear.

PROFT=6 splits the rest over the same frames: logic (`L`), the
flight-and-tracer phase (`X`), the tracer's prediction (`T`) and its
dots (`K`) within it, and sprites, overlay and the shot balls together
(`S`). Under LoopyMSE: `H 0 L 15 X 0 T 0 K 0 S 100`, its handful of
transition frames again.

**Console, PROFT=6 (2026-09-06):** 1P `H 5 L 17 X 9 T 1 K 4 S 43`,
versus `H 18 L 14 X 7 T 0 K 0 S 12`. The tracer is half a millisecond
(0.1 predicting, 0.4 of dots) and the logic 1.7; the 4.3 ms of `S` on
a 1P aiming frame is the 1P wheel, which the game line has always
counted in `O` and which pass 17 had at ~3 ms on the console. It is
fourteen 8x8 spoke tiles drawn as run sprites, and gear spokes are
one- and two-pixel runs: at about ten microseconds of per-run
bookkeeping each on the console, the fourteen tiles came to ~3 ms on
every frame the crank turned a face. The same run-sprite path is cheap
for the crew and the bubbles because their runs are long.

### Pass 31: the 1P wheel's twenty-four faces

The wheel has
twenty-four faces and sits over a part of the cached field that
nothing moves through. Each face is composed once, over that underlay,
by the same tile draw, and copied after: a 1.5 KB aligned copy
(`GearFaceCopy` / `GearFaceKeep`). The faces are valid only over the
underlay they were composed on, so a copy of the field under the wheel
is kept and compared first (384 longwords); a difference -- a new
round's backdrop, a bubble whose art reaches the wheel, the loss
fade's grey -- drops every face and takes a new underlay. CACHETEST
drops the faces before its rebuild, so its compare is a copied face
against a fresh tile draw; it and STRIPTEST are green. Versus draws
its wheels inside the launcher strips and is untouched. RAM 300 -> 338
KB of 504. What it should do on the console: the 1P aiming frame from
20 ms to about 17, which is the field boundary -- so the doubles
should thin rather than vanish, and `S` on the heavy line should read
about 13.

**Console, pass 31 (2026-09-06):** 1P `T 184 U 104 C 26 Y 22 W 23`,
heavy `H 5 D 1 C 34 Y 54 W 44 L 72` -- nothing moved. PROFT=7 under
LoopyMSE reads `G 194 F 173 N 19 R 0 O 2`: the wheel strip misses on
19% of frames and nine of those ten misses are face copies, so the
faces work and the wheel was never the 4.3 ms. Pass 31 stays (a wheel
miss is a copy now), but the lesson is the one this file keeps
re-learning: attribute before cutting. What else `S` holds: the sprite
phase's remainder, which is `FxDraw` -- the pop bursts and the pop
copies, painted by `LP_FbSpriteF` a nibble of ROM at a time, four
quads a burst plus the copy, eighteen frames after every pop -- and
the shot balls. A three-bubble pop is fifteen 16x16 sprites a frame at
about a quarter of a millisecond each on the console, and the crank
turns under them, which is why they land on the aiming frames. PROFT=8
splits `S` into the sprite remainder, the wheel and the shot balls over
the heavy cached frames, then the effect sprites a frame (`E`, tenths)
and the share of those frames that had any (`B`).

**Console, PROFT=8 (2026-09-06):** 1P `H 5 S 22 O 21 Z 1 E 48 B 26`.
The 4.3 ms is half the pop effects (2.2 ms, about five effect sprites
a frame, a quarter of the heavy frames carrying them) and half the 1P
wheel block (2.1 ms) -- with the faces hitting. LoopyMSE's own heavy
frames had that block at 9 ms, and PROFT=9 (the block's four steps)
put 8 of them in the tile draw: the fourteen tiles COMPOSING, which
under the emulator is mostly the 4 KB canvas clear each composition
began with. The arena's policy was suspected next: one 48 KB space of
at most 192 entries, emptied whole when either ran out, and 192 is
fewer than a round keeps live since pass 30.

### Pass 32: the arena in two halves, and a clean canvas

Two
halves of 24 KB filled in turn: when the current half or the index
(512 now) is full, the OTHER half is emptied and becomes current, so
the newest half of everything survives instead of nothing. `RsEnd`
clears only the region it scanned, so `RsBegin` does nothing. RAM is
what it was (the release build has 1.7 KB to spare at 504 KB); the 1P
loop's live set is 17 KB in 104 entries, versus about twice that. The emulator's build count over the autopilot loop is
unchanged at 90 a thousand frames -- the loop never reached 192, so
its builds are warm-ups -- which means the console's 2.1 ms of wheel
on a heavy cached frame is not the arena's doing either; `PROFT=9` on
the console is what says what it is. The change stays for the case
the loop does not exercise: a group dropping, whose fallers and
bursts pushed the old arena over 192 and emptied it every frame,
which is the 10-15 fps dip the console shows on a big drop. BLITTEST
OK with the same checksum, CACHETEST and STRIPTEST green.

**Console, PROFT=9 (2026-09-06):** 1P `G 5 H 4 F 0 D 8 K 0 O 15`. The
wheel block on a heavy cached frame is its tile draw, 0.8 ms mean over
the set and about 2 ms on the frames it happens -- the frames a face
is new (`N` 19 a thousand under the emulator), where the fourteen
tiles compose and draw. The faces of pass 31 only moved that from
every wheel miss to every new face. The cost is the run sprite itself:
about ten microseconds of bookkeeping per run on the console however
short the run, and gear spokes are one- and two-pixel runs. Versus
pays it twice an aiming frame with its wheels inside the launcher
strips (its `Y` 8.8), and the pop bursts, painted a nibble of ROM at
a time by `LP_FbSpriteF`, pay their own way (the other 2.2 ms).

### Pass 33: mask sprites

A second sprite format in the same arena,
chosen per compose site: each row keeps the longwords that hold
anything as {value, keep} pairs, and the draw is a load, an and, an or
and a store per four pixels whatever the shape (`RsEndM` /
`RsDrawM`; `RsDraw` dispatches on the header's kind, so callers do not
care). The wheel tiles (`DrawCellM`) and the pop bursts and copies
(`DrawQuadM`) use it; the crew and the balls, whose runs are long,
stay run sprites until measured. A mask sprite is about twice the
bytes of a run sprite, so pass 31's faces (37 KB) went back and the
arena's halves are 40 KB; the release build has 7 KB of RAM to spare.
Under LoopyMSE the 1P loop now holds 172 entries and turns once in its
eighteen windows (`U 8 T 1 C 172 B 149`): the effects' quads are many
keys (quad, palette, flips, alignment). BLITTEST gained a case for
each painter against the reference flip painter and the reference bake
at every edge and flip, and reads OK; CACHETEST and STRIPTEST green.
What it should do on the console: a wheel from ~2 ms to ~0.4, a pop
effect sprite from ~0.25 ms to under 0.1 -- versus's `Y` by 3 ms or so
on an aiming frame, 1P's `S` by 1.5.

**Console, pass 33 (2026-09-06):** 1P `T 185 U 106 C 27 Y 22 W 23`,
heavy `H 4 D 1 C 34 Y 53 W 45 L 62` (L was 72); versus `T 213 U 132 C
34 Y 35 W 26`, heavy `H 17 D 1 C 53 Y 81 W 40 L 33` (Y was 88). Real,
and a third of the estimate. Every estimate this file has made for the
console has come out two to four times low, so `PROFT=10` is a boot
bench of the primitives themselves, two thousand draws each on the
fine clock with their touches: an 8x8 tile as a mask sprite (`K`) and
as a run sprite (`R`), a 16x16 quad as a mask sprite (`Q`) and through
`LP_FbSpriteF` (`S`), a ball (`B`), a 64x24 aligned `StripCopy`
(`P`), in microseconds a draw. The next cut is chosen from that table,
not from cycle counts.
Under LoopyMSE it reads `K 65 R 95 Q 109 S 184 B 160 P 151`: even
there, where data costs nothing, an 8x8 mask tile is 65 us -- about a
thousand cycles for twenty-four longwords -- because the row setup,
the hash lookup and the touch (`LP_FbTouchSkip`: the tracker, the
band records, eight guards) are most of a small sprite. Per-draw
overhead, not per-pixel work, is the shape of the cost.

The other half of the frame is the clear and the blit, `C` 2.7 and `W`
2.3 ms of every console frame for a few kilobytes of dirty bands. The
blit sends a band's span as EIGHT row transfers, one DMA set up and
waited for per row, unless the span is 192 px or wider; the clear
restores a span's eight rows with `LP_CopyEq`. `PROFT=11` is the boot
bench for those: microseconds per DMA of 8, 32, 128 and 1024 words
into the page not showing (`A B C D`), and per `LP_CopyEq` of 256 and
2048 bytes (`E F`). If A is close to C, a transfer is setup and the
blit should send whole bands far sooner than 192 px.

**Console, the two benches (2026-09-06).** Primitives, microseconds a
draw: `K 138 R 179 Q 235 S 381 B 307 P 477` -- a mask tile 138 against
the run tile's 179, a mask quad 235 against the nibble painter's 381,
a ball 307, and a 64x24 aligned copy 477. DMA and copies: `A 7 B 14 C
40 D 285 E 87 F 624` -- a transfer costs about 4.5 us to set up and
0.27 us a word after, so the blit's 192 px band threshold is about
right (the crossover is near 230 px) and the blit is byte-bound at
0.135 us a byte; but `LP_CopyEq` moves a byte in 0.3 us, 2.5 times
slower than the DMAC moves the same bytes, and every CPU copy in the
frame was that: the clear's band restores (`C`, 2.7 ms of every
frame), the strip keeps and restores inside `Y`, and the 17 ms
whole-surface restore of a rebuild. (Twenty-two cycles a longword for
a copy loop is the DRAM alternating rows between source and
destination on every access; pass 20's grouping could not help it and
the DMAC's dual-address burst does.)

### Pass 34: the restores and the strip copies by DMA

`LP_DmaCopy`
is a RAM-to-RAM copy through the blit's channel and mode, at most 2 KB
a burst so the ITU keeps its ticks (the MIDI byte clock), falling back
to `LP_CopyEq` for short or odd copies. `RestoreSpan`, `FbRestoreAll`
and `StripCopy` go through it, and a band restored whole goes as one
2 KB transfer. DIRTYTEST (the surface against the backdrop byte for
byte after every clear), PAGETEST, CACHETEST and STRIPTEST are all
unlit or green under LoopyMSE, whose DMA is instant, so the console is
the measurement: `C` should fall from 2.7 toward 1.3 ms a frame and
`Y` lose about a millisecond on a launcher miss, in both modes.

**Console, pass 34 (2026-09-06):** 1P `T 185 U 108 C 29 Y 23 W 23`,
versus `T 215 U 132 C 33 Y 36 W 26`, heavy lines within noise of the
last -- nothing moved, `C` up a little for the setups. So RAM-to-RAM
DMA is no faster than the CPU copy on this machine: PROFT=11 measured
RAM-to-VRAM, where only one side is DRAM, and a copy between two RAM
buffers costs about 0.3 us a byte whatever moves it (not on-chip: pass 38). `C` and `Y` come
down only by moving fewer bytes. Pass 34 stays (its fallback is what
it replaced, and the 2 KB bursts are harmless), but the lesson joins
the aliasing one: a bench has to move the same kind of bytes the code
moves. `PROFT=12` is the bench for the bus itself -- hand-assembled
loops in RAM, 1024 accesses each: longword loads from RAM, longword
stores, load-and-store pairs, longword loads from ROM, byte loads,
word loads, in cycles per access with the instruction's cycle left in
-- so that the 22 cycles a longword of a copy loop can be read off
rather than guessed at.

**Console, the bus (2026-09-06): `L 7 S 8 C 16 R 7 B 6 W 6`.** With
the instruction's own cycle taken out, a data access costs about six
cycles whatever its width and whichever memory it reads -- a byte, a
word or a longword, from RAM or from ROM -- and a load-and-store pair
is the two added, so there is no row penalty to arrange around (from RAM; pass 38). That
is the whole cost model of this console in one line: an instruction
fetched from RAM is about one cycle (`I` 11), a data access about six,
and the copy loop's 22 cycles a longword is its two accesses and its
three instructions plus the change. It also explains passes 20 and 34
at once: grouping the loads could not help, and the DMAC moving
between two RAM buffers pays the same two accesses a word as the CPU.
The DMAC into VRAM is fast because only its reads are DRAM. So
instructions are nearly free, memory accesses are the currency, and a
frame is bought with fewer bytes touched, restored and blitted.

`PROFT=13` counts those bytes under the emulator, where a count is as
true as on the console: what the clear restored, what the blit sent,
the area the touches declared, dirty bands and DMA transfers a frame.
The difference between the restored bytes and the declared area is the
band hull's inflation -- two sprites far apart in one band restore and
blit the span between them.

**LoopyMSE, PROFT=13:** 1P `R 191 B 659 T 408 N 11 D 155`, versus `R
383 B 1019 T 559 N 8 D 135` (tens of bytes a frame). The hull is not
the story: 1P restores 1.9 KB a frame and blits 6.6 (the blit sends
the hull of two frames' spans to each page, so about twice the
clear's bytes is its nature). At the console's rate 1.9 KB is 0.6 ms
of copying, against the 2.9 ms the clear phase measures -- and 155
DMA transfers a frame. The clear was doing its 1.9 KB as about 88 row
copies, each a call chain (RestoreSpan, LP_DmaCopy, Dma or
LP_CopyEq) with its stack traffic, its register writes and its spin,
and on a bus where every access is six cycles the bookkeeping of a
22-byte copy outweighs the copy several times over. The same held for
StripCopy (a call and a DMA setup a row) and for the scene key, a
byte-wise memcmp of 280 bytes -- 560 accesses -- every frame.

### Pass 35: a band's rows in one loop

`LP_FbCopy2D` copies a
rectangle in one loop, exact to the byte, longwords four at a time
through the aligned middle of each row; the clear's bands and spans
and `StripCopy` go through it (a whole band still goes as one 2 KB
DMA, which is faster than the CPU for 2 KB). `KeyEq` compares the
scene key by longwords. DIRTYTEST, PAGETEST, CACHETEST and STRIPTEST
unlit or green; under LoopyMSE `C` 11 -> 7 and `D` 155 -> 114. What
it should do on the console: `C` from 2.9 toward 1.5 ms a frame, and a
little off `Y`, in both modes.

**Console, pass 35 (2026-09-07):** 1P `T 183 U 99 C 20 Y 22 W 23`
(from 185 / 108 / 29), versus `T 209 U 126 C 27 Y 36 W 26` (from 215 /
132 / 33); heavy 1P `H 4 C 28` (39), versus `H 15 C 48` (52). The first
frame-wide gain since pass 19: 0.9 ms off the clear in both modes, and
versus's frame six tenths of a field shorter. The blit is next by the
same reasoning -- 6.6 KB a frame as about 110 row transfers, each a
setup -- and whether the CPU should write narrow rows into VRAM itself
turns on the one access cost not yet measured, so `PROFT=14` times a
longword store into the page and a load from it, then a band of eight
rows sent by `LP_FbCopy2D` against eight row DMAs at 32 px and 96 px.

**Console, VRAM from the CPU (2026-09-07): `V 9 X 11 A 120 B 86 C 262
D 156`.** A longword store into the page is nine cycles and a load
eleven -- VRAM is slower than RAM from the CPU's side -- and a band of
eight 32 px rows is 120 us by the CPU against 86 by eight row DMAs,
262 against 156 at 96 px. The blit keeps its DMAs, at about 6.5 us a
transfer plus 0.27 us a word, and is near its floor for the bytes it
sends.

### Pass 36: the touch walks the armed guards; the wheel and a burst touch once

What the bus prices next is the touch: every sprite draw
declares its rectangle through `LP_FbTouchSkip`, and whenever a
guard's bands are involved -- the launcher's always are -- `GuardTouch`
read all eight guards' bounds whether armed or not, about 70 accesses,
some 33 us, thirty-odd times a frame. The wheel did it fourteen times
a draw and a burst four. `GuardTouch` now walks a list of the armed
guards that arm and drop maintain, and `DrawGear` and a burst draw
their tiles and quads with the touch held off (`rs_no_touch`) and
touch their box once. DIRTYTEST, which is exactly the test of a
declared rectangle, PAGETEST, CACHETEST, STRIPTEST and BLITTEST (same
checksum) pass. What it should do on the console: a few tenths off
every frame, and about 0.4 ms off a wheel draw -- so versus's `Y` on
an aiming frame by close to a millisecond.

**Console, pass 36 (2026-09-07):** 1P `T 182 U 99 C 19 Y 22 W 23`,
versus `T 208 U 126 C 27 Y 35 W 26`, heavy versus `Y 85` (from 88). A
quarter of a millisecond: the guard walk was a smaller share of the
138 us tile draw than estimated, and where the rest goes is not known,
only inferred. `PROFT=15` takes the draw apart at boot: the hash
lookup, the mask rows without the touch, the touch with two guards
armed over the spot and with none, a mask quad's rows and a ball's
runs, two thousand of each in microseconds. The wheel is fourteen of
these a draw and versus draws two wheels on every aiming frame, so
whichever part carries the 138 is worth about 3 ms of versus's heavy
frame.

**Console, a tile draw apart (2026-09-07): `F 7 M 77 T 73 U 39 Q 217
B 229`.** The hash lookup is 7 us, the tile's mask rows 77, and the
touch 39 us bare and 73 with two guards over the spot -- as much as
the rows -- so a tile draw is the three added, and a frame's thirty-
odd touches are one to two milliseconds by themselves. A mask quad's
rows are 217 us and a ball's runs 229: a 16x16 sprite is a fifth of a
millisecond of rows whichever way it is stored, and the run form's
per-run cost and the mask form's four accesses a longword come out
about even on the console.

### Pass 37: touches inside a strip are deferred to its hull

The
launcher strips were the worst of the touches: every piece drawn
inside a strip's tracker touched on its own -- the crew's groups, the
pointer, the wheel, the two balls -- and then the keep copied the hull
anyway, and the release restores the hull next frame. While a strip's
tracker is open `LP_FbTouchSkip` now only widens the tracker, and
`LP_FbTrackEnd`, when it closes the outermost tracker, makes the one
real touch for the hull (`TouchNow`). The bands, the blit's record and
the guards see the hull instead of the union of its pieces, a superset
that moves no more bytes than the keep and the release already did.
The strip's own guard is dropped before its keep ends the tracker, so
the hull never dirties it; an inner strip (versus's wheel inside its
launcher) is dirtied by the hull, as the crew drawn over it dirtied it
before, and in versus the wheel is copied whole on every launcher miss
regardless. DIRTYTEST -- the test of a declared rectangle -- PAGETEST,
CACHETEST and STRIPTEST pass in 1P, DIRTYTEST in versus (the versus
STRIPTEST build no longer fits in RAM beside the profiler's arena).
What it should do on the console: some 0.4 ms off a 1P launcher miss
and 0.8 off a versus one -- `Y` on the heavy frames -- and a little
off every frame that touches a strip.

**Console, pass 37 (2026-09-07): versus `T 204 U 123 C 27 Y 32 W 26`**
(from 208 / 126 / 35). Three tenths of a millisecond a frame. This is
where the console campaign stops. The state of the port on the Floopy
Drive: 1P about 55 fps with 4% of frames taking two fields, versus
about 48 fps with about 15%. Of the passes since 30, only 35 (the
clear's rows in one loop) and 37 gave a frame-wide gain; the wheel
faces, the DMA copies and the guard walk gave nothing measurable, and
each was defensible from the numbers in hand -- which is the lesson.
What is left is known and priced: versus's heavy frame is 21 ms and
would need 4.5 off to stop doubling; the wheel as one stored face is
worth about 2.5 of that but needs the front-end buffers overlaid to
find 100 KB of RAM, and the rest is the launcher rectangle restored
and blitted on every aim, which is the strip design itself. One ROM a
round -- the versus fine line -- is enough to judge any further pass.

CACHETEST needed a repair first: since pass 23 its two passes could
not agree by construction -- the first frame still holds the launcher
rectangle the clear was promised to leave alone from the frame before,
the rebuilt second frame does not. CACHETEST builds make no promises
now, so nothing is held and every rectangle is restored, and the field
compare means what it meant.

Three things about the readout are deliberate, and each cost a wrong
answer first:

* **It is baked into the backdrop once a window, not drawn every frame.**
  At three lines it cost 9 ms a frame, which is enough to change which
  display boundary the frame lands on — the instrument was moving the
  thing it measures. `LP_FbClear` reproduces it for free.
* **It sits on an opaque strip.** The glyphs are transparent inside, so
  over the playfield a `0` reads as whatever bubble shows through it.
  A reading of `110` was really `0`.
* **Take readings with the game actually playing** — `PROFILE=1
  AUTOPILOT=1` is the honest 1P case. An idle capture sits in the
  hurry-up banner, which is ~11 ms a frame of drawing no real session
  spends much time in. An earlier "7.1 ms aim tracer" was that banner;
  the tracer is 1.8.

`DIRTYTEST=1` checks that `LP_FbClear()` leaves the surface equal to
the backdrop, all 57344 bytes of it, after every clear on every screen;
the top of the display goes red for the rest of the run if it ever does
not. See pass 6.

`STRIPTEST=1` does the same for the launcher and HUD strip caches,
composing the frame twice and forcing the strips to miss on the second
pass. The second pass DOES drop the playfield cache -- that is what
makes it check `ScenePatch()` too -- but it puts the generation counter
back before the sprite half, because that counter is in the strips' own
keys and a strip kept under a bumped one misses on the next frame's
first pass. Two versions of the test got that wrong and could therefore
never fail. The strips are versus-only, so run it as
`SCENE=vs STRIPTEST=1`. See pass 9 and the 2026-09-03 correction under
it.

`CACHETEST=1` builds a third thing: it composes every playing frame
twice, once from the playfield cache and once with the cache dropped,
and holds a green bar (all frames agreed) or a red one (one did not)
across the top of the screen. See pass 5.

`BLITTEST=1` builds a different thing: it renders a fixed script through
every compositing primitive and through in-place copies of the versions
those primitives replaced, and holds both framebuffer checksums plus
`OK`/`DIFF` on screen. It is how a change to those loops is shown to be
invisible. Note `LP_FbBubble` and `LP_FbDot` are not in it: nothing in
the game calls them any more.

### Pass 38: what LoopyAttorney found on the console (2026-11-07)

LoopyAttorney has a console bench (its `notes/hardware-checklist.md`, section 44,
one console, each figure carrying about 0.35 of loop share) and the Hardware
Megadoc. Cycles an instruction, for a loop whose every instruction reads work RAM:

| code runs from | one row | two rows |
| --- | --- | --- |
| on-chip RAM | 1.90 | 3.96 |
| cartridge | 5.18 | |
| work RAM | 6.65 | |

So **the "no row penalty" reading above is wrong, in pass 20 and in the bus bench.** Those
benches ran from work RAM, where every data access and the fetch after it change row, so
they measured the change. Work RAM takes 1 cycle in a row and 3 across (1024-byte rows), and
an open-row write costs about 2. "A fetch from RAM is one cycle" holds only in the open row.
DMA between two work RAM buffers is 7.7 cycles a word, 0.24 us a byte: the 0.135 pass 34 chose
it on is the rate to the bitmap.

Ported here, with none of the gain measured on this game:

- **Fast bitmap mode**, `0x0C05E000` bit 0, set in `LP_VideoInit`. On Attorney's console, DMA
  to the bitmap went 6918 to 8904 KB/s and a CPU write 4.66 to 3.66 cycles, with data checked
  and the picture reported clean. Expect `W` to drop.
- **`LP_FbCopy2D` and `RsCopy` in on-chip RAM** (`LP_ONCHIP`, 0x0F000000, 1008 bytes, the
  build prints what is used: 632). Nothing else here used that RAM.
- **`LP_CopyRam`**, `platform/lp_onchip.s`, twelve halfwords read then twelve written, for
  `RestoreSpan` and a whole-surface restore in place of DMA. Attorney's cost model, fitted to
  that bench, gives about 2.5 cycles a byte against the DMA's measured 3.9. By those rates a
  full restore goes from about 14 ms to about 9. Expect `C` to drop.

The emulator cannot show any of this, since it charges fetches only, so `PROFILE=1` on the
console is the test. Compare with pass 36: 1P `T 182 U 99 C 19 Y 22 W 23`, and pass 37: versus
`T 204 U 123 C 27 Y 32 W 26`. Not ported: its
cost model `tools/lp_cost.py` and `BENCH=mem`, which would pick the next routines to move, and
libgcc's helpers in work RAM, which little RAM code calls here. `RsDraw`, at 420 bytes, does
not fit beside these three.

Checked on LoopyMSE for correctness only, about a minute each: DIRTYTEST on 1P and versus,
CACHETEST on 1P and STRIPTEST on versus, all clean. STRIPTEST no longer links at the 8K stack,
being 2 KB over, so it was built with `STACKSIZE=4K`.

### Pass 39: round 100 under the profiler (2026-11-08)

The console slows down on round 100 and nowhere else. The boss round has its own draw,
`DrawBoss`, and none of passes 5-37 reached it. It bypasses the playfield cache and
repaints every bubble every frame. It paints the cage ring a pixel at a time from ROM and
the boss as about forty `BakeCellTo` cells. It runs the wheel, the launcher and the HUD
raw. Its branch of the main loop also `continue`d before `PROF_END()`, so no reading has
ever included it.

It is profiled now (`PROFILE=1 SCENE=boss`; add `PROFFINE=1` for the console). The slots
mean something of their own there (`BOSS_PROF`):

| field | phase |
| --- | --- |
| `C` | the clear and the ring/body palette |
| `D` | the field and its sparkles |
| `X` | the boss |
| `Y` | the launcher: wheel, pointer, crew, the two balls, the shot |
| `Z` | the effects: fallers, bursts, the volley's carriers, the tracer |
| `O` | the cards and banners |
| `W` | the blit |
| `P` | the wait |

`S` stays 0. The HUD stands down in a PROFILE build, as everywhere.

**LoopyMSE, idle at the start of the fight:** `FRM 165 L 4 C 11 D 35 X 34 Y 25 Z 9 W 10
O 3 P 34 M 160 B 0`. That is 13.1 ms of CPU, with the boss as dear as the whole field.
(The first note here read the photo's `P 34` as 84 and gave 8.1 ms. The log below
corrected it.) The ROUND card's windows run 26 ms, every frame over a field, even here
(`O` 13 ms). The emulator charges fetches only, so the console reading decides the order
of the passes that follow (plan: field into the cache, the ring as a run sprite, the boss
cached, the launcher and HUD on 1P's strips).

**`PROFLOG=1`** (with `PROFILE=1`) writes every window into SRAM from `0x0100`, after the
game's own blocks, which it never touches. There are 247 windows in a ring, which is
four to eight minutes. Each window carries:
- its phases, `M` and its count of frames over a field;
- how many of its frames had the aim moving, a shot in flight, the volley, the hurry
  banner, or a card up;
- the boss's pose changes and the bubbles on the board.

The log is cleared at boot, so dump the SRAM before the next power-on.
`tools/proflog.py SAVE [--all]` finds the log by its magic (also in a dump with swapped
16-bit words) and prints the windows grouped by situation and by bubble count. LoopyMSE
keeps SRAM as `<rom>.sav`, which is how the reader was checked. Twenty-five seconds there,
in tenths: idle `CPU 136 C 10 D 35 X 33 Y 25 Z 8`, M up to 300 in the card windows.

**Console, first log (2026-11-08, `loopy-bossprofile1.sav`, 29 windows):** every frame
of the fight is over a field (`B` 100 in every window), so the fight never runs above
30 fps. In tenths:

| board | CPU | D | X | Y | C | W | Z + L |
| --- | --- | --- | --- | --- | --- | --- | --- |
| start (16 bubbles) | 245 | 57 | 62 | 43 | 29 | 30 | 17 |
| late (39 bubbles) | 323 | 128 | 62 | 42 | 38 | 36 | 17 |

`D` grows with every bubble and `X` (the boss) is a constant 6.2 ms. The ROUND 100 card's
windows run 51 ms a frame, `O` 26 ms, because the card is composited every frame.

### Pass 40: the boss round's field in the playfield cache

`DrawBoss` now starts with `SceneCompose()`, which is the clear-and-cache half of
`DrawGameOnce`, split out for it. The cache does the following in the boss round:
- `SceneKey` carries the boss grid, with the volley's unarrived cells hidden as before
  (`SceneGridOf`, shared with versus's `SceneGrid`).
- `DrawSceneStatic` draws it with `DrawBossField`: the canvas balls, and code 12 as the
  ring.
- `ScenePatch` repaints the cells a landing, a pop or the cage's teardown changed, as in 1P.

`DrawRingBall` now honours the field painters' clip window, which a patch relies on.
`SceneCacheBypass` is gone, since nothing composites for itself any more. Two details:

- **The card stays out of the boss's cache.** The ROUND 100 card (row 9, y 72) overlaps
  the boss's bottom quads (to y 80). The port draws the card over the boss, and a cached
  card would go under it. Whether the original layers it the other way has not been
  traced, so the card is still drawn last, every frame. The clear's panels only come
  after the boss has dropped off the screen, and they stay where they were for the same
  reason.
- **The clear makes no strip promises in the boss round** (`ClearStrips`). The fight
  draws no strips, and a launcher strip left held by round 99's last frame keys off the
  same `game`. It would have its rectangle skipped by the clear and never copied back.

Checked on LoopyMSE with posted keys (shots, the cage hit, a volley with `FROM=8`):
- `CACHETEST=1 SCENE=boss` was green in 24 of 24 shots, twice.
- Faulted (the key frozen) it went red from the first shot.
- `DIRTYTEST=1 SCENE=boss FROM=8` was clean.

`AUTOPILOT=1 SCENE=boss` is no fixture for this: that build draws the cage black and no
boss. This was not investigated: the same flags without `AUTOPILOT` render correctly.

**LoopyMSE, PROFLOG, about a minute:** `D` 35 to 3-4 and CPU 136 to 95-102 in play. `M`
now reads about 320 with `B` at 1.6, which is one frame a window: the readout's own bake
drops the cache once a window, as the top of this file warns for 1P. That rebuild
costing 32 ms on the emulator is the price of a full boss field, ring by pixel. Only a
pause, the entry and that bake pay it.

### Pass 41: the boss as a run sprite a pose

The boss's body was about forty `BakeCellTo` cells a frame, 6.2 ms on the console. The
eight poses are fixed: every one sits inside (8, 8)..(56, 56) of the base. So
`DrawBossBody` composes a pose once into the run-sprite canvas (`DrawBossPose`, the same
back-to-front piece order) under `RS_BOSS` and the pose number, and draws it after as a
copy a run (`RsDraw`). The defeated body is a palette swap, so one sprite serves both
palettes. The death hop moves only the y it is drawn at. If the arena can't hold the
sprite, the boss is drawn the plain way as before.

`CACHETEST=1` checks it too: after the sprite, the plain pose is drawn over it, and any
change to the 48 x 48 box turns the bar red. This was green over 30 shots of a fight
with the flap's volley (`FROM=8`), and red from the first shot with the sprite drawn
1 px right. The two death poses (5 and 7) were not reached on LoopyMSE.

**LoopyMSE, PROFLOG, about a minute:** `X` 34 to 6, CPU in play 136 (before pass 40) to
65-74. The launcher (`Y` 25) is now the largest phase.

**Console, second log (2026-11-08, `loopy-bossprofile2.sav`, 97 windows), passes 40 and
41:** in play CPU 120-150, from 245-323. `D` is 5-11, from 57-128, and no longer grows
with the board. `X` is 11, from 62. `B` is 1-7% aiming and 15-29% in windows with pops
or landings, and every window carries the bake's own rebuild (`M` about 60 ms, one frame
in 64). The rest: `Y` 43 (the launcher, untouched), `C` 22, `W` 23, `Z` 11-25 with pops.
The user: "definitely feels better now", the chunkiest part being aiming under the ROUND
100 card (`O` 255, 40 ms frames).

### Pass 42: the boss round's cards in its cache, copied back on top

The cards were left out of pass 40 because the port draws them over the boss, and the
original agrees. The cards are BG2 map words with the priority bit (`sub_00F15A`'s bias
`$3C6F` has bit 13 set). Every boss OAM record carries priority 0: all eight frames at
`$85:F397`, read from the ROM. `sub_05F074` adds no priority bits while `$0AAC` (HP) is
above 0, and ORs `$3000` only once it is 0. Mode 4 puts OBJ priority 0 behind BG2's
high tiles.

What makes it cheap is that every panel cell is opaque: `DrawPanelCell` writes colour 0
as the backdrop index. The boss round now works like this:
- It puts its card into `scene_card` (`BossSceneCard`, in the old `DrawBoss` order), so
  the card is composited into the cache with the field, as 1P does.
- `DrawPanelCell` records the cells it draws as horizontal runs while the boss's static
  scene is composed.
- At the end of the frame, `BossCardOver` copies those runs back from `scene_img` over
  whatever the sprites drew (`LP_CopyWork`). It needs no touch: where nothing was drawn
  the frame already holds those bytes, and where something was, its own touch covers it.

The result is byte for byte the card drawn last, at a row copy for each cell row. If the
list ever overflows (40 runs; the bonus card needs about 24), the card is drawn the
plain way. The hurry banner is still drawn per frame, never under a card or after the
win, as before.

`CACHETEST=1` also redraws the plain card over the copy and goes red on any change.
Faulted (no copy-back) it went red as soon as the boss's feet showed through. These were
green on LoopyMSE:
- 30 shots with the ROUND card and play.
- With a temporary 1-HP boss and an in-ROM auto-fire, the whole win: the cage hit, the
  death hop with both death poses (which also covers pass 41's sprite), ROUND CLEAR, the
  SEC/PTS card and SPECIAL BONUS. Posted keys had been dropped every time.

**LoopyMSE, PROFLOG:** card windows' CPU 257 to 80, `O` 130 to 7-16.

### Pass 43: the boss round's wheel, HUD and launcher on 1P's strips

The launcher was the last thing the boss round drew raw every frame, 4.3 ms on the
console. It now goes through the strips 1P keeps:
- `gr_strip[0]` holds the wheel and the bubbles that reach it (`GearKey1P`).
- `hud_strip` holds the score (`HudKeyBoss`, byte 6 = 2 so it never matches a 1P key).
- `ln_strip[0]` holds the pointer, the crew and the two balls (`BossLnKey`, through
  `LnKeyFrom`, which `LnKey` now wraps).

The clear makes 1P's promises on the boss's keys (`ClearSkipStripsBoss`). `StripVerify`
covers the boss round too: its second pass is a `DrawBoss` that puts the generation back
between its halves.

**The fallers now go over the wheel, as in 1P.** The fix for the missing pop effects
(`c26fa83`) had put them before `DrawGear`. The original can't draw a faller under the
wheel: the wheel is BG1 map cells and a faller is a sprite. The strips also need the
fallers after the wheel's strip. Nothing else moved:
- The sparkles and the boss stay between the field and the wheel.
- The carriers, the bursts and the hurry banner stay after the launcher.

**What the boss round draws under its strips.** The sparkles and the boss come before
all three strips, and the fallers before the launcher's. 1P draws nothing under its wheel
strip. A strip copied or held over something drawn under it this frame hides whatever
should show through:
- `STRIPTEST` caught it on a landing sparkle on a bubble hung low enough to sit inside
  the launcher's rectangle.
- The boss's death fall crosses both strips.

So the draw tracker records the box of each of those (`boss_under_a`, `boss_under_b`),
and a strip whose rectangle it reaches misses and is not kept (`BossUnderDrop`). A miss
after the clear's promise is still exact: a promise is only made on an unchanged key, so
the unrestored rectangle holds the very pixels the redraw puts back. 1P draws its fallers
and sparkles before its launcher strip as well. Whether one can sit inside that rectangle
in a 1P round has not been checked.

All runs on LoopyMSE used a temporary in-ROM driver (aim sweeping, a shot every 90
frames), because posted keys are dropped:
- `STRIPTEST=1 SCENE=boss FROM=8` (`STACKSIZE=3K`: 4K no longer fits beside the test's
  block sums) was green over 48 shots, five minutes of play to a lost fight.
- With a temporary 1-HP boss, the whole win was green: 43 shots, death fall and the
  three panels included.
- With `BossUnderDrop` faulted out, the win went red at the death fall.
- `CACHETEST` and `DIRTYTEST` were clean.

**LoopyMSE, PROFLOG:** `Y` 25 to 10-13, CPU in play 65-74 to 49-58.

**Console, third log (2026-11-08, `loopy-bossprofile3.sav`, 86 windows), passes 42 and
43:**
- CPU in play is 117, from 134.
- `Y` is 27 idle, from 43, and 42 while aiming: the crank turns every frame, so both of
  its strips miss.
- The card window is 138, from 405.
- `B` is 5-9%, every window still carrying the bake's rebuild.

A third of the windows read `O` 7864 or so: one frame's negative delta wrapped through
`uint32_t`, which is the next pass's first item.

### Pass 44: the clock race, the bake, card changes and the ring

- **`LP_ClockFine` read ahead by a tick.** It read the tick count, then the counter, then
  the compare-match flag. A wrap between the last two added a tick to a count from before
  it, 2 ms ahead, and the following reading came out earlier. The flag is now read on
  both sides of the counter, and the read retried if it changed. Only `PROFFINE=1`
  builds read this clock. Logs taken before this need the slot that wrapped (anything
  over 6000 tenths) reduced by 7864.
- **The readout's bake no longer drops the cache.** Over a live cache on the plain
  backdrop, `ScenePatchTop` patches the top 32 rows the readout writes, as a landing is
  patched. The HUD strip, which sits in those rows, is dropped with them. Every window's
  worst frame used to be the bake's own rebuild, about 60 ms on the console. `M` and `B`
  now read the game: LoopyMSE `M` 300 to 80-200, `B` 1.6 to 0-0.5.
- **A card going up, coming down or changing is a patch, in every mode.** `ScenePatch`
  masks the card out of its must-match compare. It then patches the union of the old and
  new card boxes, which `CardBox` learns by running the card's own draw with
  `DrawPanelCell` measuring instead of drawing. A card box is exempt from
  `SCENE_PATCH_MAX` (at most 224 x 56). The end of every round's intro was a full
  rebuild: about 60 ms on the console, three or four frames lost as play starts. So were
  the clear's panel changes in 1P and in the boss round.
- **The cage ring is a run sprite** (`RS_RING`, drawn through the clip window). Sixteen
  of them a pixel at a time from ROM were most of a boss-field rebuild, and a cage hit
  patches its neighbours. The function also moved out of work RAM (JP 99.91% to 99.87%).

`CACHETEST=1` was green on LoopyMSE in all of these:
- 36 shots of the boss fight (the in-ROM driver again, removed after).
- 36 shots of a whole 1-HP win: ROUND off, ROUND CLEAR on, SEC/PTS, SPECIAL BONUS.
- 36 shots of 1P under `AUTOPILOT=1`: its ROUND card and a ceiling drop.
- 36 shots of `SCENE=vs`: its double ROUND card.

**Console, fourth log (2026-11-08, `loopy-bossprofile4.sav`, 69 windows), pass 44:** no
wrapped deltas, and `M` reads the game now. In tenths:

| situation | CPU | C | D | X | Y | Z | W | M | B% |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| idle | 101 | 23 | 2 | 12 | 22 | 15 | 21 | 228 | 5.9 |
| shooting | 105 | 24 | 2 | 11 | 26 | 12 | 23 | 214 | 4.5 |
| aiming | 120 | 27 | 1 | 11 | 40 | 11 | 23 | 169 | 1.6 |
| volley | 96 | 21 | 4 | 11 | 19 | 14 | 20 | 200 | 4.1 |
| card | 89 | 15 | 0 | 11 | 7 | 11 | 14 | 222 | 1.6 |
| all | 105 | 24 | 3 | 12 | 25 | 13 | 22 | 215 | 5.0 |

`M` 982 in the first window is the fight's entry rebuild. The windows with `B` over 15%
are the ones with pops (`Z` 22-28), where the bursts, the fallers and the landing's patch
land on one frame of about 20-34 ms.

**Where round 100 stands:**

| | before (log 1) | now |
| --- | --- | --- |
| CPU a frame | 24.5-32 ms | 10.5 ms |
| frames over a field | 100% | 5% (1.6% aiming) |
| the ROUND card's frames | 51 ms | 9 ms |

That is in line with 1P (about 4%), which was the plan's mark. What is left is shared with
every round: the pop frame, the clear (`C` 2.4 ms) and the blit (`W` 2.2 ms).

### Pass 45: the SRAM log for every mode

The boss round's passes changed shared code, and two results already reach 1P and versus:
- A card going up or down is a patch (pass 44), so neither mode pays a full rebuild at
  the end of every round's intro any more.
- `M` and `B` read the game rather than the readout's bake.

What 1P and versus lacked was the log: their last console readings were photographs from
September. `PROFLOG=1` now writes every mode, in version 2 of the record:
- **The mode in `flags`:** 16 versus, 32 1P, 64 CHALLENGE, 128 the demo, beside the
  boss's 1, 2, 4 and 8.
- **What each side was doing:** an aim moving, a shot, garbage rising, a hurry banner;
  in versus, either side counts.
- **Cards:** in versus the round-end banners count as cards too.
- **`patch`:** the frames that patched or rebuilt the cached field. It replaces the
  boss's pose count.
- **`fx`:** the frames with pop effects running. It replaces the constant frame count.
- **The bubbles on the board:** both fields together in versus.

`tools/proflog.py` reads both versions, takes the old clock's wrapped deltas off on the
way in, and groups the windows by mode and situation, with "pops" (`fx` of 8 frames or
more) as a situation of its own. The boss logs had put the heavy frames there.

The slots mean what the top of this file says for 1P and versus (`O` is the 1P wheel,
`X`/`Y`/`Z` split the sprites), and what `BOSS_PROF` says in the fight. A console ROM of
the plain game (`PROFILE=1 PROFFINE=1 PROFLOG=1`, no `SCENE`) logs whatever is played
from the title. 247 windows is about four minutes, so one mode a dump.

Checked on LoopyMSE: `AUTOPILOT=1` and `SCENE=vs` logs read back grouped. The autopilot
build logged no pop effects although its score climbs. That build has its oddities (it
draws round 100 wrongly), so it was not chased.

**Console, first logs of 1P and versus (2026-11-08):**

| | 1P (`loopy-gameprofile-1p.sav`, 163 windows) | versus (`loopy-gameprofile-vs.sav`, 89 windows) |
| --- | --- | --- |
| CPU a frame | 8.1 ms | 16.9 ms |
| frames over a field | 3.1% | 37.5% |
| worst frame in a window | about 20 ms | 40-48 ms, in nearly every window |
| over a field, by situation | 7.1% in pop windows | pops 33%, garbage 47%, card and round end 64% |
| `C` / `D` / `Y` / `W` / `L` | 1.6 / 0.3 / 1.8 / 1.6 / 0.7 ms | 3.3 / 2.6 / 4.6 / 2.6 / 1.5 ms |

Versus is worse than pass 37's photographed "about 15%". The window means cannot say what
the 40 ms frames are. The computer player is not it: it already runs one shot prediction
a frame (`plan_step`).

### Pass 46: the worst frame taken apart, and patches that skip what they cannot touch

- **`PROFLOG` version 3** keeps each window's worst frame: its own phases (`worst[]`,
  from `prof_frame_acc` when `ProfEnd` sees a new maximum) and what it was doing
  (`wkind`: the cache held, patched or rebuilt, and pops, a shot, a card, garbage, an
  aim, a hurry banner). The record is 54 bytes, so the ring is 146 windows, about two
  and a half minutes. `tools/proflog.py` takes the worst frames apart by mode and by
  kind. On LoopyMSE, versus's frames over a field were nearly all field patches (`D`
  8-18 ms), the frames where a ball landed or garbage arrived.
- **A patch skips the balls wholly outside its clip window** (`DrawFieldCells`,
  `DrawBossField`). `ScenePatchRect` repaints a rectangle by running the field's whole
  draw clipped, and every ball, 80-100 over versus's two fields, went through the
  run-sprite lookup and a walk over all its runs before drawing nothing. On the console
  that is data accesses at about 6 cycles each, an estimated 0.1 ms a ball. This changes
  no pixel. `CACHETEST=1` was green over 30 shots each of versus, 1P (`AUTOPILOT`) and
  the boss round.

**Console, second logs (version 3, after pass 46):**
- **1P:** 8.3 ms a frame, 2.8% over a field.
- **Versus:** 16.7 ms, 38.1% over, so pass 46 moved it little. All 77 of versus's
  windows had their worst frame over a field. Taken apart:

| worst frame | windows | CPU | C | D | S | Y | W |
| --- | --- | --- | --- | --- | --- | --- | --- |
| patched (some with pops, aiming, garbage) | ~50 | 32-55 ms | 5.6-7.5 | 12-19 | 1-14 | 6-10 | 3.5-5 |
| rebuilt (a compress) | 8 | 100-118 ms | 11 | 59-67 | 1-6 | 12-38 | 7 |
| cache held, card up | 6 | 31 ms | 5.5 | 8 | 1 | 11 | 3.7 |

1P's worst frames were rebuilds too (79 ms) and patches over a card (66 ms, `D` 51).

### Pass 47: a patch draws only what it reaches, and a compress patches its side

- **Panels under a patch's window.** In versus, `ScenePatchRect` redrew both gauges, the
  TOTAL panel and the card in full for every rectangle, reaching it or not. They don't
  clip, so they reproduced their own pixels at full cost. `DrawSceneStatic` now draws each
  only if its box reaches the clip window (`ClipHits`). The boxes are the ones
  `ScenePatch` restores when they change, which is their whole extent. The card is
  measured by `CardBox` (`CardHitsClip`). 1P's card gets the same treatment. The boss
  round's card is still drawn on every patch, because `BossCardOver` relies on its
  recorded runs.
- **A compress patches its own side.** A change of the stagger phase or of the ceiling
  was a rebuild of the whole screen, both fields in versus. Now it adds that side's field
  as a patch rectangle (`SideFieldBox`), exempt from `SCENE_PATCH_MAX` like a card box.
  The rectangle is the field's width plus 8 px each way. It runs from the ceiling's top
  to the lowest of the two ceilings and the two lowest bubbles, old state and new.

Checked on LoopyMSE:
- `CACHETEST=1`: 1P (`AUTOPILOT`) was green over 25 shots through its ceiling drop, and
  versus over 40 shots.
- Faulted (the side box cut to 20 px), 1P went red from the drop on. So the side patch is
  the path that ran, and the test can see it.
- `STRIPTEST=1 SCENE=vs` (`STACKSIZE=3K`) was green over 45 shots.
- No versus ceiling drop was seen in these runs; versus's drop is the same code on its
  own side.

**Console, third logs (after pass 47):** 1P 8.7 ms a frame, 3.6% over a field. Versus:

| | before (log 2) | after (log 3) |
| --- | --- | --- |
| CPU a frame | 16.7 ms | 15.5 ms |
| frames over a field | 38.1% | 36.6% |
| mean worst frame of a window | 44.6 ms | 34.6 ms |
| worst frame in play | 100+ ms | 44 ms |

`D` is 1.5 ms a frame (from 2.3). Patches are no longer what makes versus's worst frames:
most are frames whose cache was held, at 22-30 ms, made of the two launchers (`Y` about
10 ms when both miss), the clear (5), logic (2-7), pops (`S` up to 6) and the blit (3).
In play the mean frame is already 13.5-14.5 ms against a 16.7 field, so any frame with
an aim, a pop or garbage tips over. That baseline is what pass 37 left: the launchers'
strips miss on every aim, the clear restores what the sprites covered, and the blit
sends it.

**Console, fourth versus log (2026-11-22, `LoopyPbob-US-profile1.sav`, 83 windows, against
the computer).** Built as before (`PROFILE=1 PROFFINE=1 PROFLOG=1`), on main at 23139b1:
after the attract's versus demo (the deal's order, the wider compress counters), the mouse
(the controller scan's mode) and the music clock (the tick handler reads ITU2 on the
console, and so does `LP_ClockFine`). The question was whether any of them cost versus a
little. None did:

| | log 3 | log 4 |
| --- | --- | --- |
| CPU a frame | 15.5 ms | 14.5 ms |
| frames over a field | 36.6% | 33.2% |
| mean worst frame of a window | 34.6 ms | 34.0 ms |

The worst frames: 88-143 ms at the round changes (the opening deal's rebuild, the round-end
card's patch and rebuild; log 3's 44 ms "in play" left those out), and in play six frames of
47-68 ms, each a patch of 30-45 ms (`D`) with 80-110 bubbles on the two boards. Those look
like ceiling drops, which patch a whole side (pass 47) and which log 3's runs never met;
the log has no flag for a drop, so that reading is inferred. Log 3's dump no longer
exists: this compares against the figures above.

### Pass 57: the drops logged and copied faster; the banners tried as sprites and dropped (2026-11-22)

- **The log names a drop.** `PROFLOG`'s record had a pad byte; it is `wdrop` now, the
  sides whose ceiling came down in the window's worst frame (set where `ScenePatch` sees a
  side's phase or ceiling change), and `tools/proflog.py` adds `+drop` to that frame's
  kind. Older logs read 0 there.
- **A drop's patch copies through `LP_FbCopy2D`.** `ScenePatchRect` restored the plain
  scene under its rectangle and copied the result back into the cache a `memcpy` a row;
  a drop's rectangle is its side's whole field, some 19 KB each way. Both copies go through
  the on-chip grouped-longword copy now. CACHETEST green under LoopyMSE.
- **The round-end banners as cached sprites -- tried, measured slower, taken out.** Each
  banner composed once into the canvas as two mask sprites (up to 108 px against the
  canvas's 64), kept at alignment 0 and drawn at any x by a shifting mask draw (two of
  sub_00F472's four motions circle their rest a pixel at a time; all four alignments of
  both would want about 50 KB of the arena). CACHETEST green, pixel for pixel. The console
  read it slower: in the windows that were banner frames throughout, `D` 12.0 ms became
  14.0 and 23.2. Likely the arena: the crews' win and lose loops fill it while the banners
  are up, the banners' 15 KB are emptied with the half they sit in and recomposed, and a
  recompose costs more than the pieces; the circling motions' shifted draw may add to it.
  The log cannot tell the two apart. A store of their own would need about 15 KB the
  release does not have, so the banners stay drawn a piece at a time.
- **`SCENE=vsbanner`**: `SCENE=vs` with every round decided as it starts, so the banners
  fly in again and again without a round being played out.

**Console, fifth versus log (2026-11-22, `LoopyPbob-US-profile2.sav`, 95 windows, the
build with the sprites):** eight worst frames carried a drop. Their patch averaged about
26 ms (`D`) and the frames 41-50 ms, against about 36 ms and 47-68 ms for the frames the
fourth log could only suspect, at the same 80-100 bubbles. Over all, 15.4 ms a frame and
35.1% over a field, against 14.5 and 33.2%: the banners, and a session with more garbage
in it.

### The versus launchers: planned, measured and stopped (2026-11-22)

The last item below -- a different launcher design -- was planned on a branch of its
own (`launcher-plan`, not merged) and stopped before anything was built, at the user's
decision. The idea: the two launchers on BG0, which can sit above the bitmap and is free
during play, composed in software into tiles and sent to VRAM only when they change, so
the bitmap no longer restores, blits and keeps their rectangles. What the plan found:

- **Draw order (from the US ROM).** The OAM shadow is at `$0112`, four bytes a sprite;
  mode tables are indexed `$0824 * 2 + $0822`. In versus, lowest slot (in front) first:
  pop bursts from slot 0, priority 3 (`sub_00E0FD`: `$099C` = `$0112`; attributes
  `$80:E05D`); the round-end banners from slot 0, priority 3 (`sub_00F814`, slots
  `$80:F9CF`, attribute `$36A0` at 80:F807); P1's and P2's slot and on-deck balls, slots
  32-33 and 34-35, priority 3 (`$80:9EAA`; the shot flies in the first); the crews'
  extras from 36 and 44 (`$80:E2DC`); the crews at 52-59 and 60-67, priority 2
  (`$80:E2D4`, attribute `$2A00`); fallers and garbage at 68-99, priority 0
  (`sub_00DD80`: `$0996` = `$0222`); the pointers at 100-110 and 112-122 (`$80:AC4C`);
  the wheel on BG1 (`sub_00CF56`). So a BG0 launcher needed no deviation in draw order:
  the fallers and garbage go behind it as in the original, and the shot's first frames,
  the bursts and the banners would be drawn into its tiles where they overlap it.
- **Palettes.** A launcher draws on at least seven palette rows (the balls on 1-4, the
  pointer and hatch on 5, the crews on 6 and at 0x9C); a 4bpp BG0 cell takes one row
  and the layer four (`BG_SUBPAL[0]`). 8bpp BG0 (`BG_CTRL` bit 3, BG0 only, as LoopyMSE
  has it; not tried on the console) would carry them, at 12 KB of tile VRAM a side and a
  reorder of each redrawn side into character order (about 2.3 ms) before its DMA
  (about 1.6 ms).
- **What the launchers cost now (console, `PROFT=2 SCENE=vs`, tenths of a ms a frame):**
  `Y 39 = S 8, G 8, A 5, L 10, R 3`, against pass 22's `Y 59 = S 32, G 7, A 7, L 8, R
  3`. The strip copies, which were most of it, are 0.8 ms now; the rest is drawing the
  pieces, which BG0 would not touch. BG0 would save about a millisecond a frame at best
  and nothing on the aiming frames.

So the launchers stay in the bitmap. What is left in them is the drawing: the crews
(1.0 ms), the wheel (0.8; stored faces would save about that, for some 100 KB of RAM
the release does not have) and the pointer (0.5) -- each under a millisecond on
average.

**The campaign stops here (user decision, 2026-11-08).** The first two items below are
deliberately left unexplored. They could be revisited in the future, starting from these
notes and the `PROFLOG=1` log, which measures exactly them.

What is left, priced:
- **Versus's round-end banners.** The "card" windows are mostly these, at 62% over.
  They are drawn piece by piece every frame (`D` about 7 ms). The launcher strips stand
  down under them (`Y` 6-10). The banners are up to 107 x 32, so as run sprites they
  would need two canvases each. This only helps the three seconds after a round is
  decided. *Tried in pass 57 and measured slower on the console; they stay drawn a
  piece at a time.*
- **A round's first frames.** A rebuild or a big patch (65-110 ms in either mode), once
  a round, under its card.
- **The versus baseline.** Pass 37's options still stand: the wheel as stored faces
  (about 2.5 ms, but RAM the release does not have), or a different launcher design. This
  is the only way to make versus play itself much smoother, and it wants planning as a
  project of its own, not another pass. *Planned and stopped on 2026-11-22: see "The
  versus launchers: planned, measured and stopped" above.*

### Pass 48: the ending under the profiler

The user's console test (2026-11-08) found the ending and credits slow:
- the fall of stage 0 over the scrolling bubble field;
- the chest scene, smooth until it starts and stops;
- the credit roll, slower the more text is up, and worse in the long form with the
  scenes behind it.

The ending was profiled as one `D` phase, with the blit inside the present, so the blit
counted as wait and was left out of `M` and `B`. Now it is profiled like this:
- **The slots:** `C` the clear (stage 0 and the credit pages), `D` the stage's drawing,
  `X` the credit text, `W` the blit, `P` the wait. In stage 1, pass 14's `Y` (sparkles
  into the OAM) and `Z` (the characters) stay, and the book moves from `W` to `O`.
- **The log:** every ending frame goes in, with `flags` 48 (16 and 32 together, which
  play never sets) and `balls` the stage (100 for the short form). `proflog.py` groups
  the windows by stage.

The long form is 8940 frames, 140 windows, inside the 146-window ring.

LoopyMSE, `SCENE=edlong`, first 35 windows:
- **Stage 0:** CPU 19.2 ms, of which the clear is 16.2: the scrolled backdrop restores
  the whole screen each frame (`LP_FbBackdropScroll`). 94% of its frames are over a field.
- **Stage 1:** 4.9 ms, 1.5% over.

The emulator charges fetches only, so the console log decides.

The console logs (2026-11-12, `loopy-endlong.sav`, `loopy-endmid.sav`), ms a frame:

| long form | CPU | where |
| --- | --- | --- |
| stage 0, the fall | 39.2 | `C` 27.6 (the scrolled restore), `D` 4.8, `W` 6.8 |
| stage 1, the chest | 10.1 | 34% of frames over; worst 195 (the build) |
| stage 2, a page | 4.9 | |
| stage 3, the machine | 62.2 | `D` 39.3, `X` 16.0, `W` 6.9 |
| stages 4 and 5, pages | 30.9 / 24.8 | `X` 22.5 / 18.7 |
| stage 6, the hill | 51.0 | `D` 25.6, `X` 18.4, `W` 6.8 |
| stages 7 and 8 | 7.7 / 5.4 | |

The mid form's tail (the roll, then the message) is 16.7 ms, 54% over. Three
things the user saw on that run belonged to the profile ROMs alone: the readout's
black strip (rows 0..31 of the backdrop) scrolling through stage 0 as a bar and
sitting on top of the message, and the arm of stage 3 drawn black, which was the
boot trace leaving BM0's colour buffer on (`lp_platform.h`, fixed).

### Pass 49: the credit roll on BG0

`X` was the roll: `EdDrawCredits` drew every visible letter into the bitmap every
frame, and every letter made its band of the frame dirty for the clear and the
blit. The SNES has the roll on BG3, a map the roll writes a row at a time and the
scroll register moves; now the port does the same with BG0. While the roll shows,
BG0 goes over the bitmap (SCREENPRIO bit 1, `LP_VideoBg0Over`) and under it again
after; nothing else in the stages that run the roll uses BG0.

- **The cells:** the font's colours 1..3 of a record's palette row are bank 1's
  entries 4..15, so each (letter, row) pair the records use is one 4bpp cell with
  its colours moved there -- 64 of them in both releases, built in stage 1's star
  scratch once the roll starts and uploaded to the star window.
- **The map:** a record's letters go into its row when it is placed, and the row
  two below the screen is emptied at every eight-pixel step, since it is the row
  that scrolled off the top a moment ago.
- **The check:** `SCENE=edshort` and `SCENE=vsend` held at frames 1600, 3800 and
  5800-5900, old against new: identical to the pixel, text and empty rows alike.
  The long form's roll over the pages and both scenes, and the hand-over to
  RESULTS, read the same in a burst.

### Pass 50: stages 3 and 6 drawn inside their window

Both scenes show one 160x64 band (`PB_ED3_WIN_*`, the SNES's HDMA window). They drew
over the whole frame and then blacked everything outside the band with `EdS3Clip`,
which touched the whole surface every frame: so every frame restored all of it and
sent all of it, `D` 39.3 and 25.6 ms with `W` at its full 6.8. Now the backdrop is
black outside the band from the build, and the drawing is clipped to the band as it
goes: `LP_FbClipRect` narrows `FbClip`, the bounds every sprite blit is cut to; the
frame's map cells (the wheel, the hill's scrolling ground) go through the sprite
blitter instead of `BakeCellTo`; `EdS3Behind`'s own writes stop at the band.

Checked with `SCENE=edlong FROM=n`, a hold at the ending's nth frame added for this:
frames 3364, 3700 and 4100 (stage 3) and 5949, 6300 and 6850 (stage 6), identical to
the pixel against pass 49.

### Pass 51: stage 0's bubble field on BG1

The field was baked into a 256-row backdrop and restored scrolled, the whole screen
every frame: `C` 27.6 of the stage's 39.2 ms. The SNES has it on BG3, scrolled by the
register; now BG1 carries it under the bitmap, which holds only the grass and the
pair, and the clear restores just what they touched.

The field's six 2bpp rows sit at CGRAM 0x30 + 4 x row, so rows 0..3 fill bank 3 and
rows 4 and 5 the bottom of bank 4. Each (char, row) pair the map uses becomes a 4bpp
cell with its colours moved to (row & 3) x 4 + p in its row's bank, on palslot 0 or
1: 116 cells in both releases, built in `star_img_b` and uploaded to char window 2,
which stage 1 takes for its stars afterwards. The fade steps the same CGRAM entries
as before. Colour 0, which the bake used to fill in, is now the Loopy's backdrop,
kept equal to entry 0x30 through the fade and put back when the stage ends.

Checked at frames 50, 200, 420 and 590 of the fall and 605 and 640 of the chest
scene: the 256x224 picture identical to the pixel. The one difference is outside it:
LoopyMSE's 280x240 raster shows the backdrop around the picture, which during the
fall is now the field's navy rather than black, as stage 1 already shows its
starfield's colour there.

The console after passes 49-51 (2026-11-13, `loopy-endlong2.sav`, `loopy-endmid2.sav`),
ms a frame and the share of frames over a field:

| | before | after |
| --- | --- | --- |
| stage 0, the fall | 39.2, 100% | 6.9, 2% |
| stage 3, the machine | 62.2, 96% | 16.2, 35% |
| stages 4 and 5, pages | 30.9 / 24.8, 100% | 2.0 / 1.2, 0-2% |
| stage 6, the hill | 51.0, 100% | 4.3, 1% |
| the mid form's tail | 16.7, 54% | 1.2, 0% |
| stage 1, the chest | 10.1, 34% | 9.7, 32% |

Two left at the edge of a field. Stage 1 is 2-8 ms until CONGRATULATIONS lands and
then 17 for its last ten windows (`D` 9, the book 3.2, the clear 2.3, the blit 2.4):
the user's "starts and stops". Stage 3's drawing is a steady 14.8.

### Pass 52: the letters and stage 3's sprites as mask sprites

- **The letters.** Pass 14 drew the letters the OBJ budget refuses from 16x32 blocks
  a row at a time, a solid row as longwords and a row with a hole a pixel at a
  time; the glyphs are outlines, so most rows had holes. Each letter is now a mask
  sprite in the run-sprite arena (`RS_ED`), composed from its records the first
  time it is wanted -- a load, an and, an or and a store per four pixels, holes and
  all. The blocks and their row tables go: 9 KB of RAM back.
- **Stage 3.** Its sprites, the arm's eleven cells and the wheel's map cells were
  all `LP_FbSpriteF`. Now one wholly inside the window is a mask sprite (`DrawQuadM`
  or `DrawCellM`, 235 us a 16x16 on the console against 381) and one across the
  window's edge stays with `LP_FbSpriteF`, which the window clips.
- **The check:** `SCENE=edlong` held at 1830, 1950, 2150 and 2400 (the wave and the
  settled word) and 3364, 3700 and 4100 (stage 3, its first frame among them):
  identical to the pixel against pass 51.

The console (2026-11-14, `loopy-endlong3.sav`): stage 1 9.7 -> 8.9 ms and 32 -> 4%
over, its CONGRATULATIONS windows 17 -> 14.8 ms. But stage 3 went the wrong way, 16.2
-> 21.8 ms and 35 -> 88% over, `D` 14.4 -> 20.0.

### Pass 53: stage 3's arm and small cells back on the blitter

The arm turns a step every frame through 62 arts of eleven 8x8 cells: with the four
alignments some 2700 pictures, against an arena index of 512. As mask sprites it
composed eleven new ones every frame and pushed the scene's others out, so the
scene paid for composing rather than drawing. The arm goes back to `LP_FbSpriteF`,
and so do the wheel's cells and the scene's other 8x8 records, for which the
console's cost table shows no gain to set against the lookup; only a 16x16 wholly
inside the window stays a mask sprite. The same three stage 3 frames are identical
to pass 51.

The console after pass 53 (2026-11-14, `loopy-endlong4.sav`), against the first log:

| stage | pass 48 | now |
| --- | --- | --- |
| 0, the fall | 39.2 ms, 100% over | 6.9, 2% |
| 1, the chest | 10.1, 34% | 8.9, 4% |
| 2, a page | 4.9 | 1.7, 1% |
| 3, the machine | 62.2, 96% | 15.6, 11% |
| 4 and 5, pages | 30.9 / 24.8, 100% | 1.9 / 1.2, 0-1% |
| 6, the hill | 51.0, 100% | 4.3, 1% |
| 7 and 8 | 7.7 / 5.4 | 1.3 / 5.2, 0-1% |

The mid form's tail stays at 1.2 ms (pass 49's log). The worst frames left are each
stage's build, one frame apiece. Stage 3 is the one stage still over a field now and
then; its drawing (`D` 13.8) is the arm, the wheel and the machine's sprites. The
user, 2026-11-14: "it's very good now".

### Pass 54: the RESULTS page on BG0

The user's next report: RESULTS, which every mode ends on, slows down the more text is
scrolling. `RsFrame` drew every visible cell of the page into the bitmap every frame,
the credits' problem again. The original has the page on BG3, a 32-row map whose
blocks are written as the scroll reaches them; now BG0 carries it over the
checkerboard, moved by the register.

- **The map:** every block's and number's `at` is a multiple of eight and every cell
  is on the grid, so page y `at` is map row (at / 8) & 31 at a scroll of
  $0366 - 223. At each multiple of eight the row that comes into view eight lines
  later is emptied before that scroll's blocks go in (`RsMapTo`).
- **The cells:** the menu glyphs are 4bpp cells with colours 1..3 already, so the
  whole table goes up from ROM into char window 2 in two presents (408 in the US
  image, more in the Japanese, whose page uses 229 of them). Palslot 0 is the text's
  bank; a pair marked as a new record is drawn in the text's row 2, which bank 5
  cannot give to a cell's colours 1..3, so those cells use palslot 1 and bank 7,
  which holds a copy of that row through its blink.
- **The check:** `SCENE=results` held at -200, -60, 60, 120, 250, 400 and 544, the
  red versus line among them: identical to the pixel. The hand-over after it (the
  intro, the title, the demo) is clean.

### Pass 55: the title's starfield on BG1, moving again (branch `full-title`, merged 2026-11-14)

docs/assets.md item 5 stood the title's starfield still in September: the scroll
and the twinkle were each a whole-surface restore and blit, 17 ms of copy a frame on
the console. The SNES has the field on BG2, a 32x32 map scrolled a pixel a frame both
ways and swapped between two ROM pages every sixteen frames; now BG1 does both
(`TitleStarsBg`): the scroll register moves it, and a page swap rewrites the map's
cells that differ, sent up in the next blank. Its eleven cells go up from ROM; they
have no colour-0 pixel, so the field covers the screen and the backdrop never shows.
The logo, the shadows and the text are composed once into a see-through backdrop
above it, as `TITLESTILL` did over its still field, so a title frame draws the two
characters and the blinking line and nothing else. `TITLESTILL` ships 0 on the
branch; the 64 KB of baked star pages are no longer needed.

Checked with `SCENE=title FROM=n` (a hold added for this, with `SCENE=intro`):
frames 1, 20, 40, 100, 180 and 333, both pages among them, identical to the pixel
against the old software path (`TITLESTILL=0` before this pass). A boot burst runs
the intro, the cards, the moving title and the demos, which start on an empty BG1.

### Pass 56: the Taito mark's zoom, drawn where the mark is (branch `full-title`, merged 2026-11-14)

docs/assets.md item 6 showed the Taito mark at its final size for the frames its
zoom took: the zoom (mode 7 on the SNES, its scale from 0 to 1:1 four a frame) was
every pixel of the screen looked up through the matrix and the whole screen sent, on
each of its 64 frames -- several fields apiece on the console, so the clock-paced
intro would have shown a handful of them. Now:

- the picture is decoded once, at the intro's build, into `star_img_b` (nothing uses
  it until the title), with each source row's mark span beside it;
- the mark only shrinks toward 1:1, so a frame writes, row by row, only the span the
  mark covers now or covered last frame, and sends only that -- the plain background
  around it is never touched again;
- magnified pixels are written as runs (a source pixel covers the run of x that
  samples it), and a row with the source row of the one above copies it.

`LOGOSTILL` ships 0 on the branch. Checked with `SCENE=intro FROM=n` at 42, 50, 60, 75,
90, 104 and 120, from the first magnified frames to the mark at 1:1 with its text:
identical to the pixel against the old full-screen zoom.

## Baseline before any of this, 2026-09-02 (LoopyMSE, round 1 / a versus round)

| phase | 1P | VS |
| --- | --- | --- |
| logic | 0.0 | 0.2 |
| clear | 13.7 | 13.7 |
| field | 21.2 | 64.3 |
| sprites | 22.1 | 29.2 |
| present | 12.1 | 10.7 |
| **frame, less the overlay** | **69.1 ms (14.5 fps)** | **118.1 ms (8.5 fps)** |

Read off `prof2_3.png` / `profvs_2.png`. Numbers are the emulator's, so
treat them as proportions rather than hardware milliseconds; the ratio
against wall-clock does match what a real round costs to sit through.

## What that says

**The game logic is free.** Everything — physics, the flood fill, the
trajectory walk, the computer player — totals 0.2 ms. There is nothing to
win in `src/`.

**The cost is all pixel pushing, and it is diffuse.** Clear, field and
sprites are the same activity at three call sites, and together they are
80% of the frame. No single phase is the hot spot.

**But they share one root cause.** The compositing primitives
(`LP_FbSpriteF`, `LP_FbCells16`, `LP_FbBubble`, `BakeCellTo`) all have
the same inner loop, and it works one pixel at a time, recomputing per
pixel what is invariant per row or per cell: the flip select, the quad
index, the `cy * 4 + (cx >> 1)` source offset, the nibble select and two
bounds compares. `sh-elf-objdump -d obj/platform/lp_video.o` puts that at
**~25 instructions a pixel**. `LP_FbClear`'s `memcpy` moves a byte in
about one — and the measured 13.7 ms against 57344 bytes lines up with
that, which is what makes the ~20x gap between the two believable rather
than an emulator artefact.

So the shape of the win is: make the blitters look more like the memcpy.

## Pass 1: hoist the invariants (2026-09-02)

`FbClip()` in lp_video.c, and the same three lines at the top of
`BakeCellTo` and `DrawCanvasBall`: work out the visible source range
once, then walk it with no test in the loop. The cell blitters also
unpack a source row to a byte a pixel in one go (`FbUnpack8`) instead of
recomputing a quad index, a source offset and a nibble select per pixel,
and resolve h-flip by reversing that row rather than per pixel.
`LP_FbCells16` turned out to be `LP_FbSpriteF` with both flips clear and
now just calls it.

| phase | 1P before | 1P after | VS before | VS after |
| --- | --- | --- | --- | --- |
| clear | 13.7 | 13.7 | 13.7 | 13.8 |
| field | 21.2 | 17.5 | 64.3 | 56.0 |
| sprites | 22.1 | 15.6 | 29.2 | 20.8 |
| present | 12.1 | 12.0 | 10.7 | 1.5 |
| **frame** | **69.1 ms** | **58.8 ms** | **118.1 ms** | **92.2 ms** |
| | **14.5 fps** | **17.0 fps** | **8.5 fps** | **10.8 fps** |

**+17% in 1P, +28% in versus, and pixel-identical** — `BLITTEST=1`
renders a fixed script through both the new primitives and in-place
copies of the old ones and checksums the framebuffer; the two agree.
The script covers both sizes, all four flip combinations, all four
clipping edges, both x parities and the bake path with and without a
fill. Any future change to these loops should keep that number.

`P` is the noisiest column by far -- 12.0, 11.6, 11.7, 7.3, 1.5 across
runs of the same build. It is a busy-wait on the blit DMA's TE bit, so
it reports how the frame happened to line up rather than a cost. Do not
read a change into it.

## Pass 2: wider memory operations -- measured, rejected

Two forms were tried and neither paid, so neither shipped:

* **Pairing opaque destination writes.** In `DrawCanvasBall`, an
  adjacent pair of non-transparent pixels can go out as one aligned
  16-bit store (the toolchain is `-m1` with no `-ml`, so big-endian, and
  the first pixel is the high half). Measured 17.5 -> 18.0 ms: the test
  for "both opaque" costs what the second store saved. A ball is 12
  pixels wide, so the runs are too short to amortise anything.
* **Buying the source in words.** The ball art is in ROM and the loop
  reads it a byte a pixel, where the cell blitters read four bytes per
  eight pixels -- so pulling each row into RAM with `memcpy` first
  should cut ROM traffic fourfold. Measured 13.8 -> 18.0 ms for the ball
  loop. Whatever the emulator charges for a ROM byte, it is not enough
  to pay for the copy.

Subdividing `D` to aim the second attempt put the ball loop at 13.8 ms,
the base wheel at 3.8 and the ceiling at 0.2 -- so the balls really are
the item, they are simply already near the floor for a per-pixel
transparent blit at ~15,000 pixels a frame.

## Pass 3: the frame is quantised, and the clear was doing it the slow way

Two findings, one of which invalidates a plan.

**`LP_VideoPresent` ends in `bios_vsync()`, so `P` is not a cost.**
Splitting the two (a temporary hook either side of `BlitToPage`) put the
**blit at 0.0 ms and the wait at 12.0**. The DMA is free; the TE spin
never spins. So "stop busy-waiting on the present" was aimed at
something that does not exist -- and worse, the wait means **frame time
is rounded up to a multiple of 16.67 ms**. Shaving CPU work changes
nothing until it crosses a boundary. Every "frame" figure below is
therefore CPU work, with the quantised frame it lands on beside it.

**`LP_FbClear`'s `memcpy` was leaving half the copy on the table.** Both
buffers are now `aligned(4)` and the whole-screen restore is an unrolled
longword loop instead of the libc call: **13.7 -> 6.7 ms**, no change in
behaviour, no risk. (The scrolled path, which only the title uses, still
calls `memcpy`.)

| CPU work | 1P | VS |
| --- | --- | --- |
| baseline | 57.0 ms | 107.4 ms |
| after pass 1 | 46.7 ms | 90.7 ms |
| after the clear | **40.0 ms** | **84.7 ms** |

(Those 1P figures include the hurry-up banner an idle capture sits in;
see "Where it actually stands" below for the playing case.)

The dirty-rectangle version of this pass was not done. Once the clear is
6.7 ms it is 13% of the frame, halving it again saves ~3 ms, and it
would mean every writer into the framebuffer having to declare what it
touched -- a stale-pixel bug waiting to happen, for less than the VS
threshold above. Worth revisiting only if a cheaper 1.4 ms cannot be
found elsewhere.

A caution for whoever profiles next: a sub-phase reading is only as good
as the moment it was taken. An attempt to split `S` put 7.1 ms on the
aim tracer, which is 16 8x8 cells and cannot cost that -- the capture
was 18 s into a round, so the hurry-up banner was up and being drawn in
that window. Take sub-phase readings on a quiet frame.

## Pass 4: the five painters pass 1 missed

Subdividing versus `D` on a quiet frame -- four readings, all within a
tenth of each other -- put **41.6 ms on the two fields and 15 ms on the
attack gauge, the win gems and the TOTAL panel**. Fifteen milliseconds
for three small panels was the tell: `GaugeCell` and `TotalCell` are
lp_main.c's own cell painters for the 8bpp and 4bpp char formats, they
never went through pass 1, and they were still asking the flip, the
source offset, the nibble and the bounds per pixel. `CeilCell`,
`DrawRingBall` and `FrameCell` were in the same state -- `FrameCell`
worst of all, since it re-decided *which char format it was reading* on
every pixel.

All five now clip once and walk a row, and all five are in `BLITTEST=1`.
`FrameCell` only runs at scene build, so it does not show in the frame
budget -- it should make the transitions the port visibly stalls on
shorter.

The versus panels went **14.9 -> 11.0 ms**, taking versus's CPU work
from 84.7 to 79.8 and its measured rate from 10 to 12 fps. 1P does not
draw them, so it is unchanged by this pass.

**The self-test earned its keep here.** The first run came back `DIFF`,
and the cause was the *reference*: `TotalCell` never clipped -- it only
ever draws a panel at fixed coordinates -- so at the script's off-screen
positions the old version ran off the end of the framebuffer. The
rewrite clips, which is why they disagreed. The script now keeps that
one on screen, where the two can be compared, and the shipped function
is the safer of the two. This project has already lost a day to an
unclipped blit landing in the next static along (the phantom silver
balls); that class of bug is now one fewer.

## Pass 5: stop redrawing the frame that has not changed (2026-09-03)

Passes 1 and 4 made the pixel loops cheaper. This one stops running
most of them.

The wheel, the ceiling, the resting bubbles, the HUD and versus's three
panels are functions of state that changes when a ball lands, a colour
pops or a round is won -- not when a frame ticks. Between two shots the
port was composing the same ninety bubbles, sixty-odd times a second,
to arrive at the image it already had.

So `DrawGame()` composites them into an image of their own and points
`LP_FbBackdrop()` at *that*: the clear a frame was already paying for
now restores the whole static half of the screen. The flying ball, the
crew, the pointer, the tracer, the cards and the versus banners still
draw over the top every frame.

**Nothing invalidates the cache by hand.** `scene_key_t` holds a copy of
every input the static draw reads -- the two grids, the versus attack
counters and session totals, and the base image the cache was composed
over -- and a rebuild happens when a `memcmp` of that copy stops
matching. Manual invalidation would mean one forgotten call = a stale
field; a key cannot be forgotten, only incomplete, and incomplete is
what the self-test below looks for. The base image being *in* the key is
what makes a scene build, a screen change or the profile overlay's own
bake invalidate the cache for free: they all point the backdrop
somewhere else, and that is the invalidation.

**Three things came back out of the cache**, because they change on
frames when nothing else does and would have made the rebuild the
common case rather than the rare one:

* the **base wheel**, which the crank steps on every frame an aim
  direction is held -- most frames of a round;
* the **score**, which changes on every pop;
* the **versus win gems**, whose animation phase steps every fifth
  frame.

All three sit clear of the bubbles, so drawing them per frame over the
cached image costs a few cells and changes no pixel. The wheel is the
one that inverts an order: the original paints the resting bubbles
*after* it. That is provably invisible here -- the wheel's top edge is
y 184 and the deadline row's art ends at y 180, so no bubble a live
round can hold reaches it -- and `DrawGearOver()` repaints rows 12 and
below anyway, for the positions that are already lost.

| CPU work | 1P (playing) | versus |
| --- | --- | --- |
| after pass 4 | 34.5 ms | 79.8 ms |
| after pass 5 | **23.4-24.9 ms** | **40.3 ms** |
| measured rate | 22-23 -> **29-30 fps** | 12 -> **19 fps** |

1P now divides as: sprites 8.1-8.9, clear 7.8, wheel + HUD + the
occasional rebuild 5.7-6.1, logic 0.1. The versus field-and-panel
column went **52.6 -> 11.4 ms**. (The versus reading is an idle one --
the human is not playing, so 12.3 ms of it is the hurry-up banner a
real round mostly does not show. Read the `D` column, which is
comparable, rather than the total. The computer opponent does play, but
its first shot lands around game frame 400 -- at 12-19 fps that is a
hundred seconds of capture before anything visible happens, which is
long enough to mistake for a wedged AI.)

It costs one more 57 KB image in work RAM: 54% -> 65%.

**`CACHETEST=1` is how this is shown to be invisible.** It composes
every playing frame twice -- once as the game would, then again with
the cache forcibly dropped -- and checksums both framebuffers. A green
bar across the top means every frame so far has agreed; a red bar under
it means one did not, which is the signature of a static draw reading
something the key does not carry. Thirty-six seconds of autopilot in 1P
and a minute and a half of versus stayed green.

**And the whole screen was compared against the previous build.** The
versus field is **0 pixels different** across the entire 280x240 raster;
the closest 1P pair differs in 120 pixels, all of them the aim tracer's
own 4x4 dots, which blink by frame parity. Same discipline as
`BLITTEST=1`, one level up: that proves a primitive unchanged, this
proves a frame unchanged.

## Pass 6: restore only what was drawn over (2026-09-03)

Pass 5 left the clear as the second-largest item in the frame -- 7.8 ms
of 24, restoring 57344 bytes to undo an overdraw of about six thousand.

So the primitives now declare the rectangle they wrote, and
`LP_FbClear()` restores that instead of the screen. `LP_FbTouch()` /
`LP_FbTouchAt()` in lp_video.c take the declaration; `BakeCellTo()` is
the choke point for most of the port's cell blits and reports for
itself, which is why the change is small at the call sites. Changing the
backdrop owes the whole surface again, so `LP_FbBackdrop()` sets that
flag -- and the playfield cache, which has just composed its image *into*
the framebuffer, publishes it with `LP_FbBackdropAdopt()` instead and
owes nothing.

**Three structures were built and measured, and the obvious two both
lost.** The cost that matters on this machine is not the restore, it is
the bookkeeping, at ~2 cycles a byte of RAM:

| | restore (`C`) | bookkeeping (in `D` + `S`) | total |
| --- | --- | --- | --- |
| whole screen (pass 5) | 7.8 | 0.0 | **7.8** |
| a span per row | 3.3 | 2.1 | **5.4** |
| a list of rectangles | 6.6 | 0.1 | **6.7** |
| a span per 8-row band | 3.4 | 0.5 | **3.9** |

A span per row restores the least, but merging one 16x16 sprite into it
is sixteen read-modify-writes. A rectangle list is free to maintain and
restores every overlap again -- with the aim tracer's 32 dots, the crew
and the wheel all in the list, that came to nearly the price of the
whole screen. Eight rows to a band makes a sprite two or three merges
and still collapses the overlaps.

**1P CPU work 23.4-24.9 -> 20.3-21.9 ms.** The frame time does not move:
it sits at 33.3-34.0 ms in both, which is two display fields, and that
is the finding to carry forward -- **the port is now sitting on the
2-vblank boundary, and the next 4 ms of CPU is the one that would be
worth 60 fps.** (Pass 3's "quantised to 16.67 ms" model was written off
as over-claimed on readings of 43, 44, 49 and 83 ms; at 20-25 ms of work
the quantisation is plainly there, six readings of two builds all
landing within 0.7 ms of 33.4.)

**`DIRTYTEST=1` checks the invariant the whole thing rests on**: when
`LP_FbClear()` returns, the surface equals the backdrop. It compares all
57344 bytes after every clear, on every screen, and turns the top of the
display red for the rest of the run if they ever differ -- so a writer
that forgets to declare itself is found wherever it lives, not only
where a screenshot happens to look. **It was checked against a deliberate
fault first**: a single undeclared byte written once a frame turns the
bar red immediately. Title, menu, 1P, the password grid, versus and the
versus ending all run clean, `CACHETEST=1` still agrees, and
`./pbhost` still passes.

## Pass 7: sixteen instructions a pixel, and the frame crosses (2026-09-03)

Pass 6 left the port on the 2-vblank boundary with `S` -- the software
sprites -- looking like the thing to move onto OBJ hardware. Subdividing
it first said otherwise, and pass 4's lesson applied again: **when a
phase costs more than the work in it can explain, look at the work.**

The rotating pointer is **eleven 8x8 cells** and it cost **3.3 ms**. That
is 75 cycles a pixel, for a blit. Disassembling `BakeCellTo` explained
it: the inner loop unpacks a source row into a scratch buffer, reverses
that buffer for an h-flip, and then reads it back a pixel at a time --
eleven instructions of unpacking plus a load, a test, an add and a store
per pixel, sixteen in all, on a machine charging about four cycles an
instruction.

None of it is necessary in the common case. The nibbles are already in
the order they are wanted, and an h-flip is a backwards walk of the
destination:

```c
for (k = 0; k < 4; ++k) {
        unsigned b = cd[k], c = b >> 4;

        if (c) *row = pal + c;
        row += step;                 /* step is -1 for an h-flip */
        c = b & 0x0F;
        if (c) *row = pal + c;
        row += step;
}
```

`BakeCellTo` and `LP_FbSpriteF` both take that path whenever nothing is
clipped horizontally and there is no fill colour, which is nearly always;
the general loop stays for the rest. Sixteen instructions a pixel becomes
about seven.

| | before | after |
| --- | --- | --- |
| the pointer (11 cells) | 3.3 ms | ~2.0 |
| the crew | 3.9 | 2.8 |
| wheel + HUD + rebuilds (`D`) | 6.2 | 5.0 |
| the two ball sprites | 1.9 | 1.4 |
| the aim tracer | 2.0 | 1.5 |
| **1P CPU work** | **20.5 ms** | **16.2** |
| **measured** | **29-30 fps** | **54-58 fps** |

**That is the boundary crossed.** Frame time 33.4 -> 17.2-18.2 ms. Pass 6
predicted the next four milliseconds would be worth 60 fps and they were;
what it did not predict was where they were hiding.

**`BLITTEST=1` says `C81F1149 C81F1149 OK`** -- the rewritten primitives
render the fixed script (both sizes, all four flips, all four clipping
edges, both x parities, bake with and without fill) byte-for-byte the
same as the pre-pass-1 originals it carries copies of. `DIRTYTEST=1` runs
clean in 1P and versus.

One caveat the readings show plainly: `X`, the round card and hurry-up
block, is **9-20 ms** when it is up, because a card is a hundred-odd
cells composited every frame for 120 frames. In steady play it is zero.
That block is a function of a handful of scalars and belongs in the
playfield cache, which is the next thing to do.

## Pass 8: the round card belongs in the cache too (2026-09-03)

Pass 7 left one place where the frame rate still collapsed: `X`, the
round card and hurry-up block, at **9-20 ms** whenever a card was up. A
card is a hundred-odd cells composited every frame for 120 frames, and
it says the same thing on every one of them -- the same argument that
put the field in the cache in pass 5.

So the main loop now *decides* rather than draws: it fills a
`card_state_t` (which panel, and the one number it shows) and
`DrawSceneCard()`, inside the cached half, composites it. The decision
stays in the loop because the loop owns the side effects -- the hurry-up
beep fires on one frame in thirty, and that is not a drawing decision.

**The hurry-up banner deliberately did not go in.** Its pieces run to
y 196 and the base wheel starts at 184, so they overlap -- and the
original draws the banner in OAM (`$0902`/`$0904` are its attributes)
over a wheel that is BG1 map cells, so the banner is on top. Cached, it
would composite before the wheel and end up underneath. It stays a
per-frame draw of twenty 8x8 cells, and its step is masked out of the
cache key so that stepping every thirtieth frame does not force a
rebuild of something the cache does not hold.

That is worth spelling out because **neither self-test would have caught
it**: `CACHETEST=1` compares the cached frame against a rebuilt one, and
both would have had the banner in the wrong place.

| with a round card up | before | after |
| --- | --- | --- |
| `X` | 9-20 ms | **0** |
| frame | 33-50 ms | **17.7** |
| measured | 19-33 fps | **56** |

Steady play is 16.9-17.8 ms, **56-59 fps**. What is left of the old
collapse is the idle case, where the hurry-up banner is up more or less
continuously and costs ~3 ms in `D`: 33.4 ms, 29 fps. A round nobody is
playing is the one case that does not much matter, and the banner
already went from ~11 ms to ~3 through pass 7's blitter.

**Versus, measured after all four passes: 31 ms of CPU work, 34.0 ms a
frame, 29 fps** -- from 79.8 ms and 12 fps before pass 5. (Then 25.5 ms,
once the aim tracer came out of versus: it is 1P only in the ROM and the
port had been drawing two of them. That was a fidelity fix which
happened to be worth 5.5 ms -- 3.0 for the tracers and 2.5 off the
clear, whose dirty area they had been widening. The frame time does not
move; 25.5 is still two display fields.) It divides as
two fields' sprites 11.8, two wheels and HUDs and the gems and rebuilds
9.5, the clear 6.4, two tracers 3.0. (Read the split with care: `PROF_ADD(PF_X2)`
sits inside `DrawSideSprites()`, which versus calls twice, so the `Y`
column collects player 1's tracer, player 1's sprites AND player 2's
tracer, and `S` collects only player 2's sprites.) It is two of
everything 1P does, so 60 fps there would need the work halved again,
which is where real BG and OBJ layers would finally have to come in.

## Pass 9: versus, and the strip that is copied instead of drawn (2026-09-03)

Versus was the open item: 25.5 ms of CPU work against 1P's 16.2, 29 fps
against 56-59, because it is two of everything. Subdividing it first
(the spare profiler slots now split four ways instead of two, and line 1
carries `FPS`) put the 25.4 ms this way:

| | ms |
| --- | --- |
| `LP_FbClear` | 4.0 |
| playfield cache rebuild, amortised | 0.9 |
| **two base wheels** | **5.4** |
| the bubbles those wheels drew over | 0.3 |
| two HUDs | 2.4 |
| win gems, banners | 0.0 |
| **two rotating pointers** | **4.2** |
| **two crews and hatches** | **5.3** |
| two pairs of ball sprites | 2.7 |
| logic | 0.2 |

So the launcher furniture -- wheel, pointer, crew, hatch -- is 15 of the
25, and none of it moves on most frames. **The crank only steps while an
aim is held, the pointer only moves with the aim, and both crew script
channels sit on steps that last 8 to 120 frames.** A key over exactly
those inputs, counted live in the new `H` column, comes out unchanged on
**61-95% of side-frames, ~78% typical**.

The fix follows from pass 3's other measurement: a transparent 4bpp blit
costs about twenty-five times what `memcpy` costs a byte. So compose the
furniture once, keep the rectangle, and copy it back on a frame that
changes none of its inputs.

**The rectangle is reported, not derived.** `LP_FbTrackBegin` /
`LP_FbTrackEnd` accumulate the same `LP_FbTouch()` calls the primitives
already make, so a strip is exactly what was drawn. A bound worked out
on paper is one crew pose or one wheel angle away from clipping a pixel,
and nothing on screen would say so.

Three things had to move to make one rectangle hold it all:

* **The wheel comes down into the sprite pass in versus** so it sits
  next to the pointer and the crew. 1P keeps it where it was: its
  hurry-up banner reaches y 196 over a wheel that starts at 184 and has
  to stay on top. Versus has no hurry banner, and its round-end banners
  never come below y 112, so the order there is free.
* **The bubble repaint is restricted to the wheel's own columns.**
  `DrawGearOver` used to repaint every bubble in the last four rows
  across the whole field; only the ones the wheel could have drawn over
  need it, and unrestricted it reached the field wall and made the strip
  half as wide again. Worth 0.2 ms in itself and rather more in copy.
* **The two still balls join it** -- the one on deck and the one in the
  slot. Only the shot in flight is somewhere new every frame.

The HUD row is the same trick on a stiller subject: two scores that move
when a colour pops, and the win gems, whose phase steps every fifth
frame. One strip across the row covers both sides.

**Versus: 25.4 ms -> 15.0-15.7 ms of CPU, 29 -> 41-42 fps.** The launcher
went 15.2 -> ~7 and the HUD 2.4 -> ~1. 1P is unchanged at 15.8 ms and 59
fps (it gains only the narrower repaint), and pixel-identical: an
autopilot A/B against the pre-change build found an aligned frame pair
differing by **0** bytes, the others by 87-94, all of them the aim
tracer's parity dither.

Two details that cost time:

* **The copy has to be longwords.** The first version used `memcpy` on
  rows starting at whatever x the tracker reported; widening the
  rectangle to a multiple of four at both edges, so both pointers stay
  aligned, took another 2 ms out. Pass 3 learned the same thing about
  the clear.
* **The self-test was vacuous at first.** `STRIPTEST=1` composes the
  frame twice, once as the game would and once with the strips forced to
  miss, and compares -- but the first version also dropped the playfield
  cache, which bumps the generation counter that is *in the strip's own
  key*, so the strip missed on every frame and nothing could ever
  differ. It was proved by breaking it: a deliberately frozen key showed
  green. With the playfield cache left alone the same fault reddens the
  bar within seconds, and the real build then stayed green across 80
  seconds of versus. `DIRTYTEST=1` passes too, so the copies declare
  what they touch.

**What is left is the miss.** A frame where both sides' launchers change
still costs ~24 ms, and one where a single side changes lands within a
fraction of the 16.67 ms display field -- which is why the *mean* frame
time (23.6 ms) is so much worse than the mean CPU work (15.3). Locking
versus to 60 fps means making the miss cheaper, i.e. the blitter itself,
not caching more.

## Pass 10: the row setup, and what the mean was hiding (2026-09-03)

Pass 7 got the *pixel* loop down to about seven instructions. It left
the ROW alone, and `sh-elf-objdump` on `LP_FbSpriteF` showed why that
mattered: about twenty-eight instructions per eight-pixel row of setup
-- a multiply for the destination row, the quad index, the source
offset, the flip selects, and several stack reloads where GCC had
spilled -- which for an 8x8 cell is as much work again as the pixels.

Down a run of rows inside one quad row none of it changes: the source
advances four bytes a row (backwards for a v-flip) and the destination
one stride. Both fast paths (`LP_FbSpriteF` and `BakeCellTo`) now carry
those as pointers and bump them, and skip a source byte of zero whole --
two transparent pixels for one test, and a quarter to a half of the
launcher art measured over the wheel, pointer and crew sheets.

`BLITTEST=1` says `C81F1149 C81F1149 OK` -- the same checksum pass 7
recorded, against in-place copies of the versions these replaced.

**1P 15.8 -> 14.1 ms of CPU.** About 11%, against the ~30% the
instruction count suggested: whatever this machine charges for, it is
not instructions alone. Versus gains less again, because most of its
blitting is now cached away rather than done.

### What the mean was hiding

The profiler gained two columns for this pass, and they changed the
picture more than the pass did. `M` is the worst frame of the window in
CPU work and `B` the percentage of frames that went over one display
field. For versus:

| | mean CPU | M | B |
| --- | --- | --- | --- |
| after pass 9 and 10 | 14.6-15.0 ms | **90 ms** | **48-51%** |

So the mean is comfortably inside a 16.67 ms field while **half the
frames are not**, which is exactly why 14.6 ms of average work comes out
at 42 fps rather than 60. Two populations sit behind that:

* **The launcher miss.** A frame that changes a side's crank, aim or
  crew pose pays the full ~6.8 ms for that side, and one-miss frames
  land within a fraction of the field boundary. At H = 80% per side
  that is a third of all frames before anything else.
* **The playfield rebuild.** A ball landing or a colour popping
  recomposes both fields, and that is the 90 ms frame. It is rare --
  about once in fifty-five frames, ~0.9 ms of the mean -- but it is
  where the worst case lives.

**A mean is the wrong statistic for a quantised frame.** Optimise `B`.

## Pass 11: the OBJ layer does not fit, and what to do instead (2026-09-03)

The plan had said for four passes that the miss path ends at the VDP's
own sprite layer. It does not, and the arithmetic is not close.

**The budget.** LoopyCirclePop measured it with a probe ROM on a Floopy
Drive -- rows of 4, 6, 8, 10, 12, 14 and 16 contiguous 16x16 sprites,
photographed, reading off where a row starts truncating: **128 sprite
pixels per scanline, shared by both OBJ groups and awarded in OAM id
order.** (LoopyDOOM's independent figure, inferred from an artefact
rather than probed, is ~4 cells a line -- four times smaller. Take 128
as the optimistic bound.) The budget is evaluated by **Y coverage before
X culling**, so two sprites on opposite sides of the screen both spend
it on the lines they cross. LoopyMSE's `draw_obj` carries a
`//TODO: limit the maximum number of sprites per scanline`, so none of
this is visible in the emulator.

**The demand.** Counted off the port's own tables -- `pb_arrow_pos` over
all 128 aim indices, `pb_gr_pos`, and `pb_crew_rec`'s four pieces a
frame -- the launcher's worst scanline needs:

| | cells/line, one side |
| --- | --- |
| rotating pointer | 7 |
| base wheel | 6 |
| crew, two channels | 8 |
| **worst line, combined** | **17** |

That is 136 pixels for ONE side and **272 for two** -- against 128. Even
a single element for both sides (the pointer, 112 px) sits at the edge,
and nothing may share the line with it.

The number 272 is not a coincidence: the SNES sprite budget is 34 8x8
tiles a line, which is 272 pixels, and the original puts its whole
launcher in OAM. **The original is built to a sprite budget the Loopy
has less than half of.** That is the reason this port composites in
software at all, and it is not a decision that can be revisited.

### So: another cache level instead

What the OBJ layer was wanted for was the frames the launcher strip
misses, and the wheel is 5.4 ms of that. It has a much stiller input
than the rest: the crank only steps while an aim is held, where the crew
steps every eighth to tenth frame on its own timer. So the wheel and the
bubbles it draws over get **a strip of their own, nested inside the
launcher's, keyed on the crank alone**. `LP_FbTrackBegin` /
`LP_FbTrackEnd` now nest two deep and merge the inner rectangle into the
outer, so the enclosing cache still covers a run that was restored
rather than drawn.

**Versus 42-43 -> 43-50 fps, and `B` (the share of frames over one
display field) 48-51% -> 15-32%.** Unlike an OBJ migration this is
verifiable where it runs: BG and bitmap compositing have no per-scanline
limit, so LoopyMSE is a valid check, and `STRIPTEST=1` stayed green.
(It could not have done otherwise — see the 2026-09-03 correction
below, which is where that green turned out to be worth nothing.)

1P is untouched -- 58 fps, `B` 1%, `M` 52 ms.

**What is left is `M`.** Versus still shows a 92 ms worst frame: the
playfield cache rebuild, which redraws every resting bubble in both
fields when one ball lands. About one frame in a hundred, so barely a
milli­second of the mean -- but it is a five-field hitch every couple of
seconds, and because `scene_gen` is in every strip key it makes both
launcher strips miss on the same frame. A ball is 144 pixels at ~2.7 us
a pixel, so 200 of them is the whole 92 ms.

## Pass 12: patch the cached field, do not rebuild it (2026-09-03)

`M` said versus still had a 92 ms frame in it. That is the playfield
cache recomposing -- every resting bubble in both fields, ~200 canvas
balls at 144 pixels each -- because ONE of them landed. It is five
display fields, so it reads as a hitch rather than as a frame rate.

`ScenePatch()` repaints the rectangles that changed instead:

* the art of every grid cell whose code differs, per side;
* the attack gauge when `commit` moves, and the TOTAL panel when the
  round tally does -- both of them because they **shrink**, so they have
  to be restored before they are drawn again rather than overdrawn.

Each rectangle is restored from the plain scene and then `DrawSceneStatic()`
runs over it with a clip window set. **Clipping is what makes this
exact.** A ball is 12x14 on a 12 px pitch, so it overlaps the two below
it by two rows and a rebuild paints them in (r, c) order; repainting one
unclipped would put it over a neighbour a rebuild has on top. Clipped,
every ball reaching into the rectangle is repainted in the rebuild's own
order and nothing outside it moves. The gauge, the TOTAL panel and the
card are a few cells each and are simply drawn again -- over an image
that is already the rebuild's, that is idempotent, so they need no clip
of their own.

The compress, the stagger phase and a card change still rebuild: they
move every row, and the rebuild is the simpler code.

**Measured over a 256-frame window of versus: 3 patches, 1 rebuild --
and the one rebuild is the profiler's own** (`ProfBake` writes the
readout into the backdrop once a window and has to drop the cache to
make it appear). Before the pass the same window gave 2 rebuilds, one of
them gameplay's. So in a release build the landing hitch is gone
outright; in a `PROFILE=1` build `M` still reads ~92 ms and that number
is now the instrument, not the game. The new `Q` column counts
patches/rebuilds so the two cannot be confused again.

### CACHETEST is the test for this, and STRIPTEST structurally cannot be

`CACHETEST=1` composes the field twice -- once as the game would, once
with the cache dropped -- and compares, which is exactly patch against
rebuild. Faulted deliberately (the repaint skipped), it goes red within
seconds; unfaulted it stayed green over 80 s of versus and a run of 1P
autopilot.

`STRIPTEST=1` stayed **green on the same fault**, and the reason is
worth keeping: its verify pass drops the playfield cache and rebuilds,
which records the current state as the cached key -- so the next frame's
first pass never sees a difference and never patches. The two tests
divide cleanly: STRIPTEST checks the strips, CACHETEST checks the field
cache and its patch. A self-test that cannot fail is worse than none,
and this is the second one in two passes that had to be broken on
purpose before it could be trusted.

**Correction, 2026-09-03: STRIPTEST was red, and had been red since
before the pop-burst work; it is fixed, and it was ALSO still
vacuous.** Two separate faults, found in that order.

*The red.* Re-run during the pop-burst verification the bar went red
within seconds, and on a clean checkout of the commit before that work
too. Split into its two halves -- the field composed by `DrawGame()`
against the sprites composed by `DrawGameSprites()` -- the field half
matched on every frame and the sprite half differed on every frame.
The cause was `DrawAimGuide()`: its dither and march phase came from a
`static unsigned aim_tick` that it incremented ITSELF, so composing a
frame twice stepped the tracer twice and the second pass drew a
different dot pattern. The original takes both from the frame counter
`$081C` (docs/disasm.md, `sub_009BC5`), which the frame step owns, so
the fix is also the faithful one: `game_frame`, stepped where the game
frame is stepped, read by the tracer. No visible change -- the tracer
was already advancing once a frame in an ordinary build.

*The vacuity.* Green is not evidence, so the test was faulted: a strip
kept two rows shorter than it was drawn, which is exactly the stale
rectangle it exists to catch. It stayed **green**. The verify pass
restored `scene_gen` AFTER `DrawGameSprites()`, and the strips carry
that generation in their own keys -- so every strip kept during the
pass carried a bumped generation, missed on the next frame's first
pass, and both passes then drew fresh. Restoring the generation
between the two halves fixes it: the same fault now goes red on 39 of
49 frames, and unfaulted the pass is green over 64 frames of versus
and 40 of 1P. That is the third time this test has been vacuous, and
the second for a `scene_gen` reason.

*Running it at all.* The strip caches are versus-only -- 1P draws the
launcher uncached -- so STRIPTEST had nothing to check without a way
into a match. `SCENE=vs` now boots straight into one, no menu and no
character card. (It is slow, a second or so a frame: the pass rebuilds
the whole field and every strip, twice, and checksums 57344 bytes
twice. That is a self-test, not a measurement.)

## Pass 13: the three slow places a re-profile found (2026-09-05, Phase 8)

Re-measured after CHALLENGE and the audio landed (`PROFILE=1` builds,
`SCENE=` hooks for each mode). 1P play was where pass 12 left it, 56-59
fps with `B` 1-6%. Three places were not:

**CHALLENGE ran at 32 fps, `B` 51-70%.** Its BUBBLE counter -- the label
and four digits, a dozen glyphs -- was redrawn every frame and cost 2-3
ms, exactly the margin between a 15 ms frame and a 17 ms one. It is a
strip now, keyed on the score and the count, with the 1P HUD row inside
the same strip (`hud_strip`, which versus already used): 56-57 fps, `B`
3-6%.

**The idle round sat at 29-30 fps, `B` 93-95%** (pass 6 had left it: the
hurry-up banner drawn every frame over the wheel, ~3 ms, by design so it
stays on top). It is a strip too (`hy_strip`), still drawn after the wheel
and its bubbles, its key carrying the banner step and what it may cover
-- the crank and the two ball colours. 54-58 fps, `B` 1-10%. Nobody
plays that round, but it is the round a screenshot lands on.

**Ending stage 1 ran at 14 fps** -- 137 s for a 32 s scene, and the
scene's music cues are frame counts, so the sequence drifted a minute
behind its music. Profiled (the ending now runs through `PROF_*` like a
playing frame, with `X`/`Y`/`Z` = stars / book and sparkles /
characters), it was: the clear 10.8 ms, the starfield 8.1, the book 10-12
while it showed, the sparkles 2, the characters 1.7.
- The clear: `backdrop_img` was not longword-aligned, so `FbRestoreAll()`
  took its memcpy fallback -- 10.8 ms for what the unrolled copy does in
  6.7. One attribute. (Every other whole-surface restore had been paying
  the same: the title's every frame, every in-play rebuild.)
- The starfield: 241 transparent cell blits a frame, moving a line a
  frame. Packed once at the stage's build into per-row {x, colour} pairs
  (1860 opaque pixels; runs were tried first and cost 8 ms in memcpy
  call overhead at under two pixels a run) and stored straight: 3.4 ms.
  That is ~40 cycles a pixel on this CPU, which is the real lesson of the
  pass: **the SH-1 at 16 MHz gives a frame about 67,000 instructions**,
  and per-pixel work of any kind is what the budget cannot hold.
- The book: a static 48x64 image riding the scroll, 48 cells a frame.
  Pre-rendered once; 62 of its 64 rows are one solid run copied as
  longwords (`RowCopy`), the two with a transparent pixel go a pixel at
  a time. ~0.3 ms.
- Tried and measured, for the record: the starfield on BG1 with its
  scroll register, the SNES's own way. A flat 60 fps -- and the stars
  behind the chest, because **BG1 is the Loopy compositor's bottom layer
  whatever the priority register says** (docs/vram.md). BG0 could sit
  above the bitmap, but then above the book and sparkles too; those
  would have to become OBJ, and their six palette rows exceed the OBJ
  engine's four slots. Left in the bitmap.

Result: stage 1 at 60 fps (`B` 0) from its start through the book's
rise; 30 fps once all twenty sparkles are up (CPU work 17-18 ms, a
hair over a field: clear 6.7, stars 3.4, sparkles 5, characters 1.9);
26 fps through the CONGRATULATIONS bounce (fifteen bouncing letters,
D 20 ms). From 137 s the scene now takes about 55; a further pass would
need the sparkles and letters off the per-pixel path, which on this
machine means the OBJ layer and a palette plan for it.

**Versus's clear under the strips (candidate 11).** A strip that is going
to hit is copied back whole, so the clear need not restore under it. The
strip keys are now computed before the clear (`ClearSkipStrips`) and the
rectangles of the ones that will hit promised to `LP_FbClearSkip()`;
the clear subtracts them from each band's dirty span and restores only
what is left (`RestoreBand`). The first cut skipped whole bands only and
skipped nothing at all -- the shot in flight crosses the launcher's bands
in the middle of the screen, so no band was ever wholly covered; the
profiler's `K` (KB left alone a frame) and a one-off dump of the failing
band found that. `DIRTYTEST` learned to pass pixels inside a promised
rectangle. Measured over the same autopilot match: the clear 4.2-4.9 ->
**3.2-3.4 ms**, 7-9 KB a frame left alone (`K`), and versus **43-50 ->
52-55 fps with `B` 6-40% -> 1-10%** -- the launcher strips hit 77-94%
of frames (`H`), and with the clear under them gone a miss frame stays
inside the field more often than not. STRIPTEST green, DIRTYTEST clean,
CACHETEST green, in every mode.

The launcher miss itself (candidate 14, H1) is untouched: the per-pixel
blitter stands at ~7 instructions a pixel, and pass 13's lesson is that
the floor is the CPU, not the code.

## Pass 14: the ending's sprites onto the OBJ engines (2026-09-05)

Pass 13 left stage 1 of the ending at 30 fps once its twenty sparkles
were up and 26 through the CONGRATULATIONS bounce, and said the next
step was the OBJ layer and a palette plan for it. This is that pass.
The scene's sparkles, its two characters and the fifteen letters are
OAM sprites on the SNES (the lists at `$8F:8849`, `$8F:875D`/`$8F:87C9`
and the wave table; docs/disasm.md "The ending") and they are OAM
sprites here now -- the one place in the port that uses the OBJ
engines, because it is the one place whose load the hardware can carry.

- **The budget, done as arithmetic first** (`tools/ed1_objload.py`,
  over every pose pair, every sparkle step and every line of the
  fall): the characters and all twenty sparkles together put at most
  **112 sprite pixels on a scanline**, under the 128 the hardware
  fetches (pass 11). The fifteen letters at rest are 240 on one line
  and never fit.
- **Two engines, because five palette rows.** The art spans OBJ palette
  rows 0 and 1 (the characters), 2 (the letters), 4 and 5 (the
  sparkles), and an engine has four palslots. `LP_ObjConfig()` splits
  the OAM at id 48: OBJ1 takes ids 0..47 with rows 0, 1, 4, 5 behind
  its palslots and carries the characters and the sparkles; OBJ0 takes
  ids 48.. with row 2 and carries the letters, above them. Ids follow
  the SNES slots, which are its priorities (letters 0..29, characters
  0x20/0x24, still sparkles 0x28.., falling ones 0x40..), so the
  characters cover the sparkles the way the original has it -- which
  is why the characters had to come along: a sparkle on OBJ over a
  character in the bitmap would have inverted them. OBJ1's ids are the
  lowest, so its sprites win the scanline budget first (LoopyCirclePop's
  finding on hardware).
- **The art goes up once**, at the stage's build, into char cells
  256..511 (both engines' tile window): the 42 16x16 sprites on the
  quad grid, the 20 8x8 ones after them, 196 cells, through
  `LP_TileUploadLater()` inside the next present's blanking.
- **The letters are offered one at a time.** Each letter's two records
  are counted against a per-scanline tally of what the frame has
  already put in the OAM and go up only while every line they cover
  stays within 128; the rest are drawn into the bitmap. On the resting
  row that is eight letters in hardware and seven in software. LoopyMSE
  enforces no budget, so this accounting is all that keeps a console
  from dropping the letters past it. A software letter lies under an
  OBJ sparkle where they cross, which the SNES draws the other way
  round -- possible for a few frames at the wave's first bottom, not
  seen in any held frame (docs/assets.md, hardware-constrained
  deviations, item 4).
- **The software letters, pre-rendered.** Through the general blitter
  a letter cost ~1.2 ms (pass 13's ~40 cycles a pixel), seven of them
  8.8 ms, and the settled row stayed at 30 fps. Each of the fifteen is
  rendered once at the build into a 16x32 block and drawn as rows
  (`EdS1Letter`), the way the book is: a solid row as longwords, a row
  with a hole inside its extent a pixel at a time. ~0.5 ms a letter --
  the per-row work is the floor now, not the pixels.
- **The stars stopped declaring the whole surface.** Every line has a
  star on it, so pass 13's `LP_FbTouchAll()` made the clear a 6.7 ms
  whole-surface copy. `EdS1StarsErase()` now puts the backdrop back
  under last frame's 1860 star pixels itself, BEFORE the clear (so the
  DIRTYTEST invariant still holds when the clear returns), and the
  clear restores only the book's and the letters' spans: erase + clear
  5.1 ms, 6.3 with the letters up, against 6.7 for the restore alone.
- `RowCopy()` copies four longwords a step; the book fell 2.0 -> 1.5 ms
  (pass 13's "~0.3" was never measured on its own -- the profiler's
  `W` is the book alone now and `Y` the sparkles' OAM).

Measured (`PROFILE=1 SCENE=edmid`, read off the overlay at 4x):
- Sparkles all up, book down: CPU ~13 ms (erase + clear 5.1, stars
  3.5, book 1.5, sparkles' OAM 0.8, characters 0.2, the rest ~2), `M`
  16.0, **`B` 0, 60 fps** -- was 17-18 ms and 30 fps.
- CONGRATULATIONS settled on its row: erase + clear 6.3, the seven
  software letters with the wave's bookkeeping 5-7, stars 3.5, book
  1.5 -- ~20 ms, `M` 33, **`B` 100, 30 fps**, where it was. The bounce
  itself is lighter (letters spread over more lines go to the OAM).
- A/B against the previous build at held frames 600, 1225 and 1500 of
  the stage (`SCENE=edmid FROM=`, new in this pass, and
  `scripts/capture.ps1 -Native` at each): **0 pixels differ** in all
  three. `DIRTYTEST=1` clean through the book's descent (that build is
  too slow to reach the wave in a capture's time).

What is left in the settled row is the floor of this design: 1860
star pixels erased and drawn again (7 ms) and seven letters that
cannot be sprites. The way past it is the SNES's own layering -- the
chest and grass onto BG1 (the bottom layer), the starfield onto BG0
above it with the scroll register doing the work, the bitmap holding
only the book and the software letters -- which takes the stars and
most of the clear out of the frame altogether. It needs the star cells
re-encoded so their five 2bpp rows share one 4bpp bank (BG0 has four
palslots) and the chest's palette rows fitted to BG1's four. Done in
pass 15, below.

## Pass 15: the chest scene on the SNES's own layers (2026-09-05)

Pass 14 left the settled CONGRATULATIONS row at 30 fps with the star
erase and redraw (7 ms) and seven software letters as its floor. The
stars and the chest have left the bitmap: the scene now composes the
way the original does.

- **BG1 (the compositor's bottom layer) holds the chest and grass**:
  `EdS1ChestBuild` puts sub_0FCF92's 24x13 block and stage 0's grass
  rows into the map as cells, the 222 chest and book chars and the 4
  grass chars uploaded once (cells 768..993). The block is all on one
  palette row and the grass on another, so BG1's palslots 0 and 1 are
  pointed at banks 5 and 4 for the scene (`LP_BgSubpal`) and put back
  on leaving.
- **BG0 holds the starfield, scrolled by its register.** BG0 is on 8px
  tiles now (`BG_CTRL`, it was 16px and unused); its 32x32 map is the
  SNES's BG3 map word for word. The stars are 2bpp on the SNES, five
  palette rows of four colours, against BG0's four palslots -- so
  `EdS1StarsBuild` re-encodes pixel p of a cell used with row r as
  colour r * 3 + p, all fifteen in bank 2, one cell per (cell, row)
  pair the map uses: 74 cells for 241 map entries. The fades step the
  same colours at their new places (`ed1_star16`). One register write
  a frame replaces 1860 pixels erased and 1860 drawn.
- **The bitmap holds the book and the overflow letters over an empty
  backdrop**, so the clear restores only their spans. The layer order
  was meant as the original's: BG1 chest < BG0 stars < bitmap book <
  OBJ1 sparkles and characters < OBJ0 letters.
- *2026-11-07*: the original's order has the stars under the chest
  (`$2105` = 0x09 and no star tile carries bit 13; the constellation's
  tail passes behind the coin pile in `fx106_ending.lua`'s frames), so
  the two layers swapped roles: BG1 stars < BG0 chest and grass. Same
  cells, same scroll register, same cost. The falling sparkles also
  turned out to be 16x16 from their third on (their OAM slots' size),
  which can ask 160 sprite pixels of a line (`tools/ed1_objload.py`);
  they are offered to the OAM against the line count and drawn into
  the bitmap when refused, as the letters are.
- Char uploads queue four deep now, one per blanking (`LP_TileUpload
  Later`); the scene's four go up over its first frames, under the
  fade from black.

Measured (`PROFILE=1 SCENE=edmid`, overlay at 4x):
- Sparkles all up, book down: CPU ~4 ms (clear 1.3, book 1.4,
  sparkles' OAM 0.8, characters 0.2), `M` 10.0, **`B` 0, 60 fps**.
- CONGRATULATIONS settled on its row: clear 2.5, the seven software
  letters with the wave 6-7, book 1.4, OAM 1 -- ~13 ms, `M` 14-18,
  **`B` 0-1%, 60 fps** (was 30).
- A/B against the pass 13 build at held frames 600, 1225 and 1500:
  **0 pixels differ** (600: ten in the overscan rows below the
  framebuffer, none inside it). `DIRTYTEST=1` clean through the book's
  descent; the credits roll after the stage, round 16 and the opening
  and title (BG0's tile size is global) unchanged.

What is left is the letters: seven of fifteen on the resting row cost
~6 ms as rows through `EdS1Letter`, a per-row floor on this CPU rather
than a per-pixel one. The scene has ~3 ms of headroom under a field
with them; nothing else in it costs anything now.

## Where the remaining 58.8 ms sits

| | ms | |
| --- | --- | --- |
| sprites + panels | 15.6 | 27% |
| canvas balls + HUD | 13.8 | 23% |
| `LP_FbClear` | 13.7 | 23% |
| present (noisy) | 12.0 | 20% |
| base wheel | 3.8 | 6% |
| ceiling, logic | 0.2 | — |

(That table predates passes 3 and 4. 1P now stands at 40.4 ms: sprites
and panels 15.4, canvas balls and HUD ~13.8, clear 7.5, base wheel 3.8.
Versus stands at 79.8: two fields 41.6, two sets of sprites 20.7, its
three panels 11.0, clear 7.2.)

## Candidates, cheapest first

1. ~~**Hoist the invariants.**~~ Done, pass 1 above.
2. ~~**Write pairs.**~~ Tried, measured, rejected — pass 2 above.
3. ~~**Stop clearing what is about to be overwritten.**~~ Half done, pass
   3 above: the copy itself got twice as fast, which was the cheap half.
   The dirty-rectangle half is deliberately left; see above for why.
4. ~~**Stop busy-waiting on the present.**~~ There is no busy-wait --
   pass 3 above.
5. ~~**Stop redrawing what has not changed.**~~ Done, pass 5 above --
   and the largest single win so far.
6. ~~**Restore only what was drawn over.**~~ Done, pass 6 above.
7. ~~**Move the sprites onto OBJ.**~~ Superseded by pass 7, which took
   the same milliseconds out of the software blitter instead -- and
   without the per-scanline OBJ fetch budget (~4 cells) that LoopyMSE
   does not model and that the crew alone would blow, five 16x16 pieces
   deep on the same scanlines. Moving the *backdrop* to a BG layer, the
   other half of the old plan, does not pay either: since pass 5 the
   clear restores a composed field rather than a plain backdrop, so the
   backdrop leaving would not remove it.
8. ~~**Cache the round card.**~~ Done, pass 8 above. The hurry-up
   banner stays out of the cache on purpose -- it overlaps the wheel and
   the original draws it above.
9. ~~**Cache the launcher furniture.**~~ Done, pass 9 above: versus
   25.4 -> 15.3 ms, 29 -> 41-42 fps.
10. ~~**Hoist the per-row work too.**~~ Done, pass 10 above -- worth
   11%, not the 30% the instruction count promised.
11. **Stop clearing what a strip is about to overwrite.** The launcher
   and HUD strips are copied over their rectangles on every frame, hit
   or miss, so restoring the backdrop under them first is waste: ~13 KB
   of the ~34 the clear moves, perhaps 1.6 ms. It needs the clear to
   skip a registered rectangle, and `DIRTYTEST=1`'s invariant (the
   surface equals the backdrop the moment a clear returns) would have to
   learn about the exception.
12. ~~**The OBJ layer, for the miss path.**~~ **Ruled out on the
   arithmetic, pass 11 above**: the launcher's worst scanline wants 272
   sprite pixels and the hardware budget measures 128. The wheel got a
   nested cache instead. (The ending's chest scene, whose worst line is
   112, is on the OBJ engines since pass 14 -- the same arithmetic, the
   other answer.)
13. ~~**Make the playfield rebuild incremental.**~~ Done, pass 12 above.
14. **The launcher miss is what is left.** `B` is 15-34% and nearly all
   of it is a frame where a side's crew stepped or its aim moved, which
   costs that side ~5 ms of pointer and crew. There is no cache answer
   left and no hardware one either (pass 11), so it is the blitter or
   nothing -- and pass 10 got 11% out of it for a rewrite of the hottest
   loop in the port.

## Where it actually stands (measured, not inferred)

**Current (after pass 12, re-read 2026-09-05 with `PROFILE=1`; the two pass-19 rows re-read 2026-09-06). Emulator figures throughout -- the console's are under "Real hardware" above:**

| | frame | measured | `B` (frames over one field) |
| --- | --- | --- | --- |
| 1P, playing (`AUTOPILOT=1`), pass 19 | 16.3-16.7 ms (5.1 ms of it CPU) | **59-61 fps** | 1% |
| VS vs the computer, pass 19 | 16.7-18.0 ms (7.6 ms CPU) | **55-59 fps** | 1-7% |
| 1P, playing (`AUTOPILOT=1`, round 1 and round 16 alike) -- before pass 19 | 16.7-17.8 ms | **56-59 fps** | 1-6% |
| 1P, nobody playing (hurry-up banner up) -- pass 13 | 17.0-18.3 ms | **54-58 fps** | 1-10% |
| CHALLENGE, playing -- pass 13 | 17.5-17.8 ms | **56-57 fps** | 3-6% |
| VS vs the computer -- pass 13 | 17.9-19.1 ms | **52-55 fps** | 1-10% |
| Ending stage 1, to the wave -- pass 15 | ~4 ms CPU, 10.0 max | **60 fps** | 0% |
| Ending stage 1, CONGRATULATIONS settled on its row -- pass 15 | ~13 ms CPU, 14-18 max | **60 fps** | 0-1% |
| 1P with `BDSCROLL=1` on a scrolling theme | 52-81 ms | 12-19 fps | 62-100% |

The idle round and CHALLENGE were 29-30 and 32 fps before pass 13;
ending stage 1 ran at 14 before it, at 30 from its sparkles up before
pass 14 and at 30 on the settled letters before pass 15. The last row is why that flag ships off
(docs/assets.md register item 3). On quantisation: pass 3 wrote the
frame as a clean multiple of 16.67 ms and the paragraph below called
that over-claimed; pass 6 settled it -- the sync wait quantises, but
the readings carry a 10 ms swing on top, so read `M` and `B` before the
mean (pass 10).

*The section as first written after pass 4 follows, kept for the
history:*

An earlier version of this file converted CPU work into frame rates
through a "the frame is quantised to 16.67 ms" model. **That was
over-claimed** -- the measured frame times are not multiples of 16.67
(43.0, 44.4, 49.6, 83.0), so whatever the display sync does here, it is
not that clean. The profiler prints `FPS` from the frame time directly
now, and these are readings rather than arithmetic:

| | CPU work | frame | measured |
| --- | --- | --- | --- |
| 1P, playing (`AUTOPILOT=1`) | 34.5 ms | 43.0-44.4 ms | **22-23 fps** |
| 1P, idle at the field | 35.1 ms | 49.6 ms | 20 fps |
| VS vs the computer | 79.8 ms | 83.0 ms | **12 fps** |

CPU work (`FRM` minus `P`) is the number to optimise against, because it
is the only part under the port's control and it is stable across runs;
the frame time carries a sync wait that swings by 10 ms between captures
of the same build.

Against a baseline of 57.0 ms (1P) and 107.4 (VS) before any of this,
the four passes have taken **1P to 34.5 ms and versus to 79.8** -- 40%
and 26% off the CPU cost of a frame, with no change to a single pixel.

1P, playing, now divides as: field 17.0 (the ~90 canvas balls, the
wheel, the ceiling, the HUD), sprites 8.2 (pointer, crew, hatch, the two
ball sprites), clear 7.2, aim tracer 1.8, logic 0.1. Versus is the same
work twice over plus its three panels.

Two lessons worth keeping. From pass 2: on this machine the win came
from doing *less work per pixel*, not from doing *fewer, wider memory
operations* -- measure before assuming the second kind pays. From pass
4: when a phase costs far more than the work in it can explain, suspect
that some of that work is not the code you think it is. Fifteen
milliseconds for three small panels was five painters that a previous
pass had simply not reached.

What is left is no longer a list of local wins. The clear is within a
factor of two of a longword copy's floor, the balls are near the floor
for a per-pixel transparent blit, and everything else is small. Getting
meaningfully past this means not compositing in software at all -- and
pass 11 then showed the OBJ layer's scanline budget cannot carry the
launcher, so the answer became caching (passes 5-12), not a migration.
