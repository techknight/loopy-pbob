//
// Puzzle Bobble for the Casio Loopy
//
// The sound command layer: the original's ring to its SPC700 driver
// (sub_05B8BB / sub_05B8ED, docs/audio.md "The port protocol"), with
// the driver's slots and ids on the other end mapped onto the
// driver songs and effects tools/pb_audio.py generates.
//

#ifndef __LP_SFX_H__
#define __LP_SFX_H__

#include "pb_sound_ids.h"

// Install the effect bank and the channel plan's bookkeeping.
void LP_SoundBankInstall(void);

// sub_05B8BB: queue {port 0, port 2 = slot, port 3 = id} in the
// eight-entry ring. Dropped when the ring is full, as the original's is
// (85:B8CB: a set flag means the slot is taken and the command is lost).
void LP_SoundCmd(unsigned port0, unsigned slot, unsigned id);

// 80:A406..A40F and the like: an effect to send `frames` later, unless
// the lose sting's gate ($0B02) swallows it.
void LP_SoundDelay(unsigned id, unsigned frames);
void LP_SoundLoseGate(void);

// sub_05B8ED, once a frame: the delayed follow-up, then one ring entry
// to the driver.
void LP_SoundFrame(void);

// The song the driver is playing, if any (the port's own bookkeeping,
// for the paths that wait on it).
int LP_MusicPlaying(void);

#endif
