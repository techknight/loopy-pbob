#!/usr/bin/env python3
"""Decode Puzzle Bobble's SPC700 sequences into note events (Phase 4 of
the finishing plan; the format is read off the driver in docs/audio.md,
"The sequence format").

Usage:
  python tools/pb_seq.py ROM [--alt] [--id N]... [--dump] [--json out]
                             [--inst] [--selftest]

The driver (tools/dis_spc700.py listing): a sound's word in the table at
$3400 points at its SECTION LIST -- words: a block pointer, `$00FF addr`
= continue at addr (the loop), any other `$00nn` = the end (sub_1B2B,
$1B32..$1B56). A block is eight track pointers, one per voice of the
sound, zero = no track (and a voice that finds none stops for good,
$1B71..$1B74). Track bytes (sub_1B78, $1B78..$1C0A):

  $00        end of track: the voice reads its track from the next
             section (sub_1B2B)
  $01..$7F   duration in steps ($09A0); a second byte below $80 is
             gate | velocity nibbles, looked up in the $3300 curves
             (gate = curve[hi & 7], velocity = curve[8 + lo])
  $80..$C7   a note; the pitch table entry is (note * 2) & $FF / 2 --
             i.e. note - $80 -- after the voice transpose ($02E0, cmd
             $EB) and the slot transpose ($0CF6, cmd $E4) are added
  $C8..$DB   percussion: instrument (byte - $C8) + the slot instrument
             offset ($0CEB, cmd $FF), played at note $A4 (loc_1BC4)
  $E9        tie: the note runs on through the next duration (the
             look-ahead at $1C3B accumulates it; loc_1BF8 on replay)
  $EA        rest for the duration (loc_1BE9)
  $E3..$FF   commands, table $1CAD with the argument counts at $1CE7

A note sounds for total * gate / 256 steps ($1A9F..$1ACB) and is keyed
off for the rest.

Timing (sub_215F, sub_12C0): timer 0 fires every 32 * 0.125 ms = 4 ms;
each tick a slot adds tempo * 24 ($4A) to its accumulator and steps
its tracks each time that passes 15000 ($4E:$4F / $4B = 60000 / 4). So
one step is 2500 / tempo ms and 24 steps make a quarter note at `tempo`
beats a minute; the default tempo is 60 (sub_2088).

Pitch: DSP pitch = table[note - $80] (interpolated by the fine tune)
times the instrument's 8.8 multiplier (sub_210E); the playback rate is
32000 * pitch / 4096 Hz. A looped sample is a single-cycle wave whose
period the BRR decode gives, so each instrument's sounding frequency
at note $80 -- and so its MIDI offset -- follows from the data alone.
"""
import argparse
import hashlib
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import spc_image  # noqa: E402

SOUND_TABLE = 0x3400
NSOUNDS = 40
INSTRUMENTS = 0x3200
NINSTRUMENTS = 18
CURVES = 0x3300
PITCH_TABLE = 0x3000
DIR = 0x3C00
STEP_DIVISOR = 15000        # $4E:$4F / $4B
TEMPO_MUL = 24              # $4A
TICK_MS = 4                 # T0TARGET = $4D * $4B = 32 at 8 kHz
DEFAULT_TEMPO = 0x3C        # sub_2088
DEFAULT_GATE = 0x80         # sub_2029, $0A40
DEFAULT_VEL = 0x80          # sub_2029, $0A20
DEFAULT_VOL = 0xFF          # sub_2029, $0660
DEFAULT_DUR = 0x18          # sub_2029, $09A0 = $4A
PERC_NOTE = 0xA4            # loc_1BC7
SAMPLE_RATE = 32000.0

# Command argument counts from $1CE7 (the look-ahead's table); the
# handlers at $1CAD consume the same, except $E3 which takes none.
ARGS = {0xE3: 1, 0xE4: 1, 0xE5: 1, 0xE6: 2, 0xE7: 1, 0xE8: 2, 0xE9: 0,
        0xEA: 0, 0xEB: 1, 0xEC: 1, 0xED: 2, 0xEE: 1, 0xEF: 3, 0xF0: 1,
        0xF1: 0, 0xF2: 3, 0xF3: 0, 0xF4: 1, 0xF5: 2, 0xF6: 3, 0xF7: 3,
        0xF8: 3, 0xF9: 0, 0xFA: 3, 0xFB: 3, 0xFC: 3, 0xFD: 0, 0xFE: 1,
        0xFF: 1}
HANDLER_ARGS = dict(ARGS)
HANDLER_ARGS[0xE3] = 0

NAMES = {
    0xE3: "sync", 0xE4: "slot_transpose", 0xE5: "tempo", 0xE6: "tempo_slide",
    0xE7: "slot_volume", 0xE8: "slot_volume_slide", 0xE9: "tie", 0xEA: "rest",
    0xEB: "transpose", 0xEC: "vibrato_lfo", 0xED: "lfo_slide",
    0xEE: "instrument", 0xEF: "vibrato", 0xF0: "pitch_env", 0xF1: "vibrato_off",
    0xF2: "tremolo", 0xF3: "tremolo_off", 0xF4: "volume", 0xF5: "volume_slide",
    0xF6: "nop3", 0xF7: "portamento1", 0xF8: "portamento2",
    0xF9: "portamento_off", 0xFA: "echo", 0xFB: "echo_params",
    0xFC: "echo_slide", 0xFD: "echo_off", 0xFE: "fine_tune",
    0xFF: "slot_instrument_offset",
}


def load(rom_path, alt=False):
    d = open(rom_path, "rb").read()
    if len(d) % 0x8000 == 0x200:
        d = d[0x200:]
    b = spc_image.blocks(d)
    mem, _, _ = spc_image.build(d, b, alt)
    return Image(mem)


class Image:
    def __init__(self, mem):
        self.m = mem
        self._f0 = {}

    def w(self, a):
        return self.m[a] | (self.m[a + 1] << 8)

    def sound(self, n):
        """The section-list address of sound id n (1..40)."""
        return self.w(SOUND_TABLE + (n - 1) * 2)

    def sections(self, n):
        """(list of block addresses, loop index or None)."""
        a = self.sound(n)
        blocks, seen = [], {}
        while True:
            v = self.w(a)
            if v >> 8:
                if a in seen:
                    return blocks, seen[a]
                seen[a] = len(blocks)
                blocks.append(v)
                a += 2
            elif (v & 0xFF) == 0xFF:
                a = self.w(a + 2)
                if a in seen:
                    return blocks, seen[a]
            else:
                return blocks, None

    def instrument(self, i):
        o = INSTRUMENTS + 6 * i
        b = self.m[o:o + 6]
        return dict(index=i, srcn=b[0] & 0x7F, noise=bool(b[0] & 0x80),
                    noise_clock=b[0] & 0x1F, adsr1=b[1], adsr2=b[2],
                    gain=b[3], mult=b[4] + b[5] / 256.0)

    # ---------------------------------------------------------- samples
    def brr(self, srcn):
        """Decode sample `srcn` (DSP DIR entry): (pcm, loops, loop_pos)."""
        start = self.w(DIR + srcn * 4)
        loop = self.w(DIR + srcn * 4 + 2)
        out, p1, p2, a = [], 0, 0, start
        loop_pos = None
        while a + 9 <= 0x10000:
            if a == loop:
                loop_pos = len(out)
            hdr = self.m[a]
            rng, filt, end, lp = hdr >> 4, (hdr >> 2) & 3, hdr & 1, hdr & 2
            for i in range(8):
                byte = self.m[a + 1 + i]
                for nib in (byte >> 4, byte & 15):
                    s = nib - 16 if nib > 7 else nib
                    s = (s << rng) >> 1 if rng <= 12 else 0
                    if filt == 1:
                        s += p1 * 15 // 16
                    elif filt == 2:
                        s += p1 * 61 // 32 - p2 * 15 // 16
                    elif filt == 3:
                        s += p1 * 115 // 64 - p2 * 13 // 16
                    s = max(-32768, min(32767, s))
                    out.append(s)
                    p2, p1 = p1, s
            a += 9
            if end:
                return out, bool(lp), loop_pos
        return out, False, None

    def sample_f0(self, srcn):
        """The fundamental of a looped sample at 32 kHz, from the loop
        region's period (the smallest lag with a strong autocorrelation
        peak); None for one-shots, which have no pitch to map."""
        if srcn in self._f0:
            return self._f0[srcn]
        pcm, loops, loop_pos = self.brr(srcn)
        f0 = None
        if loops and loop_pos is not None:
            seg = pcm[loop_pos:]
            n = len(seg)
            # Repeat the loop so short waves get a few periods to match.
            while len(seg) < 4096:
                seg = seg + seg[:n]
            best = None
            energy = sum(x * x for x in seg[:2048]) or 1
            for lag in range(4, min(1024, len(seg) - 2048)):
                r = sum(seg[i] * seg[i + lag] for i in range(2048)) / energy
                if best is None or r > best[1] + 1e-9:
                    best = (lag, r)
                if r > 0.97:
                    best = (lag, r)
                    break
            if best:
                # The loop holds a whole number of periods, so snap the
                # measured lag to the loop length over that count.
                k = max(1, round(n / best[0]))
                f0 = SAMPLE_RATE * k / n
        self._f0[srcn] = f0
        return f0

    def inst_offset(self, i):
        """Semitones between note $80 on instrument i and MIDI 48 (C3):
        DSP pitch table[0] * mult, rate 32000 * that / 4096, the
        sample's own frequency at that rate. None for a one-shot."""
        ins = self.instrument(i)
        if ins["noise"]:
            return None
        f0 = self.sample_f0(ins["srcn"])
        if not f0:
            return None
        p0 = self.w(PITCH_TABLE) * ins["mult"]
        f = f0 * (p0 / 4096.0)
        return 12 * math.log2(f / 130.8128) if f > 0 else None


# ----------------------------------------------------------- the walk
class Voice:
    def __init__(self):
        self.transpose = 0
        self.fine = 0
        self.inst = None
        self.vel = DEFAULT_VEL
        self.gate = DEFAULT_GATE
        self.vol = DEFAULT_VOL
        self.dur = DEFAULT_DUR


def s8(v):
    return v - 256 if v > 127 else v


def walk_track(img, addr, voice, slot, step0, events, cmds_seen):
    """One track from `addr`, appending events at global steps from
    step0. `voice` and `slot` carry the persistent state. Returns the
    steps the track spans."""
    pc = addr
    step = step0
    have_dur = False
    dur = voice.dur
    last_note = None
    while True:
        b = img.m[pc]
        pc += 1
        if b == 0:
            voice.dur = dur
            return step - step0
        if b < 0x80:
            if not have_dur:
                dur = b
                have_dur = True
            else:
                # $1B89..$1B9F: the gate:velocity byte, then back to
                # the top -- so a third byte below $80 is a duration.
                voice.gate = img.m[CURVES + ((b >> 4) & 7)]
                voice.vel = img.m[CURVES + 8 + (b & 0xF)]
                have_dur = False
            continue
        have_dur = False
        if b <= 0xC7 or 0xC8 <= b <= 0xDB:
            perc = b > 0xC7
            if perc:
                inst = (b - 0xC8 + slot["inst_offset"]) & 0xFF
                note = PERC_NOTE
            else:
                inst = voice.inst
                note = (b + voice.transpose + slot["transpose"]) & 0xFF
            ev = dict(step=step, kind="perc" if perc else "note", note=note,
                      raw=b, inst=inst, vel=voice.vel, gate=voice.gate,
                      vol=voice.vol, fine=voice.fine, total=dur)
            events.append(ev)
            last_note = ev
            step += dur
            continue
        if b == 0xE9:
            if last_note is not None:
                last_note["total"] += dur
            step += dur
            continue
        if b == 0xEA:
            events.append(dict(step=step, kind="rest", total=dur))
            last_note = None
            step += dur
            continue
        if b < 0xE3:
            raise ValueError(f"bad byte ${b:02X} at ${pc - 1:04X}")
        n = HANDLER_ARGS[b]
        args = list(img.m[pc:pc + n])
        pc += n
        cmds_seen.add(b)
        if b == 0xE4:
            slot["transpose"] = s8(args[0])
        elif b == 0xE5:
            slot["tempo_events"].append((step, args[0]))
        elif b == 0xE6:
            # A slide to args[1] over args[0] steps; the port takes
            # the destination when the slide ends.
            slot["tempo_events"].append((step + args[0], args[1]))
        elif b == 0xEB:
            voice.transpose = s8(args[0])
        elif b == 0xEE:
            a = args[0]
            voice.inst = (a - 0xC8 + slot["inst_offset"]) & 0xFF if a >= 0x80 else a
        elif b == 0xF4:
            voice.vol = args[0]
        elif b == 0xF5:
            voice.vol = args[1]
        elif b == 0xFE:
            voice.fine = args[0]
        elif b == 0xFF:
            slot["inst_offset"] = args[0]
        events.append(dict(step=step, kind="cmd", cmd=b, name=NAMES[b],
                           args=args))


def decode(img, n):
    """Sound n as neutral events: per voice, at global steps and ms."""
    blocks, loop = img.sections(n)
    slot = dict(transpose=0, inst_offset=0, tempo_events=[(0, DEFAULT_TEMPO)])
    voices = []
    loop_steps = set()
    cmds_seen = set()
    for v in range(8):
        vs = Voice()
        events = []
        step = 0
        section_starts = []
        alive = True
        for bi, blk in enumerate(blocks):
            ta = img.w(blk + 2 * v)
            if ta == 0:
                alive = False
                break
            section_starts.append(step)
            step += walk_track(img, ta, vs, slot, step, events, cmds_seen)
        if loop is not None and alive and loop < len(section_starts):
            loop_steps.add(section_starts[loop])
        if events or step:
            voices.append(dict(voice=v, events=events, steps=step,
                               sections=section_starts))
    # The tempo map: every tempo command in step order (a stable sort,
    # so the later of two at one step wins), the default only where no
    # command sets it at step 0.
    tmap = []
    for s, t in sorted(slot["tempo_events"][1:], key=lambda t: t[0]):
        if tmap and tmap[-1][0] == s:
            tmap[-1] = (s, t)
        else:
            tmap.append((s, t))
    if not tmap or tmap[0][0] != 0:
        tmap.insert(0, (0, DEFAULT_TEMPO))
    # Steps to ms, the accumulator's way: a step lasts 2500 / tempo ms.
    def ms_at(step):
        t = 0.0
        cur = tmap[0][1]
        prev = 0
        for s, tempo in tmap[1:]:
            if s >= step:
                break
            t += (s - prev) * 2500.0 / cur
            prev, cur = s, tempo
        return t + (step - prev) * 2500.0 / cur
    length = max((vd["steps"] for vd in voices), default=0)
    for vd in voices:
        for e in vd["events"]:
            e["ms"] = round(ms_at(e["step"]), 3)
            if "total" in e:
                e["end_ms"] = round(ms_at(e["step"] + e["total"]), 3)
                if e["kind"] in ("note", "perc"):
                    gate_steps = (e["total"] * e["gate"]) >> 8
                    e["gate_ms"] = round(ms_at(e["step"] + gate_steps)
                                         - e["ms"], 3)
    out = dict(id=n, loop_section=loop,
               loop_step=(min(loop_steps) if loop_steps else None),
               tempo_map=tmap, length_steps=length,
               length_ms=round(ms_at(length), 3), voices=voices,
               cmds=sorted(cmds_seen))
    if out["loop_step"] is not None:
        out["loop_ms"] = round(ms_at(out["loop_step"]), 3)
    out["loop_consistent"] = len(loop_steps) <= 1
    return out


def midi_note(img, e):
    """The MIDI note a note event sounds at, from its instrument's
    sample; None for percussion and noise."""
    if e["kind"] != "note" or e["inst"] is None:
        return None
    off = img.inst_offset(e["inst"])
    if off is None:
        return None
    n = 48 + (e["note"] - 0x80) + off + e["fine"] / 256.0
    return int(round(n))


def selftest(img):
    ok = True
    digest = hashlib.sha1()
    for n in range(1, NSOUNDS + 1):
        d = decode(img, n)
        digest.update(json.dumps(d, sort_keys=True).encode())
        if not d["voices"]:
            print(f"sound {n}: no voices")
            ok = False
        if not d["loop_consistent"]:
            print(f"sound {n}: voices disagree on the loop step")
            ok = False
        for vd in d["voices"]:
            for e in vd["events"]:
                if e["kind"] == "note" and not (0x80 <= e["raw"] <= 0xC7):
                    ok = False
                if e["kind"] in ("note", "perc") and e["inst"] is not None \
                        and e["inst"] >= NINSTRUMENTS:
                    print(f"sound {n}: instrument {e['inst']} out of range")
                    ok = False
        # Music: every voice of a section spans the same steps.
        lens = {tuple(vd["sections"] + [vd["steps"]]) for vd in d["voices"]}
        if len(lens) > 1 and d["loop_section"] is not None:
            print(f"sound {n}: looping sound whose voices differ in length")
            ok = False
    print(f"selftest {'ok' if ok else 'FAILED'}; sha1 {digest.hexdigest()}")
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rom")
    ap.add_argument("--alt", action="store_true")
    ap.add_argument("--id", action="append", type=int, default=[])
    ap.add_argument("--dump", action="store_true")
    ap.add_argument("--json")
    ap.add_argument("--inst", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()
    img = load(args.rom, args.alt)
    if args.inst:
        for i in range(NINSTRUMENTS):
            ins = img.instrument(i)
            f0 = None if ins["noise"] else img.sample_f0(ins["srcn"])
            off = img.inst_offset(i)
            pcm, loops, lp = (img.brr(ins["srcn"]) if not ins["noise"]
                              else ([], False, None))
            print(f"inst {i:2d}: srcn {ins['srcn']:2d} noise={ins['noise']} "
                  f"adsr {ins['adsr1']:02X}/{ins['adsr2']:02X} gain "
                  f"{ins['gain']:02X} mult {ins['mult']:.4f} samples "
                  f"{len(pcm)} loop={loops} f0={f0 and round(f0, 1)} "
                  f"offset={off and round(off, 2)} -> note $80 = MIDI "
                  f"{off and round(48 + off, 1)}")
        return
    if args.selftest:
        sys.exit(0 if selftest(img) else 1)
    ids = args.id or list(range(1, NSOUNDS + 1))
    allout = {}
    for n in ids:
        d = decode(img, n)
        allout[n] = d
        nn = sum(1 for vd in d["voices"] for e in vd["events"]
                 if e["kind"] in ("note", "perc"))
        print(f"sound {n:2d} (${img.sound(n):04X}): {len(d['voices'])} voices, "
              f"{nn} notes, {d['length_steps']} steps = {d['length_ms'] / 1000:.2f} s"
              + (f", loop at {d['loop_ms'] / 1000:.2f} s" if d.get("loop_ms")
                 is not None else "")
              + f", tempo {[t for _, t in d['tempo_map']]}")
        if args.dump:
            for vd in d["voices"]:
                print(f"  voice {vd['voice']} sections at {vd['sections']} "
                      f"{vd['steps']} steps")
                for e in vd["events"]:
                    if e["kind"] in ("note", "perc"):
                        print(f"    {e['ms']:9.1f} {e['kind']:4s} inst {e['inst']} "
                              f"raw ${e['raw']:02X} midi {midi_note(img, e)} "
                              f"total {e['total']} gate {e['gate_ms']:.0f} ms "
                              f"vel {e['vel']} vol {e['vol']}")
                    elif e["kind"] == "cmd":
                        print(f"    {e['ms']:9.1f} {e['name']} {e['args']}")
                    else:
                        print(f"    {e['ms']:9.1f} rest {e['total']}")
    if args.json:
        with open(args.json, "w") as f:
            json.dump(allout, f, indent=1)


if __name__ == "__main__":
    main()
