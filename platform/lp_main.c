//
// Puzzle Bobble for the Casio Loopy
//
// Entry point and the platform boundary.
//
// The hardware-free core (src/) runs the rounds; this file is every
// screen around them -- intro, character cards, title, menu, option,
// password, continue, endings, RESULTS -- and the whole renderer: the
// scenes are composed into the BM0 framebuffer over a cached playfield
// image (docs/perf.md), with BG1 carrying only the field border. Every
// number in here cites the ROM routine it was read from (docs/disasm.md);
// the few deviations and additions are declared in docs/assets.md.
//

#include <string.h>
#if defined(LP_PROFILE) || defined(LP_BLITTEST)
#include <stdio.h>
#endif

#include "loopy.h"

#include "lp_platform.h"
#include "lp_clock.h"
#include "lp_splash.h"
#include "lp_input.h"
#include "lp_video.h"
#include "lp_sfx.h"
#include "lp_save.h"

#include "pb.h"
#include "shoot.h"
#include "game.h"
#include "boss.h"
#include "level.h"
#include "pb_gfx.h"
#include "pb_backdrop.h"
#include "pb_frame.h"
#include "pb_title.h"
#include "pb_menu.h"
#include "pb_demo.h"
#include "pb_howto.h"
#include "pb_cards.h"
#include "pb_intro.h"
#include "pb_opening.h"
#include "challenge.h"
#include "pb_boss.h"
#include "pb_ending.h"
#include "password.h"
#include "vs.h"
#include "vsai.h"
#include "pb_vs.h"
#include "pb_vscard.h"
#include "pb_crew.h"

// The playfield strip is centred: SNES geometry has the 128-px field in
// the middle of the 256-px screen.
#define PF_X ((LP_FB_W - PB_FIELD_W) / 2)

// ...and versus mode moves it, 64 px each way (pb_vs_field_dx, from the
// original's own per-mode base table $80:E3D0). Everything the round
// draws -- the bubbles, the wheel, the ceiling, the crew, the tracer --
// shifts with the field, so one offset covers the lot.
static int pf_dx;
// ...and the pre-compress tremble lifts it (pb_game_t.tremble, the
// original's $08A6 added to the field's OPT words by sub_0083E5): 0 or
// -2, set with pf_dx by LnSelect. Only what the original scrolls with
// the OPT words or offsets by $08A6 takes it: the ceiling, the resting
// bubbles, the landing sparkle and the glint. The shot, the fallers,
// the bursts, the wheel and the crew stay. Makefile TREMBLEFX (ships
// 0, docs/assets.md item 10): every drop is two field rebuilds, and the
// user found it awful on the console; off, the lift is never applied
// and the scene key never carries it.
static int pf_dy;
// Attract demo 1's HOW TO PLAY panel (pb_howto.h; docs/disasm.md "Demo
// 1's HOW TO PLAY panel"): sub_05E970 scrolls every BG 64 px left
// ($0368/$036A/$036C = 0x40), sub_05EAE4 takes 64 off every OAM x, and
// the panel -- a BG3 block, 2bpp on palette 7 -- and its controller
// sprites sit in screen coordinates on the right. The field, the frame
// and the backdrop all move: pf_dx carries the field, BackdropBuild
// bakes the shifted backdrop and frame with the panel's border and
// header on top, and the caption pictures repaint the body in place.
static int ht_on;            // demo 1 is up (StartRound decides)
static unsigned ht_cap;      // $0A74 / 4: the next caption record
static unsigned ht_left;     // $0A76: frames to the next caption
static unsigned ht_fire;     // $0A78: frames the button shows pressed
static int in_attract;       // (defined with the attract code below)
static unsigned at_phase;
static void HtBake(void);
static void HtStart(void);
// The hurry banner's step while one is up (0 otherwise), for the 1P
// launcher strip's key: the banner is drawn under that rectangle before
// the sprite pass and steps every thirty frames, so a copy made with
// one step baked in must not outlive it. Set where the card is decided.
static uint8_t ln_banner_step;

#define BORDER_CELL 2

static pb_game_t game;
static pb_boss_t boss;
static int in_boss;
static unsigned over_hold;   // sub_00F5F3's 0x3C frames after the loss fade

// PAUSE (80:BDFC..BE5C). A Start edge -- $083C, ORed from either pad's
// edge word at 80:BE9C -- toggles $0840; while it is set the round loop
// spins at 80:BDBD..BE5C without running the round: sub_00C218 pauses
// the music (op 2, 0x94) and, on the way back, resumes it (0x14); the
// field's OAM slots are hidden and four PAUSE sprites written
// (sub_00C499 / sub_00C4EB); the BG2 shadow's field columns are saved
// and zeroed (sub_00C26E) and put back on resume (sub_00C3A9). Every
// pad edge meanwhile goes into an eight-word ring (sub_0C8B37, $0AEE..),
// cleared as the pause starts (sub_0C8B13), and the resume compares the
// ring against two sequences (sub_0C8B58 over $8C:8B9B / $8C:8BAB):
// the first toggles the aim tracer $09FC (loc_00BE2F), the second --
// CHALLENGE only -- hands the game to the computer ($0B00 -> $0ABC).
static int paused;               // $0840
static uint8_t pad_block;        // $09FE: no Start read while set
static uint16_t pause_ring[8];   // $0AEE..$0AFC, SNES pad words
static unsigned pause_ring_i;    // $0AFE / 2
static int tracer_on = 1;        // $09FC
static void TracerEnter(int demo);
// Versus mode: two rounds side by side, and the computer that plays one
// of them (docs/vs.md).
static int in_vs;
static pb_vs_t vs;
static pb_ai_t vs_ai[2];
static int vs_end;      // frames since the round was decided
static int vs_two_pads; // 1P VS 2P rather than a computer opponent
// The win markers' shimmer, the original's $0964 / $0968.
static unsigned vs_gem_tick, vs_gem_phase;

// The original's own frame counter, `$081C`. Only the aim tracer reads
// it (sub_009BC5 takes its dither and its march phase from it), and it
// is stepped where the game frame is, NOT where the frame is drawn:
// composing a frame twice must not move it. STRIPTEST=1 is what found
// that, having been red on every frame since the tracer went in.
// The OPTION screen's three settings, held as the words the game
// reads ($0B3E/$0B40/$0B42) rather than the ones the screen edits;
// see OptIndex()/OptCommit() below. Boot defaults are $8F:A83D.
// $0B3E: 5 EASY, 4 NORMAL, 2 DIFFICULT -- sub_00AB0C adds it to the
// reachable-colour count for the compress cadence, and sub_0C8000 picks
// the completion bonus tier from it.
static uint8_t opt_diff = PB_DIFF_DEFAULT;
// $0B40: 0 WEAK, 1 NORMAL, 2 STRONG -- a column of the versus gauge
// tables and a row of the computer's personality table.
static uint8_t opt_cpu = PB_VS_OPT_DEFAULT;
// $0B42: 1, 3, 5, 7 -- the two-human match length.
static uint8_t opt_games = PB_VS_GAMES_DEFAULT;

static unsigned game_frame;
static int boss_end_timer;
static int round_idx;
// The original's $09F8: a run that used a continue forfeits the big
// game-completion bonus. The continue screen's credit spends count, and
// so does a password (which carries the count) and the port's own SRAM
// continue -- a declared addition, docs/assets.md -- the same way.
static unsigned continues;

// Score carries across rounds (the original's behaviour); a loss's retry
// restarts it, like the original's continue.
static uint32_t carry_score;

// SRAM progress: furthest round reached (1-based; 0 = no save) and the
// best final score. Saved on every round clear and game over.
static struct {
	uint32_t hi_score;
	uint8_t best_round;
	uint8_t pad[3];
} progress;

// The versus records RESULTS shows, the best session's rounds won, lost
// and drawn: against the computer ($0B4C/$0B4E/$0B50) and for two humans
// ($0B52/$0B54/$0B56). sub_05BAC1 judges them (VsRecordNote). The save
// block's length changed with them, so a save holding the port's old
// count of matches reads as no record at all.
enum { VSREC_CPU, VSREC_2P };
static pb_vs_rec_t vsrec[2];

// $0B5E, which sub_05BAC1 sets a bit of when a record is beaten. RESULTS
// draws the lines belonging to a bit that is set in palette row 2 --
// red -- instead of row 0, so what changed this session stands out.
// Bit 0 is the 1P pair, 1 the versus-computer trio, 2 the two-human one
// and 3 the challenge record.
#define REC_1P 0x1
#define REC_VSCPU 0x2
#define REC_VS2P 0x4
#define REC_CHALLENGE 0x8
static unsigned rec_new;

// CHALLENGE RECORD (src/challenge.c): the mode runs on the 1P game
// object with the mode's rules around it, and its record -- $0B58 the
// bubble count, $0B5A/$0B5C the score -- lives in its own save block.
static int in_ch;
static pb_ch_t ch;
static struct {
	uint16_t bubbles;
	uint32_t score;
} chrec;

// The records' power-on values (sub_0FB085 from the one-time init at
// 85:8050, the stores at 8F:B0B4..B0F0): 1P ROUND 10 and SCORE 300000,
// the two versus trios zero, CHALLENGE 50 bubbles and 30000. The SNES
// has no battery, so every RESULTS scroll starts from these; the port
// keeps records in SRAM, so they are what an empty save reads as
// (seen by the user on the SNES 2026-09-07: a fresh cartridge's 1P
// stats are not zero).
#define REC_DEFAULT_ROUND 10
#define REC_DEFAULT_SCORE 300000u
#define REC_DEFAULT_CH_BUBBLES 50
#define REC_DEFAULT_CH_SCORE 30000u

static void ProgressLoad(void)
{
	if (!LP_SaveRead(LP_SAVE_OFF_PROGRESS, &progress, sizeof progress)
	    || (progress.hi_score == 0 && progress.best_round == 0)) {
		progress.hi_score = REC_DEFAULT_SCORE;
		progress.best_round = REC_DEFAULT_ROUND;
	}
	if (!LP_SaveRead(LP_SAVE_OFF_VSTALLY, vsrec, sizeof vsrec))
		memset(vsrec, 0, sizeof vsrec);
	if (!LP_SaveRead(LP_SAVE_OFF_CHALLENGE, &chrec, sizeof chrec)
	    || (chrec.bubbles == 0 && chrec.score == 0)) {
		chrec.bubbles = REC_DEFAULT_CH_BUBBLES;
		chrec.score = REC_DEFAULT_CH_SCORE;
	}
}

// sub_05BAC1's CHALLENGE arm, run as the CONTINUE? screen is left
// (8F:B245): the count first, the score on a tie, and bit 3 of $0B5E
// marks the record new for RESULTS.
static void ChallengeRecordNote(void)
{
	if (pb_ch_beats(ch.bubbles, game.score, chrec.bubbles, chrec.score)) {
		chrec.bubbles = ch.bubbles;
		chrec.score = game.score;
		rec_new |= REC_CHALLENGE;
		LP_SaveWrite(LP_SAVE_OFF_CHALLENGE, &chrec, sizeof chrec);
	}
}

// sub_05BAC1's 1P arm (85:BB27..BB5C), run as the continue screen is
// left and after the ending: the SCORE is the record -- compared high
// word then low against $0B4A/$0B48 -- and when it is beaten the
// round $0992 is stored beside it ($0B46) and bit 0 of $0B5E set. So
// "ROUND" on RESULTS is the round the record score was made on, not
// the furthest round reached; the port had kept the two apart and
// noted them on every clear (corrected 2026-09-07 with the defaults).
static void ProgressNote(void)
{
	if (game.score <= progress.hi_score)
		return;
	progress.hi_score = game.score;
	progress.best_round = (uint8_t) (round_idx + 1);
	rec_new |= REC_1P;
	LP_SaveWrite(LP_SAVE_OFF_PROGRESS, &progress, sizeof progress);
}

static void BackdropBuild(void);
static unsigned BdFlags(void);
static void BdAnimReset(void);
static int BdScrolls(void);
static void FramePillars(uint8_t *dst, unsigned theme);
static void FrameDraw(uint8_t *dst, unsigned theme);
static void LnReset(void);
static void CrewPalette(int who);
// The playfield cache (see DrawGame): dropped by anything that writes
// backdrop_img without re-declaring it.
static void SceneCacheDrop(void);

#ifdef LP_AUTOPILOT
unsigned LP_AutopilotInput(void);
void LP_AutopilotAdvance(unsigned frames);
uint8_t LP_AutopilotEntropy(void);
#define ENTROPY() LP_AutopilotEntropy()
#else
#define ENTROPY() LP_Entropy()
#endif

// $0332 (pb.h): stepped once a frame here for the vblank step at
// 85:843E, and by the draws in the core. Zero at power-on, as the
// WRAM clear leaves it.
static pb_rng_t rng;
#ifdef LP_REPLAY
// A planned round as the pad would play it: see the Makefile's REPLAY.
#include "pb_replay.h"
static unsigned rp_step, rp_left, rp_next = 2;
static uint16_t rp_held, rp_prev;
static uint8_t rp_on;
static uint16_t ReplayPad(void);
#endif

static void StartRound(void)
{
	static pb_grid_t level;

	// sub_05E970 at the round start (80:BB26): demo 1, and demo 1
	// alone, gets the panel.
	ht_on = in_attract && at_phase == 0;
	// ...and its own field: sub_00D813 loads record 0 for $0A6E == 1
	// (80:D82B..D83F), not round 1's. The port had replayed the demo's
	// inputs on round 1, where they match nothing.
	if (ht_on)
		pb_level_load_demo(&level);
	else
		pb_level_load(&level, round_idx, &rng);
	pb_game_init(&game, &level, opt_diff, &rng);
	game.score = carry_score;
#ifdef LP_TREMBLE_TEST
	// TREMBLE=1: three shots to the compress, so the first landing
	// starts the tremble.
	game.compress_in = 3;
#endif
	LnReset();
	if (!in_boss)
		BackdropBuild();   // rebakes only on a theme change
	if (ht_on)
		HtStart();
	BdAnimReset();             // 80:CA3B..CA4A, with the loader
	// 80:B936: the module's entry sets $09FE, so no pause before
	// the first card scrolls away. A later round already carries
	// it from the clear banner (80:F060); setting it again is
	// the same value.
	pad_block = 1;
}


// The extracted ball art: 4 full 16-colour palette rows at framebuffer
// palette entries 0x10 + row*16.
#define BALL_PAL_BASE 0x10

// HUD glyph palette row at 0xF0..0xFF, above the frame's CGRAM rows
// 0-3 at 0x8C..0xCB (the backdrop themes need up to 7 groups at
// 0x70..0x8B).
#define HUD_PAL_BASE 0xF0
// The grey row the field fades to on a loss ($80:F252).
#define OVER_PAL_BASE 0xD0
// The versus attack gauge's own CGRAM row, SNES 112-127 ($83:EB9E,
// loaded by sub_00C139) at 0xE0 + (index - PB_VSG_PAL_FIRST).
#define VSG_PAL_BASE 0xE0
// The BG1 frame + launcher wheel: SNES CGRAM rows 0-3 at 0x8C + index.
#define FRAME_PAL_BASE 0x8C
// The card/panel and font palette (2bpp group 7 in the original), four
// entries, in the gap above the frame's four rows.
#define CARD_PAL_BASE 0xCC
// The flame orb's own OBJ row 7 (CGRAM 15). It is the one palette in
// the game with nowhere to live: rows 0x10..0x8B are the balls and the
// backdrop and 0x8C..0xCB the frame. Its art reaches ten colours
// (PB_OFX_FLAME_COLS, checked at extract time), so it takes the ten
// entries the card palette vacated -- 0x05..0x0E, with 0x0F still the
// aim dot. The bolt and the water need nothing: they are drawn on ball
// rows 1 and 2.
#define OFX_PAL_BASE 0x04

// Which of the three orb sounds an effect wants. The original queues
// 0x15, 0x16 or 0x17 (sub_05E472); the gestures behind these are the
// port's own, as every effect in lp_sfx.c is.
static unsigned OrbSfx(uint8_t code)
{
	if (code == 10)
		return PB_SND_ORB_BOLT;
	if (code == 11)
		return PB_SND_ORB_WATER;
	return PB_SND_ORB_FLAME;
}

static void BakeCellTo(uint8_t *dst, int stride, int rows,
                       const uint8_t cell[32], int x, int y, unsigned pal,
                       int hf, int vf, uint8_t fill);
// The mask-sprite painters (pass 33), which BLITTEST runs early.
LP_RAMFUNC static void DrawCellM(const uint8_t cell[32], int x, int y,
                                 unsigned pal, int hf, int vf, uint32_t key);
LP_RAMFUNC static void DrawQuadM(const uint8_t (*cells)[32], int x, int y,
                                 unsigned pal, int hf, int vf, uint32_t key);

// ---------------------------------------------------------------------
// Run sprites (pass 18).
//
// On the console every draw is per-pixel work at roughly a microsecond
// a pixel, whichever primitive does it, and the launcher's aiming
// frames redraw the wheel, Bub's crank pose and the two balls on every
// one of them: about 8 ms, which with the rest of the frame is two
// display fields. A rectangle strip cannot help there (the pixels DO
// change, and its miss costs the same draw plus a copy), and neither
// can a masked copy over the bounding box, which is mostly transparent.
// What helps is a copy that touches only the pixels a sprite has:
// each pose, ball and wheel position is composed ONCE into a scratch
// canvas and kept as horizontal runs of its own pixels, and drawing it
// again is a memcpy per run. The pixel is never index 0 (every palette
// base here is above 0), so 0 in the canvas is "not drawn".
//
// The arena is flushed whole when it fills; the working set (a crew's
// poses, the eight crank poses, the hatch, the balls, the wheel's
// tiles) is a dozen KB, so that is rare.
#define RS_CW 64
#define RS_CH 64
// Two halves of 24 KB (pass 32). The arena used to be one 48 KB space
// of at most 192 entries that was emptied whole when either ran out,
// and 192 was fewer than the sprites a round keeps live once the
// resting bubbles joined (pass 30): eight ball arts by grey by four
// alignments, the crew's poses, the wheel's tiles, the balls in
// flight. So it emptied itself again and again, and every sprite
// recomposed over the frames after -- the fourteen wheel tiles in one
// frame (LoopyMSE's own heavy frames: 8 ms of tile draw; the console's
// heavy frames: 2 ms of wheel with the faces hitting), the crew and
// the balls in others -- and a big drop, with its fallers, thrashed
// it every frame. Now the space is two halves filled in turn: when
// the current half or the index is full the OTHER half is emptied and
// becomes current, so the newest half of everything always survives,
// and the index holds 512. The 1P loop's live set is 17 KB in 104
// entries (PROFT=7 U/C under LoopyMSE), versus about twice that, and
// mask sprites (pass 33) are about twice the bytes of run sprites; 40
// KB a half is what the release build's RAM allows (504 KB) once the
// 1P wheel's faces (pass 31) gave theirs back.
#define RS_HALF (40 * 1024)
#define RS_ARENA (2 * RS_HALF)
#define RS_MAX 512
#define RS_HASH 1024
typedef struct { uint8_t y, x, len; } rs_run_t;
// kind: RS_KIND_RUN (runs, nrun of them) or RS_KIND_MASK (mask rows,
// nrun = h of them; pass 33).
typedef struct {
	uint32_t key;
	uint16_t nrun, npx;
	uint8_t w, h, kind, pad;
} rs_hdr_t;
#define RS_KIND_RUN 0
#define RS_KIND_MASK 1
// A mask sprite's row: the first longword column that holds anything,
// how many follow, then that many pairs of {value, keep}: the value
// has the pixels (0 where transparent) and keep has 0xFF in the
// transparent bytes, so a draw is d = (d & keep) | value per longword.
typedef struct { uint8_t x0, n, pad[2]; } rs_mrow_t;
static uint8_t rs_arena[RS_ARENA] __attribute__((aligned(4)));
static unsigned rs_used, rs_count, rs_half;   // rs_used: in the current half
static unsigned rs_turns;                     // halves emptied so far
static rs_hdr_t *rs_index[RS_MAX];
static uint8_t rs_canvas[RS_CW * RS_CH] __attribute__((aligned(4)));
// While set, RsDraw leaves the touch to its caller (pass 36): a wheel
// of fourteen tiles or a burst of four quads declares its box once.
static int rs_no_touch;
#ifdef LP_PROFILE
static unsigned prof_rs_built;
#endif

// The lookup is a small open-addressed hash (entry index + 1, 0 =
// empty): the wheel alone looks fourteen sprites up a frame, and a
// scan of the index was a third of what the copies cost.
static uint16_t rs_hash[RS_HASH];

static unsigned RsSlot(uint32_t key)
{
	return (unsigned) (key ^ (key >> 7) ^ (key >> 13) ^ (key >> 21))
	       & (RS_HASH - 1u);
}

LP_RAMFUNC static rs_hdr_t *RsFind(uint32_t key)
{
	unsigned h = RsSlot(key);

	while (rs_hash[h]) {
		rs_hdr_t *s = rs_index[rs_hash[h] - 1u];

		if (s->key == key)
			return s;
		h = (h + 1u) & (RS_HASH - 1u);
	}
	return NULL;
}

static void RsHashAdd(unsigned idx)
{
	unsigned h = RsSlot(rs_index[idx]->key);

	while (rs_hash[h])
		h = (h + 1u) & (RS_HASH - 1u);
	rs_hash[h] = (uint16_t) (idx + 1u);
}

// The other half becomes current: every entry it held (the older
// ones) leaves the index, which is compacted and rehashed.
static void RsTurn(void)
{
	unsigned i, n = 0;
	const uint8_t *lo, *hi;

	rs_half ^= 1u;
	rs_used = 0;
	++rs_turns;
	lo = rs_arena + rs_half * RS_HALF;
	hi = lo + RS_HALF;
	for (i = 0; i < rs_count; ++i) {
		const uint8_t *p = (const uint8_t *) rs_index[i];

		if (p < lo || p >= hi)
			rs_index[n++] = rs_index[i];
	}
	rs_count = n;
	memset(rs_hash, 0, sizeof rs_hash);
	for (i = 0; i < n; ++i)
		RsHashAdd(i);
}

// The canvas is kept clean by RsEnd (it clears what it scanned), so
// there is nothing to do before composing. It used to clear all 4 KB
// here, fourteen times a wheel.
static void RsCanvasClear(unsigned w, unsigned h)
{
	unsigned y;

	if (w > RS_CW)
		w = RS_CW;
	if (h > RS_CH)
		h = RS_CH;
	for (y = 0; y < h; ++y)
		memset(rs_canvas + y * RS_CW, 0, w);
}

static void RsBegin(void)
{
}

// Keep what the canvas holds inside w x h under `key`. NULL when it
// cannot be kept (a sprite larger than the arena), and the caller
// draws it the plain way.
static rs_hdr_t *RsEnd(uint32_t key, unsigned w, unsigned h)
{
	unsigned y, x, nrun = 0, npx = 0, need, roff, poff;
	rs_hdr_t *s;
	rs_run_t *r;
	uint8_t *p;

	for (y = 0; y < h; ++y) {
		const uint8_t *row = rs_canvas + y * RS_CW;

		for (x = 0; x < w;) {
			if (!row[x]) {
				++x;
				continue;
			}
			++nrun;
			while (x < w && row[x]) {
				++x;
				++npx;
			}
		}
	}
	roff = sizeof(rs_hdr_t);
	poff = roff + ((nrun * sizeof(rs_run_t) + 3u) & ~3u);
	// Each run's pixels start at an offset congruent to its x mod 4
	// (up to three bytes of padding a run), so that a draw at a
	// 4-aligned origin finds source and destination equally aligned
	// and moves the middle a longword at a time (RsDraw).
	need = poff + npx + nrun * 3u + 4u;
	if (need > RS_HALF) {
		RsCanvasClear(w, h);
		return NULL;
	}
	// At most two turns: the second empties the half just filled.
	while (rs_count == RS_MAX || rs_used + need > RS_HALF)
		RsTurn();
	s = (rs_hdr_t *) (rs_arena + rs_half * RS_HALF + rs_used);
	s->key = key;
	s->nrun = (uint16_t) nrun;
	s->npx = (uint16_t) npx;
	s->w = (uint8_t) w;
	s->h = (uint8_t) h;
	s->kind = RS_KIND_RUN;
	s->pad = 0;
	r = (rs_run_t *) ((uint8_t *) s + roff);
	p = (uint8_t *) s + poff;
	for (y = 0; y < h; ++y) {
		const uint8_t *row = rs_canvas + y * RS_CW;

		for (x = 0; x < w;) {
			unsigned x0 = x;

			if (!row[x]) {
				++x;
				continue;
			}
			while (((unsigned) (p - rs_arena) & 3u) != (x0 & 3u))
				++p;
			while (x < w && row[x])
				*p++ = row[x++];
			r->y = (uint8_t) y;
			r->x = (uint8_t) x0;
			r->len = (uint8_t) (x - x0);
			++r;
		}
	}
	rs_index[rs_count] = s;
	RsHashAdd(rs_count);
	++rs_count;
	rs_used = (unsigned) (p - (rs_arena + rs_half * RS_HALF));
	rs_used = (rs_used + 3u) & ~3u;
	RsCanvasClear(w, h);
#ifdef LP_PROFILE
	++prof_rs_built;
#endif
	return s;
}

// Keep the canvas as a MASK sprite (pass 33). A run sprite costs the
// console about ten microseconds of bookkeeping per run however short
// the run, so art made of one- and two-pixel runs -- the wheel's
// spokes, the pop bursts -- cost as much as painting it a pixel at a
// time. A mask sprite costs per aligned longword instead: each row
// keeps only the longwords that hold anything, and each of those is a
// {value, keep} pair, so the draw is a load, an and, an or and a store
// per four pixels whatever the shape. Twice the bytes of a run sprite;
// the arena grew for it. Alignment is in the key as for runs: the
// canvas is composed at x mod 4 and drawn at x rounded down.
static rs_hdr_t *RsEndM(uint32_t key, unsigned w, unsigned h)
{
	unsigned y, nlw = (w + 3u) >> 2, need = sizeof(rs_hdr_t);
	rs_hdr_t *s;
	uint8_t *p;

	if (w > RS_CW || h > RS_CH) {
		RsCanvasClear(w, h);
		return NULL;
	}
	for (y = 0; y < h; ++y) {
		const uint32_t *row = (const uint32_t *) (rs_canvas + y * RS_CW);
		unsigned a = 0, b = nlw;

		while (a < b && !row[a])
			++a;
		while (b > a && !row[b - 1u])
			--b;
		need += sizeof(rs_mrow_t) + (b - a) * 8u;
	}
	if (need > RS_HALF) {
		RsCanvasClear(w, h);
		return NULL;
	}
	while (rs_count == RS_MAX || rs_used + need > RS_HALF)
		RsTurn();
	s = (rs_hdr_t *) (rs_arena + rs_half * RS_HALF + rs_used);
	s->key = key;
	s->nrun = (uint16_t) h;
	s->npx = 0;
	s->w = (uint8_t) w;
	s->h = (uint8_t) h;
	s->kind = RS_KIND_MASK;
	s->pad = 0;
	p = (uint8_t *) s + sizeof(rs_hdr_t);
	for (y = 0; y < h; ++y) {
		const uint32_t *row = (const uint32_t *) (rs_canvas + y * RS_CW);
		rs_mrow_t *mr = (rs_mrow_t *) p;
		uint32_t *q = (uint32_t *) (p + sizeof *mr);
		unsigned a = 0, b = nlw, i;

		while (a < b && !row[a])
			++a;
		while (b > a && !row[b - 1u])
			--b;
		mr->x0 = (uint8_t) a;
		mr->n = (uint8_t) (b - a);
		mr->pad[0] = mr->pad[1] = 0;
		for (i = a; i < b; ++i) {
			uint32_t v = row[i], keep = 0;

			if (!(v & 0xFF000000u))
				keep |= 0xFF000000u;
			if (!(v & 0x00FF0000u))
				keep |= 0x00FF0000u;
			if (!(v & 0x0000FF00u))
				keep |= 0x0000FF00u;
			if (!(v & 0x000000FFu))
				keep |= 0x000000FFu;
			*q++ = v;
			*q++ = keep;
		}
		p = (uint8_t *) q;
	}
	rs_index[rs_count] = s;
	RsHashAdd(rs_count);
	++rs_count;
	rs_used = (unsigned) (p - (rs_arena + rs_half * RS_HALF));
	rs_used = (rs_used + 3u) & ~3u;
	RsCanvasClear(w, h);
#ifdef LP_PROFILE
	++prof_rs_built;
#endif
	return s;
}

// Draw a mask sprite at a 4-aligned x. Rows off the top or bottom and
// longword columns off either side are skipped whole; x is a multiple
// of four and so is the width of the screen, so no longword straddles
// an edge.
LP_RAMFUNC static void RsDrawM(const rs_hdr_t *s, int x, int y)
{
	const uint8_t *p = (const uint8_t *) s + sizeof(rs_hdr_t);
	uint8_t *fb = LP_Fb();
	unsigned r, h = s->nrun;
	int lx = x / 4;

	for (r = 0; r < h; ++r) {
		const rs_mrow_t *mr = (const rs_mrow_t *) p;
		const uint32_t *q = (const uint32_t *) (p + sizeof *mr);
		int yy = y + (int) r, c0 = lx + (int) mr->x0;
		int c1 = c0 + (int) mr->n, c;
		uint32_t *d;

		p = (const uint8_t *) (q + 2u * mr->n);
		if (yy < 0 || yy >= LP_FB_H)
			continue;
		if (c0 < 0) {
			q += 2 * (unsigned) (-c0);
			c0 = 0;
		}
		if (c1 > LP_FB_W / 4)
			c1 = LP_FB_W / 4;
		d = (uint32_t *) (fb + yy * LP_FB_W) + c0;
		for (c = c0; c < c1; ++c) {
			*d = (*d & q[1]) | q[0];
			++d;
			q += 2;
		}
	}
	if (!rs_no_touch)
		LP_FbTouch(x, y, s->w, s->h);
}

// One run: head bytes to a longword boundary, longwords, tail bytes
// when source and destination are equally aligned (they are whenever
// the sprite's origin is a multiple of four, which the launcher's
// anchors are), a byte at a time otherwise. Not memcpy: for the eight-
// byte rows of a tile the call alone cost more than the bytes.
LP_ONCHIP static void RsCopy(uint8_t *d, const uint8_t *src, unsigned n)
{
	// Grouped loads then stores, which pay only from here (pass 38): the arena
	// and the frame
	// are different DRAM rows.
	LP_CopyEq(d, src, n);
}

LP_RAMFUNC static void RsDraw(const rs_hdr_t *s, int x, int y)
{
	const rs_run_t *r = (const rs_run_t *) ((const uint8_t *) s
	                                        + sizeof(rs_hdr_t));
	const uint8_t *p = (const uint8_t *) r
	    + ((s->nrun * sizeof(rs_run_t) + 3u) & ~3u);
	uint8_t *fb = LP_Fb();
	unsigned i;

	if (s->kind == RS_KIND_MASK) {
		RsDrawM(s, x, y);
		return;
	}
	for (i = 0; i < s->nrun; ++i) {
		int yy = y + r[i].y, xx = x + r[i].x, len = r[i].len;
		const uint8_t *src;

		// The same padding RsEnd applied: to x mod 4.
		while (((unsigned) (p - rs_arena) & 3u) != (r[i].x & 3u))
			++p;
		src = p;
		p += len;
		if (yy < 0 || yy >= LP_FB_H || xx < 0 || xx + len > LP_FB_W)
			continue;
		RsCopy(fb + yy * LP_FB_W + xx, src, (unsigned) len);
	}
	if (!rs_no_touch)
		LP_FbTouch(x, y, s->w, s->h);
}

// Key layout: type in the top nibble, then whatever names the picture,
// and in the low two bits the ALIGNMENT the sprite is drawn at (x mod
// 4): the runs are laid out so that source and destination agree,
// and RsCopy moves longwords only when they do -- so a sprite that
// lands at four alignments is four entries, and one that lands at
// one is one.
#define RS_KEY(type, a, b, who, mirror, align) \
	(((uint32_t) (type) << 28) | ((uint32_t) (a) << 20) \
	 | ((uint32_t) (b) << 8) | ((uint32_t) (who) << 3) \
	 | ((uint32_t) (mirror) << 2) | ((uint32_t) (align) & 3u))
enum { RS_CREW_A = 1, RS_CREW_B, RS_CREW_EXTRA, RS_HATCH, RS_BALL,
       RS_WHEEL, RS_CANVAS, RS_FX, RS_FXPOP, RS_BOSS, RS_RING, RS_ED };
// The ending's art (pass 52): which scene's table, the picture's index
// in it (14 bits), its palette row, whether it is a 16x16, its flips.
#define RS_ED_KEY(scene, n, pal, flip, big)                              \
	(((uint32_t) RS_ED << 28) | ((uint32_t) (scene) << 24)           \
	 | ((uint32_t) (n) << 10) | ((uint32_t) ((pal) & 7u) << 7)        \
	 | ((uint32_t) (big) << 6) | ((uint32_t) ((flip) & 3u) << 4))

static unsigned PalBase(uint8_t code)
{
	return BALL_PAL_BASE + (unsigned) pb_code_pal[code & 0xF] * 16;
}

LP_RAMFUNC static void DrawBall(uint8_t code, int x, int y)
{
	static const uint8_t qx[4] = { 0, 8, 0, 8 };
	static const uint8_t qy[4] = { 0, 0, 8, 8 };
	const uint8_t (*cells)[32];
	unsigned pal, q, al;
	rs_hdr_t *s;

	if (code >= 9 && code <= 11) {
		// Special orbs carry their own art and palette row.
		cells = pb_orb_cells[code - 9];
		pal = BALL_PAL_BASE + pb_orb_pal[code - 9] * 16u;
#if PB_ROM_JP
	} else if (code == PB_CODE_WILD) {
		cells = pb_wild_cells;
		pal = PalBase(code);
#endif
	} else {
		cells = pb_ball_cells[pb_code_art[code & 0xF]];
		pal = PalBase(code);
	}
	// A run sprite per ball colour: LP_FbCells16 is the same four
	// quads, the same transparency and the same clipping, a pixel at
	// a time; this is a memcpy a row.
	al = (unsigned) x & 3u;
	s = RsFind(RS_KEY(RS_BALL, code, 0, 0, 0, al));
	if (!s) {
		RsBegin();
		for (q = 0; q < 4; ++q)
			BakeCellTo(rs_canvas, RS_CW, RS_CH, cells[q],
			           (int) al + qx[q], qy[q], pal, 0, 0, 0);
		s = RsEnd(RS_KEY(RS_BALL, code, 0, 0, 0, al), 16 + al, 16);
		if (!s) {
			LP_FbCells16(cells, x, y, pal);
			return;
		}
	}
	RsDraw(s, x - (int) al, y);
}

// A resting bubble. The original never draws these as sprites: it
// blits them into its BG char canvas from a separate 8bpp source
// (docs/gfx.md "Ball art"), which shares the sprite's silhouette but
// not its shading. Bytes are ball-palette offsets, 0 = clear.
// A clip window over the two field painters, so a patch of the cached
// field can repaint a rectangle of it without touching a pixel outside.
// Full screen except while ScenePatch() is running; see there for why
// clipping is what makes the patch equal a rebuild inside the rectangle
// and a no-op outside it.
static int clip_x0, clip_y0;
static int clip_x1 = LP_FB_W, clip_y1 = LP_FB_H;

static void ClipSet(int x0, int y0, int x1, int y1)
{
	clip_x0 = x0;
	clip_y0 = y0;
	clip_x1 = x1;
	clip_y1 = y1;
}

static void ClipReset(void)
{
	ClipSet(0, 0, LP_FB_W, LP_FB_H);
}

// The window is the whole screen (a rebuild, or no patch running).
static int ClipFull(void)
{
	return clip_x0 <= 0 && clip_y0 <= 0 && clip_x1 >= LP_FB_W
	       && clip_y1 >= LP_FB_H;
}

// Does [x0, x1) x [y0, y1) reach into the window?
static int ClipHits(int x0, int y0, int x1, int y1)
{
	return x0 < clip_x1 && x1 > clip_x0 && y0 < clip_y1 && y1 > clip_y0;
}

// RsDraw inside the field painters' clip window: each run cut to
// [clip_x0, clip_x1) and rows to [clip_y0, clip_y1), so a patch of the
// cached field repaints its rectangle and nothing outside it (pass 30).
LP_RAMFUNC static void RsDrawClip(const rs_hdr_t *s, int x, int y)
{
	const rs_run_t *r = (const rs_run_t *) ((const uint8_t *) s
	                                        + sizeof(rs_hdr_t));
	const uint8_t *p = (const uint8_t *) r
	    + ((s->nrun * sizeof(rs_run_t) + 3u) & ~3u);
	uint8_t *fb = LP_Fb();
	int tx0 = x < clip_x0 ? clip_x0 : x, ty0 = y < clip_y0 ? clip_y0 : y;
	int tx1 = x + s->w > clip_x1 ? clip_x1 : x + s->w;
	int ty1 = y + s->h > clip_y1 ? clip_y1 : y + s->h;
	unsigned i;

	if (tx0 >= tx1 || ty0 >= ty1)
		return;
	for (i = 0; i < s->nrun; ++i) {
		int yy = y + r[i].y, xx = x + r[i].x, len = r[i].len;
		const uint8_t *src;

		while (((unsigned) (p - rs_arena) & 3u) != (r[i].x & 3u))
			++p;
		src = p;
		p += len;
		if (yy < ty0 || yy >= ty1)
			continue;
		if (xx < tx0) {
			len -= tx0 - xx;
			src += tx0 - xx;
			xx = tx0;
		}
		if (xx + len > tx1)
			len = tx1 - xx;
		if (len > 0)
			RsCopy(fb + yy * LP_FB_W + xx, src, (unsigned) len);
	}
	LP_FbTouch(tx0, ty0, tx1 - tx0, ty1 - ty0);
}

// A resting bubble (pass 30: a run sprite, as the crew and the balls
// are). The canvas art is 8bpp with the colour row in the byte; the
// grey of the loss fade masks it to the grey row. On the console a
// rebuild painted ~90 of these a byte of ROM at a time, at about 0.3 ms
// each -- a 30 ms field phase, three fields of it -- and every patch
// paid the same per bubble. Keyed on the art, the grey and x mod 4;
// drawn through the clip window, which the patch relies on.
LP_RAMFUNC static void DrawCanvasBall(uint8_t code, int x, int y)
{
	const uint8_t (*art)[PB_CANVAS_W];
	unsigned base = BALL_PAL_BASE;
	unsigned mask = 0xFF, grey = 0, artn, al;
	rs_hdr_t *s;

	if (code & PB_CELL_GREY) {
		// Greyed by the loss fade: the same bitmap, but every pixel
		// takes its own index in the grey row rather than the
		// colour's (docs/disasm.md "Losing").
		code &= (uint8_t) ~PB_CELL_GREY;
		base = OVER_PAL_BASE;
		mask = 0x0F;
		grey = 1;
	}
	if (code >= 9 && code <= 11) {
		// The orbs are DMA'd over the sprite bank and keep that art.
		DrawBall(code, x, y);
		return;
	}
	artn = pb_code_art[code & 0xF];
	art = pb_ball_canvas[artn];
	al = (unsigned) x & 3u;
	s = RsFind(RS_KEY(RS_CANVAS, artn, 0, 0, grey, al));
	if (!s) {
		int px, py;

		RsBegin();
		for (py = 0; py < PB_CANVAS_H; ++py)
			for (px = 0; px < PB_CANVAS_W; ++px) {
				uint8_t v = art[py][px];

				if (v)
					rs_canvas[py * RS_CW + (int) al + px] =
					    (uint8_t) (base + (v & mask));
			}
		s = RsEnd(RS_KEY(RS_CANVAS, artn, 0, 0, grey, al),
		          PB_CANVAS_W + al, PB_CANVAS_H);
		if (!s) {
			// The arena could not hold it: the plain way.
			int px0 = x < clip_x0 ? clip_x0 - x : 0;
			int px1 = x + PB_CANVAS_W > clip_x1 ? clip_x1 - x
			                                     : PB_CANVAS_W;
			int py0 = y < clip_y0 ? clip_y0 - y : 0;
			int py1 = y + PB_CANVAS_H > clip_y1 ? clip_y1 - y
			                                     : PB_CANVAS_H;
			uint8_t *fb = LP_Fb();

			if (px0 >= px1 || py0 >= py1)
				return;
			LP_FbTouch(x + px0, y + py0, px1 - px0, py1 - py0);
			for (py = py0; py < py1; ++py) {
				const uint8_t *src = art[py];
				uint8_t *row = fb + (y + py) * LP_FB_W + x;

				for (px = px0; px < px1; ++px) {
					uint8_t v = src[px];

					if (v)
						row[px] = (uint8_t) (base + (v & mask));
				}
			}
			return;
		}
	}
	RsDrawClip(s, x - (int) al, y);
}

static void ScenePalette(void)
{
	unsigned p, i;

	// The extracted palette rows (ball rows 0-3, launcher rows 4-5),
	// straight from the ROM.
	for (p = 0; p < 6; ++p)
		for (i = 1; i < 16; ++i)
			LP_PalSet(BALL_PAL_BASE + p * 16 + i,
			          pb_ball_pal[p][i]);

	for (i = 1; i < 16; ++i)
		LP_PalSet(HUD_PAL_BASE + i, pb_hud_pal[i]);

	for (i = 1; i < 16; ++i)
		LP_PalSet(OVER_PAL_BASE + i, pb_over_pal[i]);

	for (i = 0; i < 16; ++i)
		LP_PalSet(VSG_PAL_BASE + i, pb_vsg_pal[i]);

	// Aim dots (entry 0x5F sits inside ball row 3's slot 15 -- move to
	// 0x0F in free bank 0 instead).
	LP_PalSet(0x0F, RGB555(31, 31, 31));
	// The card/panel palette (2bpp group 7 in the original),
	// straight from ROM.
	for (i = 0; i < 4; ++i)
		LP_PalSet(CARD_PAL_BASE + i, pb_cd_pal[i]);
	// ...and the flame orb's row, which sits where that used to.
	for (i = 1; i <= PB_OFX_FLAME_COLS; ++i)
		LP_PalSet(OFX_PAL_BASE + i, pb_ofx_flame_pal[i]);
	// BG1 border tile draws bank 0 colour 1: the red ball's body hue.
	LP_PalSet(0x01, pb_ball_pal[0][4]);
	// The launcher crews' own rows, which a computer opponent's
	// character replaces for the side it launches for.
	CrewPalette(0);
	CrewPalette(1);
}

// The in-play backdrop, composed from the current round's THEME (all
// 15 themes straight from the ROM loader tables; docs/disasm.md
// "Themes") into a full-frame image that LP_FbClear() restores every
// frame. Palette entries 0x70..0x8B (up to 7 groups of 4; every
// group's colour 0 is the shared base, so holes fill with it too).
#define BD_PAL_BASE 0x70

// 256 rows (not LP_FB_H): the title starfield is a full 32x32-tile SNES
// BG map, 256x256 px, and scrolls through all of it. Game scenes use
// only the top LP_FB_H rows.
#define BD_IMG_ROWS 256
// Longword-aligned (pass 13): FbRestoreAll() copies a whole aligned
// image eight longwords at a time and falls back to memcpy for an
// unaligned one -- 6.7 ms against the 10.8 the ending's every frame was
// paying, and the title's, and every in-play rebuild's.
static uint8_t backdrop_img[LP_FB_W * BD_IMG_ROWS]
	__attribute__((aligned(4)));
// Second starfield twinkle phase (the title alternates the whole star
// map between two ROM pages every 16 frames; title-only), and the
// ending's scratch for packing its own starfield and book.
static uint8_t star_img_b[LP_FB_W * BD_IMG_ROWS]
	__attribute__((aligned(4)));

// Round group -> theme (the original's mapping, loader at 80:CA72):
// rounds 1-8 are group 0, then one group per 7 rounds.
static unsigned RoundTheme(void)
{
	unsigned group = (round_idx < 8) ? 0
	               : 1 + ((unsigned) round_idx - 8) / 7;

	if (group >= PB_BD_GROUPS)
		group = PB_BD_GROUPS - 1;
	// Versus mode has one backdrop for every theme -- 80:CAB2 reads the
	// loader's tables three bytes along, and every theme's versus entry
	// points at the same one.
	if (in_vs)
		return PB_BD_VS_THEME;
	// 80:CA61..CA69: CHALLENGE hands the loader theme $0F outright.
	if (in_ch)
		return PB_BD_CH_THEME;
	return pb_bd_group_theme[group];
}

// The frame, ceiling and pillars come from the same tables and split the
// same way: fewer versus builds than themes, so a theme names one.
//
// A versus round does not take its theme from the round at all: 80:CA4D
// short-circuits the group walk and hands the loader theme 1 for two
// humans, theme 2 when either player is a computer.
static unsigned FrameTheme(void)
{
	unsigned group = (round_idx < 8) ? 0
	               : 1 + ((unsigned) round_idx - 8) / 7;
	unsigned theme;

	if (in_vs)
		return pb_fr_vs_theme[(vs.cpu[0] | vs.cpu[1]) ? 2 : 1];
	if (in_ch)
		return PB_FR_CH_THEME;   // 80:CA66, as the backdrop
	if (group >= PB_BD_GROUPS)
		group = PB_BD_GROUPS - 1;
	theme = pb_bd_group_theme[group];
	return theme;
}

// Which theme the backdrop image currently holds; -1 after the title,
// menu or palace reused the buffer. bd_vs remembers which mode's frame
// was baked over it.
static int bd_theme = -1;
static int bd_vs = -1;
static int bd_flip = -1;   // ...and whether its pillars were mirrored
static int bd_howto = -1;  // ...and whether demo 1 scrolled it 64 px

// The loader's flag byte for this round (80:CA96: pb_bd_flags[$B0][vs],
// $B0 being the theme the mode hands the loader -- the round group's
// (80:CA6C..CA8A), 1 for a versus match of two humans and 2 with a
// computer (80:CA52..CA5D), 15 for CHALLENGE (80:CA66)). Bit 4 is the
// right-hand pillars' h-flip and bits 0-1 the backdrop animation.
static unsigned BdFlags(void)
{
	unsigned group;

	if (in_vs)
		return pb_bd_flags[(vs.cpu[0] | vs.cpu[1]) ? 2 : 1][1];
	if (in_ch)
		return pb_bd_flags[PB_BD_THEMES - 2][0];
	group = (round_idx < 8) ? 0 : 1 + ((unsigned) round_idx - 8) / 7;
	if (group >= PB_BD_GROUPS)
		group = PB_BD_GROUPS - 1;
	return pb_bd_flags[pb_bd_group_theme[group]][0];
}

// sub_00D223, the backdrop animation (80:D223..D2D8; docs/disasm.md
// "Backdrop animation"), called every in-play frame from 80:BD20 --
// after the field's clear test at 80:BC9F and before the pause
// toggle, so a paused frame (which re-enters at loc_00BDBD) skips it.
// The loader zeroes the three words and the gate at round start
// (80:CA3B..CA4A). What it drives is $7FD184, the VOFS sub_00862F
// copies into BG2's middle band (screen lines 32-165) and BG3's top
// and bottom bands every frame:
//   $08D6 = 1 (themes 2 and 3): $7FD188 += 0x10 a frame, folded to a
//     triangle, masked, >> 6, plus one, into the accumulator $7FD186,
//     whose high byte is the scroll -- a drift whose speed swells and
//     ebbs.
//   $08D6 & 2 (theme 13): a ten-frame counter in $7FD188's low byte
//     steps the scroll 0 -> 64 -> 128 -> 192 -> 0, the map's four
//     stacked frames.
// And on a clear ($0990 = 1, the frame the field empties) the scroll
// has to come home before the clear sequence may start: with $08D6
// zero the gate opens at once (80:D289), a drifting theme walks the
// scroll on by two lines a frame until it wraps to zero (80:D27A..D287,
// a full 128 frames when it was already there) and a stepping theme
// keeps stepping until a phase lands on zero (80:D29D..D2A1). That
// wait is ported here, one frame for one frame. The scroll itself is
// drawn when LP_BDSCROLL is on: the middle band of the backdrop --
// screen lines BD_BAND_Y0..BD_BAND_Y1-1, the only band a capture shows
// moving (lua/out/bd_t2_0040.png against bd_t2_0200.png shifts by
// the logged 25 lines there and not at all above) -- is read from the
// 256-row backdrop image at (line + $7FD184) & 255 whenever the scene
// composite is rebuilt, the pillars are drawn over it as the static
// BG1 they are, and $7FD184 is part of the scene key so a change is a
// rebuild. That is the cost: the port's playfield is a cached composite
// of the backdrop and the resting bubbles, and the drift moves the
// backdrop on roughly two frames in three, so on those twenty-one
// rounds the composite is rebuilt on most frames -- which is why the
// build flag ships off for now (Makefile BDSCROLL, docs/assets.md
// register item 3). The code's own default is on.
#ifndef LP_BDSCROLL
#define LP_BDSCROLL 1
#endif
// The console compromises of 2026-09-07 (Makefile TITLESTILL, LOGOSTILL,
// POPDIV; GLINTDIV lives in the core). Each restores the original when
// off.
#ifndef LP_TITLE_STILL
#define LP_TITLE_STILL 1
#endif
#ifndef LP_LOGO_STILL
#define LP_LOGO_STILL 1
#endif
#ifndef LP_TITLE_STARS
#define LP_TITLE_STARS 1
#endif
#ifndef LP_POP_DIV
#define LP_POP_DIV 4
#endif
#ifndef LP_HURRY_HOLD
#define LP_HURRY_HOLD 1
#endif
#ifndef LP_TREMBLE_FX
#define LP_TREMBLE_FX 0
#endif
#ifndef LP_CREDIT_DIGITS
#define LP_CREDIT_DIGITS 1
#endif
#ifndef LP_POP_VS_ONE
#define LP_POP_VS_ONE 1
#endif
#define BD_BAND_Y0 32            // the HDMA table at $80:9BAB: 0x20 lines
#define BD_BAND_Y1 166           // of VOFS 0, then 0x7F + 7 of $7FD184
static uint8_t bd_anim;          // $08D6
static uint16_t bd_vofs;         // $7FD184
static uint16_t bd_acc;          // $7FD186
static uint16_t bd_phase;        // $7FD188
static uint8_t bd_gate;          // $0990: 0 in play, 1 clear pending, 2 open
// 80:D253 is `AND $7F00` -- an absolute read of $80:7F00, which no
// cartridge hardware answers: the operand's own high byte is what the
// open bus hands back for both bytes (checked against
// lua/out/bdscroll.log's accumulator steps).
#define BD_ANIM_MASK 0x7F7F

static void BdAnimReset(void)
{
	bd_anim = (uint8_t) (BdFlags() & PB_BD_FLAG_ANIM);
	bd_vofs = 0;
	bd_acc = 0;
	bd_phase = 0;
	bd_gate = 0;
}

static void BdAnimStep(void)
{
	unsigned t;

	if (game.intro)              // $098C: not before the intro is over
		return;
	if (bd_gate == 2)            // $0990 negative: the gate is open
		return;
	if (bd_anim & 2) {
		// loc_00D291: the four-frame step, and its own gate test.
		if (bd_gate == 1 && bd_vofs == 0) {
			bd_gate = 2;
			return;
		}
		bd_phase = (uint16_t) ((bd_phase & 0xFF) + 1);
		if (bd_phase >= 10) {
			bd_phase = 0;
			bd_vofs = (uint16_t) ((bd_vofs + 0x40) & 0xC0);
		}
		bd_phase |= (uint16_t) (bd_vofs << 8);
		return;
	}
	if (bd_gate == 1) {
		// loc_00D26F: home by two lines a frame, or at once.
		if (bd_anim == 0) {
			bd_gate = 2;
			return;
		}
		bd_vofs = (uint16_t) ((bd_vofs + 2) & 0xFE);
		if (bd_vofs == 0)
			bd_gate = 2;
		return;
	}
	if (bd_anim == 0)
		return;
	// 80:D242..D269: the drift.
	bd_phase = (uint16_t) (bd_phase + 0x10);
	t = bd_phase;
	if (t & 0x8000)
		t = ~t & 0xFFFF;
	t &= BD_ANIM_MASK;
	bd_acc = (uint16_t) (bd_acc + (t >> 6) + 1);
	bd_vofs = (uint16_t) (bd_acc >> 8);
}

// Whether this round's backdrop is composed scrolled (see above).
static int BdScrolls(void)
{
	return LP_BDSCROLL && !in_boss && (BdFlags() & PB_BD_FLAG_ANIM) != 0;
}

// The scrolled middle band into the framebuffer, over the plain
// backdrop LP_FbClear() has just restored: screen line y shows image
// row (y + $7FD184) & 255 (sub_00862F's HDMA data; the image's own
// one-line bias is already in it). Then the whole frame, which the
// scroll never moves and which FrameBake left out of the image.
static void BdScrollCompose(void)
{
	uint8_t *fb = LP_Fb();
	unsigned y;

	if (!BdScrolls())
		return;
	if (bd_vofs)
		for (y = BD_BAND_Y0; y < BD_BAND_Y1; ++y)
			memcpy(fb + y * LP_FB_W,
			       backdrop_img + ((y + bd_vofs) % BD_IMG_ROWS)
			                      * LP_FB_W,
			       LP_FB_W);
	FrameDraw(fb, FrameTheme());
}

// One BG1 frame map cell into the backdrop image, clipped to screen
// lines [ymin, ymax). Chars 0x80.. are the 8bpp pillars (CGRAM index
// per pixel), everything else a 4bpp char with the word's palette
// group; colour 0 is transparent.
static void FrameCell(uint8_t *dst, unsigned theme, uint16_t wv, int x,
                      int y, int ymin, int ymax)
{
	unsigned c = wv & 0x3FF, p = (wv >> 10) & 7;
	int hf = (wv >> 14) & 1, vf = (wv >> 15) & 1;
	int pillar = c >= 0x80 && c < 0x80 + PB_FR_PILLARS;
	const uint8_t *art = NULL, *cells = NULL;
	int px0, px1, py0, py1, px, py;

	if (c == 0)
		return;
	// Which of the two char formats this is, and whether it exists at
	// all, are properties of the cell -- the old loop asked per pixel.
	if (pillar) {
		art = pb_fr_pillar_px[theme][c - 0x80];
	} else {
		unsigned rel = c - PB_FR_CHAR_FIRST;

		if (c < PB_FR_CHAR_FIRST || rel >= pb_fr_ncell[theme])
			return;
		cells = pb_fr_cells[pb_fr_cell_off[theme] + rel];
	}
	px0 = x < 0 ? -x : 0;
	px1 = x + 8 > LP_FB_W ? LP_FB_W - x : 8;
	py0 = y < ymin ? ymin - y : 0;
	py1 = y + 8 > ymax ? ymax - y : 8;
	if (px0 >= px1 || py0 >= py1)
		return;

	for (py = py0; py < py1; ++py) {
		int sy = vf ? 7 - py : py;
		uint8_t *row = dst + (y + py) * LP_FB_W + x;
		uint8_t line[8];
		unsigned k;

		if (pillar) {
			memcpy(line, art + sy * 8, 8);
		} else {
			const uint8_t *cd = cells + sy * 4;

			for (k = 0; k < 4; ++k) {
				uint8_t b = cd[k];
				unsigned hi = (unsigned) (b >> 4);
				unsigned lo = (unsigned) (b & 0x0F);

				line[k * 2] = (uint8_t) (hi ? hi + p * 16 : 0);
				line[k * 2 + 1] = (uint8_t) (lo ? lo + p * 16
				                                : 0);
			}
		}
		if (hf) {
			for (k = 0; k < 4; ++k) {
				uint8_t t = line[k];

				line[k] = line[7 - k];
				line[7 - k] = t;
			}
		}
		for (px = px0; px < px1; ++px) {
			uint8_t v = line[px];

			if (v)
				row[px] = (uint8_t) (FRAME_PAL_BASE + v);
		}
	}
}

// The playfield frame for a theme, straight from the ROM's map block
// (docs/disasm.md "Frame"), laid out as the original's HDMA bands show
// BG1: row 3 at y 24, the pillar rows 4-20 at y 32+, the bottom two
// lines of row 31 at y 166-167, rows 24-30 from y 168 (V scroll 23).
// CGRAM rows 0-3 sit at FRAME_PAL_BASE + index.
static void FrameBake(unsigned theme)
{
	unsigned i;
	int r;

	// Only groups 2 and 3 are ever referenced -- the frame's map words
	// all carry palette 2 or 3, and its 8bpp pillars index CGRAM 41-46,
	// which is inside row 2. Rows 0-1 duplicate the backdrop block,
	// which the port uploads at BD_PAL_BASE anyway, so the low half of
	// this range is free for the boss scene to use.
	for (i = 0; i < 32; ++i)
		LP_PalSet(FRAME_PAL_BASE + 32 + i, pb_fr_pal23[theme][i]);
	// The frame goes into the backdrop image -- unless the backdrop
	// scrolls (BdScrolls), in which case the image has to stay the
	// plain 256-row map the band is read through (its rows 168-255
	// come round mid-screen, and what the PPU shows there is BG2, not
	// the frame's bottom trim) and the frame is drawn over the
	// composite at every scene rebuild instead, as the static BG1 it
	// is.
	(void) r;
	if (!BdScrolls())
		FrameDraw(backdrop_img, theme);
}

// Every cell of the frame, into `dst` (the backdrop image or the
// framebuffer).
// Demo 1 scrolls the frame with everything else, and BG1's 32-column
// map comes round: the bottom trim's first eight columns show at x
// 192..255 under the panel, as the SNES has them.
#define FrX(x) (ht_on ? ((x) - PB_HT_HOFS + LP_FB_W) % LP_FB_W : (x))

static void FrameDraw(uint8_t *dst, unsigned theme)
{
	unsigned i;
	int r;

	for (i = 0; i < 32; ++i)
		FrameCell(dst, theme, pb_fr_row3[theme][i], FrX((int) i * 8), 24,
		          0, LP_FB_H);
	FramePillars(dst, theme);
	for (i = 0; i < 32; ++i)
		FrameCell(dst, theme, pb_fr_bottom[theme][7][i], FrX((int) i * 8),
		          PB_FR_BOTTOM_Y - 8, PB_FR_BOTTOM_Y - 2,
		          PB_FR_BOTTOM_Y);
	for (r = 0; r < 7; ++r)
		for (i = 0; i < 32; ++i)
			FrameCell(dst, theme, pb_fr_bottom[theme][r][i],
			          FrX((int) i * 8), PB_FR_BOTTOM_Y + r * 8, 0,
			          LP_FB_H);
}

// The pillars: sub_00CEDC puts them in map columns 9 and 22 with the
// right-hand one mirrored, and sub_00CEFE -- the versus arm of the same
// builder -- puts four in columns 1, 14, 17 and 30, the second and
// fourth mirrored, one pair flanking each field. ...mirrored only where
// the loader's flag byte says so: the EOR is with $08D8, which
// 80:CAA1..CAA7 makes $4000 from bit 4 of pb_bd_flags and zero
// otherwise (nine of the fifteen 1P themes, CHALLENGE, and a versus
// match of two humans go unmirrored).
static void FramePillars(uint8_t *dst, unsigned theme)
{
	unsigned flip = (BdFlags() & PB_BD_FLAG_FLIP) ? 0x4000u : 0u;
	int r;

	for (r = 4; r <= 20; ++r) {
		uint16_t wv = pb_fr_pillar[theme][r - 4];
		uint16_t mv = (uint16_t) (wv ^ flip);

		if (in_vs) {
			FrameCell(dst, theme, wv, 1 * 8, r * 8, 0, LP_FB_H);
			FrameCell(dst, theme, mv, 14 * 8, r * 8, 0, LP_FB_H);
			FrameCell(dst, theme, wv, 17 * 8, r * 8, 0, LP_FB_H);
			FrameCell(dst, theme, mv, 30 * 8, r * 8, 0, LP_FB_H);
		} else {
			FrameCell(dst, theme, wv, FrX(9 * 8), r * 8, 0, LP_FB_H);
			FrameCell(dst, theme, mv, FrX(22 * 8), r * 8, 0, LP_FB_H);
		}
	}
}

// One map cell of the theme's backdrop into the image -- demo 1's 64 px
// scroll puts map column cx eight columns left, the map wrapping.
static void BdBakeCell(unsigned theme, unsigned cx, unsigned cy)
{
	const uint16_t *map = pb_bd_maps[theme];
	unsigned cbase = pb_bd_themes[theme].cells;
	unsigned y, x;
	uint16_t wv = map[cy * PB_BD_COLS + cx];
	unsigned ch = wv & 0x3FF;
	int hf = (wv >> 14) & 1, vf = (wv >> 15) & 1;
	const uint8_t *cd = NULL;
	unsigned pal = BD_PAL_BASE;

	if (ch != 0) {
		pal += ((wv >> 10) & 7) * 4u;
		cd = pb_bd_cells[cbase + ch - 1];
	}
	for (y = 0; y < 8; ++y) {
		unsigned row = (cy * 8 + y + BD_IMG_ROWS - 1)
		               % BD_IMG_ROWS;
		// Demo 1's 64 px scroll: map column cx shows
		// eight columns left, the map wrapping.
		uint8_t *dst = backdrop_img + row * LP_FB_W
		               + ((cx + PB_BD_COLS
		                   - (ht_on ? PB_HT_HOFS / 8 : 0))
		                  % PB_BD_COLS) * 8;
		unsigned sy = vf ? 7 - y : y;

		if (!cd) {
			memset(dst, BD_PAL_BASE, 8);
			continue;
		}
		for (x = 0; x < 8; ++x) {
			unsigned sx = hf ? 7 - x : x;
			uint8_t b = cd[sy * 4 + (sx >> 1)];
			uint8_t c = (sx & 1)
			          ? (b & 0xF)
			          : (uint8_t) (b >> 4);

			dst[x] = (uint8_t) (pal + c);
		}
	}
}

static void BackdropBuild(void)
{
	unsigned i, cy, cx;
	unsigned theme = RoundTheme();
	const uint16_t *tpal = pb_bd_pals + pb_bd_pal_off[theme];

	for (i = 0; i < (unsigned) pb_bd_themes[theme].npal * 4u; ++i)
		LP_PalSet(BD_PAL_BASE + i, tpal[i]);
	// The frame is baked into the same image, and versus mode lays its
	// pillars out differently, so a mode change invalidates the cache
	// as surely as a theme change does.
	if (bd_vs != in_vs || bd_flip != (int) (BdFlags() & PB_BD_FLAG_FLIP)
	    || bd_howto != ht_on) {
		bd_vs = in_vs;
		bd_flip = (int) (BdFlags() & PB_BD_FLAG_FLIP);
		bd_howto = ht_on;
		bd_theme = -1;
	}
	if (bd_theme == (int) theme) {
		LP_FbBackdrop(backdrop_img);
		return;
	}

	// The SNES shows BG line L on screen line L - 1 (with the scroll
	// registers at zero, the first displayed scanline is line 1), so
	// the map goes down a line higher than its own row grid. Measured:
	// against cardw_t1_012.png the whole backdrop matched at dy = +1
	// and at nothing else. All 32 map rows are rendered, image row r
	// holding map line r + 1 and map line 0 wrapping to row 255: the
	// top LP_FB_H rows are the unscrolled screen, and the backdrop
	// animation (BdAnimStep) reads the middle band through the rest
	// with the same wrap the PPU's 256-line map has.
	for (cy = 0; cy < PB_BD_ROWS; ++cy)
		for (cx = 0; cx < PB_BD_COLS; ++cx)
			BdBakeCell(theme, cx, cy);
	bd_theme = (int) theme;

	FrameBake(FrameTheme());
	if (ht_on)
		HtBake();

	LP_FbBackdrop(backdrop_img);
}

static void FxReset(void);

static void MakeBorderTile(void)
{
	uint8_t buf[32];
	unsigned i;

	for (i = 0; i < 32; ++i)
		buf[i] = 0x11;
	LP_TileUpload4(BORDER_CELL, buf, 1);
}

static void SceneBuild(void)
{
	unsigned cx, cy;

	// Nothing from the last round is still bursting or falling.
	FxReset();
	ScenePalette();
	BackdropBuild();
	MakeBorderTile();

	// BG1: frame the playfield strip (columns 7 and 24 in 8-px cells),
	// palslot 0 -> palette bank 0 (clear of the ball palettes). The
	// versus fields between them leave no room for it.
	if (in_vs)
		return;
	{
		// Demo 1 has the strip 64 px left with the rest; the
		// column that went off the edge is gone, and the last
		// layout's cells are cleared first.
		int c0 = 7 - (ht_on ? PB_HT_HOFS / 8 : 0);
		int c1 = 24 - (ht_on ? PB_HT_HOFS / 8 : 0);

		for (cy = 0; cy < 28; ++cy) {
			LP_Bg1Cell(7, cy, 0);
			LP_Bg1Cell(16, cy, 0);
			LP_Bg1Cell(24, cy, 0);
		}
		for (cx = 0; cx < 32; ++cx)
			LP_Bg1Cell(cx, 0, 0);
		for (cy = 0; cy < 28; ++cy) {
			if (c0 >= 0)
				LP_Bg1Cell((unsigned) c0, cy,
				           LP_BG_CELL(BORDER_CELL, 0, 0, 0));
			LP_Bg1Cell((unsigned) c1, cy,
			           LP_BG_CELL(BORDER_CELL, 0, 0, 0));
		}
		for (cx = c0 < 0 ? 0 : (unsigned) c0; cx <= (unsigned) c1; ++cx)
			LP_Bg1Cell(cx, 0, LP_BG_CELL(BORDER_CELL, 0, 0, 0));
	}
}

// ---------------------------------------------------------------------
// The boss stage (round 100). Palace backdrop palettes take the frame
// overlay's slots (no gold frame in the fight), the boss sprite row
// sits above them.
// The boss body and the cage bubbles live in the frame's unused
// groups 0-1 (see FrameBake): the boss round draws the frame, so its
// own rows have to sit somewhere the frame does not read.
#define BOSS_PAL_BASE FRAME_PAL_BASE
// The cage bubbles' own row (CGRAM 4 in the original), which the fight
// swaps between the hit flash and the four HP tiers.
#define RING_PAL_BASE (FRAME_PAL_BASE + 16)

static void BakeCell(const uint8_t cell[32], int x, int y, unsigned pal,
                     int hf, int vf, uint8_t fill);

// ---------------------------------------------------------------------
// Title screen. The logo tilemap is the ROM's (sub_0F8206's source); the
// starfield is the ROM's own pair of 32x32 twinkle map pages, baked
// into two 256x256 backdrop images; text and sprites draw per frame. Palette layout during the title: BG rows at
// 0x00-0x3F, backdrop colour 0x40, text 0x44-0x47, OBJ rows 0x80-0xAF
// -- all reprogrammed by SceneBuild() when play starts.
static int in_title;
static unsigned title_tick;
#if !LP_TITLE_STILL
static unsigned title_bg_tick;   // the BG scroll, which the hold below does not stop
// The starfield on BG1 (docs/perf.md pass 55): the page its map holds
// (-1 none).
static int title_page = -1;
#endif
// $0B60 and $04E0: the first title after power-on holds off Start, the
// timeout and the PUSH START blink for 90 frames (8F:A30E, 8F:A374..A37E).
// sub_0FB085 sets the flag when the WRAM check fails, as it does at
// power-on (8F:B08C), and every Loopy boot is a power-on. The characters
// still move: the jump lands at loc_0FA41C, past only those three.
// The JP image has no such flag: 8F:A296 tests input from the first tick.
static unsigned title_hold = PB_ROM_JP ? 0 : 90;
// Per-channel animation playback: next record, current record, frames
// left on the current one.
static struct { uint8_t idx, cur, cnt; } tt_anim[2];

// The logo layer: pre-rendered pixels + opaque horizontal runs, blitted
// over the scrolling starfield each frame.
static uint8_t logo_px[PB_TT_LOGO_H * 8 * PB_TT_LOGO_W * 8];
static struct { uint8_t y, x, len; } logo_runs[1600];
static int n_logo_runs;

// Round interstitials: a ROUND card at each round start (input held
// off), and an automatic advance a beat after a clear -- the original's
// flow, the cards the ROM's own panels (pb_card.h, docs/disasm.md
// "In-play overlays").
// $098E: frames since the field cleared, driving the clear card.
static int win_timer;

// Bake one 8x8 4bpp cell into an indexed image of row stride `stride`.
// `fill` is the pixel written for colour 0 (0 = leave untouched).
// Clipped to [0, stride) x [0, rows): callers legitimately place cells
// off the edge -- the aim tracer marches 32 steps up and off the top of
// the screen, exactly as the original's OAM does -- and an unclipped
// write lands in whatever static follows the destination buffer.
LP_RAMFUNC static void BakeCellTo(uint8_t *dst, int stride, int rows,
                       const uint8_t cell[32], int x, int y, unsigned pal,
                       int hf, int vf, uint8_t fill)
{
	int px0, px1, py0, py1, px, py;

	// Clipped once, as in lp_video.c's blitters -- the old loop asked
	// per pixel. See docs/perf.md.
	px0 = x < 0 ? -x : 0;
	px1 = x + 8 > stride ? stride - x : 8;
	py0 = y < 0 ? -y : 0;
	py1 = y + 8 > rows ? rows - y : 8;
	if (px0 >= px1 || py0 >= py1)
		return;
	// Most of the port's cell blits come through here, into the
	// framebuffer or into a backdrop image; LP_FbTouchAt() sorts out
	// which and ignores the ones that are not the frame.
	LP_FbTouchAt(dst, x + px0, y + py0, px1 - px0, py1 - py0);

	if (!fill && px0 == 0 && px1 == 8) {
		// A whole row of eight, no fill: the overwhelming majority
		// of the port's cell blits, and the one worth writing out.
		//
		// The general path below unpacks the row into a scratch
		// buffer, reverses it for an h-flip and then reads it back
		// a pixel at a time -- eleven instructions of unpacking
		// plus a load per pixel, on a machine charging about four
		// cycles an instruction. The nibbles are already in the
		// order they are wanted; walking the destination backwards
		// is what an h-flip actually is. Sixteen instructions a
		// pixel becomes about seven. See docs/perf.md pass 7.
		// Pass 10: and per ROW it asked again for what does not
		// change down a cell. The source advances four bytes a row
		// (backwards for a v-flip) and the destination one stride,
		// so both are pointers to bump, not a multiply and a pair
		// of selects per row. The `if (b)` skips a byte that is two
		// transparent pixels -- a quarter to a half of this art.
		const int step = hf ? -1 : 1, s2 = step * 2;
		const int cstep = vf ? -4 : 4;
		const uint8_t *cd = cell + (vf ? 7 - py0 : py0) * 4;
		uint8_t *row = dst + (y + py0) * stride + x + (hf ? 7 : 0);

		for (py = py0; py < py1; ++py) {
			uint8_t *p = row;
			unsigned k;

			for (k = 0; k < 4; ++k) {
				unsigned b = cd[k];

				if (b) {
					unsigned c = b >> 4;

					if (c)
						p[0] = (uint8_t) (pal + c);
					c = b & 0x0F;
					if (c)
						p[step] = (uint8_t) (pal + c);
				}
				p += s2;
			}
			cd += cstep;
			row += stride;
		}
		return;
	}

	for (py = py0; py < py1; ++py) {
		const uint8_t *cd = cell + (vf ? 7 - py : py) * 4;
		uint8_t *row = dst + (y + py) * stride + x;
		uint8_t line[8];
		unsigned k;

		for (k = 0; k < 4; ++k) {
			uint8_t b = cd[k];

			line[k * 2] = (uint8_t) (b >> 4);
			line[k * 2 + 1] = (uint8_t) (b & 0x0F);
		}
		if (hf) {
			for (k = 0; k < 4; ++k) {
				uint8_t t = line[k];

				line[k] = line[7 - k];
				line[7 - k] = t;
			}
		}
		if (fill) {
			// The bake path writes every pixel, so it needs no
			// test at all: build the row and store it.
			for (px = px0; px < px1; ++px) {
				uint8_t c = line[px];

				row[px] = c ? (uint8_t) (pal + c) : fill;
			}
		} else {
			for (px = px0; px < px1; ++px) {
				uint8_t c = line[px];

				if (c)
					row[px] = (uint8_t) (pal + c);
			}
		}
	}
}

static void BakeCell(const uint8_t cell[32], int x, int y, unsigned pal,
                     int hf, int vf, uint8_t fill)
{
	BakeCellTo(backdrop_img, LP_FB_W, BD_IMG_ROWS, cell, x, y, pal, hf,
	           vf, fill);
}

// SNES BG palette group -> pb_tt_bg_pal row (groups 0,2 = logo, 4,5 =
// starfield).
static const uint8_t tt_grp_row[8] = { 0, 0, 1, 0, 2, 3, 0, 0 };

// ---------------------------------------------------------------------
// The pre-title intro, sub_0F9B91 (docs/disasm.md "Intro"): the main
// task runs it before every title (loc_008004), at power-on and after
// RESULTS. It is a MODE 7 scene -- one 256x224 picture of 73 8bpp tiles
// and a 32x28 map, zoomed by the matrix the NMI writer takes from
// $09A2/$09A8 (M7A = M7D, the scale), with M7B = M7C = 0 and the centre
// $09AA/$09AC = (128, 112). The Loopy has no such mode, so the zoom is
// computed here a pixel at a time: with B and C zero the two axes are
// independent, and a row of 256 and a column of 224 lookups a frame
// cover every pixel. Phases ($051A, 5 down to 0): a hold with all
// sixteen colours blue, the zoom from 0 to 1:1 at 4 a frame, the seven
// text colours fading in from white two frames a step (sub_0F835A), a
// hold, and sub_0F8410's fade of entries 0..15 to black one component
// step a frame. Start, A or B on either pad after 50 frames leaves.
static int in_intro;
static struct {
	uint8_t phase;         // $051A
	int16_t timer;         // $051C
	uint8_t fade_left;     // $053C
	uint16_t a;            // $09A2 = M7A = M7D, 8.8
	uint16_t frame;        // $04D2
	uint16_t pal[16];      // the CGRAM shadow's first sixteen ($061A)
	uint16_t drawn_a;      // the scale the framebuffer holds
	uint32_t t0;           // LP_ClockMS() at entry
	uint8_t xmap[LP_FB_W];
} in;

// Mode 7's colour 0 is the backdrop, CGRAM 0; the port's own index 0
// cannot hold a colour, so that entry lives here and fades with it.
#define IN_BG_IDX 0x19

static void IntroPalette(void)
{
	unsigned i;

	LP_PalSet(IN_BG_IDX, in.pal[0]);
	for (i = 1; i < 16; ++i)
		LP_PalSet(i, in.pal[i]);
}

// sub_0F835A, one entry: each component one step down but never below
// the target's (Loopy word: red 10-14, green 5-9, blue 0-4).
static uint16_t IntroToward(uint16_t c, uint16_t t)
{
	uint16_t out = 0;
	unsigned sh;

	for (sh = 0; sh < 15; sh += 5) {
		unsigned v = (c >> sh) & 31u, tv = (t >> sh) & 31u;

		if (v > tv)
			--v;
		out |= (uint16_t) (v << sh);
	}
	return out;
}

// sub_0F8410, one entry: each component one step down, floored at 0.
static uint16_t IntroDarker(uint16_t c)
{
	uint16_t out = 0;
	unsigned sh;

	for (sh = 0; sh < 15; sh += 5) {
		unsigned v = (c >> sh) & 31u;

		if (v)
			--v;
		out |= (uint16_t) (v << sh);
	}
	return out;
}

static void IntroDecode(void);

static void IntroBuild(void)
{
	unsigned i;

	memset(&in, 0, sizeof in);
	in.phase = 5;
	in.timer = PB_IN_HOLD;
	in.drawn_a = 0xFFFF;
	in.t0 = LP_ClockMS();
	// 8F:9C02: sub_0F81F7 fills sixteen entries from 0 with blue.
	for (i = 0; i < 16; ++i)
		in.pal[i] = PB_IN_BLUE;
	IntroPalette();
	IntroDecode();
	in_intro = 1;
}

// The picture through the matrix: X = CX + (A * (x - CX)) >> 8, the
// same for Y with D = A; HOFS/VOFS are zero and $211A never written
// (wrap), but with A <= 1.0 every sample lands inside the picture.
// Only the scale moves the picture (the fades are palette work), so
// this draws when it changed.
//
// Pass 56 makes the zoom cheap enough to show (docs/assets.md item 6):
// it was every pixel of the screen looked up through the matrix and the
// whole screen sent, every one of its 64 frames -- several fields each
// on the console, so the clock-paced intro showed a handful of them.
// Now the picture is decoded once, into star_img_b, which nothing uses
// until the title; each source row knows the span its mark covers; and
// a frame writes, row by row, only the span the mark covers now or
// covered last frame (the mark only ever shrinks toward 1:1), filling
// the magnified pixels as runs, and sends only that. An output row with
// the source row of the one above copies it. The same pixels as before.
#define IN_PIC star_img_b
#define IN_AUX ((uint16_t *) (star_img_b + LP_FB_W * LP_FB_H))
#define IN_SRC_LO (IN_AUX)                 // per source row: the mark's
#define IN_SRC_HI (IN_AUX + LP_FB_H)       //   span [lo, hi)
#define IN_DST_X0 (IN_AUX + 2 * LP_FB_H)   // per screen row: the span
#define IN_DST_X1 (IN_AUX + 3 * LP_FB_H)   //   it was given last frame
#define IN_INVX (IN_AUX + 4 * LP_FB_H)     // first x sampling X, 0..256
typedef char in_aux_fits[(LP_FB_W * LP_FB_H + (4 * LP_FB_H + 257) * 2
                          <= sizeof star_img_b) ? 1 : -1];

static void IntroDecode(void)
{
	unsigned y, x;

	for (y = 0; y < LP_FB_H; ++y) {
		const uint8_t *mrow = pb_in_map[y >> 3];
		uint8_t *row = IN_PIC + y * LP_FB_W;
		unsigned lo = LP_FB_W, hi = 0;

		for (x = 0; x < LP_FB_W; ++x) {
			uint8_t p = pb_in_tiles[mrow[x >> 3]][(y & 7u) * 8u + (x & 7u)];

			row[x] = p ? p : IN_BG_IDX;
			if (p) {
				if (x < lo)
					lo = x;
				hi = x + 1;
			}
		}
		IN_SRC_LO[y] = (uint16_t) (lo < hi ? lo : 0);
		IN_SRC_HI[y] = (uint16_t) (lo < hi ? hi : 0);
		// Nothing drawn yet: every row is owed in full.
		IN_DST_X0[y] = 0;
		IN_DST_X1[y] = LP_FB_W;
	}
}

static void IntroDraw(void)
{
	uint8_t *fb = LP_Fb();
	int x, y, last_y = -1;
	unsigned X;
	// LOGOSTILL (2026-09-07): the mark is drawn at its final size from
	// the first frame, once; the zoom's frames still pass.
	uint16_t a = LP_LOGO_STILL ? (uint16_t) PB_IN_ZOOM_END : in.a;

	if (in.drawn_a == a)
		return;
	in.drawn_a = a;
	for (x = 0; x < LP_FB_W; ++x) {
		int32_t sx = PB_IN_CX + (((int32_t) a * (x - PB_IN_CX)) >> 8);

		in.xmap[x] = (uint8_t) (sx < 0 ? 0 : sx > 255 ? 255 : sx);
	}
	// The map only rises, so the first x reaching each X is a sweep.
	for (X = 0, x = 0; X <= LP_FB_W; ++X) {
		while (x < LP_FB_W && in.xmap[x] < X)
			++x;
		IN_INVX[X] = (uint16_t) x;
	}
	for (y = 0; y < LP_FB_H; ++y) {
		uint8_t *row = fb + y * LP_FB_W;
		int32_t Y = PB_IN_CY + (((int32_t) a * (y - PB_IN_CY)) >> 8);
		unsigned c0 = 0, c1 = 0, u0, u1;
		unsigned p0 = IN_DST_X0[y], p1 = IN_DST_X1[y];

		Y = Y < 0 ? 0 : Y > LP_FB_H - 1 ? LP_FB_H - 1 : Y;
		if (IN_SRC_LO[Y] < IN_SRC_HI[Y]) {
			c0 = IN_INVX[IN_SRC_LO[Y]];
			c1 = IN_INVX[IN_SRC_HI[Y]];
		}
		// What this row owes: the span now and the span last frame.
		if (p0 >= p1) {
			u0 = c0;
			u1 = c1;
		} else if (c0 >= c1) {
			u0 = p0;
			u1 = p1;
		} else {
			u0 = p0 < c0 ? p0 : c0;
			u1 = p1 > c1 ? p1 : c1;
		}
		IN_DST_X0[y] = (uint16_t) c0;
		IN_DST_X1[y] = (uint16_t) c1;
		if (u0 >= u1) {
			last_y = (int) Y;
			continue;
		}
		LP_FbTouch((int) u0, y, (int) (u1 - u0), 1);
		if ((int) Y == last_y && y > 0) {
			// The row above has this one's source row, and is right
			// all the way across.
			memcpy(row + u0, row - LP_FB_W + u0, u1 - u0);
			continue;
		}
		last_y = (int) Y;
		if (c0 > u0)
			memset(row + u0, IN_BG_IDX, c0 - u0);
		if (u1 > c1 && c0 < c1)
			memset(row + c1, IN_BG_IDX, u1 - c1);
		else if (c0 >= c1)
			memset(row + u0, IN_BG_IDX, u1 - u0);
		if (c0 >= c1)
			continue;
		{
			const uint8_t *src = IN_PIC + (unsigned) Y * LP_FB_W;

			if (a >= 256) {
				memcpy(row + c0, src + c0, c1 - c0);
				continue;
			}
			// A source pixel covers the run of x that samples it.
			for (x = (int) c0; x < (int) c1; ) {
				unsigned sx = in.xmap[x];
				int e = (int) IN_INVX[sx + 1];

				if (e > (int) c1)
					e = (int) c1;
				if (e - x >= 8) {
					memset(row + x, src[sx], (size_t) (e - x));
					x = e;
				} else {
					uint8_t v = src[sx];

					for (; x < e; ++x)
						row[x] = v;
				}
			}
		}
	}
}

static int IntroStep(uint16_t edges, uint16_t edges2);

// The intro's turn of the main loop. The original's loop runs once a
// vblank; the zoom's software render can take longer than one here, so
// the state steps once per vblank elapsed on the clock (60 a second),
// whatever the render managed, and the picture is drawn once after.
// Returns nonzero when the intro is over, and the title follows.
static int IntroFrame(uint16_t edges, uint16_t edges2)
{
	uint32_t due = (LP_ClockMS() - in.t0) * 60u / 1000u;
	unsigned steps = due > in.frame ? (unsigned) (due - in.frame) : 0;

	if (steps > 8)
		steps = 8;
	while (steps--) {
		int r;

#ifdef LP_INTROH
		// SCENE=intro FROM=n: n frames, then held.
		if (in.frame >= LP_INTROH_FROM)
			break;
#endif
		r = IntroStep(edges, edges2);

		if (r)
			return r;
	}
	IntroDraw();
	return 0;
}

// One pass of loc_0F9C50's loop, one frame of the original.
static int IntroStep(uint16_t edges, uint16_t edges2)
{
	unsigned i;

	++in.frame;
	// 8F:9C5A..9C71: from the fiftieth frame, Start/A/B held on either
	// pad (the caller passes the held words, $0100 / $0106, in `edges`
	// and `edges2`) leave with $B0 = -1, which sends the title module
	// straight to
	// the title (8F:A09C); the natural end leaves $B0 = 0 and the
	// title module opens with the character cards. 2 and 1 here.
	if (in.frame >= PB_IN_SKIP_AFTER
	    && ((edges | edges2)
	        & (GAMEPAD_BTN_START | GAMEPAD_BTN_A | GAMEPAD_BTN_B)))
		return 2;
	switch (in.phase) {
	case 5:
		// 8F:9C95: DEC $051C while it stays positive; then the nine
		// colours at 0 (sub_0F81E4) and seven whites at the text's
		// entries (sub_0F81F7, byte index $12).
		if (--in.timer < 0) {
			in.phase = 4;
			for (i = 0; i < PB_IN_NPAL; ++i)
				in.pal[i] = pb_in_pal[i];
			for (i = 0; i < PB_IN_TEXT_N; ++i)
				in.pal[PB_IN_TEXT_AT + i] = PB_IN_WHITE;
			IntroPalette();
		}
		break;
	case 4:
		// 8F:9CCE: the zoom, 4 a frame, into $09A2 and $09A8 both.
		in.a = (uint16_t) (in.a + PB_IN_ZOOM_STEP);
		if (in.a >= PB_IN_ZOOM_END) {
			in.phase = 3;
			in.timer = PB_IN_TEXT_FRAMES;
		}
		break;
	case 3:
		// 8F:9CEC: on even counts the text entries step toward their
		// targets; at zero the hold.
		--in.timer;
		if (!(in.timer & 1)) {
			for (i = 0; i < PB_IN_TEXT_N; ++i)
				in.pal[PB_IN_TEXT_AT + i] = IntroToward(
				    in.pal[PB_IN_TEXT_AT + i], pb_in_text_pal[i]);
			IntroPalette();
		}
		if (in.timer == 0) {
			in.phase = 2;
			in.timer = PB_IN_HOLD2;
		}
		break;
	case 2:
		// 8F:9D23.
		if (--in.timer == 0) {
			in.phase = 1;
			in.fade_left = PB_IN_FADE_STEPS;
		}
		break;
	case 1:
		// 8F:9D34: sub_0F8410 over entries 0..15, then DEC $053C.
		for (i = 0; i < 16; ++i)
			in.pal[i] = IntroDarker(in.pal[i]);
		IntroPalette();
		if (--in.fade_left == 0)
			in.phase = 0;
		break;
	default:
		// 8F:9C7E: phase 0 is out (brightness to blank, one frame,
		// and the title module takes over).
		return 1;
	}
	return 0;
}

static void LogoBake(int snes_rows);
static void LogoDraw(void);
static void TitleDrawStatic(void);
static void TitleStarsFind(void);
static uint8_t scene_img[LP_FB_W * LP_FB_H] __attribute__((aligned(4)));

// ---------------------------------------------------------------------
// The opening: the character cards the title module (sub_0F9EE3) shows
// when the intro ran to its end (docs/disasm.md "The opening"). BUB's
// face on a hatched card and his name in three OBJ letters blinking
// under it, then BOB's, then a hatched BUST-A-MOVE card that flashes
// while the real logo (BG1) fades in and the card's colours fade to the
// grey; 372 frames, Start/A/B on either pad leave early. The card is a
// 20x20 map of 2bpp tiles at cell (3, 6) on the text layer, redrawn
// only when the script steps.
//
// The hand-off is colour math on the original: from frame $14C the
// logo sits on the subscreen and is ADDED to the card (CGWSEL $02,
// CGADSUB $05, TM $14 / TS $01), and from $15C both are on the main
// screen with the card on the subscreen and CGADSUB $45, a HALF add.
// The PPU's rules: the backdrop takes no math (CGADSUB bit 5 clear),
// so in the add phase the logo shows only over the card's strokes; a
// transparent subscreen pixel contributes the fixed colour ($2132 = 0)
// with no halving, so in the half phase the logo is full over the
// card's flat grey and half over its strokes. The Loopy has no colour
// math, but under the logo the card is only ever the two hatched
// BUST-A-MOVE cards -- palette group 2, entries 8..11 -- or
// transparent, so every pixel pair (5 x 16) gets a palette entry of
// its own at OP_PAIR_BASE, recomputed as both fades step, and the
// logo's pixels are written as pair indices. Exact, not approximate.
static int in_opening;
static struct {
	uint16_t dc;          // $04DC, the frame count
	uint16_t d2;          // $04D2, the step countdown
	int16_t d6;           // $04D6, the blink countdown
	uint8_t step;         // $04D4 / 2
	uint8_t d8;           // $04D8 / 2
	uint8_t obj_on;       // $04DA bit 4 (TM's OBJ bit)
	uint8_t at_end;       // $04F0 bit 0: the script is over
	uint8_t alt;          // $04F0 bit 15: which logo card
	uint8_t swapped;      // the name's letter swapped (8F:A205)
	uint8_t logo_vis;     // $04DC >= PB_OP_FADE_AT
	uint8_t half;         // $04DC >= PB_OP_LAYERS_AT
	int8_t map;           // the card on the layer, -1 none
	uint8_t dirty;
	uint16_t pal[48];     // CGRAM shadow 0..47
	uint32_t t0;          // LP_ClockMS() at entry
} op;

static uint16_t OpBlend(uint16_t logo, uint16_t under, int half)
{
	uint16_t out = 0;
	unsigned sh;

	for (sh = 0; sh < 15; sh += 5) {
		unsigned v = ((logo >> sh) & 31u) + ((under >> sh) & 31u);

		if (half)
			v >>= 1;
		else if (v > 31)
			v = 31;
		out |= (uint16_t) (v << sh);
	}
	return out;
}

// The pair entries: slot 0 = the logo over a transparent card pixel,
// slots 1..4 = over card entries 8..11; sixteen logo colours each.
#define OP_PAIR_BASE 0x30
#define OP_UNDER0 8

static void OpPalette(void)
{
	unsigned i, s, e;

	LP_PalSet(IN_BG_IDX, op.pal[0]);
	for (i = 1; i < 48; ++i)
		if (i != IN_BG_IDX)   // an entry no card tile names
			LP_PalSet(i, op.pal[i]);
	if (!op.logo_vis)
		return;
	for (s = 0; s < 5; ++s)
		for (e = 0; e < 16; ++e) {
			uint16_t logo = op.pal[PB_OP_LOGO_ROW * 16 + e], c;

			if (s == 0)
				// Over the backdrop: no math while the logo is the
				// subscreen; the logo itself, fixed colour 0 added
				// and no halving, once it is the main screen.
				c = op.half ? logo : op.pal[0];
			else
				c = OpBlend(logo, op.pal[OP_UNDER0 + s - 1], op.half);
			LP_PalSet(OP_PAIR_BASE + s * 16 + e, c);
		}
}

// The logo's runs over the card, each pixel as the pair index of what
// it covers and what it is.
static void OpLogoDraw(void)
{
	uint8_t *fb = LP_Fb();
	unsigned i, k;

	for (i = 0; i < (unsigned) n_logo_runs; ++i) {
		unsigned y = PB_TT_LOGO_R * 8u + logo_runs[i].y;
		unsigned x = PB_TT_LOGO_C * 8u + logo_runs[i].x;
		uint8_t *dst = fb + y * LP_FB_W + x;
		const uint8_t *src = logo_px + logo_runs[i].y * PB_TT_LOGO_W * 8
		                     + logo_runs[i].x;

		LP_FbTouch((int) x, (int) y, logo_runs[i].len, 1);
		for (k = 0; k < logo_runs[i].len; ++k) {
			unsigned under = dst[k], slot = 0;

			if (under >= OP_UNDER0 && under < OP_UNDER0 + 4)
				slot = under - OP_UNDER0 + 1;
			dst[k] = (uint8_t) (OP_PAIR_BASE + slot * 16
			                    + (src[k] - PB_OP_LOGO_ROW * 16));
		}
	}
}

// sub_0F83B5, one entry: each component one step up, never past the
// target's.
static uint16_t OpUpToward(uint16_t c, uint16_t t)
{
	uint16_t out = 0;
	unsigned sh;

	for (sh = 0; sh < 15; sh += 5) {
		unsigned v = (c >> sh) & 31u, tv = (t >> sh) & 31u;

		if (v < tv)
			++v;
		out |= (uint16_t) (v << sh);
	}
	return out;
}

// sub_0F844E, one entry: each component one step toward the target's --
// except that red never comes down: its "above" branch (8F:84A8, DEC)
// falls straight into the "below" branch's INC (8F:84A9), so a red
// component over the target stays where it is. The hatch's pink keeps
// its red on the original, and so here. Red is the SNES word's low
// five bits, the Loopy word's bits 10..14.
static uint16_t OpToward(uint16_t c, uint16_t t)
{
	uint16_t out = 0;
	unsigned sh;

	for (sh = 0; sh < 15; sh += 5) {
		unsigned v = (c >> sh) & 31u, tv = (t >> sh) & 31u;

		if (v < tv)
			++v;
		else if (v > tv && sh != 10)
			--v;
		out |= (uint16_t) (v << sh);
	}
	return out;
}

static void OpSprite(const uint8_t cells[4][32], int x, int y)
{
	unsigned k;

	for (k = 0; k < 4; ++k)
		BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, cells[k],
		           x + (int) (k & 1) * 8, y + (int) (k >> 1) * 8,
		           0x80, 0, 0, 0);
}

static const uint8_t (*OpSprCells(unsigned tile))[32]
{
	unsigned i;

	for (i = 0; i < PB_OP_NSPR; ++i)
		if (pb_op_spr_tile[i] == tile)
			return pb_op_spr_cells[i];
	return pb_op_spr_cells[0];
}

static void OpDraw(void)
{
	uint8_t *fb = LP_Fb();
	int r, c;

	if (!op.dirty)
		return;
	op.dirty = 0;
	memset(fb, IN_BG_IDX, LP_FB_W * LP_FB_H);
	LP_FbTouch(0, 0, LP_FB_W, LP_FB_H);
	if (op.map >= 0) {
		for (r = 0; r < PB_OP_MAP_H; ++r)
			for (c = 0; c < PB_OP_MAP_W; ++c) {
				uint16_t w = pb_op_maps[op.map][r][c];
				unsigned n = w & 0x3FF;

				if (n < PB_OP_CHAR0
				    || n - PB_OP_CHAR0 >= PB_OP_NCHARS)
					continue;
				BakeCellTo(fb, LP_FB_W, LP_FB_H,
				           pb_op_chars[n - PB_OP_CHAR0],
				           (PB_OP_MAP_COL + c) * 8,
				           (PB_OP_MAP_ROW + r) * 8 - 1,
				           ((w >> 10) & 7u) * 4u,
				           (w >> 14) & 1, (w >> 15) & 1, 0);
			}
	}
	// The logo (BG1) under the OBJ: colour math does not touch the
	// sprites (CGADSUB bit 4 clear), so the dots sit on top of it.
	if (op.logo_vis)
		OpLogoDraw();
	// OBJ: the name (one letter swapped from the palette swap on), or
	// the two dots once the script is over; gone with TM's OBJ bit at
	// PB_OP_LAYERS_AT.
	if (op.obj_on && !op.half) {
		if (op.at_end) {
			for (c = 0; c < 2; ++c)
				OpSprite(OpSprCells(pb_op_dots[c].tile),
				         pb_op_dots[c].x, pb_op_dots[c].y);
		} else {
			for (c = 0; c < PB_OP_NNAMES; ++c) {
				unsigned tile = pb_op_names[c].tile;

				if (c == PB_OP_SWAP_SLOT && op.swapped)
					tile = PB_OP_SWAP_TILE;
				OpSprite(OpSprCells(tile), pb_op_names[c].x,
				         pb_op_names[c].y);
			}
		}
	}
}

static int OpStep(uint16_t edges, uint16_t edges2);

static void OpeningBuild(void)
{
	unsigned r, i;

	memset(&op, 0, sizeof op);
	op.map = -1;
	op.obj_on = PB_OP_OBJ_ON0;
	// 8F:A00E..A038: BUB's twenty colours at 0, entries 32..63 zero
	// (the logo's row starts black), the OBJ rows (8F:A057).
	for (i = 0; i < 20; ++i)
		op.pal[i] = pb_op_pal[0][i];
	for (r = 0; r < 3; ++r)
		for (i = 0; i < 16; ++i)
			LP_PalSet(0x80 + r * 16 + i, pb_tt_obj_pal[r][i]);
	OpPalette();
	LogoBake(1);
	op.dirty = 1;
	op.t0 = LP_ClockMS();
	in_opening = 1;
	// The original's loop runs its first pass before its first frame
	// is shown (loc_0FA0F3 falls straight out of the entry at
	// loc_0FA0A4): that pass loads the first card and the blink
	// list's first word and toggles the OBJ bit OFF, so the name is
	// never seen at entry. The port drew a frame before its first step
	// and showed BUB for a frame or two (seen on the console,
	// 2026-09-07). The first pass happens here, as there.
	(void) OpStep(0, 0);
	// 8F:9EF4 then 8F:A0ED: the music off, then the title's music as
	// the cards start; it runs on into the title.
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_TITLE);
}

// The opening's turn of the main loop: as IntroFrame, the state steps
// once per vblank elapsed on the clock (a card redraw can outlast one)
// and the picture is drawn once. Nonzero when the title proper follows.
static int OpeningFrame(uint16_t edges, uint16_t edges2)
{
	uint32_t due = (LP_ClockMS() - op.t0) * 60u / 1000u;
	unsigned steps = due > op.dc ? (unsigned) (due - op.dc) : 0;

	if (steps > 8)
		steps = 8;
	while (steps--)
		if (OpStep(edges, edges2))
			return 1;
	OpDraw();
	return 0;
}

// One pass of loc_0FA0F3's loop, one frame of the original.
static int OpStep(uint16_t edges, uint16_t edges2)
{
	unsigned i;

	// 8F:A0F7: Start/A/B on either pad.
	if ((edges | edges2) & (GAMEPAD_BTN_START | GAMEPAD_BTN_A | GAMEPAD_BTN_B))
		return 1;
	// 8F:A10A: the frame count runs the show out.
	if (++op.dc >= PB_OP_LEN)
		return 1;
	if (op.d2 == 0) {
		if (op.step < PB_OP_SCRIPT_N) {
			// 8F:A1A5: the next card and its frames; at step
			// PB_OP_SWAP_AT BOB's palette and the O.
			op.map = (int8_t) pb_op_script[op.step].map;
			op.d2 = pb_op_script[op.step].frames;
			if (++op.step == PB_OP_SWAP_AT) {
				for (i = 0; i < 20; ++i)
					op.pal[i] = pb_op_pal[1][i];
				op.swapped = 1;
				OpPalette();
			}
		} else {
			// 8F:A12F: the two logo cards, alternating; the dots
			// take the letters' slots the first time.
			op.at_end = 1;
			op.map = (int8_t) (PB_OP_LOGO_MAP + op.alt);
			op.alt ^= 1;
			op.d2 = PB_OP_LOGO_FRAMES;
		}
		op.dirty = 1;
	}
	// 8F:A20B: the countdown, and the blink list toggling TM's OBJ.
	--op.d2;
	if (op.d6 == 0 && op.d8 < PB_OP_BLINK_N) {
		op.d6 = (int16_t) pb_op_blink[op.d8++];
		op.obj_on ^= 1;
		op.dirty = 1;
	}
	--op.d6;
	// 8F:A23E: from PB_OP_FADE_AT the logo's row steps up toward the
	// title's and the card's entries toward the grey; at
	// PB_OP_LAYERS_AT the layers and colour math switch.
	if (op.dc >= PB_OP_FADE_AT) {
		if (!op.logo_vis) {
			op.logo_vis = 1;
			op.dirty = 1;
		}
		for (i = 0; i < 16; ++i)
			op.pal[PB_OP_LOGO_ROW * 16 + i] = OpUpToward(
			    op.pal[PB_OP_LOGO_ROW * 16 + i], pb_op_logo_pal[i]);
		for (i = 0; i < PB_OP_CARD_FADE_N; ++i)
			op.pal[PB_OP_CARD_FADE_FROM + i] = OpToward(
			    op.pal[PB_OP_CARD_FADE_FROM + i], PB_OP_GREY);
		if (op.dc == PB_OP_LAYERS_AT) {
			op.half = 1;
			op.dirty = 1;
		}
		OpPalette();
	}
	return 0;
}

#if !LP_TITLE_STILL
// The title's starfield on BG1 (docs/perf.md pass 55). The SNES has it
// on BG2: a 32x32 map scrolled a pixel a frame both ways, and twinkling
// by swapping the whole map between two ROM pages every sixteen frames.
// Both are the Loopy's to do here as there: the scroll register moves
// the map, and the swap rewrites it -- the cells that differ, the rows
// that hold them going up in the next blank. The port used to bake both
// pages into 256-row images and restore the scrolled one over the whole
// screen every frame, 17 ms of copy on the console, which is why
// TITLESTILL stood the field still (docs/assets.md item 5).
#define TITLE_STAR_CELL 512

static void TitleStarsBg(void)
{
	// Page B goes up first: the counter starts at 0, and 8F:A4BA takes
	// the +0x800 branch for it.
	const int p = ((title_bg_tick >> 4) & 1) ? 0 : 1;
	unsigned ty, tx;

	if (p != title_page) {
		title_page = p;
		for (ty = 0; ty < 32; ++ty)
			for (tx = 0; tx < 32; ++tx) {
				uint16_t w = pb_tt_star_map[p][ty][tx];

				LP_Bg1Cell(tx, ty,
				           LP_BG_CELL(TITLE_STAR_CELL + (w & 0x3FF)
				                      - PB_TT_STAR_FIRST,
				                      tt_grp_row[(w >> 10) & 7],
				                      (w >> 14) & 1, (w >> 15) & 1));
			}
	}
	// INC $036A (HOFS: the content goes left) and DEC $0364 (VOFS: it
	// goes down), 8F:A4F7.
	LP_Bg1Scroll((uint16_t) (title_bg_tick & 255u),
	             (uint16_t) ((256u - title_bg_tick % 256u) & 255u));
}
#endif

// Leaving the title: BG1 emptied, for the menu and the game that put
// their own cells on it.
static void TitleLeave(void)
{
#if !LP_TITLE_STILL
	unsigned i;

	for (i = 0; i < 1024; ++i)
		LP_Bg1Cell(i % 32, i / 32, 0);
	LP_Bg1Scroll(0, 0);
	title_page = -1;
#endif
}

static void TitleBuild(void)
{
	unsigned r, i;
	int ty, tx;

	// 8F:9EF4: the title module enters with the music off. The music
	// starts with the character cards (8F:A0ED), not here: a title
	// reached by skipping the intro is silent.
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);

	for (r = 0; r < 4; ++r)
		for (i = 1; i < 16; ++i)
			LP_PalSet(r * 16 + i, pb_tt_bg_pal[r][i]);
	LP_PalSet(0x40, PB_TT_BG_COLOR);
	for (i = 1; i < 4; ++i)
		LP_PalSet(0x44 + i, pb_tt_text_pal[i]);
	for (r = 0; r < 3; ++r)
		for (i = 1; i < 16; ++i)
			LP_PalSet(0x80 + r * 16 + i, pb_tt_obj_pal[r][i]);

#if LP_TITLE_STILL
	{
		unsigned p;

		for (p = 0; p < 2; ++p) {
			uint8_t *img = p ? star_img_b : backdrop_img;

			for (ty = 0; ty < 32; ++ty)
				for (tx = 0; tx < 32; ++tx) {
					uint16_t w = pb_tt_star_map[p][ty][tx];
					unsigned rel = (w & 0x3FF)
					               - PB_TT_STAR_FIRST;

					BakeCellTo(img, LP_FB_W, BD_IMG_ROWS,
					           pb_tt_star_cells[rel],
					           tx * 8, ty * 8,
					           tt_grp_row[(w >> 10) & 7]
					               * 16u,
					           (w >> 14) & 1,
					           (w >> 15) & 1, 0x40);
				}
		}
	}

	LogoBake(0);

	LP_FbBackdropWrap(backdrop_img, 256);
#else
	(void) ty;
	(void) tx;
	// The starfield is BG1 (pass 55): its eleven cells straight from
	// ROM, on the palslots of their own rows (banks 0..3 as they are).
	// The bake filled colour 0 with entry 0x40, but the cells have no
	// colour-0 pixel, so the field covers the screen and the Loopy's
	// backdrop never shows through it. Everything else on the screen
	// that never moves -- the logo, the shadows, the text -- is
	// composed once into a see-through backdrop over it, as TITLESTILL
	// does over its still field.
	LP_TileUploadLater(TITLE_STAR_CELL, pb_tt_star_cells,
	                   sizeof pb_tt_star_cells / sizeof pb_tt_star_cells[0]);
	LP_BgSubpal(1, 0, 1, 2, 3);
	title_page = -1;
	title_bg_tick = 0;
	TitleStarsBg();
	LogoBake(0);
	memset(backdrop_img, 0, sizeof backdrop_img);
	LP_FbBackdrop(backdrop_img);
	LP_FbClear();
	TitleDrawStatic();
	memcpy(scene_img, LP_Fb(), sizeof scene_img);
	LP_FbBackdropAdopt(scene_img);
#endif
	bd_theme = -1;
	memset(tt_anim, 0, sizeof tt_anim);
	title_tick = 0;
#if LP_TITLE_STILL
	// With the starfield still, everything that does not move -- the
	// logo, the shadows and the text -- is composed once over it here
	// and the result adopted as the backdrop, as the game does with
	// its field. The logo alone was 1,600 runs and a touch each, every
	// frame: on the console that is the whole of a field and more,
	// and the characters' scripts stepped once per frame drawn. Now a
	// title frame is the two characters and the blinking line.
	LP_FbClear();
	TitleDrawStatic();
	memcpy(scene_img, LP_Fb(), sizeof scene_img);
	LP_FbBackdropAdopt(scene_img);
#if LP_TITLE_STARS
	TitleStarsFind();
#endif
#endif
}

// The logo is a separate static layer on the original (BG1; the
// starfield scrolls behind it on the title, and the opening's cards
// sit under it while it fades in), so it renders into its own buffer
// and blits as horizontal runs. The title compacts the SNES palette
// rows it uses (tt_grp_row); the opening keeps the SNES numbering, its
// card palettes being rows 0..1 and the logo's row 2.
static void LogoBake(int snes_rows)
{
	int ty, tx;

	memset(logo_px, 0, sizeof logo_px);
	for (ty = 0; ty < PB_TT_LOGO_H; ++ty)
		for (tx = 0; tx < PB_TT_LOGO_W; ++tx) {
			uint16_t w = pb_tt_logo_map[ty][tx];
			unsigned n = w & 0x3FF;

			if (!n || n > PB_TT_NLOGO)
				continue;
			BakeCellTo(logo_px, PB_TT_LOGO_W * 8, PB_TT_LOGO_H * 8,
			           pb_tt_logo_cells[n - 1], tx * 8, ty * 8,
			           (snes_rows ? ((w >> 10) & 7u)
			                      : tt_grp_row[(w >> 10) & 7]) * 16u,
			           (w >> 14) & 1, (w >> 15) & 1, 0);
		}
	n_logo_runs = 0;
	for (ty = 0; ty < PB_TT_LOGO_H * 8; ++ty) {
		int x = 0, w8 = PB_TT_LOGO_W * 8;

		while (x < w8 && n_logo_runs < (int) (sizeof logo_runs
		                                      / sizeof logo_runs[0])) {
			int s;

			while (x < w8 && !logo_px[ty * w8 + x])
				++x;
			if (x >= w8)
				break;
			s = x;
			while (x < w8 && logo_px[ty * w8 + x])
				++x;
			logo_runs[n_logo_runs].y = (uint8_t) ty;
			logo_runs[n_logo_runs].x = (uint8_t) s;
			logo_runs[n_logo_runs].len = (uint8_t) (x - s);
			++n_logo_runs;
		}
	}
}

// The logo's runs into the frame at its BG1 cell (PB_TT_LOGO_C/R).
static void LogoDraw(void)
{
	uint8_t *fb = LP_Fb();
	unsigned i;

	for (i = 0; i < (unsigned) n_logo_runs; ++i) {
		unsigned y = PB_TT_LOGO_R * 8u + logo_runs[i].y;
		unsigned x = PB_TT_LOGO_C * 8u + logo_runs[i].x;

		LP_FbTouch((int) x, (int) y, logo_runs[i].len, 1);
		memcpy(fb + y * LP_FB_W + x,
		       logo_px + logo_runs[i].y * PB_TT_LOGO_W * 8
		           + logo_runs[i].x,
		       logo_runs[i].len);
	}
}

static void DrawFontText(const char *s, int x, int y, unsigned pal)
{
	for (; *s; ++s, x += 8) {
		unsigned g = (unsigned) *s - 0x20;

		if (g && g < 96)
			LP_FbSprite((const uint8_t (*)[32]) pb_tt_font[g],
			            0, x, y, pal, 0);
	}
}

static void DrawTitleText(const char *s, int x, int y)
{
	DrawFontText(s, x, y, 0x44);
}

// ---------------------------------------------------------------------
// Frame-time profiler (build with PROFILE=1).
//
// The port draws every frame in software -- LP_FbClear() restores the
// whole 256x224 backdrop, then every bubble, sprite, digit and frame
// cell is composited into the framebuffer a pixel at a time -- and only
// the final blit to VRAM is hardware. That is the thing to measure
// before optimising any of it, because the four candidates want
// completely different fixes.
//
// LP_ClockTicks() runs off ITU1 at LP_CLOCK_TICK_MS, which is coarse
// against a single phase but exact in aggregate: the per-phase deltas
// of a frame sum to the frame's own elapsed ticks, so accumulating them
// over a window and dividing once at the end is unbiased. Nothing is
// hidden -- the overlay's own cost is a phase like any other, and the
// phases add up to the frame.
#ifdef LP_PROFILE
enum { PF_LOGIC, PF_CLEAR, PF_FIELD, PF_SPRITES, PF_OVL, PF_PRESENT,
       PF_X1, PF_X2, PF_X3, PF_X4, PF_N };

#define PROF_WINDOW 64

static uint32_t prof_acc[PF_N], prof_mark, prof_frames;
// This frame's own phase deltas, and the sums over the frames that
// crossed a field (PROFT=3, pass 27): what a heavy frame is made of.
static uint32_t prof_frame_acc[PF_N], prof_over_acc[PF_N], prof_over_n;
// What kind of frame this was (0 cached, 1 patched, 2 rebuilt), and
// how many of the frames that crossed a field were each (pass 30).
static uint8_t prof_frame_kind;
// The sides whose ceiling came down this frame (a bit each, ScenePatch).
static uint8_t prof_frame_drop;
static uint32_t prof_over_patch, prof_over_rebuild;
// The cached frames among them alone (PROFT=5): their phase sums and
// their whole CPU time, so the budget of an aiming frame that tipped
// over the field can be read on the console.
static uint32_t prof_over0_acc[PF_N], prof_over0_cpu, prof_over0_n;
static uint32_t prof_lnhit, prof_lnall;
static uint32_t prof_held;   // strip hits held in place (pass 23)
static uint32_t prof_patch, prof_rebuild;
// The frame time is quantised to the display field, so the MEAN says
// less than the spread does: one frame in three going over the field
// costs a third of the frame rate however good the average is. `M` is
// the worst frame of the window and `B` the percentage that went over
// LP_CLOCK_TICK_MS * PROF_FIELD_TICKS.
#define PROF_FIELD_TICKS 8
// PROFFINE=1 (console only): the profiler reads the clock under the
// tick. With ticks alone, a phase that starts at a fixed point of a
// field-locked frame meets the 2 ms edge at only three phases (16.67
// mod 2 = 0.67), so a short phase reads 0, 667 or 1333 us a time and
// every column carries a third of a millisecond of alias (pass 28).
#ifdef LP_PROF_FINE
#define PROF_NOW() LP_ClockFine()
#define PROF_TENTHS(x) ((uint32_t) (x) / (LP_CLOCK_FINE_HZ / 10000u))
#define PROF_US(x) ((uint32_t) (x) / (LP_CLOCK_FINE_HZ / 1000000u))
#define PROF_FIELD (LP_CLOCK_FINE_HZ / 60u)
#else
#define PROF_NOW() LP_ClockTicks()
#define PROF_TENTHS(x) ((uint32_t) (x) * LP_CLOCK_TICK_MS * 10u)
#define PROF_US(x) ((uint32_t) (x) * LP_CLOCK_TICK_MS * 1000u)
#define PROF_FIELD PROF_FIELD_TICKS
#endif
static uint32_t prof_cpu, prof_max, prof_over;
static char prof_l1[36], prof_l2[32], prof_l3[32];

#if defined(LP_AUTOPILOT) || defined(LP_VSPLAY)
// A deterministic scene -- the autopilot's 1P round, SCENE=vs's match
// against the computer -- gets a cumulative third line as well: the
// phases summed over the first PROF_FREEZE_WINDOWS windows and then
// HELD, so two builds photographed at any moment after the freeze are
// read over the same frames. A window's mean is what those 64 frames
// happened to be doing (the tracer's length, a shot in flight, the
// banner), and two photographs of two builds are never of the same
// 64: the console read `C 26` for pass 19 and `C 34` for pass 20 that
// way while the game felt faster. Lower-case `t` while it still
// accumulates, upper-case `T` once it is held. 18 windows = 1152
// frames, one loop of the autopilot's script.
#define PROF_CUMULATIVE
#define PROF_FREEZE_WINDOWS 18
static uint32_t prof_tot[PF_N], prof_tot_frames;
static unsigned prof_windows;

// PROFT=2: the launcher furniture split five ways on that frozen line
// (pass 22). A second timer, beside the phase timer rather than inside
// it, so `Y` on a PROFT=1 build reads as before: S the strip copies (a
// versus hit's copy back, or the keep after a miss), G the wheel
// (versus; 1P's is `O`), A the pointer, L the crew, R the hatch and the
// balls.
// PS_TRACE and PS_TBAKE are the 1P tracer's two halves (the shot
// prediction, then the dots), PROFT=6.
// PS_GHIT..PS_GKEEP are the 1P wheel block's four steps (PROFT=9): the
// strip's hit test, the face copy or its refusal, the tile draw, the
// keep.
enum { PS_STRIP, PS_GEAR, PS_ARROW, PS_CREW, PS_REST, PS_TRACE, PS_TBAKE,
       PS_GHIT, PS_GFACE, PS_GDRAW, PS_GKEEP, PS_N };
static uint32_t sub_acc[PS_N], sub_tot[PS_N], sub_mark;
// This frame's own sub-timer deltas, and their sums over the cached
// frames that crossed a field (PROFT=6).
static uint32_t sub_frame[PS_N], prof_over0_sub[PS_N];
// How many times the pointer and the crew were drawn (PROFT=4, pass
// 27): the per-draw cost is the slot's ticks over the count.
static uint32_t sub_draws[2], sub_draws_tot[2];
// The boot bench (ProfBenchArrow, PROFT=4): us a draw of the pointer
// three ways, and whether the fine clock moves between ticks.
static uint32_t prof_bench[3];
// PROFT=10: microseconds a draw for the sprite primitives themselves,
// two thousand draws each at boot on the fine clock (ProfBenchPrims).
static uint32_t prof_prim[6];
// PROFT=11: the blit's and the clear's own primitives -- microseconds
// a DMA of 8, 32, 128 and 1024 words into VRAM, and a CPU copy of 256
// and 2048 bytes (ProfBenchDma).
static uint32_t prof_dma[6];
// PROFT=12: the bus itself -- cycles per longword load from RAM (L),
// per longword store (S), per load-and-store pair (C), per longword
// load from ROM (R), per byte load (B) and per word load (W), from
// hand-assembled loops run in RAM (ProfBenchBus). Instruction fetch
// and loop control are left in: I is 11, a cycle and a tenth each.
static uint32_t prof_bus[6];
// PROFT=13: LP_VideoStats summed over the counted frames.
static uint32_t prof_vstat[5];
// PROFT=14: VRAM from the CPU's side -- cycles per longword store into
// the page (V) and load from it (X), then a band of eight rows sent
// by LP_FbCopy2D against eight row DMAs, at 32 px (A, B) and 96 px
// (C, D), in microseconds a band (ProfBenchVram).
static uint32_t prof_vram[6];
// PROFT=15: a tile draw's parts, microseconds each (ProfBenchParts):
// the hash lookup (F), the mask rows without the touch (M), the touch
// with guards armed over the spot (T) and with none (U), a mask quad's
// rows (Q) and a ball's runs (B), both without the touch.
static uint32_t prof_parts[6];
static unsigned prof_fine_moves;
// ...and the CPU's own speed from work RAM: tenths of a cycle per
// instruction over a register-only loop, which every instruction-
// count estimate in docs/perf.md has assumed to be 10.
static unsigned prof_cyc_per_instr;
// PROFT=7: the 1P wheel's strip misses.
static uint32_t prof_gr_miss;
// PROFT=8: the pop effects' sprites (FxDraw's bursts and pop copies)
// this frame, their sum over the cached frames that crossed a field,
// and how many of those frames had any.
static uint32_t prof_frame_fx, prof_over0_fx, prof_over0_fxframes;

static void ProfSubBegin(void)
{
	sub_mark = PROF_NOW();
}

static void ProfSub(unsigned slot)
{
	uint32_t now = PROF_NOW();

	sub_acc[slot] += now - sub_mark;
	sub_frame[slot] += now - sub_mark;
	sub_mark = now;
}
#endif

static void ProfBegin(void)
{
	unsigned i;

	prof_mark = PROF_NOW();
	prof_frame_kind = 0;
	prof_frame_drop = 0;
	for (i = 0; i < PF_N; ++i)
		prof_frame_acc[i] = 0;
#ifdef PROF_CUMULATIVE
	for (i = 0; i < PS_N; ++i)
		sub_frame[i] = 0;
	prof_frame_fx = 0;
#endif
}

static void ProfAdd(unsigned slot)
{
	uint32_t now = PROF_NOW();
	uint32_t d = now - prof_mark;

	prof_acc[slot] += d;
	prof_frame_acc[slot] += d;
	// The present is a wait, not a cost, so the per-frame figures
	// M and B below leave it out: what decides the frame rate is
	// how much WORK a frame did against the display field.
	if (slot != PF_PRESENT)
		prof_cpu += d;
	prof_mark = now;
}

// Tenths of a millisecond per frame, for the window just closed.
static unsigned ProfTenths(unsigned slot)
{
	return (unsigned) (PROF_TENTHS(prof_acc[slot])
	                   / (prof_frames ? prof_frames : 1u));
}

static void ProfBake(void);
static int ScenePatchTop(int h);

#ifdef LP_PROFLOG
// PROFLOG=1 (pass 39): every window of the readout, and what the fight
// was doing over it, into SRAM after the game's own blocks -- so a
// console session can simply be played, dumped and read
// (tools/proflog.py) instead of photographed one window at a time. A
// ring: the header's count is every window written since boot, and
// window n sits in slot n % cap. The record goes first and the count
// after it, so a power cut loses at most the window being written.
// Version 2 (pass 45) logs every mode, not just the fight, and trades the
// boss's pose count and the constant frame count for the frames that
// patched or rebuilt the cached field and the frames with pop effects.
// Version 3 (pass 46) adds the window's worst frame taken apart: its own
// phases and what it was doing, because the windows' means could not say
// what made versus's 40 ms frames.
#define PLOG_MAGIC 0x50424C47u   // "PBLG"
#define PLOG_VERSION 3

typedef struct {
	uint32_t magic;
	uint16_t version, rec;   // record size in bytes
	uint16_t cap, nphase;    // slots in the ring, entries in ph[]
	uint32_t count;
} plog_hdr_t;

typedef struct {
	uint16_t ph[PF_N];   // tenths of a ms a frame, each phase slot
	uint16_t max;        // M: the worst frame's CPU work, tenths
	uint8_t over;        // B as a count: frames over one field, of 64
	uint8_t aim;         // frames on which an aim moved
	uint8_t shot;        // frames with a shot in flight
	uint8_t rain;        // frames with a volley or garbage rising
	uint8_t hurry;       // frames with a hurry banner up
	uint8_t card;        // frames with a card, panel or round-end banner
	uint8_t balls;       // occupied cells at the window's end (both
	                     // fields in versus, the cage in the fight)
	uint8_t flags;       // 1 boss round, 2 won, 4 lost, 8 boss dying,
	                     // 16 versus, 32 1P, 64 CHALLENGE, 128 demo
	uint8_t patch;       // frames that patched or rebuilt the field
	uint8_t fx;          // frames with pop effects running
	uint16_t worst[PF_N]; // the worst frame's own phases, tenths
	uint8_t wkind;       // and what it was doing (PLOG_W_*)
	uint8_t wdrop;       // ...and the sides whose ceiling came down in it
	                     // (bit 0 1P, bit 1 2P: their whole field patched)
} plog_rec_t;

// wkind: the field's cache that frame (0 held, 1 patched, 2 rebuilt) in
// the low two bits, then what was up.
#define PLOG_W_FX 0x04
#define PLOG_W_SHOT 0x08
#define PLOG_W_CARD 0x10
#define PLOG_W_RAIN 0x20
#define PLOG_W_AIM 0x40
#define PLOG_W_HURRY 0x80

typedef char plog_hdr_size[sizeof(plog_hdr_t) == 16 ? 1 : -1];
typedef char plog_rec_size[sizeof(plog_rec_t) == 4 * PF_N + 14 ? 1 : -1];

#define PLOG_FIRST (LP_SAVE_OFF_PROFLOG + sizeof(plog_hdr_t))
#define PLOG_CAP ((LP_SAVE_SIZE - PLOG_FIRST) / sizeof(plog_rec_t))

static plog_hdr_t plog_hdr;
static plog_rec_t plog_cur;
static int plog_last_aim[2];
static uint8_t plog_frame_kind;   // this frame's wkind, from ProfLogFrame

// ProfEnd, on a frame that is the window's worst so far.
static void ProfLogWorst(void)
{
	unsigned i;

	for (i = 0; i < PF_N; ++i)
		plog_cur.worst[i] = (uint16_t) PROF_TENTHS(prof_frame_acc[i]);
	plog_cur.wkind = plog_frame_kind;
	plog_cur.wdrop = prof_frame_drop;
}

static void ProfLogReset(void)
{
	memset(&plog_hdr, 0, sizeof plog_hdr);
	plog_hdr.magic = PLOG_MAGIC;
	plog_hdr.version = PLOG_VERSION;
	plog_hdr.rec = sizeof(plog_rec_t);
	plog_hdr.cap = (uint16_t) PLOG_CAP;
	plog_hdr.nphase = PF_N;
	LP_SaveRaw(LP_SAVE_OFF_PROFLOG, &plog_hdr, sizeof plog_hdr);
	memset(&plog_cur, 0, sizeof plog_cur);
}

// Once a committed frame (defined with the main loop, where the state it
// reads is in scope).
static void ProfLogFrame(void);
static unsigned ProfLogBalls(void);

static unsigned ProfTenths(unsigned slot);

static void ProfLogWindow(void)
{
	unsigned i, slot;

	for (i = 0; i < PF_N; ++i)
		plog_cur.ph[i] = (uint16_t) ProfTenths(i);
	plog_cur.max = (uint16_t) PROF_TENTHS(prof_max);
	plog_cur.over = (uint8_t) prof_over;
	plog_cur.balls = (uint8_t) ProfLogBalls();
	slot =(unsigned) (plog_hdr.count % PLOG_CAP);
	LP_SaveRaw(PLOG_FIRST + slot * sizeof(plog_rec_t), &plog_cur,
	           sizeof plog_cur);
	++plog_hdr.count;
	LP_SaveRaw(LP_SAVE_OFF_PROFLOG, &plog_hdr, sizeof plog_hdr);
	memset(&plog_cur, 0, sizeof plog_cur);
}
#define PROF_LOG_FRAME() ProfLogFrame()
#else
#define PROF_LOG_FRAME() ((void) 0)
#endif

static void ProfEnd(void)
{
	unsigned i, total = 0;
	uint32_t d = prof_cpu;

	prof_cpu = 0;
	if (d > prof_max) {
		prof_max = d;
#ifdef LP_PROFLOG
		ProfLogWorst();
#endif
	}
	if (d > PROF_FIELD) {
		++prof_over;
#ifdef PROF_CUMULATIVE
		if (prof_windows < PROF_FREEZE_WINDOWS) {
			++prof_over_n;
			for (i = 0; i < PF_N; ++i)
				prof_over_acc[i] += prof_frame_acc[i];
			if (prof_frame_kind == 2)
				++prof_over_rebuild;
			else if (prof_frame_kind == 1)
				++prof_over_patch;
			else {
				++prof_over0_n;
				prof_over0_cpu += d;
				for (i = 0; i < PF_N; ++i)
					prof_over0_acc[i] += prof_frame_acc[i];
				for (i = 0; i < PS_N; ++i)
					prof_over0_sub[i] += sub_frame[i];
				prof_over0_fx += prof_frame_fx;
				if (prof_frame_fx)
					++prof_over0_fxframes;
			}
		}
#endif
	}
	if (++prof_frames < PROF_WINDOW)
		return;
#ifdef LP_PROFLOG
	ProfLogWindow();
#endif
	for (i = 0; i < PF_N; ++i)
		total += ProfTenths(i);
	// Frames a second, straight from the frame time rather than
	// inferred from a display-sync model: FRM is tenths of a ms.
	// `K` is what the clear left alone a frame under strips about to be
	// copied back, in KB (pass 13); `H` the launcher strip's hit rate,
	// moved up here from the third line, which the HUD row covers.
	(void) LP_FbSkipPromises();
	// `K` is held strip hits per frame since pass 23 (it was KB the
	// clear skipped, which the held strips make moot).
	snprintf(prof_l1, sizeof prof_l1, "FRM%4u L%3u C%3u F%3u K%2u H%3u",
	         total, ProfTenths(PF_LOGIC), ProfTenths(PF_CLEAR),
	         total ? 10000u / total : 0u,
	         (unsigned) (prof_held / PROF_WINDOW),
	         prof_lnall ? 100u * prof_lnhit / prof_lnall : 0u);
	prof_held = 0;
	snprintf(prof_l2, sizeof prof_l2, "D%4u S%4u P%4u M%4u B%3u",
	         ProfTenths(PF_FIELD), ProfTenths(PF_SPRITES),
	         ProfTenths(PF_PRESENT),
	         (unsigned) (PROF_TENTHS(prof_max)),
	         100u * prof_over / PROF_WINDOW);
	prof_max = prof_over = 0;
	// `O` is the 1P wheel (strip copy or recompose); the patch/rebuild
	// count it displaced is still kept in prof_patch / prof_rebuild.
	snprintf(prof_l3, sizeof prof_l3, "X%4u Y%4u Z%4u W%4u O%4u",
	         ProfTenths(PF_X1), ProfTenths(PF_X2), ProfTenths(PF_X3),
	         ProfTenths(PF_X4), ProfTenths(PF_OVL));
#ifdef PROF_CUMULATIVE
	if (prof_windows < PROF_FREEZE_WINDOWS) {
		for (i = 0; i < PF_N; ++i)
			prof_tot[i] += prof_acc[i];
		for (i = 0; i < PS_N; ++i)
			sub_tot[i] += sub_acc[i];
		{
			uint32_t vs[5];

			LP_VideoStats(vs);
			for (i = 0; i < 5; ++i)
				prof_vstat[i] += vs[i];
		}
		sub_draws_tot[0] += sub_draws[0];
		sub_draws_tot[1] += sub_draws[1];
		prof_tot_frames += prof_frames;
		++prof_windows;
	}
	for (i = 0; i < PS_N; ++i)
		sub_acc[i] = 0;
	sub_draws[0] = sub_draws[1] = 0;
	{
		// Tenths of a millisecond a frame over every frame counted
		// so far: the whole frame, then the clear, the launcher
		// furniture, the field and the DMA blit -- or, PROFT=2, the
		// launcher furniture and its five parts.
		uint32_t n = prof_tot_frames ? prof_tot_frames : 1u;
		unsigned t = 0;
		char held = prof_windows >= PROF_FREEZE_WINDOWS ? 'T' : 't';

		for (i = 0; i < PF_N; ++i)
			t += (unsigned) (PROF_TENTHS(prof_tot[i]) / n);
#if LP_PROFT == 4
		// The pointer and the crew, per draw: N draws per 100 frames,
		// then the mean microseconds of one draw of each.
		{
			uint32_t na = sub_draws_tot[0] ? sub_draws_tot[0] : 1u;
			uint32_t nc = sub_draws_tot[1] ? sub_draws_tot[1] : 1u;

			// N draws per 100 frames and A us a draw in play; then
			// the boot bench: B run path at 1P's offset, V at versus
			// P1's, R the cell path; F 1 = the fine clock moves
			// between ticks (9 = a tick build).
			// V gave way to I: tenths of a cycle per instruction of a
			// register-only loop run from work RAM.
			snprintf(prof_l3, sizeof prof_l3, "%c%3u A%4u B%4u I%3u R%4u F%u",
			         held == 'T' ? 'P' : 'p',
			         (unsigned) (sub_draws_tot[0] * 100u / n),
			         (unsigned) (PROF_US(sub_tot[PS_ARROW]) / na),
			         (unsigned) prof_bench[0], prof_cyc_per_instr,
			         (unsigned) prof_bench[2], prof_fine_moves);
			(void) t;
			(void) nc;
		}
#elif LP_PROFT == 15
		// Microseconds each: the hash lookup, a tile's mask rows,
		// the touch with guards over it and without, a quad's rows,
		// a ball's runs.
		snprintf(prof_l3, sizeof prof_l3, "F%3u M%3u T%3u U%3u Q%3u B%3u",
		         (unsigned) prof_parts[0], (unsigned) prof_parts[1],
		         (unsigned) prof_parts[2], (unsigned) prof_parts[3],
		         (unsigned) prof_parts[4], (unsigned) prof_parts[5]);
		(void) t;
		(void) held;
#elif LP_PROFT == 14
		// Cycles per longword store into VRAM and load from it, then
		// a band of eight rows by the CPU and by eight DMAs at 32 px
		// and at 96 px, microseconds.
		snprintf(prof_l3, sizeof prof_l3, "V%3u X%3u A%3u B%3u C%3u D%3u",
		         (unsigned) prof_vram[0], (unsigned) prof_vram[1],
		         (unsigned) prof_vram[2], (unsigned) prof_vram[3],
		         (unsigned) prof_vram[4], (unsigned) prof_vram[5]);
		(void) t;
		(void) held;
#elif LP_PROFT == 13
		// A frame's bytes: restored by the clear (R, tens), sent by
		// the blit (B, tens), the area the touches declared (T,
		// tens), dirty bands (N) and DMA transfers (D).
		snprintf(prof_l3, sizeof prof_l3, "R%4u B%4u T%4u N%3u D%3u",
		         (unsigned) (prof_vstat[0] / 10u / n),
		         (unsigned) (prof_vstat[1] / 10u / n),
		         (unsigned) (prof_vstat[2] / 10u / n),
		         (unsigned) (prof_vstat[3] / n),
		         (unsigned) (prof_vstat[4] / n));
		(void) t;
		(void) held;
#elif LP_PROFT == 12
		// Cycles per access with its instruction: longword load
		// from RAM, longword store, load-and-store pair, longword
		// load from ROM, byte load, word load.
		snprintf(prof_l3, sizeof prof_l3, "L%3u S%3u C%3u R%3u B%3u W%3u",
		         (unsigned) prof_bus[0], (unsigned) prof_bus[1],
		         (unsigned) prof_bus[2], (unsigned) prof_bus[3],
		         (unsigned) prof_bus[4], (unsigned) prof_bus[5]);
		(void) t;
		(void) held;
#elif LP_PROFT == 11
		// Microseconds each: a DMA of 8, 32, 128 and 1024 words into
		// VRAM, an LP_CopyEq of 256 and of 2048 bytes.
		snprintf(prof_l3, sizeof prof_l3, "A%3u B%3u C%3u D%4u E%3u F%3u",
		         (unsigned) prof_dma[0], (unsigned) prof_dma[1],
		         (unsigned) prof_dma[2], (unsigned) prof_dma[3],
		         (unsigned) prof_dma[4], (unsigned) prof_dma[5]);
		(void) t;
		(void) held;
#elif LP_PROFT == 10
		// Microseconds a draw at boot: mask tile (K), run tile (R),
		// mask quad (Q), LP_FbSpriteF quad (S), ball (B), 64x24
		// StripCopy (P).
		snprintf(prof_l3, sizeof prof_l3, "K%3u R%3u Q%3u S%3u B%3u P%3u",
		         (unsigned) prof_prim[0], (unsigned) prof_prim[1],
		         (unsigned) prof_prim[2], (unsigned) prof_prim[3],
		         (unsigned) prof_prim[4], (unsigned) prof_prim[5]);
		(void) t;
		(void) held;
#elif LP_PROFT == 9
		// The 1P wheel block over the heavy cached frames: the
		// strip's hit test (H), the face copy or its refusal (F),
		// the tile draw (D), the keep (K), and the block's phase O,
		// all in tenths of a millisecond.
		{
			uint32_t on = prof_over0_n ? prof_over0_n : 1u;

			snprintf(prof_l3, sizeof prof_l3, "%c%3u H%3u F%3u D%3u K%3u O%3u",
			         held == 'T' ? 'G' : 'g',
			         (unsigned) (prof_over0_n * 100u / n),
			         (unsigned) (PROF_TENTHS(prof_over0_sub[PS_GHIT]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_sub[PS_GFACE]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_sub[PS_GDRAW]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_sub[PS_GKEEP]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_OVL]) / on));
			(void) t;
		}
#elif LP_PROFT == 8
		// The heavy cached frames' S split: the sprite phase's
		// remainder (S: FxDraw and what DrawGameSprites does
		// outside X1..X3), the 1P wheel (O) and the shot balls
		// (Z), in tenths; then the pop effects' sprites a frame
		// (E, tenths of a sprite) and the share of those frames
		// that had any (B, per cent).
		{
			uint32_t on = prof_over0_n ? prof_over0_n : 1u;

			snprintf(prof_l3, sizeof prof_l3, "%c%3u S%3u O%3u Z%3u E%3u B%3u",
			         held == 'T' ? 'H' : 'h',
			         (unsigned) (prof_over0_n * 100u / n),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_SPRITES]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_OVL]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_X3]) / on),
			         (unsigned) (prof_over0_fx * 10u / on),
			         (unsigned) (prof_over0_fxframes * 100u / on));
			(void) t;
		}
#elif LP_PROFT == 7
		// The 1P wheel's faces, per 1000 frames: wheel-strip
		// misses (G), then of those the face copies (F), the
		// composes of a face not yet held (N) and the underlay
		// resets (R); and the mean wheel phase O in tenths.
		// Then the arena itself: KB used in the current half (U),
		// halves emptied so far (T), entries held (C) and run
		// sprites built per 1000 frames (B) -- the live set and
		// the churn.
		snprintf(prof_l3, sizeof prof_l3, "%c%4u U%4u T%4u C%4u B%4u",
		         held == 'T' ? 'G' : 'g',
		         (unsigned) (prof_gr_miss * 1000u / n),
		         (unsigned) (rs_used / 1024u), rs_turns, rs_count,
		         (unsigned) (prof_rs_built * 1000u / n));
		(void) t;
#elif LP_PROFT == 6
		// The same frames' other half: their mean logic phase (L),
		// the flight-and-tracer phase X1 (X), the tracer's shot
		// prediction (T) and its dots (K) within it, and the sprites,
		// overlay and shot-ball phases together (S).
		{
			uint32_t on = prof_over0_n ? prof_over0_n : 1u;

			snprintf(prof_l3, sizeof prof_l3, "%c%3u L%3u X%3u T%3u K%3u S%3u",
			         held == 'T' ? 'H' : 'h',
			         (unsigned) (prof_over0_n * 100u / n),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_LOGIC]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_X1]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_sub[PS_TRACE]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_sub[PS_TBAKE]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_SPRITES]
			                                 + prof_over0_acc[PF_OVL]
			                                 + prof_over0_acc[PF_X3]) / on));
			(void) t;
		}
#elif LP_PROFT == 5
		// The CACHED frames that crossed a field (neither rebuilt nor
		// patched): their share of all frames, then their mean field,
		// clear, launcher and blit phases and the rest of their
		// CPU time (logic, sprites, overlay), in tenths of a ms.
		{
			uint32_t on = prof_over0_n ? prof_over0_n : 1u;
			uint32_t rest = prof_over0_cpu;
			uint32_t shown = prof_over0_acc[PF_FIELD] + prof_over0_acc[PF_CLEAR]
			               + prof_over0_acc[PF_X2] + prof_over0_acc[PF_X4];

			rest = rest > shown ? rest - shown : 0;
			snprintf(prof_l3, sizeof prof_l3, "%c%3u D%3u C%3u Y%3u W%3u L%3u",
			         held == 'T' ? 'H' : 'h',
			         (unsigned) (prof_over0_n * 100u / n),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_FIELD]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_CLEAR]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_X2]) / on),
			         (unsigned) (PROF_TENTHS(prof_over0_acc[PF_X4]) / on),
			         (unsigned) (PROF_TENTHS(rest) / on));
			(void) t;
		}
#elif LP_PROFT == 3
		// The frames that crossed a field: their share of all
		// frames, then the share of THEM that were scene rebuilds
		// (R) and scene patches (P), then their mean field, clear
		// and launcher phases in tenths of a millisecond.
		{
			uint32_t on = prof_over_n ? prof_over_n : 1u;

			snprintf(prof_l3, sizeof prof_l3, "%c%3u R%3u P%3u D%3u C%3u Y%3u",
			         held == 'T' ? 'O' : 'o',
			         (unsigned) (prof_over_n * 100u / n),
			         (unsigned) (prof_over_rebuild * 100u / on),
			         (unsigned) (prof_over_patch * 100u / on),
			         (unsigned) (PROF_TENTHS(prof_over_acc[PF_FIELD]) / on),
			         (unsigned) (PROF_TENTHS(prof_over_acc[PF_CLEAR]) / on),
			         (unsigned) (PROF_TENTHS(prof_over_acc[PF_X2]) / on));
			(void) t;
		}
#elif LP_PROFT == 2
		snprintf(prof_l3, sizeof prof_l3, "%c%3u S%3u G%3u A%3u L%3u R%3u",
		         held == 'T' ? 'Y' : 'y',
		         (unsigned) (PROF_TENTHS(prof_tot[PF_X2]) / n),
		         (unsigned) (PROF_TENTHS(sub_tot[PS_STRIP]) / n),
		         (unsigned) (PROF_TENTHS(sub_tot[PS_GEAR]) / n),
		         (unsigned) (PROF_TENTHS(sub_tot[PS_ARROW]) / n),
		         (unsigned) (PROF_TENTHS(sub_tot[PS_CREW]) / n),
		         (unsigned) (PROF_TENTHS(sub_tot[PS_REST]) / n));
		(void) t;
#else
		// `U` is the CPU's share of the frame (the frame less the
		// vblank wait): what has to fit in a field.
		snprintf(prof_l3, sizeof prof_l3, "%c%4u U%4u C%4u Y%4u W%4u",
		         held, t,
		         t - (unsigned) (PROF_TENTHS(prof_tot[PF_PRESENT]) / n),
		         (unsigned) (PROF_TENTHS(prof_tot[PF_CLEAR]) / n),
		         (unsigned) (PROF_TENTHS(prof_tot[PF_X2]) / n),
		         (unsigned) (PROF_TENTHS(prof_tot[PF_X4]) / n));
#endif
	}
#endif
	prof_lnhit = prof_lnall = 0;
	prof_patch = prof_rebuild = 0;
	ProfBake();
	for (i = 0; i < PF_N; ++i)
		prof_acc[i] = 0;
	prof_frames = 0;
}

// The readout goes into the BACKDROP, once a window, not into the frame
// every frame. Two reasons: the glyphs are transparent inside, so over
// the playfield a 0 reads as whatever bubble is behind it (that misread
// cost an afternoon); and at 9 ms a frame the overlay was itself moving
// which vblank the frame landed on, which is the one thing this is
// supposed to measure. The clear reproduces it for free.
#define PROF_STRIP_H 32

static void ProfBake(void)
{
	static const char *const line[3] = { prof_l1, prof_l2, prof_l3 };
	// Rows 8, 16 and 24: a TV's overscan hides row 0, and the HUD
	// row (16) is free in a PROFILE build because DrawHud, DrawWins
	// and DrawHudChallenge stand down in it. The playfield starts
	// at y 32.
	static const int prof_row[3] = { 8, 16, 24 };
	unsigned i;
	int x, y;

	LP_PalSet(0x03, RGB555(0, 0, 0));
	memset(backdrop_img, 0x03, (size_t) LP_FB_W * PROF_STRIP_H);
	for (i = 0; i < 3; ++i) {
		const char *s = line[i];

		y = prof_row[i];
		for (x = 0; *s; ++s, x += 8) {
			unsigned g = (unsigned) *s - 0x20;

			if (g && g < 96)
				BakeCell(pb_tt_font[g], x, y, CARD_PAL_BASE, 0, 0, 0);
		}
	}
	// The readout goes into the backdrop, which the playfield cache
	// has already copied and the partial clear no longer repaints
	// wholesale. Over a live cache the strip is patched into it, as a
	// landing is (pass 44); it used to drop the cache, and the rebuild
	// that followed was every window's worst frame -- `M` read the
	// instrument, and `B` carried a frame in 64 of it. Anywhere else,
	// drop it and repaint the lot as before.
	if (!ScenePatchTop(PROF_STRIP_H)) {
		SceneCacheDrop();
		LP_FbTouchAll();
	}
}

#define PROF_BEGIN() ProfBegin()
#define PROF_ADD(s) ProfAdd(s)
#define PROF_DRAW() ((void) 0)
#define PROF_END() ProfEnd()
#ifdef PROF_CUMULATIVE
#define PROF_SUB_BEGIN() ProfSubBegin()
#define PROF_SUB(s) ProfSub(s)
#else
#define PROF_SUB_BEGIN() ((void) 0)
#define PROF_SUB(s) ((void) 0)
#endif
#else
#define PROF_BEGIN() ((void) 0)
#define PROF_ADD(s) ((void) 0)
#define PROF_DRAW() ((void) 0)
#define PROF_END() ((void) 0)
#define PROF_LOG_FRAME() ((void) 0)
#define PROF_SUB_BEGIN() ((void) 0)
#define PROF_SUB(s) ((void) 0)
// BLITTEST times its pointer routines with the tick clock.
#define PROF_US(x) ((uint32_t) (x) * LP_CLOCK_TICK_MS * 1000u)
#endif

// ---------------------------------------------------------------------
// Blitter self-test (build with BLITTEST=1).
//
// The compositing primitives are the one place in the port where a
// rewrite for speed can silently change what is drawn, and the screens
// that would show it are not reproducible frame for frame -- ENTROPY()
// reads the raster, and optimising the frame changes the frame rate.
// So this drives every primitive over a fixed script that includes each
// flip and every clipping edge, and checksums the framebuffer. A change
// that is meant to be invisible must leave the number alone.
#ifdef LP_BLITTEST
// The primitives exactly as they were before the pass in docs/perf.md:
// a pixel at a time, bounds-tested per pixel. Kept here so one build can
// render the same script both ways and compare, rather than relying on
// screenshots of scenes that are not reproducible.
static void RefSpriteF(const uint8_t (*cells)[32], int size16, int x, int y,
                       unsigned pal, int hflip, int vflip)
{
	uint8_t *fb = LP_Fb();
	int w = size16 ? 16 : 8;
	int px, py;

	for (py = 0; py < w; ++py) {
		int yy = y + py;
		int sy = vflip ? (w - 1 - py) : py;
		uint8_t *row;

		if (yy < 0 || yy >= LP_FB_H)
			continue;
		row = fb + yy * LP_FB_W;
		for (px = 0; px < w; ++px) {
			int sx = hflip ? (w - 1 - px) : px;
			int q = ((sx >> 3) & 1) | (((sy >> 3) & 1) << 1);
			int cx = sx & 7, cy = sy & 7;
			uint8_t b = cells[q][cy * 4 + (cx >> 1)];
			uint8_t i = (cx & 1) ? (b & 0xF) : (uint8_t) (b >> 4);
			int xx = x + px;

			if (i && xx >= 0 && xx < LP_FB_W)
				row[xx] = (uint8_t) (pal + i);
		}
	}
}

static void RefBakeCellTo(uint8_t *dst, int stride, int rows,
                          const uint8_t cell[32], int x, int y, unsigned pal,
                          int hf, int vf, uint8_t fill)
{
	int px, py;

	for (py = 0; py < 8; ++py) {
		uint8_t *row;
		const uint8_t *cd = cell + (vf ? 7 - py : py) * 4;

		if (y + py < 0 || y + py >= rows)
			continue;
		row = dst + (y + py) * stride;
		for (px = 0; px < 8; ++px) {
			int sx = hf ? 7 - px : px;
			uint8_t b = cd[sx >> 1];
			uint8_t c = (sx & 1) ? (b & 0xF) : (uint8_t) (b >> 4);

			if (x + px < 0 || x + px >= stride)
				continue;
			if (c)
				row[x + px] = (uint8_t) (pal + c);
			else if (fill)
				row[x + px] = fill;
		}
	}
}

// Only the canvas path: the script never passes a code the orb branch
// would take.
static void RefCanvasBall(uint8_t code, int x, int y)
{
	const uint8_t (*art)[PB_CANVAS_W];
	uint8_t *fb = LP_Fb();
	unsigned base = BALL_PAL_BASE, mask = 0xFF;
	int px, py;

	if (code & PB_CELL_GREY) {
		code &= (uint8_t) ~PB_CELL_GREY;
		base = OVER_PAL_BASE;
		mask = 0x0F;
	}
	art = pb_ball_canvas[pb_code_art[code & 0xF]];
	for (py = 0; py < PB_CANVAS_H; ++py) {
		uint8_t *row;

		if (y + py < 0 || y + py >= LP_FB_H)
			continue;
		row = fb + (y + py) * LP_FB_W;
		for (px = 0; px < PB_CANVAS_W; ++px) {
			uint8_t v = art[py][px];

			if (v && x + px >= 0 && x + px < LP_FB_W)
				row[x + px] = (uint8_t) (base + (v & mask));
		}
	}
}

// Defined further down, past the scene and versus code.
static void GaugeCell(unsigned ch, int x, int y, int vf);
static void DrawArrow(int aim);
static void RefArrow(int aim);
static void TotalCell(unsigned ch, int hf, int x, int y);
static void CeilCell(unsigned theme, uint16_t wv, int x, int y);
static void DrawRingBall(int x, int y);

// The three cell painters lp_main.c keeps for its own char formats,
// also as they were: the versus gauge (8bpp, v-flip only), the TOTAL
// panel (4bpp, h-flip only, and it never clipped) and the ceiling.
static void RefGaugeCell(unsigned ch, int x, int y, int vf)
{
	const uint8_t *art = pb_vsg_px[ch];
	uint8_t *fb = LP_Fb();
	int px, py;

	for (py = 0; py < 8; ++py) {
		uint8_t *row;

		if (y + py < 0 || y + py >= LP_FB_H)
			continue;
		row = fb + (y + py) * LP_FB_W + x;
		for (px = 0; px < 8; ++px) {
			unsigned v = art[(vf ? 7 - py : py) * 8 + px];

			if (v)
				row[px] = (uint8_t) (VSG_PAL_BASE + v
				                     - PB_VSG_PAL_FIRST);
		}
	}
}

static void RefTotalCell(unsigned ch, int hf, int x, int y)
{
	const uint8_t *cd = pb_vst_cells[ch];
	uint8_t *fb = LP_Fb();
	int px, py;

	for (py = 0; py < 8; ++py) {
		uint8_t *row = fb + (y + py) * LP_FB_W + x;

		for (px = 0; px < 8; ++px) {
			unsigned sx = (unsigned) (hf ? 7 - px : px);
			uint8_t b = cd[py * 4 + (sx >> 1)];
			unsigned v = (sx & 1) ? (b & 0xF) : (unsigned) (b >> 4);

			if (v)
				row[px] = (uint8_t) (FRAME_PAL_BASE
				                     + PB_VST_PAL * 16 + v);
		}
	}
}

static void RefCeilCell(unsigned theme, uint16_t wv, int x, int y)
{
	unsigned c = wv & 0x3FF;
	int hf = (wv >> 14) & 1, vf = (wv >> 15) & 1;
	const uint8_t *art;
	uint8_t *fb = LP_Fb();
	int px, py;

	if (c < PB_CL_CHAR_FIRST)
		return;
	art = pb_cl_px[pb_cl_off[theme] + (c - PB_CL_CHAR_FIRST)];
	for (py = 0; py < 8; ++py) {
		int sy = vf ? 7 - py : py;
		uint8_t *row;

		if (y + py < PB_CL_TOP_Y || y + py >= LP_FB_H)
			continue;
		row = fb + (y + py) * LP_FB_W + x;
		for (px = 0; px < 8; ++px) {
			unsigned v = art[sy * 8 + (hf ? 7 - px : px)];

			if (v)
				row[px] = (uint8_t) (FRAME_PAL_BASE + v);
		}
	}
}

static void RefRingBall(int x, int y)
{
	uint8_t *fb = LP_Fb();
	int px, py;

	for (py = 0; py < PB_BOSS_RING_H; ++py) {
		uint8_t *row;

		if (y + py < 0 || y + py >= LP_FB_H)
			continue;
		row = fb + (y + py) * LP_FB_W;
		for (px = 0; px < PB_BOSS_RING_W; ++px) {
			uint8_t v = pb_boss_ring_art[py][px];

			if (v && x + px >= 0 && x + px < LP_FB_W)
				row[x + px] = (uint8_t) (RING_PAL_BASE + v);
		}
	}
}

static void RefFrameCell(unsigned theme, uint16_t wv, int x, int y,
                         int ymin, int ymax)
{
	unsigned c = wv & 0x3FF, p = (wv >> 10) & 7;
	int hf = (wv >> 14) & 1, vf = (wv >> 15) & 1;
	int px, py;

	if (c == 0)
		return;
	for (py = 0; py < 8; ++py) {
		int sy = vf ? 7 - py : py;
		uint8_t *row;

		if (y + py < ymin || y + py >= ymax)
			continue;
		row = backdrop_img + (y + py) * LP_FB_W + x;
		for (px = 0; px < 8; ++px) {
			int sx = hf ? 7 - px : px;
			unsigned v;

			if (c >= 0x80 && c < 0x80 + PB_FR_PILLARS) {
				v = pb_fr_pillar_px[theme][c - 0x80][sy * 8 + sx];
			} else {
				unsigned rel = c - PB_FR_CHAR_FIRST;
				const uint8_t *cd;

				if (c < PB_FR_CHAR_FIRST
				    || rel >= pb_fr_ncell[theme])
					return;
				cd = pb_fr_cells[pb_fr_cell_off[theme] + rel];
				v = cd[sy * 4 + (sx >> 1)];
				v = (sx & 1) ? (v & 0xF) : (v >> 4);
				if (v)
					v += p * 16;
			}
			if (v)
				row[px] = (uint8_t) (FRAME_PAL_BASE + v);
		}
	}
}

static uint32_t BlitTestRun(int ref)
{
	// Positions chosen to straddle all four edges and to land on both
	// x parities, plus a few wholly outside.
	static const int16_t at[][2] = {
		{ 0, 0 }, { 1, 0 }, { 100, 60 }, { 101, 61 },
		{ -3, 40 }, { -16, 40 }, { -17, 40 },
		{ LP_FB_W - 5, 40 }, { LP_FB_W, 40 }, { LP_FB_W + 4, 40 },
		{ 60, -3 }, { 60, -16 }, { 60, -17 },
		{ 60, LP_FB_H - 5 }, { 60, LP_FB_H }, { 60, LP_FB_H + 4 },
	};
	const unsigned n = sizeof at / sizeof at[0];
	uint32_t sum = 2166136261u;
	unsigned i, k;
	int gx, gy;

	// The Ref* copies below are the primitives as they were before
	// they declared what they touched, so this pass owes the surface
	// everything.
	LP_FbTouchAll();
	uint8_t *fb;

	LP_FbBackdrop(NULL);
	LP_FbClear();
	memset(backdrop_img, 0, sizeof backdrop_img);
	for (i = 0; i < n; ++i) {
		int x = at[i][0], y = at[i][1];

		// 8x8 and 16x16, every flip combination.
		// 16x16 needs four consecutive cells, and the font is a
		// flat [96][32] array, so any index below 92 is safe.
		for (k = 0; k < 8; ++k) {
			const uint8_t (*c)[32] = (const uint8_t (*)[32])
			    &pb_tt_font[(i + k) % 88 + 1];
			int big = (int) (k & 1);
			int cx = x + (int) k * 3;
			unsigned p = 0x10 + (k & 3) * 16;
			int hf = (int) (k >> 1) & 1, vf = (int) (k >> 2) & 1;

			if (ref)
				RefSpriteF(c, big, cx, y, p, hf, vf);
			else
				LP_FbSpriteF(c, big, cx, y, p, hf, vf);
		}
		// The mask sprites (pass 33): a four-cell quad with every
		// flip against the reference flip painter, and a cell with
		// every flip against the reference bake. Keys of their own
		// types so the entries never meet the game's.
		for (k = 0; k < 4; ++k) {
			const uint8_t (*c)[32] = (const uint8_t (*)[32])
			    &pb_tt_font[(i * 5 + k) % 88 + 1];
			int cx = x + (int) k * 3, cy = y + (int) k * 2;
			int hf = (int) k & 1, vf = (int) (k >> 1) & 1;

			if (ref) {
				RefSpriteF(c, 1, cx, cy, 0x30, hf, vf);
				RefBakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, c[0],
				              cx + 20, cy, 0x40, hf, vf, 0);
			} else {
				DrawQuadM(c, cx, cy, 0x30, hf, vf,
				          RS_KEY(RS_FXPOP, (i * 5 + k) % 88 + 1,
				                 0x30, hf, vf, 0));
				DrawCellM(c[0], cx + 20, cy, 0x40, hf, vf,
				          RS_KEY(RS_FX, (i * 5 + k) % 88 + 1, 0x40,
				                 hf, vf, 0));
			}
		}
		// LP_FbCells16 is the same call with both flips clear.
		if (ref)
			RefSpriteF((const uint8_t (*)[32])
			           pb_ball_cells[i % PB_BALL_ARTS], 1, x, y,
			           0x20, 0, 0);
		else
			LP_FbCells16(pb_ball_cells[i % PB_BALL_ARTS], x, y,
			             0x20);
		for (k = 0; k < 2; ++k) {
			uint8_t code = (uint8_t) (1 + (i + k) % 8);

			if (k)
				code |= PB_CELL_GREY;
			if (ref)
				RefCanvasBall(code, x + (int) k * 7,
				              y + (int) k * 2);
			else
				DrawCanvasBall(code, x + (int) k * 7,
				               y + (int) k * 2);
		}
		// The bake path, both with and without a fill, and into a
		// buffer whose stride and height are not the screen's.
		for (k = 0; k < 4; ++k) {
			const uint8_t *cell = pb_tt_font[(i * 3 + k) % 90 + 1];
			int bx = x + (int) k * 5, by = y + 4;
			int hf = (int) k & 1, vf = (int) (k >> 1) & 1;
			uint8_t fill = (uint8_t) (k & 1 ? 0x60 : 0);

			if (ref)
				RefBakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, cell,
				              bx, by, 0x50, hf, vf, fill);
			else
				BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, cell,
				           bx, by, 0x50, hf, vf, fill);
		}
		// lp_main.c's own cell painters. These four clip y but not
		// x -- they always drew at fixed columns -- so the script
		// keeps their x on screen and varies y across the edges.
		gx = x < 0 ? 0 : (x > LP_FB_W - 64 ? LP_FB_W - 64 : x);
		// TotalCell never clipped at all -- it only ever draws the
		// panel, at fixed coordinates -- so the reference would run
		// off the buffer if this script put it off screen. It is
		// clipped now, which is strictly safer, but the comparison
		// has to stay inside where the two can agree.
		gy = y < 0 ? 0 : (y > LP_FB_H - 32 ? LP_FB_H - 32 : y);
		for (k = 0; k < 4; ++k) {
			int vf = (int) k & 1, hf = (int) (k >> 1) & 1;

			if (ref) {
				RefGaugeCell(k, gx + (int) k * 4, y + 3, vf);
				RefTotalCell((k + i) % 8u, hf,
				             gx + (int) k * 6, gy + 6);
				RefCeilCell(i % 15,
				            (uint16_t) (PB_CL_CHAR_FIRST + k
				                        + ((k & 1) << 14)),
				            gx + (int) k * 3, y + 1);
			} else {
				GaugeCell(k, gx + (int) k * 4, y + 3, vf);
				TotalCell((k + i) % 8u, hf,
				          gx + (int) k * 6, gy + 6);
				CeilCell(i % 15,
				         (uint16_t) (PB_CL_CHAR_FIRST + k
				                     + ((k & 1) << 14)),
				         gx + (int) k * 3, y + 1);
			}
		}
		if (ref)
			RefRingBall(x + 2, y + 1);
		else
			DrawRingBall(x + 2, y + 1);
		// The frame cell bakes into the backdrop, not the screen;
		// the checksum below covers that buffer too.
		for (k = 0; k < 6; ++k) {
			uint16_t wv = (uint16_t) (PB_FR_CHAR_FIRST + k
			                          + ((k & 1) << 10)
			                          + ((k & 2) << 13));

			if (ref)
				RefFrameCell(i % 15, wv, gx + (int) k * 8, y,
				             0, LP_FB_H);
			else
				FrameCell(backdrop_img, i % 15, wv, gx + (int) k * 8, y, 0,
				          LP_FB_H);
		}
		// ...and one pillar char, the frame cell's other format.
		if (ref)
			RefFrameCell(i % 15, (uint16_t) (0x80 + i % PB_FR_PILLARS),
			             gx, y + 2, 0, LP_FB_H);
		else
			FrameCell(backdrop_img, i % 15, (uint16_t) (0x80 + i % PB_FR_PILLARS),
			          gx, y + 2, 0, LP_FB_H);
	}
	fb = LP_Fb();
	// The pointer's run lists (pass 26) against its cells: every aim
	// index at 1P's offset and both versus offsets. The surface is
	// wiped between aims, or a later aim could hide an earlier
	// difference under itself.
	{
		int save_dx = pf_dx, aim, d;
		static const int dxs[3] = { 0, -64, 64 };

		for (d = 0; d < 3; ++d) {
			pf_dx = dxs[d];
			for (aim = -64; aim < 64; ++aim) {
				if (ref)
					RefArrow(aim);
				else
					DrawArrow(aim);
				// Rows 140..211 hold every pointer; a rotate and an
				// XOR a byte, since the SH-1 multiplies in software
				// and 384 frames of it would take minutes.
				for (i = 140u * LP_FB_W; i < 212u * LP_FB_W; ++i)
					sum = (sum << 5 | sum >> 27) ^ fb[i];
				memset(fb + 140 * LP_FB_W, 0, LP_FB_W * 72);
			}
		}
		pf_dx = save_dx;
	}
	// The grouped copy (pass 20) against a byte loop: all sixteen
	// alignment pairs, lengths across the eight-, four- and one-
	// longword steps and their tails, from a buffer the frame cells
	// above have written into.
	for (k = 0; k < 64; ++k) {
		unsigned len = (k * 7u + 1u) % 97u;
		uint8_t *d = fb + 3000 + k * 131 + (k & 3);
		const uint8_t *s = backdrop_img + 100 + k * 113 + ((k >> 2) & 3);

		if (ref) {
			unsigned j;

			for (j = 0; j < len; ++j)
				d[j] = s[j];
		} else {
			LP_CopyEq(d, s, len);
		}
	}
	for (i = 0; i < (unsigned) (LP_FB_W * LP_FB_H); ++i) {
		sum ^= fb[i];
		sum *= 16777619u;
	}
	for (i = 0; i < (unsigned) (LP_FB_W * BD_IMG_ROWS); ++i) {
		sum ^= backdrop_img[i];
		sum *= 16777619u;
	}
	return sum;
}
#endif

#ifdef LP_CACHETEST
static int cache_diff;
#endif

// TITLESTARS (2026-09-07, user decision): the original twinkles by
// swapping the whole starfield between two pages every sixteen frames.
// With the field still, the stars that differ between the pages are
// found once -- 8x8 cells where page A and page B disagree and nothing
// static covers, grown into stars by adjacency -- and one at a time a
// star chosen at random shows its page-B form for sixteen frames,
// page A for sixteen, page B, page A, then another star. Page A is the
// backdrop, so the B form is drawn over it while it shows and the
// clear puts A back.
#define TS_MAX 64
static struct { uint8_t x0, y0, x1, y1; } ts_star[TS_MAX];
static unsigned ts_n, ts_cur, ts_tick;
static uint32_t ts_rng = 0x2545F491u;

static void TitleStarsFind(void)
{
	static uint8_t cell[28][32];
	unsigned ty, tx;

	ts_n = 0;
	ts_cur = 0;
	ts_tick = 0;
	for (ty = 0; ty < 28; ++ty)
		for (tx = 0; tx < 32; ++tx) {
			unsigned r, differ = 0, covered = 0;

			for (r = 0; r < 8 && !covered; ++r) {
				const uint8_t *a = backdrop_img + (ty * 8 + r) * LP_FB_W + tx * 8;
				const uint8_t *b = star_img_b + (ty * 8 + r) * LP_FB_W + tx * 8;
				const uint8_t *c = scene_img + (ty * 8 + r) * LP_FB_W + tx * 8;

				if (memcmp(a, b, 8))
					differ = 1;
				if (memcmp(a, c, 8))
					covered = 1;
			}
			cell[ty][tx] = (uint8_t) (differ && !covered);
		}
	// Grow each unclaimed differing cell into a star: its 4-connected
	// component, taken by a small stack; a component that touches a
	// covered differing cell is left alone (it would show half).
	for (ty = 0; ty < 28; ++ty)
		for (tx = 0; tx < 32; ++tx) {
			static uint8_t sx[128], sy[128];
			unsigned sp = 0, x0 = tx, y0 = ty, x1 = tx, y1 = ty;

			if (cell[ty][tx] != 1)
				continue;
			sx[sp] = (uint8_t) tx;
			sy[sp++] = (uint8_t) ty;
			cell[ty][tx] = 2;
			while (sp) {
				unsigned cx = sx[--sp], cy = sy[sp], k;
				static const int dx[4] = { 1, -1, 0, 0 };
				static const int dy[4] = { 0, 0, 1, -1 };

				if (cx < x0) x0 = cx;
				if (cy < y0) y0 = cy;
				if (cx > x1) x1 = cx;
				if (cy > y1) y1 = cy;
				for (k = 0; k < 4; ++k) {
					int nx = (int) cx + dx[k], ny = (int) cy + dy[k];

					if (nx < 0 || ny < 0 || nx >= 32 || ny >= 28)
						continue;
					if (cell[ny][nx] == 1 && sp < 128) {
						cell[ny][nx] = 2;
						sx[sp] = (uint8_t) nx;
						sy[sp++] = (uint8_t) ny;
					}
				}
			}
			if (ts_n < TS_MAX) {
				ts_star[ts_n].x0 = (uint8_t) x0;
				ts_star[ts_n].y0 = (uint8_t) y0;
				ts_star[ts_n].x1 = (uint8_t) (x1 + 1);
				ts_star[ts_n].y1 = (uint8_t) (y1 + 1);
				++ts_n;
			}
		}
}

static void TitleStarsFrame(void)
{
	unsigned phase;

	if (!ts_n)
		return;
	// Sixteen frames a phase, four phases a star (B, A, B, A), then
	// the next star at random.
	phase = (ts_tick >> 4) & 3u;
	if (ts_tick >= 64) {
		ts_rng ^= ts_rng << 13;
		ts_rng ^= ts_rng >> 17;
		ts_rng ^= ts_rng << 5;
		ts_cur = (unsigned) (ts_rng % ts_n);
		ts_tick = 0;
		phase = 0;
	}
	++ts_tick;
	if (phase == 0 || phase == 2) {
		unsigned x = ts_star[ts_cur].x0 * 8u, y = ts_star[ts_cur].y0 * 8u;
		unsigned w = (ts_star[ts_cur].x1 - ts_star[ts_cur].x0) * 8u;
		unsigned h = (ts_star[ts_cur].y1 - ts_star[ts_cur].y0) * 8u;

		LP_FbCopy2D(LP_Fb() + y * LP_FB_W + x, star_img_b + y * LP_FB_W + x,
		            w, h, LP_FB_W, LP_FB_W);
		LP_FbTouch((int) x, (int) y, (int) w, (int) h);
	}
}

// The title's layers that never change: the logo, the static sprites
// (the shadows), and the text bar the blinking line is not.
static void TitleDrawStatic(void)
{
	unsigned i;

	LogoDraw();
	for (i = 0; i < PB_TT_SPRITES; ++i)
		LP_FbSprite(pb_tt_spr_cells[i], 1, pb_tt_sprites[i].x,
		            pb_tt_sprites[i].y,
		            0x80 + pb_tt_sprites[i].pal * 16u,
		            pb_tt_sprites[i].hflip);
	for (i = 0; i < PB_TT_NTEXT; ++i)
		DrawTitleText(pb_tt_texts[i].s, pb_tt_texts[i].x,
		              pb_tt_texts[i].y);
}

static void TitleFrame(void)
{
	unsigned i;

#ifdef LP_TITLEH
	// SCENE=title FROM=n: n frames, then held -- nothing stepped or
	// drawn again, so the picture stays that frame's.
	static unsigned held_frames;

	if (held_frames >= LP_TITLEH_FROM)
		return;
	++held_frames;
#endif

	// From the disassembly (title loop at 8F:A4F7): INC $036A (BG2
	// HOFS, +1 = content left) and DEC $0364 (BG2 VOFS, -1 = content
	// down) every frame; the 32x32 BG map wraps at 256px both axes.
	// Star twinkle (8F:A4BA..A4F3): the map alternates between two ROM
	// pages every 16 frames; page B goes up first (the counter starts
	// at 0, so the first upload takes the +0x800 branch).
#if !LP_TITLE_STILL
	// The page and the scroll on BG1 (pass 55); the logo, the shadows
	// and the text are in the backdrop TitleBuild composed.
	TitleStarsBg();
	++title_bg_tick;
#else
	// TITLESTILL (2026-09-07): the starfield is the one picture
	// TitleBuild set (page A) -- the scroll, and setting the backdrop
	// at all, made every title frame a whole-surface restore and
	// blit, 17 ms of copy on the console, and the twinkle's page swap
	// did the same every sixteenth frame. The characters below play
	// as they do, over a cached surface.
#endif
	LP_FbClear();

#if LP_TITLE_STILL && LP_TITLE_STARS
	TitleStarsFrame();
#endif

	// The two characters, played from the ROM's own animation scripts
	// (records {dur, pose, x, y}; dur==0 loops). Poses are lists of
	// 16x16 pieces. In OAM the characters sit in front of the shadows,
	// so they draw after the static sprites above.
	for (i = 0; i < 2; ++i) {
		unsigned j, cur;

		if (tt_anim[i].cnt == 0) {
			if (!pb_tt_anim[i][tt_anim[i].idx].dur)
				tt_anim[i].idx = 0;
			tt_anim[i].cur = tt_anim[i].idx++;
			tt_anim[i].cnt =
			    pb_tt_anim[i][tt_anim[i].cur].dur;
		}
		--tt_anim[i].cnt;
		cur = tt_anim[i].cur;
		for (j = 0; j < PB_TT_NPIECES; ++j) {
			if (pb_tt_pose_pieces[j].pose
			    != pb_tt_anim[i][cur].pose)
				continue;
			LP_FbSprite(
			    pb_tt_pose_cells[pb_tt_pose_pieces[j].quad], 1,
			    pb_tt_anim[i][cur].x + pb_tt_pose_pieces[j].dx,
			    pb_tt_anim[i][cur].y + pb_tt_pose_pieces[j].dy,
			    0x80 + pb_tt_pose_pieces[j].pal * 16u, 0);
		}
	}
	// From code (8F:A3D2..A419): "PUSH START" and a blank line
	// alternate every 30 frames ($04D4 counter), blank half first.
	// Continuing lives in the menu now (WHERE TO START? -> CONTINUE).
	// The title's first frame goes straight to loc_0FA3CD (8F:A359), a
	// tick with no input test. After that 8F:A379..A37E holds, and DEC
	// $04E0 reaching zero is itself a live frame. lua/fx93_vs_sounds:
	// Start pressed throughout is first honoured 92 frames in.
	if (title_tick > 0 && title_hold > 0 && --title_hold > 0)
		return;
	// US 8F:A3E2 starts the blink blank; JP 8F:A387 starts it on the text.
	if ((title_tick % 60 >= 30) != PB_ROM_JP)
		DrawTitleText(PB_TT_PUSH, PB_TT_PUSH_X, PB_TT_PUSH_Y);
	++title_tick;
	// 8F:A35B..A370: thirty frames into the title proper ($04DE at
	// $23A of $258) the music is stopped.
	if (title_tick == 30)
		LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);
}

// ---------------------------------------------------------------------
// The XN-110 pointer: the port's own (the SNES game has no mouse;
// docs/assets.md "Additions"). With a mouse on the port the gamepad is
// not read at all -- the console has one controller port -- so every
// screen a player chooses on takes the pointer: hovering an item moves
// that screen's own cursor to it, a left click on it picks it, and the
// right button is Start everywhere (the main loop). The arrow is drawn
// only on those screens, last, into the framebuffer, which each of them
// restores every frame with LP_FbClear.
//
// Motion: loopy-maniac's console probe (2026-08-13) has the XN-110 at
// about 145 counts a cm, +X right and +Y up. Two counts a pixel crosses
// the screen in under 4 cm of mat, as its own pointer does.
#define PTR_DIV 2
// Colours 14 and 15 of the HUD's row, which is never up with the
// pointer and which ScenePalette sets again for every round.
#define PTR_PAL 0xF0
#define PTR_BLACK 0x0421u   // the menu text's own outline black
#define PTR_WHITE 0x7FFFu

static struct {
	int x, y;     // the hot spot (the arrow's tip), screen pixels
	int rx, ry;   // counts not yet a pixel
	int moved;    // it moved this frame: only motion steers a cursor
} ptr = { LP_FB_W / 2, LP_FB_H / 2, 0, 0, 0 };
// The mouse aim's backlog in counts (the main loop): cleared on every
// screen that is not a round, so motion made there never aims.
static int32_t mouse_aim_rem;

// The arrow, tip at the top left: K outline, W fill.
static const char ptr_art[16][17] = {
	"K...............",
	"KK..............",
	"KWK.............",
	"KWWK............",
	"KWWWK...........",
	"KWWWWK..........",
	"KWWWWWK.........",
	"KWWWWWWK........",
	"KWWWWWWWK.......",
	"KWWWWWWWWK......",
	"KWWWWWKKKKK.....",
	"KWWKWWK.........",
	"KWK.KWWK........",
	"KK..KWWK........",
	"K....KWWK.......",
	".....KKK........",
};
static uint8_t ptr_cells[4][32];

static void PtrDraw(void)
{
	static int built;

	if (!built) {
		int x, y;

		// A 16x16 quad of 4bpp cells (TL, TR, BL, BR), the high
		// nibble the left pixel, as LP_FbSpriteF reads them.
		for (y = 0; y < 16; ++y)
			for (x = 0; x < 16; ++x) {
				char p = ptr_art[y][x];
				unsigned v = p == 'K' ? 14u : p == 'W' ? 15u : 0u;
				uint8_t *b = &ptr_cells[(y >> 3) * 2 + (x >> 3)]
				                       [(y & 7) * 4 + ((x & 7) >> 1)];

				*b = (uint8_t) ((x & 1) ? (*b | v) : (*b | v << 4));
			}
		built = 1;
	}
	if (LP_PalGet(PTR_PAL + 14) != PTR_BLACK)
		LP_PalSet(PTR_PAL + 14, PTR_BLACK);
	if (LP_PalGet(PTR_PAL + 15) != PTR_WHITE)
		LP_PalSet(PTR_PAL + 15, PTR_WHITE);
	LP_FbSpriteF((const uint8_t (*)[32]) ptr_cells, 1, ptr.x, ptr.y,
	             PTR_PAL, 0, 0);
}

// This frame's motion, already taken from the mouse.
static void PtrMove(int32_t dx, int32_t dy)
{
	int ox = ptr.x, oy = ptr.y;

	ptr.rx += (int) dx;
	ptr.ry -= (int) dy;   // the XN-110 counts +Y up
	ptr.x += ptr.rx / PTR_DIV;
	ptr.y += ptr.ry / PTR_DIV;
	ptr.rx %= PTR_DIV;
	ptr.ry %= PTR_DIV;
	if (ptr.x < 0)
		ptr.x = 0;
	if (ptr.x > LP_FB_W - 1)
		ptr.x = LP_FB_W - 1;
	if (ptr.y < 0)
		ptr.y = 0;
	if (ptr.y > LP_FB_H - 1)
		ptr.y = LP_FB_H - 1;
	ptr.moved = ptr.x != ox || ptr.y != oy;
}

// Whether the hot spot is inside a rectangle.
static int PtrIn(int x, int y, int w, int h)
{
	return ptr.x >= x && ptr.x < x + w && ptr.y >= y && ptr.y < y + h;
}

#ifdef LP_MOUSESCRIPT
// MOUSESCRIPT=n: a scripted mouse for LoopyMSE captures, which must not
// send input to the emulator's window. It stands in for LP_MouseTake, so
// everything from the pointer on is the code a mouse drives; the scan
// switch (LP_InputFrame) is the real one. A step glides the pointer to
// (x, y), up to 6 px a frame, waits out `frames` there, and on its last
// frame clicks `btn` (1 left, 2 right). MOUSESTEPS= stops after that
// many steps, and the pointer then rests, for a held capture.
#ifndef LP_MOUSESCRIPT_STEPS
#define LP_MOUSESCRIPT_STEPS 255
#endif
static const struct { uint16_t frames; uint8_t x, y, btn; }
ms_script[] = {
#if LP_MOUSESCRIPT == 1
	// The mode menu (SCENE=menu): onto VS PLAY, into OPPONENT?,
	// onto 1P VS 2P, then back off it onto COMPUTER.
	{ 40, 128, 92, 0 }, { 30, 128, 92, 1 }, { 40, 128, 124, 0 },
	{ 40, 120, 92, 0 },
#elif LP_MOUSESCRIPT == 2
	// The mode menu to OPTION: COMPUTER LEVEL stepped up twice, then
	// CONTROLLER SELECT, its B row stepped, END, and OPTION's END.
	{ 40, 128, 156, 0 }, { 30, 128, 156, 1 }, { 40, 128, 88, 0 },
	{ 20, 128, 88, 1 }, { 20, 128, 88, 1 }, { 40, 128, 152, 1 },
	{ 40, 64, 118, 0 }, { 20, 64, 118, 1 }, { 40, 30, 166, 1 },
	{ 40, 50, 184, 1 },
#elif LP_MOUSESCRIPT == 3
	// The mode menu to the password: 1P PLAY, CONTINUE, two symbols,
	// the left arrow, then onto END.
	{ 40, 128, 64, 1 }, { 40, 128, 128, 1 }, { 40, 44, 80, 0 },
	{ 20, 44, 80, 1 }, { 40, 68, 104, 1 }, { 40, 70, 176, 1 },
	{ 40, 204, 176, 0 },
#elif LP_MOUSESCRIPT == 4
	// CONTINUE? (SCENE=continue): onto NO, onto YES, NO picked.
	{ 40, 128, 136, 0 }, { 40, 128, 104, 0 }, { 40, 128, 136, 1 },
#else
	// A round from the mode menu: 1P PLAY, FROM THE BEGINNING, the
	// intro out, the aim moved right, a shot, and the right button's
	// PAUSE.
	{ 40, 128, 64, 1 }, { 40, 128, 96, 1 }, { 240, 128, 96, 0 },
	{ 10, 160, 96, 0 }, { 30, 160, 96, 1 }, { 60, 160, 96, 2 },
#endif
};

static void MouseScript(int32_t *dx, int32_t *dy, uint16_t *edges)
{
	static unsigned step, t;

	*dx = *dy = 0;
	*edges = 0;
	if (step >= sizeof ms_script / sizeof ms_script[0]
	    || step >= LP_MOUSESCRIPT_STEPS)
		return;
	if (ptr.x != ms_script[step].x || ptr.y != ms_script[step].y) {
		int mx = ms_script[step].x - ptr.x, my = ms_script[step].y - ptr.y;

		mx = mx > 6 ? 6 : mx < -6 ? -6 : mx;
		my = my > 6 ? 6 : my < -6 ? -6 : my;
		*dx = mx * PTR_DIV;
		*dy = -my * PTR_DIV;   // the XN-110 counts +Y up
		return;
	}
	if (++t < ms_script[step].frames)
		return;
	if (ms_script[step].btn)
		*edges = ms_script[step].btn == 1 ? MOUSE_BTN_LEFT
		                                  : MOUSE_BTN_RIGHT;
	t = 0;
	++step;
}
#endif

// The present of every screen that is not a round: the motion backlog
// goes, and with a mouse on the port the arrow is drawn when `pointer`.
static void MenuPresent(int pointer)
{
	mouse_aim_rem = 0;
	if (pointer && LP_MousePresent())
		PtrDraw();
	LP_VideoPresent();
}

// ---------------------------------------------------------------------
// Mode-select menu, from the ROM's own tables (docs/disasm.md "Menu"):
// checkerboard BG, per-page text-line blocks, the selection capsule and
// the mini-Bub cursor with its idle-blink script. 1P PLAY goes to WHERE
// TO START? (FROM THE BEGINNING / CONTINUE), VS PLAY to OPPONENT?,
// CHALLENGE RECORD straight into its round and OPTION to its screen.
#define MN_TEXT_PAL 0x50
#define MN_CHK_PAL  0x40
#define MN_OBJ_PAL  0x80

static int in_menu;
static unsigned mn_page, mn_cursor;
static struct { uint8_t idx, cur; uint16_t cnt; } mn_idle;

// The checkerboard and the palettes behind it, which the RESULTS screen
// wants too -- it runs the same sub_0F9904 and sub_0F97B2 the menu does.
static void MenuBackdrop(void)
{
	unsigned i;
	int ty, tx;

	for (i = 1; i < 12; ++i)
		LP_PalSet(MN_TEXT_PAL + i, pb_mn_text_pal[i]);
	for (i = 0; i < 4; ++i)
		LP_PalSet(MN_CHK_PAL + i, pb_mn_chk_pal[i]);
	// Both cursor rows: the pad-2 bias is +$400, one palette row up,
	// which CONTROLLER SELECT's second avatar draws in.
	for (i = 1; i < 16; ++i) {
		LP_PalSet(MN_OBJ_PAL + i, pb_mn_obj_pal[0][i]);
		LP_PalSet(MN_OBJ_PAL + 16 + i, pb_mn_obj_pal[1][i]);
	}

	for (ty = 0; ty < 28; ++ty)
		for (tx = 0; tx < 32; ++tx) {
			uint16_t w = pb_mn_chk_pattern[ty & 3][tx & 3];

			BakeCell(pb_mn_chk_cells[(w & 0x3FF) - 0x11],
			         tx * 8, ty * 8, MN_CHK_PAL,
			         (w >> 14) & 1, (w >> 15) & 1, MN_CHK_PAL);
		}
	LP_FbBackdrop(backdrop_img);
	bd_theme = -1;
}

static void MenuBuild(void)
{
	MenuBackdrop();

	// 8F:A598: the mode menu opens with the music off (and 8F:AE3C
	// leaves it off); its sounds are the cursor's.
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);
	// 8F:A5F4: STZ $0B5E, the new-record flags RESULTS blinks.
	rec_new = 0;
	in_menu = 1;
	mn_page = 0;
	mn_cursor = 0;
	memset(&mn_idle, 0, sizeof mn_idle);
}

static void MenuCell(uint16_t w, const uint8_t cell[32], int x, int y,
                     unsigned pal)
{
	BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, cell, x, y, pal,
	           (w >> 14) & 1, (w >> 15) & 1, 0);
}

// The item of this page under the pointer, or -1: each item's own
// selection capsule, the rectangle MenuFrame draws under the cursor.
static int MenuHit(void)
{
	unsigned i, spec = pb_mn_pages[mn_page].capspec;

	for (i = 0; i < pb_mn_pages[mn_page].nitems; ++i) {
		unsigned dest = pb_mn_pages[mn_page].dest[i];
		int r0 = (int) (dest / 0x40), c0 = (int) (dest % 0x40) / 2;

		if (PtrIn(c0 * 8, r0 * 8, pb_mn_capsule[spec].w * 8,
		          pb_mn_capsule[spec].h * 8))
			return (int) i;
	}
	return -1;
}

static void MenuFrame(void)
{
	unsigned i;
	int r, c;

	LP_FbClear();

	// Selection capsule under the cursor's item (BG2 in the original;
	// blank interior lets the checkerboard show through).
	{
		unsigned dest = pb_mn_pages[mn_page].dest[mn_cursor];
		int r0 = (int) (dest / 0x40), c0 = (int) (dest % 0x40) / 2;
		unsigned spec = pb_mn_pages[mn_page].capspec;

		for (r = 0; r < pb_mn_capsule[spec].h; ++r)
			for (c = 0; c < pb_mn_capsule[spec].w; ++c) {
				uint16_t w = pb_mn_cap_words[
				    pb_mn_capsule[spec].off
				    + r * pb_mn_capsule[spec].w + c];
				unsigned ch = w & 0x3FF;

				if (ch == 0)
					continue;
				if (ch <= 2)
					MenuCell(w, pb_mn_chk_cells[ch - 1],
					         (c0 + c) * 8, (r0 + r) * 8,
					         MN_CHK_PAL);
				else
					MenuCell(w, pb_mn_cap_cells[ch - 3],
					         (c0 + c) * 8, (r0 + r) * 8,
					         MN_TEXT_PAL);
			}
	}

	// This page's text lines. They ride on BG3, whose VOFS the NMI
	// writer at 85:837C leaves alone where it decrements BG1's and
	// BG2's, and the bank-8F video init zeroes all three shadows at
	// 8F:8058..8064 -- so the checkerboard (BG1) and the capsule
	// (BG2) sit at row * 8 and the text a line above them. See
	// docs/disasm.md "Menu / post-title flow".
	for (i = 0; i < sizeof pb_mn_lines / sizeof pb_mn_lines[0]; ++i) {
		if (pb_mn_lines[i].page != mn_page)
			continue;
		for (r = 0; r < pb_mn_lines[i].h; ++r)
			for (c = 0; c < pb_mn_lines[i].w; ++c) {
				uint16_t w = pb_mn_line_words[
				    pb_mn_lines[i].off
				    + r * pb_mn_lines[i].w + c];
				unsigned ch = w & 0x3FF;

				if (!ch || ch > PB_MN_NGLYPH)
					continue;
				MenuCell(w, pb_mn_glyphs[ch - 1],
				         (pb_mn_lines[i].col + c) * 8,
				         (pb_mn_lines[i].row + r) * 8 - 1,
				         MN_TEXT_PAL);
			}
	}

	// Mini-Bub cursor with the original's idle-blink script.
	if (mn_idle.cnt == 0) {
		if (!pb_mn_idle[mn_idle.idx].dur)
			mn_idle.idx = 0;
		mn_idle.cur = pb_mn_idle[mn_idle.idx].comp;
		mn_idle.cnt = pb_mn_idle[mn_idle.idx].dur;
		++mn_idle.idx;
	}
	--mn_idle.cnt;
	for (i = 0; i < sizeof pb_mn_cur_pieces / sizeof pb_mn_cur_pieces[0];
	     ++i) {
		if (pb_mn_cur_pieces[i].comp != mn_idle.cur)
			continue;
		LP_FbSpriteF(pb_mn_cur_cells[pb_mn_cur_pieces[i].quad],
		             pb_mn_cur_pieces[i].size16,
		             pb_mn_pages[mn_page].curx
		                 + pb_mn_cur_pieces[i].dx,
		             pb_mn_pages[mn_page].cury[mn_cursor]
		                 + pb_mn_cur_pieces[i].dy,
		             MN_OBJ_PAL, pb_mn_cur_pieces[i].hf,
		             pb_mn_cur_pieces[i].vf);
	}
}

// Cursor moved or page changed: back to the rest pose (the original
// reloads the default comp and the 120-frame idle timer).
static void MenuCursorReset(void)
{
	memset(&mn_idle, 0, sizeof mn_idle);
}

// ---------------------------------------------------------------------
// OPTION (docs/disasm.md "Menu / post-title flow").
//
// The 80:81B6 dispatch never sees this one -- selection 3 falls through
// to a bare JMP back to the title loop -- because sub_0FA56C runs the
// screen inside itself. It is the menu's own furniture (checkerboard,
// glyphs, capsule, mini-Bub) over a page whose geometry comes from a
// second set of tables at `optgeom` rather than the three-page set.
//
// The three settings are kept as the words the GAME reads, not the ones
// the screen edits: sub_0FA87B turns $0538/$053A/$053C into
// $0B3E/$0B40/$0B42 on the way out and sub_0FAE47 turns them back on the
// way in, so one of each pair is enough. Boot defaults are $8F:A83D =
// {4, 1, 3}.
static int in_option;
static unsigned opt_cursor;


// sub_0FAE47's read-back, which is sub_0FA87B run backwards: the screen
// edits 0-based indices and the game holds the committed words.
static unsigned OptIndex(unsigned item)
{
	switch (item) {
	case 0: {
		// $0538 = 5 - $0B3E, minus one more below 2 -- the inverse
		// of the commit's own "5 - $0538, minus one below 4".
		unsigned v = 5u - opt_diff;

		return v < 2u ? v : v - 1u;
	}
	case 1:
		return opt_cpu;
	default:
		return opt_games >> 1;
	}
}

static void OptCommit(unsigned item, unsigned v)
{
	switch (item) {
	case 0: {
		unsigned d = 5u - v;

		opt_diff = (uint8_t) (d < 4u ? d - 1u : d);
		break;
	}
	case 1:
		opt_cpu = (uint8_t) v;
		break;
	default:
		opt_games = (uint8_t) (v * 2u + 1u);
		break;
	}
}

static void OptionBuild(void)
{
	MenuBackdrop();
	in_option = 1;
	in_menu = 0;
	opt_cursor = 0;
	MenuCursorReset();
}

static void OptionFrame(void)
{
	unsigned i;
	int r, c;

	LP_FbClear();

	// The capsule under the cursor's item, from this page's own
	// per-item spec table ($052E: END gets the short one).
	{
		unsigned dest = pb_mn_opt_items[opt_cursor].dest;
		int r0 = (int) (dest / 0x40), c0 = (int) (dest % 0x40) / 2;
		unsigned spec = pb_mn_opt_items[opt_cursor].capspec;

		for (r = 0; r < pb_mn_capsule[spec].h; ++r)
			for (c = 0; c < pb_mn_capsule[spec].w; ++c) {
				uint16_t w = pb_mn_cap_words[
				    pb_mn_capsule[spec].off
				    + r * pb_mn_capsule[spec].w + c];
				unsigned ch = w & 0x3FF;

				if (ch == 0)
					continue;
				if (ch <= 2)
					MenuCell(w, pb_mn_chk_cells[ch - 1],
					         (c0 + c) * 8, (r0 + r) * 8,
					         MN_CHK_PAL);
				else
					MenuCell(w, pb_mn_cap_cells[ch - 3],
					         (c0 + c) * 8, (r0 + r) * 8,
					         MN_TEXT_PAL);
			}
	}

	// Every line: the labels at variant 0 (8F:AEE3), then the three
	// value fields at the variant their setting names (8F:A9A9).
	for (i = 0; i < sizeof pb_mn_opt_lines / sizeof pb_mn_opt_lines[0];
	     ++i) {
		unsigned v = i < PB_MN_OPT_STATIC
		    ? 0u : OptIndex(i - PB_MN_OPT_STATIC);
		unsigned b;

		if (v >= pb_mn_opt_lines[i].nvar)
			v = 0;
		b = pb_mn_opt_lines[i].first + v;
		for (r = 0; r < pb_mn_opt_var[b].h; ++r)
			for (c = 0; c < pb_mn_opt_var[b].w; ++c) {
				uint16_t w = pb_mn_opt_words[
				    pb_mn_opt_var[b].off
				    + r * pb_mn_opt_var[b].w + c];
				unsigned ch = w & 0x3FF;

				if (!ch || ch > PB_MN_NGLYPH)
					continue;
				MenuCell(w, pb_mn_glyphs[ch - 1],
				         (pb_mn_opt_lines[i].col + c) * 8,
				         (pb_mn_opt_lines[i].row + r) * 8 - 1,
				         MN_TEXT_PAL);
			}
	}

	// The same mini-Bub on its own script (8F:A91F..A934).
	if (mn_idle.cnt == 0) {
		if (!pb_mn_opt_idle[mn_idle.idx].dur)
			mn_idle.idx = 0;
		mn_idle.cur = pb_mn_opt_idle[mn_idle.idx].comp;
		mn_idle.cnt = pb_mn_opt_idle[mn_idle.idx].dur;
		++mn_idle.idx;
	}
	--mn_idle.cnt;
	for (i = 0; i < sizeof pb_mn_cur_pieces / sizeof pb_mn_cur_pieces[0];
	     ++i) {
		if (pb_mn_cur_pieces[i].comp != mn_idle.cur)
			continue;
		LP_FbSpriteF(pb_mn_cur_cells[pb_mn_cur_pieces[i].quad],
		             pb_mn_cur_pieces[i].size16,
		             PB_MN_OPT_CURX + pb_mn_cur_pieces[i].dx,
		             pb_mn_opt_items[opt_cursor].cury
		                 + pb_mn_cur_pieces[i].dy,
		             MN_OBJ_PAL, pb_mn_cur_pieces[i].hf,
		             pb_mn_cur_pieces[i].vf);
	}
}

// 8F:A6A2, AE29, AF39, B947, EB07: a confirm plays its sound and the screen
// holds for 30 frames, taking no input, before anything happens.
static void ConfirmWait(void)
{
	unsigned i;

	for (i = 0; i < 0x1E; ++i) {
		LP_SoundFrame();
		LP_VideoPresent();
	}
	// The clear restores what the last frame touched, and these touched nothing.
	LP_FbTouchAll();
}

// The fade a screen leaves on: sub_0F8410 over CGRAM 0..0xFF ($B0 = 0,
// $B2 = 0x100), then a frame, 32 times (8F:B22B the GAME OVER form,
// 8F:E77D the two-human tally, 8F:ECFF HANDICAP, 8F:F2FB RESULTS). The screen takes
// no input meanwhile, though the vblank still steps the RNG (85:843E).
// The original leaves CGRAM black for the next screen to load. This
// port's screens load only the rows they change, so the palette stays
// black until the next frame of the main loop, which puts back every
// entry the new screen has not set (LP_PalKeepRestore): the old picture
// is never shown again in its colours.
static void ScreenFadeOut(void)
{
	uint16_t bd = LP_BackdropGet();
	unsigned f, i;

	LP_PalSnapshot();
	for (f = 0; f < 0x20; ++f) {
		for (i = 0; i < 256; ++i)
			LP_PalSet(i, IntroDarker(LP_PalGet(i)));
		LP_BackdropSet(IntroDarker(LP_BackdropGet()));
		pb_rng_step(&rng);
		LP_SoundFrame();
		LP_VideoPresent();
	}
	LP_PalKeep();
	LP_BackdropSet(bd);
	LP_FbTouchAll();
}

// ---------------------------------------------------------------------
// CONTROLLER SELECT ($052A = 1). Two columns of six rows -- the d-pad,
// the shoulders and the four face buttons -- over one END, with each
// pad moving its own column's highlight (the row's label and value turn
// over to the next palette row, 8F:A9F5's $2400 against $2000).
//
// The screen edits `ctl_row`, which is the original's $0B26..: six
// words a player, P1 then P2. sub_0FAD39 compiles those into the seven
// layout words at $0B0A.. that 80:C579 copies into $0ADE-$0AEA, and
// that is what the aim and fire masks are read from.
//
// The rows are the SNES pad's, whose Y and X the Loopy has no key for.
// Approved deviation: C and D stand in for them, so the two rows the
// original leaves on NO USE are the two buttons the Loopy adds.
#define CTL_ROWS 6
#define CTL_SLOTS 7
// The selected row draws one BG palette group up ($2400 against
// $2000 at 8F:A9F5), which is four colours along.
#define CTL_HI 4
// The two header avatars' anchors are literals in the screen's frame
// (8F:A937..A974), read by the extractor as PB_MN_CTL_AV_*.
#define CTL_BUB1_X PB_MN_CTL_AV_X1
#define CTL_BUB2_X PB_MN_CTL_AV_X2
#define CTL_BUB_Y PB_MN_CTL_AV_Y
static int in_controller;
static unsigned ctl_cursor[2];
static uint8_t ctl_row[2][CTL_ROWS];
static uint16_t ctl_mask[2][CTL_SLOTS];

// The layout words are SNES pad bits; these are the Loopy keys they
// name, in the order $8F:A867 (d-pad), $8F:A86F (shoulders) and
// $8F:A873 (face buttons) list them.
static const struct { uint16_t snes, pad; } ctl_keys[] = {
	{ 0x0100, GAMEPAD_BTN_RIGHT }, { 0x0200, GAMEPAD_BTN_LEFT },
	{ 0x0800, GAMEPAD_BTN_UP },    { 0x0400, GAMEPAD_BTN_DOWN },
	{ 0x0010, GAMEPAD_BTN_RTRIG }, { 0x0020, GAMEPAD_BTN_LTRIG },
	{ 0x0080, GAMEPAD_BTN_A },     { 0x8000, GAMEPAD_BTN_B },
	{ 0x4000, GAMEPAD_BTN_C },     { 0x0040, GAMEPAD_BTN_D },
};

static uint16_t CtlPad(uint16_t snes)
{
	uint16_t out = 0;
	unsigned i;

	for (i = 0; i < sizeof ctl_keys / sizeof ctl_keys[0]; ++i)
		if (snes & ctl_keys[i].snes)
			out |= ctl_keys[i].pad;
	return out;
}

// sub_0FAD39. Slots 0-3 are the held aim masks ($0ADE-$0AE4: right,
// left, toward the centre, away), 4 and 5 the fine steps ($0AE6/$0AE8)
// and 6 the fire ($0AEA). A direction row set to 1 is MOVE FAST -- the
// held pair -- and 2 is MOVE SLOW, the fine pair; a face button's value
// picks its slot out of pb_mn_ctl_dest.
static void CtlCompile(void)
{
	unsigned p, r;

	memset(ctl_mask, 0, sizeof ctl_mask);
	for (p = 0; p < 2; ++p) {
		unsigned a = ctl_row[p][0];

		// The d-pad: nothing at 0, all four ways held at 1, or
		// right and left as fine steps at 2 (8F:AD5A / 8F:AD78).
		if (a == 1) {
			ctl_mask[p][0] |= 0x0100;
			ctl_mask[p][1] |= 0x0200;
			ctl_mask[p][2] |= 0x0800;
			ctl_mask[p][3] |= 0x0400;
		} else if (a) {
			ctl_mask[p][4] |= 0x0100;
			ctl_mask[p][5] |= 0x0200;
		}
		// The shoulders have a third setting the d-pad does not:
		// 1 MOVE FAST, 2 MOVE SLOW and 3 both of them into the
		// fire word (8F:ADA8..ADCE).
		a = ctl_row[p][1];
		if (a == 1) {
			ctl_mask[p][0] |= 0x0010;
			ctl_mask[p][1] |= 0x0020;
		} else if (a == 2) {
			ctl_mask[p][4] |= 0x0010;
			ctl_mask[p][5] |= 0x0020;
		} else if (a) {
			ctl_mask[p][6] |= 0x0010 | 0x0020;
		}
		for (r = 2; r < CTL_ROWS; ++r) {
			static const uint16_t face[4] = { 0x0080, 0x8000,
			                                  0x4000, 0x0040 };

			a = ctl_row[p][r];
			if (a && a <= 5)
				ctl_mask[p][pb_mn_ctl_dest[a - 1]]
				    |= face[r - 2];
		}
	}
}

static void CtlReset(void)
{
	unsigned p, r;

	for (p = 0; p < 2; ++p)
		for (r = 0; r < CTL_ROWS; ++r)
			ctl_row[p][r] = pb_mn_ctl_boot[p * CTL_ROWS + r];
	CtlCompile();
}

// The layout is kept between sessions (the user's request, 2026-11-08):
// P1's six rows, the one column the screen still edits, in their own
// save block. A value out of its row's range throws the block away.
static void CtlLoad(void)
{
	uint8_t row[CTL_ROWS];
	unsigned r;

	if (!LP_SaveRead(LP_SAVE_OFF_CONTROLS, row, sizeof row))
		return;
	for (r = 0; r < CTL_ROWS; ++r)
		if (row[r] >= pb_mn_ctl_lines[PB_MN_CTL_STATIC + r * 2u + 1u]
		                  .nvar)
			return;
	memcpy(ctl_row[0], row, sizeof row);
	CtlCompile();
}

static void CtlSave(void)
{
	LP_SaveWrite(LP_SAVE_OFF_CONTROLS, ctl_row[0], CTL_ROWS);
}

// 80:BEC1's own read, but against the layout instead of fixed keys.
static unsigned CtlInput(unsigned p, uint16_t held, uint16_t edges)
{
	unsigned in = 0;

	if (held & CtlPad(ctl_mask[p][0]))
		in |= PB_IN_RIGHT;
	if (held & CtlPad(ctl_mask[p][1]))
		in |= PB_IN_LEFT;
	if (held & CtlPad(ctl_mask[p][2]))
		in |= PB_IN_AIM_IN;
	if (held & CtlPad(ctl_mask[p][3]))
		in |= PB_IN_AIM_OUT;
	if (edges & CtlPad(ctl_mask[p][4]))
		in |= PB_IN_FINE_R;
	if (edges & CtlPad(ctl_mask[p][5]))
		in |= PB_IN_FINE_L;
	if (edges & CtlPad(ctl_mask[p][6]))
		in |= PB_IN_FIRE;
	return in;
}

// Where the 2P column's lines start: the static three, then P1's six
// {label, value} pairs and END.
#define CTL_P2_FIRST (PB_MN_CTL_STATIC + CTL_ROWS * 2u + 1u)

// The right half of the screen, where the original has the 2P column:
// how 1P VS 2P is played, since that mode alone does not use the layout
// on the left (the user's request, 2026-11-08; docs/assets.md). In the
// ROM's own ASCII font (the credit roll's, $8D:EE71), in the menu text's
// colours, on the column's rows.
//
// HelpGlyph is that font's glyph for `ch` as the two help texts draw it:
// on the JP build, whose menu text row has a bright green at colour 3
// where the US one has a navy all but black, the glyph's few colour-3
// accents take colour 2, the outline's black, so the text is white on
// both (the user's request, 2026-11-14).
static const uint8_t *HelpGlyph(unsigned ch)
{
#if PB_ROM_JP
	static uint8_t cell[32];
	unsigned i;

	for (i = 0; i < 32; ++i) {
		uint8_t b = pb_ed_font[ch - 0x20][i];

		if ((b >> 4) == 3)
			b = (uint8_t) ((b & 0x0Fu) | 0x20u);
		if ((b & 0x0Fu) == 3)
			b = (uint8_t) ((b & 0xF0u) | 0x02u);
		cell[i] = b;
	}
	return cell;
#else
	return pb_ed_font[ch - 0x20];
#endif
}

static void CtlHelp(void)
{
	// y is the line's top: the keys centred on the 16-px rows the
	// labels on the left fill (row * 8 - 1 on down, so row * 8 + 3),
	// the heading's three lines 12 px apart from the 1P header's row.
	static const struct { uint8_t y; const char *s; } lines[] = {
		{ 5 * 8 + 3, "1P VS 2P" },
		{ 5 * 8 + 15, "SHARES ONE" },
		{ 5 * 8 + 27, "GAMEPAD" },
		{ 10 * 8 + 3, "1P AIM  D-PAD" },
		{ 12 * 8 + 3, "1P FIRE L" },
		{ 14 * 8 + 3, "2P AIM  C D" },
		{ 16 * 8 + 3, "2P FIRE R" },
	};
	unsigned i, k;

	for (i = 0; i < sizeof lines / sizeof lines[0]; ++i)
		for (k = 0; lines[i].s[k]; ++k) {
			unsigned ch = (unsigned char) lines[i].s[k];

			if (ch <= 0x20 || ch >= 0x80)
				continue;
			LP_FbSprite((const uint8_t (*)[32]) HelpGlyph(ch), 0,
			            (17 + (int) k) * 8, lines[i].y,
			            MN_TEXT_PAL, 0);
		}
}

// The screen. Line 0-2 are static; after them a {label, value} pair
// per row per column, the label at variant 0 and the value at the row's
// own assignment. The selected row draws a palette row up, which is the
// only cursor this page has (8F:A9F5).
static void ControllerFrame(void)
{
	unsigned i;
	int r, c;

	LP_FbClear();
	// The heading, 1P's header and 1P's column with its END. The 2P
	// header (line 2) and the 2P column (lines CTL_P2_FIRST on) are
	// left out: that side of the screen explains 1P VS 2P instead
	// (CtlHelp; the user's request, 2026-11-08).
	for (i = 0; i < CTL_P2_FIRST; ++i) {
		unsigned v = 0, pal = MN_TEXT_PAL, b;

		if (i == 2)
			continue;

		if (i >= PB_MN_CTL_STATIC) {
			unsigned k = i - PB_MN_CTL_STATIC;
			unsigned p = k / (CTL_ROWS * 2u + 1u);
			unsigned j = k % (CTL_ROWS * 2u + 1u);

			if (j < CTL_ROWS * 2u) {
				if (j & 1u)
					v = ctl_row[p][j / 2u];
				if (ctl_cursor[p] == j / 2u)
					pal = MN_TEXT_PAL + CTL_HI;
			} else if (ctl_cursor[0] == CTL_ROWS && p == 0) {
				pal = MN_TEXT_PAL + CTL_HI;   // END
			}
		}
		if (v >= pb_mn_ctl_lines[i].nvar)
			v = 0;
		b = pb_mn_ctl_lines[i].first + v;
		for (r = 0; r < pb_mn_ctl_var[b].h; ++r)
			for (c = 0; c < pb_mn_ctl_var[b].w; ++c) {
				uint16_t w = pb_mn_ctl_words[
				    pb_mn_ctl_var[b].off
				    + r * pb_mn_ctl_var[b].w + c];
				unsigned ch = w & 0x3FF;

				if (!ch || ch > PB_MN_NGLYPH)
					continue;
				MenuCell(w, pb_mn_glyphs[ch - 1],
				         (pb_mn_ctl_lines[i].col + c) * 8,
				         (pb_mn_ctl_lines[i].row + r) * 8 - 1,
				         pal);
			}
	}

	// A mini-Bub beside each column's header, the menu cursor's own
	// rest comp in each player's palette row (the pad-2 bias is
	// +$400, one row up), at the literal anchors 8F:A937..A974 load.
	for (i = 0; i < sizeof pb_mn_cur_pieces / sizeof pb_mn_cur_pieces[0];
	     ++i) {
		unsigned p;

		p = pb_mn_cur_pieces[i].comp;
		if (p > 0)
			continue;   // comp 0 is 1P's; 2P's goes with its column
		LP_FbSpriteF(pb_mn_cur_cells[pb_mn_cur_pieces[i].quad],
		             pb_mn_cur_pieces[i].size16,
		             (p ? CTL_BUB2_X : CTL_BUB1_X)
		                 + pb_mn_cur_pieces[i].dx,
		             CTL_BUB_Y + pb_mn_cur_pieces[i].dy,
		             MN_OBJ_PAL + p * 16u,
		             pb_mn_cur_pieces[i].hf,
		             pb_mn_cur_pieces[i].vf);
	}
	CtlHelp();
}

// The CONTROLLER SELECT stop under the pointer -- a row (0..5) or END
// (CTL_ROWS) -- or -1: the box round a row's label and value lines.
static int CtlHit(void)
{
	unsigned j;

	for (j = 0; j <= CTL_ROWS; ++j) {
		unsigned a = PB_MN_CTL_STATIC + j * 2u;
		unsigned b = j < CTL_ROWS ? a + 1u : a;
		unsigned va = pb_mn_ctl_lines[a].first;
		unsigned vb = pb_mn_ctl_lines[b].first
		    + (j < CTL_ROWS ? ctl_row[0][j] : 0u);
		int x0 = pb_mn_ctl_lines[a].col * 8;
		int y0 = pb_mn_ctl_lines[a].row * 8 - 1;
		int x1 = (pb_mn_ctl_lines[b].col + pb_mn_ctl_var[vb].w) * 8;
		int y1 = (pb_mn_ctl_lines[a].row + pb_mn_ctl_var[va].h) * 8 - 1;

		if (PtrIn(x0, y0, x1 - x0, y1 - y0))
			return (int) j;
	}
	return -1;
}

// The pointer on CONTROLLER SELECT, as pad edges for
// ControllerFrameInput: moved onto a row it takes the highlight there;
// a left click on a row steps its value on, as Right does, and on END
// leaves.
static uint16_t CtlPointer(uint16_t medges)
{
	int hit = CtlHit();

	if (hit < 0)
		return 0;
	if (ptr.moved && (unsigned) hit != ctl_cursor[0]) {
		ctl_cursor[0] = (unsigned) hit;
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	if (!(medges & MOUSE_BTN_LEFT))
		return 0;
	ctl_cursor[0] = (unsigned) hit;
	return hit < CTL_ROWS ? GAMEPAD_BTN_RIGHT : GAMEPAD_BTN_A;
}

// loc_0FABA8. Each pad walks its own column -- P1 over six rows and
// END, P2 over six ($0530/$0532, which the setup takes 6 down by the
// two players' flags) -- and Left/Right cycle the row's assignment
// against the number of variants its value line has. END leaves.
static int ControllerFrameInput(uint16_t edges, uint16_t edges2)
{
	unsigned p;

	// Only P1's column is left (the 2P one is the 1P VS 2P help now),
	// so pad 2 has nothing to walk.
	(void) edges2;
	for (p = 0; p < 1; ++p) {
		uint16_t e = edges;
		unsigned stops = CTL_ROWS + 1u;
		unsigned line, n, v;

		if (e & GAMEPAD_BTN_UP) {
			ctl_cursor[p] = (ctl_cursor[p] + stops - 1u) % stops;
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		}
		if (e & GAMEPAD_BTN_DOWN) {
			ctl_cursor[p] = (ctl_cursor[p] + 1u) % stops;
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		}
		if (ctl_cursor[p] >= CTL_ROWS)
			continue;
		line = PB_MN_CTL_STATIC + p * (CTL_ROWS * 2u + 1u)
		    + ctl_cursor[p] * 2u + 1u;
		n = pb_mn_ctl_lines[line].nvar;
		v = ctl_row[p][ctl_cursor[p]];
		if (v >= n)
			v = 0;
		if (e & GAMEPAD_BTN_LEFT) {
			ctl_row[p][ctl_cursor[p]] =
			    (uint8_t) (v ? v - 1u : n - 1u);
			CtlCompile();
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		} else if (e & GAMEPAD_BTN_RIGHT) {
			ctl_row[p][ctl_cursor[p]] =
			    (uint8_t) (v + 1u >= n ? 0u : v + 1u);
			CtlCompile();
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		}
	}
	if ((edges & (GAMEPAD_BTN_START | GAMEPAD_BTN_A | GAMEPAD_BTN_B))
	    && ctl_cursor[0] >= CTL_ROWS) {
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
		CtlSave();
		ConfirmWait();
		return 1;
	}
	return 0;
}

// The OPTION item under the pointer, or -1: each item's own capsule.
static int OptHit(void)
{
	unsigned i;

	for (i = 0; i < PB_MN_OPT_ITEMS; ++i) {
		unsigned dest = pb_mn_opt_items[i].dest;
		unsigned spec = pb_mn_opt_items[i].capspec;
		int r0 = (int) (dest / 0x40), c0 = (int) (dest % 0x40) / 2;

		if (PtrIn(c0 * 8, r0 * 8, pb_mn_capsule[spec].w * 8,
		          pb_mn_capsule[spec].h * 8))
			return (int) i;
	}
	return -1;
}

// The pointer on OPTION, as pad edges for OptionFrameInput: moved onto
// an item it takes the cursor there; a left click on a setting steps it
// up, as A does, and on CONTROLLER SELECT or END picks it.
static uint16_t OptPointer(uint16_t medges)
{
	int hit = OptHit();

	if (hit < 0)
		return 0;
	if (ptr.moved && (unsigned) hit != opt_cursor) {
		opt_cursor = (unsigned) hit;
		MenuCursorReset();
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	if (!(medges & MOUSE_BTN_LEFT))
		return 0;
	opt_cursor = (unsigned) hit;
	return GAMEPAD_BTN_A;
}

// One frame of OPTION's input (8F:AB00..ABA7). Up/Down wrap over the
// five items; on the three settings Left steps the value down and
// Right -- or A or B, the original's $8180 -- steps it up, both
// wrapping against the per-item count. A/B/Start on CONTROLLER SELECT
// or END leaves: 1 for the sub-screen, 0 for the menu.
enum { OPT_STAY, OPT_END, OPT_CONTROLLER };

static int OptionFrameInput(uint16_t edges)
{
	unsigned v, n;

	if (edges & GAMEPAD_BTN_UP) {
		opt_cursor = (opt_cursor + PB_MN_OPT_ITEMS - 1u)
		    % PB_MN_OPT_ITEMS;
		MenuCursorReset();
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	if (edges & GAMEPAD_BTN_DOWN) {
		opt_cursor = (opt_cursor + 1u) % PB_MN_OPT_ITEMS;
		MenuCursorReset();
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	if (opt_cursor < PB_MN_OPT_VALUES) {
		n = pb_mn_opt_counts[opt_cursor];
		v = OptIndex(opt_cursor);
		if (edges & GAMEPAD_BTN_LEFT) {
			OptCommit(opt_cursor, v ? v - 1u : n - 1u);
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		} else if (edges & (GAMEPAD_BTN_RIGHT | GAMEPAD_BTN_A
		                    | GAMEPAD_BTN_B)) {
			OptCommit(opt_cursor, v + 1u >= n ? 0u : v + 1u);
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		}
	}
	if ((edges & (GAMEPAD_BTN_START | GAMEPAD_BTN_A | GAMEPAD_BTN_B))
	    && opt_cursor >= PB_MN_OPT_VALUES) {
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
		ConfirmWait();
		return opt_cursor == PB_MN_OPT_ITEMS - 1u
		    ? OPT_END : OPT_CONTROLLER;
	}
	return OPT_STAY;
}


// ---------------------------------------------------------------------
// The versus character card, "BUB vs. BUBBLE BUSTER" (docs/vs.md). It is
// sub_0FE860 run with $051A = 0, which is what the OR of the two
// computer levels leaves it once COMPUTER is picked off the OPPONENT?
// page: the menu's checkerboard, an 8x8-cell portrait block a side over
// it, a name plate under each and "vs." between them as three sprites.
//
// The index each side draws is sub_0FE48F's: 0 for the human -- which
// with $B2 = 0 is always the left, so the card always reads BUB -- and
// the computer's level plus one for the other. Nothing on the card
// moves, so the whole thing is baked into the backdrop once.
//
// The same screen closes a decided match: the loser's portrait goes to
// its state-1 pose for the hold, then sub_0FE6E4 slides BG1's curtain
// down over the card. If the computer lost it takes the level up
// (8F:E73A), the curtain goes back up on the new opponent and the match
// carries on; if the human lost the original offers CONTINUE? -- the
// versus form of the continue screen, VsContinueBuild(1) below, with its
// 600-frame timeout (8F:B449).
#define VC_CHK_PAL 0x40
#define VC_TEXT_PAL 0x50
#define VC_PAL(side) (0x60u + (side) * 16u)
#define VC_VS_PAL 0x80
#define VC_CURTAIN_PAL 0x90
#define VC_CURTAIN_H (PB_VC_CURTAIN_H * 8)

// Card phases, in the order $04E6 walks them.
enum { VCS_CARD, VCS_DOWN, VCS_PAUSE, VCS_UP, VCS_LAST, VCS_DONE };

static int in_vscard;
static unsigned vc_tick;
static uint8_t vc_state, vc_won, vc_end;
static int vc_curtain_y;
static uint8_t curtain_img[LP_FB_W * VC_CURTAIN_H];

static void VsCurtainBake(void)
{
	int r, c;

	for (r = 0; r < PB_VC_CURTAIN_H; ++r)
		for (c = 0; c < PB_VC_CURTAIN_W; ++c) {
			uint16_t w = pb_vc_curtain[r][c];

			BakeCellTo(curtain_img, LP_FB_W, VC_CURTAIN_H,
			           pb_vc_curtain_cells[w & 0x3FFF], c * 8,
			           r * 8, VC_CURTAIN_PAL, (w >> 14) & 1,
			           (w >> 15) & 1, VC_CURTAIN_PAL);
		}
}

static void VsCardBuild(unsigned cpu_level, unsigned pose0, unsigned pose1)
{
	unsigned idx[2], pose[2], side, i;
	int r, c;

	idx[0] = 0;
	idx[1] = cpu_level + 1u;
	if (idx[1] >= PB_VC_NIDX)
		idx[1] = PB_VC_NIDX - 1u;
	pose[0] = pose0;
	pose[1] = pose1;

	for (i = 0; i < 16; ++i)
		LP_PalSet(VC_CURTAIN_PAL + i, pb_vc_curtain_pal[i]);
	for (i = 0; i < 4; ++i)
		LP_PalSet(VC_CHK_PAL + i, pb_vc_chk_pal[i]);
	for (i = 1; i < 12; ++i)
		LP_PalSet(VC_TEXT_PAL + i, pb_vc_text_pal[i]);
	for (i = 1; i < 16; ++i)
		LP_PalSet(VC_VS_PAL + i, pb_vc_vs_pal[i]);
	for (side = 0; side < 2; ++side)
		for (i = 0; i < 16; ++i)
			LP_PalSet(VC_PAL(side) + i, pb_vc_pal[idx[side]][i]);

	for (r = 0; r < LP_FB_H / 8; ++r)
		for (c = 0; c < LP_FB_W / 8; ++c) {
			uint16_t w = pb_vc_chk[r % PB_VC_CHK_N]
			                      [c % PB_VC_CHK_N];

			BakeCell(pb_vc_chk_cells[w & 0x3FFF], c * 8, r * 8,
			         VC_CHK_PAL, (w >> 14) & 1, (w >> 15) & 1,
			         VC_CHK_PAL);
		}

	for (side = 0; side < 2; ++side) {
		int mirror = side == PB_VC_MIRROR_SIDE;

		for (r = 0; r < PB_VC_BLOCK; ++r)
			for (c = 0; c < PB_VC_BLOCK; ++c) {
				// sub_0F82A7 with $B6 = -1 reverses the
				// columns and toggles the h-flip.
				int sc = mirror ? PB_VC_BLOCK - 1 - c : c;
				uint16_t w = pb_vc_blocks[idx[side]]
				    [pose[side]][r * PB_VC_BLOCK + sc];

				BakeCell(pb_vc_chars[w & 0x3FFF],
				         pb_vc_side[side].x + c * 8,
				         pb_vc_side[side].y + r * 8,
				         VC_PAL(side),
				         ((w >> 14) & 1) ^ mirror,
				         (w >> 15) & 1, (uint8_t) VC_PAL(side));
			}
		for (r = 0; r < PB_VC_NAME_H; ++r)
			for (c = 0; c < PB_VC_NAME_W; ++c) {
				uint16_t w = pb_vc_names[side][idx[side]]
				    [r * PB_VC_NAME_W + c];

				if (w == 0xFFFF)
					continue;
				BakeCell(pb_vc_glyphs[w & 0x3FFF],
				         pb_vc_name_at[side].x + c * 8,
				         pb_vc_name_at[side].y + r * 8,
				         VC_TEXT_PAL, (w >> 14) & 1,
				         (w >> 15) & 1, 0);
			}
	}

	for (i = 0; i < 3; ++i)
		for (r = 0; r < 4; ++r)
			BakeCell(pb_vc_vs_cells[i][r],
			         pb_vc_vs_at[i].x + (r & 1) * 8,
			         pb_vc_vs_at[i].y + (r >> 1) * 8,
			         VC_VS_PAL, 0, 0, 0);

	LP_FbBackdrop(backdrop_img);
	bd_theme = -1;
	in_vscard = 1;
	vc_tick = 0;
	vc_state = VCS_CARD;
}

// The card before a match: no curtain, both portraits at rest.
static void VsCardStart(unsigned cpu_level)
{
	VsCardBuild(cpu_level, 0, 0);
	vc_curtain_y = -VC_CURTAIN_H;
	vc_end = 0;
	// 8F:EA61: the versus music from the character card on.
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_VS);
}

// The card after one: the loser's pose, then the curtain comes down.
// `won` is whether the human took the match.
static void VsCardEnd(unsigned cpu_level, unsigned lost1, unsigned lost2)
{
	VsCurtainBake();
	VsCardBuild(cpu_level, lost1, lost2);
	vc_curtain_y = -VC_CURTAIN_H;
	vc_end = 1;
	vc_won = (uint8_t) !lost1;
}

// The next opponent, behind the closed curtain.
static void VsCardNext(unsigned cpu_level)
{
	VsCardBuild(cpu_level, 0, 0);
	// 8F:EA58..EA61 again: a fresh card's build sends $26. The end
	// card does not -- 8F:EA50 tests the loser bits $04DE | $04E2,
	// which 8F:E887/E88F derive from the wins, zero for a new match
	// -- so the music restarts with the next opponent's card and
	// then runs on into the match (80:BB6C..BB71 does not resend).
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_VS);
	vc_curtain_y = 0;
	vc_end = 1;
	vc_won = 1;
	vc_state = VCS_UP;
}

// One frame of the card. VC_RUN = still up, VC_DONE = finished,
// VC_LEVELUP = the computer lost and the caller should hand the next
// opponent back through VsCardNext.
enum { VC_RUN, VC_DONE, VC_LEVELUP };

static int VsCardFrame(int skip)
{
	int rows = vc_curtain_y + VC_CURTAIN_H;

	LP_FbClear();
	if (rows > LP_FB_H)
		rows = LP_FB_H;
	if (rows > 0) {
		LP_FbTouch(0, 0, LP_FB_W, rows);
		memcpy(LP_Fb(), curtain_img - vc_curtain_y * LP_FB_W,
		       (size_t) rows * LP_FB_W);
	}

	++vc_tick;
	switch (vc_state) {
	case VCS_CARD:
		// A button ends the card early, exactly as loc_0FEACD does.
		if (vc_tick < PB_VC_HOLD && !skip)
			break;
		// 8F:EAF7..EB0F: a press has the sound and the same wait.
		if (skip) {
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
			ConfirmWait();
		}
		vc_tick = 0;
		if (!vc_end)
			return VC_DONE;
		vc_state = VCS_DOWN;
		break;
	case VCS_DOWN:
		vc_curtain_y += PB_VC_SLIDE;
		if (vc_curtain_y >= 0) {
			vc_curtain_y = 0;
			vc_tick = 0;
			vc_state = VCS_PAUSE;
		}
		break;
	case VCS_PAUSE:
		if (vc_tick < PB_VC_PAUSE)
			break;
		vc_tick = 0;
		// 8F:E73A: if the computer lost it takes the level up and
		// the card comes back on the next opponent; a human loss
		// goes straight to the last hold and out.
		if (vc_won)
			return VC_LEVELUP;
		vc_state = VCS_LAST;
		break;
	case VCS_UP:
		vc_curtain_y -= PB_VC_SLIDE;
		if (vc_curtain_y <= -VC_CURTAIN_H) {
			vc_curtain_y = -VC_CURTAIN_H;
			vc_tick = 0;
			vc_state = VCS_LAST;
		}
		break;
	default:
		if (vc_tick >= PB_VC_LAST || skip)
			return VC_DONE;
		break;
	}
	return VC_RUN;
}

// ---------------------------------------------------------------------
// CONTINUE? (sub_0FB26C), where both a lost versus match and a 1P game
// over go: the checkerboard, the lettering, YES and NO with a capsule
// round the choice, and the menu's own mini-Bub beside it (same art,
// same idle-blink script, same OBJ rows -- pb_mn_cur_*).
//
// $04DC is 1 in versus and 0 in 1P, and the difference is the CREDIT
// line: sub_0FB4EE returns at once when it is set, and otherwise prints
// "CREDIT" and the count under the choice. That count is real -- a YES
// spends one at 8F:B467 -- and when it reaches zero 8F:B3B1 takes the
// other arm of the screen entirely, clearing away the YES and NO it just
// drew and handing back the password instead.
//
// Everything but the capsule, the cursor and the credit digit is static,
// so it is baked; those move and are drawn per frame.
#define VQ_TITLE_PAL 0x60
#define VQ_CREDIT_PAL 0x70

// $0B04: the credits left, which a fresh game starts at the value the
// original gives one (8F:A5FA) and a password carries its own. The
// screen below spends them and the password codec round-trips them.
#define PW_CREDITS_DEFAULT 7
static uint8_t pw_credits;

// $0B06, the "had credits" flag. The reset clears it (85:8028 zeroes
// $0000..$0B08), the mode menu sets it the moment 1P PLAY or VS PLAY is
// picked off the top page (8F:A6DE, the $051A == 0 arm of the confirm)
// and the password decoder sets it from its credit nibble
// (8F:90EF..90FA). Its one reader is the ending's dispatcher, 8F:C0BD:
// below PB_ED_SHORT_MIN credits, set means stages 0 and 1 before the
// roll and clear means the blank short form -- so every game started
// from the menu gets the former (lua/fx75_credflag.lua logs the
// flag through a start, fx77_edmid.lua the arm itself).
static uint8_t pw_had_credits;

static int in_vscontinue;
static unsigned vq_cursor;
static uint8_t vq_versus;        // $04DC
static uint8_t vq_hold;          // 8F:B48D's frames between pick and act
// The GAME OVER form of the same screen ($051A set, sub_0FB13D ->
// loc_0FB1E5): the lettering and the crying face, with the PASSWORD box
// when the 1P credit form still had a credit to hand back. It waits
// for a button, or in the versus form 600 frames (8F:B444..B457), and
// leaves through loc_0FB22B: music $24 and RESULTS.
static uint8_t vq_over, vq_over_pw;
static uint16_t vq_over_t;
static uint16_t vq_timer;        // $04F0: the versus form's timeout

static void VsContinueBuild(int versus)
{
	unsigned i;
	int r, c;

	vq_versus = (uint8_t) versus;
	vq_timer = 0;
	// 8F:B3ED (the credit form) and 8F:E853 (versus): the CONTINUE?
	// music. The no-credit form is HandBackPassword's.
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_CONTINUE);
	for (i = 0; i < 4; ++i)
		LP_PalSet(VC_CHK_PAL + i, pb_vc_chk_pal[i]);
#if PB_VQ_HAS_CREDIT
	// The run draws through sub_0F8337, whose attr $09FA names 2bpp
	// palette row 7 -- the four colours sub_0F999B's tail loads.
	for (i = 0; i < 4; ++i)
		LP_PalSet(VQ_CREDIT_PAL + i, pb_vq_credit_pal[i]);
#endif
	for (i = 1; i < 12; ++i)
		LP_PalSet(VC_TEXT_PAL + i, pb_vc_text_pal[i]);
	for (i = 0; i < 16; ++i)
		LP_PalSet(VQ_TITLE_PAL + i, pb_vq_title_pal[i]);
	for (i = 1; i < 16; ++i)
		LP_PalSet(MN_OBJ_PAL + i, pb_mn_obj_pal[0][i]);

	for (r = 0; r < LP_FB_H / 8; ++r)
		for (c = 0; c < LP_FB_W / 8; ++c) {
			uint16_t w = pb_vc_chk[r % PB_VC_CHK_N]
			                      [c % PB_VC_CHK_N];

			BakeCell(pb_vc_chk_cells[w & 0x3FFF], c * 8, r * 8,
			         VC_CHK_PAL, (w >> 14) & 1, (w >> 15) & 1,
			         VC_CHK_PAL);
		}
#if PB_ROM_JP
	// JP 8F:B058: CHALLENGE heads the screen with text, not the capsule.
	if (versus == 2) {
		for (r = 0; r < PB_VQ_CH_H; ++r)
			for (c = 0; c < PB_VQ_CH_W; ++c) {
				uint16_t w = pb_vq_ch[r * PB_VQ_CH_W + c];

				if (w != 0xFFFF)
					BakeCell(pb_vc_glyphs[w & 0x3FFF],
					         pb_vq_ch_at.x + c * 8,
					         pb_vq_ch_at.y + r * 8, VC_TEXT_PAL,
					         (w >> 14) & 1, (w >> 15) & 1, 0);
			}
	} else
#endif
	for (r = 0; r < PB_VQ_TITLE_H; ++r)
		for (c = 0; c < PB_VQ_TITLE_W; ++c) {
			uint16_t w = pb_vq_title[r][c];

			BakeCell(pb_vq_title_cells[w & 0x3FFF],
			         pb_vq_title_at.x + c * 8,
			         pb_vq_title_at.y + r * 8, VQ_TITLE_PAL,
			         (w >> 14) & 1, (w >> 15) & 1, 0);
		}
	for (i = 0; i < 2; ++i)
		for (r = 0; r < PB_VQ_TEXT_H; ++r)
			for (c = 0; c < PB_VQ_TEXT_W; ++c) {
				uint16_t w = pb_vq_text[i]
				    [r * PB_VQ_TEXT_W + c];

				if (w == 0xFFFF)
					continue;
				BakeCell(pb_vc_glyphs[w & 0x3FFF],
				         pb_vq_text_at[i].x + c * 8,
				         pb_vq_text_at[i].y + r * 8,
				         VC_TEXT_PAL, (w >> 14) & 1,
				         (w >> 15) & 1, 0);
			}

	LP_FbBackdrop(backdrop_img);
	bd_theme = -1;
	in_vscontinue = 1;
	vq_cursor = 0;
	vq_hold = 0;
	memset(&mn_idle, 0, sizeof mn_idle);
}

#if PB_VQ_HAS_CREDIT
// sub_0FB4EE: the ASCII run and, PB_VQ_CREDIT_TEXT's length plus a blank
// cell along, the count as one more character of the same font
// (0x1B0 + (credits & 15), i.e. '0' + n) -- which past nine credits is
// whatever glyph follows the digits: thirteen shows as "CREDIT =" on
// the SNES (lua/fx88_credit13.lua). CREDITDIGITS (ships 1,
// docs/assets.md "Additions"): the count in decimal, the tens digit in
// the original's cell and the units one cell right.
static void VsCreditLine(void)
{
	static const char text[] = PB_VQ_CREDIT_TEXT;
	unsigned i, n = pw_credits;

	for (i = 0; i + 1 < sizeof text; ++i)
		LP_FbSprite(&pb_ed_font[(unsigned char) text[i] - 0x20], 0,
		            pb_vq_credit_at.x + (int) i * 8,
		            pb_vq_credit_at.y, VQ_CREDIT_PAL, 0);
	if (LP_CREDIT_DIGITS && n >= 10) {
		if (n > 99)
			n = 99;
		LP_FbSprite(&pb_ed_font[PB_VQ_CREDIT_ASCII0 - 0x20 + n / 10],
		            0, pb_vq_credit_digit_at.x,
		            pb_vq_credit_digit_at.y, VQ_CREDIT_PAL, 0);
		LP_FbSprite(&pb_ed_font[PB_VQ_CREDIT_ASCII0 - 0x20 + n % 10],
		            0, pb_vq_credit_digit_at.x + 8,
		            pb_vq_credit_digit_at.y, VQ_CREDIT_PAL, 0);
		return;
	}
	LP_FbSprite(&pb_ed_font[PB_VQ_CREDIT_ASCII0 - 0x20
	                        + (pw_credits & 15)], 0,
	            pb_vq_credit_digit_at.x, pb_vq_credit_digit_at.y,
	            VQ_CREDIT_PAL, 0);
}
#endif

static void VsContinueFrame(void)
{
	unsigned i;
	int r, c;

	LP_FbClear();
#if PB_VQ_HAS_CREDIT
	if (!vq_versus)
		VsCreditLine();
#endif

	// The capsule around the choice: map words 1 and 2 are the
	// checkerboard's own chars, 3 and up the capsule's.
	for (r = 0; r < PB_VQ_CAP_H; ++r)
		for (c = 0; c < PB_VQ_CAP_W; ++c) {
			uint16_t w = pb_vq_cap[r][c];
			unsigned ch = w & 0x3FF;
			int x = pb_vq_cap_at[vq_cursor].x + c * 8;
			int y = pb_vq_cap_at[vq_cursor].y + r * 8;

			if (ch == 0)
				continue;
			if (ch <= 2)
				MenuCell(w, pb_vc_chk_cells[ch - 1], x, y,
				         VC_CHK_PAL);
			else
				MenuCell(w, pb_vq_cap_cells[ch - 3], x, y,
				         VC_TEXT_PAL);
		}

	// The mini-Bub, on the menu's own idle-blink script.
	if (mn_idle.cnt == 0) {
		if (!pb_mn_idle[mn_idle.idx].dur)
			mn_idle.idx = 0;
		mn_idle.cur = pb_mn_idle[mn_idle.idx].comp;
		mn_idle.cnt = pb_mn_idle[mn_idle.idx].dur;
		++mn_idle.idx;
	}
	--mn_idle.cnt;
	for (i = 0; i < sizeof pb_mn_cur_pieces / sizeof pb_mn_cur_pieces[0];
	     ++i) {
		if (pb_mn_cur_pieces[i].comp != mn_idle.cur)
			continue;
		LP_FbSpriteF(pb_mn_cur_cells[pb_mn_cur_pieces[i].quad],
		             pb_mn_cur_pieces[i].size16,
		             PB_VQ_CURSOR_X + pb_mn_cur_pieces[i].dx,
		             pb_vq_cursor_y[vq_cursor]
		                 + pb_mn_cur_pieces[i].dy,
		             MN_OBJ_PAL, pb_mn_cur_pieces[i].hf,
		             pb_mn_cur_pieces[i].vf);
	}
}

// The choice (0 YES, 1 NO) under the pointer, or -1: each one's capsule.
static int VqHit(void)
{
	unsigned k;

	for (k = 0; k < 2; ++k)
		if (PtrIn(pb_vq_cap_at[k].x, pb_vq_cap_at[k].y,
		          PB_VQ_CAP_W * 8, PB_VQ_CAP_H * 8))
			return (int) k;
	return -1;
}

// ---------------------------------------------------------------------
// HANDICAP (sub_0FED2E), the level select 1P VS 2P goes through.
// sub_0FE860 -- the routine behind the character card -- branches on
// $051A, which is set when nobody in the match is a computer, and hands
// straight over to this: two panels, a portrait apiece over the menu's
// checkerboard, and a 1..5 strip with a marker under each player's
// choice. Confirming flashes the chosen number six times; once both
// have, it holds PB_HC_HOLD frames and writes $0A42/$0A44 -- the two
// levels the cadence and gauge tables are indexed by.
//
// The blocks are the menu's own page list, so they draw with
// pb_mn_glyphs; the portraits are the character card's, one variant a
// level. Everything is static between events, so it bakes into the
// backdrop and LP_FbClear reproduces it.
#define HC_TEXT_PAL MN_TEXT_PAL
#define HC_PAL(side) (0x60u + (side) * 16u)

static int in_handicap;
// $0A42/$0A44 in the original are globals that outlive the match, and
// the screen seeds its cursors from them. Reset clears them
// (85:8028..8041) and every versus start from the menu sets 3 (8F:A702)
// before the screen can read them; the attract's versus demo reads them
// as they stand, 0 until then (pb_vs.h PB_VS_CADENCE_L0).
static uint8_t hc_level[2];

static struct {
	uint8_t cur[2];    // $04DA / $04DC, the level 0..4
	uint8_t pick[2];   // $04DE / $04E2: 0 = choosing, then 1..6
	uint8_t blink[2];  // $04E0 / $04E4, frames left of the flash step
	unsigned hold;     // $04D6
} hc;

// One page-list block, at its own map position. The text rides on BG3,
// whose VOFS the NMI writer leaves alone, so a map row shows one line
// up (docs/gfx.md).
static void HcBlock(unsigned item)
{
	unsigned r, c;

	for (r = 0; r < pb_hc_items[item].h; ++r)
		for (c = 0; c < pb_hc_items[item].w; ++c) {
			uint16_t v = pb_hc_words[pb_hc_items[item].off
			                         + r * pb_hc_items[item].w + c];
			unsigned ch = v & 0x3FF;

			if (!ch || ch > PB_MN_NGLYPH)
				continue;
			BakeCell(pb_mn_glyphs[ch - 1],
			         (int) (pb_hc_items[item].col + c) * 8,
			         (int) (pb_hc_items[item].row + r) * 8 - 1,
			         HC_TEXT_PAL, (v >> 14) & 1, (v >> 15) & 1, 0);
		}
}

// sub_0F977F: the chosen level's own 2x2 block, over its two cells of
// the strip.
static void HcPick(unsigned who)
{
	unsigned k;

	for (k = 0; k < 4; ++k) {
		uint16_t v = pb_hc_digits[hc.cur[who]][k];
		unsigned ch = v & 0x3FF;

		if (!ch || ch > PB_MN_NGLYPH)
			continue;
		BakeCell(pb_mn_glyphs[ch - 1],
		         (int) (pb_hc_pick[who].col + hc.cur[who] * 2
		                + (k & 1)) * 8,
		         (int) (pb_hc_pick[who].row + (k >> 1)) * 8 - 1,
		         HC_TEXT_PAL, (v >> 14) & 1, (v >> 15) & 1, 0);
	}
}

// Under the two panels, the keys the shared pad gives each player --
// CONTROLLER SELECT's own explanation (CtlHelp), in the same font and
// colours, each side's under its own panel (the user's request,
// 2026-11-14). The same keys pick the level here: 1P moves on the d-pad
// and confirms with L, 2P on C and D and with R. Not in the original:
// docs/assets.md "Additions".
static void HcHelp(void)
{
	// x is the line's left edge: the heading centred on the screen,
	// each side's two lines as one 10-character block centred under
	// its panel, so the keys line up as CtlHelp's do. y keeps the
	// lines close under the panels (whose border ends on line 178):
	// gaps of 4, 3 and 2 lines, so the last ends on 211 and a CRT's
	// overscan does not take it (the user's request, 2026-11-14).
	static const struct { int x, y; const char *s; } lines[] = {
		{ 128 - 27 * 4, 183, "1P VS 2P SHARES ONE GAMEPAD" },
		{ 64 - 10 * 4, 194, "AIM  D-PAD" },
		{ 64 - 10 * 4, 204, "FIRE L" },
		{ 192 - 10 * 4, 194, "AIM  C D" },
		{ 192 - 10 * 4, 204, "FIRE R" },
	};
	unsigned i, k;

	for (i = 0; i < sizeof lines / sizeof lines[0]; ++i) {
		int x = lines[i].x;

		for (k = 0; lines[i].s[k]; ++k) {
			unsigned ch = (unsigned char) lines[i].s[k];

			if (ch > 0x20 && ch < 0x80)
				BakeCell(HelpGlyph(ch), x + (int) k * 8,
				         lines[i].y, HC_TEXT_PAL, 0, 0, 0);
		}
	}
}

static void HcDraw(void)
{
	unsigned who, i;
	int r, c;

	// The checkerboard is the MENU's, not the character card's: this
	// screen draws its text out of the menu's page lists, so on a
	// mixed romset both have to come from the same image.
	for (r = 0; r < LP_FB_H / 8; ++r)
		for (c = 0; c < LP_FB_W / 8; ++c) {
			uint16_t v = pb_mn_chk_pattern[r & 3][c & 3];

			BakeCell(pb_mn_chk_cells[(v & 0x3FF) - 0x11],
			         c * 8, r * 8, MN_CHK_PAL,
			         (v >> 14) & 1, (v >> 15) & 1, MN_CHK_PAL);
		}

	// sub_0FEBCC: the portraits, the cursor picking the variant. They
	// go into the BG2 shadow, whose row shows at row * 8 exactly.
	for (who = 0; who < 2; ++who) {
		int mirror = (int) who == PB_VC_MIRROR_SIDE;

		for (r = 0; r < PB_VC_BLOCK; ++r)
			for (c = 0; c < PB_VC_BLOCK; ++c) {
				int sc = mirror ? PB_VC_BLOCK - 1 - c : c;
				uint16_t v = pb_vl_blocks[who][hc.cur[who]]
				    [r * PB_VC_BLOCK + sc];

				BakeCell(pb_vc_chars[v & 0x3FFF],
				         pb_vl_side[who].x + c * 8,
				         pb_vl_side[who].y + r * 8,
				         HC_PAL(who),
				         ((v >> 14) & 1) ^ mirror,
				         (v >> 15) & 1, (uint8_t) HC_PAL(who));
			}
	}

	// The panels, the heading and the 1P/2P plates, then each side's
	// strip and marker -- unless that side has confirmed, when
	// sub_0FEBF1 has taken the strip away and left the chosen number
	// flashing in its place.
	for (i = 0; i < PB_HC_NSETUP - 2u; ++i)
		HcBlock(i);
	HcHelp();
	for (who = 0; who < 2; ++who) {
		// The strip only goes away on the flash's first step, so
		// it survives the three frames the pick itself takes.
		if (hc.pick[who] <= 1)
			HcBlock(pb_hc_strip[who]);
		if (!hc.pick[who])
			HcBlock(pb_hc_mark[who][hc.cur[who]]);
		else if (hc.pick[who] > 1 && !(hc.pick[who] & 1))
			HcPick(who);
	}
	// All of it went into the shared backdrop image, so the round
	// theme BackdropBuild cached there is gone: without this the next
	// versus round kept HANDICAP's heading in its HUD row, where
	// nothing of the round's covers the image. And the clear must be
	// told to restore this image, not whatever the last screen
	// declared (after a round, its cached field).
	LP_FbBackdrop(backdrop_img);
	bd_theme = -1;
}

static void HcStart(void)
{
	unsigned i, who;

	in_handicap = 1;
	// 8F:EA58..EA61: $26 at the card module's build, ahead of its
	// $051A branch (8F:EA6B), so the two-human LEVEL SELECT gets it
	// as the character card does; the gate at 8F:EA50 is the loser
	// bits $04DE | $04E2, zero on the way in from the menu.
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_VS);
	for (who = 0; who < 2; ++who) {
		hc.cur[who] = (uint8_t) (hc_level[who] - 1u);
		hc.pick[who] = 0;
		hc.blink[who] = 0;
	}
	hc.hold = PB_HC_HOLD;

	for (i = 0; i < 4; ++i)
		LP_PalSet(MN_CHK_PAL + i, pb_mn_chk_pal[i]);
	// Its own eight text colours, over the menu's twelve.
	for (i = 1; i < 8; ++i)
		LP_PalSet(HC_TEXT_PAL + i, pb_hc_pal[i]);
	for (who = 0; who < 2; ++who)
		for (i = 0; i < 16; ++i)
			LP_PalSet(HC_PAL(who) + i,
			          pb_vc_pal[pb_vl_idx[who]][i]);
	HcDraw();
}

// One frame. Returns nonzero once both players have confirmed and the
// hold has run out, with hc_level holding what loc_0FECFF writes.
static int HcFrame(unsigned edges, unsigned edges2)
{
	unsigned who, mv_l[2], mv_r[2], ok[2];
	int redraw = 0;
	int pad2 = LP_Pad2Present();

	// loc_0FEDF4 counts the hold down at the top of its loop, once both
	// have answered (blink still running or not), so the confirming
	// frame itself does not count; then loc_0FECFF fades out and
	// writes the levels.
	if (hc.pick[0] && hc.pick[1] && --hc.hold == 0) {
		ScreenFadeOut();
		hc_level[0] = (uint8_t) (hc.cur[0] + 1u);
		hc_level[1] = (uint8_t) (hc.cur[1] + 1u);
		in_handicap = 0;
		return 1;
	}

	// The two share controller 1, as they do in the round: 1P moves on
	// Left/Right and confirms as the original does (Start/A/B) or with
	// the L it fires with; 2P moves on C/D and confirms with its R --
	// always, so a second pad (or one the console only reports) never
	// takes 2P's controls away (the user's request, 2026-11-08). A
	// second pad, if one is plugged in, also answers for 2P the
	// ordinary way.
	mv_l[0] = edges & GAMEPAD_BTN_LEFT;
	mv_r[0] = edges & GAMEPAD_BTN_RIGHT;
	ok[0] = edges & (GAMEPAD_BTN_START | GAMEPAD_BTN_A | GAMEPAD_BTN_B
	                 | GAMEPAD_BTN_LTRIG);
	mv_l[1] = (edges & GAMEPAD_BTN_C)
	          | (pad2 ? edges2 & GAMEPAD_BTN_LEFT : 0u);
	mv_r[1] = (edges & GAMEPAD_BTN_D)
	          | (pad2 ? edges2 & GAMEPAD_BTN_RIGHT : 0u);
	ok[1] = (edges & GAMEPAD_BTN_RTRIG)
	        | (pad2 ? edges2 & (GAMEPAD_BTN_START | GAMEPAD_BTN_A
	                            | GAMEPAD_BTN_B) : 0u);

	// sub_0FEBF1's confirm flash: a step every PB_HC_BLINK frames,
	// PB_HC_BLINK_STEPS of them, ending on the visible one.
	for (who = 0; who < 2; ++who) {
		if (!hc.pick[who] || hc.pick[who] >= PB_HC_BLINK_STEPS)
			continue;
		if (--hc.blink[who] != 0)
			continue;
		hc.blink[who] = PB_HC_BLINK;
		++hc.pick[who];
		redraw = 1;
	}

	// The moves are silent (8F:EE23..EE3E, EE72..EE8D); only the
	// confirm queues a sound, $0C (8F:EE52..EE5E, EEA1..EEAD).
	for (who = 0; who < 2; ++who) {
		if (hc.pick[who])
			continue;
		if (mv_r[who] && hc.cur[who] + 1u < PB_HC_NLEVEL) {
			++hc.cur[who];
			redraw = 1;
		}
		if (mv_l[who] && hc.cur[who]) {
			--hc.cur[who];
			redraw = 1;
		}
		if (ok[who]) {
			hc.pick[who] = 1;
			hc.blink[who] = PB_HC_BLINK;
			redraw = 1;
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
		}
	}

	if (redraw)
		HcDraw();
	LP_FbClear();
	return 0;
}

// ---------------------------------------------------------------------
// The two-human round tally (sub_0FE557), which is sub_0FE860's last
// face: $051A set, as on HANDICAP, but with a loser flag on. Same
// checkerboard and the same two portraits -- the character card's own,
// in the pose of who lost -- with page-list 7 over them: VICTORY,
// DEFEAT and DRAW down each side, a percentage of victory apiece, and a
// capsule the players move between START and END.
//
// The record it shows is the SESSION's, and pb_vs_match clears the
// per-match copy, so lp_main carries it here.
static int in_tally;
// JP 8F:E67C..E6A7: two humans' song stops as the $20-frame fade to the tally ends.
static uint8_t tl_stop;
static uint8_t tl_cursor;        // $04DA: 0 = START, 1 = END
static uint8_t tl_pose[2];       // $04E0 / $04E4
static unsigned tl_val[5];       // as pb_tl_nums[].src indexes them
static unsigned vs_rec[3];       // $0960 / $0962 / $096C

// The match that just ended goes on the session's totals, which the mode
// entry zeroes (80:8245..824B) and nothing else does: the original adds
// to them round by round (sub_00FC2E), pb_vs_match clears the per-match
// copy, and the cap is the $99 at 80:FC56.
static void VsSessionTake(void)
{
	unsigned i;

	vs_rec[0] += vs.total[PB_VS_P1];
	vs_rec[1] += vs.total[PB_VS_P2];
	vs_rec[2] += vs.draws;
	for (i = 0; i < 3; ++i)
		if (vs_rec[i] > 99u)
			vs_rec[i] = 99u;
}

// sub_05BAC1's versus arms, run wherever a versus session may be ending:
// as the continue screen is left, on either answer (8F:B245), after the
// versus ending and at the two-human tally's END (8F:E846).
static void VsRecordNote(void)
{
	unsigned hit = 0;

	if (vs.cpu[1]) {
		// loc_05BBA3. $0ABC picks the human's side, and in the port
		// the computer always sits on the right (docs/assets.md).
		if (pb_vs_record(&vsrec[VSREC_CPU], vs_rec[0], vs_rec[1],
		                 vs_rec[2]))
			hit = REC_VSCPU;
	} else {
		// loc_05BB5F: either seat can beat it, P1's reading first.
		if (pb_vs_record(&vsrec[VSREC_2P], vs_rec[0], vs_rec[1],
		                 vs_rec[2]))
			hit = REC_VS2P;
		if (pb_vs_record(&vsrec[VSREC_2P], vs_rec[1], vs_rec[0],
		                 vs_rec[2]))
			hit = REC_VS2P;
	}
	if (hit) {
		rec_new |= hit;
		LP_SaveWrite(LP_SAVE_OFF_VSTALLY, vsrec, sizeof vsrec);
	}
}

// sub_0F8626: value * 100 over the games played, and 8F:E58E rounds up
// when the two digits after it reach PB_TL_ROUND.
static unsigned TlPct(unsigned v, unsigned total)
{
	unsigned q, r;

	if (!total)
		return 0;
	q = v * 100u / total;
	r = v * 100u % total;
	return q + ((r * 100u / total) >= PB_TL_ROUND ? 1u : 0u);
}

// sub_0F97A2: `n` decimal digits, most significant first, a cell each.
// Leading zeros are blanked unless `lead`, but the last digit always
// draws.
static void TlNumber(unsigned v, unsigned n, int lead, int row, int col)
{
	unsigned p = 1, i, k, seen = lead ? 1u : 0u;

	for (i = 1; i < n; ++i)
		p *= 10;
	for (i = 0; i < n; ++i, p /= 10) {
		unsigned dig = (v / p) % 10u;

		if (dig)
			seen = 1;
		if (seen || i + 1 == n)
			for (k = 0; k < PB_TL_DIG_W * PB_TL_DIG_H; ++k) {
				uint16_t word = pb_tl_digits[dig][k];
				unsigned ch = word & 0x3FF;

				if (!ch || ch > PB_MN_NGLYPH)
					continue;
				BakeCell(pb_mn_glyphs[ch - 1],
				         (col + (int) (i * PB_TL_DIG_W
				                       + k % PB_TL_DIG_W)) * 8,
				         (row + (int) (k / PB_TL_DIG_W)) * 8 - 1,
				         MN_TEXT_PAL, (word >> 14) & 1,
				         (word >> 15) & 1, 0);
			}
	}
}

static void TlBlock(unsigned item)
{
	unsigned r, c;

	for (r = 0; r < pb_tl_items[item].h; ++r)
		for (c = 0; c < pb_tl_items[item].w; ++c) {
			uint16_t v = pb_tl_words[pb_tl_items[item].off
			                         + r * pb_tl_items[item].w + c];
			unsigned ch = v & 0x3FF;

			if (!ch || ch > PB_MN_NGLYPH)
				continue;
			BakeCell(pb_mn_glyphs[ch - 1],
			         (int) (pb_tl_items[item].col + c) * 8,
			         (int) (pb_tl_items[item].row + r) * 8 - 1,
			         MN_TEXT_PAL, (v >> 14) & 1, (v >> 15) & 1, 0);
		}
}

static void TlDraw(void)
{
	unsigned who, i;
	int r, c;

	for (r = 0; r < LP_FB_H / 8; ++r)
		for (c = 0; c < LP_FB_W / 8; ++c) {
			uint16_t v = pb_mn_chk_pattern[r & 3][c & 3];

			BakeCell(pb_mn_chk_cells[(v & 0x3FF) - 0x11],
			         c * 8, r * 8, MN_CHK_PAL,
			         (v >> 14) & 1, (v >> 15) & 1, MN_CHK_PAL);
		}

	// sub_0FE48F's portraits: with two humans the indices are 0 and 1,
	// and the state is that player's loser flag -- both zero on a draw
	// (loc_0FEAAD zeroes them when they agree).
	for (who = 0; who < 2; ++who) {
		int mirror = (int) who == PB_VC_MIRROR_SIDE;

		for (r = 0; r < PB_VC_BLOCK; ++r)
			for (c = 0; c < PB_VC_BLOCK; ++c) {
				int sc = mirror ? PB_VC_BLOCK - 1 - c : c;
				uint16_t v = pb_vc_blocks[who][tl_pose[who]]
				    [r * PB_VC_BLOCK + sc];

				BakeCell(pb_vc_chars[v & 0x3FFF],
				         pb_tl_side[who].x + c * 8,
				         pb_tl_side[who].y + r * 8,
				         VC_PAL(who),
				         ((v >> 14) & 1) ^ mirror,
				         (v >> 15) & 1, (uint8_t) VC_PAL(who));
			}
	}

	for (i = 0; i < 3; ++i)
		for (r = 0; r < 4; ++r)
			BakeCell(pb_vc_vs_cells[i][r],
			         pb_vc_vs_at[i].x + (r & 1) * 8,
			         PB_TL_VS_Y + (r >> 1) * 8,
			         VC_VS_PAL, 0, 0, 0);

	for (i = 0; i < PB_TL_NITEM; ++i)
		TlBlock(i);
	for (i = 0; i < PB_TL_NNUM; ++i)
		TlNumber(tl_val[pb_tl_nums[i].src], pb_tl_nums[i].digits + 1u,
		         pb_tl_nums[i].lead, pb_tl_nums[i].row,
		         pb_tl_nums[i].col);

	// sub_0FE6B2's capsule, over the word the cursor is on. Chars 1
	// and 2 are the checkerboard's own, as on the menu's pages.
	for (r = 0; r < PB_TL_CAP_H; ++r)
		for (c = 0; c < PB_TL_CAP_W; ++c) {
			uint16_t v = pb_tl_cap[r * PB_TL_CAP_W + c];
			unsigned ch = v & 0x3FF;
			int x = (pb_tl_cap_at[tl_cursor].col + c) * 8;
			int y = (pb_tl_cap_at[tl_cursor].row + r) * 8;

			if (!ch)
				continue;
			if (ch <= 2)
				BakeCell(pb_mn_chk_cells[ch - 1], x, y,
				         MN_CHK_PAL, (v >> 14) & 1,
				         (v >> 15) & 1, 0);
			else
				BakeCell(pb_mn_cap_cells[ch - 3], x, y,
				         MN_TEXT_PAL, (v >> 14) & 1,
				         (v >> 15) & 1, 0);
		}
	// The shared backdrop image holds the tally now, not the round's
	// cached theme (see HcDraw) -- and it is what the clear restores:
	// the tally follows a versus round, whose cached field was still
	// the declared image, so the screen showed the round's last frame
	// under the tally's palettes, flickering between the two pages,
	// with the tally running unseen behind it.
	LP_FbBackdrop(backdrop_img);
	bd_theme = -1;
}

static void TlStart(void)
{
	unsigned i, who, total;

	// sub_0F8626 sums what it is given, and 8F:E583 gives it $096C as
	// it stands -- a binary count (80:FC69..FC72) -- beside the two
	// wins it has converted out of BCD.
	total = vs_rec[0] + vs_rec[1] + vs_rec[2];
	tl_val[0] = vs_rec[0];
	tl_val[1] = vs_rec[1];
	tl_val[2] = vs_rec[2];
	tl_val[3] = TlPct(vs_rec[0], total);
	tl_val[4] = TlPct(vs_rec[1], total);

	// 8F:E88D takes the two poses from the loser flags the caller
	// passed, and loc_0FEAAD zeroes both when they agree.
	tl_pose[0] = (vs.loser & PB_VS_LOST_P1) ? 1u : 0u;
	tl_pose[1] = (vs.loser & PB_VS_LOST_P2) ? 1u : 0u;
	if (tl_pose[0] == tl_pose[1])
		tl_pose[0] = tl_pose[1] = 0;
	tl_cursor = 0;
	in_tally = 1;
	tl_stop = PB_ROM_JP ? 0x20 : 0;

	for (i = 0; i < 4; ++i)
		LP_PalSet(MN_CHK_PAL + i, pb_mn_chk_pal[i]);
	for (i = 1; i < 12; ++i)
		LP_PalSet(VC_TEXT_PAL + i, pb_vc_text_pal[i]);
	for (i = 1; i < 16; ++i)
		LP_PalSet(VC_VS_PAL + i, pb_vc_vs_pal[i]);
	for (who = 0; who < 2; ++who)
		for (i = 0; i < 16; ++i)
			LP_PalSet(VC_PAL(who) + i, pb_vc_pal[who][i]);
	TlDraw();
}

// One frame. Returns 0 while it is up, 1 for START (another match) and
// 2 for END (the mode menu), which is what $04DA picks.
static int TlFrame(unsigned edges, unsigned edges2)
{
	unsigned in = edges;

	if (tl_stop && --tl_stop == 0)
		LP_SoundCmd(0, PB_SLOT_MUSIC, 0);

	if (LP_Pad2Present())
		in |= edges2;
	// loc_0FEB89: Left or Right from either pad toggles the choice.
	if (in & (GAMEPAD_BTN_LEFT | GAMEPAD_BTN_RIGHT | GAMEPAD_BTN_C
	          | GAMEPAD_BTN_D)) {
		tl_cursor ^= 1u;
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		TlDraw();
	}
	LP_FbClear();
	if (in & (GAMEPAD_BTN_START | GAMEPAD_BTN_A | GAMEPAD_BTN_B
	          | GAMEPAD_BTN_LTRIG | GAMEPAD_BTN_RTRIG)) {
		in_tally = 0;
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
		return tl_cursor ? 2 : 1;
	}
	return 0;
}

// ---------------------------------------------------------------------
// Password entry and display (docs/disasm.md "Passwords"). Both are
// states of the same bank-8F screen engine the menu uses -- the
// checkerboard behind, the selection box on BG2, everything else out of
// the ROM's own map blocks. sub_0FB6CE drives entry; sub_0FB51B shows
// the password the game hands back once the credits are spent (the
// credit line itself is VsCreditLine, on the continue screen; there is
// no countdown -- docs/disasm.md "The continue screen").
#define PW_TEXT_PAL 0x50
#define PW_CHK_PAL 0x40

// The four cursor cells past the 32 symbols ($04D8 0x20..0x23).
// JP 8F:B75D has cell $20 move right and 8F:B772 cell $21 left; the US
// 8F:B793 and 8F:B7A8 are the other way about.
#define PW_CELL_LEFT (PB_ROM_JP ? 33 : 32)
#define PW_CELL_RIGHT (PB_ROM_JP ? 32 : 33)
#define PW_CELL_END 34
#define PW_CELL_QUIT 35

static int in_password;          // 0 = no, 1 = entry, 2 = showing one
static unsigned pw_cursor;       // $04D8
static unsigned pw_slot;         // $04EC, the slot the next symbol fills
static unsigned pw_blink;        // $04EA, one step per 30 frames
static unsigned pw_blink_t;      // $04D6, that 30-frame counter
static unsigned pw_error;        // $04F0, the 120-frame rejection hold
static unsigned pw_msg;          // $04EE, which heading frame it shows
static uint8_t pw_sym[PB_PW_LEN];
static uint8_t pw_prev[PB_PW_LEN];    // $0536..$0540
static pb_password_t pw_loaded;
// The character beside the heading: its pose ($04E2), the frames left on
// it ($04E4) and its entry in the script ($04E6 / 4).
static uint8_t pw_bub, pw_bub_i;
static uint16_t pw_bub_t;
// A rejection's two frames with the heading gone (8F:B8BF..B8DD), and
// what is left of the rejection to do after them.
static uint8_t pw_flash;

static void PwChar(uint16_t ref, int col, int row)
{
	if (ref == 0xFFFF)
		return;
	// The same BG3 font the menu draws with, so a map row lands a
	// line up. The selection boxes are BG2 and do not (PwBox).
	BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, pb_pw_chars[ref & 0x3FF],
	           col * 8, row * 8 - 1, PW_TEXT_PAL, (ref >> 14) & 1,
	           (ref >> 15) & 1, 0);
}

static void PwBlock(unsigned blk, unsigned frame)
{
	unsigned w = pb_pw_blocks[blk].w, h = pb_pw_blocks[blk].h;
	unsigned off = pb_pw_blocks[blk].off + frame * w * h;
	unsigned r, c;

	if (frame >= pb_pw_blocks[blk].frames)
		off = pb_pw_blocks[blk].off;
	for (r = 0; r < h; ++r)
		for (c = 0; c < w; ++c)
			PwChar(pb_pw_block_words[off + r * w + c],
			       pb_pw_blocks[blk].col + (int) c,
			       pb_pw_blocks[blk].row + (int) r);
}

// One symbol value (0..32, 32 being the empty-slot marker) at a cell.
static void PwGlyph(unsigned value, int col, int row)
{
	unsigned i;

	for (i = 0; i < PB_PW_GW * PB_PW_GH; ++i)
		PwChar(pb_pw_glyphs[value][i], col + (int) (i % PB_PW_GW),
		       row + (int) (i / PB_PW_GW));
}

// A selection box. Its words are relative chars (runtime bias +0x10):
// 0 blank, 1/2 the checkerboard cells, >= 3 the box art.
static void PwBox(unsigned box, int col, int row)
{
	unsigned w = pb_pw_boxes[box].w, h = pb_pw_boxes[box].h, r, c;

	for (r = 0; r < h; ++r)
		for (c = 0; c < w; ++c) {
			uint16_t v = pb_pw_box_words[pb_pw_boxes[box].off
			                             + r * w + c];
			unsigned ch = v & 0x3FF;
			int hf = (v >> 14) & 1, vf = (v >> 15) & 1;

			if (ch == 0)
				continue;
			BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H,
			           ch <= 2 ? pb_pw_chk_cells[ch - 1]
			                   : pb_pw_box_cells[ch - 3],
			           (col + (int) c) * 8, (row + (int) r) * 8,
			           ch <= 2 ? PW_CHK_PAL : PW_TEXT_PAL,
			           hf, vf, 0);
		}
}

static void PasswordBuild(int show)
{
	unsigned i;
	int r, c;

	for (i = 0; i < 8; ++i)
		LP_PalSet(PW_TEXT_PAL + i, pb_pw_text_pal[i]);
	for (i = 0; i < 4; ++i)
		LP_PalSet(PW_CHK_PAL + i, pb_pw_chk_pal[i]);
	for (r = 0; r < 28; ++r)
		for (c = 0; c < 32; ++c) {
			uint16_t w = pb_pw_chk_pattern[r & 3][c & 3];

			BakeCell(pb_pw_chk_cells[(w & 0x3FF) - 0x11], c * 8,
			         r * 8, PW_CHK_PAL, (w >> 14) & 1,
			         (w >> 15) & 1, PW_CHK_PAL);
		}
	LP_FbBackdrop(backdrop_img);
	bd_theme = -1;

	in_password = show ? 2 : 1;
	pw_cursor = 0;
	pw_slot = 0;
	// 8F:B6D4..B6E0: the character starts on the rest pose for 0x78.
	pw_bub = pb_mn_idle[0].comp;
	pw_bub_t = 0x78;
	pw_bub_i = 0;
	pw_flash = 0;
	for (i = 1; i < 16; ++i)
		LP_PalSet(MN_OBJ_PAL + i, pb_mn_obj_pal[0][i]);
	pw_blink = 0;
	pw_blink_t = 0;
	pw_error = 0;
	pw_msg = 0;
	if (!show) {
		// 8F:B6EF fills both the entry and the compare copy with
		// the blank marker.
		memset(pw_sym, PB_PW_BLANK, sizeof pw_sym);
		memset(pw_prev, PB_PW_BLANK, sizeof pw_prev);
	}
}

// The password for where the player stands, put up the way the original
// does it: sub_0FB51B runs the encoder (sub_0F8F39) at display time, so
// the credits it carries are the ones left after any that were spent.
static void RsBuild(int from_game);

// The GAME OVER form (loc_0FB1E5 and sub_0FB120): over the screen's
// checkerboard, the lettering at its own map cell and the crying face
// -- portrait variant 5 of BUB or BOB, $04D4 & 1, at side 6 + that --
// and, when `password` is set (8F:B4BD..B4C2: the credit form with a
// credit left, or the no-credit entry at 8F:B3B1), sub_0FB51B's
// PASSWORD box with the password pw_sym holds. Music $22 (8F:B4A7,
// 8F:B3CC). Seen on the SNES 2026-09-07 (lua/out/go1p_*,
// goch_*, govs_*): the same screen ends every mode.
//
// $04D4 here is the screen's B2 (sub_0FB26C, 8F:B271..B273), and B2
// is WHO IS PLAYING, not the continue count: the 1P and CHALLENGE
// entry 80:BA36..BA46 sets it to -1 when $0822 (the player index,
// 2 for a game the second pad started) is nonzero and 0 otherwise;
// the versus entry 8F:E824..E829 passes the card's own $04D4, which
// sub_0FE860 (8F:E87A..E87C) took from the menu's pad-2 flag. (A
// match of two humans, $051A set, never reaches the screen: 8F:E7DF
// ..E7E2.) The port's menu has no second-pad start, so its player
// index is always 0 and the face is BUB in every mode. It used to
// take `continues & 1`, which put BOB up after the first loss.
static void GameOverBuild(int password)
{
	unsigned i, idx = 0;
	int r, c;

	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_PASSWORD);
	for (i = 0; i < 4; ++i)
		LP_PalSet(VC_CHK_PAL + i, pb_vc_chk_pal[i]);
	for (i = 0; i < 16; ++i)
		LP_PalSet(VQ_TITLE_PAL + i, pb_vq_title_pal[i]);
	// The face's sixteen colours on side 1's slot, clear of the
	// lettering's at side 0's.
	for (i = 1; i < 16; ++i)
		LP_PalSet(VC_PAL(1) + i, pb_vc_pal[idx][i]);
	if (password)
		for (i = 0; i < 8; ++i)
			LP_PalSet(PW_TEXT_PAL + i, pb_pw_text_pal[i]);

	for (r = 0; r < LP_FB_H / 8; ++r)
		for (c = 0; c < LP_FB_W / 8; ++c) {
			uint16_t w = pb_vc_chk[r % PB_VC_CHK_N]
			                      [c % PB_VC_CHK_N];

			BakeCell(pb_vc_chk_cells[w & 0x3FFF], c * 8, r * 8,
			         VC_CHK_PAL, (w >> 14) & 1, (w >> 15) & 1,
			         VC_CHK_PAL);
		}
	for (r = 0; r < PB_VQ_OVER_H; ++r)
		for (c = 0; c < PB_VQ_OVER_W; ++c) {
			uint16_t w = pb_vq_over[r][c];

			if (w == 0xFFFF)
				continue;   // the map's filler between the words
			BakeCell(pb_vq_over_cells[w & 0x3FFF],
			         pb_vq_over_at.x + c * 8,
			         pb_vq_over_at.y + r * 8, VQ_TITLE_PAL,
			         (w >> 14) & 1, (w >> 15) & 1, 0);
		}
	for (r = 0; r < PB_VC_BLOCK; ++r)
		for (c = 0; c < PB_VC_BLOCK; ++c) {
			uint16_t w = pb_vo_blocks[idx][r * PB_VC_BLOCK + c];

			BakeCell(pb_vc_chars[w & 0x3FFF],
			         pb_vo_side[idx].x + c * 8,
			         pb_vo_side[idx].y + r * 8, VC_PAL(1),
			         (w >> 14) & 1, (w >> 15) & 1, 0);
		}
	LP_FbBackdrop(backdrop_img);
	bd_theme = -1;
	in_vscontinue = 1;
	vq_over = 1;
	vq_over_pw = (uint8_t) password;
	vq_over_t = 0;
	vq_hold = 0;
}

// Leaving the GAME OVER form (loc_0FB22B): the record was judged as
// the round was lost, music $24, then RESULTS in every mode.
static void GameOverLeave(void)
{
	in_vscontinue = 0;
	vq_over = 0;
	in_vs = 0;
	in_ch = 0;
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_CONTINUE);
	RsBuild(1);
}

static void HandBackPassword(void)
{
	// 8F:B3D5: the continue screen's password half plays $22.
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_PASSWORD);
	pw_loaded.round = (uint8_t) (round_idx + 1);
	pw_loaded.continues = (uint8_t)
	    (continues < 1 ? 1 : continues > 99 ? 99 : continues);
	pw_loaded.credits = pw_credits;
	pb_password_encode(&pw_loaded, ENTROPY(), pw_sym);
	// Shown inside the continue screen's GAME OVER form (sub_0FB51B
	// under loc_0FB1E5), not on a screen of its own.
	GameOverBuild(1);
}

static void PasswordFrame(void)
{
	unsigned i;

	LP_FbClear();
	if (in_password == 2) {
		PwBlock(PB_PW_BLK_SHOW, 0);
		for (i = 0; i < PB_PW_LEN; ++i)
			PwGlyph(pw_sym[i],
			        PB_PW_SHOW_COL + (int) (i * PB_PW_GW),
			        PB_PW_SHOW_ROW);
		return;
	}

	// sub_0FB661 draws the heading and its frame without their priority
	// bit -- gone behind the checkerboard -- while $04F0 is 1 or 2, the
	// rejection's last two frames (8F:B68E..B6B7); the rejection's own
	// two-frame hold blanks the heading alone (8F:B8CB..B8DD).
	int hide_box = pw_error == 1 || pw_error == 2;

	// BG2 first: the box under the cursor and the heading's frame.
	PwBox(pb_pw_boxid[pw_cursor], pb_pw_cells[pw_cursor].col,
	      pb_pw_cells[pw_cursor].row);
#ifdef PB_PW_TITLEBOX
	if (!hide_box)
		PwBox(PB_PW_TITLEBOX, PB_PW_TITLEBOX_COL, PB_PW_TITLEBOX_ROW);
#endif

	// Then the text layer. The heading has four frames: ENTER
	// PASSWORD, INCORRECT, TRY AGAIN and a row of dashes; a rejected
	// password walks it (8F:B8E1..B916), and $04F0 picks it (8F:B6C0).
	if (!hide_box && !pw_flash)
		PwBlock(PB_PW_BLK_TITLE, pw_error ? pw_msg : 0);
	PwBlock(PB_PW_BLK_SLOTS, 0);
	PwBlock(PB_PW_BLK_GRID, 0);
	PwBlock(PB_PW_BLK_LEFT, 0);
	PwBlock(PB_PW_BLK_RIGHT, 0);
	PwBlock(PB_PW_BLK_END, 0);
	PwBlock(PB_PW_BLK_QUIT, 0);

	// The six typed symbols. sub_0FB625 drops the priority bit on the
	// slot being filled every other 30-frame tick, which on a
	// checkerboard-backed BG3 means it disappears -- that blink is
	// the caret. sub_0FB625 hides it while $04EA is even and never with
	// the cursor on END (8F:B62D..B644); $04EA goes to 1 on the first
	// tick, so the caret shows for 30 frames and then hides for 30.
	for (i = 0; i < PB_PW_LEN; ++i) {
		if (i == pw_slot && pw_cursor != PW_CELL_END
		    && !(pw_blink & 1))
			continue;
		PwGlyph(pw_sym[i], PB_PW_ENTRY_COL + (int) (i * PB_PW_GW),
		        PB_PW_ENTRY_ROW);
	}

	// 8F:BAF2..BB0D: the character beside the heading, in the pose
	// PasswordInput's script step left it.
	{
		for (i = 0; i < sizeof pb_mn_cur_pieces
		                / sizeof pb_mn_cur_pieces[0]; ++i) {
			if (pb_mn_cur_pieces[i].comp != pw_bub)
				continue;
			LP_FbSpriteF(pb_mn_cur_cells[pb_mn_cur_pieces[i].quad],
			             pb_mn_cur_pieces[i].size16,
			             PB_PW_CUR_X + pb_mn_cur_pieces[i].dx,
			             PB_PW_CUR_Y + pb_mn_cur_pieces[i].dy,
			             MN_OBJ_PAL, pb_mn_cur_pieces[i].hf,
			             pb_mn_cur_pieces[i].vf);
		}
	}
}

// What the entry screen did this frame.
enum { PW_STAY, PW_ACCEPT, PW_QUIT };
static uint8_t pw_rep_on, pw_rep_t;   // $04DC, $04DE

// 8F:BA9D..BAEF, the frames the d-pad does not act on: the repeat starts
// over and the character's script counts down, taking its next entry --
// from the rejection's table while one shows ($04F0 set, $04EE not 3),
// the menu's otherwise -- and wrapping on the terminator.
static void PwBubStep(void)
{
	pw_rep_on = 0;
	pw_rep_t = 0;
	if (--pw_bub_t)
		return;
	++pw_bub_i;
	for (;;) {
		int err = pw_error && pw_msg != 3;
		unsigned n = err ? sizeof pb_pw_err_idle / sizeof pb_pw_err_idle[0]
		                 : sizeof pb_mn_idle / sizeof pb_mn_idle[0];
		unsigned dur = pw_bub_i >= n ? 0
		               : err ? pb_pw_err_idle[pw_bub_i].dur
		                     : pb_mn_idle[pw_bub_i].dur;

		if (!dur) {
			pw_bub_i = 0;
			continue;
		}
		pw_bub = err ? pb_pw_err_idle[pw_bub_i].comp
		             : pb_mn_idle[pw_bub_i].comp;
		pw_bub_t = (uint16_t) dur;
		return;
	}
}

// 8F:B8E1..B92A, after the rejection's two blank frames: the next heading
// (INCORRECT, TRY AGAIN, the dashes; it only goes back to INCORRECT when a
// different entry is tried, 8F:B885), sound 3, 120 frames with input
// off, and -- unless the dashes are up -- the character's script set to
// take its next entry at once, which is the rejection table's second.
static void PwRejected(void)
{
	if (pw_msg < pb_pw_blocks[PB_PW_BLK_TITLE].frames - 1u)
		++pw_msg;
	LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_FIRE);   // 8F:B8EF..B8FB: id 3
	pw_error = 120;                             // 8F:B913, $04F0
	if (pw_msg != 3) {
		pw_bub_t = 1;
		pw_bub_i = 0;
	}
}

// 8F:BB17..BB2D, after the frame is drawn: the rejection counts down,
// and on its last frame but one the script is again set to step at once.
static void PwAfterDraw(void)
{
	if (pw_error && --pw_error == 1) {
		pw_bub_t = 1;
		pw_bub_i = 0;
	}
}

// The caret back to its shown half, 30 frames from now (2026-11-08, the
// user's request; docs/assets.md "Additions"). In the original an edit
// leaves the blink where it was, so the sixth symbol -- whose slot keeps
// the caret, as there is no seventh -- could stay hidden for up to half a
// second after it was typed, which read as the game not taking it. Every
// edit now shows its slot at once, as a text caret does.
static void PwCaretShow(void)
{
	pw_blink |= 1u;
	pw_blink_t = 30;
}

// The entry screen's cell under the pointer -- a symbol, the two arrows,
// END or GO BACK -- or -1: the box PasswordFrame draws round each, less
// four lines top and bottom. The boxes are four cells tall on rows three
// apart, so whole they overlap; inset, they tile the rows.
static int PwHit(void)
{
	unsigned k;

	for (k = 0; k < sizeof pb_pw_cells / sizeof pb_pw_cells[0]; ++k) {
		unsigned b = pb_pw_boxid[k];

		if (PtrIn(pb_pw_cells[k].col * 8, pb_pw_cells[k].row * 8 + 4,
		          pb_pw_boxes[b].w * 8, pb_pw_boxes[b].h * 8 - 8))
			return (int) k;
	}
	return -1;
}

// The pointer on the entry screen, as pad edges for PasswordInput:
// moved onto a cell it takes the cursor there (with the d-pad's $0B),
// and a left click on one presses it as A does. Not while a rejection
// shows, when the original takes no input (8F:B770..B775).
static uint16_t PwPointer(uint16_t medges)
{
	int hit;

	if (pw_flash || pw_error)
		return 0;
	hit = PwHit();
	if (hit < 0)
		return 0;
	if (ptr.moved && (unsigned) hit != pw_cursor) {
		pw_cursor = (unsigned) hit;
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	if (!(medges & MOUSE_BTN_LEFT))
		return 0;
	pw_cursor = (unsigned) hit;
	return GAMEPAD_BTN_A;
}

// One frame of the entry screen's logic, in the original's order (the loop
// at 8F:B743): the caret's tick, the buttons, then the d-pad or the
// character's script. Every press and step sounds $0B; leaving (QUIT or a
// good password) is the caller's, which adds $0C and the 30-frame hold.
static int PasswordInput(uint16_t edges, uint16_t held)
{
	unsigned i;
	unsigned dirs;

	// The rejection's hold: two vblank waits inside one pass of the
	// loop, so nothing ticks; the third frame finishes the rejection
	// and goes on to 8F:B974, where $04F0 sends it to the script.
	if (pw_flash) {
		if (--pw_flash)
			return PW_STAY;
		PwRejected();
		PwBubStep();
		return PW_STAY;
	}

	if (pw_blink_t == 0) {
		pw_blink_t = 30;         // 8F:B74C, $04D6 = #$001E
		++pw_blink;
	}
	--pw_blink_t;

	// 8F:B770..B775, B974..B97C: no input while a rejection shows.
	if (pw_error) {
		PwBubStep();
		return PW_STAY;
	}

	// A/B select the cell under the cursor (the original's A and B,
	// mask $8080 at 8F:B77B, sound $0B at 8F:B780).
	if (edges & (GAMEPAD_BTN_A | GAMEPAD_BTN_B)) {
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		if (pw_cursor == PW_CELL_RIGHT) {
			if (pw_slot < PB_PW_LEN - 1)
				++pw_slot;
			PwCaretShow();
		} else if (pw_cursor == PW_CELL_LEFT) {
			if (pw_slot > 0)
				--pw_slot;
			PwCaretShow();
		} else if (pw_cursor == PW_CELL_QUIT) {
			return PW_QUIT;
		} else if (pw_cursor == PW_CELL_END) {
			goto submit;
		} else {
			pw_sym[pw_slot] = (uint8_t) pw_cursor;
			if (pw_slot < PB_PW_LEN - 1)
				++pw_slot;
			PwCaretShow();
		}
	}

	// C/D delete the symbol before the caret and close the gap
	// (8F:B7EA..B815, the original's X and Y; sound $0B).
	if (edges & (GAMEPAD_BTN_C | GAMEPAD_BTN_D)) {
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		if (pw_slot)
			--pw_slot;
		for (i = pw_slot; i + 1 < PB_PW_LEN; ++i)
			pw_sym[i] = pw_sym[i + 1];
		pw_sym[PB_PW_LEN - 1] = PB_PW_BLANK;
		PwCaretShow();
	}

	// Start acts only on END and QUIT, with $0B (8F:B823..B848).
	if ((edges & GAMEPAD_BTN_START)
	    && (pw_cursor == PW_CELL_END || pw_cursor == PW_CELL_QUIT)) {
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
		if (pw_cursor == PW_CELL_END)
			goto submit;
		return PW_QUIT;
	}

	// 8F:B97F..B9BD: the directions as held. The first frame acts and
	// sets 24 frames to go, then every 8; between, the character's
	// script stands still (8F:B9B7 goes straight to the draw). Letting
	// go starts over (8F:BA9D).
	dirs = held & (GAMEPAD_BTN_UP | GAMEPAD_BTN_DOWN | GAMEPAD_BTN_LEFT
	               | GAMEPAD_BTN_RIGHT);
	if (!dirs) {
		PwBubStep();
		return PW_STAY;
	}
	--pw_rep_t;
	if (!pw_rep_on) {
		pw_rep_on = 1;
		pw_rep_t = 0x18;
	} else if (pw_rep_t) {
		return PW_STAY;
	} else {
		pw_rep_t = 8;
	}

	if (dirs & GAMEPAD_BTN_UP) {
		pw_cursor = pb_pw_up[pw_cursor];
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	if (dirs & GAMEPAD_BTN_DOWN) {
		pw_cursor = pb_pw_down[pw_cursor];
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	// Left and right cycle within the cursor's row of eight; the
	// bottom row is only three cells wide, so 0x27 folds back to END
	// and 0x23 to LEFT (8F:BA2C..BA8B).
	if ((dirs & GAMEPAD_BTN_LEFT) && pw_cursor != PW_CELL_QUIT) {
		pw_cursor = (pw_cursor & ~7u) | ((pw_cursor - 1) & 7u);
		if (pw_cursor == 39)
			pw_cursor = PW_CELL_END;
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	if ((dirs & GAMEPAD_BTN_RIGHT) && pw_cursor != PW_CELL_QUIT) {
		pw_cursor = (pw_cursor & ~7u) | ((pw_cursor + 1) & 7u);
		if (pw_cursor == PW_CELL_QUIT)
			pw_cursor = PW_CELL_LEFT;
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
	}
	// 8F:BA8C..BA98: a step puts the character back on its rest pose.
	pw_bub = pb_mn_idle[0].comp;
	pw_bub_t = 0x78;
	pw_bub_i = 0;
	return PW_STAY;

submit:
	// 8F:B84B: re-submitting the same six symbols counts as a
	// rejection, and only a different entry starts the heading over
	// at INCORRECT (STZ $04EE at 8F:B885).
	if (memcmp(pw_sym, pw_prev, sizeof pw_sym) != 0) {
		pw_msg = 0;
		memcpy(pw_prev, pw_sym, sizeof pw_sym);
		if (pb_password_decode(pw_sym, &pw_loaded))
			return PW_ACCEPT;
	}
	pw_flash = 2;
	return PW_STAY;
}

// ---------------------------------------------------------------------
// The completion flash and fade (sub_0C89D1, stepped by $0A98 once the
// clear clock passes PB_CLEAR_FADE): 32 frames walking every colour one
// step toward white, then 32 walking it one step toward black. Like the
// original it mutates the palette in place -- 32 saturating steps take
// every channel to 31, so the second half lands on black whatever the
// scene was.
static void EndingFade(unsigned step)
{
	unsigned i;
	int up = step <= PB_FADE_STEPS;

	if (step > PB_FADE_STEPS * 2)
		return;
	for (i = 0; i < 256; ++i) {
		uint16_t c = LP_PalGet(i);
		unsigned r = (c >> 10) & 31, g = (c >> 5) & 31, b = c & 31;

		if (up) {
			if (r < 31)
				++r;
			if (g < 31)
				++g;
			if (b < 31)
				++b;
		} else {
			if (r)
				--r;
			if (g)
				--g;
			if (b)
				--b;
		}
		LP_PalSet(i, (uint16_t) RGB555(r, g, b));
	}
}

// ---------------------------------------------------------------------
// The ending scene (`sub_0FBDFA`, docs/disasm.md "Ending"). Nine stages
// on $04D4, each running for a fixed number of frames: two opening
// scenes, then four story pages interleaved with three more, with the
// credit roll running underneath everything from stage 2 on. All of it
// is ported: the story pages (`sub_0FC682`), the roll (`sub_0FC52F`)
// and the five bespoke animated scenes -- `sub_0FD8E4`, `sub_0FD4D8`,
// `sub_0FCDD1`, `sub_0FE00D` and `sub_0FE3AB`.
//
// A session with fewer than PB_ED_SHORT_MIN credits gets none of that:
// see EdShortFrame below.
//
// The pages live on BG2 and the credits on BG3, which the NMI writer
// does NOT bias by a line the way it does BG1 and BG2 (85:83C4), so a
// text row sits one line higher than its map row puts it.
#define ED_PAGE_PAL 0x20         // CGRAM 32..47, the pages' own row
#define ED_TEXT_PAL 0x14         // CGRAM 20..31, 2bpp rows 5, 6 and 7
#define ED_S0_PAL 0x30           // CGRAM 0..23, the bubbles' six rows
#define ED_S0_GR_PAL 0x48        // CGRAM 32..47, the grass
#define ED_S0_OBJ_PAL 0x80       // CGRAM 128..175, three OBJ rows

static int in_ending;

static struct {
	unsigned stage;          // $04D4
	unsigned tick;           // $04D2, frames into the stage
	unsigned div;            // $0334, the frame counter the /4s ride on
	unsigned start;          // $04DA, the roll's opening delay
	unsigned wait;           // $04D6, rows before the next record
	unsigned rec;            // $04D8 / 8, the next script record
	unsigned scroll;         // $0366, BG3 scroll in pixels
	unsigned nline;          // records placed so far
	int s0_y;                // $04DC, the pair's descent
	int s0_grass;            // $0362, the grass strip's scroll
	unsigned s0_anim;        // $04DE / 2
	unsigned s0_land;        // $04E2 / 2
	uint16_t s0_backdrop;    // the Loopy backdrop stage 0 found (pass 51)
	uint8_t short_form;     // 8F:C019 took loc_0FC0BD's arm...
	uint8_t mid_form;        // ...and $0B06 sent it through loc_0FC0F6
	uint8_t roll_cells;      // the roll's chars built and queued (pass 49)
	uint8_t roll_shown;      // BG0 up over the scene for the roll
	uint16_t line_row[PB_ED_NCREDIT];
	uint8_t line_col[PB_ED_NCREDIT];
} ed;

// Which page a stage shows, or -1.
static int EdPageOf(unsigned stage)
{
	unsigned i;

	for (i = 0; i < PB_ED_NPAGE; ++i)
		if (pb_ed_page_stage[i] == stage)
			return (int) i;
	return -1;
}

// sub_0FC5FB: clear BG2, blit the page's map block at attr 0x0800, and
// black CGRAM 32..63 for the fade to come up from.
static void EdBuildPage(unsigned page)
{
	unsigned r, c, i;
	unsigned w = pb_ed_pages[page].w, h = pb_ed_pages[page].h;

	memset(backdrop_img, ED_PAGE_PAL, sizeof backdrop_img);
	for (r = 0; r < h; ++r)
		for (c = 0; c < w; ++c) {
			uint16_t v = pb_ed_page_words[pb_ed_pages[page].off
			                              + r * w + c];

			if (v == 0xFFFF)
				continue;
			BakeCell(pb_ed_chars[v & 0x3FF],
			         (int) (pb_ed_pages[page].col + c) * 8,
			         (int) (pb_ed_pages[page].row + r) * 8,
			         ED_PAGE_PAL, (v >> 14) & 1, (v >> 15) & 1, 0);
		}
	LP_FbBackdrop(backdrop_img);
	for (i = 1; i < 16; ++i)
		LP_PalSet(ED_PAGE_PAL + i, 0);
}

static void EdBlank(void)
{
	memset(backdrop_img, ED_PAGE_PAL, sizeof backdrop_img);
	LP_FbBackdrop(backdrop_img);
}

// sub_0F83B5 / sub_0F8410: one step per channel per frame, up toward the
// page's own palette or down to black.
static void EdPageFade(unsigned page, int up)
{
	unsigned i;

	// Colour 0 is the SNES's transparent slot; here it is the black
	// the page floats on, so it stays black and takes no step.
	(void) page;
	for (i = 1; i < 16; ++i) {
		uint16_t c = LP_PalGet(ED_PAGE_PAL + i);
		uint16_t t = pb_ed_pal[i];
		unsigned ch[3], to[3], k;

		ch[0] = (c >> 10) & 31; ch[1] = (c >> 5) & 31; ch[2] = c & 31;
		to[0] = (t >> 10) & 31; to[1] = (t >> 5) & 31; to[2] = t & 31;
		for (k = 0; k < 3; ++k) {
			if (up) {
				if (ch[k] < to[k])
					++ch[k];
			} else if (ch[k]) {
				--ch[k];
			}
		}
		LP_PalSet(ED_PAGE_PAL + i,
		          (uint16_t) RGB555(ch[0], ch[1], ch[2]));
	}
}

// The credit roll on BG0 (docs/perf.md pass 49), as the SNES has it on
// BG3: a 32x32 map whose rows the roll writes as its records come due,
// scrolled by the layer's register. It was drawn into the bitmap a
// letter at a time, every visible letter every frame -- 16 to 22 ms a
// frame on the console under the story pages and the two scenes, and it
// made those scenes' frames dirty wherever the text lay. BG0 goes over
// the bitmap while the roll shows (LP_VideoBg0Over) and back under it
// after; no stage that runs the roll uses BG0 for anything else (stage
// 1, the one that does, ends before the roll begins).
//
// The font is 2bpp-shaped: colours 1..3 of the record's row of four at
// ED_TEXT_PAL, which is bank 1's entries 4..15. So each (letter, row)
// pair the records use becomes one 4bpp cell with its colours moved to
// those entries, on a palslot pointed at bank 1 -- the fades and the
// versus ending's fade step the same CGRAM entries as before. The cells
// and the pair -> cell table are built in stage 1's star scratch, which
// is free from the moment the roll can start, and go up into stage 1's
// star window.
#define ED_S1_STAR_MAX 96
static uint8_t ed1_starbuf[ED_S1_STAR_MAX * 32] __attribute__((aligned(4)));
#define ED_ROLL_CELL 512         // char window 2 (stage 1's star cells)
#define ED_ROLL_SLOT 1           // BG0 palslot 1 = bank 1
#define ED_ROLL_MAP_N (3u * 96u) // (row, letter) -> cell + 1, 0 = none
#define ED_ROLL_MAP_OFF (sizeof ed1_starbuf - ED_ROLL_MAP_N)
#define ED_ROLL_CELLS_MAX (ED_ROLL_MAP_OFF / 32u)

static void EdRollCells(void)
{
	uint8_t *map = ed1_starbuf + ED_ROLL_MAP_OFF;
	unsigned i, b, n = 0;

	if (ed.roll_cells)
		return;
	ed.roll_cells = 1;
	memset(map, 0, ED_ROLL_MAP_N);
	for (i = 0; i < PB_ED_NCREDIT; ++i) {
		const char *s = pb_ed_strings + pb_ed_credits[i].str;
		unsigned base = 4u + pb_ed_credits[i].pal * 4u;

		for (; *s; ++s) {
			unsigned g = (unsigned) (unsigned char) *s - 0x20u;
			unsigned k = pb_ed_credits[i].pal * 96u + g;

			if (g == 0 || g >= 96 || map[k]
			    || n == ED_ROLL_CELLS_MAX)
				continue;
			map[k] = (uint8_t) (n + 1);
			for (b = 0; b < 32; ++b) {
				unsigned c = pb_ed_font[g][b];
				unsigned hi = c >> 4, lo = c & 15;

				ed1_starbuf[n * 32 + b] = (uint8_t)
					(((hi ? base + hi : 0) << 4)
					 | (lo ? base + lo : 0));
			}
			++n;
		}
	}
	LP_TileUploadLater(ED_ROLL_CELL, ed1_starbuf, n);
}

static void EdRollRowClear(unsigned row)
{
	unsigned c;

	for (c = 0; c < LP_BG_COLS; ++c)
		LP_Bg0Cell(c, row, 0);
}

// Record i into its map row, a letter a cell, as the bitmap drew it.
static void EdRollPlace(unsigned i)
{
	const uint8_t *map = ed1_starbuf + ED_ROLL_MAP_OFF;
	const char *s = pb_ed_strings + pb_ed_credits[i].str;
	unsigned col = ed.line_col[i], row = ed.line_row[i] & 31u;

	EdRollCells();
	for (; *s && col < LP_BG_COLS; ++s, ++col) {
		unsigned g = (unsigned) (unsigned char) *s - 0x20u;
		unsigned m = g < 96 ? map[pb_ed_credits[i].pal * 96u + g] : 0;

		LP_Bg0Cell(col, row,
		           m ? LP_BG_CELL(ED_ROLL_CELL + m - 1, ED_ROLL_SLOT,
		                          0, 0)
		             : 0);
	}
}

// sub_0FC52F. The roll writes one map row every eight scroll pixels,
// thirty rows below the top of the screen, and the scroll advances a
// pixel every fourth frame; records with a zero delay share the row
// their predecessor started, each one's column measured from where the
// previous string began (which is how "PLANNER" and "S" spell
// PLANNERS). On BG0 the row about to be written is emptied at each of
// those steps whether a record comes due or not: the map is 32 rows and
// the text 29 deep on screen, so the row two below the screen's last is
// the one that scrolled off the top a moment ago, and the bitmap never
// drew a record once it had gone.
static void EdRollStep(void)
{
	if (ed.start) {
		--ed.start;
		return;
	}
	if ((ed.div & 3) == 0 && (ed.scroll & 7) == 0) {
		EdRollRowClear((ed.scroll / 8 + PB_ED_ROLL_AHEAD) & 31u);
		if (ed.wait != 0xFFFF && --ed.wait == 0) {
			unsigned col = 0;

			do {
				ed.line_row[ed.rec] = (uint16_t) (ed.scroll / 8
				                       + PB_ED_ROLL_AHEAD);
				col += pb_ed_credits[ed.rec].col;
				ed.line_col[ed.rec] = (uint8_t) col;
				ed.wait = pb_ed_credits[ed.rec].delay;
				EdRollPlace(ed.rec);
				++ed.rec;
				ed.nline = ed.rec;
			} while (ed.wait == 0 && ed.rec < PB_ED_NCREDIT);
		}
	}
	if ((ed.div & 3) == 0)
		++ed.scroll;
}

// The roll on screen this frame: BG0 over the scene at the roll's scroll.
// BG3 is not biased by a line (see the top of the ending), so a map row
// shows a line above its place.
static void EdRollShow(void)
{
	if (!ed.roll_shown) {
		ed.roll_shown = 1;
		EdRollCells();
		LP_BgSubpal(0, 0, 1, 2, 3);
		LP_VideoBg0Over(1);
	}
	LP_Bg0Scroll(0, (uint16_t) ((ed.scroll + 1) & 255u));
}

// The roll gone: BG0 emptied and back under the bitmap.
static void EdRollHide(void)
{
	unsigned r;

	if (!ed.roll_shown)
		return;
	ed.roll_shown = 0;
	for (r = 0; r < LP_BG_ROWS; ++r)
		EdRollRowClear(r);
	LP_VideoBg0Over(0);
	LP_Bg0Scroll(0, 0);
}

// --- stage 0 (sub_0FD8E4) --------------------------------------------
//
// The bubble field is BG3's own 32x32 map, scrolling four pixels a
// frame; the grass is two BG1 rows that ride up from below the screen;
// the pair are OBJ.
//
// Pass 51 puts the field on BG1, scrolled by the register, under a
// bitmap that holds only the grass and the pair. It was baked into a
// 256-row backdrop and restored scrolled, the whole screen every frame:
// `C` 27.6 ms of a 39 ms frame on the console. The field's six 2bpp rows
// sit at CGRAM 0x30 + 4 * row, so rows 0..3 are bank 3 and rows 4 and 5
// the bottom of bank 4: each (char, row) pair the map uses becomes one
// 4bpp cell whose colours are (row & 3) * 4 + p in its row's bank, on
// palslot 0 (bank 3) or 1 (bank 4). The colours stay where the fade
// steps them, and colour 0 -- which the bake filled in -- is the Loopy's
// backdrop, kept equal to CGRAM 0x30 as the fade moves it. 116 cells in
// the US map; they are built in star_img_b, which nothing uses until
// stage 1's build, and go up into char window 2, which stage 1 then
// takes for its stars.
#define ED_S0_CELL 512
#define ED_S0_CELLS_MAX 160      // 512..671, below stage 1's chest at 768

static void EdStage0Build(void)
{
	uint16_t key[ED_S0_CELLS_MAX];
	unsigned r, i, k, b, n = 0;

	for (i = 0; i < 1024; ++i) {
		uint16_t v = pb_ed0_bg_map[i];
		unsigned row = (v >> 10) & 7;

		if (v == 0xFFFF || row > 5) {
			LP_Bg1Cell(i % 32, i / 32, 0);
			continue;
		}
		for (k = 0; k < n; ++k)
			if (key[k] == (v & 0x1FFF))
				break;
		if (k == n) {
			const unsigned base = (row & 3) * 4;

			if (n == ED_S0_CELLS_MAX) {
				LP_Bg1Cell(i % 32, i / 32, 0);
				continue;
			}
			key[n++] = (uint16_t) (v & 0x1FFF);
			for (b = 0; b < 32; ++b) {
				unsigned c = pb_ed0_bg_cells[v & 0x3FF][b];
				unsigned hi = c >> 4, lo = c & 15;

				star_img_b[k * 32 + b] = (uint8_t)
					(((hi ? base + hi : 0) << 4)
					 | (lo ? base + lo : 0));
			}
		}
		LP_Bg1Cell(i % 32, i / 32,
		           LP_BG_CELL(ED_S0_CELL + k, row < 4 ? 0 : 1,
		                      (v >> 14) & 1, (v >> 15) & 1));
	}
	LP_BgSubpal(1, ED_S0_PAL >> 4, (ED_S0_PAL >> 4) + 1, 2, 3);
	LP_TileUploadLater(ED_S0_CELL, star_img_b, n);
	// The bitmap is see-through but for the grass and the pair.
	memset(backdrop_img, 0, sizeof backdrop_img);
	LP_FbBackdrop(backdrop_img);
	ed.s0_backdrop = LP_BackdropGet();
	LP_BackdropSet(0);
	// sub_0FD616 blacks CGRAM 0..23 and the fade brings them up.
	for (i = 0; i < 24; ++i)
		LP_PalSet(ED_S0_PAL + i, 0);
	for (i = 0; i < 16; ++i)
		LP_PalSet(ED_S0_GR_PAL + i, pb_ed0_gr_pal[i]);
	for (r = 0; r < 3; ++r)
		for (i = 0; i < 16; ++i)
			LP_PalSet(ED_S0_OBJ_PAL + r * 16 + i,
			          pb_ed0_obj_pal[r][i]);
	ed.s0_y = PB_ED0_Y_FIRST;
	ed.s0_grass = PB_ED0_GRASS_Y0;
	ed.s0_anim = 0;
	ed.s0_land = 0;
}

static void EdS0Fade(int up)
{
	unsigned i;

	for (i = 0; i < 24; ++i) {
		uint16_t c = LP_PalGet(ED_S0_PAL + i);
		uint16_t t = pb_ed0_bg_pal[i];
		unsigned ch[3], to[3], k;

		ch[0] = (c >> 10) & 31; ch[1] = (c >> 5) & 31; ch[2] = c & 31;
		to[0] = (t >> 10) & 31; to[1] = (t >> 5) & 31; to[2] = t & 31;
		for (k = 0; k < 3; ++k) {
			if (up) {
				if (ch[k] < to[k])
					++ch[k];
			} else if (ch[k]) {
				--ch[k];
			}
		}
		LP_PalSet(ED_S0_PAL + i,
		          (uint16_t) RGB555(ch[0], ch[1], ch[2]));
	}
	// Colour 0 of the field is the backdrop now (pass 51).
	LP_BackdropSet(LP_PalGet(ED_S0_PAL));
}

// Stage 0 over: BG1 empty and back to its banks, the backdrop as it was.
static void EdS0Leave(void)
{
	unsigned i;

	for (i = 0; i < 1024; ++i)
		LP_Bg1Cell(i % 32, i / 32, 0);
	LP_Bg1Scroll(0, 0);
	LP_BgSubpal(1, 0, 1, 2, 3);
	LP_BackdropSet(ed.s0_backdrop);
}

// One group of the sprite lists at its own x and y. sub_0F84B8 adds the
// record's x in 16 bits and its y in 8, so the pair wrap off the bottom
// of the screen and back in at the top on the way down. Records go into
// consecutive OAM slots and a lower slot wins, so they are painted back
// to front.
static void EdS0Group(unsigned group, unsigned frame, int bx, int by)
{
	unsigned i;
	unsigned off = pb_ed0_frames[group][frame].off;
	unsigned n = pb_ed0_frames[group][frame].n;

	for (i = n; i-- > 0; ) {
		int x = bx + pb_ed0_recs[off + i].dx;
		int y = (by + pb_ed0_recs[off + i].dy) & 0xFF;
		unsigned pal = ED_S0_OBJ_PAL + pb_ed0_recs[off + i].pal * 16;
		const uint8_t (*cells)[32] = pb_ed0_obj[pb_ed0_recs[off + i]
		                                        .spr];
		int big = pb_ed0_recs[off + i].big;
		int hf = pb_ed0_recs[off + i].flip & 1;
		int vf = (pb_ed0_recs[off + i].flip >> 1) & 1;

		if (!big)
			cells = &pb_ed0_obj8[pb_ed0_recs[off + i].spr];
		LP_FbSpriteF(cells, big, x, y, pal, hf, vf);
		if (y > LP_FB_H - 16)
			LP_FbSpriteF(cells, big, x, y - 256, pal, hf, vf);
	}
}

static void EdStage0Frame(void)
{
	// sub_0FD7B8 and sub_0FD82B put the pair and the puff into the OAM
	// shadow from $04DC/$04DE/$04E2 as they stand and step them after,
	// but the two scroll words the frame steps -- $0362 at 8F:D977 and
	// $0366 at 8F:D97D, both after the drawing -- reach the PPU in the
	// NMI that follows (85:838A, 85:83C4). So the picture is the
	// sprites before their step over the layers after theirs: the
	// state steps first here, and the sprites draw from what it was.
	const int y0 = ed.s0_y;
	const unsigned anim0 = ed.s0_anim, land0 = ed.s0_land;
	unsigned i;
	int puff;

	if (ed.s0_y < PB_ED0_Y_LAND) {
		++ed.s0_y;
		if ((ed.div & 3) == 0)
			ed.s0_anim = (ed.s0_anim + 1) & 3;
	} else {
		ed.s0_anim = 1;
	}
	puff = ed.s0_y == PB_ED0_Y_LAND;
	if (puff && (ed.div & 3) == 0 && ed.s0_land < 3)
		++ed.s0_land;

	if (ed.tick < PB_ED0_FADE_END) {
		if ((ed.div & 3) == 0)
			EdS0Fade(1);
	} else if (ed.s0_y >= PB_ED0_DARK && ed.s0_y < PB_ED0_Y_LAND) {
		if ((ed.div & 3) == 0)
			EdS0Fade(0);
		if (ed.s0_y >= PB_ED0_GRASS && (ed.div & 1))
			++ed.s0_grass;
	}
	ed.scroll += PB_ED0_SCROLL;

	LP_Bg1Scroll(0, (uint16_t) ((ed.scroll + 1) & 255u));
	LP_FbClear();
	PROF_ADD(PF_CLEAR);

	// The grass strip, once it has scrolled up far enough to show.
	for (i = 0; i < PB_ED0_GRASS_H * 32u; ++i) {
		uint16_t v = pb_ed0_gr_map[i];
		int y = (PB_ED0_GRASS_ROW + (int) (i / 32)) * 8 - ed.s0_grass;

		if (v == 0xFFFF || y >= LP_FB_H)
			continue;
		BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H,
		           pb_ed0_gr_cells[v & 0x3FF], (int) (i % 32) * 8, y,
		           ED_S0_GR_PAL, (v >> 14) & 1, (v >> 15) & 1, 0);
	}

	// Lower OAM slots go on top: Bub is slot 0x20 and Bob 0x24
	// (8F:D7D5, D7FB), and the four puffs are slots 0..3 (8F:D853..
	// D8C5) -- which matters where the second and third overlap.
	for (i = 2; i-- > 0; )
		EdS0Group(pb_ed0_fall[i].group, anim0, pb_ed0_fall[i].x, y0);
	if (puff)
		for (i = 4; i-- > 0; )
			EdS0Group(pb_ed0_land[i].group, land0,
			          pb_ed0_land[i].x, pb_ed0_land[i].y);
}

// --- stage 1 (sub_0FD4D8) --------------------------------------------
//
// The treasure chest. The chest itself is one static block; the star
// book grows out of it a row at a time as $0364 -- the map layer's
// vertical scroll -- winds down from 0xC8 to -6 a step every fourth
// frame, carrying the whole thing up into view. A starfield scrolls
// behind it, twenty sparkles drift over it in two passes, two
// characters play scripted poses at the bottom, and when the scroll
// lands CONGRATULATIONS rides in on a fifteen-letter wave.
#define ED_S1_STAGE 1
#define ED_S1_BG_PAL 0x20        // CGRAM 0..95: the starfield's 2bpp
                                 // rows, the chest's and the book's
#define ED_S1_OBJ_PAL 0x80       // six OBJ rows
#define ED_S1_BLACK 0xE0

static struct {
	int scroll;              // $0364
	int book;                // $04F0
	unsigned book_rows;      // how much of the book has arrived
	unsigned a_t, a_pc, a_list;      // $04E8 / $04EA
	unsigned b_t, b_pc, b_list;      // $04EC / $04EE
	unsigned pose;           // $04E6
	int wave_t, wave_v, wave_state;  // $04E4 / $04DC / $04DE
	int16_t chain[15];       // $051A..
	// $055A..: y, the pose, and the list base ($0560 / 2), which the
	// 0xFFFB step moves; then what the OAM was last given (`shown`
	// once it has been), since the original writes these slots only
	// every fourth or eighth frame and they hold in between.
	struct {
		int16_t y, oy;
		uint8_t anim, base, olist, shown;
	} obj[20];
} ed1;

// The sparkles, the two characters and CONGRATULATIONS are OAM sprites
// on the SNES and are OAM sprites here (docs/perf.md pass 14) -- the
// one scene in the port that uses the OBJ engines, because it is the
// one whose sprite load fits their budget: at most 112 sprite pixels
// on any scanline for the characters and all twenty sparkles together
// (tools/ed1_objload.py over pb_ending.h), under the 128 the hardware
// fetches (pass 11). Their art goes up once at the stage's build into
// the char window at cells 256..511: the 42 16x16 sprites on the
// row-pair grid the quad rule wants, the 20 8x8 ones after them.
//
// OAM ids follow the SNES slots, which are its priorities: the letters
// at 0..29 (slot 2j), the characters at 0x20/0x24, the still sparkles
// from 0x28, the falling ones from 0x40. The characters and sparkles
// sit on OBJ1 at ids 0..47, whose sprites win the scanline budget
// first; the letters on OBJ0 from 48, above them. Two engines because
// the art spans five palette rows and an engine has four palslots.
//
// The letters are the one thing that does not fit: fifteen of them
// sixteen wide on one row once the wave lands is 240 pixels a line.
// So each letter is offered to the OAM in slot order and takes it only
// while every line it covers stays within the budget, counting what is
// already there; the rest are drawn into the bitmap as before. On a
// resting row that is six to eight letters in hardware and the others
// in software -- and a software letter lies under an OBJ sparkle where
// they cross, which the SNES would draw the other way round. LoopyMSE
// enforces no budget, so the accounting is the only thing that keeps
// a console from dropping the letters past it.
#define ED_S1_OBJ_WIN 1                       // char cells 256..511
#define ED_S1_CELL16(k) LP_TILE16_CELL(k)     // 42 tiles, 11 row pairs
#define ED_S1_CELL8(j) (176u + (j))           // then the 20 small ones
#define ED_S1_OBJ_CELLS 196
#define ED_S1_OAM_CHAR_A 0    // slot 0x20: up to four records
#define ED_S1_OAM_CHAR_B 4    // slot 0x24
#define ED_S1_OAM_HOLD 8      // slot 0x28: two ids a sparkle
#define ED_S1_OAM_FALL 28     // slot 0x40
#define ED_S1_OAM_SPLIT 48    // OBJ1 below this id, OBJ0 from it
#define ED_S1_OAM_WAVE 48     // slots 0..29: two ids a letter
#define ED_S1_OAM_END 78
#define ED_S1_LINE_BUDGET 128

// OBJ palette rows 0..5 -> the engines' palslots: OBJ1 carries rows 0,
// 1, 4, 5 (the characters and the sparkles), OBJ0 row 2 (the letters).
static const uint8_t ed1_palslot[6] = { 0, 1, 0, 0, 2, 3 };

// Sprite pixels each scanline carries this frame, both engines.
static uint8_t ed1_line[256];
static uint8_t ed1_objbuf[ED_S1_OBJ_CELLS * 32] __attribute__((aligned(4)));

static void EdS1ObjPack(void)
{
	unsigned k, q;

	memset(ed1_objbuf, 0, sizeof ed1_objbuf);
	for (k = 0; k < PB_ED1_OBJ_N; ++k) {
		unsigned c = ED_S1_CELL16(k);

		for (q = 0; q < 4; ++q)
			memcpy(ed1_objbuf + (c + (q & 1) + (q >> 1) * 8) * 32,
			       pb_ed1_obj[k][q], 32);
	}
	for (k = 0; k < PB_ED1_OBJ8_N; ++k)
		memcpy(ed1_objbuf + ED_S1_CELL8(k) * 32, pb_ed1_obj8[k], 32);
	LP_TileUploadLater(ED_S1_OBJ_WIN * 256, ed1_objbuf, ED_S1_OBJ_CELLS);
}

// Whether every scanline record `r` at base y `by` would cover has
// room for it, and the taking of that room.
static int EdS1LineRoom(unsigned r, int by)
{
	unsigned h = pb_ed1_recs[r].big ? 16 : 8, i;
	unsigned y = (unsigned) (by + pb_ed1_recs[r].dy) & 0xFF;

	for (i = 0; i < h; ++i)
		if (ed1_line[(y + i) & 0xFF] + h > ED_S1_LINE_BUDGET)
			return 0;
	return 1;
}

static void EdS1LineTake(unsigned r, int by)
{
	unsigned h = pb_ed1_recs[r].big ? 16 : 8, i;
	unsigned y = (unsigned) (by + pb_ed1_recs[r].dy) & 0xFF;

	for (i = 0; i < h; ++i)
		ed1_line[(y + i) & 0xFF] = (uint8_t) (ed1_line[(y + i) & 0xFF] + h);
}

static void EdS1OamHide(unsigned id, unsigned n)
{
	while (n--)
		LP_OamHide(id++);
}

// A list into the OAM from id `id`, record i at id + i the way
// sub_0F84B8 fills slots, the `cap` - n ids after it parked.
static void EdS1Oam(unsigned id, unsigned cap, unsigned off, unsigned n,
                    int bx, int by)
{
	unsigned i;

	for (i = 0; i < n; ++i) {
		unsigned r = off + i;
		int x = bx + pb_ed1_recs[r].dx;
		int y = (by + pb_ed1_recs[r].dy) & 0xFF;

		// The SNES's OAM y wraps at 256, so a sprite at 0xF8 shows
		// its lower rows at the top; the Loopy's is nine bits, so it
		// is handed the negative y instead (224..255 are below the
		// screen either way).
		if (y >= LP_FB_H)
			y -= 256;
		EdS1LineTake(r, by);
		LP_OamSet(id + i,
		          LP_OAM_ENTRY(x, y,
		                       pb_ed1_recs[r].big ? LP_OBJ_16X16
		                                          : LP_OBJ_8X8,
		                       ed1_palslot[pb_ed1_recs[r].pal],
		                       pb_ed1_recs[r].flip & 1,
		                       (pb_ed1_recs[r].flip >> 1) & 1,
		                       pb_ed1_recs[r].big
		                           ? ED_S1_CELL16(pb_ed1_recs[r].spr)
		                           : ED_S1_CELL8(pb_ed1_recs[r].spr)));
	}
	EdS1OamHide(id + n, cap - n);
}

// The same, only if every line the list covers has room; returns
// whether it went up (and parks the ids when it did not).
static int EdS1OamTry(unsigned id, unsigned cap, unsigned off, unsigned n,
                      int bx, int by)
{
	unsigned i;

	for (i = 0; i < n; ++i)
		if (!EdS1LineRoom(off + i, by)) {
			EdS1OamHide(id, cap);
			return 0;
		}
	EdS1Oam(id, cap, off, n, bx, by);
	return 1;
}

// The letters the budget refuses. Through the general blitter a letter
// (two 16x16 records) cost ~1.2 ms -- the ~40 cycles a pixel of pass
// 13 -- and seven or eight of them a frame put the bounce back at 30
// fps. Pass 14 rendered each once into a 16x32 block drawn a row at a
// time; but the glyphs are outlines, so most rows had a hole and went a
// pixel at a time, and on the console the seven or eight left over
// still cost about 7 ms of the 17 the scene's last ten seconds took.
// Since pass 52 each letter is a mask sprite in the run-sprite arena,
// composed the first time it is wanted: a load, an and, an or and a
// store per four pixels, holes and all.
#define ED1_LET_W 16
#define ED1_LET_H 32
#define ED1_LET_X(j) (0xDA - (14 - (int) (j)) * 14)

// One OAM record into an 8bpp image, cell by cell, flips and all.
static void EdS1BakeRec(uint8_t *dst, int stride, int rows, unsigned r,
                        int x, int y)
{
	unsigned pal = ED_S1_OBJ_PAL + pb_ed1_recs[r].pal * 16;
	int hf = pb_ed1_recs[r].flip & 1, vf = (pb_ed1_recs[r].flip >> 1) & 1;
	unsigned q;

	x += pb_ed1_recs[r].dx;
	y += pb_ed1_recs[r].dy;
	if (!pb_ed1_recs[r].big) {
		BakeCellTo(dst, stride, rows, pb_ed1_obj8[pb_ed1_recs[r].spr],
		           x, y, pal, hf, vf, 0);
		return;
	}
	for (q = 0; q < 4; ++q) {
		int cx = (int) (q & 1) * 8, cy = (int) (q >> 1) * 8;

		BakeCellTo(dst, stride, rows, pb_ed1_obj[pb_ed1_recs[r].spr][q],
		           x + (hf ? 8 - cx : cx), y + (vf ? 8 - cy : cy), pal,
		           hf, vf, 0);
	}
}

// Letter j at its x with the register's y, rows past the bottom of
// the screen left off as the blitter's clip leaves them. Each letter
// lands at one x, so at one alignment: fifteen arena entries at most.
static void EdS1Letter(unsigned j, int y)
{
	const int x = ED1_LET_X(j);
	const unsigned al = (unsigned) x & 3u;
	const uint32_t key = RS_ED_KEY(1, j, 0, 0, 0) | al;
	rs_hdr_t *s = RsFind(key);
	unsigned r;

	if (!s) {
		RsBegin();
		for (r = 0; r < pb_ed1_wave[j].n; ++r)
			EdS1BakeRec(rs_canvas, RS_CW, RS_CH, pb_ed1_wave[j].off + r,
			            (int) al, 0);
		s = RsEndM(key, ED1_LET_W + al, ED1_LET_H);
	}
	if (s) {
		RsDraw(s, x - (int) al, y);
		return;
	}
	for (r = 0; r < pb_ed1_wave[j].n; ++r)
		EdS1BakeRec(LP_Fb(), LP_FB_W, LP_FB_H, pb_ed1_wave[j].off + r, x,
		            y);
}

static void EdS1Cell(uint16_t v, int x, int y, uint8_t *dst)
{
	unsigned pal;

	if (v == 0xFFFF)
		return;
	pal = ED_S1_BG_PAL + ((v >> 10) & 7) * 16;
	if (dst)
		BakeCellTo(dst, LP_FB_W, BD_IMG_ROWS, pb_ed1_cells[v & 0x3FF],
		           x, y, pal, (v >> 14) & 1, (v >> 15) & 1, 0);
	else
		BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, pb_ed1_cells[v & 0x3FF],
		           x, y, pal, (v >> 14) & 1, (v >> 15) & 1, 0);
}

// The layers, the SNES's own way (docs/perf.md pass 15). The starfield
// is BG1 map cells -- the compositor's bottom layer -- scrolled by the
// register a line a frame with the scene's counter; the chest and stage
// 0's grass are BG0 map cells above it; the bitmap holds only the book
// (it rides its own scroll, $0364, so it cannot share a map layer) and
// the letters the OBJ budget refuses, and the sprites ride the OBJ
// engines above everything. The ending runs mode 1 with BG3's priority
// bit set ($2105 = 0x09, 8F:801C) and not one of the star map's words
// has bit 13, so the stars are under the chest: the constellation's
// tail passes behind the coin pile on the original (fx106_ending.lua).
// Until 2026-11-07 they were the other way round. Pass 13 had the chest baked
// into the bitmap's backdrop and the stars drawn over it a pixel at a
// time, 1860 of them, and pass 14 erased them the same way -- 7 ms a
// frame that the scroll register now does for nothing.
//
// The stars are 2bpp on the SNES, five palette rows of four colours,
// and BG0 is 4bpp with four palslots: so pixel p of a cell used with
// row r is re-encoded as colour r * 3 + p, all fifteen in one bank,
// and every (cell, row) pair the map uses gets its own cell that way
// -- 74 of them for the 241 map entries. The fades then step the same
// colours at their new places (`ed1_star16`).
#define ED_S1_STAR_CELL 512      // char window 2: the re-encoded star cells
                                 // (ED_S1_STAR_MAX and their scratch,
                                 // ed1_starbuf, are with the credit roll)
#define ED_S1_STAR_SLOT 2       // BG1 palslot 2 = bank 2 = ED_S1_BG_PAL
#define ED_S1_CHEST_CELL 768     // window 3: the 222 chest and book chars
#define ED_S1_GRASS_CELL 990     //   ...then stage 0's four grass chars
#define ED_S1_CHEST_ROW 3        // the block's one palette row (bank 5)
#define ED_S1_GRASS_ROW 2        // the grass's (bank 4)
static uint16_t ed1_star16[16];
#define ED1_BOOK_W (PB_ED1_BOOK_W * 8)
#define ED1_BOOK_H (PB_ED1_BOOK_H * 8)
// The book image at its own stride, with each row's opaque interval and
// whether the interval has a transparent pixel inside it (two rows do,
// one pixel each). A solid row is copied as longwords: its stride, the
// framebuffer's and the book's column are all multiples of four, so
// source and destination share an alignment class. A row with a hole
// goes a pixel at a time.
static uint8_t ed1_book_px[ED1_BOOK_W * ED1_BOOK_H]
	__attribute__((aligned(4)));
static struct { uint8_t x0, x1, holes; } ed1_book_row[ED1_BOOK_H];
static int ed1_book_packed;

// Copy n bytes whose source and destination share an alignment class:
// bytes to the first longword boundary, longwords, bytes after.
LP_RAMLEAF static void RowCopy(uint8_t *dst, const uint8_t *src, unsigned n)
{
	// Longwords when the two are equally aligned, bytes otherwise;
	// the loop's own overhead was most of a 48-byte book row (pass
	// 14), and the loads come in eights since pass 20 (LP_CopyEq).
	LP_CopyEq(dst, src, n);
}

// The BG0 map and its cells, from the SNES's 32x32 BG3 map ($86:A294)
// and its 2bpp chars, re-encoded as above.
static void EdS1StarsBuild(void)
{
	uint16_t key[ED_S1_STAR_MAX];
	unsigned n = 0, i, k, b;

	for (i = 0; i < 1024; ++i) {
		uint16_t v = pb_ed1_star_map[i];
		unsigned tile = v & 0x3FF, row = (v >> 10) & 7;

		if (v == 0xFFFF || row > 4 || tile >= PB_ED1_STAR_N) {
			LP_Bg1Cell(i % 32, i / 32, 0);
			continue;
		}
		for (k = 0; k < n; ++k)
			if (key[k] == (v & 0x1FFF))
				break;
		if (k == n) {
			if (n == ED_S1_STAR_MAX) {
				LP_Bg1Cell(i % 32, i / 32, 0);
				continue;
			}
			key[n++] = (uint16_t) (v & 0x1FFF);
			for (b = 0; b < 32; ++b) {
				unsigned c = pb_ed1_star_cells[tile][b];
				unsigned hi = c >> 4, lo = c & 15;

				ed1_starbuf[k * 32 + b] = (uint8_t)
					(((hi ? row * 3 + hi : 0) << 4)
					 | (lo ? row * 3 + lo : 0));
			}
		}
		LP_Bg1Cell(i % 32, i / 32,
		           LP_BG_CELL(ED_S1_STAR_CELL + k, ED_S1_STAR_SLOT,
		                      (v >> 14) & 1, (v >> 15) & 1));
	}
	LP_BgSubpal(1, 0, 1, 2, 3);
	LP_TileUploadLater(ED_S1_STAR_CELL, ed1_starbuf, n);
	for (i = 0; i < 16; ++i)
		ed1_star16[i] = 0;
	for (k = 0; k < 5; ++k)
		for (b = 1; b < 4; ++b)
			ed1_star16[k * 3 + b] = pb_ed1_star_pal[k * 4 + b];
}

// The BG0 map: the chest block (sub_0FCF92's 24x13 from $8A:D31E at
// column 4, row 13) and stage 0's grass, still in the bottom rows
// because nothing cleared it. The block's cells are all on palette row
// ED_S1_CHEST_ROW (the extractor's words say so; a cell on another row
// would show in the wrong colours) and the grass on its own, so BG0's
// palslots 0 and 1 are pointed at those two banks for the scene.
static void EdS1ChestBuild(void)
{
	unsigned r, c, i;

	for (r = 0; r < LP_BG_ROWS; ++r)
		for (c = 0; c < LP_BG_COLS; ++c)
			LP_Bg0Cell(c, r, 0);
	for (r = 0; r < pb_ed1_blocks[0].h; ++r)
		for (c = 0; c < pb_ed1_blocks[0].w; ++c) {
			uint16_t v = pb_ed1_block_words[r * pb_ed1_blocks[0].w + c];

			if (v == 0xFFFF)
				continue;
			LP_Bg0Cell(pb_ed1_blocks[0].col + c, pb_ed1_blocks[0].row + r,
			           LP_BG_CELL(ED_S1_CHEST_CELL + (v & 0x3FF), 0,
			                      (v >> 14) & 1, (v >> 15) & 1));
		}
	for (i = 0; i < PB_ED0_GRASS_H * 32u; ++i) {
		uint16_t v = pb_ed0_gr_map[i];

		if (v == 0xFFFF)
			continue;
		LP_Bg0Cell(i % 32, PB_ED0_GRASS_ROW + i / 32,
		           LP_BG_CELL(ED_S1_GRASS_CELL + (v & 0x3FF), 1,
		                      (v >> 14) & 1, (v >> 15) & 1));
	}
	LP_BgSubpal(0, (ED_S1_BG_PAL >> 4) + ED_S1_CHEST_ROW,
	            (ED_S1_BG_PAL >> 4) + ED_S1_GRASS_ROW, 0, 0);
	LP_Bg0Scroll(0, 0);
	LP_TileUploadLater(ED_S1_CHEST_CELL, pb_ed1_cells, PB_ED1_CELLS_N);
	LP_TileUploadLater(ED_S1_GRASS_CELL, pb_ed0_gr_cells, 4);
}

// The book, pre-rendered once into the same scratch and packed into
// runs per row (it is solid, so a row is a run or two); EdS1Book copies
// the rows that show at the scroll, clipped to the screen, exactly
// where the cell loop it replaces put them.
static void EdS1BookPack(void)
{
	unsigned r, c, x;

	ed1_book_packed = 0;
	memset(star_img_b, 0, (size_t) LP_FB_W * ED1_BOOK_H);
	for (r = 0; r < PB_ED1_BOOK_H; ++r)
		for (c = 0; c < PB_ED1_BOOK_W; ++c)
			EdS1Cell(pb_ed1_book[r * PB_ED1_BOOK_W + c], (int) c * 8,
			         (int) r * 8, star_img_b);
	for (r = 0; r < ED1_BOOK_H; ++r) {
		const uint8_t *src = star_img_b + r * LP_FB_W;
		unsigned x0 = ED1_BOOK_W, x1 = 0, holes = 0;

		memcpy(ed1_book_px + r * ED1_BOOK_W, src, ED1_BOOK_W);
		for (x = 0; x < ED1_BOOK_W; ++x)
			if (src[x]) {
				if (x < x0)
					x0 = x;
				x1 = x + 1;
			}
		for (x = x0; x < x1; ++x)
			holes += !src[x];
		ed1_book_row[r].x0 = (uint8_t) (x0 < x1 ? x0 : 0);
		ed1_book_row[r].x1 = (uint8_t) (x0 < x1 ? x1 : 0);
		ed1_book_row[r].holes = holes != 0;
	}
	ed1_book_packed = 1;
}

static void EdS1Book(void)
{
	int oy = ed1.scroll;
	unsigned r, c, py;
	uint8_t *fb = LP_Fb();

	if (!ed1_book_packed) {
		for (r = PB_ED1_BOOK_H - ed1.book_rows; r < PB_ED1_BOOK_H; ++r)
			for (c = 0; c < PB_ED1_BOOK_W; ++c)
				EdS1Cell(pb_ed1_book[r * PB_ED1_BOOK_W + c],
				         (PB_ED1_BOOK_COL + (int) c) * 8,
				         (PB_ED1_BOOK_ROW + (int) r) * 8 - oy,
				         NULL);
		return;
	}
	for (py = (PB_ED1_BOOK_H - ed1.book_rows) * 8; py < ED1_BOOK_H; ++py) {
		int y = PB_ED1_BOOK_ROW * 8 - oy + (int) py;
		unsigned x0 = ed1_book_row[py].x0, x1 = ed1_book_row[py].x1;
		const uint8_t *src = ed1_book_px + py * ED1_BOOK_W;
		uint8_t *row;

		if (y < 0 || y >= LP_FB_H || x0 >= x1)
			continue;
		row = fb + y * LP_FB_W + PB_ED1_BOOK_COL * 8;
		if (ed1_book_row[py].holes) {
			unsigned x;

			for (x = x0; x < x1; ++x)
				if (src[x])
					row[x] = src[x];
		} else {
			RowCopy(row + x0, src + x0, x1 - x0);
		}
	}
	LP_FbTouch(PB_ED1_BOOK_COL * 8, PB_ED1_BOOK_ROW * 8 - oy, ED1_BOOK_W,
	           ED1_BOOK_H);
}

static void EdStage1Build(void)
{
	unsigned r, c, i;

	// The bitmap carries only the book and the overflow letters over
	// an empty (transparent) backdrop; BG1 and BG0 show through it.
	memset(backdrop_img, 0, sizeof backdrop_img);
	LP_FbBackdrop(backdrop_img);
	EdS1ChestBuild();
	EdS1StarsBuild();
	LP_Bg1Scroll(0, (uint16_t) ((ed.scroll + 1) & 255));
	for (i = 0; i < 96; ++i)
		LP_PalSet(ED_S1_BG_PAL + i, pb_ed1_bg_pal[i]);
	for (i = 0; i < 16; ++i)
		LP_PalSet(ED_S1_BG_PAL + 32 + i, pb_ed0_gr_pal[i]);
	LP_PalSet(ED_S1_BLACK, 0);
	// The chest, the starfield and the sparkles fade up from black.
	for (i = 0; i < 16; ++i)
		LP_PalSet(ED_S1_BG_PAL + 48 + i, 0);
	for (i = 0; i < 16; ++i)
		LP_PalSet(ED_S1_BG_PAL + i, 0);
	for (r = 0; r < 6; ++r)
		for (i = 0; i < 16; ++i)
			LP_PalSet(ED_S1_OBJ_PAL + r * 16 + i,
			          r == 5 ? 0 : pb_ed1_obj_pal[r][i]);

	memset(&ed1, 0, sizeof ed1);
	ed1.scroll = PB_ED1_SCROLL_FIRST;
	ed1.book = PB_ED1_BOOK_FIRST;
	for (i = 0; i < 20; ++i) {
		ed1.obj[i].y = pb_ed1_objects[i].y;
		ed1.obj[i].anim = pb_ed1_objects[i].anim;
		ed1.obj[i].base = pb_ed1_objects[i].base;
	}
	for (i = 0; i < 15; ++i)
		ed1.chain[i] = -32;
	EdS1BookPack();

	LP_OamHideAll();
	LP_ObjConfig(ED_S1_OAM_SPLIT, ED_S1_OBJ_WIN, ED_S1_OBJ_WIN);
	LP_ObjSubpal(1, (ED_S1_OBJ_PAL >> 4) + 0, (ED_S1_OBJ_PAL >> 4) + 1,
	             (ED_S1_OBJ_PAL >> 4) + 4, (ED_S1_OBJ_PAL >> 4) + 5);
	LP_ObjSubpal(0, (ED_S1_OBJ_PAL >> 4) + 2, (ED_S1_OBJ_PAL >> 4) + 2,
	             (ED_S1_OBJ_PAL >> 4) + 2, (ED_S1_OBJ_PAL >> 4) + 2);
	EdS1ObjPack();
}

// The stage is over: park the sprites and put the engines back the way
// every other screen expects them.
static void EdStage1Leave(void)
{
	unsigned r, c;

	LP_OamHideAll();
	LP_ObjConfig(0, 0, 0);
	LP_ObjSubpal(0, 0, 1, 2, 3);
	LP_ObjSubpal(1, 0, 1, 2, 3);
	for (r = 0; r < LP_BG_ROWS; ++r)
		for (c = 0; c < LP_BG_COLS; ++c) {
			LP_Bg0Cell(c, r, 0);
			LP_Bg1Cell(c, r, 0);
		}
	LP_BgSubpal(0, 0, 1, 2, 3);
	LP_BgSubpal(1, 0, 1, 2, 3);
	LP_Bg0Scroll(0, 0);
	LP_Bg1Scroll(0, 0);
}

// CGRAM 0 fades with the starfield's row, and on the Loopy it is the backdrop:
// no layer here draws colour 0. fx106_ending.lua shows it on the original.
static void EdS1BackFade(int up)
{
	uint16_t c = LP_BackdropGet(), t = pb_ed1_star_pal[0];
	unsigned ch[3], to[3], k;

	ch[0] = (c >> 10) & 31; ch[1] = (c >> 5) & 31; ch[2] = c & 31;
	to[0] = (t >> 10) & 31; to[1] = (t >> 5) & 31; to[2] = t & 31;
	for (k = 0; k < 3; ++k) {
		if (up) {
			if (ch[k] < to[k])
				++ch[k];
		} else if (ch[k]) {
			--ch[k];
		}
	}
	LP_BackdropSet((uint16_t) RGB555(ch[0], ch[1], ch[2]));
}

static void EdS1Fade(unsigned base, const uint16_t *target, unsigned n,
                     int up)
{
	unsigned i;

	for (i = 0; i < n; ++i) {
		uint16_t c = LP_PalGet(base + i);
		uint16_t t = target[i];
		unsigned ch[3], to[3], k;

		ch[0] = (c >> 10) & 31; ch[1] = (c >> 5) & 31; ch[2] = c & 31;
		to[0] = (t >> 10) & 31; to[1] = (t >> 5) & 31; to[2] = t & 31;
		for (k = 0; k < 3; ++k) {
			if (up) {
				if (ch[k] < to[k])
					++ch[k];
			} else if (ch[k]) {
				--ch[k];
			}
		}
		LP_PalSet(base + i, (uint16_t) RGB555(ch[0], ch[1], ch[2]));
	}
}

// Whether any record of a list at (bx, by) reaches the book's rows as
// they stand (EdS1Book draws the same rectangle).
static int EdS1BookOver(unsigned off, unsigned n, int bx, int by)
{
	int x0 = PB_ED1_BOOK_COL * 8, x1 = x0 + ED1_BOOK_W;
	int y1 = PB_ED1_BOOK_ROW * 8 - ed1.scroll + ED1_BOOK_H;
	int y0 = y1 - (int) ed1.book_rows * 8;
	unsigned i;

	if (!ed1.book_rows)
		return 0;
	for (i = 0; i < n; ++i) {
		int s = pb_ed1_recs[off + i].big ? 16 : 8;
		int x = bx + pb_ed1_recs[off + i].dx;
		int y = (by + pb_ed1_recs[off + i].dy) & 0xFF;

		if (x < x1 && x + s > x0 && y < y1 && y + s > y0)
			return 1;
	}
	return 0;
}

// sub_0FD187: the two characters' scripted poses. Each takes a new
// entry when its timer is out and goes into the OAM then, holding there
// until the next; the stage's routine runs it from the build frame on
// (8F:D4E0, D4F1) until tick 0x180.
static void EdS1Script(void)
{
	if (ed1.a_t == 0
	    && ed1.a_pc < sizeof pb_ed1_scr_a / sizeof pb_ed1_scr_a[0]) {
		ed1.a_list = ed1.a_pc;
		ed1.a_t = pb_ed1_scr_a[ed1.a_pc].dur;
		++ed1.a_pc;
	}
	if (ed1.b_t == 0
	    && ed1.b_pc < sizeof pb_ed1_scr_b / sizeof pb_ed1_scr_b[0]) {
		ed1.b_list = ed1.b_pc;
		ed1.b_t = pb_ed1_scr_b[ed1.b_pc].dur;
		++ed1.b_pc;
	}
	EdS1Oam(ED_S1_OAM_CHAR_B, 4, pb_ed1_scr_b[ed1.b_list].off,
	        pb_ed1_scr_b[ed1.b_list].n, PB_ED1_CHAR_X1,
	        PB_ED1_CHAR_Y);
	EdS1Oam(ED_S1_OAM_CHAR_A, 4, pb_ed1_scr_a[ed1.a_list].off,
	        pb_ed1_scr_a[ed1.a_list].n, PB_ED1_CHAR_X0,
	        PB_ED1_CHAR_Y);
	if (ed1.a_t)
		--ed1.a_t;
	if (ed1.b_t)
		--ed1.b_t;
	if ((ed.div & 3) == 0)
		ed1.pose = (ed1.pose + 1) & 3;
}

static void EdStage1Frame(void)
{
	unsigned i;

	LP_FbClear();
	PROF_ADD(PF_CLEAR);
	// The starfield: BG1's scroll register, a line a frame.
	LP_Bg1Scroll(0, (uint16_t) ((ed.scroll + 1) & 255));
	PROF_ADD(PF_X1);   // `X`: the starfield (nothing now)

	// sub_0FD379's bookkeeping: the scroll, the book's rows, the
	// falling sparkles and the fade the chest goes out on. It comes
	// before the book is drawn: the original steps $0364 here and the
	// NMI after the frame hands it to BG2 (85:83A7), so the picture
	// is the scroll after its step, and so is the wave's test
	// (8F:D51E).
	if (ed.tick >= PB_ED1_PHASE && ed1.scroll != PB_ED1_SCROLL_END
	    && (ed.div & 3) == 1) {
		if ((ed1.scroll & 7) == 0 && ed1.book >= 0) {
			ed1.book -= PB_ED1_BOOK_STEP;
			if (ed1.book >= 0
			    && ed1.book / 32 < (int) PB_ED1_BOOK_H)
				ed1.book_rows = PB_ED1_BOOK_H
				                - (unsigned) (ed1.book / 32);
		}
		--ed1.scroll;
		if (ed1.scroll < 0x60 && (ed1.scroll & 0x0F) == 0) {
			EdS1Fade(ED_S1_BG_PAL + 48, pb_ed1_chest_pal, 16, 0);
			EdS1Fade(ED_S1_OBJ_PAL + 5 * 16, pb_ed1_spark_pal, 16,
			         0);
		}
		for (i = 0; i < 10; ++i)
			++ed1.obj[i].y;
		// 8F:D44C..D476: as the scroll reaches -5, falling sparkles
		// 2..5 drop sixteen lines and move to the list set six on.
		if (ed1.scroll == -5)
			for (i = 2; i < 6; ++i) {
				ed1.obj[i].y = (int16_t) (ed1.obj[i].y + 16);
				ed1.obj[i].base = (uint8_t) (ed1.obj[i].base + 6);
			}
	}

	// Sparkles: the ten that fall, then the ten that hold -- into the
	// OAM, two ids each.
	// The original writes them only on some frames and the OAM holds
	// them in between: the falling ten from sub_0FD379 (tick 0x180 on)
	// when $0334 & 3 is 0, passing over a sparkle still above y -32 --
	// its pose too, which therefore only turns once it is in view
	// (8F:D48D..D493) -- and stepping the pose of the rest before the
	// write (8F:D478..D4D5); the holding ten from tick 2 when
	// ($0334 + 1) & 7 is 0, the pose stepped first (8F:D529..D580).
	// A slot never written stays parked.
	if (ed.tick >= PB_ED1_PHASE && (ed.div & 3) == 0)
		for (i = 0; i < 10; ++i) {
			if (ed1.obj[i].y < -32)
				continue;
			ed1.obj[i].anim = (uint8_t) ((ed1.obj[i].anim + 1) % 6);
			ed1.obj[i].oy = ed1.obj[i].y;
			ed1.obj[i].olist = (uint8_t) (ed1.obj[i].anim
			                              + ed1.obj[i].base);
			ed1.obj[i].shown = 1;
		}
	if (ed.tick >= 2 && ((ed.div + 1) & 7) == 0)
		for (i = 10; i < 20; ++i) {
			ed1.obj[i].anim = (uint8_t) ((ed1.obj[i].anim + 1) % 6);
			ed1.obj[i].oy = ed1.obj[i].y;
			ed1.obj[i].olist = (uint8_t) (ed1.obj[i].anim
			                              + ed1.obj[i].base);
			ed1.obj[i].shown = 1;
		}
	// The holding ten here; the falling ten go up after the characters,
	// the order the hardware awards its line budget in (ids 0..7, then
	// 8..27, then 28..47).
	// They are OAM priority 2 (base 0x2A00) and the book's rows go up
	// at 0x3000 (8F:D3B9), BG2 with bit 13: so the book covers them,
	// while the falling ten and the characters, priority 3, stay over
	// it. The book is in the bitmap, under the OBJ layer, so a holding
	// sparkle the book's rows reach goes into the bitmap first and the
	// book is drawn over it.
	memset(ed1_line, 0, sizeof ed1_line);
	for (i = 10; i < 20; ++i) {
		unsigned l = ed1.obj[i].olist, off, n, r;
		int y = ed1.obj[i].oy & 0xFF;

		if (!ed1.obj[i].shown) {
			EdS1OamHide(ED_S1_OAM_HOLD + (i - 10) * 2, 2);
			continue;
		}
		off = pb_ed1_spark2[l].off;
		n = pb_ed1_spark2[l].n;
		if (EdS1BookOver(off, n, pb_ed1_objects[i].x, y)) {
			EdS1OamHide(ED_S1_OAM_HOLD + (i - 10) * 2, 2);
			for (r = 0; r < n; ++r)
				EdS1BakeRec(LP_Fb(), LP_FB_W, LP_FB_H, off + r,
				            pb_ed1_objects[i].x, y);
			continue;
		}
		EdS1Oam(ED_S1_OAM_HOLD + (i - 10) * 2, 2, off, n,
		        pb_ed1_objects[i].x, y);
	}

	// The chest is static, on BG0; the book rides the scroll up out of
	// it, in the bitmap.
	EdS1Book();
	PROF_ADD(PF_OVL);  // `O`: the book (`W` is the blit, pass 48)

	PROF_ADD(PF_X2);   // `Y`: the twenty sparkles into the OAM

	// The two characters: scripted poses until the chest lands, then
	// a pair of walk cycles.
	if (ed.tick < PB_ED1_PHASE) {
		EdS1Script();
	} else {
		unsigned p2 = (ed1.pose + 1) & 3;
		int last = ed.tick >= PB_ED1_CHAR_LAST;

		// From 0x440 both walk $8F:8841's lists, Bob at his own
		// base 0x3200 (8F:D274..D29F): pb_ed1_char_d.
		EdS1Oam(ED_S1_OAM_CHAR_B, 4,
		        last ? pb_ed1_char_d[p2].off : pb_ed1_char_b[p2].off,
		        last ? pb_ed1_char_d[p2].n : pb_ed1_char_b[p2].n,
		        PB_ED1_CHAR_X1,
		        (!last && p2 == 1) ? PB_ED1_CHAR_UP : PB_ED1_CHAR_Y);
		EdS1Oam(ED_S1_OAM_CHAR_A, 4,
		        last ? pb_ed1_char_c[ed1.pose].off
		             : pb_ed1_char_a[ed1.pose].off,
		        last ? pb_ed1_char_c[ed1.pose].n
		             : pb_ed1_char_a[ed1.pose].n,
		        PB_ED1_CHAR_X0,
		        (!last && ed1.pose == 1) ? PB_ED1_CHAR_UP
		                                 : PB_ED1_CHAR_Y);
		if ((ed.div & 7) == 0)
			ed1.pose = (ed1.pose + 1) & 3;
	}

	PROF_ADD(PF_X3);   // `Z`: the two characters

	// The falling ten. Sparkle n sits at OAM slot 0x40 + 2n, and the
	// stage's high table makes the first two slots 8x8 and the rest
	// 16x16 (pb_ed1_fall_big): two big ones stacked are a 16x32 cross,
	// and with them a line can want 160 sprite pixels
	// (tools/ed1_objload.py), past the 128 the hardware fetches. So,
	// like the letters, each is offered to the OAM against the line
	// count and drawn into the bitmap when refused -- under the
	// characters and the other sparkles either way, as its slot is.
	for (i = 0; i < 10; ++i) {
		unsigned l = ed1.obj[i].olist, off, n, r;
		int y = ed1.obj[i].oy & 0xFF;

		if (!ed1.obj[i].shown) {
			EdS1OamHide(ED_S1_OAM_FALL + i * 2, 2);
			continue;
		}
		off = pb_ed1_fall_big[i] ? pb_ed1_spark_big[l].off
		                         : pb_ed1_spark[l].off;
		n = pb_ed1_fall_big[i] ? pb_ed1_spark_big[l].n
		                       : pb_ed1_spark[l].n;
		if (EdS1OamTry(ED_S1_OAM_FALL + i * 2, 2, off, n,
		               pb_ed1_objects[i].x, y))
			continue;
		// The OAM's y wraps; a sparkle entering from the top is drawn
		// from above the frame.
		if (y >= 0xE0)
			y -= 256;
		for (r = 0; r < n; ++r)
			EdS1BakeRec(LP_Fb(), LP_FB_W, LP_FB_H, off + r,
			            pb_ed1_objects[i].x, y);
	}

	// CONGRATULATIONS, once the scroll has landed: a shift register
	// of fifteen y values with a bouncing head (sub_0FD2C1).
	if (ed1.scroll == PB_ED1_SCROLL_END) {
		if (ed1.wave_t == 0) {
			uint16_t head;
			int store = 1;

			// sub_0FD2C1 reloads the counter and then falls
			// into the same DEC, so a step lands every other
			// frame.
			//
			// All sixteen-bit, as the original's: its tests are
			// CMP then BMI/BPL, i.e. bit 15 of the difference
			// (ED1_NEG). The bounce off 0x10 turns the velocity
			// to about -4090 (EOR #$0FFF), so in the third state
			// the head runs off through the wrap, a step at a
			// time, until it wraps to a value 0x18 or more and
			// stops there: 0x802A, whose low byte -- all the
			// letters use -- puts the word at y 0x2A
			// (8F:D2E2..D333; ed1dump of $051A on the original).
			// The port had the last test the other way round
			// and in int, which froze the word at y 14.
#define ED1_NEG(a, b) ((((uint16_t) ((a) - (b))) & 0x8000u) != 0)
			ed1.wave_t = 1;
			for (i = 14; i > 0; --i)
				ed1.chain[i] = ed1.chain[i - 1];
			head = (uint16_t) (ed1.wave_v + ed1.chain[0]);
			if (ed1.wave_state == 0) {
				if (!ED1_NEG(head, 0x60)) {
					++ed1.wave_state;
					ed1.wave_v = -ed1.wave_v + 2;
				}
			} else if (ed1.wave_state == 1) {
				if (ED1_NEG(head, 0x10)) {
					++ed1.wave_state;
					ed1.wave_v = (ed1.wave_v ^ 0x0FFF) - 2;
				}
			} else {
				store = ED1_NEG(head, 0x18);
			}
#undef ED1_NEG
			if (store) {
				ed1.chain[0] = (int16_t) head;
				ed1.wave_v = (int16_t) (ed1.wave_v + 1);
			}
		} else {
			--ed1.wave_t;
		}
		// Letter j (slot 2j) sits at x 0xDA - 14 * (14 - j) with
		// the register's value at its place. Offered to the OAM in
		// slot order; the ones the budget refuses are drawn into the
		// bitmap afterwards in the original's order -- slot 0 last,
		// so a letter lies over the one to its right where the
		// sixteen-wide glyphs overlap by two.
		uint16_t soft = 0;

		for (i = 0; i < 15; ++i)
			if (!EdS1OamTry(ED_S1_OAM_WAVE + i * 2, 2,
			                pb_ed1_wave[i].off, pb_ed1_wave[i].n,
			                0xDA - (int) (14 - i) * 14,
			                ed1.chain[i] & 0xFF))
				soft |= (uint16_t) (1u << i);
		for (i = 15; i-- > 0; )
			if (soft & (1u << i))
				EdS1Letter(i, ed1.chain[i] & 0xFF);
	} else {
		EdS1OamHide(ED_S1_OAM_WAVE, ED_S1_OAM_END - ED_S1_OAM_WAVE);
	}

	// The fades step on the scene's own tick, not $0334 (8F:D582..D588:
	// LDA $04D2 / AND #3).
	if ((ed.tick & 3) == 0) {
		if (ed.tick >= PB_ED1_FADE_UP && ed.tick < PB_ED1_FADE_UP_END) {
			EdS1Fade(ED_S1_BG_PAL + 48, pb_ed1_chest_pal, 16, 1);
			EdS1Fade(ED_S1_BG_PAL, ed1_star16, 16, 1);
			EdS1BackFade(1);
			EdS1Fade(ED_S1_OBJ_PAL + 5 * 16, pb_ed1_spark_pal, 16,
			         1);
		} else if (ed.tick >= PB_ED1_FADE_DOWN) {
			EdS1Fade(ED_S1_BG_PAL, ed1_star16, 16, 0);
			EdS1BackFade(0);
			EdS1Fade(ED_S1_BG_PAL + 32, pb_ed1_bg_pal + 32, 64, 0);
			for (i = 0; i < 6; ++i)
				EdS1Fade(ED_S1_OBJ_PAL + i * 16,
				         pb_ed1_obj_pal[i], 16, 0);
		}
	}
}

// --- stage 3 (sub_0FCDD1) --------------------------------------------
//
// The bubble machine under the stars: static scenery and the machine's
// body on the BG layers, the launcher's own wheel turning in the middle
// of it, an eleven-sprite arm whose art is a table of rotation steps,
// the bubble it fires, and eight more falling past. The whole thing is
// masked to one band by an HDMA window, so everything the scene draws
// is clipped to it -- the credit roll, on the layer the window does not
// touch, is not.
#define ED_S3_STAGE 3
#define ED_S3_BG_PAL 0x20        // CGRAM 32..63, map palette rows 2 and 3
#define ED_S3_OBJ_PAL 0x80       // eight OBJ rows
#define ED_S3_BLACK ED_S3_BG_PAL // colour 0 of row 2: never drawn, so it
                                 // stands in for the backdrop

static struct {
	int idx, step;           // $04DC / $04DE, the arm's rotation
	int wheel, wheel_step;   // $04E4 / $04E6
	int mach_a, mach_a_step; // $04E8 / $04EA
	unsigned mach_c;         // $04EC
	unsigned pose, pose_shown;   // the pose last put in the OAM
	unsigned ball_x, ball_y; // $051A / $051C, 8.8
	int ball_vx, ball_vy;    // $051E / $0520
	unsigned ball_l;         // $0522
	unsigned b2_x, b2_y, b2_l;   // $0524 / $0526 / $0528
	struct { uint8_t x, y, list, pal; } fall[8];   // $053A
} ed3;

static void EdS3Spr(uint32_t key, const uint8_t (*cells)[32], int big,
                    int x, int y, unsigned pal, int hf, int vf);

// A cell into an image, or (dst NULL) into the frame inside the scene's
// window (EdS3WinOn, EdS3Spr).
static void EdS3Cell(uint16_t v, int col, int row, uint8_t *dst)
{
	unsigned pal;

	if (v == 0xFFFF)
		return;
	pal = ED_S3_BG_PAL + (((v >> 10) & 7) - 2) * 16;
	if (dst)
		BakeCellTo(dst, LP_FB_W, BD_IMG_ROWS, pb_ed3_cells[v & 0x3FF],
		           col * 8, row * 8, pal, (v >> 14) & 1, (v >> 15) & 1,
		           0);
	else
		EdS3Spr(RS_ED_KEY(5, v & 0x3FF, (v >> 10) & 7, v >> 14, 0),
		        &pb_ed3_cells[v & 0x3FF], 0, col * 8, row * 8, pal,
		        (v >> 14) & 1, (v >> 15) & 1);
}

// The window (pass 50). Stages 3 and 6 show one band, PB_ED3_WIN_*, and
// used to draw over the whole frame and then black everything outside
// the band -- every frame, so every frame restored and sent the whole
// screen: 26 and 39 ms of `D` on the console, and `W` at its most. Now
// the backdrop is black outside the band once, when it is built, and
// the frame's drawing is clipped to the band as it goes.
#define ED_WIN_X0 PB_ED3_WIN_X0
#define ED_WIN_X1 (PB_ED3_WIN_X1 + 1)
#define ED_WIN_Y0 PB_ED3_WIN_Y
#define ED_WIN_Y1 (PB_ED3_WIN_Y + PB_ED3_WIN_H)

static void EdS3WinBlank(uint8_t *img, uint8_t black)
{
	unsigned y;

	for (y = 0; y < LP_FB_H; ++y) {
		uint8_t *row = img + y * LP_FB_W;

		if (y < ED_WIN_Y0 || y >= ED_WIN_Y1) {
			memset(row, black, LP_FB_W);
		} else {
			memset(row, black, ED_WIN_X0);
			memset(row + ED_WIN_X1, black, LP_FB_W - ED_WIN_X1);
		}
	}
}

static void EdS3WinOn(void)
{
	LP_FbClipRect(ED_WIN_X0, ED_WIN_Y0, ED_WIN_X1, ED_WIN_Y1);
}

static void EdS3WinOff(void)
{
	LP_FbClipRect(0, 0, LP_FB_W, LP_FB_H);
}

// One of stage 3's sprites, between EdS3WinOn and EdS3WinOff (pass 52).
// A 16x16 wholly inside the window is a mask sprite from the run-sprite
// arena (DrawQuadM: the console's 235 us against LP_FbSpriteF's 381);
// anything else goes through LP_FbSpriteF, which the window clips. The
// same pixels either way. 8x8 cells stay plain since pass 53: the
// console's cost table shows no gain for them (the lookup is most of
// a small sprite), and with the arm among them the arena churned.
static void EdS3Spr(uint32_t key, const uint8_t (*cells)[32], int big,
                    int x, int y, unsigned pal, int hf, int vf)
{
	if (!big || x < ED_WIN_X0 || x + 16 > ED_WIN_X1
	    || y < ED_WIN_Y0 || y + 16 > ED_WIN_Y1)
		LP_FbSpriteF(cells, big, x, y, pal, hf, vf);
	else
		DrawQuadM(cells, x, y, pal, hf, vf, key);
}

static void EdStage3Build(void)
{
	unsigned b, r, c, i;

	memset(backdrop_img, ED_S3_BLACK, sizeof backdrop_img);
	for (b = 0; b < PB_ED3_STATIC_BLOCKS; ++b)
		for (r = 0; r < pb_ed3_blocks[b].h; ++r)
			for (c = 0; c < pb_ed3_blocks[b].w; ++c)
				EdS3Cell(pb_ed3_block_words[pb_ed3_blocks[b].off
				         + r * pb_ed3_blocks[b].w + c],
				         pb_ed3_blocks[b].col + (int) c,
				         pb_ed3_blocks[b].row + (int) r,
				         backdrop_img);
	EdS3WinBlank(backdrop_img, ED_S3_BLACK);
	LP_FbBackdrop(backdrop_img);
	for (i = 1; i < 32; ++i)
		LP_PalSet(ED_S3_BG_PAL + i, pb_ed3_bg_pal[i]);
	LP_PalSet(ED_S3_BLACK, 0);
	for (r = 0; r < 8; ++r)
		for (i = 0; i < 16; ++i)
			LP_PalSet(ED_S3_OBJ_PAL + r * 16 + i,
			          pb_ed3_obj_pal[r][i]);

	memset(&ed3, 0, sizeof ed3);
	ed3.idx = PB_ED3_ARM_FIRST;
	ed3.step = 1;
	ed3.wheel_step = 1;
	ed3.mach_a_step = 1;
	ed3.mach_c = 1;
	ed3.b2_x = 0x5A;
	ed3.b2_y = 0x6A;
	for (i = 0; i < 8; ++i) {
		ed3.fall[i].x = pb_ed3_fall_seed[i].x;
		ed3.fall[i].y = pb_ed3_fall_seed[i].y;
		ed3.fall[i].list = pb_ed3_fall_seed[i].list;
		ed3.fall[i].pal = pb_ed3_fall_seed[i].pal;
	}
}

// The block the per-frame body redraws into BG2's shadow (8F:CE07..
// CE29): the NMI uploads that shadow only once $0370 is non-zero, and
// the body's DEC $0370 (8F:CDFE) first runs on tick 1, so the block
// joins the picture then, with the sprites, a frame after the sky.
static void EdS3FrameBlocks(void)
{
	unsigned b, r, c;

	for (b = PB_ED3_STATIC_BLOCKS;
	     b < sizeof pb_ed3_blocks / sizeof pb_ed3_blocks[0]; ++b)
		for (r = 0; r < pb_ed3_blocks[b].h; ++r)
			for (c = 0; c < pb_ed3_blocks[b].w; ++c)
				EdS3Cell(pb_ed3_block_words[pb_ed3_blocks[b].off
				         + r * pb_ed3_blocks[b].w + c],
				         pb_ed3_blocks[b].col + (int) c,
				         pb_ed3_blocks[b].row + (int) r,
				         backdrop_img);
	EdS3WinBlank(backdrop_img, ED_S3_BLACK);
	LP_FbBackdrop(backdrop_img);
}

static void EdS3List(unsigned off, unsigned n, int bx, int by)
{
	unsigned i;

	for (i = n; i-- > 0; ) {
		int x = bx + pb_ed3_recs[off + i].dx;
		int y = (by + pb_ed3_recs[off + i].dy) & 0xFF;
		unsigned pal = ED_S3_OBJ_PAL + pb_ed3_recs[off + i].pal * 16;
		int hf = pb_ed3_recs[off + i].flip & 1;
		int vf = (pb_ed3_recs[off + i].flip >> 1) & 1;
		unsigned spr = pb_ed3_recs[off + i].spr;
		int big = pb_ed3_recs[off + i].big != 0;

		EdS3Spr(RS_ED_KEY(3, spr, pb_ed3_recs[off + i].pal,
		                  pb_ed3_recs[off + i].flip, big),
		        big ? pb_ed3_obj[spr] : &pb_ed3_obj8[spr], big, x, y,
		        pal, hf, vf);
	}
}


// The next bubble sub_0FCBEF rolls in (OAM slot 0x11, base 0x2000) is
// the one sprite of the stage at OAM priority 2 (pb_ed3_pri); all the
// others are 3. So the map words with bit 13 cover it and nothing else:
// the 5x3 block the per-frame body redraws at attr 0x2C00 and the
// wheel, biased 0x2F17. The SNES settles sprite against sprite by OAM
// index first and only then the winner against the map, so wherever
// that bubble is opaque a high map pixel shows, even over the machine
// sprites under it. The bubble is drawn as usual, then the high cells
// are put back over its own pixels, before the lower slots go on top.
#define ED_S3_HI_BOX 32
static void EdS3HiCell(uint8_t *buf, uint16_t v, int col, int row, int ox,
                       int oy)
{
	if (v == 0xFFFF || !(v & 0x2000))
		return;
	BakeCellTo(buf, ED_S3_HI_BOX, ED_S3_HI_BOX, pb_ed3_cells[v & 0x3FF],
	           col * 8 - ox, row * 8 - oy,
	           ED_S3_BG_PAL + (((v >> 10) & 7) - 2) * 16, (v >> 14) & 1,
	           (v >> 15) & 1, 0);
}

static void EdS3Behind(unsigned off, unsigned n, int bx, int by,
                       unsigned wheel)
{
	static uint8_t spr[ED_S3_HI_BOX * ED_S3_HI_BOX];
	static uint8_t hi[ED_S3_HI_BOX * ED_S3_HI_BOX];
	uint8_t *fb = LP_Fb();
	int ox = 0x7FFF, oy = 0x7FFF, x, y;
	unsigned i, b, r, c;

	if (!n)
		return;
	for (i = 0; i < n; ++i) {
		x = bx + pb_ed3_recs[off + i].dx;
		y = (by + pb_ed3_recs[off + i].dy) & 0xFF;
		if (x < ox)
			ox = x;
		if (y < oy)
			oy = y;
	}
	memset(spr, 0, sizeof spr);
	memset(hi, 0, sizeof hi);
	for (i = 0; i < n; ++i) {
		unsigned pal = ED_S3_OBJ_PAL + pb_ed3_recs[off + i].pal * 16;
		int hf = pb_ed3_recs[off + i].flip & 1;
		int vf = (pb_ed3_recs[off + i].flip >> 1) & 1;

		if (pb_ed3_pri[off + i] >= 3)
			continue;
		x = bx + pb_ed3_recs[off + i].dx - ox;
		y = ((by + pb_ed3_recs[off + i].dy) & 0xFF) - oy;
		if (!pb_ed3_recs[off + i].big) {
			BakeCellTo(spr, ED_S3_HI_BOX, ED_S3_HI_BOX,
			           pb_ed3_obj8[pb_ed3_recs[off + i].spr], x, y,
			           pal, hf, vf, 0);
			continue;
		}
		// The quad is TL, TR, BL, BR, flipped as a whole.
		for (c = 0; c < 4; ++c)
			BakeCellTo(spr, ED_S3_HI_BOX, ED_S3_HI_BOX,
			           pb_ed3_obj[pb_ed3_recs[off + i].spr][c],
			           x + 8 * (int) ((c & 1) ^ (unsigned) hf),
			           y + 8 * (int) (((c >> 1) & 1) ^ (unsigned) vf),
			           pal, hf, vf, 0);
	}
	for (b = 0; b < sizeof pb_ed3_blocks / sizeof pb_ed3_blocks[0]; ++b)
		for (r = 0; r < pb_ed3_blocks[b].h; ++r)
			for (c = 0; c < pb_ed3_blocks[b].w; ++c)
				EdS3HiCell(hi, pb_ed3_block_words[pb_ed3_blocks[b].off
				           + r * pb_ed3_blocks[b].w + c],
				           pb_ed3_blocks[b].col + (int) c,
				           pb_ed3_blocks[b].row + (int) r, ox, oy);
	for (i = 0; i < PB_ED3_WHEEL_CELLS; ++i)
		EdS3HiCell(hi, pb_ed3_wheel[wheel][i], pb_ed3_wheel_pos[i].col,
		           pb_ed3_wheel_pos[i].row, ox, oy);
	// Inside the window only, as everything else in the frame (pass 50).
	for (y = 0; y < ED_S3_HI_BOX; ++y) {
		if (oy + y < ED_WIN_Y0 || oy + y >= ED_WIN_Y1)
			continue;
		for (x = 0; x < ED_S3_HI_BOX; ++x) {
			unsigned k = (unsigned) (y * ED_S3_HI_BOX + x);

			if (ox + x < ED_WIN_X0 || ox + x >= ED_WIN_X1)
				continue;
			if (spr[k] && hi[k])
				fb[(oy + y) * LP_FB_W + ox + x] = hi[k];
		}
	}
}

static void EdStage3Frame(void)
{
	unsigned i;
	// What each part is drawn with, taken in the original's order: the
	// steps of one routine feed the next (sub_0FCBEF aims the bubble
	// with the arm index sub_0FCA38 has just stepped), and the drawing
	// below keeps OAM order.
	const unsigned wheel = (unsigned) ed3.wheel, idx = (unsigned) ed3.idx;
	const unsigned mach_a = (unsigned) ed3.mach_a;
	unsigned b2_l, ball_l;
	int b2_x, b2_y, ball_x, ball_y;
	uint8_t fx[8], fy[8], fl[8];

	if (ed.tick == pb_ed_stage_len[ED_S3_STAGE] - 1) {
		// sub_0FC9E1 (tick 0x383): the OAM parked and the maps
		// cleared, a frame ahead of the stage's end frame.
		EdBlank();
		LP_FbClear();
		return;
	}

	// sub_0FCA38's own bookkeeping, after its drawing.
	if (ed.div & 1) {
		ed3.mach_a += ed3.mach_a_step;
		if (ed3.mach_a < 0)
			ed3.mach_a = 7;
		else if (ed3.mach_a >= 8)
			ed3.mach_a = 0;
		ed3.wheel += ed3.wheel_step;
		if (ed3.wheel < 0)
			ed3.wheel = PB_ED3_WHEEL_N - 1;
		else if (ed3.wheel >= PB_ED3_WHEEL_N)
			ed3.wheel = 0;
	}
	ed3.idx += ed3.step;
	if (ed3.idx == 0 || ed3.idx == PB_ED3_ARM_STEPS - 1) {
		ed3.step = -ed3.step;
		ed3.mach_a_step = -ed3.mach_a_step;
		ed3.wheel_step = -ed3.wheel_step;
	}

	// sub_0FCBEF: the machine's two pose lists go into the OAM only on
	// $0334 & 7 = 0 frames, and the OAM holds them the seven between;
	// nothing puts them there before the first (the loader only sets
	// $04EC, 8F:C98F). After the write the pose steps, and at three
	// points along the cycle the bubble it fires is placed -- before
	// it is drawn this frame -- and then given the aim table's
	// velocity (8F:CBEF..CCDB).
	if ((ed.div & 7) == 0) {
		ed3.pose = ed3.mach_c;
		ed3.pose_shown = 1;
		ed3.mach_c = (ed3.mach_c + 1) % 6;
		if (ed3.mach_c == 2) {
			ed3.ball_x = ed3.ball_y = 0x6400;
			ed3.ball_l = ed3.b2_l;
			ed3.ball_vx = ed3.ball_vy = 0;
			ed3.b2_x = 0x4A;
			ed3.b2_y = 0x6A;
			ed3.b2_l = (ed3.b2_l + 3) & 7;
		} else if (ed3.mach_c == 3) {
			ed3.ball_x = 0x6E00;
			ed3.ball_y = 0x5E00;
		} else if (ed3.mach_c == 4) {
			ed3.ball_x = 0x7A00;
			ed3.ball_y = 0x5600;
		} else if (ed3.mach_c == 5) {
			ed3.ball_vx = pb_ed3_vx[ed3.idx];
			ed3.ball_vy = pb_ed3_vy[ed3.idx];
		}
	}
	ball_l = ed3.ball_l;
	ball_x = (int) (ed3.ball_x >> 8);
	ball_y = (int) (ed3.ball_y >> 8);
	b2_l = ed3.b2_l;
	b2_x = (int) ed3.b2_x;
	b2_y = (int) ed3.b2_y;
	ed3.ball_x = (ed3.ball_x + (unsigned) ed3.ball_vx) & 0xFFFF;
	ed3.ball_y = (ed3.ball_y - (unsigned) ed3.ball_vy) & 0xFFFF;
	if (ed3.b2_x < 0x5A)
		++ed3.b2_x;

	// sub_0FCD5A: the falling bubbles drift down and wrap.
	for (i = 0; i < 8; ++i) {
		unsigned y = ed3.fall[i].y + 2u;

		fx[i] = ed3.fall[i].x;
		fy[i] = ed3.fall[i].y;
		fl[i] = ed3.fall[i].list;

		ed3.fall[i].y = (uint8_t) (y >= 0xD0 ? 0x10 : y);
		if ((ed.div & 3) == 0)
			ed3.fall[i].list = (uint8_t) ((ed3.fall[i].list & ~3u)
			                              | ((ed3.fall[i].list + 1)
			                                 & 3));
	}

	if (ed.tick == 1)
		EdS3FrameBlocks();
	LP_FbClear();
	EdS3WinOn();
	for (i = 0; i < PB_ED3_WHEEL_CELLS; ++i)
		EdS3Cell(pb_ed3_wheel[wheel][i], pb_ed3_wheel_pos[i].col,
		         pb_ed3_wheel_pos[i].row, NULL);

	// OAM order again: the falling bubbles (slots 0..7) are on top,
	// then the fired one (0x10/0x11), then the machine (0x1E, 0x20,
	// 0x24), then the arm (64+) -- whose own eleven go down last to
	// first, so that where two of them overlap the lower entry (8F:CA80
	// fills $0212 up) is the one on top, as on the SNES.
	// Not mask sprites: the arm turns a step every frame through 62
	// arts of eleven cells, some 2700 pictures with their alignments
	// against an arena of 512, so every frame composed eleven new ones
	// and pushed the scene's others out -- the console's stage 3 went
	// from 16 to 22 ms with them (pass 53).
	for (i = PB_ED3_ARM_N; i-- > 0; )
		LP_FbSpriteF(&pb_ed3_arm_art[pb_ed3_arm[idx].art][i], 0,
		             pb_ed3_arm[idx].spr[i].x, pb_ed3_arm[idx].spr[i].y,
		             ED_S3_OBJ_PAL + PB_ED3_ARM_PAL * 16,
		             pb_ed3_arm[idx].spr[i].hflip, 0);
	if (ed3.pose_shown)
		EdS3List(pb_ed3_mach_b[ed3.pose].off, pb_ed3_mach_b[ed3.pose].n,
		         PB_ED3_MACH_B_X, PB_ED3_MACH_B_Y);
	EdS3List(pb_ed3_mach_a[mach_a].off, pb_ed3_mach_a[mach_a].n,
	         PB_ED3_MACH_A_X, PB_ED3_MACH_A_Y);
	if (ed3.pose_shown)
		EdS3List(pb_ed3_mach_c[ed3.pose].off, pb_ed3_mach_c[ed3.pose].n,
		         PB_ED3_MACH_C_X, PB_ED3_MACH_C_Y);
	EdS3List(pb_ed3_ball2[b2_l].off, pb_ed3_ball2[b2_l].n, b2_x, b2_y);
	EdS3Behind(pb_ed3_ball2[b2_l].off, pb_ed3_ball2[b2_l].n, b2_x, b2_y,
	           wheel);
	EdS3List(pb_ed3_ball[ball_l].off, pb_ed3_ball[ball_l].n, ball_x,
	         ball_y);
	for (i = 8; i-- > 0; )
		EdS3List(pb_ed3_fall[fl[i]].off, pb_ed3_fall[fl[i]].n, fx[i],
		         fy[i]);
	EdS3WinOff();

	// The stars twinkle: eight of the map colours swap every other
	// frame (8F:CE35..CE5E).
	if ((ed.div & 1) == 0) {
		const uint16_t *src = (ed.div & 2) ? pb_ed3_bg_pal
		                                   : pb_ed3_bg_pal_alt;

		for (i = 1; i < 8; ++i)
			LP_PalSet(ED_S3_BG_PAL + i, src[i]);
	}
}

// --- stage 6 (sub_0FE00D) --------------------------------------------
//
// Bub and Bob meet on the hill, behind stage 3's window. The scenery is
// static; the ground under them is an 18x3 block that alternates
// between two maps and scrolls in from the right with three walkers
// crossing it, and once the scroll reaches 0x80 the pair take over --
// Bub walks off, waits, comes back and bounces; Bob walks to the middle
// and plays a script.
#define ED_S6_STAGE 6
#define ED_S6_BG_PAL 0x20        // CGRAM 32..127, map palette rows 2..7
#define ED_S6_OBJ_PAL 0x80       // six OBJ rows
#define ED_S6_BLACK ED_S6_BG_PAL

static struct {
	int scroll;              // $0368 and $04DC, which move together
	uint8_t anim[3];         // $051E, the walkers' bob phase
	int bub_state;           // $04E4
	int bub_x, bub_y;        // $04DE / $04E0
	int bub_v, bub_wait;     // $04E2 / $04E6
	unsigned bub_bounce;     // $04E8
	int bob_x;               // $04EA
	unsigned bob_t, bob_pc;  // $04EC / $04EE
	unsigned bob_list, bob_script;   // the list left in OAM
} ed6;

static void EdS6Cell(uint16_t v, int x, int y, uint8_t *dst)
{
	unsigned pal;

	if (v == 0xFFFF)
		return;
	pal = ED_S6_BG_PAL + (((v >> 10) & 7) - 2) * 16;
	if (dst)
		BakeCellTo(dst, LP_FB_W, BD_IMG_ROWS, pb_ed6_cells[v & 0x3FF],
		           x, y, pal, (v >> 14) & 1, (v >> 15) & 1, 0);
	else    // into the frame, inside the window (pass 50)
		LP_FbSpriteF(&pb_ed6_cells[v & 0x3FF], 0, x, y, pal,
		             (v >> 14) & 1, (v >> 15) & 1);
}

static void EdStage6Build(void)
{
	unsigned b, r, c, i;

	memset(backdrop_img, ED_S6_BLACK, sizeof backdrop_img);
	for (b = 0; b < sizeof pb_ed6_blocks / sizeof pb_ed6_blocks[0]; ++b)
		for (r = 0; r < pb_ed6_blocks[b].h; ++r)
			for (c = 0; c < pb_ed6_blocks[b].w; ++c)
				EdS6Cell(pb_ed6_block_words[pb_ed6_blocks[b].off
				         + r * pb_ed6_blocks[b].w + c],
				         (pb_ed6_blocks[b].col + (int) c) * 8,
				         (pb_ed6_blocks[b].row + (int) r) * 8,
				         backdrop_img);
	EdS3WinBlank(backdrop_img, ED_S6_BLACK);
	LP_FbBackdrop(backdrop_img);
	for (i = 1; i < 96; ++i)
		LP_PalSet(ED_S6_BG_PAL + i, pb_ed6_bg_pal[i]);
	LP_PalSet(ED_S6_BLACK, 0);
	for (r = 0; r < 6; ++r)
		for (i = 0; i < 16; ++i)
			LP_PalSet(ED_S6_OBJ_PAL + r * 16 + i,
			          pb_ed6_obj_pal[r][i]);

	memset(&ed6, 0, sizeof ed6);
	ed6.scroll = PB_ED6_SCROLL_FIRST;
	for (i = 0; i < 3; ++i)
		ed6.anim[i] = (uint8_t) pb_ed6_seed[i].anim;
	ed6.bub_x = 0xE0;
	ed6.bub_y = 0x50;
	ed6.bob_x = 0xE0;
}

static void EdS6List(unsigned off, unsigned n, int bx, int by)
{
	unsigned i;

	for (i = n; i-- > 0; ) {
		int x = bx + pb_ed6_recs[off + i].dx;
		int y = (by + pb_ed6_recs[off + i].dy) & 0xFF;
		unsigned pal = ED_S6_OBJ_PAL + pb_ed6_recs[off + i].pal * 16;
		int hf = pb_ed6_recs[off + i].flip & 1;
		int vf = (pb_ed6_recs[off + i].flip >> 1) & 1;

		if (pb_ed6_recs[off + i].big)
			LP_FbSpriteF(pb_ed6_obj[pb_ed6_recs[off + i].spr], 1,
			             x, y, pal, hf, vf);
		else
			LP_FbSpriteF(&pb_ed6_obj8[pb_ed6_recs[off + i].spr], 0,
			             x, y, pal, hf, vf);
	}
}

static void EdStage6Frame(void)
{
	unsigned i;

	if (ed.tick == pb_ed_stage_len[ED_S6_STAGE] - 1) {
		// sub_0FDCEB (tick 0x3BF): the OAM parked and the maps
		// cleared, a frame ahead of the stage's end frame.
		EdBlank();
		LP_FbClear();
		return;
	}
	LP_FbClear();
	if (ed.tick < 3) {
		// Ticks 1 and 2 are sub_0FDBE2 (the OBJ art put back) and
		// sub_0FDC2F (BG1 cleared, palettes); the walk, the scroll
		// and the twinkle start on tick 3 (8F:E018..E02E).
		return;
	}
	EdS3WinOn();
	if (ed6.scroll != PB_ED6_SCROLL_END) {
		// The ground rides the scroll; the walkers cross it. The
		// walkers are placed with $04DC before its INC, but the
		// ground is BG1 under $0368, which is INC'd (8F:DE65) before
		// the NMI writes it, so the picture shows it a step on.
		const uint16_t *g = pb_ed6_ground[(ed.tick & 4) ? 1 : 0];

		for (i = 0; i < PB_ED6_GROUND_W * PB_ED6_GROUND_H; ++i)
			EdS6Cell(g[i], (int) (i % PB_ED6_GROUND_W) * 8
			         - (ed6.scroll + 1),
			         (PB_ED6_GROUND_ROW
			          + (int) (i / PB_ED6_GROUND_W)) * 8, NULL);
		for (i = 3; i-- > 0; ) {
			int x = (int) ((pb_ed6_seed[i].x - (unsigned)
			                ed6.scroll) & 0xFFFF);
			unsigned list;

			if (x >= 0x100)
				continue;
			ed6.anim[i] = (uint8_t) ((ed6.anim[i] + 1) & 0x0F);
			list = pb_ed6_seed[i].list + ((ed.tick & 4) ? 1 : 0);
			EdS6List(pb_ed6_trio[list].off, pb_ed6_trio[list].n, x,
			         (int) pb_ed6_seed[i].y
			         + pb_ed6_yoff[ed6.anim[i]]);
		}
		++ed6.scroll;
	} else {
		// Bub (sub_0FDE81): six states over his walk, the wait he
		// spends off screen, and the hop he lands in.
		unsigned frame = (ed.tick & 6) >> 1;
		unsigned off = 0, n = 0;

		switch (ed6.bub_state) {
		case 0:
			off = pb_ed6_bub_a[frame].off;
			n = pb_ed6_bub_a[frame].n;
			ed6.bub_x -= 2;
			if (ed6.bub_x < 0) {
				ed6.bub_state = 1;
				ed6.bub_wait = 0xB4;
			}
			break;
		case 1:
			if (--ed6.bub_wait == 0)
				ed6.bub_state = 2;
			break;
		case 2:
		case 3:
		case 4:
			off = pb_ed6_bub_b[frame].off;
			n = pb_ed6_bub_b[frame].n;
			if (ed6.bub_state == 2) {
				ed6.bub_x += 2;
				if (ed6.bub_x >= 0x58) {
					ed6.bub_state = 3;
					ed6.bub_wait = 0x1E;
				}
			} else if (ed6.bub_state == 3) {
				if (--ed6.bub_wait == 0) {
					ed6.bub_state = 4;
					ed6.bub_v = -2;
					ed6.bub_wait = 0;
				}
			} else {
				// The hop: it turns round at 0 and at -18,
				// six ends in all (8F:DF1F..DF55).
				ed6.bub_wait += ed6.bub_v;
				ed6.bub_y = ed6.bub_wait + 0x50;
				if (ed6.bub_wait < -16 || ed6.bub_wait >= 0) {
					++ed6.bub_bounce;
					ed6.bub_v = -ed6.bub_v;
				}
				if (ed6.bub_bounce == 6) {
					ed6.bub_state = 5;
					--ed6.bob_x;
				}
			}
			break;
		case 5:
			off = pb_ed6_bub_a[frame].off;
			n = pb_ed6_bub_a[frame].n;
			if (--ed6.bub_x < 0)
				ed6.bub_state = 6;
			break;
		default:
			break;
		}
		if (n)
			EdS6List(off, n, ed6.bub_x, ed6.bub_y);

		// Bob (sub_0FDF8F): walks to 0x78 and then plays a script,
		// which -- like every list here -- stays in OAM until the
		// next one replaces it.
		if (ed6.bob_x != 0x78) {
			ed6.bob_list = frame;
			ed6.bob_script = 0;
			EdS6List(pb_ed6_bob[frame].off, pb_ed6_bob[frame].n,
			         ed6.bob_x, 0x50);
			--ed6.bob_x;
		} else {
			if (ed6.bob_t == 0
			    && ed6.bob_pc < sizeof pb_ed6_bob_script
			                    / sizeof pb_ed6_bob_script[0]) {
				ed6.bob_t = pb_ed6_bob_script[ed6.bob_pc].dur;
				ed6.bob_list = ed6.bob_pc;
				ed6.bob_script = 1;
				++ed6.bob_pc;
			}
			if (ed6.bob_t)
				--ed6.bob_t;
			if (ed6.bob_script)
				EdS6List(pb_ed6_bob_script[ed6.bob_list].off,
				         pb_ed6_bob_script[ed6.bob_list].n,
				         ed6.bob_x, 0x50);
			else
				EdS6List(pb_ed6_bob[ed6.bob_list].off,
				         pb_ed6_bob[ed6.bob_list].n,
				         ed6.bob_x, 0x50);
		}
	}
	EdS3WinOff();

	if ((ed.div & 1) == 0) {
		const uint16_t *src = (ed.div & 2) ? pb_ed6_bg_pal
		                                   : pb_ed3_bg_pal_alt;

		for (i = 1; i < 8; ++i)
			LP_PalSet(ED_S6_BG_PAL + i, src[i]);
	}
}

// --- stage 8 (sub_0FE3AB) --------------------------------------------
//
// The book closes through four map poses while Bub and Bob settle on it
// and a star drifts out and back; GOOD NIGHT is a second map block,
// written once and left alone, that only fades up at 0x258. Every
// script step clears the book's own layer, which is why the text lives
// on the other one.
#define ED_S8_STAGE 8
#define ED_S8_BOOK_PAL 0x30      // CGRAM 32..47, map palette row 2
#define ED_S8_TEXT_PAL 0x40      // CGRAM 48..63, row 3
#define ED_S8_OBJ_PAL 0x80       // four OBJ rows

static struct {
	unsigned bk_pc, bk_t, bk_entry;   // $04DE / $04DC, the map script
	unsigned a_pc, a_t, a_list;       // $04E2 / $04E0, channel A
	unsigned b_pc, b_t, b_list;       // $04E6 / $04E4, channel B
	int star;                         // $04E8
} ed8;

static void EdS8Block(unsigned row, unsigned col, unsigned bw, unsigned bh,
                      const uint16_t *words, unsigned pal, uint8_t *dst)
{
	unsigned r, c;

	for (r = 0; r < bh; ++r)
		for (c = 0; c < bw; ++c) {
			uint16_t v = words[r * bw + c];

			if (v == 0xFFFF)
				continue;
			if (dst)
				BakeCellTo(dst, LP_FB_W, BD_IMG_ROWS,
				           pb_ed8_cells[v & 0x3FF],
				           (int) (col + c) * 8,
				           (int) (row + r) * 8, pal,
				           (v >> 14) & 1, (v >> 15) & 1, 0);
			else
				BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H,
				           pb_ed8_cells[v & 0x3FF],
				           (int) (col + c) * 8,
				           (int) (row + r) * 8, pal,
				           (v >> 14) & 1, (v >> 15) & 1, 0);
		}
}

static void EdStage8Build(void)
{
	unsigned i, r;

	memset(backdrop_img, ED_S8_BOOK_PAL, sizeof backdrop_img);
	EdS8Block(pb_ed8_text.row, pb_ed8_text.col, pb_ed8_text.w,
	          pb_ed8_text.h, pb_ed8_text_words, ED_S8_TEXT_PAL,
	          backdrop_img);
	LP_FbBackdrop(backdrop_img);
	for (i = 1; i < 16; ++i) {
		LP_PalSet(ED_S8_BOOK_PAL + i, 0);
		LP_PalSet(ED_S8_TEXT_PAL + i, 0);
	}
	for (r = 0; r < 4; ++r)
		for (i = 0; i < 16; ++i)
			LP_PalSet(ED_S8_OBJ_PAL + r * 16 + i,
			          pb_ed8_obj_pal[r][i]);
	memset(&ed8, 0, sizeof ed8);
	ed8.star = PB_ED8_STAR_STEP;
}

static void EdS8Fade(unsigned base, const uint16_t *target, int up)
{
	unsigned i;

	for (i = 1; i < 16; ++i) {
		uint16_t c = LP_PalGet(base + i);
		uint16_t t = target[i];
		unsigned ch[3], to[3], k;

		ch[0] = (c >> 10) & 31; ch[1] = (c >> 5) & 31; ch[2] = c & 31;
		to[0] = (t >> 10) & 31; to[1] = (t >> 5) & 31; to[2] = t & 31;
		for (k = 0; k < 3; ++k) {
			if (up) {
				if (ch[k] < to[k])
					++ch[k];
			} else if (ch[k]) {
				--ch[k];
			}
		}
		LP_PalSet(base + i, (uint16_t) RGB555(ch[0], ch[1], ch[2]));
	}
}

// A sprite list from pb_ed8_recs, back to front like stage 0's.
static void EdS8List(unsigned off, unsigned n, int bx, int by)
{
	unsigned i;

	for (i = n; i-- > 0; ) {
		int x = bx + pb_ed8_recs[off + i].dx;
		int y = (by + pb_ed8_recs[off + i].dy) & 0xFF;
		unsigned pal = ED_S8_OBJ_PAL + pb_ed8_recs[off + i].pal * 16;
		int hf = pb_ed8_recs[off + i].flip & 1;
		int vf = (pb_ed8_recs[off + i].flip >> 1) & 1;

		if (pb_ed8_recs[off + i].big)
			LP_FbSpriteF(pb_ed8_obj[pb_ed8_recs[off + i].spr], 1,
			             x, y, pal, hf, vf);
		else
			LP_FbSpriteF(&pb_ed8_obj8[pb_ed8_recs[off + i].spr], 0,
			             x, y, pal, hf, vf);
	}
}

static void EdStage8Frame(void)
{
	// The map script: a step writes its block and the layer keeps it
	// until the next one, so the port redraws the current block.
	if (ed8.bk_t == 0) {
		ed8.bk_entry = pb_ed8_book_script[ed8.bk_pc].entry;
		ed8.bk_t = pb_ed8_book_script[ed8.bk_pc].dur;
		if (ed8.bk_pc + 1 < sizeof pb_ed8_book_script
		                    / sizeof pb_ed8_book_script[0])
			++ed8.bk_pc;
	}
	--ed8.bk_t;
	if (ed8.a_t == 0) {
		ed8.a_list = ed8.a_pc;
		ed8.a_t = pb_ed8_chan_a[ed8.a_pc].dur;
		if (ed8.a_pc + 1 < sizeof pb_ed8_chan_a
		                   / sizeof pb_ed8_chan_a[0])
			++ed8.a_pc;
	}
	--ed8.a_t;
	if (ed8.b_t == 0) {
		ed8.b_list = ed8.b_pc;
		ed8.b_t = pb_ed8_chan_b[ed8.b_pc].dur;
		if (ed8.b_pc + 1 < sizeof pb_ed8_chan_b
		                   / sizeof pb_ed8_chan_b[0])
			++ed8.b_pc;
	}
	--ed8.b_t;

	LP_FbClear();

	// OAM order: a lower slot draws on top, so the stars (0x0A, 0x0B)
	// go down before channel B (8) and channel A (0). Their records
	// carry OAM priority 0 (base 0x0600, 8F:E2A2/E2ED/E318), so the
	// star is under both BG layers too: drawn before the book, which
	// covers it where the two meet.
	if (ed.tick >= PB_ED8_STAR_OUT && ed.tick < PB_ED8_STAR_GONE) {
		unsigned f = (ed.div & 2) ? 1 : 0;

		if (ed.tick >= PB_ED8_STAR_BACK)
			EdS8List(pb_ed8_star[2].off, pb_ed8_star[2].n,
			         PB_ED8_STAR2_X + ed8.star,
			         PB_ED8_STAR2_Y + ed8.star);
		EdS8List(pb_ed8_star[f].off, pb_ed8_star[f].n,
		         PB_ED8_STAR_X + ed8.star, PB_ED8_STAR_Y + ed8.star);
		if (ed.tick < PB_ED8_STAR_BACK) {
			if (ed8.star > 0)
				ed8.star -= 2;
		} else if (ed8.star < PB_ED8_STAR_STEP) {
			ed8.star += 2;
		}
	}
	EdS8Block(pb_ed8_book[ed8.bk_entry].row, pb_ed8_book[ed8.bk_entry].col,
	          pb_ed8_book[ed8.bk_entry].w, pb_ed8_book[ed8.bk_entry].h,
	          pb_ed8_book_words + pb_ed8_book[ed8.bk_entry].off,
	          ED_S8_BOOK_PAL, NULL);
	EdS8List(pb_ed8_chan_b[ed8.b_list].off, pb_ed8_chan_b[ed8.b_list].n,
	         PB_ED8_CHAN_B_X, PB_ED8_CHAN_B_Y);
	EdS8List(pb_ed8_chan_a[ed8.a_list].off, pb_ed8_chan_a[ed8.a_list].n,
	         PB_ED8_CHAN_A_X, PB_ED8_CHAN_A_Y);

	if ((ed.div & 3) == 0) {
		if (ed.tick < PB_ED8_BOOK_FADE)
			EdS8Fade(ED_S8_BOOK_PAL, pb_ed8_book_pal, 1);
		else if (ed.tick >= PB_ED8_TEXT_FADE
		         && ed.tick < PB_ED8_TEXT_FADE + 0x80)
			EdS8Fade(ED_S8_TEXT_PAL, pb_ed8_text_pal, 1);
		else if (ed.tick >= PB_ED8_DARK) {
			EdS8Fade(ED_S8_BOOK_PAL, pb_ed8_book_pal, 0);
			EdS8Fade(ED_S8_TEXT_PAL, pb_ed8_text_pal, 0);
		}
	}
}

// The roll's own state and palette rows. Both endings run it: the
// versus one plays the same script over its own scene, and loads the
// same twelve words from $8D:F30B to do it.
static void EdRollBuild(void)
{
	unsigned r, i;

	memset(&ed, 0, sizeof ed);
	ed.start = PB_ED_ROLL_DELAY;
	ed.wait = 1;                  // $04D6 = #$0001 at 8F:BFF4
	for (r = 0; r < 3; ++r)
		for (i = 0; i < 4; ++i)
			LP_PalSet(ED_TEXT_PAL + r * 4 + i,
			          pb_ed_text_pal[r][i]);
	// The roll's map starts empty (stage 1 empties it again on leaving).
	for (r = 0; r < LP_BG_ROWS; ++r)
		EdRollRowClear(r);
}

#if PB_ED_SHORT != PB_ED_HAS_MSG
#error "the short ending and its closing message must come or go together"
#endif

#if PB_ED_SHORT
// The short form (loc_0FC0BD), which 8F:C019 takes when the credit
// count is below PB_ED_SHORT_MIN. None of the nine stages run: the arm
// queues its music, loads the roll's three palette rows and holds a
// blank field for PB_ED_SHORT_HOLD frames, then calls sub_0FC52F and
// nothing else for PB_ED_SHORT_ROLL, then blacks the screen for the one
// frame sub_0F999B and sub_0F9849 load in and shows the closing message
// for PB_ED_SHORT_MSG. ed.stage is the phase.
//
// So the message sits on the versus card's screen -- that pair of
// routines is the one every menu-style page shares -- with the block
// itself pb_ed_msg, page-list item and all.
static void EdMsgBuild(void)
{
	unsigned i;
	int r, c;

	for (i = 0; i < 4; ++i)
		LP_PalSet(VC_CHK_PAL + i, pb_vc_chk_pal[i]);
	for (i = 1; i < 12; ++i)
		LP_PalSet(VC_TEXT_PAL + i, pb_vc_text_pal[i]);

	for (r = 0; r < LP_FB_H / 8; ++r)
		for (c = 0; c < LP_FB_W / 8; ++c) {
			uint16_t w = pb_vc_chk[r % PB_VC_CHK_N]
			                      [c % PB_VC_CHK_N];

			BakeCell(pb_vc_chk_cells[w & 0x3FFF], c * 8, r * 8,
			         VC_CHK_PAL, (w >> 14) & 1, (w >> 15) & 1,
			         VC_CHK_PAL);
		}
	for (r = 0; r < PB_ED_MSG_H; ++r)
		for (c = 0; c < PB_ED_MSG_W; ++c) {
			uint16_t w = pb_ed_msg[r * PB_ED_MSG_W + c];

			if (w == 0xFFFF)
				continue;
			BakeCell(pb_vc_glyphs[w & 0x3FFF],
			         pb_ed_msg_at.x + c * 8,
			         pb_ed_msg_at.y + r * 8, VC_TEXT_PAL,
			         (w >> 14) & 1, (w >> 15) & 1, 0);
		}

	LP_FbBackdrop(backdrop_img);
	bd_theme = -1;
}

// The message phase runs one frame longer than its count: 8F:C120 drops
// the brightness to 0 and spends a frame on the two loaders before the
// PB_ED_SHORT_MSG hold begins.
enum { ED_SHORT_PHASES = 3 };
static const uint16_t ed_short_len[ED_SHORT_PHASES] = {
	PB_ED_SHORT_HOLD, PB_ED_SHORT_ROLL, PB_ED_SHORT_MSG + 1
};

#ifdef LP_EDSHORT
// Set once SCENE=edshort has skipped to its frame; the clock then holds
// there, the way SCENE=vsend's does, so a capture is the same frame
// however long the emulator takes to boot.
static int ed_short_hold;
#endif

// Everything the arm's clock moves, with nothing drawn -- so the
// SCENE=edshort hook can skip into the roll without paying for the
// thousands of frames on the way.
static int EdShortStep(void)
{
	if (ed.stage == 1)
		EdRollStep();
	++ed.div;
	if (++ed.tick >= ed_short_len[ed.stage]) {
		ed.tick = 0;
		// The roll shows in phase 1 only.
		if (ed.stage == 1)
			EdRollHide();
		if (++ed.stage >= ED_SHORT_PHASES) {
			in_ending = 0;
			return 1;
		}
	}
	return 0;
}

static int EdShortFrame(void)
{
#ifdef LP_EDSHORT
	const int advance = !ed_short_hold;
#else
	const int advance = 1;
#endif
	unsigned stage = ed.stage;
	int over;

	if (stage == 2) {
		if (ed.tick == 0)
			EdBlank();       // the brightness-0 load frame
		else if (ed.tick == 1)
			EdMsgBuild();
	}
	over = advance ? EdShortStep() : 0;
	LP_FbClear();
	if (stage == 1 && ed.stage == 1)
		EdRollShow();
	return over;
}
#endif

static void EdBuild(void)
{
	EdRollBuild();
	LP_PalSet(ED_PAGE_PAL, 0);
	EdBlank();
	// 8F:BD5E (and 8F:C0CB, the short form): the ending's music.
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_ENDING);
#if PB_ED_SHORT
	// 8F:C019 reads the credit count and only >= PB_ED_SHORT_MIN
	// reaches the nine stages. Below it, 8F:C0BD reads $0B06: set, the
	// arm plays stages 0 and 1 first (loc_0FC0F6) and joins the short
	// form's tail at loc_0FC111; clear, it is the blank short form from
	// the start.
	ed.mid_form = pw_credits < PB_ED_SHORT_MIN && pw_had_credits;
	ed.short_form = pw_credits < PB_ED_SHORT_MIN && !pw_had_credits;
#endif
	in_ending = 1;
}

#if defined(LP_EDMID) || defined(LP_EDLONG)
static int ed_mid_hold;
#endif

// sub_0FC155, every frame of the nine stages and of the third form (8F:C091,
// 8F:C0FA; the blank short form does not call it). $04D2 counts up within
// the stage $04D4 (8F:D4F7 ends stage 1 at $780), and these are four separate
// cues. The loop $19 is under the music on slot 9, which the synth's one
// sequencer cannot layer (docs/assets.md).
static void EdAudioCues(void)
{
	if (ed.stage == 0) {
		if (ed.tick == 0x1C7)
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_COMPRESS);
	} else if (ed.stage == ED_S1_STAGE) {
		if (ed.tick == 0x186) {
			LP_SoundCmd(PB_SND_CLASS_VOL_SFX, 1, 0xA0);
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_ENDING_LOOP);
		} else if (ed.tick == 0x438) {
			LP_SoundCmd(PB_SND_CLASS_VOL_SFX, 0x3C, 0);
		} else if (ed.tick == 0x4B0) {
			LP_SoundCmd(0, PB_SLOT_SFX, 0);
			LP_SoundCmd(PB_SND_CLASS_VOL_SFX, 1, 0xFF);
			LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_ENDING);
		}
	}
}

// A stage's end frame. Every stage of the original runs one more frame
// than its length: at tick == length its routine calls only an end
// routine, zeroes $04D2 and steps $04D4, skipping the frame's own steps
// (stage 0 at 8F:D8FD, 1 at D4F7, the pages at C68D, 3 at CDDC, 6 at
// E031, 8 at E3C4). The roll still steps first from stage 2 on (the
// dispatcher calls sub_0FC52F ahead of the stage, 8F:C038), and $0334
// counts the frame like any other.
//   stage 0: sub_0FD725 clears the field and rewinds $0366 -- blank.
//   stage 1: sub_0FD11A parks the OAM and clears the maps -- blank
//            (the scene has faded out by then).
//   pages:   sub_0FC681 is an RTS -- the page holds, no fade step.
//   3 and 6: sub_0FCA1B / sub_0FDD55 drop the window and its HDMA;
//            the original shows no unclipped frame there
//            (fx106_ending.lua's captures go straight from the scene
//            to the dark page), so the port shows the page's dark.
//   8:       sub_0FE1E5 clears a shadow; the picture holds and the
//            ending is over.
// Returns what EdFrame does.
static int EdStageEnd(void)
{
	int blank = 1;

	if (ed.stage == 0) {
		ed.scroll = 0;
		EdS0Leave();
	} else if (ed.stage == ED_S1_STAGE) {
		EdStage1Leave();
	} else if (EdPageOf(ed.stage) >= 0) {
		blank = 0;
	}
	if (ed.stage != ED_S8_STAGE) {
		if (blank)
			EdBlank();
		LP_FbClear();
		if (ed.stage >= PB_ED_ROLL_STAGE)
			EdRollShow();
	}
	++ed.div;
	ed.tick = 0;
#if PB_ED_SHORT
	if (ed.mid_form && ed.stage + 1 == PB_ED_MID_STAGES) {
		// loc_0FC108: past stage 1 the third form falls into the
		// short form's tail -- the roll, then the message -- which
		// is EdShortFrame from its own phase 1.
		ed.stage = 1;
		ed.short_form = 1;
		return 0;
	}
#endif
	if (++ed.stage >= PB_ED_NSTAGE) {
		EdRollHide();
		in_ending = 0;
		return 1;
	}
	return 0;
}

// One frame of the scene; returns nonzero when it is over.
static int EdFrame(void)
{
	int page;

#if defined(LP_EDMID) || defined(LP_EDLONG)
	if (ed_mid_hold)
		return 0;
#endif

#if PB_ED_SHORT
	if (ed.short_form)
		return EdShortFrame();
#endif
	page = EdPageOf(ed.stage);
	EdAudioCues();

	if (ed.stage >= PB_ED_ROLL_STAGE)
		EdRollStep();
	if (ed.tick == pb_ed_stage_len[ed.stage])
		return EdStageEnd();
	if (ed.stage == ED_S1_STAGE) {
		// 8F:D60F, still the same $0366: stepped at the end of the
		// frame and handed to BG3 by the NMI after it (85:83C4), so
		// the starfield shows it stepped -- the step comes first.
		++ed.scroll;
		if (ed.tick == 0) {
			EdStage1Build();
			LP_FbClear();
			memset(ed1_line, 0, sizeof ed1_line);
			EdS1Script();
		} else {
			EdStage1Frame();
		}
	} else if (ed.stage == 0) {
		if (ed.tick == 0) {
			EdStage0Build();
			// 8F:D8EC: the load frame steps $0366 too, before the
			// NMI shows it (see EdStage0Frame).
			ed.scroll += PB_ED0_SCROLL;
			LP_Bg1Scroll(0, (uint16_t) ((ed.scroll + 1) & 255u));
			LP_FbClear();
		} else {
			EdStage0Frame();
		}
	} else if (ed.stage == ED_S3_STAGE) {
		if (ed.tick == 0) {
			EdStage3Build();
			LP_FbClear();
		} else {
			EdStage3Frame();
		}
	} else if (ed.stage == ED_S6_STAGE) {
		if (ed.tick == 0) {
			EdStage6Build();
			LP_FbClear();
		} else {
			EdStage6Frame();
		}
	} else if (ed.stage == ED_S8_STAGE) {
		if (ed.tick == 0)
			EdStage8Build();
		if (ed.tick < 2)
			LP_FbClear();
		else
			EdStage8Frame();
	} else {
		if (page >= 0) {
			if (ed.tick == 0)
				EdBuildPage((unsigned) page);
			else if (ed.tick < PB_ED_PAGE_FADE)
				EdPageFade((unsigned) page, 1);
			else if (ed.tick >= PB_ED_PAGE_DARK)
				EdPageFade((unsigned) page, 0);
		}
		LP_FbClear();
		PROF_ADD(PF_CLEAR);
	}
	// PROFILE (pass 48): the stage's own drawing in `D`, the credit
	// roll's text in `X` (since pass 49 only its scroll and map rows).
	PROF_ADD(PF_FIELD);
	if (ed.stage >= PB_ED_ROLL_STAGE)
		EdRollShow();
	PROF_ADD(PF_X1);
	++ed.div;

#ifdef LP_EDMID
	// SCENE=edmid FROM=n: hold the chest scene at its frame n, so a
	// capture of it is the same picture however long the emulator
	// took to get there. A held frame is not stepped again: the
	// bitmap keeps what this one drew, the OAM what it staged.
	if (LP_EDMID_FROM && ed.stage == ED_S1_STAGE
	    && ed.tick + 1 == (unsigned) LP_EDMID_FROM)
		ed_mid_hold = 1;
#elif defined(LP_EDLONG)
	// SCENE=edlong FROM=n: the same for any stage, by the ending's own
	// frame count -- n frames drawn, the nth held.
	if (LP_EDLONG_FROM && ed.div == (unsigned) LP_EDLONG_FROM)
		ed_mid_hold = 1;
#endif

	++ed.tick;
	return 0;
}

// ---------------------------------------------------------------------
// The versus ending (sub_0FBBF9): one scene of PB_VE_LEN frames, played
// once every opponent has been beaten. Far less work than the 1P ending
// because it reuses that ending's credit roll wholesale -- the same
// script over the same font and the same three palette rows (both load
// them from $8D:F30B) -- so EdRollStep and EdRollShow do the text.
//
// What is its own: a starfield on BG2 drifting down a pixel every
// fourth frame, a landscape on BG1 rising from PB_VE_BG1_Y0 to 0 a
// pixel every eighth frame once the scene reaches PB_VE_LAND_FIRST, a
// palette swap, and THE END. Two HDMA channels shape it (docs/vs.md):
// channel 6's window keeps BG1 and BG2 inside one band of scanlines,
// and channel 7 rewrites palette entry 0 per band into the blue the
// stars sit on. BG3 is left out of the window ($2124 = 0), which is why
// the roll runs over the black above and below the band.
//
// The original hands over to a RESULTS screen (sub_0FF331) that the
// port has after neither ending, so this returns to the title as the 1P
// one does.
#define VE_BG_PAL 0x20           // CGRAM 32..47, the scene's own row
#define VE_GRAD_PAL 0x30         // one entry per distinct backdrop blue

static int in_vsend;

static struct {
	unsigned tick;                   // $04D2
	int bg1;                         // $0362, the landscape's rise
	unsigned sky;                    // -$0364, the starfield's drift
	unsigned exit;                   // 1-based step into the last fade
	int band_y0, band_h;             // the window's one open band
	unsigned ngrad_pal;
	uint8_t grad_pal[PB_VE_NGRAD];   // which entry each band draws in
} ve;

// The window's open band: the entries whose left < right. The closed
// ones are degenerate (left 254 > right 253), which with window 1
// inverted is what hides BG1 and BG2 outside the band.
static void VeBand(void)
{
	unsigned i;
	int y = 0;

	ve.band_y0 = 0;
	ve.band_h = 0;
	for (i = 0; i < PB_VE_NWINDOW; ++i) {
		if (pb_ve_window[i].left < pb_ve_window[i].right) {
			if (!ve.band_h)
				ve.band_y0 = y;
			ve.band_h += pb_ve_window[i].rows;
		}
		y += pb_ve_window[i].rows;
	}
	if (ve.band_y0 + ve.band_h > LP_FB_H)
		ve.band_h = LP_FB_H - ve.band_y0;
}

// Channel 7's gradient as a backdrop image. Only eleven of the eighteen
// bands are a distinct colour, so they share palette entries and the
// closing fade can step each colour once rather than once a band. Past
// the table's 193 lines the HDMA has run out and the last colour holds.
static void VeGrad(void)
{
	uint16_t col[PB_VE_NGRAD];
	unsigned i, k;
	int y = 0;

	ve.ngrad_pal = 0;
	for (i = 0; i < PB_VE_NGRAD; ++i) {
		for (k = 0; k < ve.ngrad_pal; ++k)
			if (col[k] == pb_ve_grad[i].colour)
				break;
		if (k == ve.ngrad_pal) {
			col[k] = pb_ve_grad[i].colour;
			++ve.ngrad_pal;
		}
		ve.grad_pal[i] = (uint8_t) k;
	}
	for (k = 0; k < ve.ngrad_pal; ++k)
		LP_PalSet(VE_GRAD_PAL + k, col[k]);
	for (i = 0; i < PB_VE_NGRAD && y < LP_FB_H; ++i) {
		int h = pb_ve_grad[i].rows;

		if (y + h > LP_FB_H)
			h = LP_FB_H - y;
		memset(backdrop_img + (unsigned) y * LP_FB_W,
		       (uint8_t) (VE_GRAD_PAL + ve.grad_pal[i]),
		       (size_t) h * LP_FB_W);
		y += h;
	}
	if (y < LP_FB_H)
		memset(backdrop_img + (unsigned) y * LP_FB_W,
		       (uint8_t) (VE_GRAD_PAL
		                  + ve.grad_pal[PB_VE_NGRAD - 1]),
		       (size_t) (LP_FB_H - y) * LP_FB_W);
	LP_FbBackdrop(backdrop_img);
}

// Both layers draw into the band and are clipped to it by handing
// BakeCellTo the band as its whole buffer.
static void VeCell(uint16_t v, int x, int y)
{
	if (v == 0xFFFF)
		return;
	BakeCellTo(LP_Fb() + (unsigned) ve.band_y0 * LP_FB_W, LP_FB_W,
	           ve.band_h, pb_ve_cells[v & 0x3FF], x, y - ve.band_y0,
	           VE_BG_PAL, (v >> 14) & 1, (v >> 15) & 1, 0);
}

// BG2. The NMI writer sets BG2 VOFS from $0364 minus one and screen
// line y shows BG line y + VOFS + 1, so map line L lands on y - $0364
// (docs/disasm.md); $0364 only ever decrements here, so the drift is
// added. The map is 32x32 cells and wraps at the hardware's 256px seam.
static void VeStars(void)
{
	unsigned r, c;

	for (r = 0; r < 32; ++r) {
		int y = (int) ((r * 8u + ve.sky) & 255u);

		for (c = 0; c < 32; ++c)
			VeCell(pb_ve_sky[r][c], (int) c * 8, y);
	}
}

// BG1, the same rule over $0362. At PB_VE_BG1_Y0 the map sits below the
// band and nothing of it shows, which is why it needs no gate of its
// own before PB_VE_LAND_FIRST.
static void VeLand(void)
{
	unsigned r, c;

	for (r = 0; r < 7; ++r) {
		int y = (int) ((PB_VE_LAND_ROW + r) * 8u) - ve.bg1;

		for (c = 0; c < 24; ++c)
			VeCell(pb_ve_land[r][c],
			       (int) ((PB_VE_LAND_COL + c) * 8u), y);
	}
}

// 8F:BD96 rewinds $0366 and writes the string to the BG3 shadow at
// 0x05A8 through sub_0F8337, which ORs $09FA into every map word --
// $3C00 (8F:818B), so palette 7, the last of the roll's three rows.
// BG3 takes no VOFS bias, so its row sits a line above where the map
// puts it, exactly as the roll's own lines do.
static void VeTheEnd(void)
{
	const char *s = PB_VE_END_TEXT;
	int x = PB_VE_END_X;

	for (; *s; ++s, x += 8)
		LP_FbSprite(&pb_ed_font[(unsigned char) *s - 0x20], 0, x,
		            PB_VE_END_ROW * 8 - 1, ED_TEXT_PAL + 8, 0);
}

// sub_0F8410 over CGRAM 0..0xFF: one step per channel per frame.
static void VeFadeStep(unsigned base, unsigned n)
{
	unsigned i;

	for (i = 0; i < n; ++i) {
		uint16_t c = LP_PalGet(base + i);
		unsigned ch[3], k;

		ch[0] = (c >> 10) & 31; ch[1] = (c >> 5) & 31; ch[2] = c & 31;
		for (k = 0; k < 3; ++k)
			if (ch[k])
				--ch[k];
		LP_PalSet(base + i, (uint16_t) RGB555(ch[0], ch[1], ch[2]));
	}
}

// loc_0FBB6D walks the gradient's copy at $0449 and takes one step of
// blue off every entry: SBC #$0400 on the whole SNES word, and if that
// borrows -- a band already out of blue -- the entry is zeroed outright
// rather than wrapping. Blue is the low five bits of a Loopy word, so
// the step is one, not $0400.
static void VeGradFade(void)
{
	unsigned k;

	for (k = 0; k < ve.ngrad_pal; ++k) {
		uint16_t c = LP_PalGet(VE_GRAD_PAL + k);
		unsigned b = c & 31u;

		LP_PalSet(VE_GRAD_PAL + k,
		          (uint16_t) (b ? (c & ~31u) | (b - 1) : 0));
	}
}

static void VeBuild(void)
{
	unsigned i;

	memset(&ve, 0, sizeof ve);
	ve.bg1 = PB_VE_BG1_Y0;           // $0362 at 8F:BCA7
	VeBand();
	for (i = 0; i < 16; ++i)
		LP_PalSet(VE_BG_PAL + i, pb_ve_pal[0][i]);
	VeGrad();
	EdRollBuild();
	in_vsend = 1;
}

// Everything the scene's clock moves, with nothing drawn -- so the
// SCENE=vsend hook can skip to a frame deep in it without paying for
// the thousands of frames of starfield on the way.
#ifdef LP_VSEND
// Set once SCENE=vsend has skipped to its frame: the clock then holds
// there, so a capture sees that frame however long the emulator takes
// to boot. Without it a long wait runs the scene out to PB_VE_LEN and
// into the closing fade, which empties the gradient first -- ten steps
// of blue is all it has -- and looks like a scene that lost its sky.
static int ve_hold;
#endif

static void VeStep(void)
{
	// 8F:BD4B: the starfield drifts a pixel every fourth frame.
	if ((ve.tick & 3) == 0)
		++ve.sky;
	// 8F:BD56: and from PB_VE_LAND_FIRST the landscape rises a pixel
	// every eighth, stopping when $0362 reaches zero.
	if (ve.tick >= PB_VE_LAND_FIRST && ve.bg1 && (ve.tick & 7) == 0)
		++ve.bg1;
	if (ve.tick == PB_VE_PAL_SWAP) {
		unsigned i;

		for (i = 0; i < 16; ++i)
			LP_PalSet(VE_BG_PAL + i, pb_ve_pal[1][i]);
	}
	if (++ve.tick >= PB_VE_LEN)
		ve.exit = 1;
}

// One frame of the scene; returns nonzero when it is over.
static int VeFrame(void)
{
#ifdef LP_VSEND
	const int advance = !ve_hold;
#else
	const int advance = 1;
#endif

	if (ve.exit) {
		if (((ve.exit - 1) % PB_VE_EXIT_HOLD) == 0) {
			VeGradFade();
			VeFadeStep(VE_BG_PAL, 16);
			VeFadeStep(ED_TEXT_PAL, 12);
		}
		LP_FbClear();
		VeStars();
		VeLand();
		VeTheEnd();
		if (++ve.exit > PB_VE_EXIT_STEPS * PB_VE_EXIT_HOLD) {
			in_vsend = 0;
			return 1;
		}
		return 0;
	}

	LP_FbClear();
	VeStars();
	VeLand();
	if (ve.tick >= PB_VE_ROLL_FIRST && ve.tick < PB_VE_THE_END) {
		if (advance)
			EdRollStep();    // 8F:BD3B, the roll's own window
		EdRollShow();
	} else if (ve.tick >= PB_VE_THE_END) {
		EdRollHide();
		VeTheEnd();
	}
	if (advance) {
		// The roll's quarter-speed gate rides on $0334, which
		// bank $85 steps once a frame (85:8926) and sub_0FC42E
		// reads (8F:C439). Leave it alone and the credits
		// scroll four times too fast.
		++ed.div;
		VeStep();
	}
	return 0;
}

// ---------------------------------------------------------------------
// The RESULTS screen (sub_0FF281), which follows both endings.
//
// It is the mode menu's own furniture -- the same checkerboard, the same
// glyphs, the same 2bpp text rows -- with one page of sixteen blocks
// scrolled up past the screen on $0366 and eight numbers written into it
// as the scroll reaches them (docs/vs.md).
//
// The original writes each block into a 32-row BG3 map just as it comes
// into view, which is how a 34-row page fits in it. Every block's map
// row and its own trigger agree that it is written when its top would
// sit at screen y 223, so the port drops the map and puts each item at
//
//     y = at - scroll + 223
//
// which is the same picture with no wrap to get wrong.
#define RS_ENTER 223             // where a block is written, every time

static int in_results;
#ifdef LP_RESULTS
// SCENE=results holds the scroll it started at, for the same reason
// SCENE=vsend holds its frame: otherwise the screen has scrolled by
// however long the emulator took to boot before anything is captured.
static int rs_hold;
#endif

static struct {
	int scroll;              // $0366
	unsigned half;           // $04D6
	unsigned hold;           // $04D8
	unsigned blink;          // $04DA
	unsigned first;          // the entry frame, which reads no input
	int mapped;              // the scroll the BG0 page is written to
	uint32_t val[PB_RS_NNUM][3];
} rs;

// The page on BG0 (docs/perf.md pass 54), as the original has it on BG3.
// It was drawn into the bitmap a glyph at a time, every visible cell
// every frame, so the screen slowed the more text it had up. Now each
// block and number is written into a 32-row map when the scroll reaches
// its `at`, as the original writes it, and the layer's scroll register
// moves the lot; BG0 sits over the bitmap's checkerboard meanwhile.
//
// Every `at` is a multiple of eight and every cell is on the 8-pixel
// grid, so page y `at` is map row (at / 8) & 31 at a scroll of
// $0366 - RS_ENTER. Before the rows due at a scroll go in, the row that
// comes into view eight lines later is emptied: the map is 32 rows for
// a 97-row page, and that row last held what scrolled off the top.
//
// The glyphs go up straight from ROM into char window 2 (they are 4bpp
// cells already, colours 1..3); palslot 0 is the text's bank 5. A pair
// whose record is new uses the text's row 2 (MN_TEXT_PAL + 8), which a
// cell cannot reach from bank 5 with colours 1..3, so its cells use
// palslot 1, bank 7, where RS_RED_PAL keeps a copy of that row.
#define RS_CELL 512
#define RS_RED_PAL 0x70

static void RsMapCell(uint16_t v, int x, int y, unsigned pal)
{
	unsigned ch = v & 0x3FF;

	if (!ch || ch > PB_MN_NGLYPH || x < 0 || x >= LP_FB_W)
		return;
	LP_Bg0Cell((unsigned) x / 8u, ((unsigned) y >> 3) & 31u,
	           LP_BG_CELL(RS_CELL + ch - 1, pal == MN_TEXT_PAL ? 0 : 1,
	                      (v >> 14) & 1, (v >> 15) & 1));
}

static void RsRedMirror(void)
{
	unsigned i;

	for (i = 0; i < 4; ++i)
		LP_PalSet(RS_RED_PAL + i, LP_PalGet(MN_TEXT_PAL + 8 + i));
}

// Attribute word `i` of the nine at $053A: $2000 is palette row 0 and
// $2800 row 2, so a pair whose $0B5E bit is set comes out red. Index 8
// is the spare the headings share and is never marked.
static unsigned RsPal(unsigned i)
{
	return (i < 8 && (rec_new & (1u << (i / 2))))
	    ? MN_TEXT_PAL + 8 : MN_TEXT_PAL;
}

// A cell of the page at page coordinates: into the BG0 map.
static void RsCell(uint16_t v, int x, int y, unsigned pal)
{
	RsMapCell(v, x, y, pal);
}

// One digit is a map block PB_TL_DIG_W cells wide -- one in the
// US image, two in the Japanese one, whose glyphs are.
// It is the same table and the same routine the versus tally uses.
static void RsDigit(unsigned d, int x, int y, unsigned pal)
{
	unsigned k;

	for (k = 0; k < PB_TL_DIG_W * PB_TL_DIG_H; ++k)
		RsCell(pb_tl_digits[d][k],
		       x + (int) (k % PB_TL_DIG_W) * 8,
		       y + (int) (k / PB_TL_DIG_W) * 8, pal);
}

// How many leading digits sub_0F970A blanks out of a field of n.
static unsigned RsBlanks(uint32_t v, unsigned n)
{
	uint32_t p = 1;
	unsigned i, blank = 0;

	for (i = 1; i < n; ++i)
		p *= 10;
	while (blank + 1 < n && v < p) {
		++blank;
		p /= 10;
	}
	return blank;
}

// sub_0F970A draws `n` digits most significant first, stepping two cells
// each. With $B6 zero it blanks leading zeros but still steps over them,
// so the field keeps its width; `lead` is $B6 = -1, which draws them.
// The walking back of the destination belongs to the callers, because
// they do it once for a whole number and then place its second group
// relative to the walked-back start -- put the shift in here and an
// eight-digit score comes apart in the middle.
static void RsNumber(uint32_t v, unsigned n, int lead, int x, int y,
                     unsigned pal)
{
	uint32_t p = 1;
	unsigned i, blank = lead ? 0 : RsBlanks(v, n);

	for (i = 1; i < n; ++i)
		p *= 10;
	for (i = 0; i < blank; ++i)
		p /= 10;
	x += (int) blank * PB_TL_DIG_W * 8;
	for (i = blank; i < n; ++i, p /= 10) {
		RsDigit((unsigned) ((v / p) % 10u), x, y, pal);
		x += PB_TL_DIG_W * 8;
	}
}

// The five formats the item table's kind dispatches on (8F:F147, the
// table at $8F:EEF6: {at, dest, kind, value}). Re-read 2026-09-07 from
// the US listing after the console showed the VS lines' numbers over
// their words: every offset these routines add to the destination is
// in BYTES of the map, two a cell, and the first reading had taken
// them as cells -- so the second and third of the three two-digit
// numbers sat 4 and 8 cells early, a percentage's fraction 3 cells
// late, a score's low group 4 cells past its high one, and the
// centring walked back a cell per blank digit where the ROM walks a
// cell per blank PAIR. The digit writer sub_0F97A2 draws $B2 + 1
// digits from the destination, a cell each, blanking leading zeros
// unless $B6 is set.
static void RsDrawNum(unsigned i, int x, int y)
{
	const uint32_t *v = rs.val[i];
	unsigned pal = RsPal(i);

#if PB_ROM_JP
	// The JP's digits are two cells wide, so its drawers space and walk
	// back differently (sub_0FEEE5, sub_0FEF0D, sub_0FEFE2, sub_0FF029):
	// the walk is a cell per blank digit, and the offsets are in bytes.
	switch (pb_rs_nums[i].kind) {
	case 0:                          // 8F:EEF3..EF07: three digits
		if (v[0] < 100u)
			x -= 8;
		if (v[0] < 10u)
			x -= 8;
		RsNumber(v[0], 3, 0, x, y, pal);
		return;
	case 1: {                        // sub_0FEF0D: a score, two fours
		uint32_t hi = v[0] / 10000u, lo = v[0] % 10000u;

		if (hi) {
			if (hi < 1000u)
				x -= 8;
			if (hi < 100u)
				x -= 8;
			if (hi < 10u)
				x -= 8;
			RsNumber(hi, 4, 0, x, y, pal);
			RsNumber(lo, 4, 1, x + 64, y, pal);   // +$10, 8F:EF6B
		} else {
			x += 32;                      // +8, 8F:EF9A
			if (lo < 1000u)
				x -= 8;
			if (lo < 100u)
				x -= 8;
			if (lo < 10u)
				x -= 8;
			RsNumber(lo, 4, 0, x, y, pal);
		}
		return;
	}
	case 2:                          // 8F:F01B: +$0C each, three times
		RsNumber(v[0], 2, 0, x, y, pal);
		RsNumber(v[1], 2, 0, x + 48, y, pal);
		RsNumber(v[2], 2, 0, x + 96, y, pal);
		return;
	case 3:                          // 8F:F060: +$0E
		RsNumber(v[0], 3, 1, x, y, pal);
		RsNumber(v[1], 2, 1, x + 56, y, pal);
		return;
	default:
		break;
	}
#endif
	switch (pb_rs_nums[i].kind) {
	case 0:                          // 8F:EF8A: three digits
		// A cell back when the two high digits are blank.
		if (v[0] < 10u)
			x -= 8;
		RsNumber(v[0], 3, 0, x, y, pal);
		break;
	case 1: {                        // 8F:EFAE: a score, two fours
		// The high group: a cell back when its two high digits are
		// blank (8F:EFD5..EFF8), then the low group four cells past
		// that start (8 bytes, 8F:F00D), zeros kept -- joined. With
		// no high group (8F:F032) the low one starts two cells in,
		// walked back a cell if below 100 and another if zero,
		// leading zeros blank.
		uint32_t hi = v[0] / 10000u, lo = v[0] % 10000u;

		if (hi) {
			if (hi < 100u)
				x -= 8;
			RsNumber(hi, 4, 0, x, y, pal);
			RsNumber(lo, 4, 1, x + 32, y, pal);
		} else {
			x += 16;
			if (lo < 100u)
				x -= 8;
			if (lo == 0)
				x -= 8;
			RsNumber(lo, 4, 0, x, y, pal);
		}
		break;
	}
	case 2:                          // 8F:F087: three two-digit
		// Ten cells apart (0x14 bytes), the third two cells back.
		RsNumber(v[0], 2, 0, x, y, pal);
		RsNumber(v[1], 2, 0, x + 80, y, pal);
		RsNumber(v[2], 2, 0, x + 144, y, pal);
		break;
	case 3:                          // 8F:F0D9: a percentage
		// Three digits, then two four cells on (8 bytes): past the
		// point the words carry.
		RsNumber(v[0], 3, 1, x, y, pal);
		RsNumber(v[1], 2, 1, x + 32, y, pal);
		break;
	default:                         // 8F:F135: four digits
		RsNumber(v[0], 4, 0, x, y, pal);
		break;
	}
}

// sub_0F8626: win * 100 / total, then the remainder * 100 / total again,
// both truncating -- which together are floor(win * 10000 / total). The
// draws go in as they stand: 8F:F1E4 saves $0B50 to $04E6 before
// sub_0F856F converts it for display, and that count was never BCD --
// 80:FC69..FC72 raises $096C with a plain INC capped at $63, where the
// wins take SED/ADC (80:FC3C..FC56), and 85:BBE1 copies it raw.
static void RsPercent(uint32_t win, uint32_t loss, uint32_t draw,
                      uint32_t *out)
{
	uint32_t total = win + loss + draw;
	uint32_t pct = total ? win * 10000u / total : 0;

	out[0] = pct / 100u;
	out[1] = pct % 100u;
}

// What sub_0FF0F8 gathers out of the records at $0B40..$0B56.
static void RsValues(void)
{
	memset(rs.val, 0, sizeof rs.val);
	rs.val[0][0] = progress.best_round;          // ROUND
	rs.val[1][0] = progress.hi_score;            // SCORE
	rs.val[2][0] = vsrec[VSREC_CPU].win;         // vs the computer
	rs.val[2][1] = vsrec[VSREC_CPU].loss;
	rs.val[2][2] = vsrec[VSREC_CPU].draw;
	RsPercent(vsrec[VSREC_CPU].win, vsrec[VSREC_CPU].loss,
	          vsrec[VSREC_CPU].draw, rs.val[3]);
	rs.val[4][0] = vsrec[VSREC_2P].win;          // two humans
	rs.val[4][1] = vsrec[VSREC_2P].loss;
	rs.val[4][2] = vsrec[VSREC_2P].draw;
	RsPercent(vsrec[VSREC_2P].win, vsrec[VSREC_2P].loss,
	          vsrec[VSREC_2P].draw, rs.val[5]);
	rs.val[6][0] = chrec.bubbles;                // CHALLENGE: BUBBLE
	rs.val[7][0] = chrec.score;                  // and its score
}

// Where RESULTS was reached from. From the attract cycle (loc_008196)
// Start on it goes straight to the title (loc_0081A1) and the timeout
// to the intro (loc_008004). From a game it is always the intro: the
// continue screen's NO runs RESULTS itself (8F:B263) and then forces
// $B0 = 1 (8F:B267..B269), the game module returns through loc_00BA5D
// (80:BA4A..BA5D), and every arm of the main task's dispatch follows
// its game with JMP loc_008004 (80:8211, 8227, 8252, 8276) -- 1P,
// versus and CHALLENGE alike; the 1P ending's RESULTS (80:BA59) and
// the versus ending's (8F:E857, after the ending at 8F:E842) return the
// same way.
static int rs_from_game;

static void RsBg0Clear(void)
{
	unsigned r, c;

	for (r = 0; r < LP_BG_ROWS; ++r)
		for (c = 0; c < LP_BG_COLS; ++c)
			LP_Bg0Cell(c, r, 0);
}

static void RsBuild(int from_game)
{
	const unsigned half = PB_MN_NGLYPH / 2;

	rs_from_game = from_game;
	memset(&rs, 0, sizeof rs);
	rs.scroll = PB_RS_SCROLL0;
	rs.mapped = PB_RS_SCROLL0 - 1;
	rs.half = 1;                     // $04D6 = 1 at 8F:F290
	rs.hold = PB_RS_HOLD;
	rs.first = 1;
	RsValues();
	MenuBackdrop();
	RsRedMirror();
	// Two presents' blanks for the glyphs, long before the first block
	// comes due (8 frames in).
	LP_TileUploadLater(RS_CELL, pb_mn_glyphs, half);
	LP_TileUploadLater(RS_CELL + half, pb_mn_glyphs[half],
	                   PB_MN_NGLYPH - half);
	RsBg0Clear();
	LP_BgSubpal(0, MN_TEXT_PAL >> 4, RS_RED_PAL >> 4, 2, 3);
	LP_VideoBg0Over(1);
	in_results = 1;
}

// loc_0FF2FB, both ways out: the fade, then the new-record flags go
// (STZ $0B5E at 8F:F315, so they blink on this screen only) and the
// sound stops (8F:F318..F321). Then BG0 is emptied and put back under
// the bitmap and its banks.
static void RsLeave(void)
{
	ScreenFadeOut();
	rec_new = 0;
	LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);
	RsBg0Clear();
	LP_Bg0Scroll(0, 0);
	LP_BgSubpal(0, 0, 1, 2, 3);
	LP_VideoBg0Over(0);
	in_results = 0;
}

// Bring the map up to scroll `to`: at each multiple of eight, empty the
// row coming into view next and write what is due there.
static void RsMapTo(int to)
{
	while (rs.mapped < to) {
		int s = ++rs.mapped;
		unsigned i;
		int r, c;

		if (s & 7)
			continue;
		for (c = 0; c < LP_BG_COLS; ++c)
			LP_Bg0Cell((unsigned) c, ((unsigned) (s >> 3) + 1u) & 31u, 0);
		for (i = 0; i < PB_RS_NLINE; ++i) {
			if (pb_rs_lines[i].at != s)
				continue;
			for (r = 0; r < pb_rs_lines[i].h; ++r)
				for (c = 0; c < pb_rs_lines[i].w; ++c)
					RsCell(pb_rs_words[pb_rs_lines[i].off
					                   + r * pb_rs_lines[i].w + c],
					       (pb_rs_lines[i].col + c) * 8, s + r * 8,
					       RsPal(pb_rs_lines[i].attr));
		}
		for (i = 0; i < PB_RS_NNUM; ++i)
			if (pb_rs_nums[i].at == s)
				RsDrawNum(i, (int) (pb_rs_nums[i].dest % 0x40) / 2 * 8,
				          s);
	}
}

// One frame; returns nonzero when the screen is over.
static int RsFrame(unsigned edges, unsigned medges)
{
	unsigned i;

	// 8F:F3BB..F402: every 8 frames palette row 2, which only a record
	// set this session is drawn in, takes the next of two tables, so
	// that record blinks. MenuBackdrop puts the row back for the next
	// screen, as sub_0F999B does.
	if ((++rs.blink & 7u) == 0) {
		const uint16_t *pal = pb_rs_blink_pal[(rs.blink & 8u) ? 0 : 1];

		for (i = 0; i < 4; ++i)
			LP_PalSet(MN_TEXT_PAL + 8 + i, pal[i]);
		RsRedMirror();
	}
	LP_FbClear();
	// The page: page y `at` shows at at - scroll + RS_ENTER.
	RsMapTo(rs.scroll);
	LP_Bg0Scroll(0, (uint16_t) ((rs.scroll - RS_ENTER) & 255));

	// 8F:F2B7: Start/A/B leave early, as they do on the card screens --
	// and from the attract cycle that exit (loc_0081A1) goes straight
	// to the title, where the timeout (loc_008004) runs the intro
	// first. 2 here, 1 below. From a game the button still cuts the
	// screen short but the destination is the intro either way:
	// 8F:B267 overwrites what the screen returned (rs_from_game).
	// Either pad (8F:F36B ORs $010A in), and not on the first frame:
	// 8F:F365 enters the loop past its input test.
	edges |= LP_Pad2Edges();
	if (!rs.first
	    && ((edges & (GAMEPAD_BTN_START | GAMEPAD_BTN_A | GAMEPAD_BTN_B))
	        || (medges & MOUSE_BTN_LEFT))) {
		RsLeave();
		return rs_from_game ? 1 : 2;
	}
	rs.first = 0;
	// 8F:F2CC: past the end it holds, then goes.
	if (rs.scroll > PB_RS_END) {
		if (--rs.hold == 0) {
			RsLeave();
			return 1;
		}
#ifdef LP_RESULTS
	} else if (rs_hold) {
		/* held */
#endif
	} else if (rs.half) {
		// 8F:F2F4 sets $04D6 and 8F:F302 decrements it in the
		// same frame, so it is zero from the second frame on and
		// the scroll takes a pixel EVERY frame -- the initial 1
		// costs the first frame and nothing after it.
		rs.half = 0;
	} else {
		++rs.scroll;
	}
	return 0;
}

// ---------------------------------------------------------------------
// Attract demos: input replays from the ROM (docs/disasm.md "Attract").
// The title times out after 600 frames ($04DE = #$0258); each attract
// pass plays demo 1 (its own field, pb_level_demo, until the round
// resolves) and then one rotation demo, by $0A6C & 3 (80:8063..8082):
// the VERSUS demo (round 1, a script a player, 1200 frames), then
// rounds 19/17/12 (900 frames). Reset clears $0A6C (85:8028..8041), so
// the first pass after power-on plays the versus one.
// Only Start leaves a demo early ($0A72 checks the Start bit alone).
#define AT_TITLE_TIMEOUT 600
#define AT_ROTATION_LIMIT 900
#define AT_VS_LIMIT 1200     // $0A70 = #$04B0 (80:80B5)

static int in_attract;
static unsigned at_phase;     // 0 = demo 1, 1 = rotation demo
static unsigned at_rot;       // $0A6C, the rotation's count
static unsigned at_script;    // pb_demos index (P1's in the versus demo)
static unsigned at_time;

// One replaying player. 8C:818C runs once a player a frame, on $0822,
// each with its own count $0A88,X, script pointer $0A94,X and last pad
// $0A90,X (85:EACF..EADE clears both sets).
static struct {
	unsigned script, pair, left;
	uint16_t held, prev;
} at_pl[2];

static void HtFrame(uint16_t rise);

static void AttractPlayer(unsigned who, unsigned script)
{
	at_pl[who].script = script;
	at_pl[who].pair = 0;
	// Demo 1 has a 60-frame neutral lead-in ($0A7E, 85:EA77). The others
	// do not: $0A88 starts at 0 (85:EACF), so 8C:81A1 loads the first
	// pair on the first call.
	at_pl[who].left = script ? 0 : 60;
	at_pl[who].held = 0;
	at_pl[who].prev = 0;
}

static void AttractStart(unsigned script)
{
	at_script = script;
	AttractPlayer(0, script);
	at_time = 0;
	in_attract = 1;
}

// One frame of one player's replay: the PB_IN_* word for the game core.
static unsigned AttractInput(unsigned who)
{
	unsigned in = 0;
	uint16_t rise;
	unsigned sc = at_pl[who].script;
	uint16_t held;

	if (at_pl[who].left == 0) {
		if (at_pl[who].pair < pb_demos[sc].n) {
			unsigned k = pb_demos[sc].off + at_pl[who].pair;

			at_pl[who].left = pb_demo_pairs[k].dur;
			at_pl[who].held = pb_demo_pairs[k].pad;
			++at_pl[who].pair;
		} else {
			at_pl[who].left = 0xFFFF;   // script done: input holds
		}
	}
	if (at_pl[who].left != 0xFFFF)
		--at_pl[who].left;

	held = at_pl[who].held;
	rise = (uint16_t) (held & ~at_pl[who].prev);
	at_pl[who].prev = held;
	if (ht_on && who == 0)
		HtFrame(rise);
	if (held & 0x0200)
		in |= PB_IN_LEFT;
	if (held & 0x0100)
		in |= PB_IN_RIGHT;
	if (held & 0x0800)
		in |= PB_IN_AIM_IN;    // up: toward straight-up
	if (held & 0x0400)
		in |= PB_IN_AIM_OUT;   // down: away from it
	if (rise & 0x8080)
		in |= PB_IN_FIRE;
	if (rise & 0x0020)
		in |= PB_IN_FINE_L;
	if (rise & 0x0010)
		in |= PB_IN_FINE_R;
	return in;
}

// ---------------------------------------------------------------------
// In-play BG2 panels (ROUND / FINAL ROUND cards, ROUND CLEAR banner,
// big digits), straight from the ROM blocks (pb_cards.h). Words carry
// char rel + flip bits; palette row 7 = the HUD row.
// The boss round's cards (pass 42) are composited into its playfield
// cache like 1P's, but they have to stay over the boss and every other
// sprite, as the port has always drawn them -- and as the original layers
// them: the cards are BG2 map words with the priority bit (sub_00F15A's
// bias $3C6F) and the boss's OAM records all carry priority 0
// ($85:F397, sub_05F074 adds none while $0AAC is above 0), which mode 4
// puts behind BG2's high tiles. Every panel cell is opaque (colour 0
// takes the backdrop index, below), so the cells the cache drew are
// recorded here and copied back from the cache over the frame at the end
// (BossCardOver): byte for byte the card drawn last, at a row copy a cell
// row instead of a hundred-odd cells composited.
// The bonus card is the longest list: its rows plus two runs a digit for
// up to three seconds digits and five bonus digits, some 24.
#define CARD_RUNS 40
typedef struct { int16_t x, y, w; } card_run_t;
static card_run_t card_run[CARD_RUNS];
static unsigned card_nrun;
static int card_rec, card_rec_full;

static void CardRecord(int x, int y)
{
	card_run_t *last = card_nrun ? &card_run[card_nrun - 1] : NULL;

	if (last && last->y == y && last->x + last->w == x) {
		last->w = (int16_t) (last->w + 8);
		return;
	}
	if (card_nrun == CARD_RUNS) {
		card_rec_full = 1;
		return;
	}
	card_run[card_nrun].x = (int16_t) x;
	card_run[card_nrun].y = (int16_t) y;
	card_run[card_nrun].w = 8;
	++card_nrun;
}

// Measuring instead of drawing (pass 44): ScenePatch learns the box a card
// covers by running its draw with this on (CardBox).
static int card_meas, card_mx0, card_my0, card_mx1, card_my1;

static void DrawPanelCell(uint16_t v, int x, int y)
{
	unsigned rel = v & 0x3FF;

	if (rel >= PB_CD_NCELLS)
		return;
	if (card_meas) {
		if (card_mx0 > card_mx1) {
			card_mx0 = x;
			card_my0 = y;
			card_mx1 = x + 8;
			card_my1 = y + 8;
		} else {
			if (x < card_mx0)
				card_mx0 = x;
			if (y < card_my0)
				card_my0 = y;
			if (x + 8 > card_mx1)
				card_mx1 = x + 8;
			if (y + 8 > card_my1)
				card_my1 = y + 8;
		}
		return;
	}
	if (card_rec)
		CardRecord(x, y);
	// A panel word replaces the backdrop's word on their one layer, so
	// its colour 0 shows CGRAM 0 and not the art, as the HOW TO PLAY
	// panel's does (HtWord). fx104_replay.lua showed it in a card's corners.
	BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, pb_cd_cells[rel], x, y,
	           CARD_PAL_BASE,
	           (v >> 14) & 1, (v >> 15) & 1, BD_PAL_BASE);
}

// Panels are map content on the same layer as the backdrop, so a panel
// row lands on screen line row * 8 - 1 (see BackdropBuild). Measured:
// the SNES puts the clear card's body at y 71..126 and the ROUND CLEAR
// banner at y 87..118, both a line above their own row grid.
#define PANEL_Y(row) ((int) (row) * 8 - 1)

static void DrawPanel(unsigned id, int row, int col)
{
	int r, c;

	for (r = 0; r < pb_cd_geom[id].rows; ++r)
		for (c = 0; c < pb_cd_geom[id].w; ++c)
			DrawPanelCell(pb_cd_words[pb_cd_geom[id].off
			                          + r * pb_cd_geom[id].w + c],
			              (col + c) * 8, PANEL_Y(row + r));
}

// sub_00F214: one big digit, 2x2 cells from the strip at the geometry
// table's own digit pointer, at a byte offset into the BG2 panel
// shadow (0x40 bytes = 32 cells a row, one word a cell).
static void DrawPanelDigit(unsigned d, unsigned off)
{
	int row = (int) (off / PB_CD_SHADOW_PITCH);
	int col = (int) (off % PB_CD_SHADOW_PITCH) / 2;

	DrawPanelCell(pb_cd_words[PB_CD_DIGIT_BASE + d * 2],
	              col * 8, PANEL_Y(row));
	DrawPanelCell(pb_cd_words[PB_CD_DIGIT_BASE + d * 2 + 1],
	              (col + 1) * 8, PANEL_Y(row));
	DrawPanelCell(pb_cd_words[PB_CD_DIGIT_BASE + 0x14 + d * 2],
	              col * 8, PANEL_Y(row + 1));
	DrawPanelCell(pb_cd_words[PB_CD_DIGIT_BASE + 0x14 + d * 2 + 1],
	              (col + 1) * 8, PANEL_Y(row + 1));
}

// sub_00F1E6: n digits of `value`, least significant first, walking
// left from the rightmost pair -- so `off` names the leftmost digit and
// the field grows to the right of it, two cells a digit.
static void DrawPanelDigits(unsigned value, unsigned n, unsigned off)
{
	unsigned i;

	off += 4 * (n - 1);
	for (i = 0; i < n; ++i) {
		DrawPanelDigit(value % 10, off);
		value /= 10;
		off -= 4;
	}
}

// The round number on the ROUND card: the original draws the BCD
// digits at the card's shadow byte + 0x10A + (1-n)*2
// (sub_00EFF5/F1E6) -- 0x254 for the 1P card, 0x244 and 0x264 for
// the versus pair (80:EFCC, 80:EFD6, 80:EFDF).
static void DrawPanelNumberAt(unsigned value, unsigned shadow)
{
	unsigned n = value >= 100 ? 3 : value >= 10 ? 2 : 1;

	DrawPanelDigits(value, n, shadow + 0x10A + (1 - n) * 2);
}

static void DrawPanelNumber(unsigned value)
{
	DrawPanelNumberAt(value, 0x254);
}

// The clear card's SEC/PTS panel (sub_00F096). The seconds pick the
// card variant (ids 3-5 by digit count) and sit in a field centred on
// 0x298 that widens both ways; the bonus picks the bottom row variant
// (ids 8-10, five digits down to three) redrawn over the card's own
// last three rows, and its digits hang off 0x354 -- with the
// ten-thousands digit alone at 0x350 when there are five.
static void DrawBonusCard(unsigned seconds, uint32_t bonus)
{
	unsigned sd = seconds >= 100 ? 3 : seconds >= 10 ? 2 : 1;
	unsigned bd = bonus >= 10000 ? 5 : bonus >= 1000 ? 4 : 3;

	DrawPanel(PB_CD_SEC_PANEL + sd - 1,
	          PB_CD_SEC_SHADOW / PB_CD_SHADOW_PITCH,
	          (PB_CD_SEC_SHADOW % PB_CD_SHADOW_PITCH) / 2);
	DrawPanelDigits(seconds, sd, PB_CD_SEC_DIGITS - 2 * (sd - 1));

	DrawPanel(PB_CD_PTS_PANEL + 5 - bd,
	          PB_CD_PTS_SHADOW / PB_CD_SHADOW_PITCH,
	          (PB_CD_PTS_SHADOW % PB_CD_SHADOW_PITCH) / 2);
	if (bd == 5) {
		DrawPanelDigit((unsigned) (bonus / 10000u), PB_CD_PTS_TENK);
		DrawPanelDigits((unsigned) (bonus % 10000u), 4,
		                PB_CD_PTS_DIGITS);
	} else {
		DrawPanelDigits((unsigned) bonus, bd,
		                PB_CD_PTS_DIGITS - 2 * (bd - 3));
	}
}

// The rotating launcher pointer (sub_00AC60): frame index =
// (aim ^ 0x7F) & 0x7F over the pre-rendered rotation sheet; indices
// past 63 mirror via h-flip. Drawn behind the static launcher base.
// The pointer's palette row, spread over a longword so a run of four
// raw offsets becomes four palette indices in one add: the offsets
// are 1..15 and the row base 0x50, so no lane carries.
#define ARROW_PAL (BALL_PAL_BASE + 4 * 16)
#define ARROW_PAL4 ((uint32_t) ARROW_PAL * 0x01010101u)

// One run of the pointer: head bytes to a longword boundary, then
// longwords with the row added, then the tail. The source is laid out
// so that it is aligned exactly as the destination (extract_pb.py).
LP_RAMFUNC static void ArrowRun(uint8_t *d, const uint8_t *s, unsigned n)
{
	while (n && ((unsigned long) d & 3ul)) {
		*d++ = (uint8_t) (*s++ + ARROW_PAL);
		--n;
	}
	while (n >= 4) {
		*(uint32_t *) (void *) d = *(const uint32_t *) (const void *) s
		                           + ARROW_PAL4;
		d += 4;
		s += 4;
		n -= 4;
	}
	while (n--)
		*d++ = (uint8_t) (*s++ + ARROW_PAL);
}

// The rotating pointer (pass 26): the eleven placed tiles of the aim
// index as the run lists the extractor made of them, so the draw
// touches the pointer's ~320 opaque pixels a longword at a time and
// nothing else. The cell path it replaces (RefArrow, kept for
// BLITTEST) blitted 704 cell pixels through BakeCellTo and read 1.0 ms
// a side on the console. Same pixels: BLITTEST compares the two over
// every aim index and every pf_dx.
LP_RAMFUNC static void DrawArrow(int aim)
{
	unsigned idx = ((unsigned) (64 + aim) ^ 0x7F) & 0x7F;
	const uint8_t *e = pb_arrow_runs + pb_arrow_run_off[idx];
	int x0 = (int) e[0] + pf_dx, y0 = e[1];
	unsigned nrun = (unsigned) e[4] | ((unsigned) e[5] << 8);
	const uint8_t *r = e + 8;
	const uint8_t *p = r + ((nrun * 3u + 3u) & ~3u);
	uint8_t *fb = LP_Fb();
	unsigned i;

	for (i = 0; i < nrun; ++i, r += 3) {
		// The same padding the extractor applied: to x mod 4.
		while (((unsigned) (p - pb_arrow_runs) & 3u) != (r[1] & 3u))
			++p;
		ArrowRun(fb + (unsigned) (y0 + r[0]) * LP_FB_W
		             + (unsigned) (x0 + r[1]), p, r[2]);
		p += r[2];
	}
	LP_FbTouch(x0, y0, e[2], e[3]);
}

#if defined(LP_BLITTEST) || (defined(LP_PROFILE) && LP_PROFT == 4)
// The pointer as it was drawn before pass 26: eleven cells through
// BakeCellTo, for the comparison.
static void RefArrow(int aim)
{
	unsigned idx = ((unsigned) (64 + aim) ^ 0x7F) & 0x7F;
	unsigned f = pb_arrow_frame[idx];
	int hf = idx >= 64;
	unsigned i;

	for (i = 0; i < 11; ++i)
		BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, pb_arrow_cells[f][i],
		           pb_arrow_pos[idx][i].x + pf_dx,
		           pb_arrow_pos[idx][i].y,
		           BALL_PAL_BASE + 4 * 16, hf, 0, 0);
}
#endif

#if defined(LP_PROFILE) && LP_PROFT == 4
// The pointer timed at boot, back to back, with the profiler's clock
// (pass 28): 2560 draws each of the run path at 1P's offset, the run
// path at versus P1's offset, and the cell path -- microseconds a
// draw -- and whether the fine clock moves between ticks at all.
static void ProfBenchArrow(void)
{
	int save = pf_dx, rnd, aim, k;
	uint32_t t0;

	for (k = 0; k < 3; ++k) {
		pf_dx = k == 1 ? -64 : 0;
		t0 = PROF_NOW();
		for (rnd = 0; rnd < 20; ++rnd)
			for (aim = -64; aim < 64; ++aim) {
				if (k == 2)
					RefArrow(aim);
				else
					DrawArrow(aim);
			}
		prof_bench[k] = PROF_US(PROF_NOW() - t0) / 2560u;
	}
	pf_dx = save;
	// 20 register adds and a counted branch (23 instructions), 1000 rounds, from RAM
	// (this function is not in .ramfunc; the loop is copied into the
	// run-sprite canvas and run there). One fine count is 8 CPU
	// cycles.
	{
		static const uint16_t loop_code[] = {
			0x7201, 0x7201, 0x7201, 0x7201, 0x7201, 0x7201, 0x7201,
			0x7201, 0x7201, 0x7201, 0x7201, 0x7201, 0x7201, 0x7201,
			0x7201, 0x7201, 0x7201, 0x7201, 0x7201, 0x7201, /* add #1,r2 x20 */
			0x71FF, 0x2118,                                  /* add #-1,r1; tst r1,r1 */
			0x8BE8,                                          /* bf -48 (SH-1: no dt) */
			0x000B, 0x0009                                   /* rts; nop */
		};
		void (*run)(void) = (void (*)(void)) (void *) rs_canvas;
		unsigned instr;

		memcpy(rs_canvas, loop_code, sizeof loop_code);
		// r1 = 100 rounds a call, ten calls.
		t0 = PROF_NOW();
		for (k = 0; k < 10; ++k)
			__asm__ __volatile__("mov #100, r1\n\tmov #0, r2\n\tjsr @%0\n\tnop"
			                     : : "r"(run) : "r1", "r2", "pr", "memory");
		instr = 10u * 100u * 23u;
		prof_cyc_per_instr = (unsigned) ((PROF_NOW() - t0) * 8u * 10u / instr);
	}
#ifdef LP_PROF_FINE
	for (k = 0; k < 64; ++k)
		if (PROF_NOW() % (LP_CLOCK_FINE_HZ / (1000u / LP_CLOCK_TICK_MS)))
			prof_fine_moves = 1;
#else
	prof_fine_moves = 9;
#endif
	LP_FbTouchAll();
}
#endif

// The original's aim tracer (80:9BC5): up to 32 steps of the shot
// velocity (8.8 fixed) from the pivot (0x7F00, 0xB400), an 8-phase
// outward march (v/8 per phase), dots only on the half of the trail
// matching the frame parity (temporal dither on hardware), and the
// tracer's own wall reflections at x=0x5500/0xA900. Dot = sprite-bank
// tile 1572, ball palette row 3 (OAM attr $3624).
//
// It stops where the shot would: 80:9BDA loads $C0 from $0882,Y --
// the trajectory walk's frame count times two (sub_009D98 stores
// record[1] * 4 there and the fire halves it, 80:A072), kept fresh
// every pad read (80:BFCE) -- takes the march phase off it (80:9C31..
// 9C3F) and, after each step, subtracts 8 and quits when it goes
// negative (80:9CC5..9CCD), or sooner when y falls below 0x2500
// (80:9CC0). So the dots reach the first bubble in the way and no
// further. The port ran the full 32 steps off the top of the screen
// until 2026-09-05 -- clipped, so invisible, but every band the
// column crossed was dirtied and blitted.
static void DrawAimGuide(const pb_grid_t *grid, int aim)
{
	int16_t vx, vy;
	int32_t x, y, sx, sy, reach;
	unsigned iter, phase, half;
	pb_pos_t land;

	PROF_SUB_BEGIN();
	pb_aim_vector(aim, &vx, &vy);
	// $0882: frames * 2, from the grid as it stands.
	reach = pb_shot_predict(grid, aim, &land) * 2;
	PROF_SUB(PS_TRACE);
	// Both come from the frame counter `$081C`, which the frame step
	// owns -- see game_frame.
	phase = (game_frame >> 2) & 7;
	half = (game_frame & 1) << 4;
	// The ROM tables are 8.8 unit vectors; the tracer steps by
	// table*16 (= v*4 in the port's 4.0-speed units, 16px) and
	// marches by table*2 (= v/2) per phase.
	sx = (int32_t) vx * 4;
	sy = (int32_t) vy * 4;
	x = 0x7F00 + ((int32_t) pf_dx << 8)
	    + (int32_t) phase * ((int32_t) vx >> 1);
	y = 0xB400 + (int32_t) phase * ((int32_t) vy >> 1);
	reach -= (int32_t) phase;
	for (iter = 1; iter <= 32; ++iter) {
		if ((iter & 0x10) == half)
			BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, pb_aim_cell,
			           (int) (x >> 8) - 1, (int) (y >> 8) - 1,
			           BALL_PAL_BASE + 3 * 16, 0, 0, 0);
		x += sx;
		if (x < 0x5500 + ((int32_t) pf_dx << 8)) {
			x = 0xAA00 + ((int32_t) pf_dx << 9) - x;
			sx = -sx;
		} else if (x >= 0xA900 + ((int32_t) pf_dx << 8)) {
			x = 0x15200 + ((int32_t) pf_dx << 9) - x;
			sx = -sx;
		}
		y += sy;
		// 80:9CC0..9CCD: the ceiling, then the reach.
		if (y < 0x2500)
			break;
		reach -= 8;
		if (reach < 0)
			break;
	}
	PROF_SUB(PS_TBAKE);
}

// One HURRY/countdown OAM piece: a 16x16 quad with 16x16-level
// flips, launcher palette row (OAM palette 5 in the original).
// Where the banner hangs: 1P's anchor, or a versus side's while it draws.
static int hy_ax = PB_HY_X, hy_ay = PB_HY_Y;
static unsigned hy_pal = BALL_PAL_BASE + 5 * 16;

static void DrawHurryPiece(unsigned dx, unsigned dy, unsigned quad,
                           unsigned hf, unsigned vf, unsigned hide)
{
	static const uint8_t qx[4] = { 0, 8, 0, 8 };
	static const uint8_t qy[4] = { 0, 0, 8, 8 };
	unsigned q;

	if (hide)
		return;
	for (q = 0; q < 4; ++q) {
		int ox = hf ? 8 - qx[q] : qx[q];
		int oy = vf ? 8 - qy[q] : qy[q];

		BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, pb_hy_cells[quad][q],
		           hy_ax + (int) dx + ox,
		           hy_ay + (int) dy + oy,
		           hy_pal, (int) hf, (int) vf, 0);
	}
}

// The PAUSE sprites (sub_00C4EB): four 16x16 quads, 16 apart, on the
// hurry banner's palette row, at 1P's anchor or the versus side's.
static void DrawPause(unsigned side)
{
	static const uint8_t qx[4] = { 0, 8, 0, 8 };
	static const uint8_t qy[4] = { 0, 0, 8, 8 };
	int x0 = in_vs ? pb_ps_vs_x[side] : PB_PS_X;
	unsigned i, q;

	for (i = 0; i < 4; ++i)
		for (q = 0; q < 4; ++q)
			BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, pb_ps_cells[i][q],
			           x0 + (int) i * 16 + qx[q], PB_PS_Y + qy[q],
			           BALL_PAL_BASE + 5 * 16, 0, 0, 0);
}

// A Loopy edge word as the SNES pad word the ring compares against
// (B $8000, Y $4000, Start $1000, Up $0800, Down $0400, Left $0200,
// Right $0100, A $0080, X $0040, L $0020, R $0010). C and D stand in
// for X and Y, as everywhere else in the port.
static uint16_t SnesPadWord(uint16_t edges)
{
	uint16_t w = 0;

	if (edges & GAMEPAD_BTN_B) w |= 0x8000;
	if (edges & GAMEPAD_BTN_D) w |= 0x4000;
	if (edges & GAMEPAD_BTN_START) w |= 0x1000;
	if (edges & GAMEPAD_BTN_UP) w |= 0x0800;
	if (edges & GAMEPAD_BTN_DOWN) w |= 0x0400;
	if (edges & GAMEPAD_BTN_LEFT) w |= 0x0200;
	if (edges & GAMEPAD_BTN_RIGHT) w |= 0x0100;
	if (edges & GAMEPAD_BTN_A) w |= 0x0080;
	if (edges & GAMEPAD_BTN_C) w |= 0x0040;
	if (edges & GAMEPAD_BTN_LTRIG) w |= 0x0020;
	if (edges & GAMEPAD_BTN_RTRIG) w |= 0x0010;
	return w;
}

// sub_0C8B37: an edge word, if any, into the next ring slot.
static void PauseRecord(uint16_t edges)
{
	uint16_t w = SnesPadWord(edges);

	if (w) {
		pause_ring[pause_ring_i] = w;
		pause_ring_i = (pause_ring_i + 1u) & 7u;
	}
}

// sub_0C8B82: the ring against a sequence, slot for slot from 0.
static int PauseSequence(const uint16_t *seq)
{
	unsigned i;

	for (i = 0; i < 8; ++i)
		if (pause_ring[i] != seq[i])
			return 0;
	return 1;
}

// The Start edge's toggle (80:BDFC..BE3E).
static void PauseToggle(void)
{
	// $8C:8B9B: B A L A B A R A toggles the aim tracer.
	static const uint16_t seq_tracer[8] = {
		0x8000, 0x0080, 0x0020, 0x0080, 0x8000, 0x0080, 0x0010, 0x0080
	};

	paused = !paused;
	if (paused) {
		// sub_00C218's pause arm, then sub_0C8B13 clears the ring.
		// 80:C226: (0, 2, $94) -- slot 2 with bit 7, the pause flag,
		// and sound $14 plays on that slot.
		LP_SoundCmd(0, PB_SLOT_PAUSE, PB_SND_PAUSE | 0x80);
		memset(pause_ring, 0, sizeof pause_ring);
		pause_ring_i = 0;
		return;
	}
	// $8C:8BAB: Up Left Down X Y B A (and an empty slot) -- in
	// CHALLENGE only (80:BE19), $0B00 flips and goes to $0ABC: the
	// computer takes the game, or hands it back.
	static const uint16_t seq_ch[8] = {
		0x0800, 0x0200, 0x0400, 0x0040, 0x4000, 0x8000, 0x0080, 0x0000
	};

	if (PauseSequence(seq_tracer))
		tracer_on = !tracer_on;
	else if (in_ch && PauseSequence(seq_ch)) {
		ch.cpu ^= 1;
		pb_ai_reset(&vs_ai[0]);
	}
	// 80:C253: (0, 2, $14), the resume.
	LP_SoundCmd(0, PB_SLOT_PAUSE, PB_SND_PAUSE);
}

// ---------------------------------------------------------------------
// The round's sounds (src/pb_sound_ids.h, docs/audio.md "The sites"),
// sent to the ring at the frame the original sends them.
enum { SND_WHO_1P, SND_WHO_VS, SND_WHO_VS_P2, SND_WHO_BOSS };

static uint8_t snd_last_intro[4];

#ifdef LP_REPLAY
// Nothing until the round's card is done, then the steps in turn, then nothing.
static uint16_t ReplayPad(void)
{
	if (!rp_on) {
		if (in_vs ? vs.p[PB_VS_P1].intro : in_boss ? boss.intro : game.intro)
			return 0;
		rp_on = 1;
		// The two free counters, set the same in fx104_replay.lua.
		game_frame = (unsigned) -1;   // 80:9BDF uses it, then counts
		rng = 0x1234;
	}
	if (rp_left == 0) {
		if (rp_step >= PB_REPLAY_STEPS)
			return 0;
		rp_left = pb_replay_steps[rp_step].frames;
		rp_held = pb_replay_steps[rp_step].pad;
		++rp_step;
	}
	--rp_left;
	return rp_held;
}
#endif

// 80:BB7C: the round's music by the mode word -- $80:C5CF[0/2/4/6].
static void MusicStart(void)
{
	LP_SoundCmd(0, PB_SLOT_MUSIC,
	            in_vs ? PB_SND_MUSIC_VS : in_boss ? PB_SND_MUSIC_BOSS
	            : in_ch ? PB_SND_MUSIC_CHALLENGE : PB_SND_MUSIC_1P);
}

static void RoundSoundsCommon(uint16_t events, uint8_t intro, uint8_t orb_code,
                              const pb_sweep_t *sw, unsigned who, int demo,
                              int versus)
{
	uint8_t *st_intro = &snd_last_intro[who];

	// 80:BBC2..BBEE: the card goes up as $098C passes $78, with sound
	// $0F; 80:BBF4..BC05: at zero, sound $10 -- neither in a demo
	// (80:BBDD, 80:BBF4). lua/out/snd_watch.log: $20, then $0F
	// 39 frames on, then $10 120 frames after that. $098C is one word,
	// not one a player, so in versus this is P1's call alone.
	if (who != SND_WHO_VS_P2) {
		if (intro == PB_ROUND_CARD && !demo)
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_ROUND_CARD);
		if (intro == 0 && *st_intro == 1 && !demo)
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_GO);
	}
	*st_intro = intro;
	// A decided versus round's sound is the caller's (pb_vs_t.decided).
	if ((events & PB_EV_LOSE) && !versus) {
		// 80:F2E5: the music off; 80:F2F8 the sting, and 80:F2EC's
		// gate on the tail a sweep may have queued.
		LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_LOSE);
		// The JP has no $0B02: nothing holds a queued tail back.
		if (!PB_ROM_JP)
			LP_SoundLoseGate();
	}
	if (events & PB_EV_ORB)
		LP_SoundCmd(0, PB_SLOT_SFX, OrbSfx(orb_code));   // 85:E483
	if (events & PB_EV_HURRY)
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_HURRY);       // 80:EBD9
	// 80:A3F2..A40F: the pop, once as the group is counted, and its
	// tail ten frames on. 80:A7EC..A80D: the first faller of a sweep,
	// once ($089A,Y latches it, state 5 clears it at 80:A7D1), and its
	// tail. The end-of-round fade (PB_EV_FADE_POP) sends nothing.
	if ((events & PB_EV_POP) && sw->i == 1) {
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_POP);
		LP_SoundDelay(PB_SND_POP_TAIL, PB_SND_TAIL_FRAMES);
	} else if ((events & PB_EV_DROP) && sw->drop == 1) {
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_DROP);
		LP_SoundDelay(PB_SND_DROP_TAIL, PB_SND_TAIL_FRAMES);
	}
	// 80:A45B: the ceiling comes down.
	if (events & PB_EV_COMPRESS)
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_COMPRESS);
	// 80:A5A5..A5B2: a volley starts, and its tail. A reload with no
	// volley owed goes past this at 80:A57D, and sends nothing.
	if (events & PB_EV_VOLLEY) {
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_GO);
		LP_SoundDelay(PB_SND_VOLLEY_TAIL, PB_SND_TAIL_FRAMES);
	}
	// 80:D309..D31A: the compress warning, ten frames on -- the frame
	// the countdown first reads under 3, two shots before the ceiling
	// comes down, once a cycle ($0834,Y re-arms at 3 or more,
	// 80:D300). The tremble starts on the same frame (tremble_step in
	// game.c).
	if (events & PB_EV_COMPRESS_WARN)
		LP_SoundDelay(PB_SND_COMPRESS_WARN, PB_SND_TAIL_FRAMES);
	if (events & PB_EV_FIRE)
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_FIRE);        // 80:A05C
	if (events & PB_EV_BOUNCE)
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_BOUNCE);      // 80:A0E0
}

static void RoundSounds(const pb_game_t *g, unsigned who, int demo, int versus)
{
	RoundSoundsCommon(g->events, g->intro, g->orb_code, &g->sweep, who, demo,
	                  versus);
}

static void BossRoundSounds(const pb_boss_t *b)
{
	RoundSoundsCommon(b->events & ~(uint16_t) PB_EV_ORB, b->intro, 0,
	                  &b->sweep, SND_WHO_BOSS, 0, 0);
}

// The core's view of the two bubble animations' tables (pb_anim_tabs.h):
// a frame past the end reads as the zero the original's lists end in.
uint8_t pb_anim_land_dur(unsigned frame)
{
	return frame < PB_LD_FRAMES ? pb_ld_dur[frame] : 0;
}

uint8_t pb_anim_glint_dur(unsigned frame)
{
	return frame < PB_GL_FRAMES ? pb_gl_dur[frame] : 0;
}

int pb_anim_glint_vis(unsigned frame)
{
	return frame < PB_GL_FRAMES && pb_gl_vis[frame];
}

// $098A, the card layer's flag. sub_00EF83 (the ROUND / READY card at
// $098C = $78, 80:BBD9), sub_00F052 (the ROUND CLEAR banner) and the
// SEC/PTS card (80:F0AA) set it to -1; sub_00EF5B, the card layer's
// scroll-away, zeroes it -- at the intro's end (80:BC1A), at
// CHALLENGE's GO teardown (80:BBAD, $0AEC = $3C) and at CHALLENGE's
// refill (80:A673, $0896 = $F0). While it is set sub_00FE43 builds
// no OAM for the landing sparkle or the glint (80:FE59..FE5C): both
// stay hidden under every card. The hurry banner never touches it.
// Traced live: lua/fx82_panelflag.lua (-1 through the card, 0
// from the frame $098C reaches 0, untouched through a HURRY UP) and
// fx81_glintcard.lua (not one glint pixel under or beside the ROUND
// card, on frames the glint's slot says it is on). The port drew
// both over the cards until 2026-09-05.
static uint8_t panel_flag;
static uint8_t panel_intro_prev;
static uint8_t ch_go_prev;
// $09FE, set beside $098A by the same builders (80:EF91, 80:F060,
// 80:F0A7) and zeroed by the same sub_00EF5B (80:EF66) -- and ALSO
// set at the round module's entry (80:B936), so it covers the intro
// from its first frame, not just from the card. While it is set
// 80:BDF4 jumps past 80:BDFC..BE3E: no Start is read, so the game
// cannot be PAUSED during a round's intro or its clear sequence
// (docs/disasm.md "PAUSE"). The port let it until 2026-09-05.
// (`pad_block` itself is declared beside `paused`, since
// StartRound() sets it.)

// The flag as the round loop keeps it: `card` is one of the three
// panels being up this frame, `intro` the side's $098C. CHALLENGE
// defers the clear from the intro's end to the GO card's teardown
// (80:BC09..BC18 draws GO instead of calling sub_00EF5B).
static void PanelFlagStep(unsigned intro, int card, int defer_clear)
{
	if (card)
		panel_flag = pad_block = 1;
	if (panel_intro_prev != 0 && intro == 0 && !defer_clear)
		panel_flag = pad_block = 0;
	panel_intro_prev = (uint8_t) intro;
}

// sub_00FE91 / sub_00FEBE: the landing sparkle and the idle glint, OAM
// over the field. Positions are the cell's sprite top-left -- what
// sub_00FCBF builds from sub_00A886's origin -- which is where the
// canvas ball and DrawBall put their art.
static void DrawBubbleAnimsAt(const pb_grid_t *grid, const pb_land_t *land,
                              const pb_glint_t *glint, int busy)
{
	static const uint8_t qx[4] = { 0, 8, 0, 8 };
	static const uint8_t qy[4] = { 0, 0, 8, 8 };
	unsigned r, c;

	if (land->on && land->frame >= 0 && land->frame < PB_LD_FRAMES
	    && !(pb_ld_off[land->frame] & 0x8000u)) {
		unsigned f = (unsigned) land->frame;
		unsigned off = pb_ld_off[f];
		int x = PF_X + pf_dx + pb_cell_x(grid, land->r, land->c)
		        - 6 + (int) (off & 0xFFu);
		int y = pb_cell_y(land->r) - 6 + (int) (off >> 8) + pf_dy;
		unsigned n = pb_ld_piece[f].size16 ? 4u : 1u, q;

		for (q = 0; q < n; ++q) {
			int ox = pb_ld_piece[f].hf ? 8 - qx[q] : qx[q];
			int oy = pb_ld_piece[f].vf ? 8 - qy[q] : qy[q];

			if (!pb_ld_piece[f].size16)
				ox = oy = 0;
			BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H,
			           pb_ld_cells[pb_ld_piece[f].art][q],
			           x + ox, y + oy,
			           BALL_PAL_BASE + PB_LD_PAL_ROW * 16,
			           pb_ld_piece[f].hf, pb_ld_piece[f].vf, 0);
		}
	}
	if (pb_glint_show(glint, grid, busy, &r, &c))
		DrawBall(grid->cell[r][c],
		         PF_X + pf_dx + pb_cell_x(grid, (int) r, (int) c) - 6,
		         pb_cell_y((int) r) - 6 + pf_dy);
}

static void DrawBubbleAnims(const pb_game_t *g)
{
	DrawBubbleAnimsAt(&g->grid, &g->land, &g->glint, g->rain.busy);
}

// One 8x8 HUD glyph from the extracted set.
static void DrawGlyph(unsigned tile, int x, int y)
{
	LP_FbSprite((const uint8_t (*)[32]) pb_hud_cells[tile], 0, x, y,
	            HUD_PAL_BASE, 0);
}

// The original's in-play HUD: green "1UP" at x 16/24/32 and the score
// right-aligned with its right edge at x=112, both at y=16. The score
// renders with at least two digits ("00" at zero), as measured.
// The HUD is BG1 map row 23, shown at screen y16 by the HDMA top band:
// the "1UP" glyphs in cells 2-4 and the score's eight digits ending at
// cell 13, leading zeros blanked down to two (docs/gfx.md, from the
// composer at $80:C051 and the digit writer sub_00D43B). The original
// runs both fields through that one BCD writer -- "1UP" is the constant
// 0x0567 biased onto the 1/U/P tiles -- which there is no reason to
// imitate; what carries over is where the glyphs land.
// The composer at 80:C051 puts the label at map cell 1 and the score
// after it, and for versus player 2 it adds 16 cells -- (($0822 AND
// $0824) << 3) + 1, doubled into a byte index -- and swaps the label
// constant 0x0567 for 0x089A, whose digits land on the red 2/U/P
// glyphs where 1's land on the green 1/U/P.
#define HUD_VS_P2_DX 128
#define HUD_GLYPH_1UP 16
#define HUD_GLYPH_2UP 19

static void DrawHud(uint32_t score, int who)
{
	uint32_t s = score;
	int dx = who ? HUD_VS_P2_DX : 0;
	int x = PB_HUD_SCORE_RIGHT + dx;
	unsigned g = who ? HUD_GLYPH_2UP : HUD_GLYPH_1UP;
	int n = 0;

#ifdef LP_PROFILE
	// The profile readout takes the HUD row (ProfBake), so the
	// score, the win gems and the BUBBLE counter stay off it.
	return;
#endif
	DrawGlyph(g, PB_HUD_1UP_X + dx, PB_HUD_Y);
	DrawGlyph(g + 1, PB_HUD_1UP_X + dx + 8, PB_HUD_Y);
	DrawGlyph(g + 2, PB_HUD_1UP_X + dx + 16, PB_HUD_Y);
	// 80:C009..C00E: versus returns before sub_00C051 writes the score, and
	// its row holds the label alone. Nothing pays one there anyway (85:BC1C).
	if (in_vs)
		return;

	do {
		x -= 8;
		DrawGlyph((unsigned) (s % 10u), x, PB_HUD_Y);
		s /= 10u;
		++n;
	} while ((s || n < PB_HUD_SCORE_MIN) && n < PB_HUD_SCORE_DIGITS);
}

// CHALLENGE's addition to the HUD (80:C018..C04D): the BUBBLE label
// through sub_00D3D6, and the counter $0972 as sub_00D343 writes it --
// four BCD digits, no blanking, at cell PB_HUD_CH_COUNT_CELL.
static void DrawHudChallenge(unsigned bubbles)
{
	unsigned i;

#ifdef LP_PROFILE
	return;   // see DrawHud
#endif
	for (i = 0; i < PB_HUD_CH_LABEL_N; ++i)
		if (pb_hud_ch_label[i] != 0xFF)
			DrawGlyph(pb_hud_ch_label[i],
			          (PB_HUD_CH_LABEL_CELL + (int) i) * 8, PB_HUD_Y);
	for (i = 0; i < 4; ++i) {
		unsigned d = (bubbles / (i == 0 ? 1000u : i == 1 ? 100u
		                                : i == 2 ? 10u : 1u)) % 10u;

		DrawGlyph(d, (PB_HUD_CH_COUNT_CELL + (int) i) * 8, PB_HUD_Y);
	}
}

static void SceneBuild(void);

// CHALLENGE RECORD from the menu (loc_008255) or its CONTINUE? YES
// (80:BA4A -> loc_00B8ED): the round starts as any 1P round does, on
// the mode's own field (src/challenge.c).
// $09FC at the game module's entry (80:B8F7..B912, and loc_00B8ED is
// where a continue's YES re-enters): set to 1, then cleared unless a
// played mode's round is below 0x33 or the demo is demo 1. 80:B993
// clears it as a played round advances (loc_00B97E, the win path, for
// $0A6E = 0), so a game has the tracer on the round it entered and
// not the next, and a continue brings it back for the round it
// resumes. CHALLENGE clears it again at round init (sub_05E8E8 from
// 80:BAB5, when $0A48 is set). Seen on the SNES by the user
// (2026-09-07: gone after round 1, back on a continue, gone again on
// the advance); the port had read 80:B993 as the demo's and kept it
// on throughout.
static void TracerEnter(int demo)
{
	// 80:B907: $0992 < $33, and $0992 counts from 1.
	tracer_on = demo ? demo == 1 : round_idx + 1 < 0x33;
}

static void ChallengeStart(void)
{
	in_ch = 1;
	in_vs = 0;
	carry_score = 0;
	win_timer = 0;
	over_hold = 0;
	// sub_05E8E8 (80:BAB5): CHALLENGE's round init clears $09FC.
	tracer_on = 0;
	pb_ch_start(&ch, &game, &rng);
#ifdef LP_CH_WILD
	game.wild_pending = 1;
#endif
#ifdef LP_CH_BONUS
	pb_grid_clear(&game.grid);
#endif
	LnReset();
	BackdropBuild();
	SceneBuild();
	pad_block = 1;   // 80:B936, the module's entry
	// 80:BB64: music table entry 6, id $28 -- the mode's own track,
	// which the port's one round track stands in for (Phase 4).
	MusicStart();
}

// ---------------------------------------------------------------------
// The launcher base wheel (sub_00CF56): 14 BG1 map cells rewritten
// every frame from the strip table. Drawn straight over the baked frame
// (the transcribed frame leaves these cells empty).
static uint8_t ln_crank_state[2];   // $08B6,Y: wheel 0..47
static uint8_t *ln_crank = &ln_crank_state[0];
// The versus P2 launcher is drawn MIRRORED -- the crew by sub_00E493's
// $0824 AND $0822 arm, the wheel by loc_00D038.
static int ln_mirror;
static int ln_who;          // defined with the launcher state below

// $08B6 counts a notch per frame of aim input, wrapped to 0..47 by
// 80:BF9A..BFAA and started at 0x40 by 80:BAD9.
#define LN_CRANK_POSITIONS 48

// The wheel's own index, which is NOT the crank.
//
// 80:CF74 masks $08B6 with **$7E** before the mod-48, so bit 0 never
// reaches the table: the wheel holds each image for TWO notches, and
// only the 24 even windows of the ROM's 48-window table exist as
// pictures. The port indexed the raw crank, so on every other notch it
// drew an ODD window -- and because the table is a sliding window seven
// words wide over a fourteen-cell row, an odd window is the same wheel
// with its LEFT AND RIGHT HALVES SWAPPED. Held aim therefore tore the
// wheel in half on alternate frames, over and around both of the crew.
//
// Bub's crank pose is the same value shifted down one (80:CF81), which
// is why this lives here and not inside DrawGear: the pose and the
// wheel are one animation at one rate, and were never meant to be able
// to disagree.
//
// Versus P2 EORs first (80:CF6C), which runs its wheel the other way.
static unsigned GearPos(void)
{
	unsigned v = *ln_crank;

	if (ln_mirror)
		v ^= 0x7Eu;
	return (v & 0x7Eu) % LN_CRANK_POSITIONS;
}

// One 8x8 cell with flips as a mask sprite (pass 33), keyed by the
// caller (alignment added here). The wheel's tiles.
LP_RAMFUNC static void DrawCellM(const uint8_t cell[32], int x, int y,
                                 unsigned pal, int hf, int vf, uint32_t key)
{
	unsigned al = (unsigned) x & 3u;
	rs_hdr_t *s;

	key |= al;
	s = RsFind(key);
	if (!s) {
		RsBegin();
		BakeCellTo(rs_canvas, RS_CW, RS_CH, cell, (int) al, 0, pal, hf,
		           vf, 0);
		s = RsEndM(key, 8 + al, 8);
	}
	if (s)
		RsDraw(s, x - (int) al, y);
	else
		BakeCellTo(LP_Fb(), LP_FB_W, LP_FB_H, cell, x, y, pal, hf, vf, 0);
}

// One 16x16 four-cell sprite with flips as a mask sprite (pass 33):
// the pop bursts and pop copies, which LP_FbSpriteF painted a nibble
// of ROM at a time on every frame of their eighteen. The cells sit
// TL, TR, BL, BR; a flip swaps the halves and mirrors each cell, as
// LP_FbSpriteF's backwards walk does.
LP_RAMFUNC static void DrawQuadM(const uint8_t (*cells)[32], int x, int y,
                                 unsigned pal, int hf, int vf, uint32_t key)
{
	unsigned al = (unsigned) x & 3u;
	rs_hdr_t *s;

	key |= al;
	s = RsFind(key);
	if (!s) {
		unsigned c;

		RsBegin();
		for (c = 0; c < 4; ++c) {
			int cx = (int) (c & 1u) * 8, cy = (int) (c >> 1) * 8;

			if (hf)
				cx = 8 - cx;
			if (vf)
				cy = 8 - cy;
			BakeCellTo(rs_canvas, RS_CW, RS_CH, cells[c], (int) al + cx,
			           cy, pal, hf, vf, 0);
		}
		s = RsEndM(key, 16 + al, 16);
	}
	if (s)
		RsDraw(s, x - (int) al, y);
	else
		LP_FbSpriteF(cells, 1, x, y, pal, hf, vf);
}

// loc_00D038 writes P2's fourteen words in the same order but to the
// reversed columns of the wheel's own eight-cell span, with the h-flip
// bit set ($4C03 against P1's $0C03) -- so each cell reflects about the
// span, x -> GEAR_MIR_X - x, which pf_dx then carries to P2's field.
#define GEAR_MIR_X 248

static void DrawGear(void)
{
	const uint8_t *strip = pb_gr_strip[GearPos() / 2u];
	unsigned i;

	// A sprite per TILE (and flip), not per crank position: the
	// fourteen cells are drawn from a shared tile set, so twenty-four
	// positions share a few dozen 8x8 sprites. Mask sprites since
	// pass 33: as run sprites the spokes' one- and two-pixel runs cost
	// the console about 2 ms a wheel, a cell a frame's worth each.
	// One touch for the fourteen (pass 36): the box of the tiles.
	{
		int bx0 = LP_FB_W, by0 = LP_FB_H, bx1 = 0, by1 = 0;

		rs_no_touch = 1;
		for (i = 0; i < PB_GR_NCELL; ++i) {
			uint8_t e = strip[i];
			int x = ln_mirror ? GEAR_MIR_X - pb_gr_pos[i].x
			                  : pb_gr_pos[i].x;
			int y = pb_gr_pos[i].y;

			if (y + 8 > LP_FB_H)
				continue;
			x += pf_dx;
			if (x < bx0)
				bx0 = x;
			if (y < by0)
				by0 = y;
			if (x + 8 > bx1)
				bx1 = x + 8;
			if (y + 8 > by1)
				by1 = y + 8;
			DrawCellM(pb_gr_cells[e & 0x7F], x, y,
			          FRAME_PAL_BASE + 3 * 16, ln_mirror, e >> 7,
			          RS_KEY(RS_WHEEL, e & 0x7F, e >> 7, 0, ln_mirror, 0));
		}
		rs_no_touch = 0;
		if (bx0 < bx1 && by0 < by1)
			LP_FbTouch(bx0, by0, bx1 - bx0, by1 - by0);
	}
}

// ---------------------------------------------------------------------
// The launcher crew (docs/disasm.md "Launcher"), played exactly as the
// original's two OAM script channels (sub_00E33E steps them, sub_00E3DC
// renders), the hatch message channel (sub_00EB87 / EC29) and the
// on-deck ball hand-off (sub_009EB2 / A5E3):
//   B = Bub (right): idle-blink script; cranks the wheel (records 5 +
//       ((crank>>1)&7)) on every frame the aim input is held off the
//       pins; the win dance sways +/-12 px with a mirrored record set.
//   A = Bob (left): idle-blink; on fire the throw script (7,8,9,4,5,6)
//       lifts the on-deck ball into the slot during frames 5/6; the
//       HURRY banner starts his panic loop (10/11) until the next shot;
//       win = hop loop, lose = tumble then lie down (+2 extra pieces).
//   The hatch rests on message id 1 and plays ids 1/2/3/4 for 8/4/4/4
//   frames after every shot ($80:EE11).
typedef struct {
	const pb_ln_step_t *scr;
	uint8_t loop_at;    // re-entry step in win/lose mode ($0908/$090C)
	uint8_t idx;        // next step
	uint8_t frame;      // $0928 / $0938
	uint8_t lift;       // $0910: the on-deck ball's hand-off stage
	uint16_t timer;     // $0924 / $0934
} ln_chan_t;

typedef struct {
	ln_chan_t a, b;
	uint8_t chid;       // $08FE/$0900: 0 = Bub and Bob, else a character
	uint8_t ending;     // $0906: win/lose animation running
	uint8_t lose;       // ...and it is the lose one
	uint8_t next_back;  // 80:9ED8: the on-deck ball is sliding, attr $1000
	uint8_t panic;      // $0920: Bob idles into the hurry loop
	uint8_t cranking;   // $0930: the aim input turned the wheel
	int8_t sway;        // $0918: dance x offset
	uint8_t sway_right; // $0914
	const pb_ln_step_t *hscr;  // $093C: hatch script (NULL = at rest)
	uint8_t hidx, hid;         // $0944 = message id
	uint16_t htimer;           // $0940
	// Once a round is lost ($0994 set, 80:BD8C -> sub_00F272) the hatch
	// is no longer drawn or stepped (its drawer sub_00EC29 is called only
	// from the play loop, 80:C002): LN_HATCH_HELD keeps the 1P one in
	// OAM as it was, but its second piece (sub_00F592, entry 0x110 of
	// $80:F69B); LN_HATCH_GONE is versus, whose hatches sit in the
	// entries 0..47 that 80:F278..F288 blanks.
	uint8_t hatch_end;
	int16_t aim_prev;   // $B2 at 80:BEC5: the aim before this frame's step
	int32_t nx, ny;     // $0866/$086A: on-deck ball, 8.8 screen coords
} ln_t;
enum { LN_HATCH_LIVE, LN_HATCH_HELD, LN_HATCH_GONE };

// Everything the launcher FURNITURE reads -- the base wheel, the
// rotating pointer, the crew and the hatch, which is to say every part
// of the launcher except the two ball sprites in front of it. The three
// of them are 15 of versus's 25 ms and they redraw the same pixels on
// most frames: the crank only steps while an aim is held, the pointer
// only moves with the aim, and both crew channels sit on script steps
// that last 8 to 120 frames. So this is the key a cache of that strip
// would compare, and PROFILE=1's H column is how often it would hit.
typedef struct {
	uint8_t crank, aim, af, bf, cranking, chid, ending, next_back;
	uint8_t sway, sway_right, hid, hactive, hidx;
	uint8_t gen;        // the scene image it was composed over
	// ...and the two balls that stand still with it: the one on deck
	// (which only moves through a hand-off) and the one in the slot.
	uint8_t loaded, next, firing;
	int16_t nx, ny;
	// 1P: the hurry banner under the rectangle (ln_banner_step), and
	// whether a garbage carrier is in flight -- drawn under it too,
	// and moving every frame, so a copy is refused while one flies.
	uint8_t hurry, flying;
	// Pass 25, for the pieces: the B record LnDrawB will use (the
	// crank's step and the cranking flag folded into one), whether the
	// slot ball is parked, and the pause (which hides the two balls).
	uint8_t brec, parked, paused;
} ln_key_t;

// Bumped whenever the image the clear restores stops being the one it
// was: the launcher strip composes over it, so this is what tells that
// cache its background moved.
static uint8_t scene_gen;

// Versus mode plays the whole launcher twice, once per side
// (loc_00BDC5 runs sub_00BE5F over both values of $0822), so the
// state is a pair and everything below works through the pointer.
static ln_t ln_state[2];
static ln_t *lnp = &ln_state[0];
static int ln_who;          // $0822 >> 1: which player LnSelect left
// The versus P2 crew's pieces h-flip and their x reflects about the
// screen, which PB_LN_MIR_* fold into a constant apiece; ln_mirror
// itself is declared with the wheel, which reflects the same way.

// ...and so is the wheel angle, which the original keeps per player in
// $08B6,Y.
static void LnSelect(int who)
{
	lnp = &ln_state[who];
	ln_crank = &ln_crank_state[who];
	ln_who = who;
	ln_mirror = in_vs && who == 1;
	pf_dx = in_vs ? pb_vs_field_dx[who] : ht_on ? -PB_HT_HOFS : 0;
	// The boss round has no countdown ($0AAA pins it, 80:D2E9), and its
	// field is not `game`.
	pf_dy = !LP_TREMBLE_FX || in_boss ? 0
	        : -(int) (in_vs ? vs.p[who].tremble : game.tremble);
}

// The B record LnDrawB will use, before the win dance offsets it.
static int LnBRec(void)
{
	if (lnp->chid)
		return lnp->cranking ? (int) ((GearPos() >> 1) & 7u)
		                     : (int) lnp->b.frame;
	return lnp->cranking ? 5 + (int) ((GearPos() >> 1) & 7u)
	                     : (int) lnp->b.frame - 1;
}

// The launcher strip's key from the side's own values, so the boss round
// (pass 43), whose state is not a pb_game_t, keys it the same way.
static void LnKeyFrom(ln_key_t *k, unsigned who, int aim, uint8_t loaded,
                      uint8_t next, int firing, const pb_rain_t *rain,
                      int parked)
{
	const ln_t *p = &ln_state[who];

	memset(k, 0, sizeof *k);
	k->loaded = loaded;
	k->next = next;
	k->firing = (uint8_t) firing;
	k->nx = (int16_t) p->nx;
	k->ny = (int16_t) p->ny;
	k->crank = (uint8_t) GearPos();
	k->aim = (uint8_t) aim;
	k->af = p->a.frame;
	k->bf = p->b.frame;
	k->cranking = p->cranking;
	k->chid = p->chid;
	k->ending = p->ending;
	k->next_back = p->next_back;
	k->sway = (uint8_t) p->sway;
	k->sway_right = p->sway_right;
	k->hid = p->hid;
	k->hactive = p->hscr != NULL;
	k->hidx = p->hidx;
	k->gen = scene_gen;
	k->hurry = ln_banner_step;
	k->flying = (uint8_t) ((rain->n || rain->busy) ? 1 : 0);
	k->brec = (uint8_t) LnBRec();
	k->parked = (uint8_t) parked;
	k->paused = (uint8_t) paused;
}

static void LnKey(ln_key_t *k, unsigned who, const pb_game_t *g)
{
	LnKeyFrom(k, who, g->aim, g->loaded, g->next, g->shot.active,
	          &g->rain, g->slot_parked);
}

static void BossLnKey(ln_key_t *k)
{
	LnKeyFrom(k, 0, boss.aim, boss.loaded, boss.next, boss.shot.active,
	          &boss.rain, boss.slot_parked);
}

// The crew's palette rows. P1 keeps the launcher row the 1P game uses,
// P2 has its own ($83:FBDE, 80:C1B0), and a character overwrites
// whichever row belongs to the player it launches for (sub_05BEF3
// copies it over that player's own $07BA/$07DA). P2's row borrows the
// playfield frame's dead group 1 -- the only other thing that reads
// groups 0-1 is the boss stage, and versus mode never gets there.
// Group 1, not group 0: the versus backdrop (theme 15) carries EIGHT
// palette groups, 29 of its cells on group 7, and BackdropBuild
// writes 8 * 4 entries from BD_PAL_BASE = 0x70, i.e. through 0x8F --
// over the first four colours of a row at 0x8C. Every 1P theme stops
// at seven groups, which is why 0x8C looked free. Until 2026-09-05
// the row sat at 0x8C and a computer opponent came up in the
// backdrop's colours for its first round, until the round hand-over
// (ScenePalette without a BackdropBuild) put the crew row back.
#define CREW2_PAL_BASE (FRAME_PAL_BASE + 16)

static unsigned CrewPal(int who)
{
	return who ? CREW2_PAL_BASE : BALL_PAL_BASE + 5 * 16;
}

static void CrewPalette(int who)
{
	const uint16_t *pal;
	unsigned i;

	if (who && !in_vs)
		return;                     // there is no second crew
	pal = ln_state[who].chid
	      ? pb_crew_pal[ln_state[who].chid - 1]
	      : (who ? pb_ln_pal_p2 : pb_ball_pal[5]);
	for (i = 1; i < 16; ++i)
		LP_PalSet(CrewPal(who) + i, pal[i]);
}

// The eight scripts, from the character's own table when a computer
// plays this side ($85:DDE8 and $85:DE38) and the bank-$80 pair
// otherwise.
enum {
	LN_B_IDLE, LN_A_IDLE, LN_A_PANIC, LN_A_FIRE,
	LN_B_WIN, LN_B_LOSE, LN_A_WIN, LN_A_LOSE
};

static const pb_ln_step_t *LnScr(unsigned which)
{
	static const pb_ln_step_t *const dflt[PB_CREW_SCRIPTS] = {
		pb_ln_b_idle, pb_ln_a_idle, pb_ln_a_panic, pb_ln_a_fire,
		pb_ln_b_win, pb_ln_b_lose, pb_ln_a_win, pb_ln_a_lose
	};

	if (lnp->chid)
		return &pb_crew_step[pb_crew_scr[lnp->chid - 1][which]];
	return dflt[which];
}

// Only the default crew's two channel-A endings carry a loop point;
// no character script ever moves its own (85:BFDD).
static uint8_t LnLoop(unsigned which)
{
	if (lnp->chid)
		return 0;
	if (which == LN_A_WIN)
		return PB_LN_A_WIN_LOOP;
	if (which == LN_A_LOSE)
		return PB_LN_A_LOSE_LOOP;
	return 0;
}

// On-deck ball positions (sub_009E3A rest, sub_00A5E3 slide start,
// sub_009EB2 lift stages and the slot).
#define LN_NEXT_REST_X 0x6100
#define LN_NEXT_REST_Y 0xC800
#define LN_NEXT_SLIDE_X 0x5500
#define LN_NEXT_SLIDE_STEP 0xC0
#define LN_LIFT1_X 0x6B00
#define LN_LIFT1_Y 0xC100
#define LN_LIFT2_X 0x7500
#define LN_LIFT2_Y 0xBB00
#define LN_SLOT_X 0x7F00
#define LN_SLOT_Y 0xB400

static void LnChanSet(ln_chan_t *c, const pb_ln_step_t *scr,
                      uint8_t loop_at, uint8_t frame)
{
	c->scr = scr;
	c->loop_at = loop_at;
	c->idx = 0;
	c->frame = frame;
	c->lift = frame;   // 80:EAD9/85:C099 write $0928 and $0910 alike
	c->timer = 1;
}

// Round start (sub_00E2E4, sub_00EB62, sub_009E3A). sub_00E2E4 itself
// leaves the crank alone, but the round setup that calls it puts
// $08B6/$08B8 back to 0x40 along with the aim (80:BAD0..BADF) -- so
// every round opens on the same wheel angle, 0x40 & 0x7E mod 48 = 16.
static void LnReset(void)
{
	unsigned level;

	memset(lnp, 0, sizeof *lnp);
	*ln_crank = 0x40;
	// sub_05F654: a computer at level n launches as character
	// pb_crew_level_id[n]; a human sits at level 0 and keeps id 0.
	level = in_vs ? vs.cpu[ln_who] : 0u;
	if (level >= PB_CREW_LEVELS)
		level = PB_CREW_LEVELS - 1u;
	lnp->chid = pb_crew_level_id[level];
	CrewPalette(ln_who);
	LnChanSet(&lnp->a, LnScr(LN_A_IDLE), 0, 0);
	LnChanSet(&lnp->b, LnScr(LN_B_IDLE), 0, 0);
	lnp->hid = 1;
	lnp->nx = LN_NEXT_REST_X;
	lnp->ny = LN_NEXT_REST_Y;
}

// sub_00E33E, one channel: count the current step down, then take the
// next; at the $FFFF end loop (win/lose mode) or fall back to the idle
// script (Bob: the panic loop while it is selected).
static void LnChanStep(ln_chan_t *c, int is_a)
{
	if (--c->timer != 0)
		return;
	for (;;) {
		const pb_ln_step_t *s = &c->scr[c->idx];

		if (s->dur != 0) {
			c->frame = s->frame;
			c->lift = s->lift;
			c->timer = s->dur;
			++c->idx;
			return;
		}
		if (lnp->ending) {
			c->idx = c->loop_at;
		} else {
			c->scr = LnScr(is_a ? (lnp->panic ? LN_A_PANIC
			                                  : LN_A_IDLE)
			                    : LN_B_IDLE);
			c->loop_at = 0;
			c->idx = 0;
		}
	}
}

// sub_00EB87 (message half): the hatch script, then back to id 1.
static void LnHatchStep(void)
{
	if (lnp->hatch_end || !lnp->hscr || --lnp->htimer != 0)
		return;
	if (lnp->hscr[lnp->hidx].dur == 0) {
		lnp->hscr = NULL;
		lnp->hid = 1;
		return;
	}
	lnp->hid = lnp->hscr[lnp->hidx].frame;
	lnp->htimer = lnp->hscr[lnp->hidx].dur;
	++lnp->hidx;
}

// sub_00EA96: the round's outcome starts the win or lose scripts on
// both channels (index 0 = win, 1 = the loser's set).
static void LnEnding(int lose)
{
	lnp->ending = 1;
	lnp->lose = (uint8_t) lose;
	lnp->cranking = 0;
	lnp->panic = 0;
	LnChanSet(&lnp->b, LnScr(lose ? LN_B_LOSE : LN_B_WIN),
	          LnLoop(lose ? LN_B_LOSE : LN_B_WIN), 1);
	LnChanSet(&lnp->a, LnScr(lose ? LN_A_LOSE : LN_A_WIN),
	          LnLoop(lose ? LN_A_LOSE : LN_A_WIN), 1);
}

// One frame, after the game core ran: `in` is the frame's aim input (held
// d-pad, fine presses and, here, mouse motion, which arrives as fine
// presses), `aim` where the core left the aim, `ev` its PB_EV_* bits.
static void LnFrame(unsigned in, int aim, unsigned ev)
{
	// 80:BEC1..BF14: $B4 is the held d-pad, Up and Down resolved
	// against the aim BEFORE the step ($B2): toward the centre and
	// away from it, both inert while centred. $B6 is the fine presses.
	int pre = lnp->aim_prev;
	int held = 0, fine = 0, dir;
	int pose;

	lnp->aim_prev = (int16_t) aim;
	if (in & PB_IN_RIGHT)
		++held;
	if (in & PB_IN_LEFT)
		--held;
	if ((in & PB_IN_AIM_IN) && pre != 0)
		held += pre > 0 ? -1 : 1;
	if ((in & PB_IN_AIM_OUT) && pre != 0)
		held += pre > 0 ? 1 : -1;
	if (in & PB_IN_FINE_R)
		++fine;
	if (in & PB_IN_FINE_L)
		--fine;
	dir = held + fine;
	// 80:BFAF..BFC4: the cranking flag $0930 is $B0 | $B4, and only
	// while a direction is HELD -- a fine press alone turns the wheel a
	// notch but neither shows the crank pose nor restarts Bub's idle.
	// Mouse motion arrives as fine steps but counts as held here
	// (PB_IN_MOUSE, the user's choice).
	pose = (in & (PB_IN_LEFT | PB_IN_RIGHT | PB_IN_AIM_IN | PB_IN_AIM_OUT
	              | PB_IN_MOUSE))
	       && (held || fine);
	// 80:BF47..BF78: all of it zero on the stops or once a win counts.
	if (aim <= -PB_AIM_MAX || aim >= PB_AIM_MAX || lnp->ending)
		dir = pose = 0;

	// 80:BF85..BFAB: a notch of crank per frame of it.
	if (dir)
		*ln_crank = (uint8_t) ((*ln_crank + LN_CRANK_POSITIONS
		                        + (dir > 0 ? 1 : -1))
		                       % LN_CRANK_POSITIONS);
	// sub_00EB1A: Bub's idle script restarts while cranking.
	if (pose) {
		lnp->cranking = 1;
		lnp->b.scr = LnScr(LN_B_IDLE);
		lnp->b.loop_at = 0;
		lnp->b.idx = 0;
		lnp->b.timer = 1;
	} else {
		lnp->cranking = 0;
	}

	if (!lnp->ending) {
		if (ev & PB_EV_RELOAD) {
			// sub_00A5E3: the slot reloads, Bob back to idle, the
			// new on-deck ball slides in from the left. That is the
			// reload, states past the landing later, not the
			// landing itself.
			LnChanSet(&lnp->a, LnScr(LN_A_IDLE), 0, 1);
			lnp->panic = 0;
		}
		if (ev & PB_EV_FIRE) {
			// 80:A063..A06E: Bob's throw and the hatch load script.
			LnChanSet(&lnp->a, LnScr(LN_A_FIRE), 0, 1);
			lnp->panic = 0;
			lnp->hscr = pb_ln_hatch_scr;
			lnp->hidx = 0;
			lnp->htimer = 1;
		}
		if (ev & PB_EV_HURRY) {
			// The $FFFC step of the hurry script ($80:EE23).
			LnChanSet(&lnp->a, LnScr(LN_A_PANIC), 0, 1);
			lnp->panic = 1;
		}
		// 1P and the boss start their own scripts here; a versus
		// decision starts both crews' at once (VsCrewDecided). The
		// original starts a win's when $098E reaches 3 (80:BC56..BC61
		// -> sub_00FA66 -> sub_00EA96), $098E waiting on the backdrop
		// gate $0990; the round 1 replay against the original
		// (fx104_replay.lua, 2026-11-08) has the dance in step with
		// the tracer's dither when it starts on the clear itself, as
		// here, and out of step two frames later. A theme whose
		// backdrop drifts home first has not been compared.
		if (!in_vs) {
			if (ev & PB_EV_CLEAR)
				LnEnding(0);
			else if (ev & PB_EV_LOSE)
				LnEnding(1);
		}
	}

	// 80:A5C3..A5CC: every reload puts the new on-deck ball at the start of
	// its slide, under a win's script as well.
	if (ev & PB_EV_RELOAD) {
		lnp->nx = LN_NEXT_SLIDE_X;
		lnp->ny = LN_NEXT_REST_Y;
	}

	// sub_009EB2 (runs before the channel step): the on-deck ball
	// slides to its rest, and rides Bob's throw frames 5/6 into the
	// slot on the last frame of 6.
	lnp->next_back = 0;
	if (lnp->ny == LN_NEXT_REST_Y && lnp->nx < LN_NEXT_REST_X) {
		lnp->nx += LN_NEXT_SLIDE_STEP;
		lnp->next_back = 1;
	}
	if (lnp->a.lift == 5) {
		lnp->nx = LN_LIFT1_X;
		lnp->ny = LN_LIFT1_Y;
	} else if (lnp->a.lift == 6) {
		if (lnp->a.timer == 1) {
			lnp->nx = LN_SLOT_X;
			lnp->ny = LN_SLOT_Y;
		} else {
			lnp->nx = LN_LIFT2_X;
			lnp->ny = LN_LIFT2_Y;
		}
	}

	LnChanStep(&lnp->a, 1);
	LnChanStep(&lnp->b, 0);
	LnHatchStep();
	// A 1P (or boss) loss sets $0994, and from the next frame the
	// hatch is left as it stands (see hatch_end); versus does its own
	// at the decision (VsCrewDecided).
	if ((ev & PB_EV_LOSE) && !in_vs)
		lnp->hatch_end = LN_HATCH_HELD;
}

// 80:FA7D..FA86: a decided versus round runs sub_00FAD8 for both sides,
// each reading the loser mask $0994, so both crews take their win or lose
// scripts whichever field ended it; and sub_00F272 has blanked OAM
// entries 0..47, both hatches with them.
static void VsCrewDecided(unsigned loser)
{
	unsigned who;

	for (who = 0; who < 2; ++who) {
		LnSelect((int) who);
		if (!lnp->ending)
			LnEnding((loser & (who ? PB_VS_LOST_P2
			                       : PB_VS_LOST_P1)) != 0);
		lnp->hatch_end = LN_HATCH_GONE;
	}
	LnSelect(0);
}

// sub_00E493 / sub_05C17C place one piece. `art` is the cell pool the
// record's tiles index -- the shared sprite bank for Bub and Bob, the
// character's own 128-tile block otherwise. A versus P2 crew is
// mirrored: the piece h-flips and its x becomes `bx` - dx, `mir16`
// further left when the piece is the 16x16 one (the crew's two drawers
// reflect an 8x8 and a 16x16 by different constants; the hatch's uses
// the 16x16 one for both of its pieces, so it passes 0).
// Where a piece lands, as the OAM builder places it.
static void LnPieceXY(const pb_ln_piece_t *p, int bx, int by, int mirror,
                      int mir16, int *x, int *y)
{
	*y = by + p->dy;
	*x = mirror ? bx - p->dx - (p->size16 ? mir16 : 0) : bx + p->dx;
}

static void LnDrawPieceTo(uint8_t *dst, int stride, int rows,
                          const pb_ln_piece_t *p, const uint8_t (*art)[32],
                          int bx, int by, unsigned pal, int mirror,
                          int mir16)
{
	static const uint8_t qx[4] = { 0, 8, 0, 8 };
	static const uint8_t qy[4] = { 0, 0, 8, 8 };
	int x, y, hf;
	unsigned q;

	if (!p->on)
		return;
	hf = mirror ? !p->hf : p->hf;
	LnPieceXY(p, bx, by, mirror, mir16, &x, &y);
	if (!p->size16) {
		BakeCellTo(dst, stride, rows, art[p->cell[0]], x, y,
		           pal, hf, p->vf, 0);
		return;
	}
	for (q = 0; q < 4; ++q) {
		int ox = hf ? 8 - qx[q] : qx[q];
		int oy = p->vf ? 8 - qy[q] : qy[q];

		BakeCellTo(dst, stride, rows, art[p->cell[q]], x + ox,
		           y + oy, pal, hf, p->vf, 0);
	}
}

// A group of pieces -- one script channel's record, the extras or
// the hatch -- as a run sprite under `key`: composed once at its own
// top-left, copied thereafter. The sway and the mirror move the
// base, not the picture, so they stay out of the key except where
// the mirror changes the picture (it does: the pieces reflect).
static void LnDrawGroup(const pb_ln_piece_t *pcs, unsigned n,
                        const uint8_t (*art)[32], int bx, int by,
                        unsigned pal, int mirror, int mir16,
                        uint32_t key)
{
	int x0 = 0x7FFF, y0 = 0x7FFF, x1 = -0x7FFF, y1 = -0x7FFF;
	unsigned i, al;
	rs_hdr_t *s;

	for (i = 0; i < n; ++i) {
		int x, y, sz = pcs[i].size16 ? 16 : 8;

		if (!pcs[i].on)
			continue;
		LnPieceXY(&pcs[i], bx, by, mirror, mir16, &x, &y);
		if (x < x0)
			x0 = x;
		if (y < y0)
			y0 = y;
		if (x + sz > x1)
			x1 = x + sz;
		if (y + sz > y1)
			y1 = y + sz;
	}
	if (x0 >= x1)
		return;
	// The origin is rounded down to a longword and the sprite keyed on
	// the remainder, so the copies can move longwords (RS_KEY).
	al = (unsigned) x0 & 3u;
	x0 -= (int) al;
	key |= al;
	s = (x1 - x0 <= RS_CW && y1 - y0 <= RS_CH) ? RsFind(key) : NULL;
	if (!s && x1 - x0 <= RS_CW && y1 - y0 <= RS_CH) {
		RsBegin();
		for (i = 0; i < n; ++i)
			LnDrawPieceTo(rs_canvas, RS_CW, RS_CH, &pcs[i], art,
			              bx - x0, by - y0, pal, mirror, mir16);
		s = RsEnd(key, (unsigned) (x1 - x0), (unsigned) (y1 - y0));
	}
	if (s) {
		RsDraw(s, x0, y0);
		return;
	}
	for (i = 0; i < n; ++i)
		LnDrawPieceTo(LP_Fb(), LP_FB_W, LP_FB_H, &pcs[i], art, bx, by,
		              pal, mirror, mir16);
}

// sub_00E3DC + sub_00EC29 in OAM order back to front: Bob (slot 20),
// Bub (19), the lose extras (18), the hatch (17). The balls (64/65)
// draw in front of all of these, by the caller. A computer opponent
// hands the whole render to loc_05C0E6, which reads the character's own
// record tables from zero -- no frame bias, no win-dance sway.
// The crew's channel A: the body (or the character's), at ax.
static void LnDrawA(void)
{
	unsigned pal = CrewPal(ln_who);
	unsigned who = (unsigned) ln_who;
	int ax = ln_mirror ? PB_LN_MIR_AX : PB_LN_AX + pf_dx;

	if (lnp->chid) {
		unsigned id = lnp->chid - 1u;
		const uint8_t (*art)[32] = &pb_crew_cells[pb_crew_cell[id]];

		if (lnp->a.frame < pb_crew_nreca[id])
			LnDrawGroup(pb_crew_rec[pb_crew_reca[id] + lnp->a.frame],
			            4, art, ax, PB_LN_AY, pal, ln_mirror,
			            PB_LN_MIR_W16,
			            RS_KEY(RS_CREW_A, 2 + id,
			                   pb_crew_reca[id] + lnp->a.frame, who,
			                   ln_mirror, 0));
	} else {
		// Bub and Bob change tile set when the round ends. 80:FA8B,
		// straight after sub_00FAD8 has started the win or lose
		// animation, decompresses $84:8A31 and queues a 0x800-byte
		// DMA to VRAM word $6500 -- OBJ tiles 0x50-0x8F, which is
		// where nearly every tile their records index lives. So the
		// dance and the tumble are not the idle art in new poses,
		// they are different pictures at the same coordinates, and
		// a port that keeps the in-play tiles draws the right
		// records wrong. (A character crew's block is at OBJ 0x180
		// and this DMA does not reach it.)
		const uint8_t (*art)[32] = lnp->ending ? pb_ln_end_cells
		                                       : pb_ln_cells;

		LnDrawGroup(pb_ln_rec[lnp->a.frame + 22], 4, art, ax, PB_LN_AY,
		            pal, ln_mirror, PB_LN_MIR_W16,
		            RS_KEY(RS_CREW_A, lnp->ending ? 1 : 0,
		                   lnp->a.frame + 22, who, ln_mirror, 0));
	}
}

// The win dance's sway, once a frame (pass 25). It used to step inside
// the draw, which a cached launcher does not run every frame; now the
// draw only reads it.
static void LnSwayStep(void)
{
	if (lnp->chid || lnp->cranking || (int) lnp->b.frame - 1 < 15)
		return;
	// A +/-12 px triangle sway; the mirrored record set while moving
	// right. The sway goes into the channel base before sub_00E493
	// reflects it, so P2's runs the other way.
	if (!lnp->sway_right) {
		if (--lnp->sway == -12)
			lnp->sway_right = 1;
	} else {
		if (++lnp->sway == 12)
			lnp->sway_right = 0;
	}
}

// Channel B: the crank arm, the throw, the dance, at bx.
static void LnDrawB(void)
{
	unsigned pal = CrewPal(ln_who);
	unsigned who = (unsigned) ln_who;
	int bx = ln_mirror ? PB_LN_MIR_BX : PB_LN_BX + pf_dx;
	int rec = LnBRec();

	if (lnp->chid) {
		unsigned id = lnp->chid - 1u;
		const uint8_t (*art)[32] = &pb_crew_cells[pb_crew_cell[id]];

		if (rec < (int) pb_crew_nrecb[id])
			LnDrawGroup(pb_crew_rec[pb_crew_recb[id] + rec], 4, art,
			            bx, PB_LN_BY, pal, ln_mirror, PB_LN_MIR_W16,
			            RS_KEY(RS_CREW_B, 2 + id,
			                   pb_crew_recb[id] + (unsigned) rec, who,
			                   ln_mirror, 0));
	} else {
		const uint8_t (*art)[32] = lnp->ending ? pb_ln_end_cells
		                                       : pb_ln_cells;

		if (rec >= 15) {
			bx += ln_mirror ? -lnp->sway : lnp->sway;
			if (lnp->sway_right)
				rec += 4;
		}
		if (rec >= 0 && rec < PB_LN_NREC)
			LnDrawGroup(pb_ln_rec[rec], 4, art, bx, PB_LN_BY, pal,
			            ln_mirror, PB_LN_MIR_W16,
			            RS_KEY(RS_CREW_B, lnp->ending ? 1 : 0,
			                   (unsigned) rec, who, ln_mirror, 0));
	}
}

// The extras of the round-end scripts, at ax, over channel B.
static void LnDrawExtra(void)
{
	unsigned pal = CrewPal(ln_who);
	unsigned who = (unsigned) ln_who;
	int ax = ln_mirror ? PB_LN_MIR_AX : PB_LN_AX + pf_dx;

	if (lnp->chid) {
		unsigned id = lnp->chid - 1u;
		const uint8_t (*art)[32] = &pb_crew_cells[pb_crew_cell[id]];

		if (lnp->ending && pb_crew_extra_id[id]
		    && lnp->a.frame >= PB_CREW_EXTRA_FRAME
		    && lnp->a.frame < PB_CREW_EXTRA_FRAME + PB_CREW_NEXTRA)
			LnDrawGroup(pb_crew_extra[lnp->a.frame - PB_CREW_EXTRA_FRAME],
			            2, art, ax, PB_LN_AY, pal, ln_mirror,
			            PB_LN_MIR_W16,
			            RS_KEY(RS_CREW_EXTRA, 2 + id,
			                   lnp->a.frame - PB_CREW_EXTRA_FRAME, who,
			                   ln_mirror, 0));
	} else {
		const uint8_t (*art)[32] = lnp->ending ? pb_ln_end_cells
		                                       : pb_ln_cells;

		if (lnp->ending && lnp->a.frame >= 16 && lnp->a.frame <= 19)
			LnDrawGroup(pb_ln_extra[lnp->a.frame - 16], 2, art, ax,
			            PB_LN_AY, pal, ln_mirror, PB_LN_MIR_W16,
			            RS_KEY(RS_CREW_EXTRA, lnp->ending ? 1 : 0,
			                   lnp->a.frame - 16, who, ln_mirror, 0));
	}
}

// The hatch is the message channel's, not the crew's: it keeps its
// own OBJ palette row ($3800) whoever is launching.
static void LnDrawHatch(void)
{
	unsigned who = (unsigned) ln_who;
	int hx = ln_mirror ? PB_LN_MIR_HX : PB_LN_HX + pf_dx;
	pb_ln_piece_t pcs[2];

	memcpy(pcs, pb_ln_hatch[lnp->hid - 1], sizeof pcs);
	// 80:EC80..EC99: on the versus P2 side, hatches 3 and 4 -- the two
	// whose second piece is 8x8 ($0312 = $AAA2, 80:EC51) -- move that
	// piece 8 px right after the reflection, undoing the 16x16
	// constant sub_00ECE4 gave it. A mirrored x is bx - dx.
	if (ln_mirror && ((lnp->hid - 1u) & 2u))
		pcs[1].dx = (uint8_t) (pcs[1].dx - 8u);
	if (lnp->hatch_end == LN_HATCH_GONE)
		return;
	LnDrawGroup(pcs, lnp->hatch_end == LN_HATCH_HELD ? 1 : 2, pb_ln_cells,
	            hx, PB_LN_HY, BALL_PAL_BASE + 4 * 16, ln_mirror, 0,
	            RS_KEY(RS_HATCH, lnp->hatch_end, lnp->hid, who,
	                   ln_mirror, 0));
}

// The whole crew, in the original's order.
static void LnDraw(void)
{
	LnDrawA();
	LnDrawB();
	LnDrawExtra();
	LnDrawHatch();
}

// The two ball sprites of sub_009EB2: the on-deck ball (OAM 65, the
// colour Bob is handing over while a shot flies), then the shot or the
// loaded ball at the slot (OAM 64). Sprites sit at position - (5, 6):
// the art fills columns 0-11 / rows 0-13 of its quad, so the 8.8
// position is the ball's visual centre.
// The two balls that belong to the launcher rather than to the flight:
// the on-deck one the crew hands over and, while nothing is in the air,
// the one sitting in the slot. Both stand still between shots, so they
// go into the launcher strip with the furniture.
static void LnDrawRest(const pb_shot_t *shot, uint8_t loaded, uint8_t next,
                       int parked)
{
	// sub_009F72 places the on-deck ball. The shot and the loaded ball
	// take the field's own +/-64 (sub_009F84), but this one REFLECTS
	// for versus P2 -- $3E00 minus the 8.8 x -- because it belongs to
	// the crew, which is mirrored.
	int nx = ln_mirror ? (int) ((0x3E00 - lnp->nx) & 0xFFFF)
	                   : (int) lnp->nx + (pf_dx << 8);

	// Neither ball is on screen once the round is over. 80:A153 and
	// 80:A1F1 park the slot ball's Y at $E600 the moment a shot
	// STICKS, and only the reload (sub_00A5E3) puts it back -- which a
	// round that has just ended never reaches, because the crew is in
	// its win or lose script instead of handing another one over. The
	// on-deck ball goes with it. Measured across a real game over
	// (lua/fx65_endballs.lua): OAM 64 and 65 both read $E000 from
	// the first frame of it to the last.
	// A clear is different: the state machine runs on under the card and
	// reloads (80:A5E3), and lua/fx104_replay.lua shows both balls there.
	// Versus is left as it was, not yet compared.
	if ((lnp->ending && (lnp->lose || in_vs)) || paused)
		return;

	// The on-deck ball is $086E throughout: the slot only takes it at
	// the reload. And between a landing and that reload the slot is
	// EMPTY (80:A153 parks $085E at $E600; 80:A5EC restores it) --
	// ten frames of every ordinary shot, longer with a pop.
	// 80:9ED8: while it slides its attribute is $1000, OBJ priority 1, behind
	// everything the backdrop layers have there, and it does not show.
	if (!lnp->next_back)
		DrawBall(next, (nx >> 8) - 5, (int) (lnp->ny >> 8) - 6);
	if (!shot->active && !parked)
		DrawBall(loaded, PF_X + pf_dx + PB_FIELD_W / 2 - 6,
		         PB_LAUNCH_CY - 6);
}

// The same two, one at a time, for the pieces (pass 25).
static void LnDrawNext(uint8_t next)
{
	int nx = ln_mirror ? (int) ((0x3E00 - lnp->nx) & 0xFFFF)
	                   : (int) lnp->nx + (pf_dx << 8);

	if (lnp->ending || paused)
		return;
	// 80:9ED8: while it slides its attribute is $1000, OBJ priority 1, behind
	// everything the backdrop layers have there, and it does not show.
	if (!lnp->next_back)
		DrawBall(next, (nx >> 8) - 5, (int) (lnp->ny >> 8) - 6);
}

static void LnDrawLoaded(const pb_shot_t *shot, uint8_t loaded, int parked)
{
	if (lnp->ending || paused)
		return;
	if (!shot->active && !parked)
		DrawBall(loaded, PF_X + pf_dx + PB_FIELD_W / 2 - 6,
		         PB_LAUNCH_CY - 6);
}

// ...and the one that does not: the shot in flight, drawn over the
// strip because it is somewhere new on every frame it exists.
// 80:9E92 places every ball at its position less (5, 6), and the slot's 0x7F00 is
// the field's width over two, one more than the shot's own centre.
static void LnDrawShot(const pb_shot_t *shot)
{
	if (shot->active && !paused)
		DrawBall(shot->colour, PF_X + pf_dx + (shot->x >> 8) - 5,
		         (shot->y >> 8) - 6);
}

// The boss base: the ROM's records are offsets from x = 0x60 and the
// animated y in $0AB6, which the fight starts at 0x1800 -- so 24, not
// the 20 the port had guessed from its own centre. (Measured: the whole
// body sat 4 px high against the original.)
#define BOSS_BASE_X (PF_X + PB_BOSS_CX - 32)
#define BOSS_BASE_Y (PB_BOSS_Y0 >> 8)

static void DrawBossPiece(uint8_t *dst, int dw, int dh,
                          const pb_boss_piece_t *p, int bx, int by)
{
	static const uint8_t qx[4] = { 0, 8, 0, 8 };
	static const uint8_t qy[4] = { 0, 0, 8, 8 };
	int q;

	if (!p->size16) {
		BakeCellTo(dst, dw, dh,
		           pb_boss_cells[p->cell[0]], bx + p->x, by + p->y,
		           BOSS_PAL_BASE, p->hf, p->vf, 0);
		return;
	}
	for (q = 0; q < 4; ++q) {
		int ox = p->hf ? 8 - qx[q] : qx[q];
		int oy = p->vf ? 8 - qy[q] : qy[q];

		BakeCellTo(dst, dw, dh,
		           pb_boss_cells[p->cell[q]], bx + p->x + ox,
		           by + p->y + oy, BOSS_PAL_BASE, p->hf, p->vf, 0);
	}
}

// One pose, from its own OAM records, into any indexed image. Back to
// front: the record list is OAM order, where the earlier entry wins, and
// its first three pieces are the face -- drawn forwards the body paints
// over them, which is why the port's eyes were blank.
static void DrawBossPose(uint8_t *dst, int dw, int dh, unsigned f, int bx,
                         int by)
{
	int i;

	for (i = pb_boss_npiece[f] - 1; i >= 0; --i)
		DrawBossPiece(dst, dw, dh, &pb_boss_pose[f][i], bx, by);
}

#ifdef LP_CACHETEST
// A checksum of one box of the framebuffer, clipped to it.
static uint32_t BoxSum(int x, int y, int w, int h)
{
	const uint8_t *fb = LP_Fb();
	uint32_t sum = 2166136261u;
	int xx, yy;

	for (yy = y; yy < y + h; ++yy)
		for (xx = x; xx < x + w; ++xx)
			if (xx >= 0 && xx < LP_FB_W && yy >= 0 && yy < LP_FB_H)
				sum = ((sum << 5) | (sum >> 27))
				      ^ fb[yy * LP_FB_W + xx];
	return sum;
}
#endif

// Every pose's pieces sit inside (8, 8)..(56, 56) of the base
// (pb_boss_pose), so the sprite is that 48 x 48 box.
#define BOSS_SPR_OFS 8
#define BOSS_SPR_SIZE 48

// The boss as a run sprite a pose (pass 41), as the crew and the balls
// are (pass 18). It was about forty 8x8 cells composited every frame --
// 6.2 ms a frame on the console, a third of a field. The pose changes
// every 3 to 16 frames and the eight poses never change, so each is
// composed once into the canvas and drawn after as a copy a run. The
// palette swaps (the defeated body, BossPalette) are palette writes, so
// one sprite serves both. The death hop moves only the y it is drawn at.
static void DrawBossBody(unsigned f, int bx, int by)
{
	int x = bx + BOSS_SPR_OFS, y = by + BOSS_SPR_OFS;
	unsigned al = (unsigned) x & 3u;
	uint32_t key = RS_KEY(RS_BOSS, f, 0, 0, 0, al);
	rs_hdr_t *s = RsFind(key);

	if (!s) {
		RsBegin();
		DrawBossPose(rs_canvas, RS_CW, RS_CH, f,
		             (int) al - BOSS_SPR_OFS, -BOSS_SPR_OFS);
		s = RsEnd(key, BOSS_SPR_SIZE + al, BOSS_SPR_SIZE);
		if (!s) {
			// The arena could not hold it: the plain way.
			DrawBossPose(LP_Fb(), LP_FB_W, LP_FB_H, f, bx, by);
			return;
		}
	}
	RsDraw(s, x - (int) al, y);
#ifdef LP_CACHETEST
	// The plain draw over the sprite must change nothing: a pixel the
	// sprite left out or put elsewhere shows as a difference in the
	// box, and turns the CACHETEST bar red like a stale field does.
	{
		uint32_t a = BoxSum(x, y, BOSS_SPR_SIZE, BOSS_SPR_SIZE);

		DrawBossPose(LP_Fb(), LP_FB_W, LP_FB_H, f, bx, by);
		if (a != BoxSum(x, y, BOSS_SPR_SIZE, BOSS_SPR_SIZE))
			cache_diff = 1;
	}
#endif
}

// A ring bubble: grid code 12's own canvas art, out of the row the
// fight swaps (see BossPalette). Inside the field painters' clip window,
// as DrawCanvasBall is, since the field is in the playfield cache now
// (pass 40) and a patch repaints its rectangle and nothing else. A run
// sprite as the canvas balls are (pass 44): sixteen of these a pixel at
// a time from ROM were most of a rebuild of the boss's field, and a hit
// on the cage patches its neighbours. The colours are the palette row's,
// so one sprite an alignment serves every HP tier and the flash. Out of
// work RAM: it only runs on a patch or a rebuild now.
static void DrawRingBall(int x, int y)
{
	uint8_t *fb = LP_Fb();
	unsigned al = (unsigned) x & 3u;
	uint32_t key = RS_KEY(RS_RING, 0, 0, 0, 0, al);
	rs_hdr_t *s = RsFind(key);
	int px0, px1, py0, py1, px, py;

	if (!s) {
		RsBegin();
		for (py = 0; py < PB_BOSS_RING_H; ++py)
			for (px = 0; px < PB_BOSS_RING_W; ++px) {
				uint8_t v = pb_boss_ring_art[py][px];

				if (v)
					rs_canvas[py * RS_CW + (int) al + px] =
					    (uint8_t) (RING_PAL_BASE + v);
			}
		s = RsEnd(key, PB_BOSS_RING_W + al, PB_BOSS_RING_H);
	}
	if (s) {
		RsDrawClip(s, x - (int) al, y);
		return;
	}
	// The arena could not hold it: the plain way.
	px0 = x < clip_x0 ? clip_x0 - x : 0;
	px1 = x + PB_BOSS_RING_W > clip_x1 ? clip_x1 - x : PB_BOSS_RING_W;
	py0 = y < clip_y0 ? clip_y0 - y : 0;
	py1 = y + PB_BOSS_RING_H > clip_y1 ? clip_y1 - y : PB_BOSS_RING_H;
	if (px0 >= px1 || py0 >= py1)
		return;
	LP_FbTouch(x + px0, y + py0, px1 - px0, py1 - py0);
	for (py = py0; py < py1; ++py) {
		const uint8_t *src = pb_boss_ring_art[py];
		uint8_t *row = fb + (y + py) * LP_FB_W + x;

		for (px = px0; px < px1; ++px) {
			uint8_t v = src[px];

			if (v)
				row[px] = (uint8_t) (RING_PAL_BASE + v);
		}
	}
}

// sub_05F0EF: the ring takes the flash row while a hit registers and
// otherwise the tier for the boss's HP, and the death script swaps the
// body to its defeated row. Both are palette writes, so they only go
// out when they actually change.
// Seeded on entry so the first frame uploads both rows: the boss round
// builds its scene like any other, and FrameBake has just written over
// this range's neighbours.
static unsigned boss_pal_ring = 0xFF, boss_pal_body = 0xFF;

static void BossPalette(void)
{
	unsigned *ringp = &boss_pal_ring, *bodyp = &boss_pal_body;
	unsigned r = pb_boss_ring_row(&boss), b = boss.dying == 2;
	unsigned i;
#define ring (*ringp)
#define body (*bodyp)

	if (r != ring) {
		ring = r;
		for (i = 1; i < 16; ++i)
			LP_PalSet(RING_PAL_BASE + i, pb_boss_ring_pal[r][i]);
	}
	if (b != body) {
		body = b;
		for (i = 1; i < 16; ++i)
			LP_PalSet(BOSS_PAL_BASE + i, pb_boss_pal[b][i]);
	}
#undef ring
#undef body
}

// Defined with the main game's field, and used by the boss round's
// own draw as well: a volley looks the same in both.
static void RainHide(pb_grid_t *grid, const pb_rain_t *rn);
static void FlyDraw(const pb_grid_t *grid, const pb_rain_t *rn);
static void FxDrawKind(int fall);
static void SceneCompose(void);
static void BossSceneCard(void);
static void BossCardOver(void);
static void BossWheelHud(void);
static void BossLauncher(void);
#ifdef LP_STRIPTEST
static uint8_t sv_boss_gen;
static int strip_bypass;
#endif
#ifdef LP_CACHETEST
static uint32_t FbSum(void);
static int scene_have;
#endif
static void DrawHurryBanner(unsigned val);
static unsigned HurryStep(unsigned idle);

static void DrawGearBallsOn(const pb_grid_t *gr);

// What the boss round draws UNDER its strips this frame (pass 43), as the
// draws' own tracker saw it: `a` the sparkles and the boss (under all
// three), `b` the fallers (under the launcher's). A strip copied or held
// over either would hide what should show through it -- the strip test
// caught a landing sparkle on a bubble hung low enough to sit inside the
// launcher's rectangle -- so a strip they reach misses and is not kept.
typedef struct { int x, y, w, h, on; } boss_under_t;
static boss_under_t boss_under_a, boss_under_b;

// PROFILE=1 (pass 39): the fight's frame in the readout's slots -- C the
// clear, D the field and its sparkles, X the boss, Y the launcher (wheel,
// pointer, crew, the two balls and the shot), Z the effects (fallers,
// bursts, the volley's carriers, the tracer), O the cards and banners
// (the HUD stands down in a PROFILE build), W the blit, P the wait. A
// paused frame never reaches PROF_END(), so it adds nothing either.
#define BOSS_PROF(s) do { if (!paused) PROF_ADD(s); } while (0)

static void DrawBoss(void)
{
	// The cage and everything shot at it, from the playfield cache as
	// every other round has it (pass 40): restored by the clear,
	// patched where cells changed, rebuilt by DrawBossField() when
	// anything else did. Until then this repainted every bubble every
	// frame, which on the console was most of a field late in a fight.
	BossSceneCard();
	SceneCompose();
#ifdef LP_CACHETEST
	{
		uint32_t cached = FbSum();

		scene_have = 0;
		SceneCompose();
		if (cached != FbSum())
			cache_diff = 1;
	}
#endif
#ifdef LP_STRIPTEST
	// StripVerify's second pass: the rebuild just bumped the generation
	// that the strips carry in their keys; it composed the same image,
	// so put it back before the sprite half (see StripVerify).
	if (strip_bypass)
		scene_gen = sv_boss_gen;
#endif
	BossPalette();
	BOSS_PROF(PF_FIELD);

	// sub_00FD75 runs the sparkle and the glint in this round too --
	// and sub_00FE43 hides them under its cards the same way.
	LP_FbTrackBegin();
	if (!paused && !panel_flag)
		DrawBubbleAnimsAt(&boss.grid, &boss.land, &boss.glint,
		                  boss.rain.busy);
	BOSS_PROF(PF_FIELD);

	// The boss, from its own OAM records: the nine body quads plus the
	// three head pieces, at the offsets the ROM gives, in the pose the
	// animation script is holding. The death sequence hops and falls,
	// which is the only thing that moves the base off its resting y.
	{
		unsigned f = boss.anim_frame % PB_BOSS_FRAMES;
		int by = BOSS_BASE_Y
		         + (((int) boss.by - (int) PB_BOSS_Y0) >> 8);

		DrawBossBody(f, BOSS_BASE_X, by);
	}
	boss_under_a.on = LP_FbTrackEnd(&boss_under_a.x, &boss_under_a.y,
	                                &boss_under_a.w, &boss_under_a.h);
	BOSS_PROF(PF_X1);

	// The wheel, the launcher crew and the two ball sprites, as in the main
	// game, with the tracer last: its OAM entries sit over theirs.
	// fx104_replay.lua found the wheel missing here against the original.
	// The pop effects in the 1P round's order (DrawGameSprites): the
	// fallers before the launcher, the bursts and thrown bubbles after.
	// This draw had none, so a popped bubble here just went (the user,
	// on the console, 2026-11-08).
	// Pass 43: the wheel and the HUD row from their strips, then the
	// fallers, then the pointer, the crew and the balls from theirs --
	// 1P's own order (DrawGameOnce, DrawGameSprites). The fallers had
	// gone in under the wheel here, which the original cannot do: the
	// wheel is BG1 map cells and a faller is a sprite.
	BossWheelHud();
	BOSS_PROF(PF_X2);
	LP_FbTrackBegin();
	FxDrawKind(1);
	boss_under_b.on = LP_FbTrackEnd(&boss_under_b.x, &boss_under_b.y,
	                                &boss_under_b.w, &boss_under_b.h);
	BOSS_PROF(PF_X3);
	BossLauncher();
	LnDrawShot(&boss.shot);
	BOSS_PROF(PF_X2);
	FxDrawKind(0);
	FlyDraw(&boss.grid, &boss.rain);
	// The tracer only where $09FC has it (80:BDE8), which is never round
	// 100: it is cleared unless the round is below 0x33 (80:B907) and as
	// a round advances (80:B993). This drew it always -- the aim guide
	// the user saw after a password or a continue to round 100.
	if (tracer_on && !paused)
		DrawAimGuide(&boss.grid, boss.aim);
	BOSS_PROF(PF_X3);

	// The banner the rest of the game draws, not a stand-in string: the
	// hurry script runs in the fight too -- but not under a card, nor
	// once the boss is beaten.
	if (!boss.won && !(boss.intro > 0 && boss.intro <= PB_ROUND_CARD)
	    && !boss.shot.active && boss.idle >= PB_HURRY_WARN)
		DrawHurryBanner(HurryStep(boss.idle));
	// The card BossSceneCard chose, on top of everything: cached with
	// the field, copied back over the sprites here (pass 42).
	BossCardOver();
	BOSS_PROF(PF_OVL);
#ifdef LP_CACHETEST
	// The bar DrawGame() keeps for 1P: green, and red under it once
	// any frame's cached field differed from its rebuild.
	LP_PalSet(0x02, RGB555(0, 31, 0));
	LP_PalSet(0x03, RGB555(31, 0, 0));
	LP_FbTouch(0, 0, LP_FB_W, 4);
	memset(LP_Fb(), 0x02, LP_FB_W * 2);
	if (cache_diff)
		memset(LP_Fb() + LP_FB_W * 2, 0x03, LP_FB_W * 2);
#endif
}

// One ceiling map cell. The chars are 8bpp like the frame's pillars, so
// a pixel is already a CGRAM index into the frame's rows 0-3; colour 0 is
// transparent. Everything above the mode-4 band belongs to the gold top
// bar, so the stack is clipped there.
LP_RAMLEAF static void CeilCell(unsigned theme, uint16_t wv, int x, int y)
{
	unsigned c = wv & 0x3FF;
	int hf = (wv >> 14) & 1, vf = (wv >> 15) & 1;
	const uint8_t *art;
	uint8_t *fb = LP_Fb();
	int px0, px1, py0, py1, px, py;

	if (c < PB_CL_CHAR_FIRST)
		return;
	art = pb_cl_px[pb_cl_off[theme] + (c - PB_CL_CHAR_FIRST)];
	py0 = y < PB_CL_TOP_Y ? PB_CL_TOP_Y - y : 0;
	if (y + py0 < clip_y0)
		py0 = clip_y0 - y;
	py1 = y + 8 > clip_y1 ? clip_y1 - y : 8;
	px0 = x < clip_x0 ? clip_x0 - x : 0;
	px1 = x + 8 > clip_x1 ? clip_x1 - x : 8;
	if (py0 >= py1 || px0 >= px1)
		return;
	LP_FbTouch(x + px0, y + py0, px1 - px0, py1 - py0);
	for (py = py0; py < py1; ++py) {
		const uint8_t *src = art + (vf ? 7 - py : py) * 8;
		uint8_t *row = fb + (y + py) * LP_FB_W + x;

		for (px = px0; px < px1; ++px) {
			unsigned v = src[hf ? 7 - px : px];

			if (v)
				row[px] = (uint8_t) (FRAME_PAL_BASE + v);
		}
	}
}

// The ceiling the compress brings down, once per swallowed row.
//
// The original redraws its two-row strip at map rows 4-5 and rotates the
// older blocks two rows down, three drops in four, letting BG1's V scroll
// turn those 16 px map steps into the 12 px the field actually falls
// (docs/disasm.md "Ceiling"). Drawn straight, that is a stack of 16 px
// blocks whose bottom edge rests on the top bubble row: the flared foot
// and ledge bar (block 1) first, the plain shaft (block 0) above it,
// clipped to the band. The bubbles are painted after, over the 0-12 px
// the stack overshoots by.
static void DrawCeiling(unsigned theme, unsigned drops)
{
	// The tremble scrolls the whole column, top band included.
	int top = PB_CL_TOP_Y + pf_dy;
	int bottom = top + (int) drops * PB_ROW_PITCH;
	unsigned blk = 1;
	int y, r, c;

	for (y = bottom - 16; y + 16 > top; y -= 16, blk = 0)
		for (r = 0; r < 2; ++r)
			for (c = 0; c < PB_CL_COLS; ++c)
				CeilCell(theme, pb_cl_words[theme][blk][r][c],
				         PB_CL_X + pf_dx + c * 8, y + r * 8);
}

// One cell of an attack gauge. The chars are 8bpp like the frame's and
// the ceiling's, so a pixel is already a CGRAM index -- here into the
// gauge's own row, which is the only thing that uses it.
LP_RAMLEAF static void GaugeCell(unsigned ch, int x, int y, int vf)
{
	const uint8_t *art = pb_vsg_px[ch];
	uint8_t *fb = LP_Fb();
	int py0, py1, px, py;

	py0 = y < 0 ? -y : 0;
	py1 = y + 8 > LP_FB_H ? LP_FB_H - y : 8;
	if (py0 >= py1)
		return;
	LP_FbTouch(x, y + py0, 8, py1 - py0);
	for (py = py0; py < py1; ++py) {
		const uint8_t *src = art + (vf ? 7 - py : py) * 8;
		uint8_t *row = fb + (y + py) * LP_FB_W + x;

		for (px = 0; px < 8; ++px) {
			unsigned v = src[px];

			if (v)
				row[px] = (uint8_t) (VSG_PAL_BASE + v
				                     - PB_VSG_PAL_FIRST);
		}
	}
}

// The tube between the fields that shows what a player has banked for
// the other (sub_00D47B / sub_00D49B). It is filled from the bottom: a
// segment takes the full mark while PB_VSG_FULL is still owed and the
// single mark while PB_VSG_SMALL is -- so one mark is one bubble and a
// full one is a whole row of seven.
static void DrawGauge(unsigned who, int value)
{
	int x = (int) pb_vsg_col[who] * 8, r;

	GaugeCell(PB_VSG_CAP, x, PB_VSG_ROW_BOTTOM * 8, 1);
	for (r = 0; r < PB_VSG_SEGS; ++r) {
		unsigned ch = PB_VSG_EMPTY;

		if (value >= PB_VSG_FULL) {
			value -= PB_VSG_FULL;
			ch = PB_VSG_ALL;
		} else if (value >= PB_VSG_SMALL) {
			value -= PB_VSG_SMALL;
			ch = PB_VSG_ONE;
		}
		GaugeCell(ch, x, (PB_VSG_ROW_BOTTOM - 1 - r) * 8, 0);
	}
	GaugeCell(PB_VSG_CAP, x,
	          (PB_VSG_ROW_BOTTOM - PB_VSG_SEGS - 1) * 8, 0);
}

// The round-win markers on the HUD row (sub_05F439): one two-cell gem
// per round won, after the player's label. `phase` is the original's
// $0968, and gem n takes the phase n + 1 steps on.
static void DrawWins(unsigned who, unsigned wins, unsigned phase)
{
	unsigned i, k;

#ifdef LP_PROFILE
	return;   // see DrawHud
#endif
	if (wins > PB_VSW_MAX)
		wins = PB_VSW_MAX;
	for (i = 0; i < wins; ++i) {
		unsigned p = (phase + 1 + i) % PB_VSW_PHASES;
		int x = ((int) pb_vsw_cell[who] + (int) i * 2) * 8;

		for (k = 0; k < 2; ++k)
			LP_FbSprite((const uint8_t (*)[32])
			            pb_vsw_cells[pb_vsw_tile[p][k]], 0,
			            x + (int) k * 8, PB_HUD_Y,
			            BALL_PAL_BASE + pb_vsw_pal[p] * 16u, 0);
	}
}

// One cell of the TOTAL panel: a 4bpp char in the frame's palette group
// PB_VST_PAL, colour 0 transparent.
LP_RAMFUNC static void TotalCell(unsigned ch, int hf, int x, int y)
{
	const uint8_t *cd = pb_vst_cells[ch];
	uint8_t *fb = LP_Fb();
	unsigned base = FRAME_PAL_BASE + PB_VST_PAL * 16;
	int py0, py1, px, py;

	py0 = y < 0 ? -y : 0;
	py1 = y + 8 > LP_FB_H ? LP_FB_H - y : 8;
	if (py0 >= py1)
		return;
	LP_FbTouch(x, y + py0, 8, py1 - py0);
	for (py = py0; py < py1; ++py) {
		uint8_t *row = fb + (y + py) * LP_FB_W + x;
		uint8_t line[8];
		unsigned k;

		for (k = 0; k < 4; ++k) {
			uint8_t b = cd[py * 4 + k];

			line[k * 2] = (uint8_t) (b >> 4);
			line[k * 2 + 1] = (uint8_t) (b & 0x0F);
		}
		if (hf) {
			for (k = 0; k < 4; ++k) {
				uint8_t t = line[k];

				line[k] = line[7 - k];
				line[7 - k] = t;
			}
		}
		for (px = 0; px < 8; ++px) {
			uint8_t v = line[px];

			if (v)
				row[px] = (uint8_t) (base + v);
		}
	}
}

// The TOTAL panel between the fields (sub_05F4CB): the map block, then
// each player's two digits blitted into the cells that show them. The
// original keeps the totals in BCD and reads their nibbles; the port
// counts in binary, so it splits them decimally instead.
static void DrawTotal(unsigned t1, unsigned t2)
{
	unsigned d[4], i, r, c;
	int y0 = PB_FR_BOTTOM_Y + (PB_VST_ROW - 1) * 8;
	int x0 = PB_VST_COL * 8;

	d[0] = t1 / 10;
	d[1] = t1 % 10;
	d[2] = t2 / 10;
	d[3] = t2 % 10;
	for (r = 0; r < PB_VST_ROWS; ++r)
		for (c = 0; c < PB_VST_COLS; ++c) {
			uint16_t wv = pb_vst_map[r][c];

			TotalCell(wv & 0x3FF, (wv >> 14) & 1,
			          x0 + (int) c * 8, y0 + (int) r * 8);
		}
	for (i = 0; i < PB_VST_DIGITS; ++i) {
		int rr = pb_vst_slot[i][0], cc = pb_vst_slot[i][1];

		TotalCell(pb_vst_digit[d[i]][0], 0, x0 + cc * 8, y0 + rr * 8);
		TotalCell(pb_vst_digit[d[i]][1], 0, x0 + cc * 8,
		          y0 + (rr + 1) * 8);
	}
}

// The round-end banner: which one each player shows, how it arrives
// (sub_00F472 rolls one of four per player) and how long it has been
// coming in. `vs_banner` is -1 while no round is decided.
static int vs_banner = -1;
static uint8_t vs_banner_kind[2], vs_banner_move[2];
static uint16_t vs_banner_t;

// The original's own /16: a logical shift, then sign-extend and add one
// when the result comes out negative (80:F550..F55C).
static int Shift4(int v)
{
	unsigned u = ((unsigned) v & 0xFFFFu) >> 4;

	if (u & 0x800u)
		u = ((u | 0xF000u) + 1u) & 0xFFFFu;
	return (u & 0x8000u) ? (int) u - 0x10000 : (int) u;
}

// sub_00F48F: where a banner sits on its frame `t`. The two orbits read
// the shot's own half-turn unit vectors; the ROM keeps the index in
// bytes and takes bit 8 as "the far half of the turn", which negates
// both components.
static void BannerPos(unsigned who, unsigned move, unsigned t, int *px,
                      int *py)
{
	int x = pb_vsb_x[who], y = PB_VSB_REST_Y;
	unsigned idx;
	int neg, cx, cy;

	switch (move) {
	case 3:
		if (t < PB_VSB_SLIDE) {
			int d = (int) t * 8 - PB_VSB_SPAN;

			x += who ? -d : d;
		}
		break;
	case 2:
		y = (t < PB_VSB_DROP) ? (int) t * 8 : PB_VSB_REST_Y;
		break;
	default:
		// Motion 1 steps the index four bytes a frame, motion 0
		// eight and always from the negated half.
		idx = (move == 1) ? (t * 4) & 0x1FC : (t * 8) & 0x1F8;
		neg = (move == 1) ? (idx & 0x100) != 0 : 1;
		if (move == 0 && !(idx & 0x100))
			idx ^= 0x1F8;
		idx = (idx & 0xFE) >> 1;
		cx = pb_vsb_cos[idx];
		cy = pb_vsb_sin[idx];
		if (neg) {
			cx = -cx;
			cy = -cy;
		}
		x += Shift4(cx);
		y += Shift4(cy);
		break;
	}
	*px = x;
	*py = y;
}

// sub_00F814: one banner's sprite pieces, from its own anchor. Pass 57
// kept each banner as two cached mask sprites instead, and the console
// read it slower (docs/perf.md): drawn a piece at a time it stays.
static void DrawBanner(unsigned kind, int x, int y)
{
	unsigned i;

	for (i = 0; i < pb_vsb_len[kind]; ++i) {
		const uint8_t *p = pb_vsb_piece[kind][i];
		int ox = x + p[0], oy = y + p[1];

		if (p[3])
			LP_FbSprite(pb_vsb_cells16[p[2]], 1, ox, oy,
			            BALL_PAL_BASE + PB_VSB_PAL * 16u, p[4]);
		else
			LP_FbSprite(&pb_vsb_cells8[p[2]], 0, ox, oy,
			            BALL_PAL_BASE + PB_VSB_PAL * 16u, p[4]);
	}
}

// One player's ceiling and resting bubbles, at whatever offset LnSelect
// left in pf_dx. The base wheel goes under these but is drawn per frame
// -- see DrawGearOver().
// The grid AS DRAWN. A garbage bubble is in the logical grid from the
// frame it is chosen (80:A98C) -- the next one stacks on it and the
// deadline counts it -- but the canvas does not get it until what is
// carrying it up arrives (sub_00AA68). Everything that paints resting
// bubbles goes through this, and so does the cache key that decides
// when to repaint them, so the two cannot disagree about a cell.
// Blank the cells whose carrier has not arrived. Shared with the boss
// round, whose field draws itself.
static void RainHide(pb_grid_t *grid, const pb_rain_t *rn)
{
	unsigned i;

	for (i = 0; i < PB_RAIN_SLOTS; ++i)
		if (rn->q[i].t)
			grid->cell[rn->q[i].r][rn->q[i].c] = PB_EMPTY;
}

static const pb_grid_t *SceneGridOf(const pb_grid_t *gr,
                                    const pb_rain_t *rn, pb_grid_t *tmp)
{
	if (!rn->busy)
		return gr;
	*tmp = *gr;
	RainHide(tmp, rn);
	return tmp;
}

static const pb_grid_t *SceneGrid(const pb_game_t *g, pb_grid_t *tmp)
{
	return SceneGridOf(&g->grid, &g->rain, tmp);
}

// The boss round's field for the playfield cache (pass 40): the cage and
// everything shot at it, an ordinary grid with code 12 taking the ring's
// own art. A bubble the boss's volley has chosen is in the grid already
// but does not appear until its carrier arrives, exactly as versus. No
// ceiling: the fight draws none. Blank while paused (sub_00C26E).
static void DrawBossField(void)
{
	pb_grid_t tmp;
	const pb_grid_t *gr = SceneGridOf(&boss.grid, &boss.rain, &tmp);
	int r, c;

	if (paused)
		return;
	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(gr, r); ++c) {
			uint8_t code = gr->cell[r][c];
			int x = PF_X + pf_dx + pb_cell_x(gr, r, c) - 6;
			int y = pb_cell_y(r) - 6 + pf_dy;

			// Wholly outside a patch's clip window: nothing to
			// draw (DrawFieldCells, pass 46). The ring is the
			// canvas ball's size.
			if (x >= clip_x1 || x + PB_CANVAS_W <= clip_x0
			    || y >= clip_y1 || y + PB_CANVAS_H <= clip_y0)
				continue;
			if (code == PB_BOSS_CAGE)
				DrawRingBall(x, y);
			else if (code != PB_EMPTY)
				DrawCanvasBall(code, x, y);
		}
}

static void DrawFieldCells(const pb_game_t *g)
{
	pb_grid_t tmp;
	const pb_grid_t *gr = SceneGrid(g, &tmp);
	int r, c;

	// Paused, the original zeroes the field's map columns (rows 1-23
	// x 12, sub_00C26E): no ceiling, no bubbles, the backdrop through.
	if (paused)
		return;

	// The ceiling, under the bubbles that hang from it.
	DrawCeiling(FrameTheme(), gr->ceil);

	// Resting bubbles: the canvas blits share the sprites' -(5,6) art
	// offset (the port's local x runs one pixel right of the SNES
	// coordinate, hence -6).
	for (r = 0; r < PB_ROWS; ++r) {
		int y = pb_cell_y(r) - 6 + pf_dy;

		// A patch repaints one rectangle (ScenePatchRect), and every
		// ball wholly outside the clip window draws nothing -- but
		// only after a hash lookup and a walk over all its runs, about
		// 0.1 ms a ball on the console, ninety balls and two fields in
		// versus. Skipped here first, which changes no pixel (pass 46).
		if (y >= clip_y1 || y + PB_CANVAS_H <= clip_y0)
			continue;
		for (c = 0; c < PB_ROW_CELLS(gr, r); ++c) {
			uint8_t code = gr->cell[r][c];
			int x = PF_X + pf_dx + pb_cell_x(gr, r, c) - 6;

			if (code != PB_EMPTY && x < clip_x1
			    && x + PB_CANVAS_W > clip_x0)
				DrawCanvasBall(code, x, y);
		}
	}
}

// The base wheel, and the bubbles it would cover.
//
// The wheel is the one part of the field that moves on frames when
// nothing else does: it steps whenever an aim direction is held, which
// is most frames of a round. Leaving it inside the cache made aiming a
// rebuild every frame -- 14 char cells forcing ninety bubbles to be
// painted again -- so it draws over the cached image instead.
//
// That inverts the original's order, which paints the resting bubbles
// after the wheel. Only a bubble whose 16 px of art reaches the wheel's
// top edge can tell, so those cells are simply painted again. There are
// normally none: the deadline row is 11 and the wheel starts below row
// 12's art.
static void DrawGearBallsOn(const pb_grid_t *gr)
{
	unsigned i;
	int top = LP_FB_H, left = LP_FB_W, right = 0, r0, r, c;

	// The wheel's own bounding box, in the field's own coordinates
	// (pf_dx cancels: both the cells below and pb_gr_pos carry it).
	for (i = 0; i < PB_GR_NCELL; ++i) {
		if ((int) pb_gr_pos[i].y < top)
			top = pb_gr_pos[i].y;
		if ((int) pb_gr_pos[i].x < left)
			left = pb_gr_pos[i].x;
		if ((int) pb_gr_pos[i].x + 8 > right)
			right = pb_gr_pos[i].x + 8;
	}
	// Row r's art spans pb_cell_y(r) - 6 .. + 16.
	r0 = (top - PB_ROW0_CY - 10) / PB_ROW_PITCH + 1;
	if (r0 < 0)
		r0 = 0;
	for (r = r0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(gr, r); ++c) {
			uint8_t code = gr->cell[r][c];
			int bx = PF_X + pb_cell_x(gr, r, c) - 6;

			// Only the ones the wheel could have drawn over.
			// Restricting this to the wheel's own columns keeps
			// the launcher strip's rectangle down to the
			// launcher: unrestricted it reached the field wall
			// and made the strip half as wide again.
			if (code == PB_EMPTY || bx + 12 <= left || bx >= right)
				continue;
			DrawCanvasBall(code, bx + pf_dx, pb_cell_y(r) - 6 + pf_dy);
		}
}

static void DrawGearBalls(const pb_game_t *g)
{
	pb_grid_t tmp;

	DrawGearBallsOn(SceneGrid(g, &tmp));
}

// ---------------------------------------------------------------------
// The pop burst and the falling bubbles (docs/assets.md item 6).
//
// The original never clears a matched group in one frame. Shot state 4
// (80:A750) takes one marked bubble a frame and spawns a BURST where it
// stood; state 6 (80:A7DB) does the same for every bubble the floater
// search stranded and spawns a FALLER. pb_game_t's sweep now runs both,
// and this is the object table the two spawn into -- $7F:D800.. and
// $7F:F100.. in the original, which are 128 slots each; a frame can
// only ever add one of each, and a burst lives 18 frames, so far fewer
// are ever live at once.
//
// A burst is four 16x16 sprites stepping through four positions
// (sub_00E1B4); a faller is the bubble's OWN sprite quad under gravity
// (80:DE90), which is why it needs no art of its own.
// A popped bubble spawns TWO of these. The original keeps two tables,
// shared by both players in versus, and simply spawns nothing when one
// is full; so does FxSpawn(): 16 bursts ($09A0 = 0x1E, 80:E112/E126,
// searched from slot 15 down) and 32 objects -- fallers, popped bubbles
// and versus carriers ($099A = 0x3E, 80:DD95/DDA9, from slot 31 down).
// So a burst holds its slot for the 17 frames it lives and the 17th
// bubble of one long pop gets none. The carriers live in the core here
// (pb_game_t), outside this table, and do not compete for its slots.
#define FX_NBURST 16
#define FX_NOBJ 32
#define FX_MAX (FX_NBURST + FX_NOBJ)

enum { FX_FREE, FX_BURST, FX_FALL, FX_POP };

static struct {
	uint8_t kind;
	uint8_t frame;   // $7F:D800 for a burst, $7F:DD00 for a pop faller
	uint8_t step;    // $7F:DE00: which of the pop faller's four steps
	uint8_t code;    // the colour it was
	int16_t x;       // pixels
	int32_t y;       // 8.8, so a faller's velocity lands in it
	int16_t vy;      // 8.8
} fx[FX_MAX];

static void FxReset(void)
{
	memset(fx, 0, sizeof fx);
}

static void FxSpawn(unsigned kind, uint8_t code, int x, int y)
{
	// Bursts in fx[0..15], objects in fx[16..47], each searched from
	// its top slot down as the original's are.
	unsigned lo = kind == FX_BURST ? 0 : FX_NBURST;
	unsigned i = kind == FX_BURST ? FX_NBURST : FX_MAX;

	while (i-- > lo) {
		if (fx[i].kind != FX_FREE)
			continue;
		fx[i].kind = (uint8_t) kind;
		fx[i].frame = 1;
		fx[i].step = 0;
		fx[i].code = code;
		fx[i].x = (int16_t) x;
		fx[i].y = (int32_t) y << 8;
		// 80:DF38 throws the pop faller UPWARD; the plain faller
		// starts at 1/256 (80:DDE0..DDE4: the kind's 0, INC, into
		// the velocity word -- which also claims the slot, but is
		// the velocity 80:DE90 adds gravity to all the same).
		fx[i].vy = kind == FX_POP ? (int16_t) PB_FX_POP_VY : 1;
		return;
	}
	// The original searches its own table the same way and simply
	// does nothing when it is full (80:DDD9, 80:E156).
}

// One frame of every live object, before they are drawn -- the order
// 80:BD24/BD28 have it in.
static void FxStep(void)
{
	unsigned i;

	for (i = 0; i < FX_MAX; ++i) {
		if (fx[i].kind == FX_BURST) {
			// sub_00E18D: the frame counter wraps at
			// PB_FX_FRAMES and the slot is free again.
			if (++fx[i].frame >= PB_FX_FRAMES)
				fx[i].kind = FX_FREE;
		} else if (fx[i].kind == FX_FALL || fx[i].kind == FX_POP) {
			// 80:DE90: gravity into the velocity, velocity into
			// y, and gone once y passes the floor. A pop faller
			// takes the same arm with its animation in front of
			// it (80:DEAF -> sub_00DF79): eight frames a step,
			// four steps, round and round.
			if (fx[i].kind == FX_POP
			    && ++fx[i].frame >= PB_FX_POP_TICKS) {
				fx[i].frame = 0;
				fx[i].step = (uint8_t) ((fx[i].step + 1)
				                        & (PB_FX_POP_STEPS - 1));
			}
			fx[i].vy = (int16_t) (fx[i].vy + PB_FX_GRAVITY);
			fx[i].y += fx[i].vy;
			if (fx[i].y >= (int32_t) PB_FX_FLOOR)
				fx[i].kind = FX_FREE;
		}
	}
}

// `fall` draws the plain fallers alone, the rest the bursts and then the thrown
// creatures: fx104_replay.lua shows the fallers behind the launcher on the
// original and the creatures in front of it.
static void FxDrawKind(int fall)
{
	unsigned i, q, pass;

	// sub_00C4CB hides these slots for the pause ($80:C475's list).
	if (paused)
		return;
	for (pass = 0; pass < 2; ++pass)
	for (i = 0; i < FX_MAX; ++i) {
		int x = fx[i].x, y = (int) (fx[i].y >> 8);
		unsigned art, step;

		if ((fx[i].kind == FX_BURST) != (pass == 0)
		    || (fx[i].kind == FX_FALL) != (fall != 0))
			continue;

		if (fx[i].kind == FX_FALL) {
			DrawBall(fx[i].code, x, y);
			continue;
		}
		if (fx[i].kind == FX_POP) {
			// sub_00DF79's own art, not the ball's. Only ever a
			// colour, so code - 1 indexes it directly.
			art = (unsigned) (fx[i].code & 0xF) - 1u;
#ifdef PROF_CUMULATIVE
			++prof_frame_fx;
#endif
			{
				unsigned pal = BALL_PAL_BASE + pb_fx_row[art] * 16u;
				unsigned quad = pb_fx_pop[art][fx[i].step].quad;
				int hf = pb_fx_pop[art][fx[i].step].hf;
				int vf = pb_fx_pop[art][fx[i].step].vf;

				DrawQuadM(pb_fx_pop_cells[quad], x, y, pal, hf, vf,
				          RS_KEY(RS_FXPOP, quad, pal, hf, vf, 0));
			}
			continue;
		}
		if (fx[i].kind != FX_BURST)
			continue;
		// 80:E201: the frame picks the step, four frames each. The
		// code indexes the table straight -- a burst can be an
		// ORB's (85:E3F2 / 85:E435), past the eight colours.
		art = (unsigned) (fx[i].code & 0xF) - 1u;
		if (art >= PB_FX_CODES)
			continue;
		step = (unsigned) ((fx[i].frame - 2) >> 1) & 6u;
		step >>= 1;
		// One touch for the burst's quads (pass 36).
		{
			int bx0 = LP_FB_W, by0 = LP_FB_H, bx1 = -LP_FB_W, by1 = -LP_FB_H;

			rs_no_touch = 1;
			for (q = 0; q < PB_FX_QUARTERS; ++q) {
				unsigned v = pb_fx_var[art];
				unsigned quad = pb_fx_quad[v][step][q].quad;
				int qx, qy;

				if (quad >= PB_FX_NQUAD)
					continue;   // step 0 draws one sprite only
#ifdef PROF_CUMULATIVE
				++prof_frame_fx;
#endif
				qx = x + pb_fx_pos[step][q].dx;
				qy = y + pb_fx_pos[step][q].dy;
				if (qx < bx0)
					bx0 = qx;
				if (qy < by0)
					by0 = qy;
				if (qx + 16 > bx1)
					bx1 = qx + 16;
				if (qy + 16 > by1)
					by1 = qy + 16;
				{
					unsigned pal = BALL_PAL_BASE + pb_fx_row[art] * 16u;
					int hf = pb_fx_quad[v][step][q].hf;
					int vf = pb_fx_quad[v][step][q].vf;

					// 80:E293..E2A2: the last step's high-table byte is
					// $82, so its two middle sprites are 8x8.
					if (step == 3 && (q == 1 || q == 2))
						LP_FbSpriteF(pb_fx_cells[quad], 0, qx, qy, pal,
						             hf, vf);
					else
						DrawQuadM(pb_fx_cells[quad], qx, qy, pal, hf, vf,
						          RS_KEY(RS_FX, quad, pal, hf, vf, 0));
				}
			}
			rs_no_touch = 0;
			if (bx0 < bx1 && by0 < by1)
				LP_FbTouch(bx0, by0, bx1 - bx0, by1 - by0);
		}
	}
}

// The sweep took a bubble this frame: put its effect where it stood.
// Split out because the boss round sweeps too, and has no orbs.
// POPDIV (2026-09-07): of a popped group's creatures, one in LP_POP_DIV
// flies out -- never fewer than one, rounded up -- and they are the
// group's lowest bubbles. Decided once per sweep, when its first cell
// is taken, over the cells the sweep recorded (pb_sweep_t.cell, in the
// order it takes them); the bursts play for every bubble as before.
// A few sweeps run at once in versus (one a side), so the choice is
// kept per sweep.
#define POP_PICK_SLOTS 4
static const pb_sweep_t *pop_pick_sw[POP_PICK_SLOTS];
static uint32_t pop_pick_mask[POP_PICK_SLOTS][4];   // 128 cells

static int PopCreatureFlies(const pb_sweep_t *sw)
{
	unsigned slot, i, k, want, cur = sw->i ? (unsigned) sw->i - 1u : 0u;
	// POPVS (2026-09-07): in versus one creature a group, the lowest.
	int one = LP_POP_VS_ONE && in_vs;

	if ((LP_POP_DIV <= 1 && !one) || sw->n == 0 || sw->i == 0)
		return 1;
	for (slot = 0; slot < POP_PICK_SLOTS; ++slot)
		if (pop_pick_sw[slot] == sw)
			break;
	if (slot == POP_PICK_SLOTS) {
		slot = 0;
		while (slot < POP_PICK_SLOTS && pop_pick_sw[slot])
			++slot;
		if (slot == POP_PICK_SLOTS)
			slot = 0;
		pop_pick_sw[slot] = sw;
	}
	if (cur == 0) {
		// The first cell of a fresh sweep: choose. Rows grow
		// downward, so the lowest bubbles are the largest r; ties
		// keep the sweep's own order.
		uint8_t taken[PB_ROWS * PB_COLS];
		unsigned n = sw->n;

		if (n > sizeof taken)
			n = sizeof taken;
		memset(taken, 0, sizeof taken);
		memset(pop_pick_mask[slot], 0, sizeof pop_pick_mask[slot]);
		want = one ? 1u
		           : (n + (unsigned) LP_POP_DIV - 1u) / (unsigned) LP_POP_DIV;
		if (want < 1)
			want = 1;
		for (k = 0; k < want; ++k) {
			int best = -1;

			for (i = 0; i < n; ++i)
				if (!taken[i]
				    && (best < 0 || sw->cell[i].r > sw->cell[best].r))
					best = (int) i;
			if (best < 0)
				break;
			taken[best] = 1;
			pop_pick_mask[slot][best >> 5] |= 1u << (best & 31);
		}
	}
	if (cur >= 128u)
		return 1;
	return (pop_pick_mask[slot][cur >> 5] >> (cur & 31)) & 1u;
}

static void FxFromSwept(const pb_grid_t *grid, const pb_sweep_t *sw,
                        unsigned events)
{
	int x, y;

	if (!(events & (PB_EV_POP | PB_EV_DROP | PB_EV_FADE_POP)))
		return;
	x = PF_X + pf_dx + pb_cell_x(grid, sw->r, sw->c) - 6;
	y = pb_cell_y(sw->r) - 6;
	if (events & (PB_EV_POP | PB_EV_FADE_POP)) {
		// 80:A77E then 80:A782: the burst AND a copy of the bubble
		// thrown upward, both for the same popped cell. The fade's
		// take-away arm fires the same pair at 80:F44B/F44F.
		FxSpawn(FX_BURST, sw->code,
		        x + PB_FX_BURST_DX, y + PB_FX_BURST_DY);
		if (PopCreatureFlies(sw))
			FxSpawn(FX_POP, sw->code, x, y);
	} else {
		FxSpawn(FX_FALL, sw->code, x, y);
	}
}

// The sweep took a bubble this frame: put its effect where it stood.
// pb_cell_x/pb_cell_y still name that cell -- the stagger phase cannot
// change while a sweep runs -- and the position they give IS the
// original's own anchor for a faller ($80:DD78 + cell), with the burst
// two pixels left and one up of it.
static void FxFromSweep(const pb_game_t *g)
{
	int x, y;

	// 85:E3F2 and 85:E435: the bolt and the water put a burst on the
	// orb's OWN cell as their effect is armed. The flame does not.
	if ((g->events & PB_EV_ORB)
	    && (g->orb_code == 10 || g->orb_code == 11))
		FxSpawn(FX_BURST, g->orb_code,
		        PF_X + pf_dx
		        + pb_cell_x(&g->grid, g->orb_r, g->orb_c) - 6
		        + PB_FX_BURST_DX,
		        pb_cell_y(g->orb_r) - 6 + PB_FX_BURST_DY);
	// JP 80:A1DA: a wild ball goes off where it stopped.
	if (g->wild_land)
		FxSpawn(FX_BURST, PB_CODE_WILD,
		        PF_X + pf_dx
		        + pb_cell_x(&g->grid, g->stuck_r, g->stuck_c) - 6
		        + PB_FX_BURST_DX,
		        pb_cell_y(g->stuck_r) - 6 + PB_FX_BURST_DY);
	FxFromSwept(&g->grid, &g->sweep, g->events);
}

// ---------------------------------------------------------------------
// The launcher strip cache (versus only).
//
// The base wheel, the rotating pointer and the crew are 15 of versus's
// 25 ms of CPU, and on most frames they put down exactly the pixels
// they put down last frame: the crank only steps while an aim is held,
// the pointer only moves with the aim, and the crew's two script
// channels sit on steps lasting 8 to 120 frames. Measured with the H
// column of PROFILE=1, the whole lot is unchanged on 61-95% of
// side-frames, ~78% typical.
//
// So compose them once, keep the rectangle, and memcpy it back on a
// frame that changes none of their inputs. A transparent 4bpp blit
// costs about twenty-five times what memcpy costs a byte (docs/perf.md
// pass 3 measured both), which is what makes a copy of the same pixels
// so much cheaper than drawing them again.
//
// **The rectangle is not derived, it is reported.** LP_FbTrackBegin /
// LP_FbTrackEnd accumulate the same LP_FbTouch() calls the primitives
// already make, so the strip is exactly what was drawn -- a bound
// worked out on paper is one crew pose or one wheel angle away from
// clipping a pixel, and nothing on screen would say so.
//
// Nothing invalidates it by hand: ln_key_t carries every input the
// three draws read, and `gen` carries the image they were composed
// over, so a scene rebuild or a screen change drops it for free. That
// is the same contract the playfield cache keeps, and STRIPTEST=1
// checks it the same way.
#define LN_STRIP_W 128
#define LN_STRIP_H 96
#define GR_STRIP_W 128
#define GR_STRIP_H 56
#define HUD_STRIP_W 256
#define HUD_STRIP_H 16
// 32 since pass 25: the launcher key grew to 26 bytes, and its first
// build with the old 24 wrote two bytes past ln_strip[0].key into
// ln_strip[1].img -- the second launcher's image pointer, which only
// versus uses, so 1P's STRIPTEST stayed green while versus went red.
#define STRIP_KEY_MAX 32
// Beyond this many pixels a patch of the cached field is a rebuild by
// another name; ~90 canvas balls is 92 ms, and a quarter of the screen
// is about where the two cross.
#define SCENE_PATCH_MAX (96 * 96)

typedef struct {
	uint8_t *img;       // cap_w * cap_h, 4-aligned
	int16_t cap_w, cap_h;
	int16_t x, y, w, h; // what was actually kept
	uint8_t have, klen;
	uint8_t guard;      // its LP_FbGuard id (pass 23)
	uint8_t under;      // guards of the strips beneath it, a bit each:
	                    // its copies carry their pixels, so they are
	                    // not dirt to them (pass 24)
	uint8_t streak;     // consecutive misses, for the keep (pass 24)
	uint8_t pad;
	uint32_t promised;  // the strip_frame its rectangle was promised on
	uint32_t gen;       // LP_FbGen() when the frame last received it
	uint8_t key[STRIP_KEY_MAX];
} strip_t;

// Guard ids, one a strip.
enum { GD_LN0, GD_LN1, GD_GR0, GD_GR1, GD_HUD, GD_HY };

// Bumped once a frame at the top of DrawGameOnce(), so a promise made
// before this frame's clear can be told from a stale one.
static uint32_t strip_frame;

static uint8_t ln_strip_img[2][LN_STRIP_W * LN_STRIP_H]
	__attribute__((aligned(4)));
static uint8_t gr_strip_img[2][GR_STRIP_W * GR_STRIP_H]
	__attribute__((aligned(4)));
static uint8_t hud_strip_img[HUD_STRIP_W * HUD_STRIP_H]
	__attribute__((aligned(4)));
static strip_t ln_strip[2] = {
	{ ln_strip_img[0], LN_STRIP_W, LN_STRIP_H, 0, 0, 0, 0, 0, 0, GD_LN0, (1u << GD_GR0) | (1u << GD_HY), 0, 0, 0, 0, { 0 } },
	{ ln_strip_img[1], LN_STRIP_W, LN_STRIP_H, 0, 0, 0, 0, 0, 0, GD_LN1, 1u << GD_GR1, 0, 0, 0, 0, { 0 } },
};
// Inside each of those: the base wheel and the bubbles it draws over,
// which turn on the CRANK alone. The launcher strip misses whenever the
// crew steps, which is every eighth to tenth frame; the wheel only
// moves while an aim is held, so on most of those misses this one still
// hits and the 2.7 ms a side of wheel is a copy instead.
static strip_t gr_strip[2] = {
	{ gr_strip_img[0], GR_STRIP_W, GR_STRIP_H, 0, 0, 0, 0, 0, 0, GD_GR0, 0, 0, 0, 0, 0, { 0 } },
	{ gr_strip_img[1], GR_STRIP_W, GR_STRIP_H, 0, 0, 0, 0, 0, 0, GD_GR1, 0, 0, 0, 0, 0, { 0 } },
};
static strip_t hud_strip =
	{ hud_strip_img, HUD_STRIP_W, HUD_STRIP_H, 0, 0, 0, 0, 0, 0, GD_HUD, 0, 0, 0, 0, 0, { 0 } };
// The 1P hurry-up banner: five 16x16 pieces around PB_HY_X/PB_HY_Y
// (pass 13). Generous, so no pose can fall outside the cap.
#define HY_STRIP_W 128
#define HY_STRIP_H 48
static uint8_t hy_strip_img[HY_STRIP_W * HY_STRIP_H]
	__attribute__((aligned(4)));
static strip_t hy_strip =
	{ hy_strip_img, HY_STRIP_W, HY_STRIP_H, 0, 0, 0, 0, 0, 0, GD_HY, 1u << GD_GR0, 0, 0, 0, 0, { 0 } };

// Set by STRIPTEST=1's second pass, which composes the frame again with
// every strip forced to miss so the two can be compared.
#ifdef LP_STRIPTEST
static int strip_bypass;
#else
#define strip_bypass 0
#endif

// Both directions of the copy, in longwords. The rectangle is widened
// to a multiple of four either side (StripKeep), so the framebuffer
// offset, the row stride and the strip's own row length are all
// multiples of four and both pointers stay aligned -- which is worth
// having: the same lesson cost the whole-screen clear half its speed
// until pass 3 unrolled it (docs/perf.md).
LP_RAMLEAF static void StripCopy(uint8_t *dst, int dstep, const uint8_t *src,
                      int sstep, int w, int h)
{
	// Both edges longword-aligned (StripKeep). One loop for the whole
	// rectangle since pass 35: on the console a copy's cost is its
	// calls and setups, not its bytes (a data access is six cycles at
	// any width, PROFT=12), and a row at a time was a call and a DMA
	// setup a row.
	LP_FbCopy2D(dst, src, (unsigned) w, (unsigned) h, (unsigned) dstep,
	            (unsigned) sstep);
}

// The frame now holds this strip's image at its rectangle: arm the
// guard that will say whether anything lands on it.
static void StripArm(strip_t *s)
{
	LP_FbGuardArm(s->guard, s->x, s->y, s->w, s->h);
	s->gen = LP_FbGen();
}

// Restore a cached strip, or open the tracker and say it has to be
// drawn. A caller that gets 0 must end with StripKeep().
//
// Pass 23: a hit whose rectangle the frame already holds -- promised
// to this frame's clear (so the clear left it alone), no whole-surface
// rewrite since (LP_FbGen), and no draw inside it since the strip's
// own copy (the guard) -- is HELD: nothing is copied and nothing is
// touched, so the clear and the blit see nothing there either. On the
// console a versus frame spent 3.2 ms copying its two launcher strips
// back over pixels that were already there, and blitting them after.
static int StripHit(strip_t *s, const void *key, unsigned klen)
{
	int same = klen == s->klen && memcmp(key, s->key, klen) == 0;

	if (s->have && !strip_bypass && same) {
		s->streak = 0;
		if (s->promised == strip_frame && s->gen == LP_FbGen()) {
			int dx, dy, dw, dh;
			int d = LP_FbGuardDirty(s->guard, &dx, &dy, &dw, &dh);

			if (d == 0) {
				// Held. An enclosing strip still has to know
				// the extent.
				LP_FbTrackNote(s->x, s->y, s->w, s->h);
#ifdef LP_PROFILE
				++prof_held;
#endif
				return 1;
			}
			if (d > 0) {
				// Something landed on part of it -- the 1P
				// tracer's dots, a shot leaving -- so put that
				// part back from the image and no more. Out to
				// longwords in x, which the strip's own edges
				// already are.
				int x0 = dx & ~3, x1 = (dx + dw + 3) & ~3;

				if (x0 < s->x)
					x0 = s->x;
				if (x1 > s->x + s->w)
					x1 = s->x + s->w;
				StripCopy(LP_Fb() + (unsigned) dy * LP_FB_W + x0,
				          LP_FB_W,
				          s->img + (unsigned) (dy - s->y) * s->w
				              + (x0 - s->x),
				          s->w, x1 - x0, dh);
				LP_FbTouchSkip(s->under, x0, dy, x1 - x0, dh);
				LP_FbTrackNote(s->x, s->y, s->w, s->h);
				StripArm(s);
#ifdef LP_PROFILE
				++prof_held;
#endif
				return 1;
			}
		}
		StripCopy(LP_Fb() + (unsigned) s->y * LP_FB_W + s->x,
		          LP_FB_W, s->img, s->w, s->w, s->h);
		LP_FbTouchSkip(s->under, s->x, s->y, s->w, s->h);
		StripArm(s);
		return 1;
	}
	// A miss. The same key as last time with no image is the frame
	// after a streak of changes: the picture has settled, keep it.
	s->streak = same ? 0 : (uint8_t) (s->streak < 255u ? s->streak + 1u
	                                                     : 255u);
	LP_FbTrackBegin();
	return 0;
}

static void StripKeep(strip_t *s, const void *key, unsigned klen)
{
	int x, y, w, h;

	s->have = 0;
	LP_FbGuardDrop(s->guard);
	if (!LP_FbTrackEnd(&x, &y, &w, &h) || klen > STRIP_KEY_MAX)
		return;
	// The key is remembered whether or not the image is, so the frame
	// after a streak can tell it is the same as the last.
	memcpy(s->key, key, klen);
	s->klen = (uint8_t) klen;
	// The second consecutive miss and on: the picture is changing
	// every frame (an aim being held, the computer taking aim), and a
	// keep is a copy the next frame throws away. On the console the
	// keep of a versus launcher is about a millisecond (pass 24).
	if (s->streak > 1)
		return;
	// Out to a longword boundary on both edges, so every row of the
	// copy is aligned at both ends.
	w += x & 3;
	x &= ~3;
	w = (w + 3) & ~3;
	if (x + w > LP_FB_W)
		w = LP_FB_W - x;
	// And out to the clear's bands top and bottom (pass 23): the
	// clear honours a promise only in bands the rectangle covers
	// whole, and a held strip needs every one of its rows left alone.
	{
		int y1 = (y + h + 7) & ~7;

		y &= ~7;
		if (y1 > LP_FB_H)
			y1 = LP_FB_H;
		h = y1 - y;
	}
	if (w > s->cap_w || h > s->cap_h || (w & 3))
		return;
	StripCopy(s->img, w, LP_Fb() + (unsigned) y * LP_FB_W + x,
	          LP_FB_W, w, h);
	s->x = (int16_t) x;
	s->y = (int16_t) y;
	s->w = (int16_t) w;
	s->h = (int16_t) h;
	s->have = 1;
	StripArm(s);
}

// ---------------------------------------------------------------------
// The static half of a playing frame, cached.
//
// The wheel, the ceiling, the resting bubbles, the HUD and versus's
// three panels are all functions of state that changes when a ball
// lands, a colour pops or the crank steps -- not when a frame ticks.
// Redrawing them every frame was 17 ms in 1P and 42 in versus
// (docs/perf.md), nearly all of it spent reproducing the previous
// frame exactly.
//
// So they composite into an image of their own, and LP_FbClear()
// restores THAT instead of the plain backdrop. A frame that changes
// none of those inputs then costs the clear it was already paying and
// nothing more; the flying ball, the crew, the tracer, the cards and
// the versus banners still draw over the top every frame.
//
// Nothing invalidates the cache by hand. `scene_key_t` carries a copy
// of every input the static draw reads, and a rebuild happens when that
// copy stops matching -- so the only way to leave a stale pixel on
// screen is to draw from something the key does not hold, which is
// exactly what CACHETEST=1 below looks for. The base image is in the
// key too: any other screen that points the backdrop somewhere else
// has, by that act, invalidated the cache.
static uint8_t scene_img[LP_FB_W * LP_FB_H] __attribute__((aligned(4)));

// The round card, the clear banner, the bonus card, the game-over
// prompt and the hurry-up banner, reduced to the few numbers that decide
// which is up and what it says.
//
// They belong in the cache for the same reason the field does: a card is
// a hundred-odd cells composited every frame for two seconds, and it
// says the same thing on every one of them. What keeps the decision in
// the main loop is the SIDE EFFECTS -- the hurry-up beep fires on one
// frame in thirty, and that is not a drawing decision.
enum { CARD_NONE, CARD_ROUND, CARD_BONUS, CARD_CLEAR, CARD_OVER,
       CARD_HURRY, CARD_SPECIAL };

typedef struct {
	uint8_t kind;
	uint8_t val;    // the hurry-up step, or the round card's panel id
	uint16_t num;   // the round number, or the bonus card's seconds
} card_state_t;

static card_state_t scene_card;

typedef struct {
	const uint8_t *base;
	int16_t commit[2];
	uint8_t in_vs;
	uint8_t paused;    // the field is blanked while paused (sub_00C26E)
	uint8_t total[2];
	uint8_t tremble[2]; // the field's lift ($08A6): a change is a rebuild
	uint16_t vofs;     // $7FD184 where the backdrop scrolls (BdScrolls)
	pb_grid_t grid[2];
	card_state_t card;
} scene_key_t;

static scene_key_t scene_key;
static const uint8_t *scene_base;
static int scene_have;

// memcmp a byte at a time is two six-cycle accesses a byte on the
// console; the keys are aligned structs of a multiple of four bytes.
static int KeyEq(const void *a, const void *b, unsigned n)
{
	const uint32_t *x = (const uint32_t *) a, *y = (const uint32_t *) b;
	unsigned i;

	for (i = 0; i < n / 4; ++i)
		if (x[i] != y[i])
			return 0;
	return 1;
}

static void SceneKey(scene_key_t *k)
{
	// memcmp'd whole, so the padding has to be deterministic too.
	memset(k, 0, sizeof *k);
	k->base = scene_base;
	k->in_vs = (uint8_t) in_vs;
	k->paused = (uint8_t) paused;
	k->vofs = BdScrolls() ? bd_vofs : 0;
	k->card = scene_card;
	if (k->card.kind == CARD_HURRY) {
		// Drawn over the cache, not into it -- and its step changes
		// every thirtieth frame, which would otherwise be a rebuild
		// for something the cache does not hold.
		k->card.kind = CARD_NONE;
		k->card.val = 0;
		k->card.num = 0;
	}
	if (in_vs) {
		unsigned who;

		for (who = 0; who < 2; ++who) {
			pb_grid_t tmp;

			k->commit[who] = vs.commit[who];
			k->total[who] = vs.total[who];
			k->tremble[who] = LP_TREMBLE_FX ? vs.p[who].tremble : 0;
			k->grid[who] = *SceneGrid(&vs.p[who], &tmp);
		}
		return;
	}
	{
		pb_grid_t tmp;

		if (in_boss) {
			// The fight's own grid (pass 40), and its card as
			// BossSceneCard set it (pass 42).
			k->grid[0] = *SceneGridOf(&boss.grid, &boss.rain, &tmp);
			return;
		}
		k->tremble[0] = !LP_TREMBLE_FX ? 0 : game.tremble;
		k->grid[0] = *SceneGrid(&game, &tmp);
	}
}

// Whichever panel scene_card names, over the field.
//
// All of them sit clear of the wheel, the HUD and the win gems, which
// DrawGameOnce() paints after the cache -- so compositing them here,
// before those, leaves every overlap in the order it was.
static void DrawSceneCard(void)
{
	switch (scene_card.kind) {
	case CARD_ROUND:
		// A 1P card is ALWAYS panel 0 plus the round number, round
		// 100 included: sub_00EF83 leaves $BC zero unless $0824 is
		// set, and sub_00EFF5 draws panel $BC and then, while $BC is
		// zero, the number in $BA. FINAL ROUND (panel 1) is the
		// VERSUS card, for the last game of a match. The 1P original
		// has no READY? line either.
		DrawPanel(scene_card.val, PB_CD_CARD_ROW, PB_CD_CARD_COL);
		if (scene_card.num)
			DrawPanelNumber(scene_card.num);
		break;
	case CARD_BONUS:
		// The bonus card refreshes the backdrop under rows 9-16 as it
		// composites, so it takes the banner with it (sub_00F15A's
		// $BE == 0 path).
		DrawBonusCard(scene_card.num, pb_score_time(scene_card.num));
		break;
	case CARD_CLEAR:
		DrawPanel(2, PB_CD_CLEAR_ROW, PB_CD_CLEAR_COL);
		break;
	case CARD_SPECIAL:
		// sub_0C806A: the panel at shadow $0244, as the boss's is.
		DrawPanel(scene_card.val,
		          PB_CD_BONUS_SHADOW / PB_CD_SHADOW_PITCH,
		          (PB_CD_BONUS_SHADOW % PB_CD_SHADOW_PITCH) / 2);
		break;
	default:
		// CARD_HURRY is not one of these: see DrawHurryBanner().
		break;
	}
}

// The versus ROUND card (sub_00EF83's $0824 arm, from 80:BBC7..BBD9
// with $B0 = $0992, the match's round count): the same panel drawn
// twice, at shadow $0244 and $0264 -- eight cells left and right of
// the 1P card's $0254 -- each with the number when the panel is 0.
// Which panel is decided at 80:EFA5..EFC3: two humans get FINAL
// ROUND (panel 1) when $0992 - 1 == $0B42, the OPTION match length,
// i.e. on the last round the cap allows; with a computer in the
// match ($0ABC | $0ABE) the test is instead $0992 >= 4, the fourth
// round of a first-to-two. Neither card existed in the port until
// 2026-09-05.
static void DrawSceneCardVs(void)
{
	if (scene_card.kind != CARD_ROUND)
		return;
	DrawPanel(scene_card.val, PB_CD_CARD_ROW, PB_CD_CARD_COL - 8);
	DrawPanel(scene_card.val, PB_CD_CARD_ROW, PB_CD_CARD_COL + 8);
	if (scene_card.val == 0) {
		DrawPanelNumberAt(scene_card.num, 0x244);
		DrawPanelNumberAt(scene_card.num, 0x264);
	}
}

// The hurry-up banner, which does NOT go in the cache.
//
// Its pieces run to y 196 and the base wheel starts at 184, so the two
// overlap -- and the original draws the banner in OAM ($0902/$0904 are
// its attributes) over a wheel that is BG1 map cells, so the banner is
// on top. Cached, it would be composited before the wheel and end up
// underneath. It is twenty 8x8 cells; the ordering is worth more.
static void DrawHurryBanner(unsigned val)
{
	unsigned i;

	for (i = 0; i < 4; ++i)
		DrawHurryPiece(pb_hy_val4[val][i].dx,
		               pb_hy_val4[val][i].dy,
		               pb_hy_val4[val][i].quad,
		               pb_hy_val4[val][i].hf,
		               pb_hy_val4[val][i].vf,
		               pb_hy_val4[val][i].hide);
	if (val >= 2)
		DrawHurryPiece(pb_hy_val1[val].dx,
		               pb_hy_val1[val].dy,
		               pb_hy_val1[val].quad,
		               pb_hy_val1[val].hf,
		               pb_hy_val1[val].vf,
		               pb_hy_val1[val].hide);
}

// The hurry-up script's own step, from how long the launcher has been
// idle: 31 frames of banner then 31 of a digit (a step of n lasts n + 1,
// game.h), 6 down to 2, and a sixth banner step before the auto-fire (ROM
// script $80:EE23).
static unsigned HurryStep(unsigned idle)
{
	unsigned t = idle - PB_HURRY_WARN, step = t / (2 * PB_HURRY_STEP);

	if (LP_HURRY_HOLD && t >= PB_HURRY_STEP) {
		// HURRYHOLD (2026-09-07, user decision): the badge once,
		// then each digit held through the badge step that followed
		// it, to the auto-fire. The digits appear on the original's
		// frames; only the returns to the badge go.
		unsigned d = (t - PB_HURRY_STEP) / (2 * PB_HURRY_STEP);

		return d < 4 ? 6u - d : 2u;
	}
	return (t % (2 * PB_HURRY_STEP)) < PB_HURRY_STEP
	           ? 1u : (step < 5 ? 6u - step : 2u);
}

static int CardHitsClip(void);

// The static half. Under a patch's clip window (ScenePatchRect) the panels
// -- the gauges, the TOTAL panel, the card -- are drawn only if they reach
// the window (pass 47): they do not clip, and drawn anyway they reproduce
// pixels already there, but each patch rectangle paid for all of them,
// several ms in versus on the console. Their boxes are the ones
// ScenePatch restores when they change, which is their whole extent.
static void DrawSceneStatic(void)
{
	if (in_vs) {
		unsigned who;

		for (who = 0; who < 2; ++who) {
			LnSelect((int) who);
			DrawFieldCells(&vs.p[who]);
		}
		LnSelect(0);
		for (who = 0; who < 2; ++who) {
			int gx = (int) pb_vsg_col[who] * 8;

			if (ClipHits(gx, (PB_VSG_ROW_BOTTOM - PB_VSG_SEGS - 1) * 8,
			             gx + 8, (PB_VSG_ROW_BOTTOM + 1) * 8))
				DrawGauge(who, vs.commit[who]);
		}
		if (ClipHits(PB_VST_COL * 8,
		             PB_FR_BOTTOM_Y + (PB_VST_ROW - 1) * 8,
		             (PB_VST_COL + PB_VST_COLS) * 8,
		             PB_FR_BOTTOM_Y + (PB_VST_ROW + PB_VST_ROWS) * 8))
			DrawTotal(vs.total[0], vs.total[1]);
		if (ClipFull() || CardHitsClip())
			DrawSceneCardVs();
		return;
	}
	// pf_dy is this frame's tremble only once LnSelect has run for
	// the frame; 1P's other LnSelect(0) sits after the compose.
	LnSelect(0);
	if (in_boss) {
		DrawBossField();
		// ...and the card over it, its cells noted for BossCardOver.
		card_nrun = 0;
		card_rec_full = 0;
		card_rec = 1;
		DrawSceneCard();
		card_rec = 0;
		return;
	}
	DrawFieldCells(&game);
	if (ClipFull() || CardHitsClip())
		DrawSceneCard();
}

// Which of the 1P cards the fight has up, in DrawBoss's old order: the
// clear's three panels by its timer (80:BC77..BCC6), else the ROUND 100
// card while $098C runs (80:BB89/BBB7).
static void BossSceneCard(void)
{
	memset(&scene_card, 0, sizeof scene_card);
	if (boss.won) {
		if (boss_end_timer >= PB_CLEAR_COMPLETE) {
			// id 0x0D + the tier sub_0C8000 pays, so the panel
			// names the very number it awards.
			scene_card.kind = CARD_SPECIAL;
			scene_card.val = (uint8_t) (PB_CD_BONUS_PANEL
			    + pb_score_complete_tier(opt_diff, continues));
		} else if (boss_end_timer >= PB_CLEAR_BONUS) {
			scene_card.kind = CARD_BONUS;
			scene_card.num = (uint16_t) boss.seconds;
		} else if (boss_end_timer >= PB_CLEAR_BANNER) {
			scene_card.kind = CARD_CLEAR;
		}
	} else if (boss.intro > 0 && boss.intro <= PB_ROUND_CARD) {
		scene_card.kind = CARD_ROUND;
		scene_card.num = (uint16_t) (round_idx + 1);
	}
}

// The card's cells back over everything the frame drew after the cache.
// No touch: where nothing was drawn the frame already holds these bytes,
// and where something was, its own touch covers the rectangle.
static void BossCardOver(void)
{
	uint8_t *fb = LP_Fb();
	unsigned i;

	if (scene_card.kind == CARD_NONE)
		return;
	if (card_rec_full) {
		// More runs than the list holds: the card the plain way.
		DrawSceneCard();
		return;
	}
	for (i = 0; i < card_nrun; ++i) {
		int x = card_run[i].x, w = card_run[i].w, r;

		if (x < 0) {
			w += x;
			x = 0;
		}
		if (x + w > LP_FB_W)
			w = LP_FB_W - x;
		if (w <= 0)
			continue;
		for (r = 0; r < 8; ++r) {
			int y = card_run[i].y + r;
			unsigned o;

			if (y < 0 || y >= LP_FB_H)
				continue;
			o = (unsigned) y * LP_FB_W + (unsigned) x;
			LP_CopyWork(fb + o, scene_img + o, (unsigned) w);
		}
	}
#ifdef LP_CACHETEST
	// The plain card over the copy must change nothing.
	{
		uint32_t a = FbSum();

		DrawSceneCard();
		if (a != FbSum())
			cache_diff = 1;
	}
#endif
}

// Drop the cache without changing what is on screen: for a writer into
// backdrop_img that does not re-declare it (the profile overlay's bake).
static void SceneCacheDrop(void)
{
	scene_have = 0;
	++scene_gen;
}

// ---------------------------------------------------------------------
// Patching the cached field instead of rebuilding it.
//
// A rebuild repaints every resting bubble in both fields -- ~200 canvas
// balls, 92 ms, the worst frame in versus by a factor of five -- and
// nearly always because ONE of them landed. What actually changed is a
// handful of cells, so repaint the rectangle they cover and leave the
// rest of the image alone.
//
// **Clipping is what makes this exact.** A ball is 12x14 on a 12 px
// pitch, so it overlaps the two below it by two rows, and a rebuild
// paints them in (r, c) order. Repainting a ball unclipped would put it
// over a neighbour that a rebuild has on top. Clipped to the rectangle,
// every ball that reaches into it is repainted in the same order and
// not one pixel outside it moves -- so inside the rectangle the result
// is the rebuild's, and outside it nothing happened. CACHETEST=1
// compares exactly that.
//
// Anything but cells changing -- the compress, the stagger phase, a
// card, the gauge -- falls back to the rebuild.
typedef struct { int16_t x0, y0, x1, y1; } rect_t;

static void RectAdd(rect_t *r, int x0, int y0, int x1, int y1)
{
	if (r->x0 > r->x1) {
		r->x0 = (int16_t) x0;
		r->y0 = (int16_t) y0;
		r->x1 = (int16_t) x1;
		r->y1 = (int16_t) y1;
		return;
	}
	if (x0 < r->x0)
		r->x0 = (int16_t) x0;
	if (y0 < r->y0)
		r->y0 = (int16_t) y0;
	if (x1 > r->x1)
		r->x1 = (int16_t) x1;
	if (y1 > r->y1)
		r->y1 = (int16_t) y1;
}

static int RectHits(const rect_t *r, int x, int y, int w, int h)
{
	return x < r->x1 && x + w > r->x0 && y < r->y1 && y + h > r->y0;
}

// Restore the plain scene under one rectangle, then compose the static
// field back over it with the clip window set. Only the two expensive
// painters -- the canvas balls and the ceiling -- honour that window;
// the gauge, the TOTAL panel and the card are a few cells each and are
// simply drawn again, which reproduces the pixels they already have.
// That is the whole argument for why this equals a rebuild: inside the
// rectangle everything is repainted in the rebuild's own order, and
// outside it every painter is idempotent over an image that is already
// the rebuild's.
static void ScenePatchRect(const rect_t *r)
{
	int x = r->x0, y = r->y0, w = r->x1 - r->x0, h = r->y1 - r->y0;
	unsigned off = (unsigned) y * LP_FB_W + (unsigned) x;

	// The copies go through LP_FbCopy2D (on-chip, grouped longwords,
	// pass 38) rather than a memcpy a row (pass 57): a ceiling drop's
	// patch is a whole side, some 19 KB each way.
	LP_FbCopy2D(LP_Fb() + off, scene_base + off, (unsigned) w,
	            (unsigned) h, LP_FB_W, LP_FB_W);
	LP_FbTouch(x, y, w, h);
	ClipSet(r->x0, r->y0, r->x1, r->y1);
	DrawSceneStatic();
	ClipReset();
	LP_FbCopy2D(scene_img + off, LP_Fb() + off, (unsigned) w,
	            (unsigned) h, LP_FB_W, LP_FB_W);
	// scene_img IS the live backdrop: the page not written this
	// frame has to learn these rows changed under it too.
	LP_FbBackdropMark(x, y, w, h);
}

// The box a card covers, grown into r: its own draw run with DrawPanelCell
// measuring (every card is panel cells, and every cell opaque).
static void CardBox(const card_state_t *c, rect_t *r)
{
	card_state_t keep = scene_card;

	scene_card = *c;
	card_meas = 1;
	card_mx0 = 1;
	card_mx1 = 0;
	if (in_vs)
		DrawSceneCardVs();
	else
		DrawSceneCard();
	card_meas = 0;
	scene_card = keep;
	if (card_mx0 <= card_mx1)
		RectAdd(r, card_mx0, card_my0, card_mx1, card_my1);
}

// Does the card up now reach the clip window? (DrawSceneStatic, pass 47.)
static int CardHitsClip(void)
{
	rect_t r;

	r.x0 = 1;
	r.x1 = 0;
	CardBox(&scene_card, &r);
	return r.x0 <= r.x1 && ClipHits(r.x0, r.y0, r.x1, r.y1);
}

#ifdef LP_PROFILE
// The profile readout's own patch (ProfBake): the top h rows of the cached
// field brought up to date with a backdrop that changed under them. Only
// over a live cache on the plain backdrop; nonzero if it patched. The HUD
// strip sits in those rows and is dropped with them.
static int ScenePatchTop(int h)
{
	rect_t r;

	if (!scene_have || scene_base != backdrop_img
	    || LP_FbBackdropImage() != scene_img || BdScrolls())
		return 0;
	r.x0 = 0;
	r.y0 = 0;
	r.x1 = LP_FB_W;
	r.y1 = (int16_t) h;
	ScenePatchRect(&r);
	hud_strip.have = 0;
	return 1;
}
#endif

// Everything one side's static draw covers in either of two states of its
// grid (pass 47): its field's width from the ceiling's top down to the
// lowest of the two ceilings and the two lowest bubbles, at the side
// LnSelect left. The ceiling (PB_CL_X, PB_CL_COLS) sits inside the field.
static void GridBottom(const pb_grid_t *g, int *y1)
{
	int rr, c;

	for (rr = 0; rr < PB_ROWS; ++rr)
		for (c = 0; c < PB_ROW_CELLS(g, rr); ++c)
			if (g->cell[rr][c] != PB_EMPTY) {
				int yb = pb_cell_y(rr) - 6 + PB_CANVAS_H + pf_dy;

				if (yb > *y1)
					*y1 = yb;
				break;
			}
}

static void SideFieldBox(const pb_grid_t *a, const pb_grid_t *b, rect_t *r)
{
	unsigned ceil = a->ceil > b->ceil ? a->ceil : b->ceil;
	int y1 = PB_CL_TOP_Y + pf_dy + (int) ceil * PB_ROW_PITCH;

	GridBottom(a, &y1);
	GridBottom(b, &y1);
	r->x0 = 1;
	r->x1 = 0;
	RectAdd(r, PF_X + pf_dx - 8, PB_CL_TOP_Y + pf_dy,
	        PF_X + pf_dx + PB_FIELD_W + 8, y1);
}

#define SCENE_PATCH_RECTS 4

// Non-zero if the difference between the live state and the cached key
// is small enough to repaint rather than rebuild.
// The rectangles ScenePatch() decided on, for ScenePatchApply().
static rect_t patch_r[SCENE_PATCH_RECTS];
static unsigned patch_n;

static int ScenePatch(const scene_key_t *k)
{
	scene_key_t probe = *k;
	rect_t *r = patch_r;
	unsigned n = 0, sides = in_vs ? 2u : 1u, who, i;
	unsigned exempt = 0;   // rects free of SCENE_PATCH_MAX, a bit each

	// Compare with everything a rectangle can cover masked out: what
	// is left must match, or the change is not a local one.
	for (who = 0; who < 2; ++who) {
		probe.grid[who] = scene_key.grid[who];
		probe.commit[who] = scene_key.commit[who];
		probe.total[who] = scene_key.total[who];
	}
	probe.card = scene_key.card;
	if (memcmp(&probe, &scene_key, sizeof probe) != 0)
		return 0;

	for (who = 0; who < sides; ++who) {
		const pb_grid_t *a = &scene_key.grid[who];
		const pb_grid_t *b = &k->grid[who];
		int rr, c;

		// The compress moves every row of this side: a patch of the
		// side's whole field (pass 47). It was a rebuild of the whole
		// screen -- both fields in versus -- about 60 ms on the
		// console, every few shots.
		if (a->phase != b->phase || a->ceil != b->ceil) {
#ifdef LP_PROFILE
			prof_frame_drop |= (uint8_t) (1u << who);
#endif
			if (n == SCENE_PATCH_RECTS)
				return 0;
			LnSelect((int) who);
			SideFieldBox(a, b, &r[n]);
			exempt |= 1u << n;
			++n;
			continue;
		}
		if (memcmp(a, b, sizeof *a) == 0)
			continue;
		if (n == SCENE_PATCH_RECTS)
			return 0;
		r[n].x0 = 1;
		r[n].x1 = 0;
		LnSelect((int) who);
		for (rr = 0; rr < PB_ROWS; ++rr)
			for (c = 0; c < PB_ROW_CELLS(b, rr); ++c) {
				int bx, by;

				if (a->cell[rr][c] == b->cell[rr][c])
					continue;
				bx = PF_X + pf_dx + pb_cell_x(b, rr, c) - 6;
				by = pb_cell_y(rr) - 6 + pf_dy;
				RectAdd(&r[n], bx, by, bx + PB_CANVAS_W,
				        by + PB_CANVAS_H);
			}
		if (r[n].x0 <= r[n].x1)
			++n;
	}
	if (in_vs) {
		// A pop banks attack credit, which moves the gauge, and
		// the round tally moves the TOTAL panel. Both are fixed
		// rectangles and both SHRINK, so they have to be restored
		// before they are drawn again, not just overdrawn.
		for (who = 0; who < 2; ++who) {
			int x;

			if (k->commit[who] == scene_key.commit[who])
				continue;
			if (n == SCENE_PATCH_RECTS)
				return 0;
			x = (int) pb_vsg_col[who] * 8;
			r[n].x0 = 1;
			r[n].x1 = 0;
			RectAdd(&r[n], x,
			        (PB_VSG_ROW_BOTTOM - PB_VSG_SEGS - 1) * 8,
			        x + 8, (PB_VSG_ROW_BOTTOM + 1) * 8);
			++n;
		}
		if (k->total[0] != scene_key.total[0]
		    || k->total[1] != scene_key.total[1]) {
			int y0 = PB_FR_BOTTOM_Y + (PB_VST_ROW - 1) * 8;
			int x0 = PB_VST_COL * 8;

			if (n == SCENE_PATCH_RECTS)
				return 0;
			r[n].x0 = 1;
			r[n].x1 = 0;
			RectAdd(&r[n], x0, y0, x0 + PB_VST_COLS * 8,
			        y0 + (PB_VST_ROWS + 1) * 8);
			++n;
		}
	}
	// A card going up, coming down or changing (pass 44): the boxes of
	// the old card and the new one. Every card is opaque panel cells
	// drawn over the field, so the patch -- the plain scene restored
	// under the box, the field repainted clipped to it, the new card
	// over that -- is the rebuild inside the box, and nothing outside
	// it moved. A rebuild used to follow every card change: the end of
	// every round's intro, about 60 ms on the console.
	if (memcmp(&k->card, &scene_key.card, sizeof k->card) != 0) {
		rect_t cr;

		cr.x0 = 1;
		cr.x1 = 0;
		CardBox(&scene_key.card, &cr);
		CardBox(&k->card, &cr);
		if (cr.x0 <= cr.x1) {
			if (n == SCENE_PATCH_RECTS)
				return 0;
			exempt |= 1u << n;
			r[n++] = cr;
		}
	}
	if (!n)
		return 0;

	for (i = 0; i < n; ++i) {
		if (r[i].x0 < 0)
			r[i].x0 = 0;
		if (r[i].y0 < 0)
			r[i].y0 = 0;
		if (r[i].x1 > LP_FB_W)
			r[i].x1 = LP_FB_W;
		if (r[i].y1 > LP_FB_H)
			r[i].y1 = LP_FB_H;
		// A change spread over most of the field is a rebuild by
		// another name, and the rebuild is the simpler code. A card's
		// box and a compressed side's field are exempt: each is at
		// most a side of the screen, and patching it costs a fraction
		// of rebuilding the lot.
		if (!(exempt & (1u << i))
		    && (r[i].x1 - r[i].x0) * (r[i].y1 - r[i].y0)
		       > SCENE_PATCH_MAX)
			return 0;
	}

	patch_n = n;
	return 1;
}

// The second half, after the frame's clear (pass 29): the rectangles
// painted, and every strip the patch reached under dropped. The clear
// used to sit inside ScenePatch, which meant the pre-clear pass -- the
// promises and the releases -- could not run on a patch frame, and
// pass 25 had every strip stand down there instead: both launchers
// redrawn and re-kept on every landing, which is what the over lines
// showed the heavy frames carrying. Now a patch frame is an ordinary
// frame with a patch in it.
static void ScenePatchApply(const scene_key_t *k)
{
	const rect_t *r = patch_r;
	unsigned i;

	for (i = 0; i < patch_n; ++i) {
		unsigned s;

		ScenePatchRect(&r[i]);
		// The launcher strips compose over this image, so any of
		// them the patch reached under is stale. The HUD strip is
		// at y 16 and the field starts at 32, so it never is.
		for (s = 0; s < 2; ++s) {
			if (ln_strip[s].have
			    && RectHits(&r[i], ln_strip[s].x, ln_strip[s].y,
			                ln_strip[s].w, ln_strip[s].h))
				ln_strip[s].have = 0;
			if (gr_strip[s].have
			    && RectHits(&r[i], gr_strip[s].x, gr_strip[s].y,
			                gr_strip[s].w, gr_strip[s].h))
				gr_strip[s].have = 0;
		}
		// The hurry banner and the HUD row compose over it too.
		if (hy_strip.have
		    && RectHits(&r[i], hy_strip.x, hy_strip.y, hy_strip.w,
		                hy_strip.h))
			hy_strip.have = 0;
		if (hud_strip.have
		    && RectHits(&r[i], hud_strip.x, hud_strip.y, hud_strip.w,
		                hud_strip.h))
			hud_strip.have = 0;
	}
	LnSelect(0);
	scene_key = *k;
}

// The compare half of StripHit(): would this key restore the strip?
static int StripWouldHit(const strip_t *s, const void *key, unsigned klen)
{
	return s->have && !strip_bypass && klen == s->klen
	       && memcmp(key, s->key, klen) == 0;
}

// The versus HUD row's key: two scores that move when a colour pops
// and the win gems beside them, whose phase steps every fifth frame.
// Bytes, not a struct: a struct's padding is never written and the
// compare would read it.
static void VsHudKey(uint8_t hk[12])
{
	hk[0] = (uint8_t) vs.p[0].score;
	hk[1] = (uint8_t) (vs.p[0].score >> 8);
	hk[2] = (uint8_t) (vs.p[0].score >> 16);
	hk[3] = (uint8_t) (vs.p[0].score >> 24);
	hk[4] = (uint8_t) vs.p[1].score;
	hk[5] = (uint8_t) (vs.p[1].score >> 8);
	hk[6] = (uint8_t) (vs.p[1].score >> 16);
	hk[7] = (uint8_t) (vs.p[1].score >> 24);
	hk[8] = (uint8_t) vs.wins[0];
	hk[9] = (uint8_t) vs.wins[1];
	hk[10] = (uint8_t) vs_gem_phase;
	hk[11] = scene_gen;
}

// Pass 13 (docs/perf.md): a strip that is going to hit this frame is
// copied back whole over its rectangle, so the clear has no reason to
// restore the backdrop under it first. The launcher strips' keys and
// the HUD row's are computed here, before the clear, and the
// rectangles of the ones that will hit are promised to LP_FbClear().
// The same keys decide the same way when the strips are drawn, so what
// the clear leaves alone is exactly what the copies cover. Versus only
// -- 1P's launcher is uncached -- and not with a round-end banner up,
// when DrawLauncher stands its cache down.
// The 1P strips' keys, computed once before the clear (ClearSkipStrips)
// and again where the strips are consulted (DrawGameOnce), the same
// bytes both times.
static void GearKey1P(uint8_t gk[2])
{
	gk[0] = (uint8_t) GearPos();
	gk[1] = scene_gen;
}

static void HudKey1P(uint8_t hk[8])
{
	hk[0] = (uint8_t) game.score;
	hk[1] = (uint8_t) (game.score >> 8);
	hk[2] = (uint8_t) (game.score >> 16);
	hk[3] = (uint8_t) (game.score >> 24);
	hk[4] = (uint8_t) ch.bubbles;
	hk[5] = (uint8_t) (ch.bubbles >> 8);
	hk[6] = (uint8_t) in_ch;
	hk[7] = scene_gen;
}

static void HurryKey1P(uint8_t bk[6])
{
	bk[0] = (uint8_t) scene_card.val;
	bk[1] = (uint8_t) GearPos();
	bk[2] = game.loaded;
	bk[3] = game.next;
	bk[4] = scene_gen;
	bk[5] = (uint8_t) in_ch;
}

// Promise a strip's rectangle to this frame's clear, and remember on
// the strip that it was (StripHit's held path needs both).
static void StripPromise(strip_t *s)
{
#ifdef LP_CACHETEST
	// CACHETEST compares the frame after DrawGameOnce with a rebuild
	// of it; a launcher rectangle the clear left alone from the frame
	// before would differ from the rebuilt surface on every frame. No
	// promises there, so no holds: every strip is copied back and
	// its rectangle restored, and the field compare means what it
	// meant (pass 30).
	s->promised = 0;
#else
	s->promised = LP_FbClearSkip(s->x, s->y, s->w, s->h) ? strip_frame
	                                                      : 0;
#endif
}

// A strip that will NOT be restored this frame -- its key has moved,
// or it is not drawn at all -- but whose image the frame still holds
// (it was held or copied and nothing has rewritten the surface since)
// touches its rectangle before the clear, so the clear takes the old
// image back. Copy-every-frame had this for free: the copy was a
// touch. A held strip touches nothing, so the frame it stops has to
// say so, or the old crew stays under the new one and the banner that
// has just ended stays up (pass 24).
static void StripRelease(strip_t *s)
{
	int dx, dy, dw, dh;

	if (s->gen == LP_FbGen() && LP_FbGuardDirty(s->guard, &dx, &dy, &dw, &dh) >= 0) {
		// Quiet to the strips beneath: their promised rectangles are
		// not restored by this, so they are not dirt to them.
		LP_FbTouchSkip(s->under, s->x, s->y, s->w, s->h);
		LP_FbGuardDrop(s->guard);
	}
}

// A frame whose clear is the scene patch's or the rebuild's makes no
// promises: every strip's rectangle goes back to the backdrop. The
// patch rewrites the backdrop under the launcher and decides to patch
// after the pre-clear pass would have run; the rebuild restores the
// whole surface anyway. (Pass 25, kept from the pieces that went.)
static void StripsStandDown(void)
{
	unsigned who;

	for (who = 0; who < 2; ++who) {
		StripRelease(&ln_strip[who]);
		StripRelease(&gr_strip[who]);
	}
	StripRelease(&hud_strip);
	StripRelease(&hy_strip);
}

// Before the clear: promise the strips that will hit, release the ones
// that will not. A strip UNDER another (the wheel under the launcher,
// the banner between them) is promised only on a frame the one above
// hits: the copies above are quiet to its guard (`under`), so on a
// frame the launcher is redrawn its rectangle must come back from the
// backdrop and the wheel be copied whole, or the crew the launcher's
// last copy left over the wheel would stay.
static void ClearSkipStrips(void)
{
	uint8_t hk[12];
	unsigned who;

	if (!in_vs) {
		// 1P: the launcher strip (pass 23, as pass 17 had it, held
		// between aims), and beneath it the wheel strip and the
		// hurry banner strip; the HUD row on its own.
		uint8_t gk[2], bk[6], hk1[8];
		ln_key_t k;
		int ln_hit;

		LnSelect(0);
		LnKey(&k, 0, &game);
		ln_hit = StripWouldHit(&ln_strip[0], &k, sizeof k);
		if (ln_hit)
			StripPromise(&ln_strip[0]);
		else
			StripRelease(&ln_strip[0]);
		GearKey1P(gk);
		if (ln_hit && StripWouldHit(&gr_strip[0], gk, sizeof gk))
			StripPromise(&gr_strip[0]);
		else
			StripRelease(&gr_strip[0]);
		if (scene_card.kind == CARD_HURRY) {
			HurryKey1P(bk);
			if (ln_hit && StripWouldHit(&hy_strip, bk, sizeof bk))
				StripPromise(&hy_strip);
			else
				StripRelease(&hy_strip);
		} else {
			StripRelease(&hy_strip);
		}
		HudKey1P(hk1);
		if (StripWouldHit(&hud_strip, hk1, sizeof hk1))
			StripPromise(&hud_strip);
		else
			StripRelease(&hud_strip);
		return;
	}
	if (vs_banner >= 0) {
		// The strips stand down under a round-end banner.
		for (who = 0; who < 2; ++who) {
			StripRelease(&ln_strip[who]);
			StripRelease(&gr_strip[who]);
		}
		StripRelease(&hud_strip);
		return;
	}
	for (who = 0; who < 2; ++who) {
		ln_key_t k;

		LnSelect((int) who);
		LnKey(&k, who, &vs.p[who]);
		if (StripWouldHit(&ln_strip[who], &k, sizeof k)) {
			StripPromise(&ln_strip[who]);
		} else {
			StripRelease(&ln_strip[who]);
			// The wheel inside it is consulted on this miss and
			// copied whole (it is never promised in versus: the
			// launcher's copies are quiet to it).
			StripRelease(&gr_strip[who]);
		}
	}
	LnSelect(0);
	VsHudKey(hk);
	if (StripWouldHit(&hud_strip, hk, sizeof hk))
		StripPromise(&hud_strip);
	else
		StripRelease(&hud_strip);
}

#if defined(LP_PROFILE) && LP_PROFT == 15
// The 138 us of an 8x8 mask tile draw (PROFT=10), taken apart: two
// thousand of each part on the fine clock.
static void ProfBenchParts(void)
{
	rs_hdr_t *tile[14], *quad, *ball;
	uint32_t t0;
	unsigned k, i;
	volatile uintptr_t sink = 0;

	// Compose the entries once, through the painters themselves.
	for (i = 0; i < 14; ++i)
		DrawCellM(pb_gr_cells[i], 96 + (i & 7) * 8, 100 + (i >> 3) * 8,
		          FRAME_PAL_BASE + 3 * 16, 0, 0,
		          RS_KEY(RS_WHEEL, i, 0, 0, 0, 0));
	for (i = 0; i < 14; ++i)
		tile[i] = RsFind(RS_KEY(RS_WHEEL, i, 0, 0, 0, 0));
	DrawQuadM(pb_fx_cells[0], 32, 40, BALL_PAL_BASE, 0, 0,
	          RS_KEY(RS_FX, 0, BALL_PAL_BASE, 0, 0, 0));
	quad = RsFind(RS_KEY(RS_FX, 0, BALL_PAL_BASE, 0, 0, 0));
	DrawBall(1, 32, 80);
	ball = RsFind(RS_KEY(RS_BALL, 1, 0, 0, 0, 0));

	t0 = PROF_NOW();
	for (k = 0; k < 143; ++k)
		for (i = 0; i < 14; ++i)
			sink += (uintptr_t) RsFind(RS_KEY(RS_WHEEL, i, 0, 0, 0, 0));
	prof_parts[0] = PROF_US(PROF_NOW() - t0) / 2002u;

	rs_no_touch = 1;
	t0 = PROF_NOW();
	for (k = 0; k < 143; ++k)
		for (i = 0; i < 14; ++i)
			if (tile[i])
				RsDraw(tile[i], 96 + (i & 7) * 8, 100 + (i >> 3) * 8);
	prof_parts[1] = PROF_US(PROF_NOW() - t0) / 2002u;
	rs_no_touch = 0;

	// Two guards armed over the spot, as the launcher's are in play.
	LP_FbGuardArm(0, 64, 96, 128, 32);
	LP_FbGuardArm(1, 80, 100, 64, 16);
	t0 = PROF_NOW();
	for (k = 0; k < 2002; ++k)
		LP_FbTouch(96 + (int) (k & 7) * 8, 100, 8, 8);
	prof_parts[2] = PROF_US(PROF_NOW() - t0) / 2002u;
	LP_FbGuardDrop(0);
	LP_FbGuardDrop(1);
	t0 = PROF_NOW();
	for (k = 0; k < 2002; ++k)
		LP_FbTouch(96 + (int) (k & 7) * 8, 100, 8, 8);
	prof_parts[3] = PROF_US(PROF_NOW() - t0) / 2002u;

	rs_no_touch = 1;
	t0 = PROF_NOW();
	for (k = 0; k < 2002; ++k)
		if (quad)
			RsDraw(quad, 32 + (int) (k & 7) * 16, 40);
	prof_parts[4] = PROF_US(PROF_NOW() - t0) / 2002u;
	t0 = PROF_NOW();
	for (k = 0; k < 2002; ++k)
		if (ball)
			RsDraw(ball, 32 + (int) (k & 7) * 16, 80);
	prof_parts[5] = PROF_US(PROF_NOW() - t0) / 2002u;
	rs_no_touch = 0;
	(void) sink;
	LP_FbTouchAll();
}
#endif

#if defined(LP_PROFILE) && LP_PROFT == 14
static uint32_t ProfVramRun(const uint16_t *code, unsigned n,
                            const void *src, void *dst)
{
	void (*run)(void) = (void (*)(void)) (void *) rs_canvas;
	uint32_t t0;

	memcpy(rs_canvas, code, n * sizeof *code);
	t0 = PROF_NOW();
	__asm__ __volatile__("mov %1, r4\n\tmov %2, r5\n\tmov #64, r1\n\t"
	                     "jsr @%0\n\tnop"
	                     : : "r"(run), "r"(src), "r"(dst)
	                     : "r0", "r1", "r4", "r5", "pr", "memory");
	return PROF_NOW() - t0;
}

// The blit's question: a narrow span is eight row transfers, each
// with the DMAC's setup; would the CPU writing the rows itself be
// cheaper? Cycles per longword access into the page, then a band of
// eight rows both ways at two widths, in microseconds.
static void ProfBenchVram(void)
{
	static const uint16_t c_loads[] = { 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x71FF, 0x2118, 0x8BEC, 0x000B, 0x0009 };
	static const uint16_t c_stores[] = { 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x71FF, 0x2118, 0x8BDC, 0x000B, 0x0009 };
	uint8_t *page = LP_VideoBackPage();
	uint32_t t, t0;
	unsigned k;

	t = ProfVramRun(c_stores, sizeof c_stores / 2, scene_img, page);
	prof_vram[0] = t * 8u / 1024u;
	t = ProfVramRun(c_loads, sizeof c_loads / 2, page, LP_Fb());
	prof_vram[1] = t * 8u / 1024u;
	t0 = PROF_NOW();
	for (k = 0; k < 50; ++k)
		LP_FbCopy2D(page + 100 * LP_FB_W + 64, LP_Fb() + 100 * LP_FB_W + 64,
		            32, 8, LP_FB_W, LP_FB_W);
	prof_vram[2] = PROF_US(PROF_NOW() - t0) / 50u;
	t0 = PROF_NOW();
	LP_VideoBlitRowsBench(32, 8, 50);
	prof_vram[3] = PROF_US(PROF_NOW() - t0) / 50u;
	t0 = PROF_NOW();
	for (k = 0; k < 50; ++k)
		LP_FbCopy2D(page + 100 * LP_FB_W + 64, LP_Fb() + 100 * LP_FB_W + 64,
		            96, 8, LP_FB_W, LP_FB_W);
	prof_vram[4] = PROF_US(PROF_NOW() - t0) / 50u;
	t0 = PROF_NOW();
	LP_VideoBlitRowsBench(96, 8, 50);
	prof_vram[5] = PROF_US(PROF_NOW() - t0) / 50u;
	LP_FbTouchAll();
}
#endif

#if defined(LP_PROFILE) && LP_PROFT == 12
// One hand-assembled loop copied into the run-sprite canvas and run
// there 64 times over: r4 the source, r5 the destination, r1 the count.
// Returns fine-clock counts (8 CPU cycles each).
static uint32_t ProfBusRun(const uint16_t *code, unsigned n,
                           const void *src, void *dst)
{
	void (*run)(void) = (void (*)(void)) (void *) rs_canvas;
	uint32_t t0;

	memcpy(rs_canvas, code, n * sizeof *code);
	t0 = PROF_NOW();
	__asm__ __volatile__("mov %1, r4\n\tmov %2, r5\n\tmov #64, r1\n\t"
	                     "jsr @%0\n\tnop"
	                     : : "r"(run), "r"(src), "r"(dst)
	                     : "r0", "r1", "r4", "r5", "pr", "memory");
	return PROF_NOW() - t0;
}

// Cycles per access, instruction cost included, over 1024 accesses:
// sixteen a loop body, sixty-four loops. The source is the scene
// image (RAM) or the ball canvas art (ROM); the destination the frame.
static void ProfBenchBus(void)
{
	static const uint16_t c_loads[] = { 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x6046, 0x71FF, 0x2118, 0x8BEC, 0x000B, 0x0009 };
	static const uint16_t c_stores[] = { 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x2502, 0x7504, 0x71FF, 0x2118, 0x8BDC, 0x000B, 0x0009 };
	static const uint16_t c_copy[] = { 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x6046, 0x2502, 0x7504, 0x71FF, 0x2118, 0x8BCC, 0x000B, 0x0009 };
	static const uint16_t c_lb[] = { 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x6044, 0x71FF, 0x2118, 0x8BEC, 0x000B, 0x0009 };
	static const uint16_t c_lw[] = { 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x6045, 0x71FF, 0x2118, 0x8BEC, 0x000B, 0x0009 };
	uint32_t t;

	t = ProfBusRun(c_loads, sizeof c_loads / 2, scene_img, LP_Fb());
	prof_bus[0] = t * 8u / 1024u;
	t = ProfBusRun(c_stores, sizeof c_stores / 2, scene_img, LP_Fb());
	prof_bus[1] = t * 8u / 1024u;
	t = ProfBusRun(c_copy, sizeof c_copy / 2, scene_img, LP_Fb());
	prof_bus[2] = t * 8u / 1024u;
	t = ProfBusRun(c_loads, sizeof c_loads / 2, pb_ball_canvas, LP_Fb());
	prof_bus[3] = t * 8u / 1024u;
	t = ProfBusRun(c_lb, sizeof c_lb / 2, scene_img, LP_Fb());
	prof_bus[4] = t * 8u / 1024u;
	t = ProfBusRun(c_lw, sizeof c_lw / 2, scene_img, LP_Fb());
	prof_bus[5] = t * 8u / 1024u;
	LP_FbTouchAll();
}
#endif

#if defined(LP_PROFILE) && LP_PROFT == 10
// The primitives, timed where they run, with their touches: an 8x8
// tile as a mask sprite (K) and as a run sprite (R), a 16x16 quad as
// a mask sprite (Q) and through LP_FbSpriteF (S), a ball (B, a run
// sprite), and a 64x24 aligned StripCopy (P). Fourteen distinct
// sprites each, drawn in rounds, so the first round composes them and
// the rest copy; every estimate in docs/perf.md for this console has
// been off by two to four times, and this is the table to estimate
// from instead.
static void ProfBenchPrims(void)
{
	uint32_t t0;
	int k, i;

	t0 = PROF_NOW();
	for (k = 0; k < 143; ++k)
		for (i = 0; i < 14; ++i)
			DrawCellM(pb_gr_cells[i], 96 + (i & 7) * 8 + (i & 3),
			          100 + (i >> 3) * 8, FRAME_PAL_BASE + 3 * 16, 0, 0,
			          RS_KEY(RS_WHEEL, i, 0, 0, 0, 0));
	prof_prim[0] = PROF_US(PROF_NOW() - t0) / 2002u;

	t0 = PROF_NOW();
	for (k = 0; k < 143; ++k)
		for (i = 0; i < 14; ++i) {
			int x = 96 + (i & 7) * 8 + (i & 3), y = 120 + (i >> 3) * 8;
			unsigned al = (unsigned) x & 3u;
			uint32_t key = RS_KEY(RS_FX, 200 + i, 0, 0, 0, al);
			rs_hdr_t *r = RsFind(key);

			if (!r) {
				RsBegin();
				BakeCellTo(rs_canvas, RS_CW, RS_CH, pb_gr_cells[i],
				           (int) al, 0, FRAME_PAL_BASE + 3 * 16, 0, 0, 0);
				r = RsEnd(key, 8 + al, 8);
			}
			if (r)
				RsDraw(r, x - (int) al, y);
		}
	prof_prim[1] = PROF_US(PROF_NOW() - t0) / 2002u;

	t0 = PROF_NOW();
	for (k = 0; k < 143; ++k)
		for (i = 0; i < 14; ++i)
			DrawQuadM(pb_fx_cells[i], 32 + (i & 7) * 24 + (i & 3),
			          40 + (i >> 3) * 16, BALL_PAL_BASE, 0, 0,
			          RS_KEY(RS_FX, i, BALL_PAL_BASE, 0, 0, 0));
	prof_prim[2] = PROF_US(PROF_NOW() - t0) / 2002u;

	t0 = PROF_NOW();
	for (k = 0; k < 143; ++k)
		for (i = 0; i < 14; ++i)
			LP_FbSpriteF(pb_fx_cells[i], 1, 32 + (i & 7) * 24 + (i & 3),
			             40 + (i >> 3) * 16, BALL_PAL_BASE, 0, 0);
	prof_prim[3] = PROF_US(PROF_NOW() - t0) / 2002u;

	t0 = PROF_NOW();
	for (k = 0; k < 143; ++k)
		for (i = 0; i < 14; ++i)
			DrawBall((uint8_t) (1 + (i & 7)), 32 + (i & 7) * 24 + (i & 3),
			         80 + (i >> 3) * 16);
	prof_prim[4] = PROF_US(PROF_NOW() - t0) / 2002u;

	t0 = PROF_NOW();
	for (k = 0; k < 2002; ++k)
		StripCopy(LP_Fb() + 184 * LP_FB_W + 96, LP_FB_W,
		          scene_img + 184 * LP_FB_W + 96, LP_FB_W, 64, 24);
	prof_prim[5] = PROF_US(PROF_NOW() - t0) / 2002u;
	LP_FbTouchAll();
}
#endif

// The boss round's wheel, HUD row and launcher through the strips 1P
// keeps (pass 43), keyed off the fight's own state: the wheel and the
// bubbles that reach it on the crank and the generation (GearKey1P, as
// 1P), the HUD row on the score, and the pointer, the crew and the two
// balls on the launcher key. Until then all of it was drawn every frame,
// 4.3 ms on the console.
static void HudKeyBoss(uint8_t hk[8])
{
	hk[0] = (uint8_t) boss.score;
	hk[1] = (uint8_t) (boss.score >> 8);
	hk[2] = (uint8_t) (boss.score >> 16);
	hk[3] = (uint8_t) (boss.score >> 24);
	hk[4] = 0;
	hk[5] = 0;
	hk[6] = 2;   // never a 1P key: there [6] is in_ch, 0 or 1
	hk[7] = scene_gen;
}

// Does what was drawn under the strip this frame reach into it? Then it
// is not to be copied, held or kept (boss_under_t).
static int BossUnderHits(const strip_t *s, const boss_under_t *u)
{
	return s->have && u->on && u->x < s->x + s->w && u->x + u->w > s->x
	       && u->y < s->y + s->h && u->y + u->h > s->y;
}

static void BossUnderDrop(strip_t *s, int fallers)
{
	if (BossUnderHits(s, &boss_under_a)
	    || (fallers && BossUnderHits(s, &boss_under_b)))
		s->have = 0;
}

static void BossWheelHud(void)
{
	uint8_t gk[2], hk[8];

	GearKey1P(gk);
	BossUnderDrop(&gr_strip[0], 0);
	if (!StripHit(&gr_strip[0], gk, sizeof gk)) {
		DrawGear();
		DrawGearBallsOn(&boss.grid);
		StripKeep(&gr_strip[0], gk, sizeof gk);
		BossUnderDrop(&gr_strip[0], 0);
	}
	HudKeyBoss(hk);
	BossUnderDrop(&hud_strip, 0);
	if (!StripHit(&hud_strip, hk, sizeof hk)) {
		DrawHud(boss.score, 0);
		StripKeep(&hud_strip, hk, sizeof hk);
		BossUnderDrop(&hud_strip, 0);
	}
}

static void BossLauncherRaw(void)
{
	DrawArrow(boss.aim);
	LnDraw();
	LnDrawRest(&boss.shot, boss.loaded, boss.next, boss.slot_parked);
}

static void BossLauncher(void)
{
	ln_key_t k;

	// STRIPTEST's second pass draws fresh and leaves the sway alone,
	// as DrawLauncher does.
	if (strip_bypass) {
		BossLauncherRaw();
		return;
	}
	LnSwayStep();
	BossLnKey(&k);
	BossUnderDrop(&ln_strip[0], 1);
	if (StripHit(&ln_strip[0], &k, sizeof k))
		return;
	BossLauncherRaw();
	StripKeep(&ln_strip[0], &k, sizeof k);
	BossUnderDrop(&ln_strip[0], 1);
}

// Before the clear: the 1P promises, on the boss's keys.
static void ClearSkipStripsBoss(void)
{
	uint8_t gk[2], hk[8];
	ln_key_t k;
	int ln_hit;

	LnSelect(0);
	BossLnKey(&k);
	ln_hit = StripWouldHit(&ln_strip[0], &k, sizeof k);
	if (ln_hit)
		StripPromise(&ln_strip[0]);
	else
		StripRelease(&ln_strip[0]);
	GearKey1P(gk);
	if (ln_hit && StripWouldHit(&gr_strip[0], gk, sizeof gk))
		StripPromise(&gr_strip[0]);
	else
		StripRelease(&gr_strip[0]);
	StripRelease(&hy_strip);
	HudKeyBoss(hk);
	if (StripWouldHit(&hud_strip, hk, sizeof hk))
		StripPromise(&hud_strip);
	else
		StripRelease(&hud_strip);
}

// Before the clear.
static void ClearStrips(void)
{
	if (in_boss)
		ClearSkipStripsBoss();
	else
		ClearSkipStrips();
}

// The playfield cache's half of a frame: the clear, with the static field
// under it restored, patched or rebuilt. DrawGameOnce() and the boss
// round's DrawBoss() both start here (pass 40).
static void SceneCompose(void)
{
	const uint8_t *live = LP_FbBackdropImage();
	scene_key_t k;

	++strip_frame;
	if (live != scene_img) {
		scene_base = live;
		scene_have = 0;
		++scene_gen;
	}
	SceneKey(&k);
	if (scene_have && KeyEq(&k, &scene_key, sizeof k)) {
		ClearStrips();
		LP_FbClear();
		PROF_ADD(PF_CLEAR);
	} else if (scene_have && !strip_bypass && ScenePatch(&k)) {
#ifdef LP_PROFILE
		++prof_patch;
		prof_frame_kind = 1;
#endif
		ClearStrips();
		LP_FbClear();
		PROF_ADD(PF_CLEAR);
		ScenePatchApply(&k);
	} else {
#ifdef LP_PROFILE
		++prof_rebuild;
		prof_frame_kind = 2;
#endif
		// Compose over the plain backdrop, keep the result, then
		// go on drawing this frame into it.
		StripsStandDown();
		LP_FbBackdrop(scene_base);
		LP_FbClear();
		PROF_ADD(PF_CLEAR);
		// ...with the middle band scrolled first where the theme
		// animates (the plain backdrop is that band at rest).
		if (scene_base == backdrop_img)
			BdScrollCompose();
		DrawSceneStatic();
		memcpy(scene_img, LP_Fb(), sizeof scene_img);
		// Adopt, not set: the framebuffer IS this image already, so
		// the next clear has nothing outstanding to restore.
		LP_FbBackdropAdopt(scene_img);
		scene_key = k;
		scene_have = 1;
		++scene_gen;
	}
}

static void DrawGameOnce(void)
{
	SceneCompose();

	// Over the cached field, every frame: the wheel (which the crank
	// steps whenever an aim is held), the score (which changes on a
	// pop), the win gems (whose phase steps every fifth frame) and
	// the round-end banners (which move). All of them sit clear of
	// the bubbles, and DrawGearOver() repaints the few that could
	// reach the wheel.
	if (in_vs) {
		unsigned who;

		// The wheel is NOT drawn here in versus: it goes into the
		// launcher strip with the pointer and the crew, which is
		// the only way one cached rectangle can hold all three.
		// 1P keeps it here because its hurry-up banner reaches
		// y 196 over a wheel that starts at 184 and has to stay on
		// top -- versus has no hurry banner, so the order is free.
		//
		// The HUD row is the same trick on a much stiller subject:
		// two scores that move when a colour pops and the win gems
		// beside them, whose phase steps every fifth frame. One
		// strip across the row covers both sides and the gems.
		// Bytes, not a struct: a struct's padding is never written
		// and the compare would read it.
		uint8_t hk[12];

		VsHudKey(hk);
		if (!StripHit(&hud_strip, &hk, sizeof hk)) {
			for (who = 0; who < 2; ++who) {
				LnSelect((int) who);
				DrawHud(vs.p[who].score, (int) who);
			}
			LnSelect(0);
			for (who = 0; who < 2; ++who)
				DrawWins(who, vs.wins[who], vs_gem_phase);
			StripKeep(&hud_strip, &hk, sizeof hk);
		}
		LnSelect(0);
		if (vs_banner >= 0)
			for (who = 0; who < 2; ++who) {
				int bx, by;

				BannerPos(who, vs_banner_move[who],
				          vs_banner_t, &bx, &by);
				DrawBanner(vs_banner_kind[who], bx, by);
			}
	} else {
		// The wheel and the bubbles whose art reaches it, cached on
		// the crank alone as versus caches its pair (DrawLauncherRaw)
		// -- here, above the hurry banner, where 1P has always drawn
		// it. The crank steps only while an aim is held, so on most
		// frames this is a copy; scene_gen in the key has a rebuild
		// or a patch of the field recompose it. Console (pass 17):
		// the frame was 19.7 ms of work against a 16.7 ms field, and
		// the wheel was about 3 of them.
		uint8_t gk[2];

		GearKey1P(gk);
		// PROFILE: the wheel alone lands in O (spare otherwise).
		PROF_ADD(PF_FIELD);
		PROF_SUB_BEGIN();
		if (!StripHit(&gr_strip[0], gk, sizeof gk)) {
			PROF_SUB(PS_GHIT);
#ifdef PROF_CUMULATIVE
			++prof_gr_miss;
#endif
			// Pass 31 kept twenty-four composed faces of the wheel
			// here; pass 33 made the tiles cheap and took the 37 KB
			// back for the arena.
			DrawGear();
			DrawGearBalls(&game);
			PROF_SUB(PS_GDRAW);
			StripKeep(&gr_strip[0], gk, sizeof gk);
			PROF_SUB(PS_GKEEP);
		} else {
			PROF_SUB(PS_GHIT);
		}
		PROF_ADD(PF_OVL);
		// The HUD row -- the score, and in CHALLENGE the BUBBLE label
		// and its counter -- changes on a pop or a drop and on nothing
		// else, so it is a strip like versus's: redrawn on a miss,
		// copied otherwise. (Pass 13: CHALLENGE's counter alone was
		// 2-3 ms a frame, which is the difference between 32 and
		// 56-59 fps there.)
		{
			uint8_t hk[8];

			HudKey1P(hk);
			// 80:C00F..C013: demo 1 draws no HUD at all.
			if (!ht_on && !StripHit(&hud_strip, hk, sizeof hk)) {
				DrawHud(game.score, 0);
				if (in_ch)
					DrawHudChallenge(ch.bubbles);
				StripKeep(&hud_strip, hk, sizeof hk);
			}
		}
		if (scene_card.kind == CARD_HURRY) {
			// A strip too (pass 13): the idle round -- the one
			// case that sat at 29 fps -- had this drawn every
			// frame over the wheel. It stays drawn AFTER the wheel
			// and its bubbles, the original's order, so its key
			// carries what it may cover: the crank and the two
			// ball colours. Its step changes every thirtieth frame.
			uint8_t bk[6];

			HurryKey1P(bk);
			if (!StripHit(&hy_strip, bk, sizeof bk)) {
				DrawHurryBanner(scene_card.val);
				StripKeep(&hy_strip, bk, sizeof bk);
			}
		}
	}
	PROF_ADD(PF_FIELD);
}

// The cache self-test (CACHETEST=1). Every frame is composed twice --
// once as the game would, then again with the cache forcibly dropped --
// and the two framebuffers are checksummed. They must agree: if they
// do not, the static draw read something `scene_key_t` does not carry,
// which is the one way this can put a stale pixel on screen. A green
// bar across the top means the frames have all matched so far, a red
// one under it that at least one did not.
//
// It is the same discipline as BLITTEST=1, and for the same reason:
// the failure it looks for is invisible in a single screenshot.
#if defined(LP_CACHETEST) || defined(LP_STRIPTEST)
static uint32_t FbSum(void)
{
	const uint32_t *fb = (const uint32_t *) LP_Fb();
	uint32_t sum = 2166136261u;
	unsigned i;

	// A longword at a time, mixed by a rotate and an XOR: the byte-wise
	// FNV this used to be multiplied 57344 times a pass, and the SH-1
	// has no 32-bit multiply -- each one was a libgcc call, and the two
	// passes a frame put the test builds at four or five frames a
	// second. That is why STRIPTEST=1 "crawled" (docs/perf.md pass 17).
	for (i = 0; i < (unsigned) (LP_FB_W * LP_FB_H / 4); ++i) {
		sum ^= fb[i];
		sum = (sum << 5) | (sum >> 27);
		sum += 0x9E3779B9u;
	}
	return sum;
}
#endif
#ifdef LP_CACHETEST
static int cache_diff;
#endif

static void DrawGame(void)
{
	DrawGameOnce();
#ifdef LP_TREMBLE_MARK
	// TREMBLE=2: a marker for the emulator grabs: green while the field is lifted,
	// red on a dropped frame, so a grab says which frame it saw
	// whatever the field did.
	if (!in_vs && !in_boss) {
		int yy;

		LP_PalSet(0x02, RGB555(0, 31, 0));
		LP_PalSet(0x03, RGB555(31, 0, 0));
		LP_FbTouch(0, 0, 16, 8);
		for (yy = 0; yy < 8; ++yy)
			memset(LP_Fb() + LP_FB_W * yy,
			       game.tremble ? 0x02 : 0x03, 16);
	}
#endif
#ifdef LP_CACHETEST
	{
		uint32_t cached = FbSum();

		scene_have = 0;
		DrawGameOnce();
		if (cached != FbSum())
			cache_diff = 1;
		LP_PalSet(0x02, RGB555(0, 31, 0));
		LP_PalSet(0x03, RGB555(31, 0, 0));
		LP_FbTouch(0, 0, LP_FB_W, 4);
		memset(LP_Fb(), 0x02, LP_FB_W * 2);
		if (cache_diff)
			memset(LP_Fb() + LP_FB_W * 2, 0x03, LP_FB_W * 2);
	}
#endif
}

// The wheel, the bubbles whose art reaches it, the pointer and the crew
// -- in that order, which is the order the frame had them in before the
// cache moved the wheel down here.
static void DrawLauncherRaw(const pb_game_t *g)
{
	PROF_SUB_BEGIN();
	if (in_vs) {
		// The wheel and the bubbles over it, cached on the crank
		// alone. This is nested inside the launcher's own strip:
		// the tracker merges the inner rectangle into the outer
		// one, so the enclosing cache still covers it whether it
		// was drawn or copied.
		uint8_t gk[2];

		gk[0] = (uint8_t) GearPos();
		gk[1] = scene_gen;
		if (!StripHit(&gr_strip[ln_who], gk, sizeof gk)) {
			DrawGear();
			DrawGearBalls(g);
			StripKeep(&gr_strip[ln_who], gk, sizeof gk);
		}
	}
	PROF_SUB(PS_GEAR);
	DrawArrow(g->aim);
	PROF_SUB(PS_ARROW);
#ifdef PROF_CUMULATIVE
	++sub_draws[0];
#endif
	LnDraw();
	PROF_SUB(PS_CREW);
#ifdef PROF_CUMULATIVE
	++sub_draws[1];
#endif
	LnDrawRest(&g->shot, g->loaded, g->next, g->slot_parked);
	PROF_SUB(PS_REST);
}

static void DrawLauncher(const pb_game_t *g)
{
	strip_t *s;
	ln_key_t k;

	// STRIPTEST's second pass: everything fresh. Otherwise the dance
	// sways once here, whether or not the strip is drawn this frame.
	if (strip_bypass) {
		DrawLauncherRaw(g);
		return;
	}
	LnSwayStep();
	// The versus round-end banners are drawn into this rectangle by
	// the frame before it, so the cache stands down while one is up
	// rather than carrying the banner's own state in the key. 1P
	// caches too (pass 23, as pass 17 had it): held between aims, a
	// partial copy under the tracer, a recompose while the aim moves.
	// Pass 25 tried the recompose in pieces and the console read it
	// slower (docs/perf.md): the pieces' rectangles overlap, the
	// pointer's sits in the middle of the crew's, and erasing one
	// brought the others back.
	if (in_vs && vs_banner >= 0) {
		ln_strip[ln_who].have = 0;
		gr_strip[ln_who].have = 0;
		DrawLauncherRaw(g);
		return;
	}
	s = &ln_strip[ln_who];
	LnKey(&k, (unsigned) ln_who, g);
#ifdef LP_PROFILE
	++prof_lnall;
#endif
	PROF_SUB_BEGIN();
	if (StripHit(s, &k, sizeof k)) {
#ifdef LP_PROFILE
		++prof_lnhit;
#endif
		PROF_SUB(PS_STRIP);
		return;
	}
	DrawLauncherRaw(g);
	PROF_SUB_BEGIN();
	StripKeep(s, &k, sizeof k);
	PROF_SUB(PS_STRIP);
}

// Everything the original puts in OAM. The BG2 panels come between this
// and DrawGame: a sprite is above BG2 on the SNES, so the aim tracer
// runs over the ROUND card rather than under it.
// The orb effect's own sprite, while one is running: the flame's and
// the bolt's frames are piece lists (sub_05E654's first arm), the
// water a column of one tile repeated down from its head (85:E6A6),
// no more than PB_OFX_WATER_CAP of them and never below the screen.
static void OrbFxDraw(const pb_game_t *g)
{
	unsigned i;

	if (!g->orb_code)
		return;
	if (g->orb_code == 11) {
		// 85:E6BC..E6FD: $B2 counts down from $0A1E, one a side of each
		// sprite. The column ends in its rounded tile, half a sprite
		// back when the count ran out on the second decrement, unless
		// the eleven sprites or the screen ran out first.
		unsigned k = g->orb_fx_i, left = PB_OFX_WATER_CAP;
		int y = g->orb_fx_y;

		for (;;) {
			if (k-- == 0)
				break;
			if (y >= PB_OFX_WATER_END)
				return;
			LP_FbSpriteF(pb_ofx_cells[PB_OFX_WATER_QUAD], 1,
			             g->orb_fx_x + pf_dx, y,
			             BALL_PAL_BASE + PB_OFX_WATER_ROW * 16u,
			             g->orb_fx_flip, 0);
			y += PB_OFX_WATER_PITCH;
			if (--left == 0)
				return;
			if (k-- == 0) {
				y -= PB_OFX_WATER_PITCH / 2;
				break;
			}
		}
		if (y < PB_OFX_WATER_END)
			LP_FbSpriteF(pb_ofx_cells[PB_OFX_WATER_END_QUAD], 1,
			             g->orb_fx_x + pf_dx, y,
			             BALL_PAL_BASE + PB_OFX_WATER_ROW * 16u,
			             g->orb_fx_flip, 0);
		return;
	}
	{
		const pb_ofx_piece_t *pc;
		unsigned n, pal;

		if (g->orb_code == 9) {
			pc = pb_ofx_flame_pc[g->orb_fx_p];
			n = pb_ofx_flame_n[g->orb_fx_p];
			pal = OFX_PAL_BASE;
		} else {
			pc = pb_ofx_bolt_pc[g->orb_fx_p];
			n = pb_ofx_bolt_n[g->orb_fx_p];
			pal = BALL_PAL_BASE + PB_OFX_BOLT_ROW * 16u;
		}
		for (i = 0; i < n; ++i)
			LP_FbSpriteF(pb_ofx_cells[pc[i].quad], 1,
			             g->orb_fx_x + pf_dx + pc[i].dx,
			             g->orb_fx_y + pc[i].dy,
			             pal, pc[i].hf, pc[i].vf);
	}
}

// The garbage bubbles still on their way up. They are the ball's own
// sprite (80:DE83 takes $80:9E92, the same attr a faller does), at the
// cell's x with the mover's sway on it and its own y.
static void FlyDraw(const pb_grid_t *grid, const pb_rain_t *rn)
{
	unsigned i;

	if (!rn->busy)
		return;
	for (i = 0; i < PB_RAIN_CARS; ++i) {
		if (!rn->car[i].v)
			continue;
		DrawBall(rn->car[i].code,
		         PF_X + pf_dx
		         + pb_cell_x(grid, rn->car[i].r, rn->car[i].c)
		         - 6 + rn->car[i].dx,
		         rn->car[i].y);
	}
}

static void DrawSideSprites(const pb_game_t *g)
{
	// The aim tracer is 1P ONLY. loc_00BDC5 branches on the mode
	// $0824: the versus arm runs sub_00BE5F for player 0 and then for
	// player 2 and goes straight on, where the 1P arm follows its one
	// sub_00BE5F with `LDA $09FC / BEQ / JSL sub_009BC5` (80:BDE8) --
	// and sub_009BC5 is the only caller of the tracer in the ROM.
	// The SNES's own versus captures (lua/out/vs_play_*.png) show
	// no dotted line on either side, which is what sent us looking.
	//
	// $09FC itself is set to 1 at every mode entry (80:B8F7) and then
	// cleared unless the mode $0A6E is 1, i.e. 1P PLAY -- so in an
	// ordinary game it is always on. The attract demo (mode 0) keeps
	// it only while the round is below 0x33 and clears it as it steps
	// to the next round (80:B993); the port's attract replays one
	// recorded round, so it never reaches either case.
	// Paused (sub_00C4CB): the tracer, the carriers, the orb effects
	// and the balls are hidden; the crew, the pointer and the wheel
	// stay (lua/out/pause_10.png).
	if (!paused) {
		FlyDraw(&g->grid, &g->rain);
		// 80:FE59..FE5C: neither under a card.
		if (!panel_flag)
			DrawBubbleAnims(g);
	}
	PROF_ADD(PF_X1);

	// The launcher furniture -- in versus the wheel too -- then the
	// two ball sprites in front of it. The spare profiler slots split
	// exactly this, and in versus they collect BOTH sides, since the
	// caller runs the whole routine twice.
	DrawLauncher(g);
	PROF_ADD(PF_X2);
	LnDrawShot(&g->shot);
	// The orb effects over the launcher: fx104_replay.lua shows the water's
	// column in front of the crew on the original.
	if (!paused)
		OrbFxDraw(g);
	PROF_ADD(PF_X3);
	// The tracer last: its OAM entries (0..47) sit above the crew's
	// (groups 17-20, entries 68..83) and the balls' (64/65), so the
	// dots go over them -- and drawn after the launcher strip they
	// are never baked into a copy. Counted in X with the rest.
	if (!in_vs && tracer_on && !paused)
		DrawAimGuide(&g->grid, g->aim);
	PROF_ADD(PF_X1);
}

// ---------------------------------------------------------------------
// Attract demo 1's HOW TO PLAY panel (pb_howto.h). sub_05E970 builds a
// 32x32 BG3 map at $7F:E000 -- the 16x20 border block (sub_05EC9F) at
// col 23 row 4, the header picture at col 25 row 5, the body picture at
// col 24 row 8 -- and sends it to VRAM $5800; the captions (sub_05EAEF,
// the $8C:8094 script) rebuild the block with a new body picture and
// resend map rows 8..13. With every BG scrolled 64 px, map col c shows
// at x (c - 8) * 8, and a BG row shows a line up like every other BG
// here. The border and header go into the backdrop image once per
// bake; the body is repainted in place and the scene cache dropped.

#define HT_X(col) (((int) (col) - PB_HT_HOFS / 8) * 8)
#define HT_Y(row) ((int) (row) * 8 - 1)
#define HT_BODY_W 14

// The panel shares its map with the backdrop (VRAM $5800, 85:EA43): a panel
// word REPLACES the backdrop word, so its colour 0 shows CGRAM 0 and not
// the art. BD_PAL_BASE holds that colour here, so every pixel is written.

static void HtWord(uint8_t *dst, uint16_t v, int x, int y)
{
	unsigned n = v & 0x3FF;

	if (n == 0 || n > PB_HT_NCELLS)
		return;
	BakeCellTo(dst, LP_FB_W, BD_IMG_ROWS, pb_ht_cells[n - 1], x, y,
	           CARD_PAL_BASE, (v >> 14) & 1, (v >> 15) & 1, BD_PAL_BASE);
}

static void HtPicture(uint8_t *dst, unsigned pic, int col, int row)
{
	unsigned w = pb_ht_pic[pic - 1].w, h = pb_ht_pic[pic - 1].h;
	unsigned off = pb_ht_pic[pic - 1].off, r, c;

	for (r = 0; r < h; ++r)
		for (c = 0; c < w; ++c)
			HtWord(dst, pb_ht_words[off + r * w + c],
			       HT_X(col + (int) c), HT_Y(row + (int) r));
}

// sub_05EC9F: the border set's four words -- corner, top/bottom edge,
// left/right edge, interior -- with the far column h-flipped and the
// far row v-flipped (85:ECE9, 85:ED01).
static void HtBorder(uint8_t *dst)
{
	const uint16_t *set = pb_ht_words + pb_ht_pic[PB_HT_NPIC - 1].off;
	unsigned r, c;

	for (r = 0; r < PB_HT_BORDER_H; ++r)
		for (c = 0; c < PB_HT_BORDER_W; ++c) {
			unsigned idx = (c == 0 || c == PB_HT_BORDER_W - 1) ? 2 : 3;
			uint16_t v;

			if (r == 0 || r == PB_HT_BORDER_H - 1)
				idx -= 2;
			v = set[idx];
			if (c == PB_HT_BORDER_W - 1)
				v |= 0x4000;
			if (r == PB_HT_BORDER_H - 1)
				v |= 0x8000;
			HtWord(dst, v, HT_X(PB_HT_BORDER_COL + (int) c),
			       HT_Y(PB_HT_BORDER_ROW + (int) r));
		}
}

// sub_05EBC7's body: the interior everywhere the picture is not.
static void HtBodyBuild(unsigned pic)
{
	const uint16_t *set = pb_ht_words + pb_ht_pic[PB_HT_NPIC - 1].off;
	int x0 = HT_X(PB_HT_BODY_COL), y0 = HT_Y(PB_HT_BODY_ROW);
	unsigned r, c, w = 0, h = 0, off = 0, top = 0;

	if (pic) {
		w = pb_ht_pic[pic - 1].w;
		h = pb_ht_pic[pic - 1].h;
		off = pb_ht_pic[pic - 1].off;
		// JP centres each picture from a table (85:EBD8..EBE0); the
		// other images hold row 8 (85:EBF4).
		top = pb_ht_body_row[pic - 1] - PB_HT_BODY_ROW;
	}
	for (r = 0; r < PB_HT_BODY_ROWS; ++r)
		for (c = 0; c < HT_BODY_W; ++c)
			HtWord(backdrop_img,
			       (r >= top && r - top < h && c < w)
			           ? pb_ht_words[off + (r - top) * w + c]
			           : set[3],
			       x0 + (int) c * 8, y0 + (int) r * 8);
	SceneCacheDrop();
}

// Into the backdrop image, right after its bake (BackdropBuild): the
// original's whole block at the round start (85:EA3D..EA40, picture
// 0 = no body yet).
static void HtBake(void)
{
	HtBorder(backdrop_img);
	HtPicture(backdrop_img, PB_HT_HEADER_PIC, PB_HT_HEADER_COL,
	          PB_HT_HEADER_ROW);
	HtBodyBuild(0);
}

// sub_05E970's state: the caption script from its 60-frame lead
// (85:EA6B..EA80), palette 7's three colours over the card's
// (85:E990..E9A2: the same CGRAM words, so a card would show in these
// too) and the controller's OBJ palette 6 (85:E9A5..E9B1).
static void HtStart(void)
{
	unsigned i;

	ht_cap = 0;
	ht_left = PB_HT_FIRST_DELAY;
	ht_fire = 0;
	for (i = 0; i < 3; ++i)
		LP_PalSet(CARD_PAL_BASE + 1 + i, pb_ht_pal[i]);
	for (i = 0; i < 15; ++i)
		LP_PalSet(VSG_PAL_BASE + 1 + i, pb_ht_obj_pal[i]);
}

// sub_05EAEF, once a frame: sub_05ED30's button hold ($0A78: down by
// one, then six on a fire edge in $082A), then $0A76 counts down and
// at zero the next {picture, frames} of the script takes the body --
// or, past its end, nothing more (85:EB19).
static void HtFrame(uint16_t rise)
{
	if (ht_fire)
		--ht_fire;
	if (rise & 0x8080)
		ht_fire = PB_HT_FIRE_HOLD;
	if (ht_left && --ht_left == 0 && ht_cap < PB_HT_NCAPTION) {
		ht_left = pb_ht_caption[ht_cap].frames;
		HtBodyBuild(pb_ht_caption[ht_cap].pic);
		++ht_cap;
	}
}

// sub_05ED79: one sprite list from its anchor, each record an OAM
// entry (tile 0x180 + n, palette 6, the size bit) -- unscrolled, as
// they are built after sub_05EB89's shift.
static void HtDrawList(unsigned li, int ax, int ay)
{
	unsigned i;

	for (i = 0; i < pb_ht_list[li].n; ++i) {
		unsigned k = pb_ht_list[li].off + i;
		unsigned t = pb_ht_spr[k].tile;
		int x = ax + pb_ht_spr[k].dx, y = ay + pb_ht_spr[k].dy;

		if (pb_ht_spr[k].size16) {
			uint8_t q[4][32];

			memcpy(q[0], pb_ht_obj_cells[t], 32);
			memcpy(q[1], pb_ht_obj_cells[t + 1], 32);
			memcpy(q[2], pb_ht_obj_cells[t + 16], 32);
			memcpy(q[3], pb_ht_obj_cells[t + 17], 32);
			LP_FbSpriteF(q, 1, x, y, VSG_PAL_BASE, pb_ht_spr[k].hf,
			             pb_ht_spr[k].vf);
		} else {
			LP_FbSpriteF(pb_ht_obj_cells + t, 0, x, y, VSG_PAL_BASE,
			             pb_ht_spr[k].hf, pb_ht_spr[k].vf);
		}
	}
}

// sub_05ED30: the button, pressed while the hold runs, then the stick
// by the replay's own pad word -- Left before Right (85:ED5F..ED6A).
static void HtDrawController(void)
{
	HtDrawList(ht_fire ? PB_HT_FIRE_DOWN : PB_HT_FIRE_IDLE,
	           PB_HT_FIRE_X, PB_HT_FIRE_Y);
	HtDrawList((at_pl[0].held & 0x0200) ? PB_HT_STICK_LEFT
	           : (at_pl[0].held & 0x0100) ? PB_HT_STICK_RIGHT : PB_HT_STICK,
	           PB_HT_STICK_X, PB_HT_STICK_Y);
}

static void DrawGameSprites(void)
{
	if (in_vs) {
		unsigned who;

		for (who = 0; who < 2; ++who) {
			LnSelect((int) who);
			DrawSideSprites(&vs.p[who]);
		}
		// 80:EB87 runs the hurry script for each $0822, on each side's
		// own idle count and first step (sub_00EE9B). 80:ECC0 and ED13..ED2B
		// place it: $9BF8 plus $80:EC21[4] for 1P, and for 2P that anchor
		// mirrored ($B0 EOR $FF, less $CF) plus $80:EC21[6].
		for (who = 0; who < 2; ++who) {
			const pb_game_t *h = &vs.p[who];

			if (!paused && !vs.loser && !h->shot.active
			    && h->idle >= h->hurry_warn) {
				hy_ax = who ? 0xC8 : 0x08;
				hy_ay = who ? 0x9A : 0x9C;
				hy_pal = CrewPal(who);     // 80:ECA9, $0902,Y
				DrawHurryBanner(HurryStep(h->idle + PB_HURRY_WARN
				                          - h->hurry_warn));
				hy_ax = PB_HY_X;
				hy_ay = PB_HY_Y;
				hy_pal = BALL_PAL_BASE + 5 * 16;
			}
		}
		LnSelect(0);
		// Versus keeps the fallers on top for now, as its launcher strips
		// would cover them.
		FxDrawKind(1);
		FxDrawKind(0);
		return;
	}
	FxDrawKind(1);
	DrawSideSprites(&game);
	FxDrawKind(0);
	if (ht_on)
		HtDrawController();
}

// The strip self-test (STRIPTEST=1), the same discipline CACHETEST=1
// applies to the playfield cache and for the same reason: a strip
// restored from a key that does not carry everything its draws read
// puts a stale rectangle on screen, and one screenshot cannot tell.
//
// It composes the whole frame a second time with every strip AND the
// playfield cache forced to miss, and checksums both. A green bar means
// every frame has matched so far, a red one under it that some frame
// did not. It has to wrap DrawGame AND DrawGameSprites, because the
// launcher strip lives in the second of them.
#ifdef LP_STRIPTEST
static int strip_diff;
// Where the first difference was: the sum of every 8x8 block of the
// first pass, compared block by block after the second, and the first
// block that differs shown as two bars (row 5: 8 px a band down, row
// 6: 8 px a block across) so a screenshot says where to look.
static uint32_t sv_blocks[28 * 32], sv_blocks2[28 * 32];
static int sv_at = -1;

static void FbBlocks(uint32_t *out)
{
	const uint8_t *fb = LP_Fb();
	unsigned b, c, y, x;

	for (b = 0; b < 28; ++b)
		for (c = 0; c < 32; ++c) {
			uint32_t sum = 0;

			for (y = 0; y < 8; ++y)
				for (x = 0; x < 8; ++x)
					sum = (sum << 1 | sum >> 31)
					      ^ fb[(b * 8 + y) * LP_FB_W + c * 8 + x];
			out[b * 32 + c] = sum;
		}
}

static void StripVerify(void)
{
	uint32_t with = FbSum();

	FbBlocks(sv_blocks);

	// The playfield cache IS dropped for the second pass -- that is
	// what makes the pass check ScenePatch() as well -- and the
	// generation it bumps is put back BEFORE the sprite half. The
	// strips carry that generation in their own keys, so one KEPT
	// under a bumped one misses on the next frame's first pass, and
	// then both passes draw fresh and nothing can ever differ. That
	// is twice this test has been vacuous for exactly this reason:
	// first restoring the generation not at all, then restoring it
	// after the sprites rather than before. Both were found the same
	// way, by faulting the thing the test exists to catch -- a strip
	// kept two rows shorter than it was drawn -- and watching for
	// red. The rebuild leaves the same image, so the generation it
	// was composed over has not moved.
	uint8_t gen = scene_gen;

	strip_bypass = 1;
	scene_have = 0;
	if (in_boss) {
		// The boss round composes in one routine, which puts the
		// generation back itself between its two halves.
		sv_boss_gen = gen;
		DrawBoss();
	} else {
		DrawGame();
		scene_gen = gen;
		DrawGameSprites();
	}
	strip_bypass = 0;
	if (with != FbSum()) {
		strip_diff = 1;
		if (sv_at < 0) {
			unsigned i;

			FbBlocks(sv_blocks2);
			for (i = 0; i < 28 * 32; ++i)
				if (sv_blocks[i] != sv_blocks2[i]) {
					sv_at = (int) i;
					break;
				}
		}
	}
	LP_PalSet(0x02, RGB555(0, 31, 0));
	LP_PalSet(0x03, RGB555(31, 0, 0));
	LP_PalSet(0x0F, RGB555(31, 31, 31));
	LP_FbTouch(0, 0, LP_FB_W, 7);
	memset(LP_Fb(), 0x02, LP_FB_W * 2);
	if (strip_diff)
		memset(LP_Fb() + LP_FB_W * 2, 0x03, LP_FB_W * 2);
	if (sv_at >= 0) {
		memset(LP_Fb() + LP_FB_W * 4, 0x03, LP_FB_W * 3);
		memset(LP_Fb() + LP_FB_W * 5, 0x0F, (unsigned) (sv_at / 32) * 8u + 1u);
		memset(LP_Fb() + LP_FB_W * 6, 0x0F, (unsigned) (sv_at % 32) * 8u + 1u);
	}
}
#define STRIP_VERIFY() StripVerify()
#else
#define STRIP_VERIFY() ((void) 0)
#endif

// ---------------------------------------------------------------------
// Versus mode. The original's own structure: one frame runs both sides
// over $0822, a computer plays whichever side the OPPONENT? page put a
// level on, and the round ends the moment either loser bit is set.
//
// Still missing (docs/vs.md): the character card and the round tally,
// neither of which is traced yet.

// A decided round: the fade runs to the end of both fields, then the
// original waits 60 frames, credits the round and holds the banners for
// 180 (loc_00F365's own counts).
#define VS_END_PAUSE 60
#define VS_END_HOLD 180

// Pick each player's banner and how it arrives (sub_00F472, which rolls
// the motion out of the same RNG the deal uses), and credit the round.
//
// sub_00F9E3 drops the banner art and its sixteen colours over the misc
// OBJ sheet and OBJ palette row PB_VSB_PAL the moment the round is
// decided -- so the port takes the same ball palette row for it, and
// puts the row back when the next round starts.
static void VsBanners(void)
{
	unsigned who, draw, i;

	pb_vs_score_round(&vs);
	draw = vs.loser == (PB_VS_LOST_P1 | PB_VS_LOST_P2);
	for (i = 0; i < 16; ++i)
		LP_PalSet(BALL_PAL_BASE + PB_VSB_PAL * 16u + i,
		          pb_vsb_pal[draw][i]);
	for (who = 0; who < 2; ++who) {
		int lost = vs.loser & (who ? PB_VS_LOST_P2 : PB_VS_LOST_P1);

		vs_banner_kind[who] = (uint8_t) (draw ? PB_VSB_DRAW
		                                 : (lost ? PB_VSB_LOSE
		                                         : PB_VSB_WIN));
		vs_banner_move[who] = (uint8_t) (pb_rng_step(&rng) & 3u);  // 80:F484
	}
	vs_banner_t = 0;
	vs_banner = 1;
}

static void VsRoundReset(void)
{
	unsigned who;

	// JP 80:BAEC..BAF9: two humans get the song restarted every round; the
	// other images send nothing here (80:BB6C..BB71).
	if (PB_ROM_JP && !(vs.cpu[0] | vs.cpu[1]))
		LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_MUSIC_VS);

	for (who = 0; who < 2; ++who) {
		pb_ai_reset(&vs_ai[who]);
		LnSelect((int) who);
		LnReset();
	}
	LnSelect(0);
}

static void VsStart(int two_pads)
{
	in_vs = 1;
	vs_two_pads = two_pads;
	vs_end = 0;
	vs_banner = -1;
	pb_vs_match(&vs, 0, two_pads ? 0 : PB_VS_CPU_DEFAULT, &rng);
	// sub_0FA87B's two versus words, which pb_vs_match defaults to the
	// values 8F:A83D boots with.
	vs.opt = opt_cpu;
	vs.games = opt_games;
	// No pb_vs_round here: the deal is the round entry's, which for
	// a computer match comes after the character card (VC_DONE) and
	// for two humans after HANDICAP has set the levels the deal
	// reads. Dealing here too counted the first round as ROUND 2
	// (and ended matches a round early) until 2026-09-05.
	VsRoundReset();
	round_idx = 0;
	SceneBuild();
	pad_block = 1;   // 80:B936, the module's entry
}

// The attract's versus demo ($0A6E = 2, 80:8085..80BB): round 1 between
// two scripts. Two humans as far as the match goes ($0ABC = $0ABE = 0)
// on the HANDICAP levels as they stand; the demo's own fields, colours
// and garbage are pb_vs_round's (vs.demo).
static pb_vs_demo_t at_vs_demo;

static void AttractVsStart(void)
{
	unsigned who;

	for (who = 0; who < 2; ++who) {
		unsigned sc = who ? PB_DEMO_VS_P2 : PB_DEMO_VS_P1;

		at_vs_demo.field[who] = pb_vs_demo_field[who];
		at_vs_demo.rain[who] = pb_vs_demo_rain[who];
		at_vs_demo.deal[who] = pb_demo_colours + pb_demos[sc].coff;
		at_vs_demo.deal_n[who] = (uint8_t) pb_demos[sc].cn;
	}
	at_vs_demo.cells = PB_VS_DEMO_CELLS;
	at_vs_demo.rain_n = PB_VS_DEMO_RAIN;

	AttractStart(PB_DEMO_VS_P1);
	AttractPlayer(1, PB_DEMO_VS_P2);
	ht_on = 0;
	VsStart(1);
	vs.level[PB_VS_P1] = hc_level[0];
	vs.level[PB_VS_P2] = hc_level[1];
	vs.demo = &at_vs_demo;
	pb_vs_round(&vs);
	VsRoundReset();
	// US 80:BB6E..BB7C: a demo's round start sends $C5CF[$0824], the
	// versus song; JP's 80:BAEC sends it for any two humans, which
	// VsRoundReset has done.
	if (!PB_ROM_JP)
		MusicStart();
}

// Out of the versus demo, to RESULTS or the title.
static void AttractVsLeave(void)
{
	in_attract = 0;
	in_vs = 0;
	vs.demo = 0;
	vs_banner = -1;
	vs_end = 0;
	LnSelect(0);
}

static void VsFrame(unsigned in1, unsigned in2)
{
	unsigned in[2], who;

	in[0] = in1;
	in[1] = in2;
	// sub_05F44A's own clock: one step every PB_VSW_TICKS frames.
	if (++vs_gem_tick >= PB_VSW_TICKS) {
		vs_gem_tick = 0;
		vs_gem_phase = (vs_gem_phase + 1) % PB_VSW_PHASES;
	}
	for (who = 0; who < 2; ++who)
		if (vs.cpu[who])
			in[who] = pb_ai_frame(&vs_ai[who], &vs.p[who],
			                      vs.cpu[who], vs.opt,
			                      &rng);

	pb_vs_frame(&vs, in[0], in[1]);
	// 80:EBD9, each side's beep as a digit appears.
	for (who = 0; who < 2; ++who) {
		const pb_game_t *h = &vs.p[who];

		if (!vs.loser && !h->shot.active && h->idle >= h->hurry_warn
		    && (h->idle - h->hurry_warn) % (2 * PB_HURRY_STEP)
		       == PB_HURRY_STEP)
			LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_HURRY);
	}
#ifdef LP_REPLAY
	if ((vs.p[PB_VS_P1].events & PB_EV_RELOAD)
	    && rp_next < sizeof pb_replay_colours)
		vs.p[PB_VS_P1].next = pb_replay_colours[rp_next++];
	if (vs.p[PB_VS_P2].events & PB_EV_RELOAD)
		vs.p[PB_VS_P2].next = 1;
	if (PB_REPLAY_HOLD) {
		vs.p[PB_VS_P1].compress_in = 5;
		vs.p[PB_VS_P2].compress_in = 5;
	}
#endif
	++game_frame;
	// A bubble the sweep took this frame becomes a burst or a faller,
	// on the side it stood on -- LnSelect puts pf_dx where FxFromSweep
	// needs it.
	{
		unsigned who;

		for (who = 0; who < 2; ++who) {
			LnSelect((int) who);
			FxFromSweep(&vs.p[who]);
		}
		LnSelect(0);
	}
	FxStep();

	for (who = 0; who < 2; ++who) {
		const pb_game_t *g = &vs.p[who];

		LnSelect((int) who);
		// From the frame after the decision the play loop that reads
		// the pad (sub_00BE5F) no longer runs: the wheel stays still.
		LnFrame(vs.loser && !vs.decided ? 0u : in[who], g->aim,
		        g->events);
		// Both players' sounds, P1's first as the original's two runs
		// of sub_00BE5F have them. No site tests which player it is,
		// and they share slot 9, where a new effect stops the last.
		// The versus demo's round card sounds no more than a 1P
		// demo's (80:BBDD, 80:BBF4).
		RoundSounds(g, who ? SND_WHO_VS_P2 : SND_WHO_VS, in_attract, 1);
	}
	LnSelect(0);
	if (vs.decided)
		VsCrewDecided(vs.loser);
	// loc_00F365 -> 80:F371: however the round was decided.
	if (vs.decided)
		LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_VS_ROUND_END);
}

// The round music, which nothing was ever turning off.
//
// LP_MusicRound() starts it wherever a round starts -- eight sites, one
// per way into a round -- and there was no matching stop anywhere, so the
// stage track played on over the game-over prompt, the password, the
// continue screen, the results, the endings, the mode menu a match was
// left from and the title an attract demo ran out into.
//
// One stop for all of them, rather than eight more calls to keep in step
// with the eight starts: a frame that is not a ROUND silences it. The
// screens set their own flags, so a screen added later is covered by
// naming it here and nowhere else.
//
// A lost game counts as not-a-round from the frame the field is given up
// (`game.over` / `boss.over`), which is where the original's own lose
// sting plays; the attract demo is a round and keeps its music, and so is
// a versus round between the banners and the card that follows them.

#if defined(LP_PROFILE) && defined(LP_PROFLOG)
static unsigned GridBalls(const pb_grid_t *g)
{
	unsigned r, c, n = 0;

	for (r = 0; r < PB_ROWS; ++r)
		for (c = 0; c < PB_ROW_CELLS(g, r); ++c)
			if (g->cell[r][c] != PB_EMPTY)
				++n;
	return n;
}

// The ending's stage, for the record's `balls` (pass 48): 0..8, or 100
// for the short form, which has no stages.
static unsigned ProfLogEdStage(void)
{
#if PB_ED_SHORT
	if (ed.short_form)
		return 100;
#endif
	return ed.stage;
}

static unsigned ProfLogBalls(void)
{
	unsigned n;

	if (in_ending)
		return ProfLogEdStage();
	if (in_boss)
		return GridBalls(&boss.grid);
	if (in_vs) {
		n = GridBalls(&vs.p[0].grid) + GridBalls(&vs.p[1].grid);
		return n > 255 ? 255 : n;
	}
	return GridBalls(&game.grid);
}

// One side's aim, shot, garbage and hurry state into the window's counts.
static void ProfLogSide(const pb_game_t *g, unsigned who, uint8_t seen[4])
{
	if (g->aim != plog_last_aim[who])
		seen[0] = 1;
	plog_last_aim[who] = g->aim;
	if (g->shot.active)
		seen[1] = 1;
	if (g->rain.n || g->rain.busy)
		seen[2] = 1;
	if (!g->won && !g->over && !g->shot.active
	    && g->idle >= g->hurry_warn)
		seen[3] = 1;
}

// Once a committed frame, after the last phase is taken, so it costs none
// of them: what the frame was doing, for proflog.py to group the windows
// by (pass 39 for the fight, pass 45 for every mode).
static void ProfLogFrame(void)
{
	uint8_t seen[4] = { 0, 0, 0, 0 };
	unsigned i, card0 = plog_cur.card, fxon = 0;

	// The ending (pass 48): 16 and 32 together, which play never sets.
	if (in_ending) {
		plog_cur.flags |= 48;
		plog_frame_kind = 0;
		return;
	}
	if (prof_frame_kind)
		++plog_cur.patch;
	for (i = 0; i < FX_MAX; ++i)
		if (fx[i].kind != FX_FREE) {
			++plog_cur.fx;
			fxon = 1;
			break;
		}
	if (in_boss) {
		plog_cur.flags |= 1;
		if (boss.aim != plog_last_aim[0])
			seen[0] = 1;
		plog_last_aim[0] = boss.aim;
		seen[1] = boss.shot.active != 0;
		seen[2] = boss.rain.busy || boss.rain.n;
		seen[3] = !boss.shot.active && boss.idle >= PB_HURRY_WARN
		          && !boss.won;
		if (boss.won || (boss.intro > 0
		                 && boss.intro <= PB_ROUND_CARD))
			++plog_cur.card;
		if (boss.won)
			plog_cur.flags |= 2;
		if (boss.over)
			plog_cur.flags |= 4;
		if (boss.dying)
			plog_cur.flags |= 8;
	} else if (in_vs) {
		plog_cur.flags |= 16;
		ProfLogSide(&vs.p[0], 0, seen);
		ProfLogSide(&vs.p[1], 1, seen);
		if (scene_card.kind != CARD_NONE || vs_banner >= 0)
			++plog_cur.card;
		if (vs.loser)
			plog_cur.flags |= 2;
	} else {
		plog_cur.flags |= 32;
		if (in_ch)
			plog_cur.flags |= 64;
		if (in_attract)
			plog_cur.flags |= 128;
		ProfLogSide(&game, 0, seen);
		seen[3] = scene_card.kind == CARD_HURRY;
		if (scene_card.kind != CARD_NONE
		    && scene_card.kind != CARD_HURRY)
			++plog_cur.card;
		if (game.won)
			plog_cur.flags |= 2;
		if (game.over)
			plog_cur.flags |= 4;
	}
	plog_cur.aim = (uint8_t) (plog_cur.aim + seen[0]);
	plog_cur.shot = (uint8_t) (plog_cur.shot + seen[1]);
	plog_cur.rain = (uint8_t) (plog_cur.rain + seen[2]);
	plog_cur.hurry = (uint8_t) (plog_cur.hurry + seen[3]);
	// This frame, for ProfEnd to keep if it turns out the worst.
	plog_frame_kind = (uint8_t) ((prof_frame_kind & 3u)
	    | (fxon ? PLOG_W_FX : 0) | (seen[1] ? PLOG_W_SHOT : 0)
	    | (plog_cur.card != card0 ? PLOG_W_CARD : 0)
	    | (seen[2] ? PLOG_W_RAIN : 0) | (seen[0] ? PLOG_W_AIM : 0)
	    | (seen[3] ? PLOG_W_HURRY : 0));
}
#endif

#ifdef LP_AUTOPLAY
// AUTOPLAY=1 (Makefile): the cartridge plays the 1P game by itself from
// power-on, for a capture on the console -- the intro, the title, the
// menu's 1P PLAY and FROM THE BEGINNING, rounds 1 to 99, the boss, the
// ending and RESULTS -- and then leaves the title to its attract demos.
// The screens take their presses through their own input code (AutoPad
// stands in for the pad); the rounds are played by src/autoplay.c, whose
// search runs in the time each frame has spare (AutoThink). Nothing on
// the port is read. Not the original's: a test build, not one to ship.
#include "autoplay.h"

// Rounds 1-99 and round 100 never think at once, so they share the RAM
// (which is nearly all spoken for). Their fields lie alike up to the
// round copies, so the boss takes over round 99's `think`.
static union {
	pb_auto_t round;
	pb_autoboss_t boss;
} ap_mem;
#define ap_round ap_mem.round
#define ap_boss ap_mem.boss
static uint16_t ap_prev;        // the pad AutoPad gave last frame
static unsigned ap_screen;      // which screen that was (AP_*)...
static unsigned ap_wait;        // ...and for how many frames
static int ap_done;             // the ending has begun: hands off
static uint32_t ap_frame_t0;    // LP_ClockTicks() as this frame began
#ifdef LP_APSTATS
static uint16_t ap_continues;   // CONTINUE? screens answered (ApsWrite)
#endif

// How long each screen is left up before its press, in frames: long
// enough to be seen in the capture.
#define AP_TITLE_WAIT 180
#define AP_MENU_WAIT 75
#define AP_CONTINUE_WAIT 90
// The search's frames start at `think`; it adapts from there.
#define AP_THINK0 60
// The search stops at this line of the picture (a step of it takes a
// few lines at most), and never runs once the frame has had 7 ticks
// (14 ms): that frame is late already.
#define AP_LINE 176
#define AP_LATE_TICKS 7

enum { AP_NONE, AP_TITLE, AP_MENU, AP_CONTINUE, AP_OVER };

static uint16_t AutoPad(void)
{
	unsigned screen = AP_NONE, cursor = 0, want = 0, wait = 0;
	uint16_t press = 0;

	if (in_ending)
		ap_done = 1;
	if (ap_done)
		return 0;
	if (in_title && !title_hold) {
		screen = AP_TITLE;
		wait = AP_TITLE_WAIT;
		press = GAMEPAD_BTN_START;
	} else if (in_menu) {
		// Page 0 is 1P PLAY at 0, page 1 FROM THE BEGINNING at 0.
		screen = AP_MENU + 16u * mn_page;
		cursor = mn_cursor;
		wait = AP_MENU_WAIT;
		press = GAMEPAD_BTN_A;
	} else if (in_vscontinue && vq_over) {
		// Credits spent (they should not be): the GAME OVER form,
		// RESULTS and the title -- and the game again from round 1.
		screen = AP_OVER;
		wait = AP_CONTINUE_WAIT;
		press = GAMEPAD_BTN_A;
	} else if (in_vscontinue && !vq_hold) {
		// A round lost: CONTINUE? YES.
		screen = AP_CONTINUE;
		cursor = vq_cursor;
		wait = AP_CONTINUE_WAIT;
		press = GAMEPAD_BTN_A;
	}
	if (screen != ap_screen) {
#ifdef LP_APSTATS
		if (screen == AP_CONTINUE)
			++ap_continues;
#endif
		ap_screen = screen;
		ap_wait = 0;
	}
	if (screen == AP_NONE)
		return 0;
	++ap_wait;
	// The cursor to the first item, a step every 20 frames, first.
	if (cursor != want)
		return (ap_wait % 20u) == 10u ? GAMEPAD_BTN_UP : 0;
	return ap_wait == wait ? press : 0;
}

// The search, in what is left of the frame once it is drawn: until the
// raster reaches AP_LINE (or from vsync on, before the picture starts).
#ifdef LP_APSTATS
// APSTATS=1 (Makefile): what the autoplay's search gets on this machine,
// into SRAM where PROFLOG's log would go (LP_SAVE_OFF_PROFLOG), rewritten
// once a second, so a console session can be played, dumped and read
// (tools/apstats.py). Big-endian, as everything the SH-1 writes. The
// counts start from zero at every power-on.
#define APS_MAGIC 0x50424150u   // "PBAP"
#define APS_VERSION 1

typedef struct {
	uint32_t magic;
	uint16_t version, size;
	uint32_t frames;        // round frames AutoThink ran on
	uint32_t think_frames;  // ...that ran a step of the search or more
	uint32_t starved;       // ...that had a search waiting and ran none
	uint32_t steps;         // search steps, all told
	uint32_t decisions;     // shots decided (pb_auto_stats)
	uint32_t worst;         // the most steps one decision took
	uint32_t cuts[PB_AUTO_DRIVE + 1];   // deadlines met mid-search, by phase
	uint16_t continues;     // CONTINUE? screens the autoplay answered
	uint16_t round;         // the furthest round reached, 1-based
} aps_t;

static aps_t aps;
static unsigned aps_tick;

static void ApsWrite(void)
{
	unsigned i;

	aps.magic = APS_MAGIC;
	aps.version = APS_VERSION;
	aps.size = sizeof aps;
	aps.continues = ap_continues;
	aps.decisions = pb_auto_stats.decisions;
	aps.worst = pb_auto_stats.worst;
	for (i = 0; i <= PB_AUTO_DRIVE; ++i)
		aps.cuts[i] = pb_auto_stats.cuts[i];
	LP_SaveRaw(LP_SAVE_OFF_PROFLOG, &aps, sizeof aps);
}
#endif

static void AutoThink(void)
{
#ifdef LP_APSTATS
	unsigned phase = in_boss ? ap_boss.phase : ap_round.phase;
	uint32_t n = 0;
#endif

	for (;;) {
		int line = LP_VideoLine();

		if (LP_ClockTicks() - ap_frame_t0 >= AP_LATE_TICKS)
			break;
		if (line >= AP_LINE)
			break;
		if (in_boss ? !pb_autoboss_step(&ap_boss)
		            : !pb_auto_step(&ap_round))
			break;
#ifdef LP_APSTATS
		++n;
#endif
	}
#ifdef LP_APSTATS
	++aps.frames;
	aps.steps += n;
	if (n)
		++aps.think_frames;
	else if (phase >= PB_AUTO_BASE && phase < PB_AUTO_DRIVE)
		++aps.starved;
	if ((unsigned) round_idx + 1u > aps.round)
		aps.round = (uint16_t) ((unsigned) round_idx + 1u);
	if (++aps_tick >= 60) {
		aps_tick = 0;
		ApsWrite();
	}
#endif
}
#endif

int main(void)
{
	LP_TRACE(1);

	LP_VideoInit();

	LP_TRACE(2);

	LP_InputInit();
	LP_SoundInit();
	LP_SoundBankInstall();
	LP_ClockInit();
	// On a console the clock moves onto ITU2's free-running count, so the
	// ticks the BIOS holds off in bios_vsync() are not lost to the music
	// (lp_clock.c).
	LP_ClockCalibrate();
#if defined(LP_PROFILE) && LP_PROFT == 4
	// After the clock, which it times with.
	ProfBenchArrow();
#endif
#if defined(LP_PROFILE) && LP_PROFT == 10
	ProfBenchPrims();
#endif
#if defined(LP_PROFILE) && LP_PROFT == 12
	ProfBenchBus();
#endif
#if defined(LP_PROFILE) && LP_PROFT == 14
	ProfBenchVram();
#endif
#if defined(LP_PROFILE) && LP_PROFT == 15
	ProfBenchParts();
#endif
#if defined(LP_PROFILE) && LP_PROFT == 11
	// The blit sends a band's span as eight row transfers (one per
	// row) unless the span is 192 px or wider; the clear restores a
	// span's eight rows with LP_CopyEq. What one transfer and one
	// copy cost is what decides both.
	{
		static const unsigned words[4] = { 8, 32, 128, 1024 };
		uint32_t t0;
		unsigned k, r;

		for (k = 0; k < 4; ++k) {
			t0 = PROF_NOW();
			LP_VideoDmaBench(words[k], 200);
			prof_dma[k] = PROF_US(PROF_NOW() - t0) / 200u;
		}
		t0 = PROF_NOW();
		for (r = 0; r < 2000; ++r)
			LP_CopyEq(LP_Fb() + 100 * LP_FB_W, scene_img + 100 * LP_FB_W,
			          256);
		prof_dma[4] = PROF_US(PROF_NOW() - t0) / 2000u;
		t0 = PROF_NOW();
		for (r = 0; r < 500; ++r)
			LP_CopyEq(LP_Fb() + 100 * LP_FB_W, scene_img + 100 * LP_FB_W,
			          2048);
		prof_dma[5] = PROF_US(PROF_NOW() - t0) / 500u;
		LP_FbTouchAll();
	}
#endif
	ProgressLoad();
	CtlReset();
	CtlLoad();
	pw_credits = PW_CREDITS_DEFAULT;

	LP_TRACE(3);

#ifdef LP_BLITTEST
	{
		// Same script both ways; the two numbers must agree. Then
		// the two pointer routines timed alone: microseconds a draw
		// over all 128 aims, two hundred rounds each (pass 27).
		char s[32];
		uint32_t now = BlitTestRun(0);
		uint32_t was = BlitTestRun(1);
		uint32_t t0, ta, tr;
		int rnd, aim;

		t0 = LP_ClockTicks();
		for (rnd = 0; rnd < 200; ++rnd)
			for (aim = -64; aim < 64; ++aim)
				DrawArrow(aim);
		ta = LP_ClockTicks() - t0;
		t0 = LP_ClockTicks();
		for (rnd = 0; rnd < 200; ++rnd)
			for (aim = -64; aim < 64; ++aim)
				RefArrow(aim);
		tr = LP_ClockTicks() - t0;
		// One checksum shown when they agree, both when they do not,
		// so the two timings fit on the row.
		if (was == now)
			snprintf(s, sizeof s, "%08lX OK A%lu R%lu", (unsigned long) was,
			         (unsigned long) (PROF_US(ta) / 25600u),
			         (unsigned long) (PROF_US(tr) / 25600u));
		else
		snprintf(s, sizeof s, "%08lX %08lX %s A%lu R%lu",
		         (unsigned long) was, (unsigned long) now,
		         was == now ? "OK" : "DIFF",
		         (unsigned long) (PROF_US(ta) / 25600u),
		         (unsigned long) (PROF_US(tr) / 25600u));
		for (;;) {
			unsigned i;

			LP_FbClear();
			for (i = 0; i < 4; ++i)
				LP_PalSet(CARD_PAL_BASE + i,
				          RGB555(31, 31, 31));
			DrawFontText(s, 24, 108, CARD_PAL_BASE);
			LP_VideoPresent();
		}
	}
#endif

#ifdef LP_VSPLAY
	// SCENE=vs: straight into a match, no menu and no character card,
	// so the versus-only strip caches can be exercised (STRIPTEST=1).
	VsStart(0);
#if defined(LP_REPLAY) && PB_REPLAY_HOLD == 2
	// Two humans, 2P idle, on the fields the original dealt.
	pb_vs_match(&vs, 0, 0, &rng);
	vs.opt = opt_cpu;
	vs.games = opt_games;
	vs_two_pads = 0;
#endif
	pb_vs_round(&vs);
#if defined(LP_REPLAY) && PB_REPLAY_HOLD == 2
	{
		unsigned k, w;

		for (w = 0; w < 2; ++w) {
			pb_game_t *p = &vs.p[w ? PB_VS_P2 : PB_VS_P1];

			pb_grid_clear(&p->grid);
			for (k = 0; k < (w ? PB_REPLAY_CELLS2 : PB_REPLAY_CELLS); ++k) {
				const uint8_t *e = w ? pb_replay_field2[k]
				                     : pb_replay_field[k];

				p->grid.cell[e[0]][e[1]] = e[2];
			}
			pb_game_reach_store(p);
		}
		vs.p[PB_VS_P1].loaded = pb_replay_colours[0];
		vs.p[PB_VS_P1].next = pb_replay_colours[1];
		vs.p[PB_VS_P2].loaded = 1;
		vs.p[PB_VS_P2].next = 1;
	}
	// VsStart built the scene for the computer's frame.
	bd_theme = -1;
	SceneBuild();
#endif
	VsRoundReset();
	MusicStart();
#elif defined(LP_CHALLENGE)
	// SCENE=challenge: straight into CHALLENGE RECORD (loc_008255), for
	// profiling the mode.
	pw_had_credits = 1;
	ChallengeStart();
#if defined(LP_REPLAY) && PB_REPLAY_HOLD == 1
	{
		unsigned k;

		pb_grid_clear(&game.grid);
		for (k = 0; k < PB_REPLAY_CELLS; ++k)
			game.grid.cell[pb_replay_field[k][0]][pb_replay_field[k][1]] =
			    pb_replay_field[k][2];
		pb_game_reach_store(&game);
		game.loaded = pb_replay_colours[0];
		game.next = pb_replay_colours[1];
		SceneBuild();
	}
#endif
#elif defined(LP_ROUND)
	// SCENE=round boots a 1P game at round FROM (1-based), the way to
	// a theme's own rounds -- 16 for theme 3, 51 for 13, 93 for 2 --
	// without playing there.
	round_idx = LP_ROUND_FROM - 1;
	pw_had_credits = 1;   // 8F:A6DE, as a menu start would
	SceneBuild();
	StartRound();
#ifdef LP_REPLAY
	game.loaded = pb_replay_colours[0];
	game.next = pb_replay_colours[1];
#endif
	MusicStart();
#elif defined(LP_BOSS)
	// Round 100 is ninety-nine rounds or a typed password away, so
	// SCENE=boss boots the fight. LP_BOSS_FROM seeds $0AAE, the shot
	// counter the flap's volley triggers off.
	round_idx = pb_level_count();
	// As the password and the continue enter it: the tracer is off at
	// round 100 (80:B907).
	TracerEnter(0);
	in_boss = 1;
	boss_end_timer = 0;
	pb_boss_init(&boss, 0, &rng);
	boss.fired = LP_BOSS_FROM;
#ifdef LP_REPLAY
	boss.loaded = pb_replay_colours[0];
	boss.next = pb_replay_colours[1];
#endif
	LnReset();
	boss_pal_ring = 0xFF;
	boss_pal_body = 0xFF;
	SceneBuild();
	MusicStart();
#elif defined(LP_AUTOPILOT)
	SceneBuild();
	StartRound();
#elif defined(LP_RESULTS)
	// The screen is two endings away in a real session, so SCENE=
	// results boots it. FROM= is the scroll to start at; the numbers
	// are given something to show, since a fresh save is all zeros
	// and a screen of zeros proves very little.
	progress.best_round = 10;
	progress.hi_score = 300000;
	vsrec[VSREC_CPU].win = 1;
	vsrec[VSREC_CPU].loss = 0;
	vsrec[VSREC_CPU].draw = 0;
	// The captured session had just set its versus record, so that
	// trio is the red one there.
	rec_new = REC_VSCPU;
	RsBuild(1);
	rs.scroll = LP_RESULTS_FROM;
	rs_hold = 1;
#elif defined(LP_TALLY)
	// A two-human match takes minutes with nobody at the pads, so SCENE=
	// tally boots its closing tally on a 2-1 session: Right then Start is
	// END, the record and RESULTS (8F:E7F8 -> loc_0FE846).
	VsStart(1);
	pb_vs_round(&vs);
	vs.total[PB_VS_P1] = 2;
	vs.total[PB_VS_P2] = 1;
	vs.loser = PB_VS_LOST_P2;
	VsSessionTake();
	TlStart();
#elif defined(LP_VSEND)
	// The versus ending is an hour of play away in a real session, so
	// SCENE=vsend boots straight into it. LP_VSEND_FROM skips that
	// many frames of it a frame, to reach the landscape and THE END
	// without waiting out the roll.
	VeBuild();
	while (ve.tick < (unsigned) LP_VSEND_FROM) {
		if (ve.tick >= PB_VE_ROLL_FIRST && ve.tick < PB_VE_THE_END)
			EdRollStep();
		++ed.div;
		VeStep();
	}
	ve_hold = LP_VSEND_FROM != 0;
#elif defined(LP_EDLONG)
	// The nine stages: four credits or more at the end of the game.
	pw_credits = 9;
	pw_had_credits = 1;
	EdBuild();
#elif defined(LP_EDMID)
	// The ending's third form -- fewer than four credits with $0B06
	// set, which is where every game started from the menu and
	// continued down to them ends up -- so SCENE=edmid boots it from
	// stage 0.
	pw_credits = 0;
	pw_had_credits = 1;
	EdBuild();
#elif defined(LP_EDSHORT)
	// Reaching the short form honestly means clearing round 100 on a
	// password carrying NO credits (its nibble zero, which also leaves
	// $0B06 clear), so SCENE=edshort boots it with both at zero.
	// LP_EDSHORT_FROM skips that many frames -- the clock only -- and
	// then holds.
	pw_credits = 0;
	pw_had_credits = 0;
	EdBuild();
#if PB_ED_SHORT
	{
		int i;

		for (i = 0; i < LP_EDSHORT_FROM && !EdShortStep(); ++i)
			;
	}
	// The skip draws nothing, so a FROM landing past the message's
	// own build frame has to lay it down here.
	if (ed.stage == 2 && ed.tick > 1)
		EdMsgBuild();
	ed_short_hold = LP_EDSHORT_FROM != 0;
#endif
#elif defined(LP_CH_CONT)
	VsContinueBuild(2);
#elif defined(LP_CONTINUE)
	// The 1P continue screen is a game over away, so SCENE=continue
	// boots it. FROM= is the credit count: 8F:B3B1 shows CONTINUE?
	// with the CREDIT line while there are any and the password once
	// there are not.
	pw_credits = LP_CONTINUE_FROM;
	continues = 1;
	round_idx = 4;
	if (pw_credits)
		VsContinueBuild(0);
	else
		HandBackPassword();
#elif defined(LP_TITLEH)
	// SCENE=title: straight to the title (see TitleFrame for FROM=).
	TitleBuild();
	in_title = 1;
#elif defined(LP_INTROH)
	// SCENE=intro: the intro without the splash (IntroFrame, FROM=).
	IntroBuild();
#elif defined(LP_MENUH)
	// SCENE=menu: the mode menu, as the title leaves for it.
	MenuBuild();
#elif defined(LP_CONTROLLERH)
	// SCENE=controller: CONTROLLER SELECT, as OPTION reaches it.
	MenuBuild();
	in_menu = 0;
	in_controller = 1;
	ctl_cursor[0] = ctl_cursor[1] = 0;
#elif defined(LP_HANDICAPH)
	// SCENE=handicap: as the menu's 1P VS 2P gets there (8F:A702).
	hc_level[0] = 3;
	hc_level[1] = 3;
	HcStart();
#elif defined(LP_VSDEMOH)
	// SCENE=vsdemo: the attract's versus demo (the main loop holds it).
	at_phase = 1;
	at_rot = 1;
	AttractVsStart();
#else
#if LP_SPLASH
	// The Sticker Shock splash, before anything of the game's.
	LP_Splash();
#endif
	// 80:8015: the intro first, then the title (loc_008019).
	IntroBuild();
#endif

	LP_TRACE(4);
#if defined(LP_PROFILE) && defined(LP_PROFLOG)
	ProfLogReset();
#endif
#ifdef LP_AUTOPLAY
	pb_auto_reset(&ap_round, AP_THINK0);
	pb_autoboss_reset(&ap_boss, AP_THINK0);
#endif

	for (;;) {
		// A frame only commits if it reaches PROF_END(), so the
		// title, menu and card paths -- which all `continue` --
		// simply never accumulate.
		PROF_BEGIN();
		// After a ScreenFadeOut the transition's frame has gone out
		// black; the next screen is built, so the rows it did not
		// load come back now.
		LP_PalKeepRestore();
		pb_rng_step(&rng);   // 85:843E, every vblank
		// sub_05B8ED: the delayed follow-up and one ring entry to
		// the driver, once a frame.
		LP_SoundFrame();
#ifdef LP_AUTOPILOT
		// The pad is bypassed entirely; see platform/lp_autopilot.c.
		unsigned in = LP_AutopilotInput();

		LP_AutopilotAdvance(1);
		if (game.won || game.over)
			StartRound();
#else
#ifdef LP_REPLAY
		uint16_t held = ReplayPad();
		uint16_t edges = (uint16_t) (held & ~rp_prev);

		rp_prev = held;
#elif defined(LP_AUTOPLAY)
		uint16_t held, edges;

		ap_frame_t0 = LP_ClockTicks();
		held = AutoPad();
		edges = (uint16_t) (held & ~ap_prev);
		ap_prev = held;
#else
		uint16_t held = LP_PadHeld();
		uint16_t edges = LP_PadEdges();
#endif
		unsigned in = 0;

		// XN-110 mouse (auto-detected): x motion aims, left button
		// fires. MOUSE_GAIN counts make one aim step.
#define MOUSE_GAIN 2
		{
			int32_t mdx, mdy;
			uint16_t medges = 0;

			// The controller scan follows the device on the port
			// (LP_VideoScanMouse says why it must).
			LP_InputFrame();
			ptr.moved = 0;
			if (LP_MousePresent()) {
#ifdef LP_MOUSESCRIPT
				MouseScript(&mdx, &mdy, &medges);
#else
				LP_MouseTake(&mdx, &mdy, &medges);
#endif
				PtrMove(mdx, mdy);
				// The right button is Start, everywhere: PAUSE in
				// a round, and every screen Start leaves or skips.
				if (medges & MOUSE_BTN_RIGHT)
					edges |= GAMEPAD_BTN_START;
				// Motion becomes the fine step the shoulders give
				// (80:BF5C/BF5F, one a frame), so it goes through
				// pb_aim_step like any input -- the clamp, the
				// aim side and the crank all follow. The gain is
				// the port's own; the backlog is capped so a
				// flick does not keep aiming for a second, and
				// every other screen's present clears it.
				mouse_aim_rem += mdx;
				if (mouse_aim_rem > MOUSE_GAIN * 8)
					mouse_aim_rem = MOUSE_GAIN * 8;
				if (mouse_aim_rem < -MOUSE_GAIN * 8)
					mouse_aim_rem = -MOUSE_GAIN * 8;
				if (mouse_aim_rem >= MOUSE_GAIN) {
					in |= PB_IN_FINE_R | PB_IN_MOUSE;
					mouse_aim_rem -= MOUSE_GAIN;
				} else if (mouse_aim_rem <= -MOUSE_GAIN) {
					in |= PB_IN_FINE_L | PB_IN_MOUSE;
					mouse_aim_rem += MOUSE_GAIN;
				}
				if (medges & MOUSE_BTN_LEFT)
					in |= PB_IN_FIRE;
			}

			if (in_title) {
				TitleFrame();
				// Start/A/B all leave the title (original mask
				// $9080), into the mode-select menu; not while
				// the power-on hold stands (8F:A37E).
				if (!title_hold
				    && ((edges & (GAMEPAD_BTN_START | GAMEPAD_BTN_A
				                  | GAMEPAD_BTN_B))
				        || (medges & MOUSE_BTN_LEFT))) {
					in_title = 0;
					TitleLeave();
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
					MenuBuild();
				} else if (title_tick >= AT_TITLE_TIMEOUT) {
					// Title timeout ($04DE = 600 frames):
					// into the attract demos.
					in_title = 0;
					TitleLeave();
					at_phase = 0;
					AttractStart(0);
					round_idx = pb_demos[0].round - 1;
					carry_score = 0;
					TracerEnter(1);
					SceneBuild();
					StartRound();
					// sub_0C821C: the demo's scripted colours
					// stand in for every deal (loc_0C823A).
					pb_game_demo_colours(
					    &game, pb_demo_colours + pb_demos[0].coff,
					    pb_demos[0].cn);
					// 80:A432: demo 1 alone never
					// compresses ($0A6E == 1).
					game.no_compress = 1;
					MusicStart();
				}
				MenuPresent(0);
				continue;
			}

			// Both endings run to their own clock; the
			// original reads no input at all while they play.
			if (in_vsend) {
				// 8F:E767 runs RESULTS after this one, and
				// bank $80 after the 1P ending.
				if (VeFrame())
					RsBuild(1);
				MenuPresent(0);
				continue;
			}

			if (in_ending) {
				int over;

				// Profiled like a playing frame (pass 13): the
				// stages are frame-counted against real-time
				// music, so their rate is fidelity, not comfort.
				PROF_BEGIN();
				over = EdFrame();
				PROF_ADD(PF_FIELD);
				if (over)
					RsBuild(1);
				// W the blit, P the wait, as in play (pass 48):
				// inside the present the blit was counted as wait
				// and left out of M and B.
				LP_VideoBlit();
				PROF_ADD(PF_X4);
				LP_VideoFlip();
				PROF_ADD(PF_PRESENT);
				PROF_LOG_FRAME();
				PROF_END();
				continue;
			}

			if (in_results) {
				int r = RsFrame(edges, medges);

				if (r == 2) {
					// loc_0081A1: straight to the title.
					TitleBuild();
					in_title = 1;
				} else if (r) {
					// loc_008004: the intro, then the title.
					IntroBuild();
				}
				MenuPresent(0);
				continue;
			}

			if (in_intro) {
				// 8F:9C61..9C6F tests the HELD words $0100 /
				// $0106, so a button already down skips; pad
				// 2's presses are still taken off the queue.
				// A click skips as a button does.
				int r = IntroFrame(held
				                   | ((medges & (MOUSE_BTN_LEFT
				                                 | MOUSE_BTN_RIGHT))
				                      ? GAMEPAD_BTN_START : 0u),
				                   LP_Pad2Held());

				(void) LP_Pad2Edges();

				if (r == 2) {
					// 8F:A09C with $B0 = -1: the title itself.
					in_intro = 0;
					TitleBuild();
					in_title = 1;
				} else if (r) {
					// $B0 = 0: the character cards first.
					in_intro = 0;
					OpeningBuild();
				}
				MenuPresent(0);
				continue;
			}

			if (in_opening) {
				if (OpeningFrame(edges
				                 | ((medges & MOUSE_BTN_LEFT)
				                    ? GAMEPAD_BTN_A : 0u),
				                 LP_Pad2Edges())) {
					in_opening = 0;
					TitleBuild();
					in_title = 1;
				}
				MenuPresent(0);
				continue;
			}

			if (in_controller) {
				ControllerFrame();
				if (ControllerFrameInput(
				        (uint16_t) (edges | (LP_MousePresent()
				                             ? CtlPointer(medges) : 0u)),
				        LP_Pad2Edges())) {
					in_controller = 0;
					in_option = 1;
					opt_cursor = PB_MN_OPT_ITEMS - 2u;
					MenuCursorReset();
				}
				MenuPresent(1);
				continue;
			}

			if (in_option) {
				OptionFrame();
				switch (OptionFrameInput(
				            (uint16_t) (edges | (LP_MousePresent()
				                                 ? OptPointer(medges)
				                                 : 0u)))) {
				case OPT_END:
					in_option = 0;
					MenuBuild();
					mn_cursor = 3;
					MenuCursorReset();
					break;
				case OPT_CONTROLLER:
					in_option = 0;
					in_controller = 1;
					ctl_cursor[0] = ctl_cursor[1] = 0;
					break;
				default:
					break;
				}
				MenuPresent(1);
				continue;
			}

			if (in_menu) {
				int go = 0;
				// The pointer: moved onto an item, it puts the
				// cursor there as the d-pad would, and a left
				// click on an item picks it as A/B/Start do.
				int hit = LP_MousePresent() ? MenuHit() : -1;

				MenuFrame();
				if (ptr.moved && hit >= 0 && (unsigned) hit != mn_cursor) {
					mn_cursor = (unsigned) hit;
					MenuCursorReset();
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
				}
				if (medges & MOUSE_BTN_LEFT) {
					if (hit >= 0)
						mn_cursor = (unsigned) hit;
					else
						medges &= (uint16_t) ~MOUSE_BTN_LEFT;
				}
				if (edges & GAMEPAD_BTN_UP) {
					mn_cursor = (mn_cursor
					    + pb_mn_pages[mn_page].nitems - 1)
					    % pb_mn_pages[mn_page].nitems;
					MenuCursorReset();
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
				}
				if (edges & GAMEPAD_BTN_DOWN) {
					mn_cursor = (mn_cursor + 1)
					    % pb_mn_pages[mn_page].nitems;
					MenuCursorReset();
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
				}
				// A/B/Start select, like the original; each
				// entry's own arm follows.
				if ((edges & (GAMEPAD_BTN_START | GAMEPAD_BTN_A
				              | GAMEPAD_BTN_B))
				    || (medges & MOUSE_BTN_LEFT)) {
					if (mn_page == 0 && mn_cursor == 3) {
						// loc_0FA6C2: selection 3 is
						// the option screen, which
						// sub_0FA56C runs itself and
						// then comes back here.
						LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
						ConfirmWait();
						OptionBuild();
						MenuPresent(1);
						continue;
					}
					if (mn_page == 0 && mn_cursor == 2) {
						// loc_008255: CHALLENGE RECORD,
						// straight into the round.
						in_menu = 0;
						LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
						ConfirmWait();
						ChallengeStart();
						MenuPresent(0);
						continue;
					}
					if (mn_page == 0 && mn_cursor <= 1) {
						// 1P PLAY -> WHERE TO START?,
						// VS PLAY -> OPPONENT?, which
						// is the menu's own page 2.
						// 8F:A6DE: either sets the
						// "had credits" flag the ending
						// reads.
						pw_had_credits = 1;
						mn_page = mn_cursor ? 2 : 1;
						mn_cursor = 0;
						MenuCursorReset();
						LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
						ConfirmWait();
					} else if (mn_page == 2) {
						// COMPUTER or 1P VS 2P. Both
						// go through sub_0FE860: with
						// a computer that is the
						// character card ($051A = 0),
						// two humans get the HANDICAP
						// level select instead.
						in_menu = 0;
						LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
						ConfirmWait();
						// 80:8245..824B: a session starts.
						vs_rec[0] = 0;
						vs_rec[1] = 0;
						vs_rec[2] = 0;
						// 8F:A702..A708: every start from
						// the menu puts both levels back to
						// 3; only the tally's START keeps
						// the last ones.
						hc_level[0] = 3;
						hc_level[1] = 3;
						if (mn_cursor) {
							HcStart();
						} else {
							VsStart(0);
							VsCardStart(vs.cpu[1]);
						}
						MenuPresent(0);
						continue;
					} else if (mn_page == 1) {
						// FROM THE BEGINNING, or
						// CONTINUE -> the original's
						// own password screen.
						if (mn_cursor == 0) {
							continues = 0;
							pw_credits =
							    PW_CREDITS_DEFAULT;
							round_idx = 0;
							go = 1;
						} else {
							in_menu = 0;
							LP_SoundCmd(0, PB_SLOT_SFX,
							            PB_SND_CONFIRM);
							ConfirmWait();
							PasswordBuild(0);
						}
					}
				}
				if (go) {
					in_menu = 0;
					carry_score = 0;
					TracerEnter(0);
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
					ConfirmWait();
					SceneBuild();
					StartRound();
					MusicStart();
				}
				MenuPresent(1);
				continue;
			}

			// The two-human round tally: START goes round again
			// through HANDICAP, END back to the mode menu.
			if (in_tally) {
				switch (TlFrame(edges, LP_Pad2Edges())) {
				case 1:
					// loc_0FE76C: the tally has a loser
					// flag up, so it fades (8F:E77D)
					// before either way out.
					ScreenFadeOut();
					HcStart();
					break;
				case 2:
					// 8F:E7F8..E7FD -> loc_0FE846: END judges
					// the record, starts $24 and runs RESULTS,
					// which the main task follows with the
					// intro -- not the mode menu.
					ScreenFadeOut();
					VsRecordNote();
					GameOverLeave();
					break;
				default:
					break;
				}
				MenuPresent(0);
				continue;
			}

			// HANDICAP: the two-human level select, which runs
			// before the match rather than over it.
			if (in_handicap) {
				if (HcFrame(edges, LP_Pad2Edges())) {
					VsStart(1);
					vs.level[PB_VS_P1] = hc_level[0];
					vs.level[PB_VS_P2] = hc_level[1];
					// The deal reads the levels (cadence and
					// gauge tables), so it comes after them.
					pb_vs_round(&vs);
					VsRoundReset();
					// The music is HcStart's (8F:EA61); the
					// round start does not resend in versus.
				}
				MenuPresent(0);
				continue;
			}

			// The character card holds for PB_VC_HOLD frames, or
			// until a button ends it early (loc_0FEACD reads the
			// same $9080 mask the title does).
			if (in_vscard) {
				int skip = (edges & (GAMEPAD_BTN_START
				                     | GAMEPAD_BTN_A
				                     | GAMEPAD_BTN_B))
				    || (medges & MOUSE_BTN_LEFT);

				switch (VsCardFrame(skip)) {
				case VC_LEVELUP:
					// The computer comes back one level
					// stronger, until a combined 11
					// (8F:E7DA) sends the last match
					// into the versus ending.
					if (vs.cpu[1] + 1u >= PB_VS_CPU_MAX) {
						// 8F:E842..E846: the ending, then
						// the record, nothing between them
						// that could read it.
						VsRecordNote();
						in_vscard = 0;
						in_vs = 0;
						VeBuild();
						break;
					}
					pb_vs_match(&vs, 0,
					            (uint8_t) (vs.cpu[1] + 1u),
					            &rng);
					VsCardNext(vs.cpu[1]);
					break;
				case VC_DONE:
					// loc_0FE76C: with a computer playing
					// ($0ABC | $0ABE set) the card leaves
					// through the fade at 8F:E77D.
					ScreenFadeOut();
					in_vscard = 0;
					if (vc_end && !vc_won) {
						// 8F:E829: a human loss goes
						// to CONTINUE?.
						VsContinueBuild(1);
						break;
					}
					pb_vs_round(&vs);
					VsRoundReset();
					SceneBuild();
					// No music here: 80:BB6C..BB71 skips the
					// round-start send in versus, the card's
					// $26 (8F:EA61) runs on into the match.
					pad_block = 1;   // 80:B936
					break;
				default:
					break;
				}
				MenuPresent(0);
				continue;
			}

			// CONTINUE?: up/down move, Start/A/B pick.
			//
			// In versus, YES re-enters the character card and a
			// fresh match against the same opponent (8F:E83A)
			// and NO runs RESULTS (8F:E846..E857) and returns
			// with $B0 = -1 through 80:BA2F to loc_00BA5D: the
			// game module's exit, which the main task follows
			// with JMP loc_008004, the intro (80:8252).
			//
			// In 1P, YES spends a credit (8F:B467's DEC $0B04)
			// and the round starts again, and NO hands back the
			// password -- which is where the session ends: the
			// screen leaves through loc_0FB22B and, because the
			// choice was NO, jumps to sub_0FF331, RESULTS.
			if (in_vscontinue && vq_over) {
				// The GAME OVER form: still, until a button --
				// or, in the versus form, 600 frames (8F:B444:
				// $04F0 counts to $258 while $051A and $04DC
				// are set; the 1P form waits for ever).
				LP_FbClear();
				if (vq_over_pw) {
					// sub_0FB51B's box and the six glyphs, on
					// the frame as PasswordFrame paints them.
					unsigned k;

					PwBlock(PB_PW_BLK_SHOW, 0);
					for (k = 0; k < PB_PW_LEN; ++k)
						PwGlyph(pw_sym[k],
						        PB_PW_SHOW_COL + (int) (k * PB_PW_GW),
						        PB_PW_SHOW_ROW);
				}
				// A press (or the versus form's timeout)
				// takes 8F:B45C's path again: $0C, every
				// sound stopped, 30 frames, and with the
				// form already up ($051A set) the fade at
				// loc_0FB22B before RESULTS.
				if ((edges & (GAMEPAD_BTN_START | GAMEPAD_BTN_A
				              | GAMEPAD_BTN_B))
				    || (medges & MOUSE_BTN_LEFT)
				    || (vq_versus && ++vq_over_t >= PB_VQ_TIMEOUT)) {
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
					LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);
					ConfirmWait();
					ScreenFadeOut();
					GameOverLeave();
				}
				MenuPresent(0);
				continue;
			}
			if (in_vscontinue) {
				VsContinueFrame();
				if (vq_hold) {
					// 8F:B48D: the choice is taken, the
					// screen redrawn, and only then does
					// it act -- long enough to see the
					// credit go.
					if (--vq_hold == 0) {
						// 8F:B497..B4A4: YES leaves
						// through loc_0FB22B's fade;
						// NO stays on for the GAME
						// OVER form.
						if (vq_cursor == 0)
							ScreenFadeOut();
						in_vscontinue = 0;
						// 8F:B24F..B25F: leaving on NO
						// starts $24 (the record is
						// judged there too, 8F:B245).
						if (vq_cursor != 0)
							LP_SoundCmd(0, PB_SLOT_MUSIC,
							            PB_SND_MUSIC_CONTINUE);
						// 8F:B245, on either answer.
						if (vq_versus == 1)
							VsRecordNote();
						if (!vq_versus) {
							if (vq_cursor == 0) {
								carry_score = 0;
								win_timer = 0;
								TracerEnter(0);
								if (in_boss) {
									// The continue keeps
									// the round: back
									// into the fight.
									boss_end_timer = 0;
									pb_boss_init(&boss, 0,
									             &rng);
									LnReset();
									boss_pal_ring = 0xFF;
									boss_pal_body = 0xFF;
									SceneBuild();
								} else {
									SceneBuild();
									StartRound();
								}
								MusicStart();
							} else {
								// NO with a credit still
								// in hand: the password
								// is shown all the same
								// (8F:B4BD..B4C2), on the
								// GAME OVER form.
								HandBackPassword();
							}
						} else if (vq_versus == 2) {
							// 8F:B245: the record is
							// judged as the screen goes,
							// whichever the answer. YES
							// (80:BA4A) plays again; NO
							// runs RESULTS (8F:B263) and
							// returns to the main task,
							// which follows the game with
							// loc_008004, the intro
							// (80:8276).
							ChallengeRecordNote();
							if (vq_cursor == 0) {
								ChallengeStart();
							} else {
								// The GAME OVER form,
								// then RESULTS (seen on
								// the SNES: goch_*).
								GameOverBuild(0);
							}
						} else if (vq_cursor == 0) {
							pb_vs_match(&vs, 0,
							    vs.cpu[1],
							    &rng);
							VsCardStart(vs.cpu[1]);
						} else {
							// The GAME OVER form (600
							// frames or a button), then
							// RESULTS (govs_*).
							GameOverBuild(0);
						}
					}
					MenuPresent(1);
					continue;
				}
				if (edges & (GAMEPAD_BTN_UP | GAMEPAD_BTN_DOWN)) {
					vq_cursor ^= 1u;
					memset(&mn_idle, 0, sizeof mn_idle);
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_MENU_MOVE);
				}
				// The pointer, as on the mode menu: moved onto a
				// choice it takes the cursor there, and a left
				// click on one picks it.
				if (LP_MousePresent()) {
					int hit = VqHit();

					if (ptr.moved && hit >= 0
					    && (unsigned) hit != vq_cursor) {
						vq_cursor = (unsigned) hit;
						memset(&mn_idle, 0, sizeof mn_idle);
						LP_SoundCmd(0, PB_SLOT_SFX,
						            PB_SND_MENU_MOVE);
					}
					if (hit >= 0)
						vq_cursor = (medges & MOUSE_BTN_LEFT)
						            ? (unsigned) hit : vq_cursor;
					else
						medges &= (uint16_t) ~MOUSE_BTN_LEFT;
				}
				// 8F:B449..B457: the versus form ($04DC set) counts
				// $04F0 and at PB_VQ_TIMEOUT takes whatever the
				// cursor is on, as a press would.
				if ((edges & (GAMEPAD_BTN_START | GAMEPAD_BTN_A
				              | GAMEPAD_BTN_B))
				    || (medges & MOUSE_BTN_LEFT)
				    || (vq_versus && ++vq_timer == PB_VQ_TIMEOUT)) {
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
					// 8F:B480..B489: and every sound
					// stopped behind it.
					LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);
					// 8F:B45C spends the credit on the
					// spot: 1P, YES, and no password up.
					if (PB_VQ_HAS_CREDIT && !vq_versus
					    && vq_cursor == 0)
						--pw_credits;
					vq_hold = PB_VQ_PICK_HOLD;
				}
				MenuPresent(1);
				continue;
			}

			if (in_password) {
				int r = PW_STAY;

				if (in_password == 2) {
					PasswordFrame();
					// The password the game hands back
					// when there is nothing left to
					// continue on. Dismissing it ends
					// the session: 8F:B263 goes straight
					// to sub_0FF331, the RESULTS screen.
					if ((edges & (GAMEPAD_BTN_START
					              | GAMEPAD_BTN_A
					              | GAMEPAD_BTN_B))
					    || (medges & MOUSE_BTN_LEFT)) {
						in_password = 0;
						LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
						// JP 8F:B14E..B15B sends $24 first.
						if (PB_ROM_JP)
							LP_SoundCmd(0, PB_SLOT_MUSIC,
							            PB_SND_MUSIC_CONTINUE);
						RsBuild(1);
					}
					MenuPresent(1);
					continue;
				}
				// The original reads the pad first and draws
				// after (8F:BB11/BB14), then counts the
				// rejection down.
				r = PasswordInput(
				        (uint16_t) (edges | (LP_MousePresent()
				                             ? PwPointer(medges) : 0u)),
				        held);
				PasswordFrame();
				if (r == PW_STAY)
					PwAfterDraw();
				if (r != PW_STAY) {
					// loc_0FB932, both ways out: $0C, 30
					// frames, then every sound stopped
					// (8F:B937..B95A).
					LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_CONFIRM);
					ConfirmWait();
					LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_STOP);
				}
				if (r == PW_ACCEPT) {
					in_password = 0;
					continues = pw_loaded.continues;
					// 8F:90EF..90FA: the decoder hands
					// $0B04 back one below the nibble
					// the encoder stored (8F:8F4D), so a
					// password costs a credit to use.
					pw_credits = pb_password_credits(
					    pw_loaded.credits);
					// ...and 8F:90EC..90F7 sets $0B06
					// from whether the nibble was
					// nonzero at all.
					pw_had_credits = pw_loaded.credits != 0;
					carry_score = 0;
					round_idx = pw_loaded.round - 1;
					TracerEnter(0);
					if (round_idx == pb_level_count()) {
						// Round 100 is the boss, and
						// it builds its scene the way
						// every other round does.
						in_boss = 1;
						boss_end_timer = 0;
						pb_boss_init(&boss, 0,
						             &rng);
						LnReset();
						boss_pal_ring = 0xFF;
						boss_pal_body = 0xFF;
						SceneBuild();
					} else {
						in_boss = 0;
						SceneBuild();
						StartRound();
					}
					MusicStart();
				} else if (r == PW_QUIT) {
					// 8F:A6F9 -> loc_0FA5FD: the same page,
					// the cursor on its first item
					// (STZ $04D8 at 8F:A600).
					in_password = 0;
					MenuBuild();
					mn_page = 1;
					mn_cursor = 0;
					MenuCursorReset();
				}
				MenuPresent(1);
				continue;
			}
		}

		// 80:BEC1 reads the aim and fire through $0ADE-$0AEA,
		// which 80:C579 copies from the layout CONTROLLER SELECT
		// compiles -- so the keys are the screen's, not fixed.
		in |= CtlInput(0, held, edges);

		if (in_vs) {
			unsigned in2 = 0;
			uint16_t held2 = LP_Pad2Held();
			uint16_t edges2 = LP_Pad2Edges();

			in2 |= CtlInput(1, held2, edges2);

			// The attract's versus demo: both players are scripts.
			// Start on either pad leaves for the title (80:BEB8 ->
			// $0A72, and 80:F355 in the round's end), and nothing
			// pauses. 80:BDA3..BDB2: each frame the undecided round
			// plays counts $0A70 down from 1200, and at 0 the demo
			// goes to RESULTS (80:B976 -> loc_008196); a decided
			// round runs its end (sub_00F272) instead, below.
			if (in_attract) {
				if ((edges | edges2) & GAMEPAD_BTN_START) {
					AttractVsLeave();
					TitleBuild();
					in_title = 1;
					LP_VideoPresent();
					continue;
				}
#ifdef LP_VSDEMOH
				// SCENE=vsdemo FROM=n: n frames, then held.
				if (at_time >= LP_VSDEMOH_FROM) {
					LP_VideoPresent();
					continue;
				}
#endif
				if (!vs.loser && at_time >= AT_VS_LIMIT) {
					AttractVsLeave();
					RsBuild(0);
					LP_VideoPresent();
					continue;
				}
				++at_time;
				in = AttractInput(0);
				in2 = AttractInput(1);
			}

			// Two humans share the one pad (approved port
			// deviation -- the original gives each player a
			// controller of their own): 1P aims on the d-pad and
			// fires with L, 2P aims with C and D and fires with
			// R. This mode alone ignores the CONTROLLER SELECT
			// layout (the user's choice, 2026-11-08): 1P's keys
			// are fixed, so nothing there can take C, D or R
			// from 2P. A second pad, if one is plugged in, still
			// plays 2P the ordinary way above.
			if (vs_two_pads && !in_attract) {
				in &= ~(unsigned) (PB_IN_LEFT | PB_IN_RIGHT
				                   | PB_IN_FIRE | PB_IN_FINE_L
				                   | PB_IN_FINE_R
				                   | PB_IN_AIM_IN
				                   | PB_IN_AIM_OUT);
				if (held & GAMEPAD_BTN_LEFT)
					in |= PB_IN_LEFT;
				if (held & GAMEPAD_BTN_RIGHT)
					in |= PB_IN_RIGHT;
				if (held & GAMEPAD_BTN_UP)
					in |= PB_IN_AIM_IN;
				if (held & GAMEPAD_BTN_DOWN)
					in |= PB_IN_AIM_OUT;
				if (edges & GAMEPAD_BTN_LTRIG)
					in |= PB_IN_FIRE;
				if (held & GAMEPAD_BTN_C)
					in2 |= PB_IN_LEFT;
				if (held & GAMEPAD_BTN_D)
					in2 |= PB_IN_RIGHT;
				if (edges & GAMEPAD_BTN_RTRIG)
					in2 |= PB_IN_FIRE;
			}

			// PAUSE: either pad's Start (80:BE9C ORs both edge
			// words into $083C) toggles it; both fields blank
			// and each gets its own PAUSE (sub_00C4AF).
			if (!vs.loser && !pad_block && !in_attract
			    && ((edges | edges2) & GAMEPAD_BTN_START))
				PauseToggle();
			if (paused) {
				PauseRecord((uint16_t) (edges | edges2));
				DrawGame();
				DrawGameSprites();
				DrawPause(0);
				DrawPause(1);
				LP_VideoPresent();
				continue;
			}

			// As in 1P, the intro stops the fire and not the aim.
			VsFrame(in, in2);
			// The ROUND card for the pair (80:BBC7..BBD9 ->
			// sub_00EF83's versus arm; DrawSceneCardVs), up from
			// $098C = $78 to 0 as in 1P.
			// sub_00EF83 does nothing in a demo (80:EF89).
			memset(&scene_card, 0, sizeof scene_card);
			if (!in_attract && vs.p[PB_VS_P1].intro > 0
			    && vs.p[PB_VS_P1].intro <= PB_ROUND_CARD) {
				int final;

				// 80:EFA5..EFC3: FINAL ROUND on the match's
				// last possible round -- $0992 - 1 == $0B42 for
				// two humans, $0992 >= 4 with a computer in it.
				// JP 80:EF0D..EF15 only clears $BC with a
				// computer in it, so it never shows the card.
				if (vs.cpu[0] | vs.cpu[1])
					final = !PB_ROM_JP && vs.round >= 4;
				else
					final = vs.round - 1u == vs.games;
				scene_card.kind = CARD_ROUND;
				scene_card.val = (uint8_t) (final ? 1 : 0);
				scene_card.num = vs.round;
			}
			ln_banner_step = 0;
			// $098A in versus: sub_00EF83 at $098C = $78 for the
			// pair (80:BBC7..BBD9), sub_00EF5B at 0 (80:BC1A).
			PanelFlagStep(vs.p[PB_VS_P1].intro,
			              scene_card.kind == CARD_ROUND, 0);

#ifdef LP_VSBANNER
			// SCENE=vsbanner: every round decided as it starts, a
			// side or the other by the word, so the banners come
			// round again and again.
			if (!vs.loser && vs_banner < 0
			    && vs.p[PB_VS_P1].intro == 0)
				vs.loser = (rng & 0x100u) ? PB_VS_LOST_P1
				                          : PB_VS_LOST_P2;
#endif
			if (vs.loser) {
				// The fade first, then a beat, then the
				// banners fly in and hold.
				if (pb_vs_fading(&vs)) {
					vs_end = 0;
				} else if (vs_banner < 0) {
					if (++vs_end >= VS_END_PAUSE) {
						vs_end = 0;
						VsBanners();
					}
				} else if (++vs_end >= VS_END_HOLD) {
					vs_end = 0;
					vs_banner = -1;
					if (in_attract) {
						// 80:B976: a demo's decided
						// round ends it, on RESULTS.
						AttractVsLeave();
						RsBuild(0);
					} else if (pb_vs_match_over(&vs)) {
						// 80:BA2B: the match closes on
						// the character card again,
						// with the loser's own pose.
						// The original takes the two
						// loser bits from
						// $80:B8DD[wins1*4 + wins2];
						// over the pairs a first-to-two
						// match can end on -- (0,2),
						// (1,2), (2,0), (2,1) -- that
						// is just who has more wins.
						VsSessionTake();
						if (vs.cpu[1]) {
#if PB_ROM_JP
							// JP 80:B986..B992: the card takes this
							// round's two loser bits, $0994, and not
							// the wins. A capped match ending on a
							// draw has both, and so is a loss.
							VsCardEnd(vs.cpu[1],
							          (vs.loser & PB_VS_LOST_P1) ? 1u : 0u,
							          (vs.loser & PB_VS_LOST_P2) ? 1u : 0u);
#else
							int won =
							    vs.wins[PB_VS_P1]
							    > vs.wins[PB_VS_P2];

							VsCardEnd(vs.cpu[1],
							          won ? 0u : 1u, won ? 1u : 0u);
#endif
						} else {
							// Two humans get the
							// round tally instead
							// (sub_0FE557).
							TlStart();
						}
					} else {
						// Put back the ball row the
						// banner art borrowed.
						ScenePalette();
						pb_vs_round(&vs);
						VsRoundReset();
					}
					LP_VideoPresent();
					continue;
				} else {
					++vs_banner_t;
				}
			}
			PROF_ADD(PF_LOGIC);
			DrawGame();
			DrawGameSprites();
			STRIP_VERIFY();
			PROF_ADD(PF_SPRITES);
			PROF_DRAW();
			PROF_ADD(PF_OVL);
			// W = the DMA blit into the back page, P = the vblank
			// wait and the flip. LoopyMSE's DMA is free; the
			// console's is not, and a spin on TE is CPU time the
			// frame pays, so W counts toward M and B.
			LP_VideoBlit();
			PROF_ADD(PF_X4);
			LP_VideoFlip();
			PROF_ADD(PF_PRESENT);
			PROF_LOG_FRAME();
			PROF_END();
			continue;
		}

		// One field, at the 1P position. LnSelect() is what puts
		// pf_dx (and the mirror) where a draw needs it, and versus
		// selects a side before everything it draws -- but nothing
		// on this side of the branch did, so a 1P game begun after a
		// versus match inherited pf_dx from the last LnSelect(0) of
		// the match, made while in_vs was still set: the cached
		// field, the crew and the bursts all sat at P1's versus
		// position until the first ScenePatch() reselected the side.
		LnSelect(0);

		if (in_boss) {
			// PAUSE, as in any round (the fight is one).
			if (!boss.over && !boss.won && !pad_block
			    && (edges & GAMEPAD_BTN_START))
				PauseToggle();
			if (paused) {
				PauseRecord(edges);
				DrawBoss();
				DrawPause(0);
				LP_VideoPresent();
				continue;
			}
#ifdef LP_AUTOPLAY
			in = pb_autoboss_frame(&ap_boss, &boss, rng);
#endif
			pb_boss_frame(&boss, in, &rng);
#ifdef LP_REPLAY
			if ((boss.events & PB_EV_RELOAD)
			    && rp_next < sizeof pb_replay_colours)
				boss.next = pb_replay_colours[rp_next++];
#endif
			// $098A: the fight's card at $098C = $78 and its clear
			// sequence's panels, as in any round.
			PanelFlagStep(boss.intro,
			              (boss.intro > 0 && boss.intro <= PB_ROUND_CARD)
			              || (boss.won
			                  && boss_end_timer >= PB_CLEAR_BANNER),
			              0);
			LnFrame(in, boss.aim, boss.events);
			// The cage hit (PB_EV_ORB here) has no sound of its own in
			// the original: no ring write reaches loc_00A1B0. The hop
			// is 85:F036's id $1A; the rest are the round's.
			if (boss.events & PB_EV_HOP)
				LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_BOSS_HOP);
			BossRoundSounds(&boss);
			FxFromSwept(&boss.grid, &boss.sweep, boss.events);
			// sub_0C8908: the dead boss's cage comes away a cell a
			// frame with a burst (8C:8957, colour 1's), then its
			// strays fall (8C:89AC) -- no sound, no score.
			if (boss.events & PB_EV_CAGE) {
				int cx = PF_X + pf_dx
				         + pb_cell_x(&boss.grid, boss.sweep.r,
				                     boss.sweep.c) - 6;
				int cy = pb_cell_y(boss.sweep.r) - 6;

				if (boss.cage_kind == 0)
					FxSpawn(FX_BURST, boss.sweep.code,
					        cx + PB_FX_BURST_DX,
					        cy + PB_FX_BURST_DY);
				else
					FxSpawn(FX_FALL, boss.sweep.code, cx, cy);
			}
			FxStep();
			if (boss.won) {
				// Round 100's clear runs the ordinary
				// timeline and then keeps counting
				// (80:BC77..BCC6): banner at 60, SEC/PTS
				// card and its bonus at 180, the SPECIAL
				// BONUS panel and the completion award at
				// 300, the flash and fade from 420, over at
				// 490.
				++boss_end_timer;
				if (boss_end_timer == PB_CLEAR_BANNER)
					LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_ROUND_CLEAR);
				if (boss_end_timer == PB_CLEAR_BONUS)
					pb_boss_pay_bonus(&boss);
				if (boss_end_timer == PB_CLEAR_COMPLETE)
					boss.score = pb_score_add(boss.score,
					    pb_score_complete(opt_diff,
					                      continues));
				if (boss_end_timer >= PB_CLEAR_FADE)
					EndingFade(boss_end_timer
					           - PB_CLEAR_FADE + 1);
				if (boss_end_timer >= PB_CLEAR_FINISH) {
					// Bank the score, then the ending
					// scene (80:B96E -> sub_0FBDFA).
					game.score = boss.score;
					game.won = 1;
					ProgressNote();
					game.won = 0;
					in_boss = 0;
					boss_end_timer = 0;
					EdBuild();
				}
			}
			// A lost fight is lost like any round: the fade, the
			// 0x3C-frame hold of sub_00F5F3, and 80:BA36's continue
			// count and screen -- which puts the player back at
			// round 100 (docs/disasm.md "Passwords": the round is
			// kept, the score is not).
			if (boss.over && boss.over_scan == 0
			    && ++over_hold > PB_OVER_HOLD) {
				over_hold = 0;
				++continues;
				// JP 80:B9CD, sub_0FB164: always CONTINUE?, with no
				// credit to spend.
				if (!PB_VQ_HAS_CREDIT || pw_credits) {
					VsContinueBuild(0);
					LP_VideoPresent();
					continue;
				}
				HandBackPassword();
				LP_VideoPresent();
				continue;
			}
			// Profiled like a 1P frame (pass 39): see BOSS_PROF.
			PROF_ADD(PF_LOGIC);
			DrawBoss();
			STRIP_VERIFY();
			LP_VideoBlit();
			PROF_ADD(PF_X4);
#ifdef LP_AUTOPLAY
			AutoThink();
#endif
			LP_VideoFlip();
			PROF_ADD(PF_PRESENT);
			PROF_LOG_FRAME();
			PROF_END();
			continue;
		}

		// Attract demo: replayed input drives the game; Start (only)
		// leaves for the title. After demo 1 resolves, one rotation
		// demo plays, then RESULTS (loc_008196).
		if (in_attract) {
			static unsigned at_end;

			in = AttractInput(0);
			++at_time;
			if (edges & GAMEPAD_BTN_START) {
				in_attract = 0;
				at_end = 0;
				// Demo 1's HOW TO PLAY layout goes with the
				// demo: only StartRound sets it again, and the
				// boss (a password to round 100) never calls
				// that, so it was built 64 px left with the
				// panel still baked in.
				ht_on = 0;
				TitleBuild();
				in_title = 1;
				LP_VideoPresent();
				continue;
			}
			if (at_end > 0) {
				in = 0;
				if (--at_end == 0) {
					// 80:8063..8082: $0A6C & 3 picks the
					// rotation demo, the count taken
					// first: 0 the versus demo, 1..3
					// demos 3..5 (pb_demos 1..3).
					unsigned slot = at_phase == 0
					                ? at_rot++ & 3u : 0u;

					if (at_phase == 0 && slot == 0) {
						at_phase = 1;
						AttractVsStart();
					} else if (at_phase == 0) {
						at_phase = 1;
						AttractStart(slot);
						round_idx = pb_demos[at_script]
						    .round - 1;
						carry_score = 0;
						TracerEnter(1 + (int) at_script);
						StartRound();
						pb_game_demo_colours(
						    &game,
						    pb_demo_colours
						    + pb_demos[at_script].coff,
						    pb_demos[at_script].cn);
						MusicStart();
					} else {
						// loc_008196: the rotation demo
						// running out lands on RESULTS
						// (sub_0FF331), and only Start on
						// the demo itself (loc_0081A1)
						// goes straight to the title.
						// After RESULTS the original runs
						// the intro module sub_0F9B91
						// again (loc_008004) before the
						// title, unless Start was pressed
						// on RESULTS itself (loc_0081A1);
						// RsFrame tells the two apart.
						in_attract = 0;
						ht_on = 0;
						RsBuild(0);
					}
					LP_VideoPresent();
					continue;
				}
			} else if (game.over) {
				// No demo can clear (80:BB2E..BB39).
				at_end = 90;
			} else if (at_phase == 1
			           && at_time >= AT_ROTATION_LIMIT) {
				at_end = 1;
			} else if (at_phase == 0 && at_time >= 1800) {
				at_end = 1;   // safety net; demo 1 self-ends
			}
		}

		// The clear sequence, on the original's own clock ($098E,
		// 80:BC52..BCCD): the ROUND CLEAR banner at 60, the SEC/PTS
		// card -- and the bonus it pays -- at 180, and the round
		// hands over at 300. A loss instead waits for Start (the
		// continue: score restarts).
		// 80:BC9F sets the gate ($0990 = 1) the frame the field
		// empties, and sub_00D223 at 80:BD20 -- the same frame,
		// every unpaused frame -- either opens it or walks the
		// backdrop's scroll home first (BdAnimStep). Only then does
		// $098E count.
		if (!paused) {
			if (game.won && game.intro == 0 && bd_gate == 0)
				bd_gate = 1;
			BdAnimStep();
		}
		if (!in_attract && game.won && game.intro == 0 && bd_gate == 2)
			++win_timer;
		// 80:BC77..BC89: the ROUND CLEAR jingle at 60, on the music slot.
		if (win_timer == PB_CLEAR_BANNER)
			LP_SoundCmd(0, PB_SLOT_MUSIC, PB_SND_ROUND_CLEAR);
		if (win_timer == PB_CLEAR_BONUS)
			pb_game_pay_bonus(&game);
		if (win_timer >= PB_CLEAR_END) {
			win_timer = 0;
			if (round_idx == pb_level_count() - 1) {
				// Round 99 cleared: its completion bonus,
				// then the boss (docs/boss.md).
				in_boss = 1;
				boss_end_timer = 0;
				pb_boss_init(&boss, game.score + 100000u,
				             &rng);
				LnReset();
				// Round 100 is group 14 in sub_00CA35's walk, whose
				// theme is the palace -- so the scene builds the way
				// every other round's does, frame included.
				round_idx = pb_level_count();
				tracer_on = 0;   // 80:B993
				boss_pal_ring = 0xFF;
				boss_pal_body = 0xFF;
				SceneBuild();
				// 80:BB05..BB0D sets $0AAA at round 100 and
				// 80:BB55..BB5D picks the boss music ($27) from
				// it, at the same per-round site as above.
				MusicStart();
				pad_block = 1;   // $09FE, from round 99's banner
				LP_VideoPresent();
				continue;
			}
			round_idx = (round_idx + 1) % pb_level_count();
			carry_score = game.score;
			tracer_on = 0;   // 80:B993: the tracer stays with round one
			StartRound();
			// 80:BB69..BB7C: with $0824 clear (1P) the round-start
			// init sends the mode's music EVERY round -- it has to,
			// since ROUND CLEAR's $21 went out on the same slot and
			// ended there. Versus (80:BB6C..BB71) does not resend.
			MusicStart();
		}
		// Game over: 80:BA36 INCs the continue count and goes into
		// sub_0FB26C. Which half of that screen you get is
		// 8F:B3B1's test on the credit count -- CONTINUE? while
		// there are any, the password once there are not.
		// 80:F341: the fade over, sub_00F5F3 holds 0x3C frames and
		// the round returns; nothing is waited for. (The PUSH START
		// prompt this used to wait on was the port's own.)
		if (!in_attract && game.over && game.over_scan == 0
		    && ++over_hold > PB_OVER_HOLD) {
			over_hold = 0;
			++continues;
			if (in_ch) {
				// 80:BA36..BA46 with $B0 = $0A48 = 5: the CONTINUE?
				// screen in its versus form -- no credit, the
				// 600-frame timeout (8F:B449, B45C, B4B8).
				VsContinueBuild(2);
				LP_VideoPresent();
				continue;
			}
			// JP 80:B9CD, sub_0FB164: always CONTINUE?, with no credit
			// to spend.
			if (!PB_VQ_HAS_CREDIT || pw_credits) {
				VsContinueBuild(0);
				LP_VideoPresent();
				continue;
			}
			HandBackPassword();
			LP_VideoPresent();
			continue;
		}

		// PAUSE (80:BDFC): a Start edge toggles it on any frame the
		// round loop reaches 80:BDFC -- which 80:BDF4 skips while
		// $09FE is set (pad_block): the intro until its card scrolls
		// away, and the clear sequence. The loss fade is
		// sub_00F272's own loop. Not in the attract, where Start
		// leaves ($0A72).
		if (!in_attract && !game.over && !pad_block
		    && (edges & GAMEPAD_BTN_START))
			PauseToggle();
		if (paused) {
			PauseRecord(edges);
			DrawGame();
			DrawGameSprites();
			DrawPause(0);
			LP_VideoPresent();
			continue;
		}

		// The round intro takes no input away here: 80:BEC1..BF7A reads
		// the pad for the aim all through it (the launcher turns under
		// the ROUND card), and pb_game_frame refuses the fire.
		// 80:BE8E..BE96: in CHALLENGE the computer plays once the
		// pause sequence handed it the game ($0ABC = 1, 80:BE1E).
		if (in_ch && ch.cpu)
			in = pb_ai_frame(&vs_ai[0], &game, 1, opt_cpu, &rng);
#endif

#ifdef LP_CH_BONUS
		// What lua/fx100_ch_bonus.lua does: the field goes as a shot lands.
		if (game.post)
			pb_grid_clear(&game.grid);
#endif
#ifdef LP_AUTOPLAY
		// The round's presses are the autoplay's, read with the word
		// this frame steps (src/autoplay.h).
		if (!in_ch && !in_attract)
			in = pb_auto_frame(&ap_round, &game, rng);
#endif
		if (in_ch)
			pb_ch_frame(&ch, in, &rng);
		else
			pb_game_frame(&game, in, &rng);
#ifdef LP_REPLAY
		if ((game.events & PB_EV_RELOAD)
		    && rp_next < sizeof pb_replay_colours)
			game.next = pb_replay_colours[rp_next++];
		if (PB_REPLAY_HOLD)
			game.compress_in = 5;
#endif
		++game_frame;
		FxFromSweep(&game);
		FxStep();
		LnFrame(in, game.aim, game.events);

		// The record is judged at a game over (sub_05BAC1 as the
		// continue screen is left, 8F:B245) and after the ending, not
		// on a clear; never from an attract demo.
		if (!in_attract && !in_ch && (game.events & PB_EV_LOSE))
			ProgressNote();

		// The round's sounds, each at the site it was read from
		// (src/pb_sound_ids.h); a new one on slot 9 stops the last,
		// as the original's driver does (docs/audio.md).
		RoundSounds(&game, SND_WHO_1P, in_attract, in_vs);

		// Which panel is up, and what it says. Deciding is the main
		// loop's job; DrawSceneCard(), inside the playfield cache,
		// does the compositing -- so a card that stands for 120
		// frames is built once instead of a hundred-odd cells a
		// frame. The hurry-up beep stays here: it happens on one
		// frame in thirty, cached or not.
		memset(&scene_card, 0, sizeof scene_card);
		if (!in_attract && game.intro > 0
		    && game.intro <= PB_ROUND_CARD) {
			// CHALLENGE's card at that point is READY (sub_00EF83's
			// $0A48 arm, loc_00EFE8: panel $0B, no number).
			scene_card.kind = CARD_ROUND;
			scene_card.val = in_ch ? PB_CD_READY_PANEL : 0;
			scene_card.num = in_ch ? 0 : (uint16_t) (round_idx + 1);
		} else if (in_ch && ch.go) {
			// 80:BC0E: GO (sub_00F03B, panel $0C) from the intro's
			// end, 60 frames.
			scene_card.kind = CARD_ROUND;
			scene_card.val = PB_CD_GO_PANEL;
		} else if (win_timer >= PB_CLEAR_BONUS) {
			scene_card.kind = CARD_BONUS;
			scene_card.num = game.seconds;
		} else if (win_timer >= PB_CLEAR_BANNER) {
			scene_card.kind = CARD_CLEAR;
		} else if (in_ch && ch.deal && ch.deal_ctr < 0xF0) {
			// 80:A639 to 80:A673: the bonus stands until the
			// refill's sub_00EF5B at $0896 = $F0.
			scene_card.kind = CARD_SPECIAL;
			scene_card.val = (uint8_t) (PB_CD_BONUS_PANEL + ch.bonus);
		} else if (!game.won && !game.shot.active
		           && game.idle >= PB_HURRY_WARN) {
			// ROM script $80:EE23, decoded: from the warn
			// threshold, 31f of HURRY/UP!! banner then 31f of a
			// digit, five times over for 6,5,4,3,2 with a beep as
			// each appears, and a sixth banner step before the
			// auto-fire at PB_HURRY_FIRE.
			unsigned t = (unsigned) (game.idle - PB_HURRY_WARN);

			scene_card.kind = CARD_HURRY;
			scene_card.val = (uint8_t) HurryStep(game.idle);
			if (t % (2 * PB_HURRY_STEP) == PB_HURRY_STEP)
				LP_SoundCmd(0, PB_SLOT_SFX, PB_SND_HURRY);
		}
		ln_banner_step = (uint8_t)
		    (scene_card.kind == CARD_HURRY ? scene_card.val : 0);
		// $098A from this frame's card (PanelFlagStep). The hurry
		// banner is deliberately not one of the setters.
		PanelFlagStep(game.intro,
		              scene_card.kind == CARD_ROUND
		              || scene_card.kind == CARD_CLEAR
		              || scene_card.kind == CARD_BONUS
		              || scene_card.kind == CARD_SPECIAL,
		              in_ch);
		if (in_ch) {
			// 80:BBAD: the GO card's teardown; 80:A673: the
			// refill's sub_00EF5B at $0896 = $F0.
			if ((ch_go_prev && !ch.go)
			    || (ch.deal && ch.deal_ctr == 0xF0))
				panel_flag = pad_block = 0;
			ch_go_prev = ch.go;
		}

		PROF_ADD(PF_LOGIC);
		DrawGame();
		DrawGameSprites();
		STRIP_VERIFY();
		PROF_ADD(PF_SPRITES);
		PROF_DRAW();
		PROF_ADD(PF_OVL);

		// W = the DMA blit, P = the vblank wait (see the versus arm).
		LP_VideoBlit();
		PROF_ADD(PF_X4);
#ifdef LP_AUTOPLAY
		AutoThink();
#endif
		LP_VideoFlip();
		PROF_ADD(PF_PRESENT);
		PROF_LOG_FRAME();
		PROF_END();
	}

	return 0;
}

