# 65816 disassembly notes (US ROM, `Bust-A-Move (USA).sfc`)

Produced with `tools/dis65816.py`, a tracing recursive-descent
disassembler (LoROM mapping, M/X flag tracking with PLP width-forking,
static resolution of `JMP (abs)` pointers in ROM, min-entry-bound
enumeration of `(abs,X)` jump tables). Regenerate the listing with:

    python tools/dis65816.py "<US ROM>" --entry 80:8000:mx=00 --out us_full.lst

Addresses below are SNES 24-bit (FAST-ROM banks $80+ mirror $00+);
`o=` file offsets appear in the listing.

## Boot and kernel

- RESET `00:FF54`: native mode, `REP #$30`, SP=$1FFF, `JML $858010`.
- `85:8010` init: SRAM-signature check/clear, WRAM clear, `$2100`
  forced blank, full PPU reg init (`sub_0587F1`), SPC upload, BG bases
  (`$2107`=$50 BG1 map @$A000 bytes, `$2108`=$58 BG2 map @$B000 bytes
  **32x32**, `$2109`=$4C BG3 @$9800, `$210B`=$00 chars, `$210C`=$44).
- NMI/IRQ vectors point at WRAM `$00A8`/`$00AC` trampolines,
  initialized to `$4040` (two RTIs); real NMI body is the vblank code
  at `85:836C..` reached from the kernel loop.
- **Cooperative task kernel**: `sub_058487` iterates task slots
  (index `$0390`), saved SP per task in `$0392,X`, active flag in
  `$03A2,X`; context switch = `TCS` + `PLB/PLA/PLX/PLY/PLP/RTL`.
  `sub_0584C8` creates slot n with a 64-byte stack at `$1C34+n*$40`.
  Initial frame layout from SP: +1 B, +2 A, +4 X, +6 Y, +8 P,
  +9 PC-1, +11 PBR. Exactly one game task exists: entry **$80:8000**,
  P=0, B=$80 (why RESET-only tracing never reaches the game).
- `sub_05847E`: `JML [$038C]` if nonzero — per-vblank hook pointer,
  **dead** (Phase 5, F3): nothing in the image stores to `$038C..$038E`
  (no absolute store, no indexed store reaches it, and no dp-relative
  one can -- there is no `TCD`/`PLD` anywhere, so D is 0 throughout),
  and the reset's RAM clear (85:8028 / 85:803D) zeroes it. The hook
  never fires.
- Vblank register upload `85:837C..83CD`: shadow scroll vars
  `$0368/$0362` = BG1 H/V, `$036A/$0364` = BG2 H/V, `$036C/$0366` =
  BG3 H/V; V values are written to the PPU minus 1.
- `sub_058B10`: SPC-700 block upload ($2140 handshake $BBAA/$CC),
  source long ptr in `$C0`. Sound data blocks: $8B:86EB, $8C:8BBB,
  $8B:E643 (uploaded at boot).

## Main task ($80:8000)

- `JSL $8FF409` (not init: a copier check -- 8F:F412..F426 writes $00
  then $55 to `$70:0000` and reads each back; the cart has no SRAM, so a
  match means a copier's RAM and the routine prints the five `$8F:F4B8`
  strings, "This game pak is not designed for your SUPER FAMICOM...",
  and spins at 8F:F4B6; not for the port), then per cycle from
  `loc_008004`:
  `JSL $8F9B91` (**the intro**: the mode-7 zoom of the Taito mark,
  `$051A` 5..0, see "The intro" below), then from `loc_008019`: `JSL
  $8F9EE3` (**the title
  screen**, returns $B0 = 0 on timeout, nonzero on Start), and on Start
  `loc_0081B6` runs the mode menu `sub_0FA56C` and dispatches on its
  $B0 (0 = 1P PLAY, 1 = VS via `sub_0FE860`, 2 = CHALLENGE with
  `$0A46 = $0A48 = 5`, anything else back to the title). A title
  timeout runs the attract rotation and then **`loc_008196`: RESULTS
  (`sub_0FF331`) and, unless Start was pressed there, `JMP loc_008004`
  = the intro again** -- so the Taito mark replays after every full
  attract cycle, and Start anywhere in it goes to `loc_0081A1` (music
  0, $B0 = -1) and straight back to the title. Ported 2026-09-04:
  `IntroBuild()` at boot and on the RESULTS timeout, `TitleBuild()` on
  its Start.
- Dispatch jump tables (resolved): `80:88A1` (4 entries),
  `80:9FED` (17), `85:F789` (10), `85:F6E4` (6).

## Title module (bank $8F)

- `sub_0F9B91`: intro state machine, phase counter `$051A` 5→0, timer
  `$051C`, kernel yield `sub_0584A5` = wait-a-frame. Read in full,
  see "The intro" below (SOLVED 2026-09-04).
- `sub_0F9EE3` opens with the **character cards** when entered with
  `$B0` = 0, see "The opening" below (SOLVED 2026-09-04). Two title
  tables that used to be found by content are read from their code
  since: the four text colours (`sub_0F8130`, 8F:8173..8186, copies
  `$8D:F3F7` into the shadow at `$0652` = CGRAM 28..31) and the
  ground-shadow ovals (`sub_0F84B8` composes `$8F:9E1D` at (32, 168)
  and (192, 168) from OAM slot 32, 8F:A2B8..A2E7).
- Title frame loop tail `8F:A4F7`: **`INC $036A` / `DEC $0364` every
  frame** — starfield scrolls +1 H (content left), -1 V (content
  down); free-running 16-bit, hardware wraps the 32x32 map at 256px.
  Confirms the measured (-1,+1)px/frame exactly.
- Star twinkle (`8F:A4BA..A4F3`): every 16 frames ($04D2 & $0F == 0)
  the WHOLE 32x32 star map is rebuilt into the $7F:B000 shadow via
  `sub_0F82A7` (B4 bias +$1000 = palette base 4) from one of two raw
  ROM pages, `$8A:E0A2` (page A) / `+$800` (page B), alternating —
  page B first from the counter reset. Page A == the BSNES VRAM
  capture word-for-word (US file 0x560A2, JP 0x5609F); page B differs
  in 112 words (star orientations flip). Both extracted at build time
  and animated in the port.
- BG1 (logo layer) vertical shadow `$0362` is set to `#$FFC8` (-56).
- PUSH START blink (`8F:A3D2..A419`): counter `$04D4`; when its low
  byte hits 0, alternate drawing "PUSH START" (`$8F:9EAB`) and ten
  spaces (`$8F:9EB6`) via `sub_0F8337`, reloading 30 — **30 frames
  each half, blank first** (supersedes the measured 28/32).
- **The power-on hold** (`$0B60`, `$04E0`; ported as `title_hold`).
  `sub_0FB085` sets `$0B60` to -1 when the WRAM check `sub_0FAF7C` fails,
  which it does at power-on (8F:B08C). The first title then runs one tick
  (8F:A359 goes straight to `loc_0FA3CD`) and 8F:A374..A37E jumps past the
  input test, the `$04DE` step and the blink until `$04E0`, $5A from
  8F:A30E, reaches zero; 8F:A381 clears the flag. The characters still
  move. `lua/fx93_vs_sounds.lua`, with Start pressed throughout:
  the hold ends 91 frames in and Start is first honoured on the next.
- Attract/timeout: `$04DE` counts down each title frame; at 0 the
  title returns (RTL at `8F:A3BF`) — attract entry. At `#$023A`
  remaining the music is stopped. Start/A/B on pad 1 or 2 (`$0104` /
  `$010A` & `#$9080`) plays SFX 9 and exits with `$051A`=-1
  (started), `$051C`=-1 if pad 2.
- **Character animation** (`8F:A41C..A46C`): two OAM channels play
  8-byte records {dur, composition ptr, x, y} from tables at
  `$8F:9DB1` (right/blue, OAM base 0) and `$8F:9DCB` (left/green,
  OAM base 8); dur=0 terminates → loop. Compositions (`sub_0F84B8`)
  are 4-byte {dx, dy, OBJ tile|attr} entries, $FFFF-terminated,
  $FFFF at +2 = hide-slot filler (which still consumes an OAM slot,
  `8F:8505..8508`). OAM shadow low table `$0112`, high bits `$0312`;
  pieces land in consecutive slots from `$B6`, anchor `$B0`/`$B2`,
  tile|attr bias `$B4`. **A piece's size is not in the composition**:
  `sub_0F84B8` writes only the x-high bit of the high table
  (`8F:8540..854D`), so 8x8 vs 16x16 is whatever that table already
  held. `sub_0F80A6` bulk-fills it from `$B0` (`8F:80FB..8109`) and
  every bank-$8F caller passes `$AAAA`, all 16x16 -- OBSEL is `$03`
  (`8F:803A`), so the size select is 0 and set = 16x16, clear = 8x8.
  The mini-Bub cursor screens then override the first two bytes with
  `LDA #$0202 / STA $0312`, making **slot 0 16x16 and slots 1-3 8x8**
  (`8F:9A95` in the `sub_0F9904` the menu calls at `8F:A4AE`, and
  again at `8F:B1A9`, `8F:DACE`, `8F:E068`). The cursor draws with
  `$B6` = 0 (`8F:A6E6`, `8F:BACB`), so its body piece is the 16x16
  and the head-top piece the 8x8 -- drawing that second piece 16x16
  pulls in three unrelated sheet tiles and was the garbled cursor.
  Blue: 3 idle poses (tiles 32/40/64, pal row 2), 16 frames each.
  Green: rest (tiles 72+, pal row 1) 16 frames, then a hop with
  durations 1,2,4,6,8,6,4,2,1 — ascent pose = 6 pieces (tiles
  96-106), descent = 4 (108,110,128,130). US y-curve
  144,136,128,120,114,112 up / 116,120,128,128 down; JP descent
  differs: 128,132,136,140. JP tables at file 0x79CBC/0x79CD6.

## Menu / post-title flow

- Main task after the title returns: B0=0 (timeout) → attract; B0≠0
  (Start/A/B) → `loc_0081B6` → menu `sub_0FA56C` (bank 8F US; same
  module layout JP). Menu returns B0 = selection, B2 = pad-2 flag,
  B4 = start round; dispatch: B0=0 → 1P (`$0822`=0/2 = player index,
  `$0824`=0), B0=1 → VS (`$0824`=2, after `sub_0FE860`), B0=2 →
  CHALLENGE (`$0A46/$0A48`=5). `$0824` = versus flag; `$0822` =
  active player *2.
- **The menu's text is a line up, and was the "pixel short" bug**
  (SOLVED). The glyph chars are not the problem: decoded, all 400 of
  them use pixel value 1 and nothing else (no rim, no second colour),
  so the letters really are one-pixel strokes. What the original does
  is put them a line higher. The text is BG3; the bank-8F video init
  at **`8F:8030`** ends `STZ $0368 / $0362 / $036A / $0364 / $036C /
  $0366` (all three scroll shadows zeroed, TM = $17 = BG1+BG2+BG3+OBJ),
  and the NMI writer at **`85:837C`** takes `LDA $0362 : DEC` into BG1
  VOFS and `LDA $0364 : DEC` into BG2 VOFS but writes `$0366` to BG3
  VOFS **with no `DEC`**. So BG1/BG2 sit at VOFS -1 (no shift) and BG3
  at VOFS 0 = one line up -- the same split that made the title's logo
  right and its copyright text a line low.
  - Measured three ways against `menu_us_p0.png`: the ROM's own text
    blocks rendered from the glyph stream match the capture's white
    pixels exactly at dy = -1 (877 of 877, nothing left over); the
    checkerboard matches at dy = 0 (0.976 colour purity against 0.809
    either side) and so does the capsule (301 of 301); and cutting the
    capture into 8x8 cells at `row * 8 - 1` makes every text cell a
    verbatim font glyph, which at `row * 8` almost none of them are.
    The last test also reads dy = -1 on `menu_us_p1/p2/opt/pw` and on
    `ow_ctrl.png` (206 of 206 cells, the screen having no capsule).
  - Port: the three `pb_mn_glyphs` loops in `MenuFrame`/`OptionFrame`/
    `ControllerFrame` and `PwChar` draw at `row * 8 - 1`; the capsule,
    the boxes and the checkerboard do not. The RESULTS screen already
    had it (`RS_ENTER` 223 against blocks whose `row * 8 - at` is 224),
    and so did the handicap and tally screens. Verified in LoopyMSE
    against the SNES captures: MODES 1178 white pixels and CONTROLLER
    SELECT 2758, both **zero** differing; OPTION 2309, zero; the
    password screen 2409 with eight left over, which is the current
    slot's marker caught on the other half of its 30-frame blink.
- Menu data (all ROM; offsets in extract_pb.py MENU): pages via six
  geometry tables (+`pagelists`, text blocks in bank $89 at
  `textbase`+off as w×h map-word blocks, bias +$2000 at draw into the
  $7E:2000 BG3 shadow); glyphs = [u16 count][codec] 2bpp stream at
  VRAM char 1+; checkerboard = 2 chars + code-generated 4×4-word map
  repeat; capsule = bank-$8E map blocks (char bias +0x10, chars: 0x10
  blank, 0x11/0x12 checker, 0x13+ from the $8E:8000 stream) drawn to
  the $7F:B000 BG2 shadow at per-item dest offsets; cursor = mini-Bub
  comps (sub_0F84B8 format, +$3030 bias → OBJ misc-sheet chars, pal
  row 0; pad-2 bias +$400 = blue row 1) + idle-blink script at
  `$8F:8671` (both ROMs), default comp `$8F:8A47`.
- Cursor input: Up/Down/Select (mask $2C00) with wrap over
  `$0520` items; move SFX 9/param $B; select = A/B/Start ($9080),
  SFX 9/$C, 30-frame pause. CHALLENGE RECORD = separate endless mode
  (flower theme, BUBBLE counter HUD) — ported 2026-09-04, see
  "CHALLENGE RECORD" below.
- **OPTION** (SOLVED and ported: `OptionBuild`, `OptIndex`/`OptCommit`,
  the settings held as `$0B3E`/`$0B40`/`$0B42` in lp_main.c, anchors
  `PB_MN_OPT_*` from the literals at 8F:A8E0 / A937..A974). The 80:81B6 dispatch never sees
  selection 3 -- `loc_00828F` is a bare `JMP loc_008019` -- because
  `sub_0FA56C` runs the screen itself and only returns for the three
  play modes. It is a fourth page with its own geometry pair at
  `$8F:A7F3`, indexed by `$052A` (0 = OPTION, 1 = CONTROLLER SELECT):
  `$052C` = 5/2, `$052E` = `$A811`/0, `$0530`+`$0532` = 5/6 items,
  `$0536` = `$A807`/0, `$0534` = `$A81B`/0. Cursor is `$04D8`.
  - Five items: LEVELS, LEVELS OF COMPUTER, 1P VS 2P, CONTROLLER
    SELECT, END. The first three edit `$0538`, `$053A`, `$053C` --
    `$0538 + cursor*2` -- with Left (`$04E0 & $0200`) wrapping down
    and Right/A/B (`& $8180`) wrapping up, against per-item value
    counts at **`$8F:A825` = {3, 3, 4}**; SFX 9 / param $B on each
    change (8F:AB29..AB88).
    | item | word | values |
    |---|---|---|
    | LEVELS | `$0538` | 0 EASY, 1 NORMAL (default), 2 DIFFICULT |
    | LEVELS OF COMPUTER | `$053A` | 0 WEAK, 1 NORMAL (default), 2 STRONG |
    | 1P VS 2P | `$053C` | 0..3 = ONE/THREE (default)/FIVE/SEVEN-GAME MATCHES |
  - **`sub_0FA87B` commits them** into the words the game actually
    reads: `$0B3E = 5 - $0538`, decremented again when that comes out
    below 4 (so EASY 5, NORMAL 4, DIFFICULT **2**); `$0B40 = $053A`;
    `$0B42 = $053C * 2 + 1` (1/3/5/7). `sub_0FAE47` reads them back
    the same way when the screen opens, so the screen has no state of
    its own between visits.
  - What each one drives: **`$0B3E`** is added to the level's own
    cadence at `80:AB3C` -- `$08D2 = $08B2 + $0B3E`, the
    shots-until-compress -- and picks the completion bonus tier in
    `sub_0C8000` (already ported as `pb_score_complete`). **`$0B40`**
    indexes the versus attack-gauge debit table at `$80:AC34`
    (`sub_00AB57`: `X = $0B40 * 4 + side`). **`$0B42`** is the versus
    match length at 80:B9BF/B9DB and 80:EFAB.
  - Select (`& $9080`) leaves with `$B4` = 0 for END, 1 for CONTROLLER
    SELECT and 2 for anything else, committing through `sub_0FA87B`
    in the last case (8F:AB89..ABA4).
  - **CONTROLLER SELECT** (SOLVED; port: `ControllerFrame`,
    `CtlCompile`) is the same screen with `$052A` = 1. Its own state is
    `$0B26..`: six rows a player, P1 then P2, booting from `$8F:A845` =
    {1, 2, 5, 5, 0, 0} twice. Per-row value counts are a table of their
    own at `$8F:A82F` -- ten bytes past the option page's `$8F:A825` --
    = {3, 4, 6, 6, 6, 6}, and they agree exactly with the variant
    counts the line entries carry. Row 0 is the d-pad (0 NO USE,
    1 MOVE FAST, 2 MOVE SLOW) and row 1 the shoulders, which have a
    fourth setting the d-pad does not: 3 puts BOTH of them in the fire
    word (8F:ADC1). Rows 2-5 are the face buttons, 0 = NO USE and 1-5
    an index into `$8F:A85D` = {2, 0, 0xA, 8, 0xC}, the byte offset of
    the layout word the button ORs into.
    - `sub_0FAD39` compiles that into the seven words at `$0B0A..` (P1)
      and `$0B18..` (P2) that `80:C579` copies to `$0ADE`-`$0AEA`:
      right, left, toward the centre, away, fine right, fine left,
      fire. MOVE FAST puts all four d-pad bits in the held slots and
      MOVE SLOW puts right/left in the fine ones; the shoulder masks
      are `$8F:A86F` and the face buttons' `$8F:A873` = {A $80,
      B $8000, Y $4000, X $40}.
    - Each pad walks its own column (`loc_0FABA8`): `$0530` stops for
      P1 and `$0532` for P2, both taken 6 down by the players' flags,
      so with one pad P1 gets the six rows plus END and P2 the six
      rows. There is no sprite cursor -- the selected row's label and
      value draw one BG palette group up (`$2400` against `$2000`,
      8F:A9F5).
    - The 2P column's avatar is a SECOND composition (`$04DE` =
      `$8F:8915`, against 1P's `$04E2` = `$8F:8A47`), not the default
      one in the pad-2 palette row. **Their anchors are literals in the
      screen's frame** (8F:A937..A974): 1P at (`$20`, `$10`) with bias
      `$3030` in slot 0, 2P at (`$B0`, `$10`) with `$3230` in slot 4 --
      the extractor reads them as `PB_MN_CTL_AV_*` (2026-09-04; the
      old note calling them measured is superseded, the numbers were
      right). Likewise the OPTION cursor's x is `LDA #0 : STA $B0` at
      8F:A8E0, not leftover state: `PB_MN_OPT_CURX` is read there.
    - **Port deviation (approved)**: the rows are the SNES pad's, and
      the Loopy has no Y or X. C and D stand in for them, so the two
      rows the original leaves on NO USE are the two buttons the Loopy
      adds. Since 2026-11-08 (user decision, docs/assets.md
      "Additions") their icons read C and D, the screen keeps only the
      1P column, saved in SRAM, and the right half explains the fixed
      keys of 1P VS 2P.
  - **The text comes off the machinery the port already extracts.**
    `sub_0F9710($B0 = list, $B2 = line, $B6 = variant)` indexes
    `$8F:96E2` -- the same `pagelists` table `emit_menu` reads -- then
    the line entry, then `[entry + 2 + variant*2]` for a (w, h, src)
    block at `textbase + src`. The extractor's existing decode is that
    with variant 0 hardcoded (`w(s8f(item) + 2)`), and `pagelists` has
    at least twelve entries where only 0-2 are used today. The option
    screen's value labels are list `$052A + 3` (3 for OPTION, 4 for
    CONTROLLER SELECT), line = the item, variant = the value -- so
    LEVELS' three words are three variants of one line, not three
    lines. Per-item geometry: capsule dests from `$0536`, capsule spec
    per item from `$052E` (`$8F:A811` = {0,0,0,0,1}: END gets the
    short capsule), cursor Y from `$0534`.
  - `sub_0FAD39` is CONTROLLER SELECT's commit: it zeroes `$0B0A..`
    (P1) and `$0B18..` (P2), seven words each, then walks the seven
    rows' per-player assignments at `$0B26`/`$0B28` and ORs in mask
    constants from `$8F:A867..`.
  - Captured with `lua/fx67_option.lua` (the entry) and
    `fx68_optwalk.lua` (every item walked, WRAM dumped either side of
    each change, which is how the three words were found).
- Attract rotation (`loc_008024..8196`): after every title timeout,
  demo 1 (its OWN field -- the level record at the table base, which
  `sub_00D813` multiplies index 0 for at 80:D82B..D83F; round 1's is
  two records on, the cage's between -- `$0A70`=$FFFF) always plays, then one of demos 2-5
  by `$0A6C`&3: #2 round 1 VERSUS (`$0824`=2, 1200 frames), #3 round
  19, #4 round 17, #5 round 12 (900 frames each). `$0A6E` = demo
  script id; `$0A72` = Start-pressed-during-demo (Start bit only).
  **After the rotation demo the original does not return to the
  title**: `loc_008196` runs RESULTS (`sub_0FF331`) and then, unless
  Start was pressed on it, `JMP loc_008004` = the intro module
  `sub_0F9B91` (the Taito mark) before the title. The port does the
  same since 2026-09-04 (`RsFrame` returns 2 on the button, 1 on the
  timeout; only the latter runs `IntroBuild()`).
- **Demo 1 never compresses.** `sub_00A426`'s first gate is
  `LDA $0A6E : DEC : BNE loc_00A43B` (80:A432), so with `$0A6E` == 1 --
  demo 1, the round-1 replay every title timeout plays -- it jumps to
  loc_00A4C9 past the `DEC $08D2` countdown and the ceiling stays where
  it started for the whole demo. `$0A6E` is 0 in play (`STZ` at
  80:81B6) and 2-5 in the other demos, all of which compress normally.
  The second gate on the same instruction path is `$0AAA`, the boss
  round (docs/boss.md). Port: `no_compress` in `pb_game_t`, set by the
  attract's demo-1 start; A/B-captured, the ceiling had been coming
  down about a third of the way through the demo.
- **Demo COLOURS are scripted too** (found 2026-09-04): every deal the
  round makes (80:9E63, 80:9E72 at round start, 80:A61E at the reload)
  passes its colour through `sub_05EE5A`, which with a demo id in
  `$0A6E` jumps to `loc_0C823A` and returns the next word of a
  per-player list instead -- `$0A7A`/`$0A7C`, set at round start by
  `sub_0C821C` (80:B8ED) from the `{p1, p2}` pointer table at
  **`$8C:888A`** indexed by `(id - 1) * 4`. A negative word ends a list
  and the word before it holds from then on. Demo 1's is 4 3 4 2 7 2 3
  4 5 6 1 8 7 2 3 4 5 6 1 8; demos 2-5 share nested tails ending in
  `$8B08`. Without this the port's demos dealt from the RNG and could
  desync from their recorded inputs. Port: `pb_demo_colours` +
  `pb_demos[].coff/cn` (emit_demo, table address read off sub_0C821C),
  `pb_game_demo_colours()`.
- **Demo input replay** (`sub_05EE6F` demo 1 / `loc_0C818C` demos
  2-5): scripts of [u16 frames][u16 pad word] runs; frame count with
  bit15 set ends the script (last input then holds); `$0A7E` init =
  60-frame neutral lead-in for demo 1 only; demos 2-5 start at once, since
  `$0A88` is 0 (85:EACF, 8C:81A1). Demo 1 script at `$8C:80DA` (US; JP
  `$8C:F15C`); demos 2-5 via a {p1,p2} pointer table at `$8C:830E`
  (US; JP `$8C:F390`) — the VS demo (#2) has two distinct scripts,
  the 1P demos alias p2=p1. Replayed input lands in the per-player
  regs `$0828` (held) / `$082A` (computed edges, real Start
  preserved). `$0A86`=2 is a leftover RAM demo RECORDER (writes to
  $0C00/$0D00). Title duration `$04DE` = #$0258 (600 frames), set at
  `8F:A308`.

## Themes (loader at 80:CA72 US / 80:C9E?? JP)

- Round group: rounds 1-8 → 0, then one per 7 rounds; theme id (1-based)
  from the 14-word table (US 0x45D7, JP 0x4541): 1,5,3,4,9,6,8,13,10,
  12,11,15,7,2. Theme 14 = boss palace. 15 themes, 16-entry tables.
- **Each 6-byte entry is TWO packed long pointers**, not one with a
  stride: 80:CAB2 forms the index as `($0824 >> 1) OR $0824` plus
  `theme * 6`, so versus mode reads three bytes further along and gets
  its own build of every asset below (docs/vs.md). Two frames, nine
  ceilings and one backdrop cover all fifteen themes.
- Per-theme 6-byte-stride packed long-ptr tables (US file offsets;
  JP shifted, same data): 0x45F5 frame chars cluster start, 0x4655
  frame palette (raw; T1 = the known 0x3088B), 0x46B5 the frame block,
  0x47D5 the pillar chars, 0x4895 the pillar words, 0x4715 the ceiling
  strip chars (all four read by the extractor's `FRAME_TABLES` /
  `CEIL_TABLES`; the loader's own reads are itemised under "Theme
  loader" below), 0x4775 "extra" → $08DA/$08DC = the CEILING strip
  block (two 12x2 map strips, char bias +0x89, picked by $08DE;
  consumed by sub_00D0CB),
  0x48F5 backdrop chars ([u16 count][codec]), 0x4955 backdrop pals
  (raw, 4 colours/group), 0x49B5 backdrop map (raw 32x**32** words,
  char rel+1, 0=hole; the port keeps the 28 that show unscrolled).
  **0x4835 is dead** (Phase 5, D7): 48 raw CGRAM words that
  `sub_00CD5B` copies to entries 0-47 *first* and then overwrites
  whole -- `$C955` over 0-31, `$C655` over 32-63 -- in the same
  routine, so nothing of it ever reaches the screen. **Per-theme flag
  BYTES at 0x4A15** (30 of them: index `2 * theme + vs`, read as a
  word at 80:CA96 but only the low byte used): bit 4 → `$08D8` =
  $4000, the pillar h-flip, and bits 0-1 → `$08D6`, the backdrop's
  animation select read by `sub_00D223` every in-play frame (0 for
  most themes; 1 for themes 2 and 3 in 1P; 2 for theme 13 in 1P; VS
  always 0) -- decoded under "Backdrop animation" below.
- Static frame builders: sub_00CF56 (+entry loc_00D038) write the
  ceiling-junction strips from a FIXED table at $83:9002 (bias
  $0C03/$4C03) at per-mode column offsets; the frame arrangement
  differs per theme in three regions (top marquee, inner pillar edge
  columns, base rows) — all of it read since from `sub_00CDBE`'s block
  and the pillar words ("Frame block" below): the port bakes every
  theme's own frame (`FrameBake` over `pb_fr_row3`/`pb_fr_pillar`/
  `pb_fr_bottom`), the theme-1-everywhere deviation this note once
  recorded is gone.

## In-play overlays (round card, messages, VS characters)

- VS opponent characters: 11 packed {codec block, 16-colour palette}
  pairs in bank $84, table at $85:BEB1 (6-byte packed long-ptr
  pairs); loader sub_05BEF3 keys on $08FE/$0900 (per-player character
  id), uploads via $7E:8000 to VRAM word $7800 = OBJ chars, palette
  into the CGRAM shadow at $07BA (P1) / $07DA (P2) = OBJ rows 5 and 6,
  the two crew rows 80:C1B0 fills from $82:D39F and $83:FBDE. ($0902 /
  $0904 = 0x3A00/0x3C00 are the HURRY banner's attrs, not the crew's,
  and sub_05BEF3 moves the character player's off the row it just
  overwrote.) **These are the LAUNCHER crew, not the character card**:
  `$08FE,Y` comes from `$85:F649[$0ABC]` (sub_05F654), and a character
  replaces the whole render, not just the scripts -- **$85:DDC0** holds
  its two record tables, **$85:DDE8** its four scripts, **$85:DE38** its
  win/lose pair, sub_00E33E defers to loc_05BFAE and sub_00E3DC to
  loc_05C0E6. See docs/vs.md "The computer's launcher crew" for all of
  it, and for the versus-P2 mirroring both crews take. The card itself
  is a bank-$8F screen -- see docs/vs.md. sub_05BE50 = number → tens
  lookup at $85:BE7D.
- Sprite message system: sub at 80:EC?? + blitter sub_00ECE4 writes
  OAM shadow ($0112/$0114) pieces {x|y word, tile|attr word} from
  tables at $80:ED5F (message strips, 8 bytes/id, id in $0944),
  $80:ED7F / $80:EDEF (digit pieces, value in $0950 — the round
  number), attr from $0902/$0904 (pal 6/7 + priority), full X-mirror
  path for the VS right side (EOR $FF / offset $DE / OAM attr ^
  $4000).
- BG2 panel system (SOLVED): builder `sub_00F15A` composites blocks
  from `$82:8F2F` (+ptr, bias +$3C6F → 2bpp chars 0x70+ from the
  chained `$82:8BB5` stream) over a copy of the `$7F:E000` backdrop
  shadow into `$7F:E800`, then queues a partial VRAM upload
  ($09B0-$09B6). Geometry `$80:EED1` (US; JP 0x6E2C): {rows, width,
  byte-ptr} per id — 0 ROUND, 1 FINAL ROUND (**versus only**: it is
  `$BC`, which `sub_00EF83` sets solely in its `$0824 != 0` arm, for the
  last game of a match — a 1P round card is panel 0 plus the number at
  round 100 as much as round 1, and `post99_o01.png` shows it), 2 ROUND
  CLEAR, 3-5
  SEC/PTS, 6-7 (a pair sharing one pointer), 8-10 PTS rows, 11 READY,
  12 GO, and **13-16 the four game-completion banners** (7 rows x 28,
  pointers 0x0614 / 0x079C / 0x0924 / 0x0AAC, exactly 7*28*2 apart),
  one per bonus tier — `sub_0C8000` passes `0x0D + tier`. Entry 17 is
  not a record, so the table is 17 entries; big digits at the word at
  table+0x1E (BCD, `sub_00F1E6/F214`, 2x2 cells, right-to-left at
  +0x10A+(1-n)*2). 1P card at shadow 0x254 (r9,c10), CLEAR banner at
  0x2C8 (r11,c4), VS pair 0x244/0x264. In-play card palette (2bpp
  group 7) raw at `$82:9B63`; the title/menu group 7 at `$8D:F3F7`
  US / `$8D:F303` JP. **There is no GAME OVER panel** -- see below.
- **Clearing the round** (SOLVED; port: `PB_ROUND_*`/`PB_CLEAR_*` +
  `DrawBonusCard` in lp_main.c). Two clocks bracket a round:
  - **The intro**, `$098C` = 0xA0 at `80:BB8C`, counted down a frame at
    a time. The ROUND card goes up as it passes 0x78 (`80:BBC2`), so
    the field shows bare for 40 frames and the card holds for the next
    120; sound ids 0x0F and 0x10 fire at those two points. The round
    clock `$0842`/`$0844` only starts once it reaches zero.
  - **The clear sequence**, `$098E`, counted *up* from the frame the
    bubble count `$08A2` hits zero -- with one gate first: `$0990`
    takes 1, the field scrolls away (`80:D26F..D28C`, the BG scroll at
    `$7FD184`/`$86`/`$88`), and only when that lands does `$0990` go
    negative and let `$098E` run. Then: **60** = the ROUND CLEAR banner
    (`sub_00F052`, panel id 2 at shadow 0x2C8), **180** = the SEC/PTS
    bonus card (`sub_00F096`) and the score add, **300** = done
    (`$098E` = 0x8000). With `$0AAA` set it instead runs to 490, with
    the game-completion bonus at 300 and `INC $0A98` at 420.
  - **The bonus card** picks its panel by digit count. The seconds pick
    ids 3/4/5 (one, two or three digits) drawn at shadow 0x24E, with
    the digits at 0x298 - 2*(n-1) -- a field that widens both ways
    about a fixed centre, which is why the "SEC" label moves right as
    it grows. The bonus picks ids 8/9/10 (five, four or three digits),
    which are the card's own bottom three rows redrawn at 0x34E, with
    the digits at 0x354 - 2*(n-3) and, when there are five, the
    ten-thousands digit alone at 0x350 (`sub_00F214`). Because
    `sub_00F15A` refreshes the backdrop under every row it touches when
    `$BE` is 0, putting the 7-row card up at row 9 wipes the ROUND
    CLEAR banner at row 11 with it.
  - Verified against the SNES (`lua/fx24_clearcard.lua`, which
    empties `$08A2` and follows `$098E`): the score moves by exactly
    0x5000 BCD on the frame `$098E` reads 180 with `$0844` forced to
    47, matching `pb_score_time`. The rendered card matches
    `lua/out/cardw_t1_020.png` (1 digit + 5 digits) and
    `clear_185.png` (2 + 4) to the pixel apart from the seconds glyphs
    themselves and the four transparent corners.
  - The SNES shows the aim-tracer dots *over* the card: the dots are
    OBJ and the card is BG2. FIXED -- the port's `DrawGameSprites`
    (tracer, pointer, crew, hatch, the two ball sprites) now runs after
    the panels, where the original's OAM sits. Confirmed on consecutive
    frames of the intro (`lua/fx31_tracercard.lua`): the dots blink
    on the card with the trail's frame-parity dither, which is why the
    fx23 card shots, one frame each, had shown none.

- **Game completion** (the clear timeline's round-100 tail; SOLVED and
  ported for everything up to the ending scene itself).
  - The clear clock `$098E` counts up once the field is empty
    (80:BC52..BCCD) and every round shares its first two arms: the ROUND
    CLEAR banner at **60** (`sub_00F052`) and the SEC/PTS card, with the
    time bonus, at **180** (`sub_00F096`). An ordinary round then ends at
    **300**. **Round 100 keeps counting** -- 80:BC9F gates the rest on
    `$0AAA`, the boss flag:
    - **300**: `sub_0C8000`. It picks a tier from the difficulty `$0B3E`
      (5 -> 2, 4 -> 1, 2 -> 0, else 3) and forces tier 3 if `$09F8`, the
      continue count, is nonzero; then draws **panel 0x0D + tier** at BG2
      shadow **0x244** (row 9, col 2) and pays `$8C:8062[tier]` as the
      HIGH word of a BCD long -- 50,000,000 / 10,000,000 / 1,000,000 /
      500,000. The four panels each spell out their own number, so the
      tier picks the award and the sign for it together.
    - **420**: `INC $0A98`, which arms `sub_0C89D1` (reached each frame
      through `sub_05F0EF`). That routine walks the whole 256-entry CGRAM
      shadow `$061A` a step at a time: while `$0A98` is 1..0x20 it adds 1
      to every channel, saturating at 31; while 0x21..0x40 it subtracts
      1, flooring at 0; past 0x40 it stops, INCing `$0A98` itself each
      pass. So the screen flashes to white over 32 frames -- from any
      starting colour, since 32 saturating steps take every channel to 31
      -- and then fades to black over 32 more.
    - **490**: `$098E = 0x8000`, which 80:BD66 turns into the round exit
      code `$0838 = 0x8000`. 80:B96E sees it, INCs the round past 100 and
      jumps to 80:BA51 -> **`sub_0FBDFA`, the ending scene**.
  - `sub_0FBDFA` is the ending scene. **All nine stages are ported**
    (`EdBuild`/`EdFrame` in lp_main.c over `src/pb_ending.h`). Stage 1
    is the slowest thing in the port -- its starfield is 241 live map
    cells on top of everything else, and it runs at about a third of
    the frame rate the other scenes manage.
    It loads about 28KB of VRAM of its own and then runs a
    nine-stage loop on `$04D4`: `sub_0FD8E4`, `sub_0FD4D8`, then
    `sub_0FC52F` every frame alongside `sub_0FC682` (called with 0, 1, 2
    and 3), `sub_0FCDD1`, `sub_0FE00D` and `sub_0FE3AB`. **`$0B04 < 4`
    takes a short-form branch** at 8F:C0BD instead -- so how many credits
    you finished with decides which ending you get, and at 8F:C0BD the
    "had credits" flag `$0B06` decides again between the two short
    ones (the third arm, below).
    - **The short form is ported** (`EdShortFrame`; `SCENE=edshort`
      boots it, `FROM=` skipping into it). It is not, as this file used
      to say, "one still picture": **nothing is drawn at all** for its
      first stretch. `loc_0FC0BD` queues sound 0x25 through the sound
      ring `sub_05B8BB`, copies the roll's twelve palette words
      ($8D:F3FF, CGRAM 20..31) with `sub_0F81E4` -- **which is the
      CGRAM shadow loader, not a screen upload** -- and then waits
      **0x334 frames** on a field the prologue never painted and the
      boss's own white-out fade (`sub_0C89D1`) left with every CGRAM
      entry at zero. It then runs `sub_0FC52F` and nothing else for
      **0x1464 frames**, so the roll plays over black. `loc_0FC120`
      closes it: brightness to 0 for one frame while `sub_0F999B` and
      `sub_0F9849` load the menu-style screen, then **one page-list
      block** (`sub_0F9710`, list 0x0B item 0, bias 0x2000, variant
      `$0B72` -- written once, as 0, with the password screen's
      defaults at 8F:B0F3) held **0x258 frames**: *TRY TO CLEAR WITH
      LESS CREDIT NEXT TIME.* Both arms then RTL into `sub_0FF331`,
      the RESULTS screen.
    - **The Japanese build has no short form.** 8F:BFE3 goes straight
      from `$0372 = 1` into the dispatcher with no credit test at all,
      its `loc_0FC04F` is a bare RTL, and no page list carries the
      message. So this is a genuine build difference, like the missing
      computer gauge tables -- `PB_ED_SHORT` is 0 for the JP build and every
      ending there is the long one.
    - **The third arm is the usual one** (Phase 5, B4; ported as
      `ed.mid_form`, `SCENE=edmid` boots it). `$0B06` nonzero at
      8F:C0BD plays stages 0 and 1 (`loc_0FC0F6`: wait, `sub_0FC155`'s
      cues, then `sub_0FD8E4` / `sub_0FD4D8` by `$04D4`) and joins
      `loc_0FC111` -- the short form's roll and message. And `$0B06`
      is not a password-only flag: the **reset clears it** (85:8028
      zeroes `$0000..$0B08`; 8F:B0F9 is only the cold-boot option
      reset doing the same), **the mode menu sets it to 1 the moment
      1P PLAY or VS PLAY is picked** off the top page (8F:A6DE, the
      `$051A == 0` arm of the confirm at 8F:A6CF..A6E7), and the
      password decoder sets it from its credit nibble (8F:90EC..90F7).
      `lua/fx75_credflag.lua` logs it 0 at power-on and on the
      menu, 1 from page 1 onward and through play. So a game started
      from the menu and continued down below four credits gets stages
      0 and 1 and then the roll, and **the blank short form is what a
      password carrying no credits gets** (nibble 0, which also leaves
      `$0B06` clear). `lua/fx77_edmid.lua` ran the arm from
      post99.State with `$0B04` = 0, `$0B06` = 1: stage 0 from frame
      720, stage 1 from 1332, the roll from 3254 with `$0366` carrying
      on at 1920 and the 220-frame opening delay counting down from
      there, RESULTS by 9600 -- the long form's first two stages
      followed by the short form's tail, frame for frame.
    - **Stage lengths** (each ends by zeroing `$04D2` and INCing
      `$04D4`): 600, 1920, **840**, 900, **840**, **840**, 960, **840**,
      1200 -- 8940 frames, about two and a half minutes. The four 840s
      are `sub_0FC682`; the other five are bespoke animated scenes, each
      with its own init and per-frame body. **Confirmed live**
      (`lua/fx39_ending.lua`, which forces the boss's landing from
      `post99.State` and then logs `$04D4`/`$04D2` and the roll's own
      variables for 10,600 frames): the transitions land at 600, 1920,
      841, 901, 841, 841, 962, 841, 1201 frames apart.
    - **The VRAM it loads** (every DMA's destination is a word address;
      BG1/BG2 char base is 0, BG3's is 0x4000 and OBJ's is 0x6000):
      `$8A:8000` -> 791 4bpp tiles at word 0x10, i.e. **BG tiles
      1..791**, which is what the page maps index; `$83:89A2` (the base
      wheel) at 0x3180 = tiles 792..842; `$8D:F59C` at 0x3800 = tiles
      896..945; `$86:B38D` at 0x4008 = **BG3 tiles 1..22**; `$8D:DA5C`,
      `$82:A634` and `$84:8A31` into OBJ space at 0x6000/0x7000/0x7400/
      0x7900/0x7A00. Nothing overlaps: the two later BG loads sit above
      the 791.
    - **Scroll variables** (85:837C..83CF): `$0368`/`$0362` are BG1
      H/V, `$036A`/`$0364` BG2 H/V, `$036C`/`$0366` BG3 H/V. Only the
      BG1 and BG2 vertical writes are DEC'd, so the "screen line y shows
      BG line y + VOFS + 1" rule is compensated for those two and **not
      for BG3** -- a credit row therefore sits one line higher than its
      map row alone would put it.
    - **Stage 0 is solved** (`sub_0FD8E4`, 600 frames): Bub and Bob
      drift down through a field of bubbles and land on grass.
      `sub_0FD616` loads it -- BG3's 32x32 bubble map from `$86:B4CA`
      over 22 2bpp chars from `$86:B38D`, a 32x2 BG1 strip of grass from
      `$8A:D58E` at VRAM word 0x5340 (map row 26) with attr 0x0800, and
      CGRAM: 0..23 blacked, 32..47 from `$8A:DE70`, and OBJ rows from
      `$83:FBBE`, `$83:FBDE` and `$8D:EDA3`.
      - Per frame `sub_0FD7B8` draws the pair from the four-entry list
        table `$8F:874D` at x 0x54 and 0x7C, `sub_0FD82B` draws the
        landing puff from `$8F:8755` at x 0x5C/0x74/0x7C/0x94 y 0xC8,
        and `$0366` advances **four pixels a frame**.
      - **The picture pairs the sprites before their step with the
        layers after theirs.** Both routines write the OAM shadow from
        `$04DC`/`$04DE`/`$04E2` and step them after, but `$0362`
        (8F:D977) and `$0366` (8F:D97D, also on the load frame through
        8F:D8EC) are stepped after the drawing and reach the PPU in the
        following NMI (BG1VOFS = `$0362` - 1 at 85:838A, BG3VOFS =
        `$0366` at 85:83C4). The port drew the field with the scroll
        before its step, which put the pair a pixel low against it.
        Lower OAM slots go on top: the puffs are slots 0..3 and the
        second and third overlap, so slot 1's unflipped puff (base
        0x3400) covers slot 2's flipped one (0x7400). Bub (slot 0x20)
        is over Bob (0x24).
      - Frame comparison (`fx106_ending.lua`, `PB_DIVAT=0 PB_DIV=65534`,
        every frame sampled): every port shot of the stage matches a
        frame of the original exactly. `$0334` counts vblanks, the load
        frame's lag frame included, so it is set to -2 where the Lua
        first sees tick 0 to run in step with the port's `ed.div`
        (0 and -1 leave the pair's tumble and the fade a frame or two
        out; -2 matches throughout). Its phase at the start of the
        ending is whatever the play left it, so this is the test's
        alignment, not something to port.
      - **`$04DC` is the pair's y and it is used as a BYTE**: it starts
        at -32 (so they are below the screen), runs up to 0x1A8 and
        stops, which passes them down the screen once through the 255/0
        wrap and settles them at 0x1A8 & 0xFF = 168. The bubble palette
        fades up while `$04D2` < 0x80 and back down while `$04DC` is
        0x128..0x1A7, both a step every fourth frame; the grass scroll
        `$0362` counts up from -16 every other frame while `$04DC` is
        0x188..0x1A7, which lands the strip exactly on rows 26-27.
        Once `$04DC` reaches 0x1A8 that whole arm is skipped (8F:D94C's
        BPL), so the fade and the scroll both stop where they are.
      - **Sprite size comes from the OAM high table, which each scene
        seeds and nothing in the drawing path touches.** `sub_0F80A6`
        fills `$0312`.. with `$B0` (0xAAAA, all 16x16) and a scene then
        overwrites the bytes it cares about: stage 0's `sub_0FD616` ends
        with `$031A = 0x0202`, which is bytes 8 and 9 -- slots 32 and 36
        large, the six around them small, i.e. a character each plus
        their twinkles. (Measured, and confirmed unchanged across stage
        8 where the seed is `$0312 = 0x0202` / `$0314 = 0xAA8A`.)
        Records are `{x, y, tile|attr}` with the group's base ADDed to
        the word, so one list drawn with two bases is the same art in
        two palettes; a lower OAM slot draws on top, so a group paints
        back to front.
      - Verified: the port's landing frame is **0.027 mad** against
        `lua/out/ed0_1290.png` -- pixel-identical bar 5-to-8-bit
        rounding -- and the faded-up bubble field matches the SNES's own
        background and bubble colours (`lua/fx40_ed0oam.lua` dumps
        the OAM shadow, the high table and VRAM; the extractor's
        simulated VRAM matches the dump byte for byte across OBJ page 1).
    - **Stage 1 is solved** (`sub_0FD4D8`, 1920 frames): the treasure
      chest.
      - `sub_0FCF92` blits a 24x13 chest from `$8A:D31E` and one-shots
        it to BG1, where nothing scrolls it; `sub_0FD0A8` (tick 1) puts
        a 32x32 starfield from `$86:A294` on BG3 over 73 chars from
        `$86:9F3F`, which arrive **through the NMI's own DMA descriptor
        at `$0374..$0382` rather than a direct `sub_0F818F` call** --
        the extractor has to honour that queue to see them.
      - **The star book grows out of the chest and rides BG2 down into
        it.** `$0364`, BG2's vertical scroll, starts at 0xC8 and is
        DEC'd once every fourth frame until it reaches -6; every eighth
        decrement `$04F0` drops by 0x20 and one row of a 6x8 block from
        `$8A:D60E` is uploaded to BG2 at `0x5A00 + $04F0` from the
        shadow at the same offset. The first two steps copy empty rows,
        so the book fills in bottom-up over the eight that follow. The
        blit itself passes `$B6` nonzero, which is `sub_0F82A7`'s
        mirrored path -- each row is written backwards with its h-flip
        toggled.
      - Below it, two characters play scripted poses from `$8F:875D`
        and `$8F:87C9` until frame 0x180 and then walk cycles from
        `$8F:8831`/`$8F:8839` (or `$8F:8841` once past 0x440), and
        twenty sparkles from `$8F:CEF2` drift over the pile -- the
        first ten fall a pixel every fourth frame and are drawn then,
        the other ten hold still and are drawn every eighth.
      - **What the frame comparison found (2026-11-07,
        `fx106_ending.lua` with `$0334` aligned):**
        - The ending runs mode 1 with BG3's priority bit (`$2105` =
          0x09, 8F:801C) and not one star map word has bit 13, nor any
          chest word (base 0x0C00): **the stars are under the chest**.
          The port had them over it, so the constellation's tail lay on
          the coin pile.
        - The falling ten are written to the OAM only on `$0334 & 3`
          = 0 frames (8F:D478), the holding ten only on
          `($0334 + 1) & 7` = 0 frames (8F:D529); the OAM holds them in
          between (the shadow dumps of `$0112` agree). Each pose steps
          just before its write. A falling sparkle still above y -32 is
          passed over **pose and all** (8F:D48D..D493), so its pose
          only turns once it is in view.
        - Falling sparkle n is at slot 0x40 + 2n, and the high table
          makes 0x40..0x43 8x8 and the slots after 16x16: sparkles 0
          and 1 are small, the others big in both records (a 16x32
          cross). The extractor had sized them all by slot 0x40.
        - When `$0364` reaches 0xFFFB (8F:D44C..D476), falling
          sparkles 2..5 drop 16 lines and move to the list set 0x0C
          bytes on.
        - `$0364` (the book, BG2VOFS = `$0364` - 1 at 85:83A7) and
          `$0366` (the stars, 8F:D60F) are stepped in the frame and
          shown by the NMI after it, so the picture has them stepped.
        - The fades step on the scene's tick (`$04D2 & 3`, 8F:D582),
          not `$0334`.
        - **Every stage ends on one more frame than its length**: at
          tick == length the stage routine runs only an end routine,
          zeroes `$04D2` and steps `$04D4` (stage 0 8F:D8FD, 1 D4F7,
          the pages C68D, 3 CDDC, 6 E031, 8 E3C4), while the roll
          still steps (the dispatcher calls `sub_0FC52F` ahead of the
          stage from stage 2 on, 8F:C038) and `$0334` counts the frame.
          The port had no such frame, so each stage boundary put
          `$0334` a step further out of phase -- the book and the
          characters ran a frame behind the stars from the walk on.
          `EdStageEnd()` is that frame now.
        - The characters' script (`sub_0FD187`) runs on the build
          frames too (8F:D4E0, D4F1); the port started it a frame
          late. From tick 0x440 Bob walks `$8F:8841`'s lists at his
          own base 0x3200 (8F:D274..D29F), not Bub's 0x3000.
        - The holding sparkles are OAM priority 2 (base 0x2A00) and
          the book's rows go up at 0x3000 (8F:D3B9), BG2 with bit 13:
          the book covers them. The falling ones and the characters
          are priority 3.
        - **The wave is sixteen-bit arithmetic** (8F:D2E2..D333): the
          bounce off 0x10 turns the velocity to about -4090
          (`EOR #$0FFF`), and in the third state the head is stored
          while `head - 0x18` has bit 15 set, so it runs off through
          the wrap and stops at 0x802A; the letters use the low byte,
          so the word rests at y 0x2A. The port had that test the
          other way round, in int, and froze the word at y 14.
        - The OAM's y wraps at 256 on the SNES; the Loopy's is nine
          bits, so a sprite at 224..255 is handed the negative y.
        - With all of it, every port shot of stages 0 and 1 and of the
          mid form's roll as far as frame 5600 matches a frame of the
          original exactly, or within 3 pixels: on some frames a
          holding sparkle shows through one of the book's one-pixel
          holes where the original shows the book (not traced), and
          one frame has 22 pixels of the rightmost letter.
      - **CONGRATULATIONS is fifteen sprites on a shift register.**
        Once the scroll lands, `sub_0FD2C1` shifts `$051A`'s fifteen y
        values along every other frame and gives the head a new one:
        `$04DC` accumulates as a velocity and the head bounces through
        three states at y 0x60, 0x10 and 0x18. The letters are drawn at
        x 0xDA down to 22, fourteen pixels apart, each taking the y
        that has reached its place in the register -- so the word
        arrives as a wave.
      - Verified against `lua/fx43_ed1.lua`'s dumps and the SNES's
        own captures: the chest, the book's descent and the wave all
        land where the original puts them.
    - **Stage 3 is solved** (`sub_0FCDD1`, 900 frames): the bubble
      machine under the stars.
      - **The whole scene is masked to one band by an HDMA window.**
        `sub_0FC73D` points DMA channel 7 at `$8F:C6DD` in mode 1 over
        `$2126`/`$2127` (window 1 left and right), sets `$2123`/`$2125`
        to 0x33 (window 1 on and inverted for BG1, BG2, OBJ and the
        colour window) and `$212E` to 0x13 (the window disables those
        three on the main screen). The table is three entries:
        64 lines of an empty window, 64 lines of **x 48..207**, then
        empty again -- so the scene lives in **y 64..127, x 48..207**
        and everything outside is the backdrop. BG3, and so the credit
        roll, is not masked.
      - `sub_0FC73D` then blits eight blocks into the map shadow and
        one-shots them to BG1: six copies of the 4x7 sky from
        `$8A:D66E`, one of `$8A:D6A6`, and the 20x1 grass strip from
        `$8A:D58E`. The per-frame body clears the shadow and redraws a
        5x3 block from `$8A:DE32` at attr 0x2C00, so BG2 carries only
        that and the wheel.
      - **The launcher's own wheel turns in the middle of it**:
        fourteen map words read from the strip table `$83:9002 +
        $04E4`, biased 0x2F17, written to fixed offsets around
        `$7FB318` (map row 12, col 12). `$04E4` steps 0x1C at a time
        over 24 positions. Checked against the live shadow: the
        extractor's words are identical at the position the dump was
        taken on.
      - **The arm is eleven 8x8 sprites whose art is re-uploaded every
        frame.** `$04DC` walks 8..0xF8 two at a time, bouncing at each
        end; it indexes `$80:ACDD` for a 0x160-byte source in bank $83
        (62 distinct rotation steps out of 121 positions) DMA'd to VRAM
        0x6E00, while `$04E0` -- which moves in lockstep, 0x16 per
        step -- indexes `$80:ADDD` for the eleven positions, biased
        0x3858, with the h-flip coming from `X >= 0x580`. Their sizes
        come from `$0322`/`$0324`, which `sub_0FC73D` zeroes: slots 64+
        are all 8x8.
      - The machine's own poses are three lists (`$8F:86D5` at (0x85,
        0x50) slot 0x20, `$8F:86E5` at (0x58, 0x50) slot 0x24 and
        `$8F:86F1` at (0x78, 0x55) slot 0x1E); every eighth frame
        `$04EC` advances through six of them and, at three points along
        that cycle, places the bubble the machine fires and finally
        gives it **the aim tables' own velocity** (`$81:8100` cosine
        and `$81:8000` sine, indexed by `$04DC >> 1`, both shifted up
        twice; x adds, y subtracts). Eight more bubbles fall past from
        the seed table at `$8F:C6FD`, wrapping from y 0xD0 back to
        0x10 and stepping through four-frame animation groups.
      - **Priorities**: every sprite of the stage carries OAM priority 3
        except the next bubble, which rolls in from x 0x4A to 0x5A at
        y 0x6A (slot 0x11, base 0x2000: priority 2). The 5x3 block
        (attr 0x2C00) and the wheel (bias 0x2F17) both have bit 13
        set, the sky and grass do not. So that one bubble passes
        behind the machine's pedestal and wheel, and it hides the
        machine sprites under it where the pedestal covers it, because
        the SNES settles sprite against sprite by OAM index first. The
        extractor keeps bit 13 in the map words and writes
        `pb_ed3_pri`; `EdS3Behind()` in the port puts the high cells
        back over that bubble's own pixels.
      - Verified: sky **0.57 mad**, grass **1.33**, and the machine and
        its characters land on the same pixels (`lua/fx42_ed3.lua`
        dumps the OAM, the size table and both map shadows). What
        remains is phase: `$0334` is a free-running global counter, so
        which frame the wheel and the poses step on cannot be matched
        from a scene that starts its own clock at zero.
      - **Frame comparison, 2026-11-07** (`fx106_ending.lua` with
        `$0334` aligned at stage 3's tick 0, against LoopyMSE): exact on
        nearly every frame of the stage, a few pixels on the rest. What
        it took:
        - The init's wheel chars come straight from ROM: 8F:818F takes
          its source bank from `$C2` (8F:819F..81A5), and the copy of
          `$83:89A2` to VRAM 0x3180 (8F:BFD9) has `$C2` = 0x83. The
          extractor read every 818F source out of its `$7F` buffer, so
          all 51 wheel cells were blank.
        - **Stage 0's end routine** (8F:D74B, called from D8F7) has the
          NMI copy `7F:0200` to OBJ word 0x7000 -- `$82:A634`, which the
          stage's loader decoded there (8F:D61F) -- so OBJ tiles
          0x140..0x17F hold that, not `$84:8A31`, from stage 1 until
          stage 6 puts it back (8F:DBE2). The machine draws Bub from
          there. Checked against the live VRAM dump: the extractor's
          OBJ space now differs only in the arm's per-frame tiles.
        - The twinkle (8F:CE35..CE61) writes eight colours on even
          `$0334`: `$8A:DE70` when bit 1 is set, `$8A:DEB0` when clear.
          The loader's own palette is the DE70 set; the extractor had
          walked through the frame body and kept DEB0 in both.
        - The NMI uploads BG2's shadow only while `$0370` is non-zero
          (85:82B9), and the body's `DEC $0370` (8F:CDFE) first runs on
          tick 1, so the 5x3 block appears with the sprites, a frame
          after the sky.
        - The two pose lists are written only on `$0334 & 7` = 0
          (8F:CBEF) and the OAM holds them between; ticks 0x383
          (`sub_0FC9E1`) and stage 6's 0x3BF (`sub_0FDCEB`) blank the
          scene a frame before the stage's end frame.
        - The arm, two things (2026-11-08; the stage is now exact on
          every frame): `CPX #$0580` (8F:CA96) tests X AFTER the
          `INX : INX` past the sprite's word, so the middle pose's last
          sprite -- the 8x8 at (118, 107) -- is already flipped (the
          extractor tested the offset before the step); and the eleven
          go into OAM from `$0212` up, so where two overlap the LOWER
          one is on top and the port draws them last to first.
    - **Stage 6 is solved** (`sub_0FE00D`, 960 frames): Bub and Bob meet
      on the hill, behind the same window as stage 3.
      - `sub_0FD9CC` blits eight copies of the sky and a 32x1 grass
        strip and one-shots them to **BG2** this time (`$037E` =
        0x5800); `sub_0FDBE2` (tick 1) puts `$84:8A31`'s OBJ art back
        where earlier scenes overwrote it, and `sub_0FDC2F` (tick 2)
        clears BG1 and loads the palettes.
      - Then the scene has **two phases, switched on `$0368`** -- BG1's
        horizontal scroll, which starts at -224 and is INC'd with
        `$04DC` every frame until it reaches 0x80, 352 frames later.
      - While it scrolls, `sub_0FDD72` redraws an **18x3 ground block**
        that alternates between `$8A:D6DE` and `$8A:D74A` on
        `$04D2 & 4`, blanks the map columns that fall outside 0..0xEF
        so the wrap shows nothing, uploads three rows to BG1 at 0x5180,
        and walks **three characters** across it: their x is a seed
        minus `$04DC`, their y a seed plus a 16-entry bob table at
        `$8F:D994`, and their list `$8F:886D` picked by the same
        `$04D2 & 4`.
      - Once it stops, `sub_0FDE81` runs Bub through six states -- walk
        left off the screen, wait 0xB4 frames drawing nothing, walk
        back to x 0x58, hold 0x1E, **hop** (`$04E6` swings between 0 and
        -18, counting six ends), then walk off -- and `sub_0FDF8F`
        walks Bob from x 0xE0 to 0x78 and hands him to a script of
        {list, frames} at `$8F:8891`. Bub's sixth bounce DECs `$04EA`,
        which is what starts Bob walking off too.
      - Verified: Bob settles at x 138..151 and Bub at 106..119, both
        exactly where the original puts them.
      - **Frame comparison, 2026-11-08**: exact over the whole stage
        after three fixes. The walk starts on tick 3 -- ticks 1 and 2
        are `sub_0FDBE2` and `sub_0FDC2F`, and the twinkle waits too
        (8F:E018..E02E). The ground's map words carry their own
        palette bits under the 0x1000 that 8F:DD80 adds, so the
        walkers in it sit on rows 4..7 (the extractor had forced row
        4). And the ground is BG1 under `$0368`, which is INC'd at
        8F:DE65 before the NMI writes it, while the sprite walkers use
        `$04DC` before its INC: the ground shows a pixel further on.
    - **Stage 8 is solved** (`sub_0FE3AB`, 1200 frames): the book closes,
      Bub and Bob settle on it, a star drifts out and back, and GOOD
      NIGHT comes up.
      - `sub_0FE0D7` (tick 0) blits the **19x2 GOOD NIGHT block** from
        `$8D:FB3D` at attr 0x0C00 (palette row 3) into the map shadow
        `$7FB000` and arms the one-shot DMA descriptor at `$0374..$0382`
        with dest **0x5000**, so that block lands in BG1's map. The
        shadow itself is uploaded to **0x5800** (BG2) every frame, which
        is where the book animation goes -- **that is why the book's
        script can clear the shadow on every step without erasing the
        text.** ($7FB000 is BG2's map, $7E2000 BG3's; verified by
        dumping both against VRAM in `lua/fx41_ed8.lua`.)
      - `sub_0FE13C` (tick 1) parks every sprite, seeds the OAM sizes
        (`$0312 = 0x0202`, `$0314 = 0xAA8A`) and loads four OBJ
        palettes.
      - **The book** is `sub_0FE35B`: a script of {entry, frames} at
        `$8F:E097` over four 8-byte {dest, w, h, src} blocks at
        `$8F:E0B7`, blitted from bank $8A at attr 0x2800 (palette row 2)
        after a clear. Its steps are 158, 8, 8, 120, 80, 150, 76 frames
        and then a 1024-frame hold -- 600 frames of closing, then still.
      - **The sprites** are two scripted channels of {list, frames} --
        `$8F:88AD` at (0x60, 0x68) base 0x3000 slot 0, and `$8F:88D9` at
        (0x5C, 0x84) base 0x7400 slot 8 -- plus the star, four lists at
        `$8F:890D` whose first two alternate on `$0334 & 2`. A list is
        written to OAM once and stays until the next one replaces it, so
        a "duration" is how long that pose holds.
      - The star rides `$04E8`, which counts **down** from 0x10 by two a
        frame over ticks 0x20C..0x253 and back **up** over 0x254..0x257,
        offsetting both its x and its y; at 0x258 `sub_0FE335` parks it.
        The palettes fade in the same window arithmetic: the book's row
        up over ticks 0..0x7F, the text's up over 0x258..0x2D7, and both
        down from 0x430.
      - Verified: **0.015 mad** over the picture rows against
        `lua/out/ed8_8820.png`, with an exact silhouette match on
        the book, Bub and Bob.
      - **Frame comparison, 2026-11-08**: exact on all but a dozen
        frames. The star's records come out at OAM priority 0 (records
        0x00C6/0x00C8/0x00DE plus base 0x0600, 8F:E2A2/E2ED/E318), so
        it rises from behind the book (BG2, attr 0x2800); the port drew
        it on top. The dozen frames that looked different -- a book
        colour a step behind at the end of the fade-up, the GOOD NIGHT
        white darker, 7 pixels near frame 8826 -- were the matcher's:
        its coarse pass samples one pixel in sixteen, so frames that
        differ only in one palette entry tie and it kept the wrong one.
        Compared whole against every original frame, each of those
        shots is identical to one, so **stage 8 is exact**. The fade
        routines (`sub_0F83B5` up, min(c + 1, target) per channel;
        `sub_0F8410` down, c - 1 floored at 0) match the port's.
    - **The four story pages are solved.** `sub_0FC682` is a timed still
      page: `$04D2` counts within the stage, frame 0 builds the picture,
      frames 0..0x1F fade the palette up, 0x328..0x347 fade it down, and
      0x348 ends the stage. `sub_0FC5FB` builds it from a **16-byte
      record per page at `$8F:C5BB`** -- BG2 dest, width, height and a
      24-bit map source -- blitted with `sub_0F82A7` at attr 0x0800
      (palette row 2). The maps are `$8A:D7B6` (14x10 at row 7 col 9),
      `$8A:D8CE` (10x13 at row 5 col 16), `$8A:D9D2` (13x10 at row 12
      col 5) and `$8A:DAD6` (26x12 at row 6 col 3); their chars are the
      791-tile 4bpp set `$8A:8000` decompresses to. The palette is
      **`$8A:DF70`, sixteen words** -- a graduated brown ramp, so the
      pages are sepia storybook illustrations. `sub_0FC5FB` blacks CGRAM
      32..63 first (`sub_0F81F7`), which is what the fade comes up from.
    - **The credit roll is solved.** `sub_0FC52F` walks a script of
      four-word records at **`$8F:C209`** -- {dest delta, string
      pointer, attr, delay} -- printing plain ASCII through
      `sub_0F8337` as the BG3 scroll `$0366` walks. **46 records**, from
      THE CREDITS down to LICENSED BY NINTENDO, the last one holding on
      a 0xFFFF delay. The attrs pick 2bpp palette rows 5, 6 and 7
      (CGRAM 20-23 / 24-27 / 28-31); row 7 is loaded by `sub_0F8130`
      from `$8D:F3F7`, and **`$8D:F3FF`'s twelve words are all three
      rows at once**, written to CGRAM 20..31 by `sub_0FD725` (the end
      of stage 0) and by the short-form ending at 8F:C0BD.
      - It runs from stage 2 on (loc_0FC038), after a **220-frame
        opening delay** (`$04DA`), and does its work only when
        `$0334 & 3` and `$0366 & 7` are both zero: it clears the map row
        **30 rows below the top** (`ADC #$0780`, then `AND #$07FF` to
        wrap the 32-row map) and, when `$04D6` counts down to zero,
        emits records into it until one has a nonzero delay. `$C4`
        starts at the row and each record ADDs its delta to it, so a
        record's column is measured **from the previous string's
        start** -- which is how PLANNER (+22) and S (+14) spell
        PLANNERS. The scroll itself advances **one pixel every fourth
        frame**.
      - So an emitted line's screen y is `row * 8 - $0366 - 1` for as
        long as it is on screen, which is what the port tracks instead
        of a map. Checked against `lua/out/ed_03900.png`: at
        `$0366` = 2027 THE CREDITS (written at 1920, so row 270) is
        predicted at y 132 and its ink measures rows 134..139, columns
        82..166 -- exactly where the port draws it.
    - The strings are plain ASCII. `sub_0F8337` maps a byte to char
      **byte + 0x180**, and **`$8D:EE71` is an ASCII font**: 48 codec
      blocks decompress to 1536 bytes, DMA'd as 0x600 bytes to VRAM word
      **0x0D00** at the tail of `sub_0F999B` (8F:9B32..9B73) -- 2bpp
      chars **416..511**, i.e. exactly ASCII 0x20..0x7F, so char =
      0x180 + byte lands on the glyph. `$8A:DFB0` later overwrites chars
      420..441 (ASCII 0x24..0x39) with an alternate punctuation-and-digit
      set on the screens that load it, which is where the continue
      screen's credit digit comes from (8F:B4EE adds 0x1B0 = ASCII '0').

- **The continue screen** (`sub_0FB26C`; SOLVED). `$B0` on entry
  becomes `$04DC`: 0 for the 1P screen, 1 for the versus one. Its
  furniture is `sub_0F999B` + `sub_0F9849` -- the menu-style screen
  every page of this kind shares -- plus the CHALLENGE AGAIN?
  lettering (`$8D:F59C`, 50 4bpp tiles to VRAM word 0x4900) and
  page-list 9 items 0 and 1, YES and NO.
  - **`$0B04` picks one of two arms** at 8F:B3B1, and they are
    exclusive. **Nonzero** runs `sub_0FB4EE`, which prints the ASCII
    run at `$8F:B119` through `sub_0F8337` into BG3 shadow cell 0x618
    and puts the digit `0x1B0 + ($0B04 & 15)` at 0x626 -- seven
    characters on, so the string is `CREDIT `. **Zero** clears the BG3
    shadow (`sub_0F811F`, which wipes the YES/NO just drawn) and runs
    `sub_0FB51B` instead: page-list 9 item 2, the PASSWORD banner, and
    the six symbols from `$052E`. The line is gated off in versus by
    `$04DC` at the head of `sub_0FB4EE`.
  - **There is no countdown.** `$04DE` is the frames left in the
    current step of the mini-Bub's idle-blink script and `$04E0` its
    index: `sub_0FB13D`'s tail reads `$8F:8671[$04E0]` into
    `sub_0F84B8` (the composition), `$8F:8673[$04E0]` refills `$04DE`
    when it hits zero (8F:B4C5..B4E8, `$04E0` walked four bytes a
    step), and moving the cursor resets both (8F:B433). The port
    already runs the same script as `pb_mn_idle`. The one real timer
    is `$04F0`: once a choice is made (`$051A`) **and** the mode is
    versus, it counts to 0x258 and confirms by itself (8F:B444).
  - Confirming with the cursor on YES and 1P and no password showing
    **spends a credit** (8F:B467 `DEC $0B04`, then a redraw of the
    line). NO sets `$051A` and brings up the second screen; a button
    there leaves through `loc_0FB22B`, which fades, and if the choice
    was NO plays sound 0x24 and jumps to `sub_0FF331`, RESULTS.
  - **All of this is ported** (`VsContinueBuild(0)`, `VsCreditLine`,
    `HandBackPassword`; `SCENE=continue` boots it and `FROM=` is the
    credit count). The Japanese build has no credit economy at all --
    one read of `$0B04` in the whole image, no `DEC`, no `$051A` on its
    continue screen -- so `PB_VQ_HAS_CREDIT` is 0 there and the port's
    own unlimited continue stands. **That build's screen is traced now**
    (Phase 5, B5): it is `sub_0FB164` in the JP image, and an
    opcode-level diff against `sub_0FB26C` (bank-$8F operands masked)
    shows the same routine with three blocks cut out -- 8F:B3B1..B3DB
    (the `$0B04` arm: the CREDIT line or the password page and its
    sound 0x22), 8F:B45C..B46D (the `DEC $0B04` on YES and the line's
    redraw) and 8F:B4BD..B51A (the credit-gated idle-blink script,
    which the JP runs unconditionally at 8F:B511 instead, and the
    credit-line drawer) -- and with its furniture inlined
    (`sub_0F999B`'s shape over the JP's own streams, `$89:CA5D`,
    `$89:CAA9`, `$8E:8000`, `$8D:8000`, `$89:D886`, `$89:FDDF`, plus
    `$2107` = $52) where the US calls the shared pair; the lettering,
    page-list and palette operands are the JP's own addresses of the
    same data (`$8D:F4A8` for `$F59C`, `$FB25` for `$FC19`, `$F488`
    for `$F57C`, `$FDDF` for `$F9E3`, `$CAA9` for `$CBB1`). Everything
    else -- YES/NO, the capsule, NO's sound 0x24 into RESULTS, the
    versus 0x258 timeout -- is byte-for-byte the US code. So the JP
    continue screen is the US one minus the credit economy, which is
    exactly what the `PB_VQ_HAS_CREDIT == 0` build draws. Its flow is 80:B9CD
    on every 1P loss: YES replays the round, NO shows the password and
    then RESULTS. Until 2026-11-07 the port's JP build skipped this screen
    on a loss and went straight to a password.

- **Passwords** (`sub_0F8F39` encodes, `sub_0F9012` decodes; SOLVED, the
  codec ported in `src/password.c` and the alphabet extracted into
  `src/pb_password.h`).
  - A password is **six symbols of five bits**. The entry screen keeps
    them at `$052A`, `$052C`, `$052E`, `$0530`, `$0532`, `$0534`;
    8F:B888..B8B6 loads the first five into `$B0`, `$B2`, `$B4`, `$B6`,
    `$B8` and the **sixth into `$BA`, which is the XOR key**.
  - `sub_0F9012` XORs the five data symbols with that key and then
    de-interleaves 25 bits: it pulls each variable's **bit 0** in the
    cycle `$B8, $B6, $B4, $B2, $B0`, rolling each into an accumulator,
    and takes **7 bits as the checksum field `$C4`, 11 as `$BE`, 7 as
    `$BC`**.
  - **`$BC` is the round** (rejected unless 1..100), **`$BE` bits 4..10
    are `$09F8`, the number of times the player has continued** (rejected
    if zero or 100+ -- so a password only exists once you have continued
    at least once; `80:BA36` INCs it just before the continue screen, and
    `8C:8037` reads it to drop the completion bonus to 500k). **`$BE`'s
    low nibble is the credit counter `$0B04`**: the encoder stores it as
    it stands (8F:8F4D) while the decoder loads back **one less**, and
    sets `$0B06` from whether it was nonzero at all (8F:90EF..90FA). The
    two are deliberately off by one -- a password published as "9
    credits" carries nibble 10 -- except that "no credits" is nibble 0,
    which also decodes to zero. (`$0B06` is otherwise the mode menu's:
    it sets it whenever 1P PLAY or VS PLAY is picked, 8F:A6DE, and the
    ending reads it at 8F:C0BD -- see "The ending".)
  - The **checksum** is the sum of five nibbles -- `$BE` low, middle and
    high, then `$BC` low and high -- masked to 7 bits, and it must equal
    `$C4` (8F:90C8).
  - `sub_0F8F39` is the exact mirror: it builds `$BC` from `$08CE`,
    `$BE` from `$09F8` and `$0B04`, sums the same nibbles, and rolls the
    three fields back out into the five symbols before XORing them with
    a key taken from **`$0334 & 0x1F`** -- the RNG seed. So the same
    progress has 32 equally valid passwords, one per key.
  - **The alphabet is the entry grid itself.** `8F:B7C9` stores the
    cursor index `$04D8` straight into `$052A,X`, so **a symbol's value
    IS its cell number** on the grid -- and the grid is 32 cells (`$04D8`
    0x20/0x21/0x22/0x23 are LEFT, RIGHT, END and QUIT) laid out 8 across
    and 4 down by the map-offset table at **`$8F:B571`** (JP `$8F:B53A`).
    Each symbol draws through `sub_0F9759`: value indexes
    **`$8F:9348`** (JP `$8F:9304`), the entry plus the
    screen's map bias **0xE643** (JP 0xE8C1) points at a
    tilemap block in bank `$89`, and `sub_0F830B` blits it **1 char wide
    by 2 tall** (the JP build uses a 2x2 twin at `8F:96E7`). The chars are
    the menu's own 2bpp BG3 font, DMA'd to VRAM word 8 -- **char c is font
    tile c - 1** -- so rendering the 33 blocks reads the alphabet
    straight off: **`B C D F G H J K L M N P Q R S T V W X Z 0 2 3 4 5 6
    7 9 # $ ! ?`**, value 0x20 being the empty-slot marker. (No 1/8/I/O
    etc.; the JP build spells the same 32 values in kanji, so passwords
    do not cross releases.) The six-symbol strips sit at BG2 row 6 col 13
    while typing (`8F:B64D`) and row 20 col 13 when the game hands one
    back (`8F:B55D`).
  - **The entry screen is `pagelists` list 5**, drawn whole by
    `sub_0FB6CE` (items 0..6): the ENTER PASSWORD heading -- which has
    **four frames**, the other three reading INCORRECT, TRY AGAIN and a
    row of dashes -- the six-slot strip, the 22x11 block that *is* the
    symbol grid, and the MOVE LEFT / MOVE RIGHT / END / GO BACK labels.
    `sub_0FB661` clears the BG2 shadow each frame and puts the selection
    box on the cursor's cell plus a box around the heading;
    `sub_0FB625` redraws the six typed symbols, dropping the priority
    bit on the slot being filled every other 30-frame tick, which over
    the checkerboard means it vanishes -- that blink is the caret.
    `sub_0FB51B` shows a generated password inside **list 9 item 2**.
  - **Cursor movement**: three more 36-byte tables follow the cell
    table -- the box object per cell (`$8F:B5B9`), then UP and DOWN
    targets (`$8F:B5DD`, `$8F:B601`, read at 8F:B9DC / 8F:BA02). LEFT
    and RIGHT are arithmetic instead (8F:BA2C..BA8B): cycle the low
    three bits within the cell's row of eight, fold 0x27 back to END and
    0x23 back to LEFT, and refuse to move at all from QUIT. A and B pick
    the cell under the cursor, X and Y delete the symbol before the
    caret and close the gap (8F:B7EA..B815), and Start acts only on END
    and QUIT (8F:B823..B848). Re-submitting an unchanged entry counts as
    a rejection (8F:B84B), which is why END on a blank is rejected.
  - **The loop's order** (8F:B743..BB30): the caret's 30-frame tick
    (`$04EA` goes to 1 on the first, and `sub_0FB625` hides the caret
    while it is EVEN and never with the cursor on END), the buttons,
    the d-pad or the character's script, then the draw (`sub_0FB661`,
    `sub_0FB625`) and last `DEC $04F0`. Every press and step queues
    **$0B** (8F:B780, B7EA, B82E, B9C8...); leaving -- QUIT, or a good
    password -- adds **$0C**, holds 30 frames and stops every sound
    (`loc_0FB932`, 8F:B937..B95A). QUIT goes back to the same menu page
    with the cursor on its first item (`loc_0FA5FD`, `STZ $04D8`).
  - **A rejection** (8F:B8BF..B92A) draws the heading hidden and waits
    two vblanks, then steps `$04EE` (INCORRECT, TRY AGAIN, the dashes;
    capped there), plays sound 3, sets `$04F0` = 120 frames with input
    off, and puts the character on the rejection's own script (`$8F:869B`,
    from its second entry) unless the dashes are up. **`$04EE` goes back
    to zero only when a DIFFERENT entry is submitted** (8F:B885), so
    sending the same one again walks INCORRECT, TRY AGAIN, dashes. While
    `$04F0` is 1 or 2 the heading and its box are hidden (8F:B68E..B6B7).
  - **The character beside the heading** (`$04E2` pose, `$04E4` frames,
    `$04E6` entry * 4) runs the menu's script (`$8F:8671`) from the rest
    pose for 0x78 (8F:B6D4); a d-pad step puts it back there
    (8F:BA8C..BA98) and the frames a held direction waits for its
    repeat do not count it down (8F:B9B7).
  - **Verified against 177 published SNES passwords**: 175 pass the
    ROM's own checksum, 176 decode to the round they are published for,
    and 174 match round *and* credits exactly -- the three strays fail
    the ROM's checksum or carry a mistyped label, i.e. they are bad
    entries in the list, not gaps in the model. A dozen of them are
    pinned as host-test vectors, and each re-encodes byte-identically
    from its own key. (The earlier note that `8F:A9B0` draws a symbol as
    `value + 3` was a misattribution: that loop belongs to a different
    screen in the same bank-8F UI engine.)

- **The backdrop layer is a line higher than its own row grid** (SOLVED
  and fixed; port: `BackdropBuild`, `PalaceBuild`, `PANEL_Y`,
  `dest_xy`). The theme map's row `r` lands on screen line `r * 8 - 1`,
  not `r * 8`. This is not a quirk to be measured around -- it is in
  the scroll values:
  - Screen line y shows BG line `y + VOFS + 1`, so **VOFS 0x00FF puts
    map line L on screen line L, and VOFS 0 puts it on L - 1**.
  - Off the HDMA, the NMI writer at `85:837C..83CF` sets BG1 HOFS from
    `$0368` and **BG1 VOFS from `$0362` minus one**, BG2 HOFS from
    `$036A` and **BG2 VOFS from `$0364` minus one**, BG3 HOFS from
    `$036C` and **BG3 VOFS from `$0366` with no such decrement**. A
    screen that leaves all three shadows at zero therefore has BG1 and
    BG2 unshifted and BG3 a line up.
  - In play the scroll comes from HDMA instead. `sub_009AC9` copies
    `$80:9BAB` into `$7F:D100` (BG2 VOFS) and `$80:9BB8` into
    `$7F:D140` (BG3 VOFS); BG1 VOFS runs straight off ROM `$80:9B95`.
    Decoded, **BG1 VOFS** is 0x00FF for lines 0-15 and 24-165 (no
    shift, map row R at y = R*8), 167 for lines 16-23 (map row 23, the
    HUD, at y 16), 87 for lines 166-167 and 23 from line 168 (map rows
    24-30 at y 168+) -- which is where `PB_HUD_Y` and `PB_FR_BOTTOM_Y`
    come from, and why the frame and the HUD were never off.
  - **`sub_00862F` then patches the backdrop's own bands every frame**,
    copying `$7FD184` into `$7FD104` and `$7FD107` (BG2's middle band)
    and `$7FD141` and `$7FD14A` (BG3's top and bottom bands). One
    variable drives the backdrop in all three bands, and the theme
    loader sets it to **zero** at `80:CA3B` -- hence VOFS 0, hence the
    line. (The clear sequence's field scroll-out is the same variable
    walking upward, `80:D26F..D28C`.)
  - The BG2 panels take the same line because they *are* that layer:
    `sub_00F15A` composites them over a copy of the backdrop shadow.
  - Map line 0 falls off the top, and screen line 223 would want map
    line 224, which the ROM's 28-row map does not carry -- the frame's
    bottom rows cover it, so the port repeats the last backdrop line
    there.
  - Measured against `lua/out/cardw_t1_012.png` (round 1, the theme
    the port opens on): before the fix every 16-row band of the
    backdrop matched at dy = +1 and nothing else, mean absolute error
    0.3-0.5 there against 20-40 either side; after it, dy = 0 at the
    same 0.3-0.5, top band to bottom. The playfield frame and the HUD
    were never off -- the "frame edge" columns that first read as
    shifted were backdrop pixels beside the rail.
  - The palace (`PalaceBuild`) rides the same layer and had the same
    line: `post99_o01.png` read dy = +1 at 0.5-1.3 mean and now reads
    dy = 0 at the same figure.
  - **Everything else addressed by a map row takes the same line**, and
    all of it is measured, not assumed:
    - The BG2 panels (`PANEL_Y` in lp_main.c). The ROUND card now sits
      at y 71..126 like the SNES's, and the whole ROUND-card screen
      against `cardw_r1_006.png` reads **0.59 mean absolute over the
      full 256x224** -- backdrop, frame, bubble wall, HUD, launcher and
      card together, which is 5->8 bit rounding and nothing else.
    - The title's ROM-placed text (`dest_xy` in emit_title). The
      copyright lines read dy = +1 at 3.6-4.4 against 47 either side;
      they now read dy = 0. The logo was already right because its
      arrangement is a measured one, so the line was baked into it.
  - The menu **splits the same way**. Its BG1/BG2 shadows at zero
    become VOFS -1, so the checkerboard and the capsule do not shift --
    measured to agree, the checkerboard matching `menu_us_p0.png` at
    dy = 0 (1.0 mean against 3.7 either side), by correlation and by
    tile-boundary phase. But its TEXT is BG3 and takes no decrement, so
    that is a line up; an earlier note here read the checkerboard
    result as "the menu is not affected" and left the text a line low.
    See "Menu / post-title flow".
  - The title splits the same way for the same reason: its logo is on a
    decremented layer and its copyright text is not (`$0366` is zeroed
    at `8F:BDCC`/`8F:D729`, and BG3 VOFS takes no decrement), so the
    logo was right and the text was a line low.
  - The tile-boundary phase test used above: bin `|diff(rows)|` by
    `y mod 8` over a map-only strip. A peak at 6 means the map is a
    line up, at 7 that it is not. Useful when the two sides cannot be
    correlated directly (different art, animation running).

- **Losing: there is no GAME OVER panel.** The loss presentation is
  an avalanche of grey bubbles pouring down the field and burying the
  launcher (reference captures `lua/out/cardw_over_028..032.png`),
  which is why no panel id was ever found. (An older note here said the
  geometry table "really does stop at 12 (GO)" -- it does not, it runs
  to 16 with the four completion banners above GO. The conclusion holds
  anyway: none of the seventeen is a game-over panel.)
  - `sub_00FAE8` builds the avalanche ball into **`$7E:8000`**: it
    copies the canvas art's low planes from `$88:A8B9`/`+0x10` and
    writes the mask at `$83:83A2` **inverted** into both high plane
    pairs, so an opaque pixel keeps the art's low nibble and gets a
    high nibble of 0xF -- the same ball shading moved to another CGRAM
    row.
  - That WRAM art is exactly what the canvas painter reaches for when
    the colour in `$B4` is **negative** (80:8838: `BMI` -> `$0820` =
    `$007E`, `$081E` = `$8000`), so the avalanche rides the ordinary
    ball-blit path with a negative code.
  - **The fade** is `sub_00F416`, run once a frame per player: `$09E4`
    walks the grid **backwards** two bytes at a time from `$00E0` with
    `$09E8` = 0x70 (112 cells) left to visit, empty cells costing no
    frame. For the loser (`$09EC` set from the `$0994` mask) the cell
    takes `ORA #$8000` and is repainted; for the winner it is cleared
    instead. So the field does not gain bubbles -- **the ones already
    there turn grey, one a frame, from the last cell to the first**.
  - **A taken bubble bursts exactly as a popped one does.** Before the
    repaint the winner's arm calls `sub_00E13E` (80:F44B) then
    `sub_00DF19` (80:F44F) -- byte for byte the pair the pop sweep
    fires at 80:A368/A36C and the special-orb clear at 80:A77E/A782.
    They are the two effect-slot spawners: `sub_00E13E` claims a free
    slot in `$7F:D800` (18 steps, art from `$80:E05D[code-1]`) and
    `sub_00DF19` one in `$7F:F100` (a four-phase cycle from
    `$80:DFA4`), both positioned from `$B0`/`$B2`. The loser's arm
    calls neither, and **no arm calls a sound routine**: the whole fade
    loop (loc_00F3A8 / loc_00F329) is `sub_00F416` plus a frame wait.
    The one sound is at the start -- `sub_05B8BB` with `$B4` = 9 and
    `$B6` = 0x11 for 1P (80:F2E9, which also puts 0x11 in `$0B02`) or
    `$B6` = 4 for versus (80:F365).
  - **The grey palette** is 16 RGB555 words at **`$80:F252`** (file
    0x7252, sandwiched between two routines), copied into the CGRAM
    shadow at `$07FA` by the loop at `80:F2AB..F2B7`. It is a pure grey
    ramp whose low half (3,5,9,13,17,21) is mirrored in the high half,
    exactly like a ball row -- so a greyed bubble is the same bitmap
    with each pixel taking its own index in this row.
  - Ported: `PB_CELL_GREY` + `over_step()` in game.c, `pb_over_pal` and
    `OVER_PAL_BASE` in the platform. Verified against
    `cardw_over_030.png`: the rendered ramp is 41,74,106,139,172,205
    against the capture's 41,74,107,140,173,206 -- the emulators' 5->8
    bit rounding apart. The placeholder `GAME OVER` text is gone; the
    `PUSH START` prompt stays as the port's own continue affordance and
    now waits for the fade to finish.
  - **`sub_00A882` is not a sound** (this was the last open question
    here). It is the grid-index -> pixel-origin helper every one of
    these paths calls with the cell's byte index in `$B4`, and it is
    the reason `$B0`/`$B2` are set before the spawners and the painter
    run. `sub_00A886`: `$B2 = $80A862[$B4 >> 4]` (the row) and
    `$B0 = $80A862[($B4 >> 1) & 7] + 6` when the row is odd (the
    stagger), the table at `$80:A862` being {0, 12, 24, ... 180} -- a
    12 px lattice with a 6 px indent, which is the port's own grid
    geometry. The field's own origin is added later, from
    `$80:E075`/`$80:DD78` indexed by `($0824 << 1) | $0822` = {78, 78,
    14, 142} (1P p0, 1P p1, VS left, VS right). Nothing to port.

- HURRY system (SOLVED): per-player script channels $092C/$093C/$0948
  (+timers/values), interpreter `sub_00EB87`; scripts `$80:EE0B`
  (message loop, id 1 = the NEXT-area piece via `$80:ED5F`) and
  `$80:EE23` (countdown: (0,300f), then (banner,30f)/(digit,30f)
  pairs; FFFE = beep, FFFD = force-fire flag $08F6, FFFC = Bob's panic
  script, `sub_00EAE2(1)` -- see "Hurry-up" below).
  Pieces = {y<<8|x, OAM tile|attr} blitted by `sub_00ECE4` into the
  OAM shadow with a P2 X-mirror; value pieces `$80:ED7F` (4/value:
  v1 = HURRY/UP!! banner, v2-6 = burst quarter ×4 flips), digit
  overlay `$80:EDEF` (tiles 0x144-0x14C = digits 1..5), art in the
  OBJ misc sheet, attr $0902 = OAM pal 5 (= CGRAM row 13). 1P
  anchor $9BF8 + $EC21[0] = (0x48, 0x9C).
- The $82:D3DF chained stream = the 92-tile 4bpp HUD bank (tiles
  230+). Chained streams everywhere: repeated [u16 count][codec].
- Aim tracer (SOLVED, `sub_009BC5`): aim `$08BA`&0x7F indexes the
  8.8 unit-vector cos/sin tables at `$81:8000`/`$81:8100` (physics
  v = table*4); 32 iterations stepping table*16 (16px) from pivot
  (0x7F00, 0xB400), dot plotted when (iter & 0x10) == ((frame&1)<<4)
  — temporal half-trail dither; start marches outward by table*2 per
  phase ((framecnt>>2)&7); wall reflections in the tracer at
  x=0x5500/0xA900; dot OAM = {pos-0x101, attr $3624} = sprite-bank
  tile 1572, ball palette row 3. Frame counter `$081C`. **The walk
  stops at the first bubble in the way**: `$C0` = `$0882,Y` (the
  trajectory walk's frame count x2, `sub_009D98` at every pad read,
  80:BFCE) minus the march phase, minus 8 a step, quits when negative
  (80:9CC5..9CCD) -- or when y drops below 0x2500 (80:9CC0). An earlier
  note here said most of the 32 dots ran off the top and the port drew
  all 32 clipped; corrected 2026-09-05 (the user noticed on the console),
  and the clipped dots had been dirtying every band they crossed.
  **It is 1P only, and gated on `$09FC`.** `loc_00BDC5` branches on the
  mode `$0824`: the versus arm runs `sub_00BE5F` for player 0 then
  player 2 and goes straight on (80:BDD4..BDE3), where the 1P arm
  follows its single `sub_00BE5F` with `LDA $09FC / BEQ / JSL
  sub_009BC5` (80:BDE8) -- and that JSL is the routine's only caller in
  the ROM. So versus shows no dotted line at all, which the SNES's own
  captures confirm (`lua/out/vs_play_*.png`, neither field).
  `$09FC` is set to 1 at every mode entry (80:B8F7) and then cleared
  unless the mode `$0A6E` is 1 = 1P PLAY: mode >= 2 clears it, and mode
  0 (the attract demo) keeps it only while the round `$0992` is below
  0x33 and clears it as the demo steps to the next round (80:B993). So
  in an ordinary 1P game it is simply always on. **WRONG, corrected
  2026-09-07 -- the user saw it on the SNES: the tracer is gone after
  round 1, back on a continue, gone again on the advance.** Read again:
  `$0A6E` = 0 is every PLAYED mode (see the paragraph below), and it is
  the played-mode arm at loc_00B907 that keeps `$09FC` while the round
  is below 0x33; demo 1 keeps it unconditionally (80:B903), demos 2+
  clear it. And 80:B993 is on the PLAYED win path (loc_00B97E, reached
  only when `$0A6E` = 0; a demo's win jumps to loc_00BA5D instead): as
  a played round advances the tracer is cleared, and nothing sets it
  again until the module is re-entered -- which a continue's YES does
  (loc_00B8ED). So a 1P game has the tracer on the round it entered
  (from the menu, a password below round 51, or a continue) and off
  from the next round on; CHALLENGE clears it at round init besides
  (sub_05E8E8 from 80:BAB5, when `$0A48` is set). Port: `TracerEnter`
  at every entry, `tracer_on = 0` at the advance. `$0A6E` is the
  **attract demo id** (see "Attract rotation": 80:8024 = demo 1, 80:8085
  = demo 2 the versus one, 80:80CD/810F/8154 = demos 3/4/5, `STZ` at
  80:81B6 = 0 for every played mode) -- an earlier note here called it
  "the top-level mode from `sub_0F9EE3`" with 1 = 1P PLAY, which was a
  misreading: the value 1 is demo 1, and the "1P PLAY keeps the tracer"
  reading is really "demo 1 keeps it while its round is below 0x33".
  Played modes are `$0A6E` == 0, which the `mode >= 2 clears it` arm
  never touches, so the conclusion (1P play always has the tracer,
  versus never) stands. `loc_00BE2F` toggles `$09FC` from a
  `sub_0C8B58` arm that has not been traced.
## Launcher (SOLVED; port: lp_main.c "launcher crew", pb_ln_*/pb_gr_*)

Everything at the bottom of the screen is composed at runtime; no OAM
template exists in ROM. All the data below is byte-identical in the
two images; the bank-$80 tables sit 0xA5 lower in JP.

- **Rotating pointer** (`sub_00AC60`): frame index = (aim `$08BA` ^
  0x7F) & 0x7F; 128-entry sheet-offset table (`$ACDD` US 0x2CDD / JP
  0x2C5A, symmetric around 63) picks one of 64 pre-rendered 11-tile
  4bpp frames in bank $83 (file 0x192C2); pixels re-uploaded each
  frame via the $08C2/$08C6 DMA queue slot while OAM tiles stay
  0-0x0A; per-index piece {y,x} offsets at `$ADDD` (US 0x2DDD / JP
  0x2D5A, 22 bytes) + anchor $9158; mirror = OAM h-flip. OAM 112+.
- **Two script channels** per player, stepped by `sub_00E33E`,
  rendered by `sub_00E3DC` (frame order in the main loop 80:BFC6..:
  EB1A crank flag, AC60, 9D98, CF56 wheel, 9FDB shot states, 9EB2
  ball sprites, E33E, E3DC, EB87 hurry+hatch, EC29 hatch render).
  Channel state: A = `$091C` ptr / `$0924` timer / `$0928` frame
  (copy `$0910`), B = `$092C` / `$0934` / `$0938`; `$0906` = ending
  mode, `$0920` = Bob panic flag, `$0908/$090C` = ending loop points.
  Scripts = {frame, frames} words ended by $FFFF; a pointer word
  re-enters there. Ends: ending mode → loop point; else B → `$E9DA`,
  A → `$0920` ? `$E9B6` : `$E98C`.
  - Records `$80:E5CC` (US 0x65CC / JP 0x6527), 58 x 16 bytes = four
    {y<<8|x, tile|attr} pieces; high-table byte $08 → piece 1 is
    16x16, others 8x8; $E000 = unused. Attr from `$E3D8` ($2A00 P1 =
    OAM pal 5 = CGRAM row 13, priority 2). Bases: B (Bub, right)
    $A834, A (Bob, left) $A808, + `$E3D0[$0824*2+$0822]` = {+0x50,
    +0x50, +0x10, +0x90} → 1P bases (132,168) / (88,168). OAM slot
    groups from `$E2D4` (1P: B = slot 19 = OAM 76-79, A = slot 20)
    and `$E2DC` (lose extras slot 18). P2 x-mirror: EOR $FF, SBC
    $D6/$DE (8x8/16x16), attr ^ $4000.
  - **B shows record frame-1**; while `$0930` (aim moved this frame)
    it shows crank record 5 + `$08FA`, `$08FA` = ((`$08B6` mod 48)
    >> 1) & 7 (sub_00CF56). `$08B6` += sign(held dir + edge dir) each
    frame at 80:BF85..BFAB, wrapped to 0..47, frozen at the aim pins
    (4/$7C). `sub_00EB1A` restarts B's idle script every cranking
    frame. Idle `$E9DA`: 1x120, 2x8, 1x8, 3x8, 1x120, 4x10, 5x24,
    4x12, 5x20, 4x10 (blink, then a look-around).
  - **A shows record frame+22.** Idle `$E98C`: 1x120, (2x5,1x5)x2,
    2x5, 1x120, 3x8, 1x8, 3x8. `sub_00EAE2(i)` loads `$EA7E[i]`:
    0 = idle (landing, `sub_00A5E3`), 1 = `$E9B6` panic loop 10/11
    x5 (`$0920`=1; the hurry script's $FFFC step), 2 = `$E9C0` throw
    7x8, 8x4, 9x4 then 4x5, 5x5, 6x5 (fire, 80:A063), 3 = `$E9CC`
    4,5,6 x5 (load only).
  - **Win/lose** (`sub_00EA96(i)` from `sub_00FAD8`, i = 1 if the
    player's bit is set in `$0994` = the loser mask): `$0906`=$FFFF,
    both channels frame 1 / timer 1. i=0 (win): B `$EA04` 16-19 x5
    (dance: records 15-18, x sway `$0918` +/-12 triangle, `$0914`
    direction; +4 → mirrored records 19-22 while moving right), A
    `$EA20` 22,24,25,26 x1, 27 x2, 28-31 x3, 32 x2, 33-35 x1, 21 x3
    (hop, records 43-57). i=1 (lose): B `$EA16` 14/15 x8 (hands up),
    A `$EA5A` 12-15 x4 then pointer → `$EA6C` 16-19 x4 loop (tumble,
    lie down; records 36/37 are v+h flipped); frames 16-19 add two
    8x8 pieces from `$E96C[frame-16]` at the slot in `$E2DC` (17, so
    the pieces land in group 18). Confirmed in a real game over's OAM
    shadow, all four frames, against the port's `pb_ln_extra`:
    (110,183)+(102,183) plain, (107,184)+(104,192) plain, (111,183)+
    (107,192) h-flipped, (110,183)+(107,192) h-flipped.
    **All of these scripts have now been seen running** (Phase 6,
    2026-09-05): `lua/fx80_1pwin.lua` clears a 1P round and
    `fx79_endscripts.lua` plays versus rounds to both outcomes, and
    `tools/crewcheck.py` replays the step lists above against the
    logged channel frames, a step counted in stepper runs off the
    channel's own timer (`$0924`/`$0934`): the dance's 16-19 x5 with
    `$0918` walking -12..+12 one pixel a frame, the hop's fourteen
    steps, the loss's 14/15 x8 and 12-15 then 16-19 looping from
    step 4, all exact. Two things the logs show that are not in the
    step lists: sub_00EA96's frame-1 preamble sits for one to three
    frames before the first step loads, and after a VERSUS round ends
    the main loop misses every other vblank for about fifty frames
    (frames 25-79 of every run, BizHawk's lag flag), so the crews step
    at half speed there -- the SNES out of time under the round-end
    work, not code, and not reproduced.
    - A caution, paid for once: reaching this state by POKING
      sub_00EA96's eleven words into a mid-play savestate does NOT
      reproduce it. `sub_00EC29` runs after `sub_00E3DC` and draws
      three things -- the hatch (`$C4` = `$EB46[mode]`, `$BC` = 0, two
      pieces), one hurry-up piece (`$BC` = 2), then FOUR from
      `$ED7F + $0950*16` (`$BC` = 3), each at `X = ($C4 + $BC) * 4`.
      `$EB46` and `$E2DC` hold the same words, so that third block
      lands exactly on the extras and, with no banner up, writes four
      `$E000` blanks over them. In a real game over the in-game loop
      has already stopped by the time the A frame reaches 16, so
      nothing overwrites them. Lose the round for real
      (`lua/fx62_realover.lua` pokes `$7E08D2` = 1 before each
      shot) rather than poking the animation on.

- **The crew CHANGES TILE SET when a round ends** (SOLVED; port:
  `pb_ln_end_cells`). At `80:FA8B`, immediately after `sub_00FAD8` has
  started the win or lose animation on both channels, the game
  decompresses `$84:8A31` -- a CHAINED stream, 64 tiles -- to `$7E:8000`
  and queues a 0x800-byte DMA to VRAM word `$6500`, which is OBJ tiles
  **0x50-0x8F**. Nearly every tile the crew's records index lives in
  that run, so the dance and the tumble are not the idle art in new
  poses: they are different pictures at the same coordinates, and a
  port that keeps the in-play tiles draws the right records wrong. The
  stream decodes 64 of 64 tiles exact against a real game over's VRAM.
  A character crew's own block is at OBJ 0x180 and the DMA does not
  reach it, so only Bub and Bob need the second array.
  - How it was found, after a long detour: the records, positions,
    flips, tile numbers and pool indices ALL matched the original's OAM
    and the picture was still wrong. Right coordinates plus right tile
    numbers plus wrong pixels means the tiles moved underneath, which
    only a VRAM dump shows -- `lua/fx63_overstart.lua` dumps it
    every frame across the transition (crew tiles unchanged at 1-3,
    all 32 replaced from frame 4, which is the DMA queue's latency).
  - `sub_0FB26C` (the CONTINUE screen, from 80:BA46) reloads the whole
    OBJ bank from `$82:A634` shortly after, but that stream is the
    in-play bank -- it differs from what is already in VRAM in 16
    tiles, none of them the crew's. It is not what changes their look.
  - `fx64_overarc.lua` walks the whole arc: the greyed field holds to
    about frame 110, then black, then CONTINUE?.
  - **Neither launcher ball is on screen once a round is over** (port:
    the `lnp->ending` early-out in `LnDrawRest`). Not a fade: 80:A153
    and 80:A1F1 park the slot ball's Y at `$E600` the moment a shot
    STICKS, and only the reload puts it back, which a round that has
    just ended never reaches. Measured across a real game over
    (`lua/fx65_endballs.lua`): OAM 64 and 65 both read `$E000` from
    its first frame to its last.
  - **The slot is empty for ten frames of every ordinary shot, too**
    (`lua/fx66_shotballs.lua`, one shot logged a frame at a time).
    OAM 64 is the slot ball and the shot in flight; OAM 65 is the
    on-deck one. Fire at frame 0, the shot sticks at 19 and OAM 64
    parks; frames 19-28 have OAM 64 gone while OAM 65 walks the next
    ball over -- ($6B00,$C100) at 17, ($7500,$BB00) at 22, the slot
    ($7F00,$B400) at 26 -- and at 29 the reload puts OAM 64 back at the
    slot with OAM 65's colour and slides OAM 65 in from `$55C0` with a
    fresh one. The port draws the slot ball whenever nothing is in
    flight, so through that window it shows two balls where the
    original shows one moving. Not fixed here; the data is above.
- **Ball canvas painter** (SOLVED; port: `DrawCanvasBall`,
  `pb_ball_canvas`): resting bubbles are blitted into the BG1 char
  canvas, never drawn as sprites. `sub_008744` (position `$B0`/`$B2`,
  colour `$B4`) → `sub_008779` builds the 3x3 char destination lists
  at `$7FD000`/`$7FD040`/`$7FD080` → `sub_00882C` picks art
  `$88:A8B9 + 1536*code + 384*(($B0 & 6) >> 1)` and mask
  `$83:83A2 + 384*same`, then dispatches on `$B2 & 6` via `($88A1,X)`
  to one of four unrolled blitters (`$88A9/$8CC4/$916F/$961A`, one per
  2px vertical sub-position) running
  `dest = (dest AND mask) OR art`. `sub_00870C` DMAs 0x40 bytes per
  staged char in vblank. Art layout and the sprite-art difference:
  docs/gfx.md.
- **On-deck ball** (`sub_009EB2`, OAM 65; OAM 64 = `$085A/$085E`
  the shot/slot ball, colours `$086E/$0862`, tile|attr from `$9E92`,
  base attr $3000, slots `$9EAA`): rest (0x6100,0xC800); on landing
  `sub_00A5E3` sets 0x5500 and it slides +0xC0/frame to 0x6100 (attr
  priority 1 meanwhile); Bob frame 5 → (0x6B00,0xC100), frame 6 →
  (0x7500,0xBB00), last frame of 6 → the slot (0x7F00,0xB400). **Ball
  sprites sit at position - (5,6)**: the art occupies columns 0-11 /
  rows 0-13 of its 16x16 quad, so the 8.8 position is the visual
  centre (the port drew all balls at -8,-8: 2.5 px left, 1.5 px up).
- **Hatch** = the `$0944` message channel (`sub_00EB87` first half,
  `sub_00EC29` render at slot `$EB46` = 17, base $A018 + `$EC21[mode]`
  (+0x50) = (104,160), attr $3800 = OAM pal 4 = row 12): strips
  `$80:ED5F` (8 bytes per id-1): id 1 = tile 0x16 16x16 at (16,28) =
  the machine at rest; 2 = 0x1A + 0x18 at (16,12); 3 = 0x1C + 8x8
  0x22 at (20,15); 4 = 0x16 + 0x23 (high table $AAAA for ids 1-2,
  $AAA2 for 3-4). Idle script `$EE0B` = (1, 0) forever; `sub_00EE63`
  (fire) starts `$EE11`: 1x8, 2x4, 3x4, 4x4. In 1P the earlier "NEXT
  text" guess was wrong: NEXT is BG2 backdrop art.
- **Base wheel** (`sub_00CF56` read in full, BG1): chars 4..0x36 are
  the raw 4bpp block at `$83:89A2` (copied to VRAM word $40 by
  80:CB65; char 0x37 stays blank; the "floor detail chars 4-0x17" of
  the old frame transcription); `$83:9002` = 48 x 7 words, position n
  uses words 7n..7n+13 written +$0C03 (char+3, pal 3, $8000 = v-flip)
  to shadow `$7F:B800` + {$DC,$11A,$11C,$158,$15A,$15C,$E2,$E4,$122,
  $124,$126,$162,$164,$166} (+X = $D8 1P / $C8 VS P1).
  `sub_00862F` DMAs the 6-row shadow to VRAM word $5EE0 = BG1 map row
  23, and the bottom HDMA band shows rows 24-30 from y 168 (see
  "Frame"), so the wheel is map rows 26-28 = screen y 184-207, cols
  12-14 / 17-19, right under the hatch, in the mode-1 band (plain 4bpp
  8x8 chars).
  - **`n` is not the crank.** 80:CF74 does `AND #$007E` before the
    mod-48 loop, so bit 0 never reaches the table: n is always EVEN,
    the wheel holds each image for TWO notches, and only 24 of the 48
    windows are pictures at all. n = 46 ends on the table's last word,
    so **there is no position 47 and no read past the table** -- an
    earlier note here claimed both, and the port's extractor was
    fabricating the two odd windows past the end to match. There is
    nothing there to reproduce.
  - An ODD window starts mid-pair, which over a fourteen-cell row read
    as two seven-cell halves means **the wheel with its left and right
    halves swapped**. That is what the port drew on alternate notches
    while an aim was held, over and around both of the crew --
    reported as the dinos and the wheel tearing into flipped halves.
  - `$08FA` (Bub's crank pose) is the same masked value >> 1 & 7
    (80:CF81), so the pose and the wheel are one animation at one
    rate.
  - **P2** takes 80:CF6C `EOR #$007E` on the crank first -- its wheel
    turns the other way -- and renders through `loc_00D038`: the same
    fourteen words with +$4C03 (h-flip) to the REVERSED columns of the
    wheel's own 8-cell span, word i landing at local col 7 - c. In
    port coordinates that is x -> 248 - x with the cell h-flipped,
    which `pf_dx` then carries to P2's field (X = $E8 = col 20).
  - `$08B6`/`$08B8` are **0x40 at every round setup** (80:BAD9, in
    sub_00BA60 beside the aim's own 0x40 and right after sub_00E2E4),
    so a round always opens on 0x40 & 0x7E mod 48 = window 16. The
    note that the crank "keeps its value" applied to sub_00E2E4 alone.
  - Measured against the original: `lua/fx56_wheelmap.lua` (1P) and
    `fx57_vswheel.lua` (both versus sides) log BG1 rows 24-30 a frame
    at a time through a left and a right sweep. The port's index
    reproduces all 14 map words on 70/70 1P frames and 50/50 versus
    frames a side, P2 included.
- **Aim input** (SOLVED, 80:BEC1..BF34; port: `pb_aim_step`).
  `$082A` = new presses, `$0828` = held. Two components: `$B0` from
  the new-press word, applied every frame, and `$B4` from the held
  word, folded in (`$B0 += $B4`) only when the auto-repeat accumulator
  `$084A` += `$0846` wraps past 0x100.
  - `$0AE6`/`$0AE8` (edges → `$B0`), `$0ADE`/`$0AE0` (held → `$B4`),
    `$0AE2`/`$0AE4` (held → `$B4`) are **configurable masks**: the
    per-player layout at `$0B0A..` is copied in at `80:C579`, and the
    hardcoded default set at `80:C54E` is
    `$0ADE`=Right(0x0100), `$0AE0`=Left(0x0200), `$0AE2`=**Up**(0x0800),
    `$0AE4`=**Down**(0x0400), `$0AE6`=R(0x0010), `$0AE8`=L(0x0020).
  - So with the defaults: **held left/right** sweep on the repeat tick,
    **L/R shoulders** fine-step one unit per press (they are plain
    left/right, not toward/away -- an earlier note here had this
    backwards), and **up/down** step the aim TOWARD the centre (0x40)
    and AWAY from it respectively, both inert while it is centred
    (`CPX #$0040; BEQ` guards both).
  - The port had the shoulders right and was missing up/down entirely;
    the attract replay decoded neither, so demos using them diverged.

- **Hurry-up** (SOLVED, `sub_00EB87` second half; port: `PB_HURRY_*`
  + the countdown block in lp_main.c). **The boss round runs it
  unchanged** (Phase 5, F1): `sub_00EB87` is called at 80:BFFE from
  `sub_00BE5F`, the per-player in-play frame that `loc_00BDC5` runs
  once (1P) or twice (versus) every frame, with no gate on `$0AAA` --
  the boss flag is consulted only inside the shot state machine
  (80:A43B, A5CF, A6E2, A97C) and the dealers (80:DC6D, DD3F) -- and
  `sub_00EB87` itself reads nothing of the boss, so round 100 counts
  the same `$094C` off the same `$80:EE23` script, which is what
  `boss.c` does with `PB_HURRY_WARN`/`PB_HURRY_FIRE`. The timer `$094C` ticks only
  while the launcher is idle (`$0852` == 0 -- with a shot in flight
  the routine exits without touching it), and `sub_00EE7D` restarts
  the whole thing (script `$0948` = `$EE23`, timer 1). Script words at
  `$80:EE23`: `$FFFE` = beep, `$FFFD` = set the auto-fire flag
  `$08F6`, `$FFFC` = run Bob's panic script (`sub_00EAE2(1)`), any
  other negative = loop to the top, and a positive word is a message
  id followed by its duration (stored to `$0950`, pointer += 4).
  Decoded: **id 0 for 300 frames**, panic, then banner id 1 and the
  countdown ids 6,5,4,3,2 alternating at **30 frames** each with a
  beep before each digit, a final banner step, and `$FFFD`. Those are
  the script's words: 80:EBBE decrements and moves on at minus one, so a
  step of n lasts n + 1 frames, and the restart's timer of 1 takes two
  more. The panic comes on the **303rd frame** counted and `$FFFD` on the
  **644th**, which is what `lua/fx99_intro.lua` measures from the
  intro's end to `$0852` rising. 80:BFDE..BFE8 restarts the script
  through the intro, so the clock starts as the intro ends. `$08F6` is consumed at `80:A73B`: cleared, `$0852` = 1, jump
  into `sub_00A01C` -- the shot fires itself.

- **Scoring** (SOLVED; port: `pb_score_pop`/`pb_score_drop`/
  `pb_score_time` in game.c). The score is **8 BCD digits** in `$0954`
  (low) / `$0958` (high). There is not one adder but **four**, all in
  bank $85 and all saturating at **99,999,990** (0x9999/0x9990 on carry
  out), which is why every score in the game is a multiple of 10:

  | adder | takes | what it adds |
  |---|---|---|
  | `sub_05BC15` | a 32-bit BCD value pushed by the caller | that value |
  | `sub_05BD1A` | a count in A | the **pop** award |
  | `sub_05BDC6` | a count in A | the **drop** award |
  | `sub_05BC48` | a 32-bit value + a table walk | a BCD conversion, not a score add |

  The flat-value sites of `sub_05BC15`:

  | site | value | what |
  |---|---|---|
  | `80:A0CA`, `80:A0FE` | 50 | **a wall bounce**, added at the 0x5500 / 0xA900 reflection itself |
  | `80:A17F` | 1,000 | **an orb fired** -- the landed shot's neighbour has colour code >= 9 and != 12, and `sub_05E358` runs the effect |
  | `85:E5DE` | 500 / 800 | **the effect zone, one cell a tick**: `sub_05E58E` writes `$0A38` into cell `$0A36` and pays **800** when that value is zero (the cell is destroyed) or **500** when it is not (a water wash). The orb's own cell, `$0A3E`, is skipped |
  | `80:A239` | 50,000 | **a special orb fired as the shot itself** detonating against a plain-coloured neighbour |
  | `80:A385` | 3,000 | **per bubble of that sweep** (see below) |
  | `80:A1C5` | 100,000 | the boss hit -- neighbour colour code 12, `DEC $0AAC` follows |
  | `80:F0F6` | table | **the field-clear time bonus** (see below) |
  | `8C:8059` | table | **finishing the game**: `sub_0C8000` picks 0-3 from the difficulty `$0B3E` (5->2, 4->1, 2->0, else 3; a continue, `$09F8`, forces 3), draws panel 0x0D+i, and adds `$8C:8062,X` **as the high word** -- 50,000,000 / 10,000,000 / 1,000,000 / 500,000. PORTED (`pb_score_complete`): `$0B3E` reads **4** in every savestate of a default session (`lua/fx30_diff.lua`), so with no options screen the port pays 10,000,000, and its SRAM continue counts as `$09F8`. The panel is part of the unported ending. |

  **A pop of n** (`sub_05BD1A`, called at `80:A3F2` with the cluster
  size `$B4` in A, which the caller has already gated at >= 3): under
  ten it reads the BCD word table at `$85:BDB2` -- 0, 0, 0, 30, 60,
  120, 240, 480, 960, 1920, i.e. **30 * 2^(n-3)** -- and from ten up it
  abandons the doubling and adds a flat **3,800 for every whole ten
  plus 380 for each remaining unit** (so 10 -> 3,800, 12 -> 4,560,
  20 -> 7,600).

  **A drop of k** (`sub_05BDC6`, called at `80:A854` with the count
  `$0896,Y` in A): clamps k to **17** and indexes the 4-byte BCD table
  at `$85:BE08` -- **20 * 2^(k-1)**, all the way to 1,310,720 at the
  clamp.

  Both sequences were what the old screen-measured formula caught; each
  leaves the doubling at its own ceiling, which measurement never
  reached.

  **The field-clear bonus is a time bonus**, not the flat 30,000 a
  round-1 reading made it look like. `$0842` counts frames and `$0844`
  counts seconds (`80:BCDE`, saturating at 999), both zeroed at round
  start (`80:BB83`) and ticking only while the intro counter `$098C`
  and the clear flag `$0990` are zero -- so the clock starts 160 frames
  in (`$098C` = 0xA0 at `80:BB8C`). At frame 0xB4 of the clear card
  `80:BC94` loads `$0844` into `$B0` and `sub_00F096` draws it, then
  `sub_05BE50` bands it as `(sec - 1) / 10`, held at the 13th band, and
  reads a (high, low) BCD pair from `$85:BE7D`: **30,000 / 20,000 /
  12,000 / 8,000 / 5,000 / 5,000 / 3,000 / 3,000 / 2,000 / 2,000 /
  1,000 / 1,000 / 500**. Clearing inside ten seconds is what paid the
  30,000 that got measured.

  The **3,000-per-bubble sweep** at `80:A34E..A39F` is `sub_00A33F`,
  shot state 13 in the handler table at `$80:9FED` (17 entries; state 1
  is `sub_00A01C`, the fire routine the hurry-up auto-fire jumps into).
  It is reached only from `80:A139`, where the **fired ball's own
  colour** `$0862,Y` is >= 9 -- a special orb *as the shot*. Such a
  shot is never placed in the grid: `sub_00A24E` looks at its
  neighbours with `$B6` = 0 (accept any colour), and a plain-coloured
  neighbour pays **50,000** and enters state 13, which then walks
  `$7FD200` backwards a cell a frame clearing every bubble of that
  colour for **3,000 each**. That is why it never squared with the
  colour-pop numbers -- it is not the colour-pop path at all, and 1P
  play never gets there.

  Both accumulators once suspected of carrying a score are ruled out:
  `$0872,Y` is the shot's vx (the bounce sites negate it, `EOR #$FFFF;
  INC`, beside adding the 50), and `$08EA,Y` is the **versus garbage
  gauge** -- +2 per bubble removed at `80:A37C`, spent by subtraction
  against `$80:AC34,X` and `$80:AC20,X` (the latter indexed by
  `$0A42,Y`, `80:AB84..ABAC`), which is attack accounting.

  The game-completion bonus (`sub_0C8000`) is ported too:
  `pb_score_complete` / `pb_score_complete_tier` in game.c, the four
  tiers at `$8C:8062` picked by the difficulty word and forfeited by a
  continue (game.h). The SEC/PTS card -- see "Clearing the round" below.

- **Losing the round** (`sub_00C0EA`; port: `PB_DEADLINE_ROW`). It ORs
  the eight cells at `$7FD2B0..BF` -- the grid base `$7FD200` plus
  `11 * 0x10`, one 8-cell row of 16-bit cells -- and any bubble there
  ends the round. **It tests that row and no other**, so the deadline
  is row 11. (P2's copy is at `$7FD3B0`.) The same routine sets the
  loser bit in `$0994` for a versus forfeit when `$08A2` is clear.
  The port had 12, and scanned rows 12-15, so its field was a row
  deeper than the original's.

- **The descending ceiling** (`sub_00D0CB` and the compress at
  `80:82D8..83C0`; SOLVED and PORTED, `DrawCeiling`/`CeilCell` in
  lp_main.c, art in pb_frame.h). The bubbles fall 12 px a drop but the
  BG map only steps in 8 px rows, and this is how the game squares the
  two.
  - **Mode 4's offset-per-tile carries the odd 4 px.** The field is 12
    map columns wide and the game keeps 12 OPT words per player at
    `$7FD0C0` (and `$7FD1C0`), one per column, of the form
    `0xA000 | v`: bit 15 = vertical offset, bit 13 = applies to BG1,
    low byte = the offset. `sub_008563` sets all of them to `0xA0FF` at
    round start (V 0x00FF = no shift) beside zeroing the canvas Y
    accumulator `$08CA`.
  - **Each drop adds 4** (`80:82F7..8313`): read the word, `SEC ADC #4`
    (so +5), keep the low nibble in `$BE`, store `$BE - 1` back into all
    12. The low byte therefore runs FF, 03, 07, 0B, FF ... = the field
    drawn 0, 4, 8, 12, 0 px higher, and `$BE` runs 4, 8, 12, 0.
  - **When `$BE` is zero -- every fourth drop -- the map is not rotated
    and `sub_00D0CB` does not run** (`80:8316`). The other three drops
    run the loop at `80:8320..83B9`, which copies each map shadow row
    two rows down (`$B080` <- `$B000`, 0x40 apart, bottom-up) and lands
    the bottom two rows back at the top: the field's chars move **down
    16 px** while the OPT unwinds 12 of them. Net: 12 px a drop, every
    drop. (The canvas Y accumulator `$0008CA,X` steps +12 wrapping at
    0xC0 = 192 px = the 24 map rows the loop covers, rows 4-27.)
  - `sub_00D0CB` then refills the two rows the rotation freed at map
    rows 4-5, cols 10-21 (X carries 0x114 out of the loop, so
    `$7FAFE8,X`/`$7FB028,X` are `$7FB114`/`$7FB154`). 1P only (it
    returns early on `$0A48` challenge or `$0824` versus).
  - **The art** is a long pointer `$08DA`/`$08DC` loaded per theme at
    `80:CB2E` from the 6-byte-stride table `$80:C775` (file 0x4775),
    with `$08DE` zeroed beside it: two 0x30-byte blocks of 2 rows x 12
    words, `+0x00..0x16` for map row 4 and `+0x18..0x2E` for row 5.
    `$08DE` picks the block and then increments -- **zero, the first
    redraw after a theme load, reads +0x30; every later one reads
    +0x00** -- and a nonzero word takes **+0x89** with its flip bits
    along for the ride. The chars are **8bpp chars 0x8A upward from the
    theme's `$80:C715` stream** (VRAM word 0x1140 = byte 0x2280),
    first chunk only, units/2 chars: 3 to 11 across the themes. That
    stream had been filed as "unused by the 1P frame"; it is not.
  - **What it looks like**: block 0 is the plain shaft of the ceiling
    and block 1 the flared foot plus the ledge bar. Because block 1 is
    drawn on the first redraw and every later one pushes it further
    down, the ledge always ends up at the bottom of the stack, resting
    on the top row of bubbles, with plain shaft above it -- the ceiling
    coming down.
  - **The port needs neither the ring nor the OPT**: drawn straight,
    the assembly is a stack of 16 px blocks whose bottom edge sits at
    `PB_CL_TOP_Y + drops * PB_ROW_PITCH` -- the top bubble row -- ledge
    block first, plain blocks above, clipped to the mode-4 band at
    y 32. The stack overshoots that bottom edge by 4 px per drop mod 4,
    which the bubbles, painted afterwards, cover exactly as they do in
    the original. Verified against the SNES at 0.98 mean absolute over
    y 32..67 (theme 1, three drops, `lua/out/ceilv.png`), 1.13 over
    y 32..43 (theme 1, one drop, `ceil2_01.png`) and 1.12 over
    y 32..55 (theme 0, two drops, `ceilr1_02.png`) -- capture recipes
    in `lua/fx27_ceiling2.lua`, `fx28_ceilvram.lua`,
    `fx29_ceil_r1.lua`.

## Frame (SOLVED; port: emit_frame -> pb_fr_*, FrameBake in lp_main.c)

- **Display bands** (HDMA channels set up at 80:9AE1.., tables at
  `$80:9B62` $212C main screen, `$9B6B` $2105-$2108 (mode 4 transfer),
  `$9B80` $2109-$210C, `$9B95` BG1 VOFS, RAM `$7F:D100`/`$D140` BG2/
  BG3 VOFS): lines 0-31 and 166+ are **BG mode 1** with main screen
  BG1+BG3+OBJ (BG3 = the backdrop map at $B000 as 2bpp, chars at 0);
  lines 32-165 are **BG mode 4** (BG1 8bpp direct colour, BG2 = the
  backdrop 2bpp) with BG1+BG2+OBJ. No hi-res anywhere: BG1 map cells
  are plain 8x8 chars (4bpp in the mode-1 bands, 8bpp in the middle).
  BG1 VOFS: -1 (rows at y = row*8) for lines 0-15 and 24-165, 167 for
  lines 16-23 (map row 23 = the HUD), 87 for lines 166-167 (row 31's
  lines 6-7), 23 from line 168 (rows 24-30 at y 168..223). So map rows
  21-22 never show, and the frame's bottom rows sit 24 px higher than
  the old transcription assumed.
- **Theme loader** (80:CA72.., Y = theme*6, 6-byte {ptr, bank} tables
  in bank $80; JP tables are 0x96 lower): char streams `$C5F5` (chained
  codec -> VRAM word $960 = 4bpp chars 0x96+, 33-46 tiles), `$C7D5`
  (-> word $1000 = 8bpp chars 0x80+: first chunk = 2 units per pillar
  char, 1-6 chars per theme), `$C8F5` (-> word $5E0 = **the backdrop's
  own 2bpp chars 188+**, 0x380 bytes in 1P and 0x2A0 in versus -- the
  0x48F5 stream the extractor's backdrop tables already decode; this
  file used to call it "unused by the 1P frame", which it is, being
  BG2's), `$C835` (48 CGRAM words, dead: overwritten whole by the two
  palettes below in `sub_00CD5B`), `$C715` (-> word $1140 = 8bpp chars 0x8A+, the ceiling
  strip, same 2-units-per-char packing as the pillars); palettes `$C955` -> CGRAM 0-31 (=
  the backdrop's 8 groups), `$C655` -> CGRAM 32-63 (gold trim), card
  palette `$82:9B63` -> 28-31; map data `$C6B5` = the frame block,
  `$C895` = 17 pillar words, `$C9B5` = the backdrop map (full 32 rows
  -> VRAM $5800); `$C775/$C777` -> `$08DA/$08DC` (the
  ceiling strip's two map blocks, for sub_00D0CB).
- **Frame block** (`sub_00CDBE`, 1P; VS variant at 80:CE3E): words +
  $0895 when nonzero (char 0x95+, pal 2 base; the words carry their
  own pal/flip bits): +0x000 = row 3 (32 words -> VRAM $5C60), +0x040
  = rows 29-31 (96 words -> $5FA0), +0x100 = rows 24-28 (160 words ->
  shadow `$7F:B800` rows 1-5, DMA'd every frame by sub_00862F to map
  row 23+; rows 26-28 get the wheel cells). Pillars: `sub_00CEDC`
  copies 17 words + $7F to shadow `$7F:B000` col 9 rows 4-20 and, EOR
  `$08D8` ($4000 = h-flip), col 22; `$7F:B000` is the full-map shadow
  uploaded at round start. The theme-1 result matches the old
  data/frame_theme1.txt rows 3/4-20/24-27 exactly and adds rows 28-31.
  **`$08D8` is per theme** (Phase 5, D6): bit 4 of the loader's flag
  byte, `$80:CA15[2 * theme + vs]` (80:CAA1..CAA7), which is set for
  1P themes 1, 2, 7, 8, 11 and 13 and clear for 3, 4, 5, 6, 9, 10, 12,
  14, 15 and CHALLENGE (byte 30), and in versus set with a computer
  (loader theme 2, byte 5) and clear for two humans (theme 1, byte 3)
  -- so the forest's tree trunks (theme 5, `theme_r09.png`) stand the
  same way round on both sides, and the port, which mirrored every
  theme's right-hand pillar, now reads `pb_bd_flags` (emitted from the
  read's own signature) in `FrameBake`.
- **Backdrop animation** (`sub_00D223`, 80:D223..D2D8; Phase 5, D6;
  `lua/fx76_bdscroll.lua`). Called every in-play frame from
  80:BD20 -- after the clear test at 80:BC9F and before the pause
  toggle at 80:BDFC, so a paused frame (which re-enters at
  `loc_00BDBD`) skips it -- and gated on the intro counter `$098C`
  being zero. Bits 0-1 of the same flag byte, kept in `$08D6`
  (80:CA9A..CA9D), pick what it does to `$7FD184`, the VOFS
  `sub_00862F` copies into BG2's middle band (screen lines 32-165, the
  HDMA table at `$80:9BAB`) and BG3's top and bottom bands (lines 0-31
  and 166) each frame; the loader zeroes `$7FD184/86/88` and `$0990`
  at round start (80:CA3B..CA4A).
  - **0** (most themes, all of versus): static.
  - **1** (themes 2 and 3, 1P -- rounds 93-99 and 16-22): the drift.
    `$7FD188` += 0x10 a frame, folded to a triangle (`BPL` / `EOR
    #$FFFF`), masked, `>> 6`, plus one, added to the accumulator
    `$7FD186`; `$7FD184` = the accumulator's high byte (80:D242..D269).
    So the scroll creeps at a speed that swells and ebbs over a 4096-
    frame cycle. The mask is `AND $7F00` (80:D253) -- an ABSOLUTE
    read of `$80:7F00`, which nothing on the cartridge answers, so
    the open bus hands back the operand's own high byte for both
    bytes: effectively `#$7F7F`, which is what the accumulator's
    steps in `bdscroll.log` fit (see `BD_ANIM_MASK`).
  - **2** (theme 13, 1P -- rounds 51-57; the test is `LSR`, so a 3
    would do the same): a ten-frame counter in `$7FD188`'s low byte
    steps `$7FD184` through 0, 64, 128, 192 (80:D2A3..D2C6) -- the
    map's four stacked eight-row frames (rows 6-7, 14-15, 22-23 and
    30-31 are one drawing, rows 0-5, 8-13, 16-21 and 24-29 the four
    phases of it), an animation by scrolling.
  - **The clear waits for the scroll to come home.** With `$0990` = 1
    (80:BC9F, the frame the field empties) a value-0 theme opens the
    gate (`$0990` = $8000) at once (80:D289); a drifting theme walks
    the scroll on by two lines a frame until it wraps to zero
    (80:D27A..D287 -- 128 frames when it was already there); a
    stepping theme keeps stepping until a phase lands on zero
    (80:D29D..D2A1). Only then does `$098E` count.
  - **Which band moves**: `bd_t2_0040.png` against `bd_t2_0200.png`
    (the log's `$7FD184` 3 and 0x1C) shifts by exactly 25 lines in
    screen lines 32-165 and by nothing in 0-31 or 166+, in the columns
    outside the field -- BG2's top band is at VOFS 0 and whatever BG3
    scrolls there is not visible content.
  - **Ported: all of it** (`BdAnimStep`, `bd_gate`, `BdScrollCompose`,
    lp_main.c), the state machine and the gate one frame for one frame
    and the scroll as a compose: the 256-row backdrop image (all 32 map
    rows now, map line 0 wrapped to row 255) supplies screen lines
    32-165 from `(line + $7FD184) & 255` whenever the scene composite
    is rebuilt, the pillars are drawn over it as the static BG1 they
    are, and `$7FD184` sits in the scene key so a change rebuilds.
    **Shipped off for now** (Makefile `BDSCROLL ?= 0`; the code's own
    `LP_BDSCROLL` default is on): the port's playfield is a cached
    composite of the backdrop and the resting bubbles (`scene_img`,
    docs/perf.md), and the drift changes `$7FD184` on roughly two
    frames in three, so on those twenty-one rounds the composite is
    rebuilt on most frames -- the cost the cache was built to remove.
    Measured (`PROFILE=1 BDSCROLL=1 SCENE=round FROM=16`, the drift's
    fast stretch): 52-81 ms a frame, 12-19 fps, against 17 ms off;
    the rebuild's cost is the resting bubbles, not the band copy. Off,
    those rounds show the scroll's rest position and keep the
    original's clear timing. (The band is read through all 256 rows,
    so for these themes FrameBake leaves the frame out of the image
    and BdScrollCompose draws it over the composite: rows 168-255
    come round mid-screen, and the PPU shows BG2 there, not BG1's
    bottom trim.)
- **Wheel chars**: raw copy `sub_00CCA1` X=$83:89A2, 0x330 words ->
  VRAM word $40 = 4bpp chars 4..0x36 (char 0x37 stays blank); the
  `$83:8000` codec stream is the VS-mode wheel (80:CC92). The 8bpp
  pillars of theme 1 use CGRAM 41-46 (row 2), not row 0.

## Graphics helper routines (bank $8F, args in DP $B0..$C6)

- `sub_0F8206`: copy tilemap to VRAM. B0=width, B2=height(rows),
  B4=value ADDED to every map word (tile/palette bias), B6=nonzero →
  row-reversed copy with `EOR #$4000` (X-flip) — mirrored halves.
  C0=src long ptr, C4=VRAM word addr; dest advances $20 words/row.
- `sub_0F8275`: build/copy 32-wide map block (used with B2=$1C=28
  rows for full screens), src C0, dest offset C4.
- `sub_0F8EBF`: decompress B0 tiles from [C0] to WRAM $7F via the
  mask+fill codec. `sub_0F81E4`: CGRAM upload (B2 colors from [C0]).
- Raw 32x32 tilemap in ROM at `$8E:B75F` (file 0x7375F, words biased
  +$800 at upload, dest $5800): a *different* screen's starfield
  (ending/attract candidate — chars $30.., not the title's $D2/$F6).

## Shot resolve: the pop and drop sweeps (SOLVED; port: pb_game_sweep, FX in lp_main.c)

The handler table at `$80:9FED` has 17 shot states. The three that
matter here run after a bubble sticks, and none of them does its work
in one frame.

- **State 3, `80:A3DB`** counts the marked colour group and pays the
  pop score from `$85:BDB2` (`sub_05BD1A`), then hands to state 4.
- **State 4, `80:A750` — the pop sweep.** `$0892,Y` walks the grid
  index `(r << 4) | (c << 1)` DOWNWARD from 0xDE, so bottom row first
  and right to left within a row. Unmarked cells (the group mask at
  `$7F:D400`) are skipped inside the frame; the first MARKED one is
  cleared, credited two on the attack gauge (`80:A796`), given its
  burst, and then **the routine returns** — one popped bubble a frame.
  With the sweep exhausted, `80:A7B5` pays `sub_00AB57`'s debit and
  moves to state 5.
- **State 5, `80:A7BF`** is its own frame: `sub_00D5D0` marks what no
  longer hangs from the ceiling, re-arms `$0892,Y` and enters state 6.
- **State 6, `80:A7DB` — the drop sweep.** The same shape, one FALLING
  bubble a frame, each crediting `sub_00ABAD` and spawning a faller.
  At the end `80:A857` pays the drop table ONCE with the count the
  sweep finished on (`$0896,Y`) and goes to state 7.

The two objects each sweep spawns:

- **`sub_00E13E` (burst)**, stepped by `sub_00E18D` (frame wraps at
  0x12 = 18) and drawn by `sub_00E1B4` as four 16x16 sprites.
  `((frame - 2) >> 1) & 6` picks one of four steps, four frames each;
  the step indexes `$80:E07D` for the quarters' offsets and `$80:E0BD`
  for their tiles and flips, over the colour's own base word at
  `$80:E05D`. Slots: `$7F:D800` frame, `$7F:D900` art, `$7F:DA00` /
  `$7F:DB00` x and y. Anchor x `$80:E075[$0824*2|$0822]`.
- **`sub_00DDC1` (faller, kind 0)**, moved by `80:DE90`: 0x30 into the
  8.8 velocity each frame, velocity into y, slot freed once y passes
  0xE000. It reuses the ball's own sprite attr (`$80:9E92` into
  `$7F:F200`), so it needs no art of its own. Slots: `$7F:F100`
  velocity, `$7F:DC00` kind, `$7F:D600` / `$7F:D700` x and y.
- **`sub_00DF19` (the popped bubble, kind 2)**, called at `80:A782`
  one instruction after the burst — so a popped bubble spawns TWO
  objects. Same slots, same anchor, but the velocity starts at
  **0xFC7F**, upward, and the art is its own: `sub_00DF79` walks
  `$80:DFA4[(colour - 1) * 8 + step]`, four words a colour, eight
  frames a step (`$7F:DD00` frame, `$7F:DE00` step, `$7F:DF00` the
  colour's base). Two tiles a colour used twice, the second pair
  carrying the attribute's flip bits, so the four steps are tile A,
  tile B, then both rotated 180°.

- **`sub_00DE13` (the garbage carrier, kind 1)**, called by the versus
  rain -- see below. Its velocity is the DISTANCE to the cell with bit
  15 set (`80:DE53`), its y starts at `0x20 + 0xB0` whatever the target
  is, and its art is the ball's own again.

`80:DE90` dispatches on the kind: 0 falls straight to the gravity arm,
2 (and up) runs `sub_00DF79` first (80:DEAF) and then the same gravity,
and 1 takes its own arm at `80:DED4` -- sets `$09D0` to 0xFFFF, counts
the velocity DOWN by 8 until it goes non-negative and frees the slot,
moves x by `(v & 0x1F)` (>= 0x18 left, >= 8 right, else left) and RISES
0x800 a frame.

## Versus garbage: the volley flies up (SOLVED; port: pb_game_rain_fly)

Shot state 11 (`80:A5B5`) drops `$0892,Y` by one and calls
`sub_00A8E8` -- **one garbage bubble a frame**, the same cadence the
sweeps have. `sub_00A8E8` FALLS THROUGH into `$80:A943`; they are one
routine. It picks the column (a saturated volley fills them in order,
otherwise a pseudo-random one this volley has not used), walks the
column's offsets at `$80:A9AD` for the last empty cell, rolls a colour
through `sub_05893D` / `sub_0C82E8`, writes it into `$7F:D200`
(80:A98C), takes the cell's position from `sub_00A886` and calls
`sub_00DE13`.

So the cell is in the grid at once, but the CANVAS does not get it
until the carrier arrives:

- `$B6` = `(0xB0 - the cell's y) >> 3`, the flight in frames. Zero (a
  cell less than one step up) means the caller blits the ball straight
  away at `80:A99F`; a negative distance means no carrier at all
  (`80:DE49`).
- otherwise `sub_00AA16` queues {countdown, colour, position} in ten
  slots at `$7F:F000` / `$7F:F040` / `$7F:F080` / `$7F:F0C0` (the
  second player's are 0x20 higher). `LDX #$0012` down in twos, and the
  loop never tests slot 0 -- a full queue lands on it.
- `sub_00AA68`, called every frame of state 11 (80:A5C1), counts each
  slot down and blits ONE arrival a frame. A slot whose turn comes
  while another is appearing is stored as `$BA` = 0xFFFF and taken
  next frame, which is why a slot is tested for sign as well as zero.
  `$B8` collects whether anything is still queued, and 80:A5C4 keeps
  the machine in state 11 while it is -- so a volley holds the
  launcher exactly as a sweep does.
- The queue and the carriers are separate tables: a queue slot is free
  the moment its countdown runs out (80:AA20), whatever its carrier is
  doing, and a full queue overwriting slot 0 loses only that blit, not
  the carrier. The port keeps them apart too (`pb_rain_t.q` / `.car`,
  since 2026-11-08); its carriers have ten slots of their own, more
  than the largest volley (7) needs, rather than sharing the objects'
  32 with fallers, where the original lets a carrier take over a
  non-carrier's slot when all 32 are in use (80:DE2D..DE36).

## The states past a landing (SOLVED 2026-09-04; port: `PB_POST_*` in game.h)

The shot machine `$80:9FED` runs ONE handler a frame on `$0852,Y`. What
the landing hands over to, in order, with the frame each costs
(`lua/out/vsatk.log` is the original's own per-frame trace of
`$0852`/`$08A2` and agrees with every line of this):

| state | handler | frames | what it does |
|---|---|---|---|
| 2 -> 3 | 80:A144..A1AC | the landing frame | writes the cell, `INC $08A2`, **parks the slot ball at `$E600`** (80:A153; 80:A1F1 on the orb/cage path), sets 3 |
| 3 | `sub_00A3DB` | 1 | `sub_00D4FC` counts the group; >= 3 pays `sub_05BD1A`, queues sound 6 (+ delayed 0x0B) and sets 4 with `$0892` = 0xDE; else `loc_00A41F` = 7 |
| 4 / 5 / 6 | `sub_00A750` / `A7BF` / `A7DB` | a bubble a frame | the sweeps (docs/assets.md 6); 6 ends with 7 (80:A85E) |
| 7 | `sub_00A426` | 1 | `$084E` = 0; the countdown `DEC $08D2` (skipped in demo 1 and the boss); at zero: sound 0x0A, `sub_00AB0C` cadence, `sub_009D06` (grid rows down one, `$0856` phase flip, the bubble-animation slots shifted by `sub_00FD30`), `sub_00829A` (the OPT scroll; `$08E2`++ in 1P only = the hidden rows). **Then 80:A46C..A474: 1P goes to 9; versus and CHALLENGE add the row width to `$08A2` and go to 8** |
| 8 | `sub_00A497` | a cell a frame | **versus/CHALLENGE only**: deals the vacated top row from the last column down (`$0892` from 0xC/0xE by 2), each through `sub_00DD17` (every colour, or the computer's mask), painting it on the canvas as it goes; then 9. The 1P top row stays `$FF` sentinels, which is what `lua/out/cmp_s08.bin` shows. **Live in the original (`lua/fx70_vscompress.lua`, `vscmp.log`, `vscmp_after30.png`)**: at the compress frame `$08A2` 47 -> 54, `$0856` flips, `$08CA` = 0x0C and the OPT words take `$A003`; then row 0 fills `06 03 03 04 07 02 03` one cell a frame over the next seven; on screen the whole stack is a row lower and the **new row sits where the old top row was -- no ceiling descends** (`$08E2`, the hidden-row count, only moves in `sub_00829A`'s 1P arm). A first run lost the round at that very frame: eleven straight shots had stacked a column to row 10, and the shift put it on the deadline. |
| 9 | `sub_00A4F3` | ceil(probes / 95) | the reach fill: `sub_00D71F` starts it on a private stack, `sub_00D704` resumes it; `$D8` counts every entry of `sub_00D77A` (rejected steps included, and EMPTY cells recurse) and suspends at 0x60, so 95 probes a frame. Only on completion: `$08AE` = mask, `$08B2` = popcount, cadence reload if `$08D2` is 0, then 10. A 38-bubble versus start field costs 6 frames |
| 10 | `sub_00A53B` | 1 | banks the opponent's attack; with a volley owed sets 11, otherwise **falls straight into 12** |
| 11 | `sub_00A5B5` | a bubble a frame | the volley (`sub_00A8E8`), then the carriers (`sub_00AA68`); `loc_00A5CF` reloads once `$B8` clears -- and sets `$0AAA` = -1 and state 16 instead when round 100 is next |
| 12 | `sub_00A5E3` | 0 (entered from 10/11) | **the reload**: slot ball back (`$085A/$085E` = 0x7F00/0xB400), on-deck rest (`$0866/$086A`), crew script `sub_00EAE2`, **`$0862` <- `$086E`** and the new on-deck colour dealt at 80:A61A with **no step of `$0332`** (or 0x0C once when `$0A5E` says so); then 16, or 15 in CHALLENGE when `$08A2` is down to 1 |
| 16 | `sub_00A6DC` | 1 | `$084E` = 0; in the fight the flap logic (docs/boss.md); then 0 |

So an ordinary no-pop shot on a full versus field empties the slot for
nine frames after the landing (3, 7, six of 9, and the reload in 10) --
the "ten frames with two balls" of the crew tile-set section, which
`fx66_shotballs.lua` measured at 19..28. **Port**: `post`/`post_n` in
`pb_game_t` and `pb_boss_t`, `post_step()` in game.c and
`boss_post_step()` in boss.c, `pb_reach_fill()` returning the probe
count, `slot_parked` for the draw, `PB_EV_RELOAD` for the crew and the
deal moved from the fire to the reload. `test_post_states` pins the
nine. State 8's dealt row runs in versus (`row_deal`, `row_mask` from
`pb_vs_round`): `pb_grid_compress` shifts the rows and the ceiling
count is put back, so the field gains a live row at the top rather
than losing one under the ceiling; `test_vs_row_deal` pins the cell a
frame, the width, the count and the row's place.

## Two bubble animations (SOLVED 2026-09-04; port: `land`/`glint` in pb_game_t, `DrawBubbleAnims`)

Uncited until the coverage report listed them: `sub_00FCE9`, `sub_00FD02`,
`sub_00FD30`, `sub_00FD75`, `sub_00FD92`, `sub_00FDB6`, `sub_00FE43`,
`sub_00FE91`, `sub_00FEBE` -- the slots `$09B8..$09E2` (cleared by
`sub_00FC7C` at round start). `sub_00FD75` steps both players' pairs
every round frame at 80:BD2C, ahead of the shot machine; `sub_00FE43`
builds their OAM -- **skipped while `$098A` is set (80:FE59..FE5C),
which is not only the clear sequence: `sub_00EF83` sets it as the
ROUND / READY card goes up at `$098C` = $78, `sub_00F052` and 80:F0AA
as the clear banner and the SEC/PTS card do, and `sub_00EF5B` (the
card layer's scroll-away) zeroes it at the intro's end (80:BC1A), at
CHALLENGE's GO teardown (80:BBAD) and at its refill (80:A673). So
neither animation shows under a card, the stepper running regardless.
Traced 2026-09-05 (`lua/fx82_panelflag.lua`: -1 through the card,
0 from the frame `$098C` hits 0, untouched by a HURRY UP;
`fx81_glintcard.lua`: no glint pixels while the card is up, on frames
its slot says it is on). Port: `panel_flag` / `PanelFlagStep` in
lp_main.c; until that date the port drew both over the cards.**

- **The landing sparkle.** At the landing `sub_00FCE9` (80:A135) stores
  the cell's pixel position + (`$50`/`$10`/`$90`, `$20`) and its grid
  index in `$09C4`/`$09CC`, and `sub_00FD02` (80:A160, after the grid
  write) arms it if that cell holds a bubble: `$09C8` = the cell,
  `$09C0` = the position, `$09BC` = 1 (timer), `$09B8` = -1 (frame).
  `sub_00FD92` each frame: cell empty -> off; `--$09BC`; at zero
  `$09B8++` and `$09BC` = **`$80:FE0B[$09B8]`** = 2, 4, 4, 4, 4, then 0
  = off. `sub_00FE91` draws frame f at `$09C0` - `$08A6`<<8 (the
  ceiling scroll) + **`$80:FE17[f]`** (`$FFFF` = hidden, else y<<8|x:
  0, 0, 0, `$0604`), tile|attr **`$80:FE21[f]`** = `$3625` (tile `$25`,
  8x8), `$361E` (`$1E`, 16x16), `$3728` (`$128`, 16x16), `$F625` (`$25`
  h+v flipped, 8x8), size **`$80:FE2B[f]`** (`$80` = 16x16) -- OBJ
  palette row 3, priority 3. Nineteen steps from the arm; frame 0's two
  are hidden.
- **The idle glint.** `sub_00FDB6` each frame: tracked cell `$09E0`
  empty, or timer `$09D8` idle, or the frame list spent -> **pick**
  (80:FDD7): `sub_05893D`, `($0332 & $7F) << 1`, minus `$A0` if >=
  `$A0`, plus `$10` = a grid index in rows 1..10; `$09DC` = its
  position (`sub_00A882` + `sub_00FCBF`), frame 0, timer
  **`$80:FE35[0]`**. Otherwise `--timer`; at zero `$09D4++` and timer =
  `$FE35[$09D4]` (6, 6, 6, then 0 = pick). `sub_00FEBE` draws, on the
  frames **`$80:FE3D[$09D4]`** is nonzero (1, 0, 1), **the cell's own
  ball sprite** (`$80:9E92[code-1] | $3000`, 16x16) over its canvas
  art -- colours 1..7 only, never while `$09D0` says a garbage carrier
  is in flight (80:DE9E/DED7), and in 1P only for the playing side
  (`CPY $0822`). So one random bubble at a time glints: sprite shading
  for six frames, off six, on six, then another. **Corrected
  2026-09-07: "glint" and "shading" undersell it.** The OBJ ball art is
  not the BG bubble with different highlights; it is the creature's
  SECOND FRAME -- the same outline, but 12-51 of the 168 pixels differ
  per colour, a mouth or an eye or a limb moved -- so on, off, on is
  the creature inside stirring twice. The port's `glint` naming stays
  (it is everywhere), but that is what it draws; `GLINTDIV`
  (docs/assets.md item 7) plays it on one pick in four.
- `sub_00FD30` (from the compress at 80:9D08) moves both trackers down
  a row (+`$10` on the indices, +`$0C00` on the positions).
- **Port**: `land`/`glint` in `pb_game_t`, stepped at the top of
  `pb_game_frame` (the glint's pick is a `$0332` draw, so its place in
  the frame is part of the sequence); tables emitted by `emit_cards`
  off the routines' own indexing instructions (`pb_ld_*`, `pb_gl_*`),
  the core reading them through `pb_anim_tabs.h`; `DrawBubbleAnims` in
  lp_main.c. `test_post_states` pins the nineteen steps. The boss round
  runs them through the same `pb_land_*`/`pb_glint_*` calls (the
  original's frame is the same frame).

## The GAME OVER screen (SOLVED 2026-09-07; port: `GameOverBuild`/`GameOverLeave` in lp_main.c)

"There is no GAME OVER panel" above is about the field: there is no
panel over it. There IS a GAME OVER screen, and every mode ends on it
-- seen on the console by the user and confirmed on the SNES in
BizHawk (`lua/fx83_gameover_1p.lua`, `fx84_gameover_ch.lua`,
`fx85_gameover_vs.lua`; `lua/out/go1p_*`, `goch_*`, `govs_*`). It
is the continue screen's own second form: `sub_0FB13D` with `$051A`
set jumps to loc_0FB1E5, which draws the GAME OVER lettering (an 18x2
block at map `$038E` from `$8D:FB89`, the sibling of CONTINUE?'s at
`$8D:FAF5`, same palette row, its word gaps the BG3 filler 0x10) and
calls `sub_0FB120`: portrait variant 5 of index `$04D4 & 1` (BUB or
BOB, the crying face) at side 6 + that of the card's destination
table, through `sub_0F992A`. `$04D4` is the screen's own B2
(8F:B271..B273), which is **who is playing**: the 1P/CHALLENGE entry
80:BA36..BA46 sets B2 = -1 if `$0822` (the player index, 2 when the
second pad started the game) is nonzero, else 0; the versus entry
8F:E824..E829 passes the card's `$04D4`, the menu's pad-2 flag via
`sub_0FE860` (8F:E87A). So BOB cries only for a second-pad game; the
port, whose menu has no second-pad start, always shows BUB (it took
`continues & 1` before 2026-09-07 and showed BOB after the first loss). The form is entered on NO in every mode
(8F:B49C..B4A7: `$051A` = the choice, music $22), and the no-credit 1P
entry goes straight to it (8F:B3B1..B3D5); the PASSWORD box
(`sub_0FB51B`) is drawn when the credit form still had a credit
(8F:B4BD..B4C2) or on that no-credit entry. It waits for a button, or
in the versus form (`$04DC` set: versus and CHALLENGE) 600 frames
(8F:B444..B457, `$04F0` to $258), then loc_0FB22B: 32 frames of
`sub_0F8410`, the record (`sub_05BAC1`), music $24 and RESULTS. The
port had gone to a bare password screen, to the mode menu or straight
to RESULTS; the passwords, the faces and the lettering come out of
`emit_vscard` now (`pb_vq_over*`, `pb_vo_*`).

## Demo 1's HOW TO PLAY panel (SOLVED 2026-09-07; port: `Ht*` in lp_main.c, pb_howto.h)

Found by the uncited-routine audit. With `$0A6E` == 1 (the first
attract demo) the round init runs `sub_05E970` (80:BB26): every BG
scroll shadow `$0368/$036A/$036C` = 0x40 (85:E984..E98D), so the
field, its frame and the backdrop all show 64 px left, and
`sub_05EAE4` (80:BD4C) takes 64 off every OAM x. The panel itself is a
32x32 map built at `$7F:E000` and DMA'd to VRAM $5800 (85:EA43..EA66):
`sub_05EBC7` lays the 16x20 border block (`sub_05EC9F`, picture 14's
four words -- corner, top/bottom edge, left/right edge, interior, the
far column h-flipped and the far row v-flipped) at col 23 row 4, the
header (picture 13, PLAY INSTRUCTIONS) at col 25 row 5 and the body
picture at col 24 row 8. Chars: the `$82:DA4E` stream (a block count,
then 150 blocks = 300 2bpp chars) to VRAM $1400, the map words biased
+$3E7F (85:EC46) -- palette 7, priority, char 0x27F + n, so word n is
stream char n - 1; palette 7's colours 1..3 from `$82:F12F` (the same
CGRAM words the in-play cards use). Pictures are raw map words at
`$82:ED05`, sized in bytes by `$85:EC67` with {w, h} at `$85:EC83`.
Captions: `$0A76` starts at 60 (85:EA6B); `sub_05EAEF` (80:F63B, every
frame) counts it down and at zero takes the next {picture, frames} of
`$8C:8094` -- 1x100, blank 4, 2x140, blank 4, 3x140, blank 28, 5x100,
blank 4, 6x160, blank 30, 8x130, blank 12, 9x170, blank 90, 10x220,
blank 58, 12x160, end -- rebuilding the block and resending map rows
8..13 (85:EB2E..EB4A). The controller is OBJ (`sub_05ED30`): 36 4bpp
tiles from `$82:D645` (48 in the stream, 0x480 bytes DMA'd) at VRAM
$7800 = OAM tile 0x180 + n, palette 6 from `$82:DA2E`; five sprite
lists at `$85:EDA2` of {y << 8 | x, tile | flips, size} records: the
button idle and pressed (anchor 192,141; pressed for six frames after
a fire edge in `$082A`, 85:ED41) and the stick neutral, left, right
(anchor 136,128; `$0828` bit 9 then 8). Demo 1 draws no HUD
(80:C00F..C013) and, like every demo, no ROUND card (`sub_00EF83`,
80:EF89). Verified on the SNES (`lua/fx87_demo1.lua`,
`out/demo1.log`, `demo1_*.png`): the port's border, header, every
caption body and the controller match the captures.

**The JP image has its own panel**, on the same routines. Its chars are
165 blocks (330 chars, which exactly fill the DMA), its pictures are at
`$82:EE75`, sized by `$85:EC50` with {w, h} at `$85:EC6C`, its captions at
`$8C:F0FE` and palette 7's colours at `$82:F333`. The header is seven
columns wide at col 27 (85:EBC3), and each of the twelve body pictures
takes its row from `$85:EC88` (85:EBD8..EBE0: 9, 10, 9, 9, 9, 9, 9, 9, 10,
8, 10, 10) where the US code has row 8 (85:EBF4). The extractor reads all
of this from the instructions that use it (`HT_TABLES` and its neighbours).

**A demo never clears.** 80:BB2E..BB39 biases `$08A2` by one when `$0A6E`
is nonzero, the line CHALLENGE takes through `$0A48`, so the count stops at
1 on an empty field and the clear sequence never starts. Demo 1 empties its
field, fires on and stacks up to the deadline, which is what its closing
captions narrate. Port: `pb_game_demo_colours` sets `endless`. Before
2026-11-06 the port won the round there and left, so no ROM showed those
captions.

Verified on 2026-11-06 (`lua/fx95_demo1_jp.lua`, `out/demo1_jp.log`,
`demo1jp_*.png`, and US `out/demo1.log`): each inked caption's text area,
taken at the last sample before it ends, is 100% within 8 levels of the
port's nearest frame, twelve captions on JP and nine on US.

**The panel shares its map with the backdrop.** The map at VRAM $5800 holds
the backdrop words too (`out/demo1_b_vram.bin`), so a panel word replaces
the backdrop word and its colour 0 shows CGRAM 0, (41, 56, 74) here, not
the art. Port: `HtWord` writes every pixel, colour 0 as `BD_PAL_BASE`.
Before 2026-11-06 the art showed through at the corners and edge columns,
343 pixels. Verified the same day over the whole panel rectangle, 128 by
160: every caption sample matches within 8 levels on US and JP but three,
and those three are sampling. Two catch the button in its pressed pose,
which the port also shows in other shots. One is a caption's first frame,
still on the previous map.

**Rotation demo 3 compared** on 2026-11-06 (`lua/fx96_demo3.lua`, US,
round 19; slot 2 is the versus demo the port drops): the field evolves the
same way, the score reaches 1,313,580 on both, one ball is left, and the
900 frames (`$0384`, 80:80FA) then run out into RESULTS. It leaves a ball, so
it never reaches the clear test. Demos 4 and 5 were not compared.

Port: `ht_on` (StartRound, demo 1 only) puts pf_dx at -64,
BackdropBuild bakes the map eight columns left with the frame coming
round (BG1's 32-column map wraps, so the bottom trim's first columns
show under the panel), `HtBake` paints the border and header into the
backdrop image and `HtBodyBuild` the body (each word writes all its pixels),
dropping the scene cache; `HtFrame` runs
the script and the button hold from the replay's own pad word;
`HtDrawController` draws the two sprite lists last. The panel's three
colours take the card palette's slots and the controller's fifteen
the versus gauge's, both free in 1P.

## The pre-compress tremble (SOLVED 2026-09-07; port: `tremble_step` in game.c, `pf_dy` in lp_main.c)

Found by the uncited-routine audit (`tools/cited.py` over the coverage
report): `sub_00D2E4` (80:D2E4..D32F), which `sub_00BE5F` runs every
frame no card is up (80:BFE1..BFEE, `$098C`/`$0990` clear). The boss
round pins `$08D2` at 8 (80:D2E9). At 3 or more shots to the compress
it zeroes `$08A6,Y`, `$08AA,Y` and `$0834,Y` (80:D2F7..D303). Under 3:
the first frame latches `$0834` = 9 and queues sound $09 ten frames on
(80:D309..D31A -- the sound docs/audio.md had as "the first compress");
every frame `$08AA` steps and `$08A6` is 0 on the frames whose count
has the low bits `8 * $08D2 - 1` clear, 2 otherwise (80:D31D..D32B).
`sub_0083E5` (from `sub_0083C1` at 80:BFF2) adds `$08A6` to the
compress offset and writes it into all twelve OPT words at `$7FD1C0`,
so the field's BG columns scroll **up 2 px**; the OBJ rows 11-13
(80:F702, 85:E26C), the landing sparkle (80:FE96) and the glint
(80:FECD) subtract it from their y. Nothing else reads `$08A6`: the
shot, the fallers, the bursts, the crew and the wheel stay put.

Those OBJ rows sit exactly on the field's lattice, which settles a note
left by the uncited-routine audit. `sub_05E25C` (85:E25C) takes (80, 164)
from `$85:E30B` and steps 12 px across and 12 px down, the BG's own pitch.
`lua/fx91_row11.lua` pokes yellows into row 11 at `$08D2` = 8, so
there is no lift: OAM reads x 98, 134 and 158 at y 164, and matched against
the BG yellows of the same frame every offset is a multiple of 12 down and
6 across. A bubble landing in row 11 with the lift on shows 2 px off the BG
for that reason alone. The port's one lattice, `pb_cell_y(r) - 6`, gives
the same 164.

So with two shots to go the field rides 2 px high and drops to its
place for one frame in sixteen; with one shot to go, one in eight; the
compress clears it. Verified on the SNES (`lua/fx86_tremble.lua`,
`out/tremble.log`: `$08A6` 0 at `$08AA` 16, 32, ... then 200, 208,
...; `tremble_0042..44.png`: the ceiling bar and every resting bubble
2 px lower on the drop frame, the walls and launcher unmoved).

Port: `pb_game_t.tremble/tremble_t/tremble_warn` stepped after the
shot machine (the landing that takes the countdown under 3 lifts the
field on the same frame, as f0027 of the log has it), not under the
round card; `PB_EV_COMPRESS_WARN` carries the sound. `pf_dy` (set with
`pf_dx` by `LnSelect`) shifts the ceiling, the canvas bubbles, the
sparkle and the glint; the scene key holds the lift, so each change is
a rebuild -- two per drop, ~45 ms apiece on the console, which the user
found awful there: **shipped off**, Makefile `TREMBLEFX` (docs/assets.md
item 10); the warning sound stays. `TREMBLE=1` starts every 1P round three
shots from the compress; `TREMBLE=2` adds a lifted/dropped marker for
screen grabs, which is how the port's one-frame lag was found (1P's
`LnSelect(0)` ran after the compose, so a rebuild used the previous
frame's lift).

## PAUSE (SOLVED 2026-09-04; port: `PauseToggle`/`DrawPause` in lp_main.c)

- **The round loop's pad read** (`sub_00BE5F`, 80:BE98..BEAC) ORs each
  player's edge word `$082A` into `$083C` (Start, bit `$1000`) and
  `$083E` (Select, `$2000`); a computer's side is skipped. 80:BEAF..BEB8
  also keeps `$0A72` = Start HELD on either pad, the attract's exit.
- **80:BDF4 gates all of it on `$09FE`**: while that is set the loop
  jumps back to loc_00BB9B and 80:BDFC is never reached, so there is
  NO pause during a round's intro (`$09FE` = -1 from the module's
  entry at 80:B936 until `sub_00EF5B` zeroes it as the card scrolls
  away) or its clear sequence (`sub_00F052` / 80:F0A7 set it again).
  Port: `pad_block`, kept beside `panel_flag` (2026-09-05; the port
  paused anywhere before).
- **80:BDFC..BE5C is the pause.** On `$083C`: `$0840 ^= $1000`;
  `sub_00C218` with A = the new `$0840` -- **its only caller** -- sends
  the sound driver `(0, 2, $94)` to pause the music or `(0, 2, $14)` to
  resume it (the "hurry tempo" reading of that op was wrong), then on
  pause `sub_00C499` (1P) / `sub_00C4AF` (versus): `sub_00C4CB` hides
  the OAM slots the table at `$80:C475` / `$80:C487` lists (`{count,
  slot*4}` pairs: 1P = 16 at 84, 16 at 48, 4 at 124, 4 at 64 -- the
  bursts and fallers, the orb effects, the shot's and launcher's balls)
  and `sub_00C4EB` writes **four 16x16 PAUSE sprites** at OAM 84..87:
  y `$60`, x `$60,$70,$80,$90` (versus: `$20..` and `$A0..`, one word
  each side), tiles `$14E, $160, $162, $164` with `$0902`'s attribute
  (the hurry banner's palette row 5). Then `sub_00C26E` **saves the BG2
  shadow's field columns (rows 1-23, 12 words from column 10) into
  `$7E:3100..` and ZEROES them** -- the bubbles, the ceiling and the
  canvas vanish and the backdrop shows through; `sub_00C3A9` copies them
  back on resume. Verified live (`lua/fx69_pause.lua`,
  `lua/out/pause_10.png`, `pause.log`): `$0840` = `$1000`, `$083A`
  = -1, the twelve map words 0, OAM 84..87 = `6060 3B4E / 6070 3B60 /
  6080 3B62 / 6090 3B64`, and `$0332` still stepping every vblank.
- **While paused** the loop is `loc_00BDBD`: `sub_05F439` (versus gems),
  wait a frame, `sub_05DEFF`, the pad read, `$083A` = -1,
  `sub_05DE88` (keeps the object OAM hidden), `sub_00C20D` (redraws the
  PAUSE sprites), and `sub_0C8B37` records the frame's edge word
  `$0104`, if any, into an **eight-word ring** at `$0AEE..$0AFC`
  (`$0AFE` the index, wrapping) -- except on the Start frame itself.
  `sub_0C8B13` clears the ring as the pause starts.
- **On resume** `sub_0C8B58` compares the ring, slot for slot from 0,
  with two sequences: `$8C:8B9B` = **B A L A B A R A** returns 1 and
  `loc_00BE2F` **toggles the aim tracer `$09FC`**; `$8C:8BAB` = **Up
  Left Down X Y B A** (+ an empty slot) returns 2 and, in CHALLENGE
  only, toggles `$0B00` into `$0ABC,X` -- the computer takes the game
  over. These are the "debug keys" the completion bonus's `$09FE`
  bypasses.
- **Port**: `paused`, `pause_ring`, `tracer_on` in lp_main.c; Start on
  either pad toggles it in 1P, the fight and versus (the port's old
  "Start leaves the match" exit is gone -- the original has none);
  `DrawFieldCells`/`FxDraw`/`DrawSideSprites`/`LnDrawRest` blank what
  the original hides, `DrawPause` puts the sprites up (`pb_ps_cells`,
  `PB_PS_X/Y`, `pb_ps_vs_x` from `emit_cards`, read off the routines).
  The music command has no counterpart in the sound library, so the
  track stops and restarts (declared; Phase 4 of the finishing plan
  gives the library a resume). The CHALLENGE sequence waits for that
  mode.

## The loss, to the continue screen (SOLVED 2026-09-04)

`sub_00F272`'s 1P arm (80:F2DC..F34E): music 0, sound `$11` (also into
`$0B02`, which silences the delayed follow-up sound), `sub_00F5C1`
hides the launcher balls, `sub_00FAE8` builds the grey ball, and the
fade loop `loc_00F329` greys a bubble a frame (`sub_00F416`) until
`$09E8` goes negative. **Then `sub_00F5F3` with X = `$3C` holds sixty
frames** -- each a full frame of the crew, objects and boss drivers --
and the routine returns to the round exit, where 80:BA36 counts the
continue and enters `sub_0FB26C`. Nothing waits for a button; a Start
held during a DEMO's fade sets `$0A40` and cuts it short (`sub_00F34F`).
**Port**: `PB_OVER_HOLD` 60 after `over_scan` reaches 0, then the
continue screen or the password, for a round and for the fight alike;
the port's own PUSH START prompt is retired.

## Random numbers (SOLVED 2026-09-04; port: `pb_rng_t` in src/pb.h)

- **`$0332` is the game's one random word.** `sub_05893D` (85:893D..894D)
  is `LDA $0332 : ASL : ASL : SEC : ADC $0332 : STA $0332` = **x * 5 + 1
  over sixteen bits**. The vblank code steps it once a frame (85:843E,
  right before the sound ring's drain); nothing else writes it, and the
  boot's WRAM clear leaves it zero -- so from power-on it is a function
  of the frame count and the draws taken. Callers mostly `JSL
  sub_05893D` and then read `$0332` (or the A it comes back in) their
  own way:
  | site | what it takes |
  |---|---|
  | `sub_00DC65` the deal (80:DCA0..DCC4) | no step of its own: `A = $0332 >> 1`, `XBA`, `EOR $0332`, `>> 2` = the dividend into `$4204`; divisor = the mask's popcount; **remainder `$4216`** picks the nth set bit. **An empty mask becomes `$FF` and the divisor 8** (80:DC86..DC91), so a field with nothing reachable deals any colour. |
  | 80:9E5B / 9E6A (round start, after the reach fill `sub_00A4D6` at 9E58) | step, deal (slot ball); step, deal (on-deck ball) -- each handed to `sub_05EE5A`, which in an attract demo (`$0A6E` >= 1) substitutes the demo's own colour via `loc_0C823A` |
  | 80:A61A (the reload, state 12) | deal, **no step** |
  | 80:D8E7 (`sub_00D8E0`, a level's nibble 9) | step, deal from `$08AE` = the record's leading byte (docs/levels.md) |
  | 80:DD55 (`sub_00DD17`, a versus starting bubble) | step, deal from the forced mask |
  | 80:A903 (a garbage column) | **no step**: `($0332 >> 2) & 7`, less one unless zero |
  | 80:A974 (a garbage colour) | step, `& 7`, plus one; in the boss round (`$0AAA`) again while it is 1 |
  | 80:A69D (state 15, the CHALLENGE deal-in) | step, `& 7`, plus one |
  | 80:F484 (`sub_00F47B`, a versus banner's motion) | step, `& 3` |
  | 80:FDD7 (`sub_00FDB6`, the idle bubble glint's cell) | step, `(& 0x7F) << 1`, minus 0xA0 if >= 0xA0, plus 0x10 = a grid index in rows 1..10; rolled again while that cell is empty |
  | 85:F8DF (the computer's aim error) | step, `$0332 & 4`, `CLC : SBC #2` = that less three: +1 or -3 |
  | 85:FB97 (`sub_05FB93`, the computer's threshold roll) | step, `($0332 >> 2) & 0xF`, carry = at or above the parameter |
- **Port**: `pb_rng_step()` / `pb_rng_mix()` (src/pb.h), one `pb_rng_t`
  owned by lp_main.c and stepped at the top of every frame; every core
  entry that draws takes the pointer (`pb_game_init/frame`,
  `pb_level_load`, `pb_vs_match`, `pb_boss_init/frame`, `pb_ai_frame`,
  `pb_rain_one`). The `entropy` byte and its three little LCGs are gone.
  The password key (`$0334 & 0x1F`, a frame counter, not this word)
  still takes the platform's `ENTROPY()`.

## The intro (SOLVED 2026-09-04; port: `IntroBuild`/`IntroFrame` in lp_main.c, `emit_intro` -> pb_intro.h)

`sub_0F9B91` (US $8F:9B91, JP $8F:9A9C; the JSL at file
0x15, bounded by the title's JSL at 0x19) is not a page list: it is a
**MODE 7** scene. Read off the module's own instructions:

- **Setup** (8F:9B91..9C4E): `$2100` = $80, `sub_0F8068` (sets `$2105`
  = 7), `sub_0F80A6` with $B0 = $AAAA, `$211B/$211D` zeroed, `$09A2..
  $09A8` = 0, `$09AA` = 128, `$09AC` = 112, `INC $09AE`. The NMI writer
  85:83D0..841A sends `$09A2` to M7A, `$09A4` to M7B, `$09A6` to M7C,
  `$09A8` to M7D, `$09AA/$09AC` to M7X/M7Y while `$09AE` is set; `$211A`
  is never written (wrap, but with A <= 1.0 every sample lands inside
  the picture). Then the picture: `sub_0F8EBF` decompresses the chained
  stream at `$8A:F0E2` (count word $0092 first: 146 codec blocks, so a
  decoder is handed src + 2) with $B0 = $49 = 73 tiles of 64 bytes,
  `sub_0F81B7` DMAs the 0x1240 bytes to the tile bytes at VRAM 0
  (`$4301` = $19, high bytes), `sub_0F8275` writes the 32x28 map at
  `$8A:F84F` to the map bytes at VRAM 0 (row stride $80). Palette:
  `sub_0F81F7` (count $B0, **byte** index $B2 into the CGRAM shadow
  `$061A`, colour $B4) fills 16 entries from 0 with $7C00 blue.
  `$051A` = 5, `$051C` = $28, `$04D2` = 0, brightness `$0384` = $0F.
- **Loop** (loc_0F9C50): wait a frame, `INC $04D2`; from `$04D2` >= $32
  (50) Start/A/B (mask $9080) on pad 1 `$0100` or pad 2 `$0106` sets
  $B0 = -1 and leaves. Then by phase:
  - 5 (8F:9C95): `DEC $051C` while positive (41 frames of blue); then
    `sub_0F81E4` loads nine colours from `$8A:FBCF` at entry 0 (white,
    then eight blues $7C21..$7FB9: the mark's anti-aliasing ramp) and
    `sub_0F81F7` seven whites at byte index $12 = entries 9..15 (the
    TAITO letters' seven greys-to-be). Pixel values 1..8 are the mark,
    9..15 the letters, 0 the backdrop (CGRAM 0 = white).
  - 4 (8F:9CCE): `$09A2 += 4`, mirrored into `$09A8`, until $100 (64
    frames; the picture grows from a point at (128, 112) to 1:1); then
    `$051C` = $20.
  - 3 (8F:9CEC): `DEC $051C`; on even counts `sub_0F835A` steps entries
    9..15 one RGB component each toward `$8A:FBE1` ($3DEF..$6F7B), never
    below the target; at zero `$051C` = $60.
  - 2 (8F:9D23): `DEC $051C` to zero (96 frames), then `$053C` = $20.
  - 1 (8F:9D34): `sub_0F8410` over entries 0..15, every component one
    step down floored at 0 (32 frames, to black), `DEC $053C` to zero.
  - 0 (8F:9C7E): `$0384` = $80 (blank), one frame, RTL; the title
    module follows.
- Verified with `lua/fx71_boot.lua` (`lua/out/boot.log`,
  `boot_NNN.png`, VRAM/WRAM dumps at phases 4/3/2): the decode equals
  VRAM's tile bytes and the map its map bytes; the CGRAM shadow holds
  the nine colours and the seven whites at 9..15; the timeline is blue
  to f152, zoom f160..216, text f224..248, hold to f344, fade f352..376,
  title f408. Sampling the picture with X = CX + (A * (x - CX)) >> 8
  (and Y alike, A = D, B = C = 0, HOFS = VOFS = 0) reproduces the
  frame the original shows for the *previous* frame's `$09A2` to within
  0.6% of pixels at A = $30 and 0.07% at A = $F0 (the rest is the
  screenshot's colour rounding at the anti-aliased edges).
- **Port.** `tools/extract_pb.py` `emit_intro` locates every constant by
  signature inside the module and emits `src/pb_intro.h` (73 tiles, the
  map, both palettes, the fills, the phase lengths, the centre). The
  Loopy has no mode 7: `IntroDraw` computes the zoom a pixel at a time
  (the axes separate because B = C = 0), unpacking one source row from
  its tiles and stretching it, copying an output row whose source row
  repeats, and only when the scale changed -- the fades are palette
  work through `LP_PalSet`. Colour 0 is the backdrop and the port's
  index 0 cannot hold a colour, so it lives at index $19 and fades with
  entry 0. The original's loop runs once a vblank; the render here can
  take longer than one, so `IntroFrame` steps the state once per vblank
  elapsed on `LP_ClockMS()` (60 a second) and draws once. Music: none
  (the original plays nothing here either).

## The opening (SOLVED 2026-09-04; port: `OpeningBuild`/`OpeningFrame` in lp_main.c, `emit_opening` -> pb_opening.h)

The title module `sub_0F9EE3` does not start on the title. It copies
its argument `$B0` into `$04D2` (8F:9EE3) and, after its uploads, tests
it at 8F:A09C: zero -- the intro's natural end, which does `STZ $B0`
from frame 50 on -- runs the **character cards**; anything else (the
intro's skip leaves -1) jumps to the title proper at `loc_0FA291`. So
Start on the Taito mark skips both. Read off 8F:9EE3..A28E:

- **Uploads** (8F:9F32..A098): the card layer's 786 2bpp tiles from
  the chained stream at `$89:8000` (count word $189 = 393 blocks) DMA'd
  to VRAM $2008 = **tile 1** of the layer whose chars sit at $2000
  (`$210C` = $22; the text layer, palettes 0..7 = CGRAM 0..31); the
  title's logo chars to $0010, starfield chars to $0D20, sprites to
  $6000; twenty colours from `$89:CB15` at CGRAM 0 (**BUB's card**),
  thirty-two zeros at byte $40 (rows 2..3, so the logo's row 2 starts
  black), thirty-two from `$8A:F0A2` at byte $80, forty-eight OBJ
  colours from `$89:D905` at byte $100; the 24x12 logo map to BG1 cell
  (3, 4). `sub_0F8130` (JSL at 8F:9F05) had already copied the four
  text colours from `$8D:F3F7` to `$0652` = CGRAM 28..31 -- that is the
  loader `TT_TEXT_PAL` used to lack (D2). `$212C/$212D` = $0114 (main
  BG3 + OBJ, sub BG1), `$2130` = $02, `$0388` = $05 (the CGADSUB shadow,
  85:8423: colour math on BG1 and BG3, add).
- **Entry** (loc_0FA0A4): OAM slots 0..2 = the name, three 16x16
  letters at (104, 186), (121, 186), (138, 186), tiles 0/4/0 = B U B,
  attr $30 (palette 0, priority 3); counters `$04D2..$04DC`, `$04F0`
  zeroed; brightness $0F.
- **Loop** (loc_0FA0F3), once a frame: Start/A/B (mask $9080) on
  `$0104` or `$010A` -> the title. `INC $04DC`; at $174 (372) -> the
  title. If `$04D2` is zero, the **script** at `$8F:9D53` (indexed by
  `$04D4`, words to $FFFF) steps: low nibble -> `$04D2` (frames), high
  bits + `$89:ABD5` -> a **20x20 map** written by `sub_0F830B` to the
  shadow map `$7E:2000` at byte offset $CC (32 words wide: cell (3, 6),
  pixel (48, 24)); `$04D4 += 2`, and at $26 (the 19th step) twenty
  colours from `$89:CB3D` at 0 (**BOB's card**) and slot 1's tile -> 2
  (the O). Maps are $320 bytes apart: faces 0..6, the two hatched
  BUST-A-MOVE cards 7..8, the empty card 9; BUB's palette follows map 9
  directly. Past $FFFF (loc_0FA12F): the first time, slots 0..1 become
  the two dots (tiles 6/8 at (112, 88), (128, 88)) and slot 2 hides;
  then maps 7 and 8 alternate every 8 frames on `$04F0` bit 15. Else
  `DEC $04D2`. Then the **blink**: when `$04D6` is zero the next word
  of `$8F:9DA1` ({$20, $60, $34, $60, $18, $20, $04}, to $FFFF) loads
  and `$04DA ^= $10` -> `$212C` (OBJ on/off; on at entry, so the name
  starts hidden); `DEC $04D6`. From `$04DC` >= $14C (332):
  `sub_0F83B5` steps CGRAM 32..47 one component up toward `$8E:9CE9`
  (the logo's row) and `sub_0F844E` steps 1..18 one component toward
  $4A54 (the backdrop grey), `$0388` = $45 (half add); at $15C (348)
  `$212C/$212D` = $0405 (main BG1 + BG3, sub BG3). So the logo fades
  in ADDED onto the dissolving card, then sits at a HALF blend over
  the grey until 372, when `loc_0FA291` hides slots 0..1 and builds
  the title proper (the shadow ovals: `sub_0F84B8` compositions at
  `$8F:9E1D`, anchors (32, 168) and (192, 168), OAM slot 32 on -- the
  `TITLE_SPRITES` writer, D2).
- Verified with `lua/fx73_cards.lua` (`lua/out/cards.log`,
  `cards_NNNN.png`, dumps on both faces): the decode equals VRAM's
  bytes from $4010, the CGRAM shadow BUB's then BOB's twenty colours
  with the text colours at 28..31; `$04D2` counts 8 down per step,
  `$04DA` flips $0114/$0104 on the blink list, the title at f780 =
  f408 + 372.
- **Port.** `emit_opening` reads everything above by signature inside
  the module (the chars through `title_offsets`' upload walker, dest
  $2008) into `src/pb_opening.h`. `OpStep` is the loop pass;
  `OpeningFrame` steps it once per vblank on the clock like the intro
  and redraws only on a change (a card is 400 cell blits). OBJ rows go
  to palette $80.. as on the title. The colour math is reproduced
  exactly without any: the PPU applies no math to the backdrop
  (CGADSUB bit 5 clear) and, for a transparent subscreen pixel, adds
  the fixed colour ($2132 = 0) with no halving -- so the logo shows
  only over the card's strokes in the add phase and full over its flat
  grey in the half phase. Under the logo the card is only ever maps 7/8
  (palette group 2, entries 8..11) or transparent, so the 5 x 16 pixel
  pairs get palette entries of their own ($30..$7F, free during the
  opening), recomputed as the two fades step, and `OpLogoDraw` writes
  the logo's pixels as pair indices over whatever card pixel they
  cover. `sub_0F844E` has a quirk the port keeps: its red branch does
  `DEC` then falls into the `INC` (8F:84A8..84A9), so a red component
  above the target never comes down -- the hatch stays pink through
  the fade on the original too.

## CHALLENGE RECORD (SOLVED 2026-09-04; port: src/challenge.c, `ChallengeStart` in lp_main.c)

The menu's third entry (loc_008255): `$0A46 = $0A48 = 5`, then
`sub_00B8E9` exactly as a 1P game. `$0A48` is the mode flag every gate
below tests; `$0A46` is a number the compress cadence adds. Read off
every reader of the two (the list is the mode's whole footprint):

- **Round start**: 80:B93C zeroes the computer flags `$0ABC/$0ABE`;
  `sub_05E8E8` (80:BAB5) sets **`$0A46 = 4`** (85:E8F0; the menu's 5 is
  overwritten), zeroes `$0A5A/$0A5C/$0A60`, the tracer `$09FC`, and
  `sub_05E903` the per-colour table `$0A4A..$0A58`. 80:B91E zeroes the
  counter `$0972`. **Theme**: 80:CA61 hands the loader `$0F` -- the
  sixteenth entry of the 16-entry tables (the flower theme) that no
  round group names. **Music**: 80:BB5F picks table entry 6 of
  `$80:C5CF`, id **$28** (the "past the table" entry of the audio
  catalogue). No per-round sample swap (85:FEC7).
- **The field**: `sub_00D813` takes the versus arm (80:D81F ->
  loc_00D906): 38 cells, rows 0-4 from `$80:DB19`, a colour each from
  `sub_00DD17` with the reachable mask forced to $FF (80:DD21; the boss
  test at 80:DD3F is the only other arm). 80:BB36 then `INC $08A2` --
  the bubble count carries a +1 bias for the whole game, so it never
  reaches 0 and the 1P clear sequence never starts. The 1P refill of
  the freed rows is skipped (80:D0D8).
- **Cadence**: `sub_00AB0C` at loc_00AB3C: `$08D2 = $08B2 + $0A46`
  (the reachable-colour count plus the bonus; 9 = 5 + 4 on the probe's
  first field). A compress goes on to state 8 (80:A46C) and deals the
  vacated top row like versus (`sub_00A497`, mask $FF).
- **Counting**: `sub_05E8D1` -- `SED`, `$0972 += 1`, capped at $9999 --
  from the pop sweep (80:A78D), the drop sweep (80:A82E) and an orb
  zone's kill (85:E5EC): the HUD's BUBBLE counter and the
  record. `sub_05E91E` (80:A77A, 80:A81F) with A = the colour: the
  per-colour word `$0A4A + 2 * (colour - 1)`, `$0A5A` and `$0A5C`;
  at `$0A5A` = $100 it clears and **`$0A46` steps down** (85:E948:
  DEC, and below 1 back to 2); a colour reaching $30 = 48 clears the
  whole table (85:E957..E966) and nothing else reads it. `$0A5E` is
  only ever zeroed (80:BAEE, 80:A612, 85:E963); its 80:A60D arm (next
  colour $0C) is dead.
- **The HUD** (80:C018..C04D, before the 1P parts at loc_00C051): two
  `sub_00D3D6` calls with `$B2 = $1C15` -- values $0012 at map cell 16
  and $1134 at cell 20, a nibble a cell, `sub_00D43B` blanking leading
  zeros and adding $E6 -- spell B U B B L E in glyphs 22..25 of the HUD
  char stream (whose count word is $1A = 26, not the 24 the extractor
  took); then `sub_00D343` writes the four BCD digits of `$0972` at cell
  $19 = 25 with base $1CE6, no blanking: `BUBBLE 0000`.
- **The cards**: the intro's card point (80:BBC2 -> `sub_00EF83`, its
  $0A48 arm loc_00EFE8) draws panel **$0B READY** at shadow $254; the
  intro's end (80:BC09) draws panel **$0C GO** (`sub_00F03B`, $BE = 1:
  no re-position) and starts `$0AEC` at 1; at $3C (80:BBA3..BBAD)
  `sub_00EF5B` -- which is not a card drawer but the card layer's
  scroll-away (`$09B4 -= $E800 - $E000`) -- takes it off. The port's
  panel indices are 9 and 10 (`PB_CD_READY_PANEL/GO_PANEL`).
- **An emptied field**: state 12 (the reload, 80:A62B) finds
  `$08A2 - 1 == 0`: `$0A46` steps down twice to a floor of 2
  (80:A63F..A64E: 4 -> 2), `$0892 = $0896 = 0`, state **15**
  (`sub_00A661`): `$084E` = 0 every frame (no shot in progress, so no
  hurry-up), `$0896 += 2`; below $F0 nothing (120 frames of empty
  field), at $F0 `sub_00EF5B`, from $F2 a cell a frame -- `$0892 =
  $0896 - $F2` in the original's row-in-the-high-nibble form, rows 0..3,
  the inset row's eighth cell skipped by the parity test at
  80:A682..A69B, colour = `sub_05893D & 7 + 1` (the raw RNG), drawn by
  `sub_00A886`/`sub_008744`, `INC $08A2`; at $132 state $10 and play
  resumes. The next compress countdown is what the reload computes.
- **Input and the computer**: 80:BE8E reads the pad regardless of
  `$0ABC` -- but the pause sequence Up Left Down X Y B A (`$8C:8BAB`,
  `sub_0C8B58` = 2) flips `$0B00` into `$0ABC,X` in this mode only
  (80:BE19..BE2A): the computer takes the game (level 1 to the AI).
- **The loss**: the same deadline (`$098E` negative at loc_00BD66),
  though only tested with the shot state idle (80:BD5C..BD64); the
  fade, then 80:BA36 with **`$B0 = $0A48 = 5`** into `sub_0FB26C` --
  which tests `$04DC` only for zero: the screen is the **versus
  CONTINUE?** (no credit spent, 8F:B45C; no CREDIT line, 8F:B4B8; the
  600-frame timeout of 8F:B449 that takes the cursor's choice). At the
  screen's fade-out (8F:B245) `sub_05BAC1`'s arm 85:BADF..BB24 compares
  `$0972` with `$0B58`, then the score with `$0B5A/$0B5C` on a tie, and
  a win stores both and sets bit 3 of `$0B5E` (RESULTS marks the
  section red). YES (80:BA4A, $B0 = 0) is loc_00B8ED, the game again;
  NO runs RESULTS first (8F:B263, inside the continue screen's exit,
  which then forces `$B0` = 1) and returns to the main task, which
  follows the game with `JMP loc_008004` (80:8276): the intro. The same
  holds for 1P (80:8211) and versus (80:8252): every RESULTS reached
  from a game is followed by the intro whether or not Start cut it
  short; only the attract cycle's RESULTS (loc_008196) goes to the
  title on Start. Ported 2026-09-06 (`rs_from_game`).
- **RESULTS** section 3: `$0B58` as the four-digit item 6, the score as
  item 7.
- Verified with `lua/fx74_challenge.lua` (`lua/out/challenge.log`,
  `ch_NNNN.png`): $0A46 5 -> 4 at the start, 38 + 1 cells, `$08D2` = 9,
  GO from f232 for 60 frames, READY before it, pops and drops in the
  counter, the compress adding a row of 8, the loss to CONTINUE? and a
  YES restarting.
- **Port.** `pb_ch_start/pb_ch_frame` (src/challenge.c) wrap the 1P game
  object: the field through `pb_vs_deal_start` (loc_00D996 serves both
  modes), `row_deal` from mask $FF, `cadence_base` = `$0A46`, the
  counters off `PB_EV_POP/FADE_POP/DROP`, state 15 as `deal` with the
  original's `$0896` count, `endless` on the game so the core never
  declares a clear. The theme is `PB_BD_CH_THEME`/`PB_FR_CH_THEME`
  (the extractor now emits the tables' sixteenth entry), the HUD's
  label glyphs are read off 80:C01D..C03F (`pb_hud_ch_label`), the
  cards are the panels; the continue screen is `VsContinueBuild(2)`,
  whose timeout (missing until now in the versus form as well) is
  `PB_VQ_TIMEOUT` off 8F:B454. The record has its own save block.

## Sound (SOLVED 2026-09-05; docs/audio.md)

The SPC700 driver, its upload, its port protocol, its sequence format
and every 65816 site that writes the sound ring are in docs/audio.md;
the ids are named in src/pb_sound_ids.h and the ring is
platform/lp_sfx.c. Two earlier readings corrected there: the ring's
bytes are {class, slot, id} -- `$B4` is the SLOT (every in-game effect
goes to slot 9, music to slot 0) and `$B6` the id -- and sound $0F is
the ROUND card's, $10 the intro's end and the reload's.

## Tracer status / open items

- 26,228 instructions traced from RESET + $80:8000 (2026-09-04), 462
  routines reached, 9 unresolved sites, 14 warnings.
- **Coverage report** (added 2026-09-04): `dis65816.py --report
  routines.txt` lists every routine reached (callers, instructions,
  bytes) and every unreached ROM range outside the data anchors, and
  `tools/cited.py routines.txt docs/*.md README.md` diffs that against
  the routines the docs cite. First run: **281 of the 462 reached
  routines are cited somewhere, 181 (17,294 bytes) are not** -- that
  list is the unread-code queue for the finishing plan. The largest
  uncited four (1172/1172/1172/1044 bytes at 80:9631/9186/8CDB/88B0)
  are the unrolled canvas blitters behind the cited table `80:88A1`.
  Unreached ROM outside the anchors is 369,507 bytes, nearly all
  graphics/data banks ($81 112 KB, $88 64 KB, $8C 97 KB, $8A 39 KB);
  bank $80 has 22,971 unreached bytes and bank $85 23,174 -- those two
  figures are where unread code can still hide.
- `--table BB:AAAA:N[:long]` seeds a pointer table the trace cannot
  enumerate itself (none needed so far: the four `(abs,X)` tables are
  found on their own).
- ~~Unresolved: `JML [$038C]` targets~~ resolved (Phase 5, F3): the
  pointer has no writer in the image and the reset zeroes it, so the
  hook is dead; see `sub_05847E` at the top of this file.

## Frame comparison of played rounds (2026-11-07)

`./pbhost plan R` picks a round's shots with the port's own logic. `tools/replay_gen.py` turns the
plan into `src/pb_replay.h` for a `REPLAY=1 SCENE=round FROM=R` build, and `lua/fx104_replay.lua`
plays the same plan on the original with its colours poked, screenshotting every frame. Each port
shot is then searched in those frames. Build with `GLINTDIV=1 POPDIV=1 POPVS=0 TREMBLEFX=1 HURRYHOLD=0`,
or the approved speed deviations swamp the score.

On US rounds 1, 3, 5 and 8, each cleared, and round 1 lost, every aim, score step and shot state
matched the original, up to the frames listed below. Not reproduced:

The boss runs this way too (`./pbhost planboss`), but only as far as its first volley: the
garbage bubbles land by the random stream, so the fields then differ.

The long ending is compared by `lua/fx106_ending.lua` (from post99.State, the field
forced clear) against `SCENE=edlong`. On 2026-11-07 that found the chest scene's backdrop: CGRAM 0
is the starfield's dark navy (`$0844`), fading with it, where the port showed black. Stages 0, 2,
4 and 5 are exact or nearly. The credit window of stage 3 still differs in its sprites, and
stage 1's sparkles are random; the mid and short forms are not compared yet.

CHALLENGE and two-human versus also run this way, from the fields the original dealt
(`./pbhost plan 0 FIELD`, `./pbhost planvs FIELD`, `PB_MODE=ch` or `vs`) with the compress
countdown held. The original drops frames in versus, so the script skips lag frames. The
CHALLENGE plan does not clear its field, as the greedy pick cycles; `SCENE=chbonus` shows the
SPECIAL BONUS panel instead.

- **The on-deck ball's slide**: attribute $1000 (80:9ED8) puts it behind the backdrop layers, and
  here it is simply not drawn, though the original shows it past the sack'''s edge.
- **The glint**: `$0332` advances 16 to 19 steps per 8 frames on the original, against the port's
  vblank step and picks, so the glint's random bubble differs. Which second caller makes up the
  difference is not traced. A deal is unaffected in kind.
- **The floor**: falling bubbles disappear behind the floor on the original (nothing below line
  207) and not in the port. The priority bit behind that is not traced, so it is not ported.
- **Versus**: fallers stay over the launcher, and both balls stay hidden on a win; not compared.
- **The draw order** of fallers, bursts and orb effects follows what the replay showed. The OAM
  numbers behind it are not traced.
