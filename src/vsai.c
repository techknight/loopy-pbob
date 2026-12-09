//
// Puzzle Bobble for the Casio Loopy
//
// The computer player. This is the original's own (sub_05F6A2), which
// runs for any side whose $0ABC/$0ABE says a computer is on it: a
// planner that walks the aim outward from centre, resolves each aim with
// the same trajectory tables the real shot uses and scores the landing
// with the same cluster fill, and a driver that then steers the aim
// there and presses fire. docs/vs.md carries the trace.
//

#include <string.h>

#include "pb.h"
#include "shoot.h"
#include "game.h"
#include "vsai.h"
#include "pb_vs.h"

// The rows the danger flag looks at (sub_05FAD9 ORs the eight cells of
// $7FD260, which is row 6).
#define AI_DANGER_ROW 6

static unsigned param(unsigned level, unsigned opt, unsigned kind)
{
	unsigned i = opt * PB_AI_LEVELS + level - 1u;

	if (i >= sizeof pb_ai_param / sizeof pb_ai_param[0])
		i = sizeof pb_ai_param / sizeof pb_ai_param[0] - 1u;
	return pb_ai_param[i][kind];
}

// sub_05FB93: the roll is ($0332 >> 2) AND 15, and the carry the caller
// branches on is set when it comes out at or above the parameter -- so a
// small parameter is a good player.
static int rolled_over(unsigned level, unsigned opt, unsigned kind,
                       pb_rng_t *rng)
{
	// 85:FB97..FBA0: sub_05893D, then $0332 >> 2, low four bits.
	unsigned r = (unsigned) (pb_rng_step(rng) >> 2) & 0x0Fu;

	return r >= param(level, opt, kind);
}

static unsigned cell_of(unsigned r, unsigned c)
{
	return r * PB_COLS + c;
}

// The scan records the aim it reached a cell with, in the original's own
// encoding (0x40 straight up), so that a centred aim is not mistaken for
// an empty slot.
static uint8_t seen_code(int aim)
{
	return (uint8_t) (aim + 0x40);
}

static int seen_aim(uint8_t code)
{
	return (int) code - 0x40;
}

// sub_05FBC5: drop the colour in, run the ordinary same-colour fill, put
// the cell back. A group of three or more -- one that would actually pop
// -- is worth eight more than its size.
static unsigned ai_score(pb_game_t *g, unsigned r, unsigned c,
                         uint8_t colour)
{
	pb_pos_t out[8];
	uint8_t was = g->grid.cell[r][c];
	int n;

	g->grid.cell[r][c] = colour;
	n = pb_grid_group(&g->grid, (int) r, (int) c, out,
	                  (int) (sizeof out / sizeof out[0]));
	g->grid.cell[r][c] = was;
	if (n >= 3)
		n += 8;
	if (n > 0xFF)
		n = 0xFF;
	return (unsigned) n;
}

// 85:F7BB: the scan walks outward from centre, alternating sides.
static int probe_aim(unsigned probe)
{
	int k = (int) (probe >> 1);

	return (probe & 1u) ? -(k + 1) : k;
}

void pb_ai_reset(pb_ai_t *ai)
{
	memset(ai, 0, sizeof *ai);
	ai->plan = PB_AI_OFF;
}

// sub_05F998: the first landing the scan recorded, in cell order.
static void pick_first(pb_ai_t *ai)
{
	unsigned r, c;

	ai->pick = 0;
	for (r = 0; r < PB_DEADLINE_ROW; ++r)
		for (c = 0; c < PB_COLS; ++c)
			if (ai->seen[cell_of(r, c)]) {
				ai->pick = (int16_t) seen_aim(ai->seen[cell_of(r, c)]);
				return;
			}
}

// sub_05F9B3 and sub_05F9E7: walk the cells the original prefers to land
// in and take, respectively, the best-scoring one and the first that
// would pop.
static void pick_ordered(pb_ai_t *ai, const pb_grid_t *g, int best_only)
{
	unsigned phase = g->phase & 1u, i;
	unsigned best = 0;

	ai->pick = 0;
	for (i = 0; i < pb_ai_order_len[phase]; ++i) {
		unsigned r = pb_ai_order[phase][i][0];
		unsigned c = pb_ai_order[phase][i][1];
		unsigned k;

		if (c >= (unsigned) PB_ROW_CELLS(g, r))
			continue;
		k = cell_of(r, c);
		if (!ai->seen[k])
			continue;
		if (best_only) {
			if (ai->score[k] > best) {
				best = ai->score[k];
				ai->pick = (int16_t) seen_aim(ai->seen[k]);
			}
		} else if (ai->score[k] >= 3) {
			ai->pick = (int16_t) seen_aim(ai->seen[k]);
			return;
		}
	}
}

// The planner, one step a frame (the original's $0AC0 dispatch).
static void plan_step(pb_ai_t *ai, pb_game_t *g, unsigned level,
                      unsigned opt, pb_rng_t *rng)
{
	pb_pos_t land;
	unsigned k;

	switch (ai->plan) {
	case PB_AI_SCAN_INIT: {
		unsigned c;

		ai->danger = 0;
		for (c = 0; c < PB_COLS; ++c)
			if (g->grid.cell[AI_DANGER_ROW][c])
				ai->danger = 1;
		ai->ready = -1;
		ai->drive = 0;
		ai->probe = 0;
		ai->best = 0;
		memset(ai->seen, 0, sizeof ai->seen);
		ai->nlist = 0;
		ai->plan = PB_AI_SCAN;
		break;
	}

	case PB_AI_SCAN: {
		int aim = probe_aim(ai->probe);

		pb_shot_predict(&g->grid, aim, &land);
		k = cell_of(land.r, land.c);
		if (!ai->seen[k]) {
			ai->seen[k] = seen_code(aim);
			ai->pick = (int16_t) aim;
			++ai->best;
			++ai->nlist;
			ai->score[k] = (uint8_t) ai_score(g, land.r, land.c,
			                                  g->loaded);
#if !PB_ROM_JP
			// 85:F7F1..F805 stops at the first landing scoring 3.
			// The JP's sub_05F7B6 walks all $78 aims every time.
			if (ai->score[k] >= 3) {
				ai->plan = PB_AI_RANK_INIT;
				break;
			}
#endif
		}
		if (++ai->probe >= PB_AI_PROBES)
			ai->plan = PB_AI_RANK_INIT;
		break;
	}

	case PB_AI_RANK_INIT:
		ai->probe = 0;
		ai->best = 0;
		ai->pick = 0;
		ai->improve = 0;
		ai->plan = PB_AI_RANK;
		break;

	case PB_AI_RANK: {
		unsigned n = PB_ROWS * PB_COLS;

		while (ai->probe < n && !ai->seen[ai->probe])
			++ai->probe;
		if (ai->probe >= n) {
			ai->plan = PB_AI_CHOOSE;
			break;
		}
		k = ai->probe;
		ai->score[k] = (uint8_t) ai_score(g, k / PB_COLS,
		                                  k % PB_COLS, g->loaded);
		if (ai->score[k] >= 2 && ai->score[k] > ai->best) {
			ai->best = ai->score[k];
			ai->pick = (int16_t) seen_aim(ai->seen[k]);
			++ai->improve;
		}
		++ai->probe;
		break;
	}

	case PB_AI_CHOOSE:
		// 85:F890 and 85:F8BB: one candidate is taken as it stands,
		// none falls back to the first landing found, and a real
		// choice is made off the preference list -- how carefully
		// depends on the level.
		if (ai->improve == 0)
			pick_first(ai);
		else if (ai->improve > 1) {
			if (ai->danger)
				pick_ordered(ai, &g->grid, 1);
			else
				pick_ordered(ai, &g->grid,
				             rolled_over(level, opt, 5,
				                         rng));
		}
		ai->plan = PB_AI_COMMIT;
		break;

	case PB_AI_COMMIT: {
		// 85:F8D4: a level that rolls over its accuracy threshold
		// aims where it meant to; otherwise it is three steps left
		// or one right of it.
		int aim = ai->pick;

		// 85:F8DF..F8EA: a step, bit 2 of $0332, less three.
		if (!rolled_over(level, opt, 7, rng))
			aim += (pb_rng_step(rng) & 4u) ? 1 : -3;
		if (aim < -PB_AIM_MAX)
			aim = -PB_AIM_MAX;
		if (aim > PB_AIM_MAX)
			aim = PB_AIM_MAX;
		ai->target = (int16_t) aim;
		ai->ready = 1;
		ai->plan = PB_AI_DONE;
		break;
	}

	default:
		break;
	}
}

// The driver (sub_05F6C7): the delays, then steer and fire.
static unsigned drive_step(pb_ai_t *ai, const pb_game_t *g, unsigned level,
                           unsigned opt, pb_rng_t *rng)
{
	unsigned in = 0;
	int d;

	switch (ai->drive) {
	case 0:
		if (ai->danger) {
			ai->drive = 2;
			break;
		}
		ai->delay = (int16_t) param(level, opt, 0);
		ai->drive = 1;
		break;

	case 1:
		if (--ai->delay > 0)
			break;
		ai->drive = 2;
		/* fall through */

	case 2:
		if (ai->danger)
			ai->delay = (int16_t) param(level, opt, 2);
		else if (rolled_over(level, opt, 3, rng))
			ai->delay = 0;
		else
			ai->delay = (int16_t) param(level, opt, 1);
		ai->drive = 3;
		break;

	default:
		if (ai->delay > 0)
			--ai->delay;
		d = ai->target - g->aim;
		if (d > 0)
			in |= PB_IN_RIGHT;
		else if (d < 0)
			in |= PB_IN_LEFT;
		else if (ai->delay == 0 && ai->ready > 0) {
			ai->ready = 0;
			ai->drive = 0;
			in |= PB_IN_FIRE;
		}
		break;
	}
	return in;
}

unsigned pb_ai_frame(pb_ai_t *ai, pb_game_t *g, unsigned level,
                     unsigned opt, pb_rng_t *rng)
{
	if (level == 0 || g->over || g->won)
		return 0;

	// 80:A04D leaves the planner off when a computer fires, and
	// 80:A6EC restarts it once the next ball is on the launcher.
	if (g->shot.active || g->rain.n || g->sweep.state
	    || (g->post && g->post != PB_POST_EXIT)) {
		ai->plan = PB_AI_OFF;
		return 0;
	}
	if (ai->plan == PB_AI_OFF) {
		ai->plan = PB_AI_SCAN_INIT;
		ai->drive = 0;
		ai->ready = 0;
	}

	plan_step(ai, g, level, opt, rng);

	// 85:F6CE..F6D6: nothing is pressed under the intro or the fire hold.
	if (g->intro || g->fire_hold)
		return 0;
	return drive_step(ai, g, level, opt, rng);
}
