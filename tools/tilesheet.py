"""Render a SNES VRAM dump as a browsable 4bpp tile sheet (BMP).

Usage: python3 tilesheet.py <vram.bin> <cgram.bin> <out.bmp> [palette_row]

16 tiles per row, each tile 8x8 -> the sheet maps tile index to position
(index = row*16 + col), so a tile spotted visually is directly addressable.
Colours come from the given CGRAM palette row (16 colours; default 0), with
colour 0 rendered dark grey so transparent regions stay visible.
"""

from __future__ import annotations

import struct
import sys

from snesgfx import decode_4bpp_tile


def bmp_write(path: str, w: int, h: int, pix):
    """pix[y][x] = (r, g, b). Bottom-up 24-bit BMP, no dependencies."""
    row_size = (w * 3 + 3) & ~3
    data_size = row_size * h
    with open(path, "wb") as f:
        f.write(b"BM")
        f.write(struct.pack("<IHHI", 14 + 40 + data_size, 0, 0, 14 + 40))
        f.write(struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, data_size,
                            2835, 2835, 0, 0))
        for y in range(h - 1, -1, -1):
            row = bytearray()
            for x in range(w):
                r, g, b = pix[y][x]
                row += bytes((b, g, r))
            row += b"\0" * (row_size - len(row))
            f.write(row)


def main():
    vram_path, cgram_path, out = sys.argv[1], sys.argv[2], sys.argv[3]
    pal_row = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    with open(vram_path, "rb") as f:
        vram = f.read()
    with open(cgram_path, "rb") as f:
        cgram = f.read()

    pal = []
    for i in range(16):
        w = cgram[(pal_row * 16 + i) * 2] | (cgram[(pal_row * 16 + i) * 2 + 1] << 8)
        pal.append(((w & 0x1F) << 3, ((w >> 5) & 0x1F) << 3,
                    ((w >> 10) & 0x1F) << 3))
    pal[0] = (40, 40, 40)

    ntiles = len(vram) // 32
    cols = 16
    rows = (ntiles + cols - 1) // cols
    w, h = cols * 8, rows * 8
    pix = [[(0, 0, 0)] * w for _ in range(h)]
    for t in range(ntiles):
        tile = decode_4bpp_tile(vram[t * 32:t * 32 + 32])
        ox, oy = (t % cols) * 8, (t // cols) * 8
        for y in range(8):
            for x in range(8):
                pix[oy + y][ox + x] = pal[tile[y][x]]
    bmp_write(out, w, h, pix)
    print(f"wrote {out}: {ntiles} tiles, {cols}x{rows} grid, palette row "
          f"{pal_row}")


if __name__ == "__main__":
    main()
