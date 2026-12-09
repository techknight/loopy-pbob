#!/bin/bash
#
# Build the ROM.
#
# Locates the Wonderful Toolchain in either of the two places it normally
# lives, then builds. When the source tree is on a Windows drive (/mnt/...),
# the build runs against a WSL-native copy instead: drvfs is slow enough that
# copying the tree twice is still faster than compiling on it, by a wide
# margin.
#
# Usage: scripts/build.sh [make args...]
#   With no ROMSET= it builds each release whose SNES image it finds (JP,
#   then US), skipping a missing one with a note; ROMSET=us or ROMSET=jp
#   builds that one, and fails if its image is missing.
#
set -e

for d in /opt/wonderful "$HOME/wonderful"; do
    if [ -x "$d/toolchain/gcc-sh-elf/bin/sh-elf-gcc" ]; then
        WF="$d"
        break
    fi
done

if [ -z "$WF" ]; then
    echo "Wonderful Toolchain not found in /opt/wonderful or \$HOME/wonderful." >&2
    echo "Run scripts/setup-toolchain.sh first." >&2
    exit 1
fi

SRC="$(cd "$(dirname "$0")/.." && pwd)"

# The other tools the build needs, named up front rather than as a failure
# halfway through. rsync only for a tree on a Windows drive (below).
need="make python3 dd"
case "$SRC" in /mnt/*) need="$need rsync" ;; esac
for t in $need; do
    if ! command -v "$t" > /dev/null 2>&1; then
        echo "build.sh: '$t' is needed and was not found; install it" \
             "(e.g. sudo apt install $t) and run this again." >&2
        exit 1
    fi
done

# With no ROMSET= this builds every supported release whose SNES image it
# can find (tools/sfc.py --available), each into its own LoopyPbob-JP.* /
# LoopyPbob-US.* files, and says which it skipped and why; it fails only
# when it finds neither. US goes last so that the source tree is left with
# the US headers, which the host tests are written for.
ROMSET=
for a in "$@"; do
    case "$a" in
        ROMSET=*) ROMSET="${a#ROMSET=}" ;;
    esac
done
if [ -z "$ROMSET" ]; then
    SNES="${PB_SNES_DIR:-../snes}"
    have="$(cd "$SRC" && python3 tools/sfc.py --available)"
    built=
    skipped=
    for rs in jp us; do
        case "$rs" in
            jp) img="Puzzle Bobble (Japan)" ;;
            us) img="Bust-A-Move (USA)" ;;
        esac
        if printf '%s\n' "$have" | grep -qx "$rs"; then
            "$0" ROMSET=$rs "$@"
            built="$built $rs"
        else
            skipped="$skipped
  $rs: no \"$img\" image in '$SNES'"
        fi
    done
    # The files there that look like dumps but were not used, and why.
    why="$(cd "$SRC" && python3 tools/sfc.py --rejected | sed 's/^/    /')"
    if [ -z "$built" ]; then
        echo "build.sh: no SNES image found in '$SNES' (from $SRC)." >&2
        echo "  It needs \"Bust-A-Move (USA)\" and/or \"Puzzle Bobble (Japan)\":" >&2
        echo "  512 KB images (a copier header is fine), found by their hash," >&2
        echo "  so any file name ending .sfc, .smc, .bin or .rom will do. Put" >&2
        echo "  them in ../snes beside this repository, or set PB_SNES_DIR." >&2
        if [ -n "$why" ]; then
            echo "  What is there and why it was not used:" >&2
            printf '%s\n' "$why" >&2
        fi
        exit 1
    fi
    echo "build.sh: built:$built"
    if [ -n "$skipped" ]; then
        echo "build.sh: skipped (add the image to build it too):$skipped"
        if [ -n "$why" ]; then
            echo "  Files there that were not used, and why:"
            printf '%s\n' "$why"
        fi
    fi
    exit 0
fi
TAG="$(printf '%s' "$ROMSET" | tr a-z A-Z)"
# AUTOPLAY=1 builds are named apart (the Makefile's ROMSUF), and an
# APSTATS=1 one apart from those.
SUF=
STATS=
for a in "$@"; do
    [ "$a" = AUTOPLAY=1 ] && SUF=-autoplay
    [ "$a" = APSTATS=1 ] && STATS=-stats
done
[ -n "$SUF" ] && SUF="$SUF$STATS"

# Extract the SNES-ROM assets first, here in the source tree, because this is
# where the ROM images are reachable. The generated headers then travel with
# the copy. The make args go to this step too, or ROMSET= is silently
# ignored and every build extracts the default set.
make -C "$SRC" gen "$@"

case "$SRC" in
    /mnt/*)
        WORK="$HOME/.cache/loopy-puzzlebobble-build"
        mkdir -p "$WORK"
        # Deliberately not --delete: obj/ lives here and is what makes an
        # incremental build incremental.
        rsync -a --exclude obj/ --exclude build/ --exclude '.git/' \
              "$SRC/" "$WORK/"
        make -C "$WORK" WONDERFUL_TOOLCHAIN="$WF" "$@"
        mkdir -p "$SRC/obj"
        for f in "LoopyPbob-$TAG$SUF.bin" "LoopyPbob-$TAG$SUF-little-endian.bin" \
                 "obj/LoopyPbob-$TAG$SUF.elf"; do
            [ -f "$WORK/$f" ] && cp "$WORK/$f" "$SRC/$f"
        done
        ;;
    *)
        make -C "$SRC" WONDERFUL_TOOLCHAIN="$WF" "$@"
        ;;
esac

# A plain release build (nothing but ROMSET=) also files its two ROMs
# under release/ by the No-Intro convention, the version from the newest
# v* tag (the one the splash shows): the native image, and the little-
# endian one of the same name in release/LittleEndian-for-MAME/. Builds
# with any other switch are test builds and leave release/ alone.
for a in "$@"; do
    case "$a" in
        ROMSET=*) ;;
        *) exit 0 ;;
    esac
done
case "$TAG" in
    US) TITLE="Bust-A-Move (USA)" ;;
    JP) TITLE="Puzzle Bobble (Japan)" ;;
    *) exit 0 ;;
esac
VER="$(sed -n 's/^#define PB_VERSION "\(.*\)"$/\1/p' "$SRC/src/pb_version.h")"
[ -n "$VER" ] || VER=v0.0
NAME="$TITLE ($VER) (Aftermarket) (Unl).bin"
LE="$SRC/release/LittleEndian-for-MAME"
mkdir -p "$LE"
# An older version's copies of this title go, so the folder holds one.
rm -f "$SRC/release/$TITLE (v"*") (Aftermarket) (Unl).bin" \
      "$LE/$TITLE (v"*") (Aftermarket) (Unl).bin"
cp "$SRC/LoopyPbob-$TAG.bin" "$SRC/release/$NAME"
cp "$SRC/LoopyPbob-$TAG-little-endian.bin" "$LE/$NAME"
echo "release/$NAME (and release/LittleEndian-for-MAME/)"
