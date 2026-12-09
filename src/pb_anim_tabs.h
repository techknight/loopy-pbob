//
// Puzzle Bobble for the Casio Loopy
//
// The two bubble animations' timing tables, as the core sees them. The
// tables themselves ($80:FE0B, $80:FE35, $80:FE3D) are extracted into
// pb_cards.h beside the sprites they time; the core is hardware-free
// and must not include that header, so the platform (and the host
// harness) provide these three accessors. A duration of 0 past the end
// is what the original's lists end in, and what the steppers stop on.
//

#ifndef PB_ANIM_TABS_H
#define PB_ANIM_TABS_H

#include <stdint.h>

uint8_t pb_anim_land_dur(unsigned frame);
uint8_t pb_anim_glint_dur(unsigned frame);
int pb_anim_glint_vis(unsigned frame);

#endif
