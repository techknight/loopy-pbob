-- fx39_ending.lua: watch the whole ending scene (sub_0FBDFA).
--
-- The boss round ends the moment the boss lands: sub_05EFDE zeroes $08A2
-- and $08A4, and 80:BC9F then runs the clear timeline -- ROUND CLEAR at
-- 60, SEC/PTS at 180, SPECIAL BONUS at 300, the flash and fade from 420
-- and, at 490, the round exit that jumps to the ending. So forcing those
-- two words from the boss savestate walks straight into it.
--
-- Logs the nine-stage state machine ($04D4 stage, $04D2 frame within it)
-- plus the credit roll's own variables ($0366 BG3 scroll, $04D6 rows to
-- wait, $04D8 script offset, $04DA start delay) and screenshots as it
-- goes, so the port's timings can be checked line by line.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local STAGE, TICK = 0x04D4, 0x04D2
local SCROLL, RECWAIT, RECOFF, START = 0x0366, 0x04D6, 0x04D8, 0x04DA
local FIELD, FIELD2 = 0x08A2, 0x08A4

local f = assert(io.open(lib.OUT .. "ending.log", "w"))
local function u16(a) return memory.read_u16_le(a, "WRAM") end

savestate.load(lib.OUT .. "post99.State")
lib.wait(30)
memory.write_u16_le(FIELD, 0, "WRAM")
memory.write_u16_le(FIELD2, 0, "WRAM")

local last, shots = -1, 0
for n = 0, 10600 do
	local st, tk = u16(STAGE), u16(TICK)
	if n > 520 and st ~= last then
		f:write(string.format("frame %5d  stage %d -> %d  tick %d\n",
			n, last, st, tk))
		last = st
		client.screenshot(string.format("%sed_s%d.png", lib.OUT, st))
	end
	if n % 60 == 0 then
		f:write(string.format("frame %5d  stage %d tick %5d  "
			.. "scroll %5d wait %5d off %3d start %3d\n",
			n, st, tk, u16(SCROLL), u16(RECWAIT), u16(RECOFF),
			u16(START)))
		f:flush()
		if n >= 540 then
			client.screenshot(string.format("%sed_%05d.png",
				lib.OUT, n))
			shots = shots + 1
		end
	end
	emu.frameadvance()
end
f:close()
console.log("ending: " .. shots .. " shots")
client.exit()
