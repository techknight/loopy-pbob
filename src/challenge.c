//
// Puzzle Bobble for the Casio Loopy
//
// CHALLENGE RECORD (see challenge.h for the routines this is read from).
//

#include <string.h>
#include "challenge.h"
#include "vs.h"
#include "pb_vs.h"

// 80:DD21: sub_00DD17 deals the starting field and the compress row with
// the reachable mask forced to $FF; the boss test at 80:DD3F is the only
// other arm and never holds here.
#define CH_DEAL_MASK 0xFF

void pb_ch_start(pb_ch_t *c, pb_game_t *g, pb_rng_t *rng)
{
	pb_grid_t field;

	memset(c, 0, sizeof *c);
	c->g = g;
	// loc_00D906: sub_0C825D hands the loader Y = $25, and loc_00D911
	// deals Y + 1 = 38 cells through loc_00D996 -- the same cell table
	// $80:DB19 the versus field uses, a fresh colour each from
	// sub_00DD17 (80:DD55..DD59: a step, then the deal from the mask).
	pb_vs_deal_start(&field, 0, PB_VS_START_CELLS, CH_DEAL_MASK, rng);
	// 80:AB3C..AB56: the cadence is the reachable-colour count plus
	// $0A46, which sub_05E8E8 (80:BAB5, the round's start) sets to 4.
	c->cad = PB_CH_CAD_START;
	pb_game_init(g, &field, c->cad, rng);
	// 80:BC15: $0AEC starts at 1 here, so the hold runs the GO card's 59
	// frames, plus the one that set it.
	g->fire_hold_n = PB_CH_GO_FRAMES;
	g->defer_over = 1;
	// 80:A46C: a compress in this mode goes on to state 8 and deals
	// the vacated top row (sub_00A497 -> sub_00DD17, mask $FF).
	g->row_mask = (uint8_t) CH_DEAL_MASK;
	g->row_deal = 1;
	// 80:BB36: the bubble count is biased so the clear sequence never
	// starts; the port says so directly.
	g->endless = 1;
	c->was_intro = 1;
}

void pb_ch_note_bubble(pb_ch_t *c)
{
	// sub_05E8D1: the BCD counter, +1 to a cap of 9999.
	if (c->bubbles < PB_CH_BUBBLES_MAX)
		++c->bubbles;
}

// sub_05E91E, with A = the popped bubble's colour: the per-colour
// table, the pop count, and the cadence step every 256.
void pb_ch_note_pop(pb_ch_t *c, unsigned colour)
{
	if (colour >= 1 && colour <= 8) {
		// 85:E92C..E934: DEC, CMP #8, BCS out -- colours 1..8.
		unsigned i = colour - 1;

		++c->colour_pops[i];
		++c->pops;
		if (c->pops == PB_CH_POPS_WRAP) {
			// 85:E93D..E954: at $100 the count clears and $0A46
			// steps down; below 1 it is put back to 2.
			unsigned v = c->cad - 1u;

			c->pops = 0;
			if ((int) v < PB_CH_CAD_FLOOR_POPS)
				v = 2;
			c->cad = (uint8_t) v;
			c->g->cadence_base = c->cad;
			c->events |= PB_CH_EV_CAD;
		}
		// 85:E957..E966: a colour reaching 48 zeroes the table
		// (sub_05E903); nothing else reads it.
		if (c->colour_pops[i] == PB_CH_COLOUR_WRAP) {
			memset(c->colour_pops, 0, sizeof c->colour_pops);
#if PB_ROM_JP
			// JP 85:E943..E947: and the next deal is a wild ball.
			c->g->wild_pending = 1;
#endif
		}
	}
}

// 80:A63F..A660: the field is empty at the reload -- $0A46 steps down
// twice, to a floor of 2 -- and state 15 begins.
static void deal_start(pb_ch_t *c)
{
	unsigned v = c->cad - 1u;

	// 80:A639, sub_0C806A: the SPECIAL BONUS for emptying the field. The
	// tier is $0A60 ^ 3 (8C:808E), naming panel $0D + tier and the word
	// of $8C:8062 it pays: 500,000, 1,000,000, then 10,000,000 each time.
	c->bonus = (uint8_t) (c->clears ^ 3u);
	c->g->score = pb_score_add(c->g->score, pb_score_tier(c->bonus));
	if (c->clears < PB_CH_CLEARS_MAX)
		++c->clears;

	if (v == 0)
		v = 2;
	else {
		--v;
		if (v < PB_CH_CAD_FLOOR_EMPTY)
			v = 2;
	}
	c->cad = (uint8_t) v;
	c->g->cadence_base = c->cad;
	c->deal = 1;
	c->deal_ctr = 0;
	c->events |= PB_CH_EV_DEAL_START | PB_CH_EV_CAD;
}

// sub_00A661, one frame.
static void deal_step(pb_ch_t *c, pb_rng_t *rng)
{
	pb_game_t *g = c->g;

	// 80:A661: $084E = 0 every frame -- no shot is in progress, so
	// the hurry-up clock never runs here.
	g->idle = 0;
	if (c->deal_ctr == PB_CH_DEAL_WAIT) {
		// 80:A66F..A679: sub_00EF5B, the card layer scrolled away.
		c->events |= PB_CH_EV_CARD_OFF;
	} else if (c->deal_ctr > PB_CH_DEAL_WAIT) {
		// 80:A67B..A6C5: $0892 = $0896 - $F2 is the cell in the
		// original's row-in-the-high-nibble form; the inset row's
		// eighth cell (index $E) is skipped (80:A682..A69B); the
		// colour is the raw RNG's low three bits plus one.
		unsigned cell = c->deal_ctr - PB_CH_DEAL_FIRST;
		unsigned r = cell >> 4, col = (cell & 0xE) >> 1;

		if (!(PB_ROW_INSET(&g->grid, r) && col == PB_COLS - 1)) {
			uint8_t colour = (uint8_t) ((pb_rng_step(rng) & 7u) + 1u);

			g->grid.cell[r][col] = colour;
			c->events |= PB_CH_EV_DEAL_CELL;
		}
	}
	// 80:A6C8..A6D9: +2, and at $132 state $10 -- back to play.
	c->deal_ctr += 2;
	if (c->deal_ctr == PB_CH_DEAL_END) {
		c->deal = 0;
		c->events |= PB_CH_EV_DEAL_END;
		// Nothing in state 15 writes $08D2 (80:A447, 80:AB25..AB53 and
		// 80:D2EC are its only writers): the compress countdown
		// carries on through a refill.
	}
}

void pb_ch_frame(pb_ch_t *c, unsigned in, pb_rng_t *rng)
{
	pb_game_t *g = c->g;

	c->events = 0;
	if (c->deal) {
		// State 15 stands in for the idle state: aiming runs, the
		// launcher does not fire (the dispatch at 80:9FED never
		// reaches state 0's trigger).
		in &= ~(unsigned) PB_IN_FIRE;
		deal_step(c, rng);
	}
	pb_game_frame(g, in, rng);
	// 80:BC09..BC18: the intro's end puts the GO card up and starts
	// $0AEC at 1; 80:BB9B..BBB4: at $3C sub_00EF5B takes the layer away.
	if (c->was_intro && g->intro == 0) {
		c->go = 1;
	} else if (c->go) {
		if (++c->go == PB_CH_GO_FRAMES) {
			c->go = 0;
			c->events |= PB_CH_EV_CARD_OFF;
		}
	}
	c->was_intro = (uint8_t) (g->intro != 0);

	// The sweeps count what they take into both counters: a popped bubble
	// (80:A77A/A78D) and a dropped one (80:A81F/A82E), whose mark holds
	// its colour (80:D5F0 copies $D200 over $D400). Only an orb's zone
	// (85:E5EC) would count in the BCD counter alone, and no orb is ever
	// dealt here.
	// JP sub_00A321, a wild ball's walk, calls neither of them.
	if ((g->events & (PB_EV_POP | PB_EV_FADE_POP | PB_EV_DROP))
	    && !g->sweep.wild) {
		pb_ch_note_pop(c, g->sweep.code & 0xFu);
		pb_ch_note_bubble(c);
	}
	// 80:A62B..A63D: the reload finds the field empty.
	if ((g->events & PB_EV_RELOAD) && !c->deal
	    && pb_grid_count(&g->grid) == 0)
		deal_start(c);
}

int pb_ch_beats(uint16_t bubbles, uint32_t score, uint16_t rb, uint32_t rs)
{
	// 85:BAE2..BB09: $0972 against $0B58 -- above wins, below loses,
	// equal goes on to the score's high word then its low word, and
	// equal there loses too.
	if (bubbles != rb)
		return bubbles > rb;
	return score > rs;
}
