//
// Puzzle Bobble for the Casio Loopy
//
// Sound backend: thin glue over the sound driver in platform/lps.
//
// The driver owns the synth (channel plan, MIDI queue, sequencer, effects);
// this file only brings it up and feeds it time. The clock is ours, not the
// driver's: LP_ClockISR already runs at 500 Hz for input sampling, so the
// driver is configured with use_internal_clock = 0 and LP_SoundTick() hands
// it the elapsed 2 ms from there. (lps_clock.c compiles to nothing in this
// configuration.)
//
// The music and effects are the ROM's own, decoded from the SPC700 driver's
// sequence data at build time into src/pb_audio.h (tools/pb_seq.py,
// tools/pb_audio.py; docs/audio.md) and played through the driver on the
// presets in assets/audio/instruments.toml.
//

#include "lp_platform.h"
#include "lp_clock.h"

#include "lps.h"
#include "pb_audio.h"

static uint8_t sound_up;

void LP_SoundInit(void)
{
	lps_config_t cfg = LPS_CONFIG_DEFAULT;

	// Music on channels 0, 1 and 3 and every effect on channel 2, one
	// at a time -- the original plays every in-game effect on its one
	// slot 9, a new one stopping the last (docs/audio.md "The port").
	cfg.plan = LPS_PLAN_CUSTOM;
	cfg.music_chmask = PB_AUDIO_MUSIC_MASK;
	cfg.sfx_chmask = PB_AUDIO_SFX_MASK;
	cfg.use_internal_clock = 0;

	if (LPS_Init(&cfg) == LPS_OK)
		sound_up = 1;
}

// Called from LP_ClockISR every run, with the 2 ms ticks of time it covers
// (more than one on a console where the BIOS held the interrupt off: the
// sequencer then catches up instead of playing slow). Must stay O(1); the
// library's tick drains at most one MIDI byte and steps the sequencer.
void LP_SoundTick(unsigned ticks)
{
	if (sound_up && ticks)
		LPS_Tick((uint16_t) (ticks * LP_CLOCK_TICK_MS));
}
