"""SNES graphics decoding and conversion to Casio Loopy formats.

SNES 4bpp tiles are planar: 32 bytes per 8x8 tile, bitplanes 0/1 interleaved
per row in the first 16 bytes, planes 2/3 in the second 16. The Loopy's 4bpp
char cells are packed nibbles: 32 bytes per 8x8 cell, two pixels per byte,
even x in the high nibble.

SNES CGRAM colours are 15-bit BGR (0BBBBBGGGGGRRRRR, red in the LOW bits);
the Loopy palette is RGB555 with red in the HIGH bits. Both are 5 bits per
channel, so conversion is a lossless bit reorder.
"""

from __future__ import annotations


def decode_4bpp_tile(data: bytes) -> list[list[int]]:
    """One SNES 4bpp planar tile (32 bytes) -> 8x8 list of pixel indices."""
    assert len(data) >= 32
    rows = []
    for y in range(8):
        p0 = data[y * 2]
        p1 = data[y * 2 + 1]
        p2 = data[16 + y * 2]
        p3 = data[16 + y * 2 + 1]
        row = []
        for x in range(8):
            bit = 7 - x
            px = ((p0 >> bit) & 1) | (((p1 >> bit) & 1) << 1) \
                | (((p2 >> bit) & 1) << 2) | (((p3 >> bit) & 1) << 3)
            row.append(px)
        rows.append(row)
    return rows


def decode_2bpp_tile(data: bytes) -> list[list[int]]:
    """One SNES 2bpp planar tile (16 bytes) -> 8x8 pixel indices (0..3)."""
    assert len(data) >= 16
    rows = []
    for y in range(8):
        p0 = data[y * 2]
        p1 = data[y * 2 + 1]
        rows.append([((p0 >> (7 - x)) & 1) | (((p1 >> (7 - x)) & 1) << 1)
                     for x in range(8)])
    return rows


def encode_loopy_cell(rows: list[list[int]]) -> bytes:
    """8x8 pixel indices (0..15) -> one Loopy 4bpp char cell (32 bytes)."""
    out = bytearray()
    for y in range(8):
        for xb in range(4):
            hi = rows[y][xb * 2] & 0xF
            lo = rows[y][xb * 2 + 1] & 0xF
            out.append((hi << 4) | lo)
    return bytes(out)


def snes_color_to_loopy(bgr555: int) -> int:
    """SNES CGRAM word (BGR, red low) -> Loopy RGB555 word (red high)."""
    r = bgr555 & 0x1F
    g = (bgr555 >> 5) & 0x1F
    b = (bgr555 >> 10) & 0x1F
    return (r << 10) | (g << 5) | b


def decode_cgram(cgram: bytes) -> list[int]:
    """Raw CGRAM dump (512 bytes little-endian) -> 256 Loopy RGB555 words."""
    assert len(cgram) >= 512
    out = []
    for i in range(256):
        word = cgram[i * 2] | (cgram[i * 2 + 1] << 8)
        out.append(snes_color_to_loopy(word))
    return out


def tiles_to_loopy(vram: bytes, first: int, count: int) -> bytes:
    """`count` consecutive SNES 4bpp tiles starting at tile index `first`
    (32 bytes each in `vram`) -> concatenated Loopy 4bpp cells."""
    out = bytearray()
    for i in range(first, first + count):
        rows = decode_4bpp_tile(vram[i * 32:i * 32 + 32])
        out += encode_loopy_cell(rows)
    return bytes(out)


def rows_to_text(rows: list[list[int]]) -> str:
    """Debug: render a decoded tile as hex digits."""
    return "\n".join("".join(f"{p:x}" if p else "." for p in row)
                     for row in rows)
