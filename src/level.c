//
// Puzzle Bobble for the Casio Loopy
//
// Level loading from the generated table (src/pb_levels.h, produced at
// build time by tools/extract_pb.py from the user's ROM).
//
// sub_00D8E0 is the original's code translator: under 9 stands, 9 rolls
// a colour at load, and 10 and up index a word table (pb_code_xlat,
// emitted from the ROM) -- flame, water, lightning, and the boss cage.
// Orb behaviour (triggers + effect zones): docs/specials.md.
//

#include "pb.h"
#include "game.h"
#include "level.h"

#include "pb_levels.h"

#define ROM_RANDOM 9

int pb_level_count(void)
{
	return PB_LEVEL_COUNT;
}

static uint8_t translate(uint8_t code, unsigned mask, pb_rng_t *rng)
{
	if (code == ROM_RANDOM) {
		// 80:D8E7..D8EB: a step of $0332, then the launcher's deal
		// from $08AE -- which at this point holds the record's own
		// leading byte (80:D855..D85B), the colours this level's
		// random cells may take. (The extractor emits it as
		// pb_level_attr; 0xFF on most levels, 0x72 = colours 2, 3,
		// 4 and 7 on level 5.)
		return pb_deal_from_mask(mask, pb_rng_mix(pb_rng_step(rng)));
	}
	if (code >= PB_CODE_XLAT_FIRST
	    && code < PB_CODE_XLAT_FIRST + PB_CODE_XLAT_N)
		return pb_code_xlat[code - PB_CODE_XLAT_FIRST];
	return code;
}

// Fill a grid from one record's 34 nibble-packed bytes.
static void load_record(pb_grid_t *g, const uint8_t *rec, unsigned mask,
                        pb_rng_t *rng)
{
	int r, c, nib = 0;

	pb_grid_clear(g);
	for (r = 0; r < PB_ROM_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(g, r); ++c, ++nib) {
			uint8_t b = rec[nib >> 1];
			uint8_t code = (nib & 1) ? (b & 0xF)
			                        : (uint8_t) (b >> 4);

			if (code != 0)
				g->cell[r][c] = translate(code, mask, rng);
		}
}

// The boss round's grid. sub_00D813 substitutes record index 1 for the
// round number when $0AAA says this is round 100 (80:D832), and that
// record is the cage.
void pb_level_load_boss(pb_grid_t *g)
{
	// The cage record holds no code 9, so nothing is dealt here.
	pb_rng_t none = 0;

	load_record(g, pb_level_boss, 0xFFu, &none);
}

// Attract demo 1's grid: sub_00D813 multiplies record index 0 when $0A6E
// is 1 (80:D82B..D830), the record at the table base -- a field of its
// own, not round 1's, which is what its recorded inputs were played on.
void pb_level_load_demo(pb_grid_t *g)
{
	pb_rng_t none = 0;

	load_record(g, pb_level_demo, 0xFFu, &none);
}

void pb_level_load(pb_grid_t *g, int index, pb_rng_t *rng)
{
	pb_grid_clear(g);
	if (index < 0 || index >= PB_LEVEL_COUNT)
		return;
	load_record(g, pb_levels[index], pb_level_attr[index], rng);
}
