//
// Host harness entry point.
//
// Runs the hardware-free core natively under the sanitisers. Test layouts
// here are synthetic -- no ROM content is embedded in this repository.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pb.h"
#include "shoot.h"
#include "level.h"
#include "game.h"
#include "boss.h"
#include "pb_demo.h"
#include "pb_boss.h"   /* the ROM tables the boss tests reach into */
#include "password.h"
#include "vs.h"
#include "challenge.h"
#include "vsai.h"
#include "autoplay.h"

// $0332 for the tests: one word, stepped by the draws as the game's is.
static pb_rng_t rng;

// The bubble animations' tables, as the platform provides them.
#include "pb_cards.h"
#include "pb_anim_tabs.h"
uint8_t pb_anim_land_dur(unsigned frame)
{
	return frame < PB_LD_FRAMES ? pb_ld_dur[frame] : 0;
}
uint8_t pb_anim_glint_dur(unsigned frame)
{
	return frame < PB_GL_FRAMES ? pb_gl_dur[frame] : 0;
}
int pb_anim_glint_vis(unsigned frame)
{
	return frame < PB_GL_FRAMES && pb_gl_vis[frame];
}
#include "pb_vs.h"   /* the ROM tables the versus tests reach into */

#define PB_BOSS_WIN_BONUS_GUARD 10000000u  /* must NOT be paid twice */

static int failures;

#define CHECK(cond)                                                       \
	do {                                                              \
		if (!(cond)) {                                            \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__,    \
			       #cond);                                    \
			++failures;                                       \
		}                                                         \
	} while (0)

// Build a grid from ASCII rows ('.' empty, '1'..'9' colours); odd rows may
// be given with 7 characters.
static void build(pb_grid_t *g, const char *const *rows, int nrows)
{
	int r, c;

	pb_grid_clear(g);
	for (r = 0; r < nrows; ++r)
		for (c = 0; c < PB_ROW_CELLS(g, r) && rows[r][c]; ++c)
			if (rows[r][c] != '.')
				g->cell[r][c] =
				    (uint8_t) (rows[r][c] - '0');
}

static void test_neighbours_symmetric(void)
{
	int r, c, i, n;
	pb_pos_t nb[6], back[6];
	pb_grid_t g;

	pb_grid_clear(&g);
	for (r = 0; r < PB_ROWS; ++r) {
		for (c = 0; c < PB_ROW_CELLS(&g, r); ++c) {
			n = pb_grid_neighbours(&g, r, c, nb);
			CHECK(n >= 2 && n <= 6);
			for (i = 0; i < n; ++i) {
				int m = pb_grid_neighbours(&g, nb[i].r, nb[i].c,
				                           back);
				int j, found = 0;

				for (j = 0; j < m; ++j)
					if (back[j].r == r && back[j].c == c)
						found = 1;
				CHECK(found);
			}
		}
	}
}

static void test_groups(void)
{
	static const char *const rows[] = {
		"1122....",
		"112....",
		"3.......",
	};
	pb_grid_t g;
	pb_pos_t out[64];

	build(&g, rows, 3);
	CHECK(pb_grid_count(&g) == 8);
	// The 1s: (0,0),(0,1),(1,0),(1,1) -- 4 connected.
	CHECK(pb_grid_group(&g, 0, 0, out, 64) == 4);
	// The 2s: (0,2),(0,3),(1,2) -- (1,2) touches (0,2) and (0,3).
	CHECK(pb_grid_group(&g, 0, 2, out, 64) == 3);
	CHECK(pb_grid_group(&g, 2, 0, out, 64) == 1);
	CHECK(pb_grid_group(&g, 3, 3, out, 64) == 0);
}

static void test_floaters(void)
{
	// A hanging pair supported only through (0,4); removing it must
	// drop the pair below.
	static const char *const rows[] = {
		"....1...",
		"....2..",
		"....2...",
	};
	pb_grid_t g;
	pb_pos_t fell[16];

	build(&g, rows, 3);
	g.cell[0][4] = PB_EMPTY;
	CHECK(pb_grid_drop_floaters(&g, fell, 16) == 2);
	CHECK(pb_grid_count(&g) == 0);
}

static void test_resolve(void)
{
	// Sticking a third 5 completes a group; the 6 hangs off the group
	// alone and must fall with it.
	static const char *const rows[] = {
		"..55....",
		"..6....",
	};
	pb_grid_t g;
	int dropped = 0;

	build(&g, rows, 2);
	// No pop for a pair.
	CHECK(pb_grid_resolve(&g, 0, 2, &dropped) == 0);
	CHECK(pb_grid_count(&g) == 3);
	// Stick a matching bubble next to the pair: (1,3) touches (0,3).
	g.cell[1][3] = 5;
	CHECK(pb_grid_resolve(&g, 1, 3, &dropped) == 3);
	CHECK(dropped == 1);
	CHECK(pb_grid_count(&g) == 0);
}

static void test_full_grid_bounds(void)
{
	// Fill every cell with one colour: the group walk must visit all
	// cells exactly once and stay in bounds under ASan.
	pb_grid_t g;
	pb_pos_t out[PB_ROWS * PB_COLS];
	int r, c, want = 0;

	pb_grid_clear(&g);
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(&g, r); ++c) {
			g.cell[r][c] = 7;
			++want;
		}
	CHECK(pb_grid_group(&g, 0, 0, out, PB_ROWS * PB_COLS) == want);
	CHECK(pb_grid_count(&g) == want);
}

static int fly(const pb_grid_t *g, pb_shot_t *s, pb_pos_t *stuck)
{
	int frames;

	for (frames = 0; frames < 2000; ++frames)
		if (pb_shot_step(g, s, stuck))
			return frames;
	return -1;
}

static void test_shot_straight_up(void)
{
	pb_grid_t g;
	pb_shot_t s;
	pb_pos_t stuck;

	pb_grid_clear(&g);
	pb_shot_fire(&g, &s, 0, 4);
	// sub_00A01C indexes $81:8100 at the centre, where the cosine is
	// exactly zero: straight up carries no sideways drift, and there
	// is no flat spot -- one step off centre already moves.
	CHECK(s.vx == 0 && s.vy == -4 * 0x100);
	{
		pb_shot_t one;

		pb_shot_fire(&g, &one, 1, 4);
		CHECK(one.vx > 0);
		pb_shot_fire(&g, &one, -1, 4);
		CHECK(one.vx < 0);
	}
	CHECK(fly(&g, &s, &stuck) > 0);
	// Empty field: sticks on the ceiling row, at one of the two centre
	// cells (the launcher sits on the col 3|4 boundary).
	CHECK(stuck.r == 0);
	CHECK(stuck.c == 3 || stuck.c == 4);
}

// The landing comes out of the ROM's own table (sub_009D98), so these
// expectations are read straight off it: for the centre aim in stagger
// phase 0 the list probes r12c3, r11c3, r10c3 ... r5c3 ... and ends in a
// terminator whose landing cell is r0c4 with 0x11 frames.
// sub_00D71F/sub_00D778: the colours the player can still reach. The
// fill starts under the field and comes up, so a bubble is only in the
// mask if there is an empty path to it. Bit (8 - code), the order the
// original's own deal walks.
static void test_reach_mask(void)
{
	pb_grid_t g;

	// Nothing on the field, nothing to deal.
	pb_grid_clear(&g);
	CHECK(pb_reach_mask(&g) == 0);

	// A single bubble, in the open.
	pb_grid_clear(&g);
	g.cell[0][0] = 2;
	CHECK(pb_reach_mask(&g) == 1u << (8 - 2));
	CHECK(pb_cadence_shots(&g) == 1 + PB_DIFF_DEFAULT);

	// A bubble walled in on every side is not dealt. The fill rounds
	// the field's edges (the original steps one column outside without
	// marking), so it takes a real pocket to hide one: row 0 has no
	// row above it, and these four neighbours close the rest.
	pb_grid_clear(&g);
	g.cell[0][3] = 5;
	g.cell[0][2] = 3;
	g.cell[0][4] = 3;
	g.cell[1][2] = 3;
	g.cell[1][3] = 3;
	CHECK(pb_reach_mask(&g) == 1u << (8 - 3));
	CHECK(pb_cadence_shots(&g) == 1 + PB_DIFF_DEFAULT);

	// Open one of them and the colour behind comes back into play.
	g.cell[1][3] = PB_EMPTY;
	CHECK(pb_reach_mask(&g) == ((1u << (8 - 3)) | (1u << (8 - 5))));
	CHECK(pb_cadence_shots(&g) == 2 + PB_DIFF_DEFAULT);

	// The deal takes the nth set bit counting from colour 8 down, so
	// every draw is a colour that is actually out there.
	{
		unsigned i;

		for (i = 0; i < 64; ++i) {
			uint8_t v = pb_deal_colour(&g, (uint16_t) i);

			CHECK(v == 3 || v == 5);
		}
	}
	// Orbs are not colours and are never dealt (their table entries
	// at $80:D6E6 are zero).
	pb_grid_clear(&g);
	g.cell[0][0] = 9;
	CHECK(pb_reach_mask(&g) == 0);
	// ...but 80:DC86..DC91 deals from all eight when the mask is empty.
	CHECK(pb_deal_colour(&g, 0) == 8);
	CHECK(pb_deal_colour(&g, 7) == 1);
}

static void test_shot_prediction(void)
{
	pb_grid_t g;
	pb_pos_t land;
	int frames;

	// Empty field: the walk runs to the terminator -- the ceiling.
	pb_grid_clear(&g);
	frames = pb_shot_predict(&g, 0, &land);
	CHECK(land.r == 0 && land.c == 4);
	CHECK(frames == 0x11 * 2);

	// A bubble at r5c3 stops the walk at that record, whose landing
	// cell is r6c4 and whose count is 9.
	g.cell[5][3] = 4;
	frames = pb_shot_predict(&g, 0, &land);
	CHECK(land.r == 6 && land.c == 4);
	CHECK(frames == 9 * 2);

	// The rows the compress has swallowed count as occupied, which is
	// how the ceiling stops it.
	pb_grid_clear(&g);
	g.ceil = 3;
	frames = pb_shot_predict(&g, 0, &land);
	CHECK(land.r >= g.ceil);

	// Every aim, in both stagger phases, must land somewhere legal.
	{
		int aim, phase;

		for (phase = 0; phase < 2; ++phase) {
			pb_grid_clear(&g);
			g.phase = (uint8_t) phase;
			for (aim = -PB_AIM_MAX; aim <= PB_AIM_MAX; ++aim) {
				pb_shot_predict(&g, aim, &land);
				CHECK(land.r < PB_ROWS);
				CHECK(land.c < PB_ROW_CELLS(&g, land.r));
			}
		}
	}
}

static void test_shot_hits_pair(void)
{
	static const char *const rows[] = { "...55..." };
	pb_grid_t g;
	pb_shot_t s;
	pb_pos_t stuck;
	int dropped = 0;

	build(&g, rows, 1);
	pb_shot_fire(&g, &s, 0, 5);
	CHECK(fly(&g, &s, &stuck) > 0);
	g.cell[stuck.r][stuck.c] = s.colour;
	CHECK(pb_grid_resolve(&g, stuck.r, stuck.c, &dropped) >= 3);
	CHECK(pb_grid_count(&g) == 0);
}

static void test_shot_wall_bounce(void)
{
	// Hard right aim must come back off the wall and still land
	// somewhere legal on an empty field (the ceiling).
	pb_grid_t g;
	pb_shot_t s;
	pb_pos_t stuck;

	pb_grid_clear(&g);
	pb_shot_fire(&g, &s, PB_AIM_MAX, 2);
	CHECK(fly(&g, &s, &stuck) > 0);
	CHECK(stuck.r == 0);
	// And symmetric: the mirrored aim lands mirrored (same row, column
	// reflected across the strip).
	{
		pb_shot_t s2;
		pb_pos_t stuck2;

		pb_shot_fire(&g, &s2, -PB_AIM_MAX, 2);
		CHECK(fly(&g, &s2, &stuck2) > 0);
		CHECK(stuck2.r == 0);
		// Mirrored within one column: integer truncation (x>>8) is
		// not symmetric around the centre, so a boundary landing may
		// snap one cell off its mirror -- as on the original.
		{
			int mirror = PB_COLS - 1 - stuck.c;
			int d = stuck2.c - mirror;

			CHECK(d >= -1 && d <= 1);
		}
	}
}

static void test_levels_load(void)
{
	pb_grid_t g;
	int i;

	CHECK(pb_level_count() == 99);
	for (i = 0; i < pb_level_count(); ++i) {
		int n;

		pb_level_load(&g, i, &rng);
		n = pb_grid_count(&g);
		CHECK(n >= 3 && n <= 68);
		// Every level must be winnable in principle: all bubbles
		// anchored (no floaters at load).
		{
			pb_pos_t fell[128];
			pb_grid_t copy = g;

			CHECK(pb_grid_drop_floaters(&copy, fell, 128) == 0);
		}
	}
	// Level 1's known first row (colour-translated codes).
	pb_level_load(&g, 0, &rng);
	CHECK(g.cell[0][0] == 2 && g.cell[0][2] == 3 && g.cell[0][4] == 7
	      && g.cell[0][6] == 4);
}

static void test_compress(void)
{
	// The measured model: rows shift down one slot, the stagger phase
	// flips (a flush 8-cell row keeps all 8 cells in its new slot), and
	// the top row becomes ceiling.
	static const char *const rows[] = {
		"11223344",
		"1122334",
	};
	pb_grid_t g;

	build(&g, rows, 2);
	CHECK(pb_grid_count(&g) == 15);
	CHECK(pb_grid_compress(&g) == 0);
	CHECK(g.phase == 1);
	CHECK(g.ceil == 1);
	// Nothing lost; the old 8-cell row now lives in row 1, which with
	// the flipped phase is still an 8-cell row.
	CHECK(pb_grid_count(&g) == 15);
	CHECK(PB_ROW_CELLS(&g, 1) == 8);
	CHECK(g.cell[1][7] == 4);
	CHECK(PB_ROW_CELLS(&g, 2) == 7);
	CHECK(g.cell[2][6] == 4);
	// Everything still anchors to the (lowered) ceiling.
	{
		pb_pos_t fell[32];

		CHECK(pb_grid_drop_floaters(&g, fell, 32) == 0);
	}
}

// An orb effect is no longer a single call: the fired orb's script is
// walked a record at a time, each record its own delay apart, and the
// shot machine waits in PB_SWEEP_ORB while it runs (docs/specials.md).
// So drive the real thing and stop the moment the effect is done --
// before the floater sweep behind it, which these cases predate.
static int run_orbs(pb_grid_t *g, int r, int c, int aim_right,
                    int *destroyed, int *washed)
{
	static pb_game_t gm;
	int fired, i;

	memset(&gm, 0, sizeof gm);
	gm.grid = *g;
	gm.aim_side = (uint8_t) (aim_right != 0);
	fired = pb_game_orbs(&gm, r, c);
	for (i = 0; i < 4000 && gm.sweep.state == PB_SWEEP_ORB; ++i)
		pb_game_frame(&gm, 0, &rng);
	CHECK(i < 4000);   // the effect must finish
	*g = gm.grid;
	*destroyed = (int) gm.orb_destroyed;
	*washed = (int) gm.orb_washed;
	return fired;
}

static void test_specials(void)
{
	// The measured orb behaviour (docs/specials.md), re-creating the
	// fx3/fx4/fx5/fx8 BizHawk experiments in the core.
	static const char *const fx3[] = {
		"88888888",       // row 0 silver
		"5555555",        // row 1 purple
		"12693471",       // row 2 with the orb at (2,3)
		".73..26",        // flanks below
		".41...35",
	};
	pb_grid_t g;
	pb_rng_t keep;
	int destroyed, washed, fired;

	// Flame at (2,3), shot landing at (3,3): burns the upward fan of
	// nine and leaves everything below (fx3: 8200 = 1000 + 9*800).
	build(&g, fx3, 5);
	g.cell[2][3] = 9;
	g.cell[3][3] = 4;                      // the landed shot
	fired = run_orbs(&g, 3, 3, 0, &destroyed, &washed);
	CHECK(fired == 1 && destroyed == 9 && washed == 0);
	CHECK(g.cell[2][3] == PB_EMPTY);       // orb gone
	CHECK(g.cell[3][3] == 4);              // shot survives below
	CHECK(g.cell[2][0] == 1 && g.cell[2][5] == 4); // row 2 flanks live
	CHECK(g.cell[0][2] == PB_EMPTY && g.cell[1][1] == PB_EMPTY);

	// Lightning at (2,3) sweeps AWAY from the aim (85:E40D picks the
	// script by which side of centre it sits). Aiming right takes the
	// leftward list, which is what fx3-c10/fx4 caught.
	build(&g, fx3, 3);
	g.cell[2][3] = 10;
	g.cell[3][3] = 4;
	fired = run_orbs(&g, 3, 3, 1, &destroyed, &washed);
	CHECK(fired == 1 && destroyed == 3);
	CHECK(g.cell[2][0] == PB_EMPTY && g.cell[2][2] == PB_EMPTY);
	CHECK(g.cell[2][4] == 3 && g.cell[2][7] == 1); // right side intact
	CHECK(g.cell[0][0] == 8 && g.cell[1][0] == 5); // other rows intact

	// Aiming left takes the other list and the row clears rightward.
	build(&g, fx3, 3);
	g.cell[2][3] = 10;
	g.cell[3][3] = 4;
	fired = run_orbs(&g, 3, 3, 0, &destroyed, &washed);
	CHECK(fired == 1);
	CHECK(g.cell[2][4] == PB_EMPTY && g.cell[2][7] == PB_EMPTY);
	CHECK(g.cell[2][0] == 1);      // left side intact this time

	// Water at (2,3): washes the column below, through gaps, skipping
	// cells outside the orb's x-extent (fx5) -- to the rarest colour
	// on the field (sub_05E703): with three rows built, red is the
	// one colour with a single bubble, so red -- as fx5 saw.
	build(&g, fx3, 3);
	g.cell[2][3] = 11;
	g.cell[3][2] = 3;
	g.cell[4][2] = 4;
	g.cell[5][2] = 7;
	g.cell[3][3] = 6;                      // the landed shot
	fired = run_orbs(&g, 3, 3, 0, &destroyed, &washed);
	CHECK(fired == 1 && destroyed == 0 && washed == 3);
	CHECK(g.cell[3][2] == 2 && g.cell[3][3] == 2 && g.cell[5][2] == 2);
	CHECK(g.cell[4][2] == 4);              // outside the extent

	// The same water with BLUE (7) the one colour with a single bubble
	// -- row 2's (2,6) -- and every other colour at two or more: the
	// wash is blue, end to end through the effect. The draws it makes
	// are kept off the shared rng the later deal tests count on.
	keep = rng;
	build(&g, fx3, 3);
	g.cell[2][3] = 11;
	g.cell[3][2] = 2;
	g.cell[4][2] = 4;
	g.cell[5][2] = 6;
	g.cell[3][3] = 3;                      // the landed shot
	fired = run_orbs(&g, 3, 3, 0, &destroyed, &washed);
	CHECK(fired == 1 && destroyed == 0 && washed == 3);
	CHECK(g.cell[3][2] == 7 && g.cell[3][3] == 7 && g.cell[5][2] == 7);
	CHECK(g.cell[4][2] == 4);              // outside the extent
	CHECK(g.cell[2][6] == 7);              // the blue that decided it
	rng = keep;

	// A landing with no adjacent orb fires nothing (fx2 phase B).
	build(&g, fx3, 3);
	g.cell[2][3] = 3;                      // clear the layout's orb slot
	g.cell[2][1] = 9;
	g.cell[3][3] = 4;
	fired = run_orbs(&g, 3, 3, 0, &destroyed, &washed);
	CHECK(fired == 0 && g.cell[2][1] == 9);
}

// The boss round runs shot states 3 to 6 like any other: nothing in
// them tests $0AAA, and loc_00A1A9 sends a CAGE HIT to state 3 as well,
// so a shot that fires the boss still has its own colour group counted.
static void test_boss_sweep(void)
{
	pb_boss_t b;
	pb_pos_t land, nb[6];
	int i, n, seeded = 0, before, frames = 0, pops = 0;

	pb_boss_init(&b, 0, &rng);
	b.intro = 0;   /* not what these cases test */
	// Two of a colour beside where a straight-up shot settles, and
	// that colour loaded: the landing completes a group of three AND
	// touches the cage.
	pb_shot_predict(&b.grid, 0, &land);
	n = pb_grid_neighbours(&b.grid, land.r, land.c, nb);
	for (i = 0; i < n && seeded < 2; ++i)
		if (b.grid.cell[nb[i].r][nb[i].c] == PB_EMPTY) {
			b.grid.cell[nb[i].r][nb[i].c] = 4;
			++seeded;
		}
	CHECK(seeded == 2);
	b.loaded = 4;
	before = pb_grid_count(&b.grid);

	pb_boss_frame(&b, PB_IN_FIRE, &rng);
	for (i = 0; i < 400 && b.shot.active; ++i)
		pb_boss_frame(&b, 0, &rng);
	CHECK(!b.shot.active);
	// The cage fired...
	CHECK(b.hp == PB_BOSS_HP - 1);
	// ...the landing frame itself only parks the slot ball
	// (80:A153) and hands over to state 3...
	CHECK(b.post == PB_POST_GROUP);
	CHECK(b.slot_parked);
	CHECK(b.sweep.state == PB_SWEEP_NONE);
	pb_boss_frame(&b, 0, &rng);
	// ...which marks the group, not removes it: state 4 takes it one
	// bubble a frame.
	CHECK(b.sweep.state == PB_SWEEP_POP);
	CHECK(b.sweep.n == 3);
	CHECK(pb_grid_count(&b.grid) == before + 1);

	for (i = 0; i < 200 && b.sweep.state; ++i) {
		pb_boss_frame(&b, 0, &rng);
		++frames;
		if (b.events & PB_EV_POP)
			++pops;
	}
	CHECK(pops == 3);
	CHECK(frames > 3);        // the search and the close cost frames
	CHECK(pb_grid_count(&b.grid) == before - 2);
}

// The dead boss's cage (sub_0C8908): after the killing landing's own
// states, sixteen bursts in the $8C:8969 order, a mark frame, then the
// strays fall one a frame from the bottom right; no pops scored, no
// cage cell left, and the shot machine never fires again.
static void test_boss_cage(void)
{
	pb_boss_t b;
	pb_pos_t land;
	int i, bursts = 0, falls = 0, first = -1, cages = 0, r, c;
	uint32_t score;
	pb_rng_t lr = rng;

	pb_boss_init(&b, 0, &lr);
	b.intro = 0;
	b.hp = 1;
	pb_shot_predict(&b.grid, 0, &land);
	pb_boss_frame(&b, PB_IN_FIRE, &lr);
	for (i = 0; i < 400 && b.shot.active; ++i)
		pb_boss_frame(&b, 0, &lr);
	CHECK(!b.shot.active && b.hp == 0 && b.dying);
	score = b.score;
	for (i = 0; i < 400 && b.cage_phase != 2 && !b.won; ++i) {
		pb_boss_frame(&b, PB_IN_FIRE, &lr);
		CHECK(!b.shot.active);
		CHECK(!(b.events & PB_EV_POP));
		if (b.events & PB_EV_CAGE) {
			if (b.cage_kind == 0) {
				if (first < 0) {
					first = i;
					CHECK(b.sweep.r == pb_boss_cage_pop[0][0]
					      && b.sweep.c == pb_boss_cage_pop[0][1]);
				}
				CHECK(b.sweep.code == 1);
				++bursts;
			} else {
				CHECK(b.sweep.code >= 1 && b.sweep.code <= 8);
				++falls;
			}
		}
	}
	CHECK(b.cage_phase == 2);
	CHECK(bursts == PB_BOSS_CAGE_POP);
	CHECK(falls >= 1);             /* the landed shot hung on the ring */
	CHECK(b.score == score);
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < (int) PB_ROW_CELLS(&b.grid, r); ++c)
			if (b.grid.cell[r][c] == PB_BOSS_CAGE)
				++cages;
	CHECK(cages == 0);
	CHECK(pb_grid_count(&b.grid) == 0);
}

// The flap's volley (loc_00A581): every eighth shot, and every third
// hit, the boss flaps and then rains four garbage bubbles into the
// player's own field -- through sub_00A8E8, the versus routine.
static void test_boss_rain(void)
{
	pb_boss_t b;
	int before, i;
	uint8_t loaded, next;

	pb_boss_init(&b, 0, &rng);
	b.intro = 0;   /* not what these cases test */
	before = pb_grid_count(&b.grid);
	loaded = b.loaded;
	next = b.next;

	// $0AAE at the trigger: the next state 0x10 -- sub_00A6DC, the
	// state every reload leads to -- starts the flap.
	b.fired = PB_BOSS_FLAP_SHOTS;
	b.post = PB_POST_EXIT;
	pb_boss_frame(&b, 0, &rng);
	CHECK(b.flap == 1);
	CHECK(b.rain.n == 0);
	// State 16 holds through the flap (80:A709..A715): the launcher does not
	// fire, and when the script reads its $FFFE (85:F025) the flap pays on the
	// next state 16 (80:A716). lua/fx104_replay.lua on the original: presses
	// lost throughout, state 11 at the end of it, the sound on that frame alone.
	CHECK(b.post == PB_POST_EXIT);
	for (i = 0; i < 600 && b.post != PB_POST_VOLLEY; ++i) {
		pb_boss_frame(&b, PB_IN_FIRE, &rng);
		CHECK(!b.shot.active);
		CHECK(!(b.events & PB_EV_VOLLEY) == (b.post != PB_POST_VOLLEY));
	}
	CHECK(b.post == PB_POST_VOLLEY);
	CHECK(b.flap == 0);
	// ...and $0AAE is cleared THERE, not when the flap started.
	CHECK(b.fired == 0);

	// A bubble a frame, then the carriers, and the launcher is held
	// until every one of them has arrived.
	for (i = 0; i < 600 && b.post == PB_POST_VOLLEY; ++i) {
		pb_boss_frame(&b, PB_IN_FIRE, &rng);
		CHECK(!b.shot.active);
	}
	CHECK(b.rain.n == 0 && b.rain.busy == 0);
	CHECK(pb_grid_count(&b.grid) == before + PB_BOSS_FLAP_RAIN);
	// loc_00A5CF: the flap's volley ($0AAA = 4) goes back to state 16
	// without the reload, so the launcher keeps the colours it had.
	CHECK(b.loaded == loaded && b.next == next);
	// State 0x10 once more, then idle.
	pb_boss_frame(&b, 0, &rng);

	// And now it fires again.
	pb_boss_frame(&b, PB_IN_FIRE, &rng);
	CHECK(b.shot.active);
}

static void test_boss(void)
{
	// The cage: sixteen cells of code 12, both walls over the top four
	// rows and the whole row under the boss, exactly as the fight's own
	// grid reads (lua/fx36_bossgrid.lua). It seals the field, so
	// nothing above it is ever reachable.
	pb_boss_t b;
	int shots, i, hits = 0, cage = 0, r, c;

	pb_boss_init(&b, 0, &rng);
	b.intro = 0;   /* not what these cases test */
	CHECK(b.hp == PB_BOSS_HP);
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(&b.grid, r); ++c)
			if (b.grid.cell[r][c] == PB_BOSS_CAGE)
				++cage;
	CHECK(cage == 16);
	CHECK(b.grid.cell[0][0] == PB_BOSS_CAGE);
	CHECK(b.grid.cell[0][PB_COLS - 1] == PB_BOSS_CAGE);
	CHECK(b.grid.cell[1][PB_COLS - 2] == PB_BOSS_CAGE);   // odd row: 7
	CHECK(b.grid.cell[1][1] == PB_EMPTY);
	CHECK(b.grid.cell[4][3] == PB_BOSS_CAGE);   // the floor row
	CHECK(b.grid.cell[5][3] == PB_EMPTY);

	// sub_00DC65's boss arm forces $08AE to $7F rather than reading
	// the reachable mask, so the fight deals colours 2..8 and never 1
	// -- which it must, its field being cage alone to start with.
	{
		unsigned k;

		for (k = 0; k < 64; ++k) {
			uint8_t v = pb_deal_from_mask(0x7Fu, (uint16_t) k);

			CHECK(v >= 2 && v <= 8);
		}
	}
	CHECK(b.loaded >= 2 && b.next >= 2);

	// A shot settles under the cage and fires it: 100,000 and a point
	// of HP, with the cage itself untouched.
	pb_boss_frame(&b, PB_IN_FIRE, &rng);
	for (i = 0; i < 400 && b.shot.active; ++i)
		pb_boss_frame(&b, 0, &rng);
	CHECK(b.hp == PB_BOSS_HP - 1);
	CHECK(b.score >= PB_BOSS_HIT_SCORE);
	cage = 0;
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(&b.grid, r); ++c)
			if (b.grid.cell[r][c] == PB_BOSS_CAGE)
				++cage;
	CHECK(cage == 16);

	// Keep firing: the row under the cage fills and the hits dry up,
	// which is the fight.
	for (shots = 0; shots < 60 && !b.won; ++shots) {
		pb_boss_frame(&b, PB_IN_FIRE, &rng);
		// ...and out through the sweeps and the flap's volley,
		// which is where the round actually spends its frames.
		for (i = 0; i < 900 && (b.shot.active || b.sweep.state
		                        || b.rain.n || b.rain.busy); ++i)
			pb_boss_frame(&b, 0, &rng);
	}
	hits = PB_BOSS_HP - b.hp;
	CHECK(hits > 0);
	// Nothing may take a cage cell: none of the paths that clear one
	// can name a code 12, and the drop sweep cannot strand one --
	// the walls run from the ceiling row down and the floor row hangs
	// off them. (A lost fight greys them, so mask that off.)
	cage = 0;
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(&b.grid, r); ++c)
			if ((b.grid.cell[r][c] & (uint8_t) ~PB_CELL_GREY)
			    == PB_BOSS_CAGE)
				++cage;
	CHECK(cage == 16);
	if (b.won)
		CHECK(b.score >= PB_BOSS_HP * PB_BOSS_HIT_SCORE);

	// The idle loop of the ROM's own animation script: pose 0 for 16
	// frames, pose 1 for 16, round and round.
	pb_boss_init(&b, 0, &rng);
	b.intro = 0;   /* not what these cases test */
	for (i = 0; i < 16; ++i)
		pb_boss_frame(&b, 0, &rng);
	CHECK(b.anim_frame == 0);
	pb_boss_frame(&b, 0, &rng);
	CHECK(b.anim_frame == 1);
	for (i = 0; i < 15; ++i)
		pb_boss_frame(&b, 0, &rng);
	CHECK(b.anim_frame == 1);
	pb_boss_frame(&b, 0, &rng);
	CHECK(b.anim_frame == 0);

	// sub_05F0D0's four HP tiers, and the flash that outranks them.
	b.hit = 0;
	b.hp = 12; CHECK(pb_boss_ring_row(&b) == 1);
	b.hp = 9;  CHECK(pb_boss_ring_row(&b) == 1);
	b.hp = 8;  CHECK(pb_boss_ring_row(&b) == 2);
	b.hp = 5;  CHECK(pb_boss_ring_row(&b) == 2);
	b.hp = 4;  CHECK(pb_boss_ring_row(&b) == 3);
	b.hp = 1;  CHECK(pb_boss_ring_row(&b) == 3);
	b.hp = 0;  CHECK(pb_boss_ring_row(&b) == 4);
	b.hit = 1; CHECK(pb_boss_ring_row(&b) == 0);

	// The shake a hit plays: poses 4 and 6, eight frames each, four
	// steps, then back to the idle loop. (A straight shot always meets
	// a ring bubble first, so the sequences are started here the way a
	// hit starts them rather than by landing one.)
	pb_boss_init(&b, 0, &rng);
	b.intro = 0;   /* not what these cases test */
	b.hp = PB_BOSS_HP - 1;
	b.hit = PB_BOSS_HIT_FLASH;
	b.anim_pc = PB_BOSS_SCR_HIT;
	b.anim_timer = 1;
	CHECK(pb_boss_ring_row(&b) == 0);
	pb_boss_frame(&b, 0, &rng);
	CHECK(b.anim_frame == 4);
	for (i = 0; i < 8; ++i)
		pb_boss_frame(&b, 0, &rng);
	CHECK(b.anim_frame == 6);
	for (i = 0; i < 24; ++i)
		pb_boss_frame(&b, 0, &rng);
	CHECK(b.anim_frame == 0);         // the idle loop again
	CHECK(b.hit == 0 && pb_boss_ring_row(&b) == 1);

	// The last hit runs the death sequence instead, and the win only
	// pays out once the boss has dropped off the bottom.
	pb_boss_init(&b, 0, &rng);
	b.intro = 0;   /* not what these cases test */
	b.hp = 0;
	b.dying = 1;
	b.anim_pc = PB_BOSS_SCR_DEATH;
	b.anim_timer = 1;
	CHECK(b.dying && !b.won);
	for (i = 0; i < 1200 && !b.won; ++i)
		pb_boss_frame(&b, 0, &rng);
	CHECK(b.won);
	CHECK(b.dying == 2);              // $FFFC swapped the defeated row
	CHECK(b.anim_frame == 7);         // the last pose, held on 0 frames
	CHECK(b.by == PB_BOSS_FLOOR);
	// The fight earns the ordinary field-clear bonus only, and holds
	// it until the SEC/PTS card goes up, exactly as a round does. The
	// SPECIAL BONUS is sub_0C8000's, paid by the completion path.
	CHECK(b.score == 0);
	CHECK(b.clear_bonus == pb_score_time(b.seconds));
	pb_boss_pay_bonus(&b);
	CHECK(b.score == pb_score_time(b.seconds) && b.clear_bonus == 0);
	CHECK(b.score < PB_BOSS_WIN_BONUS_GUARD);
}

// The states past a landing, timed against the original's own per-frame
// trace (lua/out/vsatk.log: st1 = $0852, cnt1 = $08A2): on a
// versus start field of 38 bubbles a shot that lands with no pop shows
// state 3 on the landing frame, 7 the next, 9 for SIX frames, then 10
// (bank + reload) and 16 -- the reload nine frames after the landing.
// The six is the reach fill at PB_REACH_BUDGET probes a frame.
// The pre-compress tremble (sub_00D2E4), against the SNES log
// lua/out/tremble.log: at two shots to go the lift is 2 with a
// one-frame 0 every 16 frames (f0042, f0058, ...: $08AA multiples of
// 16), at one shot every 8 (f0226, f0234, ...), the warning once as
// the countdown first reads under 3, and everything zero at 3 or more.
static void test_tremble(void)
{
	pb_grid_t lvl;
	pb_game_t gm;
	pb_rng_t lr = rng;   /* the frames draw on it; the later tests' draws stay */
	unsigned i, warns = 0, drops = 0;

	pb_grid_clear(&lvl);
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	gm.intro = 0;
	gm.compress_in = 3;
	for (i = 0; i < 40; ++i) {
		pb_game_frame(&gm, 0, &lr);
		CHECK(gm.tremble == 0 && gm.tremble_t == 0);
		CHECK(!(gm.events & PB_EV_COMPRESS_WARN));
	}
	gm.compress_in = 2;
	for (i = 1; i <= 64; ++i) {
		pb_game_frame(&gm, 0, &lr);
		if (gm.events & PB_EV_COMPRESS_WARN)
			++warns;
		CHECK(gm.tremble_t == i);
		CHECK(gm.tremble == ((i & 15) ? 2 : 0));
		if (gm.tremble == 0)
			++drops;
	}
	CHECK(warns == 1 && drops == 4);
	gm.compress_in = 1;
	drops = 0;
	for (i = 65; i <= 128; ++i) {
		pb_game_frame(&gm, 0, &lr);
		CHECK(!(gm.events & PB_EV_COMPRESS_WARN));
		CHECK(gm.tremble == ((i & 7) ? 2 : 0));
		if (gm.tremble == 0)
			++drops;
	}
	CHECK(drops == 8);
	gm.compress_in = 6;
	pb_game_frame(&gm, 0, &lr);
	CHECK(gm.tremble == 0 && gm.tremble_t == 0 && !gm.tremble_warn);
	// The next cycle warns again ($0834 re-armed, 80:D300).
	gm.compress_in = 2;
	pb_game_frame(&gm, 0, &lr);
	CHECK((gm.events & PB_EV_COMPRESS_WARN) && gm.tremble == 2);
}

// The water's colour (sub_00A302 + sub_05E703): the rarest colour on
// the field, ties to the lower code, absent colours never; and the
// chooser's in-place decrement, which a second water in the same
// landing sees.
static void test_water_colour(void)
{
	pb_grid_t lvl;
	pb_game_t gm;
	pb_rng_t lr = rng;

	pb_grid_clear(&lvl);
	lvl.cell[0][0] = 2;  lvl.cell[0][1] = 2;  lvl.cell[0][2] = 2;
	lvl.cell[1][0] = 3;  lvl.cell[1][1] = 5;
	lvl.cell[2][0] = 11; /* an orb: not counted */
	lvl.cell[14][0] = 4; /* row 14: outside the census */
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	pb_game_colour_census(&gm);
	CHECK(gm.colour_count[1] == 3 && gm.colour_count[2] == 1
	      && gm.colour_count[4] == 1 && gm.colour_count[3] == 0
	      && gm.colour_count[0] == 0);
	/* 3 and 5 tie at one: the lower code. */
	CHECK(pb_game_water_colour(&gm) == 3);
	/* Decremented in place: 3 and 5 now read 0, then 0xFFFF on the
	 * next pick, so only red is left standing. */
	CHECK(gm.colour_count[2] == 0 && gm.colour_count[0] == 0xFFFF);
	CHECK(pb_game_water_colour(&gm) == 2);
	/* Only one colour on the field: it wins whatever its count. */
	pb_grid_clear(&lvl);
	lvl.cell[3][3] = 7;
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	pb_game_colour_census(&gm);
	CHECK(pb_game_water_colour(&gm) == 7);
}

// The two-human hurry-up threshold (sub_00EE9B): the first step's 300
// frames less the HANDICAP level's cut, the auto-fire 330 frames after
// it either way; a computer in the match leaves both at the 1P values.
static void test_vs_hurry(void)
{
	pb_vs_t v;
	pb_rng_t lr = rng;
	unsigned i, who, warn[2] = { 0, 0 }, fire[2] = { 0, 0 };

	pb_vs_match(&v, 0, 0, &lr);
	v.level[0] = 5;
	v.level[1] = 1;
	pb_vs_round(&v);
	v.p[0].intro = v.p[1].intro = 0;
	for (i = 1; i <= 700; ++i) {
		pb_vs_frame(&v, 0, 0);
		for (who = 0; who < 2; ++who) {
			if ((v.p[who].events & PB_EV_HURRY) && !warn[who])
				warn[who] = i;
			if ((v.p[who].events & PB_EV_FIRE) && !fire[who])
				fire[who] = i;
		}
	}
	CHECK(warn[0] == 63 && fire[0] == 405);
	CHECK(warn[1] == 303 && fire[1] == 645);

	memset(&warn, 0, sizeof warn);
	pb_vs_match(&v, 0, 1, &lr);
	v.level[0] = 5;
	pb_vs_round(&v);
	v.p[0].intro = 0;
	for (i = 1; i <= 320; ++i) {
		pb_vs_frame(&v, 0, 0);
		if ((v.p[0].events & PB_EV_HURRY) && !warn[0])
			warn[0] = i;
	}
	CHECK(warn[0] == 303);
}

// The round's start on the original's frames (lua/fx99_intro.lua).
static void test_intro_clock(void)
{
	static pb_game_t gm;
	pb_grid_t lvl;
	pb_rng_t lr = 0;
	int f, i, aim0;

	/* The aim runs under the card; the fire does not. */
	pb_level_load(&lvl, 0, &lr);
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	CHECK(gm.aim_side == 1);   /* 80:BADF */
	aim0 = gm.aim;
	CHECK(gm.intro > 1);
	while (gm.intro > 1) {
		pb_game_frame(&gm, PB_IN_LEFT | PB_IN_FIRE, &lr);
		CHECK(!gm.shot.active);
	}
	CHECK(gm.aim != aim0);
	/* Firing is held 21 frames from the one the intro ends on. */
	pb_game_frame(&gm, 0, &lr);
	CHECK(gm.intro == 0);
	for (f = 1; f < PB_FIRE_HOLD; ++f) {
		pb_game_frame(&gm, f & 1 ? PB_IN_FIRE : 0, &lr);
		CHECK(!gm.shot.active);
	}
	pb_game_frame(&gm, PB_IN_FIRE, &lr);
	CHECK(gm.shot.active);

	/* Idle, the auto-fire comes 644 frames after that one. */
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	while (gm.intro > 1)
		pb_game_frame(&gm, 0, &lr);
	for (i = 0; i <= 645 && !gm.shot.active; ++i)
		pb_game_frame(&gm, 0, &lr);
	CHECK(gm.shot.active);
	CHECK(i == 645);           /* the intro's last frame, then 644 */

	/* A landing's frames do not count towards the next warning. */
	gm.post = PB_POST_TAIL;
	gm.shot.active = 0;
	gm.idle = 0;
	gm.post_n = 0;
	pb_game_frame(&gm, 0, &lr);
	CHECK(gm.idle == 0);
}

// The reload still runs under the clear (80:BFD6, 80:A5FB), and a compress
// on the emptying shot means no clear at all (80:A48A).
static void test_clear_reload(void)
{
	static pb_game_t gm;
	pb_grid_t lvl;
	pb_rng_t lr = 0;
	int n;
	uint8_t on_deck;

	pb_grid_clear(&lvl);
	lvl.cell[0][3] = 4;
	lvl.cell[0][4] = 4;
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	gm.intro = 0;
	gm.loaded = 4;
	on_deck = gm.next;
	pb_game_frame(&gm, PB_IN_FIRE, &lr);
	for (n = 0; n < 2000 && !gm.won; ++n)
		pb_game_frame(&gm, 0, &lr);
	CHECK(gm.won);
	for (n = 0; n < 200; ++n)
		pb_game_frame(&gm, PB_IN_FIRE, &lr);
	CHECK(gm.post == PB_POST_NONE);
	CHECK(!gm.slot_parked);
	CHECK(gm.loaded == on_deck);
	CHECK(!gm.shot.active);

	pb_grid_clear(&lvl);
	lvl.cell[0][3] = 4;
	lvl.cell[0][4] = 4;
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	gm.intro = 0;
	gm.loaded = 4;
	gm.row_deal = 1;
	gm.row_mask = 0xFF;
	gm.compress_in = 1;
	pb_game_frame(&gm, PB_IN_FIRE, &lr);
	for (n = 0; n < 2000 && !gm.events; ++n)
		pb_game_frame(&gm, 0, &lr);
	for (n = 0; n < 400; ++n)
		pb_game_frame(&gm, 0, &lr);
	CHECK(!gm.won);
}

// A shot washed to another colour pops nothing (80:A3C0, 80:D572).
static void test_washed_shot(void)
{
	static pb_game_t gm;
	pb_grid_t lvl;
	pb_rng_t lr = 0;

	pb_level_load(&lvl, 0, &lr);
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	gm.intro = 0;
	pb_grid_clear(&gm.grid);
	gm.grid.cell[0][0] = 4;
	gm.grid.cell[0][1] = 4;
	gm.grid.cell[0][2] = 4;
	gm.shot.colour = 2;        /* it was fired blue, and washed to 4 */
	gm.stuck_r = 0;
	gm.stuck_c = 1;
	gm.post = PB_POST_GROUP;
	pb_game_frame(&gm, 0, &lr);
	CHECK(gm.sweep.state != PB_SWEEP_POP);
	CHECK(gm.grid.cell[0][1] == 4);
	/* Fired as 4, the same field pops. */
	gm.sweep.state = PB_SWEEP_NONE;
	gm.shot.colour = 4;
	gm.post = PB_POST_GROUP;
	pb_game_frame(&gm, 0, &lr);
	CHECK(gm.sweep.state == PB_SWEEP_POP);
}

// The JP wild ball, as lua/fx101_wild.lua logged it on the original: it never
// joins the field, its first neighbour names a colour, every cell of that colour
// goes a frame apiece with nothing paid or counted, then the usual search.
static void test_wild_ball(void)
{
	static pb_game_t gm;
	static pb_ch_t cg;
	pb_rng_t lr = 1;
	unsigned fades = 0, frames = 0, last = 0;
	int i, r, c, lands = 0;
	uint32_t score;

	pb_ch_start(&cg, &gm, &lr);
	gm.intro = 0;
	gm.fire_hold = 0;
	cg.go = 0;
	cg.was_intro = 0;
	pb_grid_clear(&gm.grid);
	gm.grid.cell[0][0] = 2;
	gm.grid.cell[0][3] = 2;
	gm.grid.cell[0][4] = 5;
	gm.grid.cell[0][7] = 5;
	gm.loaded = PB_CODE_WILD;
	gm.next = 3;
	gm.reach_mask = 0xFF;
	score = gm.score;
	pb_ch_frame(&cg, PB_IN_FIRE, &lr);
	for (i = 0; i < 400; ++i) {
		unsigned before = (unsigned) pb_grid_count(&gm.grid);

		pb_ch_frame(&cg, 0, &lr);
		if (gm.wild_land)
			++lands;
		if (gm.events & PB_EV_POP)
			CHECK(0);
		if (gm.events & PB_EV_FADE_POP) {
			++fades;
			CHECK(before == (unsigned) pb_grid_count(&gm.grid) + 1);
			if (fades > 1)
				CHECK(frames == last + 1);   /* one a frame */
			last = frames;
		}
		++frames;
		for (r = 0; r < PB_ROWS; ++r)
			for (c = 0; c < PB_COLS; ++c)
				CHECK(gm.grid.cell[r][c] != PB_CODE_WILD);
		if (gm.events & PB_EV_RELOAD)
			break;
	}
	CHECK(lands == 1);
	CHECK(fades == 2);
	CHECK(gm.grid.cell[0][0] == PB_EMPTY && gm.grid.cell[0][3] == PB_EMPTY);
	CHECK(gm.grid.cell[0][4] == 5 && gm.grid.cell[0][7] == 5);
	CHECK(gm.score == score);
	CHECK(cg.bubbles == 0 && cg.pops == 0);
	CHECK(gm.loaded == 3);

	/* 80:A5E1: one owed takes the next deal, once. */
	for (i = 0; i < 100 && (gm.post || gm.sweep.state); ++i)
		pb_ch_frame(&cg, 0, &lr);
	gm.wild_pending = 1;
	gm.shot.active = 0;
	gm.next = 4;
	gm.loaded = 4;
	gm.fire_hold = 0;
	pb_ch_frame(&cg, PB_IN_FIRE, &lr);
	for (i = 0; i < 400 && !(gm.events & PB_EV_RELOAD); ++i)
		pb_ch_frame(&cg, 0, &lr);
	CHECK(gm.next == PB_CODE_WILD);
	CHECK(gm.wild_pending == 0);

	/* With no neighbour it is gone, and state 7 runs next frame. */
	pb_grid_clear(&gm.grid);
	gm.sweep.state = PB_SWEEP_NONE;
	gm.post = PB_POST_NONE;
	CHECK(pb_grid_wild_mark(&gm.grid, 3, 3, gm.sweep.cell, 8) == 0);

	/* 80:A7A3: a walk that takes cell 0 goes straight to state 5; any other
	 * has one more frame, finding nothing left. */
	{
		static pb_grid_t sg;
		static pb_sweep_t sw;
		int k;

		for (k = 0; k < 2; ++k) {
			pb_grid_clear(&sg);
			memset(&sw, 0, sizeof sw);
			sw.state = PB_SWEEP_POP;
			sw.n = 2;
			sw.cell[0].r = 0;
			sw.cell[0].c = 2;
			sw.cell[1].r = 0;
			sw.cell[1].c = k ? 1 : 0;
			sg.cell[0][2] = 3;
			sg.cell[0][sw.cell[1].c] = 3;
			CHECK(pb_sweep_step(&sg, &sw) == PB_SWEPT_POP);
			CHECK(sw.state == PB_SWEEP_POP);
			CHECK(pb_sweep_step(&sg, &sw) == PB_SWEPT_POP);
			CHECK(sw.state == (k ? PB_SWEEP_POP : PB_SWEEP_FIND));
		}
		/* 80:A7D1: with nothing to drop, state 5, then 6, then done. */
		pb_grid_clear(&sg);
		memset(&sw, 0, sizeof sw);
		sw.state = PB_SWEEP_FIND;
		CHECK(pb_sweep_step(&sg, &sw) == PB_SWEPT_NOTHING);
		CHECK(sw.state == PB_SWEEP_DROP);
		CHECK(pb_sweep_step(&sg, &sw) == PB_SWEPT_DONE);
		CHECK(sw.state == PB_SWEEP_NONE);
	}
}

// 80:BF56: the launcher moves one step a frame whatever is held, by the sign of
// the sum; and 85:E3CC: an orb's own cell goes on its effect's first tick, two
// frames after the landing, paying nothing.
static void test_aim_and_orb_cell(void)
{
	static pb_game_t gm;
	pb_grid_t lvl;
	pb_rng_t lr = 0;
	int a = 0;
	uint8_t acc = 0xFF;
	uint32_t score;

	pb_aim_step(&a, &acc, PB_IN_LEFT | PB_IN_FINE_L);
	CHECK(a == -1);
	a = 0;
	acc = 0xFF;
	pb_aim_step(&a, &acc, PB_IN_LEFT | PB_IN_FINE_R);
	CHECK(a == 0);
	a = PB_AIM_MAX;
	acc = 0xFF;
	pb_aim_step(&a, &acc, PB_IN_RIGHT | PB_IN_AIM_OUT);
	CHECK(a == PB_AIM_MAX);

	pb_level_load(&lvl, 0, &lr);
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	gm.intro = 0;
	pb_grid_clear(&gm.grid);
	gm.grid.cell[0][0] = 10;
	gm.grid.cell[0][1] = 1;
	gm.shot.colour = 1;
	score = gm.score;
	CHECK(pb_game_orbs(&gm, 0, 1) == 1);
	CHECK(gm.grid.cell[0][0] == 10);
	gm.sweep.state = PB_SWEEP_ORB;
	pb_game_frame(&gm, 0, &lr);
	CHECK(gm.grid.cell[0][0] == 10);
	pb_game_frame(&gm, 0, &lr);
	CHECK(gm.grid.cell[0][0] == PB_EMPTY);
	CHECK(gm.score == score);
}

// The bolt's direction is latched as it arms (85:E40D); the aim runs on.
static void test_bolt_latch(void)
{
	static pb_game_t gm;
	pb_grid_t lvl;
	pb_rng_t lr = 0;

	pb_level_load(&lvl, 0, &lr);
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	gm.intro = 0;
	pb_grid_clear(&gm.grid);
	gm.grid.cell[0][0] = 10;   /* a lightning orb, the shot beside it */
	gm.grid.cell[0][1] = 1;
	gm.shot.colour = 1;
	gm.aim_side = 1;
	CHECK(pb_game_orbs(&gm, 0, 1));
	CHECK(gm.orb_side == 1);
	gm.aim = -20;
	pb_game_frame(&gm, 0, &lr);
	CHECK(gm.aim_side == 0);
	CHECK(gm.orb_side == 1);
}

// The ceiling's cadence and the deal read what the last fill stored, not
// the field as it stands (80:A45F, 80:A521, 80:A61A).
static void test_reach_store(void)
{
	static pb_game_t gm;
	pb_grid_t lvl;
	pb_rng_t lr = 0;

	pb_level_load(&lvl, 0, &lr);
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	pb_grid_clear(&gm.grid);
	gm.grid.cell[0][0] = 1;
	gm.grid.cell[0][1] = 2;
	gm.grid.cell[0][2] = 3;
	pb_game_reach_store(&gm);
	CHECK(gm.reach_n == 3);
	CHECK(gm.reach_mask != 0);
	{
		unsigned m = gm.reach_mask;

		/* An empty fill leaves both. */
		pb_grid_clear(&gm.grid);
		pb_game_reach_store(&gm);
		CHECK(gm.reach_n == 3 && gm.reach_mask == m);
	}
}

static void test_post_states(void)
{
	pb_grid_t lvl;
	pb_game_t gm;
	unsigned probes = 0;
	int r, c, i, stick = -1, reloaded = -1;

	pb_grid_clear(&lvl);
	for (r = 0; r < 5; ++r)
		for (c = 0; c < PB_ROW_CELLS(&lvl, r); ++c)
			lvl.cell[r][c] = (uint8_t) (2 + ((r + c) & 1));
	CHECK(pb_grid_count(&lvl) == 38);
	pb_reach_fill(&lvl, &probes);
	CHECK((probes + PB_REACH_BUDGET - 1) / PB_REACH_BUDGET == 6);

	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &rng);
	gm.intro = 0;
	gm.loaded = 5;   /* nothing to pop */
	pb_game_frame(&gm, PB_IN_FIRE, &rng);
	CHECK(gm.shot.active && !gm.slot_parked);
	for (i = 1; i < 400; ++i) {
		pb_game_frame(&gm, 0, &rng);
		if ((gm.events & PB_EV_STICK) && stick < 0) {
			stick = i;
			// 80:A153: the slot empties as the shot sticks, and
			// state 3 is next.
			CHECK(gm.slot_parked);
			CHECK(gm.post == PB_POST_GROUP);
		}
		if (gm.events & PB_EV_RELOAD) {
			reloaded = i;
			CHECK(!gm.slot_parked);
			CHECK(gm.post == PB_POST_EXIT);
		}
		if (reloaded >= 0 && !gm.post)
			break;
	}
	CHECK(stick > 0 && reloaded > 0);
	CHECK(reloaded - stick == 9);
	CHECK(i == reloaded + 1);   /* state 16 is one frame */

	// The landing sparkle was armed on the landed bubble (sub_00FD02)
	// and runs sub_00FD92's list -- 2 + 4 + 4 + 4 + 4 frames -- then a
	// zero duration ends it. Frame 0 is hidden ($80:FE17[0] negative).
	{
		int on = 0;
		pb_game_t g2 = gm;

		CHECK(g2.land.on && g2.land.r == 5);
		while (g2.land.on && on < 100) {
			pb_game_frame(&g2, 0, &rng);
			++on;
		}
		// 19 steps in all: the arming timer of one (frame -1), then
		// 2 + 4 + 4 + 4 + 4, the zero after them ending it.
		CHECK(on == 19 - (i - stick));
	}
	// And the glint has been holding some occupied cell of colours
	// 2..3 through 6-frame steps the whole time.
	{
		unsigned gr = 0, gc = 0;
		int shown = 0, k;

		for (k = 0; k < 60; ++k) {
			pb_game_frame(&gm, 0, &rng);
			if (pb_game_glint(&gm, &gr, &gc)) {
				++shown;
				CHECK(gm.grid.cell[gr][gc] >= 2
				      && gm.grid.cell[gr][gc] <= 3);
			}
		}
		CHECK(shown > 20 && shown < 50);
	}
	// The next colour was dealt at the reload from the field as it
	// stands, the landed 5 included, and never colour 1 here.
	CHECK(gm.next == 5 || (gm.next >= 2 && gm.next <= 3));
	// And a fire held throughout only takes effect in state 0.
	pb_game_frame(&gm, PB_IN_FIRE, &rng);
	CHECK(gm.shot.active);
}

// A versus compress: state 7 shifts the field and, unlike 1P, goes on to
// state 8 (80:A46C..A474), which deals the vacated top row a cell a
// frame from the last column down (sub_00A497) -- no ceiling comes down,
// the field simply gains a row (lua/fx70_vscompress.lua: the count
// 47 -> 54 at the compress, row 0 filling 06 03 03 04 07 02 03 over the
// next seven frames, the whole stack drawn a row lower).
static void test_vs_row_deal(void)
{
	pb_vs_t v;
	pb_game_t *g;
	int i, before, w, rows = 0;

	pb_vs_match(&v, 0, 0, &rng);
	pb_vs_round(&v);
	g = &v.p[PB_VS_P1];
	CHECK(g->row_deal && g->row_mask == 0xFF);
	g->intro = 0;
	v.p[PB_VS_P2].intro = 0;
	g->compress_in = 1;
	before = pb_grid_count(&g->grid);
	pb_vs_frame(&v, PB_IN_FIRE, 0);
	CHECK(g->shot.active);
	for (i = 0; i < 400 && g->post != PB_POST_ROW; ++i)
		pb_vs_frame(&v, 0, 0);
	CHECK(g->post == PB_POST_ROW);
	CHECK(g->grid.ceil == 0);
	w = PB_ROW_CELLS(&g->grid, 0);
	CHECK(g->post_n == w);
	// One cell a frame, from the last column down.
	for (i = 0; i < w; ++i) {
		int c;

		pb_vs_frame(&v, 0, 0);
		for (c = 0; c < w; ++c)
			if (c >= w - 1 - i)
				CHECK(g->grid.cell[0][c] >= 1
				      && g->grid.cell[0][c] <= 8);
			else
				CHECK(g->grid.cell[0][c] == PB_EMPTY);
	}
	CHECK(g->post == PB_POST_REACH);
	CHECK(pb_grid_count(&g->grid) == before + 1 + w);
	for (i = 0; i < PB_ROWS; ++i)
		if (g->grid.cell[i][0] || g->grid.cell[i][1])
			rows = i + 1;
	CHECK(rows >= 6);   /* the start field's five rows, a row lower */
}

// A demo empties its field and plays on (80:BB2E..BB39): the original's
// $08A2 stops at 1 and climbs again (lua/out/demo1.log, demo1_jp.log).
static void test_demo_no_clear(void)
{
	static pb_game_t gm;
	pb_grid_t lvl;
	pb_rng_t lr = 0;
	int i;

	pb_level_load_demo(&lvl);
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	pb_game_demo_colours(&gm, pb_demo_colours + pb_demos[0].coff,
	                     pb_demos[0].cn);
	for (i = 0; gm.intro > 0 && i < 400; ++i)
		pb_game_frame(&gm, 0, &lr);
	pb_grid_clear(&gm.grid);
	gm.events = 0;
	gm.post = PB_POST_TAIL;    /* state 7, where the clear is judged */
	gm.post_n = 0;
	pb_game_frame(&gm, 0, &lr);
	CHECK(!gm.won);
	CHECK(!(gm.events & PB_EV_CLEAR));
}

// CHALLENGE RECORD (src/challenge.c): the start field, the cadence,
// the counters, and the deal-in after an emptied field, on the
// original's frame counts (lua/out/challenge.log).
static void test_challenge(void)
{
	static pb_game_t gm;
	pb_ch_t c;
	int i, n, cells = 0, k;
	uint32_t score0 = 0;
	unsigned compress0 = 0;

	pb_ch_start(&c, &gm, &rng);
	CHECK(pb_grid_count(&gm.grid) == 38);   /* loc_00D906: Y = $25 + 1 */
	CHECK(gm.row_deal && gm.row_mask == 0xFF);
	CHECK(gm.endless);
	CHECK(c.cad == PB_CH_CAD_START);
	CHECK(gm.cadence_base == PB_CH_CAD_START);
	/* 80:AB3C..AB56: reachable colours plus $0A46 -- 9 on the probe's
	 * field, 5 + 4; here whatever this field reaches, plus 4. */
	CHECK(gm.compress_in == pb_cadence_shots_base(&gm.grid, 4));
	/* The intro, then GO for 60 frames from its end (80:BC09..). */
	CHECK(gm.intro > 0);
	for (i = 0; gm.intro > 0 && i < 400; ++i)
		pb_ch_frame(&c, 0, &rng);
	CHECK(c.go == 1);
	for (i = 0; i < PB_CH_GO_FRAMES - 1; ++i) {
		pb_ch_frame(&c, 0, &rng);
		if (i < PB_CH_GO_FRAMES - 2)
			CHECK(c.go != 0);
	}
	CHECK(c.go == 0 && (c.events & PB_CH_EV_CARD_OFF));

	/* State 7 judges a clear, and 80:BB36's bias stops it. */
	pb_grid_clear(&gm.grid);
	gm.events = 0;
	gm.post = PB_POST_TAIL;
	gm.post_n = 0;
	pb_ch_frame(&c, 0, &rng);
	CHECK(!gm.won);
	CHECK(!(gm.events & PB_EV_CLEAR));
	CHECK(!c.deal);

	/* Empty the field by hand and reload: state 15 must begin with
	 * $0A46 stepped down twice (80:A63F..A660). */
	pb_grid_clear(&gm.grid);
	gm.events = 0;
	score0 = gm.score;
	gm.post = PB_POST_BANK;    /* the reload comes out of the bank state */
	gm.post_n = 0;
	pb_ch_frame(&c, 0, &rng);
	CHECK(c.deal);
	CHECK(c.cad == 2);         /* 4 -> 2 */
	/* 80:A639: the first SPECIAL BONUS; the countdown carries on. */
	CHECK(gm.score == score0 + 500000u);
	CHECK(c.bonus == 3);
	compress0 = gm.compress_in;
	/* 120 frames of nothing, the card off at $F0, then a cell a frame
	 * for 32 steps less the inset row's eighth, out at $132. */
	for (n = 0; c.deal && n < 400; ++n) {
		pb_ch_frame(&c, PB_IN_FIRE, &rng);
		if (c.events & PB_CH_EV_DEAL_CELL)
			++cells;
		CHECK(!gm.shot.active);   /* no firing while it deals */
		if (n == (PB_CH_DEAL_WAIT / 2))
			CHECK(c.events & PB_CH_EV_CARD_OFF);
	}
	CHECK(!c.deal);
	CHECK(gm.compress_in == compress0);
	CHECK(n == PB_CH_DEAL_END / 2);
	CHECK(cells == 32 - 2);    /* rows 0..3, two of them inset */
	CHECK(pb_grid_count(&gm.grid) == 30);
	for (i = 0; i < 4; ++i)
		CHECK(gm.grid.cell[i][0] >= 1 && gm.grid.cell[i][0] <= 8);
	CHECK(gm.grid.cell[4][0] == PB_EMPTY);

	/* The next two clears pay 1,000,000 and 10,000,000, and $0A60 stops
	 * there, so the fourth pays 10,000,000 again (8C:8081..808E). */
	for (k = 0; k < 3; ++k) {
		static const uint32_t pay[3] = { 1000000u, 10000000u, 10000000u };

		score0 = gm.score;
		pb_grid_clear(&gm.grid);
		gm.events = 0;
		gm.post = PB_POST_BANK;
		gm.post_n = 0;
		pb_ch_frame(&c, 0, &rng);
		CHECK(gm.score == score0 + pay[k]);
		for (n = 0; c.deal && n < 400; ++n)
			pb_ch_frame(&c, 0, &rng);
	}

	/* A dropped bubble counts towards the cadence too (80:A81F). */
	{
		unsigned before = c.colour_pops[2];

		pb_grid_clear(&gm.grid);
		gm.grid.cell[0][0] = 1;
		gm.grid.cell[6][3] = 3;
		gm.events = 0;
		gm.post = PB_POST_NONE;
		gm.sweep.state = PB_SWEEP_DROP;
		gm.sweep.n = 1;
		gm.sweep.i = 0;
		gm.sweep.drop = 0;
		gm.sweep.cell[0].r = 6;
		gm.sweep.cell[0].c = 3;
		for (n = 0; gm.sweep.state && n < 300; ++n)
			pb_ch_frame(&c, 0, &rng);
		CHECK(c.colour_pops[2] == before + 1);
		c.colour_pops[2] = 0;
		gm.post = PB_POST_NONE;
	}

	/* A loss waits for the shot machine to finish (80:BD5C). */
	pb_grid_clear(&gm.grid);
	gm.grid.cell[PB_DEADLINE_ROW][0] = 1;
	gm.over_pending = 0;
	gm.post = PB_POST_REACH;
	gm.post_n = 0;
	pb_game_deadline(&gm);
	CHECK(!gm.over && gm.over_pending);
	for (n = 0; !gm.over && n < 100; ++n) {
		CHECK(gm.post || gm.over_pending);
		pb_ch_frame(&c, 0, &rng);
	}
	CHECK(gm.over);
	gm.over = 0;
	gm.over_scan = 0;

	/* The record's order: bubbles first, then the score. */
	CHECK(pb_ch_beats(10, 0, 9, 99999));
	CHECK(!pb_ch_beats(9, 99999, 10, 0));
	CHECK(pb_ch_beats(10, 500, 10, 400));
	CHECK(!pb_ch_beats(10, 400, 10, 400));

	/* 256 pops step the cadence down (85:E93D..E954): 4 -> 3, and
	 * from 1 back up to 2; the BCD counter caps at 9999 (85:E8D9). */
	c.cad = 4;
	c.pops = PB_CH_POPS_WRAP - 1;
	pb_ch_note_pop(&c, 3);
	CHECK(c.pops == 0 && c.cad == 3 && gm.cadence_base == 3);
	CHECK(c.colour_pops[2] == 1);
	c.cad = 1;
	c.pops = PB_CH_POPS_WRAP - 1;
	pb_ch_note_pop(&c, 8);
	CHECK(c.cad == 2);
	c.colour_pops[0] = PB_CH_COLOUR_WRAP - 1;
	pb_ch_note_pop(&c, 1);
	CHECK(c.colour_pops[0] == 0 && c.colour_pops[2] == 0);
	c.bubbles = PB_CH_BUBBLES_MAX;
	pb_ch_note_bubble(&c);
	CHECK(c.bubbles == PB_CH_BUBBLES_MAX);
}

// Play one straight shot to resolution and return the game.
static void play_shot(pb_game_t *gm)
{
	int i;

	gm->intro = 0;   /* not what these cases test */
	gm->fire_hold = 0;
	pb_game_frame(gm, PB_IN_FIRE, &rng);
	for (i = 0; i < 2000 && gm->shot.active; ++i)
		pb_game_frame(gm, 0, &rng);
	// The pop and drop sweeps take a frame a bubble (shot states 4-6
	// -- 80:A750, 80:A7BF, 80:A7DB), so the shot going inactive is no
	// longer the end of it: the compress, the clear and the deadline
	// all wait in state 7 for these to finish.
	for (i = 0; i < 2000 && (gm->sweep.state || gm->post); ++i)
		pb_game_frame(gm, 0, &rng);
}

static void test_scoring(void)
{
	// From the ROM's own adders (docs/disasm.md "Scoring"): the pop
	// table at $85:BDB2, the drop table at $85:BE08 and the clear
	// time bonus at $85:BE7D.
	pb_grid_t lvl;
	pb_game_t gm;
	int i;

	// $85:BDB2 verbatim, then the flat 3800-a-ten / 380-a-unit rule
	// sub_05BD1A switches to at ten.
	CHECK(pb_score_pop(2) == 0);
	CHECK(pb_score_pop(3) == 30 && pb_score_pop(4) == 60);
	CHECK(pb_score_pop(9) == 1920);
	CHECK(pb_score_pop(10) == 3800);
	CHECK(pb_score_pop(12) == 3800 + 2 * 380);
	CHECK(pb_score_pop(20) == 7600);

	// $85:BE08 doubles all the way and sub_05BDC6 holds at 17.
	CHECK(pb_score_drop(1) == 20 && pb_score_drop(6) == 640);
	for (i = 2; i <= PB_SCORE_DROP_MAX; ++i)
		CHECK(pb_score_drop(i) == 2 * pb_score_drop(i - 1));
	CHECK(pb_score_drop(PB_SCORE_DROP_MAX) == 1310720u);
	CHECK(pb_score_drop(40) == pb_score_drop(PB_SCORE_DROP_MAX));

	// sub_05BE50 bands the seconds ten at a time and holds at the
	// thirteenth; second 0 shares the first band with seconds 1-10.
	CHECK(pb_score_time(0) == 30000u && pb_score_time(10) == 30000u);
	CHECK(pb_score_time(11) == 20000u && pb_score_time(21) == 12000u);
	CHECK(pb_score_time(120) == 1000u);
	CHECK(pb_score_time(121) == 500u && pb_score_time(999) == 500u);

	// sub_0C8000's four-way pick, and the continue that flattens it
	// to the smallest. The port ships PB_DIFF_DEFAULT.
	CHECK(pb_score_complete(2, 0) == 50000000u);
	CHECK(pb_score_complete(4, 0) == 10000000u);
	CHECK(pb_score_complete(5, 0) == 1000000u);
	CHECK(pb_score_complete(3, 0) == 500000u);
	CHECK(pb_score_complete(0, 0) == 500000u);
	CHECK(pb_score_complete(2, 1) == 500000u);
	CHECK(pb_score_complete(PB_DIFF_DEFAULT, 0) == 10000000u);

	// The adders saturate rather than wrap.
	CHECK(pb_score_add(PB_SCORE_MAX - 30, 30) == PB_SCORE_MAX);
	CHECK(pb_score_add(PB_SCORE_MAX - 30, 1000) == PB_SCORE_MAX);

	// Trio pop clearing the field: 30 + 30000.
	pb_grid_clear(&lvl);
	lvl.cell[0][3] = 4;
	lvl.cell[0][4] = 4;
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &rng);
	gm.loaded = 4;
	play_shot(&gm);
	CHECK(gm.won);
	CHECK(gm.clear_bonus == 30000u);   // banked, paid by the card
	pb_game_pay_bonus(&gm);
	CHECK(gm.score == 30030u && gm.clear_bonus == 0);

	// Pop plus a two-bubble drop: 30 + 40 + 30000.
	pb_grid_clear(&lvl);
	lvl.cell[0][3] = 4;
	lvl.cell[0][4] = 4;
	lvl.cell[1][4] = 5;
	lvl.cell[2][5] = 1;
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &rng);
	gm.loaded = 4;
	play_shot(&gm);
	CHECK(gm.won);
	pb_game_pay_bonus(&gm);
	CHECK(gm.score == 30070u);

	// The same clear a couple of minutes later pays the last band.
	pb_grid_clear(&lvl);
	lvl.cell[0][3] = 4;
	lvl.cell[0][4] = 4;
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &rng);
	gm.loaded = 4;
	gm.seconds = 130;
	play_shot(&gm);
	CHECK(gm.won);
	pb_game_pay_bonus(&gm);
	CHECK(gm.score == 530u);

	// The clock waits out the intro and then runs at 60 Hz.
	pb_grid_clear(&lvl);
	lvl.cell[0][0] = 4;
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &rng);
	for (i = 0; i < PB_ROUND_INTRO + 120; ++i)
		pb_game_frame(&gm, 0, &rng);
	CHECK(gm.seconds == 2);
}

// 80:BEC1..BF34: up steps the aim toward straight-up, down away from
// it, and neither does anything while it is already centred. Held
// input lands on the repeat tick; the shoulder fine steps do not.
static void test_aim_input(void)
{
	int aim;
	uint8_t acc;
	int i;

	// Away from centre, from centre: nothing happens either way.
	aim = 0; acc = 0;
	for (i = 0; i < 8; ++i)
		pb_aim_step(&aim, &acc, PB_IN_AIM_OUT);
	CHECK(aim == 0);
	aim = 0; acc = 0;
	for (i = 0; i < 8; ++i)
		pb_aim_step(&aim, &acc, PB_IN_AIM_IN);
	CHECK(aim == 0);

	// Off centre, "in" walks back to it and stops there.
	aim = 5; acc = 0;
	for (i = 0; i < 40; ++i)
		pb_aim_step(&aim, &acc, PB_IN_AIM_IN);
	CHECK(aim == 0);
	aim = -5; acc = 0;
	for (i = 0; i < 40; ++i)
		pb_aim_step(&aim, &acc, PB_IN_AIM_IN);
	CHECK(aim == 0);

	// "out" widens whichever side the aim is on, up to the pin.
	aim = 1; acc = 0;
	for (i = 0; i < 400; ++i)
		pb_aim_step(&aim, &acc, PB_IN_AIM_OUT);
	CHECK(aim == PB_AIM_MAX);
	aim = -1; acc = 0;
	for (i = 0; i < 400; ++i)
		pb_aim_step(&aim, &acc, PB_IN_AIM_OUT);
	CHECK(aim == -PB_AIM_MAX);

	// The accumulator carries on 3 frames in 4 (0xC0 per frame), and
	// a shoulder press steps once wherever the accumulator sits.
	aim = 0; acc = 0;
	for (i = 0; i < 4; ++i)
		pb_aim_step(&aim, &acc, PB_IN_RIGHT);
	CHECK(aim == 3);
	aim = 0; acc = 3;
	pb_aim_step(&aim, &acc, PB_IN_FINE_R);
	CHECK(aim == 1);
}

// sub_00C0EA loses the round the moment any of the eight cells in the
// deadline row is occupied, and tests that row alone.
static int deadline_run(int deepest)
{
	pb_game_t g;
	pb_grid_t level;
	int i, n;

	// An anchored column reaching `deepest`, then one shot fired so the
	// landing runs the round's end-of-turn checks.
	pb_grid_clear(&level);
	for (i = 0; i <= deepest; ++i)
		level.cell[i][0] = 2;
	pb_game_init(&g, &level, PB_DIFF_DEFAULT, &rng);
	g.loaded = 3;                    // will not pop against the 2s
	g.intro = 0;
	for (n = 0; n < 400 && !g.over; ++n)
		pb_game_frame(&g, n == 0 ? PB_IN_FIRE : 0u, &rng);
	return g.over;
}

static void test_deadline(void)
{
	// A column stopping one row short is survivable; reaching the
	// deadline row itself ends the round.
	CHECK(!deadline_run(PB_DEADLINE_ROW - 1));
	CHECK(deadline_run(PB_DEADLINE_ROW));
}

// The end-of-round fade, sub_00F416. $09EC,Y is the player's own bit of
// $0994 -- set (this player lost) greys the bubble, clear (this player
// won, which only versus reaches) takes it away and fires the pop's own
// two effect spawners. Either way it is one bubble a frame, backwards
// from the last cell, and an empty cell costs no frame.
#define FADE_ROWS 2

static int fade_fill(pb_game_t *g)
{
	int r, c, n = 0;

	memset(g, 0, sizeof *g);
	for (r = 0; r < FADE_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(&g->grid, r); ++c, ++n)
			g->grid.cell[r][c] = (uint8_t) (1 + ((r + c) & 3));
	return n;
}

static void test_fade(void)
{
	pb_game_t g;
	int steps, n, lastr, lastc;
	uint8_t want;

	// The loser's field: every bubble greys, none is removed.
	n = fade_fill(&g);
	pb_game_fade(&g, 1);
	for (steps = 0; g.over_scan; ++steps) {
		pb_game_frame(&g, 0, &rng);
		CHECK(!(g.events & PB_EV_FADE_POP));
	}
	CHECK(steps == n);
	CHECK(pb_grid_count(&g.grid) == n);
	CHECK(g.grid.cell[0][0] & PB_CELL_GREY);

	// The winner's: every bubble is taken, and each one names itself
	// so the platform can put the burst where it stood. The walk runs
	// backwards from the end of the grid, so the highest-indexed
	// bubble goes first.
	n = fade_fill(&g);
	lastr = FADE_ROWS - 1;
	lastc = PB_ROW_CELLS(&g.grid, lastr) - 1;
	want = g.grid.cell[lastr][lastc];
	pb_game_fade(&g, 0);
	for (steps = 0; g.over_scan; ++steps) {
		pb_game_frame(&g, 0, &rng);
		CHECK(g.events & PB_EV_FADE_POP);
		if (steps == 0) {
			CHECK(g.sweep.r == lastr);
			CHECK(g.sweep.c == lastc);
			CHECK(g.sweep.code == want);
		}
	}
	CHECK(steps == n);
	CHECK(pb_grid_count(&g.grid) == 0);
}

// Passwords: the codec is the ROM's own (src/password.c), so the tests
// are (a) that encode and decode invert each other over the whole
// payload space and every key, (b) that the accept test rejects what
// the original rejects, and (c) -- where the build has a Latin alphabet
// -- that real SNES passwords decode to the standing they are published
// for. The vectors are player-typed strings, not ROM content.
#ifdef PB_PW_ASCII
static int pw_parse(const char *s, uint8_t sym[PB_PW_LEN])
{
	int i;

	for (i = 0; i < PB_PW_LEN; ++i) {
		const char *p = strchr(PB_PW_ASCII, s[i]);

		if (!p)
			return 0;
		sym[i] = (uint8_t) (p - PB_PW_ASCII);
	}
	return 1;
}

// Published SNES passwords, with the round and the credit count they
// are published for (the count the game runs with, i.e. after the
// decoder's step).
static const struct { const char *pw; uint8_t round, credits; } pw_real[] = {
	{ "?TNDNN",   1,  9 }, { "N?DDBN",   2,  6 },
	{ "RQ644$",   3,  5 }, { "XJZB0X",  10,  0 },
	{ "FXK#JJ",  10,  9 }, { "FG2FWC",  20,  0 },
	{ "60GCKW",  60,  0 }, { "ZS9G3J",  85,  8 },
	{ "97KSJJ",  99,  9 }, { "23Q66$", 100,  0 },
	{ "MQVRTH", 100, 13 }, { "BC2GJQ", 100, 14 },
};
#endif

static void test_password(void)
{
	pb_password_t in, out;
	uint8_t sym[PB_PW_LEN];
	unsigned round, cont, cred, key, n = 0;

	// Round-trip: every round, a spread of continue and credit
	// counts, and all 32 keys.
	for (round = 1; round <= 100; ++round)
		for (cont = 1; cont < 100; cont += 7)
			for (cred = 0; cred <= 15; cred += 3)
				for (key = 0; key < 32; ++key) {
					in.round = (uint8_t) round;
					in.continues = (uint8_t) cont;
					in.credits = (uint8_t) cred;
					pb_password_encode(&in, key, sym);
					if (!pb_password_decode(sym, &out)
					    || out.round != round
					    || out.continues != cont
					    || out.credits != cred)
						++n;
				}
	CHECK(n == 0);

	// The key is the sixth symbol and nothing else: all 32 keys give
	// 32 different passwords for one standing, and all decode alike.
	in.round = 42;
	in.continues = 3;
	in.credits = 5;
	for (key = 0; key < 32; ++key) {
		pb_password_encode(&in, key, sym);
		CHECK(sym[5] == key);
	}

	// Out-of-range payloads are rejected the way 8F:90CE..90E7 does.
	in.round = 42;
	in.continues = 1;
	in.credits = 0;
	pb_password_encode(&in, 0, sym);
	CHECK(pb_password_decode(sym, &out));
	sym[0] ^= 1;                       // break the checksum
	CHECK(!pb_password_decode(sym, &out));

#ifdef PB_PW_ASCII
	{
		uint8_t again[PB_PW_LEN];
		size_t i;

		CHECK(strlen(PB_PW_ASCII) == PB_PW_NSYM);
		for (i = 0; i < sizeof pw_real / sizeof pw_real[0]; ++i) {
			CHECK(pw_parse(pw_real[i].pw, sym));
			CHECK(pb_password_decode(sym, &out));
			CHECK(out.round == pw_real[i].round);
			CHECK(pb_password_credits(out.credits)
			      == pw_real[i].credits);
			// ...and re-encoding that standing with the
			// password's own key reproduces it exactly.
			in = out;
			pb_password_encode(&in, sym[5], again);
			CHECK(memcmp(sym, again, PB_PW_LEN) == 0);
		}
	}
#endif
}

// Which events the sound sites hang off, as lua/fx92_snd_states.lua and
// fx93_vs_sounds.lua read them on the original: the ceiling's at the
// compress and nowhere else, a volley's only when one is owed, and a
// versus round's decision once, however it was decided.
static void test_sound_events(void)
{
	pb_vs_t v;
	pb_game_t g, *p1, *p2;
	pb_grid_t level;
	int i, n;

	// 80:A44A: the countdown reaching zero, once.
	pb_grid_clear(&level);
	for (i = 0; i < PB_COLS; ++i)
		level.cell[0][i] = (uint8_t) (i & 1 ? 1 : 2);
	pb_game_init(&g, &level, PB_DIFF_DEFAULT, &rng);
	g.intro = 0;
	g.compress_in = 2;
	for (i = n = 0; i < 2000 && !n && !g.over && !g.won; ++i) {
		unsigned was = g.compress_in;

		pb_game_frame(&g, i & 1 ? PB_IN_FIRE : 0, &rng);
		if (g.events & PB_EV_COMPRESS) {
			++n;
			CHECK(was == 1);
			CHECK(g.compress_in > 0);
		}
	}
	CHECK(n == 1);

	// 80:A432: demo 1 and the like never get as far as the countdown.
	pb_game_init(&g, &level, PB_DIFF_DEFAULT, &rng);
	g.intro = 0;
	g.no_compress = 1;
	g.compress_in = 1;
	for (i = 0; i < 2000 && !g.over && !g.won; ++i) {
		pb_game_frame(&g, i & 1 ? PB_IN_FIRE : 0, &rng);
		CHECK(!(g.events & PB_EV_COMPRESS));
	}

	// 80:A57C..A57D: a reload with nothing owed is silent. A latch of
	// two with one in the bank sends nothing either: A is the amount
	// sent by then, so it is zero at the test.
	static const struct { int16_t latch, bank; int volley; } owed[] = {
		{ 0, 40, 0 }, { 1, 40, 0 }, { 2, 1, 0 }, { 2, 2, 1 },
		{ 2, 40, 1 },
	};
	for (i = 0; i < (int) (sizeof owed / sizeof owed[0]); ++i) {
		pb_vs_match(&v, 0, 0, &rng);
		pb_vs_round(&v);
		p1 = &v.p[PB_VS_P1];
		p1->intro = 0;
		v.p[PB_VS_P2].intro = 0;
		p1->post = PB_POST_BANK;
		v.latch[PB_VS_P2] = owed[i].latch;
		v.commit[PB_VS_P2] = owed[i].bank;
		pb_vs_frame(&v, 0, 0);
		CHECK(!!(p1->events & PB_EV_VOLLEY) == owed[i].volley);
		CHECK(!(v.p[PB_VS_P2].events & PB_EV_VOLLEY));
		pb_vs_frame(&v, 0, 0);
		CHECK(!(p1->events & PB_EV_VOLLEY));
	}

	// loc_00F365: P1 topping out, P2 topping out and either side's clear
	// all decide the round, on one frame only.
	for (i = 0; i < 4; ++i) {
		pb_vs_match(&v, 0, 0, &rng);
		pb_vs_round(&v);
		p1 = &v.p[PB_VS_P1];
		p2 = &v.p[PB_VS_P2];
		p1->intro = p2->intro = 0;
		pb_vs_frame(&v, 0, 0);
		CHECK(!v.decided);
		if (i < 2) {
			pb_game_t *t = i ? p2 : p1;

			t->grid.cell[PB_DEADLINE_ROW][0] = 1;
			pb_game_deadline(t);
		} else {
			(i == 2 ? p1 : p2)->won = 1;
		}
		pb_vs_frame(&v, 0, 0);
		CHECK(v.decided);
		pb_vs_frame(&v, 0, 0);
		CHECK(!v.decided);
	}
}

// sub_05BBE7 (85:BBE8..BC10), and the two calls loc_05BB5F makes of it.
static void test_vs_record(void)
{
	pb_vs_rec_t r = { 0, 0, 0 };

	CHECK(pb_bcd(0) == 0x00 && pb_bcd(9) == 0x09);
	CHECK(pb_bcd(10) == 0x10 && pb_bcd(99) == 0x99);

	// No wins against an empty record is not a record, however many
	// rounds were lost: fewer others is what wins a tie.
	CHECK(!pb_vs_record(&r, 0, 2, 0));
	CHECK(r.win == 0 && r.loss == 0 && r.draw == 0);

	// More wins replace whatever the others were.
	CHECK(pb_vs_record(&r, 2, 5, 1));
	CHECK(r.win == 2 && r.loss == 5 && r.draw == 1);
	// Fewer never do, however clean.
	CHECK(!pb_vs_record(&r, 1, 0, 0));
	CHECK(r.win == 2 && r.loss == 5);
	// Equal wins: fewer others replace, equal or more do not.
	CHECK(!pb_vs_record(&r, 2, 5, 1));
	CHECK(!pb_vs_record(&r, 2, 6, 0));
	CHECK(!pb_vs_record(&r, 2, 7, 0));
	CHECK(pb_vs_record(&r, 2, 4, 1));
	CHECK(r.win == 2 && r.loss == 4 && r.draw == 1);
	CHECK(pb_vs_record(&r, 2, 0, 3));
	CHECK(r.loss == 0 && r.draw == 3);

	// The others add with the decimal flag off (85:BBF1..BBFA): 9 + 1 is
	// $0A against 10 + 0's $10, so as a BCD quirk they differ, where in
	// decimal they would tie and keep the record.
	r.win = 3;
	r.loss = 10;
	r.draw = 0;
	CHECK(pb_vs_record(&r, 3, 9, 1));
	CHECK(r.loss == 9 && r.draw == 1);

	// The draws are binary ($096C, INC at 80:FC71), so sixteen of them
	// add 16 against fifteen losses' $15 = 21 and beat it.
	r.win = 2;
	r.loss = 15;
	r.draw = 0;
	CHECK(pb_vs_record(&r, 2, 0, 16));
	CHECK(r.loss == 0 && r.draw == 16);

	// Two humans: either seat can beat it, P1's reading first and the
	// second call against what the first left (85:BB80, 85:BB8E).
	r.win = r.loss = r.draw = 0;
	CHECK(pb_vs_record(&r, 1, 3, 0));
	CHECK(pb_vs_record(&r, 3, 1, 0));
	CHECK(r.win == 3 && r.loss == 1 && r.draw == 0);
}

// Versus mode (docs/vs.md): the shared starting field, the cadence and
// gauge tables, the attack a shot sends and the garbage it rains back.
static void test_vs(void)
{
	pb_vs_t v;
	int r, c, i, n;

	// The starting field: 38 bubbles, rows 0-4, and P2's is P1's
	// mirrored within each row with the same colours.
	pb_vs_match(&v, 0, 1, &rng);
	pb_vs_round(&v);
	CHECK(pb_grid_count(&v.p[PB_VS_P1].grid) == PB_VS_START_CELLS);
	CHECK(pb_grid_count(&v.p[PB_VS_P2].grid) == PB_VS_START_CELLS);
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(&v.p[0].grid, r); ++c) {
			uint8_t a = v.p[PB_VS_P1].grid.cell[r][c];
			int m = PB_ROW_CELLS(&v.p[0].grid, r) - 1 - c;

			CHECK(a == v.p[PB_VS_P2].grid.cell[r][m]);
			if (r < PB_VS_START_ROWS)
				CHECK(a != PB_EMPTY);
			else
				CHECK(a == PB_EMPTY);
		}

	// 80:9E28..9E31: P2 starts on the balls P1 was dealt, every round,
	// and the deal it lost has still spent its two RNG steps (four for
	// the pair, after the starting field).
	CHECK(v.p[PB_VS_P2].loaded == v.p[PB_VS_P1].loaded);
	CHECK(v.p[PB_VS_P2].next == v.p[PB_VS_P1].next);
	for (i = 0; i < 64; ++i) {
		pb_vs_t d;
		pb_grid_t fa, fb;
		pb_rng_t want = rng;

		pb_vs_deal_start(&fa, &fb, PB_VS_START_CELLS,
		                 PB_VS_DEAL_MASK_ANY, &want);
		for (n = 0; n < 4; ++n)
			(void) pb_rng_step(&want);
		pb_vs_match(&d, 0, 0, &rng);
		pb_vs_round(&d);
		CHECK(d.p[PB_VS_P2].loaded == d.p[PB_VS_P1].loaded);
		CHECK(d.p[PB_VS_P2].next == d.p[PB_VS_P1].next);
		CHECK(memcmp(&want, &rng, sizeof want) == 0);
	}

	// Cadence: with a computer in the match both sides take the
	// combined-level table, otherwise their own level's.
	CHECK(v.p[PB_VS_P1].cadence_base
	      == pb_vs_gauge[PB_VS_G_CADENCE_CPU]);
	CHECK(v.p[PB_VS_P2].cadence_base
	      == pb_vs_gauge[PB_VS_G_CADENCE_CPU]);
	{
		pb_vs_t h;

		pb_vs_match(&h, 0, 0, &rng);
		pb_vs_round(&h);
		CHECK(h.p[PB_VS_P1].cadence_base
		      == pb_vs_gauge[PB_VS_G_CADENCE + h.level[0] - 1]);
		CHECK(h.p[PB_VS_P1].atk_sub
		      == pb_vs_gauge[PB_VS_G_SUB + h.level[0] - 1]);
		CHECK(h.p[PB_VS_P1].atk_add
		      == pb_vs_gauge[PB_VS_G_ADD + h.level[0] - 1]);
	}

	// The attract's versus demo (sub_0C825D and friends): its own two
	// fields over a 68-cell deal whose RNG steps are still spent, each
	// side's own scripted colours (no P2 copy), level 3's gauge, and on
	// reset's level 0 the words before the cadence and hurry tables.
	{
		pb_vs_t h;
		pb_vs_demo_t dm;
		pb_rng_t want = rng;
		pb_grid_t fa, fb;
		unsigned y, who;
		uint8_t rr, rc;

		for (who = 0; who < 2; ++who) {
			unsigned sc = who ? PB_DEMO_VS_P2 : PB_DEMO_VS_P1;

			dm.field[who] = pb_vs_demo_field[who];
			dm.rain[who] = pb_vs_demo_rain[who];
			dm.deal[who] = pb_demo_colours + pb_demos[sc].coff;
			dm.deal_n[who] = (uint8_t) pb_demos[sc].cn;
		}
		dm.cells = PB_VS_DEMO_CELLS;
		dm.rain_n = PB_VS_DEMO_RAIN;
		CHECK(PB_VS_DEMO_CELLS == PB_VS_START_MAX);

		pb_vs_deal_start(&fa, &fb, PB_VS_START_MAX,
		                 PB_VS_DEAL_MASK_ANY, &want);
		for (n = 0; n < 4; ++n)
			(void) pb_rng_step(&want);
		pb_vs_match(&h, 0, 0, &rng);
		h.level[0] = h.level[1] = 0;
		h.demo = &dm;
		pb_vs_round(&h);
		CHECK(memcmp(&want, &rng, sizeof want) == 0);
		for (y = 0; y < PB_VS_START_MAX; ++y) {
			unsigned sr = pb_vs_start[y][0], sc = pb_vs_start[y][1];
			unsigned m = PB_ROW_CELLS(&h.p[0].grid, sr) - 1 - sc;

			CHECK(h.p[PB_VS_P1].grid.cell[sr][sc]
			      == pb_vs_demo_field[0][y]);
			CHECK(h.p[PB_VS_P2].grid.cell[sr][m]
			      == pb_vs_demo_field[1][y]);
		}
		for (who = 0; who < 2; ++who) {
			const pb_game_t *g = &h.p[who];

			CHECK(g->loaded == dm.deal[who][0]);
			CHECK(g->next == dm.deal[who][1]);
			CHECK(g->endless);
			CHECK(g->compress_in == (uint16_t) pb_cadence_shots_base(
			          &g->grid, PB_VS_CADENCE_L0));
			// 80:EBBF's BPL: a step with bit 15 set is a step
			// of 0 (JP's level-0 word; US's is 299).
			CHECK(g->hurry_warn
			      == (((300u + PB_VS_HURRY_L0) & 0x8000u)
			          ? PB_HURRY_WARN - 300u
			          : (uint16_t) (PB_HURRY_WARN + PB_VS_HURRY_L0)));
			CHECK(g->atk_sub == pb_vs_gauge[PB_VS_G_SUB + 2]);
			CHECK(g->atk_add == pb_vs_gauge[PB_VS_G_ADD + 2]);
		}

		// sub_0C82E8: a garbage bubble's column, then its colour,
		// from the stream (80:A935, 80:A986), on an empty field.
		pb_grid_clear(&h.p[0].grid);
		h.p[0].rain.n = 1;
		h.p[0].rain.all = 0;
		h.p[0].rain.cols = 0;
		CHECK(pb_rain_one(&h.p[0].grid, &h.p[0].rain, &rng, 0,
		                  &rr, &rc));
		CHECK(h.p[0].grid.cell[rr][rc] == pb_vs_demo_rain[0][1]);
		CHECK(h.p[0].rain.demo_i == 2);
	}

	// A saturated bank sends seven bubbles and keeps the remainder;
	// a small one sends what it has, rounded down to a pair, and
	// keeps the odd bubble back.
	v.commit[PB_VS_P2] = 20;
	v.latch[PB_VS_P2] = 20;
	v.p[PB_VS_P1].intro = 0;
	v.p[PB_VS_P2].intro = 0;
	for (i = 0; i < 600 && !v.p[PB_VS_P1].rain.n; ++i)
		pb_vs_frame(&v, i < 2 ? PB_IN_FIRE : 0, 0);
	CHECK(v.p[PB_VS_P1].rain.n == PB_VS_ATK_SHOT / 2);
	CHECK(v.p[PB_VS_P1].rain.all == 1);
	CHECK(v.commit[PB_VS_P2] == 20 - PB_VS_ATK_SHOT);

	// The volley lands a bubble a frame, and the launcher is held
	// until it has.
	n = pb_grid_count(&v.p[PB_VS_P1].grid);
	for (i = 0; i < 8 && v.p[PB_VS_P1].rain.n; ++i)
		pb_vs_frame(&v, PB_IN_FIRE, 0);
	CHECK(v.p[PB_VS_P1].rain.n == 0);
	CHECK(pb_grid_count(&v.p[PB_VS_P1].grid)
	      == n + PB_VS_ATK_SHOT / 2);

	// The odd-bubble arm.
	pb_vs_match(&v, 0, 1, &rng);
	pb_vs_round(&v);
	v.p[PB_VS_P1].intro = 0;
	v.p[PB_VS_P2].intro = 0;
	v.commit[PB_VS_P2] = 5;
	v.latch[PB_VS_P2] = 5;
	for (i = 0; i < 600 && !v.p[PB_VS_P1].rain.n; ++i)
		pb_vs_frame(&v, i < 2 ? PB_IN_FIRE : 0, 0);
	CHECK(v.p[PB_VS_P1].rain.n == 2);
	CHECK(v.p[PB_VS_P1].rain.all == 0);
	CHECK(v.commit[PB_VS_P2] == 1);

	// A field emptied loses the round for the other player, and the
	// deadline row loses it for its own.
	pb_vs_match(&v, 0, 1, &rng);
	pb_vs_round(&v);
	pb_grid_clear(&v.p[PB_VS_P1].grid);
	v.p[PB_VS_P1].won = 1;
	CHECK(pb_vs_frame(&v, 0, 0));
	CHECK(v.loser == PB_VS_LOST_P2);
	pb_vs_score_round(&v);
	CHECK(v.wins[PB_VS_P1] == 1 && v.total[PB_VS_P1] == 1);
	CHECK(!pb_vs_match_over(&v));

	pb_vs_round(&v);
	CHECK(v.loser == 0);
	v.p[PB_VS_P2].grid.cell[PB_DEADLINE_ROW][0] = 3;
	pb_game_deadline(&v.p[PB_VS_P2]);
	CHECK(pb_vs_frame(&v, 0, 0));
	CHECK(v.loser == PB_VS_LOST_P2);
	pb_vs_score_round(&v);
	CHECK(v.wins[PB_VS_P1] == PB_VS_WINS);
	CHECK(pb_vs_match_over(&v));
}

// The computer player (85:F6A2): it should find a landing that pops when
// one exists, and it should actually get shots away.
static void test_vs_ai(void)
{
	pb_vs_t v;
	pb_ai_t ai;
	pb_pos_t land, out[8];
	pb_game_t *g;
	int i, fired = 0, before;

	// A pair sitting on the ceiling and the matching colour loaded:
	// the scan must stop on a landing that completes the group.
	pb_vs_match(&v, 0, PB_AI_LEVELS, &rng);
	pb_vs_round(&v);
	g = &v.p[PB_VS_P2];
	pb_grid_clear(&g->grid);
	g->grid.cell[0][3] = 4;
	g->grid.cell[0][4] = 4;
	g->loaded = 4;
	g->intro = 0;
	pb_ai_reset(&ai);
	for (i = 0; i < 4000 && ai.plan != PB_AI_DONE; ++i)
		pb_ai_frame(&ai, g, v.cpu[PB_VS_P2], v.opt, &rng);
	CHECK(ai.plan == PB_AI_DONE);
	CHECK(ai.target >= -PB_AIM_MAX && ai.target <= PB_AIM_MAX);
	pb_shot_predict(&g->grid, ai.target, &land);
	g->grid.cell[land.r][land.c] = 4;
	CHECK(pb_grid_group(&g->grid, land.r, land.c, out, 8) >= 3);

	// ...and over a whole round it fires, repeatedly, without the
	// planner ever wedging.
	pb_vs_match(&v, 0, PB_VS_CPU_DEFAULT, &rng);
	pb_vs_round(&v);
	v.p[PB_VS_P1].intro = 0;
	v.p[PB_VS_P2].intro = 0;
	pb_ai_reset(&ai);
	before = pb_grid_count(&v.p[PB_VS_P2].grid);
	for (i = 0; i < 20000; ++i) {
		unsigned in2 = pb_ai_frame(&ai, &v.p[PB_VS_P2],
		                           v.cpu[PB_VS_P2], v.opt,
		                           &rng);

		if (in2 & PB_IN_FIRE)
			++fired;
		if (pb_vs_frame(&v, 0, in2))
			break;
	}
	CHECK(fired >= 4);
	CHECK(pb_grid_count(&v.p[PB_VS_P2].grid) != before);
	// P1 never touched a button, so the hurry-up eventually fires for
	// it and one side or the other must have lost by now.
	CHECK(v.loser != 0);
}

// `pbhost demo`: attract demo 1 replayed through the core the way the
// port's AttractInput does it (60-frame lead-in, then the {frames, pad}
// pairs, a fire on the pad's rising edge), printing the bubble count
// and the shot state per frame to set against lua/out/demo1.log.
static int demo_trace(unsigned d)
{
	pb_grid_t lvl;
	pb_game_t gm;
	pb_rng_t lr = 0;
	unsigned pair = 0, left = d ? 0 : 60, held = 0, prev = 0, f, last = 999;
	uint32_t last_score = 0;

	if (d)
		pb_level_load(&lvl, pb_demos[d].round - 1, &lr);
	else
		pb_level_load_demo(&lvl);
	pb_game_init(&gm, &lvl, PB_DIFF_DEFAULT, &lr);
	pb_game_demo_colours(&gm, pb_demo_colours + pb_demos[d].coff,
	                     pb_demos[d].cn);
	gm.no_compress = (d == 0);
	{
		int r, c;

		printf("loaded=%u next=%u\n", gm.loaded, gm.next);
		for (r = 0; r < 6; ++r) {
			for (c = 0; c < (int) PB_ROW_CELLS(&gm.grid, r); ++c)
				printf("%u", gm.grid.cell[r][c]);
			printf("\n");
		}
	}
	for (f = 0; f < 1700; ++f) {
		unsigned in = 0, rise;

		if (left == 0) {
			if (pair < pb_demos[d].n) {
				left = pb_demo_pairs[pb_demos[d].off + pair].dur;
				held = pb_demo_pairs[pb_demos[d].off + pair].pad;
				++pair;
			} else {
				left = 0xFFFF;
			}
		}
		if (left != 0xFFFF)
			--left;
		rise = held & ~prev;
		prev = held;
		if (held & 0x0200) in |= PB_IN_LEFT;
		if (held & 0x0100) in |= PB_IN_RIGHT;
		if (held & 0x0800) in |= PB_IN_AIM_IN;
		if (held & 0x0400) in |= PB_IN_AIM_OUT;
		if (rise & 0x8080) in |= PB_IN_FIRE;
		if (rise & 0x0020) in |= PB_IN_FINE_L;
		if (rise & 0x0010) in |= PB_IN_FINE_R;
		pb_game_frame(&gm, in, &lr);
		if ((unsigned) pb_grid_count(&gm.grid) != last || gm.score != last_score || (gm.events & PB_EV_FIRE)) {
			last_score = gm.score;
			last = (unsigned) pb_grid_count(&gm.grid);
			printf("f%04u count=%u score=%lu%s aim=%d\n", f, last, (unsigned long) gm.score,
			       (gm.events & PB_EV_FIRE) ? " FIRE" : "", gm.aim);
		}
		if (gm.won || gm.over) {
			printf("f%04u %s\n", f, gm.won ? "WON" : "OVER");
			break;
		}
	}
	return 0;
}

// ./pbhost plan R [lose]: a played round for a frame comparison. The port's own logic
// tries every aim and colour for each shot and keeps the one that leaves the
// fewest bubbles, and the result is a pad script and a colour list that
// tools/replay_gen.py builds into the port (REPLAY=1) and lua/fx104_replay.lua
// plays on the original. A score or aim that then differs is a finding. `lose`
// keeps the worst shot instead, straight up, to reach the compress and GAME OVER.
// ./pbhost plan 0 FIELD plans CHALLENGE from the field the original dealt
// (`cell r c v` lines), holding the compress countdown so it can clear it.
#define PLAN_SHOTS 90

static unsigned plan_frame;
static int plan_state = -1;
static int plan_hold;

static void plan_note(pb_game_t *g)
{
	int st = g->sweep.state ? 100 + g->sweep.state : g->post;

	if (plan_hold)
		g->compress_in = 5;
	++plan_frame;
	if (st != plan_state)
		printf("state f%05u %d\n", plan_frame, st);
	plan_state = st;
}

static void plan_emit(unsigned *run, const char **last, const char *pad)
{
	if (*last && strcmp(*last, pad) == 0) {
		++*run;
		return;
	}
	if (*last)
		printf("step %u %s\n", *run, *last);
	*last = pad;
	*run = 1;
}

static int plan_settled(const pb_game_t *g)
{
	return !g->shot.active && !g->sweep.state && !g->post;
}

static int plan_try(const pb_game_t *g, int aim, uint8_t colour, pb_rng_t r)
{
	static pb_game_t t;
	int i, n, r0, c0, low = 0;

	t = *g;
	t.aim = aim;
	t.loaded = colour;
	t.fire_hold = 0;
	if (plan_hold)
		t.compress_in = 200;
	pb_game_frame(&t, PB_IN_FIRE, &r);
	if (!t.shot.active)
		return -1;
	for (i = 0; i < 900 && !plan_settled(&t) && !t.won && !t.over; ++i)
		pb_game_frame(&t, 0, &r);
	if (t.over)
		return 100000;
	if (t.won)
		return 0;
	n = pb_grid_count(&t.grid);
	for (r0 = 0; r0 < PB_ROWS; ++r0)
		for (c0 = 0; c0 < PB_COLS; ++c0)
			if (t.grid.cell[r0][c0] != PB_EMPTY)
				low = r0;
	return n * 100 + low;
}

static int plan_trace(unsigned round, int lose, const char *field)
{
	static pb_game_t g;
	static uint8_t colours[PLAN_SHOTS + 32];
	pb_grid_t lvl;
	pb_rng_t lr = 1, r0;
	unsigned shots = 0, run = 0, i;
	const char *last = NULL;
	int rr, cc;

	if (round == 0) {
		static pb_ch_t cg;
		FILE *f = fopen(field, "r");
		int v;

		if (!f)
			return 1;
		pb_ch_start(&cg, &g, &lr);
		pb_grid_clear(&g.grid);
		while (fscanf(f, " cell %d %d %d", &rr, &cc, &v) == 3)
			g.grid.cell[rr][cc] = (uint8_t) v;
		fclose(f);
		pb_game_reach_store(&g);
		plan_hold = 1;
		printf("mode ch\n");
	} else {
		pb_level_load(&lvl, round - 1, &lr);
		pb_game_init(&g, &lvl, PB_DIFF_DEFAULT, &lr);
	}
	r0 = lr;
	printf("round %u\n", round);
	for (rr = 0; rr < PB_ROWS - 2; ++rr)
		for (cc = 0; cc < PB_COLS; ++cc)
			if (g.grid.cell[rr][cc] != PB_EMPTY)
				printf("cell %d %d %u\n", rr, cc, g.grid.cell[rr][cc]);
	while (g.intro)
		pb_game_frame(&g, 0, &lr);
	while (!g.won && !g.over && shots < PLAN_SHOTS
	       && !(plan_hold && pb_grid_count(&g.grid) == 0)) {
		int best = 1 << 30, aim = g.aim, a;
		uint8_t colour = 1;
		unsigned c;

		// What is on the field, tried with every aim.
		for (a = lose ? 0 : -PB_AIM_MAX; a <= (lose ? 0 : PB_AIM_MAX); ++a)
			for (c = 1; c <= 8; ++c) {
				int k, on = 0, v;

				for (k = 0; k < PB_ROWS * PB_COLS && !on; ++k)
					on = g.grid.cell[k / PB_COLS][k % PB_COLS] == c;
				if (!on)
					continue;
				v = plan_try(&g, a, (uint8_t) c, lr);
				if (v < 0)
					continue;
				if (lose)
					v = -v + (1 << 20);
				if (v < best || (v == best && abs(a - g.aim) < abs(aim - g.aim))) {
					best = v;
					aim = a;
					colour = (uint8_t) c;
				}
			}
		g.loaded = colour;
		colours[shots] = colour;
		while (g.fire_hold || g.aim != aim) {
			const char *pad = g.aim > aim ? "Left" : g.aim < aim ? "Right" : "None";

			plan_emit(&run, &last, pad);
			pb_game_frame(&g, g.aim > aim ? PB_IN_LEFT
			                  : g.aim < aim ? PB_IN_RIGHT : 0, &lr);
			plan_note(&g);
		}
		printf("shot %u aim %d colour %u\n", shots, aim, colour);
		plan_emit(&run, &last, "B");
		pb_game_frame(&g, PB_IN_FIRE, &lr);
		plan_note(&g);
		if (g.shot.active)
			printf("flight f%05u x %04X y %04X\n", plan_frame,
			       (unsigned) g.shot.x & 0xFFFF, (unsigned) g.shot.y & 0xFFFF);
		while (!plan_settled(&g) && !g.won && !g.over) {
			plan_emit(&run, &last, "None");
			pb_game_frame(&g, 0, &lr);
			plan_note(&g);
		}
		++shots;
		printf("after %u count %d score %lu\n", shots, pb_grid_count(&g.grid),
		       (unsigned long) g.score);
	}
	if (last)
		printf("step %u %s\n", run, last);
	(void) r0;
	printf("colours");
	for (i = shots; i < shots + 32; ++i)
		colours[i] = colours[shots ? shots - 1 : 0];
	for (i = 0; i < shots + 32; ++i)
		printf(" %u", colours[i]);
	printf("\nend won %d over %d shots %u\n", g.won, g.over, shots);
	return 0;
}

// ./pbhost planvs FIELD: a two-human match's round from the fields the original
// dealt (`cell` for 1P, `cell2` for 2P), with 1P playing and 2P idle.
static int plan_vs(const char *field)
{
	static pb_vs_t v;
	static uint8_t colours[PLAN_SHOTS + 32];
	pb_rng_t lr = 1;
	pb_game_t *g = &v.p[PB_VS_P1];
	unsigned shots = 0, run = 0, i;
	const char *last = NULL;
	char kind[8];
	int rr, cc, val;
	FILE *f = fopen(field, "r");

	if (!f)
		return 1;
	pb_vs_match(&v, 0, 0, &lr);
	pb_vs_round(&v);
	pb_grid_clear(&v.p[PB_VS_P1].grid);
	pb_grid_clear(&v.p[PB_VS_P2].grid);
	while (fscanf(f, " %7s %d %d %d", kind, &rr, &cc, &val) == 4) {
		v.p[strcmp(kind, "cell2") ? PB_VS_P1 : PB_VS_P2].grid.cell[rr][cc] =
		    (uint8_t) val;
		printf("%s %d %d %d\n", kind, rr, cc, val);
	}
	fclose(f);
	pb_game_reach_store(&v.p[PB_VS_P1]);
	pb_game_reach_store(&v.p[PB_VS_P2]);
	plan_hold = 1;
	printf("mode vs\nround 1\n");
	while (g->intro)
		pb_vs_frame(&v, 0, 0);
	while (!v.loser && shots < PLAN_SHOTS && pb_grid_count(&g->grid) > 0) {
		int best = 1 << 30, aim = g->aim, a;
		uint8_t colour = 1;
		unsigned c;

		for (a = -PB_AIM_MAX; a <= PB_AIM_MAX; ++a)
			for (c = 1; c <= 8; ++c) {
				int k, on = 0, t;

				for (k = 0; k < PB_ROWS * PB_COLS && !on; ++k)
					on = g->grid.cell[k / PB_COLS][k % PB_COLS] == c;
				if (!on)
					continue;
				t = plan_try(g, a, (uint8_t) c, lr);
				if (t < 0)
					continue;
				if (t < best || (t == best && abs(a - g->aim) < abs(aim - g->aim))) {
					best = t;
					aim = a;
					colour = (uint8_t) c;
				}
			}
		g->loaded = colour;
		colours[shots] = colour;
		while (g->fire_hold || g->aim != aim) {
			const char *pad = g->aim > aim ? "Left" : g->aim < aim ? "Right" : "None";
			unsigned in = g->aim > aim ? PB_IN_LEFT : g->aim < aim ? PB_IN_RIGHT : 0;

			plan_emit(&run, &last, pad);
			pb_vs_frame(&v, in, 0);
			plan_note(g);
			v.p[PB_VS_P2].compress_in = 5;
		}
		printf("shot %u aim %d colour %u\n", shots, aim, colour);
		plan_emit(&run, &last, "B");
		pb_vs_frame(&v, PB_IN_FIRE, 0);
		plan_note(g);
		v.p[PB_VS_P2].compress_in = 5;
		while (!plan_settled(g) && !v.loser) {
			plan_emit(&run, &last, "None");
			pb_vs_frame(&v, 0, 0);
			plan_note(g);
			v.p[PB_VS_P2].compress_in = 5;
		}
		++shots;
		printf("after %u count %d score %lu\n", shots, pb_grid_count(&g->grid),
		       (unsigned long) g->score);
	}
	if (last)
		printf("step %u %s\n", run, last);
	printf("colours");
	for (i = shots; i < shots + 32; ++i)
		colours[i] = colours[shots ? shots - 1 : 0];
	for (i = 0; i < shots + 32; ++i)
		printf(" %u", colours[i]);
	printf("\nend loser %u shots %u\n", v.loser, shots);
	return 0;
}

// ./pbhost planboss: round 100, each shot the one that takes the most off the
// fight, by the fight's own logic.
static int plan_boss_settled(const pb_boss_t *b)
{
	return !b->shot.active && !b->sweep.state && !b->post;
}

static void plan_boss_note(const pb_boss_t *b)
{
	int st = b->sweep.state ? 100 + b->sweep.state : b->post;

	++plan_frame;
	if (st != plan_state)
		printf("state f%05u %d\n", plan_frame, st);
	plan_state = st;
}

static int plan_boss_try(const pb_boss_t *b, int aim, uint8_t colour, pb_rng_t r)
{
	static pb_boss_t t;
	int i;

	t = *b;
	t.aim = aim;
	t.loaded = colour;
	t.fire_hold = 0;
	pb_boss_frame(&t, PB_IN_FIRE, &r);
	if (!t.shot.active)
		return -1;
	for (i = 0; i < 900 && !plan_boss_settled(&t) && !t.won && !t.over; ++i)
		pb_boss_frame(&t, 0, &r);
	if (t.over)
		return 1 << 24;
	return (int) t.hp * 4096 + pb_grid_count(&t.grid);
}

static int plan_boss(void)
{
	static pb_boss_t b;
	static uint8_t colours[PLAN_SHOTS + 32];
	pb_rng_t lr = 1;
	unsigned shots = 0, run = 0, i;
	const char *last = NULL;
	int rr, cc;

	pb_boss_init(&b, 0, &lr);
	printf("round 100\n");
	for (rr = 0; rr < PB_ROWS - 2; ++rr)
		for (cc = 0; cc < PB_COLS; ++cc)
			if (b.grid.cell[rr][cc] != PB_EMPTY)
				printf("cell %d %d %u\n", rr, cc, b.grid.cell[rr][cc]);
	while (b.intro)
		pb_boss_frame(&b, 0, &lr);
	while (!b.won && !b.dying && !b.over && shots < PLAN_SHOTS) {
		int best = 1 << 30, aim = b.aim, a;
		uint8_t colour = 1;
		unsigned c;

		for (a = -PB_AIM_MAX; a <= PB_AIM_MAX; a += 2)
			for (c = 1; c <= 8; ++c) {
				int t = plan_boss_try(&b, a, (uint8_t) c, lr);

				if (t < 0)
					continue;
				if (t < best || (t == best && abs(a - b.aim) < abs(aim - b.aim))) {
					best = t;
					aim = a;
					colour = (uint8_t) c;
				}
			}
		b.loaded = colour;
		colours[shots] = colour;
		while (b.fire_hold || b.aim != aim) {
			const char *pad = b.aim > aim ? "Left" : b.aim < aim ? "Right" : "None";
			unsigned in = b.aim > aim ? PB_IN_LEFT : b.aim < aim ? PB_IN_RIGHT : 0;

			plan_emit(&run, &last, pad);
			pb_boss_frame(&b, in, &lr);
			plan_boss_note(&b);
		}
		printf("shot %u aim %d colour %u\n", shots, aim, colour);
		plan_emit(&run, &last, "B");
		pb_boss_frame(&b, PB_IN_FIRE, &lr);
		plan_boss_note(&b);
		while (!plan_boss_settled(&b) && !b.won && !b.over) {
			plan_emit(&run, &last, "None");
			pb_boss_frame(&b, 0, &lr);
			plan_boss_note(&b);
		}
		++shots;
		printf("after %u count %d score %lu hp %u\n", shots, pb_grid_count(&b.grid),
		       (unsigned long) b.score, b.hp);
	}
	if (last)
		printf("step %u %s\n", run, last);
	printf("colours");
	for (i = shots; i < shots + 32; ++i)
		colours[i] = colours[shots ? shots - 1 : 0];
	for (i = 0; i < shots + 32; ++i)
		printf(" %u", colours[i]);
	printf("\nend won %u dying %u over %u shots %u\n", b.won, b.dying, b.over, shots);
	return 0;
}

static unsigned ap_think = 60;

// ./pbhost autoplay SEEDS [BUDGET [THINK]]: every round played by the autoplay
// (src/autoplay.c) from SEEDS different words, BUDGET copy frames a frame
// (0: unlimited). Prints each round's losses and the worst decision.
static int autoplay_rounds(unsigned seeds, unsigned budget)
{
	static pb_game_t g;
	static pb_auto_t a;
	unsigned rnd, s, lost = 0, played = 0;
	unsigned long worst = 0, worst_wait = 0, hits = 0, misses = 0;
	unsigned long decisions = 0, sum_spent = 0, sum_think = 0, hurries = 0;
	uint8_t expect = 0;

	for (rnd = 0; rnd < (unsigned) pb_level_count(); ++rnd) {
		unsigned rlost = 0;
		unsigned long frames_sum = 0;

		for (s = 0; s < seeds; ++s) {
			pb_grid_t lvl;
			pb_rng_t lr = (pb_rng_t) (0x1234u + s * 0x9E37u + rnd * 77u);
			unsigned long f = 0, idle_from = 0;
			int was_busy = 1;

			pb_level_load(&lvl, (int) rnd, &lr);
			pb_game_init(&g, &lvl, PB_DIFF_DEFAULT, &lr);
			pb_auto_reset(&a, ap_think);
			while (!g.won && !g.over && f < 60ul * 60 * 15) {
				unsigned in;
				int b;

				unsigned k;

				pb_rng_step(&lr);
				in = pb_auto_frame(&a, &g, lr);
				for (k = 0; (!budget || k < budget) && pb_auto_step(&a); ++k)
					;
				if (a.spent > worst)
					worst = a.spent;
				if (in & PB_IN_FIRE) {
					expect = a.expect;
					++decisions;
					sum_spent += a.spent;
					sum_think += a.think;
				}
				pb_game_frame(&g, in, &lr);
				if (g.events & PB_EV_HURRY)
					++hurries;
				if ((g.events & PB_EV_RELOAD) && expect) {
					if (g.next == expect)
						++hits;
					else
						++misses;
					expect = 0;
				}
				++f;
				b = g.shot.active || g.post || g.sweep.state || g.intro;
				if (was_busy && !b)
					idle_from = f;
				if (!was_busy && b && f - idle_from > worst_wait)
					worst_wait = f - idle_from;
				was_busy = b;
			}
			++played;
			frames_sum += f;
			if (!g.won) {
				++rlost;
				++lost;
			}
		}
		printf("round %3u lost %u of %u, mean %lu s\n", rnd + 1, rlost, seeds,
		       frames_sum / seeds / 60);
	}
	printf("autoplay: %u lost of %u, worst decision %lu steps, longest wait %lu frames, third ball %lu right %lu wrong\n",
	       lost, played, worst, worst_wait, hits, misses);
	printf("autoplay: %lu shots, mean %lu steps and %lu frames' think a decision, %lu hurry-ups\n",
	       decisions, decisions ? sum_spent / decisions : 0,
	       decisions ? sum_think / decisions : 0, hurries);
	return lost != 0;
}

static int ap_show = -1;
static void autoplay_show(const pb_game_t *g);

// ./pbhost autoboss SEEDS [SHOW]: round 100 played by the autoplay from
// SEEDS different words (the field before every shot of seed SHOW).
static int autoplay_boss(unsigned seeds)
{
	static pb_boss_t b;
	static pb_autoboss_t a;
	unsigned s, lost = 0, hurries = 0;

	for (s = 0; s < seeds; ++s) {
		pb_rng_t lr = (pb_rng_t) (0x4321u + s * 0x9E37u);
		unsigned long f = 0, shots = 0;

		pb_boss_init(&b, 0, &lr);
		pb_autoboss_reset(&a, ap_think);
		while (!b.won && !b.over && f < 60ul * 60 * 15) {
			unsigned in;

			pb_rng_step(&lr);
			in = pb_autoboss_frame(&a, &b, lr);
			while (pb_autoboss_step(&a))
				;
			if (in & PB_IN_FIRE) {
				++shots;
				if (ap_show == (int) s) {
					pb_game_t view;

					memset(&view, 0, sizeof view);
					view.grid = b.grid;
					printf("shot %lu colour %u next %u aim %d hp %u value %ld\n",
					       shots, b.loaded, b.next, b.aim, b.hp, (long) a.best);
					autoplay_show(&view);
				}
			}
			pb_boss_frame(&b, in, &lr);
			if (b.events & PB_EV_HURRY)
				++hurries;
			++f;
		}
		if (!b.won)
			++lost;
		printf("boss seed %u: won %u over %u hp %u, %lu shots, %lu s\n", s,
		       b.won, b.over, b.hp, shots, f / 60);
	}
	printf("autoboss: %u lost of %u, %u hurry-ups\n", lost, seeds, hurries);
	return lost != 0;
}

static void autoplay_show(const pb_game_t *g)
{
	int r, c;

	for (r = 0; r < PB_DEADLINE_ROW + 1; ++r) {
		printf("  %2d %s", r, PB_ROW_INSET(&g->grid, r) ? " " : "");
		for (c = 0; c < PB_ROW_CELLS(&g->grid, r); ++c) {
			unsigned v = g->grid.cell[r][c];

			if (r < g->grid.ceil)
				printf("==");
			else if (v)
				printf("%c ", v < 10 ? '0' + v : 'a' + v - 10);
			else
				printf(". ");
		}
		printf("\n");
	}
}

// ./pbhost autoplay1 ROUND SEED: one round, the field after every shot.
static int autoplay_one(unsigned rnd, unsigned s)
{
	static pb_game_t g;
	static pb_auto_t a;
	pb_grid_t lvl;
	pb_rng_t lr = (pb_rng_t) (0x1234u + s * 0x9E37u + (rnd - 1) * 77u);
	unsigned long f = 0;
	unsigned shots = 0;

	pb_level_load(&lvl, (int) rnd - 1, &lr);
	pb_game_init(&g, &lvl, PB_DIFF_DEFAULT, &lr);
	pb_auto_reset(&a, ap_think);
	autoplay_show(&g);
	while (!g.won && !g.over && f < 60ul * 60 * 15) {
		unsigned in;

		pb_rng_step(&lr);
		in = pb_auto_frame(&a, &g, lr);
		while (pb_auto_step(&a))
			;
		if (in & PB_IN_FIRE)
			printf("shot %u colour %u next %u aim %d value %ld compress_in %u\n",
			       ++shots, g.loaded, g.next, g.aim, (long) a.best,
			       g.compress_in);
		pb_game_frame(&g, in, &lr);
		++f;
		if (in & PB_IN_FIRE) {
			while ((g.shot.active || g.post || g.sweep.state) && !g.over) {
				pb_rng_step(&lr);
				pb_game_frame(&g, 0, &lr);
				++f;
			}
			pb_auto_reset(&a, a.think);
			autoplay_show(&g);
		}
	}
	printf("end won %u over %u shots %u\n", g.won, g.over, shots);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "autoboss") == 0) {
		if (argc > 3)
			ap_show = atoi(argv[3]);
		return autoplay_boss((unsigned) atoi(argv[2]));
	}
	if (argc > 3 && strcmp(argv[1], "autoplay1") == 0)
		return autoplay_one((unsigned) atoi(argv[2]), (unsigned) atoi(argv[3]));
	if (argc > 4)
		ap_think = (unsigned) atoi(argv[4]);
	if (argc > 2 && strcmp(argv[1], "autoplay") == 0)
		return autoplay_rounds((unsigned) atoi(argv[2]),
		                       argc > 3 ? (unsigned) atoi(argv[3]) : 0u);
	if (argc > 1 && strcmp(argv[1], "planboss") == 0)
		return plan_boss();
	if (argc > 2 && strcmp(argv[1], "planvs") == 0)
		return plan_vs(argv[2]);
	if (argc > 2 && strcmp(argv[1], "plan") == 0)
		return plan_trace((unsigned) atoi(argv[2]), atoi(argv[2]) && argc > 3,
		                  argc > 3 ? argv[3] : NULL);
	if (argc > 1 && strcmp(argv[1], "demo") == 0)
		return demo_trace(argc > 2 ? (unsigned) atoi(argv[2]) : 0);
	(void) argc;
	(void) argv;

	test_neighbours_symmetric();
	test_groups();
	test_floaters();
	test_resolve();
	test_full_grid_bounds();
	test_shot_straight_up();
	test_reach_mask();
	test_shot_prediction();
	test_shot_hits_pair();
	test_shot_wall_bounce();
	test_levels_load();
	test_compress();
	test_specials();
	test_scoring();
	test_post_states();
	test_tremble();
	test_water_colour();
	test_vs_hurry();
	test_boss_cage();
	test_vs_row_deal();
	test_sound_events();
	test_vs_record();
	test_intro_clock();
	test_clear_reload();
	test_washed_shot();
	test_wild_ball();
	test_aim_and_orb_cell();
	test_bolt_latch();
	test_reach_store();
	test_demo_no_clear();
	test_challenge();
	test_boss();
	test_boss_sweep();
	test_boss_rain();
	test_aim_input();
	test_deadline();
	test_fade();
	test_password();
	test_vs();
	test_vs_ai();

	if (failures) {
		printf("selftest: %d FAILURES\n", failures);
		return 1;
	}
	printf("selftest: ok\n");
	return 0;
}
