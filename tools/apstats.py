#!/usr/bin/env python3
"""apstats.py SAVE: read an AUTOPLAY=1 APSTATS=1 build's record out of an
SRAM dump.

The build keeps one record of what the autoplay's search got on the
machine it ran on (platform/lp_main.c, ApsWrite), rewritten once a second
where PROFLOG's log would go. It is found by its magic, "PBAP", anywhere in
the file; a dump whose 16-bit words are swapped is recognised by "BPPA"
and swapped back. All values are big-endian (SH-1).

What to make of it: steps a thinking frame is the number to run the host
at (`./pbhost autoplay 5 STEPS`) for the loss rate on this machine.
"""
import struct
import sys

PHASES = ["off", "base copy", "listing", "first shots", "second ball",
          "exact tries", "drive"]
FMT = ">IHHIIIIII7IHH"


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    data = open(sys.argv[1], "rb").read()
    at = data.find(b"PBAP")
    if at < 0:
        at = data.find(b"BPPA")
        if at < 0:
            sys.exit("no autoplay stats in %s (an APSTATS=1 build writes them)"
                     % sys.argv[1])
        data = b"".join(data[i + 1:i + 2] + data[i:i + 1]
                        for i in range(0, len(data) - 1, 2))
        at = data.find(b"PBAP")
    if at + struct.calcsize(FMT) > len(data):
        sys.exit("the dump ends inside the record")
    v = struct.unpack_from(FMT, data, at)
    magic, version, size = v[0], v[1], v[2]
    if version != 1:
        sys.exit("record version %d: this reader knows 1" % version)
    if size != struct.calcsize(FMT):
        sys.exit("record size %d, expected %d" % (size, struct.calcsize(FMT)))
    frames, think, starved, steps, decisions, worst = v[3:9]
    cuts = v[9:16]
    continues, rnd = v[16], v[17]
    print("round frames %d (%.1f min at 60 fps), furthest round %d"
          % (frames, frames / 3600.0, rnd))
    print("search steps %d over %d thinking frames: %.1f steps a frame"
          % (steps, think, steps / think if think else 0.0))
    print("frames with a search waiting and no time for a step: %d (%.1f%% of round frames)"
          % (starved, 100.0 * starved / frames if frames else 0.0))
    print("decisions %d, mean %.0f steps, worst %d"
          % (decisions, steps / decisions if decisions else 0.0, worst))
    cut = sum(cuts)
    print("deadline met mid-search: %d (%.1f%% of decisions)"
          % (cut, 100.0 * cut / decisions if decisions else 0.0))
    for i, n in enumerate(cuts):
        if n:
            print("  in %-12s %d" % (PHASES[i], n))
    print("CONTINUE? screens: %d" % continues)
    del magic


if __name__ == "__main__":
    main()
