#!/usr/bin/env python3
"""The ending's chest scene on the OBJ engines: how many sprite pixels
each scanline can carry, against the Loopy's budget.

Reads src/pb_ending.h (the extracted OAM lists of stage 1, sub_0FD4D8)
and walks every configuration the scene can reach -- each scripted
pose pair and each walk-cycle pair of the two characters, at both of
the heights they take; all six animation steps of the twenty sparkles;
the ten falling sparkles at every offset of their descent -- summing,
per scanline, the widths of the sprites that cover it. Then the letters
of CONGRATULATIONS on one row, which is what the wave settles to.

The hardware fetches at most 128 sprite pixels a scanline, awarded in
OAM id order (docs/perf.md pass 11). lp_main.c's EdStage1Frame puts the
characters and the holding sparkles on OBJ1 unconditionally; since the
falling sparkles turned out 16x16 from the third on (2026-11-07, their
OAM slots' size) the second figure no longer fits, so those are offered
against a per-line count and drawn into the bitmap when refused, as the
letters are (the third figure).

Usage: python3 tools/ed1_objload.py  (from the repository root)
"""

import collections
import os
import re
import sys

BUDGET = 128


def load(path):
    src = open(path, encoding="utf-8").read()

    def arr(name):
        m = re.search(r"\b" + name + r"\[\d+\] = \{(.*?)\n?\};", src, re.S)
        if not m:
            sys.exit(f"ed1_objload: {name} not found in {path}")
        return [tuple(int(x) for x in t.split(","))
                for t in re.findall(r"\{([^{}]*)\}", m.group(1))]

    recs = arr("pb_ed1_recs")
    objs = arr("pb_ed1_objects")
    lists = {n: arr("pb_ed1_" + n)
             for n in ("spark", "spark_big", "spark2", "wave", "scr_a",
                       "scr_b", "char_a", "char_b", "char_c",
                       "char_d")}
    m = re.search(r"\bpb_ed1_fall_big\[10\] = \{([^}]*)\}", src)
    if not m:
        sys.exit(f"ed1_objload: pb_ed1_fall_big not found in {path}")
    lists["fall_big"] = [int(x) for x in m.group(1).split(",")]
    return recs, objs, lists


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    recs, objs, L = load(os.path.join(root, "src", "pb_ending.h"))

    # (dx, dy, spr, pal, flip, big): a record covers h lines, h wide.
    def cover(c, y, off, n):
        for r in recs[off:off + n]:
            h = 16 if r[5] else 8
            for yy in range(y + r[1], y + r[1] + h):
                c[yy & 0xFF] += h

    # PB_ED1_CHAR_X0/X1 = 0x58/0x78, CHAR_Y = 0xA8, CHAR_UP = 0xA0 for
    # pose 1 of the walk cycles (lp_main.c EdStage1Frame).
    configs = []
    for a in L["scr_a"]:
        for b in L["scr_b"]:
            configs.append([(0xA8, a[0], a[1]), (0xA8, b[0], b[1])])
    for pa in range(4):
        for pb in range(4):
            for A, B in (("char_a", "char_b"), ("char_c", "char_d")):
                ya = 0xA0 if (A == "char_a" and pa == 1) else 0xA8
                yb = 0xA0 if (B == "char_b" and pb == 1) else 0xA8
                configs.append([(ya, L[A][pa][0], L[A][pa][1]),
                                (yb, L[B][pb][0], L[B][pb][1])])

    worst_chars = worst = 0
    for cfg in configs:
        base = collections.Counter()
        for (y, off, n) in cfg:
            cover(base, y, off, n)
        worst_chars = max(worst_chars, max(base.values(), default=0))
        # `moved`: after the scroll reaches -5, falling sparkles 2..5
        # are sixteen lines lower on the list set six on (8F:D44C).
        # Each falling sparkle is sized by its own OAM slot.
        for step in range(6):
            for moved in (0, 1):
                for d in range(0, 300):
                    c = collections.Counter(base)
                    for i in range(20):
                        x, y, anim0, lbase = objs[i]
                        falling = i < 10
                        yb = y + d if falling else y
                        if falling and moved and 2 <= i < 6:
                            yb += 16
                            lbase += 6
                        if falling and yb < -32:
                            continue
                        if not falling:
                            name = "spark2"
                        elif L["fall_big"][i]:
                            name = "spark_big"
                        else:
                            name = "spark"
                        off, n = L[name][lbase + (anim0 + step) % 6]
                        cover(c, yb & 0xFF, off, n)
                    worst = max(worst, max(c.values(), default=0))

    letters = sum(16 if recs[off][5] else 8
                  for (off, n) in L["wave"])   # one record's row of each
    print(f"characters alone, worst line: {worst_chars} px")
    print(f"characters + twenty sparkles, worst line: {worst} px "
          f"(budget {BUDGET}: {'fits' if worst <= BUDGET else 'DOES NOT FIT'})")
    print(f"the fifteen letters on one row: {letters} px "
          f"(budget {BUDGET}: {'fits' if letters <= BUDGET else 'DOES NOT FIT'})")
    return 0 if worst <= BUDGET else 1


if __name__ == "__main__":
    sys.exit(main())
