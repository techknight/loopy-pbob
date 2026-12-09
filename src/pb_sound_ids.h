//
// Puzzle Bobble for the Casio Loopy
//
// The sound ids the game sends its driver, by name, each with the site
// it was read from (docs/audio.md "The sites"; the ring is sub_05B8BB,
// port 0 = the class, port 2 = the slot, port 3 = the id). Every
// in-game effect goes to slot 9; music to slot 0; the pause to slot 2.
//

#ifndef PB_SOUND_IDS_H
#define PB_SOUND_IDS_H

// Slots (port 2).
#define PB_SLOT_MUSIC 0
#define PB_SLOT_PAUSE 2       // 80:C226 / 80:C253, with bit 7 of the id
#define PB_SLOT_SFX 9

// Classes (port 0).
#define PB_SND_CLASS_PLAY 0x00
#define PB_SND_CLASS_VOL_SFX 0xF3   // 85:BAA4, 8F:C184, 8F:C1D1, 8F:C204
#define PB_SND_CLASS_MASTER 0xF4    // 85:BA64
#define PB_SND_CLASS_SHUTDOWN 0xFF  // 85:FEE3

// Effects (slot 9).
#define PB_SND_FIRE 0x03        // 80:A05C; also the password screen, 8F:B8FB
#define PB_SND_VS_ROUND_END 0x04 // 80:F371
#define PB_SND_BOUNCE 0x05      // 80:A0E0, 80:A117
#define PB_SND_POP 0x06         // 80:A402, then PB_SND_POP_TAIL ten frames on
#define PB_SND_DROP 0x07        // 80:A800, the first faller of a sweep, then PB_SND_DROP_TAIL ten frames on; the sound test's "07 Rakka"
#define PB_SND_VOLLEY_TAIL 0x08 // 80:A5AC, ten frames after the volley's $10; the sound test's "08 Ukiagari"
#define PB_SND_COMPRESS_WARN 0x09 // 80:D314, ten frames on, as the countdown reads under 3: two shots to go, once a cycle (the tremble's first frame); the sound test's "09 Furue"
#define PB_SND_COMPRESS 0x0A    // 80:A45B, the ceiling comes down; the ending, 8F:C1AE; the sound test's "0a Tenjyo rakka"
#define PB_SND_MENU_MOVE 0x0B   // 8F:A75E.., the menus and the password screen
#define PB_SND_POP_TAIL 0x0B    // 80:A406: the same sound, as the pop's tail
#define PB_SND_CONFIRM 0x0C     // 8F:A3A9.., the menus; the title's Start
#define PB_SND_DROP_TAIL 0x0C   // 80:A804
#define PB_SND_ROUND_CARD 0x0F  // 80:BBEE: as the ROUND card goes up ($098C = $78)
#define PB_SND_GO 0x10          // 80:BC05: the intro's end; 80:A5A5 a volley starting
#define PB_SND_LOSE 0x11        // 80:F2F8
#define PB_SND_HURRY 0x12       // 80:EBD9
#define PB_SND_PAUSE 0x14       // 80:C226 ($94 = this | $80), 80:C253
#define PB_SND_ORB_FLAME 0x15   // sub_05E472 -> 85:E483
#define PB_SND_ORB_BOLT 0x16
#define PB_SND_ORB_WATER 0x17
#define PB_SND_ENDING_LOOP 0x19 // 8F:C1E1, on slot 9 under the ending's music
#define PB_SND_BOSS_HOP 0x1A    // 85:F042

// Music (slot 0). $80:C5CF by the mode word: 1P, versus, boss, CHALLENGE.
#define PB_SND_MUSIC_1P 0x20    // 80:BB7C, Y = 0
#define PB_SND_ROUND_CLEAR 0x21 // 80:BC89
#define PB_SND_MUSIC_PASSWORD 0x22 // 8F:B3D5, 8F:B4B0: the password form
#define PB_SND_MUSIC_TITLE 0x23 // 8F:A0ED, as the character cards start
#define PB_SND_MUSIC_CONTINUE 0x24 // 8F:B3ED, 8F:B25F, 8F:E853
#define PB_SND_MUSIC_ENDING 0x25 // 8F:BD5E, 8F:C0CB, 8F:C191
#define PB_SND_MUSIC_VS 0x26    // 80:BB7C Y = 2; 8F:EA61
#define PB_SND_MUSIC_BOSS 0x27  // 80:BB7C Y = 4
#define PB_SND_MUSIC_CHALLENGE 0x28 // 80:BB7C Y = 6
#define PB_SND_STOP 0x00        // (0, 0, 0): 80:81AA, 80:F2E5, 8F:9EF4, ...

// 80:A40C / A5AF / A80A / D317: the follow-up's delay.
#define PB_SND_TAIL_FRAMES 10

#endif
