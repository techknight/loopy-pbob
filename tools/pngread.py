"""Minimal PNG reader (stdlib only) for the discovery tooling.

Handles the 8-bit RGB/RGBA non-interlaced files BizHawk writes.
"""

from __future__ import annotations

import struct
import zlib


def read_png(path: str):
    """Returns (width, height, pixels) with pixels[y][x] = (r, g, b)."""
    with open(path, "rb") as f:
        data = f.read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos = 8
    w = h = bitd = ctype = None
    idat = bytearray()
    while pos < len(data):
        ln, typ = struct.unpack(">I4s", data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + ln]
        if typ == b"IHDR":
            w, h, bitd, ctype, _comp, _filt, inter = struct.unpack(
                ">IIBBBBB", chunk)
            assert bitd == 8 and inter == 0 and ctype in (2, 6), \
                f"unsupported PNG (bitd={bitd} ctype={ctype})"
        elif typ == b"IDAT":
            idat += chunk
        elif typ == b"IEND":
            break
        pos += 12 + ln
    raw = zlib.decompress(bytes(idat))
    bpp = 3 if ctype == 2 else 4
    stride = w * bpp
    out = []
    prev = bytearray(stride)
    p = 0
    for _y in range(h):
        filt = raw[p]
        p += 1
        row = bytearray(raw[p:p + stride])
        p += stride
        if filt == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif filt == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif filt == 3:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif filt == 4:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                pp = a + b - c
                pa, pb, pc = abs(pp - a), abs(pp - b), abs(pp - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 0xFF
        prev = row
        out.append([(row[x * bpp], row[x * bpp + 1], row[x * bpp + 2])
                    for x in range(w)])
    return w, h, out
