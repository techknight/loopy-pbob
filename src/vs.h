//
// Puzzle Bobble for the Casio Loopy
//
// Versus mode: two rounds played side by side, exchanging garbage.
// Hardware-free, like the rest of src/ -- docs/vs.md has the trace.
//

#ifndef PB_VS_MODE_H
#define PB_VS_MODE_H

#include "pb.h"
#include "game.h"

#define PB_VS_P1 0
#define PB_VS_P2 1

// $0994: which players have lost. The original numbers them from one, so
// bit 0 is player 1.
#define PB_VS_LOST_P1 1
#define PB_VS_LOST_P2 2

// sub_00A53B sends at most 14 -- seven bubbles -- in one shot, and a
// volley that big fills the columns right to left instead of at random.
#define PB_VS_ATK_SHOT 14

// The match length (loc_00B9B2). With a computer in it -- $0ABC or
// $0ABE non-zero -- it is always first to two, no more than four rounds.
// Two humans get the OPTION screen's own $0B42 instead, which is 1, 3,
// 5 or 7: first to ($0B42 >> 1) + 1, capped at $0B42 + 1 rounds.
#define PB_VS_WINS 2
#include "pb_buildcfg.h"
// JP 80:B950 caps a computer match at three rounds; US 80:B9D6 at four.
#if PB_ROM_JP
#define PB_VS_ROUNDS 3
#else
#define PB_VS_ROUNDS 4
#endif
#define PB_VS_GAMES_DEFAULT 3

// The OPTION word $0B40, which picks a column of the gauge tables and a
// row of the computer's personality table. This is the boot default
// ($8F:A83D; 1 in a default session, lua/fx45_vsatk.lua, the middle
// of its three settings); the OPTION screen moves it (8F:A88E takes it
// from the cursor $053A; lp_main.c OptCommit).
#define PB_VS_OPT_DEFAULT 1

// What the OPPONENT? screen leaves in $0ABE when COMPUTER is picked:
// $04D4 + 1 (8F:A721..A725), and with pad 1 playing $04D4 is 0 (8F:A56F,
// 8F:A574), so 1, the gentlest of the ten levels.
#define PB_VS_CPU_DEFAULT 1

// Beating an opponent takes the level up one (8F:E73A). When the two
// players' levels OR to this the original stops handing out matches and
// plays its versus ending instead (8F:E7DA).
#define PB_VS_CPU_MAX 11

// The versus attract demo's own data (rotation slot 0, $0A6E = 2): per
// player, the starting field by the deal's Y (sub_0C828B, 0 = no
// bubble), the garbage stream (sub_0C82E8) and the colour list the deals
// take (sub_0C821C -> loc_0C823A).
typedef struct {
	const uint8_t *field[2];
	const uint8_t *rain[2];
	const uint8_t *deal[2];
	uint8_t deal_n[2];
	uint8_t cells;   // sub_0C825D's count, PB_VS_START_MAX
	uint8_t rain_n;
} pb_vs_demo_t;

typedef struct {
	pb_game_t p[2];
	const pb_vs_demo_t *demo; // NULL outside the attract demo
	int16_t commit[2]; // $08EE: credit banked, waiting to be sent
	int16_t latch[2]; // $08F2: the sample the opponent's shot took
	uint8_t cpu[2]; // $0ABC/$0ABE: 0 human, else the computer level
	// $0A42/$0A44: the two-human difficulty, 1..5 -- or 0, as reset
	// leaves it, which only the attract demo can meet.
	uint8_t level[2];
	uint8_t opt; // $0B40
	uint8_t games; // $0B42: 1/3/5/7, the two-human match length
	uint8_t loser; // $0994
	uint8_t fading; // the end-of-round fade has been started
	uint8_t decided; // this frame decided the round (loc_00F365, sound $04)
	uint8_t wins[2]; // $095C/$095E
	uint8_t total[2]; // $0960/$0962: wins across the session
	uint8_t draws; // $096C: drawn rounds across the session
	uint16_t round; // $0992
	pb_rng_t *rng; // $0332, the caller's: there is one for the game
} pb_vs_t;

// Set up a match. `cpu1`/`cpu2` are the computer levels from the
// OPPONENT? screen: zero for a human, one and up for a computer. `rng`
// is $0332, stepped once a frame by the caller and by the draws here.
void pb_vs_match(pb_vs_t *v, unsigned cpu1, unsigned cpu2, pb_rng_t *rng);

// loc_00D906's deal of a starting field: `cells` cells from $80:DB19
// (PB_VS_START_CELLS; the attract demo deals PB_VS_START_MAX), last
// first as the ROM's Y counts down, a colour each from sub_00DD17 with
// the reachable mask forced to `mask`, into `a` and, mirrored within its
// row, into `b` when given. CHALLENGE deals its one field through here
// too (loc_00D996 serves both).
void pb_vs_deal_start(pb_grid_t *a, pb_grid_t *b, unsigned cells,
                      unsigned mask, pb_rng_t *rng);

// Start the next round: both fields get the same 38 dealt bubbles, P2's
// mirrored (sub_00D904).
void pb_vs_round(pb_vs_t *v);

// One frame, both players (the original runs sub_00BE5F twice over
// $0822). Returns nonzero once the round is decided.
int pb_vs_frame(pb_vs_t *v, unsigned in1, unsigned in2);

// Nonzero while the decided round's fade still has bubbles to take.
int pb_vs_fading(const pb_vs_t *v);

// Credit the round to its winner (sub_00FC2E). Call once, when
// pb_vs_frame first reports the round over.
void pb_vs_score_round(pb_vs_t *v);

// Nonzero once the match is over: someone has PB_VS_WINS, or the round
// limit is used up (loc_00B998).
int pb_vs_match_over(const pb_vs_t *v);

// A RESULTS versus record: the trio at $0B4C (against the computer) or
// $0B52 (two humans), a best session's rounds won, lost and drawn.
typedef struct {
	uint16_t win, loss, draw;
} pb_vs_rec_t;

// The original's counters are BCD (sub_00FC2E, capped at $99), and two
// places add or scale them as plain binary, so those places need the
// value as the original holds it.
unsigned pb_bcd(unsigned n);

// sub_05BBE7: replace the record if this session beat it, with more wins,
// or the same wins and fewer other rounds. Returns nonzero if it did,
// which is the original's new-record bit in $0B5E.
int pb_vs_record(pb_vs_rec_t *r, unsigned win, unsigned loss, unsigned draw);

#endif
