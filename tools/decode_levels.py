"""Decode the Puzzle Bobble level table from a SNES ROM image.

Discovered format (US ROM, file offset 0xBB7B for level 1):
  - one record = 35 bytes: a 34-byte grid + one attribute byte
  - the grid is 9 rows, nibble-packed in reading order: even rows hold 8
    cells, odd (staggered) rows 7 -> 68 nibbles = 34 bytes
  - the attribute byte is 0xFF for most levels (0x72 on level 5 -- meaning
    not yet established; flagged in the output)
  - nibble 0 = empty; observed colour codes match the live grid at $7ED200:
    2=red 3=yellow 4=green 7=blue (more appear in later levels)

Usage: python3 decode_levels.py <rom.sfc> [start_offset] [count]
Renders each level as ASCII for eyeball verification against the game.
"""

from __future__ import annotations

import sys

LEVEL1_US = 0xBB7B
ROWS = 9
CELLS = (8, 7) * 5  # even, odd, ...
NIBBLES = sum(CELLS[:ROWS])  # 68
RECORD = NIBBLES // 2  # 34 bytes

GLYPH = {0: "."}
for code, ch in zip(range(1, 16), "123456789ABCDEF"):
    GLYPH[code] = ch


def nibbles(data: bytes):
    for b in data:
        yield b >> 4
        yield b & 0xF


def decode_level(data: bytes) -> list[list[int]]:
    it = nibbles(data)
    return [[next(it) for _ in range(CELLS[r])] for r in range(ROWS)]


def render(grid: list[list[int]]) -> str:
    out = []
    for r, row in enumerate(grid):
        pad = " " if r % 2 else ""
        out.append(pad + " ".join(GLYPH.get(c, "?") for c in row))
    return "\n".join(out)


def read_table(rom: bytes, start: int, count: int):
    """Yield (index, offset, grid, attr). Stops at EOF or when a record
    stops looking like a level (a colour nibble above 0xE, which no level
    uses -- 0xF never appears inside grids)."""
    off = start
    for i in range(count):
        rec = rom[off:off + RECORD]
        if len(rec) < RECORD or any((b >> 4) == 0xF or (b & 0xF) == 0xF
                                    for b in rec):
            print(f"-- table ends after {i} levels at {off:#x}",
                  file=sys.stderr)
            return
        yield i, off, decode_level(rec), rom[off + RECORD]
        off += RECORD + 1


def main():
    path = sys.argv[1]
    start = int(sys.argv[2], 0) if len(sys.argv) > 2 else LEVEL1_US
    count = int(sys.argv[3], 0) if len(sys.argv) > 3 else 999
    with open(path, "rb") as f:
        rom = f.read()
    n = 0
    for i, off, grid, attr in read_table(rom, start, count):
        note = "" if attr == 0xFF else f"  attr={attr:#04x}"
        print(f"=== level {i + 1} @ {off:#x}{note}")
        print(render(grid))
        n += 1
    print(f"-- decoded {n} levels", file=sys.stderr)


if __name__ == "__main__":
    main()
