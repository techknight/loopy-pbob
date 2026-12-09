//
// Puzzle Bobble for the Casio Loopy
//
// The sound command layer (lp_sfx.h). The original's 65816 side keeps an
// eight-entry ring of {port 0, port 2, port 3} triples (sub_05B8BB) and
// its per-frame drain (85:B915..B94C) sends one to the SPC700 through
// $2140/$2142/$2143 with $2141 as the handshake; the driver (docs/audio.md)
// reads port 0 as a class, port 2 as the slot and port 3 as the id. This
// file keeps that ring and that cadence, and where the driver would start
// a sequence it starts the song or effect tools/pb_audio.py made of it.
//
// What the driver does that the synth cannot: play two songs at once (the
// ending layers a loop on slot 9 under its music, 8F:C1E1 -- dropped, and
// declared in docs/assets.md), fade a slot group (8F:C204 fades that
// loop out; the library's fade is a thinning, LPS_MusicFadeOut, used
// when the group holds the song), and the master volume ($F4, a no-op
// here). The pause (slot 2, bit 7) pauses the sequencer and plays the
// pause sound as the effect it converts to.
//

#include <string.h>

#include "lp_platform.h"
#include "lp_sfx.h"

#include "lps.h"
#include "lps_seq.h"
#include "lps_sfx.h"
#include "pb_audio.h"

// The ring: $0502 (port 0), $050A (port 2), $0512 (port 3), $04FA the
// taken flags, $04F6 the write index, $04F8 the read index.
static struct {
	uint8_t p0, slot, id, taken;
} ring[8];
static unsigned ring_w, ring_r;

// $0830 the countdown, $0832 the id, $0B02 the gate.
static unsigned delay_left, delay_id, lose_gate;

static int music_on;
static unsigned music_slot;   // the slot the playing song was started on

void LP_SoundBankInstall(void)
{
	LPS_SfxSetBank(&pb_sfx_bank);
}

void LP_SoundCmd(unsigned port0, unsigned slot, unsigned id)
{
	// 85:B8C5..B8E5.
	if (ring[ring_w].taken)
		return;
	ring[ring_w].p0 = (uint8_t) port0;
	ring[ring_w].slot = (uint8_t) slot;
	ring[ring_w].id = (uint8_t) id;
	ring[ring_w].taken = 1;
	ring_w = (ring_w + 1u) & 7u;
}

void LP_SoundDelay(unsigned id, unsigned frames)
{
	delay_id = id;
	delay_left = frames;
}

void LP_SoundLoseGate(void)
{
	// 80:F2EC: set with the lose sting, so the tail a pop or an orb
	// queued does not follow it.
	lose_gate = 1;
}

int LP_MusicPlaying(void)
{
	return music_on && LPS_MusicPlaying();
}

// A play command as the driver takes it (sub_1476): X = the slot, A =
// the id; ids past the table are ignored, 0 stops the slot.
static void play(unsigned slot, unsigned id)
{
	unsigned kind, idx;

	if (slot >= 11)
		return;
	if (slot == PB_SLOT_PAUSE) {
		// $1476..$1485: bit 7 is the pause flag $C4; the low seven
		// bits play on slot 2 either way.
		LPS_MusicPause((id & 0x80) != 0);
		id &= 0x7F;
	}
	if (id == 0 || id >= PB_SND_IDS) {
		if (id == 0) {
			if (slot < 3) {
				if (slot == PB_SLOT_MUSIC) {
					LPS_MusicStop();
					music_on = 0;
				}
			} else {
				LPS_SfxSilence();
			}
		}
		return;
	}
	kind = pb_snd_kind[id];
	idx = pb_snd_index[id];
	if (kind == PB_SND_SONG) {
		// A song on an effect slot while one plays is the ending's
		// layered loop: the synth has one sequencer.
		if (slot >= 3 && music_on && LPS_MusicPlaying())
			return;
		LPS_MusicPlay(pb_songs[idx]);
		music_on = 1;
		music_slot = slot;
	} else if (kind == PB_SND_SFX) {
		LPS_SfxPlay((uint16_t) idx);
	}
}

static void dispatch(unsigned p0, unsigned slot, unsigned id)
{
	if (p0 < 0xF0) {
		play(slot, id);
		return;
	}
	switch (p0) {
	case PB_SND_CLASS_SHUTDOWN:
		// $1118: everything off.
		LPS_MusicStop();
		LPS_SfxSilence();
		music_on = 0;
		break;
	case 0xF0: case 0xF1: case 0xF2: case 0xF3:
		// The slot group's volume, faded over `slot` ticks to `id`
		// (sub_1439). Group 3 is the effects'; a fade to zero there
		// takes the song with it only when the song is what that
		// group holds (the ending's loop, 8F:C204).
		if (p0 == PB_SND_CLASS_VOL_SFX && id == 0 && music_on
		    && music_slot >= 3 && LPS_MusicPlaying())
			LPS_MusicFadeOut((uint16_t) (slot * 4u));
		break;
	default:
		// $F4..$F7 the master volume, $F8..$FE the debug classes.
		break;
	}
}

void LP_SoundFrame(void)
{
	// sub_05B8ED: the delayed follow-up first.
	if (delay_left) {
		if (--delay_left == 0) {
			if (lose_gate)
				lose_gate = 0;
			else
				LP_SoundCmd(PB_SND_CLASS_PLAY, PB_SLOT_SFX, delay_id);
		}
	}
	// 85:B915..B94C: one entry a frame.
	if (ring[ring_r].taken) {
		unsigned p0 = ring[ring_r].p0, slot = ring[ring_r].slot,
		         id = ring[ring_r].id;

		ring[ring_r].taken = 0;
		ring_r = (ring_r + 1u) & 7u;
		dispatch(p0, slot, id);
	}
}
