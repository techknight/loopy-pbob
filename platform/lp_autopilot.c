//
// Puzzle Bobble for the Casio Loopy
//
// Autopilot: a replay script compiled into the cartridge. Driving LoopyMSE from outside is unreliable -- synthesised
// keys land on 27-53% of frames -- so verification builds bypass the pad and
// take input from this script instead. Build with AUTOPILOT=1; such a ROM
// is a test fixture, not a build to ship.
//
// The script is one loop of a level-1 exercise: straight shots to grow a
// chain, angled shots off both walls, and enough total shots to march the
// shots-until-compress counter through a ceiling drop, so a screenshot
// burst shows the field shifted and the stagger phase flipped.
//

#include "loopy.h"

#include "lp_platform.h"

#include "game.h"

#ifdef LP_AUTOPILOT

typedef struct {
	uint16_t frames; // how long to hold this input (game frames)
	uint16_t input; // PB_IN_* bits
} ap_step_t;

static const ap_step_t script[] = {
	{ 60, 0 },                       /* settle */
	{ 1, PB_IN_FIRE }, { 90, 0 },    /* 1: straight up */
	{ 1, PB_IN_FIRE }, { 90, 0 },    /* 2: chain grows */
	{ 40, PB_IN_LEFT },              /* aim well left */
	{ 1, PB_IN_FIRE }, { 110, 0 },   /* 3: off the left wall */
	{ 80, PB_IN_RIGHT },             /* sweep right */
	{ 1, PB_IN_FIRE }, { 110, 0 },   /* 4: off the right wall */
	{ 40, PB_IN_LEFT },              /* back toward centre */
	{ 1, PB_IN_FIRE }, { 90, 0 },    /* 5 */
	{ 1, PB_IN_FIRE }, { 90, 0 },    /* 6 */
	{ 20, PB_IN_RIGHT },
	{ 1, PB_IN_FIRE }, { 90, 0 },    /* 7 */
	{ 1, PB_IN_FIRE }, { 120, 0 },   /* 8: the compress lands here */
	{ 1, PB_IN_FIRE }, { 150, 0 },   /* 9: post-compress state visible */
};

#define SCRIPT_STEPS ((int) (sizeof script / sizeof script[0]))

static int step;
static uint16_t held;
static uint32_t rng = 0x12345678u;

unsigned LP_AutopilotInput(void)
{
	return script[step].input;
}

void LP_AutopilotAdvance(unsigned frames)
{
	while (frames--) {
		if (++held >= script[step].frames) {
			held = 0;
			if (++step >= SCRIPT_STEPS)
				step = 0;
		}
	}
}

// Deterministic entropy for autopilot builds: the colour sequence must be
// identical run to run or the script's shots mean different things each
// time. Plain xorshift.
uint8_t LP_AutopilotEntropy(void)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (uint8_t) rng;
}

#endif
