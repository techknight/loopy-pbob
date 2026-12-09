-- fx77_edmid.lua: the ending's third arm, for Phase 5's B4. 8F:C019
-- sends a credit count below four to loc_0FC0BD, where $0B06 -- set
-- whenever a game was started from the mode menu (8F:A6DE) or a
-- password carried credits (8F:90F7) -- picks between the SHORT form
-- (zero: music, palette, 0x334 blank, the roll, the message) and this
-- one (nonzero: stages 0 and 1 through sub_0FC155's cues, then the same
-- roll and message from loc_0FC111). From post99.State with $0B04
-- forced to 0 and $0B06 to 1, force the field clear the way fx39 does
-- and log the stage machine and the roll's variables with a screenshot
-- at every stage change and every 60 frames.
-- Verification of a code reading, not a source.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local STAGE, TICK = 0x04D4, 0x04D2
local SCROLL, RECWAIT, RECOFF, START = 0x0366, 0x04D6, 0x04D8, 0x04DA
local FIELD, FIELD2 = 0x08A2, 0x08A4

local f = assert(io.open(lib.OUT .. "edmid.log", "w"))
local function u16(a) return memory.read_u16_le(a, "WRAM") end
local function say(s) f:write(s .. "\n") f:flush() end

savestate.load(lib.OUT .. "post99.State")
lib.wait(30)
memory.write_u16_le(0x0B04, 0, "WRAM")
memory.write_u16_le(0x0B06, 1, "WRAM")
memory.write_u16_le(FIELD, 0, "WRAM")
memory.write_u16_le(FIELD2, 0, "WRAM")
say(string.format("start 0B04=%d 0B06=%d", u16(0x0B04), u16(0x0B06)))

local last, first_ed = -1, -1
for n = 0, 9800 do
	local st, tk = u16(STAGE), u16(TICK)
	if n > 520 and st ~= last then
		say(string.format("frame %5d  stage %d -> %d  tick %d  0372=%d", n, last, st, tk, u16(0x0372)))
		last = st
		client.screenshot(string.format("%sem_s%d_%05d.png", lib.OUT, st, n))
	end
	if n % 60 == 0 then
		say(string.format("frame %5d  stage %d tick %5d  scroll %5d wait %5d off %3d start %3d  0384=%02X 0B04=%d 0B06=%d",
		                  n, st, tk, u16(SCROLL), u16(RECWAIT), u16(RECOFF), u16(START),
		                  memory.read_u8(0x0384, "WRAM"), u16(0x0B04), u16(0x0B06)))
		if n >= 480 then
			client.screenshot(string.format("%sem_%05d.png", lib.OUT, n))
		end
	end
	emu.frameadvance()
end
say("done")
f:close()
client.exit()
