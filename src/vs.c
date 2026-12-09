//
// Puzzle Bobble for the Casio Loopy
//
// Versus mode. The original plays it with the 1P routines run twice over
// the player index $0822 (loc_00BDC5), so this file is the exchange
// between the two rounds and nothing else: the shared starting field,
// the attack gauge, the garbage rain, and who lost. docs/vs.md carries
// the trace.
//

#include <string.h>

#include "pb.h"
#include "game.h"
#include "vs.h"
#include "pb_vs.h"

// sub_00AB0C and friends index the tables by the level minus one, and,
// with a computer in the match, by $0B40 * 4 plus two -- in BYTES: two
// ASLs and a 2-byte add into X, then `SBC $80AC34,X` / `ADC $80AC40,X`
// (80:AB6E..AB7B, 80:ABEC..ABF9). As a WORD index that is $0B40 * 2
// plus one: inside the six entries for every $0B40 of 0..2. The port
// read it as a word index until 2026-09-05 and, at the default $0B40 =
// 1, took the computer's per-faller credit from past the table's end
// (0x1C0): one drop by the computer filled the gauge and it took
// thirty-two volleys to drain. Nothing clamps them: the run in pb_vs.h
// is long enough for every index the routines can produce.
//
// sub_00AB57 and sub_00ABAD have a third arm for 1P that takes a flat
// constant instead of a table -- and the JP build has no computer
// tables at all: 80:AB2B ORs the mode with both computer levels and
// sends everything but a two-human round down that same constant arm.
// PB_VS_G_CPU_FLAT says which build this is, and `flat` is the constant
// the debit or credit then uses.
static unsigned gauge(const pb_vs_t *v, unsigned base, unsigned base_cpu,
                      unsigned flat, unsigned who)
{
	if (v->cpu[0] || v->cpu[1]) {
#if PB_VS_G_CPU_FLAT
		(void) base_cpu;
		(void) who;
		return flat;
#else
		(void) flat;
		return pb_vs_gauge[base_cpu + v->opt * 2u
		                   + (v->cpu[who] ? 1u : 0u)];
#endif
	}
	(void) flat;
	// 80:AB8F, 80:ABBA: the attract demo's gauge is level 3's, whatever
	// $0A42 holds.
	return pb_vs_gauge[base + (v->demo ? 3u : v->level[who]) - 1u];
}

// sub_00AB0C's own arm: with a computer in the match the cadence comes
// from the combined computer level, otherwise from this side's own.
static unsigned cadence_base(const pb_vs_t *v, unsigned who)
{
	unsigned both = (unsigned) v->cpu[0] | v->cpu[1];

	if (both)
		return pb_vs_gauge[PB_VS_G_CADENCE_CPU + both - 1u];
	// Level 0 (reset's, until a versus start sets 3) reads the word
	// before the table: no attract demo before then ever compresses.
	if (v->level[who] == 0)
		return PB_VS_CADENCE_L0;
	return pb_vs_gauge[PB_VS_G_CADENCE + v->level[who] - 1u];
}

// sub_00EE9B adjusts the script's 300-frame step ($012C, 80:EE9E) with a
// 16-bit ADC, and 80:EBBB..EBBF counts the result down with DEC : BPL --
// a signed test, so a word with bit 15 set moves on at the next frame
// as 0 would. Only the level-0 words can get there: JP's makes the
// warning come at once. Returns hurry_warn for the adjusted `step`.
#define PB_VS_HURRY_STEP 300
static uint16_t hurry_warn(uint16_t step)
{
	if (step & 0x8000u)
		step = 0;
	return (uint16_t) (PB_HURRY_WARN - PB_VS_HURRY_STEP + step);
}

void pb_vs_match(pb_vs_t *v, unsigned cpu1, unsigned cpu2, pb_rng_t *rng)
{
	memset(v, 0, sizeof *v);
	v->cpu[PB_VS_P1] = (uint8_t) cpu1;
	v->cpu[PB_VS_P2] = (uint8_t) cpu2;
	// 8F:A6FC's defaults, which the OPPONENT? screen leaves alone
	// unless it picks a computer.
	v->level[PB_VS_P1] = v->level[PB_VS_P2] = 3;
	v->opt = PB_VS_OPT_DEFAULT;
	v->games = PB_VS_GAMES_DEFAULT;
	v->rng = rng;
}

void pb_vs_deal_start(pb_grid_t *a, pb_grid_t *b, unsigned cells,
                      unsigned mask, pb_rng_t *rng)
{
	unsigned i;

	pb_grid_clear(a);
	if (b)
		pb_grid_clear(b);
	// 80:D90A..D91B: Y from the count down to 0, so the first colour
	// dealt is the last cell's.
	for (i = cells; i-- > 0; ) {
		unsigned r = pb_vs_start[i][0], c = pb_vs_start[i][1];
		unsigned last = PB_ROW_CELLS(a, r) - 1u;
		// 80:DD55..DD59: a step, then the deal.
		uint8_t colour = pb_deal_from_mask(
		    mask, pb_rng_mix(pb_rng_step(rng)));

		// One colour, written to both fields -- P2's mirrored
		// within its row, which is what the P2 cell table bakes in.
		a->cell[r][c] = colour;
		if (b)
			b->cell[r][last - c] = colour;
	}
}

void pb_vs_round(pb_vs_t *v)
{
	pb_grid_t a, b;
	unsigned mask, who;

	v->loser = 0;
	v->fading = 0;

	// sub_00DD17 forces the reachable-colour mask while it deals a
	// starting bubble: every colour for two humans, and a mask from
	// $80:DD6E once a computer is in the match.
	mask = (unsigned) v->cpu[0] | v->cpu[1];
	mask = mask ? pb_vs_deal_mask[mask - 1u] : PB_VS_DEAL_MASK_ANY;
	pb_vs_deal_start(&a, &b, v->demo ? v->demo->cells : PB_VS_START_CELLS,
	                 mask, v->rng);
	// sub_0C828B (80:D930): in the attract demo every dealt colour,
	// its RNG steps spent, gives way to the demo's own -- a field each,
	// not one mirrored.
	if (v->demo) {
		unsigned y;

		for (y = 0; y < v->demo->cells; ++y) {
			unsigned r = pb_vs_start[y][0], c = pb_vs_start[y][1];
			unsigned last = PB_ROW_CELLS(&a, r) - 1u;
			uint8_t c1 = v->demo->field[PB_VS_P1][y];
			uint8_t c2 = v->demo->field[PB_VS_P2][y];

			a.cell[r][c] = c1 ? c1 : (uint8_t) PB_EMPTY;
			b.cell[r][last - c] = c2 ? c2 : (uint8_t) PB_EMPTY;
		}
	}

	for (who = 0; who < 2; ++who) {
		pb_game_t *g = &v->p[who];

		// The difficulty is a 1P knob: sub_00AB0C tests $0824
		// first and a versus field takes its cadence from the
		// gauge tables instead, which cadence_base() supplies
		// two lines down.
		pb_game_init(g, who ? &b : &a, PB_DIFF_DEFAULT, v->rng);
		// 80:A46C..A474: a versus compress goes on to state 8
		// (sub_00A497), which deals the vacated top row from this
		// mask a cell a frame -- the field gains a row instead of
		// losing one to the ceiling (docs/disasm.md "The states past
		// a landing").
		g->row_mask = (uint8_t) mask;
		g->row_deal = 1;
		// sub_00EE9B: two humans shorten the hurry-up's first step by
		// their own HANDICAP level; a computer in the match leaves it.
		if (!(v->cpu[0] | v->cpu[1]) && v->level[who] >= 1
		    && v->level[who] <= PB_VS_HURRY_LEVELS)
			g->hurry_warn = hurry_warn(
			    (uint16_t) (PB_VS_HURRY_STEP
			                + pb_vs_hurry_adj[v->level[who] - 1u]));
		// Level 0 (the attract demo before any versus start) adds
		// the word before that table.
		else if (!(v->cpu[0] | v->cpu[1]) && v->level[who] == 0)
			g->hurry_warn = hurry_warn(
			    (uint16_t) (PB_VS_HURRY_STEP + PB_VS_HURRY_L0));
		g->cadence_base = (uint16_t) cadence_base(v, who);
		g->atk_sub = (uint16_t) gauge(v, PB_VS_G_SUB, PB_VS_G_SUB_CPU,
		                              PB_VS_G_SUB_FLAT, who);
		g->atk_add = (uint16_t) gauge(v, PB_VS_G_ADD, PB_VS_G_ADD_CPU,
		                              PB_VS_G_ADD_FLAT, who);
		g->compress_in = (uint16_t)
		    pb_cadence_shots_base(&g->grid, g->cadence_base);
		pb_game_reach_store(g);
		v->commit[who] = 0;
		v->latch[who] = 0;
		if (v->demo) {
			// sub_05EE5A: the two deals take the player's
			// scripted colours, and 80:BB36 biases both counts.
			pb_game_demo_colours(g, v->demo->deal[who],
			                     v->demo->deal_n[who]);
			g->rain.demo = v->demo->rain[who];
			g->rain.demo_n = v->demo->rain_n;
			g->rain.demo_i = 0;
		}
	}
	// 80:9E28..9E31: sub_009E3A has dealt each player a slot and an
	// on-deck ball, and a versus round outside a demo then gives P2
	// P1's two. P2's own deal has still spent its two RNG steps.
	// 80:9E23: the demo keeps each side's own.
	if (!v->demo) {
		v->p[PB_VS_P2].loaded = v->p[PB_VS_P1].loaded;
		v->p[PB_VS_P2].next = v->p[PB_VS_P1].next;
	}
	++v->round;
}

// pb_rain_one is sub_00A8E8 itself; what belongs to the field rather
// than to the volley stays here.
static void rain_one(pb_vs_t *v, unsigned who)
{
	pb_game_t *g = &v->p[who];
	uint8_t r, c;

	if (!pb_rain_one(&g->grid, &g->rain, v->rng, 0, &r, &c))
		return;
	pb_game_deadline(g);
}

// sub_00A53B: take what the opponent has banked, at most a volley's
// worth, and turn it into bubbles. Returns nonzero if a volley is owed,
// the test at 80:A57C..A57D that sends sound $10 or goes straight to the
// reload without one.
static int take_attack(pb_vs_t *v, unsigned who)
{
	unsigned opp = who ^ 1u;
	uint16_t bank = (uint16_t) v->commit[opp];
	uint16_t send;

	if (((uint16_t) v->latch[opp] >> 1) == 0)
		return 0;
	if (bank >= PB_VS_ATK_SHOT) {
		v->commit[opp] = (int16_t) (bank - PB_VS_ATK_SHOT);
		v->p[who].rain.all = 1;
		send = PB_VS_ATK_SHOT;
	} else {
		v->commit[opp] = (int16_t) (bank & 1u);
		v->p[who].rain.all = 0;
		send = (uint16_t) (bank & ~1u);
	}
	v->p[who].rain.n = (uint8_t) (send >> 1);
	v->p[who].rain.cols = 0;
	return (send >> 1) != 0;
}

unsigned pb_bcd(unsigned n)
{
	return ((n / 10u) << 4) | (n % 10u);
}

int pb_vs_record(pb_vs_rec_t *r, unsigned win, unsigned loss, unsigned draw)
{
	// 85:BBE8..BC00 compares the words as they stand and adds the
	// "other rounds" pairs with the decimal flag off, so 9 + 1 reads as
	// $0A, less than a record's 10 + 0 at $10. Wins and losses are BCD
	// (80:FC3C..FC56); the draws are a plain binary count ($096C, INC
	// at 80:FC71, read raw at 85:BBCA), so they go in unconverted.
	unsigned new_win = pb_bcd(win), old_win = pb_bcd(r->win);

	if (new_win < old_win)
		return 0;
	if (new_win == old_win
	    && pb_bcd(loss) + draw >= pb_bcd(r->loss) + r->draw)
		return 0;
	r->win = (uint16_t) win;
	r->loss = (uint16_t) loss;
	r->draw = (uint16_t) draw;
	return 1;
}

int pb_vs_frame(pb_vs_t *v, unsigned in1, unsigned in2)
{
	unsigned who;
	unsigned in[2];

	in[0] = in1;
	in[1] = in2;
	v->decided = 0;

	for (who = 0; who < 2; ++who) {
		pb_game_t *g = &v->p[who];
		int volley = 0;

		// sub_00A725, the idle state: every frame the launcher is
		// waiting it samples the opponent's bank, so what a shot
		// takes in state 10 is what stood when it was fired.
		// The sweeps count as resolving too: they are shot states
		// 4-6 of the same machine, not the idle state.
		if (!g->shot.active && !g->rain.n && !g->rain.busy
		    && !g->sweep.state && !g->post)
			v->latch[who ^ 1u] = v->commit[who ^ 1u];

		// sub_00A53B, state 10: the bank is taken as the state
		// runs, and whether it left a volley decides whether the
		// reload waits for state 11 -- so it goes in before the
		// core's frame.
		if (g->post == PB_POST_BANK)
			volley = take_attack(v, who);

		// State 11 (sub_00A5B5) lands a bubble a frame; garbage
		// never lands in any other state, which also keeps the
		// cells a sweep recorded naming the bubbles it recorded
		// them for.
		if (g->post == PB_POST_VOLLEY && g->rain.n && !g->over
		    && !g->won) {
			--g->rain.n;
			rain_one(v, who);
		}
		// ...and then the carriers already in the air, which is
		// the order state 11 has them in (80:A5BE, 80:A5C1).
		pb_rain_fly(&g->rain);

		pb_game_frame(g, in[who], v->rng);
		// The frame cleared the events, so this one goes in after it.
		if (volley)
			g->events |= PB_EV_VOLLEY;
	}

	// 80:BCFC: a player who is not resolving a shot banks whatever the
	// gauge earned and clears it.
	for (who = 0; who < 2; ++who) {
		pb_game_t *g = &v->p[who];

		if (!g->shot.active && !g->rain.n && !g->rain.busy
		    && !g->sweep.state) {
			v->commit[who] = (int16_t) (v->commit[who]
			                            + g->attack);
			g->attack = 0;
		}
	}

	// sub_00C0EA: an empty field loses the round for the OTHER player,
	// and the deadline row loses it for this one. It stops being run
	// once the round is decided -- the fade puts `over` on the winner
	// too, and that must not read back as a draw.
	for (who = 0; who < 2 && !v->fading; ++who) {
		if (v->p[who].won)
			v->loser |= (uint8_t) (who ? PB_VS_LOST_P1
			                           : PB_VS_LOST_P2);
		if (v->p[who].over)
			v->loser |= (uint8_t) (who ? PB_VS_LOST_P2
			                           : PB_VS_LOST_P1);
	}
	// loc_00F365: the moment the round is decided both fields start
	// the fade -- the loser's greys, the winner's is taken away.
	if (v->loser && !v->fading) {
		v->fading = 1;
		v->decided = 1;
		for (who = 0; who < 2; ++who)
			pb_game_fade(&v->p[who],
			             v->loser & (who ? PB_VS_LOST_P2
			                             : PB_VS_LOST_P1));
	}
	// 85:BC1C..BC1F: with $0824 set the score routine adds nothing.
	v->p[PB_VS_P1].score = 0;
	v->p[PB_VS_P2].score = 0;
	return v->loser != 0;
}

int pb_vs_fading(const pb_vs_t *v)
{
	return v->p[PB_VS_P1].over_scan || v->p[PB_VS_P2].over_scan;
}

void pb_vs_score_round(pb_vs_t *v)
{
	unsigned winner;

	if (v->loser == 0)
		return;
	// Both fields topping out is a draw: neither win counts, and
	// the tally's own third row keeps them ($096C).
	if (v->loser == (PB_VS_LOST_P1 | PB_VS_LOST_P2)) {
		if (v->draws < 99)
			++v->draws;
		return;
	}
	winner = v->loser == PB_VS_LOST_P1 ? PB_VS_P2 : PB_VS_P1;
	if (v->wins[winner] < 4)
		++v->wins[winner];
	if (v->total[winner] < 99)
		++v->total[winner];
}

// loc_00B9B2: a computer in the match makes it first to two over at
// most four rounds whatever the OPTION screen says; two humans take
// $0B42, first to ($0B42 >> 1) + 1 and capped at $0B42 + 1 rounds.
int pb_vs_match_over(const pb_vs_t *v)
{
	unsigned need = PB_VS_WINS, cap = PB_VS_ROUNDS;

	if (!(v->cpu[PB_VS_P1] | v->cpu[PB_VS_P2])) {
		need = (unsigned) (v->games >> 1) + 1u;
		cap = (unsigned) v->games + 1u;
	}
	if (v->wins[PB_VS_P1] >= need || v->wins[PB_VS_P2] >= need)
		return 1;
	return v->round >= cap;
}
