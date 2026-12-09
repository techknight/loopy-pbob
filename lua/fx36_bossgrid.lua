-- fx36_bossgrid.lua: what the boss round actually puts in the grid, and
-- whether any of it moves.
--
-- docs/boss.md called it a ring that "orbits/undulates (rendering only)".
-- The captures show sixteen bubbles that never move a pixel, so dump the
-- grid over a stretch of the fight and see the real shape.

local lib = dofile("G:/LoopyPbob/loopy-pbob/lua/pblib.lua")

local GRID = 0x1D200

local f = assert(io.open(lib.OUT .. "bossgrid2.log", "w"))

local function snap(tag)
	f:write(tag .. "\n")
	for r = 0, 8 do
		local line = string.format("  r%d ", r)
		for c = 0, 7 do
			line = line .. string.format("%02X ",
				memory.read_u16_le(GRID + r * 0x10 + c * 2, "WRAM"))
		end
		f:write(line .. "\n")
	end
	f:flush()
end

savestate.load(lib.OUT .. "post99.State")
lib.wait(60)
snap("frame 60")
lib.dump("WRAM", lib.OUT .. "bossgrid2.bin", GRID, 0x100)
client.screenshot(lib.OUT .. "bossgrid2.png")
lib.wait(240)
snap("frame 300")
lib.wait(240)
snap("frame 540")
f:close()
client.exit()
