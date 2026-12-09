//
// Puzzle Bobble for the Casio Loopy
//
// The autoplay's round play (AUTOPLAY=1, and the host's autoplay test).
// Not the original's: its own computer player (vsai.c) is a versus
// opponent that misses on purpose and never looks past the colour group,
// and a 1P game it plays loses rounds. This one is the port's, for a
// cartridge that plays the whole 1P game by itself for a capture.
//
// It plays shots out on copies of the round -- the round's own frame
// code, specials, ceiling drops and the boss's volleys included:
//  - every landing the launcher can reach, scored by the field it leaves;
//  - for the best PB_AUTO_SECOND of those, every landing of the ball on
//    deck, scored by the field it leaves less the most the third ball
//    could then take away, colour by colour;
//  - for the best PB_AUTO_TOP of those, the shot exactly as the driver
//    will fire it after 0..PB_AUTO_WAITS-1 frames more of waiting. The
//    deal at the reload reads the word the main loop steps every frame,
//    so the wait chooses the third ball's colour, and the copy says which.
// The search runs in small steps (the _step calls), in whatever time a
// frame has spare. The round is first copied as it will stand `think`
// frames on (the field does not change while nobody fires), every copy
// starts there, and the driver waits out the same frames before it
// steers and fires -- so the shot the copy saw is the shot the round
// gets, frame for frame.
//
// One search, two rounds: pb_auto_* plays rounds 1-99 (pb_game_t) and
// pb_autoboss_* round 100 (pb_boss_t), whose value puts the boss's HP
// first and does not count the cage, which never goes.
//

#ifndef PB_AUTOPLAY_H
#define PB_AUTOPLAY_H

#include "pb.h"
#include "game.h"
#include "boss.h"

#define PB_AUTO_CELLS (PB_ROWS * PB_COLS)
#define PB_AUTO_FIRST 64     // first shots kept (landings x sides)
#define PB_AUTO_CODES 16     // colour codes, for the third ball
// Sized for the console (2026-11-22): every decision now has to be done
// before the hurry-up's warning, and the console has few spare steps a
// frame. The host's `autoplay 3 7` (seven steps a frame) lost 1 round of
// 297 with these; the earlier 2 / 2 / 6 lost 27.
#ifndef PB_AUTO_SECOND
#define PB_AUTO_SECOND 1     // first shots looked at to the second ball
#endif
#ifndef PB_AUTO_TOP
#define PB_AUTO_TOP 1        // ...and of those, tried exactly with the waits
#endif
#ifndef PB_AUTO_WAITS
#define PB_AUTO_WAITS 8
#endif
// 1: the second ball judged on the grid alone (cheap); 0: played out on
// a full copy of the round.
#ifndef PB_AUTO_GRID2
#define PB_AUTO_GRID2 1
#endif

#define PB_AUTO_STRUCT(NAME, G)                                              \
typedef struct {                                                             \
	uint8_t phase; /* PB_AUTO_* */                                       \
	uint8_t sub; /* the step within it */                                \
	uint8_t n1; /* first shots found */                                  \
	uint8_t i1; /* the one under study */                                \
	uint8_t i2; /* ...or, past the first look, its place in list2 */    \
	uint8_t top; /* exact tries: which of the best */                    \
	uint8_t w; /* ...and which wait */                                   \
	uint8_t waited; /* the driver's frames on target */                  \
	uint8_t fire_wait; /* the frames it waits there for this shot */     \
	uint8_t expect; /* the third ball the exact copy dealt */            \
	int8_t probe; /* the next aim to look at */                          \
	int8_t target; /* the aim chosen */                                  \
	uint16_t clock; /* frames since the decision began */                \
	uint16_t think; /* frames the copies start on, as learned */         \
	uint16_t think_now; /* ...and this decision's, held to its deadline */ \
	uint8_t pre; /* begun while the last shot was still playing out */  \
	uint8_t settled; /* the base copy has played that shot out */       \
	uint16_t settle_at; /* ...on this frame of the decision */           \
	uint16_t go_at; /* the frame the driver starts: settle_at + think_now */ \
	uint16_t based; /* frames the base copy has run */                   \
	uint16_t done_at; /* the clock the last search finished on */       \
	int32_t best;                                                        \
	int32_t v2; /* the second ball's field, as its copy settled */      \
	uint32_t spent; /* steps this decision (the host reports it) */     \
	pb_rng_t rbase;                                                      \
	/* The copy under way, a frame a step. */                            \
	uint8_t job_exact, job_fired, job_waited, job_need;                  \
	int8_t job_aim;                                                      \
	uint16_t job_n;                                                      \
	pb_rng_t job_r;                                                      \
	G *job_s;                                                            \
	/* The third ball's scan under way, an aim a step. */               \
	int8_t fu_aim;                                                       \
	uint16_t fu_present;                                                 \
	int32_t fu_gain[PB_AUTO_CODES];                                      \
	uint8_t fu_seen[PB_AUTO_CELLS];                                      \
	pb_grid_t fu_t;                                                      \
	int8_t aim1[PB_AUTO_FIRST];                                          \
	int32_t score1[PB_AUTO_FIRST]; /* the field each leaves */          \
	uint8_t list2[PB_AUTO_SECOND]; /* the best of them, by score1 */    \
	/* For each of those: its best value given the third ball's        \
	   colour, and with any. */                                          \
	int32_t v1[PB_AUTO_SECOND][PB_AUTO_CODES];                           \
	int32_t best1[PB_AUTO_SECOND];                                       \
	uint8_t pick[PB_AUTO_TOP]; /* the best of those (list2 places) */   \
	uint8_t slot[PB_AUTO_CELLS][3]; /* landings and sides listed */     \
	uint8_t tried[PB_AUTO_CELLS];                                        \
	G base; /* the round as the driver will find it */                   \
	G s1;                                                                \
	G s2;                                                                \
} NAME;

PB_AUTO_STRUCT(pb_auto_t, pb_game_t)
PB_AUTO_STRUCT(pb_autoboss_t, pb_boss_t)

#define PB_AUTO_OFF 0
#define PB_AUTO_BASE 1
#define PB_AUTO_LIST 2
#define PB_AUTO_PLY1 3
#define PB_AUTO_PLY2 4
#define PB_AUTO_EXACT 5
#define PB_AUTO_DRIVE 6

#ifdef PB_AUTO_STATS
// APSTATS=1 (Makefile): what the searches did, for the cartridge to log.
// `cuts` is indexed by the phase a search was in when its deadline came
// (PB_AUTO_BASE..PB_AUTO_EXACT); `worst` the most steps one decision took.
typedef struct {
	uint32_t decisions, worst;
	uint32_t cuts[PB_AUTO_DRIVE + 1];
} pb_auto_stats_t;
extern pb_auto_stats_t pb_auto_stats;
#endif

// `think` is the frames a decision is given before the shot is steered.
void pb_auto_reset(pb_auto_t *a, unsigned think);
void pb_autoboss_reset(pb_autoboss_t *a, unsigned think);

// Once a frame, just before the round's frame, with the word as that
// frame will use it: what to press. A search that outruns `think` is
// finished late, and `think` grows.
unsigned pb_auto_frame(pb_auto_t *a, const pb_game_t *g, pb_rng_t rng);
unsigned pb_autoboss_frame(pb_autoboss_t *a, const pb_boss_t *g, pb_rng_t rng);

// One small step of the search; 0 when there is nothing to do.
int pb_auto_step(pb_auto_t *a);
int pb_autoboss_step(pb_autoboss_t *a);

#endif
