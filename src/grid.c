//
// Puzzle Bobble for the Casio Loopy
//
// The staggered bubble grid: neighbours, match groups, floater removal,
// ceiling compress.
//
// Layout matches the SNES live grid at $7ED200 (docs/levels.md): storage
// is uniformly PB_ROWS x PB_COLS; whether a row is the 8-cell flush kind
// or the 7-cell inset kind depends on (row + phase). The ceiling compress
// shifts every row down one slot, flips the phase and turns the top row
// into wall -- observed verbatim in the original engine.
//
// All iteration is explicit and bounded -- no recursion (the SH-1 stack is
// 8 KB and levels can be a hundred bubbles).
//

#include <string.h>

#include "pb.h"
#include "pb_levels.h"

void pb_grid_clear(pb_grid_t *g)
{
	memset(g, 0, sizeof *g);
}

int pb_grid_count(const pb_grid_t *g)
{
	int r, c, n = 0;

	for (r = g->ceil; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(g, r); ++c)
			if (g->cell[r][c] != PB_EMPTY)
				++n;
	return n;
}

int pb_grid_neighbours(const pb_grid_t *g, int r, int c, pb_pos_t out[6])
{
	// For a flush row, the diagonal neighbours in the inset rows above
	// and below are c-1 and c; for an inset row they are c and c+1.
	int d = PB_ROW_INSET(g, r) ? 0 : -1;
	int n = 0;
	int i;
	const int cand[6][2] = {
		{ r, c - 1 }, { r, c + 1 },
		{ r - 1, c + d }, { r - 1, c + d + 1 },
		{ r + 1, c + d }, { r + 1, c + d + 1 },
	};

	for (i = 0; i < 6; ++i) {
		int rr = cand[i][0], cc = cand[i][1];

		if (rr < g->ceil || rr >= PB_ROWS)
			continue;
		if (cc < 0 || cc >= PB_ROW_CELLS(g, rr))
			continue;
		out[n].r = (uint8_t) rr;
		out[n].c = (uint8_t) cc;
		++n;
	}
	return n;
}

// sub_00D778 (80:D77A..D812), the reachable-colour fill.
//
// The original recurses over six neighbours, carrying the column
// DOUBLED -- which is how it expresses the stagger: the four diagonal
// steps are +-1 in that doubled coordinate while left and right are
// +-2, and the cell a state names is `dcol >> 1`, because the index it
// builds is masked with `AND #$01FE`. The two parities therefore share
// one visited slot, and that sharing is part of the result: an arrival
// from the other side finds the cell already marked and stops.
//
// It starts at row 11 -- the deadline row, which is empty in any live
// round -- with the doubled column carrying the stagger phase, and it
// steps once outside either edge without marking (80:D787/D78E jump
// straight to the recursion), which lets the fill round the sides.
// A bubble ends that branch and contributes its colour; a wall cell
// (negative in the original, above the ceiling here) ends it silently.
unsigned pb_reach_mask(const pb_grid_t *g)
{
	return pb_reach_fill(g, NULL);
}

unsigned pb_reach_fill(const pb_grid_t *g, unsigned *probes)
{
	// One bit per cell, indexed the way the original indexes $7FD400.
	uint8_t seen[PB_ROWS][PB_COLS];
	// 112 cells at five more a cell: the fill may not drop an entry.
	struct { int8_t row, dcol; } stack[768];
	int sp = 0;
	unsigned mask = 0, n = 0;

	memset(seen, 0, sizeof seen);
	stack[sp].row = PB_REACH_ROW;
	stack[sp].dcol = (int8_t) ((g->phase ^ 1u) & 1u);
	++sp;
	while (sp > 0) {
		int row = stack[--sp].row, dcol = stack[sp].dcol;
		int col = dcol >> 1;
		int inside = 1;

		// 80:D77A: an entry counts before anything is checked, so
		// the rejected steps below cost the frame budget too. The
		// count and the colours both depend on the order, since the
		// first arrival's parity is the one a shared slot spreads.
		++n;

		// 80:D784..D799, in the original's order: the column is
		// checked first, and one step outside either edge still
		// spreads -- without a row check, and without marking.
		if (dcol == -1 || dcol == 15) {
			inside = 0;
		} else if (dcol < 0 || dcol > 14) {
			continue;
		} else if (row < 0 || row >= PB_ROWS - 2) {
			continue;
		}
		if (inside) {
			uint8_t v;

			if (seen[row][col])
				continue;
			seen[row][col] = 1;
			// Above the ceiling the original holds sentinel
			// cells, which stop the branch without a colour.
			if (row < g->ceil)
				continue;
			v = g->cell[row][col];
			if (v != PB_EMPTY) {
				if (v <= 8)
					mask |= 1u << (8 - v);
				continue;
			}
		}
		if (sp + 6 > (int) (sizeof stack / sizeof stack[0]))
			continue;
		// 80:D7C4..D80D recurses left, right, up-left, up-right,
		// down-left, down-right: pushed last to first, to pop in that
		// order.
		stack[sp].row = (int8_t) (row + 1);
		stack[sp++].dcol = (int8_t) (dcol + 1);
		stack[sp].row = (int8_t) (row + 1);
		stack[sp++].dcol = (int8_t) (dcol - 1);
		stack[sp].row = (int8_t) (row - 1);
		stack[sp++].dcol = (int8_t) (dcol + 1);
		stack[sp].row = (int8_t) (row - 1);
		stack[sp++].dcol = (int8_t) (dcol - 1);
		stack[sp].row = (int8_t) row;
		stack[sp++].dcol = (int8_t) (dcol + 2);
		stack[sp].row = (int8_t) row;
		stack[sp++].dcol = (int8_t) (dcol - 2);
	}
	if (probes)
		*probes = n;
	return mask;
}

int pb_grid_compress(pb_grid_t *g)
{
	int r, c, lost = 0;

	// Anything in the bottom storage row would fall off the model; the
	// caller's deadline check will have ended the round first in any
	// real game.
	for (c = 0; c < PB_COLS; ++c)
		if (g->cell[PB_ROWS - 1][c] != PB_EMPTY)
			lost = 1;

	for (r = PB_ROWS - 1; r > 0; --r)
		for (c = 0; c < PB_COLS; ++c)
			g->cell[r][c] = g->cell[r - 1][c];
	for (c = 0; c < PB_COLS; ++c)
		g->cell[0][c] = PB_EMPTY;

	g->phase ^= 1;
	if (g->ceil < PB_ROWS - 1)
		++g->ceil;
	return lost ? -1 : 0;
}

// Shared visited bitmap for the flood fills. One bit per cell; static
// rather than stacked (128 bytes of stack matters less than the principle:
// the core keeps its footprint visible).
static uint8_t visited[PB_ROWS][PB_COLS];

// Flood-fill from the ceiling row into `visited`: everything still
// hanging. Shared by the sweep that removes the rest and by the one
// that only marks them.
static void pb_grid_reach(const pb_grid_t *g)
{
	pb_pos_t stack[PB_ROWS * PB_COLS];
	int sp = 0;
	int r = g->ceil, c;

	memset(visited, 0, sizeof visited);
	for (c = 0; c < (int) PB_ROW_CELLS(g, r); ++c) {
		if (g->cell[r][c] != PB_EMPTY) {
			stack[sp].r = (uint8_t) r;
			stack[sp].c = (uint8_t) c;
			++sp;
			visited[r][c] = 1;
		}
	}
	while (sp > 0) {
		pb_pos_t p = stack[--sp];
		pb_pos_t nb[6];
		int n, i;

		n = pb_grid_neighbours(g, p.r, p.c, nb);
		for (i = 0; i < n; ++i) {
			if (visited[nb[i].r][nb[i].c])
				continue;
			if (g->cell[nb[i].r][nb[i].c] == PB_EMPTY)
				continue;
			visited[nb[i].r][nb[i].c] = 1;
			stack[sp++] = nb[i];
		}
	}
}


int pb_grid_group(const pb_grid_t *g, int r, int c, pb_pos_t *out, int cap)
{
	// Iterative flood fill over same-coloured neighbours.
	pb_pos_t stack[PB_ROWS * PB_COLS];
	int sp = 0, size = 0;
	uint8_t colour = g->cell[r][c];

	if (colour == PB_EMPTY)
		return 0;

	memset(visited, 0, sizeof visited);
	stack[sp].r = (uint8_t) r;
	stack[sp].c = (uint8_t) c;
	++sp;
	visited[r][c] = 1;

	while (sp > 0) {
		pb_pos_t p = stack[--sp];
		pb_pos_t nb[6];
		int n, i;

		if (size < cap)
			out[size] = p;
		++size;

		n = pb_grid_neighbours(g, p.r, p.c, nb);
		for (i = 0; i < n; ++i) {
			if (visited[nb[i].r][nb[i].c])
				continue;
			if (g->cell[nb[i].r][nb[i].c] != colour)
				continue;
			visited[nb[i].r][nb[i].c] = 1;
			stack[sp++] = nb[i];
		}
	}
	return size;
}

int pb_grid_drop_floaters(pb_grid_t *g, pb_pos_t *fell, int cap)
{
	// Mark everything reachable from the ceiling row, then sweep the
	// rest.
	int r, c, dropped = 0;

	pb_grid_reach(g);

	for (r = g->ceil; r < PB_ROWS; ++r) {
		for (c = 0; c < PB_ROW_CELLS(g, r); ++c) {
			if (g->cell[r][c] == PB_EMPTY || visited[r][c])
				continue;
			if (dropped < cap) {
				fell[dropped].r = (uint8_t) r;
				fell[dropped].c = (uint8_t) c;
			}
			g->cell[r][c] = PB_EMPTY;
			++dropped;
		}
	}
	return dropped;
}

// --------------------------------------------------------------------
// Special orbs (codes 9 flame / 10 lightning / 11 water). Behaviour is
// the measured original's (docs/specials.md): the fired shot sets off
// any orb in a cell adjacent to where it lands; effects apply BEFORE
// the colour-match resolve (a burned shot never pops), destroyed orbs
// do not chain, and a detached orb falls as a plain drop.

// One effect script (sub_05E58E). The offsets are from the orb's own
// cell, with the column doubled and the stagger parity in its bit 0 --
// the same addressing the trajectory tables and the deal's flood fill
// use -- and the stepper walks past an offset that leaves the grid
// (85:E5FF..E613). `fill` is what the cell becomes: empty for the two that
// destroy, a colour for the water's wash.
// One record of an orb's script (sub_05E58E's own walk over the list
// sub_05E358 armed): the four lists live in pb_levels.h, which only
// this file includes.
int pb_orb_script_rec(int code, int aim_right, int i, int *delay,
                      int *dcol, int *drow)
{
	const pb_orb_rec_t *s;
	int n;

	switch (code) {
	case 9:
		s = pb_orb_flame;
		n = PB_ORB_FLAME_N;
		break;
	case 10:
		// 85:E40D picks the script by which side of centre the aim
		// sits, so the bolt sweeps away from where you aim.
		s = aim_right ? pb_orb_lightning_left : pb_orb_lightning_right;
		n = aim_right ? PB_ORB_LIGHTNING_LEFT_N
		              : PB_ORB_LIGHTNING_RIGHT_N;
		break;
	case 11:
		s = pb_orb_water;
		n = PB_ORB_WATER_N;
		break;
	default:
		return 0;
	}
	if (i < 0 || i >= n)
		return 0;
	*delay = s[i].d;
	*dcol = s[i].dc;
	*drow = s[i].dr;
	return 1;
}

// The cell a record names. The bounds are the stepper's own (85:E5FF
// and 85:E604 test the doubled column against 0x0F and the row against
// 0x0E), and a record outside them names nothing -- the original loads
// 0xFFFF into $0A38 and walks ON, which is why this returns 0 rather
// than ending the script.
int pb_grid_zone_cell(const pb_grid_t *g, int r0, int c0, int dcol,
                      int drow, pb_pos_t *out)
{
	int base = c0 * 2 + ((r0 ^ g->phase) & 1);
	int col = base + dcol;
	int r = r0 + drow;
	int c = col >> 1;

	if (col < 0 || col >= 15 || r < 0 || r >= PB_ROWS - 2)
		return 0;
	if (r < g->ceil || c >= PB_ROW_CELLS(g, r))
		return 0;
	if (g->cell[r][c] == PB_EMPTY)
		return 0;
	out->r = (uint8_t) r;
	out->c = (uint8_t) c;
	return 1;
}

// sub_00A24E probes the six neighbours in THIS order and stops at its
// first match (80:A27B and the five BCS after it), so **exactly one orb
// ever fires** -- the register used to say every adjacent one did,
// which came from a measurement of a field that only ever had one.
static const int8_t orb_probe[6][2] = {   // doubled column, row
	{ -2, 0 }, { 2, 0 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 },
};

int pb_grid_orbs(pb_grid_t *g, int r, int c, pb_pos_t *out, uint8_t *codes,
                 int cap)
{
	int i;

	if (cap < 1)
		return 0;
	for (i = 0; i < 6; ++i) {
		pb_pos_t p;
		uint8_t code;

		// The bounds and the empty-cell skip are the zone
		// stepper's, which is 80:A2CA..80:A2EA over again.
		if (!pb_grid_zone_cell(g, r, c, orb_probe[i][0],
		                       orb_probe[i][1], &p))
			continue;
		code = g->cell[p.r][p.c];
		// 80:A2F2 matches anything >= 9. Code 12 is the boss's
		// cage, which 80:A17C sends to the hit path instead; the
		// port's boss is its own module and no level places a 12,
		// so only the three orbs are taken here.
		if (code < 9 || code > 11)
			continue;
		// The cell stays until the effect's first tick: 85:E3CC arms it as
		// the prepared cell, two frames off (85:E385).
		out[0] = p;
		codes[0] = code;
		return 1;
	}
	return 0;
}

// JP sub_00A230 with $B6 = 0, the same six probes taking the first bubble of
// any kind (80:A2CE..A2D2 skips the >= 9 test), then the state 13 walk of
// sub_00A321: every cell of that colour, from cell $DE down. CHALLENGE, the
// only mode that deals this ball, never has an orb in its field, so the arm
// at 80:A1F6 for a neighbour of 9 or more is not reachable and is not ported.
int pb_grid_wild_mark(const pb_grid_t *g, int r, int c, pb_pos_t *out, int cap)
{
	int i, n = 0, row, col;
	uint8_t code = PB_EMPTY;

	for (i = 0; i < 6 && code == PB_EMPTY; ++i) {
		pb_pos_t p;

		if (pb_grid_zone_cell(g, r, c, orb_probe[i][0],
		                      orb_probe[i][1], &p))
			code = g->cell[p.r][p.c];
	}
	if (code == PB_EMPTY)
		return 0;
	for (row = PB_ROWS - 3; row >= 0; --row)
		for (col = PB_COLS - 1; col >= 0; --col)
			if (g->cell[row][col] == code && n < cap) {
				out[n].r = (uint8_t) row;
				out[n].c = (uint8_t) col;
				++n;
			}
	return n;
}

// The order the original's sweeps take cells in: its grid index is
// (r << 4) | (c << 1) and both sweeps walk that DOWNWARD from 0xDE, so
// bottom row first and right to left within a row (80:A75F, 80:A7E4).
static int mark_order(const pb_grid_t *g, const uint8_t mark[PB_ROWS][PB_COLS],
                      pb_pos_t *out, int cap)
{
	int r, c, n = 0;

	for (r = PB_ROWS - 1; r >= 0; --r)
		for (c = (int) PB_ROW_CELLS(g, r) - 1; c >= 0; --c) {
			if (!mark[r][c] || n >= cap)
				continue;
			out[n].r = (uint8_t) r;
			out[n].c = (uint8_t) c;
			++n;
		}
	return n;
}

int pb_grid_mark_group(const pb_grid_t *g, int r, int c, pb_pos_t *out, int cap)
{
	pb_pos_t group[PB_ROWS * PB_COLS];
	uint8_t mark[PB_ROWS][PB_COLS];
	int size, i;

	size = pb_grid_group(g, r, c, group,
	                     (int) (sizeof group / sizeof group[0]));
	if (size < 3)
		return 0;
	memset(mark, 0, sizeof mark);
	for (i = 0; i < size; ++i)
		mark[group[i].r][group[i].c] = 1;
	return mark_order(g, mark, out, cap);
}

int pb_grid_mark_floaters(const pb_grid_t *g, pb_pos_t *out, int cap)
{
	uint8_t mark[PB_ROWS][PB_COLS];
	int r, c;

	pb_grid_reach(g);
	memset(mark, 0, sizeof mark);
	for (r = g->ceil; r < PB_ROWS; ++r)
		for (c = 0; c < (int) PB_ROW_CELLS(g, r); ++c)
			if (g->cell[r][c] != PB_EMPTY && !visited[r][c])
				mark[r][c] = 1;
	return mark_order(g, mark, out, cap);
}

int pb_grid_resolve(pb_grid_t *g, int r, int c, int *dropped)
{
	pb_pos_t group[PB_ROWS * PB_COLS];
	pb_pos_t fell[PB_ROWS * PB_COLS];
	int size, i;

	*dropped = 0;
	size = pb_grid_group(g, r, c, group, (int) (sizeof group / sizeof group[0]));
	if (size < 3)
		return 0;
	for (i = 0; i < size; ++i)
		g->cell[group[i].r][group[i].c] = PB_EMPTY;
	*dropped = pb_grid_drop_floaters(g, fell,
	                                 (int) (sizeof fell / sizeof fell[0]));
	return size;
}
