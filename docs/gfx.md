# Graphics — reverse-engineering notes

## The compression (SOLVED)

Streams of 32-byte blocks: `[mask: 4 bytes][fill: 1 byte][literals]`, mask
bits MSB-first within each byte; output byte `j*8+i` is `fill` when bit i
of mask[j] is set, else the next literal. Cracked by known-plaintext
alignment (ball art vs BSNES VRAM capture). Implementation + a ROM scanner
that self-validates against captured VRAM: `tools/snescomp.py`.

Key streams (identical bytes in ALL FOUR ROM images):
- **0x126A4**: the whole 490-tile in-play sprite bank (VRAM tiles
  1558..2047 -- ball art, launcher dragons, orbs, digits, HUD glyphs).
- Backdrop tile sets per stage theme from ~0x30000 onward; more streams
  enumerable with the scanner per captured screen.
- **Title screens (SOLVED + shipped)**: logo BG map at VRAM 0xA000 and
  starfield map at 0xB000 (code-generated; the port reads both maps from
  the ROM at build time, `tools/extract_pb.py` TITLE), text layer at 0xB800 with the 2bpp ASCII font
  (char = 0x1A0 + ascii - 0x20; the "48-tile" font is really 96 2bpp
  glyphs). Streams: logo US 0x07047F (209) / JP 0x0703B8 (245); star
  chars US 0x55FB2 / JP 0x55FAF (11); font US 0x06EE73 / JP 0x06ED7F;
  sprites US 0x04CBBB / JP 0x04CAB3. Palettes raw per image (see
  TITLE in extract_pb.py); text colours + sprite OAM placements
  transcribed from the captures. NOTE: the *_menu_* captures are the
  real title screens; *_title_* caught a transition wipe.

## Ball art + palettes (extractor-wired)

- **Live colour code -> art + palette, from the ball sprite's own
  table at `$80:9E92`** (`sub_009EB2`, docs/disasm.md "On-deck ball"):
  12 words, code 1..12, `{attr, tile-low}` ORed with the base attr
  $3000; attr bit 0 is OAM tile bit 8, bits 1-3 the palette row.
  US file 0x1E92, JP 0x1E82.

  | code | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|
  | row | 3 | 0 | 1 | 1 | 2 | 0 | 2 | 3 | 0 | 1 | 2 | 2 |
  | tile | 126 | 108 | 10c | 10e | 122 | 10a | 120 | 124 | 1c2 | 1c4 | 1c6 | 166 |

  Every colour has its **own** 16x16 quad (VRAM = 1536 + tile; OBJ
  layout +1, +16, +17): the eight share a silhouette but each carries
  its own symbol and shading, so there is no "two variants recoloured"
  shortcut -- the port drew only quads 1800/1802 until this table was
  read, flattening six of the eight designs. Both colours on a row
  borrow the row's other half for highlights, so palettes are carried
  as full 16-colour rows. 9/10/11 = flame/lightning/water (art DMA'd
  from raw ROM, rows 0/1/2 -- lightning was row 0 by screenshot vote,
  the table says row 1). Code 12 is the boss cage (docs/levels.md:
  level code 13 maps to it; docs/boss.md).
- Ball palette rows 8-11 raw at **0x477B9** (32 bytes each).
- The rows above supersede the screenshot vote across the 99 rounds,
  which had produced the same eight palette rows -- an independent
  confirmation of both.

`tools/extract_pb.py` emits pb_gfx.h from these; the slice renders the
authentic balls.

## Capturing state (the core trap)

BizHawk's default SNES core (Snes9x) exposes only WRAM/VRAM/CARTROM
domains, and Lua reads naming a missing domain silently fall back to WRAM.
**CGRAM and OAM require the BSNES core**: flip `"SNES": "Snes9x"` to
`"SNES": "BSNESv115+"` in BizHawk's own `config.ini`, run
`lua/rip_gfx.lua`, flip back (Snes9x savestates don't survive the
switch, and all walker savestates are Snes9x). The WRAM state flags used
for navigation ($7E920E, $7E1FFB) are game addresses and work on both
cores.

Clean captures (BSNES, US ROM): `lua/out/gfx_us_bsnes_{title,menu,
play}_{vram,cgram,oam,wram}.bin` + screenshots.

## Facts so far

- In-play CGRAM: a genuine 256-colour set; bubble colour ramps live in the
  middle rows (exact row -> bubble-colour mapping being pinned down).
- VRAM tile bank (in-play) contains the bubble ball sprites, digits and
  HUD glyphs; a sampled subset of tiles exists RAW in the ROM (bands
  around file 0x18xxx and 0x43xxx-0x45xxx), others do not -- partial
  compression suspected, to be mapped before the extractor can emit art.
- Browsing tool: `tools/tilesheet.py vram.bin cgram.bin out.bmp [pal_row]`
  (tile index = row*16 + col on the sheet).

## VRAM map (in-play, US)

- End-of-VRAM sprite bank (tiles ~1750-2047): launcher dragons, mini-Bub
  faces, **the glossy 16x16 ball art (~tiles 1782-1830, OBJ layout: TR at
  +1, BL at +16)**, the three special orbs (~1996+), digits 1-5, HURRY /
  PAUSE glyphs, moon, lightning.
- In-play OAM holds only 19 sprites (launcher + 11-piece aim arrow):
  **resting bubbles are BG tiles**, rows flush at 16 px pitch (see
  docs/vram.md and the geometry fix in src/shoot.h).
- A playfield-looking tilemap fragment sits near VRAM 0xB000 (palette
  pattern aabbccdd matching level 1's colour pairs; ball tiles 188-193
  with dynamic palette assignment), but no (map base, char base, scroll)
  combination brute-forced so far re-renders the screen -- scroll offsets
  are unknown, so position-anchored searches failed.

## ROM storage (open problem)

Sampled VRAM tiles mostly do NOT exist raw in the ROM. Exceptions: the
special orbs (12 tiles) at 0x45eb9..0x46b79 with quad deltas TL+0x40=BL,
TL+0x80=TR -- not a linear VRAM copy. A large raw-looking sprite region
spans ~0x42xxx-0x47xxx (dragon poses render recognisably at byte-unaligned
offsets, base ≈ +0xB9), and another blob around 0x18b22 (0x200-stride
runs). (A layout-scoring tool was the next step proposed here; it was
never needed -- every asset has since been located from the code that
loads it, docs/disasm.md, and the extractor reads each one there.)

Tracing the game's own DMA source addresses via BizHawk is a dead end:
the BSNESv115+ waterbox core *accepts* `event.on_bus_write` (any scope,
any address) but never invokes the callback -- verified with a hook on a
constantly-written WRAM address (lua/hooktest.lua, trace_dma.lua).
Alternatives if the layout scorer stalls: BizHawk's CDL (if the core
supports it), or a one-off session in an emulator with a real debugger
(Mesen2) to read the DMA log.

## Backdrop (SOLVED, theme 1 shipped)

The in-play backdrop is **BG2: the 32x32 tilemap at VRAM 0xB000** --
plain 8x8 entries, **2bpp chars at char base 0x0000** (mode 5's 16-wide
tile fetch pixel-doubles them back to an effectively 256-wide layer, so
no hi-res pairing applies). Decoding the captured map + chars + CGRAM
reproduces the screenshot pixel-exactly (bg2_vs_shot.png experiment).
Earlier failures assumed 4bpp and/or hi-res char pairing; and the old
guess that 0xB000 held the *playfield* was wrong -- chars 188-217 there
are backdrop panel tiles. The resting-ball layer is the OTHER (4bpp
hi-res) BG, map still unlocated.

Structure: 32x32-px panels = 4x4 map cells; 36 chars (188-223) as five
4-colour palettes = CGRAM entries 0-19, all groups sharing base colour
0x24E5; no flip bits used; map holes (char 0) sit where the gold frame
covers. The map is code-generated at runtime, so the port carries the
arrangement as measured data (`data/backdrop_theme1.txt`), while chars
decode from the codec stream at **ROM 0x030BD5** (18 blocks) and the
palettes sit raw at **ROM 0x031533** (20 words) -- both byte-identical
in all four ROM images. `extract_pb.py` emits `pb_backdrop.h`; the port
composes a full-frame image once and `LP_FbClear()` restores it per
frame. Other stage themes (e.g. the round-19+ underwater set) can follow
the same pipeline from a BSNES capture of any round in the theme.

Bonus finding from the hunt: the game keeps a decompressed sprite-bank
copy in WRAM at $7E82C0. Also verified inert on the waterbox cores:
`snes.setlayer_*` (Snes9x) is accepted but changes nothing, like the
BSNES bus hooks.

## Special bubbles (identified)

The three special types are **elemental orbs**: FLAME (sprite-bank quad
1986), LIGHTNING (1988), WATER (1990) -- dark orbs with the element
symbol, palette-swappable, stored raw in ROM at 0x45EB9/0x464B9/0x46AB9
(quad byte order TL,BL,TR,BR at +0x00/+0x40/+0x80/+0xC0). Code
assignment is CONFIRMED (grid-vs-screenshot cross-check on rounds
3/5/8/19 plus controlled trigger experiments): 9=flame, 10=lightning,
11=water. Full behaviour spec -- triggers, effect zones, the rarest-colour
water wash -- in **docs/specials.md**. Poke-workflow notes that remain
true: poking a code into the live grid does NOT draw it; only the
ceiling compress repaints the whole field (pause/unpause does not).

## In-play HUD (extracted + shipped)

The score/1UP glyph set is one codec stream at **ROM 0x0153E1** (24 8x8
4bpp tiles = VRAM tiles 230-253): digits 0-9, letters A-F, green 1/U/P,
red 2/U/P, four spare letters. Palette = CGRAM row 7, raw at **ROM
0x1EB9E** (1=white, 2=outline, 3=shade, 6=green, 7=dark green); both
identical across both images.

**Layout (SOLVED, from code -- was the last screenshot-measured item.)**
The HUD is BG1 map row 23, shown at screen y16 by the HDMA top band.
The composer at `$80:C051` writes it through one BCD digit writer,
`sub_00D43B`: that routine takes four nibbles, adds tile base 0xE6 plus
the bias in `$B2`, and **blanks a digit while no significant one has
been seen and fewer than 6 have been emitted** -- which is exactly why
the score never shows fewer than two digits. 1P starts at byte X = 2
(map cell 1) and the fields are:

| field | cells | screen x | bias | source |
|---|---|---|---|---|
| "1UP" | 1-4 (glyphs 2-4) | 16/24/32 | 0x1C0B | constant 0x0567 |
| score | 6-13 | last digit 104, right edge 112 | 0x1C00 | `$0958` then `$0954` |

**"1UP" is not a label**: it is the constant `0x0567` rendered as BCD
with a bias whose tile base is 241, so digits 5/6/7 land on tiles
246/247/248 -- the green 1/U/P glyphs -- and its leading zero blanks
cell 1. ($0B00 set swaps the constant for `0x0179`.) The port does not
imitate the trick, only the positions, which it now takes from
`PB_HUD_Y` / `PB_HUD_1UP_X` / `PB_HUD_SCORE_RIGHT` /
`PB_HUD_SCORE_DIGITS` / `PB_HUD_SCORE_MIN`. Verified against
`gfx_us_bsnes_play.png`: the glyph pixels match 148/148, with identical
bounding boxes, and the VRAM capture's map row 23 reads
`246 247 248` at cells 2-4 and `230 230` at cells 12-13.

Score VALUES come from the ROM's four adders in bank $85 (docs/disasm.md
"Scoring": `pb_score_pop`/`pb_score_drop`/`pb_score_time`, BCD,
saturating at 99,999,990); the "pops*10 + drops*20" this note once
described is gone.

## The playfield BG (SOLVED) + the frame (from ROM, all themes)

CORRECTION (2026-08-25, docs/disasm.md "Frame"): there is no hi-res
layer. The screen is three HDMA bands -- BG mode 1 (BG1 plain 4bpp
8x8) for lines 0-31 and 166+, BG mode 4 (BG1 8bpp direct colour) for
lines 32-165 -- and BG1's V scroll shows map rows 24-30 from y=168,
not y=192. The frame map, pillars, chars and palettes come from the
theme loader's tables for all 15 themes (extract_pb.py FRAME_TABLES;
data/frame_theme1.txt is gone), the launcher wheel chars from
$83:89A2. The pair/box-filter notes below are historical.

**BG1 map = VRAM 0xB800** (char base 0, h/v flip bits used). Contents:

- **The resting balls are software-rendered**: the field interior (map
  cols 10-21) is a static grid of *sequential* char indices (0x1A0+,
  column stride 0x18) -- a char CANVAS the game blits ball art into.
  That is why the whole field repaints only on compress, why no ball
  tilemap ever existed to find, and why poking the grid draws nothing.
  **The painter (SOLVED, extractor-wired):** `sub_008744` takes the
  cell's pixel position in `$B0`/`$B2` and the colour in `$B4`;
  `sub_008779` walks a 3x3 char neighbourhood building three parallel
  lists at `$7FD000` (the WRAM shadow of each char), `$7FD040` (its
  VRAM word address) and `$7FD080` (a DMA staging copy), 0x40 bytes
  per char. `sub_00882C` then resolves the art and mask pointers and
  dispatches on `$B2 & 6` through `($88A1,X)` to one of four fully
  unrolled blitters (`$88A9`, `$8CC4`, `$916F`, `$961A`, one per 2px
  vertical sub-position) whose inner step is
  `dest = (dest AND mask) OR art`, written to both the shadow and the
  staging copy. `sub_00870C` DMAs the staged chars in vblank.
  - **Art**: `$88:A8B9 + 1536*code + 384*xphase`, `xphase = ($B0 & 6)
    >> 1`. Each 384 bytes is six 8bpp chars laid out 3 cols x 2 rows
    **column-major** = 24x16 px, holding the 12x14 ball at x =
    2*xphase, y = 0. Phases 1-3 are exact 2px shifts of phase 0
    (verified for all eight colours), so one phase is enough for a
    port that is not on a char grid.
  - **Mask**: `$83:83A2 + 384*xphase`, the art's exact complement
    (0x00 where the art is opaque, 0xFF where clear) -- so the blit is
    a plain transparent sprite blit, not a blend.
  - Pixels are CGRAM indices 129..189 in ball rows 8-11, which
    independently confirms the `$9E92` palette rows above and the
    "borrows the row's other half" note (e.g. orange = row 8 high plus
    index 1). Code 0's blob is blank -- the eraser.
  - Offsets and bytes are identical in both images.
  - **This art is not the sprite art.** The silhouettes are identical
    (168/168 px for every colour) but the shading indices differ in
    12-51 px per ball, so a grid drawn from the OAM quads is visibly
    wrong: against the SNES reference the port's ball wall went from
    83.4% to **99.1%** of pixels matching when fed from the canvas art
    (the remainder is the two emulators' 5->8 bit expansion).
- **The frame**: top bar = map row 3 (chars 0x96-0x9B mirrored), sides
  = rows 4-22 cols 9/22 (chars 0x80-0x83 cycling, palette group 0 =
  the backdrop CGRAM colours), bottom = rows 24-27 (groups 2-3).
- **HDMA scroll bands**: the score/1UP live in map row 23, displayed at
  screen y16 by a top-band scroll; the mid band shows rows 3-22 at
  scroll 0; the bottom band shows rows 24-27.
- Caveat: BizHawk's BSNES VRAM domain reads the canvas region as stale
  zeros even while balls are on screen -- another waterbox quirk.

**Geometry corrections (screenshot-measured against ROM layouts):**
resting grid pitch is **12 px in BOTH axes** (16 px balls overlap 4 px
each way; earlier 16 px readings were polluted by frame/HUD pixels).
Row 0 centres at y=40 (ball tops y=32, under the y24-31 top bar);
even-row col centres at x = 86 + 12c, odd rows +6; col 0/7 centres sit
exactly on the flight walls (85/169).

**Port frame pipeline (current)**: per theme, `pb_fr_row3` /
`pb_fr_pillar` / `pb_fr_bottom` raw map words, `pb_fr_cells` (chars1
4bpp, 0x96+), `pb_fr_pillar_px` (8bpp pillars as CGRAM indices) and
CGRAM rows 0-3 (`pb_fr_pal01/pal23`); `FrameBake()` paints them into
the backdrop image at the band positions (row 3 at y24, rows 4-20 at
y32+, row 31's last two lines at y166, rows 24-30 at y168+) with
CGRAM rows 0-3 at palette 0x8C+. The wheel cells (chars 4..0x36) are
drawn per frame by `DrawGear()` from the crank position. **Ball
sprites/canvas blits sit at position - (5,6)** (art columns 0-11,
rows 0-13 of the quad), so the port draws every ball at local x-6,
y-6 (local x runs one pixel right of the SNES coordinate).

**Every blit must clip.** `BakeCellTo()` writes 8x8 cells straight
into a caller-supplied buffer, and callers legitimately place cells
off the edge -- the aim tracer marches 32 steps up and off the top of
the screen, exactly as the original's OAM does. It takes the
destination height (`LP_FB_H`, `BD_IMG_ROWS`, `PB_TT_LOGO_H * 8`) and
clips both axes; the `LP_Fb*` routines in lp_video.c clip too. The
SH-1 has no MMU, so an unclipped off-screen sprite does not fault, it
silently corrupts the next static: this was the cause of the "four
silver balls at grid row 7" and the white column down the playfield,
both of which were tracer dots landing inside `backdrop_img` (and so
appeared behind everything and persisted frame to frame).

## Open

Nothing. (The ceiling-drop redraw, the last item, is solved and ported,
docs/disasm.md "The descending ceiling".)
