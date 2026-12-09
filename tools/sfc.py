"""Hash-gated access to the user-supplied SNES ROM images.

The ROMs are not part of this repository and never may be. Everything that
reads one goes through this module, which identifies images strictly by
SHA-1 -- a wrong or modified image is refused with a message naming exactly
what is missing, rather than producing silently wrong assets.

Both known images are 512 KB unheadered LoROM (mode 20). A 512-byte copier
header is detected and stripped so headered dumps also work.
"""

from __future__ import annotations

import hashlib
import os
import sys
from dataclasses import dataclass

ROM_US = "us"
ROM_JP = "jp"

KNOWN = {
    "43b8da73ee83c82b3a70092503f26c73e2333eee": (ROM_US, "Bust-A-Move (USA)"),
    "918c7b5bf263001cc4bfc53b4a42dac1fd4f897a": (ROM_JP, "Puzzle Bobble (Japan)"),
}

ROM_SIZE = 512 * 1024
COPIER_HEADER = 512

# ROMSET -> its image. One release per build: a title screen belongs with
# its own levels. The European releases are not supported.
ROMSETS = {
    "us": (ROM_US,),
    "jp": (ROM_JP,),
}


@dataclass
class Rom:
    kind: str  # ROM_US / ROM_JP
    name: str  # human-readable
    path: str
    data: bytes  # unheadered image, 512 KB

    def lorom(self, addr: int) -> int:
        """SNES LoROM address (bank:offset as a 24-bit value) -> file offset."""
        bank = (addr >> 16) & 0xFF
        offs = addr & 0xFFFF
        if offs < 0x8000:
            raise ValueError(f"not a LoROM address: {addr:#08x}")
        return ((bank & 0x7F) * 0x8000) + (offs - 0x8000)

    def read(self, file_offset: int, length: int) -> bytes:
        return self.data[file_offset:file_offset + length]

    def read_lorom(self, addr: int, length: int) -> bytes:
        return self.read(self.lorom(addr), length)


ROM_EXTS = (".sfc", ".smc", ".bin", ".rom")
# Archives the scan does not open, named so a zipped dump is not just
# "not found".
ARCHIVE_EXTS = (".zip", ".7z", ".rar", ".gz")


def _identify(path: str) -> Rom | None:
    # The size first, so a large unrelated file is never read whole.
    if os.path.getsize(path) not in (ROM_SIZE, ROM_SIZE + COPIER_HEADER):
        return None
    with open(path, "rb") as f:
        data = f.read()
    if len(data) == ROM_SIZE + COPIER_HEADER:
        data = data[COPIER_HEADER:]
    if len(data) != ROM_SIZE:
        return None
    sha = hashlib.sha1(data).hexdigest()
    entry = KNOWN.get(sha)
    if entry is None:
        return None
    kind, name = entry
    return Rom(kind=kind, name=name, path=path, data=data)


def find_roms(search_dir: str) -> dict[str, Rom]:
    """Scan a directory (recursively, one level) for known images."""
    found: dict[str, Rom] = {}
    for dirpath, _dirnames, filenames in os.walk(search_dir):
        for fn in filenames:
            if not fn.lower().endswith(ROM_EXTS):
                continue
            rom = _identify(os.path.join(dirpath, fn))
            if rom is not None and rom.kind not in found:
                found[rom.kind] = rom
    return found


def rejected(search_dir: str) -> list[str]:
    """Why each file in the search directory that looks like a dump is not
    one the build can use: one line a file, for the not-found messages."""
    out = []
    if not os.path.isdir(search_dir):
        return [f"'{search_dir}' does not exist or is not a directory"]
    for dirpath, _dirnames, filenames in os.walk(search_dir):
        for fn in sorted(filenames):
            path = os.path.join(dirpath, fn)
            low = fn.lower()
            if low.endswith(ARCHIVE_EXTS):
                out.append(f"{fn}: an archive, which the build does not "
                           f"open; extract the image from it")
                continue
            if not low.endswith(ROM_EXTS):
                continue
            size = os.path.getsize(path)
            if size not in (ROM_SIZE, ROM_SIZE + COPIER_HEADER):
                out.append(f"{fn}: {size:,} bytes, where either dump is "
                           f"{ROM_SIZE:,} ({ROM_SIZE + COPIER_HEADER:,} with "
                           f"a copier header)")
                continue
            if _identify(path) is None:
                with open(path, "rb") as f:
                    data = f.read()
                if len(data) == ROM_SIZE + COPIER_HEADER:
                    data = data[COPIER_HEADER:]
                sha = hashlib.sha1(data).hexdigest()
                out.append(f"{fn}: the right size, but not a supported "
                           f"dump (SHA-1 {sha}) -- another release or "
                           f"revision, or a modified copy")
    return out


def require(romset: str, search_dir: str | None = None) -> Rom:
    """The image a ROMSET builds from, or exit naming what would do."""
    if romset not in ROMSETS:
        sys.exit(f"sfc: unknown ROMSET '{romset}' "
                 f"(one of: {', '.join(ROMSETS)})")
    search_dir = search_dir or os.environ.get("PB_SNES_DIR") or "../snes"
    found = find_roms(search_dir)
    kinds = ROMSETS[romset]
    rom = next((found[k] for k in kinds if k in found), None)
    if rom is None:
        opts = " or ".join(f'"{KNOWN[h][1]}"' for h in KNOWN
                           if KNOWN[h][0] in kinds)
        why = "".join(f"\n  {line}" for line in rejected(search_dir))
        sys.exit(f"sfc: ROMSET={romset} needs {opts}, not found in "
                 f"'{search_dir}'. Images are identified by SHA-1, not "
                 f"filename. Set PB_SNES_DIR to the directory holding "
                 f"your ROM dumps."
                 + (f"\nWhat is there and why it was not used:{why}"
                    if why else ""))
    return rom


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--available":
        # The ROMSETs whose image is in the search directory, one a line:
        # what scripts/build.sh can build when no ROMSET is asked for.
        found = find_roms(os.environ.get("PB_SNES_DIR") or "../snes")
        for name, kinds in ROMSETS.items():
            if any(k in found for k in kinds):
                print(name)
        sys.exit(0)
    if len(sys.argv) > 1 and sys.argv[1] == "--rejected":
        # Why the files there that look like dumps were not used.
        for line in rejected(os.environ.get("PB_SNES_DIR") or "../snes"):
            print(line)
        sys.exit(0)
    romset = sys.argv[1] if len(sys.argv) > 1 else "us"
    rom = require(romset)
    print(f"{rom.name} ({rom.kind}) at {rom.path}")
