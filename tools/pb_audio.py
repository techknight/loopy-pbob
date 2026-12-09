#!/usr/bin/env python3
"""Turn the decoded SPC700 sequences into sound-driver tables (Phase 4
of the finishing plan; docs/audio.md "The port").

Usage:
  python tools/pb_audio.py ROM assets/audio/instruments.toml -o src/pb_audio.h
                              [--report] [--check]

What it does, and what it drops, in the open:

- Music (a sound the game sends to slot 0, or one that loops): an
  lps_song_t. The synth has four channels; the port gives music
  channels 0, 1 and 3 (6, 4 and 4 notes) and effects channel 2 -- the
  original plays every in-game effect on its one slot 9, a new one
  stopping the last, and channel 2 does exactly that. Each song's three
  channels take the three most-played programs of the song (drums, on
  the kit program 39, count as one); notes on any other program are
  dropped and reported. Over a channel's polyphony the newest note is
  dropped. Notes fold into the synth's 36..96 by octaves.
- Effects: gestures on channel 2, at most two notes at once, one
  program per effect (its most-played; the rest dropped and reported).
  Onsets and gates are 8 ms units, so an effect whose last onset is past
  2.04 s cannot be a gesture and becomes a song.
- Timing is the driver's own: a step is 2500 / tempo ms, summed with
  no intermediate rounding; the event stream is delta-encoded to the
  millisecond.
- Velocity, volume, vibrato, tremolo, portamento, echo and fine tune
  under half a semitone have no counterpart and are dropped; the
  synth's velocity is binary and its channels have no volume.
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pb_seq  # noqa: E402

try:
    import tomllib
except ImportError:  # Python < 3.11
    import tomli as tomllib  # type: ignore

NOTE_LO, NOTE_HI = 36, 96
KIT = 39
MUSIC_CHANNELS = (0, 1, 3)      # by polyphony: 6, 4, 4
SFX_CHANNEL = 2
SFX_TICK = 8
GESTURE_LIMIT_MS = 255 * SFX_TICK
LPS_PRI_UI = 2
RAW_VOICES = {0: 12, 1: 8, 2: 4, 3: 8}


def fold(n):
    while n < NOTE_LO:
        n += 12
    while n > NOTE_HI:
        n -= 12
    return n


def load_programs():
    here = os.path.dirname(os.path.abspath(__file__))
    p = os.path.join(here, "sound", "programs.json")
    with open(p) as f:
        j = json.load(f)
    return {q["prog"]: q for q in j["programs"]}


def poly_cap(ch, prog, progs):
    vpn = 4 if progs.get(prog, {}).get("layered") else 2
    return RAW_VOICES[ch] // vpn


class Map:
    def __init__(self, toml_path):
        with open(toml_path, "rb") as f:
            t = tomllib.load(f)
        self.inst = {int(k): v for k, v in t["inst"].items()}

    def entry(self, i):
        if i not in self.inst:
            sys.exit(f"pb_audio: instrument {i} is not in the map")
        return self.inst[i]


def note_of(img, m, e):
    """(program, midi note) for a note/perc event, or None to drop."""
    if e["kind"] == "perc" or e["inst"] is None:
        i = e["inst"]
        if i is None:
            return None
        ent = m.entry(i)
        if ent["kind"] == "perc":
            return KIT, ent["note"]
        # A percussion hit on a melodic instrument: its fixed note.
        return ent["program"], fold(48 + (pb_seq.PERC_NOTE - 0x80)
                                    + round(ent.get("base", 24) - 24))
    ent = m.entry(e["inst"])
    if ent["kind"] == "perc":
        return KIT, ent["note"]
    off = img.inst_offset(e["inst"])
    if off is None:
        if "base" not in ent:
            sys.exit(f"pb_audio: instrument {e['inst']} is a one-shot with "
                     "no base note in the map")
        off = ent["base"] - 48
    n = 48 + (e["note"] - 0x80) + off + e["fine"] / 256.0
    return ent["program"], fold(int(round(n)))


def collect(img, m, d):
    """Every sounding note of a decoded sound as (ms, end_ms, prog, note,
    voice), sorted by onset."""
    out = []
    for vd in d["voices"]:
        for e in vd["events"]:
            if e["kind"] not in ("note", "perc"):
                continue
            pn = note_of(img, m, e)
            if pn is None:
                continue
            prog, note = pn
            on = e["ms"]
            off = e["ms"] + max(e["gate_ms"], 1.0)
            out.append((on, off, prog, note, vd["voice"]))
    out.sort(key=lambda x: (x[0], x[4]))
    return out


def rank_programs(notes):
    count = {}
    for _on, _off, prog, _n, _v in notes:
        count[prog] = count.get(prog, 0) + 1
    return sorted(count, key=lambda p: -count[p]), count


# ------------------------------------------------------------- music
def make_song(img, m, d, progs, report):
    notes = collect(img, m, d)
    order, count = rank_programs(notes)
    chan_of = {}
    for ch, prog in zip(MUSIC_CHANNELS, order):
        chan_of[prog] = ch
    dropped_prog = sum(count[p] for p in order[len(MUSIC_CHANNELS):])
    # The event list: (ms, rank, ch, kind, note). Rank orders offs
    # before ons at one instant.
    evs = []
    sounding = {ch: {} for ch in MUSIC_CHANNELS}   # ch -> note -> off_ms
    dropped_poly = 0
    for on, off, prog, note, _v in notes:
        if prog not in chan_of:
            continue
        ch = chan_of[prog]
        cap = poly_cap(ch, prog, progs)
        # Release what has ended by now.
        for n2, o2 in list(sounding[ch].items()):
            if o2 <= on:
                del sounding[ch][n2]
        if note in sounding[ch]:
            # Retrigger: the earlier note's off is cancelled and the
            # new one's applies (one off per sounding note).
            evs = [e for e in evs if not (e[2] == ch and e[3] == "off"
                                          and e[4] == note and e[0] > on)]
            del sounding[ch][note]
        elif len(sounding[ch]) >= cap:
            dropped_poly += 1
            continue
        evs.append((on, 1, ch, "on", note))
        evs.append((off, 0, ch, "off", note))
        sounding[ch][note] = off
    evs.sort(key=lambda e: (e[0], e[1]))
    loop_ms = d.get("loop_ms")
    prog_init = [0xFF] * 4
    for prog, ch in chan_of.items():
        prog_init[ch] = prog
    report.append(f"song {d['id']}: {len(notes)} notes, programs "
                  f"{[(p, count[p]) for p in order]}, channels "
                  f"{[(p, chan_of[p]) for p in order if p in chan_of]}, "
                  f"dropped {dropped_prog} off-plan + {dropped_poly} over "
                  f"polyphony, {d['length_ms'] / 1000:.1f} s"
                  + (f", loop {loop_ms / 1000:.1f} s" if loop_ms is not None
                     else ""))
    return dict(id=d["id"], events=evs, prog=prog_init, loop_ms=loop_ms,
                length_ms=d["length_ms"], chmask=sum(1 << c for c in chan_of.values()))


def encode_song(s, name):
    """Delta-encode to lps_ev_t lines; returns (lines, loop_index)."""
    lines = []
    t = 0
    loop_idx = 0xFFFF
    evs = list(s["events"])
    end_ms = max(s["length_ms"], evs[-1][0] if evs else 0)
    entries = []
    for ms, _rank, ch, kind, note in evs:
        entries.append((ms, ch, kind, note))
    entries.append((end_ms, 0, "end", 0))
    for i, (ms, ch, kind, note) in enumerate(entries):
        target = int(round(ms))
        while target - t > 65535:
            lines.append(f"{{65535,LPS_EV_MAKE(3,0,3),0}}")   # META NOP
            t += 65535
        dt = target - t
        t = target
        if s["loop_ms"] is not None and loop_idx == 0xFFFF and ms >= s["loop_ms"] - 1e-6:
            loop_idx = len(lines)
        if kind == "on":
            lines.append(f"{{{dt},LPS_EV_MAKE(0,{ch},1),{note}}}")
        elif kind == "off":
            lines.append(f"{{{dt},LPS_EV_MAKE(0,{ch},0),{note}}}")
        else:
            lines.append(f"{{{dt},LPS_EV_MAKE(3,0,0),0}}")     # META END
    if s["loop_ms"] is not None and loop_idx == 0xFFFF:
        loop_idx = 0
    return lines, loop_idx


# --------------------------------------------------------------- sfx
def make_gesture(img, m, d, progs, report):
    notes = collect(img, m, d)
    if not notes:
        return None
    order, count = rank_programs(notes)
    prog = order[0]
    cap = poly_cap(SFX_CHANNEL, prog, progs)
    steps = []
    sounding = []
    dropped = 0
    last = 0
    for on, off, p, note, _v in notes:
        if p != prog:
            dropped += 1
            continue
        sounding = [o for o in sounding if o > on]
        if len(sounding) >= cap:
            dropped += 1
            continue
        at8 = int(round(on / SFX_TICK))
        gate8 = max(1, int(round((off - on) / SFX_TICK)))
        if at8 > 255:
            return None
        gate8 = min(gate8, 255)
        steps.append((at8, note, gate8))
        sounding.append(off)
        last = max(last, on + gate8 * SFX_TICK)
    dur8 = min(255, max(1, int(round(max(last, d["length_ms"]) / SFX_TICK))))
    report.append(f"sfx {d['id']}: {len(steps)} notes on program {prog}, "
                  f"dropped {dropped}, {dur8 * SFX_TICK} ms")
    return dict(id=d["id"], prog=prog, steps=steps, dur8=dur8)


# The ids the game sends to slot 0 (docs/audio.md, the site table):
# 32..40, plus 25, which goes to slot 9 but is a looping piece -- so a
# song here, as any looping sound is.
#
# NOT 20, the pause's sound, although the driver plays it on slot 2, a
# music slot: it sounds OVER the paused track (sub_1476 keys the other
# slots' voices off and serves slot 2 alone), and the synth's one
# sequencer is holding that track. As a song it would replace the
# track, and the resume would have nothing to resume -- which is what
# happened until 2026-09-05. A gesture on the effect channel plays over
# the paused sequencer the way slot 2 plays over the frozen voices.
MUSIC_IDS = {25, 32, 33, 34, 35, 36, 37, 38, 39, 40}


def convert(rom, toml, out, want_report=False, music_ids=MUSIC_IDS):
    img = pb_seq.load(rom)
    m = Map(toml)
    progs = load_programs()
    report = []
    songs, gestures = {}, {}
    for n in range(1, pb_seq.NSOUNDS + 1):
        d = pb_seq.decode(img, n)
        if n in music_ids or d.get("loop_ms") is not None:
            songs[n] = make_song(img, m, d, progs, report)
            continue
        g = make_gesture(img, m, d, progs, report)
        if g is None:
            songs[n] = make_song(img, m, d, progs, report)
            report.append(f"  (sound {n} is too long for a gesture: a song)")
        else:
            gestures[n] = g

    path = out
    out = []
    out.append("/* Generated by tools/pb_audio.py from the ROM's SPC700 data\n"
               " * and assets/audio/instruments.toml. DO NOT COMMIT. */\n")
    out.append("#ifndef PB_AUDIO_H\n#define PB_AUDIO_H\n\n#include \"lps_seq.h\"\n"
               "#include \"lps_sfx.h\"\n\n")
    out.append("/* The channel plan every table assumes: music on 0, 1, 3, the\n"
               " * effects on 2 (docs/audio.md). */\n"
               "#define PB_AUDIO_MUSIC_MASK 0x0B\n#define PB_AUDIO_SFX_MASK 0x04\n\n")
    for n in sorted(songs):
        s = songs[n]
        lines, loop_idx = encode_song(s, f"pb_song_{n}")
        out.append(f"static const lps_ev_t pb_song_{n}_evs[{len(lines)}] = {{\n")
        for i in range(0, len(lines), 4):
            out.append("\t" + ",".join(lines[i:i + 4]) + ",\n")
        out.append("};\n")
        flags = "LPS_SONG_LOOPS" if s["loop_ms"] is not None else "0"
        out.append(f"static const lps_song_t pb_song_{n} = {{ pb_song_{n}_evs, "
                   f"{len(lines)}, {loop_idx}, {{ {', '.join(str(p) for p in s['prog'])} }}, "
                   f"0x{s['chmask']:02x}, {flags}, 0 }};\n\n")
    # The effect bank.
    progsets = []
    notes_out = []
    gest_out = []
    for n in sorted(gestures):
        g = gestures[n]
        ps = (g["prog"], 0xFF, 0xFF, 0xFF)
        if ps not in progsets:
            progsets.append(ps)
        first = len(notes_out)
        for at8, note, gate8 in g["steps"]:
            notes_out.append(f"{{{at8},LPS_SFXNOTE_MAKE(LPS_SFXOP_NOTE,0),{note},{gate8}}}")
        gest_out.append((n, first, len(g["steps"]), progsets.index(ps), g["dur8"]))
    out.append(f"static const lps_sfxnote_t pb_sfx_notes[{max(1, len(notes_out))}] = {{\n")
    for i in range(0, len(notes_out), 4):
        out.append("\t" + ",".join(notes_out[i:i + 4]) + ",\n")
    if not notes_out:
        out.append("\t{0,0,0,0},\n")
    out.append("};\n")
    out.append(f"static const lps_gesture_t pb_sfx_gestures[{max(1, len(gest_out))}] = {{\n")
    for n, first, count, psi, dur8 in gest_out:
        out.append(f"\t{{ {first}, {count}, {LPS_PRI_UI}, PB_AUDIO_SFX_MASK, {psi}, "
                   f"LPS_SFX_F_CLEAR, {dur8} }},  /* sound {n} */\n")
    if not gest_out:
        out.append("\t{0,0,0,0,0,0,0},\n")
    out.append("};\n")
    out.append(f"static const uint8_t pb_sfx_progsets[{max(1, len(progsets)) * 4}] = {{ "
               + ", ".join(", ".join(str(p) for p in ps) for ps in progsets)
               + (" 0xFF, 0xFF, 0xFF, 0xFF" if not progsets else "") + " };\n")
    out.append(f"static const lps_sfxbank_t pb_sfx_bank = {{ pb_sfx_notes, "
               f"{len(notes_out)}, pb_sfx_gestures, {len(gest_out)}, pb_sfx_progsets, "
               f"{len(progsets)}, 0 }};\n\n")
    # By sound id.
    out.append("#define PB_SND_NONE 0\n#define PB_SND_SONG 1\n#define PB_SND_SFX 2\n")
    out.append(f"#define PB_SND_IDS {pb_seq.NSOUNDS + 1}\n")
    kinds, idx = [0], [0]
    for n in range(1, pb_seq.NSOUNDS + 1):
        if n in songs:
            kinds.append(1)
            idx.append(sorted(songs).index(n))
        elif n in gestures:
            kinds.append(2)
            idx.append([g[0] for g in gest_out].index(n))
        else:
            kinds.append(0)
            idx.append(0)
    out.append("static const uint8_t pb_snd_kind[PB_SND_IDS] = { "
               + ", ".join(str(k) for k in kinds) + " };\n")
    out.append("static const uint8_t pb_snd_index[PB_SND_IDS] = { "
               + ", ".join(str(i) for i in idx) + " };\n")
    out.append(f"static const lps_song_t *const pb_songs[{len(songs)}] = {{ "
               + ", ".join(f"&pb_song_{n}" for n in sorted(songs)) + " };\n")
    out.append("\n#endif\n")
    with open(path, "w", newline="\n") as f:
        f.write("".join(out))
    if want_report:
        print("\n".join(report))
    print(f"pb_audio: {len(songs)} songs, {len(gestures)} effects, "
          f"{len(notes_out)} effect notes -> {path}")
    return report


def check(rom, toml, tick_hz=500):
    """Every song through the byte-exact driver model
    (tools/sound/lps_model.py): what reaches the
    wire, what the queue peaks at, and whether any note-off is dropped
    -- a dropped off drones forever, so that is a failure."""
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, os.path.join(here, "sound"))
    import lps_model as M
    img = pb_seq.load(rom)
    m = Map(toml)
    progs = load_programs()
    ok = True
    for n in sorted(MUSIC_IDS):
        d = pb_seq.decode(img, n)
        s = make_song(img, m, d, progs, [])
        evs = sorted(s["events"], key=lambda e: (e[0], e[1]))
        drv = M.Driver()
        period = 1000 // tick_hz
        now, i, nxt = 0, 0, 0
        for ch, p in enumerate(s["prog"]):
            if p != 0xFF:
                drv.midi.program(ch, p)
        end = int(s["length_ms"]) + 1000
        while now < end:
            while i < len(evs) and evs[i][0] <= now:
                _t, _r, ch, kind, note = evs[i]
                if kind == "on":
                    drv.midi.note_on(ch, note)
                else:
                    drv.midi.note_off(ch, note)
                i += 1
            if now >= nxt:
                drv.tick(now, period)
                nxt = now + period
            now += 1
        span = max(1, now) / 1000.0
        line = (f"song {n}: {len(drv.wire)} bytes over {span:.1f} s "
                f"({len(drv.wire) / span:.0f}/s), queue high-water "
                f"{drv.midi.high_water}, dropped on {drv.midi.dropped_on} "
                f"off {drv.midi.dropped_off}")
        if drv.midi.dropped_off:
            line += "   <-- FAIL"
            ok = False
        print(line)
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rom")
    ap.add_argument("toml")
    ap.add_argument("-o", "--out")
    ap.add_argument("--report", action="store_true")
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    if args.check:
        sys.exit(0 if check(args.rom, args.toml) else 1)
    if not args.out:
        ap.error("-o is required")
    convert(args.rom, args.toml, args.out, args.report)


if __name__ == "__main__":
    main()
