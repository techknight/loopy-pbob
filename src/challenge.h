//
// Puzzle Bobble for the Casio Loopy
//
// CHALLENGE RECORD: the endless mode the menu's third entry starts
// (loc_008255: $0A46 = $0A48 = 5, then sub_00B8E9 as for a 1P game).
// Everything here is what the round loop does differently when $0A48
// is set, read off its gates (docs/disasm.md "CHALLENGE RECORD"):
//
// - the field starts as 38 random cells, five rows, dealt by the
//   versus-style loader arm (sub_00D813 -> loc_00D906 -> loc_00D996)
//   with sub_00DD17's mask forced to $FF (80:DD21);
// - a compress deals the vacated top row like versus (80:A46C, state 8,
//   sub_00A497), again from every colour;
// - the compress countdown is the reachable-colour count plus $0A46
//   (80:AB3C..AB56), which sub_05E8E8 sets to 4 at the round's start
//   (85:E8F0), which every 256 popped bubbles steps down toward 1
//   (85:E93D..E954) and every emptied field toward 2 (80:A63F..A64E);
// - popped and dropped bubbles count into the BCD counter $0972
//   (sub_05E8D1, capped at 9999) that the HUD shows and the record
//   keeps, popped ones also into $0A5A and a per-colour table
//   (sub_05E91E);
// - an emptied field (state 12 sees $08A2 at its +1 bias, 80:A631) runs
//   state 15 (sub_00A661): 120 frames of nothing, then 32 cells of
//   rows 0..3 dealt one a frame from the raw RNG (80:A69D), the inset
//   row's eighth cell skipped, then play resumes; the clear sequence
//   never runs because 80:BB36 biases the count so it never reaches 0;
// - the loss is the ordinary one, and the prompt after it is the
//   versus CONTINUE? screen (sub_0FB26C with $B0 = 5: no credit, the
//   600-frame timeout); YES plays again, NO leaves for the intro
//   (80:BA4A..BA5F). The record {$0972, score} is compared and kept
//   at the screen's exit (8F:B245 -> sub_05BAC1, 85:BADF..BB24).
//

#ifndef PB_CHALLENGE_H
#define PB_CHALLENGE_H

#include <stdint.h>
#include "game.h"

// sub_05E8E8: what $0A46 starts at (85:E8F0).
#define PB_CH_CAD_START 4
// 85:E951 / 80:A64B: where the two step-downs stop.
#define PB_CH_CAD_FLOOR_POPS 1
#define PB_CH_CAD_FLOOR_EMPTY 2
// 85:E940: the pop count that steps the cadence.
#define PB_CH_POPS_WRAP 256
// 85:E95A: a colour's count that resets the per-colour table.
#define PB_CH_COLOUR_WRAP 48
// 85:E8D9: the BCD counter's cap.
#define PB_CH_BUBBLES_MAX 9999
// sub_00A661: $0896 steps 2 a frame; below $F0 nothing, at $F0 the card
// layer is scrolled away (sub_00EF5B), from $F2 a cell a frame, out at
// $132.
#define PB_CH_DEAL_WAIT 0xF0
#define PB_CH_DEAL_FIRST 0xF2
#define PB_CH_DEAL_END 0x132
// 80:BC12 / 80:BBA3: the GO card (panel 12) stands for 60 frames.
#define PB_CH_GO_FRAMES 0x3C
// 8C:8081..808A: $0A60 stops at 2, so the third clear's bonus repeats.
#define PB_CH_CLEARS_MAX 2
// The HUD's panels: READY at the intro's card point, GO at its end
// (loc_00EFE8 / sub_00F03B).
#define PB_CH_PANEL_READY 0x0B
#define PB_CH_PANEL_GO 0x0C

// What a frame did, beyond the game's own events.
#define PB_CH_EV_DEAL_START 0x01   // state 15 began (the field is empty)
#define PB_CH_EV_CARD_OFF 0x02     // sub_00EF5B: the panel layer hidden
#define PB_CH_EV_DEAL_CELL 0x04    // a deal-in cell landed this frame
#define PB_CH_EV_DEAL_END 0x08     // state 15 over, play resumes
#define PB_CH_EV_CAD 0x10          // $0A46 changed

typedef struct {
	pb_game_t *g;
	uint16_t bubbles;      // $0972 (BCD there; binary, same cap)
	uint16_t pops;         // $0A5A
	uint8_t cad;           // $0A46
	uint8_t clears;       // $0A60: emptied fields, stopping at 2
	uint8_t bonus;        // the tier of the SPECIAL BONUS on show
	uint8_t colour_pops[8];  // $0A4A..$0A58, colours 1..8
	uint8_t deal;          // state 15 is running
	uint16_t deal_ctr;     // $0896
	uint8_t go;            // $0AEC: frames of the GO card, 0 = none
	uint8_t was_intro;     // the intro was running last frame
	uint8_t cpu;           // $0ABC: the computer has the game
	uint8_t events;        // PB_CH_EV_*
} pb_ch_t;

// Start a game on `g` (its field is dealt here), the RNG stepped as the
// original's deal steps it. `difficulty` is what pb_game_init takes.
void pb_ch_start(pb_ch_t *c, pb_game_t *g, pb_rng_t *rng);

// One frame: the game's own frame with the mode's rules around it.
// `in` is the pad (PB_IN_*); fire is refused while state 15 deals.
void pb_ch_frame(pb_ch_t *c, unsigned in, pb_rng_t *rng);

// The sweeps' counting, one bubble at a time: sub_05E8D1 (the BCD
// counter, popped and dropped alike) and sub_05E91E (a popped bubble
// of `colour`: the per-colour table, $0A5A, and the cadence step at
// 256). pb_ch_frame calls these; the host tests do too.
void pb_ch_note_bubble(pb_ch_t *c);
void pb_ch_note_pop(pb_ch_t *c, unsigned colour);

// sub_05BAC1's CHALLENGE arm (85:BADF..BB24): does {bubbles, score}
// beat the record {rb, rs}? Bubbles first, then the score on a tie;
// equal on both is not a record.
int pb_ch_beats(uint16_t bubbles, uint32_t score, uint16_t rb, uint32_t rs);

#endif
