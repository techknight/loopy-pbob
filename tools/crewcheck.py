"""Replay the crews' round-end scripts against a BizHawk log.

Reads lua/out/endscripts.log (fx79_endscripts.lua), endscripts_1pwin.log
(fx80_1pwin.lua) and, for the 1P loss, realover.log (fx62_realover.lua),
and checks the frame each script channel showed against the scripts the
extractor emitted: the default crew's in src/pb_gfx.h (pb_ln_*_win /
_lose with their loop points) and the ten computer characters' in
src/pb_crew.h (pb_crew_step / pb_crew_scr[id][4..7] = B win, B lose,
A win, A lose, each ending on a zero-duration step and looping to its
own first one).

The stepper is the one the port runs (LnChanStep / sub_00E33E): a
channel loads a step and shows its frame for `dur` runs of the stepper,
then the next; at the zero-duration end it goes back to the loop step.
sub_00EA96 first puts both channels on frame 1 with a one-frame timer,
so the log's first line after $0906 is that 1 and the script starts on
the next. The original's main loop misses vblanks for a stretch after a
versus round ends (the log's lag flags: every other frame for some
fifty frames), and a missed frame repeats the crews without stepping --
so a run is measured in STEPPER RUNS, read off each channel's own step
timer ($0924/$0926 for A, $0934/$0936 for B): the timer moved, the
stepper ran. The port has no such stretch and plays the same steps at
the nominal rate. In a versus round the loser mask $0994 says which
side lost; the human's crew and the computer's play opposite scripts.

The lose extras (two 8x8 pieces on channel A frames 12..14, characters
2 and 8 only) land one OAM group above the hatch: group 18 in 1P, 10
for versus P1, 12 for versus P2 ($80:E2DC by mode). The OAM shadow
trails the channel by a frame. The check runs for every character, so
the eight without extras prove the group is otherwise empty.

Usage: python tools/crewcheck.py
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "lua", "out")


def steps_from(text, name):
    m = re.search(r"pb_ln_step_t " + name + r"\[\] = \{(.*?)\};", text, re.S)
    if not m:
        sys.exit(f"crewcheck: {name} not in pb_gfx.h")
    st = [tuple(int(x) for x in t) for t in re.findall(r"\{(\d+),(\d+),(\d+)\}", m.group(1))]
    lm = re.search(r"#define PB_LN_" + name[6:].upper() + r"_LOOP (\d+)", text)
    return st, int(lm.group(1)) if lm else 0


def order_of(steps, loop, n):
    """The script's first n steps in play order, as (frame, dur)."""
    out, i, guard = [], 0, 0
    while len(out) < n and guard < 4 * n + 8:
        guard += 1
        fr, _, dur = steps[i]
        if dur == 0:
            i = loop
            if steps[i][2] == 0:
                break
            continue
        # Two steps in a row on the same frame (character 10's channel
        # A win has {19, 5} twice) are one run on screen -- the timer
        # reloads, the frame does not change -- so they merge here.
        if out and out[-1][0] == fr:
            out[-1] = (fr, out[-1][1] + dur)
        else:
            out.append((fr, dur))
        i += 1
    return out


def runs_of(frames, timers, start):
    """(frame, stepper runs) for the logged channel from `start`: a run
    grows by one on every frame its timer moved."""
    out = []
    for n in range(start, len(frames)):
        # A new frame is a run whatever the timer did: two one-frame
        # steps in a row reload it to the same 1.
        ran = (timers is None or n == 0 or timers[n] != timers[n - 1]
               or frames[n] != frames[n - 1])
        if out and out[-1][0] == frames[n]:
            out[-1][1] += 1 if ran else 0
        else:
            out.append([frames[n], 1 if ran else 0])
    return out


def check(steps, loop, frames, timers, start=1, offset=0):
    """Compare the logged runs with the script from its step `offset`:
    the frames must come in script order and each run must last its
    step's duration in stepper runs; only the log's last, cut-off run
    is free. Returns (runs checked, mismatches, first mismatch)."""
    # sub_00EA96's preamble (frame 1, timer 1) can sit for a frame or
    # three before the stepper's first run -- the end-of-round frames
    # are the ones the main loop misses -- and no ending script uses
    # frame 1, so the script starts where the log leaves it.
    if start == 1:
        while start < len(frames) and frames[start] == 1:
            start += 1
    seq = runs_of(frames, timers, start)
    order = order_of(steps, loop, len(seq) + offset + 2)[offset:]
    mism, first = 0, None
    for k, (fr, n) in enumerate(seq):
        if k >= len(order):
            break
        efr, edur = order[k]
        # The last run is cut off by the log's end -- or by the screen
        # change that freezes the crew (the 1P game over's fade holds
        # channel A on 19 for good) -- so only its frame is checked.
        last = k == len(seq) - 1
        ok = fr == efr and (n == edur or last)
        if not ok:
            mism += 1
            if first is None:
                first = (k, fr, n, efr, edur)
    return len(seq), mism, first


def main():
    gfx = open(os.path.join(ROOT, "src", "pb_gfx.h"), encoding="utf-8").read()
    crew = open(os.path.join(ROOT, "src", "pb_crew.h"), encoding="utf-8").read()
    default = {
        ("b", 0): steps_from(gfx, "pb_ln_b_win"), ("a", 0): steps_from(gfx, "pb_ln_a_win"),
        ("b", 1): steps_from(gfx, "pb_ln_b_lose"), ("a", 1): steps_from(gfx, "pb_ln_a_lose"),
    }
    m = re.search(r"pb_crew_step\[PB_CREW_NSTEP\] = \{(.*?)\};", crew, re.S)
    cstep = [tuple(int(x) for x in t) for t in re.findall(r"\{(\d+),(\d+),(\d+)\}", m.group(1))]
    m = re.search(r"pb_crew_scr\[PB_CREW_IDS\]\[PB_CREW_SCRIPTS\] = \{(.*?)\};", crew, re.S)
    cscr = [[int(x) for x in row.split(",")] for row in re.findall(r"\{([^{}]*)\}", m.group(1))]
    extra_id = [int(x) for x in re.search(r"pb_crew_extra_id\[PB_CREW_IDS\] = \{([^}]*)\}", crew).group(1).split(",")]

    def crew_script(cid, which):
        at = cscr[cid - 1][which]
        st = []
        while True:
            st.append(cstep[at])
            if cstep[at][2] == 0:
                return st
            at += 1

    runs = {}

    def run(tag):
        return runs.setdefault(tag, {"a": [[], []], "b": [[], []], "ta": [[], []], "tb": [[], []],
                                     "sway": [], "lag": [], "mask": None, "id": (0, 0), "g": {}})

    pat = re.compile(r"(\S+) n(\d+) 0906=(\w+) 0994=(\w+) A=(\w+)/(\w+) B=(\w+)/(\w+) sway=(\w+)/(\w+) "
                     r"dir=\w+/\w+ lift=\w+ id=(\w+)/(\w+)(?: lag=(\d))?(?: tA=(\w+)/(\w+) tB=(\w+)/(\w+))?")
    for p in ("endscripts.log", "endscripts_1pwin.log"):
        p = os.path.join(OUT, p)
        if not os.path.exists(p):
            continue
        for line in open(p):
            mm = pat.match(line)
            if mm:
                r = run(mm.group(1))
                r["a"][0].append(int(mm.group(5), 16)); r["a"][1].append(int(mm.group(6), 16))
                r["b"][0].append(int(mm.group(7), 16)); r["b"][1].append(int(mm.group(8), 16))
                r["sway"].append(int(mm.group(9), 16))
                r["lag"].append(int(mm.group(13) or 0))
                if mm.group(14):
                    r["ta"][0].append(int(mm.group(14), 16)); r["ta"][1].append(int(mm.group(15), 16))
                    r["tb"][0].append(int(mm.group(16), 16)); r["tb"][1].append(int(mm.group(17), 16))
                r["mask"] = int(mm.group(4), 16)
                r["id"] = (int(mm.group(11), 16), int(mm.group(12), 16))
                continue
            mm = re.match(r"(\S+) n(\d+) g(\d+) (.*)", line)
            if mm:
                vis = [w for w in mm.group(4).split() if not w.startswith("E0")]
                run(mm.group(1))["g"].setdefault(int(mm.group(3)), []).append(vis)
            elif line.startswith("=="):
                print(line.strip())
    p = os.path.join(OUT, "realover.log")
    if os.path.exists(p):
        r = run("1plose")
        for line in open(p):
            mm = re.match(r"\[\d+\] 0906=\w+ aframe=(\d+) bframe=(\d+)", line)
            if mm:
                r["a"][0].append(int(mm.group(1))); r["b"][0].append(int(mm.group(2)))
            mm = re.match(r"\s+g18 (.*)", line)
            if mm:
                r["g"].setdefault(18, []).append([w for w in mm.group(1).split() if not w.startswith("E0")])
        r["mask"] = 1

    def fmt(first):
        if first is None:
            return ""
        k, fr, got_n, efr, edur = first
        return f"  <-- MISMATCH at run {k}: frame {fr} x{got_n}, script says {efr} x{edur}"

    bad = 0
    for tag in sorted(runs):
        r = runs[tag]
        n = len(r["a"][0])
        if n < 2:
            continue
        p1_lose = (r["mask"] & 1) != 0
        have_t = len(r["ta"][0]) == n
        lagged = sum(r["lag"])
        for ch in ("b", "a"):
            st, loop = default[(ch, 1 if p1_lose else 0)]
            timers = r["t" + ch][0] if have_t else None
            if tag == "1plose":
                # fx62 began logging up to 70 frames in, with no timers:
                # the frame order from wherever it starts, durations
                # only for the runs it saw whole.
                best = None
                for off in range(0, 40):
                    k, mism, first = check(st, loop, r[ch][0], None, 0, off)
                    seq = runs_of(r[ch][0], None, 0)
                    # the first run is cut off too
                    if first is not None and first[0] == 0 and first[1] == first[3]:
                        mism -= 1
                    if best is None or mism < best[1]:
                        best = (off, mism, k)
                print(f"{tag:10s} P1 default {ch.upper()} lose: {n} frames (no timers), {best[2]} runs from step {best[0]}, {best[1]} mismatches"
                      + ("" if best[1] == 0 else "  <-- MISMATCH"))
                bad += best[1] != 0
                continue
            k, mism, first = check(st, loop, r[ch][0], timers)
            print(f"{tag:10s} P1 default {ch.upper()} {'lose' if p1_lose else 'win '}: {n} frames ({lagged} lagged), {k} runs, {mism} mismatches{fmt(first)}")
            bad += mism != 0
        if tag.startswith("vs"):
            cid = r["id"][1]
            p2_lose = (r["mask"] & 2) != 0
            if cid == 0:
                print(f"{tag:10s} P2 id is 0 -- the level poke did not take")
                bad += 1
                continue
            for ch, which in (("b", 5 if p2_lose else 4), ("a", 7 if p2_lose else 6)):
                timers = r["t" + ch][1] if have_t else None
                k, mism, first = check(crew_script(cid, which), 0, r[ch][1], timers)
                print(f"{tag:10s} P2 id {cid:2d}    {ch.upper()} {'lose' if p2_lose else 'win '}: {k} runs, {mism} mismatches{fmt(first)}")
                bad += mism != 0
            if p2_lose and 12 in r["g"]:
                vis = [i for i, g in enumerate(r["g"][12]) if g]
                want = ([i + 1 for i, fr in enumerate(r["a"][1]) if 12 <= fr <= 14 and i + 1 < n]
                        if extra_id[cid - 1] else [])
                ok = vis == want
                print(f"{tag:10s} P2 id {cid:2d} lose extras (group 12): visible on {len(vis)} frames, "
                      f"channel A in 12..14 a frame earlier on {len(want)}{'' if ok else '  <-- DIFFER'}")
                bad += not ok
        if tag == "1plose" and 18 in r["g"]:
            # fx62's log starts mid-script and runs into the game-over
            # fade, which freezes the crew (channel A stays on 19) and
            # takes the OAM for the CONTINUE screen: compare only while
            # the channel still moves.
            a = r["a"][0]
            end = max(i for i in range(1, n) if a[i] != a[i - 1]) + 1
            vis = [i for i, g in enumerate(r["g"][18][:end]) if g]
            want = [i for i, fr in enumerate(a[:end]) if 16 <= fr <= 19]
            ok = vis == want
            print(f"{tag:10s} default lose extras (group 18): visible on {len(vis)} of the {end} moving frames, "
                  f"A in 16..19 on {len(want)}{'' if ok else '  <-- DIFFER'}")
            bad += not ok
        if tag == "1pwin":
            sw = [(s - 0x10000) if s >= 0x8000 else s for s in r["sway"]]
            print(f"{tag:10s} sway ($0918) first 60: {' '.join(str(s) for s in sw[:60])}")
    print("crewcheck:", "OK" if bad == 0 else f"{bad} problem(s)")
    return 0 if bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
