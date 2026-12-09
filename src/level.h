//
// Puzzle Bobble for the Casio Loopy
//
// Level loading: unpack a nibble-packed ROM-table record into the grid,
// applying the original loader's colour translation.
//

#ifndef PB_LEVEL_H
#define PB_LEVEL_H

#include "pb.h"

// Number of levels available (from the generated table).
int pb_level_count(void);

// Load level `index` (0-based). A ROM code 9 is dealt at load through
// the launcher's own deal (sub_00D8E0: a step of $0332, then
// sub_00DC65) from the record's leading byte, which sub_00D813 has put
// in $08AE as the reach mask (80:D855..D85B) -- so `rng` is $0332.
void pb_level_load(pb_grid_t *g, int index, pb_rng_t *rng);

// The boss round's own record (see level.c).
void pb_level_load_boss(pb_grid_t *g);
// Attract demo 1's own record: sub_00D813 loads record 0 for $0A6E == 1.
void pb_level_load_demo(pb_grid_t *g);

#endif
