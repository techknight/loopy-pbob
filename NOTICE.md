# Notices

Puzzle Bobble for the Casio Loopy is licensed under the GNU General Public
License, version 2 or later. The full text is in `COPYING.md`.

## The Sticker Shock splash

`platform/lp_splash.c` and `tools/lp_splash_gen.py` come from Loopy Attorney, by
the same author. The lettering in `platform/lp_splash_art.h` is
[Home Video](https://ggbot.itch.io/home-video-font) and
[Public Pixel](https://ggbot.itch.io/public-pixel-font) by GGBotNet, CC0 1.0. The
mark is the author's own Sticker Shock event's (loopystickershock.com).

## Game data

**No Taito data is distributed with this project**, beyond a few screenshots
of the port in `docs/img/`. Game data, art and music are extracted at build
time from a SNES ROM image you supply, and the generated files are excluded
from version control. Puzzle Bobble and Bust-A-Move are trademarks of Taito.
This is an unofficial fan port, unaffiliated with any rights holder.

It is the author's own work, except for the third-party parts below.

## Kasami's loopy-homebrew-template (zlib)

[loopy-homebrew-template](https://github.com/kasamikona/loopy-homebrew-template)
supplies the cartridge program's base:
- the SH-1 boot code in `boot/`;
- the Loopy hardware and BIOS headers in `include/`;
- the linker scripts, the build skeleton and `platform/serial.c`;
- the SCI1 register setup in `platform/lps/lps_port.h`.

Altered files are marked as such. The zlib notice is in
`LICENSE-loopy-template.txt`.

## LoopyDOOM (GPL-2.0-or-later)

The sound driver in `platform/lps/` is the author's own loopy-soundlib. Two
parts of it are adapted from
[LoopyDOOM](https://github.com/ThroatyMumbo/LoopyDOOM)'s
`platform/i_music_loopy.c` by ThroatyMumbo: the sequencer's event-stream
design (`lps_seq.*`) and the sounding-note bitmaps (`lps_midi.*`).

## References

LoopyDOOM was also used as a reference for hardware behaviour.
[LoopyMSE](https://github.com/LoopyMSE/LoopyMSE) (GPL-3) was used only as a
reference for how the hardware behaves; no code was copied from it.
