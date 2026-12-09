//
// Puzzle Bobble for the Casio Loopy
//
// The autoplay's round play (autoplay.h): the helpers both rounds share,
// then the search (autoplay_impl.h) once for rounds 1-99 and once for
// round 100.
//

#include <string.h>

#include "pb.h"
#include "shoot.h"
#include "game.h"
#include "boss.h"
#include "autoplay.h"

// A copy is given up on after this many frames (a landing settles in a
// few dozen; specials and big drops take longer).
#define SIM_CAP 1500
// Frames on the chosen aim before the fire, so the aim can be seen; the
// waits that pick the third ball's colour come on top.
#define FIRE_WAIT 8
// The longest a decision may think: the hurry-up fires the launcher by
// itself 645 frames after it goes idle (PB_HURRY_FIRE), and the steer
// across the whole arc takes 160.
#define THINK_MAX 300
#define THINK_MIN 8

// The weights of the field's value (judge_grid): the shots it still
// wants and the bubbles on it; of what the third ball could take away;
// and in the boss round, of a point of the boss's HP.
#ifndef W_COMP
#define W_COMP 100
#endif
#ifndef W_BALL
#define W_BALL 50
#endif
#ifndef W_POP
#define W_POP 200
#endif
#ifndef W_RM
#define W_RM 50
#endif
#ifndef W_HP
#define W_HP 3000
#endif
// The third ball's landings are found from every FU_STEP-th aim.
#ifndef FU_STEP
#define FU_STEP 6
#endif

#define V_WIN (-1000000L)
#define V_LOSE 1000000L

#ifdef PB_AUTO_STATS
pb_auto_stats_t pb_auto_stats;
#endif

static unsigned side_bit(int aim)
{
	return aim < 0 ? 1u : aim > 0 ? 2u : 4u;
}

static int nearer(int a, int b, int to)
{
	int da = a - to, db = b - to;

	return (da < 0 ? -da : da) < (db < 0 ? -db : db);
}

// Insert first shot `i` into the best-first list `list` of `len`,
// ranked by `val`.
static void rank(uint8_t *list, unsigned len, unsigned i, int32_t v,
                 const int32_t *val)
{
	unsigned k;

	for (k = 0; k < len; ++k)
		if (list[k] == 0xFF || v < val[list[k]]) {
			memmove(&list[k + 1], &list[k], len - 1 - k);
			list[k] = (uint8_t) i;
			return;
		}
}

// boss.c's touches_cage: a landing beside the cage is a hit.
static int touches_cage(const pb_grid_t *g, int r, int c)
{
	pb_pos_t nb[6];
	int m, i;

	m = pb_grid_neighbours(g, r, c, nb);
	for (i = 0; i < m; ++i)
		if (g->cell[nb[i].r][nb[i].c] == PB_BOSS_CAGE)
			return 1;
	return 0;
}

// The shots the field still wants, roughly: a same-colour group of two
// or more is one more ball, a lone bubble two. The boss's cage is never
// wanted: it does not go.
static int shots_left(const pb_grid_t *g, int fight)
{
	static uint8_t done[PB_ROWS][PB_COLS];
	static pb_pos_t stack[PB_AUTO_CELLS];
	int r, c, n = 0;

	memset(done, 0, sizeof done);
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_COLS; ++c) {
			uint8_t colour = g->cell[r][c];
			int sp = 0, k = 0;

			if (colour == PB_EMPTY || done[r][c]
			    || (fight && colour == PB_BOSS_CAGE))
				continue;
			done[r][c] = 1;
			stack[sp].r = (uint8_t) r;
			stack[sp].c = (uint8_t) c;
			++sp;
			while (sp > 0) {
				pb_pos_t p = stack[--sp], nb[6];
				int m, i;

				++k;
				m = pb_grid_neighbours(g, p.r, p.c, nb);
				for (i = 0; i < m; ++i)
					if (!done[nb[i].r][nb[i].c]
					    && g->cell[nb[i].r][nb[i].c] == colour) {
						done[nb[i].r][nb[i].c] = 1;
						stack[sp++] = nb[i];
					}
			}
			n += k >= 2 ? 1 : 2;
		}
	return n;
}

// How a field stands: lower is better. `drop` is whether the ceiling
// comes down with the next shot.
static int32_t judge_grid(const pb_grid_t *g, int drop, int fight)
{
	int r, c, low = -1, n = 0, margin;
	int32_t v;

	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_COLS; ++c)
			if (g->cell[r][c] != PB_EMPTY) {
				if (!fight || g->cell[r][c] != PB_BOSS_CAGE)
					++n;
				low = r;
			}
	// Empty rows left above the deadline, less the ceiling drop the
	// next shot brings.
	margin = PB_DEADLINE_ROW - 1 - low;
	if (drop)
		--margin;
	v = (int32_t) shots_left(g, fight) * W_COMP + (int32_t) n * W_BALL
	    + (int32_t) low * 8;
	if (margin <= 0)
		v += 20000;
	else if (margin == 1)
		v += 6000;
	else if (margin == 2)
		v += 1500;
	return v;
}

// What a ball of `col` landing at (r, c) would do: a pop's worth by what
// it takes away, drops included, or the group it would join.
static int32_t landing_gain(pb_grid_t *t, int r, int c, uint8_t col)
{
	static pb_pos_t out[PB_AUTO_CELLS];
	int32_t v;
	int n;

	t->cell[r][c] = col;
	n = pb_grid_group(t, r, c, out, PB_AUTO_CELLS);
	if (n >= 3) {
		pb_grid_t u = *t;
		int dropped;

		pb_grid_resolve(&u, r, c, &dropped);
		v = W_POP + (int32_t) (n - 1 + dropped) * W_RM;
	} else {
		v = (int32_t) n * 30;
	}
	t->cell[r][c] = PB_EMPTY;
	return v;
}

// Whether anything sits on the deadline row or below (the round is lost).
static int past_deadline(const pb_grid_t *g)
{
	int r, c;

	for (r = PB_DEADLINE_ROW; r < PB_ROWS; ++r)
		for (c = 0; c < PB_COLS; ++c)
			if (g->cell[r][c] != PB_EMPTY)
				return 1;
	return 0;
}

// --- Rounds 1-99 ----------------------------------------------------------

// The second ball, cheaply (PB_AUTO_GRID2): placed at its landing in `t`
// (the first shot's field), its group popped and what it strands dropped
// (pb_grid_resolve), and the ceiling brought down if that shot is the one
// the countdown ends on. No specials, no time: the first shot, which is
// played out in full, is where those decide.
static int32_t game_judge2(const pb_game_t *s1, pb_grid_t *t, int r, int c)
{
	int dropped, drop_next;

	t->cell[r][c] = s1->loaded;
	pb_grid_resolve(t, r, c, &dropped);
	if (!s1->no_compress && s1->compress_in <= 1
	    && pb_grid_compress(t) < 0)
		return V_LOSE;
	if (past_deadline(t))
		return V_LOSE;
	if (pb_grid_count(t) == 0)
		return V_WIN;
	drop_next = !s1->no_compress && s1->compress_in == 2;
	return judge_grid(t, drop_next, 0);
}

static int game_busy(const pb_game_t *g)
{
	return g->shot.active || g->sweep.state || g->post || g->rain.n
	       || g->rain.busy;
}

static int32_t game_judge(const pb_game_t *s)
{
	if (s->won)
		return V_WIN;
	if (s->over)
		return V_LOSE;
	return judge_grid(&s->grid, !s->no_compress && s->compress_in <= 1, 0);
}

#define AP_T pb_auto_t
#define AP_G pb_game_t
#define AP(x) pb_auto_##x
#define AP_FRAME pb_game_frame
#define AP_BUSY(s) game_busy(s)
#define AP_DONE(s) ((s)->won || (s)->over)
#define AP_JUDGE(s) game_judge(s)
#define AP_JUDGE2(s1, t, r, c) game_judge2(s1, t, r, c)
#define AP_WARN(s) ((s)->hurry_warn)
#define AP_FIGHT 0
#include "autoplay_impl.h"
#undef AP_T
#undef AP_G
#undef AP
#undef AP_FRAME
#undef AP_BUSY
#undef AP_DONE
#undef AP_JUDGE
#undef AP_JUDGE2
#undef AP_WARN
#undef AP_FIGHT

// --- Round 100 ------------------------------------------------------------

static int boss_busy(const pb_boss_t *b)
{
	return b->shot.active || b->sweep.state || b->post || b->rain.n
	       || b->rain.busy || b->dying;
}

static int32_t boss_judge(const pb_boss_t *b)
{
	if (b->won || b->hp == 0)
		return V_WIN;
	if (b->over)
		return V_LOSE;
	return (int32_t) b->hp * W_HP + judge_grid(&b->grid, 0, 1);
}

// The second ball, cheaply (as game_judge2): a landing beside the cage is
// a hit, and the fight's volleys are left out.
static int32_t boss_judge2(const pb_boss_t *s1, pb_grid_t *t, int r, int c)
{
	int dropped, hp = (int) s1->hp;

	if (touches_cage(t, r, c))
		--hp;
	if (hp <= 0)
		return V_WIN;
	t->cell[r][c] = s1->loaded;
	pb_grid_resolve(t, r, c, &dropped);
	if (past_deadline(t))
		return V_LOSE;
	return (int32_t) hp * W_HP + judge_grid(t, 0, 1);
}

#define AP_T pb_autoboss_t
#define AP_G pb_boss_t
#define AP(x) pb_autoboss_##x
#define AP_FRAME pb_boss_frame
#define AP_BUSY(s) boss_busy(s)
#define AP_DONE(s) ((s)->won || (s)->over || (s)->hp == 0)
#define AP_JUDGE(s) boss_judge(s)
#define AP_JUDGE2(s1, t, r, c) boss_judge2(s1, t, r, c)
#define AP_WARN(s) ((void) (s), PB_HURRY_WARN)
#define AP_FIGHT 1
#include "autoplay_impl.h"
