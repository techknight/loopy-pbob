-- fx71_boot.lua: the pre-title intro (sub_0F9B91) from power-on, frame
-- by frame: a screenshot every eight frames for the first 600, with the
-- phase counter $051A, its timer $051C, the brightness target $0384 and
-- the scroll $09A2/$09A8 logged beside each. Also a VRAM/CGRAM dump at
-- three points so the pages can be checked against the extractor.
-- Verification of a code reading, not a source.
--
-- Run on a fresh boot (the runner starts the ROM cold).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "boot.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local frame = 0
local dumped = {}
for i = 1, 75 do
	lib.wait(8)
	frame = frame + 8
	local ph, tm = rd(0x051A), rd(0x051C)
	say(string.format("f%03d 051A=%d 051C=%d 0384=%02X 09A2=%04X 09A8=%04X "
	                  .. "053C=%d 04D2=%d 0100=%04X", frame, ph, tm,
	                  memory.read_u8(0x0384, "WRAM"), rd(0x09A2),
	                  rd(0x09A8), rd(0x053C), rd(0x04D2), rd(0x0100)))
	client.screenshot(lib.OUT .. string.format("boot_%03d.png", frame))
	if (ph == 4 or ph == 3 or ph == 2) and not dumped[ph] then
		dumped[ph] = true
		lib.dump_gfx_state(string.format("boot_ph%d", ph))
	end
end
say("done")
f:close()
client.exit()
