# VRAM layout and tile discipline

> **Playfield rendering (measured, revising the M2 guess):** SNES rows
> stack flush at a **16 px pitch** — only the odd rows' 8 px horizontal
> stagger exists, there is no vertical interlock (pixel-measured on a
> BSNES capture, and the SNES itself renders resting bubbles as BG tiles;
> its OAM holds only the launcher/arrow sprites). Two viable Loopy
> renderings: 8x8 BG0 tiles (each bubble = 2x2 cells, stagger is
> tile-aligned — the SNES way), or the current software framebuffer on
> BM0 (Shamus DMA path), which we keep for now since pop/fall effects
> want it anyway and it already works. **Where it ended up (2026-09-05):
> everything is composed into the BM0 framebuffer** -- field, HUD,
> launcher, crews, cards, effects -- with a playfield cache and strip
> caches making that fast (docs/perf.md passes 5-12); BG1 carries
> the playfield border cells and, in the ending's chest scene, the
> starfield under its scroll register; BG0 that scene's chest and
> grass, over the stars as on the SNES (2026-11-07: the stars are low
> priority BG3 tiles under mode 1's BG3-priority setting, so they go
> behind the chest); OBJ that scene's sparkles, characters and letters (perf.md
> passes 14 and 15) -- its scanline budget cannot carry the launcher
> (pass 11), so everywhere else the OAM is parked. The tile notes below
> still govern whatever goes on BG0/BG1/OBJ.

## Configuration (set once in `platform/lp_video.c`)

`BG_CTRL = 0x0006`: split maps, 32x32 cells each, BG0 and BG1 4bpp 8px
tiles (BG0 was 16px, and unused, until perf.md pass 15 put the ending's
starfield on it). `CHARBASE = 0`.

| Tile VRAM (64 KB)      | Contents                                   |
|------------------------|--------------------------------------------|
| words 0..1023          | BG0 map (32x32 8px cells; the ending's chest and grass) |
| words 1024..2047       | BG1 map (32x32, 8px HUD/panel/text cells; the ending's stars) |
| byte 4096 onward       | 4bpp char cells, 32 bytes each (1920 max)  |

Palette: 256 RGB555 entries as 16 banks of 16. A cell/sprite's 2-bit palslot
indexes `BG_SUBPAL`/`OBJ_SUBPAL`, programmed as (0,1,2,3) so palslot s = bank
s directly. Index 0 of every bank is transparent.

## The 16x16 quad rule (learned the hard way)

Char data is always addressed as 8x8 cells. A 16x16 tile with map index N is
fetched as the quad **{N, N+1, N+8, N+9}** -- a row stride of 8 cells, fixed
in hardware (verified against LoopyMSE `render.cpp` `draw_bg`; same rule for
16x16/32x32 sprites in `draw_obj`). Since pass 15 both BG layers are on 8px
tiles, so the rule now bites only on OBJ (the ending's 16x16 sprites); what
follows is kept for whoever puts BG0 back on 16px.

Consequences:

1. **BG0's empty tile 0 fetches cells {0, 1, 8, 9}. All four must stay
   transparent.** During bring-up the BG1 border tile was parked at cell 1;
   every empty BG0 map cell then stamped it -- as an *opaque black* 8x8
   (bank 0, colour 1) -- over the top-right quadrant of its 16x16 area,
   punching alternating holes in everything on lower-priority layers at
   x mod 16 >= 8, y mod 16 < 8. Invisible over the black backdrop, baffling
   over content.
2. 16x16 tiles must be allocated on the cell-row-pair grid:
   `LP_TILE16_CELL(k)` in `lp_video.h` packs four 16px tiles per pair of
   8-cell rows.
3. 8px (BG1) tiles may use any cell that no 16px quad in use touches. The
   bring-up convention: 16px tile slot 0 (cells 0,1,8,9) is reserved
   transparent; 8px tiles live in cells 2..7 and 10..15 and other gaps.

`LP_VideoInit` clears the entire char region at boot -- real hardware powers
up tile VRAM as DRAM garbage, and the quad rule means "cells I never
uploaded" are still fetched and shown.

## Staging

All map/palette/OAM/scroll writes go through shadows in work RAM and are
published inside vblank by `LP_VideoPresent()` (~39 blank lines; worst case
published: 2 KB of map rows + 512 B palette + 512 B OAM, comfortably inside).
On real hardware, palette/OAM writes during active display collide with VDP
fetches (dot-row glitches, invisible in LoopyMSE) -- nothing outside
`lp_video.c` touches the chip.

OAM parking: all 128 slots at `0x00F00180` (X=384 *and* Y=240). Y matters:
the real per-scanline OBJ fetch budget is evaluated by Y coverage before X
culling, so an X-only hide still starves visible sprites. The budget
itself: **128 sprite pixels a scanline** by LoopyCirclePop's probe ROM on
real hardware (the optimistic figure; LoopyDOOM's inferred ~4 cells a
line is the pessimistic one), shared by both OBJ groups in OAM id order --
docs/perf.md pass 11, which is why the launcher stays in software.

Layer order (LoopyMSE `render.cpp` `draw_layers`, confirmed on the ending's
starfield, perf.md pass 13): **BG1 is always the bottom layer**, under
every bitmap, whatever `SCREENPRIO` says -- the priority register only
moves the bitmaps between two levels, BG0 above or below them
(`PRIORITY_BG0_B` puts it above) and OBJ0 to one of four positions
(priority 0 on top). So BG1 can carry only what nothing should ever cover
from below -- the playfield border cells sit under the bitmap and are
invisible wherever the bitmap is opaque -- and a scrolling layer meant to
show OVER the bitmap would have to be BG0.

## The OBJ engines as used (the ending's chest scene, perf.md pass 14)

Two engines, split by OAM id: `OBJ_CTRL` b0-7 is the id offset, and ids
`[0, offset)` belong to OBJ1, `[offset, 128)` to OBJ0 (LoopyMSE
video.cpp / render.cpp `draw_obj`; LoopyDOOM and LoopyCirclePop run the
same split on hardware). OBJ0 draws above OBJ1 and both above the
bitmap at the priorities set in `LP_VideoInit`. Each engine's 8-bit OAM
tile field addresses a 256-cell window of char VRAM chosen by
`OBJ_TILEHIGH` (b11-13 for OBJ0, b8-10 for OBJ1 -- reversed), and each
has its own four palslots (`OBJ_SUBPAL[engine]`, a bank per nibble).
`LP_ObjConfig()` / `LP_ObjSubpal()` stage all of it for the next
present; `LP_TileUploadLater()` stages one char upload for the
blanking.

The chest scene (`EdStage1Build` / `EdStage1Frame` in lp_main.c):

| | ids | palette rows behind palslots 0..3 | what |
|---|---|---|---|
| OBJ1 | 0..47 | OBJ rows 0, 1, 4, 5 (banks 8, 9, 12, 13) | characters A at 0..3 and B at 4..7, still sparkles 8..27, falling ones 28..47 |
| OBJ0 | 48..77 | OBJ row 2 (bank 10), all four slots | the fifteen letters, two ids each |

Char window 1 (cells 256..511) for both engines: 16x16 sprite k at
`LP_TILE16_CELL(k)` (42 of them, eleven cell-row pairs), 8x8 sprite j at
cell 176 + j. The scene's BG cells sit above them: the 74 re-encoded
star cells at 512.., the 222 chest and book chars at 768.. and the 4
grass chars at 990.. (perf.md pass 15). Ids follow the SNES OAM slots, which are its priorities.
OBJ1 holds the lowest ids so its sprites are awarded the scanline
budget first; the letters, which cannot all fit it, are counted
against a per-line tally and overflow to the bitmap. `EdStage1Leave()`
parks the OAM and puts the split, windows and palslots back to the
init values.

The whole chest scene, bottom to top (perf.md pass 15):

| layer | what | palette |
|---|---|---|
| BG0 | the chest block (24x13 at column 4, row 13) and stage 0's grass rows, over the stars | palslots 0, 1 -> banks 5, 4 (`LP_BgSubpal`), back to 0..3 on leaving |
| BG1 | the 32x32 starfield map, `BG_SCROLL` y = the scene's counter; the bottom layer | palslot 2 -> bank 2, its fifteen colours re-encoded from five 2bpp rows |
| BM0 | the book (its own scroll) and the letters the OBJ budget refuses, over an empty backdrop | 8bpp |
| OBJ1 | the characters and sparkles | rows 0, 1, 4, 5 |
| OBJ0 | the letters | row 2 |
