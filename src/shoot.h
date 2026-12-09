//
// Puzzle Bobble for the Casio Loopy
//
// Fired-bubble interface. Geometry constants are playfield-local pixels,
// worked out from the ROM's own values in pb_physics.h.
//

#ifndef PB_SHOOT_H
#define PB_SHOOT_H

#include <stdint.h>

#include "pb.h"
#include "pb_physics.h"

#define PB_FIELD_W 128     // playfield-local strip width
// Playfield-local x is screen x minus this: the strip is centred on the
// 256 px screen.
#define PB_FIELD_X ((256 - PB_FIELD_W) / 2)

// The grid's geometry is the ROM's (pb_physics.h, from sub_00A886's
// single position table at $80:A862 and the immediates around it):
// both axes step PB_CELL_PITCH, an inset row shifts x by PB_CELL_INSET,
// and the field's own top-left on screen is the BG1 map's field
// interior -- x 80, y 32 (docs/disasm.md "Frame"). A resting ball's art
// is PB_CELL_PITCH wide and drawn from its centre less half of that, so
// the centre of cell (0, 0) sits half a step in from that corner.
#define PB_FIELD_SCREEN_X 80
#define PB_FIELD_SCREEN_Y 32
#define PB_ROW0_CY (PB_FIELD_SCREEN_Y + PB_CELL_PITCH / 2)
#define PB_ROW_PITCH PB_CELL_PITCH
#define PB_CELL_X0 (PB_FIELD_SCREEN_X + PB_CELL_PITCH / 2 - PB_FIELD_X)

// The launcher slot and the flight walls, straight from the ROM: the
// shot starts at ($085A, $085E) and its centre reflects at the two
// values the mover compares against.
#define PB_LAUNCH_CX ((PB_LAUNCH_X >> 8) - PB_FIELD_X)
#define PB_LAUNCH_CY (PB_LAUNCH_Y >> 8)
#define PB_WALL_MIN ((PB_WALL_L >> 8) - PB_FIELD_X)
#define PB_WALL_MAX ((PB_WALL_R >> 8) - PB_FIELD_X)
// The aim's own range, from the code: 80:BAD0 loads $08BA with 0x40 at
// round start and 80:BF60..BF71 clamps it to [0x04, 0x7C], so it is
// sixty single steps either side of straight up. (One step is 1/256 of
// a turn -- the unit-vector tables the fire routine indexes hold 128
// entries over half a turn.)
#define PB_AIM_MAX PB_AIM_STEPS

typedef struct {
	int32_t x, y;      // 8.8 fixed, playfield-local
	int16_t vx, vy;    // 8.8 fixed per frame
	uint8_t colour;
	uint8_t active;
	uint8_t bounced;   // set by a wall reflection; caller clears
	// Where this shot will land and how long it flies, both looked up
	// when it is fired: the original does not test for contact at all
	// (sub_009D98, and sub_00A121's countdown).
	uint16_t frames;
	pb_pos_t land;
} pb_shot_t;

int pb_cell_x(const pb_grid_t *g, int r, int c);
int pb_cell_y(int r);

// Where a shot fired at `aim` into grid `g` would land, and how many
// frames it flies to get there (sub_009D98). Rows above the ceiling
// count as occupied, which is what stops the walk at the top.
int pb_shot_predict(const pb_grid_t *g, int aim, pb_pos_t *land);

// Start a shot at aim step `aim` (negative = left of straight up); the
// landing is resolved here, from the grid as it stands.
void pb_shot_fire(const pb_grid_t *g, pb_shot_t *s, int aim,
                  uint8_t colour);

// Advance one frame. Returns 1 when the shot sticks, with the landing
// cell in *stuck (the caller then calls pb_grid_resolve); 0 while flying.
int pb_shot_step(const pb_grid_t *g, pb_shot_t *s, pb_pos_t *stuck);

#endif
