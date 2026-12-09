# Puzzle Bobble for the Casio Loopy
#
# A port of the 1P Puzzle mode of Puzzle Bobble / Bust-A-Move (Taito, SNES)
# to the Casio Loopy. Game data and art are extracted at build time from a
# user-supplied SNES ROM image; no Taito assets live in this repository.
#
# Produces:
#   LoopyPbob-US.bin               - native big-endian (LoopyMSE, Floopy Drive)
#   LoopyPbob-US-little-endian.bin - little-endian 16-bit words (MAME)
#   obj/LoopyPbob-US.elf           - the same with its debug info
# and -JP in place of -US for ROMSET=jp. Each ROMSET writes its own files,
# so both releases are kept side by side; scripts/build.sh with no ROMSET=
# builds the two.
#
# Layout follows Kasami's loopy-homebrew-template: boot/ is the SH-1 startup
# and vector table,
# platform/ is the Casio Loopy backend, and src/ is the game core -- which is
# kept free of any hardware dependency so host/ can build the same sources
# natively for debugging and regression testing. See Makefile.host.

# Cart battery-backed save RAM (high scores, progress).
SRAMSIZE  = 8K
# The game core is iterative, not recursive; the template default is 2K and
# 8K is comfortable headroom.
STACKSIZE = 8K
ROMSIZE   = 4M

# SuperH cross-compiler, from the Wonderful Toolchain. Override if installed
# elsewhere -- on this machine it lives in the home directory, because root was
# not available when it was set up:
#
#   make WONDERFUL_TOOLCHAIN=$HOME/wonderful
#
# Also required: python3 (ROM checksum fixer, asset extractor) and dd
# (little-endian image).
WONDERFUL_TOOLCHAIN ?= /opt/wonderful
TOOLBIN ?= $(WONDERFUL_TOOLCHAIN)/toolchain/gcc-sh-elf/bin/
PREFIX  ?= sh-elf-
CC  = $(TOOLBIN)$(PREFIX)gcc
OBJ = $(TOOLBIN)$(PREFIX)objcopy

FIXROM = /usr/bin/env python3 ./tools/fixrom.py

OBJDIR = ./obj
# Named after the release they are built from (ROMSET, below): us -> US.
ROMTAG = $(shell printf '%s' '$(ROMSET)' | tr a-z A-Z)
# AUTOPLAY=1 (below) is a ROM of its own, so it never stands in a
# release ROM's place: LoopyPbob-US-autoplay.bin and so on.
ROMSUF = $(if $(filter 1,$(AUTOPLAY)),-autoplay$(if $(filter 1,$(APSTATS)),-stats,),)
ROM    = ./LoopyPbob-$(ROMTAG)$(ROMSUF).bin
ROMSWP = ./LoopyPbob-$(ROMTAG)$(ROMSUF)-little-endian.bin
# Carries the DWARF info for debugging; kept in obj/, out of players' way.
ELF    = $(OBJDIR)/LoopyPbob-$(ROMTAG)$(ROMSUF).elf

LDSCRIPT = ./tools/loopy.ld

SRCS_S = $(wildcard boot/*.s) $(wildcard platform/*.s)
# The sound driver (platform/lps/) is part of this project.
SRCS_C = $(wildcard boot/*.c) $(wildcard platform/*.c) $(wildcard src/*.c) \
         $(wildcard platform/lps/*.c)

OBJS = $(patsubst %.s,$(OBJDIR)/%.o,$(SRCS_S)) \
       $(patsubst %.c,$(OBJDIR)/%.o,$(SRCS_C))

OPTIMIZE = -O2

INCLUDES = -Iinclude -Iplatform -Iplatform/lps -Isrc

CFLAGS  = $(OPTIMIZE) -g -gdwarf-4
# -m1 selects the SH-1 ISA. -mrenesas is not optional: without it,
# __attribute__((interrupt_handler)) generates the wrong prologue, and the
# calling convention stops matching the BIOS.
CFLAGS += -m1 -mrenesas
# Emit header dependencies alongside each object, so editing a header actually
# rebuilds what depends on it.
CFLAGS += -MMD -MP
CFLAGS += -ffreestanding
CFLAGS += -falign-functions=4 -ffunction-sections -fdata-sections
CFLAGS += -fomit-frame-pointer -fno-asynchronous-unwind-tables -fno-unwind-tables
CFLAGS += $(INCLUDES)
CFLAGS += -DCASIO_LOOPY

# Which ROM set to build from. tools/sfc.py identifies the images by hash
# and reports exactly what is missing. The US and Japanese releases differ
# in 47 of the 99 puzzle layouts (see docs/levels.md), so these are two games
# and not two brandings. The European releases are not supported.
#
#   us (default)                 - US ROM: "Bust-A-Move" title, US levels.
#   jp                           - JP ROM: "Puzzle Bobble" title, JP levels.
# One release per build: a title screen belongs with its own puzzles.
ROMSET ?= us

# Compile a replay script into the cartridge and drive the game from it,
# bypassing the pad. LoopyMSE's synthesised input lands on a minority of
# frames, which makes any question about behaviour over time unanswerable from
# outside. See platform/lp_autopilot.c. Implies TRACE.
AUTOPILOT ?= 0
ifeq ($(AUTOPILOT),1)
CFLAGS += -DLP_AUTOPILOT -DLP_TRACE_BOOT
endif

# AUTOPLAY=1: the cartridge plays the whole 1P game by itself from
# power-on, for capturing footage on the console -- intro, title, menu,
# rounds 1-99 and the boss (src/autoplay.c's search, in each frame's spare
# time), the ending and RESULTS -- then leaves the title to its demos. No
# pad or mouse is read. Writes LoopyPbob-US-autoplay.bin (and -JP-), never
# the release ROMs. Not with AUTOPILOT, REPLAY or a SCENE=.
AUTOPLAY ?= 0
ifeq ($(AUTOPLAY),1)
ifeq ($(AUTOPILOT),1)
$(error AUTOPLAY=1 and AUTOPILOT=1 are separate builds)
endif
CFLAGS += -DLP_AUTOPLAY
endif
# APSTATS=1 (with AUTOPLAY=1): the same ROM, also keeping what the search
# gets on this machine -- steps a frame, frames starved, deadlines met
# mid-search by phase, the worst decision, CONTINUE? screens -- in SRAM
# where PROFLOG's log goes, rewritten once a second. Dump the save and
# read it with tools/apstats.py. Writes LoopyPbob-US-autoplay-stats.bin.
APSTATS ?= 0
ifeq ($(APSTATS),1)
ifneq ($(AUTOPLAY),1)
$(error APSTATS=1 needs AUTOPLAY=1)
endif
ifeq ($(PROFLOG),1)
$(error APSTATS=1 and PROFLOG=1 both log into the same SRAM)
endif
CFLAGS += -DLP_APSTATS -DPB_AUTO_STATS
endif

# Boot checkpoint trace via BM0's buffer control register; see
# lp_platform.h (the markers keep its colour-buffer bit clear). The serial
# port is not a reliable early-boot channel, but BM_COL_LATCH[0] is logged
# on write by LoopyMSE and survives a hard hang.
TRACE ?= 0
ifeq ($(TRACE),1)
CFLAGS += -DLP_TRACE_BOOT
endif

# On-screen/serial frame-time breakdown; see platform/lp_main.c.
PROFILE ?= 0
ifeq ($(PROFILE),1)
CFLAGS += -DLP_PROFILE -DLP_TRACE_BOOT
endif
# PROFLOG=1 (with PROFILE=1) also logs every window of the readout into
# SRAM after the game's own blocks, for a console session to be dumped
# and read with tools/proflog.py (docs/perf.md pass 39). Cleared at boot.
PROFLOG ?= 0
ifeq ($(PROFLOG),1)
CFLAGS += -DLP_PROFLOG
endif

# Blitter self-test: draws a fixed script through every compositing
# primitive and holds a checksum of the framebuffer on screen, so a
# change meant to be invisible can be proved so. See docs/perf.md.
BLITTEST ?= 0
ifeq ($(BLITTEST),1)
CFLAGS += -DLP_BLITTEST
endif

# Playfield-cache self-test: composes every playing frame twice, once
# from the cache and once with it dropped, and compares. Green bar =
# they have all agreed, red bar under it = one did not. See DrawGame()
# in platform/lp_main.c and docs/perf.md.
CACHETEST ?= 0
ifeq ($(CACHETEST),1)
CFLAGS += -DLP_CACHETEST
endif

# Partial-clear self-test: after every LP_FbClear() the framebuffer must
# equal the backdrop, and this checks all 57344 bytes of it. A writer
# that does not declare what it touched turns the top of the screen red
# for the rest of the run. See platform/lp_video.c and docs/perf.md.
DIRTYTEST ?= 0
ifeq ($(DIRTYTEST),1)
CFLAGS += -DLP_DIRTYTEST
endif

# PAGETEST=1 reads the VRAM page back after every blit and compares it
# with the framebuffer: a band the dirty-band blit left out reddens
# rows 4-7 for the rest of the run. PAGETEST=2 withholds a band on
# purpose, to prove the test can fail. BLITALL=1 sends every band every
# frame, the way the port did before the console measured that at
# 8.1 ms (docs/perf.md "Real hardware").
PAGETEST ?= 0
ifeq ($(PAGETEST),1)
CFLAGS += -DLP_PAGETEST
endif
ifeq ($(PAGETEST),2)
CFLAGS += -DLP_PAGETEST -DLP_PAGETEST_FAULT
endif
BLITALL ?= 0
ifeq ($(BLITALL),1)
CFLAGS += -DLP_BLIT_ALL
endif
# PROFT=2 puts the launcher furniture's own split on the frozen third
# line of a PROFILE=1 AUTOPILOT=1 or SCENE=vs build, in place of the
# frame's phases: Y its total, S the strip copies, G the wheel, A the
# pointer, L the crew, R the hatch and the balls (docs/perf.md pass 22).
# PROFT=3 shows the frames that crossed a field instead: their share,
# then their mean clear, launcher, blit, field and tracer (pass 27).
# PROFT=4 counts the pointer and crew draws per 100 frames and gives
# the microseconds of one draw of each.
# PROFT=5 shows the CACHED frames that crossed a field alone (H): their
# share, then their mean field, clear, launcher and blit phases and
# the rest of their CPU time (L) -- the budget of an aiming frame.
# PROFT=6 splits that rest: logic, the flight-and-tracer phase, the
# tracer's prediction and dots within it, and sprites+overlay+shot.
# PROFT=7 counts the 1P wheel's strip misses per 1000 frames and shows
# the run-sprite arena: KB used in the current half, halves emptied,
# entries held, sprites built per 1000 frames.
# PROFT=8 splits the heavy cached frames' S: sprites remainder, the 1P
# wheel, the shot balls; then the pop effects' sprites a frame and the
# share of those frames that had any.
# PROFT=9 splits the 1P wheel block over the same frames: hit test,
# (F: unused since pass 33), tile draw, keep, and the block's phase O.
# PROFT=10 is a boot bench of the sprite primitives: microseconds a
# draw for a mask tile, a run tile, a mask quad, an LP_FbSpriteF quad,
# a ball and a 64x24 StripCopy.
# PROFT=11 is a boot bench of the blit's and the clear's primitives:
# microseconds per DMA of 8, 32, 128, 1024 words into VRAM, and per
# LP_CopyEq of 256 and 2048 bytes.
# PROFT=12 is a boot bench of the bus: cycles per longword load from
# RAM, longword store, load-and-store pair, longword load from ROM,
# byte load, word load (instruction included; I is 11).
# PROFT=13 counts a frame's bytes: restored by the clear, sent by the
# blit, declared by the touches, dirty bands, DMA transfers.
# PROFT=14 is a boot bench of VRAM from the CPU: cycles per longword
# store and load, then a band of eight rows by the CPU and by eight
# row DMAs at 32 and 96 px, microseconds.
# PROFT=15 takes a tile draw apart: the hash lookup, the mask rows,
# the touch with and without guards, a quad's rows, a ball's runs.
PROFT ?= 1
CFLAGS += -DLP_PROFT=$(PROFT)
# PROFFINE=1 reads the profiler's clock under the 2 ms tick (ITU1's
# counter), which LoopyMSE cannot emulate: console builds only. Without
# it every phase column is aliased against the field (pass 28).
PROFFINE ?= 0
ifeq ($(PROFFINE),1)
CFLAGS += -DLP_PROF_FINE
endif

# STRIPTEST=1 composes every playing frame twice -- once as the game
# would and once with the launcher and HUD strip caches (and the
# playfield cache) forced to miss -- and holds a green bar while the two
# have always agreed, a red one once they have not. It needs STACKSIZE=4K to
# link now (pass 38). See docs/perf.md
# pass 9. Do not combine with CACHETEST=1: they would nest.
STRIPTEST ?= 0
ifeq ($(STRIPTEST),1)
CFLAGS += -DLP_STRIPTEST
endif

# SCENE=vsend boots into the versus ending instead of the title, because
# reaching it honestly means beating all ten opponents. FROM= skips that
# many of its frames and then HOLDS there, so a capture is deterministic
# however long the emulator takes to boot; FROM=0 (the default) lets it
# run. It is 0x1842 frames in all: the roll starts at 0x348, the
# landscape begins rising at 0x133C and THE END lands at 0x1716.
SCENE ?=
FROM ?= 0
ifeq ($(SCENE),vsend)
CFLAGS += -DLP_VSEND -DLP_VSEND_FROM=$(FROM)
endif
# SCENE=results boots into the RESULTS screen, FROM= being the scroll it
# starts at rather than a frame (it runs -232 to 544, a pixel a frame).
ifeq ($(SCENE),results)
CFLAGS += -DLP_RESULTS -DLP_RESULTS_FROM=$(FROM)
endif
# SCENE=tally boots the two-human tally on a 2-1 session, for its END.
ifeq ($(SCENE),tally)
CFLAGS += -DLP_TALLY
endif
# SCENE=edshort boots into the SHORT form of the 1P ending, which needs
# round 100 cleared on a password carrying fewer than four credits.
# FROM= skips that many of its frames and holds there: it is 0x334
# blank, then 0x1464 of the roll (whose own first record lands 0xDC into
# that), then one load frame and 0x258 of the closing message -- 0x19F1
# in all. The Japanese build has no short form, so the hook is a no-op
# there and boots the title as usual.
ifeq ($(SCENE),edshort)
CFLAGS += -DLP_EDSHORT -DLP_EDSHORT_FROM=$(FROM)
endif
# SCENE=title boots into the title and SCENE=intro into the Taito intro,
# each held once FROM= frames have run, for frame comparisons.
ifeq ($(SCENE),title)
CFLAGS += -DLP_TITLEH -DLP_TITLEH_FROM=$(FROM)
endif
ifeq ($(SCENE),intro)
CFLAGS += -DLP_INTROH -DLP_INTROH_FROM=$(FROM)
endif
# SCENE=vsdemo boots straight into the attract's versus demo and holds it
# once FROM= of its frames have played (the HANDICAP levels as reset
# leaves them).
ifeq ($(SCENE),vsdemo)
CFLAGS += -DLP_VSDEMOH -DLP_VSDEMOH_FROM=$(FROM)
endif
# SCENE=handicap boots the two-human HANDICAP screen, as 1P VS 2P from
# the menu reaches it.
ifeq ($(SCENE),handicap)
CFLAGS += -DLP_HANDICAPH
endif
# SCENE=controller boots CONTROLLER SELECT, as OPTION reaches it.
ifeq ($(SCENE),controller)
CFLAGS += -DLP_CONTROLLERH
endif
# SCENE=menu boots the mode menu.
ifeq ($(SCENE),menu)
CFLAGS += -DLP_MENUH
endif
# MOUSESCRIPT=n drives a scripted mouse from power-on (platform/lp_main.c,
# MouseScript), for captures of the pointer; MOUSESTEPS= stops it after
# that many steps (its own switch: FROM= is the SCENE hooks').
ifneq ($(MOUSESCRIPT),)
CFLAGS += -DLP_MOUSESCRIPT=$(MOUSESCRIPT)
ifneq ($(MOUSESTEPS),)
CFLAGS += -DLP_MOUSESCRIPT_STEPS=$(MOUSESTEPS)
endif
endif
# SCENE=edlong boots the ending's nine stages, for a frame comparison.
# FROM= holds it at that frame of the whole ending ($0334 counted from
# the build) once it gets there: stage 3 starts at 3363, stage 6 at 5946.
ifeq ($(SCENE),edlong)
CFLAGS += -DLP_EDLONG -DLP_EDLONG_FROM=$(FROM)
endif
# SCENE=edmid boots the ending's THIRD form (8F:C0BD with $0B06 set,
# which every game started from the mode menu carries): the dispatcher's
# stages 0 and 1, then the short form's roll and message. That, not the
# blank short form, is what a game continued below four credits gets;
# the short form is a password carrying no credits. The JP build has neither.
# FROM= holds the chest scene (stage 1) at that frame of its 1920 once
# it gets there, for a deterministic capture: the scroll lands and the
# CONGRATULATIONS wave starts at 1208, the letters settle around 1500.
ifeq ($(SCENE),edmid)
CFLAGS += -DLP_EDMID -DLP_EDMID_FROM=$(FROM)
endif
# SCENE=round boots a 1P game at round FROM (1-based), no menu: the way
# to a theme's own rounds (16 for theme 3, 51 for 13, 93 for 2).
ifeq ($(SCENE),round)
CFLAGS += -DLP_ROUND -DLP_ROUND_FROM=$(FROM)
endif
# TREMBLE=1 starts every 1P round three shots from the compress, so the
# pre-compress tremble (sub_00D2E4) is one landing away: for looking at
# it in the emulator and on the console without playing up to it.
# TREMBLE=2 adds a 16x8 marker at the top left: green while the field
# is lifted, red on a dropped frame, so a screen grab says which frame
# it caught (the drop lasts one frame in sixteen).
TREMBLE ?= 0
ifeq ($(TREMBLE),1)
CFLAGS += -DLP_TREMBLE_TEST
TREMBLEFX = 1
endif
ifeq ($(TREMBLE),2)
CFLAGS += -DLP_TREMBLE_TEST -DLP_TREMBLE_MARK
TREMBLEFX = 1
endif
# SCENE=vs boots straight into a versus match against the computer,
# skipping the menu and the character card. The strip caches (the
# launcher, the wheel and the HUD row) are VERSUS ONLY -- 1P draws the
# launcher uncached -- so STRIPTEST=1 has nothing to check without this.
ifeq ($(SCENE),vs)
CFLAGS += -DLP_VSPLAY
endif
# SCENE=vsbanner is SCENE=vs with every round decided as it starts, so
# the round-end banners fly in again and again -- for timing or checking
# them without playing a round out (docs/perf.md pass 57).
ifeq ($(SCENE),vsbanner)
CFLAGS += -DLP_VSPLAY -DLP_VSBANNER
endif
# SCENE=challenge boots CHALLENGE RECORD straight away (with AUTOPILOT=1
# the autopilot plays it), for profiling the mode.
# SCENE=chwild is the same with a wild ball owed from the start (JP).
# SPLASH=0 leaves out the Sticker Shock splash at power-on, which a frame
# comparison of the boot wants out of the way.
SPLASH ?= 1
CFLAGS += -DLP_SPLASH=$(SPLASH)

# REPLAY=1 takes the pad from src/pb_replay.h, once the round's card is done, and
# deals its colours: tools/replay_gen.py makes the header from `./pbhost plan R`,
# and lua/fx104_replay.lua plays the same plan on the original. A test fixture.
REPLAY ?= 0
ifeq ($(REPLAY),1)
CFLAGS += -DLP_REPLAY
endif

# SCENE=chcont boots the CONTINUE? screen in its CHALLENGE form.
ifeq ($(SCENE),chcont)
CFLAGS += -DLP_CH_CONT
endif
# SCENE=chbonus is the same with an empty field, for the SPECIAL BONUS panel.
ifeq ($(SCENE),chbonus)
CFLAGS += -DLP_CHALLENGE -DLP_CH_BONUS
endif
ifeq ($(SCENE),chwild)
CFLAGS += -DLP_CHALLENGE -DLP_CH_WILD
endif
ifeq ($(SCENE),challenge)
CFLAGS += -DLP_CHALLENGE
endif

# SCENE=boss boots round 100 straight away -- reaching it honestly means
# ninety-nine rounds or typing a password on the grid. FROM= is the shot
# counter it starts on: FROM=8 puts the flap's garbage volley one frame
# away, which is otherwise eight shots into the fight.
ifeq ($(SCENE),boss)
CFLAGS += -DLP_BOSS -DLP_BOSS_FROM=$(FROM)
endif

# SCENE=continue boots the 1P continue screen, which otherwise takes a
# game over to reach. FROM= is the credit count it starts with: at 0 the
# screen is the password half instead, the way 8F:B3B1 has it.
ifeq ($(SCENE),continue)
CFLAGS += -DLP_CONTINUE -DLP_CONTINUE_FROM=$(FROM)
endif

# make can't see changes to CFLAGS: an object built once with AUTOPILOT unset
# would silently linger when you next `make AUTOPILOT=1` (the .o looks
# up-to-date). Stamp the active feature flags into a sentinel every object
# depends on; its mtime only bumps when the flag set actually changes, forcing
# exactly the needed rebuild. (Pattern from LoopyDOOM.)
#
# This rule appears before `all`, so pin the default goal explicitly.
.DEFAULT_GOAL := all
# BDSCROLL=1 draws the backdrop scroll of themes 2, 3 and 13 (the
# original's sub_00D223: a drift on rounds 16-22 and 93-99, a four-frame
# step on 51-57; docs/disasm.md "Backdrop animation"). The state machine
# and the round-clear wait it gates run either way; this is only whether
# the scrolled band is COMPOSED. It is implemented and the code's own
# default is on (LP_BDSCROLL in lp_main.c), but it moves the backdrop
# under the cached resting-bubble composite on most frames of those
# rounds, which rebuilds that composite every such frame. Measured
# 2026-09-05 (PROFILE=1 SCENE=round FROM=16, the drift's fast stretch):
# 52-81 ms a frame, 12-19 fps, every frame over a field -- against the
# same round's 17 ms with it off. So it ships OFF here until that is
# paid for (docs/perf.md; the rebuild is the resting bubbles redrawn,
# not the band copy). User decision 2026-09-05; docs/assets.md register
# item 3.
BDSCROLL ?= 0
CFLAGS += -DLP_BDSCROLL=$(BDSCROLL)

# Four compromises for the console, each a flag that ships ON and
# restores the original when turned off (user decision 2026-09-07;
# docs/assets.md register items 5-8).
# TITLESTILL=1: the title's starfield is one still picture: no scroll
#   and no twinkle (each was a whole-surface restore and blit a frame,
#   17 ms of copy on the console); the two characters' scripts stay.
#   Since pass 55 the moving field is BG1, scrolled and swapped by the
#   hardware, and TITLESTILL ships 0 -- the original's title.
# TITLESTARS=1 (with TITLESTILL): the stars twinkle one at a time --
#   a star chosen at random flips to its other page every sixteen
#   frames, twice over, then another -- instead of the whole field's
#   page swap. Only stars no logo, shadow or text covers.
# LOGOSTILL=1: the Taito mark is shown at its final size for the frames
#   the zoom took, instead of the software zoom (a full-screen render a
#   frame). Since pass 56 the zoom draws only the rows and spans the mark
#   covers, from a picture decoded once, and LOGOSTILL ships 0.
# GLINTDIV=4: the bubbles' glint (the trapped creature's stir) plays on
#   one pick in four; the picks, and so the RNG, are unchanged.
# POPDIV=4: a quarter of a popped group's creatures fly out -- never
#   fewer than one, rounded up, the lowest bubbles first; the bursts
#   are unchanged.
# POPVS=1: in versus, one creature a popped group, the lowest.
# HURRYHOLD=1: the hurry-up badge shows HURRY UP!! once, then holds
#   each digit for the sixty frames the original spent alternating it
#   with the badge (6, 5, 4, 3, 2 appear on the same frames, with the
#   same beeps); the sixth badge before the auto-fire is held as the 2.
#   Every switch of that strip was a redraw, a keep and a blit on a
#   frame that was usually an aiming frame, and so a doubled field.
# TREMBLEFX=1: the pre-compress tremble (sub_00D2E4, docs/disasm.md): the
#   field 2 px high with a one-frame drop every 16 frames, then every 8,
#   for the last two shots before a compress. Each drop is two field
#   rebuilds, ~45 ms apiece on the console, and the user found it awful
#   there (2026-09-07). Off: the field stays put; the warning sound keeps
#   its ROM frame. TREMBLE=1/2 (the test hooks) turn it on.
TREMBLEFX ?= 0
# CREDITDIGITS=1: the CONTINUE? screen's CREDIT count in decimal. The
#   original prints one glyph, 0x1B0 + (credits & 15), so ten or more
#   credits show as the character after 9 ("CREDIT =" for thirteen, seen
#   on the SNES); a password can hand out up to 99. User decision
#   2026-09-07; CREDITDIGITS=0 restores the glyph.
CREDITDIGITS ?= 1
TITLESTILL ?= 0
TITLESTARS ?= 1
LOGOSTILL ?= 0
GLINTDIV ?= 4
POPDIV ?= 4
HURRYHOLD ?= 1
POPVS ?= 1
CFLAGS += -DLP_TITLE_STILL=$(TITLESTILL) -DLP_LOGO_STILL=$(LOGOSTILL)
CFLAGS += -DLP_TITLE_STARS=$(TITLESTARS)
CFLAGS += -DPB_GLINT_DIV=$(GLINTDIV) -DLP_POP_DIV=$(POPDIV)
CFLAGS += -DLP_HURRY_HOLD=$(HURRYHOLD) -DLP_POP_VS_ONE=$(POPVS)
CFLAGS += -DLP_TREMBLE_FX=$(TREMBLEFX) -DLP_CREDIT_DIGITS=$(CREDITDIGITS)

FLAGSIG := ROMSET=$(ROMSET) SPLASH=$(SPLASH) REPLAY=$(REPLAY) AUTOPILOT=$(AUTOPILOT) AUTOPLAY=$(AUTOPLAY) APSTATS=$(APSTATS) TRACE=$(TRACE) PROFILE=$(PROFILE) PROFLOG=$(PROFLOG) BLITTEST=$(BLITTEST) CACHETEST=$(CACHETEST) DIRTYTEST=$(DIRTYTEST) STRIPTEST=$(STRIPTEST) PAGETEST=$(PAGETEST) BLITALL=$(BLITALL) PROFT=$(PROFT) PROFFINE=$(PROFFINE) OPTIMIZE=$(OPTIMIZE) SCENE=$(SCENE) FROM=$(FROM) BDSCROLL=$(BDSCROLL) TITLESTILL=$(TITLESTILL) TITLESTARS=$(TITLESTARS) LOGOSTILL=$(LOGOSTILL) GLINTDIV=$(GLINTDIV) POPDIV=$(POPDIV) HURRYHOLD=$(HURRYHOLD) POPVS=$(POPVS) TREMBLE=$(TREMBLE) TREMBLEFX=$(TREMBLEFX) CREDITDIGITS=$(CREDITDIGITS)
.PHONY: force
force:
$(OBJDIR)/.flags: force
	@mkdir -p $(OBJDIR)
	@printf '%s\n' '$(FLAGSIG)' | cmp -s - $@ 2>/dev/null || printf '%s\n' '$(FLAGSIG)' > $@

SIZEDEFS  = -Wl,--defsym=SRAMSIZE=$(SRAMSIZE)
SIZEDEFS += -Wl,--defsym=STACKSIZE=$(STACKSIZE)

LDFLAGS  = -nostartfiles -Wl,--gc-sections -Wl,--no-warn-rwx-segment
# A stray section silently vanishing is a very expensive bug on a machine with
# no MMU; make it a link error instead.
LDFLAGS += -Wl,--orphan-handling=error -Wl,--print-memory-usage
LDFLAGS += $(SIZEDEFS) -Wl,-T $(LDSCRIPT)

# picolibc supplies string/memory routines and malloc. It must come after the
# objects; the stdio FILE layer is never referenced (see lp_sys.c).
LIBS = -lc

# Note: the printf family comes from platform/lp_printf.c, not picolibc --
# this toolchain's default picolibc printf silently drops %s and field widths.

# Assets extracted from the SNES ROM(s) at build time. The ROMs are not in
# this repository and never may be, so these headers are generated, never
# committed -- tools/extract_pb.py verifies each image by SHA-1 before
# reading it (set PB_SNES_DIR to the directory holding the dumps; default
# ../snes).
#
# The headers depend on the flag sentinel, so changing ROMSET
# regenerates them. It used to say a ROMSET change needed `make clean`,
# which was worse than it sounds: `clean` does not remove the headers,
# so switching ROMSET quietly built the previous set's ROM. Four
# ROMSETs built in a row came out with the same checksum, which is how
# it was found.
# Every header the extractor writes, as one grouped target: a deleted
# one regenerates, and a parallel build orders them before any object.
GEN_HEADERS = $(addprefix src/,pb_audio.h pb_backdrop.h pb_boss.h pb_buildcfg.h \
              pb_cards.h pb_crew.h pb_demo.h pb_ending.h pb_frame.h \
              pb_gfx.h pb_howto.h pb_intro.h pb_levels.h pb_menu.h pb_opening.h \
              pb_password.h pb_physics.h pb_title.h pb_vs.h pb_vscard.h)

.PHONY: all clean rom dump gen

all: rom

# The version the splash shows: the newest v* tag, by tools/pb_version.py, which
# rewrites the header only when it changes. Taken in gen, in the source tree,
# since the copy scripts/build.sh builds in has no .git.
.PHONY: version
version:
	python3 tools/pb_version.py src/pb_version.h
src/pb_version.h:
	python3 tools/pb_version.py $@

gen: version $(GEN_HEADERS)

$(GEN_HEADERS) &: tools/extract_pb.py tools/sfc.py tools/decode_levels.py \
                  tools/snescomp.py tools/snesgfx.py \
                  tools/pb_audio.py tools/pb_seq.py \
                  assets/audio/instruments.toml $(OBJDIR)/.flags
	python3 tools/extract_pb.py --romset $(ROMSET)

rom: $(ROM) $(ROMSWP)

$(OBJS): $(GEN_HEADERS) src/pb_version.h

$(ELF): $(OBJS)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@

$(ROM): $(ELF)
	$(OBJ) -O binary $< $@
	$(FIXROM) $@

# The little-endian image MAME takes: each 16-bit word's two bytes
# swapped (the cartridge bus is 16 bits wide).
$(ROMSWP): $(ROM)
	dd if=$< of=$@ conv=swab status=none

$(OBJDIR)/%.o: %.s $(OBJDIR)/.flags
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/%.o: %.c $(OBJDIR)/.flags
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

dump:
	@echo "size: $$(stat -c%s $(ROM)) bytes"
	@od -Ax -tx1 $(ROM) | head -2

clean:
	rm -rf $(OBJDIR) $(ELF) $(ROM) $(ROMSWP)

# Pull in the generated header dependencies. Must come last, and the dash
# suppresses the "no such file" noise on a clean tree.
-include $(OBJS:.o=.d)
