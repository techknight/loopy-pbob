"""Puzzle Bobble's graphics compression (discovered 2026-08-24; see
docs/gfx.md).

Stream = a sequence of blocks, each decoding to 32 output bytes:

    [mask: 4 bytes] [fill: 1 byte] [literals ...]

Mask bits are MSB-first within each byte; output byte j*8+i takes `fill`
when bit i of mask[j] is set, otherwise the next literal byte. With
fill=0x00 this is zero-RLE; the fill byte generalises it (observed 0x7F,
0x80, 0x09, 0xFF fills inside the ball-art stream).

decode() is the shipping decompressor for tools/extract_pb.py; scan() is a
discovery helper that finds stream offsets by validating decoded output
against a captured VRAM image.
"""

from __future__ import annotations


def decode_block(rom: bytes, off: int) -> tuple[bytes, int]:
    """Decode one 32-byte block at `off`; returns (data, next_offset)."""
    mask = rom[off:off + 4]
    fill = rom[off + 4]
    ci = off + 5
    out = bytearray()
    for j in range(4):
        m = mask[j]
        for bit in range(8):
            if (m >> (7 - bit)) & 1:
                out.append(fill)
            else:
                out.append(rom[ci])
                ci += 1
    return bytes(out), ci


def decode(rom: bytes, off: int, ntiles: int) -> bytes:
    """Decode `ntiles` 32-byte tiles starting at stream offset `off`."""
    out = bytearray()
    for _ in range(ntiles):
        blk, off = decode_block(rom, off)
        out += blk
    return bytes(out)


def scan(rom: bytes, vram: bytes, min_tiles: int = 8):
    """Yield (rom_offset, vram_tile, run_tiles) for every ROM offset whose
    decoded stream reproduces a run of at least `min_tiles` consecutive
    VRAM tiles. Discovery-only (quadratic-ish; fine at these sizes)."""
    index = {}
    for t in range(len(vram) // 32):
        tile = vram[t * 32:(t + 1) * 32]
        if tile.count(0) < 30:
            index.setdefault(tile, []).append(t)
    off = 0
    end = len(rom) - 40
    while off < end:
        try:
            blk, nxt = decode_block(rom, off)
        except IndexError:
            break
        hits = index.get(blk)
        if hits:
            for t0 in hits:
                run = 1
                o = nxt
                while t0 + run < len(vram) // 32:
                    try:
                        b2, o2 = decode_block(rom, o)
                    except IndexError:
                        break
                    if b2 != vram[(t0 + run) * 32:(t0 + run + 1) * 32]:
                        break
                    run += 1
                    o = o2
                if run >= min_tiles:
                    yield (off, t0, run)
                    off = o - 1  # resume after the run
                    break
        off += 1


if __name__ == "__main__":
    import sys

    rom = open(sys.argv[1], "rb").read()
    vram = open(sys.argv[2], "rb").read()
    for off, tile, run in scan(rom, vram):
        print(f"rom {off:#08x} -> vram tile {tile} .. {tile + run - 1} "
              f"({run} tiles)")
