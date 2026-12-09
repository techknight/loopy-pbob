//
// Puzzle Bobble for the Casio Loopy
//
// Round 100, the boss battle (docs/boss.md). The fight runs the ordinary
// grid engine: sixteen cells of colour code 12 make a three-sided cage
// around the boss -- the two side walls over rows 0-3 and a full row 4
// under him -- and they never move or come away. A shot that settles
// against one of them fires it the way a special orb fires, and that is
// the hit: 100,000 points and a point of HP. Everything else behaves as
// it does in the main game, pops included, so the fight is a race to
// keep the row under the cage clear enough to keep landing there. No
// fight timer and no bonus formula of its own: round 100 keeps the
// round's clock, deadline and clear bonus (docs/boss.md).
//

#ifndef PB_BOSS_H_
#define PB_BOSS_H_

#include "pb.h"
#include "shoot.h"
#include "game.h"

// 12 hits win (85:EF00 loads $0AAC with 12), each paying 100,000
// (80:A1C5). Round 100 is an ordinary round with the boss driver
// (sub_05EF79) bolted on, so everything else -- the clock, the clear
// sequence, losing on the deadline row -- is the round flow, not the
// fight's own. There is no fight timer: the port used to invent one.
#define PB_BOSS_HP 12
#define PB_BOSS_HIT_SCORE 100000u
// The ending's "SPECIAL BONUS 10,000,000" is sub_0C8000's game-completion
// award (pb_score_complete), not a second one the fight pays -- at the
// difficulty the port runs, that table entry IS 10,000,000.
//
// The "7SEC 30000PTS" beside it is the ordinary field-clear bonus: 7
// seconds falls in the first band of $85:BE7D, which pays exactly
// 30,000. So the fight's time bonus is pb_score_time, like any round's,
// and the flat per-second rate the port had was a misreading of that
// single screenshot.

// The cage is colour code 12, and it comes from the ROM: the loader
// substitutes level record index 1 when $0AAA marks the boss round
// (80:D832), so the layout is data, not something the port builds.
#define PB_BOSS_CAGE 12

// Boss centre in playfield-local pixels, for the sprite base.
#define PB_BOSS_CX 64
#define PB_BOSS_CY 52

// The boss's own animation, straight from the ROM's script (pb_boss.h,
// docs/boss.md "The boss driver"). A hit writes -5 to $0AB4, which is
// five frames of the cage's flash palette (80:A1D1), and then plays
// either the shake or -- at HP 0 -- the death sequence.
#define PB_BOSS_HIT_FLASH 5
// Every third hit ($0AB0) forces the flap, and so does the eighth shot
// FIRED -- 80:A060's INC $0AAE sits inside the fire routine sub_00A01C,
// not the landing path; $0AB2 keeps it from re-triggering while it runs
// (80:A6FC..A719).
#define PB_BOSS_FLAP_HITS 3
#define PB_BOSS_FLAP_SHOTS 8
// ...and what the flap is FOR: loc_00A581 arms four garbage bubbles
// through the same sub_00A8E8 a versus volley uses, with $0896 clear so
// the columns are picked rather than filled in order.
#define PB_BOSS_FLAP_RAIN 4
// $0AB6/$0AB8, both 8.8: sub_05EFDE adds 0x40 to the velocity a frame
// and lands the boss when y reaches 0xE000 -- 224 px, off the bottom --
// at which point it zeroes the bubble counters and the round clears.
#define PB_BOSS_Y0 0x1800u
#define PB_BOSS_GRAVITY 0x0040u
#define PB_BOSS_FLOOR 0xE000u

typedef struct {
	pb_grid_t grid;         // the cage, and everything shot at it
	pb_shot_t shot;
	int aim;
	uint8_t loaded, next;
	uint8_t hp;
	uint8_t won;
	uint8_t hit;            // frames of the cage's hit flash left
	uint8_t dying;          // the death sequence is running
	uint8_t anim_frame;     // $0AA8: which body pose to draw
	uint16_t anim_pc;       // $0AA4, a word index into pb_boss_script
	uint16_t anim_timer;    // $0AA2: frames left on the pose
	uint16_t anim_loop;     // $0AA6: where a script's end jumps to
	// $0AB2, and it has three states, not two: 0 = no flap, 1 = the
	// script is running it, 2 = the script's $FFFE has been read
	// (85:F025 puts $FFFF there, i.e. NEGATIVE) and the volley is
	// owed. sub_00A6DC tests the sign before the zero.
	uint8_t flap;
	pb_rain_t rain;         // the volley that flap owes
	pb_sweep_t sweep;       // states 4-6, which this round runs too
	pb_land_t land;         // the landing sparkle, as in any round
	pb_glint_t glint;       // ...and the idle glint (sub_00FD75)
	uint8_t post;           // PB_POST_*: states 3, 7, 9, 10, 11, 16
	uint8_t post_n;
	uint8_t slot_parked;    // $085E == $E600 from the landing to the reload
	uint8_t stuck_r, stuck_c;
	uint8_t intro;          // $098C: the round intro, this round too
	uint8_t hits, fired;    // $0AB0, $0AAE: what queues the flap
	// sub_0C8908, run by state 16 every frame once HP is zero: the
	// cage comes away a cell a frame in pb_boss_cage_pop's order, each
	// a burst; then what no longer hangs from the ceiling falls, one a
	// frame from the bottom right. $0AA0 is the phase, cage_i the next
	// entry of the order, cage_kind what PB_EV_CAGE took (0 burst,
	// 1 faller; the cell and colour in sweep.r/c/code).
	uint8_t cage_phase, cage_i, cage_kind;
	uint16_t by, bvy;       // $0AB6, $0AB8: the boss's y and its fall
	uint16_t idle;
	uint8_t fire_hold;      // $0AEC: frames left before the launcher may fire
	uint16_t seconds;       // $0844, the round clock the bonus is paid from
	uint8_t sec_frames;     // $0842
	uint8_t over;           // the deadline row got occupied
	uint8_t over_scan;      // cells left to grey out after a loss
	uint16_t events;        // PB_EV_*
	uint32_t score;
	uint32_t clear_bonus;   // the time bonus the landing earned, unpaid
	uint8_t aim_acc;
} pb_boss_t;

// `rng` is $0332 (see pb.h); the caller steps it once a frame.
void pb_boss_init(pb_boss_t *b, uint32_t carry_score, pb_rng_t *rng);
void pb_boss_frame(pb_boss_t *b, unsigned in, pb_rng_t *rng);

// Pay what the fight's clear earned, when the SEC/PTS card goes up.
void pb_boss_pay_bonus(pb_boss_t *b);

// Which of pb_boss_ring_pal the cage bubbles take: the flash row while a
// hit registers, else the tier for the boss's remaining HP
// (sub_05F0D0).
unsigned pb_boss_ring_row(const pb_boss_t *b);

#endif
