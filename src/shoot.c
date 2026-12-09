//
// Puzzle Bobble for the Casio Loopy
//
// The fired bubble: aiming, flight, wall bounce, snap-to-grid.
//
// Coordinates are playfield-local: x spans 0..PB_FIELD_W (the 8-column
// strip), y grows downward with row 0's centres at PB_ROW0_CY. Positions
// are 8.8 fixed point.
//
// The aim -> velocity tables, the landing tables, the row pitch and the
// launcher slot all come from the ROM (pb_physics.h: sub_00A886's position
// table for the pitch, 80:9E79's pair for the slot).
//

#include "pb.h"
#include "shoot.h"

// Cell centre in playfield pixels. sub_00A886 indexes one table for
// both axes and adds half a step on an inset row, so this is the same
// ladder as pb_cell_y with that offset.
int pb_cell_x(const pb_grid_t *g, int r, int c)
{
	return PB_CELL_X0 + c * PB_CELL_PITCH
	       + (PB_ROW_INSET(g, r) ? PB_CELL_INSET : 0);
}

int pb_cell_y(int r)
{
	return PB_ROW0_CY + r * PB_ROW_PITCH;
}

// sub_00A01C (80:A07F..A096): the aim indexes two 8.8 unit-vector
// tables and the shot takes four times each, which sub_00A09F then
// subtracts from the position -- so pb_aim_vx/vy already carry the sign
// this convention wants. Aiming left is the same magnitudes mirrored,
// which is what negating vx gives (the tables are a cosine, symmetric
// about the centre).
//
// There is no centre flat spot and no straight-up drift: at the centre
// index the cosine is exactly zero, so vx is zero. The port used to fire
// steps 1..6 straight up with a -4 bias, which the code does not do.
void pb_shot_fire(const pb_grid_t *g, pb_shot_t *s, int aim,
                  uint8_t colour)
{
	int a = aim < 0 ? -aim : aim;

	if (a > PB_AIM_STEPS)
		a = PB_AIM_STEPS;
	s->x = PB_LAUNCH_CX << 8;
	s->y = PB_LAUNCH_CY << 8;
	s->vx = (int16_t) (aim < 0 ? -pb_aim_vx[a] : pb_aim_vx[a]);
	s->vy = pb_aim_vy[a];
	s->frames = (uint16_t) pb_shot_predict(g, aim, &s->land);
	s->colour = colour;
	s->active = 1;
	s->bounced = 0;
}

// sub_009D98 (80:9DAA..9E00): the aim picks a list of three-byte
// records {probe cell, frames, landing cell}, and the walk stops at the
// first record whose probe cell is occupied -- or at the 0xFF
// terminator, which is the ceiling. That record gives both answers.
// The stagger phase picks between the two sets, as $0856 does.
int pb_shot_predict(const pb_grid_t *g, int aim, pb_pos_t *land)
{
	const uint8_t *rec;
	int i;

	if (aim < -PB_AIM_STEPS)
		aim = -PB_AIM_STEPS;
	if (aim > PB_AIM_STEPS)
		aim = PB_AIM_STEPS;
	rec = pb_traj + pb_traj_off[g->phase & 1][aim + PB_AIM_STEPS];
	for (i = 0; i < PB_TRAJ_AIMS * 4; ++i) {
		unsigned probe = rec[0];
		int r = (int) (probe >> 4), c = (int) ((probe & 0xF) >> 1);

		if (probe == 0xFF)
			break;
		// Above the ceiling the original holds sentinel cells, so
		// the walk stops there; the port carries the same thing as
		// a row count.
		if (r < g->ceil || g->cell[r][c] != PB_EMPTY)
			break;
		rec += 3;
	}
	land->r = (uint8_t) (rec[2] >> 4);
	land->c = (uint8_t) ((rec[2] & 0xF) >> 1);
	// sub_00A01C halves the stored count (80:A072), which the table
	// had already multiplied by four.
	return rec[1] * 2;
}

// The flight: the velocity draws the ball across the field and the two
// walls reflect it (80:A0B0/A0E7, each scoring 50), but what ends the
// shot is the frame count from the table -- 80:A121 decrements it and
// lands the ball the moment it goes negative, straight into the cell
// the prediction chose.
int pb_shot_step(const pb_grid_t *g, pb_shot_t *s, pb_pos_t *stuck)
{
	(void) g;
	if (!s->active)
		return 0;

	s->x += s->vx;
	s->y += s->vy;

	// Wall bounce: pure reflection x' = 2L - x, at 42 px either side of
	// the launcher axis -- the 0x5500 and 0xA900 the original compares
	// against, in its own coordinates.
	if (s->x < (PB_WALL_MIN << 8)) {
		s->x = (PB_WALL_MIN << 8) * 2 - s->x;
		s->vx = (int16_t) -s->vx;
		s->bounced = 1;
	} else if (s->x > (PB_WALL_MAX << 8)) {
		s->x = (PB_WALL_MAX << 8) * 2 - s->x;
		s->vx = (int16_t) -s->vx;
		s->bounced = 1;
	}

	if (s->frames > 0) {
		--s->frames;
		return 0;
	}
	s->active = 0;
	*stuck = s->land;
	return 1;
}
