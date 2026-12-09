-- fx55_crank.lua: the 1P launcher WHILE THE CRANK TURNS.
--
-- The crank pose and the base wheel only move on frames the aim input is
-- held, which no earlier capture covered: the port's crank records and its
-- 48-position wheel strip have never been compared against the original.
-- Loads level1.State, holds Left, and screenshots one frame at a time,
-- logging $08B6 (wheel 0..47), $08FA (crank pose 0..7), $0930 (cranking)
-- and $08BA (aim) beside each shot.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local function rd(a) return memory.read_u16_le(a, "WRAM") end

local f = assert(io.open(lib.OUT .. "crank.log", "w"))
local function say(s) f:write(s .. "\n") f:flush() console.log(s) end

savestate.load(lib.OUT .. "level1.State")
lib.wait(30)

-- Left, one frame at a time: the wheel steps a notch a frame.
for i = 1, 40 do
	lib.wait(1, { Left = true })
	say(string.format("[L%02d] f=%d wheel=%04X pose=%04X crank=%04X aim=%04X",
	                  i, emu.framecount(), rd(0x08B6), rd(0x08FA),
	                  rd(0x0930), rd(0x08BA)))
	client.screenshot(string.format("%scrank_L%02d.png", lib.OUT, i))
end

-- And the other way, from where that left it.
for i = 1, 20 do
	lib.wait(1, { Right = true })
	say(string.format("[R%02d] f=%d wheel=%04X pose=%04X crank=%04X aim=%04X",
	                  i, emu.framecount(), rd(0x08B6), rd(0x08FA),
	                  rd(0x0930), rd(0x08BA)))
	client.screenshot(string.format("%scrank_R%02d.png", lib.OUT, i))
end

say("done")
f:close()
client.exit()
