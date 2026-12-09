//
// Puzzle Bobble for the Casio Loopy
//
// Core types and constants. This header, like everything in src/, is
// hardware-free: it must compile for the SH-1 target and the host harness
// alike (see Makefile.host).
//
// Conventions follow the SNES original where they are observable, so that
// measured data drops in without translation:
//   - colour codes are the SNES's own grid codes (docs/levels.md):
//     2=red 3=yellow 4=green 7=blue, others as discovered; 0 = empty.
//   - the grid is the SNES's staggered layout: even rows hold 8 cells,
//     odd rows 7 (inset half a bubble on each side).
//

#ifndef PB_H
#define PB_H

#include <stdint.h>

#define PB_COLS 8          // cells in an even row; odd rows hold PB_COLS-1
#define PB_ROWS 16         // storage depth; play reaches fewer before losing
#define PB_ROM_ROWS 9      // rows stored per level in the ROM table

#define PB_EMPTY 0

typedef struct {
	// cell[r][c] = colour code, PB_EMPTY if vacant. Whether a row is
	// the 8-cell flush kind or the 7-cell inset kind depends on
	// (r + phase): the ceiling compress shifts every row down one and
	// flips the phase, exactly as the SNES engine does at $7ED200
	// (docs/levels.md).
	uint8_t cell[PB_ROWS][PB_COLS];
	uint8_t phase; // stagger phase, flipped by each compress
	uint8_t ceil; // rows swallowed by the ceiling (wall rows at top)
} pb_grid_t;

// Cells in row r of grid g: inset rows hold 7.
#define PB_ROW_INSET(g, r) (((unsigned) (r) + (g)->phase) & 1)
#define PB_ROW_CELLS(g, r) (PB_ROW_INSET(g, r) ? PB_COLS - 1 : PB_COLS)

typedef struct {
	uint8_t r, c;
} pb_pos_t;

// --- grid.c -------------------------------------------------------------

void pb_grid_clear(pb_grid_t *g);

// Number of occupied cells.
int pb_grid_count(const pb_grid_t *g);

// Neighbours of (r,c) in the staggered grid; fills out[] (max 6), returns
// how many are inside the grid. Phase-aware; wall/ceiling rows excluded.
int pb_grid_neighbours(const pb_grid_t *g, int r, int c, pb_pos_t out[6]);

// The ceiling compress: every row shifts down one, the stagger phase
// flips, and the top gains a wall row -- the SNES engine's own model.
// Returns 0, or -1 if a bubble was pushed out of storage (lost anyway).
int pb_grid_compress(pb_grid_t *g);

// Flood-fills the same-colour group containing (r,c) into out[] (capacity
// cap); returns the group size (which may exceed cap; out holds the first
// cap). Returns 0 for an empty cell.
int pb_grid_group(const pb_grid_t *g, int r, int c, pb_pos_t *out, int cap);

// Removes every bubble not connected to the top row (r=0). Returns how
// many fell. Call after any removal.
int pb_grid_drop_floaters(pb_grid_t *g, pb_pos_t *fell, int cap);

// The same two questions, answered WITHOUT removing anything, in the
// order the original's sweeps take cells: its grid index is
// (r << 4) | (c << 1) and both walk that downward from 0xDE, so bottom
// row first and right to left within a row. The caller removes them one
// a frame -- see pb_game_t's sweep, and 80:A750 / 80:A7DB.
int pb_grid_mark_group(const pb_grid_t *g, int r, int c, pb_pos_t *out,
                       int cap);
int pb_grid_mark_floaters(const pb_grid_t *g, pb_pos_t *out, int cap);

// Resolve a newly stuck bubble at (r,c): if its colour group is 3 or
// larger, remove the group and drop the floaters. Returns the number
// removed by the pop (0 if no pop; floaters counted via *dropped).
int pb_grid_resolve(pb_grid_t *g, int r, int c, int *dropped);

// Fire any special orbs (codes 9-11) adjacent to the cell the shot
// landed in: the orbs themselves are removed and listed in out[] with
// their codes, and the caller walks each one's effect SCRIPT a record
// at a time (pb_game_orb, and 85:E58E). Returns how many fired.
int pb_grid_orbs(pb_grid_t *g, int r, int c, pb_pos_t *out, uint8_t *codes,
                 int cap);

// The JP wild ball (code 12) landing at (r,c): the first neighbour names a
// colour, and every cell of it is listed in the order state 13 takes them.
// Returns how many, 0 with no neighbour.
int pb_grid_wild_mark(const pb_grid_t *g, int r, int c, pb_pos_t *out, int cap);

// One record of an orb's script: its delay and its offsets, both as the
// data holds them. Returns 0 past the last record. `aim_right` says
// which side of centre the aim sits, which is what the lightning bolt's
// direction follows (85:E40D).
int pb_orb_script_rec(int code, int aim_right, int i, int *delay,
                      int *dcol, int *drow);

// The cell a script offset names, from the orb's own (r0, c0). Returns
// 0 for a record that lands outside the field or on an empty cell --
// 85:E5FF and 85:E604 skip those and walk on.
int pb_grid_zone_cell(const pb_grid_t *g, int r0, int c0, int dcol,
                      int drow, pb_pos_t *out);

// What the water washes bubbles to is not fixed: the rarest colour on
// the field at the landing (pb_game_water_colour, docs/specials.md).

// The colours the player can still reach (sub_00D71F / sub_00D778): a
// flood fill through the empty cells, from just under the field, that
// records the colour of every bubble it runs into. Bit (8 - code), so
// bit 0 is colour 8 and bit 7 colour 1 -- the order the original's own
// deal walks ($80:D6E6). Codes 9 and up contribute nothing.
#define PB_REACH_ROW 11
unsigned pb_reach_mask(const pb_grid_t *g);

// The same fill, also counting how many times the original would have
// entered sub_00D77A: every probe, rejected or not, counts one, and
// $D8 suspends the fill for the frame when it would reach 0x60 -- so a
// frame does PB_REACH_BUDGET of them and state 9 lasts
// ceil(probes / PB_REACH_BUDGET) frames (80:D77A..D782, 80:A4F3).
#define PB_REACH_BUDGET 95
unsigned pb_reach_fill(const pb_grid_t *g, unsigned *probes);

// $0332, the one random number in the game. sub_05893D (85:893D..894D)
// steps it -- x = x * 5 + 1, sixteen bits -- once every vblank
// (85:843E) and before most draws; each draw then reads it its own way
// (80:DCA0 the deal, 80:A903 a garbage column, 80:A974 its colour,
// 80:F484 a banner's motion, 85:F8DF/FB97 the computer's rolls). The
// WRAM clear at power-on leaves it zero and nothing else writes it.
typedef uint16_t pb_rng_t;

static inline uint16_t pb_rng_step(pb_rng_t *r)
{
	*r = (uint16_t) (*r * 5u + 1u);
	return *r;
}

// 80:DCA0..DCA9: what the deal hands the divider -- the word shifted
// right once, byte-swapped, XORed with the word itself, then shifted
// right twice.
static inline uint16_t pb_rng_mix(uint16_t x)
{
	uint16_t t = (uint16_t) (x >> 1);

	t = (uint16_t) ((t << 8) | (t >> 8));
	t ^= x;
	return (uint16_t) (t >> 2);
}

#endif
