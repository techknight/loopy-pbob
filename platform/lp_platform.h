//
// Copyright(C) 2026 Derek Quenneville
//
// You can redistribute and/or modify this program under the terms of the
// GNU General Public License version 2 as published by the Free Software
// Foundation, or any later version. This program is distributed WITHOUT
// ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
// FITNESS FOR A PARTICULAR PURPOSE.
//
//
// Shared declarations internal to the Casio Loopy platform backend.
//

#ifndef __LP_PLATFORM_H__
#define __LP_PLATFORM_H__

#include <stdint.h>

// Pixel loops that run from work RAM (docs/perf.md pass 19). The BIOS
// leaves the cartridge area at two wait states (WCR3 = A800, A6LW = 01),
// so an opcode fetched from ROM costs three bus cycles to work RAM's
// one; the linker script carries .ramfunc inside .data and crt0 copies
// it up with the initialised data. Put it on the leaf loops only: a
// function that is mostly its own inner loop.
#define LP_RAMFUNC __attribute__((section(".ramfunc")))
// The same for a helper whose callers stay in ROM: without noinline the
// compiler folds it into them and the loop is back in the cartridge.
#define LP_RAMLEAF __attribute__((section(".ramfunc"), noinline))
// The hottest copy loops, in the CPU's own 1 KB: its fetches stay off the bus, so
// work RAM's row stays open for the data (tools/loopy.ld, docs/perf.md pass 38).
#define LP_ONCHIP __attribute__((section(".onchip.text"), noinline))



// Called by whichever backend code actually waited on vblank, so that the
// timer's field counter keeps advancing. See lp_timer.c.

// Write a string to the debug serial port (no-op on real hardware with
// nothing attached). Used by the printf shims in lp_sys.c.
void LP_DebugPrint(const char *s);

// Sample the gamepad. Called from the timer interrupt so that presses are
// still seen while the main loop is busy drawing; see lp_video.c.
void LP_PadSample(void);

// Drive the MIDI transmitter and the sequencer. Called from the timer
// interrupt, which runs every 2ms: `ticks` is the 2ms ticks of time since
// the last run -- 1, or more on a console where the BIOS held a run off
// (lp_clock.c). One MIDI byte goes out a call; see lp_sound.c.
void LP_SoundTick(unsigned ticks);

// Hold off the timer interrupt (and everything below level 15) for a few
// microseconds; returns the status register to give LP_IrqRestore.
static inline uint32_t LP_IrqBlock(void)
{
	uint32_t sr, masked;

	__asm__ __volatile__ ("stc sr,%0" : "=r" (sr));
	masked = sr | 0x000000F0u;
	__asm__ __volatile__ ("ldc %0,sr" : : "r" (masked));
	return sr;
}

static inline void LP_IrqRestore(uint32_t sr)
{
	__asm__ __volatile__ ("ldc %0,sr" : : "r" (sr));
}

// Boot-time checkpoint trace.
//
// The serial port is not a reliable early-boot channel (nothing may be
// listening, and emulators need not model the SCI at all). LoopyMSE logs
// every write to BM0's buffer control register, so marker values written
// there give a trace that survives even a hard hang. Compiled out unless
// LP_TRACE_BOOT is defined (PROFILE=1, AUTOPILOT=1 and TRACE=1 builds).
//
// The register is not a scratch one. Its bit 8 turns on BM0's colour
// buffer: every pixel of colour 0xFF then shows the last colour on its
// line below the low byte's threshold (LoopyMSE's render.cpp, and the
// console agrees). The markers used to be 0x100 + n, which left that on
// after boot, so profile builds showed the ending's arm -- colour 0xFF
// is its body -- black (2026-11-12). They carry bit 8 clear now.
#ifdef LP_TRACE_BOOT
#include "loopy.h"
#define LP_TRACE(n) (VDP.BM_COL_LATCH[0] = (uint16_t) ((n) & 0xFF))
#else
#define LP_TRACE(n) ((void) 0)
#endif

#endif
