#!/bin/bash
#
# Launch LoopyMSE with a ROM, from WSL (via Windows interop) or Linux.
#
# LoopyMSE and the Casio Loopy BIOS are not part of this repository. Set
# LOOPYMSE_PATH to a folder containing LoopyMSE.exe (or LoopyMSE) with its
# loopymse.ini naming the BIOS images; the default is ../emu beside this
# repository.
#
# Usage: scripts/run-emu.sh LoopyPbob-US.bin
#
set -e

ROM="${1:?usage: run-emu.sh <rom.bin>}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
DIR="${LOOPYMSE_PATH:-$HERE/../emu}"

if [ ! -d "$DIR" ]; then
    echo "LOOPYMSE_PATH '$DIR' not found" >&2
    exit 1
fi

# Only one project may run LoopyMSE at a time (G:\Locks\README.md).
if command -v powershell.exe > /dev/null \
   && powershell.exe -NoProfile -Command "Test-Path 'G:\\Locks\\loopymse-lock.ps1'" \
      | grep -q True; then
    if ! powershell.exe -NoProfile -File 'G:\Locks\loopymse-lock.ps1' acquire \
         -Owner LoopyPbob > /dev/null; then
        echo "LoopyMSE lock is held by another project; not starting the emulator." >&2
        exit 3
    fi
fi

ROM_ABS="$(realpath "$ROM")"
cd "$DIR"

if [ -f ./LoopyMSE.exe ]; then
    exec ./LoopyMSE.exe "$(wslpath -w "$ROM_ABS" 2>/dev/null || echo "$ROM_ABS")"
elif [ -x ./LoopyMSE ]; then
    exec ./LoopyMSE "$ROM_ABS"
else
    echo "No emulator executable found in $DIR" >&2
    exit 1
fi
