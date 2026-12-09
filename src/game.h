//
// Puzzle Bobble for the Casio Loopy
//
// Round-level game state: grid + launcher + shot, advanced one frame at a
// time from abstract inputs. Hardware-free.
//

#ifndef PB_GAME_H
#define PB_GAME_H

#include "pb.h"
#include "shoot.h"

#define PB_IN_LEFT 0x01
#define PB_IN_RIGHT 0x02
#define PB_IN_FIRE 0x04
// Fine aim steps (one per press edge -- the original's shoulder buttons,
// $0AE6/$0AE8, which act on the new-press word $082A).
#define PB_IN_FINE_L 0x08
#define PB_IN_FINE_R 0x10
// The original's UP and DOWN ($0AE2/$0AE4 at 80:BEEC..BF14): up steps
// the aim TOWARD straight-up, down steps it AWAY, and both do nothing
// while it is centred. They join the held left/right on the repeat tick.
#define PB_IN_AIM_IN 0x20
#define PB_IN_AIM_OUT 0x40
// The port's own: this frame's fine step came from the XN-110 mouse,
// not a shoulder button. The core never reads it; the launcher crew
// does, and shows the crank pose for mouse aiming the way it does for
// a held direction (the user's choice, 2026-11-08 -- the original has
// no mouse, and a shoulder press alone shows no pose, 80:BFAF..BFC4).
#define PB_IN_MOUSE 0x80

// A shot that reflects off a flight wall scores 50. The original adds
// it at the reflection itself (80:A0CA and 80:A0FE, the 0x5500 and
// 0xA900 walls, each pushing a BCD 0x00000050 into the score adder
// sub_05BC15). That adder is 8 BCD digits clamped at 99,999,990, so
// every score in the game is a multiple of 10.
#define PB_SCORE_BOUNCE 50

// The ceiling the BCD adders saturate to: sub_05BC15 and its siblings
// all write 0x9999/0x9990 into $0958/$0954 on carry out.
#define PB_SCORE_MAX 99999990u

// A pop of n scores from sub_05BD1A (called at 80:A3F2 with the cluster
// size $B4 in A). Under ten it indexes the BCD word table at $85:BDB2 --
// 0, 0, 0, 30, 60, 120, 240, 480, 960, 1920, i.e. 30 * 2^(n-3) -- and
// from ten up it leaves the table behind and adds a flat 3800 for every
// whole ten plus 380 for each remaining unit.
#define PB_SCORE_POP_TEN 3800u
#define PB_SCORE_POP_UNIT 380u

// A drop of k scores from sub_05BDC6 (called at 80:A854 with the count
// $0896,Y in A), which clamps k to 17 and indexes the 4-byte BCD table
// at $85:BE08 -- 20 * 2^(k-1), so 17 or more drops score 1,310,720.
#define PB_SCORE_DROP_MAX 17

// Clearing the field pays a time bonus, not a flat 30000: 80:BC94 loads
// the round's elapsed seconds $0844 into $B0 and sub_00F096 hands it to
// sub_05BE50, which indexes the table at $85:BE7D in bands of ten
// seconds (13 bands, the last one open-ended).
#define PB_SCORE_TIME_BANDS 13

// Finishing the game pays one last bonus (sub_0C8000, which also puts up
// a panel naming it). It picks 0-3 from the difficulty code $0B3E -- 5
// gives 2, 4 gives 1, 2 gives 0, anything else 3 -- except that a
// continue ($09F8, the count of them) forces 3, and pushes the word at
// $8C:8062 into the flat adder sub_05BC15 as the HIGH word: 50,000,000 /
// 10,000,000 / 1,000,000 / 500,000.
//
// The boot default, $8F:A83D's word for $0B3E (4, NORMAL; also what a
// default session reads back, lua/fx30_diff.lua), i.e. 10,000,000.
// The OPTION screen (lp_main.c OptCommit) moves it; a continue of any
// kind -- the credit screen's, a password's, the port's SRAM one --
// forfeits the bonus the same way.
#define PB_DIFF_DEFAULT 4

// Frames of round intro before the clock starts. $098C is 0xA0 at round
// start (80:BB8C) and counts down a frame at a time; the seconds tick at
// 80:BCDE runs only once it and the clear flag $0990 are both zero. The
// ROUND card itself goes up when the counter passes 0x78 (80:BBC2), so
// the field shows bare for the first 40 frames and the card holds for
// the remaining 120.
#define PB_ROUND_INTRO 160
#define PB_ROUND_CARD 120

// The clear sequence, counted up in $098E once the field is empty
// (80:BC52..BCCD): the ROUND CLEAR banner at 60, the SEC/PTS bonus card
// -- and the bonus itself -- at 180, and the round ends at 300.
#define PB_CLEAR_BANNER 60
#define PB_CLEAR_BONUS 180
#define PB_CLEAR_END 300

// Round 100 keeps counting instead of ending at 300 ($0AAA gates the
// extra arms at 80:BC9F..BCC6): the SPECIAL BONUS panel and the
// completion award go up at 300 (sub_0C8000), the screen flashes white
// and fades to black from 420 ($0A98, driven a step a frame by
// sub_0C89D1 -- 32 frames brightening, then 32 darkening), and the game
// is over at 490.
#define PB_CLEAR_COMPLETE 300
#define PB_CLEAR_FADE 420
#define PB_CLEAR_FINISH 490
#define PB_FADE_STEPS 32

// The seconds counter saturates at 999 (80:BCEB).
#define PB_ROUND_SEC_MAX 999

// Auto-repeat rate: $0846, set to 0x00C0 at round start (80:BAC1).
// The accumulator carries past 0x100 on 3 frames in every 4.
#define PB_AIM_REPEAT 0xC0

// A lost round greys the field out rather than showing a panel: the
// original walks the grid backwards a bubble a frame (sub_00F416),
// setting bit 15 on each of the loser's cells so the canvas painter
// redraws it from the grey art. Cells keep their colour underneath.
#define PB_CELL_GREY 0x80

// Row index whose occupation loses the round. sub_00C0EA ORs the eight
// cells at $7FD2B0..BF -- the grid base $7FD200 plus 11 * 0x10, one
// 8-cell row -- and any bubble there ends the round. It tests that row
// and no other.
#define PB_DEADLINE_ROW 11

// Shots between ceiling compressions. sub_00AB0C (80:AB3C) reloads
// $08D2 with $08B2 + $0B3E: the difficulty code, plus sub_00A8B9's
// population count of the reachable-colour mask. It is recomputed at
// every reload, so the ceiling comes down faster as colours are cleared
// out -- it was never the per-round constant the old measured table
// made it look like.

// One-frame event bits in pb_game_t.events, for the platform's sound
// (and later VFX) hooks. Cleared at the start of every frame.
#define PB_EV_FIRE 0x01
#define PB_EV_BOUNCE 0x02
#define PB_EV_STICK 0x04
#define PB_EV_POP 0x08
#define PB_EV_DROP 0x10
#define PB_EV_ORB 0x20
#define PB_EV_CLEAR 0x40
#define PB_EV_LOSE 0x80
#define PB_EV_HURRY 0x100
// The ceiling compress: the countdown reached zero (sub_00A426, 80:A44F),
// which is where the original sends its sound $0A.
#define PB_EV_COMPRESS 0x200
// A volley is owed and starts (loc_00A58D): the versus bank had at least
// one bubble in it (80:A57D skips this otherwise), or the boss's flap paid
// (80:A71C). The original sends its sound $10 here, not at a plain reload.
#define PB_EV_VOLLEY 0x400
// The boss's death hop, the frame its script's $FFFD opcode runs
// (85:F036 queues sound 0x1A there before it sets the fall going).
#define PB_EV_HOP 0x800
// The end-of-round fade took a bubble away rather than greying it
// (sub_00F416's $09EC == 0 arm). 80:F44B and 80:F44F are sub_00E13E and
// sub_00DF19 -- byte for byte the pair the pop sweep fires at 80:A368
// and 80:A36C -- so a taken bubble bursts exactly as a popped one does.
// Its own bit because the fade loop calls no sound routine at all:
// this draws the burst and plays nothing.
#define PB_EV_FADE_POP 0x1000
// sub_00A5E3, the reload: the slot ball is back, the next colour is
// dealt, Bob returns to idle and the new on-deck ball slides in.
#define PB_EV_RELOAD 0x2000
// The compress warning: the frame the countdown first reads under 3
// (sub_00D2E4, 80:D309..D31A), two shots before the ceiling comes down.
#define PB_EV_COMPRESS_WARN 0x4000
// The boss round only: the dead boss's cage sequence took a cell this
// frame (sub_0C8908) -- a burst or a faller, named by pb_boss_t.
#define PB_EV_CAGE 0x8000

// The attack gauge, $08EA. Every bubble a sweep removes credits two --
// 80:A798 in the pop sweep, 80:A37F in the special-orb one -- each
// dropped bubble credits sub_00ABAD's table value, and a pop debits
// sub_00AB57's once. The 1P arms of both are flat.
#define PB_ATK_POP 2
#define PB_ATK_ADD 3
#define PB_ATK_SUB 6

// Hurry-up, from the original's own script at $80:EE23. sub_00EB87
// walks it only while the launcher is idle ($0852 == 0) and sub_00EE7D
// restarts it: 300 frames of nothing, then Bob panics ($FFFC) and the
// banner alternates with the countdown digits 6..2 at 30 frames each,
// six banner steps in all. At 630 the script hits $FFFD, which sets
// the auto-fire flag $08F6 -- consumed at 80:A73B, where it sets the
// shot state and jumps into the fire routine -- then loops to the top.
//
// Those are the script's words, and the frames run longer than they say.
// 80:EBBE decrements and only moves on at minus one, so a step of n lasts
// n + 1 frames, and the restart's timer of 1 (80:EE8D) takes two frames
// before the first step. So the panic comes on the 303rd frame counted,
// the eleven steps of 31 frames after it end on the 644th, and the flag
// that sets fires on the next (fx99_intro: 644 frames from the intro's end
// to $0852 rising).
#define PB_HURRY_WARN 303
#define PB_HURRY_STEP 31
#define PB_HURRY_FIRE 645
// 80:BC1E puts $28 in $0AEC as the intro ends, 80:BBA2 counts it to $3C,
// and 80:A040 refuses to fire until it is clear: 21 frames with the one
// that set it. A demo skips this and the intro's own test (80:A022).
#define PB_FIRE_HOLD 21
// sub_00EE9B (80:EE9B..EEC6): as the interpreter loads a step's duration
// (80:EC18), a 300-frame step in a versus match of two humans ($0824 = 2,
// $0ABC | $0ABE = 0) gains $80:EEC7[$0A42,Y - 1] -- the player's own
// HANDICAP level 1..5 -- so the warning comes at 300, 270, 210, 140 or
// 60 frames and the auto-fire, whose later steps are untouched, 330
// frames after it. 1P, CHALLENGE and a computer match keep 300.
#define PB_VS_HURRY_LEVELS 5
static const int16_t pb_vs_hurry_adj[PB_VS_HURRY_LEVELS] = { 0, -30, -90, -160, -240 };

// Six neighbours, so at most six orbs can be beside a landing.
#define PB_ORB_QUEUE 6

// A volley of garbage and the carriers bringing it up. Its own type
// because the BOSS ROUND has one too: loc_00A581 arms four bubbles when
// the flap ends, through the same sub_00A8E8 versus fills a field with,
// and boss.c is a module of its own.
//
// A garbage bubble is in the grid from the frame it is chosen (80:A98C)
// -- the next one stacks on it and the deadline counts it -- but does
// not APPEAR there: sub_00DE13 launches a carrier from the bottom of
// the field that rises PB_RAIN_STEP a frame, and sub_00AA16 queues the
// canvas blit behind it. The two are the same bubbles seen twice, but
// the original keeps them in separate tables: the blit queue ($7F:F000,
// a countdown per slot, free the moment it runs out, 80:AA20) and the
// carrier among the 32 objects ($7F:F100 its velocity), which flies on
// whatever becomes of its blit. The original's carriers share the 32
// objects with the fallers; here they have a table of their own, sized
// for the largest volley (PB_VS_ATK_SHOT / 2 = 7 bubbles, the boss's 4)
// with room over -- RAM is all but full.
#define PB_RAIN_CARS 10
typedef struct {
	struct {
		uint16_t t;   // frames until it appears; 0 = slot free
		uint8_t r, c; // the cell it hides until then
	} q[PB_RAIN_SLOTS];
	struct {
		uint16_t v;   // the carrier's velocity; 0 = slot free
		int16_t y;    // the carrier's y, whole pixels
		int8_t dx;    // the wobble 80:DEE7 has accumulated
		uint8_t r, c; // the cell it is on its way to
		uint8_t code; // its colour: the carrier is the ball itself
	} car[PB_RAIN_CARS];
	uint8_t n;    // $0892: garbage bubbles still to land
	uint8_t busy; // $B8: a volley is still arriving
	uint8_t all;  // $0896: a saturated volley, columns in order
	uint8_t cols; // $089A: columns this volley has used
	// The versus attract demo's garbage (sub_0C82E8, 80:A935 and
	// 80:A986): each bubble takes its column, then its colour, from
	// this stream, a nibble a call. NULL outside the demo.
	const uint8_t *demo;
	uint8_t demo_n, demo_i;
} pb_rain_t;

// The pop and drop sweeps: shot states 4 and 6 (80:A750, 80:A7DB). The
// original does NOT clear a matched group in one frame. Each state walks
// the grid index down from 0xDE, skipping unmarked cells inside the
// frame but RETURNING after every marked one -- so a pop of five takes
// five frames, a state 5 in between for the floater search, and then a
// frame per faller. Its own type for the same reason pb_rain_t is: the
// boss round runs these states as well.
typedef struct {
	uint8_t state;  // PB_SWEEP_*
	uint8_t n, i;   // cells recorded, next to take
	uint8_t r, c;   // the one taken this frame
	uint8_t code;   // ...and the colour it was
	uint8_t pop;    // bubbles the pop sweep took
	uint8_t drop;   // ...and the drop sweep
	uint8_t wild;   // JP state 13: the pop sweep is a wild ball's (sub_00A321)
	pb_pos_t cell[PB_ROWS * PB_COLS];
} pb_sweep_t;

// The two bubble animations the round frame steps every frame
// (sub_00FD75, 80:BD2C), before the shot machine.
//  - The LANDING SPARKLE on the bubble that just stuck: armed at the
//    landing (sub_00FD02: frame -1, timer 1), sub_00FD92 counts the
//    timer down and takes the next duration on each expiry, a zero
//    duration or the cell emptying ending it.
//  - The IDLE GLINT: sub_00FDB6 holds one random occupied cell through
//    its frames and picks another (80:FDD7, a step of $0332) whenever
//    the list runs out or the cell is empty; the frames that show draw
//    the cell's ball sprite over its art.
typedef struct {
	uint8_t on, r, c;
	int8_t frame;
	uint8_t timer;
} pb_land_t;

typedef struct {
	uint8_t r, c, frame, timer;
	// PB_GLINT_DIV (a console compromise, 2026-09-07): picks are
	// counted and only one in PB_GLINT_DIV is shown; the picking, and
	// so the RNG, is the original's.
	uint8_t seq, hide;
} pb_glint_t;

typedef struct {
	pb_grid_t grid;
	pb_shot_t shot;
	int aim; // -PB_AIM_MAX .. +PB_AIM_MAX
	uint8_t loaded; // colour in the launcher
	uint8_t next; // colour on deck
	uint8_t over, won;
	uint32_t score;
	uint8_t aim_acc; // $084A: the aim auto-repeat accumulator
	uint8_t aim_side; // $08BE: which side of centre the aim last sat
	uint8_t orb_side; // $0A28: aim_side as the bolt armed (85:E40D..E414)
	uint8_t fire_hold; // $0AEC: frames left before the launcher may fire
	uint8_t defer_over; // CHALLENGE: a loss waits for $0852 == 0 (80:BD5C)
	uint8_t wild_pending; // $0A5E: the next deal is a wild ball (80:A5E1)
	uint8_t wild_land;    // a wild ball landed this frame (80:A1DA)
	uint8_t over_pending; // that loss, decided and waiting
	uint8_t fire_hold_n; // what the intro's end puts there (PB_FIRE_HOLD)
	uint8_t reach_n; // $08B2: reach_mask's colours, for the compress cadence
	uint16_t reach_mask; // $08AE: the last nonempty reach fill (80:A521)
	uint8_t over_scan; // cells left for the end-of-round fade
	uint8_t over_take; // the fade takes the bubble away, it does not grey
	// $08D2, a word: shots until the ceiling drops. The versus demo
	// can start it at 0x9AAC and up (PB_VS_CADENCE_L0).
	uint16_t compress_in;
	// sub_00A426 reaches the countdown past two gates (80:A432,
	// loc_00A43B): `$0A6E - 1` and `$0AAA`. So the ceiling never comes
	// down in ATTRACT DEMO 1 -- the round-1 replay every title timeout
	// plays -- nor in the BOSS round, which is why its cage cannot be
	// pushed onto the deadline row. Demos 2-5 compress normally.
	uint8_t no_compress;
	// The pre-compress tremble (sub_00D2E4, 80:D2E4..D32F): with the
	// countdown under 3 the field rides 2 px high and drops to its
	// place for one frame in every 8 * compress_in. `tremble` is
	// $08A6,Y (0 or 2, the lift in pixels), `tremble_t` the frame
	// counter $08AA,Y and `tremble_warn` the latch $0834,Y that fires
	// the warning sound once a cycle.
	uint8_t tremble;
	uint8_t tremble_warn;
	uint16_t tremble_t;
	// CHALLENGE RECORD and every attract demo: 80:BB36 biases the bubble
	// count by one so the clear sequence never starts on an empty field.
	// CHALLENGE's own deal-in (challenge.c) takes over at the reload; a
	// demo just keeps firing until its stack loses the round.
	uint8_t endless;
	uint16_t events; // PB_EV_* set this frame
	uint16_t idle; // frames the hurry script has counted since its restart
	uint16_t hurry_warn; // this side's warning frame (PB_HURRY_WARN, or less by handicap)
	uint16_t seconds; // $0844: seconds elapsed in this round
	uint32_t clear_bonus; // the time bonus this clear earned, unpaid
	uint8_t sec_frames; // $0842: frames towards the next second
	uint8_t intro; // $098C: frames of round intro still to run
	// Versus mode's attack gauge and the garbage it rains back. The
	// 1P round runs them too -- the original does -- and simply has
	// nothing on the other end to send them to.
	int16_t attack; // $08EA: credit this shot has earned
	uint16_t atk_add; // sub_00ABAD's per-drop credit
	uint16_t atk_sub; // sub_00AB57's debit for a pop
	uint16_t cadence_base; // what sub_00AB0C adds to the popcount
	pb_rain_t rain;

	// The pop and drop sweeps: shot states 4 and 6 (80:A750, 80:A7DB).
	// The original does NOT clear a matched group in one frame. Each
	// state walks the grid index down from 0xDE, skipping unmarked
	// cells inside the frame but RETURNING after every marked one --
	// so a pop of five takes five frames, a state 5 in between for
	// the floater search, and then a frame per faller. Everything
	// after the sweeps (the compress countdown, the clear and the
	// deadline) is the original's state 7 and waits for them.
	//
	// The cells are recorded here in the order the sweep will take
	// them and removed one a frame; PB_EV_POP / PB_EV_DROP now fire
	// once PER BUBBLE, with pb_game_swept() naming which one, so the
	// platform can spawn its burst or its faller where it stood.
	// The orb effect: shot state 14 (80:A3B0) waits on $0A18 while
	// sub_05E58E walks the fired orb's script, one cell every `d`
	// frames, and only then is the colour group counted. A landing
	// can fire more than one orb, so they queue and run in turn.
	uint8_t orb_code;      // $0A18: the effect running, 0 = none
	uint8_t orb_i;         // $0A3C: the next record
	uint8_t orb_t;         // $0A2A: frames until the prepared cell goes
	uint8_t orb_val;       // $0A38: what goes in it, 0xFF = nothing
	uint8_t orb_wash;      // $0A3A: the water's colour, set as it arms
	// $097A..$0988: the census of colours 1..8 over the field's first
	// fourteen rows, taken at the landing (sub_00A302); the water's
	// chooser (sub_05E703) decrements every count in place before it
	// picks. One set for both versus players in the original, one per
	// player here.
	uint16_t colour_count[8];
	uint8_t orb_pr, orb_pc;  // $0A36: the cell it prepared
	uint8_t orb_r, orb_c;    // $0A30/$0A32: the orb's own cell
	uint8_t orb_qn, orb_qi;
	uint8_t orb_qcode[PB_ORB_QUEUE];
	pb_pos_t orb_q[PB_ORB_QUEUE];
	uint8_t orb_sr, orb_sc;  // the cell the shot stuck in
	// ...and the effect's own SPRITE, which is what ENDS it: the
	// script may run out well before sub_05E494 clears $0A18.
	uint8_t orb_fx_i;   // $0A1E: the next frame, or water's length
	uint8_t orb_fx_t;   // $0A20: frames left on the one showing
	uint8_t orb_fx_p;   // $0A22: the frame showing, or water's flip
	uint8_t orb_fx_flip;   // the flip $0A26 carries for water
	int16_t orb_fx_x, orb_fx_y;   // $0A24, in whole pixels
	uint16_t orb_destroyed, orb_washed;   // what this landing took

	pb_sweep_t sweep;

	// The shot states past the landing, one a frame, from the handler
	// table at $80:9FED (numbered as there): 3 counts the group
	// (sub_00A3DB) and starts the sweeps or not; 7 (sub_00A426) is
	// the compress countdown; 8 (sub_00A497) deals a fresh top row a
	// cell a frame -- versus and CHALLENGE only, 80:A46C..A474 skips
	// it in 1P; 9 (sub_00A4F3) is the reach fill, time-sliced; 10
	// (sub_00A53B) banks the attack and, unless a volley is owed,
	// falls straight into the reload sub_00A5E3; 11 (sub_00A5B5) is
	// the volley, reloading after it; 16 (sub_00A6DC) is one frame
	// on the way back to idle. The slot ball is parked at $E600 from
	// the landing (80:A153) until that reload (80:A5EC), which is also
	// where the next colour is dealt (80:A61A) -- from the mask the
	// fill just made, with no step of the word.
	uint8_t post;          // PB_POST_*, 0 = idle
	uint8_t post_n;        // frames or cells left in the state
	uint8_t slot_parked;   // $085E == $E600: no ball in the slot
	uint8_t stuck_r, stuck_c;   // the landing, for state 3
	uint8_t row_deal;      // state 8 runs here (versus / challenge)
	uint8_t row_mask;      // ...dealing from this mask (sub_00DD17)
	// An attract demo's scripted colours (sub_05EE5A -> loc_0C823A):
	// every deal the round makes takes the next one instead, and the
	// last holds once the list is spent. NULL outside a demo.
	const uint8_t *deal_list;
	uint8_t deal_n, deal_i;

	// The two bubble animations (see pb_land_t); the platform draws
	// them from pb_cards.h's tables.
	pb_land_t land;       // $09B8 frame, $09BC timer, $09C8 cell
	pb_glint_t glint;     // $09D4 frame, $09D8 timer, $09E0 cell
} pb_game_t;

// The two animations' own steps, shared with the boss round (which the
// original runs them in as well): sub_00FD02 arms the sparkle at a
// landing; sub_00FD92 / sub_00FDB6 are one frame each; sub_00FD30
// moves both down a row for a compress; and the glint shows its ball
// sprite on (r, c) when pb_glint_show says so -- never while a garbage
// carrier flies, which is `busy` ($09D0).
void pb_land_arm(pb_land_t *l, unsigned r, unsigned c);
void pb_land_step(pb_land_t *l, const pb_grid_t *g);
void pb_glint_step(pb_glint_t *gl, const pb_grid_t *g, pb_rng_t *rng);
int pb_glint_show(const pb_glint_t *gl, const pb_grid_t *g, int busy,
                  unsigned *r, unsigned *c);
void pb_anims_shift(pb_land_t *l, pb_glint_t *gl);

// pb_glint_show for a round.
int pb_game_glint(const pb_game_t *g, unsigned *r, unsigned *c);

#define PB_POST_NONE 0
#define PB_POST_GROUP 3
#define PB_POST_TAIL 7
#define PB_POST_ROW 8
#define PB_POST_REACH 9
#define PB_POST_BANK 10
#define PB_POST_VOLLEY 11
#define PB_POST_EXIT 16

// After the loss fade has greyed the last bubble, sub_00F272 holds the
// screen for sub_00F5F3's 0x3C frames (80:F341..F344) and returns to
// the round exit, which goes to the continue screen by itself (80:BA36).
#define PB_OVER_HOLD 60

// The JP wild ball, dealt by 80:A5E9; nothing else in a field fires this code.
#define PB_CODE_WILD 12

#define PB_SWEEP_NONE 0
#define PB_SWEEP_POP  1   // state 4
#define PB_SWEEP_FIND 2   // state 5: the floater search, one frame
#define PB_SWEEP_DROP 3   // state 6
#define PB_SWEEP_ORB 4   // shot state 14: an orb's effect is running

// What one frame of pb_sweep_step did.
#define PB_SWEPT_NOTHING 0
#define PB_SWEPT_POP 1      // a bubble came away; sw->r/c/code name it
#define PB_SWEPT_DROP 2     // ...and this one fell
#define PB_SWEPT_POP_END 3  // the pop sweep is over, the search is next
#define PB_SWEPT_DONE 4     // both sweeps are over

// One frame of the pop and drop sweeps -- shot states 4, 5 and 6
// (80:A750, 80:A7BF, 80:A7DB). Shared because the BOSS ROUND runs them
// too: a landing there goes to state 3 like any other (loc_00A1A9), and
// nothing in states 4-6 tests $0AAA. The caller keeps the scoring, the
// attack gauge and whatever its own tail is, since those are what
// differ between a round and the fight.
unsigned pb_sweep_step(pb_grid_t *g, pb_sweep_t *sw);

// Non-zero on a frame the sweep took a bubble: sweep_r/sweep_c/sweep_code
// say which, and PB_EV_POP or PB_EV_DROP which kind.
#define pb_game_swept(g) \
	((g)->events & (PB_EV_POP | PB_EV_DROP | PB_EV_FADE_POP))

// Fire the orbs beside (r, c) and arm the first one's script; the
// caller's sweep then walks them. Returns how many fired. Exposed
// because the host tests drive an effect on its own.
int pb_game_orbs(pb_game_t *g, int r, int c);

// One frame of the garbage carriers and the blit queue behind them
// (80:DE90's kind-1 arm and sub_00AA68), and `rain_busy` recomputed.
// Versus only, so pb_vs_frame() runs it where shot state 11 does.
void pb_rain_fly(pb_rain_t *rn);

// Launch one at (r, c): sub_00DE13's own arithmetic, which declines
// the job for a cell already below the launch point (80:DE49) and
// leaves the bubble to appear at once.
void pb_rain_launch(pb_rain_t *rn, int r, int c, uint8_t code);

// sub_00A8E8: one garbage bubble into `g`, from the volley `rn`. Writes
// the cell, launches its carrier, and names it in *out_r / *out_c;
// returns 0 when the column it picked had no room, which costs the
// bubble. The caller re-tests the deadline, which belongs to the field
// rather than to the volley. `no_one` is
// the boss round's $0AAA: 80:A97C..A984 rolls the colour again while
// it comes out 1.
int pb_rain_one(pb_grid_t *g, pb_rain_t *rn, pb_rng_t *rng, int no_one,
                uint8_t *out_r, uint8_t *out_c);

// Start a round on `level` (never NULL: every layout the port plays is
// a ROM record). The compress cadence comes from the field itself plus
// `difficulty` -- $0B3E, which sub_00AB0C adds to the popcount, and
// which the OPTION screen sets to 5 (EASY), 4 (NORMAL) or 2
// (DIFFICULT). The two launcher colours are dealt from `rng` the way
// 80:9E5B..9E76 does it.
void pb_game_init(pb_game_t *g, const pb_grid_t *level, unsigned difficulty,
                  pb_rng_t *rng);

// Give a demo its colour list (sub_0C821C sets $0A7A at round start):
// the two colours pb_game_init dealt are replaced by the list's first
// two, as sub_05EE5A does at 80:9E63/9E72, and the reload takes the
// rest in turn.
void pb_game_demo_colours(pb_game_t *g, const uint8_t *list, unsigned n);

// Advance one frame. `rng` is $0332; the caller steps it once a frame
// for the vblank (85:843E), this steps it where the round's own draws
// do.
void pb_game_frame(pb_game_t *g, unsigned in, pb_rng_t *rng);
// sub_00A302 and sub_05E703, public for the host test.
void pb_game_colour_census(pb_game_t *g);
uint8_t pb_game_water_colour(pb_game_t *g);

// The aim direction as the shot velocity it would fire with (8.8 fixed).
void pb_aim_vector(int aim, int16_t *vx, int16_t *vy);

// One frame of aim input (80:BEC1..BF34), shared by the round and the
// boss fight: *acc is the caller's auto-repeat accumulator, advanced
// here, and the held direction lands on the frames it carries.
void pb_aim_step(int *aim, uint8_t *acc, unsigned in);

// Remember which side of centre the aim sits on ($08BE).
void pb_aim_side(uint8_t *side, int aim);

// The score adders' saturating add (sub_05BC15 and siblings).
uint32_t pb_score_add(uint32_t score, uint32_t award);

// What the original pays for a pop of n, a drop of k, and a field
// cleared after `sec` seconds.
uint32_t pb_score_pop(int n);
uint32_t pb_score_drop(int k);
uint32_t pb_score_time(unsigned sec);

// The game-completion bonus for a difficulty code and a continue count,
// and the tier sub_0C8000 picks it with -- the same index names the
// SPECIAL BONUS panel it puts up (panel 0x0D + tier).
uint32_t pb_score_complete(unsigned difficulty, unsigned continues);
uint32_t pb_score_tier(unsigned tier);
unsigned pb_score_complete_tier(unsigned difficulty, unsigned continues);

// Shots per ceiling drop for the field as it stands (sub_00AB0C), and
// the colour the launcher deals from it (80:DCC6..DD11: the nth set bit
// of the reachable mask, counted from colour 8 down).
unsigned pb_cadence_shots(const pb_grid_t *g);
uint8_t pb_deal_colour(const pb_grid_t *g, uint16_t mix);

// The same two with the pieces versus mode replaces: the constant
// sub_00AB0C adds to the popcount, and a mask standing in for the
// reachable one (sub_00DD17 swaps it while it deals a starting bubble).
// `mix` is pb_rng_mix() of $0332 as the deal finds it -- sub_00DC65
// does not step the word itself; its callers do, or do not.
void pb_game_reach_store(pb_game_t *g);
unsigned pb_cadence_shots_base(const pb_grid_t *g, unsigned base);
uint8_t pb_deal_from_mask(unsigned mask, uint16_t mix);

// Test the deadline row and start the loss fade if it is occupied
// (sub_00C0EA). The round runs it after a shot resolves; versus mode
// also runs it after every garbage bubble lands.
void pb_game_deadline(pb_game_t *g);

// Start the end-of-round fade over the whole field (loc_00F365 sets it
// running for both players once a versus round is decided). The loser's
// bubbles grey; the winner's are taken away one a frame.
void pb_game_fade(pb_game_t *g, int lost);

// Pay the clear bonus into the score. The original does it as the
// SEC/PTS card goes up, PB_CLEAR_BONUS frames into the clear sequence,
// so the round banks it and the caller calls this when the card shows.
void pb_game_pay_bonus(pb_game_t *g);

#endif
