//
// Puzzle Bobble for the Casio Loopy
//
// The computer player, ported from the original's own (85:F6A2 and the
// two state machines it drives). docs/vs.md has the trace.
//

#ifndef PB_VSAI_H
#define PB_VSAI_H

#include "pb.h"
#include "game.h"

// Planner states, in the order the original's dispatch table lists them
// ($85:F789, indexed by $0AC0 as a byte offset).
#define PB_AI_SCAN_INIT 0
#define PB_AI_SCAN 1
#define PB_AI_RANK_INIT 2
#define PB_AI_RANK 3
#define PB_AI_CHOOSE 4
#define PB_AI_COMMIT 8
#define PB_AI_DONE 9
// ...and off, which is what firing leaves it as (80:A04D) until the next
// shot is loaded (80:A6EC).
#define PB_AI_OFF 0xFF

// The scan gives up here ($0AC6 against 0x78 at 85:F80B).
#define PB_AI_PROBES 0x78

typedef struct {
	uint8_t plan; // $0AC0
	uint8_t drive; // $0AD6
	uint8_t danger; // $0AC4: the stack has reached row 6
	uint16_t probe; // $0AC6
	uint16_t best; // $0AC8
	uint16_t improve; // $0ACC
	uint16_t nlist; // $0ACE
	int16_t pick; // $0ACA: the aim under consideration
	int16_t target; // $0AD2
	int16_t ready; // $0AD4
	int16_t delay; // $0ADC
	// $7FFC00 and $7FFE00: the aim that reaches each landing cell and
	// that cell's score. Aims are held in the original's encoding,
	// 0x40 for straight up, so an empty slot stays zero. ($7FFF00,
	// the list of cells, only feeds the two-shot pass -- nothing in
	// this build ever enters it.)
	uint8_t seen[PB_ROWS * PB_COLS];
	uint8_t score[PB_ROWS * PB_COLS];
} pb_ai_t;

void pb_ai_reset(pb_ai_t *ai);

// One frame of computer play. `level` is the value from the OPPONENT?
// screen ($0ABC/$0ABE, 1 and up) and `opt` the option word $0B40;
// `rng` is $0332, stepped here where the planner's two rolls step it
// (85:F8DF, 85:FB97). Returns the input bits the original would have
// written into $0828/$082A.
unsigned pb_ai_frame(pb_ai_t *ai, pb_game_t *g, unsigned level,
                     unsigned opt, pb_rng_t *rng);

#endif
