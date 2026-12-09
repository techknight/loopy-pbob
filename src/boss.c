//
// Puzzle Bobble for the Casio Loopy
//
// Round 100, the boss battle (docs/boss.md). The same grid engine that
// runs the rest of the game runs this: the cage is sixteen ordinary
// cells of colour code 12 that never move and never come away while
// the boss lives (sub_0C8908 pops them once it is dead), the
// player's shots fly and settle exactly as they do in a normal round,
// and a shot that settles against the cage fires it -- 100,000 points
// and a point of HP, the way an orb fires. Twelve of those win. There is
// no fight timer and no bonus formula of its own: round 100 is an
// ordinary round with sub_05EF79 bolted on, so the clock, the deadline
// and the clear bonus are the round's (docs/boss.md).
//

#include <string.h>

#include "pb.h"
#include "level.h"
#include "boss.h"
#include "pb_boss.h"

// The animation script (sub_05F003). A positive word is {frame + 1,
// duration} and costs two words; $FFFF jumps to the loop target and
// clears it; the other negatives are one-word flags -- $FFFE says the
// flap is over, $FFFD is the death hop, and $FFFC swaps the body to its
// defeated palette. A zero duration stops the script where it stands,
// which is how the death sequence ends: on the last pose, falling.
//
// The original re-reads at the jump target without writing the pc back,
// so a control word straight after a jump would advance the OLD pc by
// two; every jump in this script lands on a pose, so the two agree.
static void anim_step(pb_boss_t *b)
{
	int guard;

	if (b->anim_timer == 0 || --b->anim_timer != 0)
		return;
	for (guard = 0; guard < PB_BOSS_SCRIPT; ++guard) {
		uint16_t v;

		if (b->anim_pc >= PB_BOSS_SCRIPT)
			return;
		v = pb_boss_script[b->anim_pc];
		if (v == 0xFFFF) {
			b->anim_pc = b->anim_loop;
			b->anim_loop = PB_BOSS_SCR_IDLE;
			continue;
		}
		if (v & 0x8000) {
			if (v == 0xFFFE)
				b->flap = 2;   // 85:F025: $0AB2 negative
			else if (v == 0xFFFD) {
				// 85:F036: sound 0x1A goes into the ring
				// here, before the fall is set going.
				b->bvy = 0xFDFF;   // the hop, 8.8 upward
				b->events |= PB_EV_HOP;
			}
			else
				b->dying = 2;      // the defeated palette
			++b->anim_pc;
			continue;
		}
		b->anim_frame = (uint8_t) (v - 1);
		b->anim_timer = pb_boss_script[b->anim_pc + 1];
		b->anim_pc = (uint16_t) (b->anim_pc + 2);
		return;
	}
}

// sub_05EFDE: once the death hop is running, gravity carries the boss
// down until it drops off the bottom.
static int fall_step(pb_boss_t *b)
{
	uint16_t sum;

	if (b->bvy == 0)
		return 0;
	b->bvy = (uint16_t) (b->bvy + PB_BOSS_GRAVITY);
	sum = (uint16_t) (b->bvy + b->by);
	if (sum >= PB_BOSS_FLOOR) {
		b->by = PB_BOSS_FLOOR;
		b->bvy = 0;
		return 1;              // landed: the field clears
	}
	b->by = sum;
	return 0;
}

unsigned pb_boss_ring_row(const pb_boss_t *b)
{
	if (b->hit)
		return 0;
	if (b->hp >= 9)
		return 1;
	if (b->hp >= 5)
		return 2;
	if (b->hp >= 1)
		return 3;
	return 4;
}

static void anim_start(pb_boss_t *b, unsigned pc)
{
	b->anim_pc = (uint16_t) pc;
	b->anim_loop = PB_BOSS_SCR_IDLE;
	b->anim_timer = 1;
	// The shake (sub_05EFC3, 85:EFD2) and the death (sub_05EFA8,
	// 85:EFB7) both STZ $0AB2. No shot can land during a flap, since state
	// 16 holds through it. The flap start (sub_05EF93) sets it to 1 after
	// this returns.
	b->flap = 0;
}

// sub_00C0EA's row, which the boss round runs like any other: the
// routine carries no $0AAA gate, and with the ceiling never coming down
// (loc_00A43B) this is the only way the fight is lost.
static void boss_deadline(pb_boss_t *b)
{
	int c;

	if (b->over || b->won)
		return;
	for (c = 0; c < PB_COLS; ++c)
		if (b->grid.cell[PB_DEADLINE_ROW][c])
			b->over = 1;
	if (b->over) {
		b->events |= PB_EV_LOSE;
		b->over_scan = PB_ROWS * PB_COLS;
	}
}

// The deal. sub_00DC65 opens with `LDA $0AAA : BEQ`, and in a boss
// round it does NOT read the reachable mask: it FORCES $08AE to $7F and
// deals from that. Bit (8 - code), so $7F is bits 0-6 = colours 8 down
// to 2 -- seven of them, and colour 1 never. (Which the fight needs: the
// field starts as cage alone, so the real mask would be empty.)
#define PB_BOSS_DEAL_MASK 0x7Fu

static uint8_t pick(uint16_t mix)
{
	return pb_deal_from_mask(PB_BOSS_DEAL_MASK, mix);
}

static void reset_fight(pb_boss_t *b)
{
	pb_level_load_boss(&b->grid);
	b->hp = PB_BOSS_HP;
	b->shot.active = 0;
	b->seconds = 0;
	b->sec_frames = 0;
	b->over = 0;
	b->over_scan = 0;
	b->idle = 0;
	b->hit = 0;
	b->dying = 0;
	b->hits = 0;
	b->fired = 0;
	b->intro = PB_ROUND_INTRO;
	b->flap = 0;
	memset(&b->rain, 0, sizeof b->rain);
	memset(&b->sweep, 0, sizeof b->sweep);
	b->by = PB_BOSS_Y0;
	b->bvy = 0;
	anim_start(b, PB_BOSS_SCR_IDLE);
}

void pb_boss_init(pb_boss_t *b, uint32_t carry_score, pb_rng_t *rng)
{
	memset(b, 0, sizeof *b);
	b->score = carry_score;
	// 80:9E5B..9E76, a step and a deal each, from the forced mask.
	b->loaded = pick(pb_rng_mix(pb_rng_step(rng)));
	b->next = pick(pb_rng_mix(pb_rng_step(rng)));
	reset_fight(b);
}

// Is (r, c) touching the cage? That is what fires it: 80:A16C hands the
// settled cell to the same resolve the main game uses, and a neighbour
// of code 12 comes back where an orb's 9..11 would (80:A179).
static int touches_cage(const pb_grid_t *g, int r, int c)
{
	pb_pos_t nb[6];
	int n = pb_grid_neighbours(g, r, c, nb), i;

	for (i = 0; i < n; ++i)
		if (g->cell[nb[i].r][nb[i].c] == PB_BOSS_CAGE)
			return 1;
	return 0;
}

// sub_00A5E3 in the fight: the slot takes the on-deck colour, the next
// is dealt from the forced mask with no step (80:A61A), the slot ball
// comes back.
static void boss_reload(pb_boss_t *b, pb_rng_t *rng)
{
	b->loaded = b->next;
	b->next = pick(pb_rng_mix(*rng));
	b->slot_parked = 0;
	b->events |= PB_EV_RELOAD;
}

// State 11 (sub_00A5B5) for the flap's volley: a bubble a frame while
// there are any, then the carriers already in the air (80:A5BE,
// 80:A5C1). Once it is down, loc_00A5CF finds $0AAA positive -- the
// flap's volley set it to 4 (80:A587..A58A) -- marks it $FFFF and goes
// straight back to state 16 WITHOUT the reload (80:A5D6..A5E2): the
// flap comes while the launcher is loaded, so the hopper and on-deck
// colours stay as they were (the user, on the SNES, 2026-11-08; the port
// had reloaded and changed them).
static void boss_volley(pb_boss_t *b, pb_rng_t *rng)
{
	if (b->rain.n && !b->over && !b->won) {
		uint8_t rr, rc;

		--b->rain.n;
		if (pb_rain_one(&b->grid, &b->rain, rng, 1, &rr, &rc))
			boss_deadline(b);
	}
	pb_rain_fly(&b->rain);
	if (!b->rain.n && !b->rain.busy)
		b->post = PB_POST_EXIT;
}

// One frame of the states past a landing (game.h PB_POST_*), as the
// fight runs them: no compress (loc_00A43B), and state 16 is where
// the flap pays.
// sub_0C8908 (8C:8908..89D0), which state 16 runs every frame once
// $0AAC (HP) is zero (80:A6F1..A6FA) and then re-arms itself (80:A70F),
// so the shot machine never gets back to state 0. Phase 0
// (sub_0C8923): one cell of the $8C:8969 list a frame -- cleared,
// given a burst of colour 1 (8C:8952..8957, sub_00E13E with $B4 = 1)
// and repainted; at the list's end $0AA0 steps, $0A9A = $DE and
// sub_00D5D0 marks what no longer hangs from the ceiling, nothing
// falling on that frame. Phase 1 (sub_0C898B): from cell $DE downward
// -- bottom row first, right to left -- the first marked cell is
// cleared and dropped as a faller (sub_00DDC1), one a frame, unmarked
// cells skipped within the frame; at cell 0 the phase steps to 2 and
// nothing more happens. No sound and no score in either phase.
static void cage_step(pb_boss_t *b)
{
	b->cage_kind = 0;
	switch (b->cage_phase) {
	case 0:
		if (b->cage_i < PB_BOSS_CAGE_POP) {
			unsigned r = pb_boss_cage_pop[b->cage_i][0];
			unsigned c = pb_boss_cage_pop[b->cage_i][1];

			++b->cage_i;
			b->grid.cell[r][c] = PB_EMPTY;
			b->sweep.r = (uint8_t) r;
			b->sweep.c = (uint8_t) c;
			b->sweep.code = 1;
			b->events |= PB_EV_CAGE;
		} else {
			b->cage_phase = 1;
			b->sweep.n = (uint8_t) pb_grid_mark_floaters(
			    &b->grid, b->sweep.cell,
			    (int) (sizeof b->sweep.cell / sizeof b->sweep.cell[0]));
			b->sweep.i = 0;
		}
		break;
	case 1:
		if (b->sweep.i < b->sweep.n) {
			pb_pos_t p = b->sweep.cell[b->sweep.i++];

			b->sweep.r = p.r;
			b->sweep.c = p.c;
			b->sweep.code = b->grid.cell[p.r][p.c];
			b->grid.cell[p.r][p.c] = PB_EMPTY;
			b->cage_kind = 1;
			b->events |= PB_EV_CAGE;
		} else {
			b->cage_phase = 2;
		}
		break;
	default:
		break;
	}
}

static void boss_post_step(pb_boss_t *b, pb_rng_t *rng)
{
	switch (b->post) {
	case PB_POST_GROUP: {
		// State 3 (sub_00A3DB): the group under the shot is counted
		// and paid for, and only three or more start a sweep --
		// under that it is loc_00A41F, state 7, no floater search.
		int popped = pb_grid_mark_group(
		    &b->grid, b->stuck_r, b->stuck_c, b->sweep.cell,
		    (int) (sizeof b->sweep.cell / sizeof b->sweep.cell[0]));

		b->sweep.i = 0;
		b->sweep.pop = 0;
		b->sweep.drop = 0;
		if (popped >= 3) {
			b->score = pb_score_add(b->score,
			                        pb_score_pop(popped));
			b->sweep.state = PB_SWEEP_POP;
			b->sweep.n = (uint8_t) popped;
			b->post = PB_POST_NONE;
		} else {
			b->sweep.state = PB_SWEEP_NONE;
			b->post = PB_POST_TAIL;
		}
		break;
	}

	case PB_POST_TAIL:
		// sub_00A426 with $0AAA set: straight past the countdown to
		// state 9. The deadline is what the fight is lost on.
		boss_deadline(b);
		b->post = PB_POST_REACH;
		b->post_n = 0;
		break;

	case PB_POST_REACH: {
		// sub_00A4F3: the fill runs over the cage too, a frame per
		// PB_REACH_BUDGET probes; sub_00DC65 then ignores its mask
		// for the forced $7F, but the frames are spent all the same.
		if (b->post_n == 0) {
			unsigned probes = 0;

			pb_reach_fill(&b->grid, &probes);
			b->post_n = (uint8_t) ((probes + PB_REACH_BUDGET - 1u)
			                       / PB_REACH_BUDGET);
			if (b->post_n == 0)
				b->post_n = 1;
		}
		if (--b->post_n == 0)
			b->post = PB_POST_BANK;
		break;
	}

	case PB_POST_BANK:
		// sub_00A53B has nothing to bank in 1P and falls into the
		// reload.
		boss_reload(b, rng);
		b->post = PB_POST_EXIT;
		break;

	case PB_POST_VOLLEY:
		boss_volley(b, rng);
		break;

	case PB_POST_EXIT:
	default:
		// 80:A6F1..A6FA: with HP at zero, state 16 is the cage
		// sequence, every frame, and stays state 16.
		if (b->hp == 0) {
			cage_step(b);
			break;
		}
		// State 0x10 (sub_00A6DC), which every reload leads to
		// (80:A625). With eight shots on the counter the flap
		// starts, and once the script has read its $FFFE the flap
		// pays: loc_00A716 -> loc_00A581 arms four garbage bubbles
		// into the player's own field and falls into state 11 in
		// the same frame, landing the first. $0AAE is cleared THERE,
		// not when the flap starts, so the counter keeps the trigger
		// armed across the whole flap.
		if (b->flap == 2) {
			b->flap = 0;
			b->fired = 0;
			b->rain.n = PB_BOSS_FLAP_RAIN;
			b->rain.all = 0;
			b->rain.cols = 0;
			b->post = PB_POST_VOLLEY;
			// 80:A71C falls through 80:A5A5: the volley's sound.
			b->events |= PB_EV_VOLLEY;
			boss_volley(b, rng);
			break;
		}
		if (b->fired >= PB_BOSS_FLAP_SHOTS) {
			// sub_05EF93: $0AA6 = the flap, $0AB2 = 1.
			if (!b->flap) {
				b->flap = 1;
				b->anim_loop = PB_BOSS_SCR_FLAP;
			}
			// 80:A709..A715: state 16 holds through the flap, so
			// the launcher does not fire until it has paid.
			break;
		}
		b->post = PB_POST_NONE;
		break;
	}
}

void pb_boss_pay_bonus(pb_boss_t *b)
{
	b->score = pb_score_add(b->score, b->clear_bonus);
	b->clear_bonus = 0;
}

void pb_boss_frame(pb_boss_t *b, unsigned in, pb_rng_t *rng)
{
	pb_pos_t stuck;

	b->events = 0;
	if (b->won)
		return;
	if (b->over) {
		// The loss fade, exactly as a round's.
		while (b->over_scan > 0) {
			unsigned i = --b->over_scan;
			uint8_t *cell = &b->grid.cell[i / PB_COLS][i % PB_COLS];

			if (*cell != PB_EMPTY && !(*cell & PB_CELL_GREY)) {
				*cell |= PB_CELL_GREY;
				break;
			}
		}
		return;
	}

	if (b->hit > 0)
		--b->hit;
	anim_step(b);
	if (fall_step(b)) {
		// The boss is off the bottom: the original zeroes the
		// bubble counters there, and that clears the round.
		b->won = 1;
		// The ordinary field-clear bonus: the boss landing zeroes
		// the bubble counters, so the round clears like any other,
		// and the bonus is paid where any round's is -- when the
		// SEC/PTS card goes up, PB_CLEAR_BONUS frames in.
		b->clear_bonus = pb_score_time(b->seconds);
		b->events |= PB_EV_CLEAR;
		return;
	}
	// Dying, the landing's own states 3..15 still run (loc_00A1A9: a
	// shot that fires the cage has its colour group counted) and state
	// 16 then holds with the cage sequence; only the pad is dead.
	if (b->dying)
		in = 0;

	// The round intro. 80:BB89 puts 0xA0 in $098C at every round start
	// with no $0AAA gate, 80:BBB7 counts it down, and state 1 refuses
	// to fire while it stands (80:A036) -- so the fight opens the same
	// way every other round does.
	if (b->intro > 0) {
		// 80:BEC1..BF7A: the aim reads the pad all through it, and only
		// the fire is refused; the hold follows (80:BC1E, 80:A040), and
		// the hurry script restarts every frame of it (80:BFDE).
		if (--b->intro == 0)
			b->fire_hold = PB_FIRE_HOLD;
		in &= ~(unsigned) PB_IN_FIRE;
		b->idle = 0;
	} else if (b->fire_hold) {
		--b->fire_hold;
		in &= ~(unsigned) PB_IN_FIRE;
	}

	// The round clock (80:BCDE), which that bonus is paid from. It
	// only starts once the intro is gone.
	if (b->intro == 0 && ++b->sec_frames == 60) {
		b->sec_frames = 0;
		if (b->seconds < PB_ROUND_SEC_MAX)
			++b->seconds;
	}

	// Aiming, paced like the main game -- state 0's, which the dead
	// boss's state 16 never returns to.
	if (!b->dying)
		pb_aim_step(&b->aim, &b->aim_acc, in);

	// sub_00FD75 (80:BD2C): the sparkle and the glint, this round too.
	pb_land_step(&b->land, &b->grid);
	pb_glint_step(&b->glint, &b->grid, rng);

	// States 4-6, the pop and drop sweeps. A landing in the boss round
	// reaches state 3 like any other -- loc_00A1A9, and a CAGE HIT
	// goes there too -- and nothing in states 3 to 6 tests $0AAA, so
	// the group comes away a bubble a frame here as well.
	if (b->sweep.state) {
		switch (pb_sweep_step(&b->grid, &b->sweep)) {
		case PB_SWEPT_POP:
			b->events |= PB_EV_POP;
			break;
		case PB_SWEPT_DROP:
			b->events |= PB_EV_DROP;
			break;
		case PB_SWEPT_DONE:
			if (b->sweep.drop)
				b->score = pb_score_add(
				    b->score,
				    pb_score_drop(b->sweep.drop));
			// 80:A85E: state 7, on the next frame.
			b->post = PB_POST_TAIL;
			break;
		default:
			break;
		}
		return;
	}

	// The states past the landing, one a frame (game.h PB_POST_*).
	if (b->post) {
		boss_post_step(b, rng);
		return;
	}

	if (b->dying)
		return;

	if (b->intro == 0 && !b->shot.active) {
		if (b->idle < 0xFFFF)
			++b->idle;
		if (b->idle == PB_HURRY_WARN)
			b->events |= PB_EV_HURRY;
		if (b->idle >= PB_HURRY_FIRE)
			in |= PB_IN_FIRE;
	}

	if (!b->shot.active && (in & PB_IN_FIRE)) {
		// sub_00A01C fires the slot's colour; the on-deck ball only
		// moves into the slot at the reload (sub_00A5E3).
		pb_shot_fire(&b->grid, &b->shot, b->aim, b->loaded);
		b->events |= PB_EV_FIRE;
		b->idle = 0;
		++b->fired;   // 80:A060: INC $0AAE
	}

	if (!b->shot.active)
		return;

	if (!pb_shot_step(&b->grid, &b->shot, &stuck)) {
		if (b->shot.bounced) {
			b->shot.bounced = 0;
			b->events |= PB_EV_BOUNCE;
			b->score = pb_score_add(b->score, PB_SCORE_BOUNCE);
		}
		return;
	}
	b->shot.bounced = 0;
	b->grid.cell[stuck.r][stuck.c] = b->shot.colour;
	b->events |= PB_EV_STICK;
	// 80:A150..A153 / 80:A1EE..A1F1: the slot ball parks at $E600 as
	// the shot sticks, until the reload.
	b->slot_parked = 1;
	b->stuck_r = stuck.r;
	b->stuck_c = stuck.c;
	pb_land_arm(&b->land, stuck.r, stuck.c);

	if (touches_cage(&b->grid, stuck.r, stuck.c)) {
		// A hit. The cage cell is not consumed -- the grid reads
		// the same sixteen cells all fight.
		b->hit = PB_BOSS_HIT_FLASH;
		b->score = pb_score_add(b->score, PB_BOSS_HIT_SCORE);
		b->events |= PB_EV_ORB;
		// 80:A1B0: every third hit does not start the flap itself,
		// it puts $8000 in $0AAE -- which is >= 8 unsigned, so the
		// next state 0x10 starts one.
		if (++b->hits >= PB_BOSS_FLAP_HITS) {
			b->hits = 0;
			b->fired = PB_BOSS_FLAP_SHOTS;
		}
		if (--b->hp == 0) {
			// The death sequence pays out when it lands,
			// not here.
			b->dying = 1;
			anim_start(b, PB_BOSS_SCR_DEATH);
		} else {
			anim_start(b, PB_BOSS_SCR_HIT);
		}
		// ...and then loc_00A1A9, the same state 3 an ordinary
		// landing reaches: a shot that fires the cage still has
		// its own colour group counted.
	}

	// loc_00A1A9: state 3 runs on the next frame.
	b->post = PB_POST_GROUP;
}
