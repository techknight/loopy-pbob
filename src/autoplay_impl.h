//
// Puzzle Bobble for the Casio Loopy
//
// The autoplay's search (autoplay.h), written once for both rounds and
// included by autoplay.c with these defined:
//   AP_T          the planner's type (PB_AUTO_STRUCT)
//   AP_G          the round's type
//   AP(x)         a name for this instance's x
//   AP_FRAME      the round's frame: void (AP_G *, unsigned in, pb_rng_t *)
//   AP_BUSY(s)    whether a shot is still playing out
//   AP_DONE(s)    whether the round is decided (a copy stops there)
//   AP_JUDGE(s)   the value of how the round stands, lower better
//   AP_FIGHT      1 in the boss round
//

// The driver: steer to the target and, once there and able to fire, wait
// `need` frames and fire. The real round and the exact copies both run
// it, so they fire on the same frame.
static unsigned AP(steer)(const AP_G *g, int target, uint8_t *waited,
                          unsigned need)
{
	if (g->aim < target)
		return PB_IN_RIGHT;
	if (g->aim > target)
		return PB_IN_LEFT;
	if (g->intro == 0 && g->fire_hold == 0 && ++*waited >= need)
		return PB_IN_FIRE;
	return 0;
}

// --- The copies, a frame a step ----------------------------------------
//
// The quick copy fires `aim` at once, the flight cut to a frame (it is
// timed from the table, pb_shot_step, and lands where the table says);
// the landing and all that follows are the round's own, so the field
// comes out as the real shot leaves it -- but not the word, nor so the
// deal (or a volley's columns). The exact copy is the base round driven
// as the driver will drive it, word and all.

static void AP(job_quick)(AP_T *a, AP_G *s, const AP_G *from, int aim)
{
	*s = *from;
	a->job_s = s;
	a->job_exact = 0;
	a->job_r = 1;
	s->aim = aim;
	s->fire_hold = 0;
	s->intro = 0;
	AP_FRAME(s, PB_IN_FIRE, &a->job_r);
	if (s->shot.active)
		s->shot.frames = 0;
	a->job_fired = 1;
	a->job_n = 1;
}

static void AP(job_exact)(AP_T *a, AP_G *s, int aim, unsigned need)
{
	*s = a->base;
	a->job_s = s;
	a->job_exact = 1;
	a->job_r = a->rbase;
	a->job_aim = (int8_t) aim;
	a->job_need = (uint8_t) need;
	a->job_waited = 0;
	a->job_fired = 0;
	a->job_n = 0;
}

// One frame of the copy; 1 once it has settled.
static int AP(job_step)(AP_T *a)
{
	AP_G *s = a->job_s;
	unsigned in = 0;

	if (AP_DONE(s) || a->job_n >= SIM_CAP
	    || (a->job_fired && !AP_BUSY(s)))
		return 1;
	pb_rng_step(&a->job_r);
	if (!a->job_fired) {
		in = AP(steer)(s, a->job_aim, &a->job_waited, a->job_need);
		if (in & PB_IN_FIRE)
			a->job_fired = 1;
	}
	AP_FRAME(s, in, &a->job_r);
	++a->job_n;
	return 0;
}

// --- The third ball ------------------------------------------------------
//
// What it could do, colour by colour, from any landing in the field: the
// most a pop of it would take away (the drops included), or failing a
// pop the biggest group it would join -- and in the boss round, a hit.
// An aim a step.

static void AP(fu_start)(AP_T *a, const AP_G *s)
{
	int r, c;

	a->fu_t = s->grid;
	a->fu_present = 0;
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_COLS; ++c)
			if (a->fu_t.cell[r][c] > 0 && a->fu_t.cell[r][c] <= 8)
				a->fu_present |= (uint16_t) (1u << a->fu_t.cell[r][c]);
	memset(a->fu_gain, 0, sizeof a->fu_gain);
	memset(a->fu_seen, 0, sizeof a->fu_seen);
	a->fu_aim = (int8_t) -PB_AIM_MAX;
}

static int AP(fu_step)(AP_T *a)
{
	pb_grid_t *t = &a->fu_t;
	pb_pos_t land;
	unsigned k, col;
	int32_t extra = 0;

	if (a->fu_aim > PB_AIM_MAX)
		return 1;
	pb_shot_predict(t, a->fu_aim, &land);
	a->fu_aim = (int8_t) (a->fu_aim + FU_STEP);
	k = (unsigned) land.r * PB_COLS + land.c;
	if (k >= PB_AUTO_CELLS || a->fu_seen[k])
		return 0;
	a->fu_seen[k] = 1;
	if (AP_FIGHT && touches_cage(t, land.r, land.c))
		extra = W_HP;
	for (col = 1; col <= 8; ++col) {
		int32_t v;

		if (!(a->fu_present & (1u << col)))
			continue;
		v = landing_gain(t, land.r, land.c, (uint8_t) col) + extra;
		if (v > a->fu_gain[col])
			a->fu_gain[col] = v;
	}
	return 0;
}

// --- The search ----------------------------------------------------------

// list2 place `j`'s best value with any third ball.
static int32_t AP(optimistic)(const AP_T *a, unsigned j)
{
	int32_t v = V_LOSE;
	unsigned c;

	for (c = 1; c <= 8; ++c)
		if (a->v1[j][c] < v)
			v = a->v1[j][c];
	return v;
}

static void AP(drive)(AP_T *a)
{
#ifdef PB_AUTO_STATS
	++pb_auto_stats.decisions;
	if (a->spent > pb_auto_stats.worst)
		pb_auto_stats.worst = a->spent;
#endif
	a->phase = PB_AUTO_DRIVE;
	a->waited = 0;
	// How long the search ran past the shot's settling, which is what
	// `think` learns from (a search begun during the shot may be done
	// before then).
	a->done_at = (uint16_t) (a->clock > a->settle_at
	                         ? a->clock - a->settle_at : 1);
}

// The base copy has played the last shot out (or there was none): from
// here the hurry-up's clock runs, so the deadline is set. The shot goes
// before the warning, the steer across the widest arc it could want and
// the longest wait counted in (the steer moves an aim step on three
// frames in four, PB_AIM_REPEAT); a round's intro is extra time, the
// clock standing still under it.
static void AP(settle)(AP_T *a, const AP_G *s, unsigned at)
{
	int far = s->aim < 0 ? PB_AIM_MAX - s->aim : PB_AIM_MAX + s->aim;
	int room = (int) AP_WARN(s) - (int) s->idle + (int) s->intro - 4
	           - (far * 4 + 2) / 3 - (FIRE_WAIT + PB_AUTO_WAITS - 1) - 2;

	a->think_now = a->think;
	if (room < (int) a->think_now)
		a->think_now = (uint16_t) (room < THINK_MIN ? THINK_MIN : room);
	a->settle_at = (uint16_t) at;
	a->go_at = (uint16_t) (at + a->think_now);
	a->settled = 1;
}

// A search that ran past `think` sent its shot late, the third ball left
// to chance: the next ones get longer. One well inside it lets the next
// ones go sooner.
static void AP(adapt)(AP_T *a)
{
	if (!a->done_at)
		return;
	if (a->done_at > a->think)
		a->think = (uint16_t) (a->done_at + 16 > THINK_MAX ? THINK_MAX
		                       : a->done_at + 16);
	else if (a->done_at + 32 < a->think && a->think > THINK_MIN)
		a->think -= 2;
	a->done_at = 0;
}

// Every first shot: one aim for each landing and side, the nearest to
// where the aim already is. An aim a step.
static void AP(list_step)(AP_T *a)
{
	pb_pos_t land;
	unsigned k, s;
	int aim = a->probe;
	uint8_t *at;

	if (aim > PB_AIM_MAX) {
		a->i1 = 0;
		a->sub = 0;
		a->target = (int8_t) a->base.aim;
		a->fire_wait = FIRE_WAIT;
		a->expect = 0;
		a->phase = PB_AUTO_PLY1;
		return;
	}
	++a->probe;
	pb_shot_predict(&a->base.grid, aim, &land);
	k = (unsigned) land.r * PB_COLS + land.c;
	if (k >= PB_AUTO_CELLS)
		return;
	s = aim < 0 ? 0u : aim > 0 ? 1u : 2u;
	at = &a->slot[k][s];
	if (*at == 0xFF) {
		if (a->n1 >= PB_AUTO_FIRST)
			return;
		*at = a->n1++;
		a->aim1[*at] = (int8_t) aim;
	} else if (nearer(aim, a->aim1[*at], a->base.aim)) {
		a->aim1[*at] = (int8_t) aim;
	}
}

static void AP(ply1_step)(AP_T *a)
{
	unsigned i, c;

	switch (a->sub) {
	case 0:
		if (a->i1 < a->n1) {
			AP(job_quick)(a, &a->s1, &a->base, a->aim1[a->i1]);
			a->sub = 1;
			return;
		}
		// All in: a decisive shot now is taken at once; otherwise
		// the best few are looked at further.
		memset(a->list2, 0xFF, sizeof a->list2);
		for (i = 0; i < PB_AUTO_SECOND; ++i)
			for (c = 0; c < PB_AUTO_CODES; ++c)
				a->v1[i][c] = V_LOSE;
		for (i = 0; i < a->n1; ++i) {
			if (a->score1[i] == V_WIN) {
				a->target = a->aim1[i];
				AP(drive)(a);
				return;
			}
			if (a->score1[i] < V_LOSE)
				rank(a->list2, PB_AUTO_SECOND, i, a->score1[i],
				     a->score1);
		}
		a->i2 = 0;
		a->sub = 0;
		a->phase = PB_AUTO_PLY2;
		return;
	case 1:
		if (AP(job_step)(a))
			a->sub = 2;
		return;
	default:
		a->score1[a->i1] = AP_JUDGE(&a->s1);
		++a->i1;
		a->sub = 0;
		return;
	}
}

static void AP(ply2_step)(AP_T *a)
{
	unsigned i = a->i2 < PB_AUTO_SECOND ? a->list2[a->i2] : 0xFFu, c, k;
	int32_t *row = a->v1[a->i2 < PB_AUTO_SECOND ? a->i2 : 0];

	switch (a->sub) {
	case 0:
		// The next first shot to look further at, or done.
		if (i == 0xFF) {
			memset(a->pick, 0xFF, sizeof a->pick);
			for (k = 0; k < PB_AUTO_SECOND && a->list2[k] != 0xFF; ++k)
				a->best1[k] = AP(optimistic)(a, k);
			for (k = 0; k < PB_AUTO_SECOND && a->list2[k] != 0xFF; ++k)
				rank(a->pick, PB_AUTO_TOP, k, a->best1[k],
				     a->best1);
			a->top = 0;
			a->w = 0;
			a->best = V_LOSE + 1;
			a->sub = 0;
			a->phase = PB_AUTO_EXACT;
			return;
		}
		AP(job_quick)(a, &a->s1, &a->base, a->aim1[i]);
		a->sub = 1;
		return;
	case 1:
		if (AP(job_step)(a)) {
			memset(a->tried, 0, sizeof a->tried);
			a->probe = (int8_t) -PB_AIM_MAX;
			a->sub = 2;
		}
		return;
	case 2: {
		// The ball on deck: the next landing and side not yet tried.
		pb_pos_t land;
		unsigned bit;
		int aim;

		if (a->probe > PB_AIM_MAX) {
			++a->i2;
			a->sub = 0;
			return;
		}
		aim = a->probe++;
		pb_shot_predict(&a->s1.grid, aim, &land);
		k = (unsigned) land.r * PB_COLS + land.c;
		bit = side_bit(aim);
		if (k < PB_AUTO_CELLS) {
			if (a->tried[k] & bit)
				return;
			a->tried[k] |= (uint8_t) bit;
		}
#if PB_AUTO_GRID2
		// The cheap second ball: placed and resolved on the grid in
		// this one step, no copy of the round played out.
		if (land.r >= PB_ROWS || land.c >= PB_COLS)
			return;
		a->s2.grid = a->s1.grid;
		a->v2 = AP_JUDGE2(&a->s1, &a->s2.grid, land.r, land.c);
		a->sub = 4;
#else
		AP(job_quick)(a, &a->s2, &a->s1, aim);
		a->sub = 3;
#endif
		return;
	}
	case 3:
		if (AP(job_step)(a)) {
			a->v2 = AP_JUDGE(&a->s2);
			a->sub = 4;
		}
		return;
	case 4:
		if (a->v2 == V_WIN || a->v2 == V_LOSE) {
			int32_t v = a->v2 == V_WIN ? V_WIN / 2 : a->v2;

			for (c = 0; c < PB_AUTO_CODES; ++c)
				if (v < row[c])
					row[c] = v;
			a->sub = 2;
			return;
		}
		AP(fu_start)(a, &a->s2);
		a->sub = 5;
		return;
	default:
		if (!AP(fu_step)(a))
			return;
		for (c = 0; c < PB_AUTO_CODES; ++c)
			if (a->v2 - a->fu_gain[c] < row[c])
				row[c] = a->v2 - a->fu_gain[c];
		a->sub = 2;
		return;
	}
}

static void AP(exact_step)(AP_T *a)
{
	// pick holds list2 places.
	unsigned j = a->top < PB_AUTO_TOP ? a->pick[a->top] : 0xFFu;
	int aim = j != 0xFF ? a->aim1[a->list2[j]] : 0;
	int32_t v;

	switch (a->sub) {
	case 0:
		if (j == 0xFF) {
			AP(drive)(a);
			return;
		}
		AP(job_exact)(a, &a->s2, aim, FIRE_WAIT + a->w);
		a->sub = 1;
		return;
	case 1:
		if (AP(job_step)(a))
			a->sub = 2;
		return;
	default:
		v = AP_JUDGE(&a->s2);
		if (v != V_WIN && v != V_LOSE)
			v = a->v1[j][a->s2.next < PB_AUTO_CODES ? a->s2.next : 0];
		if (v < a->best
		    || (v == a->best && nearer(aim, a->target, a->base.aim))) {
			a->best = v;
			a->target = (int8_t) aim;
			a->fire_wait = (uint8_t) (FIRE_WAIT + a->w);
			a->expect = a->s2.next;
		}
		// A decided first shot ends the same whatever the wait.
		if (++a->w >= PB_AUTO_WAITS || AP_DONE(&a->s2)) {
			a->w = 0;
			++a->top;
		}
		a->sub = 0;
		return;
	}
}

void AP(reset)(AP_T *a, unsigned think)
{
	a->phase = PB_AUTO_OFF;
	a->done_at = 0;
	a->think = (uint16_t) (think > THINK_MAX ? THINK_MAX
	                       : think < THINK_MIN ? THINK_MIN : think);
}

int AP(step)(AP_T *a)
{
	switch (a->phase) {
	case PB_AUTO_BASE:
		// The round as it will stand when the driver starts: the
		// last shot played out, if one was under way, and then
		// `think_now` frames of nobody pressing anything.
		if (!a->settled) {
			if (!AP_BUSY(&a->base) || AP_DONE(&a->base)) {
				AP(settle)(a, &a->base, a->based);
			} else {
				pb_rng_step(&a->rbase);
				AP_FRAME(&a->base, 0, &a->rbase);
				++a->based;
			}
			break;
		}
		if (a->based < a->go_at) {
			pb_rng_step(&a->rbase);
			AP_FRAME(&a->base, 0, &a->rbase);
			++a->based;
		} else {
			memset(a->slot, 0xFF, sizeof a->slot);
			a->n1 = 0;
			a->probe = (int8_t) -PB_AIM_MAX;
			a->phase = PB_AUTO_LIST;
		}
		break;
	case PB_AUTO_LIST:
		AP(list_step)(a);
		break;
	case PB_AUTO_PLY1:
		AP(ply1_step)(a);
		break;
	case PB_AUTO_PLY2:
		AP(ply2_step)(a);
		break;
	case PB_AUTO_EXACT:
		AP(exact_step)(a);
		break;
	default:
		return 0;
	}
	++a->spent;
	return 1;
}

// The deadline came with the search unfinished: the best shot it has so
// far. An exact try is exact still (the copies started on this frame);
// a second-ball look or a first-shot score leaves the third ball to
// chance; with nothing looked at, the aim as it stands.
static void AP(cut)(AP_T *a)
{
	unsigned i, j;
	int32_t v = V_LOSE + 1;

#ifdef PB_AUTO_STATS
	++pb_auto_stats.cuts[a->phase <= PB_AUTO_DRIVE ? a->phase : 0];
#endif
	if (a->phase == PB_AUTO_EXACT && a->best <= V_LOSE) {
		AP(drive)(a);
		a->done_at = (uint16_t) (a->think + 1);
		return;
	}
	a->target = (int8_t) a->base.aim;
	a->fire_wait = FIRE_WAIT;
	a->expect = 0;
	if (a->phase == PB_AUTO_PLY2 || a->phase == PB_AUTO_EXACT) {
		for (j = 0; j < PB_AUTO_SECOND && a->list2[j] != 0xFF; ++j)
			if (AP(optimistic)(a, j) < v) {
				v = AP(optimistic)(a, j);
				a->target = a->aim1[a->list2[j]];
			}
	}
	if (v > V_LOSE && a->phase >= PB_AUTO_PLY1)
		for (i = 0; i < a->n1 && (a->phase != PB_AUTO_PLY1 || i < a->i1);
		     ++i)
			if (a->score1[i] < v) {
				v = a->score1[i];
				a->target = a->aim1[i];
			}
	AP(drive)(a);
	// Counted as an overrun, so the decisions after this one think
	// longer, as far as their own deadlines let them.
	a->done_at = (uint16_t) (a->think + 1);
}

// A decision begins on this call's frame: the base copy runs it, idle,
// as the round is about to. Begun while a shot is still playing out
// (`pre`), the copy plays that out first -- nothing is pressed until it
// has, here or in the round -- so the search has the shot's flight, its
// pops and its drops to run in as well as the idle frames after.
static void AP(begin)(AP_T *a, const AP_G *g, pb_rng_t rng, int pre)
{
	AP(adapt)(a);
	a->pre = (uint8_t) pre;
	a->settled = 0;
	a->base = *g;
	a->rbase = rng;
	if (!pre)
		AP(settle)(a, g, 0);
	AP_FRAME(&a->base, 0, &a->rbase);
	a->based = 1;
	a->clock = 0;
	a->spent = 0;
	a->phase = PB_AUTO_BASE;
}

unsigned AP(frame)(AP_T *a, const AP_G *g, pb_rng_t rng)
{
	if (g->over || g->won) {
		a->phase = PB_AUTO_OFF;
		return 0;
	}
	if (AP_BUSY(g)) {
		// A shot under way (the one just fired, or the hurry-up's):
		// the next decision starts at once, unless it already has.
		if (a->phase == PB_AUTO_OFF || a->phase == PB_AUTO_DRIVE
		    || !a->pre)
			AP(begin)(a, g, rng, 1);
		++a->clock;
		return 0;
	}
	if (a->phase == PB_AUTO_OFF)
		AP(begin)(a, g, rng, 0);
	// The deadline (AP(settle)): a search not done by then fires the
	// best it has.
	if (a->phase != PB_AUTO_DRIVE && a->settled && a->clock >= a->go_at)
		AP(cut)(a);
	if (a->phase != PB_AUTO_DRIVE || a->clock < a->go_at) {
		++a->clock;
		return 0;
	}
	return AP(steer)(g, a->target, &a->waited, a->fire_wait);
}
