//
// Puzzle Bobble for the Casio Loopy
//
// Round orchestration: aiming, firing, resolution, win/lose.
//

#include <string.h>

#include "pb.h"
#include "shoot.h"
#include "game.h"
// pb_vs_colmask / pb_vs_walk are sub_00A8E8's own tables; the extractor
// emits them beside the versus data because that is where the routine
// was first read, but the boss round's volley walks them too.
#include "pb_vs.h"

// sub_00A8B9: the population count of the reachable mask, which is what
// sub_00AB0C adds the difficulty code to.
unsigned pb_cadence_shots_base(const pb_grid_t *g, unsigned base)
{
	unsigned mask = pb_reach_mask(g), n = 0;

	while (mask) {
		n += mask & 1u;
		mask >>= 1;
	}
	return n + base;
}

unsigned pb_cadence_shots(const pb_grid_t *g)
{
	return pb_cadence_shots_base(g, PB_DIFF_DEFAULT);
}

// The deal (80:DCC6..DD11). The original divides its RNG by the number
// of set bits and walks the mask from bit 0 up -- colour 8 first --
// taking the remainder'th one; the bit index maps straight back to the
// colour. An EMPTY mask does not come back empty: 80:DC86..DC91 puts
// $FF in its place and divides by eight, so a field with nothing
// reachable deals any of the eight colours. `mix` is pb_rng_mix() of
// $0332 (80:DCA0..DCA9), the dividend at 80:DCAA; the remainder $4216
// is the pick.
uint8_t pb_deal_from_mask(unsigned mask, uint16_t mix)
{
	unsigned n = 0, i;

	mask &= 0xFFu;
	if (mask == 0)
		mask = 0xFFu;
	for (i = 0; i < 8; ++i)
		n += (mask >> i) & 1u;
	n = mix % n;
	for (i = 0; i < 8; ++i)
		if ((mask >> i) & 1u) {
			if (n == 0)
				return (uint8_t) (8 - i);
			--n;
		}
	return 0;
}

uint8_t pb_deal_colour(const pb_grid_t *g, uint16_t mix)
{
	return pb_deal_from_mask(pb_reach_mask(g), mix);
}

void pb_game_init(pb_game_t *g, const pb_grid_t *level, unsigned difficulty,
                  pb_rng_t *rng)
{
	memset(g, 0, sizeof *g);
	g->grid = *level;
	g->aim_side = 1;   // 80:BAD0..BADF: $08BE starts at $40, bit 6 set
	g->fire_hold_n = PB_FIRE_HOLD;
	pb_game_reach_store(g);
	// 80:9E58..9E76: the reach fill first (sub_00A4D6, run to the
	// end), then a step and a deal for the slot and the same again
	// for the on-deck ball.
	g->loaded = pb_deal_colour(&g->grid, pb_rng_mix(pb_rng_step(rng)));
	g->next = pb_deal_colour(&g->grid, pb_rng_mix(pb_rng_step(rng)));
	g->cadence_base = (uint16_t) difficulty;
	g->atk_add = PB_ATK_ADD;
	g->atk_sub = PB_ATK_SUB;
	g->compress_in = (uint16_t)
	    pb_cadence_shots_base(&g->grid, g->cadence_base);
	g->hurry_warn = PB_HURRY_WARN;
	g->intro = PB_ROUND_INTRO;
}

// 80:A51F..A529: the fill's result goes to $08AE and its colour count to
// $08B2, and an empty fill leaves both as they were. The deal (80:A61A) and
// the compress cadence (80:A45F, sub_00AB0C) read these, not the field as it
// stands by then.
void pb_game_reach_store(pb_game_t *g)
{
	unsigned mask = pb_reach_mask(&g->grid), n = 0;

	if (!mask)
		return;
	g->reach_mask = (uint16_t) mask;
	while (mask) {
		n += mask & 1u;
		mask >>= 1;
	}
	g->reach_n = (uint8_t) n;
}

static void over_start(pb_game_t *g)
{
	g->over = 1;
	g->events |= PB_EV_LOSE;
	g->over_scan = PB_ROWS * PB_COLS;
	g->over_take = 0;
}

// sub_00C0EA's second half: the eight cells of the deadline row, and
// nothing else, decide the round.
void pb_game_deadline(pb_game_t *g)
{
	int c;

	if (g->over || g->won)
		return;
	for (c = 0; c < PB_COLS; ++c)
		if (g->grid.cell[PB_DEADLINE_ROW][c])
			g->over = 1;
	if (g->over && g->defer_over) {
		g->over = 0;
		g->over_pending = 1;
	}
	if (g->over)
		over_start(g);
}

// loc_00F365: a decided versus round runs the fade over BOTH fields,
// $09EC,Y deciding which way each goes -- set (this player lost) greys
// the bubble, clear (this player won) takes it away.
void pb_game_fade(pb_game_t *g, int lost)
{
	g->over = 1;
	g->over_take = (uint8_t) (lost == 0);
	g->over_scan = PB_ROWS * PB_COLS;
}

// $85:BDB2: the pop award for a cluster of under ten, read straight off
// the BCD word table sub_05BD1A indexes with the cluster size.
static const uint16_t score_pop[10] = {
	0, 0, 0, 30, 60, 120, 240, 480, 960, 1920,
};

// $85:BE08: the drop award, 18 BCD longs. sub_05BDC6 clamps its index to
// the last one, so a drop of 17 or more pays 1,310,720.
static const uint32_t score_drop[PB_SCORE_DROP_MAX + 1] = {
	0, 20, 40, 80, 160, 320, 640, 1280, 2560, 5120,
	10240, 20480, 40960, 81920, 163840, 327680, 655360, 1310720,
};

// $85:BE7D: the field-clear bonus, one entry per ten seconds of round
// time, which sub_05BE50 splits as (sec - 1) / 10 and holds at the last
// band. Clear inside ten seconds and the round pays 30,000; take over
// two minutes and it pays 500.
static const uint32_t score_time[PB_SCORE_TIME_BANDS] = {
	30000, 20000, 12000, 8000, 5000, 5000, 3000,
	3000, 2000, 2000, 1000, 1000, 500,
};

// $8C:8062: the game-completion bonus, four words used as the high half
// of a BCD long.
static const uint32_t score_complete[4] = {
	50000000u, 10000000u, 1000000u, 500000u,
};

unsigned pb_score_complete_tier(unsigned difficulty, unsigned continues)
{
	unsigned i = 3;

	if (difficulty == 5)
		i = 2;
	else if (difficulty == 4)
		i = 1;
	else if (difficulty == 2)
		i = 0;
	if (continues)
		i = 3;
	return i;
}

uint32_t pb_score_tier(unsigned tier)
{
	return score_complete[tier & 3u];
}

uint32_t pb_score_complete(unsigned difficulty, unsigned continues)
{
	return score_complete[pb_score_complete_tier(difficulty, continues)];
}

uint32_t pb_score_add(uint32_t score, uint32_t award)
{
	if (award > PB_SCORE_MAX - score)
		return PB_SCORE_MAX;
	return score + award;
}

uint32_t pb_score_pop(int n)
{
	if (n < 0)
		return 0;
	if (n < (int) (sizeof score_pop / sizeof score_pop[0]))
		return score_pop[n];
	return (uint32_t) (n / 10) * PB_SCORE_POP_TEN
	       + (uint32_t) (n % 10) * PB_SCORE_POP_UNIT;
}

uint32_t pb_score_drop(int k)
{
	if (k < 0)
		return 0;
	if (k > PB_SCORE_DROP_MAX)
		k = PB_SCORE_DROP_MAX;
	return score_drop[k];
}

void pb_game_pay_bonus(pb_game_t *g)
{
	g->score = pb_score_add(g->score, g->clear_bonus);
	g->clear_bonus = 0;
}

uint32_t pb_score_time(unsigned sec)
{
	unsigned band = sec ? (sec - 1) / 10 : 0;

	if (band >= PB_SCORE_TIME_BANDS)
		band = PB_SCORE_TIME_BANDS - 1;
	return score_time[band];
}

void pb_aim_vector(int aim, int16_t *vx, int16_t *vy)
{
	int a = aim < 0 ? -aim : aim;

	if (a > PB_AIM_STEPS)
		a = PB_AIM_STEPS;
	*vx = (int16_t) (aim < 0 ? -pb_aim_vx[a] : pb_aim_vx[a]);
	*vy = pb_aim_vy[a];
}

// The aim half of 80:BEC1..BF34. The original keeps two components:
// $B0 from the new-press word, applied every frame, and $B4 from the
// held word, folded in only when the auto-repeat accumulator wraps.
// Held left/right live in $B4, and so do up/down -- up steps toward
// the centre (aim 0x40 there, 0 here) and down away from it, neither
// doing anything while the aim is already centred.
//
// The accumulator is the original's own: `$084A` += `$0846` each frame,
// and the held direction lands whenever that carries past 0x100.
// `$0846` is 0x00C0 (80:BAC1, with `$084A` zeroed beside it), i.e. 3
// steps in every 4 frames -- which is what the old measured pacing
// approximated, though it skipped the fourth frame of each cycle where
// the accumulator skips the first.
// $08BE: the last aim that was not dead centre, which is what the
// lightning bolt's direction is read from (80:BF7D..BF82).
void pb_aim_side(uint8_t *side, int aim)
{
	if (aim > 0)
		*side = 1;
	else if (aim < 0)
		*side = 0;
}

void pb_aim_step(int *aim, uint8_t *acc, unsigned in)
{
	unsigned t = (unsigned) *acc + PB_AIM_REPEAT;
	int d = 0;

	*acc = (uint8_t) t;
	// 80:BEC1..BF32: the fine edges in $B0, the held directions in $B4 and
	// $B4 joining $B0 when the accumulator carries.
	if (t >= 0x100) {
		if (in & PB_IN_LEFT)
			--d;
		if (in & PB_IN_RIGHT)
			++d;
		if ((in & PB_IN_AIM_IN) && *aim != 0)
			d += *aim > 0 ? -1 : 1;
		if ((in & PB_IN_AIM_OUT) && *aim != 0)
			d += *aim > 0 ? 1 : -1;
	}
	if (in & PB_IN_FINE_L)
		--d;
	if (in & PB_IN_FINE_R)
		++d;
	// 80:BF56..BF71: one step by the sign of the sum, then the clamp.
	if (d > 0 && *aim < PB_AIM_MAX)
		++*aim;
	else if (d < 0 && *aim > -PB_AIM_MAX)
		--*aim;
}

// The end-of-round fade (sub_00F416): the grid is walked backwards a
// bubble a frame, each one taking PB_CELL_GREY -- or being taken away
// altogether, which is what the winner's field does in versus. Empty
// cells cost no frame: the original's scan keeps stepping within the
// same call until it finds something to do.
static void over_step(pb_game_t *g)
{
	while (g->over_scan > 0) {
		unsigned i = --g->over_scan;
		uint8_t *cell = &g->grid.cell[i / PB_COLS][i % PB_COLS];

		if (*cell != PB_EMPTY && !(*cell & PB_CELL_GREY)) {
			if (g->over_take) {
				// 80:F44B/F44F: the two effect spawners a
				// pop fires, on the cell being taken.
				g->sweep.r = (uint8_t) (i / PB_COLS);
				g->sweep.c = (uint8_t) (i % PB_COLS);
				g->sweep.code = *cell;
				g->events |= PB_EV_FADE_POP;
				*cell = PB_EMPTY;
			} else {
				*cell |= PB_CELL_GREY;
			}
			return;
		}
	}
}

// Everything the original does once the sweeps are finished, which is
// its shot state 7 (sub_00A426): the compress countdown, then the clear
// or the deadline. It waits for them there, so it waits for them here.
static void pb_game_shot_tail(pb_game_t *g)
{
	// 80:A443..A45F: the countdown $08D2 (loc_00A43B jumps past the
	// whole of it, the DEC included, where the mode says so); at zero
	// the cadence reloads (sub_00AB0C), the grid shifts a row and the
	// stagger flips (sub_009D06), the map scrolls (sub_00829A). Then
	// 80:A46C..A474: versus and CHALLENGE go on to deal the vacated
	// top row in state 8; 1P goes straight to state 9.
	g->post = PB_POST_REACH;
	g->post_n = 0;
	if (!g->no_compress && --g->compress_in == 0) {
		// 80:A44F..A45B: the sound, in every mode that gets this far.
		g->events |= PB_EV_COMPRESS;
		g->compress_in = (uint16_t) (g->reach_n + g->cadence_base);
		pb_grid_compress(&g->grid);
		pb_anims_shift(&g->land, &g->glint);
		if (g->row_deal) {
			// Versus and CHALLENGE: no ceiling comes down. Only the
			// 1P arm of sub_00829A counts a hidden row ($08E2++ at
			// 80:82B5); here the vacated top row is dealt full by
			// state 8, so it stays a live row at the top of the
			// field -- the whole stack a row lower, the new row
			// where the old top one was (lua/fx70_vscompress.lua,
			// vscmp_after30.png).
			--g->grid.ceil;
			g->post = PB_POST_ROW;
			g->post_n = (uint8_t) PB_ROW_CELLS(&g->grid, 0);
		}
	}

	// 80:A48A adds a dealt row to $08A2 before 80:C0FA tests it, so a shot
	// that empties the field and triggers a compress does not win.
	if (pb_grid_count(&g->grid) == 0 && !g->endless
	    && g->post != PB_POST_ROW) {
		g->won = 1;
		g->events |= PB_EV_CLEAR;
		// The field-clear bonus is a TIME bonus, not the flat 30000
		// the round-1 measurement made it look like: sub_05BE50
		// bands the round's elapsed seconds. It is banked here and
		// paid when the SEC/PTS card goes up, which is where
		// 80:BC94 adds it.
		g->clear_bonus = pb_score_time(g->seconds);
	} else {
		pb_game_deadline(g);
	}
}

// sub_00A302 (80:A302..A33E): zero the eight counters, then over the
// player's first 0x70 cells of $7FD200 -- fourteen rows of eight --
// count every code from 1 to 8 (DEC; CMP #8; BCS skips 0 and the orbs).
// Run at the landing right after the shot is written (80:A164) and on
// the consumed-shot path (80:A1F4), before the orbs are searched.
void pb_game_colour_census(pb_game_t *g)
{
	int r, c;

	memset(g->colour_count, 0, sizeof g->colour_count);
	for (r = 0; r < 14; ++r)
		for (c = 0; c < PB_ROW_CELLS(&g->grid, r); ++c) {
			unsigned code = g->grid.cell[r][c];

			if (code >= 1 && code <= 8)
				++g->colour_count[code - 1];
		}
}

// sub_05E703 (85:E703..E726), run as the water arms (85:E455): every
// counter is decremented IN PLACE (85:E709..E70E), so a colour that is
// absent wraps to 0xFFFF and never wins. Then, from colour 8
// down to 1, the running pick moves to the lower colour whenever its
// count is not larger (CMP; BCC; TYX at 85:E717..E71C): the smallest
// count wins, ties to the lower code. The result, plus one, is what
// the washed cells take ($0A3A, copied to $0A38 per record at 85:E63F).
// So the water washes to the RAREST colour on the field.
uint8_t pb_game_water_colour(pb_game_t *g)
{
	unsigned x = 7, y;

	for (y = 0; y < 8; ++y)
		g->colour_count[y] = (uint16_t) (g->colour_count[y] - 1u);
	for (y = 7; y-- > 0;)
		if (g->colour_count[x] >= g->colour_count[y])
			x = y;
	return (uint8_t) (x + 1);
}

// Arm the next record of the running orb's script (85:E5F0): the cell
// it names and the delay before that cell is taken. A record pointing
// outside the field names nothing and is walked past, which is what the
// original does with 0xFFFF in $0A38.
static void orb_arm(pb_game_t *g)
{
	int delay, dcol, drow;
	pb_pos_t p;

	if (!pb_orb_script_rec(g->orb_code, g->orb_side, g->orb_i,
	                       &delay, &dcol, &drow)) {
		g->orb_t = 0;      // 85:E58F: a zero delay ends the effect
		g->orb_val = 0xFF;
		return;
	}
	++g->orb_i;
	g->orb_t = (uint8_t) delay;
	if (pb_grid_zone_cell(&g->grid, g->orb_r, g->orb_c, dcol, drow, &p)) {
		g->orb_pr = p.r;
		g->orb_pc = p.c;
		// $0A3A, set once by sub_05E358: what this effect writes.
		g->orb_val = g->orb_code == 11 ? g->orb_wash : PB_EMPTY;
	} else {
		g->orb_val = 0xFF;
	}
}

// Start the next queued orb, or report that they are all done.
static int orb_next(pb_game_t *g)
{
	if (g->orb_qi >= g->orb_qn) {
		g->orb_code = 0;
		return 0;
	}
	g->orb_code = g->orb_qcode[g->orb_qi];
	g->orb_r = g->orb_q[g->orb_qi].r;
	g->orb_c = g->orb_q[g->orb_qi].c;
	++g->orb_qi;
	// 85:E40D..E41C: the bolt's direction is read once, as it arms. The
	// aim keeps running through the effect (80:BEBB) and does not change
	// it.
	g->orb_side = g->aim_side;
	// 85:E455..E458: the water's colour is chosen as its effect arms.
	if (g->orb_code == 11)
		g->orb_wash = pb_game_water_colour(g);
	// sub_05E472, at the top of sub_05E358: the orb's own sound goes
	// into the ring as its effect is armed, so a landing that fires
	// more than one is heard more than once.
	g->events |= PB_EV_ORB;
	g->orb_i = 0;
	// 85:E3CC, E3F7, E43A: the prepared cell starts as the orb's own, and
	// 85:E5D5 pays nothing for it.
	g->orb_pr = g->orb_r;
	g->orb_pc = g->orb_c;
	g->orb_val = PB_EMPTY;
	g->orb_t = PB_ORB_DELAY0;   // 85:E385
	// The sprite, at the burst's own anchor (85:E36A / 85:E376).
	g->orb_fx_i = 0;
	g->orb_fx_t = 0;
	g->orb_fx_p = 0;
	g->orb_fx_flip = 0;
	g->orb_fx_x = (int16_t) (PB_FIELD_X
	                         + pb_cell_x(&g->grid, g->orb_r, g->orb_c)
	                         - 6 + PB_OFX_DX);
	g->orb_fx_y = (int16_t) (pb_cell_y(g->orb_r) - 6 + PB_OFX_DY);
	return 1;
}

// The water's own arm (85:E53F): every other frame the column grows a
// step until it is full length, and after that it pours, eight pixels a
// frame, until it is off the bottom of the screen. Its flip turns over
// every third frame ($0A26's 0x4000 at 85:E57D).
static int orb_fx_water(pb_game_t *g)
{
	if (++g->orb_fx_t >= PB_OFX_WATER_TICKS) {
		g->orb_fx_t = 0;
		if (g->orb_fx_i < PB_OFX_WATER_GROW) {
			++g->orb_fx_i;
		} else {
			g->orb_fx_y = (int16_t) (g->orb_fx_y
			                         + PB_OFX_WATER_FALL);
			if (g->orb_fx_y >= PB_OFX_WATER_END)
				return 0;
		}
	}
	if (++g->orb_fx_p >= PB_OFX_WATER_FLIP) {
		g->orb_fx_p = 0;
		g->orb_fx_flip ^= 1u;
	}
	return 1;
}

// One frame of the effect's sprite (sub_05E494), and the thing that
// says when the effect is over. The flame walks its six frames once
// and stops (85:E4C9); the bolt loops its two (85:E4F4) and slides two
// pixels a frame the way its script sweeps, until it is off the field
// (85:E528 / 85:E534); the water has its own arm above.
static int orb_fx_step(pb_game_t *g)
{
	const uint8_t *dur;
	unsigned n;

	if (g->orb_code == 11)
		return orb_fx_water(g);
	if (g->orb_code == 9) {
		dur = pb_ofx_flame_dur;
		n = PB_OFX_FLAME_STEPS;
	} else {
		dur = pb_ofx_bolt_dur;
		n = PB_OFX_BOLT_STEPS;
	}
	if (!g->orb_fx_t) {
		if (g->orb_fx_i >= n) {
			if (g->orb_code == 9)
				return 0;
			g->orb_fx_i = 0;
		}
		g->orb_fx_p = g->orb_fx_i;
		g->orb_fx_t = dur[g->orb_fx_i];
		++g->orb_fx_i;
	}
	--g->orb_fx_t;
	if (g->orb_code == 10) {
		if (g->orb_side) {
			g->orb_fx_x = (int16_t) (g->orb_fx_x
			                         - PB_OFX_BOLT_STEP);
			if (g->orb_fx_x < 0)
				return 0;
		} else {
			g->orb_fx_x = (int16_t) (g->orb_fx_x
			                         + PB_OFX_BOLT_STEP);
			if (g->orb_fx_x >= PB_OFX_BOLT_END)
				return 0;
		}
	}
	return 1;
}

// One frame of sub_05E58E's own half: count the delay down and, when it
// runs out, take the cell the last record prepared and prepare the
// next. The script finishing does NOT finish the effect -- the sprite
// above does, and it outlasts the script by a few frames to a few
// dozen.
static void orb_cells(pb_game_t *g)
{
	if (!g->orb_t)
		return;              // 85:E58F: the script has run out
	if (--g->orb_t)
		return;
	// 85:E59D: the prepared cell, unless it went away meanwhile.
	if (g->orb_val != 0xFF
	    && g->grid.cell[g->orb_pr][g->orb_pc] != PB_EMPTY) {
		g->grid.cell[g->orb_pr][g->orb_pc] = g->orb_val;
		// 85:E5CD/E5D2: 500 for a wash, 800 for a kill, paid as
		// the script walks rather than in one lump.
		if (g->orb_pr == g->orb_r && g->orb_pc == g->orb_c) {
			// 85:E5D5: its own cell.
		} else if (g->orb_val) {
			++g->orb_washed;
			g->score = pb_score_add(g->score, 500);
		} else {
			++g->orb_destroyed;
			g->score = pb_score_add(g->score, 800);
			g->attack += (int16_t) PB_ATK_POP;
		}
	}
	orb_arm(g);
}

// The two halves together, in the order 85:E4A4 has them. Returns 0
// once every queued orb has finished.
static int orb_step(pb_game_t *g)
{
	if (!g->orb_code && !orb_next(g))
		return 0;
	orb_cells(g);
	if (!orb_fx_step(g))
		return orb_next(g);
	return 1;
}

// Shot state 14's tail (80:A3B0): with the effect finished, the colour
// group under the shot is counted and the machine goes to the pop sweep
// or straight to the floater search.
static void resolve_colour(pb_game_t *g, int r, int c, int fired)
{
	int popped = 0;

	// The colour group is NOT cleared here. Shot state 3 (80:A3DB)
	// counts it, pays the pop score, and hands over to state 4's
	// sweep -- which takes one bubble a frame. So this marks them and
	// the sweep below removes them; the pop score is the ROM's own
	// table at $85:BDB2 (sub_05BD1A), paid now as it is there.
	// 80:A3C0..A3C8 floods from the FIRED colour, and 80:D56F..D574 stops
	// at once if the cell no longer holds it: a shot a water orb washed
	// to another colour pops nothing, unless the wash was its own colour.
	if (g->grid.cell[r][c] == g->shot.colour)
		popped = pb_grid_mark_group(&g->grid, r, c, g->sweep.cell,
		                            (int) (sizeof g->sweep.cell
		                                   / sizeof g->sweep.cell[0]));
	if (popped >= 3) {
		g->score = pb_score_add(g->score, pb_score_pop(popped));
		g->sweep.state = PB_SWEEP_POP;
		g->sweep.n = (uint8_t) popped;
	} else if (fired) {
		// A shot the orbs consumed never colour-pops, but what they
		// stranded still falls: straight to state 5's floater
		// search.
		g->sweep.state = PB_SWEEP_FIND;
	} else {
		g->sweep.state = PB_SWEEP_NONE;
	}
	g->sweep.i = 0;
	g->sweep.pop = 0;
	g->sweep.drop = 0;
	// loc_00A41F: no group means state 7 next frame; a sweep sets it
	// when it is over (80:A85E).
	g->post = g->sweep.state ? PB_POST_NONE : PB_POST_TAIL;
}

int pb_game_orbs(pb_game_t *g, int r, int c)
{
	int fired;

	// 80:A164 (and 80:A1F4): the colour census, the shot included,
	// before the orbs are searched (sub_00A24E at 80:A16C).
	pb_game_colour_census(g);
	fired = pb_grid_orbs(&g->grid, r, c, g->orb_q, g->orb_qcode,
	                     PB_ORB_QUEUE);

	g->orb_qn = (uint8_t) fired;
	g->orb_qi = 0;
	g->orb_code = 0;
	g->orb_destroyed = 0;
	g->orb_washed = 0;
	g->orb_sr = (uint8_t) r;
	g->orb_sc = (uint8_t) c;
	if (fired) {
		g->sweep.state = PB_SWEEP_ORB;
		// 80:A211 arms the first one on the landing frame itself,
		// which is where its sound belongs.
		orb_next(g);
	}
	return fired;
}

// One frame of the pop and drop sweeps -- shot states 4, 5 and 6
// (80:A750, 80:A7BF, 80:A7DB). Each of the two sweeps takes exactly one
// marked bubble a frame and returns; the search between them is its own
// frame. The bubble taken is left in sw->r/sw->c/sw->code, which is what
// the platform draws a burst or a faller from.
unsigned pb_sweep_step(pb_grid_t *g, pb_sweep_t *sw)
{
	if (sw->state == PB_SWEEP_FIND) {
		// State 5: sub_00D5D0 marks what no longer hangs, and the
		// drop sweep starts on the next frame.
		sw->n = (uint8_t) pb_grid_mark_floaters(
		    g, sw->cell,
		    (int) (sizeof sw->cell / sizeof sw->cell[0]));
		sw->i = 0;
		// 80:A7D1: state 6 next, with fallers or without. Finding none
		// is its own frame, which fx104_replay.lua logged on the
		// original: states 5, 6 and 7 on three frames.
		sw->state = PB_SWEEP_DROP;
		return PB_SWEPT_NOTHING;
	}

	if (sw->i < sw->n) {
		pb_pos_t p = sw->cell[sw->i++];

		sw->r = p.r;
		sw->c = p.c;
		sw->code = g->cell[p.r][p.c];
		g->cell[p.r][p.c] = PB_EMPTY;
		if (sw->state == PB_SWEEP_POP) {
			++sw->pop;
			// 80:A7A3 (JP 80:A777): a walk reaching cell 0 goes to state 5 at
			// once, without the frame that finds nothing left.
			if (p.r == 0 && p.c == 0)
				sw->state = PB_SWEEP_FIND;
			return PB_SWEPT_POP;
		}
		++sw->drop;
		return PB_SWEPT_DROP;
	}

	if (sw->state == PB_SWEEP_POP) {
		// 80:A7B5: sub_00AB57's debit closes the pop sweep, then
		// state 5.
		sw->state = PB_SWEEP_FIND;
		return PB_SWEPT_POP_END;
	}
	sw->state = PB_SWEEP_NONE;
	return PB_SWEPT_DONE;
}

static void pb_game_sweep(pb_game_t *g)
{
	// State 13 is over once the search has started.
	if (g->sweep.state != PB_SWEEP_POP)
		g->sweep.wild = 0;
	if (g->sweep.state == PB_SWEEP_ORB) {
		if (orb_step(g))
			return;
		resolve_colour(g, g->orb_sr, g->orb_sc, 1);
		return;
	}

	switch (pb_sweep_step(&g->grid, &g->sweep)) {
	case PB_SWEPT_POP:
		// 80:A796: two on the gauge a bubble.
		g->attack += (int16_t) PB_ATK_POP;
		// JP 80:A338..A36F: state 13 fires the same burst pair as the pop
		// sweep with no sound and no count, which is what the fade's
		// event tells the front end.
		g->events |= g->sweep.wild ? PB_EV_FADE_POP : PB_EV_POP;
		// 80:A7A3 (JP 80:A777): cell 0 ends the sweep there and then.
		if (g->sweep.state == PB_SWEEP_FIND && !g->sweep.wild)
			g->attack -= (int16_t) g->atk_sub;
		break;
	case PB_SWEPT_DROP:
		// 80:A83A: sub_00ABAD a faller.
		g->attack += (int16_t) g->atk_add;
		g->events |= PB_EV_DROP;
		break;
	case PB_SWEPT_POP_END:
		if (!g->sweep.wild)
			g->attack -= (int16_t) g->atk_sub;
		break;
	case PB_SWEPT_DONE:
		// 80:A857: the drop table is paid ONCE, with the count the
		// sweep finished on ($0896,Y), and then state 7 -- which
		// runs on the next frame.
		if (g->sweep.drop)
			g->score = pb_score_add(
			    g->score, pb_score_drop(g->sweep.drop));
		g->post = PB_POST_TAIL;
		break;
	default:
		break;
	}
}

// sub_00DE13 (entered at 80:DE13, the caller's own entry): the carrier
// starts at the bottom of the field and covers the distance to the cell
// at PB_RAIN_STEP a frame. A cell already below that point gets none --
// 80:DE49's BCC leaves $B6 zero and the caller blits the ball straight
// away -- and so does a full table (80:DE24..DE3C: no free object and
// none to take over, the port's carriers having a table of their own).
void pb_rain_launch(pb_rain_t *rn, int r, int c, uint8_t code)
{
	unsigned i, k;
	uint16_t t;
	int d = PB_RAIN_Y0 - r * PB_ROW_PITCH;

	if (d < 0)
		return;
	// The carrier: the first free object from the top slot down.
	for (k = PB_RAIN_CARS; k-- > 0;)
		if (!rn->car[k].v)
			break;
	if (k >= PB_RAIN_CARS)
		return;
	// 80:DE53: the distance with bit 15 set, which is what the mover
	// counts down and what its low bits wobble x by.
	rn->car[k].v = (uint16_t) (d | 0x8000u);
	rn->car[k].y = (int16_t) (PB_RAIN_BALL_Y + PB_RAIN_Y0);
	rn->car[k].dx = 0;
	rn->car[k].r = (uint8_t) r;
	rn->car[k].c = (uint8_t) c;
	rn->car[k].code = code;
	// The blit's countdown is that distance in whole steps, and a cell
	// less than one step up gets a zero -- 80:A99B..A9A3, where the
	// caller blits the ball at once and queues nothing.
	t = (uint16_t) (d >> PB_RAIN_SHIFT);
	if (!t)
		return;
	// sub_00AA16 searches the queue from the last slot DOWN and never
	// tests slot 0: a full queue lands on it and overwrites whatever
	// was there, which is the original's own answer to overflowing.
	// A slot is free once its countdown has run out (80:AA20), carrier
	// or no carrier.
	for (i = PB_RAIN_SLOTS; --i > 0;)
		if (!rn->q[i].t)
			break;
	rn->q[i].t = t;
	rn->q[i].r = (uint8_t) r;
	rn->q[i].c = (uint8_t) c;
	rn->busy = 1;
}

void pb_rain_fly(pb_rain_t *rn)
{
	unsigned i, busy = 0;
	int shown = 0;

	// 80:DED4, the mover's kind-1 arm: the velocity down by
	// PB_RAIN_VDEC until it goes non-negative and the slot is done,
	// the carrier up by PB_RAIN_STEP, and x by one pixel on the
	// velocity's low bits -- which cycle in fours, so it is a
	// two-pixel sway rather than a drift.
	for (i = 0; i < PB_RAIN_CARS; ++i) {
		uint16_t v;

		if (!rn->car[i].v)
			continue;
		v = (uint16_t) (rn->car[i].v - PB_RAIN_VDEC);
		if (!(v & 0x8000u)) {
			rn->car[i].v = 0;
			continue;
		}
		rn->car[i].v = v;
		if ((v & 0x1Fu) >= 0x18u || (v & 0x1Fu) < 0x08u)
			--rn->car[i].dx;
		else
			++rn->car[i].dx;
		rn->car[i].y = (int16_t) (rn->car[i].y - PB_RAIN_STEP);
	}
	// sub_00AA68: the blit queue, walked from the last slot down, at
	// most ONE bubble appearing a frame. A slot whose turn came while
	// another was appearing is left at 0xFFFF and takes the next
	// frame -- 80:AAB7 stores $BA there, which is why the test at the
	// top of the slot is a SIGN test and not just a zero one. `busy`
	// is $B8, which the original ORs BEFORE the countdown, so the
	// frame the last bubble appears still counts as arriving.
	for (i = PB_RAIN_SLOTS; i-- > 0;) {
		uint16_t t = rn->q[i].t;

		if (!t)
			continue;
		busy = 1;
		if (!(t & 0x8000u) && --t) {
			rn->q[i].t = t;
			continue;
		}
		if (shown) {
			rn->q[i].t = 0xFFFF;
			continue;
		}
		shown = 1;
		rn->q[i].t = 0;
	}
	rn->busy = (uint8_t) (busy != 0);
}

// sub_0C82E8: outside the versus demo it hands back what it was given;
// in it, the next nibble of the player's garbage stream. The ROM's
// reader has no end: its stream is 38 nibbles and then whatever follows
// in the bank. The port keeps the first PB_VS_DEMO_RAIN nibbles of that
// as the ROM has them, and holds the last after them.
static unsigned rain_demo(pb_rain_t *rn, unsigned v)
{
	if (!rn->demo)
		return v;
	v = rn->demo[rn->demo_i < rn->demo_n ? rn->demo_i : rn->demo_n - 1u];
	if (rn->demo_i < rn->demo_n)
		++rn->demo_i;
	return v;
}

// sub_00A8E8: one garbage bubble. The column comes from the volley --
// a saturated one fills them right to left, otherwise a pseudo-random
// column that this volley has not used yet -- and the bubble lands at
// the bottom of that column's stack.
int pb_rain_one(pb_grid_t *g, pb_rain_t *rn, pb_rng_t *rng, int no_one,
                uint8_t *out_r, uint8_t *out_c)
{
	unsigned col, i, phase;
	int found = -1;
	int fr = 0, fc = 0;

	if (rn->all) {
		col = rn->n;
	} else {
		// 80:A903..A90D reads $0332 as it stands -- no step --
		// bits 2-4, less one unless it was zero.
		col = (unsigned) (*rng >> 2) & 7u;
		if (col)
			--col;
		for (i = 0; i < PB_VS_COLS; ++i) {
			if (!(pb_vs_colmask[col] & rn->cols))
				break;
			if (++col >= PB_VS_COLS)
				col = 0;
		}
		rn->cols |= pb_vs_colmask[col];
	}
	// 80:A935: in the versus demo sub_0C82E8 swaps the column for its
	// stream's -- after the volley's own pick has marked $089A.
	col = rain_demo(rn, col);
	if (col >= PB_VS_COLS)
		col = PB_VS_COLS - 1;

	// The walk starts at the deadline row and climbs; the answer is
	// the last empty cell before the first occupied one.
	phase = g->phase & 1u;
	for (i = 0; i < PB_VS_WALK; ++i) {
		unsigned r = pb_vs_walk[phase][i][0];
		unsigned c = col + pb_vs_walk[phase][i][1];

		if (c >= PB_ROW_CELLS(g, r))
			continue;
		if (g->cell[r][c] != PB_EMPTY)
			break;
		found = 1;
		fr = (int) r;
		fc = (int) c;
	}
	if (found < 0)
		return 0;

	// 80:A974..A984: a step, the low three bits plus one -- and in the
	// boss round, again while that is colour 1.
	do {
		g->cell[fr][fc] = (uint8_t) ((pb_rng_step(rng) & 7u) + 1u);
	} while (no_one && g->cell[fr][fc] == 1);
	// 80:A986: ...and the colour, the step already spent.
	g->cell[fr][fc] = (uint8_t) rain_demo(rn, g->cell[fr][fc]);
	// 80:A997: the cell is written now, but what carries the bubble
	// up to it is launched here and the canvas waits for it.
	pb_rain_launch(rn, fr, fc, g->cell[fr][fc]);
	*out_r = (uint8_t) fr;
	*out_c = (uint8_t) fc;
	return 1;
}

// sub_00A5E3, the reload: the slot takes the on-deck colour ($0862 <-
// $086E), a new on-deck colour is dealt (80:A61A, from the mask the
// fill left in $08AE, with no step of $0332), and the slot ball comes
// back ($085E = $B400).
// The two bubble animations, one frame (sub_00FD75). The durations live
// in the platform's tables (pb_cards.h); the core only needs to know
// they are lists ending in a zero, so it takes them as parameters.
#include "pb_anim_tabs.h"

// sub_00FCE9 / sub_00FD02 (80:A135, 80:A160): the sparkle on the bubble
// that just stuck, frame -1, timer 1.
void pb_land_arm(pb_land_t *l, unsigned r, unsigned c)
{
	l->on = 1;
	l->r = (uint8_t) r;
	l->c = (uint8_t) c;
	l->frame = -1;
	l->timer = 1;
}

// sub_00FD92: the landing sparkle's step.
void pb_land_step(pb_land_t *l, const pb_grid_t *g)
{
	if (!l->on)
		return;
	// 80:FD97: the bubble is gone (popped), so is the sparkle.
	if (g->cell[l->r][l->c] == PB_EMPTY) {
		l->on = 0;
		return;
	}
	if (--l->timer != 0)
		return;
	++l->frame;
	l->timer = pb_anim_land_dur((unsigned) l->frame);
	if (l->timer == 0)
		l->on = 0;
}

// 80:FDD7..FDFE: a fresh cell for the glint -- a step of $0332, bits
// 0-6 doubled, folded under 0xA0, plus 0x10: a grid index in rows
// 1..10 -- and frame 0's duration.
#ifndef PB_GLINT_DIV
#define PB_GLINT_DIV 1
#endif

static void glint_pick(pb_glint_t *gl, pb_rng_t *rng, const pb_grid_t *g)
{
	unsigned idx = (pb_rng_step(rng) & 0x7Fu) << 1;

	if (idx >= 0xA0u)
		idx -= 0xA0u;
	idx += 0x10u;
	gl->r = (uint8_t) (idx >> 4);
	gl->c = (uint8_t) ((idx & 0xFu) >> 1);
	gl->frame = 0;
	gl->timer = pb_anim_glint_dur(0);
	// The compromise: of the picks that land on a bubble, show one in
	// PB_GLINT_DIV. A pick on nothing is not counted (it repicks next
	// frame), so the shown share is of the glints that would have
	// played.
	gl->hide = 0;
	if (PB_GLINT_DIV > 1 && gl->c < PB_ROW_CELLS(g, gl->r)
	    && g->cell[gl->r][gl->c] != PB_EMPTY) {
		gl->seq = (uint8_t) ((gl->seq + 1u) % PB_GLINT_DIV);
		gl->hide = gl->seq != 0;
	}
}

// sub_00FDB6: the glint's step.
void pb_glint_step(pb_glint_t *gl, const pb_grid_t *g, pb_rng_t *rng)
{
	// 80:FDBB / FDC1: an empty cell or an idle timer means a new pick
	// this frame (a pick on an empty cell shows nothing and picks
	// again next frame).
	if (gl->c >= PB_ROW_CELLS(g, gl->r) || g->cell[gl->r][gl->c] == PB_EMPTY
	    || gl->timer == 0) {
		glint_pick(gl, rng, g);
		return;
	}
	if (--gl->timer != 0)
		return;
	++gl->frame;
	gl->timer = pb_anim_glint_dur(gl->frame);
	if (gl->timer == 0)
		glint_pick(gl, rng, g);
}

int pb_glint_show(const pb_glint_t *gl, const pb_grid_t *g, int busy,
                  unsigned *r, unsigned *c)
{
	uint8_t code;

	// sub_00FEBE: never while a carrier flies ($09D0), only colours
	// 1..7, and only on the frames the visibility table says.
	if (busy || gl->timer == 0)
		return 0;
	if (gl->hide)
		return 0;
	if (gl->c >= PB_ROW_CELLS(g, gl->r))
		return 0;
	code = g->cell[gl->r][gl->c];
	if (code < 1 || code > 7)
		return 0;
	if (!pb_anim_glint_vis(gl->frame))
		return 0;
	*r = gl->r;
	*c = gl->c;
	return 1;
}

// sub_00FD30 (80:9D08): both trackers a row down with the grid.
void pb_anims_shift(pb_land_t *l, pb_glint_t *gl)
{
	if (l->r < PB_ROWS - 1)
		++l->r;
	if (gl->r < PB_ROWS - 1)
		++gl->r;
}

int pb_game_glint(const pb_game_t *g, unsigned *r, unsigned *c)
{
	return pb_glint_show(&g->glint, &g->grid, g->rain.busy, r, c);
}

// loc_0C823A: the next scripted colour, the last one holding.
static uint8_t demo_colour(pb_game_t *g)
{
	uint8_t v = g->deal_list[g->deal_i < g->deal_n ? g->deal_i
	                                                : g->deal_n - 1u];

	if (g->deal_i < g->deal_n)
		++g->deal_i;
	return v;
}

void pb_game_demo_colours(pb_game_t *g, const uint8_t *list, unsigned n)
{
	// 80:BB2E..BB39: with a demo id in $0A6E the bubble count takes the
	// same +1 bias as CHALLENGE's, so a demo clears its field and plays on.
	g->endless = 1;
	g->deal_list = list;
	g->deal_n = (uint8_t) n;
	g->deal_i = 0;
	g->loaded = demo_colour(g);
	g->next = demo_colour(g);
}

static void reload(pb_game_t *g, pb_rng_t *rng)
{
	g->loaded = g->next;
	g->next = pb_deal_from_mask(g->reach_mask, pb_rng_mix(*rng));
	// sub_05EE5A at 80:A61E: a demo takes its scripted colour instead.
	if (g->deal_list)
		g->next = demo_colour(g);
	// JP 80:A5E1..A5EC: a wild ball owed comes before the deal.
	if (g->wild_pending) {
		g->wild_pending = 0;
		g->next = PB_CODE_WILD;
	}
	g->slot_parked = 0;
	g->events |= PB_EV_RELOAD;
}

// One frame of the states past the landing (see PB_POST_* in game.h).
static void post_step(pb_game_t *g, pb_rng_t *rng)
{
	switch (g->post) {
	case PB_POST_GROUP:
		// sub_00A3DB: count the group under the shot; a sweep or
		// state 7 follows.
		resolve_colour(g, g->stuck_r, g->stuck_c, 0);
		break;

	case PB_POST_TAIL:
		pb_game_shot_tail(g);
		break;

	case PB_POST_ROW: {
		// sub_00A497: one cell of the vacated top row a frame, from
		// the last column down (80:A476 starts $0892 at 0xC or 0xE),
		// each dealt through sub_00DD17 -- every colour for two
		// humans, the computer's mask otherwise.
		unsigned c = (unsigned) g->post_n - 1u;

		g->grid.cell[0][c] = pb_deal_from_mask(
		    g->row_mask, pb_rng_mix(pb_rng_step(rng)));
		if (--g->post_n == 0) {
			g->post = PB_POST_REACH;
		}
		break;
	}

	case PB_POST_REACH: {
		// sub_00A4F3: the fill starts on the first frame and resumes
		// (sub_00D704) until it is done, PB_REACH_BUDGET probes a
		// frame; the mask is only read on completion, so only the
		// frame count matters here.
		if (g->post_n == 0) {
			unsigned probes = 0;

			pb_reach_fill(&g->grid, &probes);
			g->post_n = (uint8_t) ((probes + PB_REACH_BUDGET - 1u)
			                       / PB_REACH_BUDGET);
			if (g->post_n == 0)
				g->post_n = 1;
		}
		if (--g->post_n == 0) {
			pb_game_reach_store(g);
			g->post = PB_POST_BANK;
		}
		break;
	}

	case PB_POST_BANK:
		// sub_00A53B takes the opponent's bank (the versus caller
		// does that before this frame) and, with nothing to rain, falls
		// straight into the reload; a volley is state 11 first.
		if (g->rain.n || g->rain.busy) {
			g->post = PB_POST_VOLLEY;
		} else {
			reload(g, rng);
			g->post = PB_POST_EXIT;
		}
		break;

	case PB_POST_VOLLEY:
		// sub_00A5B5: the caller lands the volley a bubble a frame
		// while this holds; loc_00A5CF reloads once it is down.
		if (!g->rain.n && !g->rain.busy) {
			reload(g, rng);
			g->post = PB_POST_EXIT;
		}
		break;

	case PB_POST_EXIT:
	default:
		// sub_00A6DC, one frame, then idle.
		g->post = PB_POST_NONE;
		break;
	}
}

// sub_00D2E4 (80:D2E4..D32F), which sub_00BE5F runs every frame no card
// is up (80:BFE1..BFEE). The boss round pins the countdown at 8
// (80:D2E9) so it never trembles; at 3 or more shots to go the lift
// $08A6, its counter $08AA and the warning latch $0834 are all zeroed
// (80:D2F7..D303). Under 3, the first frame latches $0834 = 9 and
// queues sound $09 ten frames on (80:D309..D31A); every frame the
// counter steps and the lift is 0 on the frames whose count has the
// low bits (8 * $08D2 - 1) clear and 2 otherwise (80:D31D..D32B) --
// so the field rides 2 px high with a one-frame drop every 16 frames
// at two shots to go and every 8 at one. sub_0083E5 adds the lift to
// the field's twelve OPT words each frame; the OBJ rows 11-13
// (80:F702), the landing sparkle (80:FE96) and the glint (80:FECD)
// subtract it from their y; nothing else moves. Verified on the SNES
// (lua/fx86_tremble.lua: out/tremble.log, tremble_0042..44.png).
static void tremble_step(pb_game_t *g)
{
	if (g->compress_in >= 3) {
		g->tremble = 0;
		g->tremble_t = 0;
		g->tremble_warn = 0;
		return;
	}
	if (!g->tremble_warn) {
		g->tremble_warn = 1;
		g->events |= PB_EV_COMPRESS_WARN;
	}
	++g->tremble_t;
	g->tremble = (g->tremble_t & (8u * g->compress_in - 1u)) ? 2 : 0;
}

// JP 80:A131, loc_00A1D8: a wild ball is not written to the field and gets no
// sparkle (no sub_00FC30). A burst of its own code goes off where it stopped
// (80:A1DA), and with a neighbour it is state 13 next frame, else state 7
// (80:A229). No pop score, no BUBBLE count and no sound anywhere on the way,
// which lua/fx101_wild.lua confirmed on the original.
static void wild_land(pb_game_t *g, int r, int c)
{
	int n = pb_grid_wild_mark(&g->grid, r, c, g->sweep.cell,
	                          (int) (sizeof g->sweep.cell
	                                 / sizeof g->sweep.cell[0]));

	g->slot_parked = 1;
	g->stuck_r = (uint8_t) r;
	g->stuck_c = (uint8_t) c;
	g->wild_land = 1;
	g->sweep.n = (uint8_t) n;
	g->sweep.i = 0;
	g->sweep.pop = 0;
	g->sweep.drop = 0;
	g->sweep.wild = n != 0;
	g->sweep.state = n ? PB_SWEEP_POP : PB_SWEEP_NONE;
	g->post = n ? PB_POST_NONE : PB_POST_TAIL;
}

void pb_game_frame(pb_game_t *g, unsigned in, pb_rng_t *rng)
{
	g->events = 0;
	g->wild_land = 0;
	if (g->over) {
		over_step(g);
		return;
	}
	// 80:BFD6 runs the shot machine whatever the clear is doing, so the
	// reload still happens under the banner: 80:A5FB's test of $098E is
	// there for it. It deals from the mask it had, the fill being empty.
	if (g->won && !g->post && !g->sweep.state)
		return;
	if (g->won)
		in = 0;
	// 80:BD5C..BD6E: CHALLENGE ends the round only at $0852 == 0, so a
	// losing compress deals its row and reloads first.
	if (g->over_pending && !g->post && !g->sweep.state) {
		g->over_pending = 0;
		over_start(g);
		over_step(g);
		return;
	}

	// The round clock (80:BCDE): the intro counts itself down, and only
	// once it is gone does a frame count towards the next second. The
	// seconds are what the field-clear bonus is paid from.
	if (g->won) {
		// The bonus is already banked, and the card reads the seconds.
	} else if (g->intro > 0) {
		if (--g->intro == 0)
			g->fire_hold = g->fire_hold_n;
	} else if (++g->sec_frames == 60) {
		g->sec_frames = 0;
		if (g->seconds < PB_ROUND_SEC_MAX)
			++g->seconds;
	}

	pb_aim_step(&g->aim, &g->aim_acc, in);
	pb_aim_side(&g->aim_side, g->aim);

	// sub_00FD75 (80:BD2C): the two bubble animations, ahead of the
	// shot machine -- and the glint's pick is a draw on $0332, so its
	// place in the frame is part of the sequence.
	pb_land_step(&g->land, &g->grid);
	pb_glint_step(&g->glint, &g->grid, rng);

	// Hurry-up: idle too long and the warning shows, then the shot
	// fires itself -- the script at $80:EE23 (docs/disasm.md "Hurry-up").
	// 80:BFDE..BFE8 holds it at its start through the intro, and 80:EBB6
	// walks it only at $0852 == 0, so a landing's frames do not count.
	if (g->intro > 0) {
		g->idle = 0;
	} else if (!g->shot.active && !g->rain.n && !g->rain.busy
	           && !g->sweep.state && !g->post) {
		if (g->idle < 0xFFFF)
			++g->idle;
		// hurry_warn is the first step's length: 300, or less by the
		// two-human HANDICAP (sub_00EE9B); the steps after it are the
		// same 330 frames whatever it was.
		if (g->idle == g->hurry_warn)
			g->events |= PB_EV_HURRY;
		if (g->idle >= g->hurry_warn + (PB_HURRY_FIRE - PB_HURRY_WARN))
			in |= PB_IN_FIRE;
	}

	// Only state 0 fires (sub_00A725): a landing runs states 3-16
	// first, the sweeps and a volley among them.
	if (g->rain.n || g->rain.busy || g->sweep.state || g->post)
		in &= ~(unsigned) PB_IN_FIRE;
	// 80:A036..A043: nor under the intro or $0AEC, but a demo skips both
	// (80:A022), its replay being timed from the round's first frame.
	if (!g->deal_list && (g->intro > 0 || g->fire_hold))
		in &= ~(unsigned) PB_IN_FIRE;
	if (g->fire_hold)
		--g->fire_hold;

	if (!g->shot.active && (in & PB_IN_FIRE)) {
		// sub_00A01C fires $0862, the slot's colour; the on-deck
		// ball $086E only moves into the slot at the reload.
		pb_shot_fire(&g->grid, &g->shot, g->aim, g->loaded);
		g->events |= PB_EV_FIRE;
		g->idle = 0;
	}

	if (g->shot.active && g->shot.bounced) {
		g->shot.bounced = 0;
		g->events |= PB_EV_BOUNCE;
		g->score = pb_score_add(g->score, PB_SCORE_BOUNCE);
	}

	if (g->shot.active) {
		pb_pos_t stuck;

		int hit = pb_shot_step(&g->grid, &g->shot, &stuck);

		if (hit && g->shot.colour == PB_CODE_WILD) {
			wild_land(g, stuck.r, stuck.c);
		} else if (hit) {
			g->grid.cell[stuck.r][stuck.c] = g->shot.colour;
			g->events |= PB_EV_STICK;
			// 80:A150..A153: the slot ball's y goes to $E600 as
			// the shot sticks, and only the reload restores it.
			g->slot_parked = 1;
			g->stuck_r = stuck.r;
			g->stuck_c = stuck.c;
			pb_land_arm(&g->land, stuck.r, stuck.c);

			// Special orbs adjacent to the landing fire FIRST
			// (docs/specials.md): +1000 each. Their zones are
			// scripts, walked a cell at a time by the sweep
			// below, and each cell pays as it is taken. What
			// they strand is NOT dropped here either: it goes
			// through the same drop sweep the colour pop feeds.
			// The colour group is only counted once every
			// effect has finished, which is what shot state 14
			// waits for.
			if (pb_game_orbs(g, stuck.r, stuck.c)) {
				g->score = pb_score_add(
				    g->score,
				    (uint32_t) (g->orb_qn * 1000));
				g->sweep.i = 0;
				g->sweep.pop = 0;
				g->sweep.drop = 0;
			} else {
				// loc_00A1A9: state 3, which runs next frame.
				g->post = PB_POST_GROUP;
			}
		}
	} else if (g->sweep.state) {
		pb_game_sweep(g);
	} else if (g->post) {
		post_step(g, rng);
	}

	// After the shot machine, so the landing that takes the countdown
	// under 3 lifts the field on the same frame (out/tremble.log,
	// f0027: $08D2 2, $08A6 2, $08AA 1 together). Not under the round
	// card, where the original runs sub_00EE7D instead.
	if (g->intro == 0)
		tremble_step(g);
}
