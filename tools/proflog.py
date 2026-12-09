#!/usr/bin/env python3
"""proflog.py SAVE [--all]: read a PROFLOG=1 build's log out of an SRAM dump.

A PROFILE=1 PROFLOG=1 build writes every 64-frame window of the profile
readout into SRAM after the game's own blocks (platform/lp_main.c,
ProfLogWindow; docs/perf.md passes 39 and 45). Play, dump the cart's SRAM,
run this.

The log is found by its magic, "PBLG", anywhere in the file, so a dump
with a header of its own works; a dump whose 16-bit words are swapped is
recognised by "BPGL" and swapped back. All values are big-endian (SH-1).

Version 1 (pass 39) logged the boss round only; version 2 (pass 45) logs
every mode and counts the frames that patched or rebuilt the cached field
and the frames with pop effects running.

Prints every window (--all), then the windows grouped by mode and by what
the game was doing, then the field phase against the number of bubbles.
Phases are tenths of a millisecond a frame; a display field is 167. What
the slots measure differs a little by mode -- see the top of
docs/perf.md and BOSS_PROF in lp_main.c.
"""
import struct
import sys

MAGIC = b"PBLG"
# The PF_* slots in order, by the readout's letters.
PHASES = ["L", "C", "D", "S", "O", "P", "X", "Y", "Z", "W"]
FIELD = 167
# A slot holding a wrapped negative delta (LP_ClockFine before pass 44)
# reads about this much over; corrected on the way in.
WRAP = 7864


def find_log(data):
    at = data.find(MAGIC)
    if at >= 0:
        return data, at
    if len(data) % 2:
        data = data + b"\0"
    sw = bytearray(len(data))
    sw[0::2] = data[1::2]
    sw[1::2] = data[0::2]
    sw = bytes(sw)
    at = sw.find(MAGIC)
    if at >= 0:
        print("(the dump's 16-bit words were swapped; read swapped back)")
        return sw, at
    sys.exit("no PBLG log in this file: not a PROFLOG=1 build's SRAM?")


def read(path):
    data = open(path, "rb").read()
    data, at = find_log(data)
    magic, version, rec, cap, nphase, count = struct.unpack_from(">4sHHHHI", data, at)
    if version not in (1, 2, 3):
        sys.exit("log version %d: this reader knows 1 to 3" % version)
    if nphase != len(PHASES):
        sys.exit("log has %d phases, this reader knows %d" % (nphase, len(PHASES)))
    fmt = ">%dHHBBBBBBBBBB" % nphase
    if version >= 3:
        # The worst frame's own phases and what it was doing (pass 46).
        fmt += "%dHBB" % nphase
    if struct.calcsize(fmt) != rec:
        sys.exit("record size %d, expected %d" % (rec, struct.calcsize(fmt)))
    first = at + 16
    n = min(count, cap)
    out = []
    fixed = 0
    for w in range(count - n, count):
        off = first + (w % cap) * rec
        if off + rec > len(data):
            sys.exit("the dump ends inside the log (window %d)" % w)
        v = struct.unpack_from(fmt, data, off)
        r = dict(zip(PHASES, v[:nphase]))
        for p in PHASES:
            if r[p] > 6000:
                r[p] -= WRAP
                fixed += 1
        (r["M"], r["over"], r["aim"], r["shot"], r["rain"], r["hurry"],
         r["card"], r["balls"], r["flags"], a, b) = v[nphase:nphase + 11]
        if version >= 3:
            r["worst"] = dict(zip(PHASES, v[nphase + 11:2 * nphase + 11]))
            r["wkind"] = v[2 * nphase + 11]
            # Was padding until 2026-11-22: the sides whose ceiling came
            # down in that frame (bit 0 1P, bit 1 2P); 0 in older logs.
            r["wdrop"] = v[2 * nphase + 12]
        if version == 1:
            r["patch"], r["fx"] = 0, 0   # a, b were the pose count and 64
        else:
            r["patch"], r["fx"] = a, b
        r["n"] = w
        r["FRM"] = sum(r[p] for p in PHASES)
        r["CPU"] = r["FRM"] - r["P"]
        out.append(r)
    return version, count, cap, out, fixed


def mode(r):
    f = r["flags"]
    if f & 48 == 48:
        return "ending"
    if f & 1:
        return "boss"
    if f & 16:
        return "versus"
    if f & 128:
        return "demo"
    if f & 64:
        return "challenge"
    if f & 32:
        return "1P"
    return "other"


def situation(r):
    f = 64
    m = mode(r)
    if m == "other":
        return m
    if m == "ending":
        # `balls` carries the stage (pass 48); 100 is the short form.
        return "ending short" if r["balls"] == 100 else "ending stage %d" % r["balls"]
    if m == "boss" and r["flags"] & (2 | 4 | 8):
        return m + " end of fight"
    if r["card"] * 2 > f:
        return m + " card"
    if r["flags"] & (2 | 4):
        return m + " round end"
    if r["rain"]:
        return m + (" volley" if m == "boss" else " garbage")
    if r["fx"] >= 8:
        return m + " pops"
    if r["hurry"] * 2 > f:
        return m + " hurry banner"
    if r["aim"] * 2 > f:
        return m + " aiming"
    if r["shot"] * 4 > f:
        return m + " shooting"
    return m + " idle"


COLS = ["CPU", "L", "C", "D", "S", "O", "X", "Y", "Z", "W"]


def row(label, rs):
    k = len(rs)
    mean = lambda key: sum(r[key] for r in rs) / k
    over = 100.0 * sum(r["over"] for r in rs) / (64 * k)
    cells = " ".join("%4.0f" % mean(c) for c in COLS)
    return "%-22s %4d %s %4.0f %5d %5.1f %4.0f %4.0f %4.0f" % (
        label, k, cells, mean("M"), max(r["M"] for r in rs), over,
        mean("patch"), mean("fx"), mean("balls"))


HEAD = "%-22s %4s %s %4s %5s %5s %4s %4s %4s" % (
    "situation", "win", " ".join("%4s" % c for c in COLS), "M", "maxM", "B%",
    "pat", "fx", "bl")


WKIND = [(0x04, "fx"), (0x08, "shot"), (0x10, "card"), (0x20, "rain"),
         (0x40, "aim"), (0x80, "hurry")]
CACHE = {0: "held", 1: "patch", 2: "rebuild"}


def wlabel(k, drop=0):
    return "+".join([CACHE.get(k & 3, "?")] + [n for b, n in WKIND if k & b]
                    + (["drop"] if drop else []))


def worst_report(rs):
    """Every window's worst frame taken apart (version 3): by mode, the mean
    of the worst frames' phases, then those over a field grouped by what
    they were doing."""
    print()
    print("the worst frame of each window, its own phases (tenths):")
    hd = " ".join("%4s" % p for p in PHASES if p != "P")
    print("%-30s %4s %4s %s" % ("mode / what it was doing", "n", "cpu", hd))
    for m in sorted({mode(r) for r in rs}):
        mine = [r for r in rs if mode(r) == m]
        for label, sel in (("all", mine),
                           ("over a field", [r for r in mine if r["M"] > FIELD])):
            if not sel:
                continue
            k = len(sel)
            cells = " ".join("%4.0f" % (sum(r["worst"][p] for r in sel) / k)
                             for p in PHASES if p != "P")
            print("%-30s %4d %4.0f %s" % ("%s %s" % (m, label), k,
                                          sum(r["M"] for r in sel) / k, cells))
        kinds = {}
        for r in mine:
            if r["M"] > FIELD:
                kinds.setdefault(wlabel(r["wkind"], r["wdrop"]), []).append(r)
        for kl in sorted(kinds, key=lambda x: -len(kinds[x])):
            sel = kinds[kl]
            k = len(sel)
            cells = " ".join("%4.0f" % (sum(r["worst"][p] for r in sel) / k)
                             for p in PHASES if p != "P")
            print("%-30s %4d %4.0f %s" % ("  " + kl, k,
                                          sum(r["M"] for r in sel) / k, cells))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 1:
        sys.exit(__doc__)
    version, count, cap, rs, fixed = read(args[0])
    print("log version %d: %d windows logged, %d kept (ring of %d)"
          % (version, count, len(rs), cap))
    if fixed:
        print("(%d slots held a wrapped clock delta; %d taken off each)" % (fixed, WRAP))
    if not rs:
        return
    if "--all" in sys.argv:
        print()
        print("   n " + " ".join("%4s" % p for p in PHASES)
              + "  CPU    M  B% aim sht rn hy cd bl  fl pat fx")
        for r in rs:
            print("%4d " % r["n"] + " ".join("%4d" % r[p] for p in PHASES)
                  + " %4d %4d %3d %3d %3d %2d %2d %2d %2d %3x %3d %2d"
                  % (r["CPU"], r["M"], 100 * r["over"] // 64, r["aim"], r["shot"],
                     r["rain"], r["hurry"], r["card"], r["balls"], r["flags"],
                     r["patch"], r["fx"])
                  + ("  worst %s: %s" % (wlabel(r["wkind"], r["wdrop"]), " ".join(
                      "%s%d" % (p, r["worst"][p]) for p in PHASES
                      if p != "P" and r["worst"][p])) if "worst" in r else ""))
    print()
    print("tenths of a ms a frame; a field is %d. B%% = frames over a field;"
          " pat, fx = frames of 64 that patched/rebuilt, that had pops." % FIELD)
    print(HEAD)
    groups = {}
    for r in rs:
        groups.setdefault(situation(r), []).append(r)
    for label in sorted(groups, key=lambda g: (g.split()[0], -len(groups[g]))):
        print(row(label, groups[label]))
    modes = {}
    for r in rs:
        modes.setdefault(mode(r), []).append(r)
    for m in sorted(modes):
        print(row(m + " ALL", modes[m]))
    if version >= 3:
        worst_report(rs)
    play = [r for r in rs if situation(r).split(" ", 1)[-1]
            in ("idle", "aiming", "shooting", "pops", "volley", "garbage", "hurry banner")]
    if play:
        print()
        print("in play, by mode and bubbles on the board (both fields in versus,"
              " the cage in the fight):")
        bins = {}
        for r in play:
            bins.setdefault((mode(r), r["balls"] // 20 * 20), []).append(r)
        for m, b in sorted(bins):
            print(row("%s %3d-%3d" % (m, b, b + 19), bins[(m, b)]))


if __name__ == "__main__":
    main()
