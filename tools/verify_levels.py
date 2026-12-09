"""Compare live-grid dumps from lua/rip_levels.lua against the decoded
ROM level table.

A dump holds WRAM $7ED1C0..$7ED340: two sentinel lines then the grid at
+0x40 ($7ED200) -- 16-bit cells, one 0x20-byte line per row pair (even row
8 cells at +0x00, odd row 7 cells at +0x10), low byte = colour code.

Usage: python3 verify_levels.py <rom.sfc> <table_offset> <dumpdir> <tag>

Reports, per round: MATCH, or a rendered diff; and any content found beyond
the 9 rows the ROM records store (which would explain the records' trailing
byte). Exit code 1 on any mismatch.
"""

from __future__ import annotations

import sys

from decode_levels import RECORD, decode_level, read_table, render

GRID_OFF = 0x40  # grid base within the dump
ROWS_STORED = 9

# The loader translates two ROM nibble codes when populating the live grid,
# and ROM code 9 is a randomiser (a different live colour every load).
ROM_TO_LIVE = {10: 9, 12: 10}
ROM_RANDOM = 9


def live_rows(dump: bytes, nrows: int) -> list[list[int]]:
    rows = []
    for r in range(nrows):
        base = GRID_OFF + (r // 2) * 0x20 + (r % 2) * 0x10
        ncells = 8 - (r % 2)
        rows.append([dump[base + c * 2] for c in range(ncells)])
    return rows


def main():
    rom_path, table_off, dumpdir, tag = (
        sys.argv[1], int(sys.argv[2], 0), sys.argv[3], sys.argv[4])
    with open(rom_path, "rb") as f:
        rom = f.read()
    table = {i + 1: grid for i, _off, grid, _attr
             in read_table(rom, table_off, 999)}

    bad = 0
    n = 0
    import os
    for round_no in range(1, 100):
        path = os.path.join(dumpdir, f"grid_{tag}_r{round_no:02d}.bin")
        if not os.path.exists(path):
            break
        with open(path, "rb") as f:
            dump = f.read()
        n += 1
        live = live_rows(dump, ROWS_STORED)
        want = table.get(round_no)
        if want is None:
            print(f"round {round_no}: no ROM record?!")
            bad += 1
            continue
        ok = True
        for lr, wr in zip(live, want):
            for lc, wc in zip(lr, wr):
                w = ROM_TO_LIVE.get(wc, wc)
                if wc == ROM_RANDOM:
                    ok = ok and (lc != 0)  # any colour, but present
                else:
                    ok = ok and (lc == w)
        if not ok:
            bad += 1
            print(f"round {round_no}: MISMATCH")
            print("  rom:")
            print("    " + render(want).replace("\n", "\n    "))
            print("  live:")
            print("    " + render(live).replace("\n", "\n    "))
        # Anything below the stored 9 rows?
        extra = live_rows(dump, 16)[ROWS_STORED:]
        if any(any(c for c in row) for row in extra):
            print(f"round {round_no}: CONTENT BEYOND ROW 9:")
            for i, row in enumerate(extra):
                if any(row):
                    print(f"    row {ROWS_STORED + i}: {row}")
    print(f"checked {n} rounds, {bad} mismatches")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
