-- fx69_pause.lua: what the original's PAUSE looks like. 80:BDFC..BE5C
-- toggles $0840 on a Start edge, hides OAM slots, writes four PAUSE
-- sprites (sub_00C4EB) and zeroes the BG2 shadow's field columns
-- (sub_00C26E) -- this records the screen and those words either side
-- of the toggle. Verification of a code reading, not a source.
--
-- Snes9x core (uses level1.State).

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local f = assert(io.open(lib.OUT .. "pause.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() end

local function state(tag)
	say(string.format("%s: 0840=%04X 083A=%04X 0332=%04X", tag,
		memory.read_u16_le(0x0840, "WRAM"),
		memory.read_u16_le(0x083A, "WRAM"),
		memory.read_u16_le(0x0332, "WRAM")))
	local s = ""
	for i = 0, 11 do
		s = s .. string.format("%04X ",
			memory.read_u16_le(0x1B140 + 0x14 + i * 2, "WRAM"))
	end
	say("  bg2 row1 cols10-21: " .. s)
	for k = 84, 87 do
		say(string.format("  oam%d: %04X %04X", k,
			memory.read_u16_le(0x0112 + k * 4, "WRAM"),
			memory.read_u16_le(0x0114 + k * 4, "WRAM")))
	end
end

savestate.load(lib.OUT .. "level1.State")
lib.wait(130)
client.screenshot(lib.OUT .. "pause_00.png")
state("before")
lib.press("Start", 4)
lib.wait(10)
client.screenshot(lib.OUT .. "pause_10.png")
state("paused")
lib.wait(60)
client.screenshot(lib.OUT .. "pause_70.png")
state("paused+60")
lib.press("Start", 4)
lib.wait(10)
client.screenshot(lib.OUT .. "pause_off.png")
state("resumed")
say("done")
f:close()
client.exit()
