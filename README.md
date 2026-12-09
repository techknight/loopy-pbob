# Loopy Pbob

[![Part of Sticker Shock](docs/badge-event.svg)](https://loopystickershock.com/)

A port of Taito's Puzzle Bobble to the Casio Loopy, from the Super Famicom
original and its US release, Bust-A-Move: 1P PLAY's ninety-nine rounds and
the boss, VS PLAY against a friend or the computer, and CHALLENGE RECORD.

The ROM this builds boots as the SNES does -- the Taito intro, Bub and Bob's
cards, the title, the mode menu with its OPTION and CONTROLLER SELECT pages,
the attract demos -- and runs the game's own rules, rounds and scripts from
there (`src/`, `platform/lp_main.c`): its aim vectors and score tables, its
special bubbles, its computer player, its passwords, which work both ways
with the original's, its endings and RESULTS. The music and effects are
decoded at build time from the ROM's SPC700 driver data and played on the
Loopy's synth (`platform/lps/`). On the host, the game core is tested
against the original's own behaviour (`host/`).

This is **version 1.0** (tag `v1.0`), the whole game. The splash screen
before the Taito intro shows the version a ROM was built from.

![Round 1 on the Loopy](docs/img/round1.png) ![A VS match, both players' first bubbles in the air](docs/img/vs.png) ![CHALLENGE RECORD](docs/img/challenge.png)

Nothing from the game is in this repository but a few screenshots in
`docs/img/`: no code, art, levels, music or tables. Everything is extracted
at build time from a ROM image you supply.

## Two releases, two games

The Japanese original and the US release share an engine, but **47 of the
99 rounds differ**: Taito reworked layouts for the overseas release, often
making them harder. The US round 2 below has a whole extra row. Each build
is one release, title screen and puzzles together, so the Japanese build
is a genuinely different game and not just different branding.

![Round 2 in the US and Japanese versions](docs/img/round2-us-vs-jp.png)

`tools/decode_levels.py` decodes both regions' layouts; the notes are in
[docs/levels.md](docs/levels.md).

## New features

Things the Loopy does that the Super Famicom did not:

- **Optional mouse support.** Casio's XN-110 mouse plays everything one
  player can: in a round it aims the launcher in fine steps as it moves
  and its left button fires, with Bub turning the crank as he does for
  the gamepad; on the menus, OPTION, CONTROLLER SELECT, the password and
  CONTINUE? an arrow pointer picks with a left click; and the right
  button is Start, to pause and to skip. The gamepad stays fully
  supported: the two share the controller port, and the game follows
  whichever is plugged in. 1P VS 2P, two players on one controller,
  is the gamepad's.

  <img src="docs/mouse.jpg" width="240" alt="The Casio Loopy mouse, XN-110">

- **Records that last.** The SNES cartridge has no battery, so its RESULTS
  records start over at every power-on. Here the battery RAM keeps them:
  the best 1P round and score, the versus tallies and the CHALLENGE
  record, and the CONTROLLER SELECT layout with them.

The rest of the port's own additions -- the Sticker Shock screen, the
credit count past nine, the password caret, the shared gamepad's keys on
CONTROLLER SELECT and HANDICAP -- are in
[docs/assets.md](docs/assets.md), "Additions", with everything else that
differs from the SNES.

## What you need

- Your own dump of **Bust-A-Move (USA)** or **Puzzle Bobble (Japan)** for
  the Super Famicom. The build checks each image by SHA-1 and reads nothing
  else:

  | Image | SHA-1 |
  |---|---|
  | Bust-A-Move (USA).sfc | `43b8da73ee83c82b3a70092503f26c73e2333eee` |
  | Puzzle Bobble (Japan).sfc | `918c7b5bf263001cc4bfc53b4a42dac1fd4f897a` |

  Both are 512 KB LoROM images; the hashes are of the image itself, so a
  dump with a 512-byte copier header works too. Put them in `../snes`
  (beside this repository), or point `PB_SNES_DIR` at the directory that
  holds them. Any file name ending `.sfc`, `.smc`, `.bin` or `.rom` will
  do: the build finds each image by its hash. One image is enough; the
  build makes the release it has. The European releases are not
  supported.
- Linux or WSL2 with GNU make, python3 and git. On Windows, clone and build
  from a WSL2 shell.
- The [Wonderful Toolchain](https://wonderful.asie.pl/)'s `sh-elf-gcc`;
  `scripts/setup-toolchain.sh` installs it.

## Building

    scripts/build.sh

builds each release whose SNES image it finds, Japanese then US (with only
one image it builds that one and says which it skipped), and produces for
each

- `LoopyPbob-US.bin` / `LoopyPbob-JP.bin`: native byte order, for LoopyMSE
  and the Floopy Drive
- `LoopyPbob-US-little-endian.bin` / `LoopyPbob-JP-little-endian.bin`:
  little endian, for MAME

and files the same ROMs under `release/`, named by the
[No-Intro](https://wiki.no-intro.org/index.php?title=Naming_Convention)
convention with the version from the newest `v*` tag:
`Bust-A-Move (USA) (v1.0) (Aftermarket) (Unl).bin` and
`Puzzle Bobble (Japan) (v1.0) (Aftermarket) (Unl).bin`, with the
little-endian copies of the same names in `release/LittleEndian-for-MAME/`.
A build given any other switch is a test build and leaves `release/` alone.

`scripts/build.sh ROMSET=us` or `ROMSET=jp` builds one, and needs only that
release's image. Other arguments go on to make (`scripts/build.sh
PROFILE=1`; the switches are described in the Makefile, and the profiler's
in [docs/perf.md](docs/perf.md)). A tree on a Windows drive (`/mnt/...`) is
built from a copy in the WSL file system, because compiling on the Windows
drive is slow; the ROMs are copied back.

`scripts/build.sh AUTOPLAY=1` builds `LoopyPbob-US-autoplay.bin` (and
`-JP-`), a ROM that plays the whole single-player game by itself from
power-on, for recording footage on the console: the intro and title, 1P
PLAY from the beginning, rounds 1 to 99, the boss, the ending and RESULTS,
after which it leaves the title to its attract demos. Nothing on the
controller port is read. Each screen takes its presses through its own
input code, and the rounds are played by `src/autoplay.c`, which plays
every shot out on copies of the round in the time each frame has spare,
so the game keeps its frame rate while it thinks. It never takes a
release ROM's name. `./pbhost autoplay 3` and `./pbhost autoboss 30`
play every round, and the boss, with the same search on the host.

`make -f Makefile.host && ./pbhost` builds and runs the host tests of the
hardware-free game core, under the address and undefined-behaviour
sanitisers.

## Playing

Write a ROM from `release/` (or `LoopyPbob-US.bin` / `LoopyPbob-JP.bin`,
the same files) to a Floopy Drive, or open it in LoopyMSE (LoopyMSE and the
Loopy BIOS images it needs are not part of this repository); MAME takes
the copies in `release/LittleEndian-for-MAME/`. The records go in the
cartridge's battery RAM; the ROM's header declares 8 KB of it.

The gamepad's layout is the original's, and CONTROLLER SELECT on the mode menu
changes it as on the SNES:

| Loopy | What it does |
|---|---|
| D-pad | aim; move the menu cursor |
| L, R | aim in fine steps |
| A, B | fire; choose |
| C, D | unused, as the SNES's Y and X are, until CONTROLLER SELECT assigns them |
| Start | start; pause |

With the XN-110 mouse plugged in instead, an arrow pointer appears on
every screen that offers a choice:

| Mouse | What it does |
|---|---|
| Move | aim in fine steps in a round; move the pointer, and the menu cursor with it, elsewhere |
| Left button | fire; pick the item under the pointer; skip the intro and the screens you click through |
| Right button | the same as Start: pause; skip |

## Two Player Mode

The Loopy has only one controller port, so in 1P VS 2P mode the two players share
the same gamepad: 1P aims with the d-pad and fires with L, 2P aims with C and D
and fires with R. The same keys pick each player's level on the HANDICAP
screen before the match, which shows them under its two panels, and
CONTROLLER SELECT explains them on its right half. Two players need the
gamepad, so with a mouse plugged in, swap to the gamepad for this mode;
the game notices the change at once.

## The rules of this port

- **The port is driven by the original's code.** Every behaviour, timing,
  animation and table is traced to the routine or data it came from in the
  SNES game, and cited where it is implemented (`80:A5CF`-style bank and
  address in the US ROM). Emulator observation, in BizHawk on the original
  and LoopyMSE on the port, only ever verifies a result derived from the
  disassembly; it is never the source. Whatever cannot be traced stays
  unported.
- **Every deviation is declared** in [docs/assets.md](docs/assets.md):
  what the Loopy's hardware cannot do as the SNES does, and what the port
  adds.
- **How it works**: the reverse-engineering notes are in
  [docs/disasm.md](docs/disasm.md) and the files beside it; what it costs
  on the console is in [docs/perf.md](docs/perf.md).
- **The gamepad or the XN-110 mouse.** Every screen works with the
  gamepad, and every one-player screen with the mouse alone.

## Layout

    boot/       SH-1 startup and vector table (loopy-homebrew-template)
    include/    Loopy hardware and BIOS headers
    platform/   the Loopy backend: video, input, clock, save, sound glue
    platform/lps/   the sound library: MIDI driver, sequencer, effects
    src/        the game core, free of hardware dependencies
    host/       native harness for the core (sanitisers, tests)
    tools/      linker scripts, ROM checksum, the SNES extractor and decoders
    lua/        BizHawk Lua scripts that observe the original, for verification only
    assets/     hand-made inputs only (the instrument map)
    data/       hand-made inputs only (the title screens' sprite and text places)
    test/       goldens and replay inputs
    scripts/    build, toolchain setup, emulator capture
    docs/       reverse-engineering, hardware and performance notes

## Licence

GPL-2.0-or-later; see [COPYING.md](COPYING.md) and [NOTICE.md](NOTICE.md)
for the third-party parts: the start-up code and hardware headers are
Kasami's loopy-homebrew-template (zlib), and the music sequencer is adapted
from LoopyDOOM (GPL). Puzzle Bobble and Bust-A-Move are Taito's; this
project is not affiliated with or endorsed by Taito, Nintendo or Casio.
